// Backlight control for the CYD panel (LEDC PWM on the board's BL GPIO).
#pragma once

#include <cstdint>

#include "driver/ledc.h"
#include "esp_err.h"

namespace figlicious::bsp {

class Backlight {
 public:
  esp_err_t init(int gpio, bool activeHigh = true);
  esp_err_t setDuty(std::uint8_t duty);
  esp_err_t setPercent(std::uint8_t percent);
  esp_err_t off() { return setDuty(0); }
  esp_err_t on() { return setDuty(255); }
  bool ready() const { return gpio_ >= 0; }
  int gpio() const { return gpio_; }
  std::uint8_t percent() const { return percent_; }

 private:
  int gpio_{-1};
  ledc_channel_t channel_{LEDC_CHANNEL_0};
  ledc_timer_t timer_{LEDC_TIMER_0};
  bool activeHigh_{true};
  std::uint8_t percent_{0};
};

}  // namespace figlicious::bsp
