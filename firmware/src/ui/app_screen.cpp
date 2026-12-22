#include "ui/app_screen.hpp"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>

#include "bsp/display.hpp"
#include "ui/brand_assets.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::ui {
namespace {

constexpr std::uint16_t rgb565(unsigned r, unsigned g, unsigned b) {
  return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

struct Theme {
  std::uint16_t bg, card, elevated, brand, amber, ink, muted, outline, divider;
  std::uint16_t leaf, mapBase, mapBlock, mapRoad, mapPark, onBrand, onAmber;
  std::uint16_t heading, data, highlight, control, chipBg, chipInk;
  std::uint16_t chipActiveBg, chipActiveInk, toggleOff, toggleOn, toggleKnob;
  std::uint16_t toggleKnobOn, footerInk, mapRoute, mapWifi, mapBle, mapOpen;
  std::uint16_t trackOnBrand, barTrack;
  std::uint16_t badgeBg, badgeInk, chartArea, popoverBg, popoverOutline;
  std::uint16_t switchOn, switchOff, switchKnob, subTabBg, subTabInk;
  std::uint16_t tabActiveBg, tabActiveInk, cardBorder;
};

// Fig & Cream (light) and Dark Fig palettes derived from the mockups.
constexpr Theme kLight{
    rgb565(0xFA, 0xF5, 0xEE),  // bg canvas
    rgb565(0xFF, 0xFB, 0xF5),  // card
    rgb565(0xF3, 0xE8, 0xD8),  // elevated
    rgb565(0x4A, 0x15, 0x4B),  // brand
    rgb565(0xF2, 0x8C, 0x1E),  // amber
    rgb565(0x24, 0x10, 0x24),  // ink
    rgb565(0x7E, 0x5B, 0x78),  // muted
    rgb565(0xEA, 0xDC, 0xC9),  // outline
    rgb565(0xEF, 0xE3, 0xD3),  // divider
    rgb565(0x6E, 0x8B, 0x34),  // leaf
    rgb565(0xEC, 0xE4, 0xD2),  // map base
    rgb565(0xF7, 0xF2, 0xE6),  // map block
    rgb565(0xFF, 0xFD, 0xF8),  // map road
    rgb565(0xD6, 0xDF, 0xBC),  // map park
    rgb565(0xFF, 0xF7, 0xEC),  // on brand
    rgb565(0x3B, 0x16, 0x06),  // on amber
    rgb565(0x4A, 0x15, 0x4B),  // heading
    rgb565(0x4A, 0x15, 0x4B),  // data
    rgb565(0x7B, 0x2D, 0x75),  // highlight
    rgb565(0x4A, 0x15, 0x4B),  // control
    rgb565(0xF3, 0xE8, 0xD8),  // chip background
    rgb565(0x4A, 0x15, 0x4B),  // chip ink
    rgb565(0xF2, 0x8C, 0x1E),  // active chip background
    rgb565(0x3B, 0x16, 0x06),  // active chip ink
    rgb565(0xD8, 0xCC, 0xBC),  // toggle off
    rgb565(0x7C, 0x9A, 0x2B),  // toggle on
    rgb565(0xFF, 0xFD, 0xF8),  // toggle knob
    rgb565(0xFF, 0xFF, 0xFF),  // toggle knob on
    rgb565(0xFF, 0xF3, 0xE2),  // footer inactive
    rgb565(0xF2, 0x8C, 0x1E),  // map route
    rgb565(0x4A, 0x15, 0x4B),  // map Wi-Fi marker
    rgb565(0xF2, 0x8C, 0x1E),  // map BLE marker
    rgb565(0x6E, 0x8B, 0x34),  // map open marker
    rgb565(0xE6, 0xCD, 0xB8),  // track on brand
    rgb565(0xEF, 0xE3, 0xD3),  // bar track
    rgb565(0x6F, 0x8C, 0x25),  // badge background
    rgb565(0xFF, 0xF8, 0xEC),  // badge ink
    rgb565(0xEE, 0xDF, 0xE6),  // chart area
    rgb565(0xFB, 0xF5, 0xED),  // popover background
    rgb565(0xE1, 0xD2, 0xBD),  // popover outline
    rgb565(0x7C, 0x9A, 0x2B),  // switch on
    rgb565(0xC9, 0xBF, 0xB2),  // switch off
    rgb565(0xFF, 0xFF, 0xFF),  // switch knob
    rgb565(0xF4, 0xE9, 0xD8),  // sub-tab background
    rgb565(0x4A, 0x15, 0x4B),  // sub-tab ink
    rgb565(0xF2, 0x8C, 0x1E),  // active footer tile
    rgb565(0x3B, 0x16, 0x06),  // active footer ink
    rgb565(0xEA, 0xDC, 0xC9)   // card border
};

constexpr Theme kDark{
    rgb565(0x1B, 0x10, 0x1B), rgb565(0x2B, 0x1B, 0x2B),
    rgb565(0x38, 0x26, 0x38), rgb565(0x34, 0x10, 0x30),
    rgb565(0xF5, 0x9E, 0x2D), rgb565(0xF8, 0xED, 0xF3),
    rgb565(0xC9, 0xB0, 0xCA), rgb565(0x5A, 0x3F, 0x58),
    rgb565(0x4B, 0x33, 0x4A), rgb565(0x9D, 0xBB, 0x55),
    rgb565(0x2A, 0x25, 0x30), rgb565(0x38, 0x26, 0x38),
    rgb565(0x49, 0x3B, 0x4C), rgb565(0x30, 0x40, 0x2A),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0x2A, 0x10, 0x2A),
    rgb565(0xF7, 0xE8, 0xF2), rgb565(0xF7, 0xE8, 0xF2),
    rgb565(0xD7, 0xAC, 0xD6), rgb565(0xD7, 0xAC, 0xD6),
    rgb565(0x38, 0x26, 0x38), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0xF5, 0x9E, 0x2D), rgb565(0x2A, 0x10, 0x2A),
    rgb565(0x5A, 0x43, 0x58), rgb565(0x7C, 0x9A, 0x2B),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0xFF, 0xFF, 0xFF),
    rgb565(0xF3, 0xE4, 0xEE), rgb565(0xF5, 0x9E, 0x2D),
    rgb565(0xD7, 0xAC, 0xD6), rgb565(0xF5, 0x9E, 0x2D),
    rgb565(0x9D, 0xBB, 0x55), rgb565(0x6E, 0x47, 0x6E),
    rgb565(0x4B, 0x33, 0x4A), rgb565(0x70, 0x8A, 0x2A),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0x43, 0x28, 0x44),
    rgb565(0x2B, 0x1B, 0x2B), rgb565(0x5A, 0x3F, 0x58),
    rgb565(0x7C, 0x9A, 0x2B), rgb565(0x5A, 0x43, 0x58),
    rgb565(0xFF, 0xF7, 0xEE), rgb565(0x38, 0x26, 0x38),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0xA3, 0x5A, 0x1E),
    rgb565(0xFF, 0xCB, 0x70), rgb565(0x5A, 0x3F, 0x58)
};

const Theme& themeFor(bool dark) { return dark ? kDark : kLight; }

bool intersects(Rect a, Rect b) {
  return a.x < b.x + b.w && a.x + a.w > b.x &&
         a.y < b.y + b.h && a.y + a.h > b.y;
}

Rect intersect(Rect a, Rect b) {
  const int x0 = std::max(a.x, b.x);
  const int y0 = std::max(a.y, b.y);
  const int x1 = std::min(a.x + a.w, b.x + b.w);
  const int y1 = std::min(a.y + a.h, b.y + b.h);
  return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

Rect inset(Rect r, int amount) {
  return {r.x + amount, r.y + amount, r.w - 2 * amount, r.h - 2 * amount};
}

int strLen(const char* s) { return s == nullptr ? 0 : static_cast<int>(std::strlen(s)); }

class Canvas {
 public:
  explicit Canvas(bsp::Display& display)
      : display_(display), clip_{0, 0, display.width(), display.height()} {}

  void clip(Rect r) { clip_ = intersect(r, {0, 0, display_.width(), display_.height()}); }
  void clipIntersect(Rect r) {
    clip_ = intersect(clip_, intersect(r, {0, 0, display_.width(), display_.height()}));
  }
  void clearClip() { clip_ = {0, 0, display_.width(), display_.height()}; }
  // When repainting the area behind a dismissed overlay, glyph cells that only
  // partially intersect the clip must still be redrawn at their original
  // position so no stale overlay pixels remain. This is safe because the
  // underlying page is unchanged, so the overhanging pixels reproduce the same
  // content that was already there.
  void setRestoreUnderlay(bool on) { restoreUnderlay_ = on; }
  Rect currentClip() const { return clip_; }

  void fill(Rect r, std::uint16_t color) {
    if (error_ != ESP_OK) return;
    const Rect c = intersect(r, clip_);
    if (c.w <= 0 || c.h <= 0) return;
    error_ = display_.fillRect(c.x, c.y, c.w, c.h, color);
  }
  void border(Rect r, std::uint16_t color) {
    if (r.w <= 0 || r.h <= 0) return;
    fill({r.x, r.y, r.w, 1}, color);
    fill({r.x, r.y + r.h - 1, r.w, 1}, color);
    fill({r.x, r.y, 1, r.h}, color);
    fill({r.x + r.w - 1, r.y, 1, r.h}, color);
  }
  void bitmap(int x, int y, int w, int h, const std::uint16_t* pixels, int scale) {
    if (error_ != ESP_OK) return;
    const Rect r{x, y, w * scale, h * scale};
    if (!intersects(r, clip_)) return;
    if (r.x < clip_.x || r.y < clip_.y || r.x + r.w > clip_.x + clip_.w ||
        r.y + r.h > clip_.y + clip_.h) {
      return;
    }
    error_ = display_.drawBitmap(x, y, w, h, pixels, scale);
  }

  // 8x8 font, used for headings and device names.
  void text(Rect r, const char* value, std::uint16_t fg, std::uint16_t bg,
            int scale = 1, bool centered = false) {
    if (error_ != ESP_OK || value == nullptr || scale < 1) return;
    const int cell = 8 * scale;
    if (r.w < cell || r.h < cell) return;
    const int y = r.y + (r.h - cell) / 2;
    const std::size_t length =
        std::min(std::strlen(value), static_cast<std::size_t>(r.w / cell));
    if (length == 0) return;
    const int baseX =
        centered ? r.x + (r.w - static_cast<int>(length) * cell) / 2 : r.x;
    if (restoreUnderlay_) {
      if (y + cell <= clip_.y || y >= clip_.y + clip_.h) return;
      const int textRight = baseX + static_cast<int>(length) * cell;
      if (textRight <= clip_.x || baseX >= clip_.x + clip_.w) return;
      const int visLeft = std::max(baseX, clip_.x);
      const int visRight = std::min(textRight, clip_.x + clip_.w);
      std::size_t first = static_cast<std::size_t>((visLeft - baseX) / cell);
      std::size_t last = static_cast<std::size_t>(
          (visRight - baseX + cell - 1) / cell);
      if (first > length) first = length;
      if (last > length) last = length;
      if (last <= first) return;
      char clipped[96];
      const std::size_t count =
          std::min<std::size_t>(last - first, sizeof(clipped) - 1);
      std::memcpy(clipped, value + first, count);
      clipped[count] = '\0';
      error_ = display_.drawText(baseX + static_cast<int>(first) * cell, y,
                                 clipped, fg, bg,
                                 static_cast<std::uint8_t>(scale));
      return;
    }
    const int left = std::max(r.x, clip_.x);
    const int right = std::min(r.x + r.w, clip_.x + clip_.w);
    if (right - left < cell) return;
    if (y < clip_.y || y + cell > clip_.y + clip_.h) return;
    char clipped[96];
    const std::size_t visible = std::min<std::size_t>(
        sizeof(clipped) - 1,
        static_cast<std::size_t>((right - left) / cell));
    const std::size_t show = std::min(length, visible);
    if (show == 0) return;
    std::memcpy(clipped, value, show);
    clipped[show] = '\0';
    const int x = centered
                      ? left + (right - left - static_cast<int>(show) * cell) / 2
                      : left;
    error_ = display_.drawText(x, y, clipped, fg, bg,
                               static_cast<std::uint8_t>(scale));
  }

  // Compact 5x7 font with 6 px advance (5 px condensed for long labels).
  void tiny(Rect r, const char* value, std::uint16_t fg, std::uint16_t bg,
            int scale = 1, bool centered = false, int spacing = 6) {
    if (error_ != ESP_OK || value == nullptr || scale < 1) return;
    if (spacing < 5) spacing = 5;
    const int cellW = spacing * scale;
    const int cellH = 8 * scale;
    if (r.w < cellW || r.h < cellH) return;
    const int y = r.y + (r.h - cellH) / 2;
    const std::size_t length =
        std::min(std::strlen(value), static_cast<std::size_t>(r.w / cellW));
    if (length == 0) return;
    const int baseX =
        centered ? r.x + (r.w - static_cast<int>(length) * cellW) / 2 : r.x;
    if (restoreUnderlay_) {
      if (y + cellH <= clip_.y || y >= clip_.y + clip_.h) return;
      const int textRight = baseX + static_cast<int>(length) * cellW;
      if (textRight <= clip_.x || baseX >= clip_.x + clip_.w) return;
      const int visLeft = std::max(baseX, clip_.x);
      const int visRight = std::min(textRight, clip_.x + clip_.w);
      std::size_t first = static_cast<std::size_t>((visLeft - baseX) / cellW);
      std::size_t last = static_cast<std::size_t>(
          (visRight - baseX + cellW - 1) / cellW);
      if (first > length) first = length;
      if (last > length) last = length;
      if (last <= first) return;
      char clipped[128];
      const std::size_t count =
          std::min<std::size_t>(last - first, sizeof(clipped) - 1);
      std::memcpy(clipped, value + first, count);
      clipped[count] = '\0';
      error_ = display_.drawTinyText(baseX + static_cast<int>(first) * cellW, y,
                                     clipped, fg, bg,
                                     static_cast<std::uint8_t>(scale),
                                     static_cast<std::uint8_t>(spacing));
      return;
    }
    const int left = std::max(r.x, clip_.x);
    const int right = std::min(r.x + r.w, clip_.x + clip_.w);
    if (right - left < cellW) return;
    if (y < clip_.y || y + cellH > clip_.y + clip_.h) return;
    char clipped[128];
    const std::size_t maxChars = std::min<std::size_t>(
        sizeof(clipped) - 1,
        static_cast<std::size_t>((right - left) / cellW));
    const std::size_t show = std::min(length, maxChars);
    if (show == 0) return;
    std::memcpy(clipped, value, show);
    clipped[show] = '\0';
    const int x = centered
                      ? left + (right - left - static_cast<int>(show) * cellW) / 2
                      : left;
    error_ = display_.drawTinyText(x, y, clipped, fg, bg,
                                   static_cast<std::uint8_t>(scale),
                                   static_cast<std::uint8_t>(spacing));
  }

  void tinyRight(Rect r, const char* value, std::uint16_t fg,
                 std::uint16_t bg, int scale = 1, int spacing = 6) {
    if (value == nullptr) return;
    const int advance = spacing * scale;
    const int textW = strLen(value) * advance;
    tiny({r.x + r.w - textW, r.y, textW, r.h}, value, fg, bg, scale, false,
         spacing);
  }

  int textWidth8(const char* value, int scale = 1) const {
    return strLen(value) * 8 * scale;
  }
  int textWidthTiny(const char* value, int scale = 1, int spacing = 6) const {
    return strLen(value) * spacing * scale;
  }
  int error() const { return error_; }

 private:
  bsp::Display& display_;
  Rect clip_;
  bool restoreUnderlay_{false};
  esp_err_t error_{ESP_OK};
};

void panel(Canvas& canvas, Rect r, const Theme& theme, std::uint16_t fill,
           std::uint16_t border) {
  (void)theme;
  canvas.fill(r, fill);
  if (border != 0) canvas.border(r, border);
}

void buttonTiny(Canvas& canvas, Rect r, const char* label, const Theme& theme,
                bool primary, bool enabled, int u, bool outline = false) {
  std::uint16_t fill;
  std::uint16_t fg;
  std::uint16_t border;
  if (!enabled) {
    fill = theme.card;
    fg = theme.muted;
    border = theme.divider;
  } else if (outline) {
    fill = theme.card;
    fg = theme.ink;
    border = theme.outline;
  } else if (primary) {
    fill = theme.amber;
    fg = theme.onAmber;
    border = theme.amber;
  } else {
    fill = theme.brand;
    fg = theme.onBrand;
    border = theme.brand;
  }
  canvas.fill(r, fill);
  canvas.border(r, border);
  canvas.tiny(r, label, fg, fill, u, true);
}

void chip(Canvas& canvas, Rect r, const char* label, const Theme& theme,
          bool active, int u) {
  const std::uint16_t fill = active ? theme.chipActiveBg : theme.chipBg;
  const std::uint16_t fg = active ? theme.chipActiveInk : theme.chipInk;
  canvas.fill(r, fill);
  canvas.border(r, active ? theme.chipActiveBg : theme.outline);
  canvas.tiny(r, label, fg, fill, u, true);
}

void toggleSwitch(Canvas& canvas, Rect r, bool on, bool enabled,
                  const Theme& theme) {
  const std::uint16_t track = enabled && on ? theme.toggleOn : theme.toggleOff;
  const std::uint16_t knob = enabled && on ? theme.toggleKnobOn : theme.toggleKnob;
  canvas.fill(r, track);
  const int knobW = r.h - 2;
  const int knobX = on ? r.x + r.w - knobW - 1 : r.x + 1;
  canvas.fill({knobX, r.y + 1, knobW, r.h - 2}, knob);
  if (!enabled) {
    canvas.fill({r.x + r.w - 2, r.y, 1, r.h}, theme.divider);
  }
}

void scrollbar(Canvas& canvas, Rect area, int totalHeight, int scroll, int u,
               const Theme& theme) {
  if (totalHeight <= area.h || area.h <= 0) return;
  const int trackWidth = 2 * u;
  const int x = area.x + area.w - trackWidth;
  canvas.fill({x, area.y, trackWidth, area.h}, theme.divider);
  int thumb = area.h * area.h / totalHeight;
  if (thumb < 10 * u) thumb = 10 * u;
  if (thumb > area.h) thumb = area.h;
  const int travel = area.h - thumb;
  const int maxScrollValue = totalHeight - area.h;
  const int y = area.y + (maxScrollValue > 0 ? travel * scroll / maxScrollValue : 0);
  canvas.fill({x, y, trackWidth, thumb}, theme.muted);
}

void formatDuration(std::uint32_t seconds, char* out, std::size_t size) {
  const std::uint32_t h = seconds / 3600;
  const std::uint32_t m = (seconds / 60) % 60;
  const std::uint32_t s = seconds % 60;
  std::snprintf(out, size, "%02lu:%02lu:%02lu",
                static_cast<unsigned long>(h), static_cast<unsigned long>(m),
                static_cast<unsigned long>(s));
}

void drawChevron(Canvas& canvas, int x, int y, bool up, std::uint16_t color,
                 int u) {
  // Small 8x5 pixel chevron drawn with short strokes.
  if (up) {
    canvas.fill({x, y + 4 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 2 * u, y + 3 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 4 * u, y + 2 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 2 * u, y + 1 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 6 * u, y + 4 * u, 2 * u, 1 * u}, color);
  } else {
    canvas.fill({x, y + 1 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 2 * u, y + 2 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 4 * u, y + 3 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 2 * u, y + 4 * u, 2 * u, 1 * u}, color);
    canvas.fill({x + 6 * u, y + 1 * u, 2 * u, 1 * u}, color);
  }
}

void drawWifiIcon(Canvas& canvas, int x, int y, int u, std::uint16_t color) {
  // Three arcs + dot, 10x9 units.
  canvas.fill({x + 4 * u, y + 7 * u, 2 * u, 2 * u}, color);
  canvas.fill({x + 3 * u, y + 3 * u, 4 * u, 1 * u}, color);
  canvas.fill({x + 1 * u, y + 2 * u, 2 * u, 1 * u}, color);
  canvas.fill({x + 7 * u, y + 2 * u, 2 * u, 1 * u}, color);
  canvas.fill({x, y, 2 * u, 2 * u}, color);
  canvas.fill({x + 8 * u, y, 2 * u, 2 * u}, color);
}

void drawBleIcon(Canvas& canvas, int x, int y, int u, std::uint16_t color) {
  canvas.fill({x + 4 * u, y, 2 * u, 10 * u}, color);
  canvas.fill({x + 2 * u, y + 2 * u, 2 * u, 1 * u}, color);
  canvas.fill({x + 1 * u, y + 3 * u, 1 * u, 1 * u}, color);
  canvas.fill({x + 2 * u, y + 4 * u, 2 * u, 1 * u}, color);
  canvas.fill({x + 4 * u, y + 4 * u, 2 * u, 2 * u}, color);
  canvas.fill({x + 6 * u, y + 3 * u, 2 * u, 1 * u}, color);
  canvas.fill({x + 7 * u, y + 2 * u, 1 * u, 1 * u}, color);
  canvas.fill({x + 1 * u, y + 6 * u, 1 * u, 1 * u}, color);
  canvas.fill({x + 2 * u, y + 7 * u, 2 * u, 1 * u}, color);
  canvas.fill({x + 7 * u, y + 7 * u, 1 * u, 1 * u}, color);
  canvas.fill({x + 6 * u, y + 6 * u, 2 * u, 1 * u}, color);
  canvas.fill({x + 6 * u, y + 8 * u, 1 * u, 1 * u}, color);
}

void drawDocIcon(Canvas& canvas, Rect box, std::uint16_t color) {
  // Document/list icon used for storage and sessions.
  canvas.border(box, color);
  const int x = box.x + 3;
  const int w = box.w - 6;
  canvas.fill({x, box.y + 4, w, 1}, color);
  canvas.fill({x, box.y + 8, w, 1}, color);
  canvas.fill({x, box.y + 12, w * 2 / 3, 1}, color);
}

void drawCategoryIcon(Canvas& canvas, Rect tile, int category,
                      std::uint16_t color, std::uint16_t bg = kLight.bg) {
  const int u = 1;
  const int x = tile.x + (tile.w - 10 * u) / 2;
  const int y = tile.y + (tile.h - 10 * u) / 2;
  switch (category) {
    case 0:  // Survey & scanning - Wi-Fi arcs
      drawWifiIcon(canvas, x, y, u, color);
      break;
    case 1:  // GNSS & location - folded map
    case 6:  // Map & visualization
      canvas.fill({x, y + 1, 3, 8}, color);
      canvas.fill({x + 4, y, 3, 8}, color);
      canvas.fill({x + 8, y + 1, 2, 8}, color);
      canvas.fill({x + 3, y + 2, 1, 7}, color);
      canvas.fill({x + 7, y + 2, 1, 7}, color);
      break;
    case 2:  // Storage & logging - document
      drawDocIcon(canvas, {x, y, 10, 10}, color);
      break;
    case 3:  // API integrations - upload arrow
      canvas.fill({x + 4, y, 2, 8}, color);
      canvas.fill({x + 2, y + 2, 2, 2}, color);
      canvas.fill({x + 6, y + 3, 2, 1}, color);
      canvas.fill({x + 1, y + 6, 2, 1}, color);
      canvas.fill({x + 7, y + 6, 2, 1}, color);
      canvas.fill({x, y + 8, 10, 1}, color);
      break;
    case 4:  // Network & connectivity - Wi-Fi
      drawWifiIcon(canvas, x, y, u, color);
      break;
    case 5:  // Display & appearance - monitor
      canvas.border({x, y, 10, 7}, color);
      canvas.fill({x + 3, y + 8, 4, 1}, color);
      canvas.fill({x + 2, y + 9, 6, 1}, color);
      break;
    case 7:  // Sounds & notifications - bell / gear
      canvas.fill({x + 4, y, 2, 1}, color);
      canvas.fill({x + 2, y + 2, 6, 5}, color);
      canvas.fill({x + 1, y + 6, 8, 1}, color);
      canvas.fill({x + 4, y + 8, 2, 1}, color);
      break;
    case 8:  // Power management - battery
      canvas.border({x, y + 1, 8, 8}, color);
      canvas.fill({x + 8, y + 3, 2, 4}, color);
      canvas.fill({x + 2, y + 4, 4, 1}, color);
      canvas.fill({x + 3, y + 3, 2, 3}, color);
      break;
    case 9:  // Hardware & peripherals - chip
      canvas.border({x + 2, y + 2, 6, 6}, color);
      canvas.fill({x + 1, y, 1, 2}, color);
      canvas.fill({x + 4, y, 1, 2}, color);
      canvas.fill({x + 7, y, 1, 2}, color);
      canvas.fill({x + 1, y + 8, 1, 2}, color);
      canvas.fill({x + 4, y + 8, 1, 2}, color);
      canvas.fill({x + 7, y + 8, 1, 2}, color);
      break;
    case 10:  // Privacy & security - check
      canvas.fill({x + 1, y + 5, 2, 2}, color);
      canvas.fill({x + 3, y + 7, 2, 2}, color);
      canvas.fill({x + 5, y + 3, 2, 2}, color);
      canvas.fill({x + 7, y + 1, 2, 2}, color);
      break;
    case 11:  // System & maintenance - gear
      canvas.fill({x + 3, y + 1, 4, 8}, color);
      canvas.fill({x + 1, y + 3, 8, 4}, color);
      canvas.fill({x + 4, y + 4, 2, 2}, bg);
      break;
    case 12:  // About Figlicious - grid
      canvas.fill({x, y, 4, 4}, color);
      canvas.fill({x + 6, y, 4, 4}, color);
      canvas.fill({x, y + 6, 4, 4}, color);
      canvas.fill({x + 6, y + 6, 4, 4}, color);
      break;
    default:
      canvas.border({x + 1, y + 1, 8, 8}, color);
      break;
  }
}

void drawTabIcon(Canvas& canvas, Rect box, int index, std::uint16_t color) {
  // Draw a 12x12-unit icon centered in box. The caller sizes box to 12*unit.
  const int x = box.x;
  const int y = box.y;
  const int u = box.w >= 24 ? 2 : 1;
  switch (index) {
    case 0:  // Overview - house
      canvas.fill({x + 5 * u, y + u, 2 * u, u}, color);
      canvas.fill({x + 3 * u, y + 2 * u, 6 * u, u}, color);
      canvas.fill({x + u, y + 3 * u, 10 * u, u}, color);
      canvas.fill({x + 2 * u, y + 4 * u, 8 * u, 6 * u}, color);
      canvas.fill({x + 5 * u, y + 6 * u, 2 * u, 4 * u}, kLight.brand);
      break;
    case 1:  // Wardrive - car
      canvas.fill({x + 3 * u, y + 2 * u, 6 * u, 2 * u}, color);
      canvas.fill({x + 2 * u, y + 4 * u, 8 * u, 4 * u}, color);
      canvas.fill({x + u, y + 5 * u, 10 * u, 2 * u}, color);
      canvas.fill({x + 2 * u, y + 8 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 8 * u, y + 8 * u, 2 * u, 2 * u}, color);
      break;
    case 2:  // Wi-Fi
      drawWifiIcon(canvas, x + u, y + u, u, color);
      break;
    case 3:  // Bluetooth
      drawBleIcon(canvas, x + u, y + u, u, color);
      break;
    case 4:  // Drone
      canvas.fill({x + 5 * u, y + 5 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 2 * u, y + 2 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 8 * u, y + 2 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 2 * u, y + 8 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 8 * u, y + 8 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 3 * u, y + 3 * u, u, u}, color);
      canvas.fill({x + 8 * u, y + 3 * u, u, u}, color);
      canvas.fill({x + 3 * u, y + 8 * u, u, u}, color);
      canvas.fill({x + 8 * u, y + 8 * u, u, u}, color);
      canvas.fill({x + 4 * u, y + 5 * u, u, u}, color);
      canvas.fill({x + 7 * u, y + 5 * u, u, u}, color);
      canvas.fill({x + 5 * u, y + 4 * u, 2 * u, u}, color);
      canvas.fill({x + 5 * u, y + 7 * u, 2 * u, u}, color);
      break;
    case 5:  // LoRa - antenna tower
      canvas.fill({x + 5 * u, y + 4 * u, 2 * u, 8 * u}, color);
      canvas.fill({x + 3 * u, y + 10 * u, 6 * u, u}, color);
      canvas.fill({x + 4 * u, y + 2 * u, u, 2 * u}, color);
      canvas.fill({x + 7 * u, y + 2 * u, u, 2 * u}, color);
      canvas.fill({x + 3 * u, y + u, u, u}, color);
      canvas.fill({x + 8 * u, y + u, u, u}, color);
      canvas.fill({x + 2 * u, y, u, u}, color);
      canvas.fill({x + 9 * u, y, u, u}, color);
      break;
    default:
      canvas.fill({x + 3 * u, y + 3 * u, 6 * u, 6 * u}, color);
      break;
  }
  (void)index;
}

void drawPageTitleIcon(Canvas& canvas, int x, int y, int u, int pageIndex,
                       std::uint16_t color) {
  switch (pageIndex) {
    case 1: {  // Wardrive location pin
      canvas.fill({x + 3 * u, y, 4 * u, 2 * u}, color);
      canvas.fill({x + 2 * u, y + 2 * u, 6 * u, 3 * u}, color);
      canvas.fill({x + 3 * u, y + 5 * u, 4 * u, 2 * u}, color);
      canvas.fill({x + 4 * u, y + 7 * u, 2 * u, 2 * u}, color);
      canvas.fill({x + 4 * u, y + 2 * u, 2 * u, 2 * u}, kLight.bg);
      break;
    }
    case 2: drawWifiIcon(canvas, x + u, y + u, u, color); break;
    case 3: drawBleIcon(canvas, x + u, y + u, u, color); break;
    case 4:
      drawTabIcon(canvas, {x, y, 12 * u, 12 * u}, 4, color);
      break;
    case 5:
      drawTabIcon(canvas, {x, y, 12 * u, 12 * u}, 5, color);
      break;
    default: break;
  }
}

void drawChevronRight(Canvas& canvas, int x, int y, std::uint16_t color, int u) {
  canvas.fill({x, y, u, u}, color);
  canvas.fill({x + u, y + u, u, u}, color);
  canvas.fill({x + 2 * u, y + 2 * u, u, u}, color);
  canvas.fill({x + u, y + 3 * u, u, u}, color);
  canvas.fill({x, y + 4 * u, u, u}, color);
}

void drawSignalBars(Canvas& canvas, int x, int y, int level, int u,
                    const Theme& theme) {
  for (int i = 0; i < 4; ++i) {
    const int h = (i + 1) * 2 * u;
    const std::uint16_t c = i < level ? (level >= 3 ? theme.leaf : theme.amber)
                                      : theme.barTrack;
    canvas.fill({x + i * 3 * u, y + 8 * u - h, 2 * u, h}, c);
  }
}

void drawBatteryIcon(Canvas& canvas, int x, int y, int u, int percent,
                     const Theme& theme) {
  const std::uint16_t c = percent <= 20 && percent != 255 ? theme.amber : theme.leaf;
  canvas.border({x, y, 8 * u, 6 * u}, c);
  canvas.fill({x + 8 * u, y + 2 * u, 2 * u, 2 * u}, c);
  int fillUnits = percent == 255 ? 0 : percent * 5 / 100;
  if (fillUnits < 0) fillUnits = 0;
  if (fillUnits > 5) fillUnits = 5;
  if (fillUnits > 0) canvas.fill({x + 2 * u, y + 2 * u, fillUnits * u, 2 * u}, c);
}

void drawSdIcon(Canvas& canvas, int x, int y, int u, bool ok,
                const Theme& theme) {
  const std::uint16_t c = ok ? theme.leaf : theme.muted;
  canvas.fill({x + u, y, 6 * u, 9 * u}, c);
  canvas.fill({x + 7 * u, y + u, u, 2 * u}, c);
  canvas.fill({x + 2 * u, y + 3 * u, u, 2 * u}, theme.brand);
  canvas.fill({x + 4 * u, y + 3 * u, u, 2 * u}, theme.brand);
  canvas.fill({x + 2 * u, y + 6 * u, 4 * u, u}, theme.brand);
}

void drawGpsPinIcon(Canvas& canvas, int x, int y, int u, bool fix,
                    const Theme& theme) {
  const std::uint16_t c = fix ? theme.leaf : theme.muted;
  canvas.fill({x + 2 * u, y, 4 * u, 2 * u}, c);
  canvas.fill({x + u, y + 2 * u, 6 * u, 3 * u}, c);
  canvas.fill({x + 2 * u, y + 5 * u, 4 * u, 2 * u}, c);
  canvas.fill({x + 3 * u, y + 7 * u, 2 * u, 2 * u}, c);
  canvas.fill({x + 3 * u, y + 2 * u, 2 * u, 2 * u}, theme.brand);
}

struct HeaderStatusBoxes {
  Rect chevron, batteryText, batteryIcon, sdText, sdIcon, gpsText, gpsIcon;
};

HeaderStatusBoxes headerStatusBoxes(const ScreenLayout& layout) {
  const int u = layout.unit;
  const int headerH = layout.header.h;
  const int lineTop = (headerH - 18 * u) / 2;
  HeaderStatusBoxes boxes{};
  // Right side: chevron first, then battery, SD and GPS blocks right-to-left.
  // The battery field reserves a fixed four-character width so its percentage
  // changes never shift the SD/GPS blocks and can be updated independently.
  boxes.chevron = {layout.width - 13 * u, (headerH - 5 * u) / 2 - u, 10 * u,
                   7 * u};
  int cursor = layout.width - 14 * u;
  boxes.batteryText = {cursor - 20 * u, 0, 20 * u, headerH};
  cursor -= 20 * u + 2 * u;
  boxes.batteryIcon = {cursor - 10 * u, (headerH - 6 * u) / 2, 10 * u, 6 * u};
  cursor -= 10 * u + 2 * u;
  boxes.sdText = {cursor - 10 * u, lineTop, 10 * u, 18 * u};
  cursor -= 10 * u + u;
  boxes.sdIcon = {cursor - 7 * u, (headerH - 9 * u) / 2, 7 * u, 9 * u};
  cursor -= 7 * u + 2 * u;
  boxes.gpsText = {cursor - 15 * u, lineTop, 15 * u, 18 * u};
  cursor -= 15 * u + u;
  boxes.gpsIcon = {cursor - 7 * u, (headerH - 10 * u) / 2, 7 * u, 10 * u};
  return boxes;
}

inline constexpr std::uint8_t kHeaderStatusGps = 1u << 0;
inline constexpr std::uint8_t kHeaderStatusSd = 1u << 1;
inline constexpr std::uint8_t kHeaderStatusBattery = 1u << 2;
inline constexpr std::uint8_t kHeaderStatusChevron = 1u << 3;
inline constexpr std::uint8_t kHeaderStatusAll = 0x0Fu;

void drawHeaderStatusPart(Canvas& canvas, const ScreenLayout& layout,
                          const Snapshot& snapshot, const Theme& theme,
                          bool menuOpen, std::uint8_t parts) {
  const int u = layout.unit;
  const int headerH = layout.header.h;
  const int lineTop = (headerH - 18 * u) / 2;
  const HeaderStatusBoxes boxes = headerStatusBoxes(layout);

  if (parts & kHeaderStatusChevron) {
    canvas.fill(boxes.chevron, theme.brand);
    drawChevron(canvas, layout.width - 11 * u, (headerH - 5 * u) / 2, menuOpen,
                theme.onBrand, u);
  }

  if (parts & kHeaderStatusBattery) {
    canvas.fill(boxes.batteryText, theme.brand);
    char batText[8];
    if (snapshot.batteryPercent == 255) {
      std::snprintf(batText, sizeof(batText), "N/A");
    } else {
      std::snprintf(batText, sizeof(batText), "%u%%", snapshot.batteryPercent);
    }
    canvas.tinyRight(boxes.batteryText, batText, theme.onBrand, theme.brand, u,
                     5);
    canvas.fill(boxes.batteryIcon, theme.brand);
    drawBatteryIcon(canvas, boxes.batteryIcon.x, boxes.batteryIcon.y, u,
                    snapshot.batteryPercent, theme);
  }

  if (parts & kHeaderStatusSd) {
    canvas.fill(boxes.sdText, theme.brand);
    canvas.tiny({boxes.sdText.x, lineTop, boxes.sdText.w, 9 * u}, "SD",
                theme.onBrand, theme.brand, u, false, 5);
    canvas.tiny({boxes.sdText.x, lineTop + 9 * u, boxes.sdText.w, 9 * u},
                snapshot.sdUp ? "OK" : "No",
                snapshot.sdUp ? theme.leaf : theme.muted, theme.brand, u, false,
                5);
    canvas.fill(boxes.sdIcon, theme.brand);
    drawSdIcon(canvas, boxes.sdIcon.x, boxes.sdIcon.y, u, snapshot.sdUp,
               theme);
  }

  if (parts & kHeaderStatusGps) {
    canvas.fill(boxes.gpsText, theme.brand);
    canvas.tiny({boxes.gpsText.x, lineTop, boxes.gpsText.w, 9 * u}, "GPS",
                theme.onBrand, theme.brand, u, false, 5);
    canvas.tiny({boxes.gpsText.x, lineTop + 9 * u, boxes.gpsText.w, 9 * u},
                snapshot.gpsHasFix ? "Fix" : "No",
                snapshot.gpsHasFix ? theme.leaf : theme.muted, theme.brand, u,
                false, 5);
    canvas.fill(boxes.gpsIcon, theme.brand);
    drawGpsPinIcon(canvas, boxes.gpsIcon.x, boxes.gpsIcon.y, u,
                   snapshot.gpsHasFix, theme);
  }
}

void drawHeader(Canvas& canvas, const ScreenLayout& layout,
                const Snapshot& snapshot, const Theme& theme, bool full,
                bool menuOpen) {
  const int u = layout.unit;
  if (full) {
    canvas.fill(layout.header, theme.brand);
    canvas.bitmap(2 * u, u, brand::kBannerDarkWidth, brand::kBannerDarkHeight,
                  brand::kBannerDark, u);
  }
  // Update only the individual status cells so a changing battery/GPS/SD
  // value never blanks the whole right-hand header strip.
  drawHeaderStatusPart(canvas, layout, snapshot, theme, menuOpen,
                       kHeaderStatusAll);
  if (full) canvas.fill({0, layout.header.h - u, layout.width, u}, theme.outline);
}

void drawHeaderPopover(Canvas& canvas, const ScreenLayout& layout,
                       const Snapshot& snapshot, const Theme& theme) {
  const int u = layout.unit;
  const Rect pop = layout.headerPopover();
  canvas.fill(pop, theme.popoverBg);
  canvas.border(pop, theme.popoverOutline);
  // Subtle inner highlight to suggest the rounded mockup popover.
  canvas.fill({pop.x + u, pop.y + u, pop.w - 2 * u, u}, theme.elevated);
  constexpr const char* labels[4] = {"Wi-Fi", "BLE", "LoRa", "Settings"};
  const bool states[4] = {snapshot.wifiEnabled, snapshot.bleEnabled,
                          snapshot.loraActive, false};
  for (int i = 0; i < 4; ++i) {
    const Rect row = layout.headerPopoverRow(i);
    if (i == 3) {
      // Settings row: text only, no switch.
      canvas.tiny({row.x, row.y, row.w, row.h}, labels[i], theme.ink,
                  theme.popoverBg, u, false, 5);
      continue;
    }
    canvas.tiny({row.x, row.y, row.w - 24 * u, row.h}, labels[i], theme.ink,
                theme.popoverBg, u, false, 5);
    const Rect sw = layout.headerSwitch(i);
    const std::uint16_t track = states[i] ? theme.switchOn : theme.switchOff;
    canvas.fill(sw, track);
    const int knobW = sw.h - 2 * u;
    const int knobX = states[i] ? sw.x + sw.w - knobW - u : sw.x + u;
    canvas.fill({knobX, sw.y + u, knobW, sw.h - 2 * u}, theme.switchKnob);
  }
}

void drawHeaderPopoverSwitch(Canvas& canvas, const ScreenLayout& layout,
                             const Snapshot& snapshot, const Theme& theme,
                             int index) {
  if (index < 0 || index >= 3) return;  // Settings row (index 3) has no switch
  const int u = layout.unit;
  const bool states[3] = {snapshot.wifiEnabled, snapshot.bleEnabled,
                          snapshot.loraActive};
  const Rect sw = layout.headerSwitch(index);
  canvas.fill(sw, states[index] ? theme.switchOn : theme.switchOff);
  const int knobW = sw.h - 2 * u;
  const int knobX =
      states[index] ? sw.x + sw.w - knobW - u : sw.x + u;
  canvas.fill({knobX, sw.y + u, knobW, sw.h - 2 * u}, theme.switchKnob);
}

int footerActiveIndex(Page page) {
  switch (page) {
    case Page::Overview: return 0;
    case Page::Wardrive: return 1;
    case Page::Wifi: return 2;
    case Page::Bluetooth: return 3;
    case Page::Drone: return 4;
    case Page::Lora: return 5;
    default: return -1;
  }
}

void drawFooterTab(Canvas& canvas, const ScreenLayout& layout, int index,
                   int active, const Theme& theme) {
  const int u = layout.unit;
  constexpr const char* labels[6] = {"Overview", "Wardrive", "Wi-Fi",
                                     "Bluetooth", "Drone", "LoRa"};
  const Rect tab = layout.tab(index);
  // Keep the amber accent hairline along the top of the footer untouched.
  canvas.fill({tab.x, layout.footer.y + u, tab.w, layout.footer.h - u},
              theme.brand);
  const bool isActive = index == active;
  const std::uint16_t bg = isActive ? theme.tabActiveBg : theme.brand;
  const std::uint16_t ink = isActive ? theme.tabActiveInk : theme.footerInk;
  if (isActive) {
    const Rect tile = inset(tab, 2 * u);
    canvas.fill(tile, theme.tabActiveBg);
    canvas.border(tile, theme.amber);
  }
  const int iconSize = 12 * u;
  const Rect iconBox{tab.x + (tab.w - iconSize) / 2, tab.y + 5 * u,
                     iconSize, iconSize};
  drawTabIcon(canvas, iconBox, index, ink);
  canvas.tiny({tab.x, tab.y + 21 * u, tab.w, 10 * u}, labels[index], ink, bg, u,
              true, 5);
}

void drawFooter(Canvas& canvas, const ScreenLayout& layout, Page page,
                const Theme& theme) {
  const int u = layout.unit;
  canvas.fill(layout.footer, theme.brand);
  canvas.fill({layout.footer.x, layout.footer.y, layout.footer.w, u},
              theme.tabActiveBg);
  const int active = footerActiveIndex(page);
  for (int i = 0; i < 6; ++i)
    drawFooterTab(canvas, layout, i, active, theme);
}

// Repaint only the old and new active footer tiles so switching pages never
// flashes the whole navigation bar.
void drawFooterUpdate(Canvas& canvas, const ScreenLayout& layout, Page oldPage,
                      Page newPage, const Theme& theme) {
  const int oldActive = footerActiveIndex(oldPage);
  const int newActive = footerActiveIndex(newPage);
  if (oldActive == newActive) return;
  if (oldActive >= 0)
    drawFooterTab(canvas, layout, oldActive, newActive, theme);
  if (newActive >= 0)
    drawFooterTab(canvas, layout, newActive, newActive, theme);
}

int drawSplashScreen(bsp::Display& display) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  canvas.fill({0, 0, layout.width, layout.height}, kLight.bg);
  if (layout.width >= 240 && layout.height >= 240) {
    const int u = layout.unit;
    const int logoX = (layout.width - brand::kLogoWidth * u) / 2;
    const int logoY = (layout.height - brand::kLogoHeight * u) / 2;
    canvas.bitmap(logoX, logoY, brand::kLogoWidth, brand::kLogoHeight,
                  brand::kLogo, u);

    // Slogan centered below the logo: deep plum, modest letter spacing,
    // tiny 5x7 font for a vintage small-caps feel.
    constexpr const char* kSlogan = "Your Friendly-ish Information Guzzler";
    const int sloganScale = 1;
    const int sloganSpacing = 8;
    const int sloganTextW =
        static_cast<int>(std::strlen(kSlogan)) * sloganSpacing * sloganScale;
    const int sloganX = (layout.width - sloganTextW) / 2;
    const int sloganY = logoY + brand::kLogoHeight * u + 6 * u;
    canvas.tiny({sloganX, sloganY, sloganTextW, 8 * sloganScale}, kSlogan,
                kLight.brand, kLight.bg, sloganScale, true, sloganSpacing);
  }
  return canvas.error();
}

// ---------------------------------------------------------------------------
// Settings schema (Section 5 of the design specification).
// Every category, field label and grouped API service is represented. Fields
// the CYD hardware or firmware cannot honour report an honest value instead
// of exposing a control that would silently do nothing.
// ---------------------------------------------------------------------------

constexpr const char* kCategoryTitles[kSettingsCategoryCount] = {
    "Survey & scanning",
    "GNSS & location",
    "Storage & logging",
    "API integrations",
    "Network & connectivity",
    "Display & appearance",
    "Map & visualization",
    "Sounds & notifications",
    "Power management",
    "Hardware & peripherals",
    "Privacy & security",
    "System & maintenance",
    "About Figlicious"};

constexpr const char* kCat0Fields[] = {
    "Survey mode", "2.4 GHz Wi-Fi", "5 GHz Wi-Fi", "Bluetooth LE",
    "Scan interval", "Channel dwell (ms)", "Minimum RSSI (dBm)",
    "Include hidden SSIDs", "Filter duplicates", "Channel utilization"};
constexpr const char* kCat1Fields[] = {
    "Enable GNSS", "Receiver", "UART baud rate", "Position update rate",
    "Maximum HDOP", "Require fix for logging", "Record altitude",
    "Record speed and heading", "Distance units"};
constexpr const char* kCat2Fields[] = {
    "Enable SD logging", "Log format", "Log Wi-Fi", "Log Bluetooth",
    "Record survey route", "Automatic session rotation", "Session prefix",
    "Write interval", "Low storage warning (%)"};
constexpr const char* kCat3Fields[] = {
    "Synchronization interval", "Retry failed uploads",
    "Retain local SD copies", "Upload Wi-Fi discoveries",
    "Upload BLE discoveries"};
constexpr const char* kCat4Fields[] = {
    "Network mode", "Hotspot SSID", "Hotspot password", "Hotspot channel",
    "Station SSID", "Station password", "Device hostname", "Enable mDNS"};
constexpr const char* kCat5Fields[] = {
    "Theme", "Screen brightness", "Display timeout", "OLED display",
    "Display orientation", "Compact dashboard", "Reduced motion", "Text size"};
constexpr const char* kCat6Fields[] = {
    "Map style", "Show Wi-Fi markers", "Show BLE markers",
    "Show survey route", "Cluster markers", "Follow current location",
    "Color markers by", "Offline map caching"};
constexpr const char* kCat7Fields[] = {
    "Audible alerts", "Discovery sound", "New network alert", "GPS fix alert",
    "Storage warning", "Battery warning", "Upload notification",
    "Alert frequency"};
constexpr const char* kCat8Fields[] = {
    "Power profile", "Automatic display sleep", "Low battery threshold (%)",
    "Reduce scanning when idle"};
constexpr const char* kCat9Fields[] = {
    "Device profile", "GPS receiver enabled", "MicroSD enabled",
    "Buzzer enabled", "Multifunction button", "Serial diagnostics",
    "Touch calibration"};
constexpr const char* kCat10Fields[] = {
    "Require dashboard authentication", "Mask identifiers on screen",
    "Exclude private networks from exports", "Allow external data uploads",
    "Automatically lock dashboard", "Going Public?"};
constexpr const char* kCat11Fields[] = {
    "Device name", "Time zone", "Time synchronization", "Diagnostic log level",
    "Check firmware updates", "Export / import configuration",
    "View diagnostic logs", "Restart device", "Factory reset"};
constexpr const char* kCat12Fields[] = {
    "Firmware", "Hardware", "Project repository", "Credits & licenses",
    "Good Karma", "Collections EAP"};

struct CategoryDef {
  const char* const* fields;
  int count;
};
constexpr CategoryDef kCategoryDefs[kSettingsCategoryCount] = {
    {kCat0Fields, 10}, {kCat1Fields, 9}, {kCat2Fields, 9}, {kCat3Fields, 5},
    {kCat4Fields, 8},  {kCat5Fields, 8}, {kCat6Fields, 8}, {kCat7Fields, 8},
    {kCat8Fields, 4},  {kCat9Fields, 7}, {kCat10Fields, 6},
    {kCat11Fields, 9}, {kCat12Fields, 5}};

constexpr int kApiCount = kSettingsApiCount;
struct ApiDef {
  const char* name;
  const char* credLabel;
};
constexpr ApiDef kApis[kApiCount] = {
    {"WiGLE", "API token"}, {"WDGWars", "API key"}, {"Wardrift", "API key"}};
constexpr int kApiRowIndexBase = 10;

int categoryFieldCount(int category) {
  return (category >= 0 && category < kSettingsCategoryCount)
             ? kCategoryDefs[category].count
             : 0;
}
const char* fieldLabel(int category, int index) {
  if (category < 0 || category >= kSettingsCategoryCount) return "";
  if (index < 0 || index >= kCategoryDefs[category].count) return "";
  return kCategoryDefs[category].fields[index];
}

enum class FieldControl : std::uint8_t { Info, Switch, Option, Theme, Action };

Action fieldAction(int category, int index) {
  if (category == 0) {
    if (index == 0) return Action::SettingsActive;
    if (index == 1) return Action::SettingsWifi;
    if (index == 3) return Action::SettingsBle;
  } else if (category == 9) {
    if (index == 6) return Action::Calibrate;
  } else if (category == 11) {
    if (index == 7) return Action::RestartPrompt;
  } else if (category == 12) {
    if (index == 4) return Action::GoodKarma;
    if (index == 5) return Action::CollectionsEap;
  } else if (category == 10 && index == 5) {
    return Action::GoingPublic;
  }
  return Action::None;
}

FieldControl fieldControl(int category, int index) {
  if (category == 5 && index == 0) return FieldControl::Theme;
  const Action action = fieldAction(category, index);
  if (action == Action::SettingsWifi || action == Action::SettingsBle)
    return FieldControl::Switch;
  if (action == Action::SettingsActive) return FieldControl::Option;
  if (action != Action::None) return FieldControl::Action;
  return FieldControl::Info;
}

void categorySummary(int category, const Snapshot& snapshot, const UiState& ui,
                     char* out, std::size_t size) {
  const bool wifi = effectiveWifi(snapshot, ui);
  const bool ble = effectiveBle(snapshot, ui);
  const bool active = effectiveActive(snapshot, ui);
  switch (category) {
    case 0:
      if (wifi && ble)
        std::snprintf(out, size, "%s / Wi-Fi + BLE", active ? "Active" : "Passive");
      else if (wifi)
        std::snprintf(out, size, "%s / Wi-Fi only", active ? "Active" : "Passive");
      else if (ble)
        std::snprintf(out, size, "%s / BLE only", active ? "Active" : "Passive");
      else
        std::snprintf(out, size, "%s / radios off", active ? "Active" : "Passive");
      break;
    case 1: std::snprintf(out, size, "Not detected / GPS disabled"); break;
    case 2:
      std::snprintf(out, size, "%s / WiGLE CSV",
                    snapshot.sdUp ? "MicroSD" : "No MicroSD");
      break;
    case 3: std::snprintf(out, size, "WiGLE / WDGWars / Wardrift"); break;
    case 4: std::snprintf(out, size, "Local only / not configured"); break;
    case 5:
      std::snprintf(out, size, "%s", snapshot.darkTheme ? "Dark Fig / Dark"
                                                         : "Fig & Cream / Light");
      break;
    case 6: std::snprintf(out, size, "No offline map / no fix"); break;
    case 7: std::snprintf(out, size, "Unavailable / no buzzer"); break;
    case 8: std::snprintf(out, size, "Performance mode"); break;
    case 9: std::snprintf(out, size, "ESP32 CYD / Hardware profile"); break;
    case 10: std::snprintf(out, size, "Local-first configuration"); break;
    case 11: std::snprintf(out, size, "Firmware / Backup / Diagnostics"); break;
    case 12: std::snprintf(out, size, "Firmware and project information"); break;
    default: if (size > 0) out[0] = '\0'; break;
  }
}

void fieldValue(int category, int index, const Snapshot& snapshot,
                const UiState& ui, char* out, std::size_t size) {
  if (size == 0) return;
  out[0] = '\0';
  auto set = [&](const char* value) { std::snprintf(out, size, "%s", value); };
  switch (category) {
    case 0:
      switch (index) {
        case 0: set(effectiveActive(snapshot, ui) ? "Active" : "Passive"); break;
        case 1: set(effectiveWifi(snapshot, ui) ? "On" : "Off"); break;
        case 2: set("Not supported"); break;
        case 3: set(effectiveBle(snapshot, ui) ? "On" : "Off"); break;
        case 4: set("Continuous"); break;
        case 5: set("N/A"); break;
        case 6: set("N/A"); break;
        case 7: set("Included"); break;
        case 8: set("Bounded"); break;
        default: set("Not supported"); break;
      }
      break;
    case 1:
      if (index == 0) set("No receiver");
      else if (index == 1) set("Not detected");
      else set("N/A");
      break;
    case 2:
      switch (index) {
        case 0: set(snapshot.sdUp ? "On" : "Off"); break;
        case 1: set("WiGLE CSV"); break;
        case 2: set(snapshot.wifiEnabled ? "On" : "Off"); break;
        case 3: set(snapshot.bleEnabled ? "On" : "Off"); break;
        case 4: set("No GNSS"); break;
        case 5: set("Not supported"); break;
        case 6: set("boot-session"); break;
        case 7: set("On export"); break;
        default: set("N/A"); break;
      }
      break;
    case 3:
      switch (index) {
        case 0: set("Manual only"); break;
        case 1: set("N/A"); break;
        case 2: set("Local only"); break;
        case 3: set("Off"); break;
        default: set("Off"); break;
      }
      break;
    case 4:
      if (index == 0) set("Local only");
      else if (index == 1 || index == 4 || index == 6) set("Not configured");
      else if (index == 2 || index == 5) set("Not set");
      else if (index == 3) set("N/A");
      else set("Not supported");
      break;
    case 5:
      switch (index) {
        case 0: set(snapshot.darkTheme ? "Dark Fig" : "Fig & Cream"); break;
        case 1: set("On/off only"); break;
        case 2: set("Never"); break;
        case 3: set("Not present"); break;
        case 4: set("Portrait"); break;
        case 5: set("N/A"); break;
        case 6: set("Static UI"); break;
        default: set("Default"); break;
      }
      break;
    case 6:
      switch (index) {
        case 0: set("No map installed"); break;
        case 1: set("On"); break;
        case 2: set("On"); break;
        case 3: set("No GNSS"); break;
        case 4: set("Not supported"); break;
        case 5: set("No GNSS"); break;
        case 6: set("Device type"); break;
        default: set("Not supported"); break;
      }
      break;
    case 7:
      if (index == 0) set("No buzzer");
      else if (index == 7) set("N/A");
      else set("Unavailable");
      break;
    case 8:
      switch (index) {
        case 0: set("Performance"); break;
        case 1: set("Off"); break;
        case 2: set("N/A"); break;
        default: set("Off"); break;
      }
      break;
    case 9:
      switch (index) {
        case 0: set("ESP32 CYD"); break;
        case 1: set("Not present"); break;
        case 2: set(snapshot.sdUp ? "Ready" : "Not present"); break;
        case 3: set("Not present"); break;
        case 4: set("Boot diagnostic"); break;
        case 5: set("USB serial"); break;
        default: set("Calibrate"); break;
      }
      break;
    case 10:
      switch (index) {
        case 0: set("No dashboard"); break;
        case 1: set("Off"); break;
        case 2: set("Not implemented"); break;
        case 3: set("Off"); break;
        case 5:
          set(snapshot.labOnlyTestsEnabled ? "Lab-only tests on"
                                           : "Lab-only tests off");
          break;
        default: set("N/A"); break;
      }
      break;
    case 11:
      switch (index) {
        case 0: set("Figlicious2"); break;
        case 1: set("UTC"); break;
        case 2: set("N/A"); break;
        case 3: set("Info"); break;
        case 4: set("Not supported"); break;
        case 5: set("Not implemented"); break;
        case 6: set("USB serial"); break;
        case 7: set("Confirm"); break;
        default: set("Not implemented"); break;
      }
      break;
    case 12:
      switch (index) {
        case 0: set("Development"); break;
        case 1: set("ESP32 CYD"); break;
        case 2: set("Offline build"); break;
        case 3: set("See repository"); break;
        default: set("Open"); break;
      }
      break;
    default: break;
  }
}

bool valueLooksUnavailable(const char* value) {
  if (value == nullptr) return true;
  if (std::strcmp(value, "N/A") == 0 || std::strcmp(value, "Unavailable") == 0 ||
      std::strcmp(value, "On/off only") == 0) {
    return true;
  }
  if (std::strncmp(value, "Not ", 4) == 0) return true;
  if (std::strncmp(value, "No ", 3) == 0) return true;
  return false;
}

struct SettingsRow {
  Rect rect;
  std::uint8_t kind;
  std::uint8_t category;
  std::uint8_t index;
  Action action;
};

enum RowKind : std::uint8_t {
  kRowHeading = 0,
  kRowSearch,
  kRowConfig,
  kRowCategory,
  kRowField,
  kRowApiHeader,
  kRowApiField,
  kRowPending,
  kRowApply,
  kRowDiscard
};

// Shared scratch buffer for settings hit-testing/rendering. All callers run on
// the main UI task, so a single static buffer keeps the ESP32 stack small.
SettingsRow gSettingsRows[kMaxSettingsRows];
SettingsRow gSettingsRowsPrev[kMaxSettingsRows];

int fieldRowHeightUnits(int category, int index, const Snapshot& snapshot,
                        const UiState& ui) {
  const FieldControl control = fieldControl(category, index);
  if (control == FieldControl::Theme) return 24;
  if (control == FieldControl::Action || control == FieldControl::Switch ||
      control == FieldControl::Option) {
    return 17;
  }
  char value[48];
  fieldValue(category, index, snapshot, ui, value, sizeof(value));
  const int labelW = strLen(fieldLabel(category, index)) * 5;
  const int valueW = strLen(value) * 6;
  return (labelW + valueW + 6 > 212) ? 24 : 17;
}

int buildSettingsRows(const ScreenLayout& layout, const UiState& ui,
                      const Snapshot& snapshot, SettingsRow* rows,
                      int maxRows) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int areaX = area.x;
  const int areaW = area.w;
  int y = layout.settingsScrollArea().y -
          static_cast<int>(ui.scroll[static_cast<int>(Page::Settings)]);
  int count = 0;

  auto push = [&](std::uint8_t kind, int category, int index, int x, int w,
                  int heightUnits, Action action) -> int {
    const int slot = count;
    if (rows != nullptr && slot < maxRows) {
      rows[slot] = {{x, y, w, heightUnits * u}, kind,
                    static_cast<std::uint8_t>(category),
                    static_cast<std::uint8_t>(index), action};
    }
    ++count;
    y += heightUnits * u;
    return slot;
  };
  auto gap = [&](int units) { y += units * u; };

  push(kRowHeading, 0, 0, areaX, areaW, 22, Action::None);
  push(kRowSearch, 0, 0, areaX, areaW, 22, Action::None);
  push(kRowConfig, 0, 0, areaX, areaW, 16, Action::None);
  gap(2);

  for (int category = 0; category < kSettingsCategoryCount; ++category) {
    push(kRowCategory, category, 0, areaX, areaW, 34, Action::SettingsCategory);
    if (ui.settingsOpen[category]) {
      if (category == 3) {
        for (int api = 0; api < kApiCount; ++api) {
          push(kRowApiHeader, category, api, areaX + 4 * u, areaW - 8 * u, 22,
               Action::SettingsApiToggle);
          if (ui.apiOpen[api]) {
            const int baseX = areaX + 8 * u;
            const int baseW = areaW - 12 * u;
            push(kRowApiField, category, api * kApiRowIndexBase + 0, baseX, baseW,
                 17, Action::None);
            push(kRowApiField, category, api * kApiRowIndexBase + 1, baseX, baseW,
                 26, Action::None);
            push(kRowApiField, category, api * kApiRowIndexBase + 2, baseX, baseW,
                 26, Action::None);
            push(kRowApiField, category, api * kApiRowIndexBase + 3, baseX, baseW,
                 17, Action::None);
            push(kRowApiField, category, api * kApiRowIndexBase + 4, baseX, baseW,
                 20, Action::None);
          }
          gap(2);
        }
      }
      for (int index = 0; index < categoryFieldCount(category); ++index) {
        push(kRowField, category, index, areaX + 2 * u, areaW - 4 * u,
             fieldRowHeightUnits(category, index, snapshot, ui),
             fieldAction(category, index));
      }
    }
    gap(6);
  }

  push(kRowPending, 0, 0, areaX, areaW, 15, Action::None);
  push(kRowApply, 0, 0, areaX, areaW, 24, Action::SettingsApply);
  push(kRowDiscard, 0, 0, areaX, areaW, 20, Action::SettingsDiscard);
  gap(8);
  return count;
}

int settingsTotalHeight(const ScreenLayout& layout, const UiState& ui,
                        const Snapshot& snapshot) {
  const int u = layout.unit;
  int total = 0;
  total += 22 + 22 + 16 + 2;
  for (int category = 0; category < kSettingsCategoryCount; ++category) {
    total += 34;
    if (ui.settingsOpen[category]) {
      if (category == 3) {
        for (int api = 0; api < kApiCount; ++api) {
          total += 22;
          if (ui.apiOpen[api]) total += 17 + 26 + 26 + 17 + 20;
          total += 2;
        }
      }
      for (int index = 0; index < categoryFieldCount(category); ++index) {
        total += fieldRowHeightUnits(category, index, snapshot, ui);
      }
    }
    total += 6;
  }
  total += 15 + 24 + 20 + 8;
  return total * u;
}

Rect themeButtonRect(const SettingsRow& row, bool dark, int u) {
  const int w = 46 * u;
  const int h = 11 * u;
  const int x = row.rect.x + 4 * u + (dark ? (w + 4 * u) : 0);
  const int y = row.rect.y + 12 * u;
  return {x, y, w, h};
}

Rect apiInputRect(const SettingsRow& row, int u) {
  return {row.rect.x + 4 * u, row.rect.y + 12 * u, row.rect.w - 8 * u, 13 * u};
}

Rect apiRevealRect(const SettingsRow& row, int u) {
  const Rect box = apiInputRect(row, u);
  const int w = 32 * u;
  return {box.x + box.w - w, box.y, w, box.h};
}

void formatCompactNumber(unsigned value, char* out, std::size_t size) {
  if (value >= 1000000) {
    std::snprintf(out, size, "%lu.%luM",
                  static_cast<unsigned long>(value / 1000000),
                  static_cast<unsigned long>((value / 100000) % 10));
  } else if (value >= 10000) {
    std::snprintf(out, size, "%lu.%luk",
                  static_cast<unsigned long>(value / 1000),
                  static_cast<unsigned long>((value / 100) % 10));
  } else if (value >= 1000) {
    std::snprintf(out, size, "%lu,%03lu",
                  static_cast<unsigned long>(value / 1000),
                  static_cast<unsigned long>(value % 1000));
  } else {
    std::snprintf(out, size, "%lu", static_cast<unsigned long>(value));
  }
}

std::uint16_t blend565(std::uint16_t a, std::uint16_t b, int t, int max) {
  if (max <= 1) return b;
  if (t < 0) t = 0;
  if (t > max) t = max;
  auto mix = [t, max](unsigned x, unsigned y) {
    return static_cast<unsigned>((static_cast<int>(x) * (max - t) +
                                  static_cast<int>(y) * t) / max);
  };
  const unsigned ar = (a >> 11) & 0x1F, ag = (a >> 5) & 0x3F, ab = a & 0x1F;
  const unsigned br = (b >> 11) & 0x1F, bg = (b >> 5) & 0x3F, bb = b & 0x1F;
  return static_cast<std::uint16_t>((mix(ar, br) << 11) |
                                    (mix(ag, bg) << 5) | mix(ab, bb));
}

void drawLine(Canvas& canvas, int x0, int y0, int x1, int y1,
              std::uint16_t color, int thickness, int u) {
  const int dx = x1 - x0;
  const int dy = y1 - y0;
  int steps = std::abs(dx);
  if (std::abs(dy) > steps) steps = std::abs(dy);
  if (steps < 1) {
    canvas.fill({x0, y0, thickness, thickness}, color);
    return;
  }
  for (int i = 0; i <= steps; ++i) {
    const int x = x0 + dx * i / steps;
    const int y = y0 + dy * i / steps;
    canvas.fill({x - thickness / 2, y - thickness / 2, thickness, thickness},
                color);
  }
  (void)u;
}

void drawBadge(Canvas& canvas, int rightEdge, int y, const char* text, bool on,
               const Theme& theme, int u) {
  const int textW = strLen(text) * 5 * u;
  const int w = textW + 13 * u;
  const Rect r{rightEdge - w, y, w, 13 * u};
  const std::uint16_t bg = on ? theme.badgeBg : theme.elevated;
  const std::uint16_t fg = on ? theme.badgeInk : theme.muted;
  canvas.fill(r, bg);
  canvas.fill({r.x + 4 * u, r.y + 5 * u, 3 * u, 3 * u}, fg);
  canvas.tiny({r.x + 9 * u, r.y, w - 10 * u, r.h}, text, fg, bg, u, false, 5);
}

void drawSubTabsPills(Canvas& canvas, const ScreenLayout& layout,
                      const char* const* labels, int count, int active,
                      const Theme& theme) {
  const int u = layout.unit;
  const int spacing = count >= 4 ? 5 : 6;
  for (int i = 0; i < count; ++i) {
    const Rect r = layout.subTab(i, count);
    const Rect pill = inset(r, u);
    const bool isActive = i == active;
    const std::uint16_t fill = isActive ? theme.amber : theme.subTabBg;
    const std::uint16_t fg = isActive ? theme.onAmber : theme.subTabInk;
    canvas.fill(pill, fill);
    canvas.tiny(pill, labels[i], fg, fill, u, true, spacing);
  }
}

void drawSubTabs(Canvas& canvas, const ScreenLayout& layout,
                 const char* const* labels, int count, int active,
                 const Theme& theme) {
  canvas.fill(layout.pageTabs(), theme.subTabBg);
  drawSubTabsPills(canvas, layout, labels, count, active, theme);
}

void drawPageTop(Canvas& canvas, const ScreenLayout& layout, int pageIndex,
                 const char* title, const char* badge, bool badgeOn,
                 const char* const* tabs, int tabCount, int activeTab,
                 const Theme& theme) {
  const int u = layout.unit;
  const Rect titleRect = layout.pageTitle();
  // Repaint only the page title strip (not the whole content/page body) so a
  // title/badge change never blanks the cards below it.
  canvas.fill(titleRect, theme.bg);
  int textX = titleRect.x;
  if (pageIndex > 0) {
    drawPageTitleIcon(canvas, titleRect.x, titleRect.y + 2 * u, u, pageIndex,
                      theme.heading);
    textX += 17 * u;
  }
  const int textW = titleRect.x + titleRect.w - textX;
  canvas.text({textX, titleRect.y, textW, titleRect.h}, title, theme.heading,
              theme.bg, 2 * u);
  if (badge != nullptr) {
    drawBadge(canvas, titleRect.x + titleRect.w, titleRect.y + 2 * u, badge,
              badgeOn, theme, u);
  }
  drawSubTabs(canvas, layout, tabs, tabCount, activeTab, theme);
}

void drawPageTabsPartial(Canvas& canvas, const ScreenLayout& layout,
                         const Snapshot& snapshot, const UiState& ui,
                         const Theme& theme) {
  switch (ui.page) {
    case Page::Overview: {
      constexpr const char* tabs[3] = {"Live", "All time", "Recent"};
      drawSubTabsPills(canvas, layout, tabs, 3, ui.overviewTab, theme);
      break;
    }
    case Page::Wardrive: {
      constexpr const char* tabs[3] = {"Live", "Map", "History"};
      drawSubTabsPills(canvas, layout, tabs, 3, ui.wardriveTab, theme);
      break;
    }
    case Page::Wifi: {
      constexpr const char* tabs[4] = {"Discover", "Channels", "Reconnect",
                                       "Tools"};
      drawSubTabsPills(canvas, layout, tabs, 4, ui.wifiTab, theme);
      break;
    }
    case Page::Bluetooth: {
      constexpr const char* tabs[3] = {"Nearby", "Signals", "History"};
      drawSubTabsPills(canvas, layout, tabs, 3, ui.bleTab, theme);
      break;
    }
    case Page::Drone: {
      constexpr const char* tabs[3] = {"Remote ID", "Alerts", "History"};
      drawSubTabsPills(canvas, layout, tabs, 3, ui.droneTab, theme);
      break;
    }
    case Page::Lora: {
      constexpr const char* tabs[3] = {"Status", "Traffic", "History"};
      drawSubTabsPills(canvas, layout, tabs, 3, ui.loraTab, theme);
      break;
    }
    default:
      (void)snapshot;
      break;
  }
}

void beginBody(Canvas& canvas, const ScreenLayout& layout, const Theme& theme) {
  (void)theme;
  const Rect body = layout.pageBody();
  // Never blank the whole body: pages paint card panels and only the exposed
  // background strips themselves, so scroll/tab changes do not flash.
  canvas.clipIntersect(body);
}

// Fill only the exposed background below the last card of a page body.
void fillBodyBelow(Canvas& canvas, const Rect& body, const Theme& theme,
                   int top) {
  const int height = body.y + body.h - top;
  if (height > 0) canvas.fill({body.x, top, body.w, height}, theme.bg);
}

void drawCardTitle(Canvas& canvas, Rect card, const char* title,
                   const Theme& theme, int u) {
  const Rect area{card.x + 5 * u, card.y + 3 * u, card.w - 10 * u, 11 * u};
  if (strLen(title) * 8 * u <= area.w) {
    canvas.text(area, title, theme.heading, theme.card, u);
  } else {
    canvas.tiny(area, title, theme.heading, theme.card, u, false, 5);
  }
}

void drawTitlesRow(Canvas& canvas, Rect card, int x, int y, int w,
                   const char* label, const char* value, std::uint16_t valueColor,
                   const Theme& theme, int u) {
  (void)card;
  canvas.tiny({x, y, w, 10 * u}, label, theme.muted, theme.card, u, false, 5);
  if (value != nullptr) {
    canvas.tinyRight({x, y, w, 10 * u}, value, valueColor, theme.card, u, 5);
  }
}

void drawCountRow(Canvas& canvas, int x, int y, int w, const char* label,
                  const char* value, std::uint16_t valueColor,
                  const Theme& theme, int u) {
  canvas.tiny({x, y, w, 11 * u}, label, theme.muted, theme.card, u, false, 5);
  if (value != nullptr) {
    canvas.tinyRight({x, y, w, 11 * u}, value, valueColor, theme.card, u, 5);
  }
}

void drawDemoMap(Canvas& canvas, Rect box, const Theme& theme, int u) {
  canvas.fill(box, theme.mapBase);
  canvas.border(box, theme.outline);
  const int x = box.x;
  const int y = box.y;
  const int w = box.w;
  const int h = box.h;
  // Park / block patches for a clean schematic basemap.
  canvas.fill({x + w * 10 / 100, y + h * 10 / 100, w * 20 / 100, h * 16 / 100},
              theme.mapPark);
  canvas.fill({x + w * 68 / 100, y + h * 55 / 100, w * 20 / 100, h * 18 / 100},
              theme.mapPark);
  canvas.fill({x + w * 58 / 100, y + h * 12 / 100, w * 22 / 100, h * 14 / 100},
              theme.mapBlock);
  // Roads.
  const int roadThickness = 2 * u;
  const int hRoads[3] = {28, 50, 72};
  for (int i = 0; i < 3; ++i) {
    canvas.fill({x, y + h * hRoads[i] / 100, w, roadThickness}, theme.mapRoad);
  }
  const int vRoads[3] = {26, 54, 78};
  for (int i = 0; i < 3; ++i) {
    canvas.fill({x + w * vRoads[i] / 100, y, roadThickness, h}, theme.mapRoad);
  }
  // Schematic survey route.
  static const int kRoute[][2] = {
      {18, 25}, {42, 20}, {55, 34}, {50, 52}, {68, 60},
      {63, 78}, {36, 82}, {20, 68}, {24, 45}, {18, 25}};
  for (int i = 0; i + 1 < 10; ++i) {
    const int x0 = x + w * kRoute[i][0] / 100;
    const int y0 = y + h * kRoute[i][1] / 100;
    const int x1 = x + w * kRoute[i + 1][0] / 100;
    const int y1 = y + h * kRoute[i + 1][1] / 100;
    drawLine(canvas, x0, y0, x1, y1, theme.mapRoute, 2 * u, u);
  }
  const int sx = x + w * kRoute[0][0] / 100;
  const int sy = y + h * kRoute[0][1] / 100;
  canvas.fill({sx - 3 * u, sy - 3 * u, 6 * u, 6 * u}, theme.mapWifi);
  const int ex = x + w * kRoute[3][0] / 100;
  const int ey = y + h * kRoute[3][1] / 100;
  canvas.fill({ex - 3 * u, ey - 3 * u, 6 * u, 6 * u}, theme.amber);
  canvas.fill({ex - u, ey - u, 2 * u, 2 * u}, theme.brand);
  // Scale bar and honest DEMO banner.
  const int scaleY = y + h - 5 * u;
  canvas.fill({x + 4 * u, scaleY, 24 * u, u}, theme.ink);
  canvas.fill({x + 4 * u, scaleY - 2 * u, u, 3 * u}, theme.ink);
  canvas.fill({x + 27 * u, scaleY - 2 * u, u, 3 * u}, theme.ink);
  canvas.fill({x + 3 * u, scaleY - 12 * u, 30 * u, 10 * u}, theme.mapBase);
  canvas.tiny({x + 4 * u, scaleY - 12 * u, 28 * u, 10 * u}, "500 m", theme.ink,
              theme.mapBase, u, false, 5);
  const int demoW = 42 * u;
  const int dx = x + w - demoW - 2 * u;
  const int dy = y + h - 13 * u;
  canvas.fill({dx - u, dy, demoW, 11 * u}, theme.mapBase);
  canvas.tiny({dx, dy, demoW - 2 * u, 11 * u}, "DEMO MAP", theme.muted,
              theme.mapBase, u, false, 5);
}

// Geometry shared by Overview rendering and hit testing.
Rect overviewRecentCardRect(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const int y = body.y - ui.scroll[static_cast<int>(Page::Overview)] +
                (46 + 3 + 54 + 3) * u;
  return {body.x, y, body.w, 88 * u};
}

Rect overviewRecentPillRect(const ScreenLayout& layout, const UiState& ui,
                            int index) {
  const int u = layout.unit;
  const Rect card = overviewRecentCardRect(layout, ui);
  constexpr const char* labels[3] = {"All", "Wi-Fi", "BLE"};
  int widths[3];
  for (int i = 0; i < 3; ++i) widths[i] = strLen(labels[i]) * 5 * u + 8 * u;
  const int gap = 2 * u;
  const int total = widths[0] + widths[1] + widths[2] + gap * 2;
  int x = card.x + card.w - 18 * u - total;
  const int y = card.y + 74 * u;
  for (int i = 0; i < index; ++i) x += widths[i] + gap;
  return {x, y, widths[index], 12 * u};
}

Rect overviewRecentToggleRect(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect card = overviewRecentCardRect(layout, ui);
  return {card.x + card.w - 15 * u, card.y + 72 * u, 15 * u, 16 * u};
}

Rect wardrivePositionCardRect(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const int top = body.y - ui.scroll[static_cast<int>(Page::Wardrive)];
  const int leftW = body.w * 54 / 100;
  const int rightX = body.x + leftW + 3 * u;
  const int rightW = body.w - leftW - 3 * u;
  return {rightX, top + 57 * u, rightW, 51 * u};
}

Rect overviewSummaryRect(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const int y = body.y - ui.scroll[static_cast<int>(Page::Overview)];
  return {body.x, y, body.w, 46 * u};
}

Rect overviewAllTimeRect(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const Rect summary = overviewSummaryRect(layout, ui);
  const int gap = 3 * u;
  const int cardW = (body.w - gap) / 2;
  return {body.x, summary.y + 49 * u, cardW, 54 * u};
}

Rect overviewChartRect(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const Rect allTime = overviewAllTimeRect(layout, ui);
  return {allTime.x + allTime.w + 3 * u, allTime.y,
          body.x + body.w - (allTime.x + allTime.w + 3 * u), 54 * u};
}

void formatOverviewSummaryValues(const Snapshot& snapshot,
                                 char values[4][16]) {
  const std::uint32_t mins = snapshot.uptimeSeconds / 60;
  const std::uint32_t secs = snapshot.uptimeSeconds % 60;
  std::snprintf(values[0], 16, "%02lu:%02lu",
                static_cast<unsigned long>(mins % 100),
                static_cast<unsigned long>(secs));
  formatCompactNumber(snapshot.wifi, values[1], 16);
  formatCompactNumber(snapshot.ble, values[2], 16);
  if (snapshot.wardriveDistanceMeters >= 1000.0) {
    std::snprintf(values[3], 16, "%.1f km",
                  snapshot.wardriveDistanceMeters / 1000.0);
  } else if (snapshot.wardriveDistanceMeters > 0.0) {
    std::snprintf(values[3], 16, "%.0f m", snapshot.wardriveDistanceMeters);
  } else {
    std::snprintf(values[3], 16, "0 m");
  }
}

bool overviewRunning(const Snapshot& snapshot) {
  return snapshot.wardriveActive || snapshot.wifiUp || snapshot.bleUp;
}

void drawOverviewSummaryBadge(Canvas& canvas, const ScreenLayout& layout,
                              const Snapshot& snapshot, const UiState& ui,
                              const Theme& theme) {
  const int u = layout.unit;
  const Rect wd = overviewSummaryRect(layout, ui);
  const int maxW = 7 * 5 * u + 13 * u;  // "Running"
  const Rect clear{wd.x + wd.w - 4 * u - maxW, wd.y + 4 * u, maxW, 13 * u};
  canvas.fill(clear, theme.card);
  const bool running = overviewRunning(snapshot);
  drawBadge(canvas, wd.x + wd.w - 4 * u, wd.y + 4 * u,
            running ? "Running" : "Idle", running, theme, u);
}

void drawOverviewSummaryValue(Canvas& canvas, const ScreenLayout& layout,
                              const Snapshot& snapshot, const UiState& ui,
                              const Theme& theme, int index) {
  if (index < 0 || index > 3) return;
  const int u = layout.unit;
  const Rect wd = overviewSummaryRect(layout, ui);
  const int statsY = wd.y + 19 * u;
  const int colX[5] = {wd.x, wd.x + wd.w * 27 / 100, wd.x + wd.w * 50 / 100,
                       wd.x + wd.w * 71 / 100, wd.x + wd.w};
  const std::uint16_t statColors[4] = {theme.amber, theme.heading,
                                       theme.heading, theme.amber};
  char values[4][16];
  formatOverviewSummaryValues(snapshot, values);
  const int cx = colX[index];
  const int cw = colX[index + 1] - cx;
  // Clear only the value glyph band, leaving icons/labels/dividers untouched.
  canvas.fill({cx + 15 * u, statsY + u, cw - 16 * u, 8 * u}, theme.card);
  canvas.text({cx + 15 * u, statsY, cw - 16 * u, 10 * u}, values[index],
              statColors[index], theme.card, u);
}

void drawOverviewSummaryCard(Canvas& canvas, const ScreenLayout& layout,
                             const Snapshot& snapshot, const UiState& ui,
                             const Theme& theme) {
  const int u = layout.unit;
  const Rect wd = overviewSummaryRect(layout, ui);
  panel(canvas, wd, theme, theme.card, theme.cardBorder);
  drawWifiIcon(canvas, wd.x + 5 * u, wd.y + 5 * u, u, theme.leaf);
  canvas.text({wd.x + 19 * u, wd.y + 3 * u, wd.w - 74 * u, 12 * u},
              "Wardrive (Live)", theme.heading, theme.card, u);
  const bool running = overviewRunning(snapshot);
  drawBadge(canvas, wd.x + wd.w - 4 * u, wd.y + 4 * u,
            running ? "Running" : "Idle", running, theme, u);

  const int statsY = wd.y + 19 * u;
  const int colX[5] = {wd.x, wd.x + wd.w * 27 / 100, wd.x + wd.w * 50 / 100,
                       wd.x + wd.w * 71 / 100, wd.x + wd.w};
  const std::uint16_t statColors[4] = {theme.amber, theme.heading, theme.heading,
                                       theme.amber};
  char values[4][16];
  formatOverviewSummaryValues(snapshot, values);
  constexpr const char* statLabels[4] = {"Elapsed", "Wi-Fi", "BLE", "Distance"};
  for (int i = 0; i < 4; ++i) {
    if (i > 0) {
      canvas.fill({colX[i] - u, statsY + 2 * u, u, 17 * u}, theme.divider);
    }
    const int cx = colX[i];
    const int cw = colX[i + 1] - colX[i];
    if (i == 0) {
      canvas.border({cx + 4 * u, statsY + 3 * u, 8 * u, 8 * u}, theme.heading);
      canvas.fill({cx + 6 * u, statsY + u, 4 * u, u}, theme.heading);
      canvas.fill({cx + 8 * u, statsY + 5 * u, u, 3 * u}, theme.heading);
      canvas.fill({cx + 8 * u, statsY + 8 * u, 3 * u, u}, theme.heading);
    } else if (i == 1) {
      drawWifiIcon(canvas, cx + 4 * u, statsY + 2 * u, u, theme.heading);
    } else if (i == 2) {
      drawBleIcon(canvas, cx + 4 * u, statsY + 2 * u, u, theme.heading);
    } else {
      drawGpsPinIcon(canvas, cx + 4 * u, statsY + 2 * u, u, true, theme);
    }
    canvas.text({cx + 15 * u, statsY, cw - 16 * u, 10 * u}, values[i],
                statColors[i], theme.card, u);
    canvas.tiny({cx + 5 * u, statsY + 10 * u, cw - 7 * u, 9 * u}, statLabels[i],
                theme.muted, theme.card, u, false, 5);
  }
}

void formatOverviewAllTimeRow(const Snapshot& snapshot, int row, char* out,
                              std::size_t size) {
  if (row == 0) formatCompactNumber(snapshot.wifi, out, size);
  else if (row == 1) formatCompactNumber(snapshot.ble, out, size);
  else formatCompactNumber(snapshot.sessionRuns, out, size);
}

void drawOverviewAllTimeRowText(Canvas& canvas, const ScreenLayout& layout,
                                const Snapshot& snapshot, const UiState& ui,
                                const Theme& theme, int row) {
  const int u = layout.unit;
  const Rect allTime = overviewAllTimeRect(layout, ui);
  const int rowsY = allTime.y + 16 * u + row * 12 * u;
  char countBuf[16];
  formatOverviewAllTimeRow(snapshot, row, countBuf, sizeof(countBuf));
  const char* label = row == 0 ? "Wi-Fi nets" : (row == 1 ? "BT devices" : "Runs");
  canvas.text({allTime.x + 17 * u, rowsY, 45 * u, 9 * u}, countBuf,
              theme.data, theme.card, u);
  canvas.tiny({allTime.x + 17 * u + strLen(countBuf) * 8 * u + 2 * u, rowsY,
               allTime.w - (17 * u + strLen(countBuf) * 8 * u + 4 * u), 9 * u},
              label, theme.muted, theme.card, u, false, 5);
}

void drawOverviewAllTimeCard(Canvas& canvas, const ScreenLayout& layout,
                             const Snapshot& snapshot, const UiState& ui,
                             const Theme& theme) {
  const int u = layout.unit;
  const Rect allTime = overviewAllTimeRect(layout, ui);
  panel(canvas, allTime, theme, theme.card, theme.cardBorder);
  drawCardTitle(canvas, allTime, "All time", theme, u);
  const int rowStart = allTime.y + 16 * u;
  const int rowH = 12 * u;
  const int rowsY[3] = {rowStart, rowStart + rowH, rowStart + rowH * 2};
  drawWifiIcon(canvas, allTime.x + 5 * u, rowsY[0] + u, u, theme.heading);
  drawBleIcon(canvas, allTime.x + 5 * u, rowsY[1] + u, u, theme.heading);
  canvas.fill({allTime.x + 5 * u, rowsY[2] + u, 8 * u, 2 * u},
              theme.heading);
  canvas.fill({allTime.x + 6 * u, rowsY[2] + 4 * u, 7 * u, 2 * u},
              theme.heading);
  canvas.fill({allTime.x + 7 * u, rowsY[2] + 7 * u, 5 * u, 2 * u},
              theme.heading);
  for (int row = 0; row < 3; ++row)
    drawOverviewAllTimeRowText(canvas, layout, snapshot, ui, theme, row);
}

void drawOverviewChartPlot(Canvas& canvas, const Rect& chartCard,
                           const Snapshot& snapshot, const Theme& theme,
                           int u) {
  const Rect plot{chartCard.x + 16 * u, chartCard.y + 21 * u,
                  chartCard.w - 20 * u, chartCard.h - 26 * u};
  const int historyCount = std::min<int>(snapshot.historyCount, 12);
  unsigned cum[12]{};
  unsigned maxCum = 0;
  for (int i = 0; i < historyCount; ++i) {
    const unsigned step = snapshot.historyWifi[i] + snapshot.historyBle[i];
    cum[i] = (i == 0 ? 0 : cum[i - 1]) + step;
    if (cum[i] > maxCum) maxCum = cum[i];
  }
  char maxLabel[12];
  formatCompactNumber(maxCum, maxLabel, sizeof(maxLabel));
  canvas.tiny({chartCard.x + 2 * u, plot.y - 2 * u, 13 * u, 8 * u}, maxLabel,
              theme.muted, theme.card, u, false, 5);
  canvas.tiny({chartCard.x + 2 * u, plot.y + plot.h / 2 - 3 * u, 13 * u, 8 * u},
              "0", theme.muted, theme.card, u, false, 5);
  for (int line = 0; line <= 2; ++line) {
    const int gy = plot.y + plot.h * line / 2;
    canvas.fill({plot.x, gy, plot.w, 1}, theme.divider);
  }
  if (historyCount >= 2 && maxCum > 0) {
    for (int px = 0; px < plot.w; ++px) {
      const int pos = px * (historyCount - 1) / std::max(1, plot.w - 1);
      const int idx = std::min(pos, historyCount - 2);
      const int frac = (px * (historyCount - 1)) - idx * (plot.w - 1);
      const int interp = (static_cast<int>(cum[idx]) * (plot.w - 1 - frac) +
                          static_cast<int>(cum[idx + 1]) * frac) /
                         std::max(1, plot.w - 1);
      const int top = plot.y + plot.h -
                      std::min(plot.h, plot.h * interp / static_cast<int>(maxCum));
      canvas.fill({plot.x + px, top, 1, plot.y + plot.h - top}, theme.chartArea);
      const std::uint16_t lineColor =
          blend565(theme.amber, theme.highlight, px, std::max(1, plot.w - 1));
      canvas.fill({plot.x + px, top - u, 1, 2 * u}, lineColor);
    }
  } else {
    canvas.tiny({plot.x, plot.y, plot.w, plot.h}, "No trend yet", theme.muted,
                theme.card, u, true, 5);
  }
}

void drawOverviewChartCard(Canvas& canvas, const ScreenLayout& layout,
                           const Snapshot& snapshot, const UiState& ui,
                           const Theme& theme) {
  const int u = layout.unit;
  const Rect chartCard = overviewChartRect(layout, ui);
  panel(canvas, chartCard, theme, theme.card, theme.cardBorder);
  canvas.text({chartCard.x + 4 * u, chartCard.y + 2 * u,
               chartCard.w - 8 * u, 10 * u},
              "Discoveries", theme.heading, theme.card, u);
  canvas.tiny({chartCard.x + 4 * u, chartCard.y + 10 * u,
               chartCard.w - 8 * u, 8 * u},
              "(cumulative)", theme.muted, theme.card, u, false, 5);
  drawOverviewChartPlot(canvas, chartCard, snapshot, theme, u);
}

void drawOverviewChartUpdate(Canvas& canvas, const ScreenLayout& layout,
                             const Snapshot& snapshot, const UiState& ui,
                             const Theme& theme) {
  const int u = layout.unit;
  const Rect chartCard = overviewChartRect(layout, ui);
  const Rect plot{chartCard.x + 16 * u, chartCard.y + 21 * u,
                  chartCard.w - 20 * u, chartCard.h - 26 * u};
  const Rect dirty{chartCard.x + 2 * u, plot.y - 3 * u, chartCard.w - 4 * u,
                   plot.h + 4 * u};
  canvas.fill(dirty, theme.card);
  drawOverviewChartPlot(canvas, chartCard, snapshot, theme, u);
}

int collectOverviewRecentItems(const Snapshot& snapshot, std::uint8_t filter,
                               const Snapshot::DeviceItem* out[6]) {
  int count = 0;
  for (int i = 0; i < kMaxDeviceRows && count < 6; ++i) {
    const auto& item = snapshot.deviceItems[i];
    if (item.name[0] == '\0') continue;
    if (filter == 1 && item.ble) continue;
    if (filter == 2 && !item.ble) continue;
    out[count++] = &item;
  }
  return count;
}

bool overviewRecentRowDiffers(const Snapshot::DeviceItem* a,
                              const Snapshot::DeviceItem* b) {
  if (a == nullptr || b == nullptr) return a != b;
  return a->ble != b->ble || std::strcmp(a->name, b->name) != 0;
}

void drawOverviewRecentRow(Canvas& canvas, const ScreenLayout& layout,
                           const UiState& ui, const Theme& theme,
                           const Rect& recent, int shown,
                           const Snapshot::DeviceItem& item) {
  (void)ui;
  const int u = layout.unit;
  static constexpr const char* kTimes[6] = {"Just now", "1 min ago",
                                            "3 min ago", "5 min ago",
                                            "7 min ago", "9 min ago"};
  const int rowY0 = recent.y + 2 * u;
  const int rowHeight = 12 * u;
  const int ry = rowY0 + shown * rowHeight;
  if (shown > 0)
    canvas.fill({recent.x + 5 * u, ry - u, recent.w - 10 * u, u},
                theme.divider);
  if (item.ble) {
    drawBleIcon(canvas, recent.x + 6 * u, ry + u, u, theme.heading);
  } else {
    drawWifiIcon(canvas, recent.x + 6 * u, ry + u, u, theme.heading);
  }
  const int nameX = recent.x + 19 * u;
  const int nameW = recent.w - 78 * u;
  if (strLen(item.name) * 8 * u <= nameW) {
    canvas.text({nameX, ry, nameW, rowHeight}, item.name, theme.ink, theme.card,
                u);
  } else {
    canvas.tiny({nameX, ry, nameW, rowHeight}, item.name, theme.ink,
                theme.card, u, false, 5);
  }
  canvas.tinyRight({recent.x + 4 * u, ry, recent.w - 18 * u, rowHeight},
                   kTimes[shown], theme.heading, theme.card, u, 5);
  drawChevronRight(canvas, recent.x + recent.w - 9 * u,
                   ry + (rowHeight - 5 * u) / 2, theme.heading, u);
}

void drawOverviewRecentRows(Canvas& canvas, const ScreenLayout& layout,
                            const Snapshot& snapshot, const UiState& ui,
                            const Theme& theme, const Rect& recent) {
  const int u = layout.unit;
  const Snapshot::DeviceItem* items[6]{};
  const int shown = collectOverviewRecentItems(snapshot, ui.recentFilter, items);
  for (int i = 0; i < shown; ++i)
    drawOverviewRecentRow(canvas, layout, ui, theme, recent, i, *items[i]);
  if (shown == 0) {
    canvas.tiny({recent.x + 5 * u, recent.y + 26 * u, recent.w - 10 * u,
                 12 * u},
                "No recent discoveries", theme.muted, theme.card, u, true, 5);
  }
}

void drawOverviewRecentCard(Canvas& canvas, const ScreenLayout& layout,
                            const Snapshot& snapshot, const UiState& ui,
                            const Theme& theme) {
  const int u = layout.unit;
  const Rect recent = overviewRecentCardRect(layout, ui);
  panel(canvas, recent, theme, theme.card, theme.cardBorder);
  if (ui.recentExpanded) {
    drawOverviewRecentRows(canvas, layout, snapshot, ui, theme, recent);
  } else {
    canvas.tiny({recent.x + 5 * u, recent.y + 26 * u, recent.w - 10 * u,
                 12 * u},
                "Recent discoveries hidden", theme.muted, theme.card, u, true,
                5);
  }
  const Rect bar{recent.x, recent.y + 72 * u, recent.w, 16 * u};
  canvas.fill({bar.x + 1, bar.y, bar.w - 2, bar.h - 1}, theme.subTabBg);
  canvas.fill({bar.x + 1, bar.y, bar.w - 2, u}, theme.divider);
  canvas.text({bar.x + 5 * u, bar.y + 3 * u, recent.w * 32 / 100 - 4 * u,
               12 * u},
              "RECENT", theme.heading, theme.subTabBg, u);
  constexpr const char* filterLabels[3] = {"All", "Wi-Fi", "BLE"};
  for (int i = 0; i < 3; ++i) {
    const Rect pill = overviewRecentPillRect(layout, ui, i);
    const bool active = ui.recentFilter == static_cast<std::uint8_t>(i);
    const std::uint16_t fill = active ? theme.amber : theme.card;
    const std::uint16_t fg = active ? theme.onAmber : theme.subTabInk;
    canvas.fill(pill, fill);
    if (!active) canvas.border(pill, theme.outline);
    canvas.tiny(pill, filterLabels[i], fg, fill, u, true, 5);
  }
  const Rect toggle = overviewRecentToggleRect(layout, ui);
  canvas.fill({toggle.x, toggle.y, toggle.w, toggle.h}, theme.subTabBg);
  drawChevron(canvas, toggle.x + 4 * u, toggle.y + 6 * u, ui.recentExpanded,
              theme.heading, u);
}

void updateOverviewLive(Canvas& canvas, const ScreenLayout& layout,
                        const Snapshot& snapshot, const Snapshot& previous,
                        const UiState& ui, const Theme& theme) {
  const int u = layout.unit;

  if (overviewRunning(snapshot) != overviewRunning(previous))
    drawOverviewSummaryBadge(canvas, layout, snapshot, ui, theme);
  char oldValues[4][16], newValues[4][16];
  formatOverviewSummaryValues(previous, oldValues);
  formatOverviewSummaryValues(snapshot, newValues);
  for (int i = 0; i < 4; ++i) {
    if (std::strcmp(oldValues[i], newValues[i]) != 0)
      drawOverviewSummaryValue(canvas, layout, snapshot, ui, theme, i);
  }

  const Rect allTime = overviewAllTimeRect(layout, ui);
  for (int row = 0; row < 3; ++row) {
    char oldCount[16], newCount[16];
    formatOverviewAllTimeRow(previous, row, oldCount, sizeof(oldCount));
    formatOverviewAllTimeRow(snapshot, row, newCount, sizeof(newCount));
    if (std::strcmp(oldCount, newCount) == 0) continue;
    const int rowsY = allTime.y + 16 * u + row * 12 * u;
    const int glyphY = rowsY + (9 * u - 8 * u) / 2;
    canvas.fill({allTime.x + 17 * u, glyphY, allTime.w - 19 * u, 8 * u},
                theme.card);
    drawOverviewAllTimeRowText(canvas, layout, snapshot, ui, theme, row);
  }

  if (previous.historyCount != snapshot.historyCount ||
      std::memcmp(previous.historyWifi, snapshot.historyWifi,
                  sizeof(snapshot.historyWifi)) != 0 ||
      std::memcmp(previous.historyBle, snapshot.historyBle,
                  sizeof(snapshot.historyBle)) != 0) {
    drawOverviewChartUpdate(canvas, layout, snapshot, ui, theme);
  }

  if (ui.recentExpanded) {
    const Snapshot::DeviceItem* oldItems[6]{};
    const Snapshot::DeviceItem* newItems[6]{};
    const int oldCount =
        collectOverviewRecentItems(previous, ui.recentFilter, oldItems);
    const int newCount =
        collectOverviewRecentItems(snapshot, ui.recentFilter, newItems);
    bool differs = oldCount != newCount;
    for (int i = 0; !differs && i < oldCount; ++i)
      differs = overviewRecentRowDiffers(oldItems[i], newItems[i]);
    if (differs) {
      const Rect recent = overviewRecentCardRect(layout, ui);
      if (oldCount == 0 || newCount == 0) {
        canvas.fill({recent.x + 2 * u, recent.y + 2 * u, recent.w - 4 * u,
                     70 * u},
                    theme.card);
        if (newCount == 0) {
          canvas.tiny({recent.x + 5 * u, recent.y + 26 * u,
                       recent.w - 10 * u, 12 * u},
                      "No recent discoveries", theme.muted, theme.card, u, true,
                      5);
        } else {
          for (int i = 0; i < newCount; ++i)
            drawOverviewRecentRow(canvas, layout, ui, theme, recent, i,
                                  *newItems[i]);
        }
      } else {
        const int rows = std::max(oldCount, newCount);
        for (int i = 0; i < rows; ++i) {
          const Snapshot::DeviceItem* oldItem = i < oldCount ? oldItems[i]
                                                             : nullptr;
          const Snapshot::DeviceItem* newItem = i < newCount ? newItems[i]
                                                             : nullptr;
          if (!overviewRecentRowDiffers(oldItem, newItem)) continue;
          const int ry = recent.y + 2 * u + i * 12 * u;
          canvas.fill({recent.x + 2 * u, i > 0 ? ry - u : ry, recent.w - 4 * u,
                       i > 0 ? 12 * u : 11 * u},
                      theme.card);
          if (newItem != nullptr)
            drawOverviewRecentRow(canvas, layout, ui, theme, recent, i,
                                  *newItem);
        }
      }
    }
  }
}

void drawOverview(Canvas& canvas, const ScreenLayout& layout,
                  const Snapshot& snapshot, const UiState& ui,
                  const Theme& theme, bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  constexpr const char* tabs[3] = {"Live", "All time", "Recent"};
  drawPageTop(canvas, layout, 0, "Overview", nullptr, false, tabs, 3,
              ui.overviewTab, theme);
  beginBody(canvas, layout, theme);
  const Rect summary = overviewSummaryRect(layout, ui);
  const Rect allTime = overviewAllTimeRect(layout, ui);
  const Rect recent = overviewRecentCardRect(layout, ui);
  // Paint only the 3 px background gaps between cards and below the last card.
  canvas.fill({summary.x, summary.y + summary.h, summary.w, 3 * u}, theme.bg);
  canvas.fill({allTime.x + allTime.w, allTime.y, 3 * u, allTime.h},
              theme.bg);
  canvas.fill({allTime.x, allTime.y + allTime.h, body.w, 3 * u}, theme.bg);
  fillBodyBelow(canvas, body, theme, recent.y + recent.h);
  drawOverviewSummaryCard(canvas, layout, snapshot, ui, theme);
  drawOverviewAllTimeCard(canvas, layout, snapshot, ui, theme);
  drawOverviewChartCard(canvas, layout, snapshot, ui, theme);
  drawOverviewRecentCard(canvas, layout, snapshot, ui, theme);
  scrollbar(canvas, body, 194 * u,
            ui.scroll[static_cast<int>(Page::Overview)], u, theme);
  canvas.clearClip();
}

void drawWardrivePage(Canvas& canvas, const ScreenLayout& layout,
                      const Snapshot& snapshot, const UiState& ui,
                      const Theme& theme, bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const bool surveying = snapshot.wardriveActive || snapshot.wifiUp ||
                         snapshot.bleUp;
  constexpr const char* tabs[3] = {"Live", "Map", "History"};
  drawPageTop(canvas, layout, 1, "Wardrive", surveying ? "Surveying" : "Idle",
              surveying, tabs, 3, ui.wardriveTab, theme);
  beginBody(canvas, layout, theme);
  const int scroll = ui.scroll[static_cast<int>(Page::Wardrive)];
  const int y = body.y - scroll;

  if (ui.wardriveTab == 2) {
    const Rect card{body.x, y, body.w, 62 * u};
    panel(canvas, card, theme, theme.card, theme.cardBorder);
    drawCardTitle(canvas, card, "Session history", theme, u);
    canvas.tiny({card.x + 6 * u, card.y + 22 * u, card.w - 12 * u, 12 * u},
                "No archived sessions yet", theme.muted, theme.card, u, true, 5);
    canvas.tiny({card.x + 6 * u, card.y + 36 * u, card.w - 12 * u, 12 * u},
                "Current session only", theme.muted, theme.card, u, true, 5);
    fillBodyBelow(canvas, body, theme, card.y + card.h);
    scrollbar(canvas, body, 80 * u, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  const bool mapTab = ui.wardriveTab == 1;
  const int mapW = mapTab ? body.w : body.w * 54 / 100;
  const int mapH = mapTab ? 136 * u : 108 * u;
  const Rect mapCard{body.x, y, mapW, mapH};
  panel(canvas, mapCard, theme, theme.card, theme.cardBorder);
  drawDemoMap(canvas, inset(mapCard, 3 * u), theme, u);
  (void)snapshot;
  if (mapTab) fillBodyBelow(canvas, body, theme, mapCard.y + mapCard.h);

  if (!mapTab) {
    const int rightX = body.x + mapW + 3 * u;
    const int rightW = body.w - mapW - 3 * u;
    const Rect session{rightX, y, rightW, 54 * u};
    panel(canvas, session, theme, theme.card, theme.cardBorder);
    canvas.tiny({session.x + 4 * u, session.y + 3 * u, session.w - 8 * u, 10 * u},
                "Current Session", theme.heading, theme.card, u, false, 5);
    char buf[20];
    const int rowStart = session.y + 13 * u;
    const int rowH = 10 * u;
    formatCompactNumber(snapshot.wifi, buf, sizeof(buf));
    const int rowYs[4] = {rowStart, rowStart + rowH, rowStart + rowH * 2,
                          rowStart + rowH * 3};
    const Rect rowRect{session.x + 4 * u, 0, session.w - 8 * u, 10 * u};
    drawWifiIcon(canvas, session.x + 4 * u, rowYs[0], u, theme.heading);
    drawCountRow(canvas, session.x + 15 * u, rowYs[0], rowRect.w - 11 * u,
                 "APs", buf, theme.data, theme, u);
    formatCompactNumber(snapshot.ble, buf, sizeof(buf));
    drawBleIcon(canvas, session.x + 4 * u, rowYs[1], u, theme.heading);
    drawCountRow(canvas, session.x + 15 * u, rowYs[1], rowRect.w - 11 * u,
                 "BT Devs", buf, theme.data, theme, u);
    if (snapshot.wardriveDistanceMeters >= 1000.0) {
      std::snprintf(buf, sizeof(buf), "%.1f km",
                    snapshot.wardriveDistanceMeters / 1000.0);
    } else {
      std::snprintf(buf, sizeof(buf), "%.0f m", snapshot.wardriveDistanceMeters);
    }
    drawGpsPinIcon(canvas, session.x + 4 * u, rowYs[2] + u, u, true, theme);
    drawCountRow(canvas, session.x + 15 * u, rowYs[2], rowRect.w - 11 * u,
                 "Distance", buf, theme.data, theme, u);
    {
      char speed[20];
      if (snapshot.gpsHasFix)
        std::snprintf(speed, sizeof(speed), "%.1f km/h", snapshot.gpsSpeed);
      else
        std::snprintf(speed, sizeof(speed), "--");
      drawTitlesRow(canvas, session, session.x + 15 * u, rowYs[3],
                    rowRect.w - 11 * u, "Avg Spd", speed, theme.data, theme,
                    u);
    }

    const Rect pos = wardrivePositionCardRect(layout, ui);
    panel(canvas, pos, theme, theme.card, theme.cardBorder);
    canvas.text({pos.x + 4 * u, pos.y + 2 * u, pos.w - 8 * u, 10 * u},
                "Position", theme.heading, theme.card, u);
    if (snapshot.gpsHasFix) {
      char latBuf[20], lonBuf[20], altBuf[20], fixBuf[40];
      std::snprintf(latBuf, sizeof(latBuf), "%.4f", snapshot.gpsLatitude);
      std::snprintf(lonBuf, sizeof(lonBuf), "%.4f", snapshot.gpsLongitude);
      std::snprintf(altBuf, sizeof(altBuf), "%.0f m", snapshot.gpsAltitude);
      const char* status = snapshot.gpsStatusText[0] ? snapshot.gpsStatusText
                                                     : "3D";
      std::snprintf(fixBuf, sizeof(fixBuf), "%.12s (%d sats)", status,
                    snapshot.gpsSatellites);
      const int w = pos.w - 8 * u;
      drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 12 * u, w, "Lat", latBuf,
                    theme.data, theme, u);
      drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 20 * u, w, "Lon", lonBuf,
                    theme.data, theme, u);
      drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 28 * u, w, "Alt", altBuf,
                    theme.data, theme, u);
      drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 36 * u, w, "Fix", fixBuf,
                    theme.leaf, theme, u);
    } else {
      canvas.tiny({pos.x + 4 * u, pos.y + 18 * u, pos.w - 8 * u, 10 * u},
                  "No GNSS fix", theme.muted, theme.card, u, true, 5);
      canvas.tiny({pos.x + 4 * u, pos.y + 30 * u, pos.w - 8 * u, 10 * u},
                  "--", theme.muted, theme.card, u, true, 5);
    }
    // Background between the map/right cards and below the body cards.
    canvas.fill({body.x + mapW, y, 3 * u, mapH}, theme.bg);
    canvas.fill({rightX, y + 54 * u, rightW, 3 * u}, theme.bg);
    fillBodyBelow(canvas, body, theme, y + mapH);
  }
  scrollbar(canvas, body, (mapTab ? 136 : 108) * u, scroll, u, theme);
  canvas.clearClip();
}

void channelCounts(const Snapshot& snapshot, unsigned counts[15]) {
  std::memset(counts, 0, sizeof(unsigned) * 15);
  for (int i = 0; i < kMaxDeviceRows; ++i) {
    const auto& item = snapshot.deviceItems[i];
    if (item.ble || item.name[0] == '\0') continue;
    if (item.channel >= 1 && item.channel <= 14) ++counts[item.channel];
  }
}

void drawChannelChartContent(Canvas& canvas, Rect card, const Snapshot& snapshot,
                             const Theme& theme, int u) {
  unsigned counts[15]{};
  channelCounts(snapshot, counts);
  unsigned maxCount = 0;
  for (int ch = 1; ch <= 14; ++ch)
    if (counts[ch] > maxCount) maxCount = counts[ch];
  const Rect plot{card.x + 22 * u, card.y + 18 * u, card.w - 28 * u,
                  card.h - 30 * u};
  canvas.tiny({card.x + 2 * u, plot.y - 2 * u, 20 * u, 8 * u}, "100%",
              theme.muted, theme.card, u, false, 5);
  canvas.tiny({card.x + 2 * u, plot.y + plot.h / 2 - 4 * u, 19 * u, 8 * u},
              "50%", theme.muted, theme.card, u, false, 5);
  canvas.tiny({card.x + 2 * u, plot.y + plot.h - 6 * u, 19 * u, 8 * u}, "0%",
              theme.muted, theme.card, u, false, 5);
  for (int line = 0; line <= 2; ++line) {
    const int gy = plot.y + plot.h * line / 2;
    canvas.fill({plot.x, gy, plot.w, 1}, theme.divider);
  }
  const int slot = plot.w / 14;
  const int barW = std::max(2 * u, slot - 4 * u);
  for (int ch = 1; ch <= 14; ++ch) {
    const int barX = plot.x + (ch - 1) * slot + (slot - barW) / 2;
    const int maxH = plot.h - 2 * u;
    const int barH =
        maxCount > 0 ? static_cast<int>(maxH * counts[ch] / maxCount) : 0;
    if (barH > 0) {
      canvas.fill({barX, plot.y + plot.h - barH, barW, barH}, theme.highlight);
    }
    char label[4];
    std::snprintf(label, sizeof(label), "%d", ch);
    canvas.tiny({plot.x + (ch - 1) * slot, plot.y + plot.h + 2 * u, slot, 8 * u},
                label, theme.muted, theme.card, u, true, 5);
  }
  if (maxCount == 0) {
    canvas.tiny({plot.x, plot.y + plot.h / 2 - 8 * u, plot.w, 8 * u},
                "No channel data yet", theme.muted, theme.card, u, true, 5);
  }
}

void drawChannelChart(Canvas& canvas, Rect card, const Snapshot& snapshot,
                      const Theme& theme, int u) {
  drawCardTitle(canvas, card, "Channel Utilization (2.4 GHz)", theme, u);
  drawChannelChartContent(canvas, card, snapshot, theme, u);
}

void drawChannelChartUpdate(Canvas& canvas, Rect card, const Snapshot& snapshot,
                            const Theme& theme, int u) {
  const Rect plot{card.x + 22 * u, card.y + 18 * u, card.w - 28 * u,
                  card.h - 30 * u};
  const Rect dirty{card.x + 2 * u, plot.y - 2 * u, card.w - 4 * u,
                   card.h - 18 * u};
  canvas.fill(dirty, theme.card);
  drawChannelChartContent(canvas, card, snapshot, theme, u);
}

bool channelDataDiffers(const Snapshot& a, const Snapshot& b) {
  unsigned ca[15]{}, cb[15]{};
  channelCounts(a, ca);
  channelCounts(b, cb);
  return std::memcmp(ca, cb, sizeof(ca)) != 0;
}

void drawWifiPage(Canvas& canvas, const ScreenLayout& layout,
                  const Snapshot& snapshot, const UiState& ui, const Theme& theme,
                  bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const bool scanning = snapshot.wifiUp;
  constexpr const char* tabs[4] = {"Discover", "Channels", "EAPOL", "Tools"};
  drawPageTop(canvas, layout, 2, "Wi-Fi", scanning ? "Scanning" : "Idle",
              scanning, tabs, 4, ui.wifiTab, theme);
  beginBody(canvas, layout, theme);
  const int scroll = ui.scroll[static_cast<int>(Page::Wifi)];
  const int y = body.y - scroll;

  if (ui.wifiTab == 3) {
    // Tools tab: passive/active scan toggle.
    const Rect card{body.x, y, body.w, 56 * u};
    panel(canvas, card, theme, theme.card, theme.cardBorder);
    drawCardTitle(canvas, card, "Scan Tools", theme, u);
    canvas.tiny({card.x + 6 * u, card.y + 20 * u, card.w - 12 * u, 10 * u},
                "Passive Wi-Fi scan",
                theme.muted, theme.card, u, true, 5);
    canvas.tiny({card.x + 6 * u, card.y + 34 * u, card.w - 12 * u, 10 * u},
                (snapshot.activeScan ? "Active discovery: On"
                                     : "Active discovery: Off"),
                theme.muted, theme.card, u, true, 5);
    fillBodyBelow(canvas, body, theme, card.y + card.h);
    scrollbar(canvas, body, 90 * u, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  if (ui.wifiTab == 2) {
    // EAPOL tab: full-page list of discovered networks with handshake status.
    // Small header strip at top shows capture mode and current channel.
    const int rowH = 16 * u;
    const int headerStripH = 20 * u;
    const int listTop = body.y + headerStripH;
    const int listH = body.y + body.h - listTop;
    const int visibleRows = listH / rowH;
    const int firstRow = scroll / rowH;

    // Header strip: mode + channel + GO button.
    const Rect headerStrip{body.x, body.y, body.w, headerStripH};
    panel(canvas, headerStrip, theme, theme.card, theme.cardBorder);
    canvas.tiny({body.x + 6 * u, body.y + 4 * u, 120 * u, 10 * u},
                "EAPOL Capture", theme.ink, theme.card, u, false, 5);
    const char* modeLabels[2] = {"Deauth Only", "Deauth + Handshake"};
    const bool deauthMode = ui.eapolDeauthMode;
    // Mode toggle: right side of header strip.
    const int modeBtnX = body.x + body.w - 110 * u;
    const int modeBtnY = body.y + 4 * u;
    const int modeBtnW = 100 * u;
    const int modeBtnH = 10 * u;
    canvas.fill({modeBtnX, modeBtnY, modeBtnW, modeBtnH},
                deauthMode ? theme.amber : theme.card);
    canvas.border({modeBtnX, modeBtnY, modeBtnW, modeBtnH},
                  deauthMode ? theme.amber : theme.outline);
    canvas.tiny({modeBtnX + 2 * u, modeBtnY, modeBtnW - 4 * u, modeBtnH},
                modeLabels[deauthMode ? 1 : 0],
                deauthMode ? theme.onAmber : theme.ink,
                deauthMode ? theme.amber : theme.card, u, false, 5);

    const int chY = body.y + 14 * u;
    canvas.tiny({body.x + 6 * u, chY, 60 * u, 10 * u}, "Channel",
                theme.muted, theme.card, u, false, 5);
    char chBuf[8];
    std::snprintf(chBuf, sizeof(chBuf), "%u",
                  ui.eapolChannel > 0 ? ui.eapolChannel : 1);
    canvas.fill({body.x + 60 * u, chY, 30 * u, 10 * u},
                theme.card);
    canvas.tiny({body.x + 62 * u, chY, 26 * u, 10 * u}, chBuf,
                theme.data, theme.card, u, false, 5);

    // GO button: left-center of header strip.
    const int goBtnW = 60 * u;
    const int goBtnH = 16 * u;
    const int goBtnX = body.x + body.w / 2 - goBtnW / 2;
    const int goBtnY = body.y + 2 * u;
    const bool capturing = snapshot.eapolCapturing || snapshot.eapolDeauthActive;
    canvas.fill({goBtnX, goBtnY, goBtnW, goBtnH},
                capturing ? theme.amber : theme.brand);
    canvas.border({goBtnX, goBtnY, goBtnW, goBtnH},
                  capturing ? theme.amber : theme.brand);
    canvas.tiny({goBtnX, goBtnY, goBtnW, goBtnH},
                capturing ? "STOP" : "GO",
                capturing ? theme.onAmber : theme.onBrand,
                capturing ? theme.amber : theme.brand, u, true);

    const int ssidX = body.x + 4 * u;
    const int ssidW = body.w * 36 / 100;
    const int rssiX = body.x + body.w * 40 / 100;
    const int rssiW = body.w * 18 / 100;
    const int chX = body.x + body.w * 60 / 100;
    const int chW = body.w * 12 / 100;
    const int stateX = body.x + body.w * 74 / 100;
    const int stateW = body.w - (stateX - body.x) - 3 * u;

    canvas.tiny({ssidX, listTop + 2 * u, ssidW, 9 * u}, "SSID", theme.muted, theme.card, u, false, 5);
    canvas.tiny({rssiX, listTop + 2 * u, rssiW, 9 * u}, "RSSI", theme.muted, theme.card, u, false, 5);
    canvas.tiny({chX, listTop + 2 * u, chW, 9 * u}, "CH", theme.muted, theme.card, u, true, 5);
    canvas.tiny({stateX, listTop + 2 * u, stateW, 9 * u}, "HANDSHAKE", theme.muted, theme.card, u, false, 5);

    const Snapshot::DeviceItem* items[ui::kMaxDeviceRows];
    int itemCount = 0;
    for (int i = 0; i < ui::kMaxDeviceRows && itemCount < ui::kMaxDeviceRows; ++i) {
      const auto& it = snapshot.deviceItems[i];
      if (it.ble || it.name[0] == '\0') continue;
      items[itemCount++] = &it;
    }

    int drawn = 0;
    for (int i = 0; i < itemCount && drawn < visibleRows + 1; ++i) {
      const int idx = firstRow + i;
      if (idx >= itemCount) break;
      const auto& item = *items[idx];
      const int ry = listTop + 12 * u + i * rowH;
      const bool selected = ui.eapolSelectedIndex == idx;
      canvas.fill({body.x, ry, body.w, rowH}, selected ? theme.amber : theme.card);
      if (selected) canvas.border({body.x, ry, body.w, rowH}, theme.amber);

      drawWifiIcon(canvas, body.x + 4 * u, ry + 2 * u, u, theme.heading);
      const int nameX = body.x + 17 * u;
      const int nameW = ssidW - 14 * u;
      if (strLen(item.name) * 8 * u <= nameW) {
        canvas.text({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card, u);
      } else {
        canvas.tiny({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card, u, false, 5);
      }
      const int level = signalLength(item.rssi, 4);
      drawSignalBars(canvas, rssiX, ry + 3 * u, level, u, theme);
      char rssiBuf[16];
      std::snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", item.rssi);
      canvas.tiny({rssiX + 13 * u, ry, rssiW - 11 * u, 14 * u}, rssiBuf,
                  theme.muted, theme.card, u, false, 5);
      char chBuf[16];
      if (item.channel > 0) std::snprintf(chBuf, sizeof(chBuf), "%u", item.channel);
      else std::snprintf(chBuf, sizeof(chBuf), "--");
      canvas.tiny({chX, ry, chW, 14 * u}, chBuf, theme.data, theme.card, u, true, 5);

      const char* hsText = "—";
      std::uint16_t hsColor = theme.muted;
      for (int t = 0; t < snapshot.eapolTargetCount; ++t) {
        if (snapshot.eapolTargets[t].channel == item.channel) {
          const auto& et = snapshot.eapolTargets[t];
          switch (static_cast<core::EapolHandshakeState>(et.state)) {
            case core::EapolHandshakeState::Complete:
              hsText = "Handshake!"; hsColor = theme.leaf; break;
            case core::EapolHandshakeState::PmkidCaptured:
              hsText = "PMKID"; hsColor = theme.amber; break;
            case core::EapolHandshakeState::M3Seen:
              hsText = "M1 M2 M3"; hsColor = theme.amber; break;
            case core::EapolHandshakeState::M2Seen:
              hsText = "M1 M2"; hsColor = theme.muted; break;
            case core::EapolHandshakeState::M1Seen:
              hsText = "M1"; hsColor = theme.muted; break;
            default:
              hsText = "—"; hsColor = theme.muted; break;
          }
        }
      }
      canvas.tiny({stateX, ry, stateW, 14 * u}, hsText, hsColor, theme.card, u, false, 5);
      ++drawn;
    }

    const int statusY = listTop + 12 * u + visibleRows * rowH + 3 * u;
    canvas.tiny({body.x + 6 * u, statusY, body.w - 12 * u, 11 * u},
                snapshot.eapolCapturing ? "Capturing EAPOL..." :
                (snapshot.eapolDeauthActive ? "Deauth active" :
                (itemCount == 0 ? "No Wi-Fi networks discovered"
                                : "Tap a network to select target")),
                theme.muted, theme.card, u, true, 5);

    const int totalH = 12 * u + itemCount * rowH;
    scrollbar(canvas, body, totalH, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  const int tableH = 102 * u;
  const Rect table{body.x, y, body.w, tableH};
  panel(canvas, table, theme, theme.card, theme.cardBorder);
  if (ui.wifiTab == 0) {
    const int hdrY = table.y;
    const int ssidX = table.x + 4 * u;
    const int ssidW = table.w * 40 / 100;
    const int rssiX = table.x + table.w * 42 / 100;
    const int rssiW = table.w * 24 / 100;
    const int chX = table.x + table.w * 67 / 100;
    const int chW = table.w * 10 / 100;
    const int secX = table.x + table.w * 78 / 100;
    const int secW = table.w - (secX - table.x) - 3 * u;
    canvas.tiny({ssidX + 11 * u, hdrY, ssidW - 10 * u, 12 * u}, "SSID (Nearby)",
                theme.heading, theme.card, u, false, 5);
    canvas.tiny({rssiX, hdrY, rssiW, 12 * u}, "RSSI", theme.heading, theme.card,
                u, false, 5);
    canvas.tiny({chX, hdrY, chW, 12 * u}, "Ch", theme.heading, theme.card, u,
                false, 5);
    canvas.tiny({secX, hdrY, secW, 12 * u}, "Security", theme.heading,
                theme.card, u, false, 5);
    canvas.fill({table.x + 3 * u, hdrY + 11 * u, table.w - 6 * u, u},
                theme.divider);
    int shown = 0;
    for (int i = 0; i < kMaxDeviceRows && shown < 6; ++i) {
      const auto& item = snapshot.deviceItems[i];
      if (item.ble || item.name[0] == '\0') continue;
      const int ry = table.y + 12 * u + shown * 15 * u;
      if (shown > 0)
        canvas.fill({table.x + 3 * u, ry - u, table.w - 6 * u, u}, theme.divider);
      drawWifiIcon(canvas, table.x + 4 * u, ry + 2 * u, u, theme.heading);
      const int nameX = table.x + 17 * u;
      const int nameW = ssidW - 14 * u;
      if (strLen(item.name) * 8 * u <= nameW) {
        canvas.text({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card,
                    u);
      } else {
        canvas.tiny({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card,
                    u, false, 5);
      }
      const int level = signalLength(item.rssi, 4);
      drawSignalBars(canvas, rssiX, ry + 3 * u, level, u, theme);
      char rssiBuf[16];
      std::snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", item.rssi);
      canvas.tiny({rssiX + 13 * u, ry, rssiW - 11 * u, 14 * u}, rssiBuf,
                  theme.muted, theme.card, u, false, 5);
      char chBuf[16];
      if (item.channel > 0)
        std::snprintf(chBuf, sizeof(chBuf), "%u", item.channel);
      else
        std::snprintf(chBuf, sizeof(chBuf), "--");
      canvas.tiny({chX, ry, chW, 14 * u}, chBuf, theme.data, theme.card, u, true,
                  5);
      canvas.tiny({secX, ry, secW, 14 * u}, item.open ? "Open" : "Secured",
                  item.open ? theme.leaf : theme.data, theme.card, u, false, 5);
      ++shown;
    }
    if (shown == 0) {
      canvas.tiny({table.x + 5 * u, table.y + 34 * u, table.w - 10 * u, 11 * u},
                  "No Wi-Fi networks yet", theme.ink, theme.card, u, true, 5);
      canvas.tiny({table.x + 5 * u, table.y + 48 * u, table.w - 10 * u, 11 * u},
                  "Waiting for passive discoveries", theme.muted, theme.card, u,
                  true, 5);
    }
  } else {
    // Channels tab: large channel utilization chart.
    const Rect chart{body.x, y, body.w, tableH};
    panel(canvas, chart, theme, theme.card, theme.cardBorder);
    // Reuse the chart drawing by placing the title/plot on this card.
    drawChannelChart(canvas, chart, snapshot, theme, u);
    fillBodyBelow(canvas, body, theme, chart.y + chart.h);
    scrollbar(canvas, body, 110 * u, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  const Rect chart{body.x, table.y + tableH + 3 * u, body.w, 82 * u};
  canvas.fill({body.x, table.y + tableH, body.w, 3 * u}, theme.bg);
  panel(canvas, chart, theme, theme.card, theme.cardBorder);
  drawChannelChart(canvas, chart, snapshot, theme, u);
  fillBodyBelow(canvas, body, theme, chart.y + chart.h);
  scrollbar(canvas, body, 187 * u, scroll, u, theme);
  canvas.clearClip();
}

void drawBluetoothPage(Canvas& canvas, const ScreenLayout& layout,
                       const Snapshot& snapshot, const UiState& ui,
                       const Theme& theme, bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const bool discovering = snapshot.bleUp;
  constexpr const char* tabs[3] = {"Nearby", "Signals", "History"};
  drawPageTop(canvas, layout, 3, "Bluetooth",
              discovering ? "Discovering" : "Idle", discovering, tabs, 3,
              ui.bleTab, theme);
  beginBody(canvas, layout, theme);
  const int scroll = ui.scroll[static_cast<int>(Page::Bluetooth)];
  const int y = body.y - scroll;

  if (ui.bleTab == 1 || ui.bleTab == 2) {
    const Rect card{body.x, y, body.w, 72 * u};
    panel(canvas, card, theme, theme.card, theme.cardBorder);
    drawCardTitle(canvas, card, ui.bleTab == 1 ? "Signals" : "BLE History",
                  theme, u);
    char line[64];
    if (ui.bleTab == 1 && snapshot.hasBleSignal) {
      std::snprintf(line, sizeof(line), "Latest: %s  %d dBm",
                    snapshot.latestBle, snapshot.bleRssi);
    } else if (ui.bleTab == 1) {
      std::snprintf(line, sizeof(line), "No BLE signal yet");
    } else {
      std::snprintf(line, sizeof(line), "No BLE history yet");
    }
    canvas.tiny({card.x + 5 * u, card.y + 22 * u, card.w - 10 * u, 11 * u}, line,
                theme.muted, theme.card, u, true, 5);
    fillBodyBelow(canvas, body, theme, card.y + card.h);
    scrollbar(canvas, body, 100 * u, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  const int tableH = 102 * u;
  const Rect table{body.x, y, body.w, tableH};
  panel(canvas, table, theme, theme.card, theme.cardBorder);
  const int devX = table.x + 4 * u;
  const int devW = table.w * 38 / 100;
  const int typeX = table.x + table.w * 40 / 100;
  const int typeW = table.w * 12 / 100;
  const int rssiX = table.x + table.w * 52 / 100;
  const int rssiW = table.w * 22 / 100;
  const int addrX = table.x + table.w * 74 / 100;
  const int addrW = table.w - (addrX - table.x) - 3 * u;
  canvas.tiny({devX + 11 * u, table.y, devW - 10 * u, 12 * u}, "Device (Nearby)",
              theme.heading, theme.card, u, false, 5);
  canvas.tiny({typeX, table.y, typeW, 12 * u}, "Type", theme.heading, theme.card,
              u, false, 5);
  canvas.tiny({rssiX, table.y, rssiW, 12 * u}, "RSSI", theme.heading, theme.card,
              u, false, 5);
  canvas.tiny({addrX, table.y, addrW, 12 * u}, "Address", theme.heading,
              theme.card, u, false, 5);
  canvas.fill({table.x + 3 * u, table.y + 11 * u, table.w - 6 * u, u},
              theme.divider);
  int shown = 0;
  for (int i = 0; i < kMaxDeviceRows && shown < 6; ++i) {
    const auto& item = snapshot.deviceItems[i];
    if (!item.ble || item.name[0] == '\0') continue;
    const int ry = table.y + 12 * u + shown * 15 * u;
    if (shown > 0)
      canvas.fill({table.x + 3 * u, ry - u, table.w - 6 * u, u}, theme.divider);
    drawBleIcon(canvas, table.x + 4 * u, ry + 2 * u, u, theme.heading);
    const int nameX = table.x + 16 * u;
    const int nameW = devW - 13 * u;
    if (strLen(item.name) * 8 * u <= nameW) {
      canvas.text({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card,
                  u);
    } else {
      canvas.tiny({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card,
                  u, false, 5);
    }
    const char* type = item.type[0] ? item.type : "BLE";
    canvas.tiny({typeX, ry, typeW, 14 * u}, type, theme.muted, theme.card, u,
                false, 5);
    const int level = signalLength(item.rssi, 4);
    drawSignalBars(canvas, rssiX, ry + 3 * u, level, u, theme);
    char rssiBuf[16];
    std::snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", item.rssi);
    canvas.tiny({rssiX + 13 * u, ry, rssiW - 11 * u, 14 * u}, rssiBuf,
                theme.muted, theme.card, u, false, 5);
    canvas.tiny({addrX, ry, addrW, 14 * u}, item.address, theme.muted,
                theme.card, u, false, 5);
    ++shown;
  }
  if (shown == 0) {
    canvas.tiny({table.x + 5 * u, table.y + 34 * u, table.w - 10 * u, 11 * u},
                "No Bluetooth devices yet", theme.ink, theme.card, u, true, 5);
    canvas.tiny({table.x + 5 * u, table.y + 48 * u, table.w - 10 * u, 11 * u},
                "Waiting for BLE advertisements", theme.muted, theme.card, u,
                true, 5);
  }

  const Rect chart{body.x, table.y + tableH + 3 * u, body.w, 82 * u};
  canvas.fill({body.x, table.y + tableH, body.w, 3 * u}, theme.bg);
  panel(canvas, chart, theme, theme.card, theme.cardBorder);
  drawCardTitle(canvas, chart, "Signal Trend", theme, u);
  char dbm[16];
  if (snapshot.hasBleSignal)
    std::snprintf(dbm, sizeof(dbm), "%d dBm", snapshot.bleRssi);
  else
    std::snprintf(dbm, sizeof(dbm), "-- dBm");
  drawBadge(canvas, chart.x + chart.w - 4 * u, chart.y + 2 * u, dbm,
            snapshot.hasBleSignal, theme, u);
  const Rect plot{chart.x + 22 * u, chart.y + 17 * u, chart.w - 28 * u,
                  chart.h - 30 * u};
  canvas.tiny({chart.x + 2 * u, plot.y - 2 * u, 19 * u, 8 * u}, "-40",
              theme.muted, theme.card, u, false, 5);
  canvas.tiny({chart.x + 2 * u, plot.y + plot.h / 2 - 4 * u, 19 * u, 8 * u},
              "-65", theme.muted, theme.card, u, false, 5);
  canvas.tiny({chart.x + 2 * u, plot.y + plot.h - 6 * u, 19 * u, 8 * u}, "-90",
              theme.muted, theme.card, u, false, 5);
  for (int line = 0; line <= 2; ++line) {
    const int gy = plot.y + plot.h * line / 2;
    canvas.fill({plot.x, gy, plot.w, 1}, theme.divider);
  }
  const int count = std::min<int>(snapshot.bleSignalHistoryCount, 12);
  if (count >= 2) {
    auto valueY = [&](int rssi) {
      if (rssi > -40) rssi = -40;
      if (rssi < -90) rssi = -90;
      return plot.y + (rssi + 40) * (-1) * plot.h / 50;
    };
    for (int i = 0; i + 1 < count; ++i) {
      const int x0 = plot.x + plot.w * i / (count - 1);
      const int x1 = plot.x + plot.w * (i + 1) / (count - 1);
      const int y0 = valueY(snapshot.bleSignalHistory[i]);
      const int y1 = valueY(snapshot.bleSignalHistory[i + 1]);
      drawLine(canvas, x0, y0, x1, y1, theme.leaf, 2 * u, u);
    }
  } else {
    canvas.tiny({plot.x, plot.y + plot.h / 2 - 8 * u, plot.w, 8 * u},
                "Awaiting BLE signal samples", theme.muted, theme.card, u, true,
                5);
  }
  fillBodyBelow(canvas, body, theme, chart.y + chart.h);
  scrollbar(canvas, body, 187 * u, scroll, u, theme);
  canvas.clearClip();
}

void drawDronePage(Canvas& canvas, const ScreenLayout& layout,
                   const Snapshot& snapshot, const UiState& ui,
                   const Theme& theme, bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const bool receiving = snapshot.rid > 0 || snapshot.droneItemCount > 0;
  constexpr const char* tabs[3] = {"Remote ID", "Alerts", "History"};
  drawPageTop(canvas, layout, 4, "Drone", receiving ? "Receiving" : "Idle",
              receiving, tabs, 3, ui.droneTab, theme);
  beginBody(canvas, layout, theme);
  const int scroll = ui.scroll[static_cast<int>(Page::Drone)];
  const int y = body.y - scroll;

  if (ui.droneTab == 1 || ui.droneTab == 2) {
    const Rect card{body.x, y, body.w, 54 * u};
    panel(canvas, card, theme, theme.card, theme.cardBorder);
    drawCardTitle(canvas, card, ui.droneTab == 1 ? "Alerts" : "Drone History",
                  theme, u);
    canvas.tiny({card.x + 5 * u, card.y + 22 * u, card.w - 10 * u, 11 * u},
                ui.droneTab == 1 ? "No drone alerts"
                                 : "No drone history yet",
                theme.muted, theme.card, u, true, 5);
    fillBodyBelow(canvas, body, theme, card.y + card.h);
    scrollbar(canvas, body, 90 * u, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  const int tableH = 87 * u;
  const Rect table{body.x, y, body.w, tableH};
  panel(canvas, table, theme, theme.card, theme.cardBorder);
  const int idX = table.x + 4 * u;
  const int idW = table.w * 34 / 100;
  const int typeX = table.x + table.w * 36 / 100;
  const int typeW = table.w * 19 / 100;
  const int distX = table.x + table.w * 56 / 100;
  const int distW = table.w * 15 / 100;
  const int altX = table.x + table.w * 72 / 100;
  const int altW = table.w * 12 / 100;
  const int seenX = table.x + table.w * 85 / 100;
  const int seenW = table.w - (seenX - table.x) - 2 * u;
  canvas.tiny({idX, table.y, idW, 12 * u}, "Aircraft (RID)", theme.heading,
              theme.card, u, false, 5);
  canvas.tiny({typeX, table.y, typeW, 12 * u}, "Type", theme.heading,
              theme.card, u, false, 5);
  canvas.tiny({distX, table.y, distW, 12 * u}, "Dist", theme.heading,
              theme.card, u, false, 5);
  canvas.tiny({altX, table.y, altW, 12 * u}, "Alt", theme.heading, theme.card,
              u, false, 5);
  canvas.tiny({seenX, table.y, seenW, 12 * u}, "Seen", theme.heading,
              theme.card, u, false, 5);
  canvas.fill({table.x + 3 * u, table.y + 11 * u, table.w - 6 * u, u},
              theme.divider);
  const int rows = std::min<int>(snapshot.droneItemCount, 6);
  for (int i = 0; i < rows; ++i) {
    const auto& item = snapshot.droneItems[i];
    const int ry = table.y + 12 * u + i * 15 * u;
    if (i > 0)
      canvas.fill({table.x + 3 * u, ry - u, table.w - 6 * u, u}, theme.divider);
    drawTabIcon(canvas, {table.x + 3 * u, ry + 2 * u, 12 * u, 12 * u}, 4,
                theme.heading);
    canvas.tiny({idX + 11 * u, ry, idW - 10 * u, 14 * u},
                item.remoteId[0] ? item.remoteId : "--", theme.ink, theme.card,
                u, false, 5);
    canvas.tiny({typeX, ry, typeW, 14 * u}, item.type[0] ? item.type : "--",
                theme.muted, theme.card, u, false, 5);
    char buf[16];
    if (item.distanceMeters >= 1000.0f)
      std::snprintf(buf, sizeof(buf), "%.2f km", item.distanceMeters / 1000.0f);
    else if (item.distanceMeters > 0.0f)
      std::snprintf(buf, sizeof(buf), "%.0f m", item.distanceMeters);
    else
      std::snprintf(buf, sizeof(buf), "--");
    canvas.tiny({distX, ry, distW, 14 * u}, buf, theme.data, theme.card, u, false,
                5);
    if (item.altitudeMeters > 0.0f)
      std::snprintf(buf, sizeof(buf), "%.0f m", item.altitudeMeters);
    else
      std::snprintf(buf, sizeof(buf), "--");
    canvas.tiny({altX, ry, altW, 14 * u}, buf, theme.data, theme.card, u, false,
                5);
    canvas.tiny({seenX, ry, seenW, 14 * u},
                item.lastSeen[0] ? item.lastSeen : "--", theme.muted, theme.card,
                u, false, 5);
  }
  if (rows == 0) {
    canvas.tiny({table.x + 5 * u, table.y + 30 * u, table.w - 10 * u, 11 * u},
                "No aircraft detected", theme.ink, theme.card, u, true, 5);
    canvas.tiny({table.x + 5 * u, table.y + 44 * u, table.w - 10 * u, 11 * u},
                "Remote ID receiver idle", theme.muted, theme.card, u, true, 5);
  }

  const Rect status{body.x, table.y + tableH + 3 * u, body.w, 76 * u};
  canvas.fill({body.x, table.y + tableH, body.w, 3 * u}, theme.bg);
  panel(canvas, status, theme, theme.card, theme.cardBorder);
  canvas.text({status.x + 5 * u, status.y + 3 * u, status.w - 44 * u, 11 * u},
              "Receiver Status", theme.heading, theme.card, u);
  drawBadge(canvas, status.x + status.w - 4 * u, status.y + 3 * u,
            receiving ? "OK" : "Idle", receiving, theme, u);
  char line[32], duration[16];
  formatDuration(snapshot.uptimeSeconds, duration, sizeof(duration));
  const int rowX = status.x + 5 * u;
  const int rowW = status.w - 10 * u;
  const int rowY = status.y + 17 * u;
  drawTitlesRow(canvas, status, rowX, rowY, rowW, "Remote ID (ASTM F3411)",
                receiving ? "Listening" : "Not detected",
                receiving ? theme.leaf : theme.muted, theme, u);
  std::snprintf(line, sizeof(line), "%u",
                static_cast<unsigned>(snapshot.droneItemCount));
  drawTitlesRow(canvas, status, rowX, rowY + 11 * u, rowW, "Decoded Messages",
                line, theme.data, theme, u);
  std::snprintf(line, sizeof(line), "%lu",
                static_cast<unsigned long>(snapshot.rid));
  drawTitlesRow(canvas, status, rowX, rowY + 22 * u, rowW, "Unique Aircraft",
                line, theme.data, theme, u);
  drawTitlesRow(canvas, status, rowX, rowY + 33 * u, rowW, "Uptime", duration,
                theme.data, theme, u);
  fillBodyBelow(canvas, body, theme, status.y + status.h);
  scrollbar(canvas, body, 166 * u, scroll, u, theme);
  canvas.clearClip();
}

void drawLoraPage(Canvas& canvas, const ScreenLayout& layout,
                  const Snapshot& snapshot, const UiState& ui,
                  const Theme& theme, bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const bool active = snapshot.loraActive;
  constexpr const char* tabs[3] = {"Status", "Traffic", "History"};
  drawPageTop(canvas, layout, 5, "LoRa", active ? "Active" : "Idle", active,
              tabs, 3, ui.loraTab, theme);
  beginBody(canvas, layout, theme);
  const int scroll = ui.scroll[static_cast<int>(Page::Lora)];
  const int y = body.y - scroll;

  if (ui.loraTab == 1 || ui.loraTab == 2) {
    const Rect card{body.x, y, body.w, 64 * u};
    panel(canvas, card, theme, theme.card, theme.cardBorder);
    drawCardTitle(canvas, card, ui.loraTab == 1 ? "Traffic" : "LoRa History",
                  theme, u);
    unsigned rx = 0, tx = 0;
    for (int i = 0; i < 16; ++i) {
      rx += snapshot.loraRx[i];
      tx += snapshot.loraTx[i];
    }
    char line[48];
    if (ui.loraTab == 1) {
      if (rx == 0 && tx == 0)
        std::snprintf(line, sizeof(line), "No LoRa traffic yet");
      else
        std::snprintf(line, sizeof(line), "RX %u msgs / TX %u msgs", rx, tx);
    } else {
      std::snprintf(line, sizeof(line), "No LoRa history yet");
    }
    canvas.tiny({card.x + 5 * u, card.y + 24 * u, card.w - 10 * u, 11 * u}, line,
                theme.muted, theme.card, u, true, 5);
    fillBodyBelow(canvas, body, theme, card.y + card.h);
    scrollbar(canvas, body, 100 * u, scroll, u, theme);
    canvas.clearClip();
    return;
  }

  const int gap = 3 * u;
  const int moduleW = body.w * 56 / 100;
  const int linkW = body.w - moduleW - gap;
  const int cardH = 78 * u;
  const Rect module{body.x, y, moduleW, cardH};
  const Rect link{body.x + moduleW + gap, y, linkW, cardH};
  canvas.fill({module.x + moduleW, y, gap, cardH}, theme.bg);
  panel(canvas, module, theme, theme.card, theme.cardBorder);
  canvas.text({module.x + 4 * u, module.y + 2 * u, module.w - 8 * u, 11 * u},
              "Module Status", theme.heading, theme.card, u);
  const bool present = snapshot.loraModulePresent;
  const char* moduleName =
      present ? (snapshot.loraModule[0] ? snapshot.loraModule : "SX1276")
              : "Not detected";
  const char* labels[6] = {"Module", "Frequency", "Bandwidth",
                           "Spreading Factor", "Coding Rate", "Tx Power"};
  const char* presentValues[6] = {moduleName, "915.000 MHz", "125 kHz", "SF7",
                                  "4/5", "20 dBm"};
  const int rowX = module.x + 4 * u;
  const int rowW = module.w - 8 * u;
  for (int i = 0; i < 6; ++i) {
    const int ry = module.y + 15 * u + i * 10 * u;
    const char* value =
        (i == 0) ? moduleName : (present ? presentValues[i] : "--");
    drawTitlesRow(canvas, module, rowX, ry, rowW, labels[i], value,
                  present ? theme.data : theme.muted, theme, u);
  }

  panel(canvas, link, theme, theme.card, theme.cardBorder);
  // Small bar-chart icon beside the Link title.
  canvas.fill({link.x + 4 * u, link.y + 5 * u, u, 5 * u}, theme.heading);
  canvas.fill({link.x + 6 * u, link.y + 3 * u, u, 7 * u}, theme.heading);
  canvas.fill({link.x + 8 * u, link.y + 4 * u, u, 6 * u}, theme.heading);
  canvas.text({link.x + 12 * u, link.y + 2 * u, link.w - 14 * u, 11 * u}, "Link",
              theme.heading, theme.card, u);
  char val[20];
  const int lx = link.x + 4 * u;
  const int lw = link.w - 8 * u;
  if (snapshot.loraLinkUp && snapshot.loraRssi > -127)
    std::snprintf(val, sizeof(val), "%d dBm", snapshot.loraRssi);
  else
    std::snprintf(val, sizeof(val), "-- dBm");
  drawTitlesRow(canvas, link, lx, link.y + 18 * u, lw, "RSSI", val, theme.data,
                theme, u);
  if (snapshot.loraLinkUp)
    std::snprintf(val, sizeof(val), "%.1f dB", static_cast<double>(snapshot.loraSnr));
  else
    std::snprintf(val, sizeof(val), "--");
  drawTitlesRow(canvas, link, lx, link.y + 30 * u, lw, "SNR", val, theme.data,
                theme, u);
  canvas.tiny({lx, link.y + 44 * u, lw, 11 * u}, "Status", theme.muted,
              theme.card, u, false, 5);
  const bool online = snapshot.loraLinkUp || present;
  const Rect statusPill{lx, link.y + 56 * u, lw, 12 * u};
  canvas.fill(statusPill, online ? theme.badgeBg : theme.elevated);
  canvas.tiny(statusPill, online ? "Online" : "Offline",
              online ? theme.badgeInk : theme.muted,
              online ? theme.badgeBg : theme.elevated, u, true, 5);

  const Rect chart{body.x, module.y + cardH + 3 * u, body.w, 90 * u};
  canvas.fill({body.x, module.y + cardH, body.w, 3 * u}, theme.bg);
  panel(canvas, chart, theme, theme.card, theme.cardBorder);
  drawCardTitle(canvas, chart, "Activity (last 30 min)", theme, u);
  // Legend.
  canvas.fill({chart.x + chart.w - 82 * u, chart.y + 7 * u, 4 * u, 4 * u},
              theme.highlight);
  canvas.tiny({chart.x + chart.w - 76 * u, chart.y + 4 * u, 34 * u, 9 * u},
              "RX", theme.muted, theme.card, u, false, 5);
  canvas.fill({chart.x + chart.w - 42 * u, chart.y + 7 * u, 4 * u, 4 * u},
              theme.amber);
  canvas.tiny({chart.x + chart.w - 36 * u, chart.y + 4 * u, 32 * u, 9 * u},
              "TX", theme.muted, theme.card, u, false, 5);
  const Rect plot{chart.x + 18 * u, chart.y + 18 * u, chart.w - 24 * u,
                  chart.h - 32 * u};
  for (int line = 0; line <= 2; ++line) {
    const int gy = plot.y + plot.h * line / 2;
    canvas.fill({plot.x, gy, plot.w, 1}, theme.divider);
  }
  canvas.tiny({chart.x + 2 * u, plot.y - 2 * u, 15 * u, 8 * u}, "80",
              theme.muted, theme.card, u, false, 5);
  canvas.tiny({chart.x + 2 * u, plot.y + plot.h / 2 - 4 * u, 15 * u, 8 * u},
              "40", theme.muted, theme.card, u, false, 5);
  canvas.tiny({chart.x + 2 * u, plot.y + plot.h - 6 * u, 15 * u, 8 * u}, "0",
              theme.muted, theme.card, u, false, 5);
  unsigned maxActivity = 0;
  for (int i = 0; i < 16; ++i) {
    const unsigned total = snapshot.loraRx[i] + snapshot.loraTx[i];
    if (total > maxActivity) maxActivity = total;
  }
  const int slot = plot.w / 16;
  const int barW = std::max(2 * u, slot - 3 * u);
  for (int i = 0; i < 16; ++i) {
    const int bx = plot.x + i * slot + (slot - barW) / 2;
    const int rxH = maxActivity > 0
                        ? static_cast<int>((plot.h - 2 * u) * snapshot.loraRx[i] /
                                           maxActivity)
                        : 0;
    const int txH = maxActivity > 0
                        ? static_cast<int>((plot.h - 2 * u) * snapshot.loraTx[i] /
                                           maxActivity)
                        : 0;
    const int base = plot.y + plot.h;
    if (rxH > 0) canvas.fill({bx, base - rxH, barW, rxH}, theme.highlight);
    if (txH > 0) canvas.fill({bx, base - rxH - txH, barW, txH}, theme.amber);
  }
  constexpr const char* axis[5] = {"-30m", "-25m", "-20m", "-15m", "-10m"};
  for (int i = 0; i < 5; ++i) {
    const int lx2 = plot.x + plot.w * (i + (i == 4 ? 1 : 0)) / 4;
    if (i == 4) {
      canvas.tinyRight({chart.x + 2 * u, plot.y + plot.h + 2 * u,
                        chart.w - 4 * u, 8 * u},
                       "Now", theme.muted, theme.card, u, 5);
    } else {
      canvas.tiny({lx2 - 10 * u, plot.y + plot.h + 2 * u, 22 * u, 8 * u},
                  axis[i], theme.muted, theme.card, u, false, 5);
    }
  }
  if (maxActivity == 0) {
    canvas.tiny({plot.x, plot.y + plot.h / 2 - 8 * u, plot.w, 8 * u},
                "No LoRa activity yet", theme.muted, theme.card, u, true, 5);
  }
  fillBodyBelow(canvas, body, theme, chart.y + chart.h);
  scrollbar(canvas, body, 171 * u, scroll, u, theme);
  canvas.clearClip();
}

void updatePageBadge(Canvas& canvas, const ScreenLayout& layout,
                     const char* label, bool on, int maxChars,
                     const Theme& theme) {
  const int u = layout.unit;
  const Rect title = layout.pageTitle();
  const int maxW = maxChars * 5 * u + 13 * u;
  const Rect clear{title.x + title.w - maxW, title.y + 2 * u, maxW, 13 * u};
  canvas.fill(clear, theme.bg);
  drawBadge(canvas, title.x + title.w, title.y + 2 * u, label, on, theme, u);
}

// --- Wardrive live updates ------------------------------------------------

void wardriveSessionValues(const Snapshot& snapshot, char aps[20],
                           char bts[20], char dist[20], char speed[20]) {
  formatCompactNumber(snapshot.wifi, aps, 20);
  formatCompactNumber(snapshot.ble, bts, 20);
  if (snapshot.wardriveDistanceMeters >= 1000.0) {
    std::snprintf(dist, 20, "%.1f km",
                  snapshot.wardriveDistanceMeters / 1000.0);
  } else {
    std::snprintf(dist, 20, "%.0f m", snapshot.wardriveDistanceMeters);
  }
  if (snapshot.gpsHasFix)
    std::snprintf(speed, 20, "%.1f km/h", snapshot.gpsSpeed);
  else
    std::snprintf(speed, 20, "--");
}

bool wardrivePositionValues(const Snapshot& snapshot, char lat[20],
                            char lon[20], char alt[20], char fix[40]) {
  if (!snapshot.gpsHasFix) return false;
  std::snprintf(lat, 20, "%.4f", snapshot.gpsLatitude);
  std::snprintf(lon, 20, "%.4f", snapshot.gpsLongitude);
  std::snprintf(alt, 20, "%.0f m", snapshot.gpsAltitude);
  const char* status =
      snapshot.gpsStatusText[0] ? snapshot.gpsStatusText : "3D";
  std::snprintf(fix, 40, "%.12s (%d sats)", status, snapshot.gpsSatellites);
  return true;
}

void drawWardrivePositionCard(Canvas& canvas, const ScreenLayout& layout,
                              const Snapshot& snapshot, const UiState& ui,
                              const Theme& theme) {
  const int u = layout.unit;
  const Rect pos = wardrivePositionCardRect(layout, ui);
  panel(canvas, pos, theme, theme.card, theme.cardBorder);
  canvas.text({pos.x + 4 * u, pos.y + 2 * u, pos.w - 8 * u, 10 * u},
              "Position", theme.heading, theme.card, u);
  if (snapshot.gpsHasFix) {
    char latBuf[20], lonBuf[20], altBuf[20], fixBuf[40];
    wardrivePositionValues(snapshot, latBuf, lonBuf, altBuf, fixBuf);
    const int w = pos.w - 8 * u;
    drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 12 * u, w, "Lat", latBuf,
                  theme.data, theme, u);
    drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 20 * u, w, "Lon", lonBuf,
                  theme.data, theme, u);
    drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 28 * u, w, "Alt", altBuf,
                  theme.data, theme, u);
    drawTitlesRow(canvas, pos, pos.x + 4 * u, pos.y + 36 * u, w, "Fix", fixBuf,
                  theme.leaf, theme, u);
  } else {
    canvas.tiny({pos.x + 4 * u, pos.y + 18 * u, pos.w - 8 * u, 10 * u},
                "No GNSS fix", theme.muted, theme.card, u, true, 5);
    canvas.tiny({pos.x + 4 * u, pos.y + 30 * u, pos.w - 8 * u, 10 * u},
                "--", theme.muted, theme.card, u, true, 5);
  }
}

void updateWardriveSessionRow(Canvas& canvas, const ScreenLayout& layout,
                              const Snapshot& snapshot, const UiState& ui,
                              const Theme& theme, int row) {
  const int u = layout.unit;
  const Rect body = layout.pageBody();
  const int scroll = ui.scroll[static_cast<int>(Page::Wardrive)];
  const int y = body.y - scroll;
  const int mapW = body.w * 54 / 100;
  const int rightX = body.x + mapW + 3 * u;
  const int rightW = body.w - mapW - 3 * u;
  const Rect session{rightX, y, rightW, 54 * u};
  const int rowStart = session.y + 13 * u;
  const int rowH = 10 * u;
  const int rowYs[4] = {rowStart, rowStart + rowH, rowStart + rowH * 2,
                        rowStart + rowH * 3};
  const int width = session.w - 19 * u;
  const int x = session.x + 15 * u;
  const int cellH = 8 * u;
  const int rrH = row < 3 ? 11 * u : 10 * u;
  const int glyphY = rowYs[row] + (rrH - cellH) / 2;
  canvas.fill({x, glyphY, width, cellH}, theme.card);
  char aps[20], bts[20], dist[20], speed[20];
  wardriveSessionValues(snapshot, aps, bts, dist, speed);
  if (row == 0) {
    drawCountRow(canvas, x, rowYs[0], width, "APs", aps, theme.data, theme, u);
  } else if (row == 1) {
    drawCountRow(canvas, x, rowYs[1], width, "BT Devs", bts, theme.data, theme,
                 u);
  } else if (row == 2) {
    drawCountRow(canvas, x, rowYs[2], width, "Distance", dist, theme.data,
                 theme, u);
  } else {
    drawTitlesRow(canvas, session, x, rowYs[3], width, "Avg Spd", speed,
                  theme.data, theme, u);
  }
}

void updateWardriveLive(Canvas& canvas, const ScreenLayout& layout,
                        const Snapshot& snapshot, const Snapshot& previous,
                        const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  const bool oldSurveying = previous.wardriveActive || previous.wifiUp ||
                            previous.bleUp;
  const bool surveying =
      snapshot.wardriveActive || snapshot.wifiUp || snapshot.bleUp;
  if (oldSurveying != surveying) {
    canvas.clip(layout.pageTitle());
    updatePageBadge(canvas, layout, surveying ? "Surveying" : "Idle",
                    surveying, 9, theme);
    canvas.clearClip();
  }
  if (ui.wardriveTab != 0) return;

  canvas.clip(layout.pageBody());
  char oldVals[4][20], newVals[4][20];
  wardriveSessionValues(previous, oldVals[0], oldVals[1], oldVals[2],
                        oldVals[3]);
  wardriveSessionValues(snapshot, newVals[0], newVals[1], newVals[2],
                        newVals[3]);
  for (int row = 0; row < 4; ++row) {
    if (std::strcmp(oldVals[row], newVals[row]) != 0)
      updateWardriveSessionRow(canvas, layout, snapshot, ui, theme, row);
  }

  const bool oldFix = previous.gpsHasFix;
  const bool newFix = snapshot.gpsHasFix;
  if (oldFix != newFix) {
    drawWardrivePositionCard(canvas, layout, snapshot, ui, theme);
  } else if (newFix) {
    char oldLat[20], oldLon[20], oldAlt[20], oldFixText[40];
    char newLat[20], newLon[20], newAlt[20], newFixText[40];
    wardrivePositionValues(previous, oldLat, oldLon, oldAlt, oldFixText);
    wardrivePositionValues(snapshot, newLat, newLon, newAlt, newFixText);
    const char* oldFields[4] = {oldLat, oldLon, oldAlt, oldFixText};
    const char* newFields[4] = {newLat, newLon, newAlt, newFixText};
    const char* labels[4] = {"Lat", "Lon", "Alt", "Fix"};
    const Rect pos = wardrivePositionCardRect(layout, ui);
    for (int row = 0; row < 4; ++row) {
      if (std::strcmp(oldFields[row], newFields[row]) == 0) continue;
      const int rowY = pos.y + (12 + row * 8) * u;
      const int glyphY = rowY + u;
      canvas.fill({pos.x + 4 * u, glyphY, pos.w - 8 * u, 8 * u}, theme.card);
      drawTitlesRow(canvas, pos, pos.x + 4 * u, rowY, pos.w - 8 * u,
                    labels[row], newFields[row],
                    row == 3 ? theme.leaf : theme.data, theme, u);
    }
  }
  canvas.clearClip();
}

// --- Wi-Fi live updates ---------------------------------------------------

int collectWifiItems(const Snapshot& snapshot,
                     const Snapshot::DeviceItem* out[6]) {
  int count = 0;
  for (int i = 0; i < kMaxDeviceRows && count < 6; ++i) {
    const auto& item = snapshot.deviceItems[i];
    if (item.ble || item.name[0] == '\0') continue;
    out[count++] = &item;
  }
  return count;
}

bool wifiRowDiffers(const Snapshot::DeviceItem* a,
                    const Snapshot::DeviceItem* b) {
  if (a == nullptr || b == nullptr) return a != b;
  return a->rssi != b->rssi || a->channel != b->channel ||
         a->open != b->open || std::strcmp(a->name, b->name) != 0;
}

void drawWifiDiscoverRow(Canvas& canvas, Rect table, const Theme& theme, int u,
                         int shown, const Snapshot::DeviceItem& item) {
  const int ssidW = table.w * 40 / 100;
  const int rssiX = table.x + table.w * 42 / 100;
  const int rssiW = table.w * 24 / 100;
  const int chX = table.x + table.w * 67 / 100;
  const int chW = table.w * 10 / 100;
  const int secX = table.x + table.w * 78 / 100;
  const int secW = table.w - (secX - table.x) - 3 * u;
  const int ry = table.y + 12 * u + shown * 15 * u;
  if (shown > 0)
    canvas.fill({table.x + 3 * u, ry - u, table.w - 6 * u, u}, theme.divider);
  drawWifiIcon(canvas, table.x + 4 * u, ry + 2 * u, u, theme.heading);
  const int nameX = table.x + 17 * u;
  const int nameW = ssidW - 14 * u;
  if (strLen(item.name) * 8 * u <= nameW) {
    canvas.text({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card,
                u);
  } else {
    canvas.tiny({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card, u,
                false, 5);
  }
  const int level = signalLength(item.rssi, 4);
  drawSignalBars(canvas, rssiX, ry + 3 * u, level, u, theme);
  char rssiBuf[16];
  std::snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", item.rssi);
  canvas.tiny({rssiX + 13 * u, ry, rssiW - 11 * u, 14 * u}, rssiBuf,
              theme.muted, theme.card, u, false, 5);
  char chBuf[16];
  if (item.channel > 0)
    std::snprintf(chBuf, sizeof(chBuf), "%u", item.channel);
  else
    std::snprintf(chBuf, sizeof(chBuf), "--");
  canvas.tiny({chX, ry, chW, 14 * u}, chBuf, theme.data, theme.card, u, true, 5);
  canvas.tiny({secX, ry, secW, 14 * u}, item.open ? "Open" : "Secured",
              item.open ? theme.leaf : theme.data, theme.card, u, false, 5);
}

void updateWifiRows(Canvas& canvas, Rect table, const Snapshot& snapshot,
                    const Snapshot& previous, const Theme& theme, int u,
                    int tableH) {
  const Snapshot::DeviceItem* oldItems[6]{};
  const Snapshot::DeviceItem* newItems[6]{};
  const int oldCount = collectWifiItems(previous, oldItems);
  const int newCount = collectWifiItems(snapshot, newItems);
  bool differs = oldCount != newCount;
  for (int i = 0; !differs && i < oldCount; ++i)
    differs = wifiRowDiffers(oldItems[i], newItems[i]);
  if (!differs) return;
  const Rect list{table.x + 2 * u, table.y + 12 * u, table.w - 4 * u,
                  tableH - 13 * u};
  if (oldCount == 0 || newCount == 0) {
    canvas.fill(list, theme.card);
    if (newCount == 0) {
      canvas.tiny({table.x + 5 * u, table.y + 34 * u, table.w - 10 * u, 11 * u},
                  "No Wi-Fi networks yet", theme.ink, theme.card, u, true, 5);
      canvas.tiny({table.x + 5 * u, table.y + 48 * u, table.w - 10 * u, 11 * u},
                  "Waiting for passive discoveries", theme.muted, theme.card, u,
                  true, 5);
    } else {
      for (int i = 0; i < newCount; ++i)
        drawWifiDiscoverRow(canvas, table, theme, u, i, *newItems[i]);
    }
    return;
  }
  const int rows = std::max(oldCount, newCount);
  for (int i = 0; i < rows; ++i) {
    const Snapshot::DeviceItem* oldItem = i < oldCount ? oldItems[i] : nullptr;
    const Snapshot::DeviceItem* newItem = i < newCount ? newItems[i] : nullptr;
    if (!wifiRowDiffers(oldItem, newItem)) continue;
    const int ry = table.y + 12 * u + i * 15 * u;
    canvas.fill({table.x + 2 * u, i > 0 ? ry - u : ry, table.w - 4 * u,
                 i > 0 ? 15 * u : 14 * u},
                theme.card);
    if (newItem != nullptr)
      drawWifiDiscoverRow(canvas, table, theme, u, i, *newItem);
  }
}

void updateWifiLive(Canvas& canvas, const ScreenLayout& layout,
                    const Snapshot& snapshot, const Snapshot& previous,
                    const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  if (snapshot.wifiUp != previous.wifiUp) {
    canvas.clip(layout.pageTitle());
    updatePageBadge(canvas, layout, snapshot.wifiUp ? "Scanning" : "Idle",
                    snapshot.wifiUp, 8, theme);
    canvas.clearClip();
  }
  const Rect body = layout.pageBody();
  const int scroll = ui.scroll[static_cast<int>(Page::Wifi)];
  const int y = body.y - scroll;

  if (ui.wifiTab == 2 || ui.wifiTab == 3) {
    if (ui.wifiTab == 3 && snapshot.activeScan != previous.activeScan) {
      canvas.clip(body);
      const Rect card{body.x, y, body.w, 56 * u};
      const Rect line{card.x + 6 * u, card.y + 34 * u, card.w - 12 * u, 10 * u};
      canvas.fill({line.x, line.y + (10 * u - 8 * u) / 2, line.w, 8 * u},
                  theme.card);
      canvas.tiny(line, snapshot.activeScan ? "Active discovery: On"
                                            : "Active discovery: Off",
                  theme.muted, theme.card, u, true, 5);
      canvas.clearClip();
    }
    return;
  }

  const int tableH = 102 * u;
  canvas.clip(body);
  if (ui.wifiTab == 1) {
    if (channelDataDiffers(previous, snapshot)) {
      const Rect chart{body.x, y, body.w, tableH};
      drawChannelChartUpdate(canvas, chart, snapshot, theme, u);
    }
    canvas.clearClip();
    return;
  }

  const Rect table{body.x, y, body.w, tableH};
  updateWifiRows(canvas, table, snapshot, previous, theme, u, tableH);
  if (channelDataDiffers(previous, snapshot)) {
    const Rect chart{body.x, table.y + tableH + 3 * u, body.w, 82 * u};
    drawChannelChartUpdate(canvas, chart, snapshot, theme, u);
  }
  canvas.clearClip();
}

// --- Bluetooth live updates -----------------------------------------------

int collectBleItems(const Snapshot& snapshot,
                    const Snapshot::DeviceItem* out[6]) {
  int count = 0;
  for (int i = 0; i < kMaxDeviceRows && count < 6; ++i) {
    const auto& item = snapshot.deviceItems[i];
    if (!item.ble || item.name[0] == '\0') continue;
    out[count++] = &item;
  }
  return count;
}

bool bleRowDiffers(const Snapshot::DeviceItem* a,
                   const Snapshot::DeviceItem* b) {
  if (a == nullptr || b == nullptr) return a != b;
  return a->rssi != b->rssi || std::strcmp(a->name, b->name) != 0 ||
         std::strcmp(a->type, b->type) != 0 ||
         std::strcmp(a->address, b->address) != 0;
}

void drawBleNearbyRow(Canvas& canvas, Rect table, const Theme& theme, int u,
                      int shown, const Snapshot::DeviceItem& item) {
  const int devW = table.w * 38 / 100;
  const int typeX = table.x + table.w * 40 / 100;
  const int typeW = table.w * 12 / 100;
  const int rssiX = table.x + table.w * 52 / 100;
  const int rssiW = table.w * 22 / 100;
  const int addrX = table.x + table.w * 74 / 100;
  const int addrW = table.w - (addrX - table.x) - 3 * u;
  const int ry = table.y + 12 * u + shown * 15 * u;
  if (shown > 0)
    canvas.fill({table.x + 3 * u, ry - u, table.w - 6 * u, u}, theme.divider);
  drawBleIcon(canvas, table.x + 4 * u, ry + 2 * u, u, theme.heading);
  const int nameX = table.x + 16 * u;
  const int nameW = devW - 13 * u;
  if (strLen(item.name) * 8 * u <= nameW) {
    canvas.text({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card,
                u);
  } else {
    canvas.tiny({nameX, ry, nameW, 14 * u}, item.name, theme.ink, theme.card, u,
                false, 5);
  }
  const char* type = item.type[0] ? item.type : "BLE";
  canvas.tiny({typeX, ry, typeW, 14 * u}, type, theme.muted, theme.card, u,
              false, 5);
  const int level = signalLength(item.rssi, 4);
  drawSignalBars(canvas, rssiX, ry + 3 * u, level, u, theme);
  char rssiBuf[16];
  std::snprintf(rssiBuf, sizeof(rssiBuf), "%d dBm", item.rssi);
  canvas.tiny({rssiX + 13 * u, ry, rssiW - 11 * u, 14 * u}, rssiBuf,
              theme.muted, theme.card, u, false, 5);
  canvas.tiny({addrX, ry, addrW, 14 * u}, item.address, theme.muted,
              theme.card, u, false, 5);
}

void updateBleRows(Canvas& canvas, Rect table, const Snapshot& snapshot,
                   const Snapshot& previous, const Theme& theme, int u,
                   int tableH) {
  const Snapshot::DeviceItem* oldItems[6]{};
  const Snapshot::DeviceItem* newItems[6]{};
  const int oldCount = collectBleItems(previous, oldItems);
  const int newCount = collectBleItems(snapshot, newItems);
  bool differs = oldCount != newCount;
  for (int i = 0; !differs && i < oldCount; ++i)
    differs = bleRowDiffers(oldItems[i], newItems[i]);
  if (!differs) return;
  if (oldCount == 0 || newCount == 0) {
    canvas.fill({table.x + 2 * u, table.y + 12 * u, table.w - 4 * u,
                 tableH - 13 * u},
                theme.card);
    if (newCount == 0) {
      canvas.tiny({table.x + 5 * u, table.y + 34 * u, table.w - 10 * u, 11 * u},
                  "No Bluetooth devices yet", theme.ink, theme.card, u, true,
                  5);
      canvas.tiny({table.x + 5 * u, table.y + 48 * u, table.w - 10 * u, 11 * u},
                  "Waiting for BLE advertisements", theme.muted, theme.card, u,
                  true, 5);
    } else {
      for (int i = 0; i < newCount; ++i)
        drawBleNearbyRow(canvas, table, theme, u, i, *newItems[i]);
    }
    return;
  }
  const int rows = std::max(oldCount, newCount);
  for (int i = 0; i < rows; ++i) {
    const Snapshot::DeviceItem* oldItem = i < oldCount ? oldItems[i] : nullptr;
    const Snapshot::DeviceItem* newItem = i < newCount ? newItems[i] : nullptr;
    if (!bleRowDiffers(oldItem, newItem)) continue;
    const int ry = table.y + 12 * u + i * 15 * u;
    canvas.fill({table.x + 2 * u, i > 0 ? ry - u : ry, table.w - 4 * u,
                 i > 0 ? 15 * u : 14 * u},
                theme.card);
    if (newItem != nullptr)
      drawBleNearbyRow(canvas, table, theme, u, i, *newItem);
  }
}

void formatBleSignalsLine(const Snapshot& snapshot, char* out,
                          std::size_t size) {
  if (snapshot.hasBleSignal) {
    std::snprintf(out, size, "Latest: %s  %d dBm", snapshot.latestBle,
                  snapshot.bleRssi);
  } else {
    std::snprintf(out, size, "No BLE signal yet");
  }
}

void drawBleBadge(Canvas& canvas, Rect chart, const Snapshot& snapshot,
                  const Theme& theme, int u) {
  const int rightEdge = chart.x + chart.w - 4 * u;
  const int maxW = 9 * 5 * u + 13 * u;
  canvas.fill({rightEdge - maxW, chart.y + 2 * u, maxW, 13 * u}, theme.card);
  char dbm[16];
  if (snapshot.hasBleSignal)
    std::snprintf(dbm, sizeof(dbm), "%d dBm", snapshot.bleRssi);
  else
    std::snprintf(dbm, sizeof(dbm), "-- dBm");
  drawBadge(canvas, rightEdge, chart.y + 2 * u, dbm, snapshot.hasBleSignal,
            theme, u);
}

void drawBleSignalPlotContent(Canvas& canvas, Rect chart,
                              const Snapshot& snapshot, const Theme& theme,
                              int u) {
  const Rect plot{chart.x + 22 * u, chart.y + 17 * u, chart.w - 28 * u,
                  chart.h - 30 * u};
  for (int line = 0; line <= 2; ++line) {
    const int gy = plot.y + plot.h * line / 2;
    canvas.fill({plot.x, gy, plot.w, 1}, theme.divider);
  }
  const int count = std::min<int>(snapshot.bleSignalHistoryCount, 12);
  if (count >= 2) {
    auto valueY = [&](int rssi) {
      if (rssi > -40) rssi = -40;
      if (rssi < -90) rssi = -90;
      return plot.y + (rssi + 40) * (-1) * plot.h / 50;
    };
    for (int i = 0; i + 1 < count; ++i) {
      const int x0 = plot.x + plot.w * i / (count - 1);
      const int x1 = plot.x + plot.w * (i + 1) / (count - 1);
      const int y0 = valueY(snapshot.bleSignalHistory[i]);
      const int y1 = valueY(snapshot.bleSignalHistory[i + 1]);
      drawLine(canvas, x0, y0, x1, y1, theme.leaf, 2 * u, u);
    }
  } else {
    canvas.tiny({plot.x, plot.y + plot.h / 2 - 8 * u, plot.w, 8 * u},
                "Awaiting BLE signal samples", theme.muted, theme.card, u, true,
                5);
  }
}

void updateBleLive(Canvas& canvas, const ScreenLayout& layout,
                   const Snapshot& snapshot, const Snapshot& previous,
                   const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  if (snapshot.bleUp != previous.bleUp) {
    canvas.clip(layout.pageTitle());
    updatePageBadge(canvas, layout,
                    snapshot.bleUp ? "Discovering" : "Idle", snapshot.bleUp, 11,
                    theme);
    canvas.clearClip();
  }
  const Rect body = layout.pageBody();
  const int scroll = ui.scroll[static_cast<int>(Page::Bluetooth)];
  const int y = body.y - scroll;
  canvas.clip(body);

  if (ui.bleTab == 1 || ui.bleTab == 2) {
    if (ui.bleTab == 1) {
      char oldLine[64], newLine[64];
      formatBleSignalsLine(previous, oldLine, sizeof(oldLine));
      formatBleSignalsLine(snapshot, newLine, sizeof(newLine));
      if (std::strcmp(oldLine, newLine) != 0) {
        const Rect card{body.x, y, body.w, 72 * u};
        const Rect line{card.x + 5 * u, card.y + 22 * u, card.w - 10 * u,
                        11 * u};
        canvas.fill({line.x, line.y + (11 * u - 8 * u) / 2, line.w, 8 * u},
                    theme.card);
        canvas.tiny(line, newLine, theme.muted, theme.card, u, true, 5);
      }
    }
    canvas.clearClip();
    return;
  }

  const int tableH = 102 * u;
  const Rect table{body.x, y, body.w, tableH};
  updateBleRows(canvas, table, snapshot, previous, theme, u, tableH);

  const Rect chart{body.x, table.y + tableH + 3 * u, body.w, 82 * u};
  const bool badgeChanged =
      previous.hasBleSignal != snapshot.hasBleSignal ||
      previous.bleRssi != snapshot.bleRssi;
  if (badgeChanged) drawBleBadge(canvas, chart, snapshot, theme, u);
  const bool plotChanged =
      previous.bleSignalHistoryCount != snapshot.bleSignalHistoryCount ||
      std::memcmp(previous.bleSignalHistory, snapshot.bleSignalHistory,
                  sizeof(snapshot.bleSignalHistory)) != 0;
  if (plotChanged) {
    const Rect plot{chart.x + 22 * u, chart.y + 17 * u, chart.w - 28 * u,
                    chart.h - 30 * u};
    canvas.fill({plot.x - 2 * u, plot.y - 2 * u, plot.w + 4 * u,
                 plot.h + 4 * u},
                theme.card);
    drawBleSignalPlotContent(canvas, chart, snapshot, theme, u);
  }
  canvas.clearClip();
}

// --- Drone live updates ---------------------------------------------------

int collectDroneItems(const Snapshot& snapshot,
                      const Snapshot::DroneItem* out[6]) {
  const int count = std::min<int>(snapshot.droneItemCount, 6);
  for (int i = 0; i < count; ++i) out[i] = &snapshot.droneItems[i];
  return count;
}

bool droneRowDiffers(const Snapshot::DroneItem* a,
                     const Snapshot::DroneItem* b) {
  if (a == nullptr || b == nullptr) return a != b;
  return a->distanceMeters != b->distanceMeters ||
         a->altitudeMeters != b->altitudeMeters ||
         std::strcmp(a->remoteId, b->remoteId) != 0 ||
         std::strcmp(a->type, b->type) != 0 ||
         std::strcmp(a->lastSeen, b->lastSeen) != 0;
}

void drawDroneRow(Canvas& canvas, Rect table, const Theme& theme, int u,
                  int row, const Snapshot::DroneItem& item) {
  const int idX = table.x + 4 * u;
  const int idW = table.w * 34 / 100;
  const int typeX = table.x + table.w * 36 / 100;
  const int typeW = table.w * 19 / 100;
  const int distX = table.x + table.w * 56 / 100;
  const int distW = table.w * 15 / 100;
  const int altX = table.x + table.w * 72 / 100;
  const int altW = table.w * 12 / 100;
  const int seenX = table.x + table.w * 85 / 100;
  const int seenW = table.w - (seenX - table.x) - 2 * u;
  const int ry = table.y + 12 * u + row * 15 * u;
  if (row > 0)
    canvas.fill({table.x + 3 * u, ry - u, table.w - 6 * u, u}, theme.divider);
  drawTabIcon(canvas, {table.x + 3 * u, ry + 2 * u, 12 * u, 12 * u}, 4,
              theme.heading);
  canvas.tiny({idX + 11 * u, ry, idW - 10 * u, 14 * u},
              item.remoteId[0] ? item.remoteId : "--", theme.ink, theme.card, u,
              false, 5);
  canvas.tiny({typeX, ry, typeW, 14 * u}, item.type[0] ? item.type : "--",
              theme.muted, theme.card, u, false, 5);
  char buf[16];
  if (item.distanceMeters >= 1000.0f)
    std::snprintf(buf, sizeof(buf), "%.2f km", item.distanceMeters / 1000.0f);
  else if (item.distanceMeters > 0.0f)
    std::snprintf(buf, sizeof(buf), "%.0f m", item.distanceMeters);
  else
    std::snprintf(buf, sizeof(buf), "--");
  canvas.tiny({distX, ry, distW, 14 * u}, buf, theme.data, theme.card, u, false,
              5);
  if (item.altitudeMeters > 0.0f)
    std::snprintf(buf, sizeof(buf), "%.0f m", item.altitudeMeters);
  else
    std::snprintf(buf, sizeof(buf), "--");
  canvas.tiny({altX, ry, altW, 14 * u}, buf, theme.data, theme.card, u, false,
              5);
  canvas.tiny({seenX, ry, seenW, 14 * u},
              item.lastSeen[0] ? item.lastSeen : "--", theme.muted, theme.card,
              u, false, 5);
}

void updateDroneRows(Canvas& canvas, Rect table, const Snapshot& snapshot,
                     const Snapshot& previous, const Theme& theme, int u,
                     int tableH) {
  const Snapshot::DroneItem* oldItems[6]{};
  const Snapshot::DroneItem* newItems[6]{};
  const int oldCount = collectDroneItems(previous, oldItems);
  const int newCount = collectDroneItems(snapshot, newItems);
  bool differs = oldCount != newCount;
  for (int i = 0; !differs && i < oldCount; ++i)
    differs = droneRowDiffers(oldItems[i], newItems[i]);
  if (!differs) return;
  if (oldCount == 0 || newCount == 0) {
    canvas.fill({table.x + 2 * u, table.y + 12 * u, table.w - 4 * u,
                 tableH - 13 * u},
                theme.card);
    if (newCount == 0) {
      canvas.tiny({table.x + 5 * u, table.y + 30 * u, table.w - 10 * u, 11 * u},
                  "No aircraft detected", theme.ink, theme.card, u, true, 5);
      canvas.tiny({table.x + 5 * u, table.y + 44 * u, table.w - 10 * u, 11 * u},
                  "Remote ID receiver idle", theme.muted, theme.card, u, true,
                  5);
    } else {
      for (int i = 0; i < newCount; ++i)
        drawDroneRow(canvas, table, theme, u, i, *newItems[i]);
    }
    return;
  }
  const int rows = std::max(oldCount, newCount);
  for (int i = 0; i < rows; ++i) {
    const Snapshot::DroneItem* oldItem = i < oldCount ? oldItems[i] : nullptr;
    const Snapshot::DroneItem* newItem = i < newCount ? newItems[i] : nullptr;
    if (!droneRowDiffers(oldItem, newItem)) continue;
    const int ry = table.y + 12 * u + i * 15 * u;
    canvas.fill({table.x + 2 * u, i > 0 ? ry - u : ry, table.w - 4 * u,
                 i > 0 ? 15 * u : 14 * u},
                theme.card);
    if (newItem != nullptr)
      drawDroneRow(canvas, table, theme, u, i, *newItem);
  }
}

void updateDroneLive(Canvas& canvas, const ScreenLayout& layout,
                     const Snapshot& snapshot, const Snapshot& previous,
                     const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  const bool oldReceiving = previous.rid > 0 || previous.droneItemCount > 0;
  const bool receiving = snapshot.rid > 0 || snapshot.droneItemCount > 0;
  if (oldReceiving != receiving) {
    canvas.clip(layout.pageTitle());
    updatePageBadge(canvas, layout, receiving ? "Receiving" : "Idle", receiving,
                    9, theme);
    canvas.clearClip();
  }
  if (ui.droneTab != 0) return;

  const Rect body = layout.pageBody();
  const int scroll = ui.scroll[static_cast<int>(Page::Drone)];
  const int y = body.y - scroll;
  canvas.clip(body);
  const int tableH = 87 * u;
  const Rect table{body.x, y, body.w, tableH};
  updateDroneRows(canvas, table, snapshot, previous, theme, u, tableH);

  const Rect status{body.x, table.y + tableH + 3 * u, body.w, 76 * u};
  const int rightEdge = status.x + status.w - 4 * u;
  if (oldReceiving != receiving) {
    const int maxW = 4 * 5 * u + 13 * u;  // "Idle"
    canvas.fill({rightEdge - maxW, status.y + 3 * u, maxW, 13 * u},
                theme.card);
    drawBadge(canvas, rightEdge, status.y + 3 * u,
              receiving ? "OK" : "Idle", receiving, theme, u);
  }
  char oldDur[16], newDur[16];
  const int rowX = status.x + 5 * u;
  const int rowW = status.w - 10 * u;
  const int rowY = status.y + 17 * u;
  const int rowStep = 11 * u;
  const int glyphYOff = u;  // drawTitlesRow renders at height 10u
  const char* oldLabels[4] = {"Remote ID (ASTM F3411)", "Decoded Messages",
                              "Unique Aircraft", "Uptime"};
  const std::uint16_t oldColors[4] = {
      previous.rid > 0 || previous.droneItemCount > 0 ? theme.leaf : theme.muted,
      theme.data, theme.data, theme.data};
  const std::uint16_t newColors[4] = {receiving ? theme.leaf : theme.muted,
                                      theme.data, theme.data, theme.data};
  formatDuration(previous.uptimeSeconds, oldDur, sizeof(oldDur));
  formatDuration(snapshot.uptimeSeconds, newDur, sizeof(newDur));
  char oldVals[4][32], newVals[4][32];
  std::snprintf(oldVals[0], 32, "%s",
                previous.rid > 0 || previous.droneItemCount > 0 ? "Listening"
                                                                : "Not detected");
  std::snprintf(newVals[0], 32, "%s", receiving ? "Listening" : "Not detected");
  std::snprintf(oldVals[1], 32, "%u", static_cast<unsigned>(previous.droneItemCount));
  std::snprintf(newVals[1], 32, "%u", static_cast<unsigned>(snapshot.droneItemCount));
  std::snprintf(oldVals[2], 32, "%lu", static_cast<unsigned long>(previous.rid));
  std::snprintf(newVals[2], 32, "%lu", static_cast<unsigned long>(snapshot.rid));
  std::snprintf(oldVals[3], 32, "%s", oldDur);
  std::snprintf(newVals[3], 32, "%s", newDur);
  for (int row = 0; row < 4; ++row) {
    if (std::strcmp(oldVals[row], newVals[row]) == 0 &&
        oldColors[row] == newColors[row])
      continue;
    const int ry = rowY + row * rowStep;
    canvas.fill({rowX, ry + glyphYOff, rowW, 8 * u}, theme.card);
    drawTitlesRow(canvas, status, rowX, ry, rowW, oldLabels[row], newVals[row],
                  newColors[row], theme, u);
  }
  canvas.clearClip();
}

// --- LoRa live updates ----------------------------------------------------

void formatLoraModuleValues(const Snapshot& snapshot,
                            const char* values[6]) {
  const bool present = snapshot.loraModulePresent;
  const char* moduleName =
      present ? (snapshot.loraModule[0] ? snapshot.loraModule : "SX1276")
              : "Not detected";
  static constexpr const char* presentValues[6] = {"", "915.000 MHz",
                                                   "125 kHz", "SF7", "4/5",
                                                   "20 dBm"};
  values[0] = moduleName;
  for (int i = 1; i < 6; ++i)
    values[i] = present ? presentValues[i] : "--";
}

void formatLoraTrafficLine(const Snapshot& snapshot, char* out,
                           std::size_t size) {
  unsigned rx = 0, tx = 0;
  for (int i = 0; i < 16; ++i) {
    rx += snapshot.loraRx[i];
    tx += snapshot.loraTx[i];
  }
  if (rx == 0 && tx == 0)
    std::snprintf(out, size, "No LoRa traffic yet");
  else
    std::snprintf(out, size, "RX %u msgs / TX %u msgs", rx, tx);
}

void drawLoraChartPlot(Canvas& canvas, Rect chart, const Snapshot& snapshot,
                       const Theme& theme, int u) {
  const Rect plot{chart.x + 18 * u, chart.y + 18 * u, chart.w - 24 * u,
                  chart.h - 32 * u};
  for (int line = 0; line <= 2; ++line) {
    const int gy = plot.y + plot.h * line / 2;
    canvas.fill({plot.x, gy, plot.w, 1}, theme.divider);
  }
  unsigned maxActivity = 0;
  for (int i = 0; i < 16; ++i) {
    const unsigned total = snapshot.loraRx[i] + snapshot.loraTx[i];
    if (total > maxActivity) maxActivity = total;
  }
  const int slot = plot.w / 16;
  const int barW = std::max(2 * u, slot - 3 * u);
  for (int i = 0; i < 16; ++i) {
    const int bx = plot.x + i * slot + (slot - barW) / 2;
    const int rxH = maxActivity > 0
                        ? static_cast<int>((plot.h - 2 * u) * snapshot.loraRx[i] /
                                           maxActivity)
                        : 0;
    const int txH = maxActivity > 0
                        ? static_cast<int>((plot.h - 2 * u) * snapshot.loraTx[i] /
                                           maxActivity)
                        : 0;
    const int base = plot.y + plot.h;
    if (rxH > 0) canvas.fill({bx, base - rxH, barW, rxH}, theme.highlight);
    if (txH > 0) canvas.fill({bx, base - rxH - txH, barW, txH}, theme.amber);
  }
  if (maxActivity == 0) {
    canvas.tiny({plot.x, plot.y + plot.h / 2 - 8 * u, plot.w, 8 * u},
                "No LoRa activity yet", theme.muted, theme.card, u, true, 5);
  }
}

void updateLoraLive(Canvas& canvas, const ScreenLayout& layout,
                    const Snapshot& snapshot, const Snapshot& previous,
                    const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  if (snapshot.loraActive != previous.loraActive) {
    canvas.clip(layout.pageTitle());
    updatePageBadge(canvas, layout, snapshot.loraActive ? "Active" : "Idle",
                    snapshot.loraActive, 6, theme);
    canvas.clearClip();
  }
  const Rect body = layout.pageBody();
  const int scroll = ui.scroll[static_cast<int>(Page::Lora)];
  const int y = body.y - scroll;
  canvas.clip(body);

  if (ui.loraTab == 1 || ui.loraTab == 2) {
    if (ui.loraTab == 1) {
      char oldLine[48], newLine[48];
      formatLoraTrafficLine(previous, oldLine, sizeof(oldLine));
      formatLoraTrafficLine(snapshot, newLine, sizeof(newLine));
      if (std::strcmp(oldLine, newLine) != 0) {
        const Rect card{body.x, y, body.w, 64 * u};
        const Rect line{card.x + 5 * u, card.y + 24 * u, card.w - 10 * u,
                        11 * u};
        canvas.fill({line.x, line.y + (11 * u - 8 * u) / 2, line.w, 8 * u},
                    theme.card);
        canvas.tiny(line, newLine, theme.muted, theme.card, u, true, 5);
      }
    }
    canvas.clearClip();
    return;
  }

  const int gap = 3 * u;
  const int moduleW = body.w * 56 / 100;
  const int linkW = body.w - moduleW - gap;
  const int cardH = 78 * u;
  const Rect module{body.x, y, moduleW, cardH};
  const Rect link{body.x + moduleW + gap, y, linkW, cardH};
  static constexpr const char* labels[6] = {
      "Module", "Frequency", "Bandwidth", "Spreading Factor", "Coding Rate",
      "Tx Power"};
  const char* oldVals[6];
  const char* newVals[6];
  formatLoraModuleValues(previous, oldVals);
  formatLoraModuleValues(snapshot, newVals);
  const int rowX = module.x + 4 * u;
  const int rowW = module.w - 8 * u;
  for (int i = 0; i < 6; ++i) {
    if (previous.loraModulePresent == snapshot.loraModulePresent &&
        std::strcmp(oldVals[i], newVals[i]) == 0)
      continue;
    const int ry = module.y + 15 * u + i * 10 * u;
    canvas.fill({rowX, ry + u, rowW, 8 * u}, theme.card);
    drawTitlesRow(canvas, module, rowX, ry, rowW, labels[i], newVals[i],
                  snapshot.loraModulePresent ? theme.data : theme.muted, theme,
                  u);
  }

  const bool oldOnline = previous.loraLinkUp || previous.loraModulePresent;
  const bool online = snapshot.loraLinkUp || snapshot.loraModulePresent;
  const int lx = link.x + 4 * u;
  const int lw = link.w - 8 * u;
  char oldVal[20], newVal[20];
  auto rssiText = [](const Snapshot& s, char* out, std::size_t size) {
    if (s.loraLinkUp && s.loraRssi > -127)
      std::snprintf(out, size, "%d dBm", s.loraRssi);
    else
      std::snprintf(out, size, "-- dBm");
  };
  auto snrText = [](const Snapshot& s, char* out, std::size_t size) {
    if (s.loraLinkUp)
      std::snprintf(out, size, "%.1f dB", static_cast<double>(s.loraSnr));
    else
      std::snprintf(out, size, "--");
  };
  rssiText(previous, oldVal, sizeof(oldVal));
  rssiText(snapshot, newVal, sizeof(newVal));
  if (std::strcmp(oldVal, newVal) != 0) {
    const int ry = link.y + 18 * u;
    canvas.fill({lx, ry + u, lw, 8 * u}, theme.card);
    drawTitlesRow(canvas, link, lx, ry, lw, "RSSI", newVal, theme.data, theme,
                  u);
  }
  if (previous.loraLinkUp != snapshot.loraLinkUp ||
      previous.loraSnr != snapshot.loraSnr) {
    snrText(snapshot, newVal, sizeof(newVal));
    const int ry = link.y + 30 * u;
    canvas.fill({lx, ry + u, lw, 8 * u}, theme.card);
    drawTitlesRow(canvas, link, lx, ry, lw, "SNR", newVal, theme.data, theme,
                  u);
  }
  if (oldOnline != online) {
    const Rect statusPill{lx, link.y + 56 * u, lw, 12 * u};
    canvas.fill(statusPill, online ? theme.badgeBg : theme.elevated);
    canvas.tiny(statusPill, online ? "Online" : "Offline",
                online ? theme.badgeInk : theme.muted,
                online ? theme.badgeBg : theme.elevated, u, true, 5);
  }

  if (std::memcmp(previous.loraRx, snapshot.loraRx, sizeof(snapshot.loraRx)) !=
          0 ||
      std::memcmp(previous.loraTx, snapshot.loraTx, sizeof(snapshot.loraTx)) !=
          0) {
    const Rect chart{body.x, module.y + cardH + 3 * u, body.w, 90 * u};
    const Rect plot{chart.x + 18 * u, chart.y + 18 * u, chart.w - 24 * u,
                    chart.h - 32 * u};
    canvas.fill(plot, theme.card);
    drawLoraChartPlot(canvas, chart, snapshot, theme, u);
  }
  canvas.clearClip();
}

// --- GPS live updates ------------------------------------------------------

void updateGpsLive(Canvas& canvas, const ScreenLayout& layout,
                   const Snapshot& snapshot, const Snapshot& previous,
                   const Theme& theme) {
  const int u = layout.unit;
  const Rect area = layout.content;
  canvas.clip(area);
  const Rect card{area.x, area.y + 20 * u, area.w, 110 * u};
  const int valueX = card.x + card.w / 2 + 4 * u;
  const int valueW = card.w / 2 - 12 * u;
  const int lineH = 14 * u;
  const int glyphYOff = (lineH - 8 * u) / 2;
  auto updateValue = [&](int yOff, const char* oldText, const char* newText,
                         std::uint16_t oldColor, std::uint16_t newColor) {
    if (std::strcmp(oldText, newText) == 0 && oldColor == newColor) return;
    const int y = card.y + yOff;
    canvas.fill({valueX, y + glyphYOff, valueW, 8 * u}, theme.card);
    canvas.tiny({valueX, y, valueW, lineH}, newText, newColor, theme.card, u,
                true);
  };
  auto fixLabel = [](const Snapshot& s) -> const char* {
    return s.gpsHasFix
               ? (s.gpsFixQuality >= 4
                      ? "3D FIX"
                      : (s.gpsFixQuality > 0 ? "2D FIX" : "FIX"))
               : "NO FIX";
  };
  auto fixColor = [&](const Snapshot& s) {
    return s.gpsHasFix
               ? (s.gpsFixQuality >= 4 ? theme.leaf : theme.amber)
               : theme.muted;
  };
  char oldBuf[40], newBuf[40];
  const int yOffs[6] = {8, 22, 36, 50, 64, 78};
  updateValue(yOffs[0], fixLabel(previous), fixLabel(snapshot),
              fixColor(previous), fixColor(snapshot));
  std::snprintf(oldBuf, sizeof(oldBuf), "%u", previous.gpsSatellites);
  std::snprintf(newBuf, sizeof(newBuf), "%u", snapshot.gpsSatellites);
  updateValue(yOffs[1], oldBuf, newBuf,
              previous.gpsHasFix ? theme.ink : theme.muted,
              snapshot.gpsHasFix ? theme.ink : theme.muted);
  std::snprintf(oldBuf, sizeof(oldBuf), "%.6f %c",
                previous.gpsHasFix ? previous.gpsLatitude : 0.0,
                previous.gpsHasFix ? (previous.gpsLatitude >= 0 ? 'N' : 'S')
                                   : ' ');
  std::snprintf(newBuf, sizeof(newBuf), "%.6f %c",
                snapshot.gpsHasFix ? snapshot.gpsLatitude : 0.0,
                snapshot.gpsHasFix ? (snapshot.gpsLatitude >= 0 ? 'N' : 'S')
                                   : ' ');
  updateValue(yOffs[2], oldBuf, newBuf,
              previous.gpsHasFix ? theme.ink : theme.muted,
              snapshot.gpsHasFix ? theme.ink : theme.muted);
  std::snprintf(oldBuf, sizeof(oldBuf), "%.6f %c",
                previous.gpsHasFix ? previous.gpsLongitude : 0.0,
                previous.gpsHasFix ? (previous.gpsLongitude >= 0 ? 'E' : 'W')
                                   : ' ');
  std::snprintf(newBuf, sizeof(newBuf), "%.6f %c",
                snapshot.gpsHasFix ? snapshot.gpsLongitude : 0.0,
                snapshot.gpsHasFix ? (snapshot.gpsLongitude >= 0 ? 'E' : 'W')
                                   : ' ');
  updateValue(yOffs[3], oldBuf, newBuf,
              previous.gpsHasFix ? theme.ink : theme.muted,
              snapshot.gpsHasFix ? theme.ink : theme.muted);
  std::snprintf(oldBuf, sizeof(oldBuf), "%.1f m",
                previous.gpsHasFix ? previous.gpsAltitude : 0.0);
  std::snprintf(newBuf, sizeof(newBuf), "%.1f m",
                snapshot.gpsHasFix ? snapshot.gpsAltitude : 0.0);
  updateValue(yOffs[4], oldBuf, newBuf,
              previous.gpsHasFix ? theme.ink : theme.muted,
              snapshot.gpsHasFix ? theme.ink : theme.muted);
  std::snprintf(oldBuf, sizeof(oldBuf), "%.1f", previous.gpsHdop);
  std::snprintf(newBuf, sizeof(newBuf), "%.1f", snapshot.gpsHdop);
  updateValue(yOffs[5], oldBuf, newBuf,
              previous.gpsHasFix ? theme.ink : theme.muted,
              snapshot.gpsHasFix ? theme.ink : theme.muted);

  if (previous.gpsEnabled != snapshot.gpsEnabled) {
    const Rect statusRow{area.x, card.y + card.h + 8 * u, area.w, 24 * u};
    const int y = statusRow.y + 6 * u;
    const Rect textRect{statusRow.x + 8 * u, y, statusRow.w - 16 * u, lineH};
    canvas.fill({textRect.x, y + glyphYOff, textRect.w, 8 * u}, theme.card);
    canvas.tiny(textRect,
                snapshot.gpsEnabled ? "RECEIVER: ONLINE" : "RECEIVER: OFFLINE",
                snapshot.gpsEnabled ? theme.leaf : theme.muted, theme.card, u);
  }
  canvas.clearClip();
}

// --- Settings live updates -------------------------------------------------

void settingsRowSignature(const SettingsRow& row, const Snapshot& snapshot,
                          const UiState& ui, int pending, bool allOpen,
                          char* out, std::size_t size) {
  if (size == 0) return;
  int n = std::snprintf(out, size, "%d,%d,%d,%d;%u,%u,%u,%d;",
                        row.rect.x, row.rect.y, row.rect.w, row.rect.h,
                        row.kind, row.category, row.index,
                        static_cast<int>(row.action));
  if (n < 0) n = 0;
  auto append = [&](const char* fmt, ...) {
    if (static_cast<std::size_t>(n) >= size) return;
    va_list args;
    va_start(args, fmt);
    const int written = std::vsnprintf(out + n, size - n, fmt, args);
    va_end(args);
    if (written > 0) n += written;
  };
  if (row.kind == kRowCategory || row.kind == kRowConfig) {
    char summary[64];
    if (row.kind == kRowConfig) {
      std::snprintf(summary, sizeof(summary), "%d", allOpen ? 1 : 0);
    } else {
      categorySummary(row.category, snapshot, ui, summary, sizeof(summary));
    }
    append("%s|%d|%d", summary, ui.settingsOpen[row.category],
           effectiveWifi(snapshot, ui));
    if (row.kind == kRowCategory && row.category == 0) {
      append("|%d|%d", effectiveBle(snapshot, ui),
             effectiveActive(snapshot, ui));
    }
  } else if (row.kind == kRowField) {
    char value[48];
    fieldValue(row.category, row.index, snapshot, ui, value, sizeof(value));
    // Include only the widget state this particular row renders, so toggling
    // Wi-Fi does not repaint unrelated setting rows.
    append("%s|%d", value, snapshot.darkTheme ? 1 : 0);
    if (row.action == Action::SettingsWifi)
      append("|%d", effectiveWifi(snapshot, ui) ? 1 : 0);
    else if (row.action == Action::SettingsBle)
      append("|%d", effectiveBle(snapshot, ui) ? 1 : 0);
    else if (row.action == Action::SettingsActive)
      append("|%d", effectiveActive(snapshot, ui) ? 1 : 0);
  } else if (row.kind == kRowApiHeader) {
    append("%d", ui.apiOpen[row.index] ? 1 : 0);
  } else if (row.kind == kRowApiField) {
    const int api = row.index / kApiRowIndexBase;
    append("%d", api >= 0 && api < kSettingsApiCount && ui.apiReveal[api] ? 1
                                                                         : 0);
  } else if (row.kind == kRowPending || row.kind == kRowApply ||
             row.kind == kRowDiscard) {
    append("%d", pending);
  }
}

void drawSettingsPage(Canvas& canvas, const ScreenLayout& layout,
                      const Snapshot& snapshot, const UiState& ui,
                      const Theme& theme, bool fullRedraw);

bool sameSettingsRowLayout(const SettingsRow& a, const SettingsRow& b) {
  return a.rect.x == b.rect.x && a.rect.y == b.rect.y &&
         a.rect.w == b.rect.w && a.rect.h == b.rect.h && a.kind == b.kind &&
         a.category == b.category && a.index == b.index && a.action == b.action;
}

void updateSettingsLive(Canvas& canvas, const ScreenLayout& layout,
                        const Snapshot& snapshot, const Snapshot& previous,
                        const UiState& ui, const Theme& theme) {
  const Rect scrollArea = layout.settingsScrollArea();
  SettingsRow* current = gSettingsRows;
  SettingsRow* oldRows = gSettingsRowsPrev;
  const int count = buildSettingsRows(layout, ui, snapshot, current,
                                      kMaxSettingsRows);
  const int oldCount = buildSettingsRows(layout, ui, previous, oldRows,
                                         kMaxSettingsRows);
  bool layoutMatches = count == oldCount && count > 0;
  for (int i = 0; layoutMatches && i < count; ++i)
    layoutMatches = sameSettingsRowLayout(current[i], oldRows[i]);
  const int areaBottom = scrollArea.y + scrollArea.h;
  if (!layoutMatches) {
    // Row heights depend on value widths. If the tree reflowed, repaint just
    // the affected visible rows (clearing vacated row rects first) instead of
    // blanking the whole scrolled content area.
    for (int i = 0; i < oldCount && i < kMaxSettingsRows; ++i) {
      const SettingsRow& row = oldRows[i];
      if (row.rect.y + row.rect.h <= scrollArea.y || row.rect.y >= areaBottom)
        continue;
      canvas.clip(intersect(row.rect, scrollArea));
      canvas.fill(row.rect, theme.bg);
      canvas.clearClip();
    }
    for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
      const Rect rowRect = current[i].rect;
      if (rowRect.y + rowRect.h <= scrollArea.y || rowRect.y >= areaBottom)
        continue;
      canvas.clip(intersect(rowRect, scrollArea));
      canvas.fill(rowRect, theme.bg);
      drawSettingsPage(canvas, layout, snapshot, ui, theme, false);
      canvas.clearClip();
    }
    return;
  }
  const int pending = settingsPendingChanges(snapshot, ui);
  const int oldPending = settingsPendingChanges(previous, ui);
  const bool allOpen = std::all_of(ui.settingsOpen,
                                   ui.settingsOpen + kSettingsCategoryCount,
                                   [](bool open) { return open; });
  for (int i = 0; i < count; ++i) {
    const SettingsRow& row = current[i];
    if (row.rect.y + row.rect.h <= scrollArea.y || row.rect.y >= areaBottom)
      continue;
    char oldSig[192], newSig[192];
    settingsRowSignature(oldRows[i], previous, ui, oldPending, allOpen, oldSig,
                         sizeof(oldSig));
    settingsRowSignature(row, snapshot, ui, pending, allOpen, newSig,
                         sizeof(newSig));
    if (std::strcmp(oldSig, newSig) == 0) continue;
    const Rect visible = intersect(row.rect, scrollArea);
    canvas.clip(visible);
    canvas.fill(visible, theme.bg);
    drawSettingsPage(canvas, layout, snapshot, ui, theme, false);
    canvas.clearClip();
  }
}

void drawSettingsPage(Canvas& canvas, const ScreenLayout& layout,
                      const Snapshot& snapshot, const UiState& ui,
                      const Theme& theme, bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect scrollArea = layout.settingsScrollArea();
  canvas.clipIntersect(scrollArea);

  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  const int scroll = ui.scroll[static_cast<int>(Page::Settings)];
  const int areaBottom = scrollArea.y + scrollArea.h;
  const int contentBottom =
      scrollArea.y - scroll + settingsTotalHeight(layout, ui, snapshot);
  const int pending = settingsPendingChanges(snapshot, ui);
  const bool allOpen = std::all_of(ui.settingsOpen,
                                   ui.settingsOpen + kSettingsCategoryCount,
                                   [](bool open) { return open; });

  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    const SettingsRow& row = rows[i];
    // Paint each row's opaque vertical band (including the gap before the
    // next row) so scrolling/expanding never needs a full-area background
    // clear that would flash.
    const int nextY = i + 1 < count ? rows[i + 1].rect.y : contentBottom;
    const int bandTop = std::max(row.rect.y, scrollArea.y);
    const int bandBottom = std::min(nextY, areaBottom);
    if (bandBottom > bandTop)
      canvas.fill({scrollArea.x, bandTop, scrollArea.w, bandBottom - bandTop},
                  theme.bg);
    if (row.rect.y + row.rect.h <= scrollArea.y || row.rect.y >= areaBottom)
      continue;
    const int category = row.category;
    if (row.kind == kRowHeading) {
      canvas.tiny({row.rect.x, row.rect.y, row.rect.w, row.rect.h}, "Settings",
                  theme.heading, theme.bg, 2 * u);
    } else if (row.kind == kRowSearch) {
      const Rect field{row.rect.x, row.rect.y + 2 * u, row.rect.w,
                       row.rect.h - 4 * u};
      panel(canvas, field, theme, theme.card, theme.outline);
      canvas.border({field.x + 6 * u, field.y + 5 * u, 5 * u, 5 * u},
                    theme.muted);
      canvas.fill({field.x + 10 * u, field.y + 10 * u, 3 * u, 1 * u},
                  theme.muted);
      canvas.fill({field.x + 11 * u, field.y + 11 * u, 2 * u, 1 * u},
                  theme.muted);
      canvas.tiny({field.x + 17 * u, field.y, field.w - 20 * u, field.h},
                  "Search settings...", theme.muted, theme.card, u);
    } else if (row.kind == kRowConfig) {
      canvas.tiny({row.rect.x + 2 * u, row.rect.y, row.rect.w / 2, row.rect.h},
                  "CONFIGURATION", theme.muted, theme.bg, u);
      canvas.tinyRight({row.rect.x, row.rect.y, row.rect.w - 2 * u, row.rect.h},
                       allOpen ? "Collapse all" : "Expand all", theme.heading,
                       theme.bg, u);
    } else if (row.kind == kRowCategory) {
      const Rect box = row.rect;
      panel(canvas, box, theme, theme.card, theme.outline);
      const Rect tile{box.x + 5 * u, box.y + 7 * u, 20 * u, 20 * u};
      canvas.fill(tile, theme.elevated);
      drawCategoryIcon(canvas, tile, category, theme.heading, theme.elevated);
      const int textX = box.x + 30 * u;
      const int textW = box.w - 30 * u - 15 * u;
      canvas.tiny({textX, box.y + 5 * u, textW, 10 * u},
                  kCategoryTitles[category], theme.ink, theme.card, u);
      char summary[64];
      categorySummary(category, snapshot, ui, summary, sizeof(summary));
      const int spacing = strLen(summary) * 6 * u <= textW ? 6 : 5;
      canvas.tiny({textX, box.y + 17 * u, textW, 9 * u}, summary, theme.muted,
                  theme.card, u, false, spacing);
      drawChevron(canvas, box.x + box.w - 14 * u, box.y + 14 * u,
                  ui.settingsOpen[category], theme.muted, u);
    } else if (row.kind == kRowField) {
      const bool first =
          i == 0 || rows[i - 1].kind != kRowField ||
          rows[i - 1].category != row.category;
      const bool last =
          i + 1 >= count || rows[i + 1].kind != kRowField ||
          rows[i + 1].category != row.category;
      canvas.fill(row.rect, theme.card);
      canvas.fill({row.rect.x, row.rect.y, 1 * u, row.rect.h}, theme.outline);
      canvas.fill({row.rect.x + row.rect.w - 1 * u, row.rect.y, 1 * u,
                   row.rect.h},
                  theme.outline);
      if (first)
        canvas.fill({row.rect.x, row.rect.y, row.rect.w, 1 * u}, theme.outline);
      if (last)
        canvas.fill({row.rect.x, row.rect.y + row.rect.h - 1 * u, row.rect.w,
                     1 * u},
                    theme.outline);
      else
        canvas.fill({row.rect.x + 1 * u, row.rect.y + row.rect.h - 1 * u,
                     row.rect.w - 2 * u, 1},
                    theme.divider);

      const int index = row.index;
      const char* label = fieldLabel(category, index);
      const FieldControl control = fieldControl(category, index);
      char value[48];
      fieldValue(category, index, snapshot, ui, value, sizeof(value));
      if (control == FieldControl::Switch) {
        const bool on = row.action == Action::SettingsWifi
                            ? effectiveWifi(snapshot, ui)
                            : effectiveBle(snapshot, ui);
        const Rect sw{row.rect.x + row.rect.w - 4 * u - 20 * u,
                      row.rect.y + (row.rect.h - 11 * u) / 2, 20 * u, 11 * u};
        toggleSwitch(canvas, sw, on, true, theme);
        const int labelW = row.rect.w - 8 * u - 23 * u;
        const int spacing = strLen(label) * 6 * u <= labelW ? 6 : 5;
        canvas.tiny({row.rect.x + 4 * u, row.rect.y, labelW, row.rect.h}, label,
                    theme.ink, theme.card, u, false, spacing);
      } else if (control == FieldControl::Option) {
        const Rect pill{row.rect.x + row.rect.w - 4 * u - 42 * u,
                        row.rect.y + (row.rect.h - 12 * u) / 2, 42 * u, 12 * u};
        canvas.fill(pill, theme.chipBg);
        canvas.border(pill, theme.outline);
        canvas.tiny(pill, value, theme.chipInk, theme.chipBg, u, true);
        const int labelW = row.rect.w - 8 * u - 45 * u;
        const int spacing = strLen(label) * 6 * u <= labelW ? 6 : 5;
        canvas.tiny({row.rect.x + 4 * u, row.rect.y, labelW, row.rect.h}, label,
                    theme.ink, theme.card, u, false, spacing);
      } else if (control == FieldControl::Theme) {
        canvas.tiny({row.rect.x + 4 * u, row.rect.y + 2 * u, row.rect.w - 8 * u,
                     9 * u},
                    label, theme.ink, theme.card, u);
        const Rect light = themeButtonRect(row, false, u);
        const Rect dark = themeButtonRect(row, true, u);
        chip(canvas, light, "Light", theme, !snapshot.darkTheme, u);
        chip(canvas, dark, "Dark", theme, snapshot.darkTheme, u);
      } else if (control == FieldControl::Action) {
        const Rect btn{row.rect.x + row.rect.w - 4 * u - 56 * u,
                       row.rect.y + (row.rect.h - 13 * u) / 2, 56 * u, 13 * u};
        const char* btnLabel = category == 9   ? "Calibrate"
                               : category == 11 ? "Restart"
                                                : "Open";
        buttonTiny(canvas, btn, btnLabel, theme, false, true, u);
        const int labelW = row.rect.w - 8 * u - 59 * u;
        const int spacing = strLen(label) * 6 * u <= labelW ? 6 : 5;
        canvas.tiny({row.rect.x + 4 * u, row.rect.y, labelW, row.rect.h}, label,
                    theme.ink, theme.card, u, false, spacing);
      } else {
        const std::uint16_t valueColor =
            valueLooksUnavailable(value) ? theme.muted : theme.ink;
        if (row.rect.h >= 24 * u) {
          canvas.tiny({row.rect.x + 4 * u, row.rect.y + 3 * u,
                       row.rect.w - 8 * u, 9 * u},
                      label, theme.ink, theme.card, u, false, 5);
          canvas.tinyRight({row.rect.x + 4 * u, row.rect.y + 13 * u,
                            row.rect.w - 8 * u, 9 * u},
                           value, valueColor, theme.card, u);
        } else {
          const int valW = strLen(value) * 6 * u;
          const int labelW = row.rect.w - 8 * u - valW - 3 * u;
          const int spacing = strLen(label) * 6 * u <= labelW ? 6 : 5;
          canvas.tiny({row.rect.x + 4 * u, row.rect.y, labelW, row.rect.h},
                      label, theme.ink, theme.card, u, false, spacing);
          canvas.tinyRight({row.rect.x + row.rect.w - 4 * u - valW, row.rect.y,
                            valW, row.rect.h},
                           value, valueColor, theme.card, u);
        }
      }
    } else if (row.kind == kRowApiHeader) {
      const int api = row.index;
      if (api < 0 || api >= kApiCount) continue;
      const Rect box = row.rect;
      panel(canvas, box, theme, theme.elevated, theme.outline);
      drawCategoryIcon(canvas, {box.x + 3 * u, box.y + 3 * u, 16 * u, 16 * u}, 3,
                       theme.amber, theme.elevated);
      canvas.tiny({box.x + 21 * u, box.y + 3 * u, box.w - 36 * u, 10 * u},
                  kApis[api].name, theme.ink, theme.elevated, u);
      canvas.tiny({box.x + 21 * u, box.y + 12 * u, box.w - 36 * u, 8 * u},
                  "Disabled / not connected", theme.muted, theme.elevated, u, false, 5);
      drawChevron(canvas, box.x + box.w - 14 * u, box.y + 9 * u,
                  ui.apiOpen[api], theme.muted, u);
    } else if (row.kind == kRowApiField) {
      const int api = row.index / kApiRowIndexBase;
      const int sub = row.index % kApiRowIndexBase;
      if (api < 0 || api >= kApiCount) continue;
      canvas.fill(row.rect, theme.card);
      canvas.fill({row.rect.x, row.rect.y, 1 * u, row.rect.h}, theme.outline);
      canvas.fill({row.rect.x + row.rect.w - 1 * u, row.rect.y, 1 * u,
                   row.rect.h},
                  theme.outline);
      if (sub == 0)
        canvas.fill({row.rect.x, row.rect.y, row.rect.w, 1 * u}, theme.outline);
      if (sub == 4)
        canvas.fill({row.rect.x, row.rect.y + row.rect.h - 1 * u, row.rect.w,
                     1 * u},
                    theme.outline);
      else
        canvas.fill({row.rect.x + 1 * u, row.rect.y + row.rect.h - 1 * u,
                     row.rect.w - 2 * u, 1},
                    theme.divider);
      if (sub == 0) {
        const char* label = "Enable integration";
        canvas.tiny({row.rect.x + 4 * u, row.rect.y, row.rect.w - 30 * u,
                     row.rect.h},
                    label, theme.ink, theme.card, u);
        const Rect sw{row.rect.x + row.rect.w - 4 * u - 20 * u,
                      row.rect.y + (row.rect.h - 11 * u) / 2, 20 * u, 11 * u};
        // Cloud sync is not implemented: the control is shown disabled/off
        // instead of pretending to enable an upload backend.
        toggleSwitch(canvas, sw, false, false, theme);
      } else if (sub == 1 || sub == 2) {
        const char* label = sub == 1 ? "API name" : kApis[api].credLabel;
        canvas.tiny({row.rect.x + 4 * u, row.rect.y + 2 * u,
                     row.rect.w - 8 * u, 9 * u},
                    label, theme.ink, theme.card, u);
        const Rect box = apiInputRect(row, u);
        canvas.fill(box, theme.bg);
        canvas.border(box, theme.outline);
        if (sub == 1) {
          canvas.tiny({box.x + 6 * u, box.y, box.w - 12 * u, box.h},
                      "Not configured", theme.muted, theme.bg, u);
        } else {
          const bool reveal = ui.apiReveal[api];
          canvas.tiny({box.x + 6 * u, box.y, box.w - 40 * u, box.h},
                      reveal ? "Not configured" : "********",
                      reveal ? theme.muted : theme.ink, theme.bg, u);
          const Rect revealRect = apiRevealRect(row, u);
          canvas.tiny(revealRect, reveal ? "Hide" : "Show", theme.heading,
                      theme.bg, u, true);
        }
      } else if (sub == 3) {
        canvas.tiny({row.rect.x + 4 * u, row.rect.y, row.rect.w * 55 / 100,
                     row.rect.h},
                    "Test connection", theme.ink, theme.card, u);
        canvas.tinyRight({row.rect.x + 4 * u, row.rect.y,
                          row.rect.w - 8 * u, row.rect.h},
                         "Unavailable", theme.muted, theme.card, u);
      } else {
        canvas.tiny({row.rect.x + 4 * u, row.rect.y, row.rect.w - 30 * u,
                     row.rect.h},
                    "Automatic uploads", theme.ink, theme.card, u);
        const Rect sw{row.rect.x + row.rect.w - 4 * u - 20 * u,
                      row.rect.y + (row.rect.h - 11 * u) / 2, 20 * u, 11 * u};
        // Uploads are not implemented; shown disabled/off with an honest
        // path in the header summary ("Disabled").
        toggleSwitch(canvas, sw, false, false, theme);
      }
    } else if (row.kind == kRowPending) {
      char line[40];
      if (pending > 0) {
        std::snprintf(line, sizeof(line), "%d pending change%s", pending,
                      pending == 1 ? "" : "s");
      } else {
        std::snprintf(line, sizeof(line), "No pending changes");
      }
      canvas.tiny({row.rect.x + 2 * u, row.rect.y, row.rect.w - 4 * u,
                   row.rect.h},
                  line, pending > 0 ? theme.heading : theme.muted, theme.bg, u);
    } else if (row.kind == kRowApply) {
      const Rect btn{row.rect.x, row.rect.y + 1 * u, row.rect.w,
                     row.rect.h - 2 * u};
      buttonTiny(canvas, btn, "Apply changes", theme, false, pending > 0, u);
    } else if (row.kind == kRowDiscard) {
      const Rect btn{row.rect.x, row.rect.y + 1 * u, row.rect.w,
                     row.rect.h - 2 * u};
      buttonTiny(canvas, btn, "Discard pending", theme, false, pending > 0, u,
                 true);
    }
  }

  if (contentBottom < areaBottom && contentBottom > scrollArea.y) {
    const int tailTop = std::max(contentBottom, scrollArea.y);
    if (areaBottom > tailTop)
      canvas.fill({scrollArea.x, tailTop, scrollArea.w, areaBottom - tailTop},
                  theme.bg);
  }
  scrollbar(canvas, scrollArea, settingsTotalHeight(layout, ui, snapshot), scroll,
            u, theme);
  canvas.clearClip();
}

void drawGoodKarmaPage(Canvas& canvas, const ScreenLayout& layout,
                       const Snapshot& snapshot, const Theme& theme,
                       bool fullRedraw) {
  const int u = layout.unit;
  canvas.clipIntersect(layout.content);
  if (fullRedraw) canvas.fill(layout.content, theme.bg);
  const Rect status = layout.karmaStatusRow();
  panel(canvas, status, theme, theme.card, theme.outline);
  canvas.fill({status.x, status.y, 3 * u, status.h}, theme.amber);
  canvas.tiny({status.x + 8 * u, status.y, status.w * 46 / 100, status.h},
              "GOOD KARMA", theme.ink, theme.card, u);
  char value[64];
  if (snapshot.karmaApUp && snapshot.karmaTarget[0]) {
    std::snprintf(value, sizeof(value), "AP: %.20s", snapshot.karmaTarget);
  } else if (snapshot.karmaApUp) {
    std::snprintf(value, sizeof(value), "ATTACKING");
  } else {
    std::snprintf(value, sizeof(value), "%s %u",
                  snapshot.karmaCollecting ? "COLLECT" : "IDLE",
                  snapshot.karmaProbes);
  }
  canvas.tiny({status.x + status.w * 44 / 100, status.y,
               status.w * 54 / 100 - 4 * u, status.h},
              value, snapshot.karmaApUp ? theme.amber : theme.muted, theme.card,
              u, true);

  for (int i = 0; i < 2; ++i) {
    const Rect row = layout.karmaItemRow(i);
    const Rect box = inset(row, 2 * u);
    const auto& item = snapshot.karmaItems[i];
    panel(canvas, box, theme, theme.card,
          item.selected ? theme.amber : theme.outline);
    if (item.selected) canvas.fill({box.x, box.y, 3 * u, box.h}, theme.amber);
    const int markerW = 24 * u;
    const int inner = 5 * u;
    const int textX = box.x + inner + (item.selected ? 3 * u : 0);
    const int textW = std::max(20 * u, box.w - inner * 2 - markerW);
    const int half = box.h / 2;
    char line[64];
    if (item.ssid[0]) std::snprintf(line, sizeof(line), "%.32s", item.ssid);
    else std::snprintf(line, sizeof(line), "NO PROBES");
    canvas.tiny({textX, box.y + inner, textW, half - inner}, line,
                item.ssid[0] ? theme.ink : theme.muted, theme.card, u);
    if (item.ssid[0]) std::snprintf(line, sizeof(line), "%u probes", item.probes);
    else
      std::snprintf(line, sizeof(line), "slot %d empty",
                    static_cast<int>(snapshot.karmaOffset) + i + 1);
    canvas.tiny({textX, box.y + half, textW, half - inner}, line, theme.muted,
                theme.card, u);
    canvas.tiny({textX + textW, box.y, markerW, box.h},
                item.selected ? "[>]" : "[ ]",
                item.selected ? theme.ink : theme.muted, theme.card, u, true);
  }

  const char* labels[] = {"<", snapshot.karmaApUp ? "STOP" : "GO", ">"};
  for (int i = 0; i < 3; ++i) {
    const Rect box = inset(layout.karmaButton(i), 2 * u);
    buttonTiny(canvas, box, labels[i], theme, i == 1, true, u);
  }
  canvas.clearClip();
}

void drawGpsPage(Canvas& canvas, const ScreenLayout& layout,
                 const Snapshot& snapshot, const Theme& theme,
                 bool fullRedraw) {
  (void)fullRedraw;
  const int u = layout.unit;
  const Rect area = layout.content;
  canvas.clipIntersect(area);
  // Paint the exposed background strips around the cards instead of blanking
  // the whole content area.
  const Rect card = {area.x, area.y + 20 * u, area.w, 110 * u};
  const Rect statusRow = {area.x, card.y + card.h + 8 * u, area.w, 24 * u};
  const Rect footerHint = {area.x, area.y + area.h - 20 * u, area.w, 16 * u};
  canvas.fill({area.x, area.y, area.w, 20 * u}, theme.bg);
  canvas.fill({area.x, card.y + card.h, area.w, 8 * u}, theme.bg);
  const int belowStatus = statusRow.y + statusRow.h;
  if (footerHint.y > belowStatus)
    canvas.fill({area.x, belowStatus, area.w, footerHint.y - belowStatus},
                theme.bg);
  canvas.fill(footerHint, theme.bg);
  if (area.y + area.h > footerHint.y + footerHint.h)
    canvas.fill({area.x, footerHint.y + footerHint.h, area.w,
                 area.y + area.h - (footerHint.y + footerHint.h)}, theme.bg);

  // Header
  canvas.fill({0, 0, layout.width, layout.status.y + layout.status.h}, theme.bg);
  canvas.text({8 * u, 6 * u, layout.width - 16 * u, 12 * u},
              "GNSS / GPS", theme.heading, theme.bg, u, true);
  canvas.fill({0, layout.status.y + layout.status.h - 1,
               layout.width, 1}, theme.divider);

  // GPS status card
  panel(canvas, card, theme, theme.card, theme.outline);

  const int textX = card.x + 8 * u;
  const int valueX = card.x + card.w / 2 + 4 * u;
  const int lineH = 14 * u;

  // Fix status
  canvas.tiny({textX, card.y + 8 * u, card.w / 2 - 8 * u, lineH},
              "FIX", theme.muted, theme.card, u);
  const char* fixLabel = snapshot.gpsHasFix
      ? (snapshot.gpsFixQuality >= 4 ? "3D FIX" :
         snapshot.gpsFixQuality > 0 ? "2D FIX" : "FIX")
      : "NO FIX";
  const uint16_t fixColor = snapshot.gpsHasFix
      ? (snapshot.gpsFixQuality >= 4 ? theme.leaf : theme.amber)
      : theme.muted;
  canvas.tiny({valueX, card.y + 8 * u, card.w / 2 - 12 * u, lineH},
              fixLabel, fixColor, theme.card, u, true);

  // Satellites
  canvas.tiny({textX, card.y + 22 * u, card.w / 2 - 8 * u, lineH},
              "SATS", theme.muted, theme.card, u);
  char satsBuf[16];
  std::snprintf(satsBuf, sizeof(satsBuf), "%u", snapshot.gpsSatellites);
  canvas.tiny({valueX, card.y + 22 * u, card.w / 2 - 12 * u, lineH},
              satsBuf, snapshot.gpsHasFix ? theme.ink : theme.muted,
              theme.card, u, true);

  // Latitude
  canvas.tiny({textX, card.y + 36 * u, card.w / 2 - 8 * u, lineH},
              "LAT", theme.muted, theme.card, u);
  char latBuf[32];
  std::snprintf(latBuf, sizeof(latBuf), "%.6f %c",
                snapshot.gpsHasFix ? snapshot.gpsLatitude : 0.0,
                snapshot.gpsHasFix ? (snapshot.gpsLatitude >= 0 ? 'N' : 'S') : ' ');
  canvas.tiny({valueX, card.y + 36 * u, card.w / 2 - 12 * u, lineH},
              latBuf, snapshot.gpsHasFix ? theme.ink : theme.muted,
              theme.card, u, true);

  // Longitude
  canvas.tiny({textX, card.y + 50 * u, card.w / 2 - 8 * u, lineH},
              "LON", theme.muted, theme.card, u);
  char lonBuf[32];
  std::snprintf(lonBuf, sizeof(lonBuf), "%.6f %c",
                snapshot.gpsHasFix ? snapshot.gpsLongitude : 0.0,
                snapshot.gpsHasFix ? (snapshot.gpsLongitude >= 0 ? 'E' : 'W') : ' ');
  canvas.tiny({valueX, card.y + 50 * u, card.w / 2 - 12 * u, lineH},
              lonBuf, snapshot.gpsHasFix ? theme.ink : theme.muted,
              theme.card, u, true);

  // Altitude
  canvas.tiny({textX, card.y + 64 * u, card.w / 2 - 8 * u, lineH},
              "ALT", theme.muted, theme.card, u);
  char altBuf[16];
  std::snprintf(altBuf, sizeof(altBuf), "%.1f m",
                snapshot.gpsHasFix ? snapshot.gpsAltitude : 0.0);
  canvas.tiny({valueX, card.y + 64 * u, card.w / 2 - 12 * u, lineH},
              altBuf, snapshot.gpsHasFix ? theme.ink : theme.muted,
              theme.card, u, true);

  // HDOP
  canvas.tiny({textX, card.y + 78 * u, card.w / 2 - 8 * u, lineH},
              "HDOP", theme.muted, theme.card, u);
  char hdopBuf[16];
  std::snprintf(hdopBuf, sizeof(hdopBuf), "%.1f", snapshot.gpsHdop);
  canvas.tiny({valueX, card.y + 78 * u, card.w / 2 - 12 * u, lineH},
              hdopBuf, snapshot.gpsHasFix ? theme.ink : theme.muted,
              theme.card, u, true);

  // Receiver status
  panel(canvas, statusRow, theme, theme.card, theme.outline);
  canvas.tiny({statusRow.x + 8 * u, statusRow.y + 6 * u, statusRow.w - 16 * u, lineH},
              snapshot.gpsEnabled ? "RECEIVER: ONLINE" : "RECEIVER: OFFLINE",
              snapshot.gpsEnabled ? theme.leaf : theme.muted,
              theme.card, u);

  // Footer hint
  canvas.tiny(footerHint, "Tap anywhere to return", theme.muted, theme.bg, u, true);

  canvas.clearClip();
}

void drawConfirm(Canvas& canvas, const ScreenLayout& layout, const Theme& theme) {
  const int u = layout.unit;
  canvas.clearClip();
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  const Rect box = layout.confirmDialog();
  panel(canvas, box, theme, theme.card, theme.amber);
  canvas.fill({box.x, box.y, box.w, 3 * u}, theme.amber);
  canvas.text({box.x + 8 * u, box.y + 8 * u, box.w - 16 * u, 16 * u},
              "RESTART DEVICE?", theme.ink, theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 30 * u, box.w - 16 * u, 12 * u},
              "Scanning pauses briefly.", theme.muted, theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 44 * u, box.w - 16 * u, 12 * u},
              "Configuration is kept.", theme.muted, theme.card, u, true);
  const Rect cancel = layout.confirmButton(false);
  const Rect confirm = layout.confirmButton(true);
  buttonTiny(canvas, cancel, "CANCEL", theme, false, true, u);
  buttonTiny(canvas, confirm, "RESTART", theme, true, true, u);
}

void drawGoingPublic(Canvas& canvas, const ScreenLayout& layout,
                     const Theme& theme) {
  const int u = layout.unit;
  canvas.clearClip();
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  const Rect box = layout.confirmDialog();
  panel(canvas, box, theme, theme.card, theme.amber);
  canvas.fill({box.x, box.y, box.w, 3 * u}, theme.amber);
  canvas.text({box.x + 8 * u, box.y + 8 * u, box.w - 16 * u, 16 * u},
              "GOING PUBLIC?", theme.ink, theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 30 * u, box.w - 16 * u, 12 * u},
              "Deactivates lab-only test features.", theme.muted, theme.card,
              u, true);
  canvas.tiny({box.x + 8 * u, box.y + 44 * u, box.w - 16 * u, 12 * u},
              "This cannot be undone without NVS reset.", theme.muted,
              theme.card, u, true);
  const Rect cancel = layout.confirmButton(false);
  const Rect confirm = layout.confirmButton(true);
  buttonTiny(canvas, cancel, "CANCEL", theme, false, true, u);
  buttonTiny(canvas, confirm, "GO PUBLIC", theme, true, true, u);
}

void drawReconnectConfirm(Canvas& canvas, const ScreenLayout& layout,
                          const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  canvas.clearClip();
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  const Rect box = layout.confirmDialog();
  panel(canvas, box, theme, theme.card, theme.amber);
  canvas.fill({box.x, box.y, box.w, 3 * u}, theme.amber);
  char title[48];
  std::snprintf(title, sizeof(title), "CONNECT TO %s?",
                ui.reconnectTargetIndex >= 0 ? "NETWORK" : "NETWORK");
  canvas.text({box.x + 8 * u, box.y + 8 * u, box.w - 16 * u, 16 * u},
              "CONNECT TO NETWORK?", theme.ink, theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 30 * u, box.w - 16 * u, 12 * u},
              "Reconnect will attempt to join the selected network.", theme.muted,
              theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 44 * u, box.w - 16 * u, 12 * u},
              "Connection retries automatically on failure.", theme.muted,
              theme.card, u, true);
  const Rect cancel = layout.confirmButton(false);
  const Rect confirm = layout.confirmButton(true);
  buttonTiny(canvas, cancel, "CANCEL", theme, false, true, u);
  buttonTiny(canvas, confirm, "CONNECT", theme, true, true, u);
}

void drawDeauthConfirm(Canvas& canvas, const ScreenLayout& layout,
                       const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  canvas.clearClip();
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  const Rect box = layout.confirmDialog();
  panel(canvas, box, theme, theme.card, theme.amber);
  canvas.fill({box.x, box.y, box.w, 3 * u}, theme.amber);
  canvas.text({box.x + 8 * u, box.y + 8 * u, box.w - 16 * u, 16 * u},
              "DEAUTHENTICATE?", theme.ink, theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 30 * u, box.w - 16 * u, 12 * u},
              "Send deauth frames to the selected BSSID.", theme.muted,
              theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 44 * u, box.w - 16 * u, 12 * u},
              ui.eapolDeauthMode ? "Mode: Deauth + Handshake" : "Mode: Deauth only",
              theme.muted, theme.card, u, true);
  const Rect cancel = layout.confirmButton(false);
  const Rect confirm = layout.confirmButton(true);
  buttonTiny(canvas, cancel, "CANCEL", theme, false, true, u);
  buttonTiny(canvas, confirm, "DEAUTH", theme, true, true, u);
}

void drawEapolCaptureConfirm(Canvas& canvas, const ScreenLayout& layout,
                             const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  canvas.clearClip();
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  const Rect box = layout.confirmDialog();
  panel(canvas, box, theme, theme.card, theme.amber);
  canvas.fill({box.x, box.y, box.w, 3 * u}, theme.amber);
  canvas.text({box.x + 8 * u, box.y + 8 * u, box.w - 16 * u, 16 * u},
              "EAPOL CAPTURE?", theme.ink, theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 30 * u, box.w - 16 * u, 12 * u},
              "Capture WPA handshakes and PMKIDs.", theme.muted,
              theme.card, u, true);
  canvas.tiny({box.x + 8 * u, box.y + 44 * u, box.w - 16 * u, 12 * u},
              ui.eapolDeauthMode ? "With deauth: ON" : "With deauth: OFF",
              theme.muted, theme.card, u, true);
  const Rect cancel = layout.confirmButton(false);
  const Rect confirm = layout.confirmButton(true);
  buttonTiny(canvas, cancel, "CANCEL", theme, false, true, u);
  buttonTiny(canvas, confirm, "CAPTURE", theme, true, true, u);
}

}  // namespace

Rect settingsApplyButton(const ScreenLayout& layout, const UiState& ui,
                         const Snapshot& snapshot) {
  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    if (rows[i].kind == kRowApply) return rows[i].rect;
  }
  return {0, 0, 0, 0};
}

Rect settingsDiscardButton(const ScreenLayout& layout, const UiState& ui,
                           const Snapshot& snapshot) {
  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    if (rows[i].kind == kRowDiscard) return rows[i].rect;
  }
  return {0, 0, 0, 0};
}

Rect settingsExpandAllButton(const ScreenLayout& layout, const UiState& ui,
                             const Snapshot& snapshot) {
  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    if (rows[i].kind == kRowConfig) {
      const Rect row = rows[i].rect;
      const int half = row.w / 2;
      return {row.x + half, row.y, row.w - half, row.h};
    }
  }
  return {0, 0, 0, 0};
}

void drawCurrentPage(Canvas& canvas, const ScreenLayout& layout,
                     const Snapshot& snapshot, const UiState& ui,
                     const Theme& theme, bool fullRedraw) {
  switch (ui.page) {
    case Page::Overview:
      drawOverview(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::Wardrive:
      drawWardrivePage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::Wifi:
      drawWifiPage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::Bluetooth:
      drawBluetoothPage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::Drone:
      drawDronePage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::Lora:
      drawLoraPage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::Settings:
      drawSettingsPage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::GoodKarma:
      drawGoodKarmaPage(canvas, layout, snapshot, theme, fullRedraw);
      break;
    case Page::CollectionsEap:
      break;
    case Page::Gps:
      drawGpsPage(canvas, layout, snapshot, theme, fullRedraw);
      break;
  }
}

void restorePopoverUnderlay(Canvas& canvas, const ScreenLayout& layout,
                            const Snapshot& snapshot, const UiState& ui,
                            const Theme& theme) {
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  canvas.setRestoreUnderlay(true);
  drawCurrentPage(canvas, layout, snapshot, ui, theme, false);
  canvas.setRestoreUnderlay(false);
  canvas.clearClip();
}

int drawAppScreen(bsp::Display& display, const Snapshot& snapshot,
                  const UiState& ui, bool fullRedraw) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  const Theme& theme = themeFor(snapshot.darkTheme);
  if (layout.width < 240 || layout.height < 240) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                theme.ink, theme.bg);
    return canvas.error();
  }
  if (ui.confirmRestart) {
    drawConfirm(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmGoingPublic) {
    drawGoingPublic(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmReconnect) {
    drawReconnectConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmDeauth) {
    drawDeauthConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmEapolCapture) {
    drawEapolCaptureConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (fullRedraw) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    drawFooter(canvas, layout, ui.page, theme);
    // The header (brand banner + status strip) appears only on the Overview
    // page; all other tabs run full-bleed without it.
    if (ui.page == Page::Overview)
      drawHeader(canvas, layout, snapshot, theme, true, ui.headerMenuOpen);
  } else {
    // Partial refresh: update the status strip, content and popover only.
    drawFooter(canvas, layout, ui.page, theme);
  }
  canvas.clip(layout.content);
  drawCurrentPage(canvas, layout, snapshot, ui, theme, fullRedraw);
  canvas.clearClip();
  return canvas.error();
}

int drawAppScreenContent(bsp::Display& display, const Snapshot& snapshot,
                         const UiState& ui, bool redrawFooter) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  const Theme& theme = themeFor(snapshot.darkTheme);
  if (layout.width < 240 || layout.height < 240) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                theme.ink, theme.bg);
    return canvas.error();
  }
  if (ui.confirmRestart) {
    drawConfirm(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmGoingPublic) {
    drawGoingPublic(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmReconnect) {
    drawReconnectConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmDeauth) {
    drawDeauthConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmEapolCapture) {
    drawEapolCaptureConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (redrawFooter) drawFooter(canvas, layout, ui.page, theme);
  // Each page paints its own opaque cards/background strips, so avoid a
  // full-content background clear that would flash on navigation.
  canvas.clip(layout.content);
  drawCurrentPage(canvas, layout, snapshot, ui, theme, false);
  canvas.clearClip();
  return canvas.error();
}

int drawAppScreenLive(bsp::Display& display, const Snapshot& snapshot,
                      const Snapshot& previous, const UiState& ui) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  const Theme& theme = themeFor(snapshot.darkTheme);
  if (layout.width < 240 || layout.height < 240) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                theme.ink, theme.bg);
    return canvas.error();
  }
  if (ui.confirmRestart) {
    drawConfirm(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmGoingPublic) {
    drawGoingPublic(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmReconnect) {
    drawReconnectConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmDeauth) {
    drawDeauthConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmEapolCapture) {
    drawEapolCaptureConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (snapshot.darkTheme != previous.darkTheme)
    return drawAppScreen(display, snapshot, ui, true);

  switch (ui.page) {
    case Page::Overview:
      updateOverviewLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Wardrive:
      updateWardriveLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Wifi:
      updateWifiLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Bluetooth:
      updateBleLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Drone:
      updateDroneLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Lora:
      updateLoraLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Settings:
      updateSettingsLive(canvas, layout, snapshot, previous, ui, theme);
      break;
    case Page::Gps:
      updateGpsLive(canvas, layout, snapshot, previous, theme);
      break;
    case Page::GoodKarma:
    case Page::CollectionsEap:
      break;
  }
  return canvas.error();
}

int drawAppScreenOverviewUpdate(bsp::Display& display, const Snapshot& snapshot,
                                const UiState& ui, std::uint8_t mask) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  const Theme& theme = themeFor(snapshot.darkTheme);
  if (layout.width < 240 || layout.height < 240) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                theme.ink, theme.bg);
    return canvas.error();
  }
  if (ui.confirmRestart) {
    drawConfirm(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmGoingPublic) {
    drawGoingPublic(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmReconnect) {
    drawReconnectConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmDeauth) {
    drawDeauthConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmEapolCapture) {
    drawEapolCaptureConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.page != Page::Overview)
    return drawAppScreenContent(display, snapshot, ui, false);

  // Dismissing the quick-toggle popover: repaint just the area underneath it
  // so no stale pixels remain without touching the rest of the page.
  if (mask & kOverviewDirtyClearPopover)
    restorePopoverUnderlay(canvas, layout, snapshot, ui, theme);
  if (mask & kOverviewDirtyTabs) {
    drawPageTabsPartial(canvas, layout, snapshot, ui, theme);
  }
  if (mask & kOverviewDirtyCards) {
    canvas.clip(layout.pageBody());
    if (mask & kOverviewDirtySummary)
      drawOverviewSummaryCard(canvas, layout, snapshot, ui, theme);
    if (mask & kOverviewDirtyAllTime)
      drawOverviewAllTimeCard(canvas, layout, snapshot, ui, theme);
    if (mask & kOverviewDirtyChart)
      drawOverviewChartCard(canvas, layout, snapshot, ui, theme);
    if (mask & kOverviewDirtyRecent)
      drawOverviewRecentCard(canvas, layout, snapshot, ui, theme);
    scrollbar(canvas, layout.pageBody(), 194 * layout.unit,
              ui.scroll[static_cast<int>(Page::Overview)], layout.unit, theme);
    canvas.clearClip();
  }
  return canvas.error();
}

int drawAppScreenHeaderUpdate(bsp::Display& display,
                               const Snapshot& snapshot, const UiState& ui,
                               std::uint8_t mask) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  const Theme& theme = themeFor(snapshot.darkTheme);
  if (layout.width < 240 || layout.height < 240) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                theme.ink, theme.bg);
    return canvas.error();
  }
  if (ui.confirmRestart) {
    drawConfirm(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmGoingPublic) {
    drawGoingPublic(canvas, layout, theme);
    return canvas.error();
  }
  // Header-only updates apply only to the Overview page (battery/GPS/SD
  // status strip). All other tabs run full-bleed without a header.
  if (ui.page == Page::Overview) {
    drawHeader(canvas, layout, snapshot, theme, false, ui.headerMenuOpen);
    return canvas.error();
  }
  return canvas.error();
}

int drawAppScreenUpdate(bsp::Display& display, const Snapshot& snapshot,
                        const UiState& ui, std::uint8_t mask,
                        Page previousPage) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  const Theme& theme = themeFor(snapshot.darkTheme);
  if (layout.width < 240 || layout.height < 240) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                theme.ink, theme.bg);
    return canvas.error();
  }
  if (ui.confirmRestart) {
    drawConfirm(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmGoingPublic) {
    drawGoingPublic(canvas, layout, theme);
    return canvas.error();
  }
  if (ui.confirmReconnect) {
    drawReconnectConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmDeauth) {
    drawDeauthConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (ui.confirmEapolCapture) {
    drawEapolCaptureConfirm(canvas, layout, ui, theme);
    return canvas.error();
  }
  if (mask & kUiDirtyFooter)
    drawFooterUpdate(canvas, layout, previousPage, ui.page, theme);
  if (mask & kUiDirtyPage) {
    canvas.clip(layout.content);
    drawCurrentPage(canvas, layout, snapshot, ui, theme, false);
    canvas.clearClip();
  } else if (mask & (kUiDirtyTabs | kUiDirtyBody)) {
    if (mask & kUiDirtyTabs)
      drawPageTabsPartial(canvas, layout, snapshot, ui, theme);
    const Rect viewport = ui.page == Page::Settings
                              ? layout.settingsScrollArea()
                              : layout.pageBody();
    canvas.clip(viewport);
    drawCurrentPage(canvas, layout, snapshot, ui, theme, false);
    canvas.clearClip();
  }
  return canvas.error();
}

int drawSplash(bsp::Display& display) { return drawSplashScreen(display); }

Action actionAt(const ScreenLayout& layout, UiState& ui,
                const Snapshot& snapshot, int x, int y) {
  if (layout.width < 240 || layout.height < 240) return Action::None;
  if (ui.confirmRestart) {
    if (layout.confirmButton(true).contains(x, y)) return Action::ConfirmRestart;
    if (layout.confirmButton(false).contains(x, y)) return Action::CancelRestart;
    return Action::None;
  }
  if (ui.confirmGoingPublic) {
    if (layout.confirmButton(true).contains(x, y)) return Action::ConfirmGoingPublic;
    if (layout.confirmButton(false).contains(x, y)) return Action::CancelGoingPublic;
    return Action::None;
  }
  if (ui.confirmReconnect) {
    if (layout.confirmButton(true).contains(x, y)) return Action::ConfirmReconnect;
    if (layout.confirmButton(false).contains(x, y)) return Action::CancelReconnect;
    return Action::None;
  }
  if (ui.confirmDeauth) {
    if (layout.confirmButton(true).contains(x, y)) return Action::ConfirmDeauth;
    if (layout.confirmButton(false).contains(x, y)) return Action::CancelDeauth;
    return Action::None;
  }
  if (ui.confirmEapolCapture) {
    if (layout.confirmButton(true).contains(x, y)) return Action::ConfirmEapolCapture;
    if (layout.confirmButton(false).contains(x, y)) return Action::CancelEapolCapture;
    return Action::None;
  }
  constexpr Action tabs[6] = {Action::TabOverview, Action::TabWardrive,
                              Action::TabWifi, Action::TabBluetooth,
                              Action::TabDrone, Action::TabLora};
  for (int i = 0; i < 6; ++i) {
    if (layout.tab(i).contains(x, y)) return tabs[i];
  }
  // Header popover (opened by the chevron): Wi-Fi / BLE / LoRa toggles and
  // a Settings entry point.
  const int u = layout.unit;
  const int headerBottom = 34 * u;
  if (y >= 0 && y < headerBottom && ui.headerMenuOpen) {
    const Rect pop = layout.headerPopover();
    if (pop.contains(x, y)) {
      for (int i = 0; i < 4; ++i) {
        const Rect row = layout.headerPopoverRow(i);
        if (row.contains(x, y)) {
          if (i == 3) return Action::TabSettings;
          constexpr Action toggles[3] = {Action::HeaderWifi,
                                         Action::HeaderBle,
                                         Action::HeaderLora};
          return toggles[i];
        }
      }
    }
    // Chevron area toggles the popover closed.
    return Action::HeaderClose;
  }
  if (y >= 0 && y < headerBottom && x > layout.width - 30 * u &&
      x < layout.width) {
    return Action::HeaderMenu;
  }
  switch (ui.page) {
    case Page::Overview: {
      constexpr Action overviewTabs[3] = {Action::OverviewLive,
                                          Action::OverviewAllTime,
                                          Action::OverviewRecent};
      for (int i = 0; i < 3; ++i) {
        if (layout.subTab(i, 3).contains(x, y)) return overviewTabs[i];
      }
      constexpr Action filters[3] = {Action::RecentFilterAll,
                                     Action::RecentFilterWifi,
                                     Action::RecentFilterBle};
      for (int i = 0; i < 3; ++i) {
        if (overviewRecentPillRect(layout, ui, i).contains(x, y))
          return filters[i];
      }
      if (overviewRecentToggleRect(layout, ui).contains(x, y))
        return Action::RecentToggle;
      break;
    }
    case Page::Wardrive: {
      constexpr Action sub[3] = {Action::WardriveLive, Action::WardriveMapTab,
                                 Action::WardriveHistory};
      for (int i = 0; i < 3; ++i) {
        if (layout.subTab(i, 3).contains(x, y)) return sub[i];
      }
      if (ui.wardriveTab == 0 && layout.pageBody().contains(x, y) &&
          wardrivePositionCardRect(layout, ui).contains(x, y)) {
        return Action::OpenGps;
      }
      break;
    }
    case Page::Wifi: {
      constexpr Action sub[4] = {Action::WifiDiscover, Action::WifiChannels,
                                 Action::WifiEapol, Action::WifiTools};
      for (int i = 0; i < 4; ++i) {
        if (layout.subTab(i, 4).contains(x, y)) return sub[i];
      }
      // EAPOL tab: tap mode toggle, GO button, or network row.
      if (ui.wifiTab == 2) {
        const int u = layout.unit;
        const Rect body = layout.pageBody();
        const int headerStripH = 20 * u;
        const int rowH = 16 * u;
        const int listTop = body.y + headerStripH;

        // GO button: center of header strip.
        const int goBtnW = 60 * u;
        const int goBtnH = 16 * u;
        const int goBtnX = body.x + body.w / 2 - goBtnW / 2;
        const int goBtnY = body.y + 2 * u;
        const Rect goBtn{goBtnX, goBtnY, goBtnW, goBtnH};
        if (goBtn.contains(x, y)) {
          const bool capturing = snapshot.eapolCapturing || snapshot.eapolDeauthActive;
          if (capturing) {
            return Action::WifiStop;
          }
          if (ui.eapolDeauthMode) {
            return Action::ConfirmEapolCapture;
          }
          return Action::ConfirmDeauth;
        }

        // Mode toggle: right side of header strip.
        const int modeBtnX = body.x + body.w - 110 * u;
        const int modeBtnY = body.y + 4 * u;
        const int modeBtnW = 100 * u;
        const int modeBtnH = 10 * u;
        if (x >= modeBtnX && x < modeBtnX + modeBtnW &&
            y >= modeBtnY && y < modeBtnY + modeBtnH) {
          ui.eapolDeauthMode = !ui.eapolDeauthMode;
          return Action::None;
        }

        // Network row tap (skip header strip and column header row).
        const int rowY = y - (listTop + 12 * u);
        if (rowY >= 0 && rowY < 6 * rowH && x >= body.x && x < body.x + body.w) {
          const int scroll = ui.scroll[static_cast<int>(Page::Wifi)];
          const int rowIndex = scroll / rowH + rowY / rowH;
          int count = 0;
          for (int i = 0; i < ui::kMaxDeviceRows; ++i) {
            const auto& it = snapshot.deviceItems[i];
            if (it.ble || it.name[0] == '\0') continue;
            if (count == rowIndex) {
              ui.eapolSelectedIndex = rowIndex;
              ui.confirmDeauth = true;
              return Action::None;
            }
            ++count;
          }
        }
      }
      break;
    }
    case Page::Bluetooth: {
      constexpr Action sub[3] = {Action::BleNearby, Action::BleSignals,
                                 Action::BleHistory};
      for (int i = 0; i < 3; ++i) {
        if (layout.subTab(i, 3).contains(x, y)) return sub[i];
      }
      break;
    }
    case Page::Drone: {
      constexpr Action sub[3] = {Action::DroneRemoteId, Action::DroneAlerts,
                                 Action::DroneHistory};
      for (int i = 0; i < 3; ++i) {
        if (layout.subTab(i, 3).contains(x, y)) return sub[i];
      }
      break;
    }
    case Page::Lora: {
      constexpr Action sub[3] = {Action::LoraStatus, Action::LoraTraffic,
                                 Action::LoraHistory};
      for (int i = 0; i < 3; ++i) {
        if (layout.subTab(i, 3).contains(x, y)) return sub[i];
      }
      break;
    }
    case Page::Settings: {
      const Rect scrollArea = layout.settingsScrollArea();
      if (!scrollArea.contains(x, y)) break;
      SettingsRow* rows = gSettingsRows;
      const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
      const int pending = settingsPendingChanges(snapshot, ui);
      for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
        const SettingsRow& row = rows[i];
        if (!row.rect.contains(x, y)) continue;
        switch (row.kind) {
          case kRowConfig:
            if (x >= row.rect.x + row.rect.w / 2) return Action::SettingsExpandAll;
            break;
          case kRowCategory: return Action::SettingsCategory;
          case kRowField: {
            const FieldControl control = fieldControl(row.category, row.index);
            if (control == FieldControl::Theme) {
              if (themeButtonRect(row, false, layout.unit).contains(x, y))
                return Action::ThemeLight;
              if (themeButtonRect(row, true, layout.unit).contains(x, y))
                return Action::ThemeDark;
            } else if (row.action != Action::None) {
              return row.action;
            }
            break;
          }
          case kRowApiHeader: return Action::SettingsApiToggle;
          case kRowApiField:
            if (row.index % kApiRowIndexBase == 2 &&
                apiRevealRect(row, layout.unit).contains(x, y)) {
              return Action::SettingsApiReveal;
            }
            break;
          case kRowApply:
            if (pending > 0) return Action::SettingsApply;
            break;
          case kRowDiscard:
            if (pending > 0) return Action::SettingsDiscard;
            break;
          default: break;
        }
        break;
      }
      break;
    }
    case Page::GoodKarma: {
      if (layout.karmaItemRow(0).contains(x, y)) return Action::KarmaFirst;
      if (layout.karmaItemRow(1).contains(x, y)) return Action::KarmaSecond;
      const Action buttons[] = {Action::KarmaPrevious, Action::KarmaAttack,
                                Action::KarmaNext};
      for (int i = 0; i < 3; ++i) {
        if (layout.karmaButton(i).contains(x, y)) return buttons[i];
      }
      break;
    }
    case Page::CollectionsEap:
      break;
    case Page::Gps:
      if (layout.content.contains(x, y)) return Action::TabOverview;
      break;
  }
  return Action::None;
}

int settingsCategoryAt(const ScreenLayout& layout, const UiState& ui,
                       const Snapshot& snapshot, int y) {
  const Rect scrollArea = layout.settingsScrollArea();
  if (y < scrollArea.y || y >= scrollArea.y + scrollArea.h) return -1;
  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    const SettingsRow& row = rows[i];
    if (row.kind == kRowCategory && y >= row.rect.y &&
        y < row.rect.y + row.rect.h) {
      return row.category;
    }
  }
  return -1;
}

int settingsApiAt(const ScreenLayout& layout, const UiState& ui,
                  const Snapshot& snapshot, int y) {
  const Rect scrollArea = layout.settingsScrollArea();
  if (y < scrollArea.y || y >= scrollArea.y + scrollArea.h) return -1;
  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    const SettingsRow& row = rows[i];
    if (row.kind == kRowApiHeader && y >= row.rect.y &&
        y < row.rect.y + row.rect.h) {
      return row.index;
    }
  }
  return -1;
}

int settingsApiRevealAt(const ScreenLayout& layout, const UiState& ui,
                        const Snapshot& snapshot, int y) {
  const Rect scrollArea = layout.settingsScrollArea();
  if (y < scrollArea.y || y >= scrollArea.y + scrollArea.h) return -1;
  SettingsRow* rows = gSettingsRows;
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    const SettingsRow& row = rows[i];
    if (row.kind == kRowApiField && row.index % kApiRowIndexBase == 2 &&
        y >= row.rect.y && y < row.rect.y + row.rect.h) {
      return row.index / kApiRowIndexBase;
    }
  }
  return -1;
}

int maxScroll(const ScreenLayout& layout, const UiState& ui,
              const Snapshot& snapshot) {
  const int u = layout.unit;
  int contentHeight = 0;
  int viewportHeight = layout.pageBody().h;
  switch (ui.page) {
    case Page::Overview:
      contentHeight = 194 * u;
      break;
    case Page::Wardrive:
      contentHeight = (ui.wardriveTab == 1 ? 136 : (ui.wardriveTab == 2 ? 80 : 108)) * u;
      break;
    case Page::Wifi:
      contentHeight = (ui.wifiTab == 0 ? 187 : (ui.wifiTab == 1 ? 110 : 200)) * u;
      break;
    case Page::Bluetooth:
      contentHeight = (ui.bleTab == 0 ? 187 : 100) * u;
      break;
    case Page::Drone:
      contentHeight = (ui.droneTab == 0 ? 166 : 90) * u;
      break;
    case Page::Lora:
      contentHeight = (ui.loraTab == 0 ? 171 : 100) * u;
      break;
    case Page::Settings:
      contentHeight = settingsTotalHeight(layout, ui, snapshot);
      viewportHeight = layout.settingsScrollArea().h;
      break;
    case Page::GoodKarma:
    case Page::CollectionsEap:
    case Page::Gps:
      return 0;
  }
  return std::max(0, contentHeight - viewportHeight);
}

void clampScroll(const ScreenLayout& layout, UiState& ui,
                 const Snapshot& snapshot) {
  const int index = static_cast<int>(ui.page);
  const int maximum = maxScroll(layout, ui, snapshot);
  if (ui.scroll[index] < 0) ui.scroll[index] = 0;
  if (ui.scroll[index] > maximum)
    ui.scroll[index] = static_cast<std::int16_t>(maximum);
}

}  // namespace figlicious::ui
