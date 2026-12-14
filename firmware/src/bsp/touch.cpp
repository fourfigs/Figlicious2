#include "bsp/touch.hpp"

#include "bsp/touch_map.hpp"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"

namespace figlicious::bsp {
namespace {
constexpr const char* kTag = "CYD-TOUCH";
// Control bytes: start bit, channel, 12-bit mode, differential, PD=00.
// PD=00 keeps PENIRQ enabled while the ADC powers down between conversions,
// so the CYD's touch IRQ line still reports presses between polls.
constexpr std::uint8_t kCmdX = 0xD0; // channel 101 = X position
constexpr std::uint8_t kCmdY = 0x90; // channel 001 = Y position
constexpr std::uint8_t kCmdZ1 = 0xB0;
constexpr std::uint8_t kCmdZ2 = 0xC0;
constexpr int kSamples = 4;
constexpr int kPressureThreshold = 400;
constexpr std::int64_t kLogIntervalUs = 500000;
}  // namespace

const char* Touch::controllerName() const {
  return board::touchName(pins_.controller);
}

esp_err_t Touch::init(const board::TouchPins& pins) {
  ready_ = false;
  pins_ = pins;
  if (pins_.controller != board::TouchController::Xpt2046) {
    ESP_LOGW(kTag, "touch controller %s is not driven by this BSP",
             controllerName());
    ready_ = false;
    return ESP_ERR_NOT_SUPPORTED;
  }
  if (pins_.spi.sck < 0 || pins_.spi.mosi < 0 || pins_.spi.miso < 0 ||
      pins_.cs < 0) {
    return ESP_ERR_INVALID_ARG;
  }

  gpio_config_t outputs = {};
  outputs.pin_bit_mask = (1ULL << pins_.spi.sck) | (1ULL << pins_.spi.mosi) |
                         (1ULL << pins_.cs);
  outputs.mode = GPIO_MODE_OUTPUT;
  outputs.pull_up_en = GPIO_PULLUP_DISABLE;
  outputs.pull_down_en = GPIO_PULLDOWN_DISABLE;
  outputs.intr_type = GPIO_INTR_DISABLE;
  esp_err_t err = gpio_config(&outputs);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "touch output GPIO config failed: %s",
             esp_err_to_name(err));
    return err;
  }

  gpio_config_t inputs = {};
  inputs.pin_bit_mask = (1ULL << pins_.spi.miso);
  inputs.mode = GPIO_MODE_INPUT;
  inputs.pull_up_en = GPIO_PULLUP_DISABLE;
  inputs.pull_down_en = GPIO_PULLDOWN_DISABLE;
  inputs.intr_type = GPIO_INTR_DISABLE;
  err = gpio_config(&inputs);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "touch MISO config failed: %s", esp_err_to_name(err));
    return err;
  }

  if (pins_.irq >= 0) {
    // ESP32 GPIO34-39 are input-only and have no internal pull-ups; asking for
    // one logs an error from the GPIO driver. The CYD has an external pull-up
    // on T_IRQ, so skip the internal one on those pads.
    const bool inputOnly = pins_.irq >= 34 && pins_.irq <= 39;
    gpio_config_t irq = {};
    irq.pin_bit_mask = 1ULL << pins_.irq;
    irq.mode = GPIO_MODE_INPUT;
    irq.pull_up_en =
        inputOnly ? GPIO_PULLUP_DISABLE : GPIO_PULLUP_ENABLE;
    irq.pull_down_en = GPIO_PULLDOWN_DISABLE;
    irq.intr_type = GPIO_INTR_DISABLE;
    err = gpio_config(&irq);
    if (err != ESP_OK) {
      ESP_LOGE(kTag, "touch IRQ config failed: %s", esp_err_to_name(err));
      return err;
    }
  }

  gpio_set_level(static_cast<gpio_num_t>(pins_.cs), 1);
  gpio_set_level(static_cast<gpio_num_t>(pins_.spi.sck), 0);
  gpio_set_level(static_cast<gpio_num_t>(pins_.spi.mosi), 0);
  // Prime the ADC and finish in PENIRQ-enabled mode.
  (void)transfer(kCmdZ1);
  (void)transfer(kCmdZ2);
  (void)transfer(kCmdY);
  ready_ = true;

  ESP_LOGI(kTag,
           "XPT2046 ready: CLK=%d MOSI=%d MISO=%d CS=%d IRQ=%d (software SPI)",
           pins_.spi.sck, pins_.spi.mosi, pins_.spi.miso, pins_.cs, pins_.irq);
  return ESP_OK;
}

std::uint16_t Touch::transfer(std::uint8_t command) {
  const auto clk = static_cast<gpio_num_t>(pins_.spi.sck);
  const auto mosi = static_cast<gpio_num_t>(pins_.spi.mosi);
  const auto miso = static_cast<gpio_num_t>(pins_.spi.miso);
  const auto cs = static_cast<gpio_num_t>(pins_.cs);

  gpio_set_level(cs, 0);
  esp_rom_delay_us(1);
  for (int bit = 7; bit >= 0; --bit) {
    gpio_set_level(mosi, (command >> bit) & 0x01U);
    esp_rom_delay_us(1);
    gpio_set_level(clk, 1);
    esp_rom_delay_us(1);
    gpio_set_level(clk, 0);
    esp_rom_delay_us(1);
  }

  esp_rom_delay_us(6); // conversion/busy time
  std::uint16_t value = 0;
  for (int i = 0; i < 16; ++i) {
    gpio_set_level(clk, 1);
    esp_rom_delay_us(1);
    value = static_cast<std::uint16_t>(
        (value << 1) | (gpio_get_level(miso) ? 0x01U : 0x00U));
    gpio_set_level(clk, 0);
    esp_rom_delay_us(1);
  }
  gpio_set_level(cs, 1);
  gpio_set_level(mosi, 0);

  // The 12-bit result sits in bits [14:3] of the 16 clocks.
  return static_cast<std::uint16_t>((value >> 3) & 0x0FFF);
}

Touch::Sample Touch::read() {
  Sample sample{};
  if (!ready_) {
    return sample;
  }

  const int irqLevel = pins_.irq >= 0
      ? gpio_get_level(static_cast<gpio_num_t>(pins_.irq))
      : -1;

  // Poll pressure independently of PENIRQ.
  const int z1 = transfer(kCmdZ1);
  const int z2 = transfer(kCmdZ2);
  const int pressure = z1 + 4095 - z2;

  static std::int64_t lastLog = 0;
  const std::int64_t now = esp_timer_get_time();
  const bool logNow = now - lastLog >= kLogIntervalUs;

  if (logNow) {
    lastLog = now;
    ESP_LOGI(kTag,
             "IRQ=%d Z1=%d Z2=%d pressure=%d",
             irqLevel, z1, z2, pressure);
  }

  if (pressure < kPressureThreshold ||
      z1 == 0 || z2 == 0) {
    return sample;
  }

  std::uint32_t x_sum = 0;
  std::uint32_t y_sum = 0;
  int valid = 0;
  for (int i = 0; i < kSamples; ++i) {
    const std::uint16_t x = transfer(kCmdX);
    const std::uint16_t y = transfer(kCmdY);
    if (x > 50 && x < 4045 && y > 50 && y < 4045) {
      x_sum += x;
      y_sum += y;
      ++valid;
    }
    esp_rom_delay_us(50);
  }

  if (valid == 0) {
    if (logNow) {
      ESP_LOGW(kTag, "Pressure detected but XY samples invalid");
    }
    return sample;
  }
  sample.pressed = true;
  sample.rawX = static_cast<std::uint16_t>(x_sum / static_cast<unsigned>(valid));
  sample.rawY = static_cast<std::uint16_t>(y_sum / static_cast<unsigned>(valid));
  if (logNow) {
    ESP_LOGI(kTag, "Touch X=%u Y=%u valid=%d",
             static_cast<unsigned>(sample.rawX),
             static_cast<unsigned>(sample.rawY),
             valid);
  }
  return sample;
}

bool Touch::mapToScreen(const Sample& sample, int width, int height, int* x,
                        int* y) const {
  if (!sample.pressed) {
    return false;
  }
  const TouchCalibration calibration{pins_.rawMin, pins_.rawMax, pins_.swapXY,
                                     pins_.invertX, pins_.invertY};
  return mapTouch(calibration, sample.rawX, sample.rawY, width, height, x, y);
}

}  // namespace figlicious::bsp
