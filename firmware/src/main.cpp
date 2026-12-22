#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>

#include "app/radios.hpp"
#include "app/ble_fields.hpp"
#include "board/board_profile.hpp"
#include "bsp/backlight.hpp"
#include "bsp/display.hpp"
#include "bsp/gnss_cyd2usb.hpp"
#include "bsp/gps_module.hpp"
#include "bsp/sd_card.hpp"
#include "bsp/touch.hpp"
#include "ui/app_screen.hpp"
#include "collections_eap.h"
#include "good_karma.h"
#include "captive_portal.h"
#include "utils.h"
#include "touch_buttons.h"
#include "wifi_fixeruppers.h"
#include "gps.h"
#include "core/ble/ble_subsystem.hpp"
#include "core/drone/drone_detect.hpp"
#include "core/wardriver.hpp"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include "nvs_flash.h"

void runDiagnostics(void);

#ifndef FIGLICIOUS_BACKLIGHT_ACTIVE_LOW
#define FIGLICIOUS_BACKLIGHT_ACTIVE_LOW 0
#endif

namespace figlicious::app {
namespace {
constexpr const char* kTag = "FIG2";

// --- Wi-Fi credential storage (NVS) ---------------------------------------
// Credentials are stored keyed by a hash of the SSID so reconnect can look
// them up without a password entry screen.
inline std::uint32_t ssidHash(std::string_view ssid) {
  std::uint32_t h = 2166136261u;
  for (unsigned char c : ssid) {
    h ^= c;
    h *= 16777619u;
  }
  return h;
}

inline bool nvsGetWifiPassword(std::string_view ssid, char* out,
                               std::size_t outSize) {
  char key[16];
  std::snprintf(key, sizeof(key), "wifi%08lX",
                static_cast<unsigned long>(ssidHash(ssid)));
  nvs_handle_t nvs;
  if (nvs_open("figlicious", NVS_READONLY, &nvs) != ESP_OK) return false;
  size_t len = 0;
  esp_err_t err = nvs_get_str(nvs, key, nullptr, &len);
  nvs_close(nvs);
  if (err != ESP_OK || len == 0 || len > outSize) return false;
  if (nvs_open("figlicious", NVS_READONLY, &nvs) != ESP_OK) return false;
  err = nvs_get_str(nvs, key, out, &len);
  nvs_close(nvs);
  return err == ESP_OK;
}

inline void nvsSetWifiPassword(std::string_view ssid,
                               std::string_view password) {
  char key[16];
  std::snprintf(key, sizeof(key), "wifi%08lX",
                static_cast<unsigned long>(ssidHash(ssid)));
  nvs_handle_t nvs;
  if (nvs_open("figlicious", NVS_READWRITE, &nvs) != ESP_OK) return;
  nvs_set_str(nvs, key, password.data());
  nvs_commit(nvs);
  nvs_close(nvs);
}

inline void nvsClearWifiPassword(std::string_view ssid) {
  char key[16];
  std::snprintf(key, sizeof(key), "wifi%08lX",
                static_cast<unsigned long>(ssidHash(ssid)));
  nvs_handle_t nvs;
  if (nvs_open("figlicious", NVS_READWRITE, &nvs) != ESP_OK) return;
  nvs_erase_key(nvs, key);
  nvs_commit(nvs);
  nvs_close(nvs);
}
#ifndef FIGLICIOUS_EVENT_QUEUE_CAPACITY
#define FIGLICIOUS_EVENT_QUEUE_CAPACITY 64
#endif
#ifndef FIGLICIOUS_OBSERVATION_CAPACITY
#define FIGLICIOUS_OBSERVATION_CAPACITY 64
#endif
static_assert(FIGLICIOUS_EVENT_QUEUE_CAPACITY >= 16 &&
              FIGLICIOUS_EVENT_QUEUE_CAPACITY <= 256);
static_assert(FIGLICIOUS_OBSERVATION_CAPACITY >= 16 &&
              FIGLICIOUS_OBSERVATION_CAPACITY <= 256);

double haversineMeters(double lat1, double lon1, double lat2, double lon2) {
  constexpr double kPi = 3.14159265358979323846;
  constexpr double kEarthRadius = 6371000.0;
  const double dLat = (lat2 - lat1) * kPi / 180.0;
  const double dLon = (lon2 - lon1) * kPi / 180.0;
  const double a = std::sin(dLat / 2) * std::sin(dLat / 2) +
                   std::cos(lat1 * kPi / 180.0) *
                       std::cos(lat2 * kPi / 180.0) *
                       std::sin(dLon / 2) * std::sin(dLon / 2);
  const double c = 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
  return kEarthRadius * c;
}

class Clock final : public core::IClock {
 public:
  core::SystemTime nowUtc() const override {
    const auto now = std::time(nullptr);
    return now >= 1577836800 ? std::chrono::system_clock::from_time_t(now)
                             : core::SystemTime{};
  }
  core::SteadyTime nowMonotonic() const override {
    return core::SteadyTime(std::chrono::microseconds(esp_timer_get_time()));
  }
};
class Log final : public core::ILogSink {
 public:
  void setSd(bool value) { sdReady_ = value; }
  void write(const core::LogRecord& record) override {
    ESP_LOGI(kTag, "%s", record.message.c_str());
    if (!sdReady_) return;
    if (FILE* file = std::fopen("/sdcard/figlicious.log", "a")) {
      std::fprintf(file, "%lld,%s\n",
                   static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                       record.monotonic.time_since_epoch()).count()),
                   record.message.c_str());
      std::fclose(file);
    }
  }
 private:
  bool sdReady_{false};
};
using View = ui::Snapshot;
enum class Command : std::uint8_t {
  Wifi, Ble, Active, Visibility, Export, DeviceFilter, DevicePrevious,
  DeviceNext, Theme, SetTheme, KarmaEnter, KarmaLeave, KarmaPrevious,
  KarmaNext, KarmaAttack, KarmaFirst, KarmaSecond,
  Wardrive, LoRa, Upload, WifiConnect, WifiDeauth, WifiEapolCapture,
  WifiSelectTarget, WifiSelectClient, WifiStopDeauth, WifiStopEapolCapture
};
struct QueuedCommand {
  Command command{};
  core::MacAddress address{};
  int value{0};
};

class Runtime final {
 public:
  Runtime() : queue_(xQueueCreate(FIGLICIOUS_EVENT_QUEUE_CAPACITY,
                                 sizeof(RadioEvent))),
              commands_(xQueueCreate(8, sizeof(QueuedCommand))),
              mutex_(xSemaphoreCreateMutex()),
              alerts_([this](const core::Alert& alert) {
                message(alert.detail.empty() ? alert.subject.c_str() : alert.detail.c_str());
              }),
              wifiRadio_(queue_), bleRadio_(queue_),
              wifi_(&wifiRadio_, &log_, &alerts_, &clock_),
              ble_(&bleRadio_, nullptr, &log_, &alerts_, &clock_),
              wardriver_(clock_, &log_, &alerts_),
              drone_(droneConfig(), &log_, &alerts_, &clock_) {
    nvs_handle_t nvs;
    if (nvs_open("figlicious", NVS_READONLY, &nvs) == ESP_OK) {
      std::uint8_t value;
      if (nvs_get_u8(nvs, "wifi", &value) == ESP_OK) view_.wifiEnabled = value;
      if (nvs_get_u8(nvs, "ble", &value) == ESP_OK) view_.bleEnabled = value;
      if (nvs_get_u8(nvs, "dark", &value) == ESP_OK) view_.darkTheme = value != 0;
      if (nvs_get_u8(nvs, "labet", &value) == ESP_OK) view_.labOnlyTestsEnabled = value != 0;
      nvs_close(nvs);
    }
    wardriver_.setWifiSubsystem(&wifi_);
    wardriver_.setBleSubsystem(&ble_);
    core::DedupPolicy policy;
    policy.capacity = FIGLICIOUS_OBSERVATION_CAPACITY;
    policy.overflowPolicy = core::DedupOverflowPolicy::EvictOldest;
    wardriver_.setWifiDedupPolicy(policy);
    wardriver_.setBleDedupPolicy(policy);
    wardriver_.setDroneDedupPolicy(policy);
    drone_.setSightingSink([this](const core::DroneSighting& sighting) {
      wardriver_.onDroneSighting(sighting);
    });
  }
  bool ready() const { return queue_ && commands_ && mutex_; }
  core::WifiStationState stationState() const {
    return wifiRadio_.status().stationState;
  }
  void setSd(bool value) { sdReady_ = value; view_.sdUp = value; log_.setSd(value); }
  void setScreen(int width, int height) { screenW_ = width; screenH_ = height; }
  void send(Command value, core::MacAddress address = {}, int arg = 0) {
    const QueuedCommand command{value, address, arg};
    if (xQueueSend(commands_, &command, 0) != pdTRUE)
      ESP_LOGW(kTag, "UI command queue full");
  }
  View snapshot() {
    View out;
    if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
      out = view_;
      out.labOnlyTestsEnabled = view_.labOnlyTestsEnabled;
      out.gpsEnabled = gpsEnabled_;
      const auto& gstatus = gpsMonitor_.status();
      if (gstatus.lastFix.has_value() && gstatus.lastFix->valid) {
        const auto& fix = *gstatus.lastFix;
        out.gpsHasFix = true;
        out.gpsLatitude = fix.latitude;
        out.gpsLongitude = fix.longitude;
        out.gpsAltitude = fix.altitudeMeters;
        out.gpsSpeed = 0.0;
        out.gpsCourse = 0.0;
        out.gpsSatellites = fix.quality.satellites;
        out.gpsHdop = fix.quality.hdop;
        out.gpsFixQuality = static_cast<int>(fix.type == core::GpsFixType::ThreeD ? 4 :
                                               fix.type == core::GpsFixType::TwoD ? 1 : 0);
        if (fix.type == core::GpsFixType::ThreeD)
          std::snprintf(out.gpsStatusText, sizeof(out.gpsStatusText), "3D");
        else if (fix.type == core::GpsFixType::TwoD)
          std::snprintf(out.gpsStatusText, sizeof(out.gpsStatusText), "2D");
        else
          std::snprintf(out.gpsStatusText, sizeof(out.gpsStatusText), "NO FIX");
      } else {
        out.gpsHasFix = false;
        std::snprintf(out.gpsStatusText, sizeof(out.gpsStatusText), "NO FIX");
      }
      out.wardriveActive = wardriveActive_;
      out.loraActive = loraActive_;
      out.uploadActive = uploadActive_;
      out.batteryPercent = batteryPercent_;
      // EAPOL / deauth state
      const auto rs = wifiRadio_.status();
      out.eapolCapturing = rs.eapolCapturing;
      out.eapolDeauthActive = rs.deauthActive;
      out.handshakesCaptured = rs.handshakesCaptured;
      out.pmkidsCaptured = rs.pmkidsCaptured;
      out.deauthSent = rs.deauthSent;
      out.eapolTargetCount = eapolTargetCount_;
      for (int i = 0; i < eapolTargetCount_ && i < 8; ++i) {
        auto& dst = out.eapolTargets[i];
        const auto& src = eapolTargets_[i];
        std::snprintf(dst.bssid, sizeof(dst.bssid), "%02X:%02X:%02X:%02X:%02X:%02X",
                      src.bssid.bytes[0], src.bssid.bytes[1], src.bssid.bytes[2],
                      src.bssid.bytes[3], src.bssid.bytes[4], src.bssid.bytes[5]);
        dst.channel = src.channel;
        dst.state = static_cast<std::uint8_t>(src.state);
        dst.pmkid = src.pmkid;
        dst.m1 = src.m1;
        dst.m2 = src.m2;
        dst.m3 = src.m3;
        dst.m4 = src.m4;
        dst.deauthSent = src.deauthSent;
      }
      if (eapolHasTarget_) {
        std::snprintf(out.eapolSelectedBssid, sizeof(out.eapolSelectedBssid),
                      "%02X:%02X:%02X:%02X:%02X:%02X",
                      eapolSelectedBssid_[0], eapolSelectedBssid_[1], eapolSelectedBssid_[2],
                      eapolSelectedBssid_[3], eapolSelectedBssid_[4], eapolSelectedBssid_[5]);
      }
      out.eapolHasTarget = eapolHasTarget_;
      if (eapolHasClient_) {
        std::snprintf(out.eapolSelectedClient, sizeof(out.eapolSelectedClient),
                      "%02X:%02X:%02X:%02X:%02X:%02X",
                      eapolSelectedClient_[0], eapolSelectedClient_[1], eapolSelectedClient_[2],
                      eapolSelectedClient_[3], eapolSelectedClient_[4], eapolSelectedClient_[5]);
      }
      out.eapolHasClient = eapolHasClient_;
      out.eapolChannel = eapolChannel_;
      xSemaphoreGive(mutex_);
    }
    return out;
  }
  static void entry(void* arg) { static_cast<Runtime*>(arg)->run(); }

  // Poll GNSS once and push GPS state into the monitor + wardriver.
  void onGpsUpdate() {
    figlicious::processGnss(gpsMonitor_);
    const auto& status = gpsMonitor_.status();
    wardriver_.onGpsChars(status.stats.chars);
    if (status.lastFix.has_value()) {
      wardriver_.onGpsFix(*status.lastFix);
    } else {
      wardriver_.onGpsNoFix(core::GpsNoFixEvent{
          core::GpsNoFixReason::WaitingForSatellites,
          core::SystemTime{},
          "no valid fix",
      });
    }
  }

  void setGpsEnabled(bool enabled) { gpsEnabled_ = enabled; }

 private:
  static core::DroneDetectorConfig droneConfig() {
    core::DroneDetectorConfig config;
    config.matchSsidPrefixes = false;
    config.matchVendorIe = false;
    config.matchBleRemoteIdClass = false;
    config.bleRemoteIdServiceUuids = {"FFFA"};
    config.matchBleRemoteIdCompanyIds = false;
    config.useNrf24Presence = false;
    config.maxSightings = FIGLICIOUS_OBSERVATION_CAPACITY;
    return config;
  }
  core::WifiScanRequest wifiRequest() const {
    core::WifiScanRequest request;
    request.passive = !activeScan_;
    return request;
  }
  core::BleScanRequest bleRequest() const {
    core::BleScanRequest request;
    request.active = activeScan_;
    request.filterDuplicates = false;
    return request;
  }
  void update() {
    const auto status = wardriver_.status();
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
      view_.wifiUp = wifi_.status().mode == core::WifiMode::Scanner &&
                     wifiRadio_.scanning();
      view_.bleUp = ble_.status().mode == core::BleMode::Scanner &&
                    bleRadio_.scanning();
      view_.wifi = status.counters.wifiAps;
      view_.ble = status.counters.bleDevices;
      view_.activeScan = activeScan_;
      view_.rid = status.counters.drones;
      view_.drops = status.counters.dropped + wifiRadio_.drops() + bleRadio_.drops();
      view_.heap = esp_get_free_heap_size();
      view_.stack = uxTaskGetStackHighWaterMark(nullptr);
      view_.uptimeSeconds =
          static_cast<std::uint32_t>(esp_timer_get_time() / 1000000LL);
      const auto& wifiRecords = wardriver_.wifiRecords();
      const auto& bleRecords = wardriver_.bleRecords();
      const std::size_t wifiCount = wifiRecords.size();
      const std::size_t bleCount = bleRecords.size();
      unsigned openCount = 0;
      for (const auto& record : wifiRecords) {
        if (record.ap.authMode == core::WifiAuthMode::Open) ++openCount;
      }
      view_.wifiOpenRecords = openCount;

      // Sample discovery counts every five seconds into a 12-point session
      // trend for the Overview chart. This reflects real observed records.
      const std::uint32_t nowMs =
          static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
      if (historyCount_ == 0 || nowMs - lastHistoryMs_ >= 5000) {
        if (historyCount_ < 12) {
          historyWifi_[historyCount_] = static_cast<unsigned>(wifiCount);
          historyBle_[historyCount_] = static_cast<unsigned>(bleCount);
          ++historyCount_;
        } else {
          for (int i = 1; i < 12; ++i) {
            historyWifi_[i - 1] = historyWifi_[i];
            historyBle_[i - 1] = historyBle_[i];
          }
          historyWifi_[11] = static_cast<unsigned>(wifiCount);
          historyBle_[11] = static_cast<unsigned>(bleCount);
        }
        lastHistoryMs_ = nowMs;
        view_.historyCount = historyCount_;
        for (int i = 0; i < 12; ++i) {
          view_.historyWifi[i] = historyWifi_[i];
          view_.historyBle[i] = historyBle_[i];
        }
      }
      view_.sessionRuns = status.state == core::SessionState::Running ? 1u : 0u;
      view_.wardriveDistanceMeters = distanceMeters_;

      // Keep recent signal history populated from real BLE observations.
      if (view_.hasBleSignal) {
        if (bleSignalCount_ < 12) {
          bleSignalHistory_[bleSignalCount_] = view_.bleRssi;
          ++bleSignalCount_;
        } else {
          for (int i = 1; i < 12; ++i)
            bleSignalHistory_[i - 1] = bleSignalHistory_[i];
          bleSignalHistory_[11] = view_.bleRssi;
        }
        view_.bleSignalHistoryCount = bleSignalCount_;
        for (int i = 0; i < 12; ++i)
          view_.bleSignalHistory[i] = bleSignalHistory_[i];
      }

      // Populate recent drone records (bounded for the compact drone table).
      view_.droneItemCount = 0;
      const auto& droneRecords = wardriver_.droneRecords();
      const auto nowUtc = clock_.nowUtc();
      const int droneLimit =
          std::min<int>(6, static_cast<int>(droneRecords.size()));
      for (int i = 0; i < droneLimit; ++i) {
        const auto& record = droneRecords[droneRecords.size() - 1 - i];
        const auto& sighting = record.sighting;
        auto& item = view_.droneItems[i];
        item = {};
        std::string identity = !sighting.remoteId.empty()
                                   ? sighting.remoteId
                                   : (!sighting.ssid.empty()
                                          ? sighting.ssid
                                          : (!sighting.addressLabel.empty()
                                                 ? sighting.addressLabel
                                                 : sighting.address.toString()));
        std::snprintf(item.remoteId, sizeof(item.remoteId), "%.19s",
                      identity.c_str());
        for (char& ch : item.remoteId)
          if (ch != '\0' && (static_cast<unsigned char>(ch) < 32 ||
                             static_cast<unsigned char>(ch) > 126)) ch = '?';
        const auto source = core::toString(sighting.source);
        std::snprintf(item.type, sizeof(item.type), "%.15s",
                      std::string(source).c_str());
        item.rssi = sighting.rssiDbm;
        if (record.fix.fix && record.fix.fix->hasCoordinates()) {
          item.altitudeMeters =
              static_cast<float>(record.fix.fix->altitudeMeters);
          const auto& gstatus = gpsMonitor_.status();
          if (gstatus.lastFix.has_value() && gstatus.lastFix->valid) {
            const auto& fix = *gstatus.lastFix;
            item.distanceMeters = static_cast<float>(haversineMeters(
                fix.latitude, fix.longitude,
                record.fix.fix->latitude, record.fix.fix->longitude));
          }
        }
        if (sighting.lastSeen != core::SystemTime{} &&
            nowUtc > sighting.lastSeen) {
          const auto ageSec = std::chrono::duration_cast<std::chrono::seconds>(
                                  nowUtc - sighting.lastSeen)
                                  .count();
          if (ageSec < 5)
            std::snprintf(item.lastSeen, sizeof(item.lastSeen), "Just now");
          else if (ageSec < 60)
            std::snprintf(item.lastSeen, sizeof(item.lastSeen), "%llds ago",
                          static_cast<long long>(ageSec));
          else {
            const auto minutes = ageSec / 60;
            const unsigned short shown =
                static_cast<unsigned short>(minutes > 9999 ? 9999 : minutes);
            std::snprintf(item.lastSeen, sizeof(item.lastSeen), "%hum ago",
                          static_cast<unsigned>(shown));
          }
        } else {
          std::snprintf(item.lastSeen, sizeof(item.lastSeen), "--");
        }
        if (item.remoteId[0] == '\0')
          std::snprintf(item.remoteId, sizeof(item.remoteId), "--");
      }
      view_.droneItemCount = static_cast<std::uint8_t>(droneLimit);

      const std::size_t total = deviceFilter_ == 1
                                    ? wifiCount
                                    : (deviceFilter_ == 2 ? bleCount
                                                          : wifiCount + bleCount);
      const int visible = ui::ScreenLayout(screenW_, screenH_).deviceVisibleRows();
      const std::size_t step =
          static_cast<std::size_t>(visible > 0 ? visible : 1);
      if (deviceOffset_ >= total)
        deviceOffset_ = total == 0 ? 0 : (total - 1) / step * step;
      view_.deviceFilter = deviceFilter_;
      view_.deviceOffset = static_cast<unsigned>(deviceOffset_);
      view_.deviceRecords = static_cast<unsigned>(total);
      view_.wifiRecords = static_cast<unsigned>(wifiCount);
      view_.bleRecords = static_cast<unsigned>(bleCount);
      for (int i = 0; i < ui::kMaxDeviceRows; ++i) view_.deviceItems[i] = {};
      auto fillWifi = [&](int slot, std::size_t index) {
        if (slot < 0 || slot >= ui::kMaxDeviceRows || index >= wifiCount) return;
        auto& item = view_.deviceItems[slot];
        item = {};
        const auto& ap = wifiRecords[index].ap;
        std::snprintf(item.name, sizeof(item.name), "%.32s",
                      ap.ssid.empty() ? "<hidden>" : ap.ssid.c_str());
        for (char& ch : item.name)
          if (ch != '\0' && (static_cast<unsigned char>(ch) < 32 ||
                             static_cast<unsigned char>(ch) > 126)) ch = '?';
        std::snprintf(item.address, sizeof(item.address), "%s",
                      ap.bssid.toString().c_str());
        std::snprintf(item.type, sizeof(item.type), "Wi-Fi");
        item.rssi = ap.rssiDbm;
        item.channel = ap.channel;
        item.hidden =
            std::find(hiddenWifi_.begin(), hiddenWifi_.end(), ap.bssid) !=
            hiddenWifi_.end();
        item.ble = false;
        item.open = ap.authMode == core::WifiAuthMode::Open;
      };
      auto fillBle = [&](int slot, std::size_t index) {
        if (slot < 0 || slot >= ui::kMaxDeviceRows || index >= bleCount) return;
        auto& item = view_.deviceItems[slot];
        item = {};
        const auto& device = bleRecords[index].device;
        std::snprintf(item.name, sizeof(item.name), "%.32s",
                      device.name.empty() ? device.address.toString().c_str()
                                          : device.name.c_str());
        for (char& ch : item.name)
          if (ch != '\0' && (static_cast<unsigned char>(ch) < 32 ||
                             static_cast<unsigned char>(ch) > 126)) ch = '?';
        std::snprintf(item.address, sizeof(item.address), "%s",
                      device.address.toString().c_str());
        const auto type = core::toString(device.deviceClass);
        std::snprintf(item.type, sizeof(item.type), "%.11s",
                      type == "Unknown" ? "BLE" : std::string(type).c_str());
        item.rssi = device.rssiDbm;
        item.channel = 0;
        item.hidden = false;
        item.ble = true;
        item.open = false;
      };
      if (deviceFilter_ == 1) {
        for (int i = 0; i < 6; ++i)
          fillWifi(i, deviceOffset_ + static_cast<std::size_t>(i));
      } else if (deviceFilter_ == 2) {
        for (int i = 0; i < 6; ++i)
          fillBle(i, deviceOffset_ + static_cast<std::size_t>(i));
      } else {
        const std::size_t wifiShown = std::min<std::size_t>(6, wifiCount);
        const std::size_t bleShown = std::min<std::size_t>(6, bleCount);
        for (std::size_t i = 0; i < wifiShown; ++i)
          fillWifi(static_cast<int>(i), i);
        for (std::size_t i = 0; i < bleShown; ++i)
          fillBle(static_cast<int>(wifiShown + i), i);
      }
      xSemaphoreGive(mutex_);
    }
  }
  void message(const char* text) {
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
      std::snprintf(view_.message, sizeof(view_.message), "%.47s", text);
      xSemaphoreGive(mutex_);
    }
  }
  void setting(QueuedCommand queued) {
    const Command cmd = queued.command;
    if (cmd == Command::Export) { exportCsv(); return; }
    if (cmd == Command::Visibility) {
      if (!queued.address.valid) return;
      const auto found = std::find(hiddenWifi_.begin(), hiddenWifi_.end(), queued.address);
      if (found != hiddenWifi_.end()) hiddenWifi_.erase(found);
      else if (hiddenWifi_.size() < FIGLICIOUS_OBSERVATION_CAPACITY) {
        hiddenWifi_.push_back(queued.address);
        if (queued.address == lastWifiAddress_ &&
            xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
          view_.hasWifiSignal = false;
          xSemaphoreGive(mutex_);
        }
      } else {
        message("Hidden list full");
      }
      return;
    }
    if (cmd == Command::Theme || cmd == Command::SetTheme) {
      bool next = false;
      if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        view_.darkTheme =
            cmd == Command::SetTheme ? queued.value != 0 : !view_.darkTheme;
        next = view_.darkTheme;
        xSemaphoreGive(mutex_);
      }
      nvs_handle_t nvs;
      if (nvs_open("figlicious", NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_set_u8(nvs, "dark", next ? 1 : 0);
        nvs_commit(nvs);
        nvs_close(nvs);
      }
      ESP_LOGI(kTag, "Theme %s", next ? "Dark Fig" : "Fig & Cream");
      return;
    }
    if (cmd == Command::DeviceFilter) {
      if (queued.value >= 0 && queued.value <= 2) {
        deviceFilter_ = static_cast<std::uint8_t>(queued.value);
        deviceOffset_ = 0;
      }
      return;
    }
    if (cmd == Command::DevicePrevious || cmd == Command::DeviceNext) {
      const std::size_t wifiCount = wardriver_.wifiRecords().size();
      const std::size_t bleCount = wardriver_.bleRecords().size();
      const std::size_t total = deviceFilter_ == 1
                                    ? wifiCount
                                    : (deviceFilter_ == 2 ? bleCount
                                                          : wifiCount + bleCount);
      const int visible = ui::ScreenLayout(screenW_, screenH_).deviceVisibleRows();
      const std::size_t step =
          static_cast<std::size_t>(visible > 0 ? visible : 1);
      if (cmd == Command::DevicePrevious && deviceOffset_ >= step)
        deviceOffset_ -= step;
      if (cmd == Command::DeviceNext && deviceOffset_ + step < total)
        deviceOffset_ += step;
      return;
    }
    if (cmd == Command::KarmaEnter) {
      return;
    }
    if (cmd == Command::KarmaLeave) {
      return;
    }
    if (cmd == Command::KarmaPrevious || cmd == Command::KarmaNext) {
      return;
    }
    if (cmd == Command::KarmaFirst || cmd == Command::KarmaSecond) {
      return;
    }
    if (cmd == Command::KarmaAttack) {
      return;
    }
    if (cmd == Command::Active) {
      activeScan_ = !activeScan_;
      if (wifi_.status().mode == core::WifiMode::Scanner) {
        auto status = wifi_.stopScanner();
        if (status.isOk()) status = wifi_.startScanner(wifiRequest());
        if (!status.isOk()) message(status.error.detail.c_str());
      }
      if (ble_.status().mode == core::BleMode::Scanner) {
        auto status = ble_.stop();
        if (status.isOk()) status = ble_.start({});
        if (status.isOk()) status = ble_.startScan(bleRequest());
        if (!status.isOk()) message(status.error.detail.c_str());
      }
      if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        view_.activeScan = activeScan_;
        xSemaphoreGive(mutex_);
      }
      ESP_LOGI(kTag, "Active discovery %s", activeScan_ ? "enabled" : "disabled");
      return;
    }
    if (cmd == Command::Wardrive) {
      wardriveActive_ = !wardriveActive_;
      if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        view_.wardriveActive = wardriveActive_;
        xSemaphoreGive(mutex_);
      }
      ESP_LOGI(kTag, "Wardrive %s", wardriveActive_ ? "enabled" : "disabled");
      return;
    }
    if (cmd == Command::LoRa) {
      loraActive_ = !loraActive_;
      if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        view_.loraActive = loraActive_;
        xSemaphoreGive(mutex_);
      }
      ESP_LOGI(kTag, "LoRa %s", loraActive_ ? "enabled" : "disabled");
      return;
    }
    if (cmd == Command::Upload) {
      uploadActive_ = !uploadActive_;
      if (xSemaphoreTake(mutex_, portMAX_DELAY) == pdTRUE) {
        view_.uploadActive = uploadActive_;
        xSemaphoreGive(mutex_);
      }
      ESP_LOGI(kTag, "Upload %s", uploadActive_ ? "enabled" : "disabled");
      return;
    }
    if (cmd == Command::WifiConnect) {
      // The UI layer passes the target index in queued.value; the SSID is
      // resolved from the snapshot device list at draw time. Store the
      // pending reconnect target so the main loop can attempt connection.
      pendingReconnectIndex_ = queued.value;
      return;
    }
    if (cmd == Command::WifiDeauth) {
      eapolDeauthActive_ = !eapolDeauthActive_;
      if (eapolDeauthActive_) {
        core::WifiDeauthConfig cfg{};
        if (eapolHasTarget_) {
          core::MacAddress bssid;
          std::memcpy(bssid.bytes.data(), eapolSelectedBssid_, 6);
          bssid.valid = true;
          cfg.targets.push_back({bssid, {}, eapolDeauthChannel_});
        } else if (eapolDeauthAll_) {
          cfg.targets.push_back({{}, {}, eapolDeauthChannel_});
        }
        auto status = wifiRadio_.startDeauth(cfg);
        if (!status.isOk()) message(status.error.detail.c_str());
      } else {
        wifiRadio_.stopDeauth();
      }
      return;
    }
    if (cmd == Command::WifiEapolCapture) {
      if (wifiRadio_.status().eapolCapturing) {
        wifiRadio_.stopEapolCapture();
        eapolCapturing_ = false;
      } else {
        core::EapolCaptureConfig cfg{};
        if (eapolHasTarget_) {
          std::memcpy(cfg.target.bytes.data(), eapolSelectedBssid_, 6);
          cfg.target.valid = true;
        }
        cfg.channel = eapolDeauthChannel_;
        cfg.deauthActive = eapolDeauthActive_;
        cfg.deauthAll = eapolDeauthAll_;
        auto status = wifiRadio_.startEapolCapture(cfg);
        if (!status.isOk()) {
          message(status.error.detail.c_str());
        } else {
          eapolCapturing_ = true;
        }
      }
      return;
    }
    if (cmd == Command::WifiStopDeauth) {
      wifiRadio_.stopDeauth();
      return;
    }
    if (cmd == Command::WifiStopEapolCapture) {
      wifiRadio_.stopEapolCapture();
      eapolCapturing_ = false;
      return;
    }
    if (cmd == Command::WifiSelectTarget) {
      eapolHasTarget_ = true;
      std::memcpy(eapolSelectedBssid_, queued.address.bytes.data(), 6);
      eapolDeauthChannel_ = 1;
      return;
    }
    if (cmd == Command::WifiSelectClient) {
      eapolHasClient_ = true;
      std::memcpy(eapolSelectedClient_, queued.address.bytes.data(), 6);
      return;
    }
    auto state = snapshot();
    if (cmd == Command::Wifi) {
      state.wifiEnabled = !state.wifiEnabled;
      if (state.wifiEnabled) {
        if (wifi_.start({}).isOk()) wifi_.startScanner(wifiRequest());
      } else wifi_.stop();
    } else {
      state.bleEnabled = !state.bleEnabled;
      if (state.bleEnabled) {
        if (ble_.start({}).isOk()) ble_.startScan(bleRequest());
      } else ble_.stop();
    }
    if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
      view_.wifiEnabled = state.wifiEnabled;
      view_.bleEnabled = state.bleEnabled;
      xSemaphoreGive(mutex_);
    }
    nvs_handle_t nvs;
    if (nvs_open("figlicious", NVS_READWRITE, &nvs) == ESP_OK) {
      nvs_set_u8(nvs, "wifi", state.wifiEnabled);
      nvs_set_u8(nvs, "ble", state.bleEnabled);
      nvs_commit(nvs);
      nvs_close(nvs);
    }
  }
  void process(const RadioEvent& event) {
    const auto address = core::MacAddress::fromBytes(event.address);
    if (!address.valid || address.isZero()) return;
    if (event.kind == RadioEvent::Kind::WifiProbe) {
      core::WifiProbeObservation probe;
      probe.transmitter = address;
      probe.ssid.assign(reinterpret_cast<const char*>(event.data), event.length);
      probe.channel = event.channel;
      probe.rssiDbm = event.rssi;
      probe.at = clock_.nowUtc();
      wifi_.onProbe(probe);
      return;
    }
    if (event.kind == RadioEvent::Kind::WifiAp) {
      core::WifiApObservation ap;
      ap.bssid = address;
      ap.ssid.assign(reinterpret_cast<const char*>(event.data), event.length);
      ap.hidden = ap.ssid.empty();
      ap.channel = event.channel;
      ap.frequencyMhz = ap.channel == 14 ? 2484 :
                        (ap.channel ? 2407 + ap.channel * 5 : 0);
      ap.rssiDbm = event.rssi;
      ap.authMode = event.auth == 0 ? core::WifiAuthMode::Open : core::WifiAuthMode::Unknown;
      ap.firstSeen = ap.lastSeen = clock_.nowUtc();
      wardriver_.onWifiAp(ap);
      drone_.observeWifiAp(ap);
      if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
        std::snprintf(view_.latestWifi, sizeof(view_.latestWifi), "%.32s",
                      ap.ssid.empty() ? ap.bssid.toString().c_str() : ap.ssid.c_str());
        if (std::find(hiddenWifi_.begin(), hiddenWifi_.end(), ap.bssid) == hiddenWifi_.end()) {
          view_.wifiRssi = ap.rssiDbm;
          view_.hasWifiSignal = true;
          lastWifiAddress_ = ap.bssid;
        }
        xSemaphoreGive(mutex_);
      }
    }
    if (event.kind == RadioEvent::Kind::WifiEapol) {
      // Update per-target EAPOL handshake state machine.
      const int msgNum = event.data[0];
      if (msgNum < 1 || msgNum > 4) return;
      const auto& bssid = address;
      if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
        // Find or create target entry.
        EapolTargetState* target = nullptr;
        for (int i = 0; i < eapolTargetCount_; ++i) {
          if (eapolTargets_[i].bssid == bssid) { target = &eapolTargets_[i]; break; }
        }
        if (target == nullptr && eapolTargetCount_ < 8) {
          target = &eapolTargets_[eapolTargetCount_++];
          target->bssid = bssid;
          target->channel = event.channel;
          target->state = core::EapolHandshakeState::None;
          target->pmkid = false;
          target->m1 = target->m2 = target->m3 = target->m4 = 0;
          target->deauthSent = 0;
          std::memset(target->ssid, 0, sizeof(target->ssid));
        }
        if (target != nullptr) {
          switch (msgNum) {
            case 1: target->m1++; target->state = core::EapolHandshakeState::M1Seen; break;
            case 2: target->m2++; target->state = core::EapolHandshakeState::M2Seen; break;
            case 3: target->m3++; target->state = core::EapolHandshakeState::M3Seen; break;
            case 4: target->m4++; target->state = core::EapolHandshakeState::M4Seen; break;
          }
          if (target->state == core::EapolHandshakeState::M4Seen) {
            target->state = core::EapolHandshakeState::Complete;
          }
        }
        xSemaphoreGive(mutex_);
      }
    } else {
      core::BleObservation ble;
      ble.address = address;
      ble.addressType = event.addressType == 0 ? core::BleAddressType::Public
                                                : core::BleAddressType::Random;
      ble.rssiDbm = event.rssi;
      ble.advData.assign(event.data, event.data + event.length);
      ble.firstSeen = ble.lastSeen = clock_.nowUtc();
      const auto fields = decodeBleFields(event.data, event.length);
      ble.name = fields.name;
      if (!fields.malformed && fields.remoteIdServiceData)
        ble.serviceUuids.push_back("FFFA");
      wardriver_.onBleDevice(ble);
      drone_.observeBle(ble);
      if (xSemaphoreTake(mutex_, pdMS_TO_TICKS(20)) == pdTRUE) {
        std::snprintf(view_.latestBle, sizeof(view_.latestBle), "%.32s",
                      ble.name.empty() ? ble.address.toString().c_str() : ble.name.c_str());
        view_.bleRssi = ble.rssiDbm;
        view_.hasBleSignal = true;
        xSemaphoreGive(mutex_);
      }
    }
  }
  void exportCsv() {
    if (!sdReady_) { message("SD unavailable"); return; }
    FILE* file = std::fopen("/sdcard/figlicious_observations.csv", "w");
    if (!file) { message("CSV open failed"); return; }
    auto name = [file](const std::string& value) {
      std::fputc('"', file);
      for (unsigned char c : value) {
        if (c == '"') std::fputc('"', file);
        if (c >= 32 && c <= 126) std::fputc(c, file);
      }
      std::fputc('"', file);
    };
    std::fputs("kind,address,name,channel,rssi_dbm,location_status\n", file);
    for (const auto& record : wardriver_.wifiRecords()) {
      std::fprintf(file, "wifi,%s,", record.ap.bssid.toString().c_str());
      name(record.ap.ssid);
      std::fprintf(file, ",%u,%d,no_fix\n", record.ap.channel, record.ap.rssiDbm);
    }
    for (const auto& record : wardriver_.bleRecords()) {
      std::fprintf(file, "ble,%s,", record.device.address.toString().c_str());
      name(record.device.name);
      std::fprintf(file, ",,%d,no_fix\n", record.device.rssiDbm);
    }
    const bool writeOk = std::ferror(file) == 0;
    const bool closeOk = std::fclose(file) == 0;
    message(writeOk && closeOk ? "CSV saved to SD" : "CSV write failed");
  }

  void run() {
    core::WardriverSessionConfig session;
    session.sessionId = "boot-session";
    session.recordPcap = false;
    wardriver_.start(session);
    drone_.start();
    const auto config = snapshot();
    if (config.wifiEnabled && wifi_.start({}).isOk()) wifi_.startScanner(wifiRequest());
    if (config.bleEnabled && ble_.start({}).isOk()) ble_.startScan(bleRequest());
    TickType_t lastScan = xTaskGetTickCount() - pdMS_TO_TICKS(15000);
    TickType_t lastRetry = xTaskGetTickCount();
    for (;;) {
      QueuedCommand cmd;
      while (xQueueReceive(commands_, &cmd, 0) == pdTRUE) setting(cmd);
      if (xTaskGetTickCount() - lastRetry >= pdMS_TO_TICKS(15000)) {
        const auto enabled = snapshot();
        if (enabled.wifiEnabled && !wifi_.status().started && wifi_.start({}).isOk())
          wifi_.startScanner(wifiRequest());
        if (enabled.bleEnabled) {
          if (!ble_.status().started) {
            if (ble_.start({}).isOk()) ble_.startScan(bleRequest());
          } else if (!bleRadio_.scanning()) {
            ble_.stopScan();
            ble_.startScan(bleRequest());
          }
        }
        lastRetry = xTaskGetTickCount();
      }
      // --- Wi-Fi station reconnect ---------------------------------------
      if (pendingReconnectIndex_ >= 0) {
        const auto snap = snapshot();
        const figlicious::ui::Snapshot::DeviceItem* target = nullptr;
        int count = 0;
        for (int i = 0; i < ui::kMaxDeviceRows; ++i) {
          const auto& item = snap.deviceItems[i];
          if (item.ble || item.name[0] == '\0') continue;
          if (count == pendingReconnectIndex_) {
            target = &snap.deviceItems[i];
            break;
          }
          ++count;
        }
        if (target != nullptr) {
          const auto st = wifiRadio_.status();
          const bool retryTime = xTaskGetTickCount() - reconnectRetryTick_ >=
              pdMS_TO_TICKS(5000);
          if (st.stationState == core::WifiStationState::Disconnected &&
              retryTime) {
            char password[64]{};
            (void)nvsGetWifiPassword(target->name, password, sizeof(password));
            auto bssidOpt = core::MacAddress::parse(target->address);
            const std::uint8_t* bssidPtr = nullptr;
            if (bssidOpt.has_value()) bssidPtr = bssidOpt->bytes.data();
            auto status = wifiRadio_.startStationConnect(
                target->name, password, bssidPtr);
            if (!status.isOk()) {
              message(status.error.detail.c_str());
            }
            reconnectRetryTick_ = xTaskGetTickCount();
          } else if (st.stationState == core::WifiStationState::Connected) {
            pendingReconnectIndex_ = -1;
            reconnectRetryTick_ = 0;
            ESP_LOGI(kTag, "Station connected to %s", target->name);
          } else if (st.stationState == core::WifiStationState::Failed) {
            pendingReconnectIndex_ = -1;
            reconnectRetryTick_ = 0;
            ESP_LOGW(kTag, "Station connect failed for %s", target->name);
          }
        } else {
          pendingReconnectIndex_ = -1;
        }
      }
      // --- EAPOL deauth burst transmission ---------------------------------
      if (eapolDeauthActive_ && xTaskGetTickCount() >= eapolDeauthNextTick_) {
        std::uint8_t srcMac[6];
        esp_wifi_get_mac(WIFI_IF_STA, srcMac);
        std::uint8_t frame[26];
        const TickType_t now = xTaskGetTickCount();
        eapolDeauthNextTick_ = now + pdMS_TO_TICKS(100);
        // Send deauth burst to selected target or broadcast on channel.
        std::uint8_t bcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        const std::uint8_t* targetBssid =
            eapolHasTarget_ ? eapolSelectedBssid_ : bcast;
        for (int i = 0; i < 5; ++i) {
          wifiRadio_.fillDeauthFrame(frame, targetBssid, srcMac);
          esp_wifi_80211_tx(WIFI_IF_STA, frame, sizeof(frame), false);
        }
      }
      // --- Auto channel hopping during EAPOL capture -------------------------
      if (eapolCapturing_ && xTaskGetTickCount() - eapolChannelHopTick_ >=
          pdMS_TO_TICKS(3000)) {
        int nextCh = static_cast<int>(eapolChannel_) % 14 + 1;
        eapolChannel_ = static_cast<std::uint8_t>(nextCh);
        wifiRadio_.setChannel(static_cast<std::uint8_t>(nextCh));
        eapolChannelHopTick_ = xTaskGetTickCount();
        ESP_LOGI(kTag, "EAPOL channel hop to %d", nextCh);
      }
      if (wifi_.status().started && xTaskGetTickCount() - lastScan >= pdMS_TO_TICKS(15000)) {
        const auto status = wifiRadio_.poll();
        if (!status.isOk()) message(status.error.detail.c_str());
        lastScan = xTaskGetTickCount();
      }
      RadioEvent event;
      for (int n = 0; n < FIGLICIOUS_EVENT_QUEUE_CAPACITY &&
                      xQueueReceive(queue_, &event, 0) == pdTRUE; ++n)
        process(event);
      update();
      vTaskDelay(pdMS_TO_TICKS(100));
    }
  }
  QueueHandle_t queue_{};
  QueueHandle_t commands_{};
  SemaphoreHandle_t mutex_{};
  bool sdReady_{false};
  bool activeScan_{false};
  std::size_t deviceOffset_{0};
  std::uint8_t deviceFilter_{0};
  int screenW_{320};
  int screenH_{240};
  unsigned historyWifi_[12]{};
  unsigned historyBle_[12]{};
  std::uint8_t historyCount_{0};
  std::uint32_t lastHistoryMs_{0};
  int bleSignalHistory_[12]{};
  std::uint8_t bleSignalCount_{0};
  bool hasLastGps_{false};
  double lastGpsLat_{0.0};
  double lastGpsLon_{0.0};
  double distanceMeters_{0.0};
  std::vector<core::MacAddress> hiddenWifi_{};
  core::MacAddress lastWifiAddress_{};
  View view_{};
  Clock clock_{};
  Log log_{};
  core::CallbackAlertSink alerts_;
  WifiRadio wifiRadio_;
  BleRadio bleRadio_;
  core::WifiSubsystem wifi_;
  core::BleSubsystem ble_;
  core::WardriverEngine wardriver_;
  core::DroneDetector drone_;
  // GPS monitoring state for the UI snapshot
  core::GpsMonitor gpsMonitor_{};
  bool gpsEnabled_{false};

  // Opening-dashboard toggle state
  bool wardriveActive_{false};
  bool loraActive_{false};
  bool uploadActive_{false};
  std::int8_t pendingReconnectIndex_{-1};
  TickType_t reconnectRetryTick_{0};
  // EAPOL / deauth capture state
  core::EapolCaptureConfig eapolConfig_{};
  bool eapolCapturing_{false};
  bool eapolDeauthActive_{false};
  bool eapolDeauthAll_{false};
  std::uint8_t eapolDeauthChannel_{1};
  TickType_t eapolDeauthNextTick_{0};
  std::uint8_t eapolSelectedBssid_[6]{};
  bool eapolHasTarget_{false};
  std::uint8_t eapolSelectedClient_[6]{};
  bool eapolHasClient_{false};
  struct EapolTargetState {
    core::MacAddress bssid{};
    core::EapolHandshakeState state{core::EapolHandshakeState::None};
    bool pmkid{false};
    std::uint32_t m1{0}, m2{0}, m3{0}, m4{0};
    std::uint32_t deauthSent{0};
    std::uint8_t channel{0};
    char ssid[33]{};
  };
  EapolTargetState eapolTargets_[8];
  std::uint8_t eapolTargetCount_{0};
  std::uint8_t eapolClientCount_{0};
  core::MacAddress eapolClients_[8];
  std::uint8_t eapolChannel_{0};
  TickType_t eapolChannelHopTick_{0};
  std::uint8_t batteryPercent_{255};
};

// Bumped to 0x46494736 ("FIG6"): invalidates calibration blobs saved before
// the CYD2USB invertX profile fix so the device re-measures its touch axes
// once instead of inheriting a stale/mirrored mapping.
inline constexpr std::uint32_t kCalibrationMagic = 0x46494736;
struct SavedCalibration {
  std::uint32_t magic{kCalibrationMagic};
  std::uint16_t minX{}, maxX{}, minY{}, maxY{};
  std::uint8_t invertX{}, invertY{};
  std::uint8_t rotation{0xFF};
};
bool loadCalibration(bsp::Touch& touch, std::uint8_t rotation) {
  nvs_handle_t nvs;
  if (nvs_open("figlicious", NVS_READONLY, &nvs) != ESP_OK) return false;
  SavedCalibration saved;
  std::size_t size = sizeof(saved);
  const bool ok = nvs_get_blob(nvs, "touch", &saved, &size) == ESP_OK &&
                  size == sizeof(saved) && saved.magic == kCalibrationMagic &&
                  saved.rotation == rotation &&
                  saved.invertX <= 1 && saved.invertY <= 1 &&
                  saved.maxX > saved.minX + 200 && saved.maxY > saved.minY + 200;
  nvs_close(nvs);
  if (ok) {
    auto calibration = touch.calibration();
    calibration.rawMin = saved.minX;
    calibration.rawMax = saved.maxX;
    calibration.rawMinY = saved.minY;
    calibration.rawMaxY = saved.maxY;
    calibration.invertX = saved.invertX != 0;
    calibration.invertY = saved.invertY != 0;
    touch.setCalibration(calibration);
  }
  return ok;
}
bool capturePoint(bsp::Display& display, bsp::Touch& touch, int x, int y,
                  bsp::Touch::Sample& result) {
  display.fillScreen(bsp::kNavy);
  display.drawText(8, 6, "TOUCH CALIBRATION", bsp::kWhite, bsp::kNavy, 1);
  display.drawText(8, 24, "Tap the yellow target", bsp::kWhite, bsp::kNavy, 1);
  display.fillRect(x - 5, y - 1, 11, 3, bsp::kYellow);
  display.fillRect(x - 1, y - 5, 3, 11, bsp::kYellow);
  const auto deadline = xTaskGetTickCount() + pdMS_TO_TICKS(20000);
  bool released = false;
  while (xTaskGetTickCount() < deadline) {
    const auto sample = touch.read();
    if (!sample.pressed) released = true;
    if (sample.pressed && released) {
      result = sample;
      while (xTaskGetTickCount() < deadline) {
        if (!touch.read().pressed) return true;
        vTaskDelay(pdMS_TO_TICKS(30));
      }
      ESP_LOGW(kTag, "touch calibration timed out waiting for release");
      return false;
    }
    vTaskDelay(pdMS_TO_TICKS(30));
  }
  return false;
}
bool calibrate(bsp::Display& display, bsp::Touch& touch) {
  bsp::Touch::Sample topLeft, bottomRight;
  if (!capturePoint(display, touch, 20, 60, topLeft) ||
      !capturePoint(display, touch, display.width() - 20,
                    display.height() - 20, bottomRight)) return false;
  auto calibration = touch.calibration();
  if (!bsp::calibrateTouch(&calibration, topLeft.rawX, topLeft.rawY,
                           bottomRight.rawX, bottomRight.rawY, 20, 60,
                           display.width() - 20, display.height() - 20,
                           display.width(), display.height())) return false;
  SavedCalibration saved;
  saved.minX = calibration.rawMin;
  saved.maxX = calibration.rawMax;
  saved.minY = calibration.rawMinY;
  saved.maxY = calibration.rawMaxY;
  saved.invertX = calibration.invertX;
  saved.invertY = calibration.invertY;
  saved.rotation = display.rotation();
  touch.setCalibration(calibration);
  nvs_handle_t nvs;
  if (nvs_open("figlicious", NVS_READWRITE, &nvs) != ESP_OK) return false;
  const bool ok = nvs_set_blob(nvs, "touch", &saved, sizeof(saved)) == ESP_OK &&
                  nvs_commit(nvs) == ESP_OK;
  nvs_close(nvs);
  return ok;
}
}  // namespace
}  // namespace figlicious::app

// Returns true if the snapshot changed in a way that requires a screen redraw.
// uptimeSeconds is intentionally ignored: it changes every second but does not
// affect the visual layout. Comparing against the last drawn view prevents the
// screen from being rewritten on every periodic refresh when live scan data
// (BLE/WiFi counts, RSSI, device list) has not actually changed.
inline bool snapshotChanged(const figlicious::ui::Snapshot& a,
                            const figlicious::ui::Snapshot& b) {
  if (a.wifiEnabled != b.wifiEnabled || a.bleEnabled != b.bleEnabled ||
      a.wifiUp != b.wifiUp || a.bleUp != b.bleUp || a.sdUp != b.sdUp ||
      a.activeScan != b.activeScan || a.darkTheme != b.darkTheme ||
      a.wifi != b.wifi || a.ble != b.ble || a.rid != b.rid ||
      a.drops != b.drops ||
      a.hasWifiSignal != b.hasWifiSignal || a.hasBleSignal != b.hasBleSignal ||
      a.wifiRssi != b.wifiRssi || a.bleRssi != b.bleRssi ||
      std::strcmp(a.latestWifi, b.latestWifi) != 0 ||
      std::strcmp(a.latestBle, b.latestBle) != 0 ||
      std::strcmp(a.message, b.message) != 0 ||
      a.deviceOffset != b.deviceOffset || a.deviceRecords != b.deviceRecords ||
      a.wifiRecords != b.wifiRecords || a.bleRecords != b.bleRecords ||
      a.wifiOpenRecords != b.wifiOpenRecords || a.deviceFilter != b.deviceFilter ||
      a.historyCount != b.historyCount ||
      std::memcmp(a.historyWifi, b.historyWifi, sizeof(a.historyWifi)) != 0 ||
      std::memcmp(a.historyBle, b.historyBle, sizeof(a.historyBle)) != 0 ||
      a.wardriveDistanceMeters != b.wardriveDistanceMeters ||
      a.sessionRuns != b.sessionRuns ||
      a.bleSignalHistoryCount != b.bleSignalHistoryCount ||
      std::memcmp(a.bleSignalHistory, b.bleSignalHistory,
                  sizeof(a.bleSignalHistory)) != 0 ||
      a.droneItemCount != b.droneItemCount ||
      std::memcmp(a.droneItems, b.droneItems, sizeof(a.droneItems)) != 0 ||
      a.loraModulePresent != b.loraModulePresent ||
      std::strcmp(a.loraModule, b.loraModule) != 0 ||
      a.loraRssi != b.loraRssi || a.loraSnr != b.loraSnr ||
      a.loraLinkUp != b.loraLinkUp ||
      std::memcmp(a.loraRx, b.loraRx, sizeof(a.loraRx)) != 0 ||
      std::memcmp(a.loraTx, b.loraTx, sizeof(a.loraTx)) != 0 ||
      a.uptimeSeconds / 60 != b.uptimeSeconds / 60 ||
      a.karmaCount != b.karmaCount || a.karmaProbes != b.karmaProbes ||
      a.karmaClients != b.karmaClients || a.karmaOffset != b.karmaOffset ||
      a.karmaSelected != b.karmaSelected || a.karmaCollecting != b.karmaCollecting ||
      a.karmaApUp != b.karmaApUp ||
      std::strcmp(a.karmaTarget, b.karmaTarget) != 0 ||
      a.gpsEnabled != b.gpsEnabled || a.gpsHasFix != b.gpsHasFix ||
      a.gpsLatitude != b.gpsLatitude || a.gpsLongitude != b.gpsLongitude ||
      a.gpsAltitude != b.gpsAltitude || a.gpsSpeed != b.gpsSpeed ||
      a.gpsCourse != b.gpsCourse || a.gpsSatellites != b.gpsSatellites ||
      a.gpsHdop != b.gpsHdop || a.gpsFixQuality != b.gpsFixQuality ||
      std::strcmp(a.gpsStatusText, b.gpsStatusText) != 0 ||
      a.wardriveActive != b.wardriveActive ||
      a.loraActive != b.loraActive ||
      a.uploadActive != b.uploadActive ||
      a.batteryPercent != b.batteryPercent ||
      a.labOnlyTestsEnabled != b.labOnlyTestsEnabled ||
      a.eapolCapturing != b.eapolCapturing ||
      a.eapolDeauthActive != b.eapolDeauthActive ||
      a.handshakesCaptured != b.handshakesCaptured ||
      a.pmkidsCaptured != b.pmkidsCaptured ||
      a.deauthSent != b.deauthSent ||
      a.eapolTargetCount != b.eapolTargetCount ||
      a.eapolChannel != b.eapolChannel) {
    return true;
  }
  for (int i = 0; i < figlicious::ui::kMaxDeviceRows; ++i) {
    if (std::memcmp(&a.deviceItems[i], &b.deviceItems[i],
                    sizeof(a.deviceItems[i])) != 0)
      return true;
  }
  for (int i = 0; i < 2; ++i) {
    if (std::memcmp(&a.karmaItems[i], &b.karmaItems[i],
                    sizeof(a.karmaItems[i])) != 0)
      return true;
  }
  return false;
}

inline bool uiStateEqualExceptHeader(const figlicious::ui::UiState& a,
                                     const figlicious::ui::UiState& b) {
  if (a.page != b.page ||
      std::memcmp(a.scroll, b.scroll, sizeof(a.scroll)) != 0 ||
      std::memcmp(a.settingsOpen, b.settingsOpen,
                  sizeof(a.settingsOpen)) != 0 ||
      std::memcmp(a.apiOpen, b.apiOpen, sizeof(a.apiOpen)) != 0 ||
      std::memcmp(a.apiReveal, b.apiReveal, sizeof(a.apiReveal)) != 0 ||
      a.wifiDraft != b.wifiDraft || a.bleDraft != b.bleDraft ||
      a.activeDraft != b.activeDraft || a.mapFilter != b.mapFilter ||
      a.mapZoom != b.mapZoom || a.confirmRestart != b.confirmRestart ||
      a.recentExpanded != b.recentExpanded ||
      a.overviewTab != b.overviewTab || a.recentFilter != b.recentFilter ||
      a.wardriveTab != b.wardriveTab || a.wifiTab != b.wifiTab ||
      a.bleTab != b.bleTab || a.droneTab != b.droneTab ||
      a.loraTab != b.loraTab || a.eapolDeauthMode != b.eapolDeauthMode ||
      a.eapolDeauthAll != b.eapolDeauthAll ||
      a.eapolSelectedIndex != b.eapolSelectedIndex ||
      a.eapolChannel != b.eapolChannel ||
      a.confirmDeauth != b.confirmDeauth ||
      a.confirmEapolCapture != b.confirmEapolCapture) {
    return false;
  }
  return true;
}

inline bool uiTabChanged(const figlicious::ui::UiState& a,
                         const figlicious::ui::UiState& b) {
  return a.wardriveTab != b.wardriveTab || a.wifiTab != b.wifiTab ||
         a.bleTab != b.bleTab || a.droneTab != b.droneTab ||
         a.loraTab != b.loraTab;
}

extern "C" void app_main(void) {
  using namespace figlicious;
  const auto& board = board::activeBoard();
  if (board::validateBoard(board)) { ESP_LOGE("FIG2", "invalid board profile"); return; }
  gpio_config_t button{};
  button.pin_bit_mask = 1ULL << board.bootButtonGpio;
  button.mode = GPIO_MODE_INPUT;
  button.pull_up_en = GPIO_PULLUP_ENABLE;
  gpio_config(&button);
  if (gpio_get_level(static_cast<gpio_num_t>(board.bootButtonGpio)) == 0) {
    runDiagnostics();
    return;
  }
  esp_err_t err = nvs_flash_init();
  if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    nvs_flash_erase();
    err = nvs_flash_init();
  }
  if (err != ESP_OK) ESP_LOGW("FIG2", "NVS unavailable: %s", esp_err_to_name(err));
  // Initialize both SPI DMA buses before drawing, so SD setup or failure
  // cleanup cannot reset the display's active DMA channel.
  bsp::SdCard sd;
  const bool sdReady = sd.init(board.sd) == ESP_OK;
  bsp::Backlight backlight;
  backlight.init(board.display.backlight, FIGLICIOUS_BACKLIGHT_ACTIVE_LOW == 0);
  if (backlight.ready()) backlight.setPercent(0);
  bsp::Display display;
  if (display.init(board) != ESP_OK) { ESP_LOGE("FIG2", "display unavailable"); return; }
  if (backlight.ready()) backlight.setPercent(100);
  const auto splashError = ui::drawSplash(display);
  if (splashError != ESP_OK)
    ESP_LOGE("FIG2", "splash draw failed: %s", esp_err_to_name(splashError));
  else
    vTaskDelay(pdMS_TO_TICKS(1500));

  // Initialize GNSS if board supports it
#if defined(FIGLICIOUS_GNSS_ENABLED) && FIGLICIOUS_GNSS_ENABLED == 1
  bool gnssReady = false;
  if (board.gnssRxGpio >= 0 && board.gnssUsesConsoleUart) {
    gnssReady = bsp::gpsSetup();
    if (!gnssReady) {
      ESP_LOGW("FIG2", "GNSS initialization failed");
    }
  }
#endif

  bsp::Touch touch;
  const bool touchReady = touch.init(board.touch) == ESP_OK;
  if (touchReady && !app::loadCalibration(touch, display.rotation())) {
    ESP_LOGI("FIG2", "touch calibration required for rotation %u",
             static_cast<unsigned>(display.rotation()));
    if (app::calibrate(display, touch))
      ESP_LOGI("FIG2", "touch calibration saved");
    else
      ESP_LOGW("FIG2", "touch calibration failed");
  }
  CollectionsEap::setDisplay(display);
  CollectionsEap::setTouch(touch);
  GoodKarma::setDisplay(display);
  GoodKarma::setTouch(touch);
  PacketMonitor::setDisplay(display);
  PacketMonitor::setTouch(touch);
  BeaconSpammer::setDisplay(display);
  BeaconSpammer::setTouch(touch);
  Deauther::setDisplay(display);
  Deauther::setTouch(touch);
  AuthFlood::setDisplay(display);
  AuthFlood::setTouch(touch);
  DeauthDetect::setDisplay(display);
  DeauthDetect::setTouch(touch);
  WifiScan::setDisplay(display);
  WifiScan::setTouch(touch);
  StationScan::setDisplay(display);
  StationScan::setTouch(touch);
  CaptivePortal::setDisplay(display);
  CaptivePortal::setTouch(touch);
  touchButtonsSetup(display, touch);
  static app::Runtime runtime;
  if (!runtime.ready()) { ESP_LOGE("FIG2", "runtime allocation failed"); return; }
  runtime.setSd(sdReady);
  runtime.setScreen(display.width(), display.height());
  if (xTaskCreate(app::Runtime::entry, "fig_core", 12288, &runtime, 5, nullptr) != pdPASS) {
    ESP_LOGE("FIG2", "core task failed"); return;
  }

  // GNSS polling task
#if defined(FIGLICIOUS_GNSS_ENABLED) && FIGLICIOUS_GNSS_ENABLED == 1
  if (gnssReady) {
    runtime.setGpsEnabled(true);
    xTaskCreate([](void* arg) {
      auto* rt = static_cast<app::Runtime*>(arg);
      for (;;) {
        rt->onGpsUpdate();
        vTaskDelay(pdMS_TO_TICKS(100));
      }
    }, "gnss_poll", 4096, &runtime, 5, nullptr);
  }
#endif

  const ui::ScreenLayout layout(display.width(), display.height());
  ui::UiState uiState{};
  bool wasPressed = false;
  bool pressActive = false;
  bool dragging = false;
  bool wifiSwipeLatched = false;  // one sub-tab switch per horizontal gesture
  int pressX = 0, pressY = 0, lastX = 0, lastY = 0;
  bool loggedFirstDraw = false;
  bool needsFullDraw = true;
  std::uint8_t overviewDirty = 0;
  std::uint8_t uiUpdateDirty = 0;
  ui::Page uiUpdateOldPage = uiState.page;
  ui::Snapshot displayedView{};
  TickType_t lastDraw = 0;
  TickType_t lastDataDraw = 0;
  TickType_t lastPoll = 0;
  for (;;) {
    const ui::Page pageBeforeInput = uiState.page;
    const auto sample = touchReady ? touch.read() : bsp::Touch::Sample{};
    int x = 0, y = 0;
    if (sample.pressed) {
      const bool mapped =
          touch.mapToScreen(sample, display.width(), display.height(), &x, &y);
      if (!wasPressed) {
        pressActive = mapped;
        if (mapped) {
          pressX = x;
          pressY = y;
          lastX = x;
          lastY = y;
          dragging = false;
          wifiSwipeLatched = false;
        }
      } else if (pressActive && mapped) {
        const int dx = x - lastX;
        const int dy = y - lastY;
        if (!dragging && (std::abs(x - pressX) > 8 || std::abs(y - pressY) > 8))
          dragging = true;
        if (dragging && (dx != 0 || dy != 0)) {
          const int index = static_cast<int>(uiState.page);
          const std::int16_t previousScroll = uiState.scroll[index];
          if (dy != 0) {
            int next = static_cast<int>(previousScroll) - dy;
            if (next < -32768) next = -32768;
            if (next > 32767) next = 32767;
            uiState.scroll[index] = static_cast<std::int16_t>(next);
          }
          // Horizontal swipe cycles Wi-Fi sub-tabs: Discover → Channels → EAPOL → Tools.
          // Swipe left (finger moves left) advances to the next tab; swipe right
          // goes back. Latched on total displacement so one gesture switches
          // exactly one tab.
          if (uiState.page == ui::Page::Wifi && !wifiSwipeLatched) {
            const int totalDx = x - pressX;
            if (totalDx < -60) {
              uiState.wifiTab = (uiState.wifiTab + 1) % 4;
              uiState.scroll[static_cast<int>(ui::Page::Wifi)] = 0;
              wifiSwipeLatched = true;
              uiUpdateDirty |= ui::kUiDirtyTabs | ui::kUiDirtyBody;
              lastDraw = 0;
            } else if (totalDx > 60) {
              uiState.wifiTab = (uiState.wifiTab + 3) % 4;
              uiState.scroll[static_cast<int>(ui::Page::Wifi)] = 0;
              wifiSwipeLatched = true;
              uiUpdateDirty |= ui::kUiDirtyTabs | ui::kUiDirtyBody;
              lastDraw = 0;
            }
          }
          ui::clampScroll(layout, uiState, displayedView);
          if (uiState.scroll[index] != previousScroll || dx != 0) {
            uiUpdateDirty |= ui::kUiDirtyBody;
            if (uiState.headerMenuOpen)
              uiUpdateDirty |= ui::kUiDirtyPopover;
            lastDraw = 0;
          }
        }
        lastX = x;
        lastY = y;
      }
    } else {
      if (wasPressed && pressActive && !dragging &&
          uiState.page != ui::Page::GoodKarma &&
          uiState.page != ui::Page::CollectionsEap) {
        const ui::UiState uiBefore = uiState;
        const ui::Action action =
            ui::actionAt(layout, uiState, displayedView, pressX, pressY);
        bool acted = true;
        switch (action) {
          case ui::Action::TabOverview: uiState.page = ui::Page::Overview; break;
          case ui::Action::TabWardrive: uiState.page = ui::Page::Wardrive; break;
          case ui::Action::TabWifi: uiState.page = ui::Page::Wifi; break;
          case ui::Action::TabBluetooth: uiState.page = ui::Page::Bluetooth; break;
          case ui::Action::TabDrone: uiState.page = ui::Page::Drone; break;
          case ui::Action::TabLora: uiState.page = ui::Page::Lora; break;
          case ui::Action::TabMap:
            uiState.page = ui::Page::Wardrive;
            uiState.wardriveTab = 1;
            break;
          case ui::Action::TabDevices:
            uiState.page = ui::Page::Wifi;
            uiState.wifiTab = 0;
            break;
          case ui::Action::TabLogs: uiState.page = ui::Page::Settings; break;
          case ui::Action::TabSettings: uiState.page = ui::Page::Settings; break;
          case ui::Action::TabGps: uiState.page = ui::Page::Gps; break;
          case ui::Action::HeaderMenu:
            uiState.headerMenuOpen = !uiState.headerMenuOpen;
            break;
          case ui::Action::HeaderClose: uiState.headerMenuOpen = false; break;
          case ui::Action::HeaderWifi: runtime.send(app::Command::Wifi); break;
          case ui::Action::HeaderBle: runtime.send(app::Command::Ble); break;
          case ui::Action::HeaderLora: runtime.send(app::Command::LoRa); break;
          case ui::Action::OverviewLive: uiState.overviewTab = 0; break;
          case ui::Action::OverviewAllTime: uiState.overviewTab = 1; break;
          case ui::Action::OverviewRecent: uiState.overviewTab = 2; break;
          case ui::Action::RecentFilterAll: uiState.recentFilter = 0; break;
          case ui::Action::RecentFilterWifi: uiState.recentFilter = 1; break;
          case ui::Action::RecentFilterBle: uiState.recentFilter = 2; break;
          case ui::Action::RecentToggle:
            uiState.recentExpanded = !uiState.recentExpanded;
            break;
          case ui::Action::WardriveLive: uiState.wardriveTab = 0; break;
          case ui::Action::WardriveMapTab: uiState.wardriveTab = 1; break;
          case ui::Action::WardriveHistory: uiState.wardriveTab = 2; break;
          case ui::Action::WifiDiscover: uiState.wifiTab = 0; break;
          case ui::Action::WifiChannels: uiState.wifiTab = 1; break;
          case ui::Action::WifiEapol: uiState.wifiTab = 2; break;
          case ui::Action::WifiTools: uiState.wifiTab = 3; break;
          case ui::Action::BleNearby: uiState.bleTab = 0; break;
          case ui::Action::BleSignals: uiState.bleTab = 1; break;
          case ui::Action::BleHistory: uiState.bleTab = 2; break;
          case ui::Action::DroneRemoteId: uiState.droneTab = 0; break;
          case ui::Action::DroneAlerts: uiState.droneTab = 1; break;
          case ui::Action::DroneHistory: uiState.droneTab = 2; break;
          case ui::Action::LoraStatus: uiState.loraTab = 0; break;
          case ui::Action::LoraTraffic: uiState.loraTab = 1; break;
          case ui::Action::LoraHistory: uiState.loraTab = 2; break;
          case ui::Action::OpenGps: uiState.page = ui::Page::Gps; break;
          case ui::Action::MapFilterAll: uiState.mapFilter = 0; break;
          case ui::Action::MapFilterWifi: uiState.mapFilter = 1; break;
          case ui::Action::MapFilterBle: uiState.mapFilter = 2; break;
          case ui::Action::MapFilterOpen: uiState.mapFilter = 3; break;
          case ui::Action::MapZoomIn:
            if (uiState.mapZoom < 3) ++uiState.mapZoom;
            break;
          case ui::Action::MapZoomOut:
            if (uiState.mapZoom > 1) --uiState.mapZoom;
            break;
          case ui::Action::DeviceFilterAll:
            runtime.send(app::Command::DeviceFilter, {}, 0);
            break;
          case ui::Action::DeviceFilterWifi:
            runtime.send(app::Command::DeviceFilter, {}, 1);
            break;
          case ui::Action::DeviceFilterBle:
            runtime.send(app::Command::DeviceFilter, {}, 2);
            break;
          case ui::Action::DevicePrevious:
            runtime.send(app::Command::DevicePrevious);
            break;
          case ui::Action::DeviceNext:
            runtime.send(app::Command::DeviceNext);
            break;
          case ui::Action::DeviceRow: {
            const int row = layout.deviceRowAt(pressY);
            if (row >= 0 && row < ui::kMaxDeviceRows) {
              const auto& item = displayedView.deviceItems[row];
              if (!item.ble && item.address[0]) {
                const auto address = core::MacAddress::parse(item.address);
                if (address) runtime.send(app::Command::Visibility, *address);
              }
            }
            break;
          }
          case ui::Action::Export: runtime.send(app::Command::Export); break;
          case ui::Action::GoodKarma: 
            uiState.page = ui::Page::GoodKarma; 
            break;
          case ui::Action::CollectionsEap: 
            uiState.page = ui::Page::CollectionsEap; 
            break;
          case ui::Action::KarmaPrevious:
#ifdef FIGLICIOUS_ARDUINO_COMPAT
            runtime.send(app::Command::KarmaPrevious);
#endif
            break;
          case ui::Action::KarmaNext: 
#ifdef FIGLICIOUS_ARDUINO_COMPAT
            runtime.send(app::Command::KarmaNext); 
#endif
            break;
          case ui::Action::KarmaAttack:
#ifdef FIGLICIOUS_ARDUINO_COMPAT
            runtime.send(app::Command::KarmaAttack);
#endif
            break;
          case ui::Action::KarmaFirst:
#ifdef FIGLICIOUS_ARDUINO_COMPAT
            runtime.send(app::Command::KarmaFirst);
#endif
            break;
          case ui::Action::KarmaSecond:
#ifdef FIGLICIOUS_ARDUINO_COMPAT
            runtime.send(app::Command::KarmaSecond);
#endif
            break;
          case ui::Action::SettingsCategory: {
            const int category = ui::settingsCategoryAt(
                layout, uiState, displayedView, pressY);
            if (category >= 0 && category < ui::kSettingsCategoryCount)
              uiState.settingsOpen[category] = !uiState.settingsOpen[category];
            break;
          }
          case ui::Action::SettingsApiToggle: {
            const int api =
                ui::settingsApiAt(layout, uiState, displayedView, pressY);
            if (api >= 0 && api < ui::kSettingsApiCount)
              uiState.apiOpen[api] = !uiState.apiOpen[api];
            break;
          }
          case ui::Action::SettingsApiReveal: {
            const int api = ui::settingsApiRevealAt(
                layout, uiState, displayedView, pressY);
            if (api >= 0 && api < ui::kSettingsApiCount)
              uiState.apiReveal[api] = !uiState.apiReveal[api];
            break;
          }
          case ui::Action::SettingsExpandAll: {
            bool anyClosed = false;
            for (int i = 0; i < ui::kSettingsCategoryCount; ++i)
              if (!uiState.settingsOpen[i]) anyClosed = true;
            for (int i = 0; i < ui::kSettingsCategoryCount; ++i)
              uiState.settingsOpen[i] = anyClosed;
            ui::clampScroll(layout, uiState, displayedView);
            break;
          }
          case ui::Action::SettingsWifi: {
            const bool next = !ui::effectiveWifi(displayedView, uiState);
            uiState.wifiDraft =
                next == displayedView.wifiEnabled ? -1 : (next ? 1 : 0);
            break;
          }
          case ui::Action::SettingsBle: {
            const bool next = !ui::effectiveBle(displayedView, uiState);
            uiState.bleDraft =
                next == displayedView.bleEnabled ? -1 : (next ? 1 : 0);
            break;
          }
          case ui::Action::SettingsActive: {
            const bool next = !ui::effectiveActive(displayedView, uiState);
            uiState.activeDraft =
                next == displayedView.activeScan ? -1 : (next ? 1 : 0);
            break;
          }
          case ui::Action::SettingsApply: {
            const bool wifi = ui::effectiveWifi(displayedView, uiState);
            const bool ble = ui::effectiveBle(displayedView, uiState);
            const bool active = ui::effectiveActive(displayedView, uiState);
            if (wifi != displayedView.wifiEnabled)
              runtime.send(app::Command::Wifi);
            if (ble != displayedView.bleEnabled)
              runtime.send(app::Command::Ble);
            if (active != displayedView.activeScan)
              runtime.send(app::Command::Active);
            uiState.wifiDraft = -1;
            uiState.bleDraft = -1;
            uiState.activeDraft = -1;
            break;
          }
          case ui::Action::SettingsDiscard:
            uiState.wifiDraft = -1;
            uiState.bleDraft = -1;
            uiState.activeDraft = -1;
            break;
          case ui::Action::ThemeLight:
            runtime.send(app::Command::SetTheme, {}, 0);
            break;
          case ui::Action::ThemeDark:
            runtime.send(app::Command::SetTheme, {}, 1);
            break;
          case ui::Action::ToggleWifi: runtime.send(app::Command::Wifi); break;
          case ui::Action::ToggleBle: runtime.send(app::Command::Ble); break;
          case ui::Action::ToggleActive: runtime.send(app::Command::Active); break;
          case ui::Action::ToggleTheme: runtime.send(app::Command::Theme); break;
          case ui::Action::ToggleWardrive: runtime.send(app::Command::Wardrive); break;
          case ui::Action::ToggleLoRa: runtime.send(app::Command::LoRa); break;
          case ui::Action::ToggleUpload: runtime.send(app::Command::Upload); break;
          case ui::Action::OverviewWifi: runtime.send(app::Command::Wifi); break;
          case ui::Action::OverviewBle: runtime.send(app::Command::Ble); break;
          case ui::Action::OverviewEdroneHome:
            ESP_LOGW("FIG2", "eDrone Home: RTL engaged");
            break;
          case ui::Action::OverviewGameTime:
            ESP_LOGW("FIG2", "Game Time: mode engaged");
            break;
          case ui::Action::Calibrate:
            if (!app::calibrate(display, touch))
              ESP_LOGW("FIG2", "touch calibration failed");
            break;
          case ui::Action::RestartPrompt: uiState.confirmRestart = true; break;
          case ui::Action::ConfirmRestart: esp_restart(); break;
          case ui::Action::CancelRestart: uiState.confirmRestart = false; break;
          case ui::Action::ConfirmReconnect: {
            if (uiState.reconnectTargetIndex >= 0) {
              runtime.send(app::Command::WifiConnect, {}, uiState.reconnectTargetIndex);
              std::snprintf(uiState.reconnectStatus, sizeof(uiState.reconnectStatus),
                            "Connecting...");
              uiState.confirmReconnect = false;
            }
            break;
          }
          case ui::Action::CancelReconnect: {
            uiState.confirmReconnect = false;
            uiState.reconnectTargetIndex = -1;
            uiState.reconnectStatus[0] = '\0';
            break;
          }
          case ui::Action::ConfirmDeauth: {
            uiState.confirmDeauth = false;
            runtime.send(app::Command::WifiDeauth);
            break;
          }
          case ui::Action::CancelDeauth: {
            uiState.confirmDeauth = false;
            break;
          }
          case ui::Action::ConfirmEapolCapture: {
            uiState.confirmEapolCapture = false;
            runtime.send(app::Command::WifiEapolCapture);
            break;
          }
          case ui::Action::CancelEapolCapture: {
            uiState.confirmEapolCapture = false;
            break;
          }
          case ui::Action::WifiStop: {
            if (displayedView.eapolCapturing) {
              runtime.send(app::Command::WifiStopEapolCapture);
            }
            if (displayedView.eapolDeauthActive) {
              runtime.send(app::Command::WifiStopDeauth);
            }
            break;
          }
          case ui::Action::GoingPublic: uiState.confirmGoingPublic = true; break;
          case ui::Action::ConfirmGoingPublic: {
            uiState.confirmGoingPublic = false;
            displayedView.labOnlyTestsEnabled = false;
            nvs_handle_t nvs;
            if (nvs_open("figlicious", NVS_READWRITE, &nvs) == ESP_OK) {
              std::uint8_t value = 0;
              nvs_set_u8(nvs, "labet", value);
              nvs_commit(nvs);
              nvs_close(nvs);
            }
            break;
          }
          case ui::Action::CancelGoingPublic: uiState.confirmGoingPublic = false; break;
          case ui::Action::None: acted = false; break;
        }
        if (acted) {
          const bool headerMenuAction =
              action == ui::Action::HeaderMenu ||
              action == ui::Action::HeaderClose;
          const bool headerToggleAction =
              action == ui::Action::HeaderWifi ||
              action == ui::Action::HeaderBle ||
              action == ui::Action::HeaderLora;
          if (!headerMenuAction && !headerToggleAction)
            uiState.headerMenuOpen = false;
          ui::clampScroll(layout, uiState, displayedView);
          const bool popoverChanged =
              uiState.headerMenuOpen != uiBefore.headerMenuOpen;
          if (action == ui::Action::RestartPrompt ||
              action == ui::Action::CancelRestart) {
            // The confirmation dialog covers the entire panel, so opening or
            // closing it needs a full restore of the underlying chrome.
            needsFullDraw = true;
            lastDraw = 0;
          } else if (uiState.page != uiBefore.page) {
            // Page navigation: paint the new page opaquely without clearing
            // its whole background first, and update only the changed footer
            // tab tiles.
            uiUpdateDirty |= ui::kUiDirtyPage | ui::kUiDirtyFooter;
            uiUpdateOldPage = uiBefore.page;
            if (popoverChanged)
              uiUpdateDirty |= ui::kUiDirtyHeader | ui::kUiDirtyPopover;
            lastDraw = 0;
          } else if (uiState.page == ui::Page::Overview) {
            if (popoverChanged) {
              overviewDirty |= ui::kOverviewDirtyHeaderStrip;
              if (!uiState.headerMenuOpen)
                overviewDirty |= ui::kOverviewDirtyClearPopover;
            }
            if (uiState.overviewTab != uiBefore.overviewTab)
              overviewDirty |= ui::kOverviewDirtyTabs;
            if (uiState.recentFilter != uiBefore.recentFilter ||
                uiState.recentExpanded != uiBefore.recentExpanded)
              overviewDirty |= ui::kOverviewDirtyRecent;
            if (headerMenuAction || popoverChanged ||
                uiState.overviewTab != uiBefore.overviewTab ||
                uiState.recentFilter != uiBefore.recentFilter ||
                uiState.recentExpanded != uiBefore.recentExpanded)
              lastDraw = 0;
            // Actions that only sent runtime commands (header toggles etc.)
            // intentionally do nothing here: the live snapshot update will
            // repaint only the cells that actually changed.
          } else {
            const bool contentChanged =
                !uiStateEqualExceptHeader(uiState, uiBefore);
            if (contentChanged) {
              if (uiTabChanged(uiState, uiBefore))
                uiUpdateDirty |= ui::kUiDirtyTabs;
              uiUpdateDirty |= ui::kUiDirtyBody;
            }
            if (popoverChanged)
              uiUpdateDirty |= ui::kUiDirtyHeader | ui::kUiDirtyPopover;
            if (contentChanged || popoverChanged) lastDraw = 0;
          }
        }
      }
      pressActive = false;
      dragging = false;
    }
    if (uiState.page != pageBeforeInput) {
#ifdef FIGLICIOUS_ARDUINO_COMPAT
      if (pageBeforeInput == ui::Page::Gps &&
          uiState.page != ui::Page::Gps) {
        // GPS page exit: nothing to clean up (GNSS driver keeps running)
      } else if (uiState.page == ui::Page::Gps &&
                 pageBeforeInput != ui::Page::Gps) {
        // GPS page entry: nothing to set up (GNSS driver already running)
      }
#endif
      if (pageBeforeInput == ui::Page::GoodKarma &&
          uiState.page != ui::Page::GoodKarma) {
        GoodKarma::cleanup();
      } else if (uiState.page == ui::Page::GoodKarma &&
                 pageBeforeInput != ui::Page::GoodKarma) {
        GoodKarma::setup();
      }
      if (pageBeforeInput == ui::Page::CollectionsEap &&
          uiState.page != ui::Page::CollectionsEap) {
        CollectionsEap::cleanup();
      } else if (uiState.page == ui::Page::CollectionsEap &&
                 pageBeforeInput != ui::Page::CollectionsEap) {
        CollectionsEap::setup();
      }
      ui::clampScroll(layout, uiState, displayedView);
    }
    wasPressed = sample.pressed;
    const TickType_t now = xTaskGetTickCount();
    if (uiState.page == ui::Page::GoodKarma) {
      GoodKarma::loop();
      lastDraw = now;
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (uiState.page == ui::Page::CollectionsEap) {
      CollectionsEap::loop();
      if (CollectionsEap::isExitRequested()) {
        CollectionsEap::cleanup();
        uiState.page = ui::Page::Overview;
        ui::clampScroll(layout, uiState, displayedView);
        uiUpdateDirty |= ui::kUiDirtyPage | ui::kUiDirtyFooter;
        uiUpdateOldPage = ui::Page::CollectionsEap;
      }
      lastDraw = now;
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    const auto nextView = runtime.snapshot();
    // Sync Wi-Fi station connection state into the UI reconnect status.
    const auto st = runtime.stationState();
    switch (st) {
      case core::WifiStationState::Connecting:
        std::snprintf(uiState.reconnectStatus, sizeof(uiState.reconnectStatus),
                      "Connecting...");
        break;
      case core::WifiStationState::Connected:
        std::snprintf(uiState.reconnectStatus, sizeof(uiState.reconnectStatus),
                      "Connected");
        break;
      case core::WifiStationState::Failed:
        std::snprintf(uiState.reconnectStatus, sizeof(uiState.reconnectStatus),
                      "Failed");
        break;
      case core::WifiStationState::Disconnected:
        if (uiState.reconnectStatus[0] == '\0' ||
            std::strcmp(uiState.reconnectStatus, "Connecting...") == 0 ||
            std::strcmp(uiState.reconnectStatus, "Connected") == 0 ||
            std::strcmp(uiState.reconnectStatus, "Failed") == 0) {
          uiState.reconnectStatus[0] = '\0';
        }
        break;
    }
    bool shouldDraw = false;
    bool isFull = false;
    bool liveUpdate = false;
    bool overviewPartial = false;
    bool uiPartial = false;
    if (needsFullDraw) {
      shouldDraw = true;
      isFull = true;
    } else if (overviewDirty != 0) {
      shouldDraw = true;
      overviewPartial = true;
    } else if (uiUpdateDirty != 0) {
      shouldDraw = true;
      uiPartial = true;
    } else if (now - lastPoll >= pdMS_TO_TICKS(250)) {
      lastPoll = now;
      bool changed = snapshotChanged(displayedView, nextView);
      // The Overview elapsed clock ticks once a second; refresh only its
      // summary card instead of repainting the whole page every frame.
      if (!changed && uiState.page == ui::Page::Overview &&
          now - lastDataDraw >= pdMS_TO_TICKS(1000) &&
          nextView.uptimeSeconds != displayedView.uptimeSeconds) {
        changed = true;
      }
      if (changed) {
        shouldDraw = true;
        liveUpdate = true;
      }
    }
    // A theme change repaints every surface, so partial interaction masks
    // must fall back to a full redraw instead of mixing light/dark pixels.
    if (shouldDraw && !isFull && nextView.darkTheme != displayedView.darkTheme)
      isFull = true;

    if (shouldDraw) {
      ui::clampScroll(layout, uiState, nextView);
      int drawError = ESP_OK;
      if (isFull) {
        drawError = ui::drawAppScreen(display, nextView, uiState, true);
      } else if (overviewPartial) {
        drawError = ui::drawAppScreenOverviewUpdate(display, nextView, uiState,
                                                     overviewDirty);
      } else if (uiPartial) {
        drawError = ui::drawAppScreenUpdate(display, nextView, uiState,
                                            uiUpdateDirty, uiUpdateOldPage);
      } else if (liveUpdate) {
        drawError =
            ui::drawAppScreenLive(display, nextView, displayedView, uiState);
      }
      if (drawError != ESP_OK) {
        ESP_LOGE("FIG2", "screen draw failed: %s", esp_err_to_name(drawError));
        needsFullDraw = true;
        overviewDirty = 0;
        uiUpdateDirty = 0;
      } else {
        displayedView = nextView;
        needsFullDraw = false;
        overviewDirty = 0;
        uiUpdateDirty = 0;
        if (!loggedFirstDraw) {
          ESP_LOGI("FIG2", "main screen drawn");
          loggedFirstDraw = true;
        }
      }
      lastDraw = xTaskGetTickCount();
      if (liveUpdate) lastDataDraw = lastDraw;
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
