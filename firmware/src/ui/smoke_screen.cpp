#include "ui/smoke_screen.hpp"

#include <cstdio>
#include <cstring>

namespace figlicious::ui {
namespace {

constexpr int kPadX = 168;
constexpr int kPadY = 60;
constexpr int kPadW = 144;
constexpr int kPadH = 130;
constexpr std::uint16_t kBg = bsp::kNavy;

void statusLine(bsp::Display& display, int y, const char* label, bool ok) {
  display.drawText(8, y, label, bsp::kWhite, kBg, 1);
  display.drawText(88, y, ok ? "OK" : "FAIL", ok ? bsp::kGreen : bsp::kRed, kBg,
                   1);
}

}  // namespace

void SmokeScreen::centerText(int y, const char* text, std::uint16_t fg,
                             std::uint16_t bg, std::uint8_t scale) {
  if (text == nullptr) {
    return;
  }
  const int text_width =
      static_cast<int>(std::strlen(text)) * 8 * static_cast<int>(scale);
  int x = (display_.width() - text_width) / 2;
  if (x < 0) x = 0;
  display_.drawText(x, y, text, fg, bg, scale);
}

void SmokeScreen::drawBoot(const board::BoardProfile& board) {
  display_.fillScreen(bsp::kBlack);
  display_.drawRect(0, 0, display_.width(), display_.height(), bsp::kWhite);
  centerText(40, "FIGLICIOUS", bsp::kCyan, bsp::kBlack, 3);
  centerText(84, "CYD BRINGUP", bsp::kWhite, bsp::kBlack, 2);
  centerText(124, board.name, bsp::kYellow, bsp::kBlack, 1);

  char buffer[80];
  std::snprintf(buffer, sizeof(buffer), "PANEL %s  %dX%d",
                board::panelName(board.display.controller), display_.width(),
                display_.height());
  centerText(140, buffer, bsp::kGrey, bsp::kBlack, 1);
  centerText(174, "DISPLAY  TOUCH  SD", bsp::kGrey, bsp::kBlack, 1);
  centerText(188, "RGB LED  LDR  BOOT", bsp::kGrey, bsp::kBlack, 1);
  centerText(218, "STARTING...", bsp::kGreen, bsp::kBlack, 1);
}

void SmokeScreen::drawPad() {
  display_.drawRect(kPadX, kPadY, kPadW, kPadH, bsp::kGrey);
  const int cx = kPadX + kPadW / 2;
  const int cy = kPadY + kPadH / 2;
  for (int x = kPadX + 4; x < kPadX + kPadW - 4; x += 4) {
    display_.fillRect(x, cy, 2, 1, bsp::kDarkGrey);
  }
  for (int y = kPadY + 4; y < kPadY + kPadH - 4; y += 4) {
    display_.fillRect(cx, y, 1, 2, bsp::kDarkGrey);
  }
}

void SmokeScreen::drawDashboard(const board::BoardProfile& board,
                                const SmokeStatus& status) {
  display_.fillScreen(kBg);
  display_.drawRect(0, 0, display_.width(), display_.height(), bsp::kWhite);

  display_.fillRect(0, 0, display_.width(), 28, bsp::kBlue);
  display_.drawText(8, 4, "CYD BRINGUP", bsp::kWhite, bsp::kBlue, 2);

  const bool all_ok = status.displayOk && status.touchOk && status.sdOk &&
                      status.ledOk && status.ldrOk;
  display_.drawText(display_.width() - 72, 6, all_ok ? "PASS" : "FAIL",
                    all_ok ? bsp::kGreen : bsp::kRed, bsp::kBlue, 2);

  display_.drawText(8, 32, board.name, bsp::kCyan, kBg, 1);
  display_.fillRect(0, 42, display_.width(), 1, bsp::kGrey);

  display_.drawText(kPadX, 48, "TOUCH PAD", bsp::kGrey, kBg, 1);
  drawPad();

  statusLine(display_, 50, "DISPLAY", status.displayOk);
  statusLine(display_, 64, "TOUCH", status.touchOk);
  statusLine(display_, 78, "SD CARD", status.sdOk);
  statusLine(display_, 92, "RGB LED", status.ledOk);
  statusLine(display_, 106, "LDR", status.ldrOk);

  display_.drawText(8, 124, "TX ---- TY ----", bsp::kGrey, kBg, 1);
  display_.drawText(8, 140, "PRESS NO", bsp::kGrey, kBg, 1);
  display_.drawText(8, 156, "BL 80%", bsp::kWhite, kBg, 1);
  display_.drawText(8, 172, "LDR RAW ----", bsp::kGrey, kBg, 1);
  display_.drawText(8, 188, "LDR ---- MV", bsp::kGrey, kBg, 1);

  const int bar_width = display_.width() / 8;
  const int bar_y = display_.height() - 40;
  const std::uint16_t colors[8] = {
      bsp::kRed,  bsp::kGreen,   bsp::kBlue,  bsp::kWhite,
      bsp::kBlack, bsp::kYellow, bsp::kCyan, bsp::kMagenta,
  };
  for (int i = 0; i < 8; ++i) {
    display_.fillRect(i * bar_width, bar_y, bar_width, 40, colors[i]);
  }
  display_.drawRect(0, bar_y - 1, display_.width(), 41, bsp::kWhite);

  lastPadX_ = -1;
  lastPadY_ = -1;
  lastPressed_ = false;
}

void SmokeScreen::updateStatus(const SmokeStatus& status) {
  statusLine(display_, 50, "DISPLAY", status.displayOk);
  statusLine(display_, 64, "TOUCH", status.touchOk);
  statusLine(display_, 78, "SD CARD", status.sdOk);
  statusLine(display_, 92, "RGB LED", status.ledOk);
  statusLine(display_, 106, "LDR", status.ldrOk);
}

void SmokeScreen::eraseTouchMarker() {
  display_.fillRect(kPadX + 1, kPadY + 1, kPadW - 2, kPadH - 2, kBg);
  drawPad();
  lastPadX_ = -1;
  lastPadY_ = -1;
}

void SmokeScreen::updateTouch(const bsp::Touch::Sample& sample, int padX,
                              int padY) {
  char buffer[40];
  std::snprintf(buffer, sizeof(buffer), "TX %4u TY %4u",
                static_cast<unsigned>(sample.rawX),
                static_cast<unsigned>(sample.rawY));
  display_.drawText(8, 124, buffer,
                    sample.pressed ? bsp::kYellow : bsp::kGrey, kBg, 1);
  std::snprintf(buffer, sizeof(buffer), "PRESS %s",
                sample.pressed ? "YES" : "NO");
  display_.drawText(8, 140, buffer,
                    sample.pressed ? bsp::kGreen : bsp::kGrey, kBg, 1);

  if (!sample.pressed) {
    if (lastPressed_) {
      eraseTouchMarker();
    }
    lastPressed_ = false;
    return;
  }

  if (padX < kPadX + 3) padX = kPadX + 3;
  if (padX > kPadX + kPadW - 4) padX = kPadX + kPadW - 4;
  if (padY < kPadY + 3) padY = kPadY + 3;
  if (padY > kPadY + kPadH - 4) padY = kPadY + kPadH - 4;

  if (!lastPressed_ || padX != lastPadX_ || padY != lastPadY_) {
    eraseTouchMarker();
    display_.fillRect(padX - 3, padY - 3, 7, 7, bsp::kYellow);
    lastPadX_ = padX;
    lastPadY_ = padY;
  }
  lastPressed_ = true;
}

void SmokeScreen::updateLdr(std::uint16_t raw, std::uint16_t millivolts) {
  char buffer[40];
  std::snprintf(buffer, sizeof(buffer), "LDR RAW %4u", static_cast<unsigned>(raw));
  display_.drawText(8, 172, buffer, bsp::kWhite, kBg, 1);
  std::snprintf(buffer, sizeof(buffer), "LDR %4u MV",
                static_cast<unsigned>(millivolts));
  display_.drawText(8, 188, buffer, bsp::kWhite, kBg, 1);
}

void SmokeScreen::updateBacklight(std::uint8_t percent) {
  char buffer[24];
  std::snprintf(buffer, sizeof(buffer), "BL %3u%%", static_cast<unsigned>(percent));
  display_.drawText(8, 156, buffer, bsp::kWhite, kBg, 1);
}

}  // namespace figlicious::ui
