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
#define FIGLICIOUS_CYD_INVERT_COLORS 0
#endif

inline constexpr int kNoPin = -1;

static inline bool isInputOnlyGpio(int gpio) {
  return gpio >= 34 && gpio <= 39;
}

enum class BoardVariant : std::uint8_t {
  Esp32_2432S028R,        // classic CYD, micro-USB, ILI9341, XPT2046
  Esp32_2432S028DualUsb,  // "CYD2USB", micro-USB + USB-C, ST7789, XPT2046
  Esp32_2432S028C,        // USB-C capacitive, ST7789, CST820 (not driven yet)
  Esp32c5Pancake,         // C5Lab Pancake, ESP32-C5, dedicated UART1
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
  // GNSS UART configuration (board-specific)
  int gnssRxGpio{kNoPin};      // RX from GNSS TX
  int gnssTxGpio{kNoPin};      // TX to GNSS RX (kNoPin if RX-only)
  bool gnssUsesConsoleUart{false}; // true for CYD2USB (UART0 handoff)
};

// Classic ESP32-2432S028R: single micro-USB, ILI9341, XPT2046.
// GNSS: UART0 RX-only on GPIO1 — requires console handoff.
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
    4u * 1024u * 1024u, // flashBytes
    false, // hasPsram
    1,   // gnssRxGpio: GPIO1 (UART0 RX)
    kNoPin, // gnssTxGpio: RX-only
    true,  // gnssUsesConsoleUart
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
        false, // swapXY
        true,  // invertX — this panel's glass X axis runs right-to-left at
               // rotation 0; without it touches mirror horizontally
        false, // invertY
    },
    SdPins{SpiPins{18, 23, 19}, 5},
    RgbLedPins{4, 16, 17, true},
    34,
    0,
    26,
    4u * 1024u * 1024u, // flashBytes
    false, // hasPsram
    1,       // gnssRxGpio: GPIO1 (UART0 RX)
    kNoPin,  // gnssTxGpio: RX-only
    true,    // gnssUsesConsoleUart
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
    4u * 1024u * 1024u, // flashBytes
    false, // hasPsram
    1,       // gnssRxGpio: GPIO1 (UART0 RX)
    kNoPin,  // gnssTxGpio: RX-only
    true,    // gnssUsesConsoleUart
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

  // ADD: Exemption for touch IRQ pin
  auto isExemptInputPin = [&](int pin) {
    return pin == b.touch.irq;  // XPT2046 IRQ on GPIO 34-39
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
  add(b.gnssRxGpio);
  add(b.gnssTxGpio);

  for (std::size_t i = 0; i < count; ++i) {
    for (std::size_t j = i + 1; j < count; ++j) {
      if (pins[i] == pins[j]) {
        return "duplicate GPIO assignment in board profile";
      }
    }
  }

  // GPIO 34/35/36/39 are input-only on the ESP32. Catch output assignments
  // (touch.irq is exempt - it's an input-only IRQ pin).
  int outputPins[] = {
    b.display.spi.sck, b.display.spi.mosi, b.display.cs, b.display.dc,
    b.display.rst, b.display.backlight,
    b.touch.spi.sck, b.touch.spi.mosi, b.touch.cs,
    b.sd.spi.sck, b.sd.spi.mosi, b.sd.cs,
    b.rgb.red, b.rgb.green, b.rgb.blue, b.speakerGpio
  };
  for (int p : outputPins) {
    if (p >= 0 && isInputOnlyGpio(p) && !isExemptInputPin(p)) {
      return "output assigned to an ESP32 input-only GPIO (34/35/36/39)";
    }
  }

  return nullptr;
}

}  // namespace figlicious::board
