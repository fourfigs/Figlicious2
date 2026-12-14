// Drone Deauth workflow (offensive, guard-gated).
//
// Evidence:
//   0x120da "Drone Deauth"
//   0x3d0e7 "[DRONE-DEAUTH] cleanup complete"
//   0x3d12b "RID:%lu  SSID:%lu"
//   0x3d172 "No drone targets"
//   0x3d1c2 "drone SSID prefix match."
//   0x3d1db "[DRONE-DEAUTH] calloc failed "
//   0x3d212 "DroneDeauth"
//   0x3d21e "[DRONE-DEAUTH] setup complete "
//   0x3d6a6 "DRONE DETECT: heap alloc failed"
//   0x62bdb wifi deauth core log pattern
//
// The slices do not expose frame reason codes, burst counts, per-target
// channels, or the SSID prefix list. All of those are caller-supplied.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/guard.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/drone/drone_types.hpp"

namespace figlicious::core {

struct DroneDeauthTarget {
  MacAddress bssid{};
  std::string ssid{};
  std::string remoteId{};
  std::uint8_t channel{0};
};

struct DroneDeauthConfig {
  std::vector<DroneDeauthTarget> targets{};
  std::uint32_t burst{0};
  Milliseconds interval{0};
  // [UNKNOWN] reason code is not exposed by the slices.
  std::optional<std::uint16_t> reasonCode{};
  // Evidence: "drone SSID prefix match." (0x3d1c2). Values are [UNKNOWN].
  bool useSsidPrefixMatch{false};
  std::vector<std::string> ssidPrefixes{};
  std::string presetName{};
};

struct DroneDeauthStats {
  std::uint64_t sent{0};
  std::uint64_t failed{0};
  std::uint64_t restarts{0};
  std::uint64_t setups{0};
  std::uint64_t cleanups{0};
};

struct DroneDeauthStatus {
  bool setUp{false};
  bool active{false};
  DroneDeauthStats stats{};
};

// [INFERRED] Structural validation. The slices only show "No drone targets"
// (0x3d172); channel, target-count, burst, and text caps are host-side
// defensive limits and are not firmware constants.
inline Status validateDroneDeauthConfig(const DroneDeauthConfig& config) {
  if (config.targets.size() > kDroneMaxTargets) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone deauth target list exceeds bound");
  }
  if (config.targets.empty() &&
      !(config.useSsidPrefixMatch && !config.ssidPrefixes.empty())) {
    return Status::fail(ErrorCode::InvalidArgument, "No drone targets");
  }
  if (config.burst > kDroneMaxBurst) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone deauth burst exceeds bound");
  }
  if (config.interval < Milliseconds{0}) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone deauth interval is negative");
  }
  for (const DroneDeauthTarget& target : config.targets) {
    if (!target.bssid.valid && target.ssid.empty() &&
        target.remoteId.empty()) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone deauth target has no identity");
    }
    if (!isValidDroneWifiTxChannel(target.channel)) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone deauth target channel is invalid");
    }
    if (target.ssid.size() > kWifiMaxSsidBytes ||
        target.remoteId.size() > kDroneMaxTextBytes) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone deauth target text exceeds bound");
    }
  }
  for (const std::string& prefix : config.ssidPrefixes) {
    if (prefix.empty() || prefix.size() > kWifiMaxSsidBytes) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone deauth SSID prefix is invalid");
    }
  }
  if (config.presetName.size() > kDroneMaxTextBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone deauth preset name exceeds bound");
  }
  return Status::ok();
}

class IDroneDeauthBackend {
 public:
  virtual ~IDroneDeauthBackend() = default;

  virtual Status setup(const DroneDeauthConfig& config) = 0;
  virtual Status start() = 0;
  virtual Status stop() = 0;
  virtual Status cleanup() = 0;
  virtual DroneDeauthStatus status() const = 0;
};

// Reference backend that tracks state without emitting frames.
class SimulatedDroneDeauthBackend final : public IDroneDeauthBackend {
 public:
  Status setup(const DroneDeauthConfig&) override {
    status_.setUp = true;
    status_.stats.setups += 1;
    return Status::ok();
  }

  Status start() override {
    if (!status_.setUp) {
      return Status::fail(ErrorCode::NotReady, "deauth setup not performed");
    }
    status_.active = true;
    return Status::ok();
  }

  Status stop() override {
    status_.active = false;
    return Status::ok();
  }

  Status cleanup() override {
    status_.active = false;
    status_.setUp = false;
    status_.stats.cleanups += 1;
    return Status::ok();
  }

  DroneDeauthStatus status() const override { return status_; }

 private:
  DroneDeauthStatus status_{};
};

class DroneDeauther final {
 public:
  DroneDeauther(IDroneDeauthBackend* backend, OffensiveGuard* guard, ILogSink* log,
                IAlertSink* alerts, IClock* clock)
      : backend_(backend), guard_(guard), log_(log), alerts_(alerts), clock_(clock) {}

  Status start(const DroneDeauthConfig& config, const GuardToken& token) {
    if (backend_ == nullptr) {
      return fail(ErrorCode::NotReady, "no drone deauth backend");
    }
    if (active_) {
      return fail(ErrorCode::Busy, "drone deauth already active");
    }
    // Evidence: "No drone targets" (0x3d172). Validation also bounds the
    // target list, channels, and text fields before any radio call.
    if (auto valid = validateDroneDeauthConfig(config); !valid.isOk()) {
      return fail(valid.error.code, valid.error.detail);
    }
    if (auto authorized = requireGuard(token); !authorized.isOk()) {
      return authorized;
    }

    auto status = backend_->setup(config);
    if (!status.isOk()) {
      return fault(status);
    }
    status = backend_->start();
    if (!status.isOk()) {
      (void)backend_->cleanup();
      return fault(status);
    }

    active_ = true;
    stats_.setups += 1;
    publishOffensive(AlertKind::OffensiveStarted, "drone deauth");
    logLine("drone deauth started");
    return Status::ok();
  }

  Status stop() {
    if (backend_ == nullptr || !active_) {
      active_ = false;
      return Status::ok();
    }
    (void)backend_->stop();
    auto status = backend_->cleanup();
    stats_.cleanups += 1;
    active_ = false;
    publishOffensive(AlertKind::OffensiveStopped, "drone deauth");
    logLine("drone deauth stopped");
    return status;
  }

  // Forced teardown: never refuses because of state, and still walks the
  // backend cleanup path. [INFERRED] safety path for fault/abort handling.
  Status abort() {
    if (backend_ == nullptr) {
      active_ = false;
      return Status::ok();
    }
    (void)backend_->stop();
    auto status = backend_->cleanup();
    stats_.cleanups += 1;
    active_ = false;
    publishOffensive(AlertKind::OffensiveStopped, "drone deauth");
    logLine("drone deauth aborted");
    return status;
  }

  bool active() const noexcept { return active_; }

  DroneDeauthStatus status() const {
    DroneDeauthStatus out;
    if (backend_ != nullptr) {
      out = backend_->status();
    }
    out.active = active_;
    out.stats.sent = stats_.sent;
    out.stats.failed = stats_.failed;
    out.stats.restarts = stats_.restarts;
    out.stats.setups = stats_.setups;
    out.stats.cleanups = stats_.cleanups;
    return out;
  }

  // Called by the integrator when the backend reports a transmitted frame.
  void onFrameSent() noexcept { stats_.sent += 1; }
  void onFrameFailed() noexcept { stats_.failed += 1; }
  void onRestart() noexcept { stats_.restarts += 1; }

 private:
  Status requireGuard(const GuardToken& token) {
    if (guard_ == nullptr) {
      return fail(ErrorCode::GuardDenied, "no offensive guard attached");
    }
    SystemClock fallback;
    const IClock& clock = (clock_ != nullptr) ? *clock_ : fallback;
    const auto decision =
        guard_->authorize(token, OffensiveCapability::DroneDeauth, clock);
    if (!decision.allowed) {
      return fail(decision.reason, decision.detail);
    }
    return Status::ok();
  }

  Status fail(ErrorCode code, std::string detail) {
    lastError_ = Error{code, detail};
    logLine(detail);
    return Status::fail(code, std::move(detail));
  }

  Status fault(Status status) {
    lastError_ = status.error;
    if (alerts_ != nullptr) {
      Alert alert;
      alert.kind = AlertKind::DroneFault;
      alert.severity = AlertSeverity::Critical;
      alert.source = LogCategory::Drone;
      alert.subject = "drone-deauth";
      alert.detail = status.error.detail;
      if (clock_ != nullptr) {
        alert.at = clock_->nowUtc();
      }
      alerts_->publish(alert);
    }
    logLine("drone deauth fault: " + status.error.detail);
    return status;
  }

  void publishOffensive(AlertKind kind, const char* subject) {
    if (alerts_ == nullptr) {
      return;
    }
    Alert alert;
    alert.kind = kind;
    alert.severity = AlertSeverity::Warning;
    alert.source = LogCategory::Drone;
    alert.subject = subject;
    if (clock_ != nullptr) {
      alert.at = clock_->nowUtc();
    }
    alerts_->publish(alert);
  }

  void logLine(std::string message) {
    if (log_ == nullptr) {
      return;
    }
    LogRecord record;
    record.level = LogLevel::Info;
    record.category = LogCategory::Drone;
    record.message = std::move(message);
    if (clock_ != nullptr) {
      record.utc = clock_->nowUtc();
      record.monotonic = clock_->nowMonotonic();
    }
    log_->write(record);
  }

  IDroneDeauthBackend* backend_{nullptr};
  OffensiveGuard* guard_{nullptr};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};
  bool active_{false};
  DroneDeauthStats stats_{};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
