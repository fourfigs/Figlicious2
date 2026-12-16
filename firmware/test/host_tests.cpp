// Host-side tests for the parts of the CYD BSP that do not touch hardware:
// board-profile validation, RGB565 byte order, touch calibration math, and the
// embedded font. Build and run with firmware/test/run_host_tests.sh.
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "board/board_profile.hpp"
#include "app/ble_fields.hpp"
#include "core/wifi/GoodKarma.h"
#include "bsp/color.hpp"
#include "bsp/display.hpp"
#include "bsp/touch_map.hpp"
#include "ui/app_screen.hpp"
#include "ui/font8x8.hpp"
#include "ui/font5x7.hpp"

namespace {

int failures = 0;

#define CHECK(condition)                                                   \
  do {                                                                     \
    if (!(condition)) {                                                    \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__,         \
                   #condition);                                            \
      ++failures;                                                          \
    }                                                                      \
  } while (false)

using figlicious::board::BoardVariant;
using figlicious::board::PanelController;
using figlicious::board::TouchController;

void testProfiles() {
  const auto& classic = figlicious::board::kEsp32_2432S028R;
  const auto& dualUsb = figlicious::board::kEsp32_2432S028DualUsb;
  const auto& capacitive = figlicious::board::kEsp32_2432S028C;

  CHECK(figlicious::board::validateBoard(classic) == nullptr);
  CHECK(figlicious::board::validateBoard(dualUsb) == nullptr);
  CHECK(figlicious::board::validateBoard(capacitive) == nullptr);

  CHECK(classic.display.controller == PanelController::Ili9341);
  CHECK(!classic.display.invertColors);
  CHECK(classic.display.backlight == 21);
  CHECK(classic.touch.controller == TouchController::Xpt2046);

  CHECK(dualUsb.display.controller == PanelController::St7789);
  CHECK(dualUsb.display.invertColors);
  CHECK(dualUsb.display.backlight == 21);
  CHECK(dualUsb.touch.controller == TouchController::Xpt2046);
  CHECK(std::strcmp(figlicious::board::panelName(dualUsb.display.controller),
                    "ST7789") == 0);
  CHECK(std::strcmp(figlicious::board::touchName(dualUsb.touch.controller),
                    "XPT2046") == 0);

  CHECK(capacitive.display.controller == PanelController::St7789);
  CHECK(capacitive.display.backlight == 27);
  CHECK(capacitive.touch.controller == TouchController::Cst820);

  // Default build selection (FIGLICIOUS_CYD_VARIANT defaults to the dual-USB
  // revision).
  const auto& active = figlicious::board::activeBoard();
  CHECK(active.variant == BoardVariant::Esp32_2432S028DualUsb);
  CHECK(std::strcmp(active.id, "esp32-2432s028-dualusb") == 0);

  // Duplicate GPIO detection.
  auto duplicate = classic;
  duplicate.display.backlight = duplicate.display.cs;
  CHECK(figlicious::board::validateBoard(duplicate) != nullptr);

  // Input-only pin used as an output.
  auto inputOnly = classic;
  inputOnly.display.dc = 36;
  CHECK(figlicious::board::validateBoard(inputOnly) != nullptr);

  // Input-only pins are legal for MISO/IRQ/LDR.
  CHECK(classic.display.spi.miso == 12);
  CHECK(classic.touch.irq == 36);
  CHECK(classic.ldrAdcGpio == 34);
}

void testColorSwap() {
  using figlicious::bsp::swap565;
  CHECK(swap565(0x1234) == 0x3412);
  CHECK(swap565(0xF800) == 0x00F8);
  CHECK(swap565(swap565(0xABCD)) == 0xABCD);
  CHECK(swap565(figlicious::bsp::kBlack) == 0x0000);
  CHECK(swap565(figlicious::bsp::kWhite) == 0xFFFF);
}

void testTouchMapping() {
  using figlicious::bsp::mapTouch;
  using figlicious::bsp::TouchCalibration;

  constexpr int kWidth = 320;
  constexpr int kHeight = 240;

  TouchCalibration identity{200, 3900, false, false, false};
  int x = -1;
  int y = -1;
  CHECK(mapTouch(identity, 2050, 2050, kWidth, kHeight, &x, &y));
  CHECK(x == 159);
  CHECK(y == 119);

  TouchCalibration swapped{200, 3900, true, false, false};
  x = -1;
  y = -1;
  CHECK(mapTouch(swapped, 1200, 2800, kWidth, kHeight, &x, &y));
  CHECK(x == 224);
  CHECK(y == 64);

  TouchCalibration inverted{200, 3900, false, true, true};
  x = -1;
  y = -1;
  CHECK(mapTouch(inverted, 2050, 2050, kWidth, kHeight, &x, &y));
  CHECK(x == 160);
  CHECK(y == 120);

  TouchCalibration persisted{200, 3900, false, false, false, 400, 3600};
  CHECK(mapTouch(persisted, 2050, 2000, kWidth, kHeight, &x, &y));
  CHECK(x == 159);
  CHECK(y == 119);
  persisted.rawMaxY = persisted.rawMinY;
  CHECK(!mapTouch(persisted, 2050, 2000, kWidth, kHeight, &x, &y));

  x = -1;
  y = -1;
  CHECK(mapTouch(identity, 0, 0, kWidth, kHeight, &x, &y));
  CHECK(x == 0);
  CHECK(y == 0);

  x = -1;
  y = -1;
  CHECK(mapTouch(identity, 4095, 4095, kWidth, kHeight, &x, &y));
  CHECK(x == kWidth - 1);
  CHECK(y == kHeight - 1);

  // Degenerate calibration and empty screen are rejected.
  TouchCalibration degenerate{1000, 1000, false, false, false};
  CHECK(!mapTouch(degenerate, 1000, 1000, kWidth, kHeight, &x, &y));
  CHECK(!mapTouch(identity, 2050, 2050, 0, kHeight, &x, &y));
  CHECK(!mapTouch(identity, 2050, 2050, kWidth, kHeight, nullptr, &y));

  figlicious::bsp::TouchCalibration calibrated{200, 3900, true, false, false};
  CHECK(figlicious::bsp::calibrateTouch(&calibrated, 1200, 3600, 3200, 500,
                                        20, 60, 300, 220, 320, 240));
  CHECK(calibrated.invertX);
  CHECK(!calibrated.invertY);
  CHECK(mapTouch(calibrated, 1200, 3600, 320, 240, &x, &y));
  CHECK(x >= 19 && x <= 21 && y >= 59 && y <= 61);
  CHECK(mapTouch(calibrated, 3200, 500, 320, 240, &x, &y));
  CHECK(x >= 299 && x <= 301 && y >= 219 && y <= 221);
  CHECK(!figlicious::bsp::calibrateTouch(&calibrated, 1200, 3600, 1250, 500,
                                         20, 60, 300, 220, 320, 240));
}

void testFont() {
  constexpr std::size_t kGlyphs =
      sizeof(figlicious::ui::kFont8x8Basic) /
      sizeof(figlicious::ui::kFont8x8Basic[0]);
  CHECK(kGlyphs == 128);

  int printableRows = 0;
  for (int row = 0; row < 8; ++row) {
    if (figlicious::ui::kFont8x8Basic[static_cast<int>('A')][row] != 0) {
      ++printableRows;
    }
  }
  CHECK(printableRows > 0);

  for (int row = 0; row < 8; ++row) {
    CHECK(figlicious::ui::kFont8x8Basic[static_cast<int>(' ')][row] == 0);
  }

  // Compact 5x7 font used for dense embedded labels.
  CHECK(sizeof(figlicious::ui::kFont5x7Ascii) /
            sizeof(figlicious::ui::kFont5x7Ascii[0]) == 95);
  bool tinyA = false;
  for (int col = 0; col < 5; ++col) {
    if (figlicious::ui::kFont5x7Ascii[static_cast<int>('A') - 32][col] != 0)
      tinyA = true;
    CHECK(figlicious::ui::kFont5x7Ascii[0][col] == 0);
  }
  CHECK(tinyA);
}

void testBleFields() {
  const std::uint8_t advertisement[] = {
      4, 0x09, 'D', 'E', 'V', 4, 0x16, 0xfa, 0xff, 0x01};
  const auto decoded = figlicious::app::decodeBleFields(
      advertisement, sizeof(advertisement));
  CHECK(!decoded.malformed);
  CHECK(decoded.name == "DEV");
  CHECK(decoded.remoteIdServiceData);

  const std::uint8_t malformed[] = {5, 0x16, 0xfa, 0xff};
  const auto invalid = figlicious::app::decodeBleFields(malformed, sizeof(malformed));
  CHECK(invalid.malformed);
  CHECK(!invalid.remoteIdServiceData);
  const auto absent = figlicious::app::decodeBleFields(nullptr, 2);
  CHECK(absent.malformed);
}

void testGoodKarmaEngine() {
  using namespace figlicious::core;

  GoodKarmaEngine engine;
  WifiProbeObservation probe;
  probe.transmitter = *MacAddress::parse("02:00:00:00:00:01");
  probe.ssid = "HomeNet";
  probe.channel = 6;
  probe.rssiDbm = -40;
  probe.at = SystemTime{};
  CHECK(engine.observeProbe(probe).isOk());
  CHECK(engine.ssidCount() == 1);
  CHECK(engine.probes() == 1);
  CHECK(engine.clients() == 1);
  CHECK(engine.entries()[0].ssid == "HomeNet");

  // Case-insensitive SSID matching updates the existing pool entry.
  probe.ssid = "hOMEnet";
  CHECK(engine.observeProbe(probe).isOk());
  CHECK(engine.ssidCount() == 1);
  CHECK(engine.probes() == 2);
  CHECK(engine.clients() == 1);

  probe.transmitter = *MacAddress::parse("02:00:00:00:00:02");
  probe.ssid = "Cafe";
  probe.channel = 11;
  CHECK(engine.observeProbe(probe).isOk());
  CHECK(engine.ssidCount() == 2);
  CHECK(engine.clients() == 2);

  // Broadcast and control-character SSIDs are ignored.
  probe.ssid.clear();
  CHECK(!engine.observeProbe(probe).isOk());
  probe.ssid = "bad\nssid";
  CHECK(!engine.observeProbe(probe).isOk());
  CHECK(engine.ssidCount() == 2);

  CHECK(!engine.startAttack().isOk());
  CHECK(engine.select(0).isOk());
  CHECK(engine.status().selectedSsid == "HomeNet");
  CHECK(engine.startAttack().isOk());
  CHECK(engine.status().apActive);
  engine.stopAttack();
  CHECK(!engine.status().apActive);
  CHECK(engine.phase() == GoodKarmaPhase::Collecting);

  // The pool is bounded and reports a full-pool drop instead of overflowing.
  probe.transmitter = *MacAddress::parse("02:00:00:00:00:03");
  for (std::size_t i = engine.ssidCount(); i < kGoodKarmaMaxSsids; ++i) {
    probe.ssid = "net" + std::to_string(i);
    CHECK(engine.observeProbe(probe).isOk());
  }
  CHECK(engine.ssidCount() == kGoodKarmaMaxSsids);
  probe.ssid = "overflow";
  CHECK(!engine.observeProbe(probe).isOk());
  CHECK(engine.ssidCount() == kGoodKarmaMaxSsids);
  CHECK(engine.dropped() > 0);

  engine.reset();
  CHECK(engine.ssidCount() == 0);
  CHECK(engine.clients() == 0);
  CHECK(engine.probes() == 0);
  CHECK(engine.phase() == GoodKarmaPhase::Idle);
}

void testResponsiveScreen() {
  using namespace figlicious::ui;
  constexpr int sizes[][2] = {{320, 240}, {240, 320}, {240, 240}, {640, 480}};
  constexpr Page pages[] = {Page::Overview, Page::Map, Page::Devices,
                            Page::Logs, Page::Settings, Page::GoodKarma};
  constexpr Action tabs[] = {Action::TabOverview, Action::TabMap,
                             Action::TabDevices, Action::TabLogs,
                             Action::TabSettings};
  Snapshot snapshot;
  snapshot.wifiEnabled = true;
  snapshot.bleEnabled = true;
  snapshot.wifiUp = true;
  snapshot.bleUp = true;
  snapshot.sdUp = true;
  snapshot.wifi = 12;
  snapshot.ble = 3;
  snapshot.wifiRecords = 12;
  snapshot.bleRecords = 3;
  snapshot.wifiOpenRecords = 4;
  snapshot.deviceRecords = 15;
  snapshot.uptimeSeconds = 3725;
  snapshot.heap = 180000;
  snapshot.stack = 4096;
  snapshot.historyCount = 3;
  snapshot.historyWifi[0] = 2;
  snapshot.historyWifi[1] = 7;
  snapshot.historyWifi[2] = 12;
  snapshot.historyBle[0] = 0;
  snapshot.historyBle[1] = 1;
  snapshot.historyBle[2] = 3;
  std::strcpy(snapshot.latestWifi, "Test AP");
  std::strcpy(snapshot.latestBle, "BLE Sensor");
  snapshot.hasWifiSignal = true;
  snapshot.hasBleSignal = true;
  snapshot.wifiRssi = -42;
  snapshot.bleRssi = -83;
  snapshot.deviceItems[0].rssi = -55;
  snapshot.deviceItems[0].channel = 6;
  snapshot.deviceItems[0].hidden = true;
  snapshot.deviceItems[0].open = false;
  snapshot.deviceItems[0].ble = false;
  std::strcpy(snapshot.deviceItems[0].name, "TEST NETWORK");
  std::strcpy(snapshot.deviceItems[0].address, "01:02:03:04:05:06");
  std::strcpy(snapshot.deviceItems[1].name, "BLE Sensor");
  std::strcpy(snapshot.deviceItems[1].address, "02:00:00:00:00:01");
  snapshot.deviceItems[1].ble = true;
  snapshot.deviceItems[1].rssi = -62;
  snapshot.deviceItems[2].rssi = -71;
  snapshot.deviceItems[2].channel = 11;
  snapshot.deviceItems[2].open = true;
  snapshot.deviceItems[2].ble = false;
  std::strcpy(snapshot.deviceItems[2].name, "Cafe Guest");
  snapshot.deviceItems[3].rssi = -58;
  snapshot.deviceItems[3].ble = true;
  std::strcpy(snapshot.deviceItems[3].name, "Beacon");

  constexpr const char* kTitles[kSettingsCategoryCount] = {
      "Survey & scanning",
      "GNSS & location",
      "Storage & logging",
      "API integrations",
      "Network & connectivity",
      "Display & appearance",
      "Map & visualization",
      "Sounds & notifications",
      "Power management",
      "Hardware & peripherals",
      "Privacy & security",
      "System & maintenance",
      "About Figlicious"};
  constexpr const char* kSummaries[kSettingsCategoryCount] = {
      "Passive / Wi-Fi + BLE",
      "Not detected / GPS disabled",
      "MicroSD / WiGLE CSV",
      "WiGLE / WDGWars / Wardrift",
      "Local only / not configured",
      "Fig & Cream / Light",
      "Demo map / no GNSS",
      "Unavailable / no buzzer",
      "Performance mode",
      "ESP32 CYD / Hardware profile",
      "Local-first configuration",
      "Firmware / Backup / Diagnostics",
      "Firmware and project information"};
  constexpr const char* kFields[] = {
      "Survey mode", "2.4 GHz Wi-Fi", "5 GHz Wi-Fi", "Bluetooth LE",
      "Scan interval", "Channel dwell (ms)", "Minimum RSSI (dBm)",
      "Include hidden SSIDs", "Filter duplicates", "Channel utilization",
      "Enable GNSS", "Receiver", "UART baud rate", "Position update rate",
      "Maximum HDOP", "Require fix for logging", "Record altitude",
      "Record speed and heading", "Distance units",
      "Enable SD logging", "Log format", "Log Wi-Fi", "Log Bluetooth",
      "Record survey route", "Automatic session rotation", "Session prefix",
      "Write interval", "Low storage warning (%)",
      "Synchronization interval", "Retry failed uploads",
      "Retain local SD copies", "Upload Wi-Fi discoveries",
      "Upload BLE discoveries",
      "Network mode", "Hotspot SSID", "Hotspot password", "Hotspot channel",
      "Station SSID", "Station password", "Device hostname", "Enable mDNS",
      "Theme", "Screen brightness", "Display timeout", "OLED display",
      "Display orientation", "Compact dashboard", "Reduced motion", "Text size",
      "Map style", "Show Wi-Fi markers", "Show BLE markers",
      "Show survey route", "Cluster markers", "Follow current location",
      "Color markers by", "Offline map caching",
      "Audible alerts", "Discovery sound", "New network alert", "GPS fix alert",
      "Storage warning", "Battery warning", "Upload notification",
      "Alert frequency",
      "Power profile", "Automatic display sleep", "Low battery threshold (%)",
      "Reduce scanning when idle",
      "Device profile", "GPS receiver enabled", "MicroSD enabled",
      "Buzzer enabled", "Multifunction button", "Serial diagnostics",
      "Touch calibration",
      "Require dashboard authentication", "Mask identifiers on screen",
      "Exclude private networks from exports", "Allow external data uploads",
      "Automatically lock dashboard",
      "Device name", "Time zone", "Time synchronization",
      "Diagnostic log level", "Check firmware updates",
      "Export / import configuration", "View diagnostic logs", "Restart device",
      "Factory reset",
      "Firmware", "Hardware", "Project repository", "Credits & licenses",
      "Good Karma"};

  auto hasText = [](const figlicious::bsp::Display& display, const char* text) {
    return std::find(display.texts.begin(), display.texts.end(), text) !=
           display.texts.end();
  };

  for (const auto& size : sizes) {
    const ScreenLayout layout(size[0], size[1]);
    const int u = layout.unit;
    CHECK(layout.tab(0).y == layout.footer.y);
    CHECK(layout.tab(4).x + layout.tab(4).w == layout.width);
    CHECK(layout.content.x >= 0 && layout.content.x + layout.content.w <= size[0]);
    CHECK(layout.status.y >= 0 && layout.status.y + layout.status.h <= layout.header.y + layout.header.h);
    for (int i = 0; i < 5; ++i) {
      const Rect tab = layout.tab(i);
      CHECK(tab.x >= 0 && tab.x + tab.w <= size[0]);
    }

    // Persistent five-tab footer works on every page, including GoodKarma.
    // Good Karma is a subpage of Settings, so the Settings tab stays active.
    for (const auto page : pages) {
      UiState ui;
      ui.page = page;
      for (int i = 0; i < 5; ++i) {
        const auto tab = layout.tab(i);
        CHECK(actionAt(layout, ui, snapshot, tab.x + tab.w / 2,
                       tab.y + tab.h / 2) == tabs[i]);
      }
      CHECK(actionAt(layout, ui, snapshot, 0, size[1] - 1) ==
            (layout.tab(0).contains(0, size[1] - 1) ? Action::TabOverview
                                                    : Action::None));
    }

    // Scan helper: walks scroll positions and rows to find a hit target.
    auto scanAction = [&](UiState base, int xOffsetUnits, Action want,
                          int* outScroll, int* outY) -> bool {
      const int pageIdx = static_cast<int>(base.page);
      const int maxS = maxScroll(layout, base, snapshot);
      for (int s = 0; s <= maxS; s += 2 * u) {
        UiState st = base;
        st.scroll[pageIdx] = static_cast<std::int16_t>(s);
        const Rect sa = layout.settingsScrollArea();
        const int xx = layout.content.x + xOffsetUnits * u;
        for (int yy = sa.y; yy < sa.y + sa.h; yy += u) {
          if (actionAt(layout, st, snapshot, xx, yy) == want) {
            if (outScroll) *outScroll = s;
            if (outY) *outY = yy;
            return true;
          }
        }
      }
      return false;
    };

    // Collect all text drawn across the scroll range of a page.
    auto collectTexts = [&](const UiState& base, const Snapshot& snap,
                            int stepUnits) -> std::set<std::string> {
      std::set<std::string> out;
      const int pageIdx = static_cast<int>(base.page);
      const int maxS = maxScroll(layout, base, snap);
      const int step = std::max(1, stepUnits) * u;
      for (int s = 0;; s += step) {
        UiState st = base;
        const int clamped = std::min(s, maxS);
        st.scroll[pageIdx] = static_cast<std::int16_t>(clamped);
        figlicious::bsp::Display display(size[0], size[1]);
        CHECK(drawAppScreen(display, snap, st) == ESP_OK);
        CHECK(!display.invalid);
        out.insert(display.texts.begin(), display.texts.end());
        if (clamped >= maxS) break;
      }
      return out;
    };

    // Map: fixed heading/chips, zoom controls, scroll clamp, DEMO labelling.
    {
      UiState ui;
      ui.page = Page::Map;
      constexpr Action filters[] = {Action::MapFilterAll, Action::MapFilterWifi,
                                    Action::MapFilterBle, Action::MapFilterOpen};
      for (int i = 0; i < 4; ++i) {
        const auto chip = layout.mapFilterChip(i);
        CHECK(chip.x >= layout.content.x &&
              chip.x + chip.w <= layout.content.x + layout.content.w);
        CHECK(actionAt(layout, ui, snapshot, chip.x + chip.w / 2,
                       chip.y + chip.h / 2) == filters[i]);
      }
      const auto zoomIn = layout.mapZoomButton(ui, true);
      const auto zoomOut = layout.mapZoomButton(ui, false);
      CHECK(actionAt(layout, ui, snapshot, zoomIn.x + zoomIn.w / 2,
                     zoomIn.y + zoomIn.h / 2) == Action::MapZoomIn);
      CHECK(actionAt(layout, ui, snapshot, zoomOut.x + zoomOut.w / 2,
                     zoomOut.y + zoomOut.h / 2) == Action::None);
      ui.mapZoom = 2;
      CHECK(actionAt(layout, ui, snapshot, zoomOut.x + zoomOut.w / 2,
                     zoomOut.y + zoomOut.h / 2) == Action::MapZoomOut);
      CHECK(maxScroll(layout, ui, snapshot) > 0);
      ui.scroll[static_cast<int>(Page::Map)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Map)] == maxScroll(layout, ui, snapshot));
      ui.scroll[static_cast<int>(Page::Map)] = -50;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Map)] == 0);

      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Live survey map"));
      CHECK(hasText(top, "All"));
      CHECK(hasText(top, "Wi-Fi"));
      CHECK(hasText(top, "BLE"));
      CHECK(hasText(top, "Open"));
      CHECK(hasText(top, "DEMO"));

      ui.scroll[static_cast<int>(Page::Map)] = 0;
      const auto mapTexts = collectTexts(ui, snapshot, 20);
      CHECK(mapTexts.count("DEMO / NO GNSS") == 1);
      CHECK(mapTexts.count("Satellites") == 1);
      CHECK(mapTexts.count("HDOP") == 1);
      CHECK(mapTexts.count("Speed") == 1);
      CHECK(mapTexts.count("N/A") == 1);
      CHECK(mapTexts.count("GNSS receiver   Not detected") == 1);
      CHECK(mapTexts.count("Offline cache   Not implemented") == 1);
    }

    // Devices: fixed heading/search/chips, paged two-line rows, honest meta.
    {
      UiState ui;
      ui.page = Page::Devices;
      constexpr Action filters[] = {Action::DeviceFilterAll,
                                    Action::DeviceFilterWifi,
                                    Action::DeviceFilterBle};
      for (int i = 0; i < 3; ++i) {
        const auto chip = layout.deviceFilterChip(i);
        CHECK(chip.x >= layout.content.x &&
              chip.x + chip.w <= layout.content.x + layout.content.w);
        CHECK(actionAt(layout, ui, snapshot, chip.x + chip.w / 2,
                       chip.y + chip.h / 2) == filters[i]);
      }
      const auto row = layout.deviceListRow(0);
      CHECK(actionAt(layout, ui, snapshot, row.x + 20, row.y + row.h / 2) ==
            Action::DeviceRow);
      const auto next = layout.deviceNextButton();
      CHECK(actionAt(layout, ui, snapshot, next.x + 5, next.y + next.h / 2) ==
            Action::DeviceNext);
      const auto prev = layout.devicePrevButton();
      CHECK(actionAt(layout, ui, snapshot, prev.x + 5, prev.y + prev.h / 2) ==
            Action::None);
      snapshot.deviceOffset = 9;
      CHECK(actionAt(layout, ui, snapshot, prev.x + 5, prev.y + prev.h / 2) ==
            Action::DevicePrevious);
      snapshot.deviceOffset = 0;
      CHECK(maxScroll(layout, ui, snapshot) == 0);

      figlicious::bsp::Display display(size[0], size[1]);
      CHECK(drawAppScreen(display, snapshot, ui) == ESP_OK);
      CHECK(!display.invalid);
      CHECK(hasText(display, "Devices"));
      CHECK(hasText(display, "Search devices..."));
      CHECK(hasText(display, "All 15"));
      CHECK(hasText(display, "Wi-Fi 12"));
      CHECK(hasText(display, "BLE 3"));
      CHECK(hasText(display, "TEST NETWORK"));
      CHECK(hasText(display, "-55 dBm"));
      CHECK(hasText(display, "2.4 GHz / CH 6 / Secured"));
      CHECK(hasText(display, "< Prev"));
      CHECK(hasText(display, "Next >"));
      CHECK(layout.deviceVisibleRows() >= 1);
      if (layout.deviceVisibleRows() >= 2) {
        CHECK(hasText(display, "BLE Sensor"));
        CHECK(hasText(display, "BLE / advertising"));
      }
    }

    // Logs: purple storage card, honest session cards, formats and queue.
    {
      UiState ui;
      ui.page = Page::Logs;
      const int maxS = maxScroll(layout, ui, snapshot);
      CHECK(maxS > 0);
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Logs"));
      CHECK(hasText(top, "MicroSD storage"));
      CHECK(hasText(top, "SD mounted / capacity N/A"));
      CHECK(hasText(top, "Current session"));
      CHECK(hasText(top, "boot-session"));
      CHECK(hasText(top, "Writing / 15 devices"));

      ui.scroll[static_cast<int>(Page::Logs)] =
          static_cast<std::int16_t>(maxS);
      const Rect exportRect = logsExportButton(layout, ui);
      CHECK(layout.content.contains(exportRect.x + exportRect.w / 2,
                                    exportRect.y + exportRect.h / 2));
      CHECK(actionAt(layout, ui, snapshot, exportRect.x + 10,
                     exportRect.y + exportRect.h / 2) == Action::Export);
      Snapshot noSd = snapshot;
      noSd.sdUp = false;
      CHECK(actionAt(layout, ui, noSd, exportRect.x + 10,
                     exportRect.y + exportRect.h / 2) == Action::None);
      ui.scroll[static_cast<int>(Page::Logs)] = 0;
      const auto logsTexts = collectTexts(ui, snapshot, 16);
      CHECK(logsTexts.count("Previous sessions") == 1);
      CHECK(logsTexts.count("No session history") == 1);
      CHECK(logsTexts.count("Single active session only") == 1);
      CHECK(logsTexts.count("Export formats") == 1);
      CHECK(logsTexts.count("WiGLE CSV") == 1);
      CHECK(logsTexts.count("GeoJSON") == 1);
      CHECK(logsTexts.count("GPX / KML") == 1);
      CHECK(logsTexts.count("Upload queue: 0 pending / 0 failed") == 1);
      CHECK(logsTexts.count("External uploads disabled") == 1);
      CHECK(logsTexts.count("Wi-Fi 12  BLE 3  Open 4") == 1);
    }

    // Settings: all 13 categories collapsed by default, reachable via scroll.
    {
      UiState ui;
      ui.page = Page::Settings;
      const Rect scrollArea = layout.settingsScrollArea();
      CHECK(scrollArea.y == layout.content.y);
      const int maxS = maxScroll(layout, ui, snapshot);
      CHECK(maxS > 0);
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 10,
                     scrollArea.y + 2 * u) == Action::None);
      CHECK(settingsCategoryAt(layout, ui, snapshot, layout.content.y) == -1);
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 20 * u,
                     scrollArea.y + 79 * u) == Action::SettingsCategory);
      CHECK(settingsCategoryAt(layout, ui, snapshot,
                               scrollArea.y + 79 * u) == 0);

      std::vector<bool> seen(kSettingsCategoryCount, false);
      std::vector<int> order;
      for (int s = 0; s <= maxS; s += 8 * u) {
        UiState st = ui;
        st.scroll[static_cast<int>(Page::Settings)] =
            static_cast<std::int16_t>(s);
        for (int yy = scrollArea.y; yy < scrollArea.y + scrollArea.h;
             yy += 4 * u) {
          if (actionAt(layout, st, snapshot, layout.content.x + 20 * u, yy) ==
              Action::SettingsCategory) {
            const int c = settingsCategoryAt(layout, st, snapshot, yy);
            if (c >= 0 && c < kSettingsCategoryCount && !seen[c]) {
              seen[c] = true;
              order.push_back(c);
            }
          }
        }
      }
      CHECK(order.size() == kSettingsCategoryCount);
      for (std::size_t i = 0; i < order.size(); ++i)
        CHECK(order[i] == static_cast<int>(i));

      ui.scroll[static_cast<int>(Page::Settings)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Settings)] ==
            maxScroll(layout, ui, snapshot));
      ui.scroll[static_cast<int>(Page::Settings)] = -10;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Settings)] == 0);

      // Default view: collapsed summaries and the expand-all control.
      const Rect expandButton = settingsExpandAllButton(layout, ui, snapshot);
      CHECK(actionAt(layout, ui, snapshot, expandButton.x + expandButton.w / 2,
                     expandButton.y + expandButton.h / 2) ==
            Action::SettingsExpandAll);
      figlicious::bsp::Display display(size[0], size[1]);
      CHECK(drawAppScreen(display, snapshot, ui) == ESP_OK);
      CHECK(!display.invalid);
      CHECK(hasText(display, "Settings"));
      CHECK(hasText(display, "Search settings..."));
      CHECK(hasText(display, "CONFIGURATION"));
      CHECK(hasText(display, "Expand all"));
      CHECK(hasText(display, "Survey & scanning"));
      CHECK(hasText(display, "Passive / Wi-Fi + BLE"));
      CHECK(hasText(display, "GNSS & location"));
      CHECK(hasText(display, "Not detected / GPS disabled"));
    }

    // Expanded category rows: switches, options, theme, actions.
    {
      UiState ui;
      ui.page = Page::Settings;
      ui.settingsOpen[0] = true;
      const Rect scrollArea = layout.settingsScrollArea();
      const int scrollPx = 70 * u;
      ui.scroll[static_cast<int>(Page::Settings)] =
          static_cast<std::int16_t>(scrollPx);
      const int headerTop = scrollArea.y - scrollPx + 62 * u;
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 20,
                     headerTop + 17 * u) == Action::SettingsCategory);
      CHECK(settingsCategoryAt(layout, ui, snapshot, headerTop + 17 * u) == 0);
      const int fieldsTop = headerTop + 34 * u;
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 30,
                     fieldsTop + 8 * u) == Action::SettingsActive);
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 30,
                     fieldsTop + 17 * u + 8 * u) == Action::SettingsWifi);
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 30,
                     fieldsTop + 3 * 17 * u + 8 * u) == Action::SettingsBle);

      // Pending changes enable Apply/Discard at the bottom of the scroll.
      ui.wifiDraft = 0;
      CHECK(settingsPendingChanges(snapshot, ui) == 1);
      ui.scroll[static_cast<int>(Page::Settings)] =
          static_cast<std::int16_t>(maxScroll(layout, ui, snapshot));
      const Rect apply = settingsApplyButton(layout, ui, snapshot);
      const Rect discard = settingsDiscardButton(layout, ui, snapshot);
      CHECK(apply.h > 0 && discard.h > 0);
      CHECK(actionAt(layout, ui, snapshot, apply.x + apply.w / 2,
                     apply.y + apply.h / 2) == Action::SettingsApply);
      CHECK(actionAt(layout, ui, snapshot, discard.x + discard.w / 2,
                     discard.y + discard.h / 2) == Action::SettingsDiscard);
      UiState noPending = ui;
      noPending.wifiDraft = -1;
      CHECK(settingsPendingChanges(snapshot, noPending) == 0);
      CHECK(actionAt(layout, noPending, snapshot, apply.x + apply.w / 2,
                     apply.y + apply.h / 2) == Action::None);
      CHECK(actionAt(layout, noPending, snapshot, discard.x + discard.w / 2,
                     discard.y + discard.h / 2) == Action::None);
      figlicious::bsp::Display pendingDisplay(size[0], size[1]);
      CHECK(drawAppScreen(pendingDisplay, snapshot, ui) == ESP_OK);
      CHECK(!pendingDisplay.invalid);
      CHECK(hasText(pendingDisplay, "1 pending change"));
      CHECK(hasText(pendingDisplay, "Apply changes"));
      CHECK(hasText(pendingDisplay, "Discard pending"));

      // Drafted values drive summaries without touching runtime state.
      ui.scroll[static_cast<int>(Page::Settings)] = 0;
      figlicious::bsp::Display draftDisplay(size[0], size[1]);
      CHECK(drawAppScreen(draftDisplay, snapshot, ui) == ESP_OK);
      CHECK(hasText(draftDisplay, "Passive / BLE only"));
    }

    // Theme selector and per-field actions.
    {
      UiState displayUi;
      displayUi.page = Page::Settings;
      displayUi.settingsOpen[5] = true;
      int scroll = 0;
      CHECK(scanAction(displayUi, 20, Action::ThemeLight, &scroll, nullptr));
      CHECK(scanAction(displayUi, 70, Action::ThemeDark, &scroll, nullptr));
      // Dark summary follows the persisted theme.
      Snapshot dark = snapshot;
      dark.darkTheme = true;
      UiState collapsed;
      collapsed.page = Page::Settings;
      const auto darkTexts = collectTexts(collapsed, dark, 30);
      CHECK(darkTexts.count("Dark Fig / Dark") == 1);

      UiState hardwareUi;
      hardwareUi.page = Page::Settings;
      hardwareUi.settingsOpen[9] = true;
      CHECK(scanAction(hardwareUi, 20, Action::Calibrate, &scroll, nullptr));

      UiState systemUi;
      systemUi.page = Page::Settings;
      systemUi.settingsOpen[11] = true;
      CHECK(scanAction(systemUi, 20, Action::RestartPrompt, &scroll, nullptr));

      UiState aboutUi;
      aboutUi.page = Page::Settings;
      aboutUi.settingsOpen[12] = true;
      CHECK(scanAction(aboutUi, 20, Action::GoodKarma, &scroll, nullptr));
    }

    // Nested WiGLE / WDGWars / Wardrift accordions with masked credentials.
    {
      UiState apiUi;
      apiUi.page = Page::Settings;
      apiUi.settingsOpen[3] = true;
      std::set<int> apis;
      const int maxS = maxScroll(layout, apiUi, snapshot);
      for (int s = 0; s <= maxS; s += 2 * u) {
        const auto stateCopy = apiUi;
        auto st = stateCopy;
        st.scroll[static_cast<int>(Page::Settings)] =
            static_cast<std::int16_t>(s);
        for (int yy = layout.content.y; yy < layout.content.y + layout.content.h;
             yy += u) {
          if (actionAt(layout, st, snapshot, layout.content.x + 20 * u, yy) ==
              Action::SettingsApiToggle) {
            const int api = settingsApiAt(layout, st, snapshot, yy);
            if (api >= 0) apis.insert(api);
          }
        }
      }
      CHECK(apis.size() == static_cast<std::size_t>(kSettingsApiCount));
      CHECK(apis.count(0) == 1 && apis.count(1) == 1 && apis.count(2) == 1);

      UiState openUi = apiUi;
      openUi.apiOpen[0] = true;
      int revealScroll = -1;
      int revealY = -1;
      const int revealOffset = layout.content.w / u - 24;
      CHECK(scanAction(openUi, revealOffset, Action::SettingsApiReveal,
                       &revealScroll, &revealY));
      if (revealScroll >= 0) {
        openUi.scroll[static_cast<int>(Page::Settings)] =
            static_cast<std::int16_t>(revealScroll);
        CHECK(settingsApiRevealAt(layout, openUi, snapshot, revealY) == 0);
      }

      UiState allApi = apiUi;
      for (int i = 0; i < kSettingsApiCount; ++i) allApi.apiOpen[i] = true;
      allApi.apiReveal[0] = true;
      const auto apiTexts = collectTexts(allApi, snapshot, 12);
      CHECK(apiTexts.count("WiGLE") >= 1);
      CHECK(apiTexts.count("WDGWars") >= 1);
      CHECK(apiTexts.count("Wardrift") >= 1);
      CHECK(apiTexts.count("Enabled") == 0);
      CHECK(apiTexts.count("Disabled / not connected") >= 1);
      CHECK(apiTexts.count("Enable integration") >= 1);
      CHECK(apiTexts.count("API name") >= 1);
      CHECK(apiTexts.count("API token") >= 1);
      CHECK(apiTexts.count("API key") >= 1);
      CHECK(apiTexts.count("Automatic uploads") >= 1);
      CHECK(apiTexts.count("Test connection") >= 1);
      CHECK(apiTexts.count("Unavailable") >= 1);
      CHECK(apiTexts.count("********") >= 1);
      CHECK(apiTexts.count("Show") >= 1);
      CHECK(apiTexts.count("Hide") >= 1);
    }

    // All 13 categories, summaries, field labels and nested API fields are
    // reachable when every accordion is expanded.
    {
      UiState ui;
      ui.page = Page::Settings;
      for (int i = 0; i < kSettingsCategoryCount; ++i) ui.settingsOpen[i] = true;
      for (int i = 0; i < kSettingsApiCount; ++i) ui.apiOpen[i] = true;
      const auto texts = collectTexts(ui, snapshot, 12);
      for (const char* title : kTitles) CHECK(texts.count(title) == 1);
      for (const char* summary : kSummaries) CHECK(texts.count(summary) == 1);
      for (const char* field : kFields) CHECK(texts.count(field) == 1);
      CHECK(texts.count("Collapse all") == 1);
      CHECK(texts.count("Light") == 1);
      CHECK(texts.count("Dark") == 1);
      CHECK(texts.count("Calibrate") == 1);
      CHECK(texts.count("Restart") == 1);
      CHECK(texts.count("Open") == 1);
      CHECK(texts.count("No pending changes") == 1);
      CHECK(texts.count("Apply changes") == 1);
      CHECK(texts.count("Discard pending") == 1);

      // Expanding everything grows the scroll range.
      UiState collapsed;
      collapsed.page = Page::Settings;
      CHECK(maxScroll(layout, ui, snapshot) > maxScroll(layout, collapsed, snapshot));
    }

    // Overview: 2x2 stats, chart, map preview, distributions, recent rows.
    {
      UiState ui;
      ui.page = Page::Overview;
      CHECK(maxScroll(layout, ui, snapshot) > 0);
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Overview"));
      CHECK(hasText(top, "Wi-Fi"));
      CHECK(hasText(top, "BLE"));
      CHECK(hasText(top, "Distance"));
      CHECK(hasText(top, "Session"));
      CHECK(hasText(top, "N/A"));
      CHECK(hasText(top, "No GNSS data"));
      CHECK(hasText(top, "Recording"));
      CHECK(hasText(top, "Discovery activity"));
      const auto texts = collectTexts(ui, snapshot, 16);
      CHECK(texts.count("Live survey map") == 1);
      CHECK(texts.count("Demo / no GNSS") == 1);
      CHECK(texts.count("Band & security") == 1);
      CHECK(texts.count("Recent discoveries") == 1);
      CHECK(texts.count("Test AP") == 1);
      CHECK(texts.count("BLE Sensor") == 1);
      CHECK(texts.count("12 APs") == 1);
      CHECK(texts.count("4 open / 12") == 1);
      CHECK(texts.count("Not supported") == 1);
      CHECK(texts.count("00:00:00") == 0);  // session renders 01:02:05
      CHECK(texts.count("01:02:05") == 1);
      CHECK(texts.count("+12 this session") == 1);
      CHECK(texts.count("+3 this session") == 1);
      ui.scroll[static_cast<int>(Page::Overview)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Overview)] ==
            maxScroll(layout, ui, snapshot));
      CHECK(maxScroll(layout, ui, snapshot) > 0);
    }

    // Every page renders without straying outside the panel, and a partial
    // redraw never clears the whole panel again.
    for (const auto page : pages) {
      UiState ui;
      ui.page = page;
      figlicious::bsp::Display display(size[0], size[1]);
      CHECK(drawAppScreen(display, snapshot, ui) == ESP_OK);
      CHECK(!display.invalid);
      CHECK(display.bitmaps == 1);
      CHECK(display.bitmapHasDetail);
      CHECK(!display.texts.empty());
      CHECK(display.fullFills >= 1);
      const auto has = [&display](const char* text) {
        return std::find(display.texts.begin(), display.texts.end(), text) !=
               display.texts.end();
      };
      if (page == Page::Overview) {
        CHECK(has("Overview"));
        CHECK(has("Discovery activity"));
      }
      if (page == Page::Map) CHECK(has("DEMO"));
      if (page == Page::Devices) {
        CHECK(has("TEST NETWORK"));
        CHECK(has("-55 dBm"));
      }
      if (page == Page::Logs) CHECK(has("MicroSD storage"));
      if (page == Page::Settings) CHECK(has("Survey & scanning"));
      if (page == Page::GoodKarma) {
        CHECK(has("GOOD KARMA"));
        CHECK(has("IDLE 0"));
        CHECK(has("NO PROBES"));
      }
      const int fills = display.fullFills;
      CHECK(drawAppScreen(display, snapshot, ui, false) == ESP_OK);
      CHECK(display.fullFills == fills);
      CHECK(!display.invalid);

      // Dark Fig theme uses the dark-safe banner and palette.
      Snapshot dark = snapshot;
      dark.darkTheme = true;
      figlicious::bsp::Display darkDisplay(size[0], size[1]);
      CHECK(drawAppScreen(darkDisplay, dark, ui) == ESP_OK);
      CHECK(!darkDisplay.invalid);
      CHECK(darkDisplay.bitmaps == 1);

      figlicious::bsp::Display splash(size[0], size[1]);
      CHECK(drawSplash(splash) == ESP_OK);
      CHECK(!splash.invalid);
      CHECK(splash.bitmaps == 1);
      CHECK(splash.bitmapHasDetail);
    }

    // Restart modal renders as a full-screen confirmation and intercepts taps.
    {
      UiState confirmUi;
      confirmUi.page = Page::Settings;
      confirmUi.confirmRestart = true;
      const Rect cancel = layout.confirmButton(false);
      const Rect confirm = layout.confirmButton(true);
      CHECK(actionAt(layout, confirmUi, snapshot, cancel.x + 5,
                     cancel.y + cancel.h / 2) == Action::CancelRestart);
      CHECK(actionAt(layout, confirmUi, snapshot, confirm.x + 5,
                     confirm.y + confirm.h / 2) == Action::ConfirmRestart);
      CHECK(actionAt(layout, confirmUi, snapshot, 5, 5) == Action::None);
      figlicious::bsp::Display confirmDisplay(size[0], size[1]);
      CHECK(drawAppScreen(confirmDisplay, snapshot, confirmUi) == ESP_OK);
      CHECK(!confirmDisplay.invalid);
      CHECK(hasText(confirmDisplay, "RESTART DEVICE?"));
      CHECK(hasText(confirmDisplay, "Scanning pauses briefly."));
      CHECK(hasText(confirmDisplay, "Configuration is kept."));
      CHECK(hasText(confirmDisplay, "CANCEL"));
      CHECK(hasText(confirmDisplay, "RESTART"));
    }

    // Per-page scroll positions and drafts survive page navigation.
    {
      UiState ui;
      ui.page = Page::Overview;
      ui.scroll[static_cast<int>(Page::Overview)] = 40;
      ui.scroll[static_cast<int>(Page::Map)] = 30;
      ui.wifiDraft = 0;
      ui.page = Page::Logs;
      ui.page = Page::Settings;
      CHECK(ui.scroll[static_cast<int>(Page::Overview)] == 40);
      CHECK(ui.scroll[static_cast<int>(Page::Map)] == 30);
      CHECK(ui.wifiDraft == 0);
    }
  }

  // GoodKarma sub-page rows and buttons.
  {
    const ScreenLayout layout(240, 320);
    UiState ui;
    ui.page = Page::GoodKarma;
    const auto row0 = layout.karmaItemRow(0);
    const auto row1 = layout.karmaItemRow(1);
    CHECK(actionAt(layout, ui, snapshot, row0.x + 5, row0.y + row0.h / 2) ==
          Action::KarmaFirst);
    CHECK(actionAt(layout, ui, snapshot, row1.x + 5, row1.y + row1.h / 2) ==
          Action::KarmaSecond);
    constexpr Action buttons[] = {Action::KarmaPrevious, Action::KarmaAttack,
                                  Action::KarmaNext};
    for (int i = 0; i < 3; ++i) {
      const auto box = layout.karmaButton(i);
      CHECK(actionAt(layout, ui, snapshot, box.x + 5, box.y + box.h / 2) ==
            buttons[i]);
    }
    // Settings footer tab remains the active destination on Good Karma.
    const auto settingsTab = layout.tab(4);
    CHECK(actionAt(layout, ui, snapshot, settingsTab.x + settingsTab.w / 2,
                   settingsTab.y + settingsTab.h / 2) == Action::TabSettings);
    figlicious::bsp::Display display(240, 320);
    CHECK(drawAppScreen(display, snapshot, ui) == ESP_OK);
    CHECK(!display.invalid);
    CHECK(hasText(display, "GOOD KARMA"));
    CHECK(hasText(display, "IDLE 0"));
    CHECK(hasText(display, "NO PROBES"));
  }

  // Empty states are honest: no fake devices, sessions or GNSS fixes.
  {
    const ScreenLayout layout(240, 320);
    Snapshot empty;
    UiState ui;
    ui.page = Page::Devices;
    figlicious::bsp::Display display(240, 320);
    CHECK(drawAppScreen(display, empty, ui) == ESP_OK);
    CHECK(!display.invalid);
    CHECK(hasText(display, "No devices yet"));
    CHECK(hasText(display, "Waiting for passive discoveries"));
    CHECK(hasText(display, "0 / 0"));
    CHECK(actionAt(layout, ui, empty, 10, layout.deviceListRow(0).y + 5) ==
          Action::None);

    UiState logsUi;
    logsUi.page = Page::Logs;
    logsUi.scroll[static_cast<int>(Page::Logs)] = 30000;
    clampScroll(layout, logsUi, empty);
    figlicious::bsp::Display logsDisplay(240, 320);
    CHECK(drawAppScreen(logsDisplay, empty, logsUi) == ESP_OK);
    CHECK(!logsDisplay.invalid);
    CHECK(hasText(logsDisplay, "No session history"));
    CHECK(hasText(logsDisplay, "Single active session only"));

    UiState settingsUi;
    settingsUi.page = Page::Settings;
    figlicious::bsp::Display settingsDisplay(240, 320);
    CHECK(drawAppScreen(settingsDisplay, empty, settingsUi) == ESP_OK);
    CHECK(!settingsDisplay.invalid);
    CHECK(hasText(settingsDisplay, "No MicroSD / WiGLE CSV"));
    settingsUi.scroll[static_cast<int>(Page::Settings)] =
        static_cast<std::int16_t>(maxScroll(layout, settingsUi, empty));
    figlicious::bsp::Display settingsBottom(240, 320);
    CHECK(drawAppScreen(settingsBottom, empty, settingsUi) == ESP_OK);
    CHECK(!settingsBottom.invalid);
    CHECK(hasText(settingsBottom, "No pending changes"));
  }

  const ScreenLayout tooSmall(200, 200);
  UiState smallUi;
  CHECK(actionAt(tooSmall, smallUi, snapshot, 20, 30) == Action::None);
  figlicious::bsp::Display failing(320, 240);
  failing.fail = true;
  CHECK(drawAppScreen(failing, snapshot, smallUi) == ESP_FAIL);
  figlicious::bsp::Display failingBitmap(320, 240);
  failingBitmap.failBitmap = true;
  CHECK(drawSplash(failingBitmap) == ESP_FAIL);
  CHECK(drawAppScreen(failingBitmap, snapshot, smallUi) == ESP_FAIL);
  CHECK(signalLength(-110, 44) == 0);
  CHECK(signalLength(-100, 44) == 0);
  CHECK(signalLength(-65, 44) == 22);
  CHECK(signalLength(-30, 44) == 44);
  CHECK(signalLength(0, 44) == 44);
}

}  // namespace

int main() {
  testProfiles();
  testColorSwap();
  testTouchMapping();
  testFont();
  testBleFields();
  testGoodKarmaEngine();
  testResponsiveScreen();

  if (failures != 0) {
    std::fprintf(stderr, "%d CYD host test(s) failed\n", failures);
    return 1;
  }
  std::printf("CYD host tests passed\n");
  return 0;
}
