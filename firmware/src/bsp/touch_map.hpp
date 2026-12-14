// Pure XPT2046 raw-to-screen mapping.
//
// Kept separate from the GPIO-level touch driver so the calibration math can
// be exercised by host unit tests. Every CYD panel has slightly different
// resistance, so these bounds are runtime calibration, not constants.
#pragma once

#include <cstdint>
#include <utility>

namespace figlicious::bsp {

struct TouchCalibration {
  std::uint16_t rawMin{200};
  std::uint16_t rawMax{3900};
  bool swapXY{false};
  bool invertX{false};
  bool invertY{false};
};

// Maps a 12-bit raw sample to a screen pixel, clamped to [0, width-1] x
// [0, height-1]. Returns false for a degenerate calibration or empty screen.
inline bool mapTouch(const TouchCalibration& calibration, std::uint16_t rawX,
                     std::uint16_t rawY, int width, int height, int* x,
                     int* y) {
  if (x == nullptr || y == nullptr || width <= 0 || height <= 0) {
    return false;
  }

  int calibratedX = rawX;
  int calibratedY = rawY;
  if (calibration.swapXY) {
    std::swap(calibratedX, calibratedY);
  }

  const int span =
      static_cast<int>(calibration.rawMax) - static_cast<int>(calibration.rawMin);
  if (span <= 0) {
    return false;
  }

  int px = ((calibratedX - static_cast<int>(calibration.rawMin)) *
            (width - 1)) /
           span;
  int py = ((calibratedY - static_cast<int>(calibration.rawMin)) *
            (height - 1)) /
           span;
  if (calibration.invertX) {
    px = width - 1 - px;
  }
  if (calibration.invertY) {
    py = height - 1 - py;
  }

  if (px < 0) px = 0;
  if (px >= width) px = width - 1;
  if (py < 0) py = 0;
  if (py >= height) py = height - 1;

  *x = px;
  *y = py;
  return true;
}

}  // namespace figlicious::bsp
