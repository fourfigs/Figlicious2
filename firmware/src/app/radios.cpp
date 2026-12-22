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
core::Status WifiRadio::startStationScan(const core::WifiStationScanConfig&) { return disabled(); }
core::Status WifiRadio::stopStationScan() { return core::Status::ok(); }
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
core::Status WifiRadio::startBeaconSpam(const core::BeaconSpamConfig&) { return disabled(); }
core::Status WifiRadio::stopBeaconSpam() { return core::Status::ok(); }
core::Status WifiRadio::startDeauth(const core::WifiDeauthConfig&) { return disabled(); }
core::Status WifiRadio::stopDeauth() { return core::Status::ok(); }
core::WifiRadioStatus WifiRadio::status() const {
  core::WifiRadioStatus out;
  out.initialized = initialized_;
  out.freeHeap = esp_get_free_heap_size();
  out.stationState = stationState_;
  return out;
}

WifiRadio* WifiRadio::probeInstance_ = nullptr;

void WifiRadio::promiscuousCallback(void* buf,
                                    wifi_promiscuous_pkt_type_t type) {
  WifiRadio* self = probeInstance_;
  if (self == nullptr || type != WIFI_PKT_MGMT) return;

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
