#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "bsp/color.hpp"

using esp_err_t = int;
constexpr esp_err_t ESP_OK = 0;
constexpr esp_err_t ESP_FAIL = -1;

namespace figlicious::bsp {

class Display {
 public:
  Display(int width, int height) : width_(width), height_(height) {}
  int width() const { return width_; }
  int height() const { return height_; }

  struct FillCall {
    int x, y, w, h;
  };
  esp_err_t fillRect(int x, int y, int w, int h, std::uint16_t) {
    if (x == 0 && y == 0 && w == width_ && h == height_) ++fullFills;
    fills.push_back({x, y, w, h});
    return check(x, y, w, h);
  }
  esp_err_t drawRect(int x, int y, int w, int h, std::uint16_t) {
    return check(x, y, w, h);
  }
  esp_err_t drawBitmap(int x, int y, int w, int h, const std::uint16_t* pixels,
                       int scale) {
    if (pixels == nullptr) return ESP_FAIL;
    ++bitmaps;
    for (int i = 1; i < w * h; ++i) {
      if (pixels[i] != pixels[0]) bitmapHasDetail = true;
    }
    if (failBitmap) return ESP_FAIL;
    return check(x, y, w * scale, h * scale);
  }
  esp_err_t drawText(int x, int y, const char* text, std::uint16_t,
                     std::uint16_t, std::uint8_t scale) {
    texts.emplace_back(text);
    return check(x, y, static_cast<int>(std::strlen(text)) * 8 * scale, 8 * scale);
  }
  esp_err_t drawTinyText(int x, int y, const char* text, std::uint16_t,
                         std::uint16_t, std::uint8_t scale = 1,
                         std::uint8_t spacing = 6) {
    texts.emplace_back(text);
    return check(x, y, static_cast<int>(std::strlen(text)) * spacing * scale,
                 8 * scale);
  }

  bool invalid{false};
  bool fail{false};
  bool failBitmap{false};
  bool bitmapHasDetail{false};
  int bitmaps{0};
  int fullFills{0};
  std::vector<FillCall> fills;
  std::vector<std::string> texts;

 private:
  esp_err_t check(int x, int y, int w, int h) {
    if (x < 0 || y < 0 || w < 0 || h < 0 ||
        x + w > width_ || y + h > height_) invalid = true;
    return fail ? ESP_FAIL : ESP_OK;
  }
  int width_;
  int height_;
};

}  // namespace figlicious::bsp
