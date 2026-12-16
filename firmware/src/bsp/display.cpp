#include "bsp/display.hpp"

#include <algorithm>
#include <cstring>

#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "ui/font5x7.hpp"
#include "ui/font8x8.hpp"

namespace figlicious::bsp {
namespace {

constexpr const char* kTag = "CYD-DISP";
constexpr std::size_t kLineRows = 16;
constexpr std::size_t kGlyphSide = 32; // 8x8 font at scale 4

void delayMs(std::uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }

}  // namespace

Display::~Display() { deinit(); }

const char* Display::controllerName() const {
  return board::panelName(pins_.controller);
}

bool IRAM_ATTR Display::onColorDone(esp_lcd_panel_io_handle_t,
                                    esp_lcd_panel_io_event_data_t*,
                                    void* user_ctx) {
  auto* self = static_cast<Display*>(user_ctx);
  BaseType_t high_task_woken = pdFALSE;
  if (self != nullptr && self->done_ != nullptr) {
    xSemaphoreGiveFromISR(self->done_, &high_task_woken);
  }
  return high_task_woken == pdTRUE;
}

esp_err_t Display::command(std::uint8_t cmd, const std::uint8_t* data,
                           std::size_t len) {
  if (io_ == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  return esp_lcd_panel_io_tx_param(io_, cmd, data, len);
}

esp_err_t Display::init(const board::BoardProfile& board) {
  if (io_ != nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  pins_ = board.display;

  if (pins_.spi.sck < 0 || pins_.spi.mosi < 0 || pins_.cs < 0 ||
      pins_.dc < 0 || pins_.backlight < 0) {
    ESP_LOGE(kTag, "board profile has incomplete display pins");
    return ESP_ERR_INVALID_ARG;
  }

  spi_bus_config_t bus_config = {};
  bus_config.mosi_io_num = pins_.spi.mosi;
  bus_config.miso_io_num = pins_.spi.miso;
  bus_config.sclk_io_num = pins_.spi.sck;
  bus_config.quadwp_io_num = -1;
  bus_config.quadhd_io_num = -1;
  // Landscape is the long edge: size the DMA descriptor for the larger
  // dimension, otherwise a full-width row chunk exceeds max_transfer_sz.
  const std::uint16_t longest =
      pins_.nativeWidth > pins_.nativeHeight ? pins_.nativeWidth
                                             : pins_.nativeHeight;
  bus_config.max_transfer_sz =
      static_cast<int>(longest * kLineRows * sizeof(std::uint16_t));

  esp_err_t err = spi_bus_initialize(host_, &bus_config, SPI_DMA_CH_AUTO);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "spi_bus_initialize failed: %s", esp_err_to_name(err));
    return err;
  }

  esp_lcd_panel_io_spi_config_t io_config = {};
  io_config.cs_gpio_num = pins_.cs;
  io_config.dc_gpio_num = pins_.dc;
  io_config.spi_mode = 0;
  io_config.pclk_hz = 40 * 1000 * 1000;
  io_config.trans_queue_depth = 1;
  io_config.on_color_trans_done = &Display::onColorDone;
  io_config.user_ctx = this;
  io_config.lcd_cmd_bits = 8;
  io_config.lcd_param_bits = 8;

  err = esp_lcd_new_panel_io_spi(
      static_cast<esp_lcd_spi_bus_handle_t>(host_), &io_config, &io_);
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "esp_lcd_new_panel_io_spi failed: %s",
             esp_err_to_name(err));
    spi_bus_free(host_);
    return err;
  }

  done_ = xSemaphoreCreateBinary();
  lineBufferPixels_ = static_cast<std::size_t>(320) * kLineRows;
  lineBuffer_ = static_cast<std::uint16_t*>(heap_caps_malloc(
      lineBufferPixels_ * sizeof(std::uint16_t),
      MALLOC_CAP_DMA | MALLOC_CAP_8BIT));
  glyphBufferPixels_ = kGlyphSide * kGlyphSide;
  glyphBuffer_ = static_cast<std::uint16_t*>(heap_caps_malloc(
      glyphBufferPixels_ * sizeof(std::uint16_t),
      MALLOC_CAP_DMA | MALLOC_CAP_8BIT));

  if (done_ == nullptr || lineBuffer_ == nullptr || glyphBuffer_ == nullptr) {
    ESP_LOGE(kTag, "display buffer allocation failed");
    deinit();
    return ESP_ERR_NO_MEM;
  }

  if (pins_.rst >= 0) {
    gpio_config_t rst_config = {};
    rst_config.pin_bit_mask = 1ULL << pins_.rst;
    rst_config.mode = GPIO_MODE_OUTPUT;
    rst_config.pull_up_en = GPIO_PULLUP_DISABLE;
    rst_config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    rst_config.intr_type = GPIO_INTR_DISABLE;
    gpio_config(&rst_config);
    gpio_set_level(static_cast<gpio_num_t>(pins_.rst), 0);
    delayMs(20);
    gpio_set_level(static_cast<gpio_num_t>(pins_.rst), 1);
    delayMs(120);
  }

  err = initPanel();
  if (err != ESP_OK) {
    ESP_LOGE(kTag, "panel init failed: %s", esp_err_to_name(err));
    deinit();
    return err;
  }

  err = setRotation(pins_.defaultRotation);
  if (err != ESP_OK) {
    deinit();
    return err;
  }

  fillScreen(kBlack);
  ESP_LOGI(kTag, "display ready: %s %dx%d rotation=%u", controllerName(),
           width_, height_, static_cast<unsigned>(rotation_));
  return ESP_OK;
}

void Display::deinit() {
  if (io_ != nullptr) {
    esp_lcd_panel_io_del(io_);
    io_ = nullptr;
  }
  spi_bus_free(host_);
  if (lineBuffer_ != nullptr) {
    heap_caps_free(lineBuffer_);
    lineBuffer_ = nullptr;
  }
  if (glyphBuffer_ != nullptr) {
    heap_caps_free(glyphBuffer_);
    glyphBuffer_ = nullptr;
  }
  if (done_ != nullptr) {
    vSemaphoreDelete(done_);
    done_ = nullptr;
  }
}

std::uint8_t Display::madctlForRotation(std::uint8_t rotation) const {
  rotation &= 0x03;
  if (pins_.controller == board::PanelController::St7789) {
    // MADCTL: MY=0x80 MX=0x40 MV=0x20. No BGR swap; CYD2USB uses INVON.
    static constexpr std::uint8_t kMadctl[4] = {0x00, 0x60, 0xC0, 0xA0};
    return kMadctl[rotation];
  }
  // ILI9341: 0x08 selects BGR, matching the CYD panel order.
  static constexpr std::uint8_t kMadctl[4] = {0x48, 0x28, 0x88, 0xE8};
  return kMadctl[rotation];
}

esp_err_t Display::setRotation(std::uint8_t rotation) {
  if (io_ == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  rotation &= 0x03;
  const std::uint8_t madctl = madctlForRotation(rotation);
  esp_err_t err = command(0x36, &madctl, 1);
  if (err != ESP_OK) {
    return err;
  }
  rotation_ = rotation;
  if ((rotation & 1U) == 0U) {
    width_ = pins_.nativeWidth;
    height_ = pins_.nativeHeight;
  } else {
    width_ = pins_.nativeHeight;
    height_ = pins_.nativeWidth;
  }
  return ESP_OK;
}

esp_err_t Display::initSt7789() {
  static const std::uint8_t kColmod[] = {0x55};
  static const std::uint8_t kPorctrl[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
  static const std::uint8_t kGctrl[] = {0x35};
  static const std::uint8_t kVcoms[] = {0x19};
  static const std::uint8_t kLcmctrl[] = {0x2C};
  static const std::uint8_t kVdvrvhen[] = {0x01};
  static const std::uint8_t kVrhs[] = {0x12};
  static const std::uint8_t kVdvs[] = {0x20};
  static const std::uint8_t kFrctrl2[] = {0x0F};
  static const std::uint8_t kPwctrl1[] = {0xA4, 0xA1};
  static const std::uint8_t kPgamma[] = {0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B,
                                         0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B,
                                         0x1F, 0x23};
  static const std::uint8_t kNgamma[] = {0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C,
                                         0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F,
                                         0x20, 0x23};
  static const std::uint8_t kMadctl[] = {0x00};

  esp_err_t err = command(0x01, nullptr, 0); // SWRESET
  if (err == ESP_OK) delayMs(150);
  if (err == ESP_OK) err = command(0x11, nullptr, 0); // SLPOUT
  if (err == ESP_OK) delayMs(120);
  if (err == ESP_OK) err = command(0x3A, kColmod, sizeof(kColmod)); // COLMOD
  if (err == ESP_OK) err = command(0x36, kMadctl, sizeof(kMadctl)); // MADCTL
  if (err == ESP_OK) err = command(0xB2, kPorctrl, sizeof(kPorctrl));
  if (err == ESP_OK) err = command(0xB7, kGctrl, sizeof(kGctrl));
  if (err == ESP_OK) err = command(0xBB, kVcoms, sizeof(kVcoms));
  if (err == ESP_OK) err = command(0xC0, kLcmctrl, sizeof(kLcmctrl));
  if (err == ESP_OK) err = command(0xC2, kVdvrvhen, sizeof(kVdvrvhen));
  if (err == ESP_OK) err = command(0xC3, kVrhs, sizeof(kVrhs));
  if (err == ESP_OK) err = command(0xC4, kVdvs, sizeof(kVdvs));
  if (err == ESP_OK) err = command(0xC6, kFrctrl2, sizeof(kFrctrl2));
  if (err == ESP_OK) err = command(0xD0, kPwctrl1, sizeof(kPwctrl1));
  if (err == ESP_OK) err = command(0xE0, kPgamma, sizeof(kPgamma));
  if (err == ESP_OK) err = command(0xE1, kNgamma, sizeof(kNgamma));
  if (err == ESP_OK) {
    err = command(pins_.invertColors ? 0x21 : 0x20, nullptr, 0);
  }
  if (err == ESP_OK) err = command(0x13, nullptr, 0); // NORON
  if (err == ESP_OK) delayMs(10);
  if (err == ESP_OK) err = command(0x29, nullptr, 0); // DISPON
  if (err == ESP_OK) delayMs(100);
  return err;
}

esp_err_t Display::initIli9341() {
  static const std::uint8_t kColmod[] = {0x55};
  static const std::uint8_t kMadctl[] = {0x48};
  static const std::uint8_t kFrmctr1[] = {0x00, 0x18};
  static const std::uint8_t kDfunctr[] = {0x08, 0x82, 0x27};
  static const std::uint8_t kPwctr1[] = {0x23};
  static const std::uint8_t kPwctr2[] = {0x10};
  static const std::uint8_t kVmctr1[] = {0x3E, 0x28};
  static const std::uint8_t kVmctr2[] = {0x86};
  static const std::uint8_t kPgamma[] = {0x0F, 0x31, 0x2B, 0x0C, 0x0E, 0x08,
                                         0x4E, 0xF1, 0x37, 0x07, 0x10, 0x03,
                                         0x0E, 0x09, 0x00};
  static const std::uint8_t kNgamma[] = {0x00, 0x0E, 0x14, 0x03, 0x11, 0x07,
                                         0x31, 0xC1, 0x48, 0x08, 0x0F, 0x0C,
                                         0x31, 0x36, 0x0F};

  esp_err_t err = command(0x01, nullptr, 0); // SWRESET
  if (err == ESP_OK) delayMs(150);
  if (err == ESP_OK) err = command(0x11, nullptr, 0); // SLPOUT
  if (err == ESP_OK) delayMs(120);
  if (err == ESP_OK) err = command(0x3A, kColmod, sizeof(kColmod));
  if (err == ESP_OK) err = command(0x36, kMadctl, sizeof(kMadctl));
  if (err == ESP_OK) err = command(0xB1, kFrmctr1, sizeof(kFrmctr1));
  if (err == ESP_OK) err = command(0xB6, kDfunctr, sizeof(kDfunctr));
  if (err == ESP_OK) err = command(0xC0, kPwctr1, sizeof(kPwctr1));
  if (err == ESP_OK) err = command(0xC1, kPwctr2, sizeof(kPwctr2));
  if (err == ESP_OK) err = command(0xC5, kVmctr1, sizeof(kVmctr1));
  if (err == ESP_OK) err = command(0xC7, kVmctr2, sizeof(kVmctr2));
  if (err == ESP_OK) err = command(0xE0, kPgamma, sizeof(kPgamma));
  if (err == ESP_OK) err = command(0xE1, kNgamma, sizeof(kNgamma));
  if (err == ESP_OK) {
    err = command(pins_.invertColors ? 0x21 : 0x20, nullptr, 0);
  }
  if (err == ESP_OK) err = command(0x13, nullptr, 0); // NORON
  if (err == ESP_OK) delayMs(10);
  if (err == ESP_OK) err = command(0x29, nullptr, 0); // DISPON
  if (err == ESP_OK) delayMs(20);
  return err;
}

esp_err_t Display::initPanel() {
  if (pins_.controller == board::PanelController::St7789) {
    return initSt7789();
  }
  if (pins_.controller == board::PanelController::Ili9341) {
    return initIli9341();
  }
  return ESP_ERR_NOT_SUPPORTED;
}

esp_err_t Display::setWindow(int x0, int y0, int x1, int y1) {
  const std::uint8_t caset[] = {
      static_cast<std::uint8_t>((x0 >> 8) & 0xFF),
      static_cast<std::uint8_t>(x0 & 0xFF),
      static_cast<std::uint8_t>((x1 >> 8) & 0xFF),
      static_cast<std::uint8_t>(x1 & 0xFF),
  };
  const std::uint8_t raset[] = {
      static_cast<std::uint8_t>((y0 >> 8) & 0xFF),
      static_cast<std::uint8_t>(y0 & 0xFF),
      static_cast<std::uint8_t>((y1 >> 8) & 0xFF),
      static_cast<std::uint8_t>(y1 & 0xFF),
  };
  esp_err_t err = command(0x2A, caset, sizeof(caset));
  if (err != ESP_OK) return err;
  err = command(0x2B, raset, sizeof(raset));
  if (err != ESP_OK) return err;
  return command(0x2C, nullptr, 0); // RAMWR
}

esp_err_t Display::writePixels(const std::uint16_t* pixels,
                               std::size_t count) {
  if (io_ == nullptr || done_ == nullptr || pixels == nullptr || count == 0) {
    return ESP_ERR_INVALID_ARG;
  }
  esp_err_t err = esp_lcd_panel_io_tx_color(io_, -1, pixels,
                                            count * sizeof(std::uint16_t));
  if (err != ESP_OK) {
    return err;
  }
  if (xSemaphoreTake(done_, pdMS_TO_TICKS(1000)) != pdTRUE) {
    return ESP_ERR_TIMEOUT;
  }
  return ESP_OK;
}

esp_err_t Display::fillRect(int x, int y, int w, int h,
                            std::uint16_t color) {
  if (io_ == nullptr || lineBuffer_ == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (x < 0) {
    w += x;
    x = 0;
  }
  if (y < 0) {
    h += y;
    y = 0;
  }
  if (x + w > width_) w = width_ - x;
  if (y + h > height_) h = height_ - y;
  if (w <= 0 || h <= 0) {
    return ESP_OK;
  }

  const std::size_t width = static_cast<std::size_t>(w);
  std::size_t rowsPerChunk = lineBufferPixels_ / width;
  if (rowsPerChunk == 0) rowsPerChunk = 1;
  if (rowsPerChunk > static_cast<std::size_t>(h)) {
    rowsPerChunk = static_cast<std::size_t>(h);
  }

  esp_err_t err = setWindow(x, y, x + w - 1, y + h - 1);
  if (err != ESP_OK) return err;

  const std::uint16_t swapped = swap565(color);
  for (int row = 0; row < h; row += static_cast<int>(rowsPerChunk)) {
    const std::size_t rows = static_cast<std::size_t>(
        (h - row) < static_cast<int>(rowsPerChunk)
            ? (h - row)
            : static_cast<int>(rowsPerChunk));
    const std::size_t count = width * rows;
    for (std::size_t i = 0; i < count; ++i) {
      lineBuffer_[i] = swapped;
    }
    err = writePixels(lineBuffer_, count);
    if (err != ESP_OK) return err;
  }
  return ESP_OK;
}

esp_err_t Display::fillScreen(std::uint16_t color) {
  return fillRect(0, 0, width_, height_, color);
}

esp_err_t Display::drawRect(int x, int y, int w, int h, std::uint16_t color) {
  if (w <= 0 || h <= 0) return ESP_OK;
  esp_err_t err = fillRect(x, y, w, 1, color);
  if (err != ESP_OK) return err;
  err = fillRect(x, y + h - 1, w, 1, color);
  if (err != ESP_OK) return err;
  err = fillRect(x, y, 1, h, color);
  if (err != ESP_OK) return err;
  return fillRect(x + w - 1, y, 1, h, color);
}

esp_err_t Display::drawBitmap(int x, int y, int w, int h,
                              const std::uint16_t* pixels, int scale) {
  if (io_ == nullptr || lineBuffer_ == nullptr) return ESP_ERR_INVALID_STATE;
  if (pixels == nullptr || x < 0 || y < 0 || w <= 0 || h <= 0 || scale <= 0 ||
      x >= width_ || y >= height_ || w > (width_ - x) / scale ||
      h > (height_ - y) / scale) return ESP_ERR_INVALID_ARG;

  const int scaledWidth = w * scale;
  const int scaledHeight = h * scale;
  const std::size_t rowsPerChunk = lineBufferPixels_ / scaledWidth;
  if (rowsPerChunk == 0) return ESP_ERR_INVALID_SIZE;
  esp_err_t err = setWindow(x, y, x + scaledWidth - 1, y + scaledHeight - 1);
  if (err != ESP_OK) return err;
  for (int row = 0; row < scaledHeight;) {
    const int rows = static_cast<int>(std::min<std::size_t>(
        rowsPerChunk, static_cast<std::size_t>(scaledHeight - row)));
    for (int dy = 0; dy < rows; ++dy) {
      for (int col = 0; col < scaledWidth; ++col) {
        lineBuffer_[dy * scaledWidth + col] =
            swap565(pixels[((row + dy) / scale) * w + col / scale]);
      }
    }
    err = writePixels(lineBuffer_, static_cast<std::size_t>(rows) * scaledWidth);
    if (err != ESP_OK) return err;
    row += rows;
  }
  return ESP_OK;
}

esp_err_t Display::drawText(int x, int y, const char* text, std::uint16_t fg,
                            std::uint16_t bg, std::uint8_t scale) {
  if (io_ == nullptr || glyphBuffer_ == nullptr || text == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (scale == 0) scale = 1;
  if (scale > 4) scale = 4;

  const int glyphSide = 8 * static_cast<int>(scale);
  if (static_cast<std::size_t>(glyphSide * glyphSide) > glyphBufferPixels_) {
    return ESP_ERR_INVALID_SIZE;
  }

  const int startX = x;
  for (const char* p = text; *p != '\0'; ++p) {
    const unsigned char ch = static_cast<unsigned char>(*p);
    if (ch == '\n') {
      x = startX;
      y += glyphSide;
      continue;
    }
    if (x + glyphSide > width_ || y + glyphSide > height_) {
      break;
    }
    const unsigned char glyph =
        (ch >= 32 && ch < 128) ? ch : static_cast<unsigned char>('?');
    const std::uint16_t fgSwap = swap565(fg);
    const std::uint16_t bgSwap = swap565(bg);
    for (int row = 0; row < glyphSide; ++row) {
      const std::uint8_t bits = ui::kFont8x8Basic[glyph][row / scale];
      for (int col = 0; col < glyphSide; ++col) {
        const bool on = ((bits >> (col / scale)) & 0x01U) != 0;
        glyphBuffer_[static_cast<std::size_t>(row) *
                         static_cast<std::size_t>(glyphSide) +
                     static_cast<std::size_t>(col)] = on ? fgSwap : bgSwap;
      }
    }
    esp_err_t err = setWindow(x, y, x + glyphSide - 1, y + glyphSide - 1);
    if (err != ESP_OK) return err;
    err = writePixels(glyphBuffer_,
                      static_cast<std::size_t>(glyphSide * glyphSide));
    if (err != ESP_OK) return err;
    x += glyphSide;
  }
  return ESP_OK;
}

esp_err_t Display::drawTinyText(int x, int y, const char* text,
                                std::uint16_t fg, std::uint16_t bg,
                                std::uint8_t scale, std::uint8_t spacing) {
  if (io_ == nullptr || glyphBuffer_ == nullptr || text == nullptr) {
    return ESP_ERR_INVALID_STATE;
  }
  if (scale == 0) scale = 1;
  if (scale > 4) scale = 4;
  if (spacing < 5) spacing = 5;
  if (spacing > 8) spacing = 8;
  const int cellW = static_cast<int>(spacing) * static_cast<int>(scale);
  const int cellH = 8 * static_cast<int>(scale);
  if (static_cast<std::size_t>(cellW * cellH) > glyphBufferPixels_) {
    return ESP_ERR_INVALID_SIZE;
  }
  const std::uint16_t fgSwap = swap565(fg);
  const std::uint16_t bgSwap = swap565(bg);
  const int startX = x;
  for (const char* p = text; *p != '\0'; ++p) {
    const unsigned char ch = static_cast<unsigned char>(*p);
    if (ch == '\n') {
      x = startX;
      y += cellH;
      continue;
    }
    if (x + cellW > width_ || y + cellH > height_) break;
    const int glyph = (ch >= 32 && ch < 127) ? ch - 32 : '?' - 32;
    for (int row = 0; row < cellH; ++row) {
      const int gy = row / static_cast<int>(scale);
      for (int col = 0; col < cellW; ++col) {
        const int gx = col / static_cast<int>(scale);
        const bool on =
            gx < 5 &&
            ((ui::kFont5x7Ascii[glyph][gx] >> gy) & 0x01U) != 0;
        glyphBuffer_[static_cast<std::size_t>(row) *
                         static_cast<std::size_t>(cellW) +
                     static_cast<std::size_t>(col)] = on ? fgSwap : bgSwap;
      }
    }
    esp_err_t err = setWindow(x, y, x + cellW - 1, y + cellH - 1);
    if (err != ESP_OK) return err;
    err = writePixels(glyphBuffer_,
                      static_cast<std::size_t>(cellW * cellH));
    if (err != ESP_OK) return err;
    x += cellW;
  }
  return ESP_OK;
}

}  // namespace figlicious::bsp
