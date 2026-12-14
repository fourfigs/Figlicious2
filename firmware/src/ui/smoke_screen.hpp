// On-device smoke dashboard for CYD bring-up.
#pragma once

#include <cstdint>

#include "board/board_profile.hpp"
#include "bsp/display.hpp"
#include "bsp/touch.hpp"

namespace figlicious::ui {

struct SmokeStatus {
  bool displayOk{false};
  bool touchOk{false};
  bool sdOk{false};
  bool ledOk{false};
  bool ldrOk{false};
  const char* displayDetail{"--"};
  const char* sdDetail{"--"};
};

class SmokeScreen {
 public:
  explicit SmokeScreen(bsp::Display& display) : display_(display) {}

  void drawBoot(const board::BoardProfile& board);
  void drawDashboard(const board::BoardProfile& board,
                     const SmokeStatus& status);
  void updateStatus(const SmokeStatus& status);
  void updateTouch(const bsp::Touch::Sample& sample, int padX, int padY);
  void updateLdr(std::uint16_t raw, std::uint16_t millivolts);
  void updateBacklight(std::uint8_t percent);

 private:
  void drawPad();
  void eraseTouchMarker();
  void centerText(int y, const char* text, std::uint16_t fg,
                  std::uint16_t bg, std::uint8_t scale);

  bsp::Display& display_;
  int lastPadX_{-1};
  int lastPadY_{-1};
  bool lastPressed_{false};
};

}  // namespace figlicious::ui
