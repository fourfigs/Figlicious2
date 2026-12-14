// RGB565 color helpers for the CYD panel drivers.
//
// This header is intentionally free of ESP-IDF includes so the values and the
// byte-swap rule can be unit-tested on the host.
#pragma once

#include <cstdint>

namespace figlicious::bsp {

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

// The panels receive 16-bit RGB565 pixels big-endian over SPI.
inline std::uint16_t swap565(std::uint16_t color) {
  return static_cast<std::uint16_t>((color >> 8) | (color << 8));
}

}  // namespace figlicious::bsp
