// Host-side tests for the parts of the CYD BSP that do not touch hardware:
// board-profile validation, RGB565 byte order, touch calibration math, and the
// embedded font. Build and run with firmware/test/run_host_tests.sh.
#include <cstdio>
#include <cstring>

#include "board/board_profile.hpp"
#include "bsp/color.hpp"
#include "bsp/touch_map.hpp"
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

}  // namespace

int main() {
  testProfiles();
  testColorSwap();
  testTouchMapping();
  testFont();

  if (failures != 0) {
    std::fprintf(stderr, "%d CYD host test(s) failed\n", failures);
    return 1;
  }
  std::printf("CYD host tests passed\n");
  return 0;
}
