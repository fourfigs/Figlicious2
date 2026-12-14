// On-board LDR on the CYD (GPIO34, ADC1 channel 6).
#pragma once

#include <cstdint>

#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"

namespace figlicious::bsp {

class Ldr {
 public:
  esp_err_t init(int gpio);
  esp_err_t readRaw(std::uint16_t* raw);
  esp_err_t readMillivolts(std::uint16_t* millivolts);
  bool ready() const { return unit_ != nullptr; }
  int gpio() const { return gpio_; }

 private:
  adc_oneshot_unit_handle_t unit_{nullptr};
  adc_channel_t channel_{ADC_CHANNEL_6};
  int gpio_{-1};
};

}  // namespace figlicious::bsp
