// Discrete active-low RGB LED on the CYD back (GPIO4/16/17).
#pragma once

#include <cstdint>

#include "board/board_profile.hpp"
#include "driver/ledc.h"
#include "esp_err.h"

namespace figlicious::bsp {

class RgbLed {
 public:
  esp_err_t init(const board::RgbLedPins& pins);
  esp_err_t set(std::uint8_t red, std::uint8_t green, std::uint8_t blue);
  esp_err_t off() { return set(0, 0, 0); }
  bool ready() const { return initialized_; }

 private:
  esp_err_t setChannel(ledc_channel_t channel, std::uint8_t value);

  board::RgbLedPins pins_{};
  ledc_timer_t timer_{LEDC_TIMER_1};
  ledc_channel_t channels_[3]{LEDC_CHANNEL_1, LEDC_CHANNEL_2, LEDC_CHANNEL_3};
  bool initialized_{false};
};

}  // namespace figlicious::bsp
