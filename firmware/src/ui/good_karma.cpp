#include "ui/good_karma.hpp"

#include "bsp/color.hpp"
#include "bsp/display.hpp"

namespace figlicious::ui {

void drawGoodKarma(bsp::Display& display) {
  display.drawText(8, 60, "OK KARMA", bsp::kYellow, bsp::kNavy, 2);
  display.drawText(8, 98, "Kindness only. Radio stays idle.", bsp::kWhite,
                   bsp::kNavy, 1);
  display.drawText(8, 118, "No scanning or transmission.", bsp::kWhite,
                   bsp::kNavy, 1);
  display.drawText(8, 190, "BACK TO WIFI [TAP]", bsp::kCyan, bsp::kNavy, 1);
}

}  // namespace figlicious::ui
