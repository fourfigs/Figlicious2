// Drone Jelly workflow (offensive, guard-gated).
//
// Evidence:
//   0x120ce "Drone Jelly"; 0x3da8c "DRONE JELLY"
//   0x3d90a "[DRONE-JAM] stop complete"
//   0x3d92d "[DRONE-JAM] start requested"
//   0x3d967 "[DRONE-JAM] Core 0 task started"
//   0x3d987 "[DRONE-JAM] nrf24Radio.begin() FAILED"
//   0x3d9ad "[DRONE-JAM] GFSK NOISE active, isPVariant=%d"
//   0x3d9db "[DRONE-JAM] CW carrier active, isPVariant=%d"
//   0x3da09 "[DRONE-JAM] task exit "
//   0x3da5e "[DRONE-JAM] cleanup() complete"
//   0x3daa0 "[DRONE-JAM] setup() complete "
//   0x56652 "Drone Jelly - 2.4GHz drone"
//   0x56764 "Drone: FOCUS / BAND / BARRAGE."
//
// The slice does not define band lists, hop timing, channel stride, or power.
// Those remain caller-supplied. The NRF24 PA/HW details are backend concerns.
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

struct DroneJellyConfig {
  DroneJellyMode mode{DroneJellyMode::Focus};
  std::uint8_t focusChannel{0};
  // Used by Band/Barrage. Empty means backend default.
  std::vector<std::uint8_t> bandChannels{};
  // Evidence shows both GFSK noise and CW carrier outputs. Enabling both is
  // caller policy; the core does not pick one by default.
  bool gfskNoise{true};
  bool cwCarrier{false};
  Milliseconds dwell{0};
  std::uint32_t hops{0};
  // 0 == backend default. Evidence logs an "nrf24Ch".
  std::uint16_t nrf24Channel{0};
  // Evidence: CC1101 PA module enabled/disabled logs. Off by default because
  // the slice does not establish which board ships the PA.
  bool usePaModule{false};
};

struct DroneJellyStats {
  std::uint64_t starts{0};
  std::uint64_t stops{0};
  std::uint64_t setupRuns{0};
  std::uint64_t cleanupRuns{0};
  bool gfskNoiseActive{false};
  bool cwCarrierActive{false};
};

struct DroneJellyStatus {
  bool setUp{false};
  bool active{false};
  bool isPVariant{false};
  DroneJellyStats stats{};
};

// [INFERRED] Structural validation only. Band lists, hop stride, and power are
// not in the slices; these caps keep caller input bounded.
inline Status validateDroneJellyConfig(const DroneJellyConfig& config) {
  if (!config.gfskNoise && !config.cwCarrier) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone jelly requires GFSK noise or CW carrier");
  }
  if (!isValidNrf24Channel(config.focusChannel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone jelly focus channel is out of range");
  }
  if (config.bandChannels.size() > kDroneMaxChannelList) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone jelly band list exceeds bound");
  }
  for (const std::uint8_t channel : config.bandChannels) {
    if (!isValidNrf24Channel(channel)) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone jelly band channel is out of range");
    }
  }
  if (config.dwell < Milliseconds{0}) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone jelly dwell is negative");
  }
  if (config.hops > kDroneMaxBurst) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone jelly hop count exceeds bound");
  }
  if (!isValidNrf24Channel(config.nrf24Channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone jelly NRF24 channel is out of range");
  }
  return Status::ok();
}

class IDroneJellyBackend {
 public:
  virtual ~IDroneJellyBackend() = default;

  virtual Status setup(const DroneJellyConfig& config) = 0;
  virtual Status startGfskNoise(const DroneJellyConfig& config) = 0;
  virtual Status startCwCarrier(const DroneJellyConfig& config) = 0;
  virtual Status stop() = 0;
  virtual Status cleanup() = 0;
  virtual DroneJellyStatus status() const = 0;
};

// Reference backend that tracks state without touching a radio.
class SimulatedDroneJellyBackend final : public IDroneJellyBackend {
 public:
  Status setup(const DroneJellyConfig&) override {
    status_.setUp = true;
    status_.stats.setupRuns += 1;
    return Status::ok();
  }

  Status startGfskNoise(const DroneJellyConfig&) override {
    status_.active = true;
    status_.stats.gfskNoiseActive = true;
    return Status::ok();
  }

  Status startCwCarrier(const DroneJellyConfig&) override {
    status_.active = true;
    status_.stats.cwCarrierActive = true;
    return Status::ok();
  }

  Status stop() override {
    status_.active = false;
    status_.stats.gfskNoiseActive = false;
    status_.stats.cwCarrierActive = false;
    return Status::ok();
  }

  Status cleanup() override {
    status_ = DroneJellyStatus{};
    return Status::ok();
  }

  DroneJellyStatus status() const override { return status_; }

 private:
  DroneJellyStatus status_{};
};

class DroneJelly final {
 public:
  DroneJelly(IDroneJellyBackend* backend, OffensiveGuard* guard, ILogSink* log,
             IAlertSink* alerts, IClock* clock)
      : backend_(backend), guard_(guard), log_(log), alerts_(alerts), clock_(clock) {}

  Status start(const DroneJellyConfig& config, const GuardToken& token) {
    if (backend_ == nullptr) {
      return fail(ErrorCode::NotReady, "no drone jelly backend");
    }
    if (active_) {
      return fail(ErrorCode::Busy, "drone jelly already active");
    }
    if (auto valid = validateDroneJellyConfig(config); !valid.isOk()) {
      return fail(valid.error.code, valid.error.detail);
    }
    if (config.mode != DroneJellyMode::Focus && config.bandChannels.empty()) {
      // [INFERRED] Band/Barrage use the caller's channel set when supplied;
      // an empty set is left to the backend default.
      logLine("drone jelly band mode using backend default channels");
    }
    if (auto authorized = requireGuard(token); !authorized.isOk()) {
      return authorized;
    }

    auto status = backend_->setup(config);
    if (!status.isOk()) {
      return fault(status);
    }
    if (config.gfskNoise) {
      status = backend_->startGfskNoise(config);
      if (!status.isOk()) {
        (void)backend_->cleanup();
        return fault(status);
      }
    }
    if (config.cwCarrier) {
      status = backend_->startCwCarrier(config);
      if (!status.isOk()) {
        (void)backend_->stop();
        (void)backend_->cleanup();
        return fault(status);
      }
    }

    active_ = true;
    stats_.starts += 1;
    stats_.setupRuns += 1;
    publishOffensive(AlertKind::OffensiveStarted, "drone jelly");
    logLine("drone jelly started");
    return Status::ok();
  }

  Status stop() {
    if (backend_ == nullptr || !active_) {
      active_ = false;
      return Status::ok();
    }
    (void)backend_->stop();
    auto status = backend_->cleanup();
    stats_.stops += 1;
    stats_.cleanupRuns += 1;
    active_ = false;
    publishOffensive(AlertKind::OffensiveStopped, "drone jelly");
    logLine("drone jelly stopped");
    return status;
  }

  // Forced teardown; always stops TX before cleanup. [INFERRED] safety path.
  Status abort() {
    if (backend_ == nullptr) {
      active_ = false;
      return Status::ok();
    }
    (void)backend_->stop();
    auto status = backend_->cleanup();
    stats_.stops += 1;
    stats_.cleanupRuns += 1;
    active_ = false;
    publishOffensive(AlertKind::OffensiveStopped, "drone jelly");
    logLine("drone jelly aborted");
    return status;
  }

  bool active() const noexcept { return active_; }

  DroneJellyStatus status() const {
    DroneJellyStatus out;
    if (backend_ != nullptr) {
      out = backend_->status();
    }
    out.active = active_;
    out.stats = stats_;
    if (active_ && backend_ != nullptr) {
      const auto backend_status = backend_->status();
      out.stats.gfskNoiseActive = backend_status.stats.gfskNoiseActive;
      out.stats.cwCarrierActive = backend_status.stats.cwCarrierActive;
      out.isPVariant = backend_status.isPVariant;
    }
    return out;
  }

 private:
  Status requireGuard(const GuardToken& token) {
    if (guard_ == nullptr) {
      return fail(ErrorCode::GuardDenied, "no offensive guard attached");
    }
    SystemClock fallback;
    const IClock& clock = (clock_ != nullptr) ? *clock_ : fallback;
    const auto decision =
        guard_->authorize(token, OffensiveCapability::DroneJelly, clock);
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
      alert.subject = "drone-jelly";
      alert.detail = status.error.detail;
      if (clock_ != nullptr) {
        alert.at = clock_->nowUtc();
      }
      alerts_->publish(alert);
    }
    logLine("drone jelly fault: " + status.error.detail);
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

  IDroneJellyBackend* backend_{nullptr};
  OffensiveGuard* guard_{nullptr};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};
  bool active_{false};
  DroneJellyStats stats_{};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
