#include "ui/app_screen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "bsp/color.hpp"
#include "bsp/display.hpp"
#include "ui/brand_assets.hpp"

namespace figlicious::ui {
namespace {

constexpr std::uint16_t rgb565(unsigned r, unsigned g, unsigned b) {
  return static_cast<std::uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
constexpr std::uint16_t kBackground = rgb565(0xFA, 0xF5, 0xEE);
constexpr std::uint16_t kSurface = rgb565(0x4A, 0x15, 0x4B);
constexpr std::uint16_t kBorder = rgb565(0xE6, 0xDE, 0xC8);
constexpr std::uint16_t kAccent = rgb565(0xE0, 0x7A, 0x22);
constexpr std::uint16_t kMuted = rgb565(0x6E, 0x47, 0x6E);
constexpr std::uint16_t kInk = rgb565(0x24, 0x0A, 0x24);

class Canvas {
 public:
  explicit Canvas(bsp::Display& display) : display_(display) {}

  void fill(Rect r, std::uint16_t color) {
    if (error_ == ESP_OK) error_ = display_.fillRect(r.x, r.y, r.w, r.h, color);
  }
  void border(Rect r, std::uint16_t color) {
    if (error_ == ESP_OK) error_ = display_.drawRect(r.x, r.y, r.w, r.h, color);
  }
  void bitmap(int x, int y, int w, int h, const std::uint16_t* pixels, int scale) {
    if (error_ == ESP_OK) error_ = display_.drawBitmap(x, y, w, h, pixels, scale);
  }
  void text(Rect r, const char* value, std::uint16_t fg, std::uint16_t bg,
            int scale = 1, bool centered = false) {
    if (error_ != ESP_OK || r.w < 8 * scale || r.h < 8 * scale) return;
    char clipped[80];
    const auto length = std::min<std::size_t>(
        std::strlen(value), std::min<std::size_t>(sizeof(clipped) - 1, r.w / (8 * scale)));
    std::memcpy(clipped, value, length);
    clipped[length] = '\0';
    const int x = centered ? r.x + (r.w - static_cast<int>(length) * 8 * scale) / 2 : r.x;
    const int y = r.y + (r.h - 8 * scale) / 2;
    error_ = display_.drawText(x, y, clipped, fg, bg, static_cast<std::uint8_t>(scale));
  }
  int error() const { return error_; }

 private:
  bsp::Display& display_;
  esp_err_t error_{ESP_OK};
};

Rect inset(Rect r, int amount) {
  return {r.x + amount, r.y + amount, r.w - 2 * amount, r.h - 2 * amount};
}

void card(Canvas& canvas, Rect row, int unit, const char* label,
          const char* value, bool button = false) {
  const Rect box = inset(row, 2 * unit);
  canvas.fill(box, kSurface);
  canvas.border(box, button ? kAccent : kBorder);
  const Rect inner = inset(box, 5 * unit);
  const int leftWidth = inner.w * 45 / 100;
  canvas.text({inner.x, inner.y, leftWidth, inner.h}, label,
              kAccent, kSurface, unit);
  canvas.text({inner.x + leftWidth, inner.y, inner.w - leftWidth, inner.h},
              value, kBackground, kSurface, unit);
}

void wifiItem(Canvas& canvas, Rect row, int unit, const Snapshot::WifiItem& item) {
  const Rect box = inset(row, 2 * unit);
  canvas.fill(box, kSurface);
  canvas.border(box, kBorder);
  const int iconWidth = 32 * unit;
  const Rect inner = inset(box, 4 * unit);
  const int textWidth = inner.w - iconWidth;
  const char* name = item.ssid[0] ? item.ssid : "NO DEVICE";
  canvas.text({inner.x, inner.y, textWidth, inner.h / 2}, name,
              item.hidden ? kMuted : kBackground, kSurface, unit);
  canvas.text({inner.x, inner.y + inner.h / 2, textWidth, inner.h - inner.h / 2},
              item.bssid, item.hidden ? kMuted : kBackground, kSurface, unit);
  if (item.bssid[0])
    canvas.text({inner.x + textWidth, inner.y, iconWidth, inner.h},
                item.hidden ? "[X]" : "[O]", item.hidden ? kMuted : kAccent,
                kSurface, unit, true);
}

constexpr int kRadarSize = 96;
std::uint16_t radarPixels[kRadarSize * kRadarSize];

void radarLine(int dx, int dy, int length, std::uint16_t color) {
  constexpr int center = kRadarSize / 2;
  for (int i = 0; i <= length; ++i) {
    const int x = center + dx * i / 32;
    const int y = center + dy * i / 32;
    radarPixels[y * kRadarSize + x] = color;
    radarPixels[y * kRadarSize + x + 1] = color;
  }
}

void drawTracker(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot) {
  constexpr int center = kRadarSize / 2;
  for (int y = 0; y < kRadarSize; ++y) {
    for (int x = 0; x < kRadarSize; ++x) {
      const int dx = x - center, dy = y - center;
      const int distanceSquared = dx * dx + dy * dy;
      const bool grid = (distanceSquared >= 2200 && distanceSquared <= 2300) ||
                        (distanceSquared >= 535 && distanceSquared <= 615) ||
                        ((dx == 0 || dy == 0) && distanceSquared <= 2209);
      radarPixels[y * kRadarSize + x] = grid ? kMuted : kSurface;
    }
  }
  if (snapshot.hasWifiSignal)
    radarLine(-23, -23, signalLength(snapshot.wifiRssi, 44), kAccent);
  if (snapshot.hasBleSignal)
    radarLine(23, -23, signalLength(snapshot.bleRssi, 44), kBackground);
  const int unit = layout.unit;
  canvas.text({layout.content.x, layout.content.y, layout.content.w, 16 * unit},
              "NO REAL DIRECTION", kInk, kBackground, unit);
  canvas.bitmap(layout.content.x, layout.content.y + 18 * unit,
                kRadarSize, kRadarSize, radarPixels, unit);
  const int x = layout.content.x + (kRadarSize + 6) * unit;
  const int y = layout.content.y + 18 * unit;
  const int width = layout.content.x + layout.content.w - x;
  canvas.fill({x, y, width, kRadarSize * unit}, kBackground);
  canvas.text({x, y, width, 16 * unit}, "WIFI LAST", kInk, kBackground, unit);
  char value[24];
  if (snapshot.hasWifiSignal)
    std::snprintf(value, sizeof(value), "%d dBm", snapshot.wifiRssi);
  else
    std::snprintf(value, sizeof(value), "NO SIGNAL");
  canvas.text({x, y + 16 * unit, width, 16 * unit}, value, kMuted, kBackground, unit);
  canvas.text({x, y + 40 * unit, width, 16 * unit}, "BLE LAST", kInk, kBackground, unit);
  if (snapshot.hasBleSignal)
    std::snprintf(value, sizeof(value), "%d dBm", snapshot.bleRssi);
  else
    std::snprintf(value, sizeof(value), "NO SIGNAL");
  canvas.text({x, y + 56 * unit, width, 16 * unit}, value, kMuted, kBackground, unit);
}

}  // namespace

int drawAppScreen(bsp::Display& display, const Snapshot& snapshot, Page page,
                  bool fullRedraw) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  if (fullRedraw) canvas.fill({0, 0, layout.width, layout.height}, kBackground);
  if (layout.width < 240 || layout.height < 240) {
    canvas.text({0, 0, layout.width, layout.height}, "DISPLAY TOO SMALL",
                kInk, kBackground);
    return canvas.error();
  }

  if (fullRedraw) {
    canvas.fill(layout.header, kBackground);
    canvas.fill({0, layout.header.h - 2 * layout.unit, layout.width, 2 * layout.unit}, kAccent);
    canvas.bitmap((layout.width - brand::kBannerWidth * layout.unit) / 2,
                  layout.unit, brand::kBannerWidth, brand::kBannerHeight,
                  brand::kBanner, layout.unit);

    constexpr const char* labels[] = {"HOME", "WIFI", "BLE", "SET", "TRACK"};
    const int active = page == Page::GoodKarma ? 1 : static_cast<int>(page);
    for (int i = 0; i < 5; ++i) {
      const Rect tab = inset(layout.tab(i), layout.unit);
      const auto bg = i == active ? kSurface : kBackground;
      canvas.fill(tab, bg);
      canvas.text(tab, labels[i], i == active ? kBackground : kInk, bg,
                  layout.unit, true);
    }
  }

  char value[80];
  if (page == Page::Tracker) {
    drawTracker(canvas, layout, snapshot);
  } else if (page == Page::Home) {
    std::snprintf(value, sizeof(value), "%lu APs", static_cast<unsigned long>(snapshot.wifi));
    card(canvas, layout.row(0, 4), layout.unit, "WIFI", value);
    std::snprintf(value, sizeof(value), "%lu devices", static_cast<unsigned long>(snapshot.ble));
    card(canvas, layout.row(1, 4), layout.unit, "BLE", value);
    std::snprintf(value, sizeof(value), "%lu signals", static_cast<unsigned long>(snapshot.rid));
    card(canvas, layout.row(2, 4), layout.unit, "REMOTE ID", value);
    card(canvas, layout.row(3, 4), layout.unit, "GNSS", "UNAVAILABLE");
  } else if (page == Page::Wifi) {
    std::snprintf(value, sizeof(value), "%s %u",
                  !snapshot.wifiEnabled ? "OFF" :
                  snapshot.wifiUp ? "SCANNING" : "UNAVAILABLE", snapshot.wifiRecords);
    card(canvas, layout.row(0, 4), layout.unit, "WIFI", value);
    wifiItem(canvas, layout.row(1, 4), layout.unit, snapshot.wifiItems[0]);
    wifiItem(canvas, layout.row(2, 4), layout.unit, snapshot.wifiItems[1]);
    constexpr const char* buttons[] = {"<", ">", "KARMA"};
    for (int i = 0; i < 3; ++i) {
      const Rect box = inset(layout.wifiButton(i), 2 * layout.unit);
      canvas.fill(box, kSurface);
      canvas.border(box, kAccent);
      canvas.text(box, buttons[i], kBackground, kSurface, layout.unit, true);
    }
  } else if (page == Page::Ble) {
    card(canvas, layout.row(0, 4), layout.unit, "RADIO",
         !snapshot.bleEnabled ? "OFF" : snapshot.bleUp ? "SCANNING" : "UNAVAILABLE");
    std::snprintf(value, sizeof(value), "%lu",
                  static_cast<unsigned long>(snapshot.ble));
    card(canvas, layout.row(1, 4), layout.unit, "UNIQUE", value);
    const char* latest = snapshot.latestBle;
    card(canvas, layout.row(2, 4), layout.unit, "LATEST", latest[0] ? latest : "NONE");
    card(canvas, layout.row(3, 4), layout.unit, "MODE",
         snapshot.activeScan ? "ACTIVE TX" : "PASSIVE");
  } else if (page == Page::GoodKarma) {
    card(canvas, layout.row(0, 4), layout.unit, "GOOD KARMA", "UNAVAILABLE");
    card(canvas, layout.row(1, 4), layout.unit, "STATUS", "PLACEHOLDER");
    card(canvas, layout.row(2, 4), layout.unit, "WIFI",
         snapshot.wifiUp ? "SCANNING" : "NOT SCANNING");
    card(canvas, layout.row(3, 4), layout.unit, "BACK", "WIFI >", true);
  } else {
    card(canvas, layout.row(0, 6), layout.unit, "WIFI",
         snapshot.wifiEnabled ? "ON  [TAP]" : "OFF [TAP]", true);
    card(canvas, layout.row(1, 6), layout.unit, "BLE",
         snapshot.bleEnabled ? "ON  [TAP]" : "OFF [TAP]", true);
    card(canvas, layout.row(2, 6), layout.unit, "SCAN TX",
         snapshot.activeScan ? "ON [TAP]" : "OFF [TAP]", true);
    card(canvas, layout.row(3, 6), layout.unit, "EXPORT CSV",
         snapshot.sdUp ? "SD READY" : "NO SD", true);
    card(canvas, layout.row(4, 6), layout.unit, "TOUCH", "CALIBRATE >", true);
    canvas.fill(layout.row(5, 6), kBackground);
    if (snapshot.message[0]) {
      canvas.text(inset(layout.row(5, 6), 4 * layout.unit), snapshot.message,
                  kInk, kBackground, layout.unit);
    } else {
      std::snprintf(value, sizeof(value), "HEAP %lu  STACK %lu",
                    static_cast<unsigned long>(snapshot.heap),
                    static_cast<unsigned long>(snapshot.stack));
      canvas.text(inset(layout.row(5, 6), 4 * layout.unit), value,
                  kMuted, kBackground, layout.unit);
    }
  }
  std::snprintf(value, sizeof(value), "DROPPED %lu",
                static_cast<unsigned long>(snapshot.drops));
  canvas.fill(layout.footer, kBackground);
  canvas.text(inset(layout.footer, 2 * layout.unit), value, kMuted, kBackground,
              layout.unit);
  return canvas.error();
}

int drawSplash(bsp::Display& display) {
  const ScreenLayout layout(display.width(), display.height());
  Canvas canvas(display);
  canvas.fill({0, 0, layout.width, layout.height}, kBackground);
  if (layout.width >= 240 && layout.height >= 240) {
    canvas.bitmap((layout.width - brand::kLogoWidth * layout.unit) / 2,
                  (layout.height - brand::kLogoHeight * layout.unit) / 2,
                  brand::kLogoWidth, brand::kLogoHeight, brand::kLogo, layout.unit);
  }
  return canvas.error();
}

}  // namespace figlicious::ui
