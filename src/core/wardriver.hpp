// Core Wardriver Engine.
//
// Responsibilities:
//   * session lifecycle and counters
//   * GPS fix correlation with an explicit no-fix fallback
//   * Wi-Fi/BLE deduplication and record capture
//   * drone sighting capture
//   * CSV / PCAP / manifest export through injected sinks
//
// Evidence:
//   0x62128 WiGLE-shaped Wi-Fi CSV header (see export.hpp)
//   0x620ad "%s/%s%04d%02d%02d_%02d%02d%02d.csv"
//   0x620de "/wardriving/halehound_overflow.csv"
//   0x61fbf "[WARDRIVING] Session stopped. WiFi networks: %lu"
//   0x621ac "[WARDRIVING] Session started: "
//   0x62088 "[WARDRIVING] seenBSSIDs alloc failed"
//   0x61f80 "[WARDRIVING] SD card initialized OK"
//   0x62390 "[WARDRIVING] PA module pins restored to OUTPUT LOW"
//   0x3dc16 "%s/%s_%d.pcap"
//
// There is NO manifest format in the slices, so manifest output is marked
// [INFERRED]. BLE and drone CSV schemas are not evidenced and are not emitted
// by this engine.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_map>
#include <vector>

#include "core/ble/ble_subsystem.hpp"
#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/common/version.hpp"
#include "core/dedup.hpp"
#include "core/drone/drone_hunter.hpp"
#include "core/drone/drone_types.hpp"
#include "core/export.hpp"
#include "core/gps/gps.hpp"
#include "core/signet/signet.hpp"
#include "core/wifi/wifi_subsystem.hpp"

namespace figlicious::core {

enum class SessionState : std::uint8_t {
  Idle = 0,
  Running,
  Stopped,
  Fault,
};

struct WardriverSessionConfig {
  std::string sessionId{};
  // Evidence: "/wardriving" and the "%s/%s..." filename formats.
  std::string outputDir{"/wardriving"};
  std::string csvPrefix{"wardrive"};
  std::string pcapStem{"wardrive"};
  bool recordBle{true};
  bool recordDrones{true};
  bool recordPcap{true};
  // [INFERRED] In-memory PCAP cap. 0 == unbounded (caller policy); a non-zero
  // value drops further frames instead of growing the buffer without limit.
  std::size_t maxPcapFrames{0};
};

struct WifiRecord {
  WifiApObservation ap{};
  FixAttachment fix{};
  std::uint32_t seenCount{1};
};

struct BleRecord {
  BleObservation device{};
  FixAttachment fix{};
  std::uint32_t seenCount{1};
};

struct DroneRecord {
  DroneSighting sighting{};
  FixAttachment fix{};
  std::uint32_t seenCount{1};
};

struct SessionCounters {
  std::uint64_t wifiAps{0};
  std::uint64_t wifiDuplicates{0};
  std::uint64_t bleDevices{0};
  std::uint64_t bleDuplicates{0};
  std::uint64_t drones{0};
  std::uint64_t noFixRecords{0};
  std::uint64_t droppedNoFix{0};
  std::uint64_t dropped{0};
  std::uint64_t pcapFrames{0};
};

struct WardriverStatus {
  SessionState state{SessionState::Idle};
  WardriverSessionConfig config{};
  SessionCounters counters{};
  GpsStatus gps{};
  std::optional<SystemTime> startedAt{};
  std::optional<SystemTime> stoppedAt{};
  std::optional<Error> lastError{};
};

class WardriverEngine final {
 public:
  explicit WardriverEngine(IClock& clock, ILogSink* log = nullptr,
                           IAlertSink* alerts = nullptr)
      : clock_(clock), log_(log), alerts_(alerts) {}

  // Optional subsystem wiring. The engine consumes raw radio observations
  // and forwards them to these subsystems; it does not install itself as a
  // sink, which avoids feedback loops.
  void setWifiSubsystem(WifiSubsystem* wifi) { wifi_ = wifi; }
  void setBleSubsystem(BleSubsystem* ble) { ble_ = ble; }
  void setSignetSubsystem(SignetSubsystem* signet) { signet_ = signet; }
  void setDroneHunter(DroneHunter* drone) { drone_ = drone; }
  void setExportCoordinator(ExportCoordinator* exporter) { exporter_ = exporter; }

  void setFixPolicy(FixPolicy policy) { correlator_.setPolicy(policy); }
  const FixPolicy& fixPolicy() const noexcept { return correlator_.policy(); }

  void setWifiDedupPolicy(DedupPolicy policy) {
    wifiIndex_ = InMemoryDedupIndex(policy);
  }
  void setBleDedupPolicy(DedupPolicy policy) {
    bleIndex_ = InMemoryDedupIndex(policy);
  }
  void setDroneDedupPolicy(DedupPolicy policy) {
    droneIndex_ = InMemoryDedupIndex(policy);
  }

  Status start(const WardriverSessionConfig& config) {
    if (state_ == SessionState::Running) {
      return fail(ErrorCode::Busy, "wardriving session already running");
    }
    config_ = config;
    if (config_.sessionId.empty()) {
      config_.sessionId = defaultSessionId(clock_.nowUtc());
    }

    wifiRecords_.clear();
    bleRecords_.clear();
    droneRecords_.clear();
    pcapFrames_.clear();
    wifiRecordIndex_.clear();
    bleRecordIndex_.clear();
    droneRecordIndex_.clear();
    wifiIndex_.clear();
    bleIndex_.clear();
    droneIndex_.clear();
    correlator_.reset();
    counters_ = SessionCounters{};
    exportedArtifacts_.clear();
    lastError_.reset();

    startedAt_ = clock_.nowUtc();
    stoppedAt_.reset();
    state_ = SessionState::Running;

    logLine(LogLevel::Info, "Session started: " + config_.sessionId);
    publishAlert(AlertKind::SessionStarted, AlertSeverity::Info,
                 config_.sessionId);
    return Status::ok();
  }

  Status stop() {
    if (state_ != SessionState::Running) {
      state_ = SessionState::Stopped;
      return Status::ok();
    }
    stoppedAt_ = clock_.nowUtc();
    state_ = SessionState::Stopped;
    // Mirrors "[WARDRIVING] Session stopped. WiFi networks: %lu".
    logLine(LogLevel::Info,
            "Session stopped. WiFi networks: " +
                std::to_string(counters_.wifiAps));
    publishAlert(AlertKind::SessionStopped, AlertSeverity::Info,
                 config_.sessionId);
    return Status::ok();
  }

  bool running() const noexcept { return state_ == SessionState::Running; }
  SessionState state() const noexcept { return state_; }

  // --- GPS input -----------------------------------------------------------
  void onGpsFix(const GpsFix& fix) {
    gps_.onFix(fix);
    if (fix.hasCoordinates()) {
      correlator_.onFix(fix);
    } else {
      // A malformed/"no coordinates" fix is a no-fix signal, not a fix.
      correlator_.onNoFix(fix.utc);
    }
  }

  void onGpsNoFix(const GpsNoFixEvent& event) {
    gps_.onNoFix(event);
    correlator_.onNoFix(event.at);
  }

  void onGpsChars(std::uint32_t count) noexcept { gps_.onChars(count); }

  // --- Radio input ---------------------------------------------------------
  Status onWifiAp(const WifiApObservation& ap) {
    if (state_ != SessionState::Running) {
      return fail(ErrorCode::NotReady, "wardriving session is not running");
    }
    if (auto valid = validateWifiApObservation(ap); !valid.isOk()) {
      counters_.dropped += 1;
      lastError_ = valid.error;
      return Status::ok();
    }

    SystemTime at = ap.lastSeen;
    if (at == SystemTime{}) {
      at = clock_.nowUtc();
    }

    WifiApObservation normalized = ap;
    if (normalized.firstSeen == SystemTime{}) {
      normalized.firstSeen = at;
    }
    if (normalized.lastSeen == SystemTime{}) {
      normalized.lastSeen = at;
    }

    const FixAttachment attachment = correlator_.correlate(at);
    if (attachment.status == FixStatus::Dropped) {
      // DropObservation discards the observation before it can allocate a
      // dedup entry or a record. The optional Wi-Fi subsystem still sees it.
      counters_.droppedNoFix += 1;
      counters_.wifiAps = wifiRecords_.size();
      if (wifi_ != nullptr && !forwarding_) {
        ForwardingScope scope(forwarding_);
        wifi_->onAp(normalized);
      }
      return Status::ok();
    }

    const std::string key = wifiBssidKey(normalized.bssid);
    auto dedup = wifiIndex_.observe(key, at, normalized.rssiDbm);
    if (!dedup) {
      counters_.dropped += 1;
      lastError_ = dedup.error();
      return Status::fail(dedup.error().code, dedup.error().detail);
    }
    if (dedup.value().evictedKey.has_value()) {
      dropWifiRecord(*dedup.value().evictedKey);
    }

    if (dedup.value().disposition == DedupDisposition::New) {
      WifiRecord record;
      record.ap = normalized;
      record.fix = attachment;
      record.seenCount = dedup.value().entry.count;
      auto existing = wifiRecordIndex_.find(key);
      const bool slot_exists =
          existing != wifiRecordIndex_.end() &&
          existing->second < wifiRecords_.size();
      if (slot_exists) {
        WifiRecord& target = wifiRecords_[existing->second];
        const SystemTime firstSeen = target.ap.firstSeen;
        const bool was_no_fix = target.fix.status == FixStatus::NoFix;
        const bool is_no_fix = attachment.status == FixStatus::NoFix;
        if (was_no_fix && !is_no_fix && counters_.noFixRecords > 0) {
          counters_.noFixRecords -= 1;
        } else if (!was_no_fix && is_no_fix) {
          counters_.noFixRecords += 1;
        }
        target = std::move(record);
        if (firstSeen != SystemTime{}) {
          target.ap.firstSeen = firstSeen;
        }
      } else {
        if (attachment.status == FixStatus::NoFix) {
          counters_.noFixRecords += 1;
        }
        wifiRecordIndex_.emplace(key, wifiRecords_.size());
        wifiRecords_.push_back(std::move(record));
      }
    } else {
      counters_.wifiDuplicates += 1;
      auto it = wifiRecordIndex_.find(key);
      if (it != wifiRecordIndex_.end() && it->second < wifiRecords_.size()) {
        WifiRecord& existing = wifiRecords_[it->second];
        const SystemTime firstSeen = existing.ap.firstSeen;
        existing.ap = normalized;
        if (firstSeen != SystemTime{}) {
          existing.ap.firstSeen = firstSeen;
        }
        existing.ap.lastSeen = at;
        existing.seenCount = dedup.value().entry.count;
        // Never degrade a captured coordinate to a no-fix marker; only adopt
        // a newer real fix.
        if (attachment.fix.has_value() &&
            attachment.status != FixStatus::Dropped) {
          existing.fix = attachment;
        }
      }
    }

    counters_.wifiAps = wifiRecords_.size();
    if (wifi_ != nullptr && !forwarding_) {
      ForwardingScope scope(forwarding_);
      wifi_->onAp(normalized);
    }
    return Status::ok();
  }

  void onWifiStation(const WifiStationObservation& station) {
    if (state_ != SessionState::Running) {
      return;
    }
    if (wifi_ != nullptr) {
      wifi_->onStation(station);
    }
  }

  void onWifiProbe(const WifiProbeObservation& probe) {
    if (state_ != SessionState::Running) {
      return;
    }
    if (wifi_ != nullptr) {
      wifi_->onProbe(probe);
    }
  }

  Status onBleDevice(const BleObservation& device) {
    if (state_ != SessionState::Running) {
      return fail(ErrorCode::NotReady, "wardriving session is not running");
    }
    if (!config_.recordBle) {
      return Status::ok();
    }
    if (auto valid = validateBleObservation(device); !valid.isOk()) {
      counters_.dropped += 1;
      lastError_ = valid.error;
      return Status::ok();
    }

    const auto keyOpt = bleKeyFor(device);
    if (!keyOpt.has_value()) {
      counters_.dropped += 1;
      return Status::ok();
    }
    const std::string key = *keyOpt;

    SystemTime at = device.lastSeen;
    if (at == SystemTime{}) {
      at = clock_.nowUtc();
    }

    BleObservation normalized = device;
    if (normalized.firstSeen == SystemTime{}) {
      normalized.firstSeen = at;
    }
    if (normalized.lastSeen == SystemTime{}) {
      normalized.lastSeen = at;
    }

    const FixAttachment attachment = correlator_.correlate(at);
    if (attachment.status == FixStatus::Dropped) {
      // DropObservation discards the device before dedup/record allocation.
      counters_.droppedNoFix += 1;
      counters_.bleDevices = bleRecords_.size();
      if (ble_ != nullptr && !forwarding_) {
        ForwardingScope scope(forwarding_);
        ble_->onDevice(normalized);
      }
      return Status::ok();
    }

    auto dedup = bleIndex_.observe(key, at, normalized.rssiDbm);
    if (!dedup) {
      counters_.dropped += 1;
      lastError_ = dedup.error();
      return Status::fail(dedup.error().code, dedup.error().detail);
    }
    if (dedup.value().evictedKey.has_value()) {
      dropBleRecord(*dedup.value().evictedKey);
    }

    if (dedup.value().disposition == DedupDisposition::New) {
      BleRecord record;
      record.device = normalized;
      record.fix = attachment;
      record.seenCount = dedup.value().entry.count;
      auto existing = bleRecordIndex_.find(key);
      const bool slot_exists =
          existing != bleRecordIndex_.end() &&
          existing->second < bleRecords_.size();
      if (slot_exists) {
        BleRecord& target = bleRecords_[existing->second];
        const SystemTime firstSeen = target.device.firstSeen;
        const bool was_no_fix = target.fix.status == FixStatus::NoFix;
        const bool is_no_fix = attachment.status == FixStatus::NoFix;
        if (was_no_fix && !is_no_fix && counters_.noFixRecords > 0) {
          counters_.noFixRecords -= 1;
        } else if (!was_no_fix && is_no_fix) {
          counters_.noFixRecords += 1;
        }
        target = std::move(record);
        if (firstSeen != SystemTime{}) {
          target.device.firstSeen = firstSeen;
        }
      } else {
        if (attachment.status == FixStatus::NoFix) {
          counters_.noFixRecords += 1;
        }
        bleRecordIndex_.emplace(key, bleRecords_.size());
        bleRecords_.push_back(std::move(record));
      }
    } else {
      counters_.bleDuplicates += 1;
      auto it = bleRecordIndex_.find(key);
      if (it != bleRecordIndex_.end() && it->second < bleRecords_.size()) {
        BleRecord& existing = bleRecords_[it->second];
        const SystemTime firstSeen = existing.device.firstSeen;
        existing.device = normalized;
        if (firstSeen != SystemTime{}) {
          existing.device.firstSeen = firstSeen;
        }
        existing.device.lastSeen = at;
        existing.seenCount = dedup.value().entry.count;
        if (attachment.fix.has_value() &&
            attachment.status != FixStatus::Dropped) {
          existing.fix = attachment;
        }
      }
    }

    counters_.bleDevices = bleRecords_.size();
    if (ble_ != nullptr && !forwarding_) {
      ForwardingScope scope(forwarding_);
      ble_->onDevice(normalized);
    }
    return Status::ok();
  }

  void onDroneSighting(const DroneSighting& sighting) {
    if (state_ != SessionState::Running || !config_.recordDrones) {
      return;
    }
    if (auto valid = validateDroneSighting(sighting); !valid.isOk()) {
      counters_.dropped += 1;
      lastError_ = valid.error;
      return;
    }
    const auto keyOpt = droneKeyFor(sighting);
    if (!keyOpt.has_value()) {
      counters_.dropped += 1;
      return;
    }
    const std::string key = *keyOpt;

    SystemTime at = sighting.lastSeen;
    if (at == SystemTime{}) {
      at = clock_.nowUtc();
    }

    const FixAttachment attachment = correlator_.correlate(at);
    if (attachment.status == FixStatus::Dropped) {
      // DropObservation discards the sighting before dedup/record allocation.
      counters_.droppedNoFix += 1;
      return;
    }

    auto dedup = droneIndex_.observe(key, at, sighting.rssiDbm);
    if (!dedup) {
      counters_.dropped += 1;
      lastError_ = dedup.error();
      return;
    }
    if (dedup.value().evictedKey.has_value()) {
      dropDroneRecord(*dedup.value().evictedKey);
    }

    auto existing = droneRecordIndex_.find(key);
    const bool slot_exists =
        existing != droneRecordIndex_.end() &&
        existing->second < droneRecords_.size();
    if (slot_exists) {
      DroneRecord& target = droneRecords_[existing->second];
      const bool was_no_fix = target.fix.status == FixStatus::NoFix;
      const bool is_no_fix = attachment.status == FixStatus::NoFix;
      if (was_no_fix && !is_no_fix && counters_.noFixRecords > 0) {
        counters_.noFixRecords -= 1;
      } else if (!was_no_fix && is_no_fix) {
        counters_.noFixRecords += 1;
      }
      target.sighting = sighting;
      target.sighting.lastSeen = at;
      target.seenCount = dedup.value().entry.count;
      if (attachment.fix.has_value() &&
          attachment.status != FixStatus::Dropped) {
        target.fix = attachment;
      }
    } else {
      if (attachment.status == FixStatus::NoFix) {
        counters_.noFixRecords += 1;
      }
      DroneRecord record;
      record.sighting = sighting;
      record.sighting.lastSeen = at;
      record.fix = attachment;
      record.seenCount = dedup.value().entry.count;
      droneRecordIndex_.emplace(key, droneRecords_.size());
      droneRecords_.push_back(std::move(record));
    }
    counters_.drones = droneRecords_.size();
  }

  void onPcapFrame(const PcapFrame& frame) {
    if (state_ != SessionState::Running || !config_.recordPcap) {
      return;
    }
    if (config_.maxPcapFrames != 0 &&
        pcapFrames_.size() >= config_.maxPcapFrames) {
      counters_.dropped += 1;
      return;
    }
    pcapFrames_.push_back(frame);
    counters_.pcapFrames = pcapFrames_.size();
  }

  // --- Export --------------------------------------------------------------
  ExportArtifact exportCsv(const std::string& path) {
    ExportArtifact artifact;
    artifact.format = ExportFormat::CsvWigle;
    artifact.path = path;
    if (exporter_ == nullptr) {
      artifact.status = Status::fail(ErrorCode::NotReady, "no CSV exporter");
      return artifact;
    }
    artifact = exporter_->exportWifiCsv(path, wifiCsvRows());
    recordArtifact(artifact);
    return artifact;
  }

  // [INFERRED] Rollover is caller policy; the slices only show filename forms.
  ExportReport exportCsvRolling(const std::string& primaryPath,
                                const CsvRolloverPolicy& policy) {
    ExportReport report;
    if (exporter_ == nullptr) {
      ExportArtifact artifact;
      artifact.format = ExportFormat::CsvWigle;
      artifact.path = primaryPath;
      artifact.status = Status::fail(ErrorCode::NotReady, "no CSV exporter");
      report.artifacts.push_back(std::move(artifact));
      return report;
    }
    report = exporter_->exportWifiCsvRolling(primaryPath, wifiCsvRows(), policy);
    for (const auto& artifact : report.artifacts) {
      recordArtifact(artifact);
    }
    return report;
  }

  std::string defaultOverflowCsvPath() const {
    return makeOverflowCsvPath(config_.outputDir, config_.csvPrefix);
  }

  ExportArtifact exportPcap(const std::string& path) {
    ExportArtifact artifact;
    artifact.format = ExportFormat::PcapIeee80211;
    artifact.path = path;
    if (exporter_ == nullptr) {
      artifact.status = Status::fail(ErrorCode::NotReady, "no PCAP exporter");
      return artifact;
    }
    artifact = exporter_->exportPcap(path, pcapFrames_);
    recordArtifact(artifact);
    return artifact;
  }

  ExportArtifact exportManifest(const std::string& path) {
    ExportArtifact artifact;
    artifact.format = ExportFormat::Manifest;
    artifact.path = path;
    if (exporter_ == nullptr) {
      artifact.status = Status::fail(ErrorCode::NotReady, "no manifest exporter");
      return artifact;
    }
    artifact = exporter_->exportManifest(path, buildManifest());
    recordArtifact(artifact);
    return artifact;
  }

  // Filename helpers grounded in the observed formats.
  std::string defaultCsvPath() const {
    const SystemTime at = startedAt_.value_or(clock_.nowUtc());
    return makeWardriveCsvPath(config_.outputDir, config_.csvPrefix, at);
  }

  std::string defaultPcapPath(std::uint32_t index = 0) const {
    return makePcapPath(config_.outputDir, config_.pcapStem, index);
  }

  Manifest buildManifest() const {
    Manifest manifest;
    manifest.sessionId = config_.sessionId;
    manifest.startedAt = startedAt_.value_or(SystemTime{});
    manifest.stoppedAt = stoppedAt_;
    if (startedAt_.has_value()) {
      const SystemTime end = stoppedAt_.value_or(clock_.nowUtc());
      if (end >= *startedAt_) {
        manifest.durationSeconds = static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::seconds>(end - *startedAt_)
                .count());
      }
    }
    manifest.coreVersion = kFigliciousCoreVersion;
    manifest.counts.wifiAps = wifiRecords_.size();
    manifest.counts.bleDevices = bleRecords_.size();
    manifest.counts.drones = droneRecords_.size();
    manifest.counts.duplicates =
        counters_.wifiDuplicates + counters_.bleDuplicates;
    manifest.counts.droppedNoFix = counters_.droppedNoFix;
    if (signet_ != nullptr) {
      manifest.counts.signetEvents = signet_->status().observations;
    }
    manifest.gps = gps_.status().stats;
    for (const auto& artifact : exportedArtifacts_) {
      ManifestArtifact entry;
      entry.kind = std::string(toString(artifact.format));
      entry.path = artifact.path;
      entry.records = artifact.records;
      entry.ok = artifact.status.isOk();
      manifest.artifacts.push_back(std::move(entry));
    }
    // [INFERRED] No manifest format appears in the provided slices.
    manifest.notes.push_back(
        "manifest schema is inferred; no manifest format is present in the "
        "HaleHound-CYD v3.9.4 slices");
    return manifest;
  }

  const std::vector<WifiRecord>& wifiRecords() const noexcept {
    return wifiRecords_;
  }
  const std::vector<BleRecord>& bleRecords() const noexcept {
    return bleRecords_;
  }
  const std::vector<DroneRecord>& droneRecords() const noexcept {
    return droneRecords_;
  }
  const std::vector<PcapFrame>& pcapFrames() const noexcept {
    return pcapFrames_;
  }
  const SessionCounters& counters() const noexcept { return counters_; }

  GpsMonitor& gps() noexcept { return gps_; }
  const GpsMonitor& gps() const noexcept { return gps_; }
  FixCorrelator& correlator() noexcept { return correlator_; }
  const FixCorrelator& correlator() const noexcept { return correlator_; }

  WardriverStatus status() const {
    WardriverStatus out;
    out.state = state_;
    out.config = config_;
    out.counters = counters_;
    out.gps = gps_.status();
    out.startedAt = startedAt_;
    out.stoppedAt = stoppedAt_;
    out.lastError = lastError_;
    return out;
  }

 private:
  // Prevents a subsystem sink that calls back into this engine from recursing
  // when the engine is also forwarding to that subsystem. The nested call is
  // still processed; only the second forward is skipped.
  class ForwardingScope {
   public:
    explicit ForwardingScope(bool& flag) : flag_(flag), previous_(flag) {
      flag_ = true;
    }
    ~ForwardingScope() { flag_ = previous_; }
    ForwardingScope(const ForwardingScope&) = delete;
    ForwardingScope& operator=(const ForwardingScope&) = delete;

   private:
    bool& flag_;
    bool previous_;
  };

  static std::optional<std::string> bleKeyFor(
      const BleObservation& device) {
    if (device.stableIdentity.has_value() &&
        !device.stableIdentity->empty()) {
      return bleIdentityKey(*device.stableIdentity);
    }
    if (device.address.valid) {
      return bleAddressKey(device.address);
    }
    return std::nullopt;
  }

  static std::optional<std::string> droneKeyFor(
      const DroneSighting& sighting) {
    if (!sighting.remoteId.empty()) {
      return "drone-rid:" + sighting.remoteId;
    }
    if (sighting.address.valid) {
      return "drone-addr:" + sighting.address.toString();
    }
    if (!sighting.ssid.empty()) {
      return "drone-ssid:" + sighting.ssid;
    }
    if (sighting.nrf24Channel.has_value()) {
      return "drone-nrf24:" + std::to_string(*sighting.nrf24Channel);
    }
    return std::nullopt;
  }

  void dropWifiRecord(const std::string& key) {
    auto it = wifiRecordIndex_.find(key);
    if (it == wifiRecordIndex_.end()) {
      return;
    }
    const std::size_t index = it->second;
    if (index < wifiRecords_.size()) {
      if (wifiRecords_[index].fix.status == FixStatus::NoFix &&
          counters_.noFixRecords > 0) {
        counters_.noFixRecords -= 1;
      }
      wifiRecords_.erase(wifiRecords_.begin() +
                         static_cast<std::ptrdiff_t>(index));
    }
    wifiRecordIndex_.clear();
    for (std::size_t i = 0; i < wifiRecords_.size(); ++i) {
      wifiRecordIndex_[wifiBssidKey(wifiRecords_[i].ap.bssid)] = i;
    }
  }

  void dropBleRecord(const std::string& key) {
    auto it = bleRecordIndex_.find(key);
    if (it == bleRecordIndex_.end()) {
      return;
    }
    const std::size_t index = it->second;
    if (index < bleRecords_.size()) {
      if (bleRecords_[index].fix.status == FixStatus::NoFix &&
          counters_.noFixRecords > 0) {
        counters_.noFixRecords -= 1;
      }
      bleRecords_.erase(bleRecords_.begin() +
                        static_cast<std::ptrdiff_t>(index));
    }
    bleRecordIndex_.clear();
    for (std::size_t i = 0; i < bleRecords_.size(); ++i) {
      const auto rebuilt = bleKeyFor(bleRecords_[i].device);
      if (rebuilt.has_value()) {
        bleRecordIndex_[*rebuilt] = i;
      }
    }
  }

  void dropDroneRecord(const std::string& key) {
    auto it = droneRecordIndex_.find(key);
    if (it == droneRecordIndex_.end()) {
      return;
    }
    const std::size_t index = it->second;
    if (index < droneRecords_.size()) {
      if (droneRecords_[index].fix.status == FixStatus::NoFix &&
          counters_.noFixRecords > 0) {
        counters_.noFixRecords -= 1;
      }
      droneRecords_.erase(droneRecords_.begin() +
                          static_cast<std::ptrdiff_t>(index));
    }
    droneRecordIndex_.clear();
    for (std::size_t i = 0; i < droneRecords_.size(); ++i) {
      const auto rebuilt = droneKeyFor(droneRecords_[i].sighting);
      if (rebuilt.has_value()) {
        droneRecordIndex_[*rebuilt] = i;
      }
    }
  }

  std::vector<WifiCsvRecord> wifiCsvRows() const {
    std::vector<WifiCsvRecord> rows;
    rows.reserve(wifiRecords_.size());
    for (const auto& record : wifiRecords_) {
      WifiCsvRecord row;
      row.ap = record.ap;
      row.fix = record.fix;
      rows.push_back(std::move(row));
    }
    return rows;
  }

  void recordArtifact(const ExportArtifact& artifact) {
    exportedArtifacts_.push_back(artifact);
  }

  static std::string defaultSessionId(SystemTime at) {
    // [INFERRED] The slice shows a session id is logged but not its format.
    const std::time_t as_time_t = std::chrono::system_clock::to_time_t(at);
    return "session-" + std::to_string(static_cast<long long>(as_time_t));
  }

  Status fail(ErrorCode code, std::string detail) {
    lastError_ = Error{code, detail};
    logLine(LogLevel::Error, detail);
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
    alert.source = LogCategory::Core;
    alert.subject = "wardriver";
    alert.detail = detail;
    alert.at = clock_.nowUtc();
    alerts_->publish(alert);
  }

  void logLine(LogLevel level, std::string message) {
    if (log_ == nullptr) {
      return;
    }
    LogRecord record;
    record.utc = clock_.nowUtc();
    record.monotonic = clock_.nowMonotonic();
    record.level = level;
    record.category = LogCategory::Core;
    record.message = std::move(message);
    log_->write(record);
  }

  IClock& clock_;
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};

  WifiSubsystem* wifi_{nullptr};
  BleSubsystem* ble_{nullptr};
  SignetSubsystem* signet_{nullptr};
  DroneHunter* drone_{nullptr};
  ExportCoordinator* exporter_{nullptr};

  GpsMonitor gps_{};
  FixCorrelator correlator_{};
  InMemoryDedupIndex wifiIndex_{};
  InMemoryDedupIndex bleIndex_{};
  InMemoryDedupIndex droneIndex_{};

  WardriverSessionConfig config_{};
  SessionState state_{SessionState::Idle};
  SessionCounters counters_{};
  std::vector<WifiRecord> wifiRecords_{};
  std::vector<BleRecord> bleRecords_{};
  std::vector<DroneRecord> droneRecords_{};
  std::vector<PcapFrame> pcapFrames_{};
  std::vector<ExportArtifact> exportedArtifacts_{};
  std::unordered_map<std::string, std::size_t> wifiRecordIndex_{};
  std::unordered_map<std::string, std::size_t> bleRecordIndex_{};
  std::unordered_map<std::string, std::size_t> droneRecordIndex_{};
  bool forwarding_{false};
  std::optional<SystemTime> startedAt_{};
  std::optional<SystemTime> stoppedAt_{};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
