// FIGlicious2 CYD bring-up firmware.
//
// This is deliberately a BSP smoke test, not the application UI:
//   1. board profile + pin validation
//   2. display init, orientation, color bars, border
//   3. backlight PWM and RGB LED
//   4. XPT2046 touch polling
//   5. microSD mount + write/read-back
//   6. LDR raw/millivolt readings
// Results are shown on screen and mirrored to the UART log.
#include <cstdio>

#include "board/board_profile.hpp"
#include "bsp/backlight.hpp"
#include "bsp/display.hpp"
#include "bsp/ldr.hpp"
#include "bsp/rgb_led.hpp"
#include "bsp/sd_card.hpp"
#include "bsp/touch.hpp"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui/smoke_screen.hpp"

using namespace figlicious;

namespace {

constexpr const char* kTag = "CYD";

// Some CYD revisions (and some clone boards) drive the backlight through an
// inverting transistor. Override at build time if the panel stays dark while
// the firmware otherwise runs: -DFIGLICIOUS_BACKLIGHT_ACTIVE_LOW=1
#ifndef FIGLICIOUS_BACKLIGHT_ACTIVE_LOW
#define FIGLICIOUS_BACKLIGHT_ACTIVE_LOW 0
#endif
constexpr bool kBacklightActiveHigh = FIGLICIOUS_BACKLIGHT_ACTIVE_LOW == 0;

void logBoard(const board::BoardProfile& b) {
  const auto& d = b.display;
  const auto& t = b.touch;
  const auto& s = b.sd;
  const auto& r = b.rgb;
  ESP_LOGI(kTag, "board       : %s (%s)", b.name, b.id);
  ESP_LOGI(kTag, "display     : %s SPI sck=%d mosi=%d miso=%d cs=%d dc=%d rst=%d bl=%d",
           board::panelName(d.controller), d.spi.sck, d.spi.mosi, d.spi.miso,
           d.cs, d.dc, d.rst, d.backlight);
  ESP_LOGI(kTag, "touch       : %s clk=%d mosi=%d miso=%d cs=%d irq=%d",
           board::touchName(t.controller), t.spi.sck, t.spi.mosi, t.spi.miso,
           t.cs, t.irq);
  ESP_LOGI(kTag, "microSD     : sck=%d mosi=%d miso=%d cs=%d", s.spi.sck,
           s.spi.mosi, s.spi.miso, s.cs);
  ESP_LOGI(kTag, "rgb led     : r=%d g=%d b=%d active_low=%d", r.red, r.green,
           r.blue, r.activeLow ? 1 : 0);
  ESP_LOGI(kTag, "ldr/boot/spk: ldr=%d boot=%d speaker=%d", b.ldrAdcGpio,
           b.bootButtonGpio, b.speakerGpio);
}

void configureBootButton(int gpio) {
  if (gpio < 0) {
    return;
  }
  gpio_config_t config = {};
  config.pin_bit_mask = 1ULL << gpio;
  config.mode = GPIO_MODE_INPUT;
  config.pull_up_en = GPIO_PULLUP_ENABLE;
  config.pull_down_en = GPIO_PULLDOWN_DISABLE;
  config.intr_type = GPIO_INTR_DISABLE;
  gpio_config(&config);
}

}  // namespace

extern "C" void app_main(void) {
  const board::BoardProfile& active = board::activeBoard();
  ESP_LOGI(kTag, "FIGlicious2 CYD bring-up starting");
  logBoard(active);

  const char* profile_error = board::validateBoard(active);
  if (profile_error != nullptr) {
    ESP_LOGE(kTag, "board profile rejected: %s", profile_error);
    return;
  }

  bsp::Backlight backlight;
  esp_err_t err = backlight.init(active.display.backlight, kBacklightActiveHigh);
  if (err == ESP_OK) {
    backlight.setPercent(0); // keep the panel dark until the first frame
  }

  bsp::RgbLed led;
  const bool led_ready = led.init(active.rgb) == ESP_OK;
  if (led_ready) {
    led.set(0, 0, 24); // dim blue: alive, display not up yet
  }

  bsp::Display display;
  err = display.init(active);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "display init failed; check the panel variant and wiring");
    if (led_ready) {
      led.set(96, 0, 0); // solid red: display bring-up failed
    }
    while (true) {
      vTaskDelay(pdMS_TO_TICKS(1000));
    }
  }

  if (backlight.ready()) {
    backlight.setPercent(100);
  }

  ui::SmokeScreen screen(display);
  screen.drawBoot(active);
  vTaskDelay(pdMS_TO_TICKS(800));

  ui::SmokeStatus status;
  status.displayOk = true;

  bsp::Touch touch;
  err = touch.init(active.touch);
  status.touchOk = (err == ESP_OK);
  if (!status.touchOk) {
    ESP_LOGW(kTag, "touch unavailable: %s", esp_err_to_name(err));
  }

  bsp::SdCard sd;
  err = sd.init(active.sd);
  status.sdOk = (err == ESP_OK);
  if (status.sdOk) {
    char line[128];
    std::snprintf(line, sizeof(line),
                  "FIGLICIOUS2 CYD BRINGUP board=%s panel=%s", active.id,
                  board::panelName(active.display.controller));
    status.sdOk = sd.writeTestFile(line) == ESP_OK;
    if (!status.sdOk) {
      ESP_LOGW(kTag, "SD mounted but write/read-back failed");
    }
  }

  bsp::Ldr ldr;
  err = ldr.init(active.ldrAdcGpio);
  status.ldrOk = (err == ESP_OK);
  if (!status.ldrOk) {
    ESP_LOGW(kTag, "LDR unavailable: %s", esp_err_to_name(err));
  }
  status.ledOk = led_ready;

  screen.drawDashboard(active, status);
  screen.updateBacklight(backlight.percent());
  if (status.ldrOk) {
    std::uint16_t raw = 0;
    std::uint16_t mv = 0;
    ldr.readRaw(&raw);
    ldr.readMillivolts(&mv);
    screen.updateLdr(raw, mv);
  }

  if (led_ready) {
    led.set(64, 0, 0);
    vTaskDelay(pdMS_TO_TICKS(200));
    led.set(0, 64, 0);
    vTaskDelay(pdMS_TO_TICKS(200));
    led.set(0, 0, 64);
    vTaskDelay(pdMS_TO_TICKS(200));
    led.set(0, 0, 0);
  }

  configureBootButton(active.bootButtonGpio);

  ESP_LOGI(kTag, "smoke dashboard ready: display=%d touch=%d sd=%d led=%d ldr=%d",
           status.displayOk ? 1 : 0, status.touchOk ? 1 : 0,
           status.sdOk ? 1 : 0, status.ledOk ? 1 : 0, status.ldrOk ? 1 : 0);

  int tick = 0;
  int last_boot_tick = -1000;
  bool last_pressed = false;
  std::uint8_t brightness = 100;
  while (true) {
    const bsp::Touch::Sample sample = touch.read();
    int pad_x = 0;
    int pad_y = 0;
    if (sample.pressed) {
      touch.mapToScreen(sample, 144, 130, &pad_x, &pad_y);
      pad_x += 168;
      pad_y += 60;
    }

    if (sample.pressed != last_pressed || (sample.pressed && tick % 2 == 0)) {
      screen.updateTouch(sample, pad_x, pad_y);
      last_pressed = sample.pressed;
    }

    if (sample.pressed && tick % 10 == 0) {
      int screen_x = 0;
      int screen_y = 0;
      touch.mapToScreen(sample, display.width(), display.height(), &screen_x,
                        &screen_y);
      ESP_LOGI(kTag, "touch raw=(%u,%u) screen=(%d,%d)",
               static_cast<unsigned>(sample.rawX),
               static_cast<unsigned>(sample.rawY), screen_x, screen_y);
    }

    if (tick % 20 == 0 && status.ldrOk) {
      std::uint16_t raw = 0;
      std::uint16_t mv = 0;
      if (ldr.readRaw(&raw) == ESP_OK && ldr.readMillivolts(&mv) == ESP_OK) {
        screen.updateLdr(raw, mv);
      }
    }

    if (tick % 100 == 0) {
      ESP_LOGI(kTag, "alive tick=%d heap=%u", tick,
               static_cast<unsigned>(esp_get_free_heap_size()));
    }

    if (active.bootButtonGpio >= 0 &&
        gpio_get_level(static_cast<gpio_num_t>(active.bootButtonGpio)) == 0 &&
        tick - last_boot_tick > 12) {
      last_boot_tick = tick;
      if (brightness == 100) {
        brightness = 50;
      } else if (brightness == 50) {
        brightness = 10;
      } else if (brightness == 10) {
        brightness = 0;
      } else {
        brightness = 100;
      }
      backlight.setPercent(brightness);
      screen.updateBacklight(brightness);
      ESP_LOGI(kTag, "BOOT pressed: backlight=%u%%",
               static_cast<unsigned>(brightness));
    }

    ++tick;
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
