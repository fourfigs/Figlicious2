// Signet subsystem: headless state/workflow hooks.
//
// EVIDENCE LIMIT: there is no "Signet" symbol in the provided slices. The
// nearest evidence is the "> SIGINT" menu (0x11882), its description
// "deauth, replay, and exploit" (0x11a5d), and the offensive-tool gate
// (0x1193d..0x11b66). Therefore Signet semantics are [UNKNOWN]; this header
// supplies only a state machine and hook surface, with no invented detection
// or radio behavior. If a caller marks a workflow offensive, it must pass a
// guard token; otherwise Signet is passive.
//
// [INFERRED] state semantics: because no Signet behavior exists in the slices,
// Idle -> Armed -> Running -> Paused -> Idle/Fault is a structural safety
// machine. Armed only means "config validated and, when offensive, guarded";
// Running only means the caller's ISignetWorkflow accepted onStart(). No
// detection, protocol, or RF behavior is implied by these states.
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/guard.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"

namespace figlicious::core {

enum class SignetState : std::uint8_t {
  Idle = 0,
  Armed,
  Running,
  Paused,
  Fault,
};

inline std::string_view toString(SignetState state) noexcept {
  switch (state) {
    case SignetState::Idle:
      return "idle";
    case SignetState::Armed:
      return "armed";
    case SignetState::Running:
      return "running";
    case SignetState::Paused:
      return "paused";
    case SignetState::Fault:
      return "fault";
  }
  return "unknown";
}

enum class SignetHookPoint : std::uint8_t {
  BeforeArm = 0,
  AfterArm,
  BeforeStart,
  AfterStart,
  Observation,
  BeforePause,
  AfterPause,
  BeforeResume,
  AfterResume,
  BeforeStop,
  AfterStop,
  Fault,
  Recovery,
};

inline std::string_view toString(SignetHookPoint point) noexcept {
  switch (point) {
    case SignetHookPoint::BeforeArm:
      return "before-arm";
    case SignetHookPoint::AfterArm:
      return "after-arm";
    case SignetHookPoint::BeforeStart:
      return "before-start";
    case SignetHookPoint::AfterStart:
      return "after-start";
    case SignetHookPoint::Observation:
      return "observation";
    case SignetHookPoint::BeforePause:
      return "before-pause";
    case SignetHookPoint::AfterPause:
      return "after-pause";
    case SignetHookPoint::BeforeResume:
      return "before-resume";
    case SignetHookPoint::AfterResume:
      return "after-resume";
    case SignetHookPoint::BeforeStop:
      return "before-stop";
    case SignetHookPoint::AfterStop:
      return "after-stop";
    case SignetHookPoint::Fault:
      return "fault";
    case SignetHookPoint::Recovery:
      return "recovery";
  }
  return "unknown";
}

// [INFERRED] Defensive bounds; Signet semantics are not in the slices.
inline constexpr std::size_t kSignetMaxTextBytes = 256;
inline constexpr std::size_t kSignetMaxPayloadBytes = 4096;

struct SignetObservation {
  std::string signatureId{};
  std::string label{};
  float confidence{0.0F};
  LogCategory source{LogCategory::Signet};
  SystemTime observedAt{};
  std::string payload{};
};

struct SignetHookEvent {
  SignetHookPoint point{SignetHookPoint::Observation};
  SystemTime at{};
  std::optional<SignetObservation> observation{};
};

using SignetHookSink = std::function<void(const SignetHookEvent&)>;
using SignetObservationSink =
    std::function<void(const SignetObservation&)>;

struct SignetConfig {
  std::string workflowId{};
  // [INFERRED] Default to passive because the slices do not define Signet.
  bool passiveOnly{true};
  bool requiresGuard{false};
};

inline Status validateSignetObservation(const SignetObservation& observation) {
  if (observation.signatureId.size() > kSignetMaxTextBytes ||
      observation.label.size() > kSignetMaxTextBytes ||
      observation.payload.size() > kSignetMaxPayloadBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Signet observation exceeds bound");
  }
  if (!std::isfinite(observation.confidence) ||
      observation.confidence < 0.0F || observation.confidence > 1.0F) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Signet confidence is out of range");
  }
  return Status::ok();
}

inline Status validateSignetConfig(const SignetConfig& config) {
  if (config.workflowId.size() > kSignetMaxTextBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Signet workflow id exceeds bound");
  }
  return Status::ok();
}

struct SignetStatus {
  SignetState state{SignetState::Idle};
  std::string workflowId{};
  std::uint64_t observations{0};
  std::uint64_t dropped{0};
  std::optional<Error> lastError{};
};

class ISignetWorkflow {
 public:
  virtual ~ISignetWorkflow() = default;
  virtual Status onStart(const SignetConfig& config) = 0;
  virtual Status onObservation(const SignetObservation& observation) = 0;
  virtual Status onStop() = 0;
  // Optional backend hooks. Defaults are no-ops so an implementation that
  // only cares about start/observation/stop remains valid. [INFERRED]
  virtual Status onArm(const SignetConfig&) { return Status::ok(); }
  virtual Status onPause() { return Status::ok(); }
  virtual Status onResume() { return Status::ok(); }
};

class SignetSubsystem final {
 public:
  SignetSubsystem(ISignetWorkflow* workflow, OffensiveGuard* guard,
                  ILogSink* log, IAlertSink* alerts, IClock* clock)
      : workflow_(workflow),
        guard_(guard),
        log_(log),
        alerts_(alerts),
        clock_(clock) {}

  void setHookSink(SignetHookSink sink) { hookSink_ = std::move(sink); }
  void setObservationSink(SignetObservationSink sink) {
    observationSink_ = std::move(sink);
  }

  // Arm is the explicit safety stage between Idle and Running. The slices do
  // not define Signet, so the Armed state and this split are [INFERRED]; they
  // only prevent a backend from being started without a validated config and,
  // for an offensive workflow, an authorized GuardToken.
  Status arm(const SignetConfig& config, const GuardToken& token = {}) {
    if (workflow_ == nullptr) {
      return fail(ErrorCode::NotReady, "no Signet workflow attached");
    }
    if (state_ == SignetState::Running || state_ == SignetState::Paused) {
      return fail(ErrorCode::Busy, "Signet workflow already active");
    }
    if (auto valid = validateSignetConfig(config); !valid.isOk()) {
      lastError_ = valid.error;
      return fail(valid.error.code, valid.error.detail);
    }
    if (config.requiresGuard && !config.passiveOnly) {
      if (guard_ == nullptr) {
        publishAlert("no offensive guard attached");
        return fail(ErrorCode::GuardDenied, "no offensive guard attached");
      }
      SystemClock fallback;
      const IClock& clock = (clock_ != nullptr) ? *clock_ : fallback;
      const auto decision =
          guard_->authorize(token, OffensiveCapability::SignetWorkflow, clock);
      if (!decision.allowed) {
        publishAlert(decision.detail);
        return fail(decision.reason, decision.detail);
      }
    }

    emitHook(SignetHookPoint::BeforeArm, std::nullopt);
    config_ = config;
    auto status = workflow_->onArm(config_);
    if (!status.isOk()) {
      state_ = SignetState::Fault;
      lastError_ = status.error;
      emitHook(SignetHookPoint::Fault, std::nullopt);
      return status;
    }
    state_ = SignetState::Armed;
    lastError_.reset();
    emitHook(SignetHookPoint::AfterArm, std::nullopt);
    logLine("Signet workflow armed");
    return Status::ok();
  }

  Status disarm() {
    if (state_ != SignetState::Armed) {
      return fail(ErrorCode::NotReady, "Signet workflow is not armed");
    }
    state_ = SignetState::Idle;
    config_ = SignetConfig{};
    logLine("Signet workflow disarmed");
    return Status::ok();
  }

  // Armed -> Running. Kept separate from arm() so a caller can prepare a
  // workflow and start it later; start(config, token) below is the
  // convenience path. [INFERRED]
  Status start() {
    if (workflow_ == nullptr) {
      return fail(ErrorCode::NotReady, "no Signet workflow attached");
    }
    if (state_ == SignetState::Running) {
      return fail(ErrorCode::Busy, "Signet workflow already running");
    }
    if (state_ != SignetState::Armed) {
      return fail(ErrorCode::NotReady, "Signet workflow is not armed");
    }

    emitHook(SignetHookPoint::BeforeStart, std::nullopt);
    auto status = workflow_->onStart(config_);
    if (!status.isOk()) {
      state_ = SignetState::Fault;
      lastError_ = status.error;
      emitHook(SignetHookPoint::Fault, std::nullopt);
      return status;
    }
    state_ = SignetState::Running;
    emitHook(SignetHookPoint::AfterStart, std::nullopt);
    logLine("Signet workflow started");
    return Status::ok();
  }

  // Convenience: arm then start. A previously armed workflow is re-armed with
  // the supplied config.
  Status start(const SignetConfig& config, const GuardToken& token = {}) {
    if (state_ == SignetState::Armed) {
      state_ = SignetState::Idle;
    }
    auto armed = arm(config, token);
    if (!armed.isOk()) {
      return armed;
    }
    return start();
  }

  Status stop() {
    if (state_ == SignetState::Idle) {
      return Status::ok();
    }
    if (state_ == SignetState::Fault) {
      state_ = SignetState::Idle;
      config_ = SignetConfig{};
      logLine("Signet workflow fault cleared by stop");
      return Status::ok();
    }
    emitHook(SignetHookPoint::BeforeStop, std::nullopt);
    Status status = Status::ok();
    if ((state_ == SignetState::Running || state_ == SignetState::Paused) &&
        workflow_ != nullptr) {
      status = workflow_->onStop();
    }
    state_ = SignetState::Idle;
    config_ = SignetConfig{};
    emitHook(SignetHookPoint::AfterStop, std::nullopt);
    logLine("Signet workflow stopped");
    return status;
  }

  // Forced teardown that never refuses because of the current state. It does
  // not arm or start anything. [INFERRED] safety path.
  Status abort() {
    if (state_ == SignetState::Idle) {
      return Status::ok();
    }
    emitHook(SignetHookPoint::BeforeStop, std::nullopt);
    Status status = Status::ok();
    if ((state_ == SignetState::Running || state_ == SignetState::Paused) &&
        workflow_ != nullptr) {
      status = workflow_->onStop();
    }
    state_ = SignetState::Idle;
    config_ = SignetConfig{};
    emitHook(SignetHookPoint::AfterStop, std::nullopt);
    logLine("Signet workflow aborted");
    return status;
  }

  Status pause() {
    if (state_ != SignetState::Running) {
      return fail(ErrorCode::NotReady, "Signet workflow is not running");
    }
    emitHook(SignetHookPoint::BeforePause, std::nullopt);
    auto status = workflow_->onPause();
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    state_ = SignetState::Paused;
    emitHook(SignetHookPoint::AfterPause, std::nullopt);
    logLine("Signet workflow paused");
    return Status::ok();
  }

  Status resume() {
    if (state_ != SignetState::Paused) {
      return fail(ErrorCode::NotReady, "Signet workflow is not paused");
    }
    emitHook(SignetHookPoint::BeforeResume, std::nullopt);
    auto status = workflow_->onResume();
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    state_ = SignetState::Running;
    emitHook(SignetHookPoint::AfterResume, std::nullopt);
    logLine("Signet workflow resumed");
    return Status::ok();
  }

  // Idle/Armed/Running/Paused -> Fault. Used by an integrator when a backend
  // or protocol error occurs outside a Status-returning call.
  Status fault(std::string detail) {
    lastError_ = Error{ErrorCode::Unknown, detail};
    state_ = SignetState::Fault;
    emitHook(SignetHookPoint::Fault, std::nullopt);
    logLine("Signet workflow fault: " + detail);
    return Status::fail(ErrorCode::Unknown, std::move(detail));
  }

  Status recover() {
    if (state_ != SignetState::Fault) {
      return fail(ErrorCode::NotReady, "Signet workflow is not in fault");
    }
    state_ = SignetState::Idle;
    config_ = SignetConfig{};
    lastError_.reset();
    emitHook(SignetHookPoint::Recovery, std::nullopt);
    logLine("Signet workflow recovered");
    return Status::ok();
  }

  Status ingest(const SignetObservation& observation) {
    if (state_ != SignetState::Running) {
      return fail(ErrorCode::NotReady, "Signet workflow is not running");
    }
    if (auto valid = validateSignetObservation(observation); !valid.isOk()) {
      dropped_ += 1;
      lastError_ = valid.error;
      return valid;
    }
    auto status = workflow_->onObservation(observation);
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    observations_ += 1;
    emitHook(SignetHookPoint::Observation, observation);
    if (observationSink_) {
      observationSink_(observation);
    }
    return Status::ok();
  }

  SignetState state() const noexcept { return state_; }
  std::uint64_t dropped() const noexcept { return dropped_; }

  SignetStatus status() const {
    SignetStatus out;
    out.state = state_;
    out.workflowId = config_.workflowId;
    out.observations = observations_;
    out.dropped = dropped_;
    out.lastError = lastError_;
    return out;
  }

 private:
  Status fail(ErrorCode code, std::string detail) {
    lastError_ = Error{code, detail};
    logLine(detail);
    return Status::fail(code, std::move(detail));
  }

  void emitHook(SignetHookPoint point,
                const std::optional<SignetObservation>& observation) {
    if (!hookSink_) {
      return;
    }
    SignetHookEvent event;
    event.point = point;
    event.observation = observation;
    if (clock_ != nullptr) {
      event.at = clock_->nowUtc();
    }
    hookSink_(event);
  }

  void publishAlert(const std::string& detail) {
    if (alerts_ == nullptr) {
      return;
    }
    Alert alert;
    alert.kind = AlertKind::GuardDenied;
    alert.severity = AlertSeverity::Warning;
    alert.source = LogCategory::Signet;
    alert.subject = "signet";
    alert.detail = detail;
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
    record.category = LogCategory::Signet;
    record.message = std::move(message);
    if (clock_ != nullptr) {
      record.utc = clock_->nowUtc();
      record.monotonic = clock_->nowMonotonic();
    }
    log_->write(record);
  }

  ISignetWorkflow* workflow_{nullptr};
  OffensiveGuard* guard_{nullptr};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};

  SignetState state_{SignetState::Idle};
  SignetConfig config_{};
  std::uint64_t observations_{0};
  std::uint64_t dropped_{0};
  std::optional<Error> lastError_{};
  SignetHookSink hookSink_{};
  SignetObservationSink observationSink_{};
};

}  // namespace figlicious::core
