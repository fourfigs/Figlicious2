#include "ui/app_screen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "bsp/display.hpp"
#include "ui/brand_assets.hpp"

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
};

// Semantic tokens from the Figlicious2 design specification. Values are
// converted directly to RGB565; no ad-hoc colours are introduced per page.
constexpr Theme kLight{
    rgb565(0xFA, 0xF5, 0xEE),  // bg canvas
    rgb565(0xFF, 0xFC, 0xF8),  // card
    rgb565(0xF1, 0xEA, 0xDB),  // elevated
    rgb565(0x4A, 0x15, 0x4B),  // brand
    rgb565(0xE0, 0x7A, 0x22),  // amber
    rgb565(0x24, 0x0A, 0x24),  // ink
    rgb565(0x6E, 0x47, 0x6E),  // muted
    rgb565(0xE6, 0xDE, 0xC8),  // outline
    rgb565(0xE6, 0xDE, 0xC8),  // divider
    rgb565(0x6E, 0x7B, 0x2C),  // leaf
    rgb565(0xE7, 0xDF, 0xC9),  // map base
    rgb565(0xF4, 0xEF, 0xE2),  // map block
    rgb565(0xFA, 0xF5, 0xEE),  // map road
    rgb565(0xD6, 0xDD, 0xBA),  // map park
    rgb565(0xFA, 0xF5, 0xEE),  // on brand (cream)
    rgb565(0x24, 0x0A, 0x24),  // on amber (dark ink)
    rgb565(0x4A, 0x15, 0x4B),  // heading
    rgb565(0x4A, 0x15, 0x4B),  // data
    rgb565(0x4A, 0x15, 0x4B),  // highlight
    rgb565(0x4A, 0x15, 0x4B),  // control
    rgb565(0xF1, 0xE9, 0xDB),  // chip background
    rgb565(0x4A, 0x15, 0x4B),  // chip ink
    rgb565(0x4A, 0x15, 0x4B),  // active chip background
    rgb565(0xFA, 0xF5, 0xEE),  // active chip ink
    rgb565(0xD9, 0xCE, 0xB4),  // toggle off
    rgb565(0x4A, 0x15, 0x4B),  // toggle on
    rgb565(0xFF, 0xFC, 0xF8),  // toggle knob
    rgb565(0xFA, 0xF5, 0xEE),  // toggle knob on
    rgb565(0xE6, 0xDE, 0xC8),  // footer inactive
    rgb565(0x4A, 0x15, 0x4B),  // map route
    rgb565(0x4A, 0x15, 0x4B),  // map Wi-Fi marker
    rgb565(0xE0, 0x7A, 0x22),  // map BLE marker
    rgb565(0x6E, 0x7B, 0x2C),  // map open marker
    rgb565(0x6E, 0x47, 0x6E),  // track on brand
    rgb565(0xE6, 0xDE, 0xC8)   // bar track
};

constexpr Theme kDark{
    rgb565(0x1B, 0x10, 0x1B), rgb565(0x2B, 0x1B, 0x2B),
    rgb565(0x38, 0x26, 0x38), rgb565(0x4A, 0x15, 0x4B),
    rgb565(0xE0, 0x7A, 0x22), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0xC8, 0xAF, 0xC9), rgb565(0x86, 0x6A, 0x86),
    rgb565(0x57, 0x41, 0x57), rgb565(0xB7, 0xC6, 0x6A),
    rgb565(0x2A, 0x25, 0x30), rgb565(0x38, 0x26, 0x38),
    rgb565(0x49, 0x3B, 0x4C), rgb565(0x30, 0x40, 0x2A),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0x24, 0x0A, 0x24),
    rgb565(0xD7, 0xAC, 0xD6), rgb565(0xD7, 0xAC, 0xD6),
    rgb565(0xD7, 0xAC, 0xD6), rgb565(0xD7, 0xAC, 0xD6),
    rgb565(0x38, 0x26, 0x38), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0x4A, 0x15, 0x4B), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0x57, 0x41, 0x57), rgb565(0xC8, 0xAF, 0xC9),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0xE6, 0xDE, 0xC8), rgb565(0xD7, 0xAC, 0xD6),
    rgb565(0xD7, 0xAC, 0xD6), rgb565(0xE0, 0x7A, 0x22),
    rgb565(0xB7, 0xC6, 0x6A), rgb565(0x6E, 0x47, 0x6E),
    rgb565(0x57, 0x41, 0x57)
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
  void clearClip() { clip_ = {0, 0, display_.width(), display_.height()}; }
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
    if (r.w < 8 * scale || r.h < 8 * scale) return;
    const int left = std::max(r.x, clip_.x);
    const int right = std::min(r.x + r.w, clip_.x + clip_.w);
    if (right - left < 8 * scale) return;
    const int y = r.y + (r.h - 8 * scale) / 2;
    if (y < clip_.y || y + 8 * scale > clip_.y + clip_.h) return;
    char clipped[96];
    const std::size_t maxChars = std::min<std::size_t>(
        sizeof(clipped) - 1, static_cast<std::size_t>((right - left) / (8 * scale)));
    const std::size_t length = std::min(std::strlen(value), maxChars);
    if (length == 0) return;
    std::memcpy(clipped, value, length);
    clipped[length] = '\0';
    const int x = centered
                      ? left + (right - left - static_cast<int>(length) * 8 * scale) / 2
                      : left;
    error_ = display_.drawText(x, y, clipped, fg, bg,
                               static_cast<std::uint8_t>(scale));
  }

  // Compact 5x7 font with 6 px advance (5 px condensed for long labels).
  void tiny(Rect r, const char* value, std::uint16_t fg, std::uint16_t bg,
            int scale = 1, bool centered = false, int spacing = 6) {
    if (error_ != ESP_OK || value == nullptr || scale < 1) return;
    if (spacing < 5) spacing = 5;
    if (r.w < spacing * scale || r.h < 8 * scale) return;
    const int left = std::max(r.x, clip_.x);
    const int right = std::min(r.x + r.w, clip_.x + clip_.w);
    if (right - left < spacing * scale) return;
    const int y = r.y + (r.h - 8 * scale) / 2;
    if (y < clip_.y || y + 8 * scale > clip_.y + clip_.h) return;
    char clipped[128];
    const std::size_t maxChars = std::min<std::size_t>(
        sizeof(clipped) - 1,
        static_cast<std::size_t>((right - left) / (spacing * scale)));
    const std::size_t length = std::min(std::strlen(value), maxChars);
    if (length == 0) return;
    std::memcpy(clipped, value, length);
    clipped[length] = '\0';
    const int x = centered
                      ? left + (right - left - static_cast<int>(length) * spacing * scale) / 2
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

void formatNumber(unsigned value, char* out, std::size_t size) {
  if (value >= 1000000) {
    std::snprintf(out, size, "%lu.%luM",
                  static_cast<unsigned long>(value / 1000000),
                  static_cast<unsigned long>((value / 100000) % 10));
  } else if (value >= 10000) {
    std::snprintf(out, size, "%lu,%03lu",
                  static_cast<unsigned long>(value / 1000),
                  static_cast<unsigned long>(value % 1000));
  } else {
    std::snprintf(out, size, "%lu", static_cast<unsigned long>(value));
  }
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
  const int x = box.x;
  const int y = box.y;
  switch (index) {
    case 0:  // Overview - dashboard grid
      canvas.fill({x + 1, y + 1, 4, 4}, color);
      canvas.fill({x + 7, y + 1, 4, 4}, color);
      canvas.fill({x + 1, y + 7, 4, 4}, color);
      canvas.fill({x + 7, y + 7, 4, 4}, color);
      break;
    case 1:  // Map - folded map
      canvas.fill({x + 1, y + 2, 3, 8}, color);
      canvas.fill({x + 5, y + 1, 3, 10}, color);
      canvas.fill({x + 9, y + 2, 2, 8}, color);
      break;
    case 2:  // Devices - Wi-Fi
      drawWifiIcon(canvas, x + 1, y + 1, 1, color);
      break;
    case 3:  // Logs - document
      drawDocIcon(canvas, {x + 2, y + 1, 8, 10}, color);
      break;
    default:  // Settings - gear
      canvas.fill({x + 4, y, 4, 12}, color);
      canvas.fill({x, y + 4, 12, 4}, color);
      canvas.fill({x + 2, y + 2, 8, 8}, color);
      canvas.fill({x + 4, y + 4, 4, 4}, kLight.brand);
      break;
    case 5:  // GPS - satellite dish / location pin
      canvas.fill({x + 4, y + 1, 4, 10}, color);
      canvas.fill({x + 2, y + 11, 8, 1}, color);
      canvas.fill({x + 4, y + 11, 4, 1}, color);
      break;
  }
}

void drawHeader(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot,
                const Theme& theme) {
  const int u = layout.unit;
  canvas.fill({0, 0, layout.width, layout.status.y + layout.status.h}, theme.bg);
  // Banner stays centered and keeps its exact aspect ratio (136x40 raster).
  const std::uint16_t* banner = snapshot.darkTheme ? brand::kBannerDark : brand::kBanner;
  const int bannerWidth = brand::kBannerWidth * u;
  canvas.bitmap((layout.width - bannerWidth) / 2, 0,
                brand::kBannerWidth, brand::kBannerHeight, banner, u);

  // Compact status row: Wi-Fi on/off toggle, BLE on/off toggle,
  // battery charge, GPS fix status. Each toggle shows depressed
  // (filled accent) when its radio is on.
  const Rect status = layout.status;
  const int colW = layout.width / 4;
  auto colX = [&](int index) { return index * colW + 4 * u; };
  const int textH = 8 * u;
  const int iconY = status.y + (status.h - 10 * u) / 2;
  const int textY = status.y + (status.h - textH) / 2;
  const int textW = colW - 16 * u;

  // Col 1: Wi-Fi toggle button.
  const int col1 = colX(0);
  drawCategoryIcon(canvas, {col1, iconY, 10 * u, 10 * u}, 4,
                   snapshot.wifiEnabled ? theme.amber : theme.muted);
  canvas.tiny({col1 + 11 * u, textY, textW, textH}, "Wifi",
              snapshot.wifiEnabled ? theme.ink : theme.muted,
              theme.bg, u, false, 5);
  const Rect wifiBtn{col1 + 11 * u + textW + 2 * u, iconY, 10 * u, 10 * u};
  canvas.fill(wifiBtn, snapshot.wifiEnabled ? theme.amber : theme.card);
  canvas.border(wifiBtn, snapshot.wifiEnabled ? theme.amber : theme.outline);
  canvas.tiny(wifiBtn, snapshot.wifiEnabled ? "1" : "0",
              snapshot.wifiEnabled ? theme.onAmber : theme.ink, u, true);

  // Col 2: BLE toggle button.
  const int col2 = colX(1);
  drawBleIcon(canvas, col2 + 1 * u, iconY, u,
              snapshot.bleEnabled ? theme.amber : theme.muted);
  canvas.tiny({col2 + 12 * u, textY, textW, textH}, "Ble",
              snapshot.bleEnabled ? theme.ink : theme.muted,
              theme.bg, u, false, 5);
  const Rect bleBtn{col2 + 12 * u + textW + 2 * u, iconY, 10 * u, 10 * u};
  canvas.fill(bleBtn, snapshot.bleEnabled ? theme.amber : theme.card);
  canvas.border(bleBtn, snapshot.bleEnabled ? theme.amber : theme.outline);
  canvas.tiny(bleBtn, snapshot.bleEnabled ? "1" : "0",
              snapshot.bleEnabled ? theme.onAmber : theme.ink, u, true);

  // Col 3: Battery charge.
  const int col3 = colX(2);
  drawCategoryIcon(canvas, {col3, iconY, 10 * u, 10 * u}, 8, theme.muted);
  char batLabel[16];
  if (snapshot.batteryPercent == 255) {
    std::snprintf(batLabel, sizeof(batLabel), "Bat N/A");
  } else {
    std::snprintf(batLabel, sizeof(batLabel), "Bat %u%%", snapshot.batteryPercent);
  }
  canvas.tiny({col3 + 11 * u, textY, textW, textH}, batLabel,
              snapshot.batteryPercent <= 20 && snapshot.batteryPercent != 255
                  ? theme.amber : theme.muted,
              theme.bg, u, false, 5);

  // Col 4: GPS fix status.
  const int col4 = colX(3);
  drawCategoryIcon(canvas, {col4, iconY, 10 * u, 10 * u}, 1,
                   snapshot.gpsHasFix ? theme.leaf : theme.muted);
  canvas.tiny({col4 + 11 * u, textY, textW, textH}, snapshot.gpsStatusText,
              snapshot.gpsHasFix ? theme.leaf : theme.muted,
              theme.bg, u, false, 5);

  canvas.fill({status.x + 6 * u, status.y + status.h - 1,
               layout.width - 12 * u, 1},
              theme.divider);
  (void)layout.header;
}

void drawFooter(Canvas& canvas, const ScreenLayout& layout, Page page,
                const Theme& theme) {
  const int u = layout.unit;
  canvas.fill(layout.footer, theme.brand);
  canvas.fill({layout.footer.x, layout.footer.y, layout.footer.w, 1},
              theme.amber);
  int active = 0;
  switch (page) {
    case Page::Overview: active = 0; break;
    case Page::Map: active = 1; break;
    case Page::Devices: active = 2; break;
    case Page::Logs: active = 3; break;
    case Page::Settings: active = 4; break;
    case Page::Gps: active = 5; break;
    case Page::GoodKarma:
    case Page::CollectionsEap: active = 4; break;
  }
  constexpr const char* labels[] = {"Overview", "Map", "Devices", "Logs", "Settings", "GPS"};
  for (int i = 0; i < 6; ++i) {
    const Rect tab = layout.tab(i);
    const bool isActive = i == active;
    const std::uint16_t iconColor = isActive ? theme.amber : theme.footerInk;
    const std::uint16_t labelColor = isActive ? theme.amber : theme.footerInk;
    const int iconSize = 12 * u;
    const Rect iconBox{tab.x + (tab.w - iconSize) / 2, tab.y + 5 * u,
                       iconSize, iconSize};
    drawTabIcon(canvas, iconBox, i, iconColor);
    canvas.tiny({tab.x, tab.y + 20 * u, tab.w, 11 * u}, labels[i], labelColor,
                theme.brand, u, true, 5);
    if (isActive) {
      const int underlineWidth = std::max(12 * u, tab.w - 16 * u);
      canvas.fill({tab.x + (tab.w - underlineWidth) / 2, tab.y + tab.h - 4 * u,
                   underlineWidth, 2 * u},
                  theme.amber);
    }
  }
}

int drawSplashScreen(bsp::Display& display) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  canvas.fill({0, 0, layout.width, layout.height}, kLight.bg);
  if (layout.width >= 240 && layout.height >= 240) {
    canvas.bitmap((layout.width - brand::kLogoWidth * layout.unit) / 2,
                  (layout.height - brand::kLogoHeight * layout.unit) / 2,
                  brand::kLogoWidth, brand::kLogoHeight, brand::kLogo,
                  layout.unit);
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
    "Automatically lock dashboard"};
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
    {kCat8Fields, 4},  {kCat9Fields, 7}, {kCat10Fields, 5},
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

// ---------------------------------------------------------------------------
// No basemap is drawn until a georeferenced SD tile renderer is available.
// An empty state avoids presenting invented roads, routes, or observations.
// ---------------------------------------------------------------------------
void drawMapIllustration(Canvas& canvas, Rect box, const Snapshot& snapshot,
                         const UiState& ui, const Theme& theme, int zoom,
                         bool controls, const ScreenLayout& layout) {
  (void)snapshot;
  (void)zoom;
  const int u = layout.unit;
  canvas.fill(box, theme.mapBase);
  canvas.border(box, theme.outline);
  canvas.tiny({box.x + 6 * u, box.y + box.h / 2 - 14 * u,
               box.w - 12 * u, 12 * u}, "NO OFFLINE MAP", theme.ink,
              theme.mapBase, u, true);
  canvas.tiny({box.x + 6 * u, box.y + box.h / 2,
               box.w - 12 * u, 12 * u}, "No GNSS fix", theme.muted,
              theme.mapBase, u, true);
  if (controls) {
    const Rect in = layout.mapZoomButton(ui, true);
    const Rect out = layout.mapZoomButton(ui, false);
    for (int i = 0; i < 2; ++i) {
      const Rect r = i == 0 ? in : out;
      canvas.fill(r, theme.card);
      canvas.border(r, theme.outline);
      canvas.text(r, i == 0 ? "+" : "-", theme.ink, theme.card, u, true);
    }
  }
}

constexpr int kOverviewHeight = 400;
constexpr int kMapHeight = 280;
constexpr int kLogsHeight = 292;

std::uint16_t signalColor(int rssi, const Theme& theme) {
  return rssi >= -60 ? theme.leaf : theme.amber;
}

void drawTrendLine(Canvas& canvas, Rect plot, const unsigned* values,
                   int count, unsigned maxValue, std::uint16_t color, int u) {
  if (count < 2) return;
  if (maxValue == 0) maxValue = 1;
  const int left = plot.x;
  const int right = plot.x + plot.w;
  const int bottom = plot.y + plot.h - 2 * u;
  const int top = plot.y + 2 * u;
  auto point = [&](int index, int* px, int* py) {
    *px = left + (right - left) * index / (count - 1);
    const unsigned v = std::min(values[index], maxValue);
    *py = bottom - static_cast<int>((bottom - top) * v / maxValue);
  };
  for (int i = 0; i + 1 < count; ++i) {
    int x0, y0, x1, y1;
    point(i, &x0, &y0);
    point(i + 1, &x1, &y1);
    const int steps = std::max(2, std::max(std::abs(x1 - x0), std::abs(y1 - y0)) / (2 * u));
    for (int s = 0; s <= steps; ++s) {
      const int x = x0 + (x1 - x0) * s / steps;
      const int y = y0 + (y1 - y0) * s / steps;
      canvas.fill({x - u, y - u, 2 * u, 2 * u}, color);
    }
  }
}

void drawOverview(Canvas& canvas, const ScreenLayout& layout,
                  const Snapshot& snapshot, const UiState& ui,
                  const Theme& theme, bool fullRedraw) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int scroll = ui.scroll[static_cast<int>(Page::Overview)];
  int y = area.y - scroll;
  canvas.clip(area);
  if (fullRedraw) canvas.fill(area, theme.bg);

  // Heading scrolls with the overview content.
  canvas.tiny({area.x, y, area.w, 20 * u}, "Overview", theme.heading, theme.bg,
              2 * u);
  y += 22 * u;

  // ------------------------------------------------------------------
  // Quick-action button row: Wifi, eDrone Home, Ble, Game Time,
  // Wardrive, LoRa. Active state is shown depressed (filled accent).
  // ------------------------------------------------------------------
  {
    const int btnH = 34 * u;
    const int gap = 4 * u;
    const int btnW = (area.w - gap * 5) / 6;
    for (int i = 0; i < 6; ++i) {
      const Rect btn{area.x + i * (btnW + gap), y, btnW, btnH};
      bool on = false;
      const char* label = "";
      int icon = 0;
      switch (i) {
        case 0: on = effectiveWifi(snapshot, ui); label = "Wifi"; icon = 0; break;
        case 1: label = "eDrone Home"; icon = 2; break;
        case 2: on = effectiveBle(snapshot, ui); label = "Ble"; icon = 1; break;
        case 3: label = "Game Time"; icon = 6; break;
        case 4: on = snapshot.wardriveActive; label = "Wardrive"; icon = 3; break;
        case 5: on = snapshot.loraActive; label = "LoRa"; icon = 8; break;
      }
      const std::uint16_t fill = on ? theme.amber : theme.card;
      const std::uint16_t border = on ? theme.amber : theme.outline;
      const std::uint16_t fg = on ? theme.onAmber : theme.amber;
      canvas.fill(btn, fill);
      canvas.border(btn, border);
      const int ix = btn.x + btn.w / 2 - 5 * u;
      const int iy = btn.y + 4 * u;
      if (icon == 0) drawWifiIcon(canvas, ix, iy, u, fg);
      else if (icon == 1) drawBleIcon(canvas, ix, iy, u, fg);
      else if (icon == 2) drawCategoryIcon(canvas, {ix, iy, 10 * u, 10 * u}, 6, fg, theme.card);
      else if (icon == 3) {
        canvas.fill({ix + 4 * u, iy + 7 * u, 2 * u, 2 * u}, fg);
        canvas.fill({ix + 3 * u, iy + 3 * u, 4 * u, 1 * u}, fg);
        canvas.fill({ix + 1 * u, iy + 2 * u, 2 * u, 1 * u}, fg);
        canvas.fill({ix + 7 * u, iy + 2 * u, 2 * u, 1 * u}, fg);
        canvas.fill({ix, iy, 2 * u, 2 * u}, fg);
        canvas.fill({ix + 8 * u, iy, 2 * u, 2 * u}, fg);
      } else if (icon == 8) {
        canvas.border({ix, iy + 1, 8, 8}, fg);
        canvas.fill({ix + 8, iy + 3, 2, 4}, fg);
      }
      const int lblW = strLen(label) * 6 * u;
      canvas.tiny({btn.x + (btn.w - lblW) / 2, btn.y + 20 * u, lblW, 10 * u},
                  label, on ? theme.onAmber : theme.ink, theme.card, u);
    }
    y += btnH + gap;
  }

  // ------------------------------------------------------------------
  // Wardrive / LoRa / Upload status row.
  // ------------------------------------------------------------------
  {
    const int rowH = 20 * u;
    const int gap = 4 * u;
    const int colW = (area.w - gap * 3) / 4;
    auto colX = [&](int index) { return area.x + index * (colW + gap); };
    const int iconY = y + (rowH - 10 * u) / 2;
    const int textY = y + (rowH - 8 * u) / 2;
    const int textW = colW - 14 * u;

    const int wdX = colX(0);
    canvas.fill({wdX, iconY, 10 * u, 10 * u}, snapshot.wardriveActive ? theme.amber : theme.card);
    canvas.border({wdX, iconY, 10 * u, 10 * u}, snapshot.wardriveActive ? theme.amber : theme.outline);
    canvas.tiny({wdX + 12 * u, textY, textW, 8 * u}, "Wardrive",
                snapshot.wardriveActive ? theme.ink : theme.muted, theme.bg, u, false, 5);
    canvas.tiny({wdX + 12 * u, textY + 9 * u, textW, 8 * u},
                snapshot.wardriveActive ? "ACTIVE" : "IDLE",
                snapshot.wardriveActive ? theme.leaf : theme.muted, theme.bg, u, false, 5);

    const int lrX = colX(1);
    canvas.fill({lrX, iconY, 10 * u, 10 * u}, snapshot.loraActive ? theme.amber : theme.card);
    canvas.border({lrX, iconY, 10 * u, 10 * u}, snapshot.loraActive ? theme.amber : theme.outline);
    canvas.tiny({lrX + 12 * u, textY, textW, 8 * u}, "LoRa",
                snapshot.loraActive ? theme.ink : theme.muted, theme.bg, u, false, 5);
    canvas.tiny({lrX + 12 * u, textY + 9 * u, textW, 8 * u},
                snapshot.loraActive ? "ACTIVE" : "IDLE",
                snapshot.loraActive ? theme.leaf : theme.muted, theme.bg, u, false, 5);

    const int upX = colX(2);
    canvas.fill({upX, iconY, 10 * u, 10 * u}, snapshot.uploadActive ? theme.amber : theme.card);
    canvas.border({upX, iconY, 10 * u, 10 * u}, snapshot.uploadActive ? theme.amber : theme.outline);
    canvas.tiny({upX + 12 * u, textY, textW, 8 * u}, "Upload",
                snapshot.uploadActive ? theme.ink : theme.muted, theme.bg, u, false, 5);
    canvas.tiny({upX + 12 * u, textY + 9 * u, textW, 8 * u},
                snapshot.uploadActive ? "ACTIVE" : "IDLE",
                snapshot.uploadActive ? theme.leaf : theme.muted, theme.bg, u, false, 5);

    const int btX = colX(3);
    canvas.fill({btX, iconY, 10 * u, 10 * u}, theme.card);
    canvas.border({btX, iconY, 10 * u, 10 * u}, theme.outline);
    canvas.tiny({btX + 12 * u, textY, textW, 8 * u}, "Battery",
                theme.muted, theme.bg, u, false, 5);
    char batLabel[16];
    if (snapshot.batteryPercent == 255)
      std::snprintf(batLabel, sizeof(batLabel), "N/A");
    else
      std::snprintf(batLabel, sizeof(batLabel), "%u%%", snapshot.batteryPercent);
    canvas.tiny({btX + 12 * u, textY + 9 * u, textW, 8 * u}, batLabel,
                snapshot.batteryPercent <= 20 && snapshot.batteryPercent != 255
                    ? theme.amber : theme.muted, theme.bg, u, false, 5);

    y += rowH + gap;
  }

  // 2x2 stat cards.
  const int gap = 4 * u;
  const int cardW = (area.w - gap) / 2;
  const int statH = 44 * u;
  char value[24];
  char delta[32];
  char duration[16];
  formatDuration(snapshot.uptimeSeconds, duration, sizeof(duration));

  auto statCard = [&](Rect card, int icon, const char* label, const char* mainValue,
                      const char* sub, std::uint16_t subColor) {
    panel(canvas, card, theme, theme.card, theme.outline);
    const std::uint16_t iconColor = icon == 3 ? theme.heading : theme.amber;
    if (icon == 0) drawWifiIcon(canvas, card.x + 5 * u, card.y + 5 * u, u, iconColor);
    else if (icon == 1) drawBleIcon(canvas, card.x + 5 * u, card.y + 5 * u, u, iconColor);
    else if (icon == 2) drawCategoryIcon(canvas, {card.x + 3 * u, card.y + 2 * u, 16 * u, 16 * u}, 6, iconColor, theme.card);
    else drawDocIcon(canvas, {card.x + 4 * u, card.y + 3 * u, 11 * u, 13 * u}, iconColor);
    canvas.tiny({card.x + 18 * u, card.y + 3 * u, card.w - 21 * u, 11 * u}, label,
                theme.muted, theme.card, u);
    canvas.tiny({card.x + 5 * u, card.y + 14 * u, card.w - 10 * u, 18 * u},
                mainValue, theme.data, theme.card, 2 * u);
    canvas.tiny({card.x + 5 * u, card.y + 32 * u, card.w - 10 * u, 9 * u}, sub,
                subColor, theme.card, u);
  };

  const int row1 = y;
  const int row2 = y + statH + gap;
  formatNumber(snapshot.wifi, value, sizeof(value));
  std::snprintf(delta, sizeof(delta), "+%lu this session",
                static_cast<unsigned long>(snapshot.wifi));
  statCard({area.x, row1, cardW, statH}, 0, "Wi-Fi", value, delta, theme.leaf);
  formatNumber(snapshot.ble, value, sizeof(value));
  std::snprintf(delta, sizeof(delta), "+%lu this session",
                static_cast<unsigned long>(snapshot.ble));
  statCard({area.x + cardW + gap, row1, cardW, statH}, 1, "BLE", value, delta,
           theme.leaf);
  statCard({area.x, row2, cardW, statH}, 2, "Distance", "N/A", "No GNSS data",
           theme.muted);
  statCard({area.x + cardW + gap, row2, cardW, statH}, 3, "Session", duration,
           snapshot.sdUp ? "Recording" : "SD unavailable",
           snapshot.sdUp ? theme.leaf : theme.amber);
  y += statH * 2 + gap + gap;  // includes the 4u spacer after the stat block

  // Discovery activity trend (real session samples; empty state is honest).
  const int chartH = 66 * u;
  const Rect chart{area.x, y, area.w, chartH};
  panel(canvas, chart, theme, theme.card, theme.outline);
  canvas.text({chart.x + 5 * u, chart.y + 3 * u, chart.w - 10 * u, 11 * u},
              "Discovery activity", theme.ink, theme.card, u);
  const Rect plot{chart.x + 6 * u, chart.y + 16 * u, chart.w - 12 * u, 34 * u};
  for (int line = 1; line <= 3; ++line) {
    const int gy = plot.y + plot.h * line / 4;
    for (int x = plot.x; x < plot.x + plot.w; x += 4 * u) {
      canvas.fill({x, gy, 2 * u, 1}, theme.divider);
    }
  }
  const int historyCount = std::min<int>(snapshot.historyCount, 12);
  unsigned maxHistory = 0;
  for (int i = 0; i < historyCount; ++i) {
    maxHistory = std::max(maxHistory, snapshot.historyWifi[i]);
    maxHistory = std::max(maxHistory, snapshot.historyBle[i]);
  }
  if (historyCount >= 2) {
    drawTrendLine(canvas, plot, snapshot.historyWifi, historyCount, maxHistory,
                  theme.highlight, u);
    drawTrendLine(canvas, plot, snapshot.historyBle, historyCount, maxHistory,
                  theme.amber, u);
  } else {
    canvas.tiny(plot, "Trend builds as discoveries arrive", theme.muted,
                theme.card, u, true);
  }
  int lx = chart.x + 6 * u;
  const int ly = chart.y + 52 * u;
  canvas.fill({lx, ly + 3 * u, 5 * u, 5 * u}, theme.highlight);
  lx += 7 * u;
  canvas.tiny({lx, ly, 30 * u, 9 * u}, "Wi-Fi", theme.muted, theme.card, u);
  lx += 34 * u;
  canvas.fill({lx, ly + 3 * u, 5 * u, 5 * u}, theme.amber);
  lx += 7 * u;
  canvas.tiny({lx, ly, 24 * u, 9 * u}, "BLE", theme.muted, theme.card, u);
  canvas.tinyRight({chart.x + 6 * u, ly, chart.w - 12 * u, 9 * u},
                   "Session", theme.muted, theme.card, u);
  y += chartH + gap;

  // Live survey map state (no basemap or GNSS fix).
  const int previewH = 76 * u;
  const Rect preview{area.x, y, area.w, previewH};
  panel(canvas, preview, theme, theme.card, theme.outline);
  canvas.text({preview.x + 5 * u, preview.y + 3 * u, preview.w - 10 * u, 10 * u},
              "Live survey map", theme.ink, theme.card, u);
  canvas.tinyRight({preview.x + 5 * u, preview.y + 3 * u, preview.w - 10 * u,
                    10 * u},
                   "No map / no fix", theme.muted, theme.card, u);
  UiState previewUi = ui;
  previewUi.mapFilter = 0;
  previewUi.mapZoom = 1;
  const Rect previewMap{preview.x + 4 * u, preview.y + 15 * u,
                        preview.w - 8 * u, preview.h - 19 * u};
  drawMapIllustration(canvas, previewMap, snapshot, previewUi, theme, 1, false,
                      layout);
  y += previewH + gap;

  // Band and security distribution (derived from observed records only).
  const int distH = 64 * u;
  const Rect dist{area.x, y, area.w, distH};
  panel(canvas, dist, theme, theme.card, theme.outline);
  canvas.text({dist.x + 5 * u, dist.y + 3 * u, dist.w - 10 * u, 10 * u},
              "Band & security", theme.ink, theme.card, u);
  auto distRow = [&](int rowIndex, const char* label, const char* val,
                     int fillUnits, int totalUnits, std::uint16_t color) {
    const int ry = dist.y + (16 + rowIndex * 15) * u;
    canvas.tiny({dist.x + 5 * u, ry, dist.w * 55 / 100, 9 * u}, label,
                theme.muted, theme.card, u);
    canvas.tinyRight({dist.x + 5 * u, ry, dist.w - 10 * u, 9 * u}, val,
                     theme.ink, theme.card, u);
    const Rect track{dist.x + 5 * u, ry + 10 * u, dist.w - 10 * u, 3 * u};
    canvas.fill(track, theme.barTrack);
    if (totalUnits > 0 && fillUnits > 0) {
      const int w = track.w * std::min(fillUnits, totalUnits) / totalUnits;
      canvas.fill({track.x, track.y, w, track.h}, color);
    }
  };
  char distVal[40];
  if (snapshot.wifiRecords > 0)
    std::snprintf(distVal, sizeof(distVal), "%u APs", snapshot.wifiRecords);
  else
    std::snprintf(distVal, sizeof(distVal), "No data");
  distRow(0, "2.4 GHz Wi-Fi", distVal, snapshot.wifiRecords > 0 ? 1 : 0, 1,
          theme.highlight);
  distRow(1, "5 GHz", "Not supported", 0, 1, theme.muted);
  std::snprintf(distVal, sizeof(distVal), "%u open / %u", snapshot.wifiOpenRecords,
                snapshot.wifiRecords);
  distRow(2, "Open networks", distVal, snapshot.wifiOpenRecords,
          snapshot.wifiRecords, theme.leaf);
  y += distH + gap;

  // Recent discoveries (latest Wi-Fi AP and BLE device seen this session).
  const int recentH = 58 * u;
  const Rect recent{area.x, y, area.w, recentH};
  panel(canvas, recent, theme, theme.card, theme.outline);
  canvas.text({recent.x + 5 * u, recent.y + 3 * u, recent.w - 10 * u, 10 * u},
              "Recent discoveries", theme.ink, theme.card, u);
  auto recentRow = [&](int rowIndex, bool ble, bool hasSignal, const char* name,
                       int rssi) {
    const int ry = recent.y + (14 + rowIndex * 20) * u;
    const std::uint16_t color = ble ? theme.amber : theme.ink;
    if (ble) drawBleIcon(canvas, recent.x + 6 * u, ry + 1 * u, u, color);
    else drawWifiIcon(canvas, recent.x + 6 * u, ry + 1 * u, u, color);
    char line[64];
    if (hasSignal && name != nullptr && name[0] != '\0') {
      std::snprintf(line, sizeof(line), "%s", name);
      const Rect nameRect{recent.x + 20 * u, ry, recent.w - 20 * u - 50 * u, 11 * u};
      canvas.tiny(nameRect, line, theme.ink, theme.card, u);
      std::snprintf(line, sizeof(line), "%d dBm", rssi);
      canvas.tinyRight({recent.x + 4 * u, ry, recent.w - 8 * u, 11 * u}, line,
                       ble ? theme.amber : theme.muted, theme.card, u);
    } else {
      std::snprintf(line, sizeof(line), "No %s observations yet",
                    ble ? "BLE" : "Wi-Fi");
      canvas.tiny({recent.x + 20 * u, ry, recent.w - 24 * u, 11 * u}, line,
                  theme.muted, theme.card, u);
    }
    if (rowIndex == 0) {
      canvas.fill({recent.x + 5 * u, recent.y + 34 * u, recent.w - 10 * u, 1},
                  theme.divider);
    }
  };
  recentRow(0, false, snapshot.hasWifiSignal, snapshot.latestWifi,
            snapshot.wifiRssi);
  recentRow(1, true, snapshot.hasBleSignal, snapshot.latestBle,
            snapshot.bleRssi);
  y += recentH + 6 * u;

  scrollbar(canvas, area, kOverviewHeight * u, scroll, u, theme);
  canvas.clearClip();
  (void)y;
}

void drawMapPage(Canvas& canvas, const ScreenLayout& layout,
                 const Snapshot& snapshot, const UiState& ui,
                 const Theme& theme, bool fullRedraw) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const Rect scrollArea = layout.mapScrollArea();
  canvas.clip(area);
  if (fullRedraw) canvas.fill(area, theme.bg);

  // Fixed heading and filter chips above the scrolling map/details.
  const Rect heading = layout.mapHeading();
  canvas.tiny({heading.x, heading.y, heading.w, heading.h}, "Live survey map",
              theme.heading, theme.bg, 2 * u);
  constexpr const char* chipLabels[] = {"All", "Wi-Fi", "BLE", "Open"};
  for (int i = 0; i < 4; ++i) {
    const Rect chipRect = inset(layout.mapFilterChip(i), 1 * u);
    chip(canvas, chipRect, chipLabels[i], theme, ui.mapFilter == i, u);
  }

  const int scroll = ui.scroll[static_cast<int>(Page::Map)];
  canvas.clip(scrollArea);
  if (fullRedraw) canvas.fill(scrollArea, theme.bg);
  const Rect mapBox = layout.mapBox(ui);  // y = scrollArea.y - scroll
  drawMapIllustration(canvas, mapBox, snapshot, ui, theme, ui.mapZoom, true,
                      layout);
  int y = mapBox.y + mapBox.h + 4 * u;

  // Marker legend and no-fix state.
  const int legendH = 16 * u;
  const int ly = y;
  int lx = area.x + 2 * u;
  auto legend = [&](const char* label, std::uint16_t color) {
    canvas.fill({lx, ly + 5 * u, 5 * u, 5 * u}, color);
    lx += 7 * u;
    const int w = strLen(label) * 6 * u;
    canvas.tiny({lx, ly, w, legendH}, label, theme.muted, theme.bg, u);
    lx += w + 7 * u;
  };
  legend("Wi-Fi", theme.mapWifi);
  legend("BLE", theme.mapBle);
  legend("Open", theme.mapOpen);
  canvas.tinyRight({area.x, ly, area.w - 2 * u, legendH}, "NO FIX",
                   theme.amber, theme.bg, u);
  y += legendH + 4 * u;

  // GNSS telemetry cards. No receiver is present, so values are N/A.
  const int gap = 4 * u;
  const int cardW = (area.w - gap * 2) / 3;
  const int statH = 38 * u;
  constexpr const char* statLabels[] = {"Satellites", "HDOP", "Speed"};
  for (int i = 0; i < 3; ++i) {
    const Rect card{area.x + i * (cardW + gap), y, cardW, statH};
    panel(canvas, card, theme, theme.card, theme.outline);
    canvas.tiny({card.x + 4 * u, card.y + 3 * u, card.w - 8 * u, 9 * u},
                statLabels[i], theme.muted, theme.card, u);
    canvas.tiny({card.x + 4 * u, card.y + 14 * u, card.w - 8 * u, 16 * u},
                "N/A", theme.muted, theme.card, 2 * u);
  }
  y += statH + gap;

  const int detailsH = 64 * u;
  const Rect details{area.x, y, area.w, detailsH};
  panel(canvas, details, theme, theme.card, theme.outline);
  canvas.tiny({details.x + 5 * u, details.y + 3 * u, details.w - 10 * u, 9 * u},
              "LOCATION & LAYERS", theme.muted, theme.card, u);
  const char* lines[] = {
      "GNSS receiver   Not detected",
      "Survey route    Unavailable (no fix)",
      "Basemap         Not installed",
      "OSM tiles       Unavailable"};
  for (int i = 0; i < 4; ++i) {
    canvas.tiny({details.x + 5 * u, details.y + (14 + i * 11) * u,
                 details.w - 10 * u, 10 * u},
                lines[i], i == 0 ? theme.ink : theme.muted, theme.card, u,
                false, 5);
  }
  y += detailsH;
  (void)y;

  scrollbar(canvas, scrollArea, kMapHeight * u, scroll, u, theme);
  canvas.clearClip();
}

void drawDevicesPage(Canvas& canvas, const ScreenLayout& layout,
                     const Snapshot& snapshot, const Theme& theme,
                     bool fullRedraw) {
  const int u = layout.unit;
  const Rect area = layout.content;
  canvas.clip(area);
  if (fullRedraw) canvas.fill(area, theme.bg);

  const Rect heading = layout.deviceHeading();
  canvas.tiny({heading.x, heading.y, heading.w, heading.h}, "Devices",
              theme.heading, theme.bg, 2 * u);

  // Compact search field affordance.
  const Rect searchRow = layout.deviceSearchRow();
  const Rect searchField{searchRow.x, searchRow.y + 1 * u, searchRow.w,
                         searchRow.h - 2 * u};
  panel(canvas, searchField, theme, theme.card, theme.outline);
  canvas.border({searchField.x + 6 * u, searchField.y + 5 * u, 5 * u, 5 * u},
                theme.muted);
  canvas.fill({searchField.x + 10 * u, searchField.y + 10 * u, 3 * u, 1 * u},
              theme.muted);
  canvas.fill({searchField.x + 11 * u, searchField.y + 11 * u, 2 * u, 1 * u},
              theme.muted);
  canvas.tiny({searchField.x + 17 * u, searchField.y, searchField.w - 20 * u,
               searchField.h},
              "Search devices...", theme.muted, theme.card, u);

  // All / Wi-Fi / BLE filter chips with real counts.
  const unsigned total = snapshot.wifiRecords + snapshot.bleRecords;
  char labels[3][20];
  std::snprintf(labels[0], sizeof(labels[0]), "All %u", total);
  std::snprintf(labels[1], sizeof(labels[1]), "Wi-Fi %u", snapshot.wifiRecords);
  std::snprintf(labels[2], sizeof(labels[2]), "BLE %u", snapshot.bleRecords);
  for (int i = 0; i < 3; ++i) {
    const Rect chipRect = inset(layout.deviceFilterChip(i), 1 * u);
    chip(canvas, chipRect, labels[i], theme, snapshot.deviceFilter == i, u);
  }

  // Paged discovery rows (short two-line rows, sorted by the runtime).
  const Rect listArea = layout.deviceListArea();
  canvas.clip(listArea);
  canvas.fill(listArea, theme.bg);
  const int visible = layout.deviceVisibleRows();
  const unsigned remaining =
      snapshot.deviceRecords > snapshot.deviceOffset
          ? snapshot.deviceRecords - snapshot.deviceOffset
          : 0;
  int drawn = 0;
  for (int i = 0; i < visible; ++i) {
    if (static_cast<unsigned>(i) >= remaining) continue;
    const Snapshot::DeviceItem& item = snapshot.deviceItems[i];
    if (item.name[0] == '\0') continue;
    ++drawn;
    const Rect row = layout.deviceListRow(i);
    // Borderless row with a thin divider.
    canvas.fill({row.x, row.y + row.h - 1 * u, row.w, 1}, theme.divider);
    const std::uint16_t iconColor = theme.ink;
    if (item.ble) drawBleIcon(canvas, row.x + 2 * u, row.y + 8 * u, u, iconColor);
    else drawWifiIcon(canvas, row.x + 2 * u, row.y + 9 * u, u, iconColor);

    const int textX = row.x + 16 * u;
    const int rightReserve = 58 * u;
    const int nameW = std::max(24 * u, row.w - 16 * u - rightReserve);
    canvas.text({textX, row.y + 3 * u, nameW, 11 * u}, item.name,
                item.hidden ? theme.muted : theme.ink, theme.bg, u);
    char meta[48];
    if (item.ble) {
      std::snprintf(meta, sizeof(meta), "BLE / advertising");
    } else {
      std::snprintf(meta, sizeof(meta), "2.4 GHz / CH %u / %s", item.channel,
                    item.open ? "Open" : "Secured");
    }
    canvas.tiny({textX, row.y + 15 * u, nameW, 10 * u}, meta, theme.muted,
                theme.bg, u);

    char rssi[16];
    std::snprintf(rssi, sizeof(rssi), "%d dBm", item.rssi);
    canvas.tinyRight({row.x + row.w - 54 * u, row.y + 3 * u, 52 * u, 10 * u},
                     rssi, theme.ink, theme.bg, u);
    const Rect track{row.x + row.w - 48 * u, row.y + 17 * u, 44 * u, 4 * u};
    canvas.fill(track, theme.barTrack);
    const int len = signalLength(item.rssi, track.w);
    if (len > 0) {
      canvas.fill({track.x, track.y, len, track.h}, signalColor(item.rssi, theme));
    }
  }
  if (drawn == 0) {
    const bool anyKnown = total > 0;
    canvas.tiny({listArea.x, listArea.y + listArea.h / 2 - 14 * u, listArea.w,
                 11 * u},
                anyKnown ? "No matching devices" : "No devices yet",
                theme.muted, theme.bg, u, true);
    canvas.tiny({listArea.x, listArea.y + listArea.h / 2 + 1 * u, listArea.w,
                 11 * u},
                anyKnown ? "Adjust the filter above"
                         : "Waiting for passive discoveries",
                theme.muted, theme.bg, u, true);
  }
  canvas.clearClip();

  // Paging bar above the fixed footer.
  const Rect bar = layout.deviceButtonBar();
  const Rect prev = layout.devicePrevButton();
  const Rect next = layout.deviceNextButton();
  const bool canPrev = snapshot.deviceOffset > 0;
  const bool canNext =
      snapshot.deviceRecords >
      snapshot.deviceOffset + static_cast<unsigned>(visible);
  buttonTiny(canvas, inset(prev, 1 * u), "< Prev", theme, false, canPrev, u);
  buttonTiny(canvas, inset(next, 1 * u), "Next >", theme, false, canNext, u);
  char range[32];
  if (snapshot.deviceRecords == 0) {
    std::snprintf(range, sizeof(range), "0 / 0");
  } else {
    const unsigned first = snapshot.deviceOffset + 1;
    const unsigned last = std::min<unsigned>(
        snapshot.deviceRecords,
        snapshot.deviceOffset + static_cast<unsigned>(visible));
    std::snprintf(range, sizeof(range), "%u-%u / %u", first, last,
                  snapshot.deviceRecords);
  }
  const Rect rangeRect{bar.x + bar.w * 28 / 100, bar.y, bar.w * 44 / 100, bar.h};
  canvas.tiny(rangeRect, range, theme.muted, theme.bg, u, true);
}

void drawLogsPage(Canvas& canvas, const ScreenLayout& layout,
                  const Snapshot& snapshot, const UiState& ui,
                  const Theme& theme, bool fullRedraw) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int scroll = ui.scroll[static_cast<int>(Page::Logs)];
  int y = area.y - scroll;
  canvas.clip(area);
  if (fullRedraw) canvas.fill(area, theme.bg);

  canvas.tiny({area.x, y, area.w, 20 * u}, "Logs", theme.heading, theme.bg,
              2 * u);
  y += 20 * u;

  // Purple MicroSD storage card. Capacity is not exposed by the SD driver, so
  // it is reported as unavailable instead of inventing GB figures.
  const int cardH = 46 * u;
  const Rect storage{area.x, y, area.w, cardH};
  canvas.fill(storage, theme.brand);
  canvas.border(storage, theme.brand);
  drawDocIcon(canvas, {storage.x + 7 * u, storage.y + 10 * u, 18 * u, 25 * u},
              theme.amber);
  canvas.text({storage.x + 31 * u, storage.y + 6 * u, storage.w - 38 * u, 10 * u},
              "MicroSD storage", theme.onBrand, theme.brand, u);
  canvas.tiny({storage.x + 31 * u, storage.y + 19 * u, storage.w - 38 * u, 10 * u},
              snapshot.sdUp ? "SD mounted / capacity N/A" : "No MicroSD detected",
              snapshot.sdUp ? theme.onBrand : theme.footerInk, theme.brand, u);
  const Rect track{storage.x + 31 * u, storage.y + 33 * u, storage.w - 39 * u,
                   4 * u};
  canvas.fill(track, theme.trackOnBrand);
  y += cardH + 4 * u;

  auto section = [&](const char* label) {
    canvas.text({area.x + 2 * u, y, area.w - 4 * u, 14 * u}, label, theme.ink,
                theme.bg, u);
    y += 14 * u;
  };

  // Current session.
  section("Current session");
  const int sessionH = 40 * u;
  const Rect current{area.x, y, area.w, sessionH};
  panel(canvas, current, theme, theme.card, theme.outline);
  drawDocIcon(canvas, {current.x + 7 * u, current.y + 10 * u, 15 * u, 21 * u},
              theme.amber);
  canvas.text({current.x + 29 * u, current.y + 7 * u, current.w - 35 * u, 10 * u},
              "boot-session", theme.ink, theme.card, u);
  char line[64];
  char countText[24];
  formatNumber(snapshot.wifi + snapshot.ble, countText, sizeof(countText));
  std::snprintf(line, sizeof(line), "%s / %s devices",
                snapshot.sdUp ? "Writing" : "Not writing", countText);
  canvas.tiny({current.x + 29 * u, current.y + 22 * u, current.w - 35 * u, 10 * u},
              line, snapshot.sdUp ? theme.leaf : theme.muted, theme.card, u);
  y += sessionH + 4 * u;

  // Previous sessions: the firmware keeps one active session and does not
  // enumerate archived files, so no fake filenames are listed.
  section("Previous sessions");
  const int prevH = 32 * u;
  const Rect previous{area.x, y, area.w, prevH};
  panel(canvas, previous, theme, theme.card, theme.outline);
  drawDocIcon(canvas, {previous.x + 8 * u, previous.y + 7 * u, 13 * u, 18 * u},
              theme.amber);
  canvas.text({previous.x + 28 * u, previous.y + 5 * u, previous.w - 34 * u, 10 * u},
              "No session history", theme.ink, theme.card, u);
  canvas.tiny({previous.x + 28 * u, previous.y + 17 * u, previous.w - 34 * u,
               9 * u},
              "Single active session only", theme.muted, theme.card, u);
  y += prevH + 4 * u;

  // Export formats. Only WiGLE CSV is implemented by the firmware.
  section("Export formats");
  const Rect formatRow{area.x, y, area.w, 22 * u};
  const int gap = 4 * u;
  const int pillW = (formatRow.w - gap * 2) / 3;
  const Rect exportRect = logsExportButton(layout, ui);
  const char* pills[] = {"WiGLE CSV", "GeoJSON", "GPX / KML"};
  for (int i = 0; i < 3; ++i) {
    const Rect pill{formatRow.x + i * (pillW + gap), formatRow.y, pillW,
                    formatRow.h};
    std::uint16_t fill = i == 0 && snapshot.sdUp ? theme.brand : theme.card;
    std::uint16_t fg = i == 0 && snapshot.sdUp ? theme.onBrand : theme.muted;
    std::uint16_t border = i == 0 && snapshot.sdUp ? theme.brand : theme.divider;
    canvas.fill(pill, fill);
    canvas.border(pill, border);
    canvas.tiny(pill, pills[i], fg, fill, u, true);
  }
  (void)exportRect;
  y += formatRow.h + 4 * u;

  // Upload queue (external uploads are not implemented and stay disabled).
  const int uploadH = 34 * u;
  const Rect upload{area.x, y, area.w, uploadH};
  panel(canvas, upload, theme, theme.card, theme.outline);
  canvas.tiny({upload.x + 5 * u, upload.y + 4 * u, upload.w - 10 * u, 10 * u},
              "Upload queue: 0 pending / 0 failed", theme.ink, theme.card, u);
  canvas.tiny({upload.x + 5 * u, upload.y + 16 * u, upload.w - 10 * u, 10 * u},
              "External uploads disabled", theme.muted, theme.card, u);
  y += uploadH + 4 * u;

  // Real session diagnostics for the current boot.
  const int diagH = 32 * u;
  const Rect diag{area.x, y, area.w, diagH};
  panel(canvas, diag, theme, theme.card, theme.outline);
  std::snprintf(line, sizeof(line), "Wi-Fi %lu  BLE %lu  Open %lu",
                static_cast<unsigned long>(snapshot.wifiRecords),
                static_cast<unsigned long>(snapshot.bleRecords),
                static_cast<unsigned long>(snapshot.wifiOpenRecords));
  canvas.tiny({diag.x + 5 * u, diag.y + 4 * u, diag.w - 10 * u, 10 * u}, line,
              theme.ink, theme.card, u);
  std::snprintf(line, sizeof(line), "Dropped %lu  Heap %lu  Stack %lu",
                static_cast<unsigned long>(snapshot.drops),
                static_cast<unsigned long>(snapshot.heap),
                static_cast<unsigned long>(snapshot.stack));
  canvas.tiny({diag.x + 5 * u, diag.y + 16 * u, diag.w - 10 * u, 10 * u}, line,
              theme.muted, theme.card, u);
  y += diagH + 4 * u;

  scrollbar(canvas, area, kLogsHeight * u, scroll, u, theme);
  canvas.clearClip();
  (void)y;
}


void drawSettingsPage(Canvas& canvas, const ScreenLayout& layout,
                      const Snapshot& snapshot, const UiState& ui,
                      const Theme& theme, bool fullRedraw) {
  const int u = layout.unit;
  const Rect scrollArea = layout.settingsScrollArea();
  canvas.clip(scrollArea);
  if (fullRedraw) canvas.fill(scrollArea, theme.bg);

  SettingsRow rows[kMaxSettingsRows];
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  const int scroll = ui.scroll[static_cast<int>(Page::Settings)];
  const int areaBottom = scrollArea.y + scrollArea.h;
  const int pending = settingsPendingChanges(snapshot, ui);
  const bool allOpen = std::all_of(ui.settingsOpen,
                                   ui.settingsOpen + kSettingsCategoryCount,
                                   [](bool open) { return open; });

  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    const SettingsRow& row = rows[i];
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

  scrollbar(canvas, scrollArea, settingsTotalHeight(layout, ui, snapshot), scroll,
            u, theme);
  canvas.clearClip();
}

void drawGoodKarmaPage(Canvas& canvas, const ScreenLayout& layout,
                       const Snapshot& snapshot, const Theme& theme,
                       bool fullRedraw) {
  const int u = layout.unit;
  canvas.clip(layout.content);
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
  const int u = layout.unit;
  const Rect area = layout.content;
  canvas.clip(area);
  if (fullRedraw) canvas.fill(area, theme.bg);

  // Header
  canvas.fill({0, 0, layout.width, layout.status.y + layout.status.h}, theme.bg);
  canvas.text({8 * u, 6 * u, layout.width - 16 * u, 12 * u},
              "GNSS / GPS", theme.heading, theme.bg, u, true);
  canvas.fill({0, layout.status.y + layout.status.h - 1,
               layout.width, 1}, theme.divider);

  // GPS status card
  const Rect card = {area.x, area.y + 20 * u, area.w, 110 * u};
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
  const Rect statusRow = {area.x, card.y + card.h + 8 * u, area.w, 24 * u};
  panel(canvas, statusRow, theme, theme.card, theme.outline);
  canvas.tiny({statusRow.x + 8 * u, statusRow.y + 6 * u, statusRow.w - 16 * u, lineH},
              snapshot.gpsEnabled ? "RECEIVER: ONLINE" : "RECEIVER: OFFLINE",
              snapshot.gpsEnabled ? theme.leaf : theme.muted,
              theme.card, u);

  // Footer hint
  const Rect footerHint = {area.x, area.y + area.h - 20 * u, area.w, 16 * u};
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

}  // namespace

Rect logsExportButton(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int scroll = ui.scroll[static_cast<int>(Page::Logs)];
  const int gap = 4 * u;
  const int y = area.y - scroll + (20 + 46 + 4 + 14 + 40 + 4 + 14 + 32 + 4 + 14) * u;
  const int w = (area.w - gap * 2) / 3;
  return {area.x, y, w, 22 * u};
}

Rect settingsApplyButton(const ScreenLayout& layout, const UiState& ui,
                         const Snapshot& snapshot) {
  SettingsRow rows[kMaxSettingsRows];
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    if (rows[i].kind == kRowApply) return rows[i].rect;
  }
  return {0, 0, 0, 0};
}

Rect settingsDiscardButton(const ScreenLayout& layout, const UiState& ui,
                           const Snapshot& snapshot) {
  SettingsRow rows[kMaxSettingsRows];
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    if (rows[i].kind == kRowDiscard) return rows[i].rect;
  }
  return {0, 0, 0, 0};
}

Rect settingsExpandAllButton(const ScreenLayout& layout, const UiState& ui,
                             const Snapshot& snapshot) {
  SettingsRow rows[kMaxSettingsRows];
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
  if (fullRedraw) {
    canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
    drawHeader(canvas, layout, snapshot, theme);
    drawFooter(canvas, layout, ui.page, theme);
  }
  switch (ui.page) {
    case Page::Overview: drawOverview(canvas, layout, snapshot, ui, theme, fullRedraw); break;
    case Page::Map: drawMapPage(canvas, layout, snapshot, ui, theme, fullRedraw); break;
    case Page::Devices: drawDevicesPage(canvas, layout, snapshot, theme, fullRedraw); break;
    case Page::Logs: drawLogsPage(canvas, layout, snapshot, ui, theme, fullRedraw); break;
    case Page::Settings:
      drawSettingsPage(canvas, layout, snapshot, ui, theme, fullRedraw);
      break;
    case Page::GoodKarma: drawGoodKarmaPage(canvas, layout, snapshot, theme, fullRedraw); break;
    case Page::CollectionsEap: break;
    case Page::Gps: drawGpsPage(canvas, layout, snapshot, theme, fullRedraw); break;
  }
  return canvas.error();
}

int drawSplash(bsp::Display& display) { return drawSplashScreen(display); }

Action actionAt(const ScreenLayout& layout, const UiState& ui,
                const Snapshot& snapshot, int x, int y) {
  if (layout.width < 240 || layout.height < 240) return Action::None;
  if (ui.confirmRestart) {
    if (layout.confirmButton(true).contains(x, y)) return Action::ConfirmRestart;
    if (layout.confirmButton(false).contains(x, y)) return Action::CancelRestart;
    return Action::None;
  }
  constexpr Action tabs[] = {Action::TabOverview, Action::TabMap,
                             Action::TabDevices, Action::TabLogs,
                             Action::TabSettings, Action::TabGps};
  for (int i = 0; i < 6; ++i) {
    if (layout.tab(i).contains(x, y)) return tabs[i];
  }
  const int u = layout.unit;
  switch (ui.page) {
    case Page::Overview: {
      const int btnH = 34 * u;
      const int gap = 4 * u;
      const int btnW = (layout.content.w - gap * 5) / 6;
      const int btnY = layout.content.y + 22 * u; // below heading
      for (int i = 0; i < 6; ++i) {
        const Rect btn{layout.content.x + i * (btnW + gap), btnY, btnW, btnH};
        if (btn.contains(x, y)) {
          switch (i) {
            case 0: return Action::OverviewWifi;
            case 1: return Action::OverviewEdroneHome;
            case 2: return Action::OverviewBle;
            case 3: return Action::OverviewGameTime;
            case 4: return Action::ToggleWardrive;
            case 5: return Action::ToggleLoRa;
          }
        }
      }
      break;
    }
    case Page::Map: {
      constexpr Action filters[] = {Action::MapFilterAll, Action::MapFilterWifi,
                                    Action::MapFilterBle, Action::MapFilterOpen};
      for (int i = 0; i < 4; ++i) {
        if (layout.mapFilterChip(i).contains(x, y)) return filters[i];
      }
      const Rect scrollArea = layout.mapScrollArea();
      if (scrollArea.contains(x, y) && layout.mapBox(ui).contains(x, y)) {
        const Rect zoomIn = layout.mapZoomButton(ui, true);
        const Rect zoomOut = layout.mapZoomButton(ui, false);
        if (zoomIn.contains(x, y) && ui.mapZoom < 3) return Action::MapZoomIn;
        if (zoomOut.contains(x, y) && ui.mapZoom > 1) return Action::MapZoomOut;
      }
      break;
    }
    case Page::Devices: {
      constexpr Action filters[] = {Action::DeviceFilterAll,
                                    Action::DeviceFilterWifi,
                                    Action::DeviceFilterBle};
      for (int i = 0; i < 3; ++i) {
        if (layout.deviceFilterChip(i).contains(x, y)) return filters[i];
      }
      if (layout.deviceListArea().contains(x, y)) {
        const int row = layout.deviceRowAt(y);
        const int visible = layout.deviceVisibleRows();
        const unsigned remaining =
            snapshot.deviceRecords > snapshot.deviceOffset
                ? snapshot.deviceRecords - snapshot.deviceOffset
                : 0;
        if (row >= 0 && row < visible &&
            static_cast<unsigned>(row) < remaining &&
            snapshot.deviceItems[row].name[0] != '\0' &&
            layout.deviceListRow(row).contains(x, y)) {
          return Action::DeviceRow;
        }
      }
      const bool canPrev = snapshot.deviceOffset > 0;
      const bool canNext =
          snapshot.deviceRecords >
          snapshot.deviceOffset + static_cast<unsigned>(layout.deviceVisibleRows());
      if (canPrev && layout.devicePrevButton().contains(x, y))
        return Action::DevicePrevious;
      if (canNext && layout.deviceNextButton().contains(x, y))
        return Action::DeviceNext;
      break;
    }
    case Page::Logs: {
      if (snapshot.sdUp && layout.content.contains(x, y) &&
          logsExportButton(layout, ui).contains(x, y)) {
        return Action::Export;
      }
      break;
    }
    case Page::Settings: {
      const Rect scrollArea = layout.settingsScrollArea();
      if (!scrollArea.contains(x, y)) break;
      SettingsRow rows[kMaxSettingsRows];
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
              if (themeButtonRect(row, false, u).contains(x, y))
                return Action::ThemeLight;
              if (themeButtonRect(row, true, u).contains(x, y))
                return Action::ThemeDark;
            } else if (row.action != Action::None) {
              return row.action;
            }
            break;
          }
          case kRowApiHeader: return Action::SettingsApiToggle;
          case kRowApiField:
            if (row.index % kApiRowIndexBase == 2 &&
                apiRevealRect(row, u).contains(x, y)) {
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
      break;
  }
  return Action::None;
}

int settingsCategoryAt(const ScreenLayout& layout, const UiState& ui,
                       const Snapshot& snapshot, int y) {
  const Rect scrollArea = layout.settingsScrollArea();
  if (y < scrollArea.y || y >= scrollArea.y + scrollArea.h) return -1;
  SettingsRow rows[kMaxSettingsRows];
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
  SettingsRow rows[kMaxSettingsRows];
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
  SettingsRow rows[kMaxSettingsRows];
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
  int viewportHeight = 0;
  switch (ui.page) {
    case Page::Overview:
      contentHeight = kOverviewHeight * u;
      viewportHeight = layout.content.h;
      break;
    case Page::Map:
      contentHeight = kMapHeight * u;
      viewportHeight = layout.mapScrollArea().h;
      break;
    case Page::Logs:
      contentHeight = kLogsHeight * u;
      viewportHeight = layout.content.h;
      break;
    case Page::Settings:
      contentHeight = settingsTotalHeight(layout, ui, snapshot);
      viewportHeight = layout.settingsScrollArea().h;
      break;
    case Page::Devices:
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
