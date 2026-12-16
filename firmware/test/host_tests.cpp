// Host-side tests for the parts of the CYD BSP that do not touch hardware:
// board-profile validation, RGB565 byte order, touch calibration math, and the
// embedded font. Build and run with firmware/test/run_host_tests.sh.
#include <cstdio>
#include <cstring>
#include <algorithm>

#include "board/board_profile.hpp"
#include "app/ble_fields.hpp"
#include "core/wifi/GoodKarma.h"
#include "bsp/color.hpp"
#include "bsp/display.hpp"
#include "bsp/touch_map.hpp"
#include "ui/app_screen.hpp"
#include "ui/font8x8.hpp"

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
  snapshot.deviceRecords = 15;
  snapshot.uptimeSeconds = 3725;
  snapshot.heap = 180000;
  snapshot.stack = 4096;
  std::strcpy(snapshot.latestWifi, "A long network name to truncate");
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

  for (const auto& size : sizes) {
    const ScreenLayout layout(size[0], size[1]);
    const int u = layout.unit;
    CHECK(layout.tab(0).y == layout.footer.y);
    CHECK(layout.tab(4).x + layout.tab(4).w == layout.width);

    // Persistent five-tab footer works on every page, including GoodKarma.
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

    // Map filters and scrolling clamp.
    {
      UiState ui;
      ui.page = Page::Map;
      constexpr Action filters[] = {Action::MapFilterAll, Action::MapFilterWifi,
                                    Action::MapFilterBle, Action::MapFilterOpen};
      for (int i = 0; i < 4; ++i) {
        const auto chip = layout.mapFilterChip(i);
        CHECK(actionAt(layout, ui, snapshot, chip.x + chip.w / 2,
                       chip.y + chip.h / 2) == filters[i]);
      }
      CHECK(maxScroll(layout, ui, snapshot) > 0);
      ui.scroll[static_cast<int>(Page::Map)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Map)] == maxScroll(layout, ui, snapshot));
      ui.scroll[static_cast<int>(Page::Map)] = -50;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Map)] == 0);
    }

    // Device filters, paging, and row hit testing.
    {
      UiState ui;
      ui.page = Page::Devices;
      constexpr Action filters[] = {Action::DeviceFilterAll,
                                    Action::DeviceFilterWifi,
                                    Action::DeviceFilterBle};
      for (int i = 0; i < 3; ++i) {
        const auto chip = layout.deviceFilterChip(i);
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
    }

    // Logs export control scrolls with content and respects SD availability.
    {
      UiState ui;
      ui.page = Page::Logs;
      ui.scroll[static_cast<int>(Page::Logs)] =
          static_cast<std::int16_t>(maxScroll(layout, ui, snapshot));
      const int exportY = layout.content.y - ui.scroll[static_cast<int>(Page::Logs)] +
                          (46 + 4 + 32 + 4 + 32 + 4 + 15) * u;
      CHECK(actionAt(layout, ui, snapshot, layout.content.x + 20, exportY) ==
            Action::Export);
      Snapshot noSd = snapshot;
      noSd.sdUp = false;
      CHECK(actionAt(layout, ui, noSd, layout.content.x + 20, exportY) ==
            Action::None);
    }

    // Settings: fixed Good Karma entry, 13 collapsed categories, nested APIs,
    // and interactive field rows.
    {
      UiState ui;
      ui.page = Page::Settings;
      const Rect karmaEntry = layout.settingsKarmaEntry();
      CHECK(actionAt(layout, ui, snapshot, karmaEntry.x + 5,
                     karmaEntry.y + karmaEntry.h / 2) == Action::GoodKarma);
      const Rect scrollArea = layout.settingsScrollArea();
      CHECK(scrollArea.y > layout.content.y);
      CHECK(settingsCategoryAt(layout, ui, snapshot, scrollArea.y + 5 * u) == 0);
      CHECK(settingsCategoryAt(layout, ui, snapshot, layout.content.y) == -1);
      CHECK(maxScroll(layout, ui, snapshot) > 0);
      ui.scroll[static_cast<int>(Page::Settings)] = 30000;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Settings)] ==
            maxScroll(layout, ui, snapshot));
      ui.scroll[static_cast<int>(Page::Settings)] = -10;
      clampScroll(layout, ui, snapshot);
      CHECK(ui.scroll[static_cast<int>(Page::Settings)] == 0);

      UiState openUi;
      openUi.page = Page::Settings;
      openUi.settingsOpen[0] = true;
      const int wifiRowY = scrollArea.y + (20 + 9) * u;
      CHECK(actionAt(layout, openUi, snapshot, layout.content.x + 10, wifiRowY) ==
            Action::ToggleWifi);
      CHECK(settingsCategoryAt(layout, openUi, snapshot, scrollArea.y + 5 * u) == 0);
      CHECK(actionAt(layout, openUi, snapshot, layout.content.x + 10,
                     scrollArea.y + 5 * u) == Action::SettingsCategory);

      // Nested WiGLE / WDGWars / Wardrift inside API integrations.
      UiState apiUi;
      apiUi.page = Page::Settings;
      apiUi.settingsOpen[3] = true;
      apiUi.scroll[static_cast<int>(Page::Settings)] =
          static_cast<std::int16_t>(100 * u);
      const int api0Y = scrollArea.y + 31 * u;
      CHECK(settingsApiAt(layout, apiUi, snapshot, api0Y) == 0);
      CHECK(actionAt(layout, apiUi, snapshot, layout.content.x + 20, api0Y) ==
            Action::SettingsApiToggle);
      apiUi.apiOpen[0] = true;
      CHECK(settingsApiAt(layout, apiUi, snapshot, scrollArea.y + 81 * u) == 1);
      CHECK(actionAt(layout, apiUi, snapshot, layout.content.x + 20,
                     scrollArea.y + 81 * u) == Action::SettingsApiToggle);

      // Theme and calibration actions are reachable in expanded categories.
      UiState displayUi;
      displayUi.page = Page::Settings;
      displayUi.settingsOpen[5] = true;
      displayUi.scroll[static_cast<int>(Page::Settings)] =
          static_cast<std::int16_t>(100 * u);
      CHECK(actionAt(layout, displayUi, snapshot, layout.content.x + 10,
                     scrollArea.y + 39 * u) == Action::ToggleTheme);

      UiState hardwareUi;
      hardwareUi.page = Page::Settings;
      hardwareUi.settingsOpen[9] = true;
      hardwareUi.scroll[static_cast<int>(Page::Settings)] =
          static_cast<std::int16_t>(200 * u);
      CHECK(actionAt(layout, hardwareUi, snapshot, layout.content.x + 10,
                     scrollArea.y + 63 * u) == Action::Calibrate);

      // Restart confirmation intercepts all taps.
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
    }

    // GoodKarma sub-page rows and buttons.
    {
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
    }

    // Every page renders without straying outside the panel.
    for (const auto page : pages) {
      UiState ui;
      ui.page = page;
      figlicious::bsp::Display display(size[0], size[1]);
      CHECK(drawAppScreen(display, snapshot, ui) == ESP_OK);
      CHECK(!display.invalid);
      CHECK(display.bitmaps == 1);
      CHECK(display.bitmapHasDetail);
      CHECK(!display.texts.empty());
      const auto hasText = [&display](const char* text) {
        return std::find(display.texts.begin(), display.texts.end(), text) !=
               display.texts.end();
      };
      if (page == Page::Overview) {
        CHECK(hasText("WI-FI APs"));
        CHECK(hasText("BLE DEVICES"));
      }
      if (page == Page::Map) CHECK(hasText("DEMO"));
      if (page == Page::Devices) {
        CHECK(hasText("TEST NETWORK"));
        CHECK(hasText("-55"));
      }
      if (page == Page::Logs) {
        CHECK(hasText("SESSION  boot-session"));
        UiState scrolled;
        scrolled.page = Page::Logs;
        scrolled.scroll[static_cast<int>(Page::Logs)] =
            static_cast<std::int16_t>(maxScroll(layout, scrolled, snapshot));
        figlicious::bsp::Display exportDisplay(size[0], size[1]);
        CHECK(drawAppScreen(exportDisplay, snapshot, scrolled) == ESP_OK);
        CHECK(std::find(exportDisplay.texts.begin(), exportDisplay.texts.end(),
                        "EXPORT WiGLE CSV") != exportDisplay.texts.end());
      }
      if (page == Page::Settings) {
        CHECK(hasText("GOOD KARMA >"));
        CHECK(hasText("Survey & scan"));
      }
      if (page == Page::GoodKarma) {
        CHECK(hasText("GOOD KARMA"));
        CHECK(hasText("IDLE 0"));
        CHECK(hasText("NO PROBES"));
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

    // Restart modal renders as a full-screen confirmation.
    UiState confirmUi;
    confirmUi.page = Page::Settings;
    confirmUi.confirmRestart = true;
    figlicious::bsp::Display confirmDisplay(size[0], size[1]);
    CHECK(drawAppScreen(confirmDisplay, snapshot, confirmUi) == ESP_OK);
    CHECK(!confirmDisplay.invalid);
    CHECK(std::find(confirmDisplay.texts.begin(), confirmDisplay.texts.end(),
                    "RESTART DEVICE?") != confirmDisplay.texts.end());
  }

  // Device list row paging and empty-state behaviour.
  {
    Snapshot empty;
    UiState ui;
    ui.page = Page::Devices;
    figlicious::bsp::Display display(240, 320);
    CHECK(drawAppScreen(display, empty, ui) == ESP_OK);
    CHECK(std::find(display.texts.begin(), display.texts.end(), "NO DEVICES YET") !=
          display.texts.end());
    CHECK(actionAt(ScreenLayout(240, 320), ui, empty, 10,
                   ScreenLayout(240, 320).deviceListRow(0).y + 5) == Action::None);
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
