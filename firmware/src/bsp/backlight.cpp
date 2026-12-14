#include "bsp/backlight.hpp"

#include "esp_log.h"

namespace figlicious::bsp {
namespace {
constexpr const char* kTag = "CYD-BL";
}

esp_err_t Backlight::init(int gpio, bool activeHigh) {
  if (gpio < 0) {
    return ESP_ERR_INVALID_ARG;
  }
  gpio_ = gpio;
  activeHigh_ = activeHigh;

  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.duty_resolution = LEDC_TIMER_8_BIT;
  timer.timer_num = timer_;
  timer.freq_hz = 5000;
  timer.clk_cfg = LEDC_AUTO_CLK;
  esp_err_t err = ledc_timer_config(&timer);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "ledc_timer_config failed: %s", esp_err_to_name(err));
    gpio_ = -1;
    return err;
  }

  ledc_channel_config_t channel = {};
  channel.gpio_num = gpio;
  channel.speed_mode = LEDC_LOW_SPEED_MODE;
  channel.channel = channel_;
  channel.intr_type = LEDC_INTR_DISABLE;
  channel.timer_sel = timer_;
  channel.duty = activeHigh_ ? 0 : 255;
  channel.hpoint = 0;
  err = ledc_channel_config(&channel);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "ledc_channel_config failed: %s", esp_err_to_name(err));
    gpio_ = -1;
    return err;
  }

  percent_ = 0;
  ESP_LOGI(kTag, "backlight ready on GPIO%d (active %s)", gpio_,
           activeHigh_ ? "high" : "low");
  return ESP_OK;
}

esp_err_t Backlight::setDuty(std::uint8_t duty) {
  if (gpio_ < 0) {
    return ESP_ERR_INVALID_STATE;
  }
  const std::uint8_t raw = activeHigh_ ? duty : static_cast<std::uint8_t>(255 - duty);
  esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, channel_, raw);
  if (err != ESP_OK) {
    return err;
  }
  return ledc_update_duty(LEDC_LOW_SPEED_MODE, channel_);
}

esp_err_t Backlight::setPercent(std::uint8_t percent) {
  if (percent > 100) {
    percent = 100;
  }
  percent_ = percent;
  return setDuty(static_cast<std::uint8_t>((static_cast<unsigned>(percent) * 255U) / 100U));
}

}  // namespace figlicious::bsp
