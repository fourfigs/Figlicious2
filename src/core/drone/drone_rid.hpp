// Drone RID spoof workflow (offensive, guard-gated).
//
// Evidence:
//   0x120c4 "RID Spoof"; 0x130a8 "DroneRID"
//   0x5939d "[RID-SPOOF] rsInitWifi: WiFi.mode(OFF)"
//   0x593c4 "[RID-SPOOF] rsInitWifi: esp_wifi_stop + deinit"
//   0x593f3 "[RID-SPOOF] rsInitWifi: init + APSTA + start"
//   0x59420 "[RID-SPOOF] init=%d mode=%d start=%d"
//   0x59463 "[RID-SPOOF] radioTask: init complete, idle until START"
//   0x5949a "RID-%s"
//   0x594a1 "[RID-SPOOF] rsTeardownBle (soft: stop adv, leave shared host up)"
//   0x594e2 "[RID-SPOOF] rsTeardownWifi"
//   0x59518 "[RID-SPOOF] cleanup complete"
//   0x59591 "[RID-SPOOF] heap fragmented - drone cap degraded to %u of %u
//             (module still opens)"
//   0x595e4 "RID SPOOF"; 0x595f7 "[RID-SPOOF] setup complete"
//   0x59612 "[RID-SPOOF] calloc failed"; 0x577d3 "RID Fail"
//
// The Remote ID payload format is [UNKNOWN]; payloads are caller-supplied.
// Wi-Fi APSTA and BLE advertising are evidenced as transports, but no pin,
// channel, or power value is asserted by this header.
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

struct RidSpoofConfig {
  bool advertiseWifi{true};
  bool advertiseBle{true};
  // Evidence "RID-%s" shows a prefix is used; the exact suffix/format is
  // [UNKNOWN] and supplied by the caller.
  std::string wifiSsidPrefix{"RID"};
  MacAddress wifiBssid{};
  std::uint8_t wifiChannel{0};
  std::string bleName{};
  std::vector<std::uint8_t> blePayload{};
  // [UNKNOWN] Remote ID wire payload.
  std::vector<std::uint8_t> ridPayload{};
  Milliseconds interval{0};
  // Evidence "[RID-SPOOF] rsInitWifi: init + APSTA + start" implies an APSTA
  // setup. The station credentials are caller-supplied and absent here.
  bool maintainStaLink{false};
};

struct RidSpoofStats {
  std::uint64_t starts{0};
  std::uint64_t stops{0};
  std::uint64_t bleTeardowns{0};
  std::uint64_t wifiTeardowns{0};
  std::uint64_t cleanupRuns{0};
  // Evidence: heap-fragmentation degradation path (0x59591).
  std::uint32_t degradedCap{0};
  std::uint32_t requestedCap{0};
  bool degraded{false};
};

struct RidSpoofStatus {
  bool prepared{false};
  bool active{false};
  bool wifiActive{false};
  bool bleActive{false};
  RidSpoofStats stats{};
};

// [INFERRED] Structural validation. The Remote ID wire format and any APSTA
// credentials are [UNKNOWN]; only caller-supplied bounds are checked.
inline Status validateRidSpoofConfig(const RidSpoofConfig& config) {
  if (!config.advertiseWifi && !config.advertiseBle) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof requires Wi-Fi or BLE advertising");
  }
  if (config.wifiSsidPrefix.size() > kWifiMaxSsidBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof SSID prefix exceeds bound");
  }
  if (config.advertiseWifi && config.wifiSsidPrefix.empty()) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof SSID prefix is empty");
  }
  if (!isValidDroneWifiChannel(config.wifiChannel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof Wi-Fi channel is out of range");
  }
  if (config.bleName.size() > kBleMaxNameBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof BLE name exceeds bound");
  }
  if (config.blePayload.size() > kBleMaxAdvBytes ||
      config.ridPayload.size() > kDroneMaxRawBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof payload exceeds bound");
  }
  if (config.interval < Milliseconds{0}) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "RID spoof interval is negative");
  }
  return Status::ok();
}

class IRidSpoofBackend {
 public:
  virtual ~IRidSpoofBackend() = default;

  // Mirrors rsInitWifi: WiFi.mode(OFF) -> stop/deinit -> init/APSTA/start.
  virtual Status init() = 0;
  virtual Status startWifiApsta(const RidSpoofConfig& config) = 0;
  virtual Status startBleAdv(const RidSpoofConfig& config) = 0;
  // Soft teardown: stop advertising but keep the shared host alive.
  virtual Status stopBleAdv() = 0;
  virtual Status stopWifi() = 0;
  virtual Status cleanup() = 0;

  virtual RidSpoofStatus status() const = 0;
};

// Reference backend that tracks state without touching a radio.
class SimulatedRidSpoofBackend final : public IRidSpoofBackend {
 public:
  Status init() override {
    status_.prepared = true;
    return Status::ok();
  }

  Status startWifiApsta(const RidSpoofConfig&) override {
    status_.wifiActive = true;
    status_.active = status_.wifiActive || status_.bleActive;
    return Status::ok();
  }

  Status startBleAdv(const RidSpoofConfig&) override {
    status_.bleActive = true;
    status_.active = status_.wifiActive || status_.bleActive;
    return Status::ok();
  }

  Status stopBleAdv() override {
    status_.bleActive = false;
    status_.active = status_.wifiActive || status_.bleActive;
    status_.stats.bleTeardowns += 1;
    return Status::ok();
  }

  Status stopWifi() override {
    status_.wifiActive = false;
    status_.active = status_.wifiActive || status_.bleActive;
    status_.stats.wifiTeardowns += 1;
    return Status::ok();
  }

  Status cleanup() override {
    status_ = RidSpoofStatus{};
    return Status::ok();
  }

  RidSpoofStatus status() const override { return status_; }

 private:
  RidSpoofStatus status_{};
};

class DroneRidSpoofer final {
 public:
  DroneRidSpoofer(IRidSpoofBackend* backend, OffensiveGuard* guard, ILogSink* log,
                  IAlertSink* alerts, IClock* clock)
      : backend_(backend), guard_(guard), log_(log), alerts_(alerts), clock_(clock) {}

  Status start(const RidSpoofConfig& config, const GuardToken& token) {
    if (backend_ == nullptr) {
      return fail(ErrorCode::NotReady, "no RID spoof backend");
    }
    if (active_) {
      return fail(ErrorCode::Busy, "RID spoof already active");
    }
    if (auto valid = validateRidSpoofConfig(config); !valid.isOk()) {
      return fail(valid.error.code, valid.error.detail);
    }
    if (auto authorized = requireGuard(token); !authorized.isOk()) {
      return authorized;
    }

    auto status = backend_->init();
    if (!status.isOk()) {
      return fault(status);
    }
    if (config.advertiseWifi) {
      status = backend_->startWifiApsta(config);
      if (!status.isOk()) {
        (void)backend_->cleanup();
        return fault(status);
      }
    }
    if (config.advertiseBle) {
      status = backend_->startBleAdv(config);
      if (!status.isOk()) {
        if (config.advertiseWifi) {
          (void)backend_->stopWifi();
        }
        (void)backend_->cleanup();
        return fault(status);
      }
    }

    active_ = true;
    stats_.starts += 1;
    publishOffensive(AlertKind::OffensiveStarted, "drone RID spoof");
    logLine("RID spoof started");
    return Status::ok();
  }

  Status stop() {
    if (backend_ == nullptr || !active_) {
      active_ = false;
      return Status::ok();
    }
    // Observed teardown order: BLE first (soft), then Wi-Fi, then cleanup.
    if (backend_->status().bleActive) {
      (void)backend_->stopBleAdv();
      stats_.bleTeardowns += 1;
    }
    if (backend_->status().wifiActive) {
      (void)backend_->stopWifi();
      stats_.wifiTeardowns += 1;
    }
    auto status = backend_->cleanup();
    stats_.cleanupRuns += 1;
    stats_.stops += 1;
    active_ = false;
    publishOffensive(AlertKind::OffensiveStopped, "drone RID spoof");
    logLine("RID spoof stopped");
    return status;
  }

  // Forced teardown: walks BLE soft-stop, Wi-Fi stop, then cleanup without
  // refusing on state. [INFERRED] safety path.
  Status abort() {
    if (backend_ == nullptr) {
      active_ = false;
      return Status::ok();
    }
    if (backend_->status().bleActive) {
      (void)backend_->stopBleAdv();
      stats_.bleTeardowns += 1;
    }
    if (backend_->status().wifiActive) {
      (void)backend_->stopWifi();
      stats_.wifiTeardowns += 1;
    }
    auto status = backend_->cleanup();
    stats_.cleanupRuns += 1;
    stats_.stops += 1;
    active_ = false;
    publishOffensive(AlertKind::OffensiveStopped, "drone RID spoof");
    logLine("RID spoof aborted");
    return status;
  }

  bool active() const noexcept { return active_; }

  RidSpoofStatus status() const {
    RidSpoofStatus out;
    if (backend_ != nullptr) {
      out = backend_->status();
    }
    out.active = active_;
    out.stats = stats_;
    if (backend_ != nullptr) {
      const auto backend_status = backend_->status();
      out.stats.degraded = backend_status.stats.degraded;
      out.stats.degradedCap = backend_status.stats.degradedCap;
      out.stats.requestedCap = backend_status.stats.requestedCap;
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
        guard_->authorize(token, OffensiveCapability::DroneRidSpoof, clock);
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
    publishAlert(AlertKind::DroneFault, AlertSeverity::Critical,
                 status.error.detail);
    logLine("RID spoof fault: " + status.error.detail);
    return status;
  }

  void publishAlert(AlertKind kind, AlertSeverity severity,
                    const std::string& detail) {
    if (alerts_ == nullptr) {
      return;
    }
    Alert alert;
    alert.kind = kind;
    alert.severity = severity;
    alert.source = LogCategory::Drone;
    alert.subject = "drone-rid-spoof";
    alert.detail = detail;
    if (clock_ != nullptr) {
      alert.at = clock_->nowUtc();
    }
    alerts_->publish(alert);
  }

  void publishOffensive(AlertKind kind, const char* subject) {
    publishAlert(kind, AlertSeverity::Warning, subject);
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

  IRidSpoofBackend* backend_{nullptr};
  OffensiveGuard* guard_{nullptr};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};
  bool active_{false};
  RidSpoofStats stats_{};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
