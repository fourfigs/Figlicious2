#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string_view>

#include "core/ble/ble_radio.hpp"
#include "core/wifi/wifi_radio.hpp"
#include "esp_gap_ble_api.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

namespace figlicious::app {

// Fixed-size records cross the controller callback boundary. No core objects,
// allocation, filesystem I/O or display work runs in a radio callback.
struct RadioEvent {
  enum class Kind : std::uint8_t {
    WifiAp,
    WifiProbe,
    WifiEapol,
    BleAdvertisement
  } kind{};
  std::uint8_t address[6]{};
  std::int8_t rssi{0};
  std::uint8_t channel{0};
  std::uint8_t auth{0};
  std::uint8_t addressType{0};
  std::uint8_t length{0};
  std::uint8_t data[64]{};
};

class WifiRadio final : public core::IWifiRadio {
 public:
  explicit WifiRadio(QueueHandle_t queue) : queue_(queue) {}
  core::Status init(const core::RadioInitPolicy&) override;
  core::Status start() override;
  core::Status stop() override;
  core::Status setChannel(std::uint8_t) override;
  core::Status startScan(const core::WifiScanRequest&) override;
  core::Status stopScan() override;
  core::Status startStationScan(const core::WifiStationScanConfig&) override;
  core::Status stopStationScan() override;
  core::Status startStationConnect(std::string_view ssid, std::string_view password,
                                   const std::uint8_t* bssid) override;
  core::Status stopStation() override;
  core::Status stationStatus() const override;
  core::Status startBeaconSpam(const core::BeaconSpamConfig&) override;
  core::Status stopBeaconSpam() override;
  core::Status startDeauth(const core::WifiDeauthConfig&) override;
  core::Status stopDeauth() override;
  core::Status startEapolCapture(const core::EapolCaptureConfig&) override;
  core::Status stopEapolCapture() override;
  core::Status startPacketMonitor(const core::PacketMonitorConfig&) override;
  core::Status stopPacketMonitor() override;
  core::Status startAuthFlood(const core::AuthFloodConfig&) override;
  core::Status stopAuthFlood() override;
  core::Status startCaptivePortal(const core::CaptivePortalConfig&) override;
  core::Status stopCaptivePortal() override;
  core::Status startProbeSniffer(const core::ProbeSnifferConfig&) override;
  core::Status stopProbeSniffer() override;
  core::WifiRadioStatus status() const override;
  // Called only from the application worker. Scan results are copied to queue.
  core::Status poll();
  bool scanning() const { return scanning_; }
  std::uint32_t drops() const { return drops_.load(std::memory_order_relaxed); }

  // Good Karma support. Probe capture and the rogue AP are mutually exclusive
  // with the discovery scanner; the application worker owns the transitions.
  core::Status startProbeCapture();
  core::Status stopProbeCapture();
  core::Status startRogueAp(std::string_view ssid, std::uint8_t channel);
  core::Status stopRogueAp();
  bool probeCapturing() const { return capturing_; }
  bool rogueApActive() const { return apActive_; }

  // Deauth frame construction helper (public for main.cpp use).
  static void fillDeauthFrame(std::uint8_t* out,
                              const std::uint8_t* bssid,
                              const std::uint8_t* srcMac);

 private:
  static void promiscuousCallback(void* buf, wifi_promiscuous_pkt_type_t type);
  static void stationEventHandler(void* arg, esp_event_base_t event_base,
                                  int32_t event_id, void* event_data);
  static WifiRadio* probeInstance_;

  QueueHandle_t queue_{};
  esp_netif_t* netif_{nullptr};
  esp_netif_t* apNetif_{nullptr};
  bool initialized_{false};
  bool started_{false};
  bool scanning_{false};
  bool activeScan_{false};
  bool capturing_{false};
  bool apActive_{false};
  bool stationConnecting_{false};
  bool stationConnected_{false};
  core::WifiStationState stationState_{core::WifiStationState::Disconnected};
  char stationSsid_[33]{};
  bool deauthActive_{false};
  bool eapolCapturing_{false};
  std::uint32_t deauthSent_{0};
  std::uint32_t handshakesCaptured_{0};
  std::uint32_t pmkidsCaptured_{0};
  core::EapolCaptureConfig eapolConfig_{};
  std::uint8_t deauthChannel_{0};
  TickType_t deauthNextTick_{0};
  // New Wi-Fi modules (station scan, packet monitor, beacon spam, auth flood,
  // captive portal, probe sniffer).
  bool stationScanning_{false};
  bool packetMonitoring_{false};
  bool beaconSpamming_{false};
  bool beaconChannelHop_{false};
  std::uint8_t beaconHopIndex_{0};
  std::uint32_t beaconsSent_{0};
  bool authFlooding_{false};
  std::uint32_t authFloodSent_{0};
  core::MacAddress authFloodTarget_{};
  std::uint8_t authFloodChannel_{0};
  std::uint32_t authFloodBurst_{10};
  TickType_t authFloodNextTick_{0};
  bool captivePortalActive_{false};
  std::string captivePortalSsid_{};
  std::uint8_t captivePortalChannel_{1};
  std::uint8_t captivePortalMaxClients_{4};
  bool probeSniffing_{false};
  std::uint32_t probesCaptured_{0};
  std::atomic<std::uint32_t> drops_{0};
};

class BleRadio final : public core::IBleRadio {
 public:
  explicit BleRadio(QueueHandle_t queue) : queue_(queue) {}
  core::Status init(const core::RadioInitPolicy&) override;
  core::Status start() override;
  core::Status stop() override;
  core::Status startScan(const core::BleScanRequest&) override;
  core::Status stopScan() override;
  core::Status startBeacon(const core::BleBeaconConfig&) override;
  core::Status stopBeacon() override;
  core::Status startSpoofer(const core::BleSpooferConfig&) override;
  core::Status stopSpoofer() override;
  core::Status startPredator(const core::BlePredatorConfig&) override;
  core::Status stopPredator() override;
  core::Status startJammer(const core::BleJammerConfig&) override;
  core::Status stopJammer() override;
  core::BleRadioStatus status() const override;
  bool scanning() const { return scanning_; }
  std::uint32_t drops() const { return drops_.load(std::memory_order_relaxed); }
 private:
  static void gapCallback(esp_gap_ble_cb_event_t event,
                          esp_ble_gap_cb_param_t* param);
  void onGap(esp_gap_ble_cb_event_t event, esp_ble_gap_cb_param_t* param);
  QueueHandle_t queue_{};
  bool initialized_{false};
  bool started_{false};
  std::atomic<bool> scanning_{false};
  std::atomic<std::uint32_t> drops_{0};
  static BleRadio* instance_;
};

}  // namespace figlicious::app
