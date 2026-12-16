// Board descriptions for the ESP32-2432S028 "Cheap Yellow Display" family.
//
// The core library intentionally contains no pin numbers. This file is the
// firmware-side board support package: it records the published CYD wiring so
// drivers never collide on shared SPI lines.
//
// Sources (community/vendor documentation, not the FIGlicious slices):
//   * ESP32-2432S028R schematic and CYD pinout references:
//     ILI9341 on HSPI, XPT2046 resistive touch, microSD on VSPI.
//   * "CYD2USB" revision (micro-USB + USB-C): ST7789 panel, colors inverted,
//     backlight still GPIO21.
//   * ESP32-2432S028C (USB-C, capacitive): ST7789, backlight GPIO27,
//     CST820 capacitive touch. Touch is declared but not driven yet.
//
// All three variants share the same display controller wiring and the same
// resistive-touch wiring. Only the panel controller, color inversion, and
// backlight/touch strategy differ.
#pragma once

#include <cstddef>
#include <cstdint>

namespace figlicious::board {

#ifndef FIGLICIOUS_CYD_INVERT_COLORS
#define FIGLICIOUS_CYD_INVERT_COLORS 1
#endif

inline constexpr int kNoPin = -1;

enum class BoardVariant : std::uint8_t {
  Esp32_2432S028R,       // classic CYD, micro-USB, ILI9341, XPT2046
  Esp32_2432S028DualUsb, // "CYD2USB", micro-USB + USB-C, ST7789, XPT2046
  Esp32_2432S028C,       // USB-C capacitive, ST7789, CST820 (not driven yet)
};

enum class PanelController : std::uint8_t {
  Ili9341,
  St7789,
};

enum class TouchController : std::uint8_t {
  Xpt2046,
  Cst820,
  None,
};

struct SpiPins {
  int sck{kNoPin};
  int mosi{kNoPin};
  int miso{kNoPin};
};

struct DisplayPins {
  SpiPins spi{};
  int cs{kNoPin};
  int dc{kNoPin};
  int rst{kNoPin}; // -1 means the panel reset is tied to the board EN.
  int backlight{kNoPin};
  std::uint16_t nativeWidth{240};
  std::uint16_t nativeHeight{320};
  PanelController controller{PanelController::Ili9341};
  bool invertColors{false};
  std::uint8_t defaultRotation{1}; // landscape, 320x240
};

struct TouchPins {
  SpiPins spi{};
  int cs{kNoPin};
  int irq{kNoPin};
  TouchController controller{TouchController::Xpt2046};
  // Raw 12-bit bounds used for the on-screen crosshair. These are deliberately
  // caller-tunable; every CYD panel has slightly different touch resistance.
  std::uint16_t rawMin{200};
  std::uint16_t rawMax{3900};
  bool swapXY{true};
  bool invertX{false};
  bool invertY{false};
};

struct SdPins {
  SpiPins spi{};
  int cs{kNoPin};
};

struct RgbLedPins {
  int red{kNoPin};
  int green{kNoPin};
  int blue{kNoPin};
  bool activeLow{true};
};

struct BoardProfile {
  const char* id;
  const char* name;
  BoardVariant variant;
  DisplayPins display;
  TouchPins touch;
  SdPins sd;
  RgbLedPins rgb;
  int ldrAdcGpio{kNoPin};
  int bootButtonGpio{kNoPin};
  int speakerGpio{kNoPin};
  std::uint32_t flashBytes{4u * 1024u * 1024u};
  bool hasPsram{false};
};

// Classic ESP32-2432S028R: single micro-USB, ILI9341, XPT2046.
inline constexpr BoardProfile kEsp32_2432S028R{
    "esp32-2432s028r",
    "ESP32-2432S028R (classic CYD)",
    BoardVariant::Esp32_2432S028R,
    DisplayPins{
        SpiPins{14, 13, 12},
        15, // CS
        2,  // DC
        kNoPin, // RST tied to EN
        21, // backlight
        240,
        320,
        PanelController::Ili9341,
        false,
        1,
    },
    TouchPins{
        SpiPins{25, 32, 39},
        33, // CS
        36, // IRQ
        TouchController::Xpt2046,
        200,
        3900,
        true,
        false,
        false,
    },
    SdPins{SpiPins{18, 23, 19}, 5},
    RgbLedPins{4, 16, 17, true},
    34, // LDR, ADC1 channel 6
    0,  // BOOT button
    26, // speaker
};

// CYD2USB (the reported board): micro-USB + USB-C, ST7789 with inverted
// colors, otherwise identical wiring to the classic board. This profile is
// mounted portrait; rotating it 90 degrees counter-clockwise also swaps the
// touch axes, so the saved calibration must be retaken.
inline constexpr BoardProfile kEsp32_2432S028DualUsb{
    "esp32-2432s028-dualusb",
    "ESP32-2432S028 CYD2USB (ST7789)",
    BoardVariant::Esp32_2432S028DualUsb,
    DisplayPins{
        SpiPins{14, 13, 12},
        15,
        2,
        kNoPin,
        21,
        240,
        320,
        PanelController::St7789,
        FIGLICIOUS_CYD_INVERT_COLORS != 0,
        0,
    },
    TouchPins{
        SpiPins{25, 32, 39},
        33,
        36,
        TouchController::Xpt2046,
        200,
        3900,
        false,
        false,
        false,
    },
    SdPins{SpiPins{18, 23, 19}, 5},
    RgbLedPins{4, 16, 17, true},
    34,
    0,
    26,
};

// ESP32-2432S028C: USB-C, ST7789, CST820 capacitive touch, backlight GPIO27.
// The display and SD paths are supported; the capacitive touch controller is
// declared so the BSP can report "unsupported" instead of silently failing.
inline constexpr BoardProfile kEsp32_2432S028C{
    "esp32-2432s028c",
    "ESP32-2432S028C (capacitive)",
    BoardVariant::Esp32_2432S028C,
    DisplayPins{
        SpiPins{14, 13, 12},
        15,
        2,
        kNoPin,
        27,
        240,
        320,
        PanelController::St7789,
        true,
        1,
    },
    TouchPins{
        SpiPins{32, 33, kNoPin}, // CST820 I2C SCL/SDA
        kNoPin,
        21, // CST820 INT
        TouchController::Cst820,
        0,
        0,
        false,
        false,
        false,
    },
    SdPins{SpiPins{18, 23, 19}, 5},
    RgbLedPins{4, 16, 17, true},
    34,
    0,
    26,
};

#ifndef FIGLICIOUS_CYD_VARIANT
#define FIGLICIOUS_CYD_VARIANT 2
#endif

inline constexpr const BoardProfile& activeBoard() {
#if FIGLICIOUS_CYD_VARIANT == 1
  return kEsp32_2432S028R;
#elif FIGLICIOUS_CYD_VARIANT == 2
  return kEsp32_2432S028DualUsb;
#elif FIGLICIOUS_CYD_VARIANT == 3
  return kEsp32_2432S028C;
#else
#error "FIGLICIOUS_CYD_VARIANT must be 1 (S028R), 2 (CYD2USB), or 3 (S028C)"
#endif
}

inline const char* panelName(PanelController controller) {
  switch (controller) {
    case PanelController::Ili9341:
      return "ILI9341";
    case PanelController::St7789:
      return "ST7789";
  }
  return "UNKNOWN";
}

inline const char* touchName(TouchController controller) {
  switch (controller) {
    case TouchController::Xpt2046:
      return "XPT2046";
    case TouchController::Cst820:
      return "CST820";
    case TouchController::None:
      return "NONE";
  }
  return "UNKNOWN";
}

// Returns nullptr when the profile is internally consistent, otherwise a
// static error string. This catches duplicate GPIO assignments before a driver
// claims a pin that another peripheral already owns.
inline const char* validateBoard(const BoardProfile& b) {
  int pins[32];
  std::size_t count = 0;
  auto add = [&](int pin) {
    if (pin >= 0 && count < sizeof(pins) / sizeof(pins[0])) {
      pins[count++] = pin;
    }
  };

  add(b.display.spi.sck);
  add(b.display.spi.mosi);
  add(b.display.spi.miso);
  add(b.display.cs);
  add(b.display.dc);
  add(b.display.rst);
  add(b.display.backlight);

  if (b.touch.controller == TouchController::Xpt2046) {
    add(b.touch.spi.sck);
    add(b.touch.spi.mosi);
    add(b.touch.spi.miso);
    add(b.touch.cs);
    add(b.touch.irq);
  } else if (b.touch.controller == TouchController::Cst820) {
    add(b.touch.spi.sck);
    add(b.touch.spi.mosi);
    add(b.touch.irq);
  }

  add(b.sd.spi.sck);
  add(b.sd.spi.mosi);
  add(b.sd.spi.miso);
  add(b.sd.cs);
  add(b.rgb.red);
  add(b.rgb.green);
  add(b.rgb.blue);
  add(b.ldrAdcGpio);
  add(b.bootButtonGpio);
  add(b.speakerGpio);

  for (std::size_t i = 0; i < count; ++i) {
    for (std::size_t j = i + 1; j < count; ++j) {
      if (pins[i] == pins[j]) {
        return "duplicate GPIO assignment in board profile";
      }
    }
  }

  // GPIO 34/35/36/39 are input-only on the ESP32. Catch output assignments
  // (MISO/IRQ/LDR are intentionally excluded).
  const int inputOnly[] = {34, 35, 36, 39};
  auto isInputOnly = [&](int pin) {
    for (const int candidate : inputOnly) {
      if (pin == candidate) {
        return true;
      }
    }
    return false;
  };
  auto checkOutput = [&](int pin) {
    return pin >= 0 && isInputOnly(pin);
  };
  if (checkOutput(b.display.spi.sck) || checkOutput(b.display.spi.mosi) ||
      checkOutput(b.display.cs) || checkOutput(b.display.dc) ||
      checkOutput(b.display.rst) || checkOutput(b.display.backlight) ||
      checkOutput(b.touch.spi.sck) || checkOutput(b.touch.spi.mosi) ||
      checkOutput(b.touch.cs) || checkOutput(b.sd.spi.sck) ||
      checkOutput(b.sd.spi.mosi) || checkOutput(b.sd.cs) ||
      checkOutput(b.rgb.red) || checkOutput(b.rgb.green) ||
      checkOutput(b.rgb.blue) || checkOutput(b.speakerGpio)) {
    return "output assigned to an ESP32 input-only GPIO (34/35/36/39)";
  }

  return nullptr;
}

}  // namespace figlicious::board
