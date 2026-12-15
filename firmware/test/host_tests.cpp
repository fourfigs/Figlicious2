// Host-side tests for the parts of the CYD BSP that do not touch hardware:
// board-profile validation, RGB565 byte order, touch calibration math, and the
// embedded font. Build and run with firmware/test/run_host_tests.sh.
#include <cstdio>
#include <cstring>
#include <algorithm>

#include "board/board_profile.hpp"
#include "app/ble_fields.hpp"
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

void testResponsiveScreen() {
  using namespace figlicious::ui;
  constexpr int sizes[][2] = {{320, 240}, {240, 320}, {240, 240}, {640, 480}};
  constexpr Page pages[] = {Page::Home, Page::Wifi, Page::Ble,
                            Page::Settings, Page::Tracker, Page::GoodKarma};
  constexpr Action tabs[] = {Action::Home, Action::Wifi, Action::Ble,
                             Action::Settings, Action::Tracker};
  constexpr Action settings[] = {Action::ToggleWifi, Action::ToggleBle,
                                 Action::ToggleActive, Action::Export, Action::Calibrate};
  Snapshot snapshot;
  std::strcpy(snapshot.latestWifi, "A long network name to truncate");
  snapshot.wifiUp = true;
  for (const auto& size : sizes) {
    const ScreenLayout layout(size[0], size[1]);
    for (int i = 0; i < 4; ++i) {
      const auto tab = layout.tab(i);
      CHECK(actionAt(layout, Page::Home, tab.x + tab.w / 2, tab.y + tab.h / 2) == tabs[i]);
      const auto row = layout.row(i, 6);
      CHECK(actionAt(layout, Page::Settings, row.x + row.w / 2, row.y + row.h / 2) == settings[i]);
    }
    const auto trackerTab = layout.tab(4);
    CHECK(actionAt(layout, Page::Home, trackerTab.x + trackerTab.w / 2,
                   trackerTab.y + trackerTab.h / 2) == Action::Tracker);
    const auto button = layout.row(3, 4);
    const auto karmaButton = layout.wifiButton(2);
    CHECK(actionAt(layout, Page::Wifi, karmaButton.x + karmaButton.w / 2,
                   karmaButton.y + karmaButton.h / 2) == Action::GoodKarma);
    const auto firstWifi = layout.row(1, 4);
    CHECK(actionAt(layout, Page::Wifi, firstWifi.x + 5, firstWifi.y + firstWifi.h / 2) == Action::WifiFirst);
    const auto secondWifi = layout.row(2, 4);
    CHECK(actionAt(layout, Page::Wifi, secondWifi.x + 5, secondWifi.y + secondWifi.h / 2) == Action::WifiSecond);
    const auto activeRow = layout.row(2, 6);
    CHECK(actionAt(layout, Page::Settings, activeRow.x + 5, activeRow.y + activeRow.h / 2) == Action::ToggleActive);
    CHECK(actionAt(layout, Page::GoodKarma, button.x + button.w / 2, button.y + button.h / 2) == Action::Wifi);
    CHECK(actionAt(layout, Page::Home, 0, size[1] - 1) == Action::None);
    for (const auto page : pages) {
      figlicious::bsp::Display display(size[0], size[1]);
      CHECK(drawAppScreen(display, snapshot, page) == ESP_OK);
      CHECK(!display.invalid);
      CHECK(display.bitmaps == (page == Page::Tracker ? 2 : 1));
      CHECK(display.bitmapHasDetail);
      CHECK(!display.texts.empty());
      const auto hasText = [&display](const char* text) {
        return std::find(display.texts.begin(), display.texts.end(), text) != display.texts.end();
      };
      if (page == Page::Wifi) CHECK(hasText("KARMA"));
      if (page == Page::Settings) {
        CHECK(hasText("EXPORT CSV"));
        CHECK(hasText("CALIBRATE >"));
      }
      if (page == Page::GoodKarma) {
        CHECK(hasText("PLACEHOLDER"));
        CHECK(hasText("SCANNING"));
      }
      if (page == Page::Tracker) {
        CHECK(hasText("NO REAL DIRECTION"));
        CHECK(hasText("NO SIGNAL"));
      }
      const int fills = display.fullFills;
      CHECK(drawAppScreen(display, snapshot, page, false) == ESP_OK);
      CHECK(display.fullFills == fills);
      figlicious::bsp::Display splash(size[0], size[1]);
      CHECK(drawSplash(splash) == ESP_OK);
      CHECK(!splash.invalid);
      CHECK(splash.bitmaps == 1);
      CHECK(splash.bitmapHasDetail);
    }
  }
  const ScreenLayout tooSmall(200, 200);
  CHECK(actionAt(tooSmall, Page::Home, 20, 30) == Action::None);
  figlicious::bsp::Display failing(320, 240);
  failing.fail = true;
  CHECK(drawAppScreen(failing, snapshot, Page::Home) == ESP_FAIL);
  figlicious::bsp::Display failingBitmap(320, 240);
  failingBitmap.failBitmap = true;
  CHECK(drawSplash(failingBitmap) == ESP_FAIL);
  CHECK(drawAppScreen(failingBitmap, snapshot, Page::Home) == ESP_FAIL);
  CHECK(signalLength(-110, 44) == 0);
  CHECK(signalLength(-100, 44) == 0);
  CHECK(signalLength(-65, 44) == 22);
  CHECK(signalLength(-30, 44) == 44);
  CHECK(signalLength(0, 44) == 44);
  Snapshot observed;
  observed.hasWifiSignal = true;
  observed.hasBleSignal = true;
  observed.wifiRssi = -42;
  observed.bleRssi = -83;
  figlicious::bsp::Display tracker(320, 240);
  CHECK(drawAppScreen(tracker, observed, Page::Tracker) == ESP_OK);
  CHECK(std::find(tracker.texts.begin(), tracker.texts.end(), "-42 dBm") != tracker.texts.end());
  CHECK(std::find(tracker.texts.begin(), tracker.texts.end(), "-83 dBm") != tracker.texts.end());
  Snapshot list;
  std::strcpy(list.wifiItems[0].ssid, "TEST NETWORK");
  std::strcpy(list.wifiItems[0].bssid, "01:02:03:04:05:06");
  list.wifiItems[0].hidden = true;
  figlicious::bsp::Display wifi(320, 240);
  CHECK(drawAppScreen(wifi, list, Page::Wifi) == ESP_OK);
  CHECK(std::find(wifi.texts.begin(), wifi.texts.end(), "TEST NETWORK") != wifi.texts.end());
  CHECK(std::find(wifi.texts.begin(), wifi.texts.end(), "01:02:03:04:05:06") != wifi.texts.end());
  CHECK(std::find(wifi.texts.begin(), wifi.texts.end(), "[X]") != wifi.texts.end());
}

}  // namespace

int main() {
  testProfiles();
  testColorSwap();
  testTouchMapping();
  testFont();
  testBleFields();
  testResponsiveScreen();

  if (failures != 0) {
    std::fprintf(stderr, "%d CYD host test(s) failed\n", failures);
    return 1;
  }
  std::printf("CYD host tests passed\n");
  return 0;
}
