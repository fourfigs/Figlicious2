#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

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
enum class Command : std::uint8_t { Wifi, Ble, Active, Previous, Next, Visibility, Export };
struct QueuedCommand {
  Command command{};
  core::MacAddress address{};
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
              wifi_(&wifiRadio_, nullptr, &log_, &alerts_, &clock_),
              ble_(&bleRadio_, nullptr, nullptr, &log_, &alerts_, &clock_),
              wardriver_(clock_, &log_, &alerts_),
              drone_(droneConfig(), &log_, &alerts_, &clock_) {
    nvs_handle_t nvs;
    if (nvs_open("figlicious", NVS_READONLY, &nvs) == ESP_OK) {
      std::uint8_t value;
      if (nvs_get_u8(nvs, "wifi", &value) == ESP_OK) view_.wifiEnabled = value;
      if (nvs_get_u8(nvs, "ble", &value) == ESP_OK) view_.bleEnabled = value;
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
  void send(Command value, core::MacAddress address = {}) {
    const QueuedCommand command{value, address};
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
      view_.rid = status.counters.drones;
      view_.drops = status.counters.dropped + wifiRadio_.drops() + bleRadio_.drops();
      view_.heap = esp_get_free_heap_size();
      view_.stack = uxTaskGetStackHighWaterMark(nullptr);
      const auto& records = wardriver_.wifiRecords();
      if (wifiOffset_ >= records.size()) wifiOffset_ = records.empty() ? 0 : (records.size() - 1) / 2 * 2;
      view_.wifiOffset = static_cast<unsigned>(wifiOffset_);
      view_.wifiRecords = static_cast<unsigned>(records.size());
      for (std::size_t i = 0; i < 2; ++i) {
        auto& item = view_.wifiItems[i];
        item = {};
        if (wifiOffset_ + i >= records.size()) continue;
        const auto& ap = records[wifiOffset_ + i].ap;
        std::snprintf(item.ssid, sizeof(item.ssid), "%.32s",
                      ap.ssid.empty() ? "<hidden>" : ap.ssid.c_str());
        for (char& ch : item.ssid)
          if (ch != '\0' && (static_cast<unsigned char>(ch) < 32 ||
                             static_cast<unsigned char>(ch) > 126)) ch = '?';
        std::snprintf(item.bssid, sizeof(item.bssid), "%s", ap.bssid.toString().c_str());
        item.hidden = std::find(hiddenWifi_.begin(), hiddenWifi_.end(), ap.bssid) != hiddenWifi_.end();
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
    if (cmd == Command::Previous || cmd == Command::Next) {
      if (cmd == Command::Previous && wifiOffset_ >= 2) wifiOffset_ -= 2;
      if (cmd == Command::Next && wifiOffset_ + 2 < wardriver_.wifiRecords().size())
        wifiOffset_ += 2;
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
      update();
      vTaskDelay(pdMS_TO_TICKS(100));
    }
  }
  QueueHandle_t queue_{};
  QueueHandle_t commands_{};
  SemaphoreHandle_t mutex_{};
  bool sdReady_{false};
  bool activeScan_{false};
  std::size_t wifiOffset_{0};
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
};

struct SavedCalibration {
  std::uint32_t magic{0x46494734};
  std::uint16_t minX{}, maxX{}, minY{}, maxY{};
  std::uint8_t invertX{}, invertY{};
};
bool loadCalibration(bsp::Touch& touch) {
  nvs_handle_t nvs;
  if (nvs_open("figlicious", NVS_READONLY, &nvs) != ESP_OK) return false;
  SavedCalibration saved;
  std::size_t size = sizeof(saved);
  const bool ok = nvs_get_blob(nvs, "touch", &saved, &size) == ESP_OK &&
                  size == sizeof(saved) && saved.magic == 0x46494734 &&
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
  if (touchReady && !app::loadCalibration(touch) && !app::calibrate(display, touch))
    ESP_LOGW("FIG2", "touch calibration failed");
  static app::Runtime runtime;
  if (!runtime.ready()) { ESP_LOGE("FIG2", "runtime allocation failed"); return; }
  runtime.setSd(sdReady);
  if (xTaskCreate(app::Runtime::entry, "fig_core", 12288, &runtime, 5, nullptr) != pdPASS) {
    ESP_LOGE("FIG2", "core task failed"); return;
  }
  ui::Page page = ui::Page::Home;
  ui::Page drawnPage = ui::Page::Home;
  bool wasPressed = false;
  bool loggedFirstDraw = false;
  bool needsFullDraw = true;
  ui::Snapshot displayedView{};
  TickType_t lastDraw = 0;
  for (;;) {
    const auto sample = touchReady ? touch.read() : bsp::Touch::Sample{};
    int x = 0, y = 0;
    if (sample.pressed && !wasPressed &&
        touch.mapToScreen(sample, display.width(), display.height(), &x, &y)) {
      switch (ui::actionAt(ui::ScreenLayout(display.width(), display.height()), page, x, y)) {
        case ui::Action::Home: page = ui::Page::Home; break;
        case ui::Action::Wifi: page = ui::Page::Wifi; break;
        case ui::Action::Ble: page = ui::Page::Ble; break;
        case ui::Action::Settings: page = ui::Page::Settings; break;
        case ui::Action::Tracker: page = ui::Page::Tracker; break;
        case ui::Action::GoodKarma: page = ui::Page::GoodKarma; break;
        case ui::Action::ToggleWifi: runtime.send(app::Command::Wifi); break;
        case ui::Action::ToggleBle: runtime.send(app::Command::Ble); break;
        case ui::Action::ToggleActive: runtime.send(app::Command::Active); break;
        case ui::Action::WifiPrevious: runtime.send(app::Command::Previous); break;
        case ui::Action::WifiNext: runtime.send(app::Command::Next); break;
        case ui::Action::WifiFirst:
        case ui::Action::WifiSecond: {
          const int index = y < ui::ScreenLayout(display.width(), display.height()).row(2, 4).y ? 0 : 1;
          const auto address = core::MacAddress::parse(displayedView.wifiItems[index].bssid);
          if (address) runtime.send(app::Command::Visibility, *address);
          break;
        }
        case ui::Action::Export: runtime.send(app::Command::Export); break;
        case ui::Action::Calibrate:
          if (!app::calibrate(display, touch))
            ESP_LOGW("FIG2", "touch calibration failed");
          needsFullDraw = true;
          break;
        case ui::Action::None: break;
      }
      lastDraw = 0;
    }
    wasPressed = sample.pressed;
    if (xTaskGetTickCount() - lastDraw >= pdMS_TO_TICKS(1000) || lastDraw == 0) {
      const auto nextView = runtime.snapshot();
      const auto drawError = ui::drawAppScreen(
          display, nextView, page, needsFullDraw || page != drawnPage);
      if (drawError != ESP_OK) {
        ESP_LOGE("FIG2", "screen draw failed: %s", esp_err_to_name(drawError));
        needsFullDraw = true;
      } else {
        drawnPage = page;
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
