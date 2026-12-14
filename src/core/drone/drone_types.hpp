// Drone-domain observation types and defaults.
//
// Evidence (slice offsets are string-table offsets, not memory addresses):
//   0x120b7  "Drone Detect"
//   0x120c4  "RID Spoof"
//   0x120ce  "Drone Jelly"
//   0x120da  "Drone Deauth"
//   0x12439  "Drone" (top-level menu; the "Drone" target in by_target/17 also
//            matched the "Drone Detect" substring 10 times)
//   0x130a8  "DroneRID"
//   0x3d1a6  "via WiFi Beacon vendor IE +"
//   0x3d1c2  "drone SSID prefix match."
//   0x3d62e  "BLE 0xFFFA (NRF24 sniffer)."
//   0x3d64a  "WiFi ch1-13 + BLE 37/38/39 in parallel"
//   0x3d817  "[DD-STAT] phase=%c ch=%u nrf24Ch=%u  WiFi: mgmt=%lu beac=%lu
//             vendIE=%lu  BLE: evt=%lu drain=%lu  NRF24: frames=%lu
//             sightings=%d"
//   0x56764  "Drone: FOCUS / BAND / BARRAGE."
//   0x56652  "Drone Jelly - 2.4GHz drone"
//
// IMPORTANT: the slices do NOT contain drone SSID prefix values, vendor-IE
// identifiers, a Remote ID wire schema, or NRF24 payload layouts. Those are
// caller-supplied and marked [UNKNOWN]/[INFERRED].
#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/ble/ble_types.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

// [INFERRED] Defensive bounds. The slices show text/log fields but do not
// define payload limits; these caps only prevent unbounded copies.
inline constexpr std::size_t kDroneMaxTextBytes = 256;
inline constexpr std::size_t kDroneMaxRawBytes = 2048;
inline constexpr std::uint8_t kDroneMaxWifiChannel = 14;
inline constexpr std::uint8_t kDroneMaxBleChannel = 39;
inline constexpr std::uint16_t kDroneMaxNrf24Channel = 125;
// [INFERRED] Bounded sighting table. The slices show a heap alloc failure path
// but do not define a capacity; this cap keeps tracking bounded on host.
inline constexpr std::size_t kDroneMaxSightings = 1024;
// [INFERRED] Defensive workflow caps. No target-count, burst, or prefix limit
// appears in the slices; these only prevent unbounded caller input.
inline constexpr std::size_t kDroneMaxTargets = 256;
inline constexpr std::uint32_t kDroneMaxBurst = 65535;
inline constexpr std::size_t kDroneMaxChannelList = 64;

enum class DroneDetectionSource : std::uint8_t {
  Unknown = 0,
  WifiRemoteId,
  BleRemoteId,
  Nrf24Presence,
  SsidPrefixMatch,
  VendorIe,
};

inline std::string_view toString(DroneDetectionSource value) noexcept {
  switch (value) {
    case DroneDetectionSource::WifiRemoteId:
      return "wifi-rid";
    case DroneDetectionSource::BleRemoteId:
      return "ble-rid";
    case DroneDetectionSource::Nrf24Presence:
      return "nrf24-presence";
    case DroneDetectionSource::SsidPrefixMatch:
      return "ssid-prefix";
    case DroneDetectionSource::VendorIe:
      return "vendor-ie";
    case DroneDetectionSource::Unknown:
      break;
  }
  return "unknown";
}

// Evidence: "Drone: FOCUS / BAND / BARRAGE." (0x56764). The slices do not
// define the exact sweep behavior of each mode; only the names are used here.
enum class DroneJellyMode : std::uint8_t {
  Focus = 0,
  Band,
  Barrage,
};

inline std::string_view toString(DroneJellyMode value) noexcept {
  switch (value) {
    case DroneJellyMode::Focus:
      return "FOCUS";
    case DroneJellyMode::Band:
      return "BAND";
    case DroneJellyMode::Barrage:
      return "BARRAGE";
  }
  return "FOCUS";
}

// A single logical drone sighting. Address/identity population is driven by
// what the caller decoded; the core never invents an identity.
struct DroneSighting {
  DroneDetectionSource source{DroneDetectionSource::Unknown};
  // Caller-decoded Remote ID string when available. [UNKNOWN] wire schema.
  std::string remoteId{};
  std::string ssid{};
  MacAddress address{};
  // Display-safe identity when address is absent (for example an NRF24
  // presence hit with no link-layer address).
  std::string addressLabel{};
  std::int8_t rssiDbm{0};
  std::uint8_t wifiChannel{0};
  // Evidence uses BLE advertising channels 37/38/39.
  std::uint8_t bleChannel{0};
  std::optional<std::uint16_t> nrf24Channel{};
  SystemTime firstSeen{};
  SystemTime lastSeen{};
  std::uint32_t seenCount{0};
  // Last/best/worst RSSI across sightings. bestRssiDbm/worstRssiDbm are
  // initialized to rssiDbm when the sighting is first recorded. [INFERRED]
  std::int8_t bestRssiDbm{0};
  std::int8_t worstRssiDbm{0};
  // [INFERRED] The slices count sightings but expose no confidence score.
  float confidence{0.0F};
  std::vector<std::uint8_t> raw{};
};

// Mirrors the counters printed by "[DD-STAT]" (0x3d817).
struct DroneDetectStats {
  std::uint64_t wifiMgmt{0};
  std::uint64_t wifiBeacons{0};
  std::uint64_t wifiVendorIe{0};
  std::uint64_t bleEvents{0};
  std::uint64_t bleDrain{0};
  std::uint64_t nrf24Frames{0};
  std::uint64_t sightings{0};
  std::uint64_t dropped{0};
  // [INFERRED] Separate accounting for caller-decoded Remote ID signals.
  std::uint64_t remoteIdSignals{0};
};

// Evidence: "WiFi ch1-13 + BLE 37/38/39 in parallel" (0x3d64a).
// These are the observed channel sets used by Drone Detect. They are
// defaults, not hardcoded hardware behavior.
inline std::vector<std::uint8_t> defaultDroneWifiChannels() {
  return {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
}

inline std::vector<std::uint8_t> defaultDroneBleChannels() {
  return {37, 38, 39};
}

struct DroneDetectorConfig {
  // [UNKNOWN] The actual SSID prefixes are not in the slices. The hook is
  // grounded by "drone SSID prefix match." (0x3d1c2).
  bool matchSsidPrefixes{true};
  std::vector<std::string> ssidPrefixes{};

  // [UNKNOWN] The vendor-IE identifiers are not in the slices. The hook is
  // grounded by "via WiFi Beacon vendor IE +" (0x3d1a6).
  bool matchVendorIe{true};
  std::vector<std::vector<std::uint8_t>> vendorIePrefixes{};

  // BleObservation::deviceClass can already carry DroneRemoteId, which is
  // grounded by the "DroneRID" device label (0x130a8).
  bool matchBleRemoteIdClass{true};
  // [UNKNOWN] Remote ID BLE service UUID(s) are not in the slices.
  std::vector<std::string> bleRemoteIdServiceUuids{};
  // Evidence mentions "BLE 0xFFFA (NRF24 sniffer)." (0x3d62e). The mapping of
  // 0xFFFA to a BLE company ID is [INFERRED]; callers can override or clear it.
  bool matchBleRemoteIdCompanyIds{true};
  std::vector<std::uint16_t> bleRemoteIdCompanyIds{0xFFFA};

  // Evidence: "BLE 0xFFFA (NRF24 sniffer)." (0x3d62e) and the NRF24
  // presence monitor (0x3d321).
  bool useNrf24Presence{true};

  std::vector<std::uint8_t> wifiChannels{defaultDroneWifiChannels()};
  std::vector<std::uint8_t> bleChannels{defaultDroneBleChannels()};
  // 0 == backend default.
  std::uint16_t nrf24Channel{0};
  // [INFERRED] Bounded tracking table. 0 is rejected by validation.
  std::size_t maxSightings{kDroneMaxSightings};
};

// A raw NRF24 frame as delivered by the RF backend. The payload layout is
// [UNKNOWN]; the detector treats presence as a signal only.
struct Nrf24Frame {
  std::optional<std::uint16_t> channel{};
  std::int8_t rssiDbm{0};
  SystemTime at{};
  std::vector<std::uint8_t> payload{};
};

// Caller-decoded Remote ID fields. The exact ASTM/ASD-STAN frame layout is
// NOT present in the slices; only the UI/log labels "DroneRID" and
// "RID:%lu  SSID:%lu" (0x3d12b) are. All values are optional inputs.
struct DroneRidPayload {
  std::string uasId{};
  std::string operationCategory{};
  double latitude{0.0};
  double longitude{0.0};
  double altitudeMeters{0.0};
  double speedMps{0.0};
  double headingDegrees{0.0};
  std::optional<double> operatorLatitude{};
  std::optional<double> operatorLongitude{};
  std::string rawHex{};
  bool decoded{false};
};

inline bool isValidDroneWifiChannel(std::uint8_t channel) noexcept {
  return channel == 0 ||
         (channel >= 1 && channel <= kDroneMaxWifiChannel);
}

inline bool isValidDroneBleChannel(std::uint8_t channel) noexcept {
  return channel == 0 ||
         (channel >= 1 && channel <= kDroneMaxBleChannel);
}

// A deauth target must name a real Wi-Fi channel; 0 means "unknown/current"
// and is rejected for active transmit workflows.
inline bool isValidDroneWifiTxChannel(std::uint8_t channel) noexcept {
  return channel >= 1 && channel <= kDroneMaxWifiChannel;
}

inline bool isValidNrf24Channel(std::uint16_t channel) noexcept {
  return channel <= kDroneMaxNrf24Channel;
}

inline Status validateDroneSighting(const DroneSighting& sighting) {
  if (sighting.remoteId.size() > kDroneMaxTextBytes ||
      sighting.ssid.size() > kDroneMaxTextBytes ||
      sighting.addressLabel.size() > kDroneMaxTextBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting text exceeds bound");
  }
  if (sighting.raw.size() > kDroneMaxRawBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting raw buffer exceeds bound");
  }
  if (!isValidDroneWifiChannel(sighting.wifiChannel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting Wi-Fi channel is out of range");
  }
  if (!isValidDroneBleChannel(sighting.bleChannel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting BLE channel is out of range");
  }
  if (sighting.nrf24Channel.has_value() &&
      *sighting.nrf24Channel > kDroneMaxNrf24Channel) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting NRF24 channel is out of range");
  }
  if (!std::isfinite(static_cast<double>(sighting.confidence)) ||
      sighting.confidence < 0.0F || sighting.confidence > 1.0F) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting confidence is out of range");
  }
  return Status::ok();
}

inline Status validateNrf24Frame(const Nrf24Frame& frame) {
  if (frame.payload.size() > kDroneMaxRawBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "NRF24 frame payload exceeds bound");
  }
  if (frame.channel.has_value() &&
      *frame.channel > kDroneMaxNrf24Channel) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "NRF24 frame channel is out of range");
  }
  return Status::ok();
}

inline Status validateDroneRidPayload(const DroneRidPayload& payload) {
  if (payload.uasId.size() > kDroneMaxTextBytes ||
      payload.operationCategory.size() > kDroneMaxTextBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Remote ID text field exceeds bound");
  }
  if (payload.rawHex.size() > kDroneMaxRawBytes * 2) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Remote ID raw hex exceeds bound");
  }
  if (!std::isfinite(payload.latitude) || !std::isfinite(payload.longitude) ||
      !std::isfinite(payload.altitudeMeters) ||
      !std::isfinite(payload.speedMps) ||
      !std::isfinite(payload.headingDegrees) ||
      (payload.operatorLatitude.has_value() &&
       !std::isfinite(*payload.operatorLatitude)) ||
      (payload.operatorLongitude.has_value() &&
       !std::isfinite(*payload.operatorLongitude))) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Remote ID field is not finite");
  }
  if (payload.latitude < -90.0 || payload.latitude > 90.0 ||
      payload.longitude < -180.0 || payload.longitude > 180.0) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Remote ID coordinate is out of range");
  }
  if (payload.speedMps < 0.0) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Remote ID speed is negative");
  }
  return Status::ok();
}

inline Status validateDroneDetectorConfig(const DroneDetectorConfig& config) {
  for (const std::string& prefix : config.ssidPrefixes) {
    if (prefix.empty() || prefix.size() > 32) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone SSID prefix is invalid");
    }
  }
  for (const auto& prefix : config.vendorIePrefixes) {
    if (prefix.empty() || prefix.size() > kWifiMaxFrameBytes) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone vendor IE prefix is invalid");
    }
  }
  for (const std::string& uuid : config.bleRemoteIdServiceUuids) {
    if (uuid.empty() || uuid.size() > kBleMaxUuidStringBytes) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone BLE service UUID is invalid");
    }
  }
  if (config.bleRemoteIdCompanyIds.size() > kBleMaxCompanyIds) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone BLE company ID list exceeds bound");
  }
  for (const std::uint8_t channel : config.wifiChannels) {
    if (channel < 1 || channel > kDroneMaxWifiChannel) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone Wi-Fi channel is out of range");
    }
  }
  for (const std::uint8_t channel : config.bleChannels) {
    if (channel < 1 || channel > kDroneMaxBleChannel) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "drone BLE channel is out of range");
    }
  }
  if (config.nrf24Channel > kDroneMaxNrf24Channel) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone NRF24 channel is out of range");
  }
  if (config.maxSightings == 0) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone sighting capacity must be non-zero");
  }
  if (config.wifiChannels.empty() || config.bleChannels.empty()) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "drone channel list is empty");
  }
  return Status::ok();
}

}  // namespace figlicious::core
