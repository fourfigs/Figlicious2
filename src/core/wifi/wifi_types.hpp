// Wi-Fi observation types.
//
// Evidence: WiGLE-style CSV header at 0x62128 lists MAC, SSID, AuthMode,
// FirstSeen, Channel, Frequency, RSSI, GPS fields, RCOIs, MfgrId, Type.
// "WIFI_SCAN" appears at 0x622ac. "WiFi %ddBm ch%u" at 0x3d5bc and
// "[STATION] Scanning started (MGMT+DATA)" at 0x63715 confirm the station
// scanner. "drone SSID prefix match" (0x3d1c2) and "WiFi Beacon vendor IE"
// (0x3d1a6) confirm the vendor-IE and SSID fields used by drone detection.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/common/result.hpp"
#include "core/common/types.hpp"

namespace figlicious::core {

// 802.11 SSID length is 32 octets. The upper channel bound is [INFERRED]:
// the ESP32-CYD target is 2.4 GHz and the slices mention "WiFi ch1-13".
inline constexpr std::size_t kWifiMaxSsidBytes = 32;
inline constexpr std::uint8_t kWifiMinChannel = 1;
inline constexpr std::uint8_t kWifiMaxChannel = 14;
// [INFERRED] Defensive caps for caller-supplied frame/IE buffers. 802.11 frames
// are far smaller than this; the cap only prevents unbounded copies.
inline constexpr std::size_t kWifiMaxFrameBytes = 4096;
// [INFERRED] Defensive caps for caller-supplied channel/target lists and burst
// counts. The slices show no firmware constants for these.
inline constexpr std::size_t kWifiMaxChannelList = 64;
inline constexpr std::size_t kWifiMaxBeaconEntries = 256;
inline constexpr std::size_t kWifiMaxDeauthTargets = 256;
inline constexpr std::uint32_t kWifiMaxBurst = 65535;
inline constexpr std::size_t kWifiMaxPresetNameBytes = 64;

inline bool isValidWifiChannel(std::uint8_t channel) noexcept {
  return channel >= kWifiMinChannel && channel <= kWifiMaxChannel;
}

// Observations may lack a channel; 0 is treated as "unknown" [INFERRED].
inline bool isValidObservedChannel(std::uint8_t channel) noexcept {
  return channel == 0 || isValidWifiChannel(channel);
}

inline bool isValidSsid(std::string_view ssid) noexcept {
  return ssid.size() <= kWifiMaxSsidBytes;
}

// Caller-classified 802.11 frame kind. The slices expose promiscuous/RX
// callback symbols ("esp_wifi_register_if_rxcb" 0x886fb,
// "esp_wifi_internal_reg_rxcb" 0x888cb) but no frame parser, so the backend
// supplies the kind and the core does not invent decoding.
enum class WifiFrameKind : std::uint8_t {
  Unknown = 0,
  Management,
  Control,
  Data,
  Extension,
};

inline std::string_view toString(WifiFrameKind kind) noexcept {
  switch (kind) {
    case WifiFrameKind::Management:
      return "management";
    case WifiFrameKind::Control:
      return "control";
    case WifiFrameKind::Data:
      return "data";
    case WifiFrameKind::Extension:
      return "extension";
    case WifiFrameKind::Unknown:
      break;
  }
  return "unknown";
}

struct WifiFrame {
  WifiFrameKind kind{WifiFrameKind::Unknown};
  std::uint8_t channel{0};
  int8_t rssiDbm{0};
  SystemTime at{};
  std::vector<std::uint8_t> data{};
};

// [INFERRED] TX accounting hook for the beacon-spammer workflow. The slice
// shows "Core 0: TX task started" / dual-core beacon lifecycle strings but no
// per-frame counters other than the task logs.
struct WifiTxEvent {
  std::uint64_t sequence{0};
  std::size_t length{0};
  std::optional<MacAddress> address{};
  std::uint8_t channel{0};
  SystemTime at{};
};
enum class WifiAuthMode : std::uint8_t {
  Unknown = 0,
  Open,
  Wep,
  Wpa,
  Wpa2,
  Wpa3,
  Enterprise,
};

inline std::string_view toString(WifiAuthMode mode) noexcept {
  switch (mode) {
    case WifiAuthMode::Open:
      return "OPEN";
    case WifiAuthMode::Wep:
      return "WEP";
    case WifiAuthMode::Wpa:
      return "WPA";
    case WifiAuthMode::Wpa2:
      return "WPA2";
    case WifiAuthMode::Wpa3:
      return "WPA3";
    case WifiAuthMode::Enterprise:
      return "ENTERPRISE";
    case WifiAuthMode::Unknown:
      break;
  }
  return "UNKNOWN";
}

struct WifiApObservation {
  MacAddress bssid{};
  std::string ssid{};
  WifiAuthMode authMode{WifiAuthMode::Unknown};
  std::uint8_t channel{0};
  std::uint32_t frequencyMhz{0};
  int8_t rssiDbm{0};
  SystemTime firstSeen{};
  SystemTime lastSeen{};
  bool hidden{false};
  std::string typeTag{"WIFI_SCAN"};  // Evidence 0x622ac
  std::vector<std::uint8_t> vendorIe{};  // Drone Detect hook
};

struct WifiStationObservation {
  MacAddress station{};
  MacAddress bssid{};
  std::uint8_t channel{0};
  int8_t rssiDbm{0};
  SystemTime firstSeen{};
  SystemTime lastSeen{};
};

// Probe-request fingerprint path. Evidence: "[FLOCK] NEW WiFi probe" (0x38d45)
// and "[FLOCK] WiFi promiscuous scan started (probe-request fingerprint)" (0x38e2e).
struct WifiProbeObservation {
  MacAddress transmitter{};
  std::string ssid{};
  std::uint8_t channel{0};
  int8_t rssiDbm{0};
  SystemTime at{};
  std::vector<std::uint8_t> informationElements{};
};

struct WifiDeauthEvent {
  MacAddress bssid{};
  std::optional<MacAddress> station{};
  std::optional<std::uint16_t> reasonCode{};
  std::uint8_t channel{0};
  SystemTime at{};
};

// EAPOL 4-way handshake + PMKID tracking per target BSSID.
enum class EapolHandshakeState : std::uint8_t {
  None = 0,      // No handshake activity seen
  M1Seen = 1,    // First EAPOL frame (AP -> client) captured
  M2Seen = 2,    // Second EAPOL frame (client -> AP) captured
  M3Seen = 3,    // Third EAPOL frame (AP -> client) captured
  M4Seen = 4,    // Fourth EAPOL frame (client -> AP) captured
  Complete = 5,  // Full handshake captured
  PmkidCaptured = 6,  // PMKID (RSN IE) captured from a single frame
};

struct EapolTarget {
  MacAddress bssid{};           // Target AP BSSID
  std::uint8_t channel{0};      // Channel the target is on
  EapolHandshakeState state{EapolHandshakeState::None};
  bool pmkid{false};            // PMKID captured
  std::uint32_t m1Count{0};
  std::uint32_t m2Count{0};
  std::uint32_t m3Count{0};
  std::uint32_t m4Count{0};
  std::uint32_t deauthSent{0};  // Number of deauth frames sent to this target
  SystemTime lastSeen{};        // Last activity timestamp
};

// Configuration for EAPOL capture mode.
struct EapolCaptureConfig {
  MacAddress target{};          // If zero, capture on all BSSIDs on the active channel
  std::uint8_t channel{0};      // Channel to monitor (0 = current)
  bool deauthActive{false};     // Whether to also send deauth frames
  bool deauthAll{false};        // If no target selected, deauth all on channel
  std::uint32_t deauthBurst{5}; // Deauth frames per burst
  Milliseconds deauthInterval{100}; // Milliseconds between bursts
};

// A zero or absent address is never a usable peer address. This is structural
// validation, not a claim about firmware addressing.
inline bool isUsableWifiAddress(const MacAddress& address) noexcept {
  return address.valid && !address.isZero();
}

inline Status validateWifiChannel(std::uint8_t channel,
                                  const char* what = "Wi-Fi channel") {
  if (!isValidWifiChannel(channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        std::string(what) + " is out of range");
  }
  return Status::ok();
}

inline Status validateWifiChannelList(const std::vector<std::uint8_t>& channels,
                                      const char* what = "Wi-Fi channel") {
  if (channels.size() > kWifiMaxChannelList) {
    return Status::fail(ErrorCode::InvalidArgument,
                        std::string(what) + " list exceeds bound");
  }
  for (const std::uint8_t channel : channels) {
    if (!isValidWifiChannel(channel)) {
      return Status::fail(ErrorCode::InvalidArgument,
                          std::string(what) + " is out of range");
    }
  }
  return Status::ok();
}

inline Status validateWifiApObservation(const WifiApObservation& ap) {
  if (!isUsableWifiAddress(ap.bssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi AP has no usable BSSID");
  }
  if (!isValidSsid(ap.ssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi SSID exceeds 32 octets");
  }
  if (!isValidObservedChannel(ap.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi AP channel is out of range");
  }
  if (ap.vendorIe.size() > kWifiMaxFrameBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi vendor IE buffer exceeds bound");
  }
  return Status::ok();
}

inline Status validateWifiStationObservation(
    const WifiStationObservation& station) {
  if (!isUsableWifiAddress(station.station)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi station has no usable address");
  }
  if (!isUsableWifiAddress(station.bssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi station has no usable BSSID");
  }
  if (!isValidObservedChannel(station.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi station channel is out of range");
  }
  return Status::ok();
}

inline Status validateWifiProbeObservation(const WifiProbeObservation& probe) {
  if (!isUsableWifiAddress(probe.transmitter)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi probe has no usable transmitter");
  }
  if (!isValidSsid(probe.ssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi probe SSID exceeds 32 octets");
  }
  if (!isValidObservedChannel(probe.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi probe channel is out of range");
  }
  if (probe.informationElements.size() > kWifiMaxFrameBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi probe IE buffer exceeds bound");
  }
  return Status::ok();
}

inline Status validateWifiDeauthEvent(const WifiDeauthEvent& deauth) {
  if (!isUsableWifiAddress(deauth.bssid)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi deauth has no usable BSSID");
  }
  if (deauth.station.has_value() &&
      !isUsableWifiAddress(*deauth.station)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi deauth has no usable station address");
  }
  if (!isValidObservedChannel(deauth.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi deauth channel is out of range");
  }
  return Status::ok();
}

inline Status validateWifiFrame(const WifiFrame& frame) {
  if (frame.data.size() > kWifiMaxFrameBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi frame buffer exceeds bound");
  }
  if (!isValidObservedChannel(frame.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi frame channel is out of range");
  }
  return Status::ok();
}

inline Status validateWifiTxEvent(const WifiTxEvent& event) {
  if (event.length > kWifiMaxFrameBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi TX length exceeds bound");
  }
  if (!isValidObservedChannel(event.channel)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi TX channel is out of range");
  }
  if (event.address.has_value() && !isUsableWifiAddress(*event.address)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "Wi-Fi TX has no usable address");
  }
  return Status::ok();
}

}  // namespace figlicious::core
