// Hardware-facing Wi-Fi radio contract. Implementations live outside the
// headless core (ESP-IDF/Arduino glue or host simulator).
//
// Evidence: scanning ("WiFi Scanner" 0x123f3, "Station Scanner" 0x12400),
// beacon spam ("Beacon Spammer" 0x123c8, "NUKE MODE"), deauth ("WiFi
// Deauther" 0x123d7, "CH: %d, Burst: %d"), and APSTA setup are all visible.
// Confirmed lifecycle strings include:
//   [STATION] Initializing Station Scanner...        0x64041
//   [STATION] esp_wifi_init failed (0x%x), retry %d  0x6406b
//   [STATION] FATAL: WiFi init failed after 3 attempts  0x6409c
//   [BEACON] Initializing Beacon Spammer...          0x63b3e
//   [BEACON] Ready on channel                        0x63b96
//   [BEACON] esp_wifi_init failed (0x%x), retry %d   0x63b66
//   [BEACON] FATAL: WiFi init failed after 3 attempts 0x63bb1
//   [BEACON] DUAL-CORE Started - CH: %d, Core 0 TX task launched  0x62b9d
//   [DEAUTH] ====== scanNetworks BEGIN ======        0x63c06
//   [DEAUTH] WiFi.scanNetworks found %d networks     0x63c30
//   [DEAUTH] Scan complete: %d networks              0x63c5e
// Pin numbers and ESP-IDF return codes are deliberately absent.
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/common/config.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

using WifiFrameCallback = std::function<void(const WifiFrame&)>;
using WifiTxCallback = std::function<void(const WifiTxEvent&)>;

struct WifiScanRequest {
  std::vector<std::uint8_t> channels{};
  Milliseconds perChannelDwell{0};  // 0 == backend default
  bool passive{false};
  bool includeHidden{true};
};

struct WifiStationScanConfig {
  std::vector<std::uint8_t> channels{};
  Milliseconds perChannelDwell{0};
  // Evidence: "[STATION] Scanning started (MGMT+DATA)" (0x63715) and
  // "[STATION] Initializing Station Scanner..." (0x64041).
  bool managementAndData{true};
};

struct BeaconSpamEntry {
  std::string ssid{};
  std::optional<MacAddress> bssid{};
};

struct BeaconSpamConfig {
  std::vector<BeaconSpamEntry> entries{};
  std::vector<std::uint8_t> channels{};
  Milliseconds interval{0};
  // Evidence: "[BEACON] NUKE MODE ACTIVATED - dual-core" (0x637a8).
  bool nukeMode{false};
  // Evidence: "[BEACON] FATAL: WiFi init failed after 3 attempts" (0x63bb1).
  std::uint32_t maxInitAttempts{3};
};

struct WifiDeauthTarget {
  MacAddress bssid{};
  std::optional<MacAddress> station{};
  std::uint8_t channel{0};
};

struct WifiDeauthConfig {
  std::vector<WifiDeauthTarget> targets{};
  std::uint32_t burst{0};
  Milliseconds interval{0};
  // [UNKNOWN] reason code is not exposed by the slices.
  std::optional<std::uint16_t> reasonCode{};
  // Evidence: "[DEAUTH] Target preset: %s on ch%d" (0x63632).
  std::string presetName{};
  // Evidence: the firmware scans networks before deauth
  // ("[DEAUTH] ====== scanNetworks BEGIN ======" 0x63c06). This core accepts
  // caller-supplied targets and does not perform that scan itself. The retry
  // count is confirmed by the "after 3 attempts" FATAL strings.
  std::uint32_t maxInitAttempts{3};
};

// Packet Monitor: promiscuous frame capture and classification.
struct PacketMonitorConfig {
  std::vector<std::uint8_t> channels{};   // empty = all channels, hop
  bool managementOnly{false};             // filter to mgmt frames only
  bool dataOnly{false};                   // filter to data frames only
};

// Auth Flood: send authentication frames to flood target APs.
struct AuthFloodConfig {
  MacAddress target{};                    // Target AP BSSID (zero = broadcast)
  std::uint8_t channel{0};               // Channel (0 = current)
  std::uint32_t burst{10};               // Auth frames per burst
  Milliseconds interval{100};            // Milliseconds between bursts
};

// Captive Portal: rogue SoftAP + DNS + HTTP credential capture.
struct CaptivePortalConfig {
  std::string ssid{};                    // Rogue AP SSID
  std::uint8_t channel{1};              // AP channel
  std::uint8_t maxClients{4};           // Max simultaneous clients
};

// Probe Sniffer: dedicated probe-request capture workflow.
struct ProbeSnifferConfig {
  std::vector<std::uint8_t> channels{}; // empty = all, hop
  bool includeHidden{true};             // capture hidden/probe-request only
};

enum class WifiStationState : std::uint8_t {
  Disconnected = 0,
  Connecting = 1,
  Connected = 2,
  Failed = 3,
};

struct WifiRadioStatus {
  bool initialized{false};
  bool monitorMode{false};
  std::optional<std::uint8_t> channel{};
  std::optional<std::uint32_t> freeHeap{};
  WifiStationState stationState{WifiStationState::Disconnected};
  bool deauthActive{false};          // Deauth transmission active
  bool eapolCapturing{false};        // EAPOL/handshake capture active
  std::uint32_t deauthSent{0};       // Total deauth frames sent
  std::uint32_t handshakesCaptured{0}; // Complete handshakes captured
  std::uint32_t pmkidsCaptured{0};   // PMKIDs captured
  bool packetMonitoring{false};      // Packet monitor active
  std::uint32_t packetCount{0};      // Frames captured
  bool beaconSpamming{false};        // Beacon spam active
  std::uint32_t beaconsSent{0};      // Beacons sent
  bool authFlooding{false};          // Auth flood active
  std::uint32_t authFloodSent{0};    // Auth frames sent
  bool captivePortalActive{false};   // Captive portal active
  std::uint32_t captiveClients{0};   // Clients connected to portal
  bool probeSniffing{false};         // Probe sniffer active
  std::uint32_t probesCaptured{0};   // Probe requests captured
};

class IWifiRadio {
 public:
  virtual ~IWifiRadio() = default;

  virtual Status init(const RadioInitPolicy& policy) = 0;
  virtual Status start() = 0;
  virtual Status stop() = 0;
  virtual Status setChannel(std::uint8_t channel) = 0;

  virtual Status startScan(const WifiScanRequest& request) = 0;
  virtual Status stopScan() = 0;
  virtual Status startStationScan(const WifiStationScanConfig& config) = 0;
  virtual Status stopStationScan() = 0;
  virtual Status startStationConnect(std::string_view ssid, std::string_view password,
                                     const std::uint8_t* bssid) = 0;
  virtual Status stopStation() = 0;
  virtual Status stationStatus() const = 0;
  virtual Status startBeaconSpam(const BeaconSpamConfig& config) = 0;
  virtual Status stopBeaconSpam() = 0;
  virtual Status startDeauth(const WifiDeauthConfig& config) = 0;
  virtual Status stopDeauth() = 0;
  virtual Status startEapolCapture(const EapolCaptureConfig& config) = 0;
  virtual Status stopEapolCapture() = 0;
  virtual Status startPacketMonitor(const PacketMonitorConfig& config) = 0;
  virtual Status stopPacketMonitor() = 0;
  virtual Status startAuthFlood(const AuthFloodConfig& config) = 0;
  virtual Status stopAuthFlood() = 0;
  virtual Status startCaptivePortal(const CaptivePortalConfig& config) = 0;
  virtual Status stopCaptivePortal() = 0;
  virtual Status startProbeSniffer(const ProbeSnifferConfig& config) = 0;
  virtual Status stopProbeSniffer() = 0;

  // Optional headless hooks. A backend may push raw frames and TX accounting
  // events here; the core validates them before forwarding. Default no-ops so
  // a backend that only models start/stop remains valid.
  virtual void setFrameCallback(WifiFrameCallback) {}
  virtual void setTxCallback(WifiTxCallback) {}

  virtual WifiRadioStatus status() const = 0;
};

}  // namespace figlicious::core
