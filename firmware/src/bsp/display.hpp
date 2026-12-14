// Minimal ESP-IDF panel driver for the CYD's ILI9341 / ST7789 display.
//
// The display uses the ESP32 HSPI (SPI2) controller. Touch is bit-banged on its
// own pins because the CYD exposes the XPT2046 on a different pin set than the
// panel; both cannot be attached to one SPI host simultaneously.
#pragma once

#include <cstddef>
#include <cstdint>

#include "board/board_profile.hpp"
#include "driver/spi_master.h"
#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

namespace figlicious::bsp {

// RGB565 helpers. The panel receives big-endian pixels, so buffers are swapped
// before they are handed to esp_lcd.
constexpr std::uint16_t kBlack = 0x0000;
constexpr std::uint16_t kWhite = 0xFFFF;
constexpr std::uint16_t kRed = 0xF800;
constexpr std::uint16_t kGreen = 0x07E0;
constexpr std::uint16_t kBlue = 0x001F;
constexpr std::uint16_t kYellow = 0xFFE0;
constexpr std::uint16_t kCyan = 0x07FF;
constexpr std::uint16_t kMagenta = 0xF81F;
constexpr std::uint16_t kOrange = 0xFD20;
constexpr std::uint16_t kGrey = 0x8410;
constexpr std::uint16_t kDarkGrey = 0x4208;
constexpr std::uint16_t kNavy = 0x0841;
constexpr std::uint16_t kTeal = 0x0410;

inline std::uint16_t swap565(std::uint16_t color) {
  return static_cast<std::uint16_t>((color >> 8) | (color << 8));
}

class Display {
 public:
  Display() = default;
  ~Display();

  Display(const Display&) = delete;
  Display& operator=(const Display&) = delete;

  esp_err_t init(const board::BoardProfile& board);
  void deinit();

  bool ready() const { return io_ != nullptr; }
  int width() const { return width_; }
  int height() const { return height_; }
  std::uint8_t rotation() const { return rotation_; }
  const char* controllerName() const;

  esp_err_t setRotation(std::uint8_t rotation);
  esp_err_t fillScreen(std::uint16_t color);
  esp_err_t fillRect(int x, int y, int w, int h, std::uint16_t color);
  esp_err_t drawRect(int x, int y, int w, int h, std::uint16_t color);
  esp_err_t drawText(int x, int y, const char* text, std::uint16_t fg,
                     std::uint16_t bg, std::uint8_t scale = 2);

 private:
  static bool IRAM_ATTR onColorDone(esp_lcd_panel_io_handle_t panel_io,
                                    esp_lcd_panel_io_event_data_t* event,
                                    void* user_ctx);

  esp_err_t command(std::uint8_t cmd, const std::uint8_t* data,
                    std::size_t len);
  esp_err_t setWindow(int x0, int y0, int x1, int y1);
  esp_err_t writePixels(const std::uint16_t* pixels, std::size_t count);
  esp_err_t initPanel();
  esp_err_t initSt7789();
  esp_err_t initIli9341();
  std::uint8_t madctlForRotation(std::uint8_t rotation) const;

  board::DisplayPins pins_{};
  spi_host_device_t host_{SPI2_HOST};
  esp_lcd_panel_io_handle_t io_{nullptr};
  SemaphoreHandle_t done_{nullptr};
  std::uint16_t* lineBuffer_{nullptr};
  std::size_t lineBufferPixels_{0};
  std::uint16_t* glyphBuffer_{nullptr};
  std::size_t glyphBufferPixels_{0};
  int width_{0};
  int height_{0};
  std::uint8_t rotation_{1};
  bool inverted_{false};
};

}  // namespace figlicious::bsp
