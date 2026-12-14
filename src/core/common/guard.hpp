// Offensive-operation guard.
//
// Evidence: the slices contain "Offensive functions disabled" (0x1193d),
// "MODE ACTIVE" (0x11931), "- Lock all offensive tools" (0x11b34), and the
// VALHALLA disclaimer flow (0x1195a-0x11bab), including:
//   "VALHALLA protocol engaged" 0x1195a
//   "Tap offensive tool to unlock" 0x11974
//   "via disclaimer acceptance" 0x11991
//   "DISCLAIMER" / "ACCEPT" / "DECLINE" 0x119b5-0x119c7
//   "This device contains offensive security tools..." 0x119cf
//   "Unauthorized use of jamming, deauth, replay, and exploit tools
//    violates federal law." 0x11a40-0x11a79
//   "Use ONLY on systems you own or have written permission to test."
//    0x11a95-0x11acc
//   "HOLD 3s CONFIRM" 0x11b66
// "Tap" and "HOLD 3s" are UI gestures and are intentionally absent here.
// The exact expiry duration is NOT present in the slices. This is a
// structural, non-UI guard: callers must accept the disclaimer and hold a
// capability-scoped token before starting an offensive module.
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"

namespace figlicious::core {

enum class OffensiveCapability : std::uint8_t {
  WifiDeauth = 0,
  WifiBeaconSpam,
  // Menu label "Auth Flood" (0x12410) exists; its behavior is [UNKNOWN] and
  // no Wi-Fi subsystem workflow is modeled for it yet.
  WifiAuthFlood,
  BleJammer,
  BleSpoofer,
  BleBeaconSpam,
  BlePredator,
  DroneDeauth,
  DroneJelly,
  DroneRidSpoof,
  Nrf24Tx,
  Cc1101Tx,
  SignetWorkflow,  // [INFERRED] only if a caller marks a Signet workflow offensive
};

enum class GuardState : std::uint8_t {
  Disabled = 0,
  DisclaimerRequired,
  Armed,
  Active,
  Expired,
  Locked,
};

struct GuardPolicy {
  // [INFERRED] A disclaimer is required by the observed VALHALLA flow
  // ("DISCLAIMER", "ACCEPT", "DECLINE", 0x119b5-0x119c7).
  bool requireDisclaimer{true};
  // [UNKNOWN] No arm duration is visible in the slices. 0 == no time limit.
  std::chrono::seconds armDuration{0};
  // [INFERRED] Locking after a session is opt-in; the slice does not define it.
  bool lockAfterSession{false};
};

struct GuardToken {
  std::uint64_t value{0};
  OffensiveCapability capability{OffensiveCapability::WifiDeauth};
  SystemTime issuedAt{};
  SteadyTime expiresAt{};
  bool valid{false};
};

struct GuardDecision {
  bool allowed{false};
  ErrorCode reason{ErrorCode::GuardDenied};
  std::string detail{};
};

class OffensiveGuard {
 public:
  explicit OffensiveGuard(GuardPolicy policy = {}, ILogSink* log = nullptr,
                          IAlertSink* alerts = nullptr)
      : policy_(policy), log_(log), alerts_(alerts) {}

  // Headless acknowledgement. The caller is responsible for presenting and
  // recording the disclaimer; this method only records that it happened.
  Status acceptDisclaimer(std::string_view acknowledgement) {
    if (state_ == GuardState::Locked) {
      return Status::fail(ErrorCode::GuardDenied, "guard is locked");
    }
    if (acknowledgement.empty()) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "disclaimer acknowledgement is empty");
    }
    disclaimerAccepted_ = true;
    logLine("disclaimer accepted");
    return Status::ok();
  }

  Result<GuardToken> arm(OffensiveCapability capability, const IClock& clock) {
    if (state_ == GuardState::Locked) {
      return Result<GuardToken>::fail(ErrorCode::GuardDenied,
                                      "guard is locked");
    }
    if (policy_.requireDisclaimer && !disclaimerAccepted_) {
      publishDenied("disclaimer not accepted");
      return Result<GuardToken>::fail(ErrorCode::GuardDenied,
                                      "disclaimer not accepted");
    }

    GuardToken token;
    token.value = ++nextToken_;
    token.capability = capability;
    token.issuedAt = clock.nowUtc();
    token.expiresAt = clock.nowMonotonic() + policy_.armDuration;
    token.valid = true;
    token_ = token;
    state_ = GuardState::Armed;
    logLine("armed offensive capability");
    return Result<GuardToken>::ok(token);
  }

  Status disarm(const GuardToken& token) {
    if (!token.valid || token.value != token_.value) {
      return Status::fail(ErrorCode::GuardDenied, "unknown guard token");
    }
    state_ = GuardState::Disabled;
    token_ = GuardToken{};
    logLine("disarmed offensive capability");
    return Status::ok();
  }

  GuardDecision authorize(const GuardToken& token,
                          OffensiveCapability capability, const IClock& clock) {
    if (state_ == GuardState::Locked) {
      return deny("guard is locked");
    }
    if (!token.valid || !token_.valid || token.value != token_.value) {
      return deny("invalid guard token");
    }
    if (token.capability != capability || token_.capability != capability) {
      return deny("guard token capability mismatch");
    }
    if (state_ != GuardState::Armed && state_ != GuardState::Active) {
      return deny("guard is not armed");
    }
    if (policy_.armDuration.count() > 0 &&
        clock.nowMonotonic() > token_.expiresAt) {
      state_ = GuardState::Expired;
      return deny("guard token expired");
    }
    state_ = GuardState::Active;
    GuardDecision decision;
    decision.allowed = true;
    decision.reason = ErrorCode::None;
    decision.detail = "authorized";
    return decision;
  }

  // Evidence: "- Lock all offensive tools" (0x11b34). The related
  // "ACTIVATE SCORCHED EARTH?" menu (0x11b0c: SD wipe, Blue Team mode) is
  // [UNKNOWN] here and is not implemented by this guard.
  Status lock() {
    state_ = GuardState::Locked;
    token_ = GuardToken{};
    logLine("offensive guard locked");
    return Status::ok();
  }

  // Administrative reset. This is not a UI action and must be called only by
  // the integrating application after its own policy checks.
  Status reset() {
    state_ = GuardState::Disabled;
    token_ = GuardToken{};
    disclaimerAccepted_ = false;
    logLine("offensive guard reset");
    return Status::ok();
  }

  GuardState state() const noexcept { return state_; }
  bool disclaimerAccepted() const noexcept { return disclaimerAccepted_; }

 private:
  GuardDecision deny(std::string detail) {
    publishDenied(detail);
    GuardDecision decision;
    decision.allowed = false;
    decision.reason = ErrorCode::GuardDenied;
    decision.detail = std::move(detail);
    return decision;
  }

  void publishDenied(const std::string& detail) {
    if (alerts_ != nullptr) {
      Alert alert;
      alert.kind = AlertKind::GuardDenied;
      alert.severity = AlertSeverity::Warning;
      alert.source = LogCategory::Guard;
      alert.detail = detail;
      alerts_->publish(alert);
    }
    logLine("denied: " + detail);
  }

  void logLine(std::string message) {
    if (log_ == nullptr) {
      return;
    }
    LogRecord record;
    record.level = LogLevel::Info;
    record.category = LogCategory::Guard;
    record.message = std::move(message);
    log_->write(record);
  }

  GuardPolicy policy_{};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  GuardState state_{GuardState::Disabled};
  bool disclaimerAccepted_{false};
  std::uint64_t nextToken_{0};
  GuardToken token_{};
};

}  // namespace figlicious::core
