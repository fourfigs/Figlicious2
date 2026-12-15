// Pure XPT2046 raw-to-screen mapping.
//
// Kept separate from the GPIO-level touch driver so the calibration math can
// be exercised by host unit tests. Every CYD panel has slightly different
// resistance, so these bounds are runtime calibration, not constants.
#pragma once

#include <cstdint>
#include <algorithm>
#include <cstdlib>
#include <utility>

namespace figlicious::bsp {

struct TouchCalibration {
  std::uint16_t rawMin{200};
  std::uint16_t rawMax{3900};
  bool swapXY{false};
  bool invertX{false};
  bool invertY{false};
  // 0xffff retains the legacy common bounds for aggregate-initialized callers.
  std::uint16_t rawMinY{0xffff};
  std::uint16_t rawMaxY{0xffff};
};

inline bool calibrateTouch(TouchCalibration* calibration, int firstRawX,
                           int firstRawY, int secondRawX, int secondRawY,
                           int firstX, int firstY, int secondX, int secondY,
                           int width, int height) {
  if (calibration == nullptr || width <= 0 || height <= 0 ||
      firstX < 0 || firstY < 0 || secondX >= width || secondY >= height ||
      firstX >= secondX || firstY >= secondY) return false;
  if (calibration->swapXY) {
    std::swap(firstRawX, firstRawY);
    std::swap(secondRawX, secondRawY);
  }
  auto axis = [](int firstRaw, int secondRaw, int first, int second, int size,
                 std::uint16_t* minimum, std::uint16_t* maximum, bool* invert) {
    const int rawSpan = std::abs(secondRaw - firstRaw);
    if (rawSpan < 300) return false;
    *invert = secondRaw < firstRaw;
    const int before = *invert ? size - 1 - second : first;
    const int after = *invert ? first : size - 1 - second;
    const int span = second - first;
    *minimum = static_cast<std::uint16_t>(
        std::clamp(std::min(firstRaw, secondRaw) - rawSpan * before / span, 0, 4095));
    *maximum = static_cast<std::uint16_t>(
        std::clamp(std::max(firstRaw, secondRaw) + rawSpan * after / span, 0, 4095));
    return *maximum > *minimum;
  };
  TouchCalibration result = *calibration;
  if (!axis(firstRawX, secondRawX, firstX, secondX, width,
            &result.rawMin, &result.rawMax, &result.invertX) ||
      !axis(firstRawY, secondRawY, firstY, secondY, height,
            &result.rawMinY, &result.rawMaxY, &result.invertY)) return false;
  *calibration = result;
  return true;
}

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
  const int minY = calibration.rawMinY == 0xffff ? calibration.rawMin : calibration.rawMinY;
  const int maxY = calibration.rawMaxY == 0xffff ? calibration.rawMax : calibration.rawMaxY;
  const int spanY = maxY - minY;
  if (span <= 0 || spanY <= 0) {
    return false;
  }

  int px = ((calibratedX - static_cast<int>(calibration.rawMin)) *
            (width - 1)) /
           span;
  int py = ((calibratedY - minY) *
            (height - 1)) /
           spanY;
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
