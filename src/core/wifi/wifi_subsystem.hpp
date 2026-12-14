// Headless Wi-Fi subsystem state/workflow.
//
// Modes evidenced by the slices: WiFi Scanner (0x123f3), Station Scanner
// (0x12400), Beacon Spammer (0x123c8, including NUKE), WiFi Deauther
// (0x123d7), WiFi Guardian (0x121cb). The guardian's detection rules are NOT
// described by the slices, so this class exposes a hook and performs no
// invented classification.
//
// Menu context for "WiFi Guardian": its siblings are "Flock You" (0x121c1),
// "SubGHz Sentinel" (0x121d9), "2.4GHz Watchdog" (0x121e9), and "Full
// Spectrum" (0x121f9). They are separate menu entries, not guardian
// internals, so this core does not merge them or claim their behavior.
//
// Adjacent Wi-Fi menu entries "Probe Sniffer" (0x123e5), "Auth Flood"
// (0x12410), and "Jam Detect" (0x12420) are [UNKNOWN] in these slices and are
// not modeled. Probe input is still exposed generically for guardian use.
#pragma once

#include <cstdint>
#include <functional>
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
#include "core/wifi/wifi_radio.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

enum class WifiMode : std::uint8_t {
  Idle = 0,
  Scanner,
  StationScanner,
  BeaconSpammer,
  Deauther,
  Guardian,
  Fault,
};

inline std::string_view toString(WifiMode mode) noexcept {
  switch (mode) {
    case WifiMode::Idle:
      return "idle";
    case WifiMode::Scanner:
      return "scanner";
    case WifiMode::StationScanner:
      return "station-scanner";
    case WifiMode::BeaconSpammer:
      return "beacon-spammer";
    case WifiMode::Deauther:
      return "deauther";
    case WifiMode::Guardian:
      return "guardian";
    case WifiMode::Fault:
      return "fault";
  }
  return "unknown";
}

struct WifiScannerStats {
  std::uint64_t scans{0};
  std::uint64_t apsSeen{0};
  std::uint64_t dropped{0};
};

struct WifiStationStats {
  std::uint64_t stationsSeen{0};
  std::uint64_t dropped{0};
};

struct WifiProbeStats {
  std::uint64_t probesSeen{0};
  std::uint64_t dropped{0};
};

struct WifiFrameStats {
  std::uint64_t frames{0};
  std::uint64_t dropped{0};
  std::uint64_t tx{0};
};

struct WifiBeaconSpamStats {
  std::uint64_t tx{0};
  std::uint64_t restarts{0};
};

struct WifiDeauthStats {
  std::uint64_t sent{0};
  std::uint64_t ok{0};
  std::uint64_t failed{0};
  std::uint64_t restarts{0};
};

struct WifiGuardianStats {
  std::uint64_t events{0};
  std::uint64_t deauthEvents{0};
};

struct WifiSubsystemStatus {
  bool started{false};
  WifiMode mode{WifiMode::Idle};
  WifiScannerStats scanner{};
  WifiStationStats station{};
  WifiProbeStats probe{};
  WifiFrameStats frames{};
  WifiBeaconSpamStats beaconSpam{};
  WifiDeauthStats deauth{};
  WifiGuardianStats guardian{};
  WifiRadioStatus radio{};
  std::optional<Error> lastError{};
};

enum class GuardianEventKind : std::uint8_t {
  ApSeen = 0,
  StationSeen,
  ProbeSeen,
  DeauthSeen,
  FrameSeen,
};

struct GuardianEvent {
  GuardianEventKind kind{GuardianEventKind::ApSeen};
  SystemTime at{};
  std::optional<WifiApObservation> ap{};
  std::optional<WifiStationObservation> station{};
  std::optional<WifiProbeObservation> probe{};
  std::optional<WifiDeauthEvent> deauth{};
  std::optional<WifiFrame> frame{};
};

using GuardianEventSink = std::function<void(const GuardianEvent&)>;
using WifiApSink = std::function<void(const WifiApObservation&)>;
using WifiStationSink = std::function<void(const WifiStationObservation&)>;
using WifiProbeSink = std::function<void(const WifiProbeObservation&)>;
using WifiFrameSink = std::function<void(const WifiFrame&)>;
using WifiTxSink = std::function<void(const WifiTxEvent&)>;

class WifiSubsystem final {
 public:
  WifiSubsystem(IWifiRadio* radio, OffensiveGuard* guard, ILogSink* log,
                IAlertSink* alerts, IClock* clock)
      : radio_(radio), guard_(guard), log_(log), alerts_(alerts), clock_(clock) {}

  void setApSink(WifiApSink sink) { apSink_ = std::move(sink); }
  void setStationSink(WifiStationSink sink) { stationSink_ = std::move(sink); }
  void setProbeSink(WifiProbeSink sink) { probeSink_ = std::move(sink); }
  void setFrameSink(WifiFrameSink sink) { frameSink_ = std::move(sink); }
  void setTxSink(WifiTxSink sink) { txSink_ = std::move(sink); }

  Status start(const RadioInitPolicy& initPolicy) {
    if (radio_ == nullptr) {
      return fail(ErrorCode::NotReady, "no Wi-Fi radio backend");
    }
    if (started_) {
      return fail(ErrorCode::Busy, "Wi-Fi subsystem already started");
    }
    initPolicy_ = initPolicy;
    auto status = radio_->init(initPolicy_);
    if (!status.isOk()) {
      mode_ = WifiMode::Fault;
      lastError_ = status.error;
      return status;
    }
    status = radio_->start();
    if (!status.isOk()) {
      mode_ = WifiMode::Fault;
      lastError_ = status.error;
      return status;
    }
    installCallbacks();
    started_ = true;
    mode_ = WifiMode::Idle;
    logLine("Wi-Fi subsystem started");
    return Status::ok();
  }

  Status stop() {
    if (!started_ || radio_ == nullptr) {
      clearCallbacks();
      if (radio_ != nullptr) {
        (void)radio_->stop();
      }
      started_ = false;
      mode_ = WifiMode::Idle;
      return Status::ok();
    }
    (void)stopAll();
    clearCallbacks();
    auto status = radio_->stop();
    started_ = false;
    mode_ = WifiMode::Idle;
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    logLine("Wi-Fi subsystem stopped");
    return Status::ok();
  }

  // Recover from a radio fault. The stored init policy is replayed; this never
  // silently resumes an offensive mode.
  Status recover() {
    if (radio_ == nullptr) {
      return fail(ErrorCode::NotReady, "no Wi-Fi radio backend");
    }
    if (mode_ != WifiMode::Fault) {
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
    mode_ = WifiMode::Idle;
    lastError_.reset();
    logLine("Wi-Fi subsystem recovered");
    return Status::ok();
  }

  Status startScanner(const WifiScanRequest& request) {
    if (auto ready = readyForMode(WifiMode::Scanner); !ready.isOk()) {
      return ready;
    }
    if (auto valid = validateScanRequest(request); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startScan(request);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = WifiMode::Scanner;
    scanner_.scans += 1;
    logLine("Wi-Fi scanner started");
    return Status::ok();
  }

  Status stopScanner() {
    if (mode_ != WifiMode::Scanner) {
      return Status::ok();
    }
    auto status = radio_->stopScan();
    mode_ = WifiMode::Idle;
    logLine("Wi-Fi scanner stopped");
    return status;
  }

  Status startStationScanner(const WifiStationScanConfig& config) {
    if (auto ready = readyForMode(WifiMode::StationScanner); !ready.isOk()) {
      return ready;
    }
    if (auto valid = validateStationScanConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startStationScan(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = WifiMode::StationScanner;
    logLine("Wi-Fi station scanner started (management+data)");
    return Status::ok();
  }

  Status stopStationScanner() {
    if (mode_ != WifiMode::StationScanner) {
      return Status::ok();
    }
    auto status = radio_->stopStationScan();
    mode_ = WifiMode::Idle;
    logLine("Wi-Fi station scanner stopped");
    return status;
  }

  Status startBeaconSpam(const BeaconSpamConfig& config,
                         const GuardToken& token) {
    if (auto ready = readyForMode(WifiMode::BeaconSpammer); !ready.isOk()) {
      return ready;
    }
    if (auto authorized =
            requireGuard(token, OffensiveCapability::WifiBeaconSpam);
        !authorized.isOk()) {
      return authorized;
    }
    if (auto valid = validateBeaconSpamConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startBeaconSpam(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = WifiMode::BeaconSpammer;
    publishOffensive(AlertKind::OffensiveStarted, "Wi-Fi beacon spam");
    logLine("Wi-Fi beacon spam started");
    return Status::ok();
  }

  Status stopBeaconSpam() {
    if (mode_ != WifiMode::BeaconSpammer) {
      return Status::ok();
    }
    auto status = radio_->stopBeaconSpam();
    mode_ = WifiMode::Idle;
    publishOffensive(AlertKind::OffensiveStopped, "Wi-Fi beacon spam");
    logLine("Wi-Fi beacon spam stopped");
    return status;
  }

  Status startDeauther(const WifiDeauthConfig& config,
                       const GuardToken& token) {
    if (auto ready = readyForMode(WifiMode::Deauther); !ready.isOk()) {
      return ready;
    }
    if (auto authorized =
            requireGuard(token, OffensiveCapability::WifiDeauth);
        !authorized.isOk()) {
      return authorized;
    }
    if (auto valid = validateDeauthConfig(config); !valid.isOk()) {
      return valid;
    }
    auto status = radio_->startDeauth(config);
    if (!status.isOk()) {
      return fault(status);
    }
    mode_ = WifiMode::Deauther;
    publishOffensive(AlertKind::OffensiveStarted, "Wi-Fi deauther");
    logLine("Wi-Fi deauther started");
    return Status::ok();
  }

  Status stopDeauther() {
    if (mode_ != WifiMode::Deauther) {
      return Status::ok();
    }
    auto status = radio_->stopDeauth();
    mode_ = WifiMode::Idle;
    publishOffensive(AlertKind::OffensiveStopped, "Wi-Fi deauther");
    logLine("Wi-Fi deauther stopped");
    return status;
  }

  struct GuardianConfig {
    std::vector<std::uint8_t> channels{};
    bool watchProbes{false};
  };

  Status startGuardian(const GuardianConfig& config, GuardianEventSink sink) {
    if (auto ready = readyForMode(WifiMode::Guardian); !ready.isOk()) {
      return ready;
    }
    if (!sink) {
      return fail(ErrorCode::InvalidArgument, "guardian sink is empty");
    }
    if (auto valid = validateWifiChannelList(config.channels, "guardian channel");
        !valid.isOk()) {
      return valid;
    }
    guardianSink_ = std::move(sink);
    if (!config.channels.empty()) {
      WifiScanRequest request;
      request.channels = config.channels;
      auto status = radio_->startScan(request);
      if (!status.isOk()) {
        guardianSink_ = nullptr;
        return fault(status);
      }
    }
    watchProbes_ = config.watchProbes;
    mode_ = WifiMode::Guardian;
    logLine("Wi-Fi guardian workflow started");
    return Status::ok();
  }

  Status stopGuardian() {
    if (mode_ != WifiMode::Guardian) {
      return Status::ok();
    }
    Status status = Status::ok();
    if (radio_ != nullptr) {
      status = radio_->stopScan();
    }
    guardianSink_ = nullptr;
    mode_ = WifiMode::Idle;
    logLine("Wi-Fi guardian workflow stopped");
    return status;
  }

  void onAp(const WifiApObservation& ap) {
    if (!started_ || !validateWifiApObservation(ap).isOk()) {
      scanner_.dropped += 1;
      return;
    }
    scanner_.apsSeen += 1;
    if (apSink_) {
      apSink_(ap);
    }
    if (mode_ == WifiMode::Guardian && guardianSink_) {
      GuardianEvent event;
      event.kind = GuardianEventKind::ApSeen;
      event.at = ap.lastSeen;
      event.ap = ap;
      guardian_.events += 1;
      guardianSink_(event);
    }
  }

  void onStation(const WifiStationObservation& station) {
    if (!started_ || !validateWifiStationObservation(station).isOk()) {
      station_.dropped += 1;
      return;
    }
    station_.stationsSeen += 1;
    if (stationSink_) {
      stationSink_(station);
    }
    if (mode_ == WifiMode::Guardian && guardianSink_) {
      GuardianEvent event;
      event.kind = GuardianEventKind::StationSeen;
      event.at = station.lastSeen;
      event.station = station;
      guardian_.events += 1;
      guardianSink_(event);
    }
  }

  void onProbe(const WifiProbeObservation& probe) {
    if (!started_ || !validateWifiProbeObservation(probe).isOk()) {
      probe_.dropped += 1;
      return;
    }
    probe_.probesSeen += 1;
    if (probeSink_) {
      probeSink_(probe);
    }
    if (mode_ == WifiMode::Guardian && guardianSink_ && watchProbes_) {
      GuardianEvent event;
      event.kind = GuardianEventKind::ProbeSeen;
      event.at = probe.at;
      event.probe = probe;
      guardian_.events += 1;
      guardianSink_(event);
    }
  }

  void onDeauth(const WifiDeauthEvent& deauth) {
    if (!started_ || !validateWifiDeauthEvent(deauth).isOk()) {
      deauth_.failed += 1;
      return;
    }
    if (mode_ == WifiMode::Guardian && guardianSink_) {
      GuardianEvent event;
      event.kind = GuardianEventKind::DeauthSeen;
      event.at = deauth.at;
      event.deauth = deauth;
      guardian_.events += 1;
      guardian_.deauthEvents += 1;
      guardianSink_(event);
    }
  }

  // Raw frame hook. The backend supplies the kind; the core only validates
  // bounds and forwards. No 802.11 decoding is invented here.
  void onFrame(const WifiFrame& frame) {
    if (!started_ || !validateWifiFrame(frame).isOk()) {
      frames_.dropped += 1;
      return;
    }
    frames_.frames += 1;
    if (frameSink_) {
      frameSink_(frame);
    }
    if (mode_ == WifiMode::Guardian && guardianSink_) {
      GuardianEvent event;
      event.kind = GuardianEventKind::FrameSeen;
      event.at = frame.at;
      event.frame = frame;
      guardian_.events += 1;
      guardianSink_(event);
    }
  }

  void onTx(const WifiTxEvent& event) {
    if (!started_ || !validateWifiTxEvent(event).isOk()) {
      frames_.dropped += 1;
      return;
    }
    frames_.tx += 1;
    if (mode_ == WifiMode::BeaconSpammer) {
      beaconSpam_.tx += 1;
    }
    if (txSink_) {
      txSink_(event);
    }
  }

  WifiMode mode() const noexcept { return mode_; }
  bool started() const noexcept { return started_; }

  WifiSubsystemStatus status() const {
    WifiSubsystemStatus out;
    out.started = started_;
    out.mode = mode_;
    out.scanner = scanner_;
    out.station = station_;
    out.probe = probe_;
    out.frames = frames_;
    out.beaconSpam = beaconSpam_;
    out.deauth = deauth_;
    out.guardian = guardian_;
    if (radio_ != nullptr) {
      out.radio = radio_->status();
    }
    out.lastError = lastError_;
    return out;
  }

 private:
  Status validateScanRequest(const WifiScanRequest& request) {
    if (auto valid = validateWifiChannelList(request.channels, "scan channel");
        !valid.isOk()) {
      return valid;
    }
    if (request.perChannelDwell.count() < 0) {
      return fail(ErrorCode::InvalidArgument,
                  "scan dwell time cannot be negative");
    }
    return Status::ok();
  }

  Status validateStationScanConfig(const WifiStationScanConfig& config) {
    if (auto valid =
            validateWifiChannelList(config.channels, "station scan channel");
        !valid.isOk()) {
      return valid;
    }
    if (config.perChannelDwell.count() < 0) {
      return fail(ErrorCode::InvalidArgument,
                  "station scan dwell time cannot be negative");
    }
    return Status::ok();
  }

  Status validateBeaconSpamConfig(const BeaconSpamConfig& config) {
    if (config.entries.empty()) {
      return fail(ErrorCode::InvalidArgument, "beacon spam has no SSID entries");
    }
    if (config.entries.size() > kWifiMaxBeaconEntries) {
      return fail(ErrorCode::InvalidArgument,
                  "beacon spam entry list exceeds bound");
    }
    if (config.interval.count() < 0) {
      return fail(ErrorCode::InvalidArgument,
                  "beacon spam interval cannot be negative");
    }
    if (config.maxInitAttempts == 0) {
      return fail(ErrorCode::InvalidArgument,
                  "beacon spam needs at least one init attempt");
    }
    if (auto valid =
            validateWifiChannelList(config.channels, "beacon spam channel");
        !valid.isOk()) {
      return valid;
    }
    for (const BeaconSpamEntry& entry : config.entries) {
      if (entry.ssid.empty()) {
        return fail(ErrorCode::InvalidArgument,
                    "beacon spam entry has an empty SSID");
      }
      if (!isValidSsid(entry.ssid)) {
        return fail(ErrorCode::InvalidArgument,
                    "beacon spam SSID exceeds 32 octets");
      }
      if (entry.bssid.has_value() && !isUsableWifiAddress(*entry.bssid)) {
        return fail(ErrorCode::InvalidArgument,
                    "beacon spam entry has no usable BSSID");
      }
    }
    return Status::ok();
  }

  Status validateDeauthConfig(const WifiDeauthConfig& config) {
    if (config.targets.empty()) {
      return fail(ErrorCode::InvalidArgument, "deauth has no targets");
    }
    if (config.targets.size() > kWifiMaxDeauthTargets) {
      return fail(ErrorCode::InvalidArgument,
                  "deauth target list exceeds bound");
    }
    if (config.burst > kWifiMaxBurst) {
      return fail(ErrorCode::InvalidArgument, "deauth burst exceeds bound");
    }
    if (config.interval.count() < 0) {
      return fail(ErrorCode::InvalidArgument,
                  "deauth interval cannot be negative");
    }
    if (config.maxInitAttempts == 0) {
      return fail(ErrorCode::InvalidArgument,
                  "deauth needs at least one init attempt");
    }
    if (config.presetName.size() > kWifiMaxPresetNameBytes) {
      return fail(ErrorCode::InvalidArgument,
                  "deauth preset name is too long");
    }
    for (const WifiDeauthTarget& target : config.targets) {
      if (!isUsableWifiAddress(target.bssid)) {
        return fail(ErrorCode::InvalidArgument,
                    "deauth target has no usable BSSID");
      }
      if (target.station.has_value() &&
          !isUsableWifiAddress(*target.station)) {
        return fail(ErrorCode::InvalidArgument,
                    "deauth target has no usable station address");
      }
      if (!isValidWifiChannel(target.channel)) {
        return fail(ErrorCode::InvalidArgument,
                    "deauth target channel is out of range");
      }
    }
    return Status::ok();
  }

  void installCallbacks() {
    radio_->setFrameCallback(
        [this](const WifiFrame& frame) { onFrame(frame); });
    radio_->setTxCallback([this](const WifiTxEvent& event) { onTx(event); });
  }

  void clearCallbacks() {
    if (radio_ != nullptr) {
      radio_->setFrameCallback(nullptr);
      radio_->setTxCallback(nullptr);
    }
  }

  Status readyForMode(WifiMode requested) const {
    if (!started_ || radio_ == nullptr) {
      return Status::fail(ErrorCode::NotReady, "Wi-Fi subsystem not started");
    }
    if (mode_ != WifiMode::Idle) {
      return Status::fail(ErrorCode::Busy, "another Wi-Fi mode is active");
    }
    (void)requested;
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

  Status fault(Status status) {
    mode_ = WifiMode::Fault;
    lastError_ = status.error;
    publishAlert(AlertKind::WifiRadioFault, AlertSeverity::Critical,
                 status.error.detail);
    logLine("Wi-Fi radio fault: " + status.error.detail);
    return status;
  }

  Status fail(ErrorCode code, std::string detail) {
    lastError_ = Error{code, detail};
    logLine(detail);
    return Status::fail(code, std::move(detail));
  }

  Status stopAll() {
    Status first = Status::ok();
    auto record = [&first](Status status) {
      if (first.isOk() && !status.isOk()) {
        first = status;
      }
    };
    switch (mode_) {
      case WifiMode::Scanner:
        record(stopScanner());
        break;
      case WifiMode::StationScanner:
        record(stopStationScanner());
        break;
      case WifiMode::BeaconSpammer:
        record(stopBeaconSpam());
        break;
      case WifiMode::Deauther:
        record(stopDeauther());
        break;
      case WifiMode::Guardian:
        record(stopGuardian());
        break;
      case WifiMode::Idle:
      case WifiMode::Fault:
        break;
    }
    mode_ = WifiMode::Idle;
    return first;
  }

  void publishAlert(AlertKind kind, AlertSeverity severity,
                    const std::string& detail) {
    if (alerts_ == nullptr) {
      return;
    }
    Alert alert;
    alert.kind = kind;
    alert.severity = severity;
    alert.source = LogCategory::Wifi;
    alert.subject = "wifi";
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
    record.category = LogCategory::Wifi;
    record.message = std::move(message);
    if (clock_ != nullptr) {
      record.utc = clock_->nowUtc();
      record.monotonic = clock_->nowMonotonic();
    }
    log_->write(record);
  }

  IWifiRadio* radio_{nullptr};
  OffensiveGuard* guard_{nullptr};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};

  bool started_{false};
  WifiMode mode_{WifiMode::Idle};
  std::optional<Error> lastError_{};
  RadioInitPolicy initPolicy_{};

  WifiScannerStats scanner_{};
  WifiStationStats station_{};
  WifiProbeStats probe_{};
  WifiFrameStats frames_{};
  WifiBeaconSpamStats beaconSpam_{};
  WifiDeauthStats deauth_{};
  WifiGuardianStats guardian_{};

  WifiApSink apSink_{};
  WifiStationSink stationSink_{};
  WifiProbeSink probeSink_{};
  WifiFrameSink frameSink_{};
  WifiTxSink txSink_{};
  GuardianEventSink guardianSink_{};
  bool watchProbes_{false};
};

}  // namespace figlicious::core
