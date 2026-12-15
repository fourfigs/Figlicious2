// Bit-banged XPT2046 resistive touch driver for the CYD.
//
// The CYD wires the touch controller to GPIO25/32/39/33/36, which does not
// match the display's HSPI pins. ESP32 has only two general-purpose SPI
// controllers, so the display owns SPI2, the SD card owns SPI3, and touch is
// clocked in software. This is the same trade-off used by the CYD ecosystem.
#pragma once

#include <cstdint>

#include "board/board_profile.hpp"
#include "bsp/touch_map.hpp"
#include "esp_err.h"

namespace figlicious::bsp {

class Touch {
 public:
  struct Sample {
    bool pressed{false};
    std::uint16_t rawX{0};
    std::uint16_t rawY{0};
  };

  esp_err_t init(const board::TouchPins& pins);
  Sample read();
  bool ready() const { return ready_; }
  const char* controllerName() const;
  bool mapToScreen(const Sample& sample, int width, int height, int* x,
                   int* y) const;
  void setCalibration(const TouchCalibration& calibration) { calibration_ = calibration; }
  TouchCalibration calibration() const { return calibration_; }

 private:
  std::uint16_t transfer(std::uint8_t command);

  board::TouchPins pins_{};
  bool ready_{false};
  TouchCalibration calibration_{};
};

}  // namespace figlicious::bsp
