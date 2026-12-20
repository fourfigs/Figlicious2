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
  CHECK(!dualUsb.display.invertColors);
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
  constexpr Page pages[] = {Page::Overview, Page::Wardrive, Page::Wifi,
                            Page::Bluetooth, Page::Drone, Page::Lora,
                            Page::Settings, Page::GoodKarma, Page::Gps};
  constexpr Action tabs[] = {Action::TabOverview, Action::TabWardrive,
                             Action::TabWifi, Action::TabBluetooth,
                             Action::TabDrone, Action::TabLora};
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
  snapshot.wardriveDistanceMeters = 1280.0;
  snapshot.sessionRuns = 1;
  snapshot.bleSignalHistoryCount = 4;
  snapshot.bleSignalHistory[0] = -70;
  snapshot.bleSignalHistory[1] = -64;
  snapshot.bleSignalHistory[2] = -66;
  snapshot.bleSignalHistory[3] = -58;
  snapshot.droneItemCount = 1;
  std::strcpy(snapshot.droneItems[0].remoteId, "TEST-DRONE");
  std::strcpy(snapshot.droneItems[0].type, "wifi-rid");
  std::strcpy(snapshot.droneItems[0].lastSeen, "2m ago");
  snapshot.droneItems[0].distanceMeters = 120.0f;
  snapshot.droneItems[0].altitudeMeters = 45.0f;
  snapshot.droneItems[0].rssi = -72;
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
  std::strcpy(snapshot.deviceItems[0].type, "Wi-Fi");
  std::strcpy(snapshot.deviceItems[1].name, "BLE Sensor");
  std::strcpy(snapshot.deviceItems[1].address, "02:00:00:00:00:01");
  snapshot.deviceItems[1].ble = true;
  snapshot.deviceItems[1].rssi = -62;
  std::strcpy(snapshot.deviceItems[1].type, "Beacon");
  snapshot.deviceItems[2].rssi = -71;
  snapshot.deviceItems[2].channel = 11;
  snapshot.deviceItems[2].open = true;
  snapshot.deviceItems[2].ble = false;
  std::strcpy(snapshot.deviceItems[2].name, "Cafe Guest");
  std::strcpy(snapshot.deviceItems[2].type, "Wi-Fi");
  snapshot.deviceItems[3].rssi = -58;
  snapshot.deviceItems[3].ble = true;
  std::strcpy(snapshot.deviceItems[3].name, "Beacon");
  std::strcpy(snapshot.deviceItems[3].type, "Beacon");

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
      "No offline map / no fix",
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
    CHECK(layout.tab(5).x + layout.tab(5).w == layout.width);
    CHECK(layout.content.x >= 0 && layout.content.x + layout.content.w <= size[0]);
    CHECK(layout.header.h == 42 * u && layout.footer.h == 42 * u);
    CHECK(layout.pageTitle().y == layout.content.y);
    CHECK(layout.pageBody().y > layout.pageTabs().y);
    for (int i = 0; i < 6; ++i) {
      const Rect tab = layout.tab(i);
      CHECK(tab.x >= 0 && tab.x + tab.w <= size[0]);
      CHECK(tab.w >= 30 * u);
    }

    // Persistent six-tab footer works on every page, including secondary ones.
    for (const auto page : pages) {
      UiState ui;
      ui.page = page;
      for (int i = 0; i < 6; ++i) {
        const auto tab = layout.tab(i);
        CHECK(actionAt(layout, ui, snapshot, tab.x + tab.w / 2,
                       tab.y + tab.h / 2) == tabs[i]);
      }
      // Header brand banner opens Settings, chevron opens quick toggles.
      CHECK(actionAt(layout, ui, snapshot, 5 * u, 5 * u) == Action::TabSettings);
      const Rect chevron = layout.headerChevron();
      CHECK(actionAt(layout, ui, snapshot, chevron.x + chevron.w / 2,
                     chevron.y + chevron.h / 2) == Action::HeaderMenu);
    }
    // Header quick-toggle popover rows and close behavior.
    {
      UiState ui;
      ui.headerMenuOpen = true;
      CHECK(actionAt(layout, ui, snapshot,
                     layout.headerChevron().x + 2,
                     layout.headerChevron().y + 2) == Action::HeaderMenu);
      constexpr Action rows[] = {Action::HeaderWifi, Action::HeaderBle,
                                 Action::HeaderLora};
      for (int i = 0; i < 3; ++i) {
        const Rect row = layout.headerPopoverRow(i);
        CHECK(actionAt(layout, ui, snapshot, row.x + 2, row.y + 2) == rows[i]);
      }
      const Rect pop = layout.headerPopover();
      CHECK(actionAt(layout, ui, snapshot, pop.x + 1, pop.y + pop.h - 1) ==
            Action::HeaderClose);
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

    // Helper to verify an action target exists somewhere in a page body.
    auto actionExists = [&](UiState base, Action want) -> bool {
      const int maxS = maxScroll(layout, base, snapshot);
      const int idx = static_cast<int>(base.page);
      for (int sOff = 0; sOff <= maxS; sOff += std::max(1, 2 * u)) {
        UiState st = base;
        st.scroll[idx] = static_cast<std::int16_t>(std::min(sOff, maxS));
        for (int yy = layout.pageBody().y;
             yy < layout.pageBody().y + layout.pageBody().h; yy += 2) {
          for (int xx = layout.content.x;
               xx < layout.content.x + layout.content.w; xx += 2) {
            if (actionAt(layout, st, snapshot, xx, yy) == want) return true;
          }
        }
      }
      return false;
    };

    // Wardrive: sub-tabs, demo map labelling, session stats, GNSS position.
    {
      UiState ui;
      ui.page = Page::Wardrive;
      constexpr Action subTabs[] = {Action::WardriveLive,
                                    Action::WardriveMapTab,
                                    Action::WardriveHistory};
      for (int i = 0; i < 3; ++i) {
        const Rect r = layout.subTab(i, 3);
        CHECK(r.x >= layout.content.x &&
              r.x + r.w <= layout.content.x + layout.content.w);
        CHECK(actionAt(layout, ui, snapshot, r.x + r.w / 2,
                       r.y + r.h / 2) == subTabs[i]);
      }
      CHECK(actionExists(ui, Action::OpenGps));
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Wardrive"));
      CHECK(hasText(top, "Surveying"));
      CHECK(hasText(top, "Live"));
      CHECK(hasText(top, "Map"));
      CHECK(hasText(top, "History"));
      CHECK(hasText(top, "Current Session"));
      CHECK(hasText(top, "APs"));
      CHECK(hasText(top, "BT Devs"));
      CHECK(hasText(top, "Distance"));
      CHECK(hasText(top, "Avg Spd"));
      CHECK(hasText(top, "1.3 km"));
      CHECK(hasText(top, "DEMO MAP"));
      CHECK(hasText(top, "500 m"));
      CHECK(hasText(top, "Position"));
      CHECK(hasText(top, "No GNSS fix"));

      Snapshot fixed = snapshot;
      fixed.gpsHasFix = true;
      fixed.gpsLatitude = 37.7749;
      fixed.gpsLongitude = -122.4194;
      fixed.gpsAltitude = 123.0;
      fixed.gpsSpeed = 12.5;
      fixed.gpsSatellites = 7;
      std::strcpy(fixed.gpsStatusText, "3D");
      figlicious::bsp::Display fixDisplay(size[0], size[1]);
      CHECK(drawAppScreen(fixDisplay, fixed, ui) == ESP_OK);
      CHECK(!fixDisplay.invalid);
      CHECK(hasText(fixDisplay, "Lat"));
      CHECK(hasText(fixDisplay, "Lon"));
      CHECK(hasText(fixDisplay, "Alt"));
      CHECK(hasText(fixDisplay, "Fix"));
      CHECK(hasText(fixDisplay, "37.7749"));
      CHECK(hasText(fixDisplay, "-122.4194"));
      CHECK(hasText(fixDisplay, "123 m"));
      CHECK(hasText(fixDisplay, "12.5 km/h"));
      CHECK(hasText(fixDisplay, "3D (7 sats)"));

      ui.wardriveTab = 1;
      const auto mapTexts = collectTexts(ui, snapshot, 8);
      CHECK(mapTexts.count("DEMO MAP") == 1);

      ui.wardriveTab = 2;
      figlicious::bsp::Display histDisplay(size[0], size[1]);
      CHECK(drawAppScreen(histDisplay, snapshot, ui) == ESP_OK);
      CHECK(!histDisplay.invalid);
      CHECK(hasText(histDisplay, "Session history"));
      CHECK(hasText(histDisplay, "No archived sessions yet"));
      CHECK(hasText(histDisplay, "Current session only"));

      ui.wardriveTab = 0;
      ui.scroll[static_cast<int>(Page::Wardrive)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Wardrive)] ==
            maxScroll(layout, ui, snapshot));
      ui.scroll[static_cast<int>(Page::Wardrive)] = -50;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Wardrive)] == 0);
    }

    // Wi-Fi: Discover table, channel chart and secondary tabs.
    {
      UiState ui;
      ui.page = Page::Wifi;
      constexpr Action subTabs[] = {Action::WifiDiscover, Action::WifiChannels,
                                    Action::WifiReconnect, Action::WifiTools};
      for (int i = 0; i < 4; ++i) {
        const Rect r = layout.subTab(i, 4);
        CHECK(r.x >= layout.content.x &&
              r.x + r.w <= layout.content.x + layout.content.w);
        CHECK(actionAt(layout, ui, snapshot, r.x + r.w / 2,
                       r.y + r.h / 2) == subTabs[i]);
      }
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Wi-Fi"));
      CHECK(hasText(top, "Scanning"));
      CHECK(hasText(top, "Discover"));
      CHECK(hasText(top, "Channels"));
      CHECK(hasText(top, "Reconnect"));
      CHECK(hasText(top, "Tools"));
      CHECK(hasText(top, "SSID (Nearby)"));
      CHECK(hasText(top, "Security"));
      CHECK(hasText(top, "TEST NETWORK"));
      CHECK(hasText(top, "-55 dBm"));
      CHECK(hasText(top, "Secured"));
      CHECK(hasText(top, "Cafe Guest"));
      CHECK(hasText(top, "-71 dBm"));
      CHECK(hasText(top, "Open"));
      const auto wifiTexts = collectTexts(ui, snapshot, 20);
      CHECK(wifiTexts.count("Channel Utilization (2.4 GHz)") == 1);
      CHECK(wifiTexts.count("No Wi-Fi networks yet") == 0);

      ui.wifiTab = 1;
      figlicious::bsp::Display chDisplay(size[0], size[1]);
      CHECK(drawAppScreen(chDisplay, snapshot, ui) == ESP_OK);
      CHECK(!chDisplay.invalid);
      const auto channelTexts = collectTexts(ui, snapshot, 12);
      CHECK(channelTexts.count("Channel Utilization (2.4 GHz)") == 1);

      ui.wifiTab = 2;
      figlicious::bsp::Display reDisplay(size[0], size[1]);
      CHECK(drawAppScreen(reDisplay, snapshot, ui) == ESP_OK);
      CHECK(!reDisplay.invalid);
      CHECK(hasText(reDisplay, "Reconnect"));
      CHECK(hasText(reDisplay, "Station reconnect not configured"));

      ui.wifiTab = 3;
      figlicious::bsp::Display toolDisplay(size[0], size[1]);
      CHECK(drawAppScreen(toolDisplay, snapshot, ui) == ESP_OK);
      CHECK(!toolDisplay.invalid);
      CHECK(hasText(toolDisplay, "Scan Tools"));
      CHECK(hasText(toolDisplay, "Passive Wi-Fi scan"));
    }

    // Bluetooth: nearby table and signal trend chart.
    {
      UiState ui;
      ui.page = Page::Bluetooth;
      constexpr Action subTabs[] = {Action::BleNearby, Action::BleSignals,
                                    Action::BleHistory};
      for (int i = 0; i < 3; ++i) {
        const Rect r = layout.subTab(i, 3);
        CHECK(actionAt(layout, ui, snapshot, r.x + r.w / 2,
                       r.y + r.h / 2) == subTabs[i]);
      }
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Bluetooth"));
      CHECK(hasText(top, "Discovering"));
      CHECK(hasText(top, "Nearby"));
      CHECK(hasText(top, "Signals"));
      CHECK(hasText(top, "History"));
      CHECK(hasText(top, "Device (Nearby)"));
      CHECK(hasText(top, "Address"));
      CHECK(hasText(top, "BLE Sensor"));
      CHECK(hasText(top, "-62 dBm"));
      CHECK(hasText(top, "Beacon"));
      CHECK(hasText(top, "-58 dBm"));
      const auto bleTexts = collectTexts(ui, snapshot, 16);
      CHECK(bleTexts.count("Signal Trend") == 1);
      CHECK(bleTexts.count("-83 dBm") == 1);

      ui.bleTab = 1;
      figlicious::bsp::Display sigDisplay(size[0], size[1]);
      CHECK(drawAppScreen(sigDisplay, snapshot, ui) == ESP_OK);
      CHECK(!sigDisplay.invalid);
      CHECK(hasText(sigDisplay, "Latest: BLE Sensor  -83 dBm"));

      ui.bleTab = 2;
      figlicious::bsp::Display histDisplay(size[0], size[1]);
      CHECK(drawAppScreen(histDisplay, snapshot, ui) == ESP_OK);
      CHECK(!histDisplay.invalid);
      CHECK(hasText(histDisplay, "BLE History"));
      CHECK(hasText(histDisplay, "No BLE history yet"));
    }

    // Drone: Remote ID table and honest receiver status.
    {
      UiState ui;
      ui.page = Page::Drone;
      constexpr Action subTabs[] = {Action::DroneRemoteId,
                                    Action::DroneAlerts, Action::DroneHistory};
      for (int i = 0; i < 3; ++i) {
        const Rect r = layout.subTab(i, 3);
        CHECK(actionAt(layout, ui, snapshot, r.x + r.w / 2,
                       r.y + r.h / 2) == subTabs[i]);
      }
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Drone"));
      CHECK(hasText(top, "Receiving"));
      CHECK(hasText(top, "Remote ID"));
      CHECK(hasText(top, "Alerts"));
      CHECK(hasText(top, "Aircraft (RID)"));
      CHECK(hasText(top, "TEST-DRONE"));
      CHECK(hasText(top, "wifi-rid"));
      CHECK(hasText(top, "120 m"));
      CHECK(hasText(top, "45 m"));
      CHECK(hasText(top, "2m ago"));
      CHECK(hasText(top, "Receiver Status"));
      CHECK(hasText(top, "Remote ID (ASTM F3411)"));
      CHECK(hasText(top, "Listening"));
      const auto droneTexts = collectTexts(ui, snapshot, 12);
      CHECK(droneTexts.count("Unique Aircraft") == 1);
      CHECK(droneTexts.count("01:02:05") == 1);

      ui.droneTab = 1;
      figlicious::bsp::Display alertDisplay(size[0], size[1]);
      CHECK(drawAppScreen(alertDisplay, snapshot, ui) == ESP_OK);
      CHECK(!alertDisplay.invalid);
      CHECK(hasText(alertDisplay, "Alerts"));
      CHECK(hasText(alertDisplay, "No drone alerts"));

      ui.droneTab = 2;
      figlicious::bsp::Display histDisplay(size[0], size[1]);
      CHECK(drawAppScreen(histDisplay, snapshot, ui) == ESP_OK);
      CHECK(!histDisplay.invalid);
      CHECK(hasText(histDisplay, "Drone History"));
      CHECK(hasText(histDisplay, "No drone history yet"));
    }

    // LoRa: honest unavailable module/link state and activity chart.
    {
      UiState ui;
      ui.page = Page::Lora;
      constexpr Action subTabs[] = {Action::LoraStatus, Action::LoraTraffic,
                                    Action::LoraHistory};
      for (int i = 0; i < 3; ++i) {
        const Rect r = layout.subTab(i, 3);
        CHECK(actionAt(layout, ui, snapshot, r.x + r.w / 2,
                       r.y + r.h / 2) == subTabs[i]);
      }
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "LoRa"));
      CHECK(hasText(top, "Module Status"));
      CHECK(hasText(top, "Not detected"));
      CHECK(hasText(top, "Link"));
      CHECK(hasText(top, "-- dBm"));
      CHECK(hasText(top, "SNR"));
      CHECK(hasText(top, "Offline"));
      CHECK(hasText(top, "Activity (last 30 min)"));
      const auto loraTexts = collectTexts(ui, snapshot, 12);
      CHECK(loraTexts.count("No LoRa activity yet") == 1);

      Snapshot active = snapshot;
      active.loraActive = true;
      active.loraModulePresent = true;
      std::strcpy(active.loraModule, "SX1276");
      active.loraLinkUp = true;
      active.loraRssi = -90;
      active.loraSnr = 9.8f;
      active.loraRx[0] = 4;
      active.loraTx[0] = 2;
      figlicious::bsp::Display activeDisplay(size[0], size[1]);
      CHECK(drawAppScreen(activeDisplay, active, ui) == ESP_OK);
      CHECK(!activeDisplay.invalid);
      CHECK(hasText(activeDisplay, "Active"));
      CHECK(hasText(activeDisplay, "SX1276"));
      CHECK(hasText(activeDisplay, "915.000 MHz"));
      CHECK(hasText(activeDisplay, "125 kHz"));
      CHECK(hasText(activeDisplay, "SF7"));
      CHECK(hasText(activeDisplay, "4/5"));
      CHECK(hasText(activeDisplay, "20 dBm"));
      CHECK(hasText(activeDisplay, "-90 dBm"));
      CHECK(hasText(activeDisplay, "9.8 dB"));
      CHECK(hasText(activeDisplay, "Online"));

      ui.loraTab = 1;
      figlicious::bsp::Display trafficDisplay(size[0], size[1]);
      CHECK(drawAppScreen(trafficDisplay, active, ui) == ESP_OK);
      CHECK(!trafficDisplay.invalid);
      CHECK(hasText(trafficDisplay, "Traffic"));
      CHECK(hasText(trafficDisplay, "RX 4 msgs / TX 2 msgs"));

      ui.loraTab = 2;
      figlicious::bsp::Display histDisplay(size[0], size[1]);
      CHECK(drawAppScreen(histDisplay, active, ui) == ESP_OK);
      CHECK(!histDisplay.invalid);
      CHECK(hasText(histDisplay, "LoRa History"));
      CHECK(hasText(histDisplay, "No LoRa history yet"));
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

    // Overview: mockup stats card, all-time/chart row, recent list & filters.
    {
      UiState ui;
      ui.page = Page::Overview;
      figlicious::bsp::Display top(size[0], size[1]);
      CHECK(drawAppScreen(top, snapshot, ui) == ESP_OK);
      CHECK(!top.invalid);
      CHECK(hasText(top, "Overview"));
      CHECK(hasText(top, "Live"));
      CHECK(hasText(top, "All time"));
      CHECK(hasText(top, "Recent"));
      CHECK(hasText(top, "Wardrive (Live)"));
      CHECK(hasText(top, "Running"));
      CHECK(hasText(top, "Elapsed"));
      CHECK(hasText(top, "Wi-Fi"));
      CHECK(hasText(top, "BLE"));
      CHECK(hasText(top, "Distance"));
      CHECK(hasText(top, "62:05"));
      CHECK(hasText(top, "1.3 km"));
      CHECK(hasText(top, "Wi-Fi nets"));
      CHECK(hasText(top, "BT devices"));
      CHECK(hasText(top, "Runs"));
      CHECK(hasText(top, "Discoveries"));
      CHECK(hasText(top, "(cumulative)"));
      const auto overviewTexts = collectTexts(ui, snapshot, 8);
      CHECK(overviewTexts.count("TEST NETWORK") == 1);
      CHECK(overviewTexts.count("BLE Sensor") == 1);
      CHECK(overviewTexts.count("Cafe Guest") == 1);
      CHECK(overviewTexts.count("Just now") == 1);
      CHECK(overviewTexts.count("1 min ago") == 1);
      CHECK(overviewTexts.count("RECENT") == 1);
      CHECK(overviewTexts.count("All") == 1);

      constexpr Action ovTabs[] = {Action::OverviewLive,
                                   Action::OverviewAllTime,
                                   Action::OverviewRecent};
      for (int i = 0; i < 3; ++i) {
        const Rect r = layout.subTab(i, 3);
        CHECK(actionAt(layout, ui, snapshot, r.x + r.w / 2,
                       r.y + r.h / 2) == ovTabs[i]);
      }
      CHECK(actionExists(ui, Action::RecentFilterAll));
      CHECK(actionExists(ui, Action::RecentFilterWifi));
      CHECK(actionExists(ui, Action::RecentFilterBle));
      CHECK(actionExists(ui, Action::RecentToggle));

      // Recent filter pills change the visible rows without repainting chrome.
      UiState wifiFilter;
      wifiFilter.page = Page::Overview;
      wifiFilter.recentFilter = 1;
      const auto wifiFilterTexts = collectTexts(wifiFilter, snapshot, 8);
      CHECK(wifiFilterTexts.count("TEST NETWORK") == 1);
      CHECK(wifiFilterTexts.count("Cafe Guest") == 1);
      CHECK(wifiFilterTexts.count("BLE Sensor") == 0);

      UiState bleFilter = wifiFilter;
      bleFilter.recentFilter = 2;
      const auto bleFilterTexts = collectTexts(bleFilter, snapshot, 8);
      CHECK(bleFilterTexts.count("BLE Sensor") == 1);
      CHECK(bleFilterTexts.count("Beacon") == 1);
      CHECK(bleFilterTexts.count("TEST NETWORK") == 0);

      UiState collapsed = wifiFilter;
      collapsed.recentFilter = 0;
      collapsed.recentExpanded = false;
      const auto collapsedTexts = collectTexts(collapsed, snapshot, 8);
      CHECK(collapsedTexts.count("Recent discoveries hidden") == 1);
      CHECK(collapsedTexts.count("TEST NETWORK") == 0);

      ui.scroll[static_cast<int>(Page::Overview)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Overview)] ==
            maxScroll(layout, ui, snapshot));
      ui.scroll[static_cast<int>(Page::Overview)] = -50;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Overview)] == 0);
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
      if (page != Page::Gps) {
        const auto all = collectTexts(ui, snapshot, 8);
        const auto hasAll = [&all](const char* text) {
          return all.count(text) > 0;
        };
        if (page == Page::Overview) {
          CHECK(hasAll("Overview"));
          CHECK(hasAll("Wardrive (Live)"));
          CHECK(hasAll("Discoveries"));
        }
        if (page == Page::Wardrive) {
          CHECK(hasAll("Current Session"));
          CHECK(hasAll("DEMO MAP"));
        }
        if (page == Page::Wifi) {
          CHECK(hasAll("TEST NETWORK"));
          CHECK(hasAll("-55 dBm"));
        }
        if (page == Page::Bluetooth) {
          CHECK(hasAll("BLE Sensor"));
          CHECK(hasAll("Signal Trend"));
        }
        if (page == Page::Drone) {
          CHECK(hasAll("TEST-DRONE"));
          CHECK(hasAll("Receiver Status"));
        }
        if (page == Page::Lora) {
          CHECK(hasAll("Module Status"));
          CHECK(hasAll("Not detected"));
        }
        if (page == Page::Settings) CHECK(hasAll("Survey & scanning"));
        if (page == Page::GoodKarma) {
          CHECK(hasAll("GOOD KARMA"));
          CHECK(hasAll("IDLE 0"));
          CHECK(hasAll("NO PROBES"));
        }
      } else {
        CHECK(!display.texts.empty());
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
      ui.scroll[static_cast<int>(Page::Wardrive)] = 30;
      ui.wifiDraft = 0;
      ui.page = Page::Wifi;
      ui.page = Page::Settings;
      CHECK(ui.scroll[static_cast<int>(Page::Overview)] == 40);
      CHECK(ui.scroll[static_cast<int>(Page::Wardrive)] == 30);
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
    // Primary footer tabs remain available on secondary pages, and the
    // brand banner in the header still opens Settings.
    const auto overviewTab = layout.tab(0);
    CHECK(actionAt(layout, ui, snapshot, overviewTab.x + overviewTab.w / 2,
                   overviewTab.y + overviewTab.h / 2) == Action::TabOverview);
    CHECK(actionAt(layout, ui, snapshot, 5, 5) == Action::TabSettings);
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
    ui.page = Page::Wifi;
    figlicious::bsp::Display display(240, 320);
    CHECK(drawAppScreen(display, empty, ui) == ESP_OK);
    CHECK(!display.invalid);
    CHECK(hasText(display, "No Wi-Fi networks yet"));
    CHECK(hasText(display, "Waiting for passive discoveries"));
    CHECK(hasText(display, "No channel data yet"));

    UiState bleUi;
    bleUi.page = Page::Bluetooth;
    figlicious::bsp::Display bleDisplay(240, 320);
    CHECK(drawAppScreen(bleDisplay, empty, bleUi) == ESP_OK);
    CHECK(!bleDisplay.invalid);
    CHECK(hasText(bleDisplay, "No Bluetooth devices yet"));
    CHECK(hasText(bleDisplay, "Waiting for BLE advertisements"));
    CHECK(hasText(bleDisplay, "-- dBm"));
    CHECK(hasText(bleDisplay, "Awaiting BLE signal samples"));

    UiState droneUi;
    droneUi.page = Page::Drone;
    figlicious::bsp::Display droneDisplay(240, 320);
    CHECK(drawAppScreen(droneDisplay, empty, droneUi) == ESP_OK);
    CHECK(!droneDisplay.invalid);
    CHECK(hasText(droneDisplay, "No aircraft detected"));
    CHECK(hasText(droneDisplay, "Remote ID receiver idle"));
    CHECK(hasText(droneDisplay, "Not detected"));
    droneUi.droneTab = 1;
    figlicious::bsp::Display droneAlerts(240, 320);
    CHECK(drawAppScreen(droneAlerts, empty, droneUi) == ESP_OK);
    CHECK(!droneAlerts.invalid);
    CHECK(hasText(droneAlerts, "No drone alerts"));

    UiState loraUi;
    loraUi.page = Page::Lora;
    figlicious::bsp::Display loraDisplay(240, 320);
    CHECK(drawAppScreen(loraDisplay, empty, loraUi) == ESP_OK);
    CHECK(!loraDisplay.invalid);
    CHECK(hasText(loraDisplay, "Not detected"));
    CHECK(hasText(loraDisplay, "Offline"));
    CHECK(hasText(loraDisplay, "No LoRa activity yet"));
    loraUi.loraTab = 1;
    figlicious::bsp::Display loraTraffic(240, 320);
    CHECK(drawAppScreen(loraTraffic, empty, loraUi) == ESP_OK);
    CHECK(!loraTraffic.invalid);
    CHECK(hasText(loraTraffic, "No LoRa traffic yet"));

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

  // Targeted redraws: live updates only repaint changed Overview cards, and
  // touch/navigation updates never clear the whole panel or repaint the banner.
  {
    const ScreenLayout layout(240, 320);
    UiState ui;
    ui.page = Page::Overview;
    const auto has = [](const figlicious::bsp::Display& display,
                        const char* text) {
      return std::find(display.texts.begin(), display.texts.end(), text) !=
             display.texts.end();
    };
    const auto noBroadFill = [&](const figlicious::bsp::Display& display) {
      for (const auto& f : display.fills) {
        if (f.x == 0 && f.y == 0 && f.w == layout.width &&
            f.h == layout.height)
          return false;
        if (f.w >= layout.content.w && f.h >= layout.content.h) return false;
        if (f.w >= layout.content.w && f.h >= layout.pageBody().h) return false;
        if (f.w >= layout.width && f.h >= layout.header.h) return false;
        if (f.w >= layout.width && f.h >= layout.footer.h) return false;
        if (f.w * f.h >= 22000) return false;
      }
      return true;
    };
    const auto fillsInside = [](const figlicious::bsp::Display& display,
                                const Rect& area) {
      for (const auto& f : display.fills) {
        if (f.x < area.x || f.y < area.y || f.x + f.w > area.x + area.w ||
            f.y + f.h > area.y + area.h)
          return false;
      }
      return true;
    };

    // Only the Wi-Fi count changed: touch just its summary value and All-time
    // row; the card titles, chart and recent list are untouched.
    Snapshot next = snapshot;
    next.wifi = 42;
    figlicious::bsp::Display live(240, 320);
    CHECK(drawAppScreenLive(live, next, snapshot, ui) == ESP_OK);
    CHECK(!live.invalid);
    CHECK(live.fullFills == 0);
    CHECK(live.bitmaps == 0);
    CHECK(noBroadFill(live));
    CHECK(has(live, "42"));
    CHECK(has(live, "Wi-Fi nets"));
    CHECK(!has(live, "BT devices"));
    CHECK(!has(live, "Discoveries"));
    CHECK(!has(live, "TEST NETWORK"));
    CHECK(!has(live, "Wardrive (Live)"));
    CHECK(!has(live, "All time"));

    // Header-only change repaints only the changed status cell, not page cards.
    Snapshot headerOnly = snapshot;
    headerOnly.batteryPercent = 55;
    figlicious::bsp::Display header(240, 320);
    CHECK(drawAppScreenLive(header, headerOnly, snapshot, ui) == ESP_OK);
    CHECK(!header.invalid);
    CHECK(header.fullFills == 0);
    CHECK(header.bitmaps == 0);
    CHECK(noBroadFill(header));
    CHECK(fillsInside(header, layout.header));
    CHECK(has(header, "55%"));
    CHECK(!has(header, "Wardrive (Live)"));

    // Changing only GPS fix state touches only the GPS status cell.
    Snapshot gpsHeader = snapshot;
    gpsHeader.gpsHasFix = true;
    figlicious::bsp::Display gpsHeaderDisplay(240, 320);
    CHECK(drawAppScreenLive(gpsHeaderDisplay, gpsHeader, snapshot, ui) ==
          ESP_OK);
    CHECK(!gpsHeaderDisplay.invalid);
    CHECK(gpsHeaderDisplay.fullFills == 0);
    CHECK(gpsHeaderDisplay.bitmaps == 0);
    CHECK(fillsInside(gpsHeaderDisplay, layout.header));
    CHECK(has(gpsHeaderDisplay, "Fix"));
    CHECK(!has(gpsHeaderDisplay, "55%"));
    CHECK(!has(gpsHeaderDisplay, "SD"));

    // Content-only redraw on a page change leaves banner/footer untouched.
    UiState wifiUi;
    wifiUi.page = Page::Wifi;
    figlicious::bsp::Display content(240, 320);
    CHECK(drawAppScreenContent(content, snapshot, wifiUi, true) == ESP_OK);
    CHECK(!content.invalid);
    CHECK(content.fullFills == 0);
    CHECK(content.bitmaps == 0);
    CHECK(has(content, "TEST NETWORK"));
    CHECK(has(content, "Wardrive"));  // footer label painted by redrawFooter

    // A full draw followed by a partial one never clears the panel again.
    figlicious::bsp::Display partial(240, 320);
    CHECK(drawAppScreen(partial, snapshot, ui, true) == ESP_OK);
    const int full = partial.fullFills;
    CHECK(full >= 1 && partial.bitmaps == 1);
    CHECK(drawAppScreen(partial, snapshot, ui, false) == ESP_OK);
    CHECK(partial.fullFills == full);
    CHECK(partial.bitmaps == 1);
    CHECK(!partial.invalid);

    // Touch interactions on Overview repaint only the affected region.
    figlicious::bsp::Display filterOnly(240, 320);
    UiState filtered = ui;
    filtered.recentFilter = 1;
    CHECK(drawAppScreenOverviewUpdate(filterOnly, snapshot, filtered,
                                      kOverviewDirtyRecent) == ESP_OK);
    CHECK(!filterOnly.invalid);
    CHECK(filterOnly.fullFills == 0);
    CHECK(filterOnly.bitmaps == 0);
    CHECK(has(filterOnly, "RECENT"));
    CHECK(has(filterOnly, "TEST NETWORK"));
    CHECK(!has(filterOnly, "Wardrive (Live)"));
    CHECK(!has(filterOnly, "Discoveries"));
    CHECK(!has(filterOnly, "Overview"));

    // Switching Overview sub-tabs only repaints the sub-tab pills; the title
    // strip and cards stay untouched so a tap never flashes.
    figlicious::bsp::Display tabsOnly(240, 320);
    UiState switchedOverview = ui;
    switchedOverview.overviewTab = 1;
    CHECK(drawAppScreenOverviewUpdate(tabsOnly, snapshot, switchedOverview,
                                      kOverviewDirtyTabs) == ESP_OK);
    CHECK(!tabsOnly.invalid);
    CHECK(tabsOnly.fullFills == 0);
    CHECK(tabsOnly.bitmaps == 0);
    CHECK(fillsInside(tabsOnly, layout.pageTabs()));
    CHECK(!has(tabsOnly, "Overview"));
    CHECK(has(tabsOnly, "All time"));
    CHECK(!has(tabsOnly, "TEST NETWORK"));
    CHECK(!has(tabsOnly, "RECENT"));

    // Sub-tab taps on a primary page redraw only the tab pills + page body;
    // the title strip and footer are not repainted.
    {
      UiState wdUi;
      wdUi.page = Page::Wardrive;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenUpdate(d, snapshot, wdUi,
                                kUiDirtyTabs | kUiDirtyBody,
                                Page::Wardrive) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      for (const auto& f : d.fills) {
        const bool inTabs = f.y >= layout.pageTabs().y &&
                            f.y + f.h <= layout.pageTabs().y +
                                             layout.pageTabs().h;
        const bool inBody = f.y >= layout.pageBody().y &&
                            f.y + f.h <= layout.pageBody().y +
                                             layout.pageBody().h;
        CHECK(inTabs || inBody);
      }
      CHECK(!has(d, "Wardrive"));   // title strip untouched
      CHECK(!has(d, "Overview"));   // footer untouched
      CHECK(has(d, "Live"));
      CHECK(has(d, "Current Session"));
      CHECK(!has(d, "Surveying"));  // page badge/title not repainted
    }

    // Scrolling a primary page repaints only the page body.
    {
      const ScreenLayout land(320, 240);
      UiState wifiUi;
      wifiUi.page = Page::Wifi;
      wifiUi.scroll[static_cast<int>(Page::Wifi)] = 10;
      figlicious::bsp::Display d(320, 240);
      CHECK(drawAppScreenUpdate(d, snapshot, wifiUi, kUiDirtyBody,
                                Page::Wifi) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(fillsInside(d, land.pageBody()));
      for (const auto& f : d.fills) {
        CHECK(!(f.w >= land.content.w && f.h >= land.pageBody().h));
      }
      CHECK(!has(d, "Wi-Fi"));      // title strip untouched
      CHECK(!has(d, "Discover"));   // sub-tabs untouched
      CHECK(has(d, "TEST NETWORK"));
    }

    // Scrolling Settings repaints only opaque row bands in the content
    // viewport (no whole-content/body background clear).
    {
      UiState settingsUi;
      settingsUi.page = Page::Settings;
      settingsUi.scroll[static_cast<int>(Page::Settings)] = 30;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenUpdate(d, snapshot, settingsUi, kUiDirtyBody,
                                Page::Settings) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(fillsInside(d, layout.content));
      CHECK(noBroadFill(d));
      CHECK(!has(d, "Settings"));  // heading scrolled above viewport
      CHECK(has(d, "CONFIGURATION"));
    }

    // Navigating pages repaints the new page without blanking its background
    // and updates only the old/new active footer tiles.
    {
      UiState wifiUi;
      wifiUi.page = Page::Wifi;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenUpdate(d, snapshot, wifiUi,
                                kUiDirtyPage | kUiDirtyFooter,
                                Page::Overview) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      const Rect oldTab = layout.tab(0);
      const Rect newTab = layout.tab(2);
      for (const auto& f : d.fills) {
        const bool inOldTab = f.x >= oldTab.x && f.y >= layout.footer.y &&
                              f.x + f.w <= oldTab.x + oldTab.w &&
                              f.y + f.h <= layout.footer.y + layout.footer.h;
        const bool inNewTab = f.x >= newTab.x && f.y >= layout.footer.y &&
                              f.x + f.w <= newTab.x + newTab.w &&
                              f.y + f.h <= layout.footer.y + layout.footer.h;
        if (f.y >= layout.footer.y) CHECK(inOldTab || inNewTab);
        CHECK(!(f.w >= layout.content.w && f.h >= layout.content.h));
        CHECK(!(f.w >= layout.content.w && f.h >= layout.pageBody().h));
      }
      CHECK(has(d, "TEST NETWORK"));
      CHECK(has(d, "Overview"));  // old active footer label restored
      CHECK(has(d, "Wi-Fi"));
    }

    // Opening and closing the header popover updates the strip/popover only.
    figlicious::bsp::Display menuOpen(240, 320);
    UiState menuUi = ui;
    menuUi.headerMenuOpen = true;
    CHECK(drawAppScreenOverviewUpdate(menuOpen, snapshot, menuUi,
                                      kOverviewDirtyHeaderStrip) == ESP_OK);
    CHECK(!menuOpen.invalid);
    CHECK(menuOpen.fullFills == 0);
    CHECK(menuOpen.bitmaps == 0);
    CHECK(has(menuOpen, "LoRa"));
    CHECK(has(menuOpen, "Wi-Fi"));
    CHECK(!has(menuOpen, "Wardrive (Live)"));

    figlicious::bsp::Display menuClose(240, 320);
    CHECK(drawAppScreenOverviewUpdate(menuClose, snapshot, ui,
                                      kOverviewDirtyHeaderStrip |
                                          kOverviewDirtyClearPopover) == ESP_OK);
    CHECK(!menuClose.invalid);
    CHECK(menuClose.fullFills == 0);
    CHECK(menuClose.bitmaps == 0);
    // Underlay content behind the popover is restored (tab strip + summary)
    // without redrawing the rest of the Overview page.
    CHECK(has(menuClose, "Recent"));
    CHECK(has(menuClose, "Running"));
    CHECK(!has(menuClose, "Wi-Fi"));
    CHECK(!has(menuClose, "TEST NETWORK"));

    // While the quick-toggle popover is open, live data must leave the page
    // body underneath untouched; only a changed switch cell may be repainted.
    UiState openMenuUi = ui;
    openMenuUi.headerMenuOpen = true;
    figlicious::bsp::Display openLive(240, 320);
    CHECK(drawAppScreenLive(openLive, next, snapshot, openMenuUi) == ESP_OK);
    CHECK(!openLive.invalid);
    CHECK(openLive.fullFills == 0);
    CHECK(openLive.fills.empty());
    CHECK(openLive.texts.empty());

    Snapshot switchNext = snapshot;
    switchNext.wifiEnabled = false;
    figlicious::bsp::Display switchLive(240, 320);
    CHECK(drawAppScreenLive(switchLive, switchNext, snapshot, openMenuUi) ==
          ESP_OK);
    CHECK(!switchLive.invalid);
    CHECK(switchLive.fullFills == 0);
    CHECK(switchLive.bitmaps == 0);
    CHECK(!switchLive.fills.empty());
    CHECK(fillsInside(switchLive, layout.headerPopover()));
    CHECK(switchLive.texts.empty());

    // Granular live updates on every page: only changed values/rows/plots are
    // painted, never a whole card, page body or content area.
    {
      // Wardrive: one session counter row.
      Snapshot wd = snapshot;
      UiState wdUi;
      wdUi.page = Page::Wardrive;
      Snapshot wdNext = wd;
      wdNext.wifi = 42;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenLive(d, wdNext, wd, wdUi) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(noBroadFill(d));
      CHECK(has(d, "42"));
      CHECK(has(d, "APs"));
      CHECK(!has(d, "Current Session"));
      CHECK(!has(d, "DEMO MAP"));
      CHECK(!has(d, "Position"));
      CHECK(!has(d, "No GNSS fix"));
      CHECK(!has(d, "Wardrive"));
      CHECK(!has(d, "Surveying"));

      // Wardrive: only the changed GNSS position field.
      Snapshot wf = snapshot;
      wf.gpsHasFix = true;
      wf.gpsLatitude = 40.1234;
      wf.gpsLongitude = -74.5678;
      wf.gpsAltitude = 100.0;
      wf.gpsStatusText[0] = '3';
      wf.gpsStatusText[1] = 'D';
      wf.gpsSatellites = 8;
      Snapshot wfNext = wf;
      wfNext.gpsLatitude = 40.1235;
      figlicious::bsp::Display wfD(240, 320);
      CHECK(drawAppScreenLive(wfD, wfNext, wf, wdUi) == ESP_OK);
      CHECK(!wfD.invalid);
      CHECK(wfD.fullFills == 0 && wfD.bitmaps == 0);
      CHECK(noBroadFill(wfD));
      CHECK(has(wfD, "40.1235"));
      CHECK(has(wfD, "Lat"));
      CHECK(!has(wfD, "Lon"));
      CHECK(!has(wfD, "Alt"));
      CHECK(!has(wfD, "Position"));
      CHECK(!has(wfD, "Current Session"));
    }
    {
      // Wi-Fi Discover: one device row, then channel chart plot only.
      UiState wifiPage;
      wifiPage.page = Page::Wifi;
      Snapshot highRssi = snapshot;
      highRssi.deviceItems[0].rssi = -40;
      figlicious::bsp::Display rowD(240, 320);
      CHECK(drawAppScreenLive(rowD, highRssi, snapshot, wifiPage) == ESP_OK);
      CHECK(!rowD.invalid);
      CHECK(rowD.fullFills == 0 && rowD.bitmaps == 0);
      CHECK(noBroadFill(rowD));
      CHECK(has(rowD, "-40 dBm"));
      CHECK(has(rowD, "TEST NETWORK"));
      CHECK(!has(rowD, "SSID (Nearby)"));
      CHECK(!has(rowD, "Channel Utilization (2.4 GHz)"));
      CHECK(!has(rowD, "Cafe Guest"));
      CHECK(!has(rowD, "Wi-Fi"));
      CHECK(!has(rowD, "Discover"));

      Snapshot channelMove = snapshot;
      channelMove.deviceItems[0].channel = 11;
      figlicious::bsp::Display chartD(240, 320);
      CHECK(drawAppScreenLive(chartD, channelMove, snapshot, wifiPage) ==
            ESP_OK);
      CHECK(!chartD.invalid);
      CHECK(chartD.fullFills == 0 && chartD.bitmaps == 0);
      CHECK(noBroadFill(chartD));
      CHECK(has(chartD, "Channel Utilization (2.4 GHz)") == false);
      CHECK(!has(chartD, "SSID (Nearby)"));
      CHECK(!has(chartD, "Cafe Guest"));
      CHECK(!has(chartD, "Wi-Fi"));
      CHECK(!has(chartD, "Discover"));

      UiState channelsUi = wifiPage;
      channelsUi.wifiTab = 1;
      figlicious::bsp::Display channelsD(240, 320);
      CHECK(drawAppScreenLive(channelsD, channelMove, snapshot,
                              channelsUi) == ESP_OK);
      CHECK(!channelsD.invalid);
      CHECK(channelsD.fullFills == 0 && channelsD.bitmaps == 0);
      CHECK(noBroadFill(channelsD));
      CHECK(has(channelsD, "100%"));
      CHECK(!has(channelsD, "Channel Utilization (2.4 GHz)"));
      CHECK(!has(channelsD, "Channels"));
      CHECK(!has(channelsD, "Wi-Fi"));
      CHECK(!has(channelsD, "TEST NETWORK"));

      UiState toolsUi = wifiPage;
      toolsUi.wifiTab = 3;
      Snapshot activeOn = snapshot;
      activeOn.activeScan = true;
      figlicious::bsp::Display toolsD(240, 320);
      CHECK(drawAppScreenLive(toolsD, activeOn, snapshot, toolsUi) == ESP_OK);
      CHECK(!toolsD.invalid);
      CHECK(toolsD.fullFills == 0 && toolsD.bitmaps == 0);
      CHECK(noBroadFill(toolsD));
      CHECK(has(toolsD, "Active discovery: On"));
      CHECK(!has(toolsD, "Scan Tools"));
      CHECK(!has(toolsD, "Passive Wi-Fi scan"));
      CHECK(!has(toolsD, "Wi-Fi"));
    }
    {
      // Bluetooth: nearby row, signal badge/plot, and Signals latest line.
      UiState blePage;
      blePage.page = Page::Bluetooth;
      Snapshot bleRow = snapshot;
      bleRow.deviceItems[1].rssi = -50;
      figlicious::bsp::Display rowD(240, 320);
      CHECK(drawAppScreenLive(rowD, bleRow, snapshot, blePage) == ESP_OK);
      CHECK(!rowD.invalid);
      CHECK(rowD.fullFills == 0 && rowD.bitmaps == 0);
      CHECK(noBroadFill(rowD));
      CHECK(has(rowD, "-50 dBm"));
      CHECK(has(rowD, "BLE Sensor"));
      CHECK(!has(rowD, "Device (Nearby)"));
      CHECK(!has(rowD, "Signal Trend"));
      CHECK(!has(rowD, "TEST NETWORK"));
      CHECK(!has(rowD, "Bluetooth"));

      Snapshot bleSignal = snapshot;
      bleSignal.bleRssi = -60;
      bleSignal.bleSignalHistory[3] = -55;
      figlicious::bsp::Display sigD(240, 320);
      CHECK(drawAppScreenLive(sigD, bleSignal, snapshot, blePage) == ESP_OK);
      CHECK(!sigD.invalid);
      CHECK(sigD.fullFills == 0 && sigD.bitmaps == 0);
      CHECK(noBroadFill(sigD));
      CHECK(has(sigD, "-60 dBm"));
      CHECK(!has(sigD, "Signal Trend"));
      CHECK(!has(sigD, "Device (Nearby)"));
      CHECK(!has(sigD, "Bluetooth"));

      UiState signalsUi = blePage;
      signalsUi.bleTab = 1;
      Snapshot latest = snapshot;
      latest.bleRssi = -75;
      std::strcpy(latest.latestBle, "New Sensor");
      figlicious::bsp::Display latestD(240, 320);
      CHECK(drawAppScreenLive(latestD, latest, snapshot, signalsUi) ==
            ESP_OK);
      CHECK(!latestD.invalid);
      CHECK(latestD.fullFills == 0 && latestD.bitmaps == 0);
      CHECK(noBroadFill(latestD));
      CHECK(has(latestD, "Latest: New Sensor  -75 dBm"));
      CHECK(!has(latestD, "Signals"));
      CHECK(!has(latestD, "Bluetooth"));
    }
    {
      // Drone: one aircraft row + one changed receiver status row.
      UiState dronePage;
      dronePage.page = Page::Drone;
      Snapshot droneNext = snapshot;
      droneNext.droneItems[0].distanceMeters = 150.0f;
      droneNext.rid = 5;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenLive(d, droneNext, snapshot, dronePage) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(noBroadFill(d));
      CHECK(has(d, "150 m"));
      CHECK(has(d, "Unique Aircraft"));
      CHECK(has(d, "5"));
      CHECK(!has(d, "Aircraft (RID)"));
      CHECK(!has(d, "Receiver Status"));
      CHECK(!has(d, "Drone"));
    }
    {
      // LoRa: link rows + activity plot, and Traffic line only.
      Snapshot lo = snapshot;
      lo.loraActive = true;
      lo.loraModulePresent = true;
      std::strcpy(lo.loraModule, "SX1276");
      lo.loraLinkUp = true;
      lo.loraRssi = -80;
      lo.loraSnr = 7.5f;
      lo.loraRx[3] = 4;
      lo.loraTx[3] = 2;
      UiState loraPage;
      loraPage.page = Page::Lora;
      Snapshot loNext = lo;
      loNext.loraRssi = -79;
      loNext.loraSnr = 7.0f;
      loNext.loraRx[3] = 5;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenLive(d, loNext, lo, loraPage) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(noBroadFill(d));
      CHECK(has(d, "-79 dBm"));
      CHECK(has(d, "RSSI"));
      CHECK(has(d, "7.0 dB"));
      CHECK(has(d, "SNR"));
      CHECK(!has(d, "Module Status"));
      CHECK(!has(d, "Link"));
      CHECK(!has(d, "Activity (last 30 min)"));
      CHECK(!has(d, "SX1276"));
      CHECK(!has(d, "LoRa"));

      UiState trafficPage = loraPage;
      trafficPage.loraTab = 1;
      figlicious::bsp::Display trafficD(240, 320);
      CHECK(drawAppScreenLive(trafficD, loNext, lo, trafficPage) == ESP_OK);
      CHECK(!trafficD.invalid);
      CHECK(trafficD.fullFills == 0 && trafficD.bitmaps == 0);
      CHECK(noBroadFill(trafficD));
      CHECK(has(trafficD, "RX 5 msgs / TX 2 msgs"));
      CHECK(!has(trafficD, "Traffic"));
      CHECK(!has(trafficD, "Activity (last 30 min)"));
    }
    {
      // GPS: only changed value bands; receiver status line only.
      Snapshot gps = snapshot;
      gps.gpsEnabled = true;
      gps.gpsHasFix = true;
      gps.gpsLatitude = 40.123456;
      gps.gpsLongitude = -74.123456;
      gps.gpsAltitude = 123.4;
      gps.gpsSatellites = 9;
      gps.gpsHdop = 1.2;
      gps.gpsFixQuality = 4;
      UiState gpsPage;
      gpsPage.page = Page::Gps;
      Snapshot gpsNext = gps;
      gpsNext.gpsLatitude = 40.654321;
      gpsNext.gpsSatellites = 10;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenLive(d, gpsNext, gps, gpsPage) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(noBroadFill(d));
      CHECK(has(d, "10"));
      CHECK(has(d, "40.654321 N"));
      CHECK(!has(d, "GNSS / GPS"));
      CHECK(!has(d, "3D FIX"));
      CHECK(!has(d, "SATS"));
      CHECK(!has(d, "LAT"));

      Snapshot gpsOff = gps;
      gpsOff.gpsEnabled = false;
      figlicious::bsp::Display offD(240, 320);
      CHECK(drawAppScreenLive(offD, gpsOff, gps, gpsPage) == ESP_OK);
      CHECK(!offD.invalid);
      CHECK(offD.fullFills == 0 && offD.bitmaps == 0);
      CHECK(noBroadFill(offD));
      CHECK(has(offD, "RECEIVER: OFFLINE"));
      CHECK(!has(offD, "GNSS / GPS"));
    }
    {
      // Settings: changed category row only; opened category updates only the
      // affected field row.
      UiState settingsPage;
      settingsPage.page = Page::Settings;
      Snapshot sdOff = snapshot;
      sdOff.sdUp = false;
      figlicious::bsp::Display d(240, 320);
      CHECK(drawAppScreenLive(d, sdOff, snapshot, settingsPage) == ESP_OK);
      CHECK(!d.invalid);
      CHECK(d.fullFills == 0 && d.bitmaps == 0);
      CHECK(noBroadFill(d));
      CHECK(has(d, "No MicroSD / WiGLE CSV"));
      CHECK(has(d, "Storage & logging"));
      CHECK(!has(d, "Settings"));
      CHECK(!has(d, "Survey & scanning"));
      CHECK(!has(d, "GNSS & location"));

      UiState openSettings;
      openSettings.page = Page::Settings;
      openSettings.settingsOpen[0] = true;
      Snapshot wifiOff = snapshot;
      wifiOff.wifiEnabled = false;
      figlicious::bsp::Display openD(240, 320);
      CHECK(drawAppScreenLive(openD, wifiOff, snapshot, openSettings) ==
            ESP_OK);
      CHECK(!openD.invalid);
      CHECK(openD.fullFills == 0 && openD.bitmaps == 0);
      CHECK(noBroadFill(openD));
      CHECK(has(openD, "Passive / BLE only"));
      CHECK(has(openD, "2.4 GHz Wi-Fi"));
      CHECK(!has(openD, "Passive / Wi-Fi + BLE"));
      CHECK(!has(openD, "5 GHz Wi-Fi"));
      CHECK(!has(openD, "Bluetooth LE"));
      CHECK(!has(openD, "Settings"));
    }
    {
      // Header popover open/close on a non-Overview page only touches the
      // chevron/popover and restores the underlay inside the popover rect.
      UiState wifiPage;
      wifiPage.page = Page::Wifi;
      UiState menuUi = wifiPage;
      menuUi.headerMenuOpen = true;
      figlicious::bsp::Display openD(240, 320);
      CHECK(drawAppScreenHeaderUpdate(openD, snapshot, menuUi,
                                      kHeaderDirtyChevron |
                                          kHeaderDirtyPopover) == ESP_OK);
      CHECK(!openD.invalid);
      CHECK(openD.fullFills == 0 && openD.bitmaps == 0);
      CHECK(noBroadFill(openD));
      CHECK(has(openD, "Wi-Fi"));
      CHECK(has(openD, "BLE"));
      CHECK(has(openD, "LoRa"));
      CHECK(!has(openD, "Scanning"));
      CHECK(!has(openD, "TEST NETWORK"));
      for (const auto& f : openD.fills) {
        const bool inHeader = f.y + f.h <= layout.header.h;
        const Rect pop = layout.headerPopover();
        const bool inPop = f.x >= pop.x && f.y >= pop.y &&
                           f.x + f.w <= pop.x + pop.w &&
                           f.y + f.h <= pop.y + pop.h;
        CHECK(inHeader || inPop);
      }

      figlicious::bsp::Display closeD(240, 320);
      CHECK(drawAppScreenHeaderUpdate(closeD, snapshot, wifiPage,
                                      kHeaderDirtyChevron |
                                          kHeaderDirtyPopover) == ESP_OK);
      CHECK(!closeD.invalid);
      CHECK(closeD.fullFills == 0 && closeD.bitmaps == 0);
      CHECK(noBroadFill(closeD));
      for (const auto& f : closeD.fills) {
        const bool inHeader = f.y + f.h <= layout.header.h;
        const Rect pop = layout.headerPopover();
        const bool inPop = f.x >= pop.x && f.y >= pop.y &&
                           f.x + f.w <= pop.x + pop.w &&
                           f.y + f.h <= pop.y + pop.h;
        CHECK(inHeader || inPop);
      }
      CHECK(has(closeD, "Scanning"));
      CHECK(!has(closeD, "TEST NETWORK"));
    }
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
