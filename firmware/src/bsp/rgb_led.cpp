#include "bsp/rgb_led.hpp"

#include "esp_log.h"

namespace figlicious::bsp {
namespace {
constexpr const char* kTag = "CYD-LED";
}

esp_err_t RgbLed::init(const board::RgbLedPins& pins) {
  pins_ = pins;
  if (pins_.red < 0 || pins_.green < 0 || pins_.blue < 0) {
    return ESP_ERR_INVALID_ARG;
  }

  ledc_timer_config_t timer = {};
  timer.speed_mode = LEDC_LOW_SPEED_MODE;
  timer.duty_resolution = LEDC_TIMER_8_BIT;
  timer.timer_num = timer_;
  timer.freq_hz = 5000;
  timer.clk_cfg = LEDC_AUTO_CLK;
  esp_err_t err = ledc_timer_config(&timer);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "ledc_timer_config failed: %s", esp_err_to_name(err));
    return err;
  }

  const int gpios[3] = {pins_.red, pins_.green, pins_.blue};
  for (int i = 0; i < 3; ++i) {
    ledc_channel_config_t channel = {};
    channel.gpio_num = gpios[i];
    channel.speed_mode = LEDC_LOW_SPEED_MODE;
    channel.channel = channels_[i];
    channel.intr_type = LEDC_INTR_DISABLE;
    channel.timer_sel = timer_;
    channel.duty = pins_.activeLow ? 255 : 0;
    channel.hpoint = 0;
    err = ledc_channel_config(&channel);
    if (err != ESP_OK) {
      ESP_LOGE(kTag, "channel %d config failed: %s", i,
               esp_err_to_name(err));
      return err;
    }
  }

  initialized_ = true;
  off();
  ESP_LOGI(kTag, "RGB LED ready: R=%d G=%d B=%d (active %s)", pins_.red,
           pins_.green, pins_.blue, pins_.activeLow ? "low" : "high");
  return ESP_OK;
}

esp_err_t RgbLed::setChannel(ledc_channel_t channel, std::uint8_t value) {
  const std::uint8_t raw =
      pins_.activeLow ? static_cast<std::uint8_t>(255 - value) : value;
  esp_err_t err = ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, raw);
  if (err != ESP_OK) {
    return err;
  }
  return ledc_update_duty(LEDC_LOW_SPEED_MODE, channel);
}

esp_err_t RgbLed::set(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
  if (!initialized_) {
    return ESP_ERR_INVALID_STATE;
  }
  esp_err_t err = setChannel(channels_[0], red);
  if (err != ESP_OK) return err;
  err = setChannel(channels_[1], green);
  if (err != ESP_OK) return err;
  return setChannel(channels_[2], blue);
}

}  // namespace figlicious::bsp
