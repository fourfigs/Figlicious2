#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "app/good_karma.hpp"
#include "collections_eap.h"
#include "app/radios.hpp"
#include "app/ble_fields.hpp"
#include "board/board_profile.hpp"
#include "bsp/backlight.hpp"
#include "bsp/display.hpp"
#include "bsp/sd_card.hpp"
#include "bsp/touch.hpp"
#include "ui/app_screen.hpp"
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

#ifdef FIGLICIOUS_ARDUINO_COMPAT
#include "arduino_foundation.hpp"
#endif

void runDiagnostics(void);

#ifndef FIGLICIOUS_BACKLIGHT_ACTIVE_LOW
#define FIGLICIOUS_BACKLIGHT_ACTIVE_LOW 0
#endif

namespace figlicious::app {
namespace {
constexpr const char* kTag = "FIG2";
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
  KarmaNext, KarmaAttack, KarmaFirst, KarmaSecond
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
              karma_(wifiRadio_),
              wifi_(&wifiRadio_, nullptr, &log_, &alerts_, &clock_),
              ble_(&bleRadio_, nullptr, nullptr, &log_, &alerts_, &clock_),
              wardriver_(clock_, &log_, &alerts_),
              drone_(droneConfig(), &log_, &alerts_, &clock_) {
    nvs_handle_t nvs;
    if (nvs_open("figlicious", NVS_READONLY, &nvs) == ESP_OK) {
      std::uint8_t value;
      if (nvs_get_u8(nvs, "wifi", &value) == ESP_OK) view_.wifiEnabled = value;
      if (nvs_get_u8(nvs, "ble", &value) == ESP_OK) view_.bleEnabled = value;
      if (nvs_get_u8(nvs, "dark", &value) == ESP_OK) view_.darkTheme = value != 0;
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
      xSemaphoreGive(mutex_);
    }
    return out;
  }
  static void entry(void* arg) { static_cast<Runtime*>(arg)->run(); }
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
      for (int i = 0; i < visible && i < ui::kMaxDeviceRows; ++i) {
        auto& item = view_.deviceItems[i];
        item = {};
        const std::size_t index = deviceOffset_ + static_cast<std::size_t>(i);
        if (index >= total) continue;
        const bool isWifi = deviceFilter_ == 1 ||
                            (deviceFilter_ == 0 && index < wifiCount);
        if (isWifi) {
          const auto& ap = wifiRecords[index].ap;
          std::snprintf(item.name, sizeof(item.name), "%.32s",
                        ap.ssid.empty() ? "<hidden>" : ap.ssid.c_str());
          for (char& ch : item.name)
            if (ch != '\0' && (static_cast<unsigned char>(ch) < 32 ||
                               static_cast<unsigned char>(ch) > 126)) ch = '?';
          std::snprintf(item.address, sizeof(item.address), "%s",
                        ap.bssid.toString().c_str());
          item.rssi = ap.rssiDbm;
          item.channel = ap.channel;
          item.hidden =
              std::find(hiddenWifi_.begin(), hiddenWifi_.end(), ap.bssid) !=
              hiddenWifi_.end();
          item.ble = false;
          item.open = ap.authMode == core::WifiAuthMode::Open;
        } else {
          const std::size_t bleIndex =
              deviceFilter_ == 2 ? index : index - wifiCount;
          const auto& device = bleRecords[bleIndex].device;
          std::snprintf(item.name, sizeof(item.name), "%.32s",
                        device.name.empty() ? device.address.toString().c_str()
                                            : device.name.c_str());
          for (char& ch : item.name)
            if (ch != '\0' && (static_cast<unsigned char>(ch) < 32 ||
                               static_cast<unsigned char>(ch) > 126)) ch = '?';
          std::snprintf(item.address, sizeof(item.address), "%s",
                        device.address.toString().c_str());
          item.rssi = device.rssiDbm;
          item.channel = 0;
          item.hidden = false;
          item.ble = true;
          item.open = false;
        }
      }
      const auto karmaStatus = karma_.engine().status();
      if (karmaOffset_ >= karmaStatus.ssidCount)
        karmaOffset_ = karmaStatus.ssidCount == 0
                           ? 0
                           : (karmaStatus.ssidCount - 1) / 2 * 2;
      view_.karmaCount = static_cast<unsigned>(karmaStatus.ssidCount);
      view_.karmaProbes = karmaStatus.probes;
      view_.karmaClients = static_cast<unsigned>(karmaStatus.clients);
      view_.karmaOffset = static_cast<unsigned>(karmaOffset_);
      view_.karmaSelected = karmaStatus.selected;
      view_.karmaCollecting = karma_.collecting();
      view_.karmaApUp = karma_.attacking();
      std::snprintf(view_.karmaTarget, sizeof(view_.karmaTarget), "%.32s",
                    karmaStatus.selectedSsid.c_str());
      const auto& karmaEntries = karma_.engine().entries();
      for (std::size_t i = 0; i < 2; ++i) {
        auto& item = view_.karmaItems[i];
        item = {};
        const std::size_t index = karmaOffset_ + i;
        if (index >= karmaStatus.ssidCount) continue;
        const auto& entry = karmaEntries[index];
        std::snprintf(item.ssid, sizeof(item.ssid), "%.32s", entry.ssid.c_str());
        item.probes = entry.probes;
        item.selected = static_cast<int>(index) == karmaStatus.selected;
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
      if (wifi_.status().mode == core::WifiMode::Scanner) {
        const auto stop = wifi_.stopScanner();
        if (!stop.isOk()) { message(stop.error.detail.c_str()); return; }
      }
      if (!wifi_.status().started) {
        const auto start = wifi_.start({});
        if (!start.isOk()) { message(start.error.detail.c_str()); return; }
      }
      const auto started = karma_.start();
      if (started.isOk()) {
        lastKarmaProbeLog_ = 0;
        ESP_LOGI("FIG2", "Good Karma: collection started");
        message("Listening for probe requests");
      } else {
        ESP_LOGW("FIG2", "Good Karma: start failed: %s",
                 started.error.detail.c_str());
        message(started.error.detail.c_str());
      }
      return;
    }
    if (cmd == Command::KarmaLeave) {
      const auto stopped = karma_.stop();
      karmaOffset_ = 0;
      ESP_LOGI("FIG2", "Good Karma: stopped");
      if (!stopped.isOk()) message(stopped.error.detail.c_str());
      if (!snapshot().wifiEnabled) {
        if (wifi_.status().started) wifi_.stop();
      } else if (wifi_.status().started &&
                 wifi_.status().mode == core::WifiMode::Idle) {
        const auto scanner = wifi_.startScanner(wifiRequest());
        if (!scanner.isOk()) message(scanner.error.detail.c_str());
      }
      return;
    }
    if (cmd == Command::KarmaPrevious || cmd == Command::KarmaNext) {
      const std::size_t count = karma_.engine().ssidCount();
      if (cmd == Command::KarmaPrevious) {
        if (karmaOffset_ >= 2) karmaOffset_ -= 2;
      } else if (karmaOffset_ + 2 < count) {
        karmaOffset_ += 2;
      }
      return;
    }
    if (cmd == Command::KarmaFirst || cmd == Command::KarmaSecond) {
      const std::size_t index =
          karmaOffset_ + (cmd == Command::KarmaSecond ? 1 : 0);
      const auto selected = karma_.select(index);
      if (!selected.isOk()) message("No probed SSID selected");
      else {
        const auto* entry = karma_.engine().selectedEntry();
        ESP_LOGI("FIG2", "Good Karma: selected %s",
                 entry ? entry->ssid.c_str() : "?");
      }
      return;
    }
    if (cmd == Command::KarmaAttack) {
      const auto status = karma_.toggleAttack();
      if (!status.isOk()) {
        ESP_LOGW("FIG2", "Good Karma: attack toggle failed: %s",
                 status.error.detail.c_str());
        message(status.error.detail.c_str());
      } else if (karma_.attacking()) {
        const auto* entry = karma_.engine().selectedEntry();
        ESP_LOGI("FIG2", "Good Karma: rogue AP up on %.32s",
                 entry ? entry->ssid.c_str() : "?");
        message("Rogue AP active");
      } else {
        ESP_LOGI("FIG2", "Good Karma: rogue AP stopped, collecting again");
        message("Listening for probe requests");
      }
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
      const bool collecting = karma_.collecting() && !karma_.attacking();
      karma_.observeProbe(probe);
      if (collecting) {
        const std::uint32_t nowMs =
            static_cast<std::uint32_t>(esp_timer_get_time() / 1000);
        if (lastKarmaProbeLog_ == 0 ||
            nowMs - lastKarmaProbeLog_ >= 2000) {
          lastKarmaProbeLog_ = nowMs;
          const auto karma = karma_.engine().status();
          ESP_LOGI("FIG2",
                   "Good Karma: %lu probes, %u ssids, %u clients, "
                   "last '%.32s' ch%u %ddBm",
                   static_cast<unsigned long>(karma.probes),
                   static_cast<unsigned>(karma.ssidCount),
                   static_cast<unsigned>(karma.clients), probe.ssid.c_str(),
                   static_cast<unsigned>(probe.channel), probe.rssiDbm);
        }
      }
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
      if (wifi_.status().started && xTaskGetTickCount() - lastScan >= pdMS_TO_TICKS(15000)) {
        const auto status = wifiRadio_.poll();
        if (!status.isOk()) message(status.error.detail.c_str());
        lastScan = xTaskGetTickCount();
      }
      RadioEvent event;
      for (int n = 0; n < FIGLICIOUS_EVENT_QUEUE_CAPACITY &&
                      xQueueReceive(queue_, &event, 0) == pdTRUE; ++n)
        process(event);
      karma_.tick(static_cast<std::uint32_t>(esp_timer_get_time() / 1000));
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
  std::size_t karmaOffset_{0};
  std::uint32_t lastKarmaProbeLog_{0};
  unsigned historyWifi_[12]{};
  unsigned historyBle_[12]{};
  std::uint8_t historyCount_{0};
  std::uint32_t lastHistoryMs_{0};
  int screenW_{320};
  int screenH_{240};
  std::vector<core::MacAddress> hiddenWifi_{};
  core::MacAddress lastWifiAddress_{};
  View view_{};
  Clock clock_{};
  Log log_{};
  core::CallbackAlertSink alerts_;
  WifiRadio wifiRadio_;
  BleRadio bleRadio_;
  GoodKarmaService karma_;
  core::WifiSubsystem wifi_;
  core::BleSubsystem ble_;
  core::WardriverEngine wardriver_;
  core::DroneDetector drone_;
};

struct SavedCalibration {
  std::uint32_t magic{0x46494735};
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
                  size == sizeof(saved) && saved.magic == 0x46494735 &&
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
#ifdef FIGLICIOUS_ARDUINO_COMPAT
  if (err != ESP_OK) {
    ESP_LOGE("FIG2", "Arduino initialization requires NVS");
    return;
  }
  app::initializeArduino();
#endif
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
    vTaskDelay(pdMS_TO_TICKS(1000));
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
  static app::Runtime runtime;
  if (!runtime.ready()) { ESP_LOGE("FIG2", "runtime allocation failed"); return; }
  runtime.setSd(sdReady);
  runtime.setScreen(display.width(), display.height());
  if (xTaskCreate(app::Runtime::entry, "fig_core", 12288, &runtime, 5, nullptr) != pdPASS) {
    ESP_LOGE("FIG2", "core task failed"); return;
  }
  const ui::ScreenLayout layout(display.width(), display.height());
  ui::UiState uiState{};
  ui::Page drawnPage = ui::Page::Overview;
  bool wasPressed = false;
  bool pressActive = false;
  bool dragging = false;
  int pressX = 0, pressY = 0, lastY = 0;
  bool loggedFirstDraw = false;
  bool needsFullDraw = true;
  ui::Snapshot displayedView{};
  TickType_t lastDraw = 0;
  TickType_t fullUntil = 0;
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
          lastY = y;
          dragging = false;
        }
      } else if (pressActive && mapped) {
        const int dy = y - lastY;
        if (!dragging && (std::abs(x - pressX) > 8 || std::abs(y - pressY) > 8))
          dragging = true;
        if (dragging && dy != 0) {
          const int index = static_cast<int>(uiState.page);
          int next = static_cast<int>(uiState.scroll[index]) - dy;
          if (next < -32768) next = -32768;
          if (next > 32767) next = 32767;
          uiState.scroll[index] = static_cast<std::int16_t>(next);
          ui::clampScroll(layout, uiState, displayedView);
          needsFullDraw = true;
          fullUntil = xTaskGetTickCount() + pdMS_TO_TICKS(250);
          lastDraw = 0;
        }
        lastY = y;
      }
    } else {
      if (wasPressed && pressActive && !dragging &&
          uiState.page != ui::Page::GoodKarma &&
          uiState.page != ui::Page::CollectionsEap) {
        const ui::Action action =
            ui::actionAt(layout, uiState, displayedView, pressX, pressY);
        bool acted = true;
        switch (action) {
          case ui::Action::TabOverview: uiState.page = ui::Page::Overview; break;
          case ui::Action::TabMap: uiState.page = ui::Page::Map; break;
          case ui::Action::TabDevices: uiState.page = ui::Page::Devices; break;
          case ui::Action::TabLogs: uiState.page = ui::Page::Logs; break;
          case ui::Action::TabSettings: uiState.page = ui::Page::Settings; break;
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
          case ui::Action::GoodKarma: uiState.page = ui::Page::GoodKarma; break;
          case ui::Action::CollectionsEap: uiState.page = ui::Page::CollectionsEap; break;
          case ui::Action::KarmaPrevious:
            runtime.send(app::Command::KarmaPrevious);
            break;
          case ui::Action::KarmaNext: runtime.send(app::Command::KarmaNext); break;
          case ui::Action::KarmaAttack:
            runtime.send(app::Command::KarmaAttack);
            break;
          case ui::Action::KarmaFirst:
            runtime.send(app::Command::KarmaFirst);
            break;
          case ui::Action::KarmaSecond:
            runtime.send(app::Command::KarmaSecond);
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
          case ui::Action::Calibrate:
            if (!app::calibrate(display, touch))
              ESP_LOGW("FIG2", "touch calibration failed");
            break;
          case ui::Action::RestartPrompt: uiState.confirmRestart = true; break;
          case ui::Action::ConfirmRestart: esp_restart(); break;
          case ui::Action::CancelRestart: uiState.confirmRestart = false; break;
          case ui::Action::None: acted = false; break;
        }
        if (acted) {
          needsFullDraw = true;
          fullUntil = xTaskGetTickCount() + pdMS_TO_TICKS(350);
          lastDraw = 0;
        }
      }
      pressActive = false;
      dragging = false;
    }
    if (uiState.page != pageBeforeInput) {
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
    if (uiState.page == ui::Page::CollectionsEap) {
      CollectionsEap::loop();
      if (CollectionsEap::isExitRequested()) {
        CollectionsEap::cleanup();
        uiState.page = ui::Page::Overview;
        ui::clampScroll(layout, uiState, displayedView);
      }
      lastDraw = now;
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    if (lastDraw == 0 || now - lastDraw >= pdMS_TO_TICKS(1000) ||
        now < fullUntil) {
      const auto nextView = runtime.snapshot();
      ui::clampScroll(layout, uiState, nextView);
      const bool full =
          needsFullDraw || uiState.page != drawnPage || now < fullUntil;
      const auto drawError =
          ui::drawAppScreen(display, nextView, uiState, full);
      if (drawError != ESP_OK) {
        ESP_LOGE("FIG2", "screen draw failed: %s", esp_err_to_name(drawError));
        needsFullDraw = true;
      } else {
        drawnPage = uiState.page;
        displayedView = nextView;
        needsFullDraw = false;
        if (!loggedFirstDraw) {
          ESP_LOGI("FIG2", "main screen drawn");
          loggedFirstDraw = true;
        }
      }
      lastDraw = xTaskGetTickCount();
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
