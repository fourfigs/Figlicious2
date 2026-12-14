#include "bsp/ldr.hpp"

#include "esp_log.h"

namespace figlicious::bsp {
namespace {

constexpr const char* kTag = "CYD-LDR";

bool channelForGpio(int gpio, adc_channel_t* channel) {
  switch (gpio) {
    case 36: *channel = ADC_CHANNEL_0; return true;
    case 37: *channel = ADC_CHANNEL_1; return true;
    case 38: *channel = ADC_CHANNEL_2; return true;
    case 39: *channel = ADC_CHANNEL_3; return true;
    case 32: *channel = ADC_CHANNEL_4; return true;
    case 33: *channel = ADC_CHANNEL_5; return true;
    case 34: *channel = ADC_CHANNEL_6; return true;
    case 35: *channel = ADC_CHANNEL_7; return true;
    default: return false;
  }
}

}  // namespace

esp_err_t Ldr::init(int gpio) {
  if (!channelForGpio(gpio, &channel_)) {
    ESP_LOGE(kTag, "GPIO%d is not an ADC1 pin", gpio);
    return ESP_ERR_INVALID_ARG;
  }
  gpio_ = gpio;

  adc_oneshot_unit_init_cfg_t unit_config = {};
  unit_config.unit_id = ADC_UNIT_1;
  unit_config.ulp_mode = ADC_ULP_MODE_DISABLE;
  esp_err_t err = adc_oneshot_new_unit(&unit_config, &unit_);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "adc_oneshot_new_unit failed: %s", esp_err_to_name(err));
    return err;
  }

  adc_oneshot_chan_cfg_t channel_config = {};
  channel_config.atten = ADC_ATTEN_DB_12;
  channel_config.bitwidth = ADC_BITWIDTH_12;
  err = adc_oneshot_config_channel(unit_, channel_, &channel_config);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "adc_oneshot_config_channel failed: %s",
             esp_err_to_name(err));
    adc_oneshot_del_unit(unit_);
    unit_ = nullptr;
    return err;
  }

  ESP_LOGI(kTag, "LDR ready on GPIO%d (ADC1 channel %d)", gpio_,
           static_cast<int>(channel_));
  return ESP_OK;
}

esp_err_t Ldr::readRaw(std::uint16_t* raw) {
  if (unit_ == nullptr || raw == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  int value = 0;
  esp_err_t err = adc_oneshot_read(unit_, channel_, &value);
  if (err != ESP_OK) {
    return err;
  }
  if (value < 0) value = 0;
  if (value > 4095) value = 4095;
  *raw = static_cast<std::uint16_t>(value);
  return ESP_OK;
}

esp_err_t Ldr::readMillivolts(std::uint16_t* millivolts) {
  if (millivolts == nullptr) {
    return ESP_ERR_INVALID_ARG;
  }
  std::uint16_t raw = 0;
  esp_err_t err = readRaw(&raw);
  if (err != ESP_OK) {
    return err;
  }
  // Uncalibrated 12 dB attenuation estimate. The raw value is the authoritative
  // bring-up reading; calibration is intentionally a later step.
  *millivolts = static_cast<std::uint16_t>(
      (static_cast<std::uint32_t>(raw) * 3300U) / 4095U);
  return ESP_OK;
}

}  // namespace figlicious::bsp
