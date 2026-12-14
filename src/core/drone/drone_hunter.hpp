// Drone Hunter umbrella.
//
// Evidence: the Drone menu contains "Drone Detect" (0x120b7), "RID Spoof"
// (0x120c4), "Drone Jelly" (0x120ce), and "Drone Deauth" (0x120da). The
// individual workflows are separate modules; this class provides one
// mutually-exclusive mode machine and a single status snapshot.
//
// RF and offensive behavior remain in injected backends. No pin, register,
// channel, timing, or payload value is invented here.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/config.hpp"
#include "core/common/guard.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/drone/drone_deauth.hpp"
#include "core/drone/drone_detect.hpp"
#include "core/drone/drone_jelly.hpp"
#include "core/drone/drone_rid.hpp"
#include "core/drone/drone_types.hpp"
#include "core/drone/rf_hooks.hpp"

namespace figlicious::core {

enum class DroneHunterMode : std::uint8_t {
  Idle = 0,
  Detect,
  Deauth,
  Jelly,
  RidSpoof,
  Fault,
};

inline std::string_view toString(DroneHunterMode mode) noexcept {
  switch (mode) {
    case DroneHunterMode::Idle:
      return "idle";
    case DroneHunterMode::Detect:
      return "detect";
    case DroneHunterMode::Deauth:
      return "deauth";
    case DroneHunterMode::Jelly:
      return "jelly";
    case DroneHunterMode::RidSpoof:
      return "rid-spoof";
    case DroneHunterMode::Fault:
      return "fault";
  }
  return "unknown";
}

struct DroneHunterStatus {
  DroneHunterMode mode{DroneHunterMode::Idle};
  DroneDetectStats detect{};
  DroneDeauthStats deauth{};
  DroneJellyStats jelly{};
  RidSpoofStats rid{};
  RfStatus rf{};
  std::optional<Error> lastError{};
};

class DroneHunter final {
 public:
  DroneHunter(IRfBackend* rf, IDroneDeauthBackend* deauthBackend,
              IDroneJellyBackend* jellyBackend, IRidSpoofBackend* ridBackend,
              OffensiveGuard* guard, ILogSink* log, IAlertSink* alerts,
              IClock* clock)
      : rf_(rf),
        detector_(DroneDetectorConfig{}, log, alerts, clock),
        deauther_(deauthBackend, guard, log, alerts, clock),
        jelly_(jellyBackend, guard, log, alerts, clock),
        ridSpoofer_(ridBackend, guard, log, alerts, clock),
        log_(log),
        clock_(clock) {}

  // Optional: board pins are passed through to the RF backend only.
  void setBoardConfig(BoardConfig board) { board_ = std::move(board); }

  // CC1101 PA module toggle. Evidence: "[CC1101] PA module enabled -
  // TX_EN/RX_EN pins active" (0x117ec) and "disabled - standard mode"
  // (0x11821). This is a settings-level hardware control, not a transmission;
  // actual RF TX still requires the Drone Jelly guard path.
  Status setPaEnabled(bool enabled) {
    if (rf_ == nullptr) {
      return fail(ErrorCode::NotReady, "no RF backend attached");
    }
    auto status = rf_->setPaEnabled(enabled);
    if (!status.isOk()) {
      lastError_ = status.error;
    }
    return status;
  }

  RfStatus rfStatus() const {
    if (rf_ == nullptr) {
      return RfStatus{};
    }
    return rf_->status();
  }

  // NRF24 presence hook. False when no backend is attached or the backend
  // cannot confirm the chip; never inferred from a pin value.
  bool nrf24Present() const {
    return rf_ != nullptr && rf_->present();
  }

  // Teardown RF output and restore the CC1101 PA pins low. Evidence:
  // "[WARDRIVING] PA module pins restored to OUTPUT LOW" (0x62390). Pin
  // mapping stays in the backend.
  Status shutdownRf() {
    if (rf_ == nullptr) {
      return Status::ok();
    }
    (void)rf_->stopRx();
    (void)rf_->stopTx();
    (void)rf_->setPaEnabled(false);
    return rf_->restorePaPinsLow();
  }

  DroneDetector& detector() noexcept { return detector_; }
  const DroneDetector& detector() const noexcept { return detector_; }

  const std::vector<DroneSighting>& sightings() const noexcept {
    return detector_.sightings();
  }

  DroneDeauther& deauther() noexcept { return deauther_; }
  DroneJelly& jelly() noexcept { return jelly_; }
  DroneRidSpoofer& ridSpoofer() noexcept { return ridSpoofer_; }

  void setSightingSink(DroneSightingSink sink) {
    detector_.setSightingSink(std::move(sink));
  }

  void setSightingUpdateSink(DroneSightingSink sink) {
    detector_.setSightingUpdateSink(std::move(sink));
  }

  DroneHunterMode mode() const noexcept { return mode_; }

  Status startDetect(const DroneDetectorConfig& config) {
    if (auto idle = requireIdle("Drone Detect"); !idle.isOk()) {
      return idle;
    }

    // Validate and start detection before touching RF so an invalid config
    // cannot leave the radio initialized or receiving.
    detector_.setConfig(config);
    auto status = detector_.start();
    if (!status.isOk()) {
      return status;
    }

    if (rf_ != nullptr) {
      auto rfStatus = rf_->init(board_);
      if (!rfStatus.isOk()) {
        // Evidence: the slices log NRF24/BLE init failures while the screen
        // still runs. RF is therefore a degraded path, not a hard failure.
        logLine("Drone Detect RF init degraded: " + rfStatus.error.detail);
      } else if (config.useNrf24Presence && config.nrf24Channel != 0) {
        (void)rf_->startRx(config.nrf24Channel);
      }
    }

    mode_ = DroneHunterMode::Detect;
    logLine("Drone Hunter mode: Detect");
    return Status::ok();
  }

  Status stopDetect() {
    if (mode_ != DroneHunterMode::Detect) {
      return Status::ok();
    }
    auto status = detector_.stop();
    (void)shutdownRf();
    mode_ = DroneHunterMode::Idle;
    logLine("Drone Hunter mode: Idle");
    return status;
  }

  Status startDeauth(const DroneDeauthConfig& config, const GuardToken& token) {
    if (auto idle = requireIdle("Drone Deauth"); !idle.isOk()) {
      return idle;
    }
    auto status = deauther_.start(config, token);
    if (!status.isOk()) {
      return status;
    }
    mode_ = DroneHunterMode::Deauth;
    logLine("Drone Hunter mode: Deauth");
    return Status::ok();
  }

  Status stopDeauth() {
    if (mode_ != DroneHunterMode::Deauth) {
      return Status::ok();
    }
    auto status = deauther_.stop();
    mode_ = DroneHunterMode::Idle;
    logLine("Drone Hunter mode: Idle");
    return status;
  }

  Status startJelly(const DroneJellyConfig& config, const GuardToken& token) {
    if (auto idle = requireIdle("Drone Jelly"); !idle.isOk()) {
      return idle;
    }
    auto status = jelly_.start(config, token);
    if (!status.isOk()) {
      return status;
    }
    mode_ = DroneHunterMode::Jelly;
    logLine("Drone Hunter mode: Jelly");
    return Status::ok();
  }

  Status stopJelly() {
    if (mode_ != DroneHunterMode::Jelly) {
      return Status::ok();
    }
    auto status = jelly_.stop();
    (void)shutdownRf();
    mode_ = DroneHunterMode::Idle;
    logLine("Drone Hunter mode: Idle");
    return status;
  }

  Status startRidSpoof(const RidSpoofConfig& config, const GuardToken& token) {
    if (auto idle = requireIdle("RID Spoof"); !idle.isOk()) {
      return idle;
    }
    auto status = ridSpoofer_.start(config, token);
    if (!status.isOk()) {
      return status;
    }
    mode_ = DroneHunterMode::RidSpoof;
    logLine("Drone Hunter mode: RID Spoof");
    return Status::ok();
  }

  Status stopRidSpoof() {
    if (mode_ != DroneHunterMode::RidSpoof) {
      return Status::ok();
    }
    auto status = ridSpoofer_.stop();
    mode_ = DroneHunterMode::Idle;
    logLine("Drone Hunter mode: Idle");
    return status;
  }

  Status stop() {
    switch (mode_) {
      case DroneHunterMode::Detect:
        return stopDetect();
      case DroneHunterMode::Deauth:
        return stopDeauth();
      case DroneHunterMode::Jelly:
        return stopJelly();
      case DroneHunterMode::RidSpoof:
        return stopRidSpoof();
      case DroneHunterMode::Idle:
        return Status::ok();
      case DroneHunterMode::Fault:
        mode_ = DroneHunterMode::Idle;
        (void)shutdownRf();
        return Status::ok();
    }
    return Status::ok();
  }

  // Forced teardown for every active workflow, plus RF output shutdown and PA
  // restore-low. It never refuses because of the current mode. [INFERRED]
  Status abort() {
    Status status = Status::ok();
    switch (mode_) {
      case DroneHunterMode::Detect:
        status = detector_.stop();
        break;
      case DroneHunterMode::Deauth:
        status = deauther_.abort();
        break;
      case DroneHunterMode::Jelly:
        status = jelly_.abort();
        break;
      case DroneHunterMode::RidSpoof:
        status = ridSpoofer_.abort();
        break;
      case DroneHunterMode::Idle:
      case DroneHunterMode::Fault:
        status = Status::ok();
        break;
    }
    (void)shutdownRf();
    mode_ = DroneHunterMode::Idle;
    logLine("Drone Hunter aborted");
    return status;
  }

  Status fault(std::string detail) {
    (void)abort();
    lastError_ = Error{ErrorCode::Unknown, detail};
    mode_ = DroneHunterMode::Fault;
    logLine("Drone Hunter fault: " + detail);
    return Status::fail(ErrorCode::Unknown, std::move(detail));
  }

  Status recover() {
    if (mode_ != DroneHunterMode::Fault) {
      return fail(ErrorCode::NotReady, "drone hunter is not in fault");
    }
    mode_ = DroneHunterMode::Idle;
    lastError_.reset();
    logLine("Drone Hunter recovered");
    return Status::ok();
  }

  // Input plumbing. Only the active mode consumes the input.
  void observeWifiAp(const WifiApObservation& ap) {
    if (mode_ == DroneHunterMode::Detect) {
      detector_.observeWifiAp(ap);
    }
  }

  void observeBle(const BleObservation& device) {
    if (mode_ == DroneHunterMode::Detect) {
      detector_.observeBle(device);
    }
  }

  void observeNrf24Frame(const Nrf24Frame& frame) {
    if (mode_ == DroneHunterMode::Detect) {
      detector_.observeNrf24Frame(frame);
    }
  }

  void onBleDrain(std::uint64_t count) {
    if (mode_ == DroneHunterMode::Detect) {
      detector_.onBleDrain(count);
    }
  }

  void observeRemoteId(const DroneRidPayload& payload, MacAddress address,
                       std::int8_t rssiDbm, std::uint8_t channel,
                       DroneDetectionSource source, SystemTime at) {
    if (mode_ == DroneHunterMode::Detect) {
      detector_.observeRemoteId(payload, address, rssiDbm, channel, source, at);
    }
  }

  DroneHunterStatus status() const {
    DroneHunterStatus out;
    out.mode = mode_;
    out.detect = detector_.stats();
    out.deauth = deauther_.status().stats;
    out.jelly = jelly_.status().stats;
    out.rid = ridSpoofer_.status().stats;
    if (rf_ != nullptr) {
      out.rf = rf_->status();
    }
    out.lastError = lastError_;
    return out;
  }

 private:
  Status requireIdle(const char* requested) {
    if (mode_ != DroneHunterMode::Idle) {
      return fail(ErrorCode::Busy,
                  std::string("drone hunter busy; cannot start ") + requested);
    }
    return Status::ok();
  }

  Status fail(ErrorCode code, std::string detail) {
    lastError_ = Error{code, detail};
    logLine(detail);
    return Status::fail(code, std::move(detail));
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

  IRfBackend* rf_{nullptr};
  BoardConfig board_{};
  DroneDetector detector_{};
  DroneDeauther deauther_;
  DroneJelly jelly_;
  DroneRidSpoofer ridSpoofer_;
  ILogSink* log_{nullptr};
  IClock* clock_{nullptr};
  DroneHunterMode mode_{DroneHunterMode::Idle};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
