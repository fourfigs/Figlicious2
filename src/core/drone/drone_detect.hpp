// Headless Drone Detect workflow.
//
// Evidence supports the existence of a Drone Detect screen, its counters, and
// three signal paths:
//   * Wi-Fi beacon vendor IE inspection       (0x3d1a6)
//   * drone SSID prefix matching              (0x3d1c2)
//   * BLE / NRF24 presence                    (0x3d321, 0x3d62e)
//
// The slice does NOT define the prefix list, vendor-IE identifiers, the
// Remote ID wire format, or NRF24 payload semantics. This class therefore
// performs no invented classification: it only applies caller-supplied match
// rules and records the evidence it was given. All non-grounded matching is
// marked [INFERRED].
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "core/ble/ble_types.hpp"
#include "core/common/alert.hpp"
#include "core/common/clock.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/drone/drone_types.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

using DroneSightingSink = std::function<void(const DroneSighting&)>;

class DroneDetector final {
 public:
  DroneDetector() = default;

  DroneDetector(DroneDetectorConfig config, ILogSink* log, IAlertSink* alerts,
                IClock* clock)
      : config_(std::move(config)), log_(log), alerts_(alerts), clock_(clock) {}

  void setConfig(DroneDetectorConfig config) { config_ = std::move(config); }
  const DroneDetectorConfig& config() const noexcept { return config_; }

  void setSightingSink(DroneSightingSink sink) { sink_ = std::move(sink); }
  void setSightingUpdateSink(DroneSightingSink sink) {
    updateSink_ = std::move(sink);
  }

  Status start() {
    if (running_) {
      return Status::fail(ErrorCode::Busy, "Drone Detect already running");
    }
    if (auto valid = validateDroneDetectorConfig(config_); !valid.isOk()) {
      lastError_ = valid.error;
      return valid;
    }
    running_ = true;
    lastError_.reset();
    logLine("Drone Detect started");
    return Status::ok();
  }

  Status stop() {
    if (!running_) {
      return Status::ok();
    }
    running_ = false;
    logLine("Drone Detect stopped");
    return Status::ok();
  }

  bool running() const noexcept { return running_; }
  std::optional<Error> lastError() const noexcept { return lastError_; }

  // Wi-Fi beacon/frame path. Counters mirror [DD-STAT].
  void observeWifiAp(const WifiApObservation& ap) {
    if (!running_) {
      return;
    }
    if (!validateWifiApObservation(ap).isOk()) {
      stats_.dropped += 1;
      return;
    }
    stats_.wifiMgmt += 1;
    stats_.wifiBeacons += 1;

    if (config_.matchSsidPrefixes && matchesSsid(ap.ssid)) {
      DroneSighting sighting = baseSighting(DroneDetectionSource::SsidPrefixMatch);
      sighting.ssid = ap.ssid;
      sighting.address = ap.bssid;
      sighting.rssiDbm = ap.rssiDbm;
      sighting.wifiChannel = ap.channel;
      sighting.firstSeen = ap.firstSeen;
      sighting.lastSeen = ap.lastSeen;
      sighting.raw = ap.vendorIe;
      record(std::move(sighting));
      return;
    }

    if (config_.matchVendorIe && !ap.vendorIe.empty()) {
      stats_.wifiVendorIe += 1;
      if (matchesVendorIe(ap.vendorIe)) {
        DroneSighting sighting = baseSighting(DroneDetectionSource::VendorIe);
        sighting.ssid = ap.ssid;
        sighting.address = ap.bssid;
        sighting.rssiDbm = ap.rssiDbm;
        sighting.wifiChannel = ap.channel;
        sighting.firstSeen = ap.firstSeen;
        sighting.lastSeen = ap.lastSeen;
        sighting.raw = ap.vendorIe;
        record(std::move(sighting));
      }
    }
  }

  // BLE path. Uses the caller-provided device class and optional service UUIDs.
  void observeBle(const BleObservation& device) {
    if (!running_) {
      return;
    }
    if (!validateBleObservation(device).isOk()) {
      stats_.dropped += 1;
      return;
    }
    stats_.bleEvents += 1;

    const bool classHit = config_.matchBleRemoteIdClass &&
                          device.deviceClass == BleDeviceClass::DroneRemoteId;
    bool uuidHit = false;
    for (const auto& uuid : device.serviceUuids) {
      for (const auto& wanted : config_.bleRemoteIdServiceUuids) {
        if (caseInsensitiveEquals(uuid, wanted)) {
          uuidHit = true;
          break;
        }
      }
      if (uuidHit) {
        break;
      }
    }

    bool companyHit = false;
    if (config_.matchBleRemoteIdCompanyIds) {
      for (const std::uint16_t companyId : device.companyIds) {
        for (const std::uint16_t wanted : config_.bleRemoteIdCompanyIds) {
          if (companyId == wanted) {
            companyHit = true;
            break;
          }
        }
        if (companyHit) {
          break;
        }
      }
    }

    if (!classHit && !uuidHit && !companyHit) {
      return;
    }
    stats_.remoteIdSignals += 1;

    DroneSighting sighting = baseSighting(DroneDetectionSource::BleRemoteId);
    sighting.address = device.address;
    sighting.addressLabel = device.name;
    sighting.rssiDbm = device.rssiDbm;
    if (device.stableIdentity.has_value()) {
      sighting.remoteId = *device.stableIdentity;
    }
    sighting.bleChannel = 0;  // [UNKNOWN] per-advertisement channel not supplied.
    sighting.firstSeen = device.firstSeen;
    sighting.lastSeen = device.lastSeen;
    sighting.raw = device.advData;
    record(std::move(sighting));
  }

  // NRF24 presence path. Presence is the only grounded signal; payload
  // content is intentionally not interpreted.
  void observeNrf24Frame(const Nrf24Frame& frame) {
    if (!running_ || !config_.useNrf24Presence) {
      return;
    }
    if (!validateNrf24Frame(frame).isOk()) {
      stats_.dropped += 1;
      return;
    }
    stats_.nrf24Frames += 1;

    DroneSighting sighting = baseSighting(DroneDetectionSource::Nrf24Presence);
    sighting.nrf24Channel = frame.channel;
    sighting.rssiDbm = frame.rssiDbm;
    sighting.firstSeen = frame.at;
    sighting.lastSeen = frame.at;
    sighting.raw = frame.payload;
    sighting.addressLabel = "nrf24";
    record(std::move(sighting));
  }

  // Explicit caller-decoded Remote ID input. This is the only path that fills
  // Remote ID fields, because the slice does not define a decoder.
  void observeRemoteId(const DroneRidPayload& payload, MacAddress address,
                       std::int8_t rssiDbm, std::uint8_t channel,
                       DroneDetectionSource source, SystemTime at) {
    if (!running_ || !payload.decoded) {
      return;
    }
    if (!validateDroneRidPayload(payload).isOk()) {
      stats_.dropped += 1;
      return;
    }
    stats_.remoteIdSignals += 1;
    DroneSighting sighting = baseSighting(source);
    sighting.remoteId = payload.uasId;
    sighting.address = address;
    sighting.rssiDbm = rssiDbm;
    if (source == DroneDetectionSource::BleRemoteId) {
      sighting.bleChannel = channel;
    } else {
      sighting.wifiChannel = channel;
    }
    sighting.firstSeen = at;
    sighting.lastSeen = at;
    sighting.raw = hexToBytes(payload.rawHex);
    record(std::move(sighting));
  }

  void onBleDrain(std::uint64_t count) noexcept { stats_.bleDrain += count; }

  DroneDetectStats stats() const noexcept { return stats_; }
  const std::vector<DroneSighting>& sightings() const noexcept {
    return sightings_;
  }

  void clear() {
    sightings_.clear();
    index_.clear();
    stats_ = DroneDetectStats{};
  }

 private:
  DroneSighting baseSighting(DroneDetectionSource source) const {
    DroneSighting sighting;
    sighting.source = source;
    // [INFERRED] Simple confidence scale by evidence strength. This is a
    // convenience field, not an extracted firmware value.
    switch (source) {
      case DroneDetectionSource::WifiRemoteId:
      case DroneDetectionSource::BleRemoteId:
        sighting.confidence = 1.0F;
        break;
      case DroneDetectionSource::SsidPrefixMatch:
      case DroneDetectionSource::VendorIe:
        sighting.confidence = 0.7F;
        break;
      case DroneDetectionSource::Nrf24Presence:
        sighting.confidence = 0.4F;
        break;
      case DroneDetectionSource::Unknown:
        sighting.confidence = 0.0F;
        break;
    }
    return sighting;
  }

  bool matchesSsid(std::string_view ssid) const {
    if (ssid.empty()) {
      return false;
    }
    for (const auto& prefix : config_.ssidPrefixes) {
      if (prefix.empty() || prefix.size() > ssid.size()) {
        continue;
      }
      bool match = true;
      for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (toLower(prefix[i]) != toLower(ssid[i])) {
          match = false;
          break;
        }
      }
      if (match) {
        return true;
      }
    }
    return false;
  }

  bool matchesVendorIe(const std::vector<std::uint8_t>& ie) const {
    for (const auto& prefix : config_.vendorIePrefixes) {
      if (prefix.empty() || prefix.size() > ie.size()) {
        continue;
      }
      bool match = true;
      for (std::size_t i = 0; i < prefix.size(); ++i) {
        if (prefix[i] != ie[i]) {
          match = false;
          break;
        }
      }
      if (match) {
        return true;
      }
    }
    return false;
  }

  void record(DroneSighting sighting) {
    if (sighting.firstSeen == SystemTime{}) {
      sighting.firstSeen = sighting.lastSeen;
    }
    if (sighting.lastSeen == SystemTime{}) {
      sighting.lastSeen = sighting.firstSeen;
    }
    sighting.seenCount = 1;
    sighting.bestRssiDbm = sighting.rssiDbm;
    sighting.worstRssiDbm = sighting.rssiDbm;
    if (!validateDroneSighting(sighting).isOk()) {
      stats_.dropped += 1;
      return;
    }

    const auto keyOpt = keyFor(sighting);
    if (!keyOpt.has_value()) {
      // No stable identity means the sighting cannot be de-duplicated without
      // conflating unrelated emitters. Drop it and account for it. [INFERRED]
      stats_.dropped += 1;
      return;
    }
    const std::string& key = *keyOpt;
    auto it = index_.find(key);
    if (it != index_.end()) {
      DroneSighting& existing = sightings_[it->second];
      if (sighting.firstSeen != SystemTime{} &&
          (existing.firstSeen == SystemTime{} ||
           sighting.firstSeen < existing.firstSeen)) {
        existing.firstSeen = sighting.firstSeen;
      }
      if (sighting.lastSeen != SystemTime{}) {
        existing.lastSeen = sighting.lastSeen;
      }
      existing.seenCount += 1;
      existing.rssiDbm = sighting.rssiDbm;
      if (sighting.rssiDbm > existing.bestRssiDbm) {
        existing.bestRssiDbm = sighting.rssiDbm;
      }
      if (sighting.rssiDbm < existing.worstRssiDbm) {
        existing.worstRssiDbm = sighting.rssiDbm;
      }
      if (!sighting.remoteId.empty()) {
        existing.remoteId = sighting.remoteId;
      }
      if (!sighting.ssid.empty()) {
        existing.ssid = sighting.ssid;
      }
      if (sighting.address.valid) {
        existing.address = sighting.address;
      }
      if (!sighting.addressLabel.empty()) {
        existing.addressLabel = sighting.addressLabel;
      }
      if (sighting.wifiChannel != 0) {
        existing.wifiChannel = sighting.wifiChannel;
      }
      if (sighting.bleChannel != 0) {
        existing.bleChannel = sighting.bleChannel;
      }
      if (sighting.nrf24Channel.has_value()) {
        existing.nrf24Channel = sighting.nrf24Channel;
      }
      if (sighting.source != DroneDetectionSource::Unknown) {
        existing.source = sighting.source;
      }
      if (!sighting.raw.empty()) {
        existing.raw = sighting.raw;
      }
      existing.confidence = sighting.confidence > existing.confidence
                                ? sighting.confidence
                                : existing.confidence;
      if (updateSink_) {
        updateSink_(existing);
      }
      return;
    }

    if (sightings_.size() >= config_.maxSightings) {
      // [INFERRED] Bounded tracking. Overflow drops the new sighting rather
      // than growing without limit; the slice only shows an alloc-failure path.
      stats_.dropped += 1;
      return;
    }
    index_.emplace(key, sightings_.size());
    sightings_.push_back(sighting);
    stats_.sightings = sightings_.size();
    if (sink_) {
      sink_(sightings_.back());
    }
    if (alerts_ != nullptr) {
      Alert alert;
      alert.kind = AlertKind::DroneDetected;
      alert.severity = AlertSeverity::Notice;
      alert.source = LogCategory::Drone;
      alert.subject = key;
      alert.detail = std::string(toString(sighting.source));
      if (clock_ != nullptr) {
        alert.at = clock_->nowUtc();
      }
      alerts_->publish(alert);
    }
  }

  // Returns nullopt when a sighting has no stable identity (Remote ID, link
  // address, SSID, NRF24 channel, or caller label). De-duplicating such a
  // sighting would merge unrelated emitters, so it is dropped instead.
  std::optional<std::string> keyFor(const DroneSighting& sighting) const {
    if (!sighting.remoteId.empty()) {
      return "rid:" + sighting.remoteId;
    }
    if (sighting.address.valid) {
      return "addr:" + sighting.address.toString();
    }
    if (!sighting.ssid.empty()) {
      return "ssid:" + sighting.ssid;
    }
    if (sighting.nrf24Channel.has_value()) {
      return "nrf24:" + std::to_string(*sighting.nrf24Channel);
    }
    if (!sighting.addressLabel.empty()) {
      // The NRF24 presence path sets a caller-visible label but no channel.
      return "label:" + sighting.addressLabel;
    }
    return std::nullopt;
  }

  static char toLower(char c) noexcept {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
  }

  static bool caseInsensitiveEquals(std::string_view lhs,
                                    std::string_view rhs) noexcept {
    if (lhs.size() != rhs.size()) {
      return false;
    }
    for (std::size_t i = 0; i < lhs.size(); ++i) {
      if (toLower(lhs[i]) != toLower(rhs[i])) {
        return false;
      }
    }
    return true;
  }

  static std::vector<std::uint8_t> hexToBytes(std::string_view hex) {
    std::vector<std::uint8_t> out;
    out.reserve(hex.size() / 2);
    int high = -1;
    for (const char c : hex) {
      const int nibble = hexNibble(c);
      if (nibble < 0) {
        continue;
      }
      if (high < 0) {
        high = nibble;
      } else {
        out.push_back(static_cast<std::uint8_t>((high << 4) | nibble));
        high = -1;
      }
    }
    return out;
  }

  void logLine(std::string message) const {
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

  DroneDetectorConfig config_{};
  ILogSink* log_{nullptr};
  IAlertSink* alerts_{nullptr};
  IClock* clock_{nullptr};
  DroneSightingSink sink_{};
  DroneSightingSink updateSink_{};
  bool running_{false};
  DroneDetectStats stats_{};
  std::vector<DroneSighting> sightings_{};
  std::unordered_map<std::string, std::size_t> index_{};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
