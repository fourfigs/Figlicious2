#include "app/radios.hpp"

#include <algorithm>
#include <cstring>

#include "esp_bt.h"
#include "esp_bt_main.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"

namespace figlicious::app {
namespace {
core::Status failure(esp_err_t error) {
  return core::Status::fail(core::ErrorCode::RadioFailure, esp_err_to_name(error));
}
core::Status disabled() {
  return core::Status::fail(core::ErrorCode::Unsupported,
                            "transmission and disruptive modes disabled");
}
}  // namespace

core::Status WifiRadio::init(const core::RadioInitPolicy&) {
  if (initialized_) return core::Status::ok();
  esp_err_t err = esp_netif_init();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return failure(err);
  err = esp_event_loop_create_default();
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return failure(err);
  netif_ = esp_netif_create_default_wifi_sta();
  if (!netif_) return core::Status::fail(core::ErrorCode::AllocationFailed,
                                        "Wi-Fi netif allocation failed");
  wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
  err = esp_wifi_init(&config);
  if (err != ESP_OK) {
    esp_netif_destroy_default_wifi(netif_);
    netif_ = nullptr;
    return failure(err);
  }
  err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
  if (err == ESP_OK) err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) {
    esp_wifi_deinit();
    esp_netif_destroy_default_wifi(netif_);
    netif_ = nullptr;
    return failure(err);
  }
  err = esp_event_handler_instance_register(
      WIFI_EVENT, ESP_EVENT_ANY_ID, &WifiRadio::stationEventHandler, this,
      nullptr);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return failure(err);
  err = esp_event_handler_instance_register(
      IP_EVENT, IP_EVENT_STA_GOT_IP, &WifiRadio::stationEventHandler, this,
      nullptr);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) return failure(err);
  initialized_ = true;
  return core::Status::ok();
}
core::Status WifiRadio::start() {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  if (started_) return core::Status::ok();
  const esp_err_t err = esp_wifi_start();
  if (err != ESP_OK) return failure(err);
  started_ = true;
  return core::Status::ok();
}
core::Status WifiRadio::stop() {
  stopProbeCapture();
  scanning_ = false;
  if (started_) esp_wifi_stop();
  started_ = false;
  apActive_ = false;
  if (initialized_) esp_wifi_deinit();
  if (apNetif_) {
    esp_netif_destroy_default_wifi(apNetif_);
    apNetif_ = nullptr;
  }
  if (netif_) esp_netif_destroy_default_wifi(netif_);
  netif_ = nullptr;
  initialized_ = false;
  return core::Status::ok();
}
core::Status WifiRadio::setChannel(std::uint8_t channel) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  if (!core::isValidWifiChannel(channel)) {
    return core::Status::fail(core::ErrorCode::InvalidArgument,
                              "Wi-Fi channel is out of range");
  }
  const esp_err_t err = esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);
  if (err != ESP_OK) return failure(err);
  return core::Status::ok();
}
core::Status WifiRadio::startScan(const core::WifiScanRequest& request) {
  if (!started_) return core::Status::fail(core::ErrorCode::NotReady);
  if (capturing_ || apActive_) {
    return core::Status::fail(core::ErrorCode::Busy,
                              "Wi-Fi radio is in Good Karma mode");
  }
  activeScan_ = !request.passive;
  scanning_ = true;
  return core::Status::ok();
}
core::Status WifiRadio::stopScan() { scanning_ = false; return core::Status::ok(); }

core::Status WifiRadio::startStationConnect(std::string_view ssid,
                                            std::string_view password,
                                            const std::uint8_t* bssid) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  if (ssid.empty() || ssid.size() > core::kWifiMaxSsidBytes) {
    return core::Status::fail(core::ErrorCode::InvalidArgument,
                              "SSID must contain 1-32 bytes");
  }
  stopProbeCapture();
  scanning_ = false;
  stationConnecting_ = true;
  stationConnected_ = false;
  stationState_ = core::WifiStationState::Connecting;
  std::memset(stationSsid_, 0, sizeof(stationSsid_));
  std::memcpy(stationSsid_, ssid.data(), ssid.size());

  if (started_) esp_wifi_stop();

  esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) {
    stationState_ = core::WifiStationState::Failed;
    stationConnecting_ = false;
    return failure(err);
  }
  wifi_config_t staConfig{};
  std::memset(staConfig.sta.ssid, 0, sizeof(staConfig.sta.ssid));
  std::memcpy(staConfig.sta.ssid, ssid.data(), ssid.size());
  std::size_t pwdLen = std::min(password.size(), std::size_t(63));
  std::memset(staConfig.sta.password, 0, sizeof(staConfig.sta.password));
  std::memcpy(staConfig.sta.password, password.data(), pwdLen);
  if (bssid != nullptr) std::memcpy(staConfig.sta.bssid, bssid, 6);
  staConfig.sta.threshold.authmode = WIFI_AUTH_OPEN;
  staConfig.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

  err = esp_wifi_set_config(WIFI_IF_STA, &staConfig);
  if (err != ESP_OK) {
    stationState_ = core::WifiStationState::Failed;
    stationConnecting_ = false;
    return failure(err);
  }
  err = esp_wifi_start();
  if (err != ESP_OK) {
    stationState_ = core::WifiStationState::Failed;
    stationConnecting_ = false;
    return failure(err);
  }
  started_ = true;
  err = esp_wifi_connect();
  if (err != ESP_OK) {
    stationState_ = core::WifiStationState::Failed;
    stationConnecting_ = false;
    return failure(err);
  }
  return core::Status::ok();
}
core::Status WifiRadio::stopStation() {
  stationConnecting_ = false;
  stationConnected_ = false;
  stationState_ = core::WifiStationState::Disconnected;
  if (started_) {
    esp_err_t err = esp_wifi_disconnect();
    if (err != ESP_OK && err != ESP_ERR_WIFI_NOT_CONNECT) return failure(err);
    err = esp_wifi_stop();
    if (err != ESP_OK) return failure(err);
    started_ = false;
  }
  return core::Status::ok();
}
core::Status WifiRadio::stationStatus() const {
  return core::Status::ok();
}

// ---------------------------------------------------------------------------
// Phase 1.1: Station Scanner — promiscuous capture of management + data
// frames so connected clients can be observed. Results flow through
// promiscuousCallback as RadioEvent records.
// ---------------------------------------------------------------------------
core::Status WifiRadio::startStationScan(const core::WifiStationScanConfig&) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  scanning_ = false;
  stopProbeCapture();
  stopDeauth();
  stopBeaconSpam();
  stopPacketMonitor();
  stopProbeSniffer();
  stationScanning_ = true;
  wifi_promiscuous_filter_t filter{};
  filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
  esp_err_t err = esp_wifi_set_promiscuous_filter(&filter);
  if (err != ESP_OK) { stationScanning_ = false; return failure(err); }
  probeInstance_ = this;
  err = esp_wifi_set_promiscuous_rx_cb(&WifiRadio::promiscuousCallback);
  if (err != ESP_OK) { probeInstance_ = nullptr; stationScanning_ = false; return failure(err); }
  err = esp_wifi_set_promiscuous(true);
  if (err != ESP_OK) { probeInstance_ = nullptr; stationScanning_ = false; return failure(err); }
  return core::Status::ok();
}
core::Status WifiRadio::stopStationScan() {
  stationScanning_ = false;
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  probeInstance_ = nullptr;
  return core::Status::ok();
}

// ---------------------------------------------------------------------------
// Phase 1.2: Packet Monitor — promiscuous frame capture and classification.
// ---------------------------------------------------------------------------
core::Status WifiRadio::startPacketMonitor(const core::PacketMonitorConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  scanning_ = false;
  stationScanning_ = false;
  stopProbeCapture();
  stopDeauth();
  stopBeaconSpam();
  stopProbeSniffer();
  packetMonitoring_ = true;
  wifi_promiscuous_filter_t filter{};
  if (config.managementOnly) filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
  else if (config.dataOnly) filter.filter_mask = WIFI_PROMIS_FILTER_MASK_DATA;
  else filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA;
  esp_err_t err = esp_wifi_set_promiscuous_filter(&filter);
  if (err != ESP_OK) { packetMonitoring_ = false; return failure(err); }
  probeInstance_ = this;
  err = esp_wifi_set_promiscuous_rx_cb(&WifiRadio::promiscuousCallback);
  if (err != ESP_OK) { probeInstance_ = nullptr; packetMonitoring_ = false; return failure(err); }
  err = esp_wifi_set_promiscuous(true);
  if (err != ESP_OK) { probeInstance_ = nullptr; packetMonitoring_ = false; return failure(err); }
  return core::Status::ok();
}
core::Status WifiRadio::stopPacketMonitor() {
  packetMonitoring_ = false;
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  probeInstance_ = nullptr;
  return core::Status::ok();
}
// ---------------------------------------------------------------------------
// Phase 1.3: Beacon Spammer — 802.11 beacon frame injection. Frames are sent
// by the Runtime TX loop (see main.cpp run loop) once beaconSpamming_ is set;
// nuke mode enables channel hopping across the configured channel list.
// ---------------------------------------------------------------------------
core::Status WifiRadio::startBeaconSpam(const core::BeaconSpamConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  stopProbeCapture();
  scanning_ = false;
  stationScanning_ = false;
  stopPacketMonitor();
  stopProbeSniffer();
  stopDeauth();
  beaconSpamming_ = true;
  beaconsSent_ = 0;
  if (config.nukeMode && !config.channels.empty()) {
    beaconChannelHop_ = true;
    beaconHopIndex_ = 0;
  }
  return core::Status::ok();
}
core::Status WifiRadio::stopBeaconSpam() {
  beaconSpamming_ = false;
  beaconChannelHop_ = false;
  return core::Status::ok();
}
// ---------------------------------------------------------------------------
// Phase 1.4: Auth Flood — authentication frame injection. The Runtime TX loop
// (main.cpp run loop) consumes authFlooding_/authFloodBurst_ to emit bursts.
// ---------------------------------------------------------------------------
core::Status WifiRadio::startAuthFlood(const core::AuthFloodConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  stopProbeCapture();
  scanning_ = false;
  stationScanning_ = false;
  stopPacketMonitor();
  stopProbeSniffer();
  authFlooding_ = true;
  authFloodSent_ = 0;
  authFloodTarget_ = config.target;
  authFloodChannel_ = config.channel;
  authFloodBurst_ = config.burst > 0 ? config.burst : 10;
  authFloodNextTick_ = xTaskGetTickCount();
  return core::Status::ok();
}
core::Status WifiRadio::stopAuthFlood() {
  authFlooding_ = false;
  return core::Status::ok();
}

// ---------------------------------------------------------------------------
// Phase 1.5: Captive Portal — rogue SoftAP + DNS + HTTP credential capture.
// The portal SSID/channel are stored here; the AP lifecycle is driven by the
// Runtime command layer (startRogueAp is reused for the SoftAP half).
// ---------------------------------------------------------------------------
core::Status WifiRadio::startCaptivePortal(const core::CaptivePortalConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  if (config.ssid.empty()) {
    return core::Status::fail(core::ErrorCode::InvalidArgument,
                              "Captive portal SSID must not be empty");
  }
  stopProbeCapture();
  scanning_ = false;
  stationScanning_ = false;
  stopPacketMonitor();
  stopProbeSniffer();
  captivePortalActive_ = true;
  captivePortalSsid_ = config.ssid;
  captivePortalChannel_ = core::isValidWifiChannel(config.channel) ? config.channel : 1;
  captivePortalMaxClients_ = config.maxClients > 0 ? config.maxClients : 4;
  return core::Status::ok();
}
core::Status WifiRadio::stopCaptivePortal() {
  captivePortalActive_ = false;
  return core::Status::ok();
}

// ---------------------------------------------------------------------------
// Phase 1.6: Probe Sniffer — dedicated probe-request capture. Management
// frames only; probe requests are enqueued as RadioEvent::WifiProbe.
// ---------------------------------------------------------------------------
core::Status WifiRadio::startProbeSniffer(const core::ProbeSnifferConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  stopPacketMonitor();
  stationScanning_ = false;
  scanning_ = false;
  stopDeauth();
  stopBeaconSpam();
  probeSniffing_ = true;
  probesCaptured_ = 0;
  (void)config;  // channel hopping / hidden inclusion handled by Runtime loop
  wifi_promiscuous_filter_t filter{};
  filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
  esp_err_t err = esp_wifi_set_promiscuous_filter(&filter);
  if (err != ESP_OK) { probeSniffing_ = false; return failure(err); }
  probeInstance_ = this;
  err = esp_wifi_set_promiscuous_rx_cb(&WifiRadio::promiscuousCallback);
  if (err != ESP_OK) { probeInstance_ = nullptr; probeSniffing_ = false; return failure(err); }
  err = esp_wifi_set_promiscuous(true);
  if (err != ESP_OK) { probeInstance_ = nullptr; probeSniffing_ = false; return failure(err); }
  return core::Status::ok();
}
core::Status WifiRadio::stopProbeSniffer() {
  probeSniffing_ = false;
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  probeInstance_ = nullptr;
  return core::Status::ok();
}

core::Status WifiRadio::startDeauth(const core::WifiDeauthConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  stopProbeCapture();
  scanning_ = false;
  deauthActive_ = true;
  deauthSent_ = 0;
  deauthChannel_ = config.targets.empty() ? 0 : config.targets[0].channel;
  if (deauthChannel_ == 0) deauthChannel_ = 1;
  deauthNextTick_ = xTaskGetTickCount();

  if (started_) esp_wifi_stop();
  esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) {
    deauthActive_ = false;
    return failure(err);
  }
  err = esp_wifi_start();
  if (err != ESP_OK) {
    deauthActive_ = false;
    return failure(err);
  }
  started_ = true;
  err = esp_wifi_set_channel(deauthChannel_, WIFI_SECOND_CHAN_NONE);
  if (err != ESP_OK) {
    deauthActive_ = false;
    return failure(err);
  }
  // Enable promiscuous so we can inject raw frames; no RX callback needed.
  err = esp_wifi_set_promiscuous(true);
  if (err != ESP_OK) {
    deauthActive_ = false;
    return failure(err);
  }
  return core::Status::ok();
}
core::Status WifiRadio::stopDeauth() {
  deauthActive_ = false;
  esp_wifi_set_promiscuous(false);
  return core::Status::ok();
}
core::Status WifiRadio::startEapolCapture(const core::EapolCaptureConfig& config) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  stopProbeCapture();
  deauthActive_ = false;
  scanning_ = false;
  eapolConfig_ = config;
  handshakesCaptured_ = 0;
  pmkidsCaptured_ = 0;
  deauthSent_ = 0;

  if (started_) esp_wifi_stop();
  esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
  if (err != ESP_OK) return failure(err);
  err = esp_wifi_start();
  if (err != ESP_OK) return failure(err);
  started_ = true;
  if (config.channel > 0) {
    err = esp_wifi_set_channel(config.channel, WIFI_SECOND_CHAN_NONE);
    if (err != ESP_OK) return failure(err);
  }
  wifi_promiscuous_filter_t filter{};
  filter.filter_mask = WIFI_PROMIS_FILTER_MASK_DATA;
  err = esp_wifi_set_promiscuous_filter(&filter);
  if (err != ESP_OK) return failure(err);
  probeInstance_ = this;
  err = esp_wifi_set_promiscuous_rx_cb(&WifiRadio::promiscuousCallback);
  if (err != ESP_OK) {
    probeInstance_ = nullptr;
    return failure(err);
  }
  err = esp_wifi_set_promiscuous(true);
  if (err != ESP_OK) {
    probeInstance_ = nullptr;
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    return failure(err);
  }
  eapolCapturing_ = true;
  return core::Status::ok();
}
core::Status WifiRadio::stopEapolCapture() {
  eapolCapturing_ = false;
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  probeInstance_ = nullptr;
  return core::Status::ok();
}
core::WifiRadioStatus WifiRadio::status() const {
  core::WifiRadioStatus out;
  out.initialized = initialized_;
  out.freeHeap = esp_get_free_heap_size();
  out.stationState = stationState_;
  out.deauthActive = deauthActive_;
  out.eapolCapturing = eapolCapturing_;
  out.deauthSent = deauthSent_;
  out.handshakesCaptured = handshakesCaptured_;
  out.pmkidsCaptured = pmkidsCaptured_;
  out.packetMonitoring = packetMonitoring_;
  out.beaconSpamming = beaconSpamming_;
  out.beaconsSent = beaconsSent_;
  out.authFlooding = authFlooding_;
  out.authFloodSent = authFloodSent_;
  out.captivePortalActive = captivePortalActive_;
  out.probeSniffing = probeSniffing_;
  out.probesCaptured = probesCaptured_;
  return out;
}

WifiRadio* WifiRadio::probeInstance_ = nullptr;

static int parseEapolKey(const std::uint8_t* payload, int length);
static bool hasPmkidInRsnie(const std::uint8_t* ie, int ieLen);

void WifiRadio::promiscuousCallback(void* buf,
                                    wifi_promiscuous_pkt_type_t type) {
  WifiRadio* self = probeInstance_;
  if (self == nullptr) return;

  // EAPOL capture processes data frames; probe scanning processes management frames.
  if (self->eapolCapturing_) {
    if (type != WIFI_PKT_DATA) return;
  } else {
    if (type != WIFI_PKT_MGMT) return;
  }

  const auto* pkt = static_cast<wifi_promiscuous_pkt_t*>(buf);
  if (pkt == nullptr) return;
  const std::uint8_t* payload = pkt->payload;
  const int length = pkt->rx_ctrl.sig_len;
  if (length < 24) return;

  const std::uint16_t frameControl =
      static_cast<std::uint16_t>(payload[0]) |
      (static_cast<std::uint16_t>(payload[1]) << 8);
  const std::uint8_t frameType =
      static_cast<std::uint8_t>((frameControl & 0x000C) >> 2);
  const std::uint8_t frameSubtype =
      static_cast<std::uint8_t>((frameControl & 0x00F0) >> 4);

  if (self->eapolCapturing_) {
    // Data frame: parse for EAPOL key frames.
    if (frameType != 2) return;
    const int msgNum = parseEapolKey(payload, length);
    if (msgNum == 0) return;

    // Source address (TA) is at offset 10 for data frames from AP to client,
    // or at offset 16 for client to AP. Use BSSID (offset 16) as target.
    core::MacAddress bssid;
    std::memcpy(bssid.bytes.data(), payload + 16, 6);
    bssid.valid = true;

    RadioEvent event;
    event.kind = RadioEvent::Kind::WifiEapol;
    std::memcpy(event.address, bssid.bytes.data(), 6);
    event.rssi = static_cast<std::int8_t>(pkt->rx_ctrl.rssi);
    event.channel = static_cast<std::uint8_t>(pkt->rx_ctrl.channel);
    event.length = 0;
    event.data[0] = static_cast<std::uint8_t>(msgNum);  // EAPOL message number 1-4

    // PMKID detection: scan for RSN IE (tag 0x30) in beacon/probe bodies.
    // EAPOL frames carry no IEs, but the AP's beacons do; we also opportunistically
    // scan any captured payload tail for a PMKID (16 non-zero bytes after AKM list).
    event.data[1] = 0;
    for (int pos = 24; pos + 2 <= length; ) {
      const std::uint8_t tag = payload[pos];
      const std::uint8_t tagLen = payload[pos + 1];
      if (pos + 2 + tagLen > length) break;
      if (tag == 0x30 && hasPmkidInRsnie(payload + pos + 2, tagLen)) {
        event.data[1] = 1;  // PMKID present
        break;
      }
      pos += 2 + tagLen;
    }
    if (xQueueSend(self->queue_, &event, 0) != pdTRUE) ++self->drops_;

    // Update handshake state for this BSSID.
    // This is called from ISR context; we just queue the event and let
    // the application worker update the state machine.
    (void)msgNum;
    (void)bssid;
  } else {
    // Probe scanning: management probe requests only.
    if (frameType != 0 || frameSubtype != 4) return;

    int position = 24;
    while (position + 2 <= length) {
      const std::uint8_t tag = payload[position];
      const std::uint8_t tagLength = payload[position + 1];
      if (position + 2 + tagLength > length) break;
      if (tag == 0 && tagLength > 0 && tagLength <= 32) {
        RadioEvent event;
        event.kind = RadioEvent::Kind::WifiProbe;
        std::memcpy(event.address, payload + 10, 6);
        event.rssi = static_cast<std::int8_t>(pkt->rx_ctrl.rssi);
        event.channel = static_cast<std::uint8_t>(pkt->rx_ctrl.channel);
        event.length = tagLength;
        std::memcpy(event.data, payload + position + 2, tagLength);
        if (xQueueSend(self->queue_, &event, 0) != pdTRUE) ++self->drops_;
        return;
      }
      position += 2 + tagLength;
    }
  }
}

// ---------------------------------------------------------------------------
// 802.11 deauthentication frame construction
// ---------------------------------------------------------------------------
// Deauth frame body (24-byte header + 2-byte reason code).
static constexpr std::uint8_t kDeauthFrame[] = {
  0xC0, 0x00,   // Frame Control: Deauthentication, Management
  0x00, 0x00,   // Duration
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,  // Destination (broadcast)
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // Source (filled at runtime)
  0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,  // BSSID (filled at runtime)
  0x00, 0x00,   // Fragment & sequence
  0x07, 0x00,   // Reason code: Class 3 frame from non-associated station
};

void WifiRadio::fillDeauthFrame(std::uint8_t* out,
                                const std::uint8_t* bssid,
                                const std::uint8_t* srcMac) {
  std::memcpy(out, kDeauthFrame, sizeof(kDeauthFrame));
  std::memcpy(out + 4, bssid, 6);   // Destination = BSSID
  std::memcpy(out + 10, srcMac, 6); // Source = our MAC
  std::memcpy(out + 16, bssid, 6);  // BSSID
}

// ---------------------------------------------------------------------------
// EAPOL / WPA key frame parsing
// ---------------------------------------------------------------------------
// EAPOL Key frame offsets within the 802.11 data frame payload after LLC/SNAP.
// Ethernet type 0x888E (EAPOL) follows the 6-byte SNAP header:
//   AA AA 03 00 00 00 88 8E
static constexpr std::uint8_t kEapolSnap[] = {0xAA, 0xAA, 0x03, 0x00, 0x00, 0x00};
static constexpr std::uint16_t kEapolEtherType = 0x888E;

// EAPOL Key Descriptor types (WPA key descriptor)
static constexpr std::uint8_t kEapolKeyWpa = 1;
static constexpr std::uint8_t kEapolKeyWpa2 = 2;

// Key Information bit masks (WPA2)
static constexpr std::uint16_t kKeyInfoAkmodePsk = 0x0002;
static constexpr std::uint16_t kKeyInfoInstall = 0x0040;
static constexpr std::uint16_t kKeyInfoKeyAck = 0x0100;
static constexpr std::uint16_t kKeyInfoKeyMic = 0x0200;
static constexpr std::uint16_t kKeyInfoSecure = 0x0400;
static constexpr std::uint16_t kKeyInfoError = 0x0800;
static constexpr std::uint16_t kKeyInfoRequest = 0x1000;
static constexpr std::uint16_t kKeyInfoEncrypted = 0x2000;

// Key descriptor version bits indicate WPA (1) vs WPA2 (2).
static constexpr std::uint16_t kKeyDescriptorVersionMask = 0x0007;

// Parse a WPA/EAPOL Key frame from an 802.11 data frame payload.
// Returns the EAPOL handshake message number (1-4) or 0 if not a handshake frame.
static int parseEapolKey(const std::uint8_t* payload, int length) {
  if (length < 24 + 6 + 2 + 5) return 0;  // 802.11 hdr + SNAP + ethertype + key info min

  // Skip 802.11 header (24 bytes)
  const std::uint8_t* frame = payload + 24;
  int remaining = length - 24;

  // QoS control field (2 bytes) if present (data subtype bit 7)
  const std::uint16_t fc =
      static_cast<std::uint16_t>(frame[0]) | (static_cast<std::uint16_t>(frame[1]) << 8);
  const std::uint8_t subtype = static_cast<std::uint8_t>((fc & 0x00F0) >> 4);
  const bool qos = (subtype == 8);  // QoS data
  const int qosCtrlLen = qos ? 2 : 0;
  frame += qosCtrlLen;
  remaining -= qosCtrlLen;

  // LLC/SNAP header: DSAP, SSAP, Control, OUI(3), PID(2) = 6 bytes, then EtherType(2)
  if (remaining < 8) return 0;
  if (std::memcmp(frame, kEapolSnap, 6) != 0) return 0;
  frame += 6;
  remaining -= 6;
  const std::uint16_t ethertype =
      static_cast<std::uint16_t>(frame[0]) | (static_cast<std::uint16_t>(frame[1]) << 8);
  if (ethertype != kEapolEtherType) return 0;
  frame += 2;
  remaining -= 2;

  // EAPOL header: version(1), type(1), length(2)
  if (remaining < 4) return 0;
  const std::uint8_t eapolVersion = frame[0];
  const std::uint8_t eapolType = frame[1];
  const std::uint16_t eapolLength =
      static_cast<std::uint16_t>(frame[2]) | (static_cast<std::uint16_t>(frame[3]) << 8);
  frame += 4;
  remaining -= 4;
  if (eapolType != 3) return 0;  // Not EAPOL-Key
  if (remaining < 5) return 0;

  // WPA Key descriptor: descriptor type(1), key info(2), key length(1), ...
  const std::uint8_t descriptorType = frame[0];
  if (descriptorType != kEapolKeyWpa && descriptorType != kEapolKeyWpa2) return 0;
  const std::uint16_t keyInfo =
      static_cast<std::uint16_t>(frame[1]) | (static_cast<std::uint16_t>(frame[2]) << 8);
  const std::uint8_t keyLength = frame[3];  // not used here
  (void)keyLength;
  frame += 5;
  remaining -= 5;

  // Key information bits
  const bool keyAck = (keyInfo & kKeyInfoKeyAck) != 0;
  const bool keyMic = (keyInfo & kKeyInfoKeyMic) != 0;
  const bool install = (keyInfo & kKeyInfoInstall) != 0;
  const bool encrypted = (keyInfo & kKeyInfoEncrypted) != 0;
  (void)eapolVersion;
  (void)eapolLength;
  (void)encrypted;

  // Determine handshake message number:
  //   M1: AP->client, keyAck=0, keyMic=0, install=0
  //   M2: client->AP, keyAck=1, keyMic=0, install=0
  //   M3: AP->client, keyAck=1, keyMic=1, install=1 (or install=0 for WPA)
  //   M4: client->AP, keyAck=0, keyMic=1, install=0
  if (!keyAck && !keyMic && !install) return 1;          // M1
  if (keyAck && !keyMic && !install) return 2;           // M2
  if (keyAck && keyMic && install) return 3;             // M3 (WPA2)
  if (keyAck && keyMic && !install) return 3;            // M3 (WPA)
  if (!keyAck && keyMic && !install) return 4;           // M4
  return 0;
}

// ---------------------------------------------------------------------------
// PMKID detection in RSN IE
// ---------------------------------------------------------------------------
static bool hasPmkidInRsnie(const std::uint8_t* ie, int ieLen) {
  // RSN IE: tag 0x30, length, version(2), group cipher(4), pairwise cipher count(2),
  // pairwise ciphers(n), akm count(2), akms(n), capabilities(2), PMKID(16 optional)
  if (ieLen < 4) return false;
  int p = 4;  // after version
  // group cipher (4 bytes)
  if (p + 4 > ieLen) return false;
  p += 4;
  // pairwise cipher count
  if (p + 2 > ieLen) return false;
  const std::uint16_t pairCount =
      static_cast<std::uint16_t>(ie[p]) | (static_cast<std::uint16_t>(ie[p + 1]) << 8);
  p += 2;
  p += pairCount * 4;
  if (p > ieLen) return false;
  // AKM count
  if (p + 2 > ieLen) return false;
  const std::uint16_t akmCount =
      static_cast<std::uint16_t>(ie[p]) | (static_cast<std::uint16_t>(ie[p + 1]) << 8);
  p += 2;
  p += akmCount * 4;
  if (p > ieLen) return false;
  // capabilities (2 bytes)
  p += 2;
  if (p > ieLen) return false;
  // PMKID (16 bytes) if present
  if (p + 16 <= ieLen) {
    // Check PMKID is not all zeros
    for (int i = 0; i < 16; ++i) {
      if (ie[p + i] != 0) return true;
    }
  }
  return false;
}

void WifiRadio::stationEventHandler(void* arg, esp_event_base_t event_base,
                                    int32_t event_id, void* event_data) {
  WifiRadio* self = static_cast<WifiRadio*>(arg);
  if (self == nullptr) return;

  if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
    ESP_LOGI("FIG2-WIFI", "Station interface started");
  } else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_CONNECTED) {
    self->stationConnecting_ = false;
    self->stationConnected_ = true;
    self->stationState_ = core::WifiStationState::Connected;
    ESP_LOGI("FIG2-WIFI", "Station connected to AP");
  } else if (event_base == WIFI_EVENT &&
             event_id == WIFI_EVENT_STA_DISCONNECTED) {
    auto* reason = static_cast<wifi_event_sta_disconnected_t*>(event_data);
    self->stationConnecting_ = false;
    self->stationConnected_ = false;
    self->stationState_ = core::WifiStationState::Disconnected;
    ESP_LOGW("FIG2-WIFI", "Station disconnected (reason=%d)",
             reason ? static_cast<int>(reason->reason) : -1);
  } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
    self->stationState_ = core::WifiStationState::Connected;
    ESP_LOGI("FIG2-WIFI", "Station got IP address");
  }
}

core::Status WifiRadio::startProbeCapture() {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  if (apActive_) {
    return core::Status::fail(core::ErrorCode::Busy,
                              "rogue AP is already active");
  }
  if (!started_) {
    const esp_err_t startError = esp_wifi_start();
    if (startError != ESP_OK) return failure(startError);
    started_ = true;
  }
  scanning_ = false;

  wifi_promiscuous_filter_t filter{};
  filter.filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT;
  esp_err_t err = esp_wifi_set_promiscuous_filter(&filter);
  if (err != ESP_OK) return failure(err);

  probeInstance_ = this;
  err = esp_wifi_set_promiscuous_rx_cb(&WifiRadio::promiscuousCallback);
  if (err != ESP_OK) {
    probeInstance_ = nullptr;
    return failure(err);
  }
  err = esp_wifi_set_channel(1, WIFI_SECOND_CHAN_NONE);
  if (err != ESP_OK) {
    probeInstance_ = nullptr;
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    return failure(err);
  }
  err = esp_wifi_set_promiscuous(true);
  if (err != ESP_OK) {
    probeInstance_ = nullptr;
    esp_wifi_set_promiscuous_rx_cb(nullptr);
    return failure(err);
  }
  capturing_ = true;
  return core::Status::ok();
}

core::Status WifiRadio::stopProbeCapture() {
  if (!capturing_) {
    probeInstance_ = nullptr;
    return core::Status::ok();
  }
  esp_wifi_set_promiscuous(false);
  esp_wifi_set_promiscuous_rx_cb(nullptr);
  probeInstance_ = nullptr;
  capturing_ = false;
  return core::Status::ok();
}

core::Status WifiRadio::startRogueAp(std::string_view ssid,
                                     std::uint8_t channel) {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  if (ssid.empty() || ssid.size() > core::kWifiMaxSsidBytes) {
    return core::Status::fail(core::ErrorCode::InvalidArgument,
                              "SSID must contain 1-32 bytes");
  }
  stopProbeCapture();
  scanning_ = false;
  if (started_) {
    esp_wifi_stop();
    started_ = false;
  }
  if (apNetif_ == nullptr) {
    apNetif_ = esp_netif_create_default_wifi_ap();
    if (apNetif_ == nullptr) {
      return core::Status::fail(core::ErrorCode::AllocationFailed,
                                "AP netif allocation failed");
    }
  }

  esp_err_t err = esp_wifi_set_mode(WIFI_MODE_AP);
  if (err != ESP_OK) return failure(err);

  wifi_config_t config{};
  config.ap.ssid_len = static_cast<std::uint8_t>(ssid.size());
  std::memcpy(config.ap.ssid, ssid.data(), ssid.size());
  config.ap.channel = core::isValidWifiChannel(channel) ? channel : 1;
  config.ap.authmode = WIFI_AUTH_OPEN;
  config.ap.max_connection = 4;
  config.ap.beacon_interval = 100;
  err = esp_wifi_set_config(WIFI_IF_AP, &config);
  if (err != ESP_OK) return failure(err);
  err = esp_wifi_start();
  if (err != ESP_OK) return failure(err);
  started_ = true;
  apActive_ = true;
  return core::Status::ok();
}

core::Status WifiRadio::stopRogueAp() {
  if (!apActive_) return core::Status::ok();
  if (started_) esp_wifi_stop();
  started_ = false;
  apActive_ = false;
  const esp_err_t modeError = esp_wifi_set_mode(WIFI_MODE_STA);
  if (modeError != ESP_OK) return failure(modeError);
  const esp_err_t startError = esp_wifi_start();
  if (startError != ESP_OK) return failure(startError);
  started_ = true;
  return core::Status::ok();
}

core::Status WifiRadio::poll() {
  if (!started_ || !scanning_) return core::Status::ok();
  wifi_scan_config_t config{};
  config.scan_type = activeScan_ ? WIFI_SCAN_TYPE_ACTIVE : WIFI_SCAN_TYPE_PASSIVE;
  if (!activeScan_) config.scan_time.passive = 120;
  config.show_hidden = true;
  esp_err_t err = esp_wifi_scan_start(&config, true);
  if (err != ESP_OK) return failure(err);
  std::uint16_t count = 0;
  err = esp_wifi_scan_get_ap_num(&count);
  if (err != ESP_OK) return failure(err);
  constexpr std::uint16_t kMaxResults = 48;
  wifi_ap_record_t records[kMaxResults]{};
  count = std::min(count, kMaxResults);
  err = esp_wifi_scan_get_ap_records(&count, records);
  if (err != ESP_OK) return failure(err);
  for (std::uint16_t i = 0; i < count; ++i) {
    RadioEvent event;
    event.kind = RadioEvent::Kind::WifiAp;
    std::memcpy(event.address, records[i].bssid, 6);
    event.rssi = records[i].rssi;
    event.channel = records[i].primary;
    event.auth = static_cast<std::uint8_t>(records[i].authmode);
    event.length = static_cast<std::uint8_t>(strnlen(
        reinterpret_cast<const char*>(records[i].ssid), 32));
    std::memcpy(event.data, records[i].ssid, event.length);
    if (xQueueSend(queue_, &event, 0) != pdTRUE) ++drops_;
  }
  return core::Status::ok();
}

BleRadio* BleRadio::instance_ = nullptr;
core::Status BleRadio::init(const core::RadioInitPolicy&) {
  if (initialized_) return core::Status::ok();
  if (instance_ && instance_ != this) return core::Status::fail(core::ErrorCode::Busy);
  (void)esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
  esp_bt_controller_config_t config = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
  esp_err_t err = esp_bt_controller_init(&config);
  if (err != ESP_OK) return failure(err);
  err = esp_bt_controller_enable(ESP_BT_MODE_BLE);
  if (err != ESP_OK) { esp_bt_controller_deinit(); return failure(err); }
  err = esp_bluedroid_init();
  if (err == ESP_OK) err = esp_bluedroid_enable();
  if (err != ESP_OK) {
    esp_bluedroid_deinit();
    esp_bt_controller_disable();
    esp_bt_controller_deinit();
    return failure(err);
  }
  instance_ = this;
  initialized_ = true;
  err = esp_ble_gap_register_callback(gapCallback);
  if (err != ESP_OK) { stop(); return failure(err); }
  return core::Status::ok();
}
core::Status BleRadio::start() {
  if (!initialized_) return core::Status::fail(core::ErrorCode::NotReady);
  started_ = true;
  return core::Status::ok();
}
core::Status BleRadio::stop() {
  scanning_ = false;
  if (started_) esp_ble_gap_stop_scanning();
  started_ = false;
  instance_ = nullptr;
  if (initialized_) {
    esp_bluedroid_disable();
    esp_bluedroid_deinit();
    esp_bt_controller_disable();
    esp_bt_controller_deinit();
  }
  initialized_ = false;
  return core::Status::ok();
}
core::Status BleRadio::startScan(const core::BleScanRequest& request) {
  if (!started_) return core::Status::fail(core::ErrorCode::NotReady);
  esp_ble_scan_params_t params{};
  params.scan_type = request.active ? BLE_SCAN_TYPE_ACTIVE : BLE_SCAN_TYPE_PASSIVE;
  params.own_addr_type = BLE_ADDR_TYPE_PUBLIC;
  params.scan_filter_policy = BLE_SCAN_FILTER_ALLOW_ALL;
  params.scan_interval = 0x80;
  params.scan_window = 0x40;
  params.scan_duplicate = BLE_SCAN_DUPLICATE_DISABLE;
  scanning_ = true;
  esp_err_t err = esp_ble_gap_set_scan_params(&params);
  if (err != ESP_OK) { scanning_ = false; return failure(err); }
  return core::Status::ok();
}
core::Status BleRadio::stopScan() {
  scanning_ = false;
  if (started_) esp_ble_gap_stop_scanning();
  return core::Status::ok();
}
core::Status BleRadio::startBeacon(const core::BleBeaconConfig&) { return disabled(); }
core::Status BleRadio::stopBeacon() { return core::Status::ok(); }
core::Status BleRadio::startSpoofer(const core::BleSpooferConfig&) { return disabled(); }
core::Status BleRadio::stopSpoofer() { return core::Status::ok(); }
core::Status BleRadio::startPredator(const core::BlePredatorConfig&) { return disabled(); }
core::Status BleRadio::stopPredator() { return core::Status::ok(); }
core::Status BleRadio::startJammer(const core::BleJammerConfig&) { return disabled(); }
core::Status BleRadio::stopJammer() { return core::Status::ok(); }
core::BleRadioStatus BleRadio::status() const {
  core::BleRadioStatus out;
  out.initialized = initialized_;
  out.hostUp = started_;
  out.freeHeap = esp_get_free_heap_size();
  return out;
}
void BleRadio::gapCallback(esp_gap_ble_cb_event_t event,
                           esp_ble_gap_cb_param_t* param) {
  if (instance_) instance_->onGap(event, param);
}
void BleRadio::onGap(esp_gap_ble_cb_event_t event,
                     esp_ble_gap_cb_param_t* param) {
  if (event == ESP_GAP_BLE_SCAN_PARAM_SET_COMPLETE_EVT && scanning_) {
    if (param->scan_param_cmpl.status == ESP_BT_STATUS_SUCCESS) {
      const auto err = esp_ble_gap_start_scanning(0);
      if (err != ESP_OK) {
        scanning_ = false;
        ESP_LOGE("FIG2-BLE", "Starting scan failed: %s", esp_err_to_name(err));
      }
    } else {
      scanning_ = false;
      ESP_LOGE("FIG2-BLE", "Setting scan parameters failed: %d",
               static_cast<int>(param->scan_param_cmpl.status));
    }
  }
  if (event == ESP_GAP_BLE_SCAN_START_COMPLETE_EVT &&
      param->scan_start_cmpl.status != ESP_BT_STATUS_SUCCESS) {
    scanning_ = false;
    ESP_LOGE("FIG2-BLE", "Scan start failed: %d",
             static_cast<int>(param->scan_start_cmpl.status));
  }
  if (event != ESP_GAP_BLE_SCAN_RESULT_EVT || !scanning_ ||
      param->scan_rst.search_evt != ESP_GAP_SEARCH_INQ_RES_EVT) return;
  RadioEvent out;
  out.kind = RadioEvent::Kind::BleAdvertisement;
  std::memcpy(out.address, param->scan_rst.bda, 6);
  out.rssi = static_cast<std::int8_t>(param->scan_rst.rssi);
  out.addressType = static_cast<std::uint8_t>(param->scan_rst.ble_addr_type);
  const int length = param->scan_rst.adv_data_len + param->scan_rst.scan_rsp_len;
  out.length = static_cast<std::uint8_t>(std::min<int>(length, sizeof(out.data)));
  std::memcpy(out.data, param->scan_rst.ble_adv, out.length);
  if (xQueueSend(queue_, &out, 0) != pdTRUE)
    drops_.fetch_add(1, std::memory_order_relaxed);
}

}  // namespace figlicious::app
