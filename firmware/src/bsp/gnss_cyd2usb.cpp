// GNSS driver for CYD2USB (HaleHound wiring) implementation
#include "bsp/gnss_cyd2usb.hpp"

#include <cstring>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace figlicious::bsp {

namespace {
constexpr const char* kTag = "CYD2USB-GNSS";
constexpr uint32_t kDefaultAutoBaud[] = {9600, 38400, 115200};
constexpr std::size_t kDefaultAutoBaudCount = 3;
constexpr uint32_t kBaudDetectIntervalMs = 2000;
} // namespace

GnssCyd2Usb::GnssCyd2Usb(Config cfg) : cfg_(std::move(cfg)) {
  if (cfg_.autoBaudList == nullptr) {
    cfg_.autoBaudList = kDefaultAutoBaud;
    cfg_.autoBaudCount = kDefaultAutoBaudCount;
  }
}

GnssCyd2Usb::~GnssCyd2Usb() {
  end();
}

esp_err_t GnssCyd2Usb::begin() {
  if (consoleReleased_) return ESP_OK;

  uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(100));
  esp_err_t err = uart_driver_delete(UART_NUM_0);
  if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
    ESP_LOGE(kTag, "uart_driver_delete failed: %s", esp_err_to_name(err));
    return err;
  }

  gpio_config_t rxConf = {};
  rxConf.pin_bit_mask = 1ULL << 1;
  rxConf.mode = GPIO_MODE_INPUT;
  rxConf.pull_up_en = GPIO_PULLUP_ENABLE;
  rxConf.pull_down_en = GPIO_PULLDOWN_DISABLE;
  rxConf.intr_type = GPIO_INTR_DISABLE;
  err = gpio_config(&rxConf);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "GPIO1 config failed: %s", esp_err_to_name(err));
    return err;
  }

  uart_config_t uartConf = {};
  uartConf.baud_rate = cfg_.autoBaudList[0];
  uartConf.data_bits = UART_DATA_8_BITS;
  uartConf.parity = UART_PARITY_DISABLE;
  uartConf.stop_bits = UART_STOP_BITS_1;
  uartConf.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  uartConf.source_clk = UART_SCLK_APB;
  currentBaud_ = cfg_.autoBaudList[0];

  err = uart_param_config(UART_NUM_0, &uartConf);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "uart_param_config failed: %s", esp_err_to_name(err));
    return err;
  }

  err = uart_set_pin(UART_NUM_0, -1, 1, -1, -1);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "uart_set_pin failed: %s", esp_err_to_name(err));
    return err;
  }

  err = uart_driver_install(UART_NUM_0, cfg_.rxBufferSize, 0, 0, nullptr, 0);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "uart_driver_install failed: %s", esp_err_to_name(err));
    return err;
  }

  consoleReleased_ = true;
  baudIndex_ = 0;
  lastBaudSwitch_ = static_cast<uint32_t>(esp_timer_get_time() / 1000);
  setState(State::DetectingBaud);
  ESP_LOGI(kTag, "GNSS UART0 RX-only started on GPIO1 @ %lu baud", currentBaud_);
  return ESP_OK;
}

void GnssCyd2Usb::end() {
  if (!consoleReleased_) return;

  uart_driver_delete(UART_NUM_0);
  gpio_reset_pin(static_cast<gpio_num_t>(1));
  consoleReleased_ = false;
  setState(State::Disabled);
  ESP_LOGI(kTag, "GNSS UART0 released, console restored");
}

void GnssCyd2Usb::poll() {
  if (!consoleReleased_) return;

  uint8_t buf[128];
  int len = uart_read_bytes(UART_NUM_0, buf, sizeof(buf), 0);
  if (len > 0) {
    for (int i = 0; i < len; ++i) {
      char c = static_cast<char>(buf[i]);
      if (c == '\n' || c == '\r') {
        if (lineLen_ > 0) {
          lineBuf_[lineLen_] = '\0';
          processLine(std::string_view(lineBuf_, lineLen_));
          lineLen_ = 0;
        }
      } else if (lineLen_ < sizeof(lineBuf_) - 1) {
        lineBuf_[lineLen_++] = c;
      }
    }
  }

  if (state_ == State::DetectingBaud) {
    uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);
    if (now - lastBaudSwitch_ >= kBaudDetectIntervalMs) {
      baudIndex_++;
      if (baudIndex_ >= cfg_.autoBaudCount) {
        setState(State::NoReceiver);
        ESP_LOGW(kTag, "No NMEA data at any baud rate; receiver not detected");
        return;
      }
      tryBaud(cfg_.autoBaudList[baudIndex_]);
      lastBaudSwitch_ = now;
    }
  }
}

bool GnssCyd2Usb::tryBaud(uint32_t baud) {
  if (baud == currentBaud_) return true;

  uart_wait_tx_done(UART_NUM_0, pdMS_TO_TICKS(10));
  uart_driver_delete(UART_NUM_0);

  uart_config_t uartConf = {};
  uartConf.baud_rate = baud;
  uartConf.data_bits = UART_DATA_8_BITS;
  uartConf.parity = UART_PARITY_DISABLE;
  uartConf.stop_bits = UART_STOP_BITS_1;
  uartConf.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  uartConf.source_clk = UART_SCLK_APB;

  esp_err_t err = uart_param_config(UART_NUM_0, &uartConf);
  if (err != ESP_OK) return false;

  err = uart_set_pin(UART_NUM_0, -1, 1, -1, -1);
  if (err != ESP_OK) return false;

  err = uart_driver_install(UART_NUM_0, cfg_.rxBufferSize, 0, 0, nullptr, 0);
  if (err != ESP_OK) return false;

  currentBaud_ = baud;
  lineLen_ = 0;
  ESP_LOGI(kTag, "Trying baud %lu", baud);
  return true;
}

void GnssCyd2Usb::processLine(std::string_view line) {
  core::NmeaFix fix;
  core::NmeaStats stats;
  bool fixUpdated = parser_.feed(line, fix, stats);

  stats_ = stats;

  if (state_ == State::DetectingBaud) {
    if (stats.sentencesValid > 0) {
      setState(State::ReceivingNoFix);
      ESP_LOGI(kTag, "Receiver detected at %lu baud", currentBaud_);
    }
    return;
  }

  if (fixUpdated) {
    lastFix_ = fix;
    if (fix.fixQuality >= 4) {
      setState(State::Fix3D);
    } else if (fix.fixQuality > 0) {
      setState(State::Fix2D);
    }
    ESP_LOGI(kTag, "Fix: %s lat=%.6f lon=%.6f sats=%d hdop=%.1f",
             state_ == State::Fix3D ? "3D" : "2D",
             fix.latitude, fix.longitude, fix.satellites, fix.hdop);
  }
}

void GnssCyd2Usb::setState(State s) {
  if (state_ != s) {
    ESP_LOGI(kTag, "State: %d -> %d", static_cast<int>(state_), static_cast<int>(s));
    state_ = s;
  }
}

} // namespace figlicious::bsp