// Headless BLE subsystem state/workflow.
//
// Evidence: BLE scanning, Tracker Scan/AirTag detection, BLE Beacon, BLE
// Spoofer, BLE Predator, and BLE Jammer are all present as menu labels
// (0x1236e, 0x12362, 0x12379, 0x12357). Their lifecycle strings confirm an
// init/ready sequence:
//   [BEACON] Initializing BLE Beacon...       0x3909a
//   [*] BLE Beacon ready                      0x390ef
//   [BLESPOOF] Initializing Multi-Platform BLE Spoofer...  0x398d8
//   [*] BLE Spoofer ready                     0x39941
//   [PREDATOR] Initializing BLE Predator...   0x38893
//   [BLEJAM] Initializing BLE Jammer...       0x39c08
//   [BLEJAM] NRF24 initialized - BLE Jammer ready  0x39cd5
// The custom DB path is /ble_custom.db. Exact payloads, vendor mode IDs, and
// classification rules are NOT in the slices; those remain backend inputs.
//
// Adjacent BLE menu entries "WhisperPair" (0x12386), "Airoha RACE" (0x12392),
// "Lunatic Fringe" (0x1239e), "SkeletonKey" (0x123ad), and "Packet Monitor"
// (0x123b9) are [UNKNOWN] in these slices and are not modeled.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/ble/ble_custom_db.hpp"
#include "core/ble/ble_radio.hpp"
#include "core/ble/ble_types.hpp"
#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/guard.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"

namespace figlicious::core {

enum class BleMode : std::uint8_t {
  Idle = 0,
  Scanner,
  TrackerScan,
  Beacon,
  Spoofer,
  Predator,
  Jammer,
  Fault,
};

inline std::string_view toString(BleMode mode) noexcept {
  switch (mode) {
    case BleMode::Idle:
      return "idle";
    case BleMode::Scanner:
      return "scanner";
    case BleMode::TrackerScan:
      return "tracker-scan";
    case BleMode::Beacon:
      return "beacon";
    case BleMode::Spoofer:
      return "spoofer";
    case BleMode::Predator:
      return "predator";
    case BleMode::Jammer:
      return "jammer";
    case BleMode::Fault:
      return "fault";
  }
  return "unknown";
}

struct BleBeaconStats {
  std::uint64_t tx{0};
};

struct BleSpooferStats {
  std::uint64_t tx{0};
};

struct BlePredatorStats {
  std::uint64_t devicesLured{0};
  std::uint64_t lootFiles{0};
};

struct BleJammerStats {
  std::uint64_t starts{0};
  std::uint64_t stops{0};
};

struct BleAdvStats {
  std::uint64_t advertisements{0};
  std::uint64_t dropped{0};
  std::uint64_t tx{0};
};

struct BleSubsystemStatus {
  bool started{false};
  BleMode mode{BleMode::Idle};
  BleScanStats scan{};
  BleAdvStats adv{};
  BleBeaconStats beacon{};
  BleSpooferStats spoofer{};
  BlePredatorStats predator{};
  BleJammerStats jammer{};
  BleCustomDbInfo database{};
  BleRadioStatus radio{};
  std::optional<Error> lastError{};
};

using BleDeviceSink = std::function<void(const BleObservation&)>;
using BleTxSink = std::function<void(const BleTxEvent&)>;

class BleSubsystem final {
 public:
  BleSubsystem(IBleRadio* radio, IBleCustomDb* database, OffensiveGuard* guard,
               ILogSink* log, IAlertSink* alerts, IClock* clock)
      : radio_(radio),
        database_(database),
        guard_(guard),
        log_(log),
        alerts_(alerts),
        clock_(clock) {}

  void setDeviceSink(BleDeviceSink sink) { deviceSink_ = std::move(sink); }
  void setTxSink(BleTxSink sink) { txSink_ = std::move(sink); }

  Status start(const RadioInitPolicy& initPolicy) {
    if (radio_ == nullptr) {
      return fail(ErrorCode::NotReady, "no BLE radio backend");
    }
    if (started_) {
      return fail(ErrorCode::Busy, "BLE subsystem already started");
    }
    initPolicy_ = initPolicy;
    auto status = radio_->init(initPolicy_);
    if (!status.isOk()) {
      mode_ = BleMode::Fault;
      lastError_ = status.error;
      return status;
    }
    status = radio_->start();
    if (!status.isOk()) {
      mode_ = BleMode::Fault;
      lastError_ = status.error;
      return status;
    }
    installCallbacks();
    started_ = true;
    mode_ = BleMode::Idle;
    logLine("BLE subsystem started");
    return Status::ok();
  }

  Status stop() {
    if (!started_ || radio_ == nullptr) {
      clearCallbacks();
      if (radio_ != nullptr) {
        (void)radio_->stop();
      }
      started_ = false;
      mode_ = BleMode::Idle;
      return Status::ok();
    }
    (void)stopAll();
    clearCallbacks();
    auto status = radio_->stop();
    started_ = false;
    mode_ = BleMode::Idle;
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    logLine("BLE subsystem stopped");
    return Status::ok();
  }

  // Recover from a radio fault without silently resuming an offensive mode.
  Status recover() {
    if (radio_ == nullptr) {
      return fail(ErrorCode::NotReady, "no BLE radio backend");
    }
    if (mode_ != BleMode::Fault) {
      return Status::ok();
    }
    clearCallbacks();
    (void)radio_->stop();
    auto status = radio_->init(initPolicy_);
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    status = radio_->start();
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    installCallbacks();
    started_ = true;
    mode_ = BleMode::Idle;
    lastError_.reset();
    logLine("BLE subsystem recovered");
    return Status::ok();
  }

  Status startScan(const BleScanRequest& request) {
    if (auto ready = readyForMode(); !ready.isOk()) {
      return ready;
    }
    if (auto valid = validateBleScanRequest(request); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startScan(request);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = BleMode::Scanner;
    scan_.scans += 1;
    logLine("BLE scan started");
    return Status::ok();
  }

  Status stopScan() {
    if (mode_ != BleMode::Scanner) {
      return Status::ok();
    }
    auto status = radio_->stopScan();
    mode_ = BleMode::Idle;
    logLine("BLE scan stopped");
    return status;
  }

  // Evidence: "Tracker Scan" (0x12312), "AirTag Detect" (0x1231f), and
  // "Scanning for AirTags" (0x37573, 0x378fe). The BLE menu also lists
  // "Phantom Flood" (0x1232d), "AirTag Replay" (0x1233b), and "AirTag Scream"
  // (0x12349); their behavior is [UNKNOWN] in these slices, so only the scan
  // workflow is modeled. AirTag classification is caller/device-driven.
  Status startTrackerScan(const BleScanRequest& request) {
    if (auto ready = readyForMode(); !ready.isOk()) {
      return ready;
    }
    if (auto valid = validateBleScanRequest(request); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startScan(request);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = BleMode::TrackerScan;
    scan_.scans += 1;
    logLine("BLE tracker scan started");
    return Status::ok();
  }

  Status stopTrackerScan() {
    if (mode_ != BleMode::TrackerScan) {
      return Status::ok();
    }
    auto status = radio_->stopScan();
    mode_ = BleMode::Idle;
    logLine("BLE tracker scan stopped");
    return status;
  }

  Status startBeacon(const BleBeaconConfig& config, const GuardToken& token) {
    if (auto ready = readyForMode(); !ready.isOk()) {
      return ready;
    }
    if (auto authorized =
            requireGuard(token, OffensiveCapability::BleBeaconSpam);
        !authorized.isOk()) {
      return authorized;
    }
    if (auto valid = validateBeaconConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startBeacon(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = BleMode::Beacon;
    publishOffensive(AlertKind::OffensiveStarted, "BLE beacon");
    logLine("BLE beacon started");
    return Status::ok();
  }

  Status stopBeacon() {
    if (mode_ != BleMode::Beacon) {
      return Status::ok();
    }
    auto status = radio_->stopBeacon();
    mode_ = BleMode::Idle;
    publishOffensive(AlertKind::OffensiveStopped, "BLE beacon");
    logLine("BLE beacon stopped");
    return status;
  }

  Status startSpoofer(const BleSpooferConfig& config,
                      const GuardToken& token) {
    if (auto ready = readyForMode(); !ready.isOk()) {
      return ready;
    }
    if (auto authorized = requireGuard(token, OffensiveCapability::BleSpoofer);
        !authorized.isOk()) {
      return authorized;
    }
    if (auto valid = validateSpooferConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startSpoofer(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = BleMode::Spoofer;
    publishOffensive(AlertKind::OffensiveStarted, "BLE spoofer");
    logLine("BLE spoofer started");
    return Status::ok();
  }

  Status stopSpoofer() {
    if (mode_ != BleMode::Spoofer) {
      return Status::ok();
    }
    auto status = radio_->stopSpoofer();
    mode_ = BleMode::Idle;
    publishOffensive(AlertKind::OffensiveStopped, "BLE spoofer");
    logLine("BLE spoofer stopped");
    return status;
  }

  Status startPredator(const BlePredatorConfig& config,
                       const GuardToken& token) {
    if (auto ready = readyForMode(); !ready.isOk()) {
      return ready;
    }
    if (auto authorized = requireGuard(token, OffensiveCapability::BlePredator);
        !authorized.isOk()) {
      return authorized;
    }
    if (auto valid = validatePredatorConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startPredator(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = BleMode::Predator;
    publishOffensive(AlertKind::OffensiveStarted, "BLE predator");
    logLine("BLE predator started");
    return Status::ok();
  }

  Status stopPredator() {
    if (mode_ != BleMode::Predator) {
      return Status::ok();
    }
    auto status = radio_->stopPredator();
    mode_ = BleMode::Idle;
    publishOffensive(AlertKind::OffensiveStopped, "BLE predator");
    logLine("BLE predator stopped");
    return status;
  }

  Status startJammer(const BleJammerConfig& config, const GuardToken& token) {
    if (auto ready = readyForMode(); !ready.isOk()) {
      return ready;
    }
    if (auto authorized = requireGuard(token, OffensiveCapability::BleJammer);
        !authorized.isOk()) {
      return authorized;
    }
    if (auto valid = validateJammerConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startJammer(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = BleMode::Jammer;
    jammer_.starts += 1;
    publishOffensive(AlertKind::OffensiveStarted, "BLE jammer");
    logLine("BLE jammer started");
    return Status::ok();
  }

  Status stopJammer() {
    if (mode_ != BleMode::Jammer) {
      return Status::ok();
    }
    auto status = radio_->stopJammer();
    mode_ = BleMode::Idle;
    jammer_.stops += 1;
    publishOffensive(AlertKind::OffensiveStopped, "BLE jammer");
    logLine("BLE jammer stopped");
    return status;
  }

  void onDevice(const BleObservation& device) {
    if (!started_ || !validateBleObservation(device).isOk()) {
      adv_.dropped += 1;
      return;
    }
    adv_.advertisements += 1;
    scan_.devicesSeen += 1;
    if (deviceSink_) {
      deviceSink_(device);
    }
    if (mode_ == BleMode::Predator) {
      predator_.devicesLured += 1;
    }
  }

  // Advertisement/scan-response callback. Alias of onDevice so backends can
  // use the BLE-native term without a second code path.
  void onAdvertisement(const BleObservation& advertisement) {
    onDevice(advertisement);
  }

  void onTx(const BleTxEvent& event) {
    if (!started_ || !isValidBleAdvData(event.length)) {
      adv_.dropped += 1;
      return;
    }
    if (event.address.has_value() && !isUsableBleAddress(*event.address)) {
      adv_.dropped += 1;
      return;
    }
    adv_.tx += 1;
    if (mode_ == BleMode::Beacon) {
      beacon_.tx += 1;
    } else if (mode_ == BleMode::Spoofer) {
      spoofer_.tx += 1;
    } else if (mode_ == BleMode::Predator) {
      // Predator TX is not counted as a lured device; the slice shows GATT
      // dump/loot counts, not per-frame TX.
    }
    if (txSink_) {
      txSink_(event);
    }
  }

  const IBleCustomDb* database() const noexcept { return database_; }
  BleMode mode() const noexcept { return mode_; }
  bool started() const noexcept { return started_; }

  BleSubsystemStatus status() const {
    BleSubsystemStatus out;
    out.started = started_;
    out.mode = mode_;
    out.scan = scan_;
    out.adv = adv_;
    out.beacon = beacon_;
    out.spoofer = spoofer_;
    out.predator = predator_;
    out.jammer = jammer_;
    if (database_ != nullptr) {
      out.database = database_->info();
    }
    if (radio_ != nullptr) {
      out.radio = radio_->status();
    }
    out.lastError = lastError_;
    return out;
  }

 private:
  Status validateBeaconConfig(const BleBeaconConfig& config) {
    if (!isValidBleAdvData(config.payload.size())) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE beacon payload exceeds bound");
    }
    if (!isValidBleName(config.modeName)) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE beacon mode name exceeds bound");
    }
    if (config.interval.count() < 0) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE beacon interval cannot be negative");
    }
    if (config.address.has_value() &&
        !isUsableBleAddress(*config.address)) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE beacon has no usable address");
    }
    return Status::ok();
  }

  Status validateSpooferConfig(const BleSpooferConfig& config) {
    if (!isValidBleAdvData(config.payload.size())) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE spoofer payload exceeds bound");
    }
    if (!isValidBleName(config.modeName)) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE spoofer mode name exceeds bound");
    }
    if (config.interval.count() < 0) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE spoofer interval cannot be negative");
    }
    if (config.address.has_value() &&
        !isUsableBleAddress(*config.address)) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE spoofer has no usable address");
    }
    return Status::ok();
  }

  Status validatePredatorConfig(const BlePredatorConfig& config) {
    if (!config.passiveScan && !config.gattDump &&
        !config.connectableAdvertising) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE predator has no enabled workflow");
    }
    if (config.lootDir.empty() || config.lootDir.size() > 128) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE predator loot directory is invalid");
    }
    return Status::ok();
  }

  Status validateJammerConfig(const BleJammerConfig& config) {
    if (config.channels.size() > kBleMaxJammerChannels) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE jammer channel list exceeds bound");
    }
    if (config.hops > kBleMaxJammerHops) {
      return fail(ErrorCode::InvalidArgument,
                  "BLE jammer hop count exceeds bound");
    }
    for (const std::uint8_t channel : config.channels) {
      if (channel > kBleJammerMaxChannel) {
        return fail(ErrorCode::InvalidArgument,
                    "BLE jammer channel exceeds NRF24 range");
      }
    }
    return Status::ok();
  }

  void installCallbacks() {
    radio_->setDeviceCallback(
        [this](const BleObservation& device) { onDevice(device); });
    radio_->setTxCallback([this](const BleTxEvent& event) { onTx(event); });
  }

  void clearCallbacks() {
    if (radio_ != nullptr) {
      radio_->setDeviceCallback(nullptr);
      radio_->setTxCallback(nullptr);
    }
  }

  Status readyForMode() const {
    if (!started_ || radio_ == nullptr) {
      return Status::fail(ErrorCode::NotReady, "BLE subsystem not started");
    }
    if (mode_ != BleMode::Idle) {
      return Status::fail(ErrorCode::Busy, "another BLE mode is active");
    }
    return Status::ok();
  }

  Status requireGuard(const GuardToken& token,
                      OffensiveCapability capability) {
    if (guard_ == nullptr) {
      return fail(ErrorCode::GuardDenied, "no offensive guard attached");
    }
    SystemClock fallback;
    const IClock& clock = (clock_ != nullptr) ? *clock_ : fallback;
    const auto decision = guard_->authorize(token, capability, clock);
    if (!decision.allowed) {
      return fail(decision.reason, decision.detail);
    }
    return Status::ok();
  }

  Status stopAll() {
    Status first = Status::ok();
    auto record = [&first](Status status) {
      if (first.isOk() && !status.isOk()) {
        first = status;
      }
    };
    switch (mode_) {
      case BleMode::Scanner:
        record(stopScan());
        break;
      case BleMode::TrackerScan:
        record(stopTrackerScan());
        break;
      case BleMode::Beacon:
        record(stopBeacon());
        break;
      case BleMode::Spoofer:
        record(stopSpoofer());
        break;
      case BleMode::Predator:
        record(stopPredator());
        break;
      case BleMode::Jammer:
        record(stopJammer());
        break;
      case BleMode::Idle:
      case BleMode::Fault:
        break;
    }
    mode_ = BleMode::Idle;
    return first;
  }

  Status fault(Status status) {
    mode_ = BleMode::Fault;
    lastError_ = status.error;
    publishAlert(AlertKind::BleRadioFault, AlertSeverity::Critical,
                 status.error.detail);
    logLine("BLE radio fault: " + status.error.detail);
    return status;
  }

  Status fail(ErrorCode code, std::string detail) {
    lastError_ = Error{code, detail};
    logLine(detail);
    return Status::fail(code, std::move(detail));
  }

  void publishAlert(AlertKind kind, AlertSeverity severity,
                    const std::string& detail) {
    if (alerts_ == nullptr) {
      return;
    }
    Alert alert;
    alert.kind = kind;
    alert.severity = severity;
    alert.source = LogCategory::Ble;
    alert.subject = "ble";
    alert.detail = detail;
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
    record.category = LogCategory::Ble;
    record.message = std::move(message);
    if (clock_ != nullptr) {
      record.utc = clock_->nowUtc();
      record.monotonic = clock_->nowMonotonic();
    }
    log_->write(record);
  }

  IBleRadio* radio_{nullptr};
  IBleCustomDb* database_{nullptr};
  OffensiveGuard* guard_{nullptr};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};

  bool started_{false};
  BleMode mode_{BleMode::Idle};
  std::optional<Error> lastError_{};
  RadioInitPolicy initPolicy_{};

  BleScanStats scan_{};
  BleAdvStats adv_{};
  BleBeaconStats beacon_{};
  BleSpooferStats spoofer_{};
  BlePredatorStats predator_{};
  BleJammerStats jammer_{};
  BleDeviceSink deviceSink_{};
  BleTxSink txSink_{};
};

}  // namespace figlicious::core
