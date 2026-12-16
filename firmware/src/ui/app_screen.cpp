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
};

constexpr Theme kLight{
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0xFF, 0xFB, 0xF8), rgb565(0xF1, 0xEA, 0xDB),
    rgb565(0x4A, 0x15, 0x4B), rgb565(0xE0, 0x7A, 0x22), rgb565(0x24, 0x0A, 0x24),
    rgb565(0x6E, 0x47, 0x6E), rgb565(0xE6, 0xDE, 0xC8), rgb565(0xE6, 0xDE, 0xC8),
    rgb565(0x6E, 0x7B, 0x2C), rgb565(0xE7, 0xDF, 0xC9), rgb565(0xD9, 0xCE, 0xB4),
    rgb565(0xFA, 0xF5, 0xEE), rgb565(0xC9, 0xD1, 0xA6), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0x24, 0x0A, 0x24)};

constexpr Theme kDark{
    rgb565(0x1B, 0x10, 0x1B), rgb565(0x2B, 0x1B, 0x2B), rgb565(0x38, 0x26, 0x38),
    rgb565(0x4A, 0x15, 0x4B), rgb565(0xE0, 0x7A, 0x22), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0xC8, 0xAF, 0xC9), rgb565(0x86, 0x6A, 0x86), rgb565(0x57, 0x41, 0x57),
    rgb565(0xB7, 0xC6, 0x6A), rgb565(0x2A, 0x25, 0x30), rgb565(0x38, 0x26, 0x38),
    rgb565(0x49, 0x3B, 0x4C), rgb565(0x30, 0x40, 0x2A), rgb565(0xFA, 0xF5, 0xEE),
    rgb565(0x24, 0x0A, 0x24)};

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

class Canvas {
 public:
  explicit Canvas(bsp::Display& display)
      : display_(display), clip_{0, 0, display.width(), display.height()} {}

  void clip(Rect r) { clip_ = intersect(r, {0, 0, display_.width(), display_.height()}); }
  void clearClip() { clip_ = {0, 0, display_.width(), display_.height()}; }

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
  void hline(Rect r, int y, std::uint16_t color) {
    fill({r.x, y, r.w, 1}, color);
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

  void textCentered(Rect r, const char* value, std::uint16_t fg,
                    std::uint16_t bg, int scale = 1) {
    text(r, value, fg, bg, scale, true);
  }
  int error() const { return error_; }

 private:
  bsp::Display& display_;
  Rect clip_;
  esp_err_t error_{ESP_OK};
};

const Theme& themeFor(bool dark) { return dark ? kDark : kLight; }

void panel(Canvas& canvas, Rect r, const Theme& theme, std::uint16_t fill,
           std::uint16_t border) {
  (void)theme;
  canvas.fill(r, fill);
  canvas.border(r, border);
}

void button(Canvas& canvas, Rect r, const char* label, const Theme& theme,
            bool primary, bool enabled, int scale) {
  const std::uint16_t fill = !enabled ? theme.card
                                      : (primary ? theme.amber : theme.brand);
  const std::uint16_t fg = !enabled ? theme.muted
                                    : (primary ? theme.onAmber : theme.onBrand);
  canvas.fill(r, fill);
  if (enabled) canvas.border(r, primary ? theme.amber : theme.outline);
  else canvas.border(r, theme.divider);
  canvas.textCentered(r, label, fg, fill, scale);
}

void chip(Canvas& canvas, Rect r, const char* label, const Theme& theme,
          bool active, int scale) {
  const std::uint16_t fill = active ? theme.amber : theme.card;
  const std::uint16_t fg = active ? theme.onAmber : theme.muted;
  canvas.fill(r, fill);
  canvas.border(r, active ? theme.amber : theme.outline);
  canvas.textCentered(r, label, fg, fill, scale);
}

void scrollbar(Canvas& canvas, Rect area, int totalHeight, int scroll, int scale,
               const Theme& theme) {
  if (totalHeight <= area.h || area.h <= 0) return;
  const int trackWidth = 2 * scale;
  const int x = area.x + area.w - trackWidth;
  canvas.fill({x, area.y, trackWidth, area.h}, theme.divider);
  int thumb = area.h * area.h / totalHeight;
  if (thumb < 10 * scale) thumb = 10 * scale;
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

constexpr int kOverviewHeight = 272;
constexpr int kMapHeight = 230;
constexpr int kLogsHeight = 224;

// Settings category metadata used by both rendering and hit testing.
constexpr int kCategoryCount = kSettingsCategoryCount;
constexpr const char* kCategoryTitles[kCategoryCount] = {
    "Survey & scan", "GNSS / location", "Storage / logs", "API integrations",
    "Network", "Display", "Map & visual", "Sounds", "Power", "Hardware",
    "Privacy", "System", "About"};

constexpr int kApiCount = kSettingsApiCount;
constexpr const char* kApiTitles[kApiCount] = {"WiGLE", "WDGWars", "Wardrift"};

int categoryFieldCount(int category) {
  switch (category) {
    case 0: return 4;
    case 1: return 3;
    case 2: return 4;
    case 3: return 2;
    case 4: return 2;
    case 5: return 4;
    case 6: return 3;
    case 7: return 2;
    case 8: return 2;
    case 9: return 5;
    case 10: return 3;
    case 11: return 4;
    case 12: return 4;
    default: return 0;
  }
}

constexpr int kApiFieldCount = 2;

const char* categorySummary(int category, const Snapshot& snapshot, const UiState& ui) {
  switch (category) {
    case 0: return snapshot.activeScan ? "ACTIVE" : "PASSIVE";
    case 1: return "N/A";
    case 2: return snapshot.sdUp ? "SD READY" : "NO SD";
    case 3: return "UPLOAD OFF";
    case 4: return "LOCAL";
    case 5: return snapshot.darkTheme ? "DARK" : "LIGHT";
    case 6: return "DEMO MAP";
    case 7: return "N/A";
    case 8: return "NO BATT";
    case 9: return "CYD";
    case 10: return "LOCAL";
    case 11: return "RESTART";
    case 12: return "DEV";
    default: (void)ui; return "";
  }
}

void fieldLabel(int category, int index, const char** label, Action* action) {
  *action = Action::None;
  switch (category) {
    case 0:
      if (index == 0) { *label = "Wi-Fi scanner"; *action = Action::ToggleWifi; }
      else if (index == 1) { *label = "BLE scanner"; *action = Action::ToggleBle; }
      else if (index == 2) { *label = "Scan mode"; *action = Action::ToggleActive; }
      else *label = "5 GHz radio";
      break;
    case 1:
      *label = index == 0 ? "GNSS receiver"
             : index == 1 ? "Position fix" : "Distance units";
      break;
    case 2:
      if (index == 0) *label = "MicroSD status";
      else if (index == 1) { *label = "Export CSV"; *action = Action::Export; }
      else if (index == 2) *label = "Log format";
      else *label = "Route recording";
      break;
    case 3:
      *label = index == 0 ? "Sync interval" : "External uploads";
      break;
    case 4:
      *label = index == 0 ? "Network mode" : "Config server";
      break;
    case 5:
      if (index == 0) { *label = "Theme"; *action = Action::ToggleTheme; }
      else if (index == 1) *label = "Orientation";
      else if (index == 2) *label = "OLED panel";
      else *label = "Reduced motion";
      break;
    case 6:
      *label = index == 0 ? "Map source"
             : index == 1 ? "Offline maps" : "Follow location";
      break;
    case 7:
      *label = index == 0 ? "Buzzer" : "Alerts";
      break;
    case 8:
      *label = index == 0 ? "Battery monitor" : "Power profile";
      break;
    case 9:
      if (index == 0) *label = "Board";
      else if (index == 1) *label = "Display";
      else if (index == 2) { *label = "Touch"; *action = Action::Calibrate; }
      else if (index == 3) *label = "MicroSD";
      else *label = "Sensors";
      break;
    case 10:
      *label = index == 0 ? "Credentials"
             : index == 1 ? "External uploads" : "Mask identifiers";
      break;
    case 11:
      if (index == 0) *label = "Firmware";
      else if (index == 1) *label = "Uptime";
      else if (index == 2) *label = "Diagnostics";
      else { *label = "Restart device"; *action = Action::RestartPrompt; }
      break;
    case 12:
      *label = index == 0 ? "Project"
             : index == 1 ? "WebUI"
             : index == 2 ? "GoodKarma" : "Firmware";
      break;
    default:
      *label = "";
      break;
  }
}

void fieldValue(int category, int index, const Snapshot& snapshot, const UiState& ui,
                char* out, std::size_t size) {
  char duration[16] = {};
  switch (category) {
    case 0:
      if (index == 0) std::snprintf(out, size, "%s", snapshot.wifiEnabled ? "ON" : "OFF");
      else if (index == 1) std::snprintf(out, size, "%s", snapshot.bleEnabled ? "ON" : "OFF");
      else if (index == 2) std::snprintf(out, size, "%s", snapshot.activeScan ? "ACTIVE" : "PASSIVE");
      else std::snprintf(out, size, "UNSUPPORTED");
      break;
    case 1:
      if (index == 0) std::snprintf(out, size, "NOT DETECTED");
      else if (index == 1) std::snprintf(out, size, "UNAVAILABLE");
      else std::snprintf(out, size, "METRIC");
      break;
    case 2:
      if (index == 0) std::snprintf(out, size, "%s", snapshot.sdUp ? "READY" : "NOT PRESENT");
      else if (index == 1) std::snprintf(out, size, "%s", snapshot.sdUp ? "EXPORT" : "DISABLED");
      else if (index == 2) std::snprintf(out, size, "WiGLE CSV");
      else std::snprintf(out, size, "NEEDS GNSS");
      break;
    case 3:
      if (index == 0) std::snprintf(out, size, "MANUAL");
      else std::snprintf(out, size, "OFF");
      break;
    case 4:
      if (index == 0) std::snprintf(out, size, "LOCAL ONLY");
      else std::snprintf(out, size, "NOT IMPLEMENTED");
      break;
    case 5:
      if (index == 0) std::snprintf(out, size, "%s", snapshot.darkTheme ? "DARK FIG" : "FIG & CREAM");
      else if (index == 1) std::snprintf(out, size, "PORTRAIT");
      else if (index == 2) std::snprintf(out, size, "NOT PRESENT");
      else std::snprintf(out, size, "STATIC UI");
      break;
    case 6:
      if (index == 0) std::snprintf(out, size, "ILLUSTRATIVE");
      else if (index == 1) std::snprintf(out, size, "NOT IMPLEMENTED");
      else std::snprintf(out, size, "NEEDS GNSS");
      break;
    case 7:
      if (index == 0) std::snprintf(out, size, "NOT PRESENT");
      else std::snprintf(out, size, "UNAVAILABLE");
      break;
    case 8:
      if (index == 0) std::snprintf(out, size, "NOT DETECTED");
      else std::snprintf(out, size, "PERFORMANCE");
      break;
    case 9:
      if (index == 0) std::snprintf(out, size, "ESP32 CYD");
      else if (index == 1) std::snprintf(out, size, "ST7789 240X320");
      else if (index == 2) std::snprintf(out, size, "CALIBRATE");
      else if (index == 3) std::snprintf(out, size, "%s", snapshot.sdUp ? "READY" : "NOT PRESENT");
      else std::snprintf(out, size, "NO GPS / OLED");
      break;
    case 10:
      if (index == 0) std::snprintf(out, size, "NONE ON DEVICE");
      else if (index == 1) std::snprintf(out, size, "OPT-IN OFF");
      else std::snprintf(out, size, "NOT IMPLEMENTED");
      break;
    case 11:
      if (index == 0) std::snprintf(out, size, "DEVELOPMENT");
      else if (index == 1) {
        formatDuration(snapshot.uptimeSeconds, duration, sizeof(duration));
        std::snprintf(out, size, "%s", duration);
      } else if (index == 2) std::snprintf(out, size, "USB SERIAL");
      else std::snprintf(out, size, "CONFIRM");
      break;
    case 12:
      if (index == 0) std::snprintf(out, size, "FIGLICIOUS2");
      else if (index == 1) std::snprintf(out, size, "STATIC HANDOFF");
      else if (index == 2) std::snprintf(out, size, "OPEN CLONE ONLY");
      else std::snprintf(out, size, "DEV BUILD");
      break;
    default:
      (void)ui;
      out[0] = '\0';
      break;
  }
}

bool fieldIsInfo(int category, int index) {
  if (category == 9) return index == 0 || index == 1;
  if (category == 10) return index == 0;
  if (category == 11) return index == 0 || index == 1 || index == 2;
  if (category == 12) return true;
  return false;
}

bool fieldActionEnabled(Action action, const Snapshot& snapshot) {
  if (action == Action::Export) return snapshot.sdUp;
  return action != Action::None;
}

struct SettingsRow {
  Rect rect;
  std::uint8_t kind;      // 0 category header, 1 field row, 2 API header, 3 API field
  std::uint8_t category;
  std::uint8_t index;
  Action action;
};

constexpr int kMaxSettingsRows = 96;

int buildSettingsRows(const ScreenLayout& layout, const UiState& ui,
                      const Snapshot& snapshot, SettingsRow* rows, int maxRows) {
  (void)snapshot;
  const int u = layout.unit;
  const int areaX = layout.content.x;
  const int areaW = layout.content.w;
  int y = layout.settingsScrollArea().y - ui.scroll[static_cast<int>(Page::Settings)];
  int count = 0;
  auto push = [&](std::uint8_t kind, int category, int index, int height,
                  Action action) {
    if (count < maxRows) {
      rows[count] = {{areaX, y, areaW, height}, kind,
                     static_cast<std::uint8_t>(category),
                     static_cast<std::uint8_t>(index), action};
    }
    ++count;
    y += height;
  };
  for (int category = 0; category < kCategoryCount; ++category) {
    push(0, category, 0, 20 * u, Action::SettingsCategory);
    if (ui.settingsOpen[category]) {
      for (int index = 0; index < categoryFieldCount(category); ++index) {
        const char* label = nullptr;
        Action action = Action::None;
        fieldLabel(category, index, &label, &action);
        const std::uint8_t kind = (category == 3) ? 1 : 1;
        push(kind, category, index, 18 * u, action);
      }
      if (category == 3) {
        for (int api = 0; api < kApiCount; ++api) {
          push(2, category, api, 18 * u, Action::SettingsApiToggle);
          if (ui.apiOpen[api]) {
            for (int field = 0; field < kApiFieldCount; ++field) {
              push(3, category, api * kApiFieldCount + field, 16 * u,
                   Action::None);
            }
          }
        }
      }
    }
    y += 2 * u;
  }
  return count;
}

int settingsTotalHeight(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  int height = 0;
  for (int category = 0; category < kCategoryCount; ++category) {
    height += 20 * u;
    if (ui.settingsOpen[category]) {
      height += categoryFieldCount(category) * 18 * u;
      if (category == 3) {
        for (int api = 0; api < kApiCount; ++api) {
          height += 18 * u;
          if (ui.apiOpen[api]) height += kApiFieldCount * 16 * u;
        }
      }
    }
    height += 2 * u;
  }
  return height;
}

// Overview quick-action geometry shared by rendering and hit testing.
Rect overviewQuickButton(const ScreenLayout& layout, const UiState& ui, int index) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int y = area.y - ui.scroll[static_cast<int>(Page::Overview)] +
                46 * u + 4 * u + 48 * u + 4 * u + 52 * u + 4 * u;
  const int gap = 4 * u;
  const int width = (area.w - gap * 2) / 3;
  return {area.x + index * (width + gap), y, width, 28 * u};
}

Rect logsExportButton(const ScreenLayout& layout, const UiState& ui) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int y = area.y - ui.scroll[static_cast<int>(Page::Logs)] +
                46 * u + 4 * u + 32 * u + 4 * u + 32 * u + 4 * u;
  return {area.x, y, area.w, 30 * u};
}

}  // namespace

namespace {

std::uint16_t signalColor(int rssi, const Theme& theme) {
  if (rssi >= -60) return theme.leaf;
  if (rssi >= -75) return theme.amber;
  return theme.muted;
}

void drawTabIcon(Canvas& canvas, Rect box, int index, std::uint16_t color) {
  const int x = box.x;
  const int y = box.y;
  switch (index) {
    case 0:
      canvas.fill({x + 1, y + 1, 4, 4}, color);
      canvas.fill({x + 7, y + 1, 4, 4}, color);
      canvas.fill({x + 1, y + 7, 4, 4}, color);
      canvas.fill({x + 7, y + 7, 4, 4}, color);
      break;
    case 1:
      canvas.fill({x + 1, y + 2, 3, 8}, color);
      canvas.fill({x + 5, y + 1, 3, 10}, color);
      canvas.fill({x + 9, y + 2, 2, 8}, color);
      break;
    case 2:
      canvas.fill({x + 1, y + 8, 2, 3}, color);
      canvas.fill({x + 4, y + 6, 2, 5}, color);
      canvas.fill({x + 7, y + 3, 2, 8}, color);
      canvas.fill({x + 10, y + 1, 1, 10}, color);
      break;
    case 3:
      canvas.border({x + 2, y + 1, 8, 10}, color);
      canvas.fill({x + 4, y + 4, 4, 1}, color);
      canvas.fill({x + 4, y + 6, 4, 1}, color);
      canvas.fill({x + 4, y + 8, 3, 1}, color);
      break;
    default:
      canvas.fill({x + 1, y + 2, 10, 1}, color);
      canvas.fill({x + 3, y + 1, 2, 3}, color);
      canvas.fill({x + 1, y + 6, 10, 1}, color);
      canvas.fill({x + 7, y + 5, 2, 3}, color);
      canvas.fill({x + 1, y + 10, 10, 1}, color);
      canvas.fill({x + 5, y + 9, 2, 3}, color);
      break;
  }
}

void drawHeader(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot,
                const Theme& theme) {
  const int u = layout.unit;
  canvas.fill(layout.header, theme.bg);
  const std::uint16_t* banner = snapshot.darkTheme ? brand::kBannerDark : brand::kBanner;
  const int bannerWidth = brand::kBannerWidth * u;
  canvas.bitmap((layout.width - bannerWidth) / 2, 0,
                brand::kBannerWidth, brand::kBannerHeight, banner, u);
  canvas.fill(layout.status, theme.brand);
  char value[48];
  if (snapshot.wifiEnabled && snapshot.bleEnabled) {
    std::snprintf(value, sizeof(value), "WIFI %lu  BLE %lu",
                  static_cast<unsigned long>(snapshot.wifi),
                  static_cast<unsigned long>(snapshot.ble));
  } else if (!snapshot.wifiEnabled && !snapshot.bleEnabled) {
    std::snprintf(value, sizeof(value), "WIFI OFF  BLE OFF");
  } else if (!snapshot.wifiEnabled) {
    std::snprintf(value, sizeof(value), "WIFI OFF  BLE %lu",
                  static_cast<unsigned long>(snapshot.ble));
  } else {
    std::snprintf(value, sizeof(value), "WIFI %lu  BLE OFF",
                  static_cast<unsigned long>(snapshot.wifi));
  }
  const int pad = 4 * u;
  const int statusTextWidth = layout.status.w * 60 / 100;
  canvas.text({layout.status.x + pad, layout.status.y,
               statusTextWidth - pad, layout.status.h},
              value, theme.onBrand, theme.brand, u);
  canvas.text({layout.status.x + statusTextWidth, layout.status.y,
               layout.status.w - statusTextWidth - pad, layout.status.h},
              "GPS N/A", theme.onBrand, theme.brand, u, true);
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
    case Page::Settings:
    case Page::GoodKarma: active = 4; break;
  }
  constexpr const char* labels[] = {"OVER", "MAP", "DEV", "LOGS", "SET"};
  const std::uint16_t inactiveColor =
      (theme.bg == kDark.bg) ? theme.muted : rgb565(0xE6, 0xDE, 0xC8);
  for (int i = 0; i < 5; ++i) {
    const Rect tab = layout.tab(i);
    const bool isActive = i == active;
    const std::uint16_t iconColor = isActive ? theme.amber : inactiveColor;
    const std::uint16_t labelColor = isActive ? theme.onBrand : inactiveColor;
    const int iconSize = 12 * u;
    const Rect iconBox{tab.x + (tab.w - iconSize) / 2, tab.y + 5 * u,
                       iconSize, iconSize};
    drawTabIcon(canvas, iconBox, i, iconColor);
    canvas.text({tab.x, tab.y + 19 * u, tab.w, 14 * u}, labels[i], labelColor,
                theme.brand, u, true);
    if (isActive) {
      const int underlineWidth = std::max(12 * u, tab.w - 16 * u);
      canvas.fill({tab.x + (tab.w - underlineWidth) / 2, tab.y + tab.h - 5 * u,
                   underlineWidth, 3 * u},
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

void drawOverview(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot,
                  const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int scroll = ui.scroll[static_cast<int>(Page::Overview)];
  int y = area.y - scroll;
  canvas.clip(area);
  canvas.fill(area, theme.bg);

  // Two stat cards.
  const int gap = 4 * u;
  const int cardW = (area.w - gap) / 2;
  const int statH = 46 * u;
  const Rect wifiCard{area.x, y, cardW, statH};
  const Rect bleCard{area.x + cardW + gap, y, cardW, statH};
  panel(canvas, wifiCard, theme, theme.card, theme.outline);
  panel(canvas, bleCard, theme, theme.card, theme.outline);
  canvas.text({wifiCard.x + 5 * u, wifiCard.y + 3 * u, wifiCard.w - 10 * u, 12 * u},
              "WI-FI APs", theme.muted, theme.card, u);
  canvas.text({bleCard.x + 5 * u, bleCard.y + 3 * u, bleCard.w - 10 * u, 12 * u},
              "BLE DEVICES", theme.muted, theme.card, u);
  char value[64];
  std::snprintf(value, sizeof(value), "%lu", static_cast<unsigned long>(snapshot.wifi));
  canvas.text({wifiCard.x + 5 * u, wifiCard.y + 18 * u, wifiCard.w - 10 * u, 22 * u},
              value, theme.ink, theme.card, u * 2);
  std::snprintf(value, sizeof(value), "%lu", static_cast<unsigned long>(snapshot.ble));
  canvas.text({bleCard.x + 5 * u, bleCard.y + 18 * u, bleCard.w - 10 * u, 22 * u},
              value, theme.ink, theme.card, u * 2);
  y += statH + gap;

  // Session card.
  const int sessionH = 48 * u;
  const Rect session{area.x, y, area.w, sessionH};
  panel(canvas, session, theme, theme.card, theme.outline);
  char duration[16] = {};
  formatDuration(snapshot.uptimeSeconds, duration, sizeof(duration));
  const int lineH = 13 * u;
  const int inner = 5 * u;
  canvas.text({session.x + inner, session.y + inner, session.w - inner * 2, lineH},
              "SESSION  boot-session", theme.ink, theme.card, u);
  std::snprintf(value, sizeof(value), "UPTIME   %s", duration);
  canvas.text({session.x + inner, session.y + inner + lineH, session.w - inner * 2, lineH},
              value, theme.muted, theme.card, u);
  std::snprintf(value, sizeof(value), "HEAP %lu  STACK %lu  DROPS %lu",
                static_cast<unsigned long>(snapshot.heap),
                static_cast<unsigned long>(snapshot.stack),
                static_cast<unsigned long>(snapshot.drops));
  canvas.text({session.x + inner, session.y + inner + lineH * 2,
               session.w - inner * 2, lineH},
              value, theme.muted, theme.card, u);
  y += sessionH + gap;

  // Radio status card.
  const int radioH = 52 * u;
  const Rect radio{area.x, y, area.w, radioH};
  panel(canvas, radio, theme, theme.card, theme.outline);
  const char* wifiText = !snapshot.wifiEnabled ? "WIFI     OFF"
                       : snapshot.wifiUp ? "WIFI     SCANNING"
                                         : "WIFI     IDLE";
  const char* bleText = !snapshot.bleEnabled ? "BLE      OFF"
                      : snapshot.bleUp ? "BLE      SCANNING"
                                       : "BLE      UNAVAILABLE";
  canvas.text({radio.x + inner, radio.y + 4 * u, radio.w - inner * 2, 11 * u},
              wifiText, snapshot.wifiEnabled ? theme.ink : theme.muted,
              theme.card, u);
  canvas.text({radio.x + inner, radio.y + 4 * u + 11 * u, radio.w - inner * 2, 11 * u},
              bleText, snapshot.bleEnabled ? theme.ink : theme.muted,
              theme.card, u);
  canvas.text({radio.x + inner, radio.y + 4 * u + 22 * u, radio.w - inner * 2, 11 * u},
              snapshot.activeScan ? "MODE     ACTIVE TX" : "MODE     PASSIVE",
              theme.ink, theme.card, u);
  canvas.text({radio.x + inner, radio.y + 4 * u + 33 * u, radio.w - inner * 2, 11 * u},
              "5 GHZ    NOT SUPPORTED", theme.muted, theme.card, u);
  y += radioH + gap;

  // Quick actions.
  const Rect wifiButton = overviewQuickButton(layout, ui, 0);
  const Rect bleButton = overviewQuickButton(layout, ui, 1);
  const Rect modeButton = overviewQuickButton(layout, ui, 2);
  button(canvas, wifiButton, snapshot.wifiEnabled ? "WI-FI ON" : "WI-FI OFF",
         theme, snapshot.wifiEnabled, true, u);
  button(canvas, bleButton, snapshot.bleEnabled ? "BLE ON" : "BLE OFF",
         theme, snapshot.bleEnabled, true, u);
  button(canvas, modeButton, snapshot.activeScan ? "ACTIVE" : "PASSIVE",
         theme, false, true, u);
  y += 28 * u + gap;

  // Latest discoveries card.
  const int latestH = 42 * u;
  const Rect latest{area.x, y, area.w, latestH};
  panel(canvas, latest, theme, theme.card, theme.outline);
  canvas.text({latest.x + inner, latest.y + 3 * u, latest.w - inner * 2, 11 * u},
              "LATEST DISCOVERY", theme.muted, theme.card, u);
  char latestLine[56];
  if (snapshot.latestWifi[0]) {
    std::snprintf(latestLine, sizeof(latestLine), "WIFI  %.24s", snapshot.latestWifi);
  } else {
    std::snprintf(latestLine, sizeof(latestLine), "WIFI  NO SIGNAL YET");
  }
  canvas.text({latest.x + inner, latest.y + 3 * u + 11 * u, latest.w - inner * 2, 12 * u},
              latestLine, snapshot.hasWifiSignal ? theme.ink : theme.muted,
              theme.card, u);
  if (snapshot.latestBle[0]) {
    std::snprintf(latestLine, sizeof(latestLine), "BLE   %.24s", snapshot.latestBle);
  } else {
    std::snprintf(latestLine, sizeof(latestLine), "BLE   NO SIGNAL YET");
  }
  canvas.text({latest.x + inner, latest.y + 3 * u + 23 * u, latest.w - inner * 2, 12 * u},
              latestLine, snapshot.hasBleSignal ? theme.ink : theme.muted,
              theme.card, u);
  y += latestH + gap;

  // Hardware availability card.
  const int hwH = 32 * u;
  const Rect hw{area.x, y, area.w, hwH};
  panel(canvas, hw, theme, theme.card, theme.outline);
  std::snprintf(value, sizeof(value), "SD %s   GNSS N/A",
                snapshot.sdUp ? "READY" : "NOT PRESENT");
  canvas.text({hw.x + inner, hw.y + 4 * u, hw.w - inner * 2, 11 * u},
              value, theme.ink, theme.card, u);
  canvas.text({hw.x + inner, hw.y + 4 * u + 11 * u, hw.w - inner * 2, 11 * u},
              "BATTERY MONITOR N/A", theme.muted, theme.card, u);
  y += hwH;

  scrollbar(canvas, area, kOverviewHeight * u, scroll, u, theme);
  canvas.clearClip();
  (void)y;
}


void drawMapPage(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot,
                 const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const Rect filterRow = layout.mapFilterRow();
  const Rect scrollArea = layout.mapScrollArea();
  canvas.clip(area);
  canvas.fill(area, theme.bg);
  canvas.clip(filterRow);
  constexpr const char* chipLabels[] = {"ALL", "WIFI", "BLE", "OPEN"};
  for (int i = 0; i < 4; ++i) {
    const Rect chipRect = inset(layout.mapFilterChip(i), 1 * u);
    chip(canvas, chipRect, chipLabels[i], theme, ui.mapFilter == i, u);
  }
  canvas.clip(scrollArea);
  const int scroll = ui.scroll[static_cast<int>(Page::Map)];
  int y = scrollArea.y - scroll;
  const int mapH = 132 * u;
  const Rect mapBox{area.x, y, area.w, mapH};
  canvas.fill(mapBox, theme.mapBase);
  canvas.border(mapBox, theme.outline);
  // Stylised illustrative street grid blocks, parks and roads.
  const int bw = mapBox.w;
  const int bh = mapBox.h;
  auto rectAt = [&](int xPct, int yPct, int wPct, int hPct) {
    return Rect{mapBox.x + bw * xPct / 100, mapBox.y + bh * yPct / 100,
                bw * wPct / 100, bh * hPct / 100};
  };
  canvas.fill(rectAt(5, 8, 20, 18), theme.mapBlock);
  canvas.fill(rectAt(31, 6, 18, 20), theme.mapBlock);
  canvas.fill(rectAt(58, 9, 16, 17), theme.mapBlock);
  canvas.fill(rectAt(80, 7, 15, 22), theme.mapBlock);
  canvas.fill(rectAt(7, 42, 17, 20), theme.mapBlock);
  canvas.fill(rectAt(33, 46, 20, 18), theme.mapBlock);
  canvas.fill(rectAt(62, 43, 14, 22), theme.mapBlock);
  canvas.fill(rectAt(82, 45, 13, 18), theme.mapBlock);
  canvas.fill(rectAt(8, 75, 22, 17), theme.mapBlock);
  canvas.fill(rectAt(38, 77, 17, 15), theme.mapBlock);
  canvas.fill(rectAt(64, 76, 18, 16), theme.mapBlock);
  canvas.fill(rectAt(86, 77, 9, 15), theme.mapBlock);
  canvas.fill(rectAt(45, 34, 15, 18), theme.mapPark);
  canvas.fill(rectAt(12, 68, 9, 11), theme.mapPark);
  // Roads.
  canvas.fill({mapBox.x, mapBox.y + bh * 34 / 100, bw, 2 * u}, theme.mapRoad);
  canvas.fill({mapBox.x, mapBox.y + bh * 68 / 100, bw, 2 * u}, theme.mapRoad);
  canvas.fill({mapBox.x + bw * 26 / 100, mapBox.y, 2 * u, bh}, theme.mapRoad);
  canvas.fill({mapBox.x + bw * 56 / 100, mapBox.y, 2 * u, bh}, theme.mapRoad);
  canvas.fill({mapBox.x + bw * 78 / 100, mapBox.y, 2 * u, bh}, theme.mapRoad);
  // Illustrative route.
  const std::uint16_t routeColor =
      snapshot.darkTheme ? rgb565(0xD7, 0xAC, 0xD6) : theme.brand;
  const int routePoints[][2] = {{18, 84}, {30, 80}, {38, 72}, {48, 70},
                                {58, 62}, {66, 64}, {75, 52}, {84, 48}};
  for (const auto& point : routePoints) {
    canvas.fill({mapBox.x + bw * point[0] / 100 - u,
                 mapBox.y + bh * point[1] / 100 - u, 3 * u, 3 * u},
                routeColor);
  }
  const std::uint16_t wifiMarker =
      snapshot.darkTheme ? rgb565(0xD7, 0xAC, 0xD6) : theme.brand;
  const int wifiPoints[][2] = {{22, 78}, {36, 70}, {52, 62}, {68, 54}, {86, 44}};
  const int blePoints[][2] = {{44, 54}, {66, 38}, {78, 66}};
  const int openPoints[][2] = {{58, 28}};
  if (ui.mapFilter == 0 || ui.mapFilter == 1) {
    for (const auto& p : wifiPoints) {
      canvas.fill({mapBox.x + bw * p[0] / 100 - 2 * u,
                   mapBox.y + bh * p[1] / 100 - 2 * u, 5 * u, 5 * u},
                  wifiMarker);
    }
  }
  if (ui.mapFilter == 0 || ui.mapFilter == 2) {
    for (const auto& p : blePoints) {
      canvas.fill({mapBox.x + bw * p[0] / 100 - 2 * u,
                   mapBox.y + bh * p[1] / 100 - 2 * u, 5 * u, 5 * u},
                  theme.amber);
    }
  }
  if (ui.mapFilter == 0 || ui.mapFilter == 3) {
    for (const auto& p : openPoints) {
      const Rect marker{mapBox.x + bw * p[0] / 100 - 3 * u,
                        mapBox.y + bh * p[1] / 100 - 3 * u, 7 * u, 7 * u};
      canvas.fill(marker, theme.leaf);
      canvas.border(marker, theme.bg);
    }
  }
  const Rect demoBadge{mapBox.x + mapBox.w - 40 * u, mapBox.y + 4 * u,
                       36 * u, 12 * u};
  canvas.fill(demoBadge, theme.amber);
  canvas.textCentered(demoBadge, "DEMO", theme.onAmber, theme.amber, u);
  canvas.text({mapBox.x + 4 * u, mapBox.y + mapBox.h - 14 * u,
               mapBox.w - 8 * u, 12 * u},
              "ILLUSTRATIVE MAP / NO GNSS", theme.muted, theme.mapBase, u);
  y += mapH + 4 * u;

  const int infoH = 54 * u;
  const Rect info{area.x, y, area.w, infoH};
  panel(canvas, info, theme, theme.card, theme.outline);
  const int inner = 5 * u;
  const int lh = 12 * u;
  const char* lines[] = {
      "BASEMAP  ILLUSTRATIVE (DEMO)",
      "GNSS     NOT DETECTED",
      "ROUTE    UNAVAILABLE",
      "OFFLINE  NOT IMPLEMENTED",
  };
  for (int i = 0; i < 4; ++i) {
    canvas.text({info.x + inner, info.y + 4 * u + i * lh,
                 info.w - inner * 2, lh},
                lines[i], i == 0 ? theme.ink : theme.muted, theme.card, u);
  }
  y += infoH + 4 * u;

  const int countsH = 32 * u;
  const Rect counts{area.x, y, area.w, countsH};
  panel(canvas, counts, theme, theme.card, theme.outline);
  char value[64];
  std::snprintf(value, sizeof(value), "WI-FI %lu   BLE %lu",
                static_cast<unsigned long>(snapshot.wifiRecords),
                static_cast<unsigned long>(snapshot.bleRecords));
  canvas.text({counts.x + inner, counts.y + 4 * u, counts.w - inner * 2, lh},
              value, theme.ink, theme.card, u);
  canvas.text({counts.x + inner, counts.y + 4 * u + lh, counts.w - inner * 2, lh},
              "OPEN CHIP FILTERS OPEN APS", theme.muted, theme.card, u);
  scrollbar(canvas, scrollArea, kMapHeight * u, scroll, u, theme);
  canvas.clearClip();
}

void drawDevicesPage(Canvas& canvas, const ScreenLayout& layout,
                     const Snapshot& snapshot, const Theme& theme) {
  const int u = layout.unit;
  const Rect area = layout.content;
  canvas.clip(area);
  canvas.fill(area, theme.bg);
  canvas.clip(layout.deviceFilterRow());
  const unsigned total = snapshot.wifiRecords + snapshot.bleRecords;
  char labels[3][16];
  std::snprintf(labels[0], sizeof(labels[0]), "ALL %u", total);
  std::snprintf(labels[1], sizeof(labels[1]), "WIFI %u", snapshot.wifiRecords);
  std::snprintf(labels[2], sizeof(labels[2]), "BLE %u", snapshot.bleRecords);
  for (int i = 0; i < 3; ++i) {
    const Rect chipRect = inset(layout.deviceFilterChip(i), 1 * u);
    chip(canvas, chipRect, labels[i], theme, snapshot.deviceFilter == i, u);
  }

  const Rect listArea = layout.deviceListArea();
  canvas.clip(listArea);
  canvas.fill(listArea, theme.bg);
  const int visible = layout.deviceVisibleRows();
  const int rows = static_cast<int>(snapshot.deviceRecords - snapshot.deviceOffset);
  int drawn = 0;
  for (int i = 0; i < visible; ++i) {
    const Snapshot::DeviceItem& item = snapshot.deviceItems[i];
    if (i >= rows || item.name[0] == '\0') continue;
    ++drawn;
    const Rect row = layout.deviceListRow(i);
    const Rect box = inset(row, 1 * u);
    canvas.fill(box, theme.card);
    canvas.fill({box.x, box.y + box.h - 1, box.w, 1}, theme.divider);
    const int badge = 14 * u;
    const Rect badgeRect{box.x + 2 * u, box.y + (box.h - badge) / 2, badge, badge};
    const std::uint16_t badgeFill = item.ble ? theme.amber : theme.brand;
    const std::uint16_t badgeFg = item.ble ? theme.onAmber : theme.onBrand;
    canvas.fill(badgeRect, badgeFill);
    canvas.textCentered(badgeRect, item.ble ? "B" : "W", badgeFg, badgeFill, u);

    const int markerW = 16 * u;
    const int channelW = 34 * u;
    const int rssiW = 32 * u;
    const int nameX = badgeRect.x + badgeRect.w + 2 * u;
    const int nameW = std::max(16 * u, box.x + box.w - nameX - markerW -
                                         channelW - rssiW - 2 * u);
    const Rect nameRect{nameX, box.y, nameW, box.h};
    const Rect channelRect{nameRect.x + nameRect.w, box.y, channelW, box.h};
    const Rect rssiRect{channelRect.x + channelRect.w, box.y, rssiW, box.h};
    const Rect markerRect{rssiRect.x + rssiRect.w, box.y, markerW, box.h};
    canvas.text(nameRect, item.name, item.hidden ? theme.muted : theme.ink,
                theme.card, u);
    char value[16];
    if (item.ble) {
      std::snprintf(value, sizeof(value), "BLE");
    } else if (item.open) {
      std::snprintf(value, sizeof(value), "C%u*", item.channel);
    } else {
      std::snprintf(value, sizeof(value), "C%u", item.channel);
    }
    canvas.text(channelRect, value, item.open ? theme.leaf : theme.muted,
                theme.card, u, true);
    std::snprintf(value, sizeof(value), "%d", item.rssi);
    canvas.text(rssiRect, value, signalColor(item.rssi, theme), theme.card, u, true);
    if (!item.ble) {
      canvas.text(markerRect, item.hidden ? "X" : "O",
                  item.hidden ? theme.muted : theme.leaf, theme.card, u, true);
    }
  }
  if (drawn == 0) {
    canvas.textCentered({listArea.x, listArea.y + listArea.h / 2 - 12 * u,
                         listArea.w, 12 * u},
                        snapshot.deviceRecords == 0 ? "NO DEVICES YET" : "NO MATCHES",
                        theme.muted, theme.bg, u);
    if (snapshot.deviceRecords == 0) {
      canvas.textCentered({listArea.x, listArea.y + listArea.h / 2 + 2 * u,
                           listArea.w, 12 * u},
                          "WAITING FOR DISCOVERIES", theme.muted, theme.bg, u);
    }
  }
  canvas.clearClip();

  const Rect bar = layout.deviceButtonBar();
  const Rect prev = layout.devicePrevButton();
  const Rect next = layout.deviceNextButton();
  const bool canPrev = snapshot.deviceOffset > 0;
  const bool canNext = snapshot.deviceRecords > snapshot.deviceOffset + visible;
  button(canvas, inset(prev, 1 * u), "<", theme, false, canPrev, u);
  button(canvas, inset(next, 1 * u), ">", theme, false, canNext, u);
  char range[32];
  if (snapshot.deviceRecords == 0) {
    std::snprintf(range, sizeof(range), "0 / 0");
  } else {
    const unsigned first = snapshot.deviceOffset + 1;
    const unsigned last = std::min<unsigned>(
        snapshot.deviceRecords, snapshot.deviceOffset + static_cast<unsigned>(visible));
    std::snprintf(range, sizeof(range), "%u-%u / %u", first, last,
                  snapshot.deviceRecords);
  }
  const Rect rangeRect{bar.x + bar.w * 30 / 100, bar.y, bar.w * 40 / 100, bar.h};
  canvas.textCentered(rangeRect, range, theme.muted, theme.bg, u);
  canvas.clearClip();
}

void drawLogsPage(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot,
                  const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  const Rect area = layout.content;
  const int scroll = ui.scroll[static_cast<int>(Page::Logs)];
  int y = area.y - scroll;
  canvas.clip(area);
  canvas.fill(area, theme.bg);
  const int inner = 5 * u;
  const int lh = 12 * u;
  char value[80];
  char duration[16] = {};
  formatDuration(snapshot.uptimeSeconds, duration, sizeof(duration));

  const int summaryH = 46 * u;
  const Rect summary{area.x, y, area.w, summaryH};
  panel(canvas, summary, theme, theme.card, theme.outline);
  canvas.text({summary.x + inner, summary.y + 3 * u, summary.w - inner * 2, lh},
              "SESSION  boot-session", theme.ink, theme.card, u);
  canvas.text({summary.x + inner, summary.y + 3 * u + lh, summary.w - inner * 2, lh},
              "STATUS   RECORDING", snapshot.sdUp ? theme.ink : theme.muted,
              theme.card, u);
  std::snprintf(value, sizeof(value), "UPTIME   %s", duration);
  canvas.text({summary.x + inner, summary.y + 3 * u + lh * 2,
               summary.w - inner * 2, lh},
              value, theme.muted, theme.card, u);
  y += summaryH + 4 * u;

  const int totalsH = 32 * u;
  const Rect totals{area.x, y, area.w, totalsH};
  panel(canvas, totals, theme, theme.card, theme.outline);
  std::snprintf(value, sizeof(value), "WIFI %lu  BLE %lu  RID %lu",
                static_cast<unsigned long>(snapshot.wifi),
                static_cast<unsigned long>(snapshot.ble),
                static_cast<unsigned long>(snapshot.rid));
  canvas.text({totals.x + inner, totals.y + 4 * u, totals.w - inner * 2, lh},
              value, theme.ink, theme.card, u);
  std::snprintf(value, sizeof(value), "DROPPED %lu   UNIQUE APs %lu",
                static_cast<unsigned long>(snapshot.drops),
                static_cast<unsigned long>(snapshot.wifi));
  canvas.text({totals.x + inner, totals.y + 4 * u + lh, totals.w - inner * 2, lh},
              value, theme.muted, theme.card, u);
  y += totalsH + 4 * u;

  const int storageH = 32 * u;
  const Rect storage{area.x, y, area.w, storageH};
  panel(canvas, storage, theme, theme.card, theme.outline);
  std::snprintf(value, sizeof(value), "MICROSD  %s",
                snapshot.sdUp ? "READY" : "NOT PRESENT");
  canvas.text({storage.x + inner, storage.y + 4 * u, storage.w - inner * 2, lh},
              value, snapshot.sdUp ? theme.ink : theme.muted, theme.card, u);
  canvas.text({storage.x + inner, storage.y + 4 * u + lh, storage.w - inner * 2, lh},
              snapshot.sdUp ? "STORE /sdcard/figlicious.log" : "SD LOGGING UNAVAILABLE",
              theme.muted, theme.card, u);
  y += storageH + 4 * u;

  const Rect exportRect = logsExportButton(layout, ui);
  if (snapshot.sdUp) {
    button(canvas, exportRect, "EXPORT WiGLE CSV", theme, true, true, u);
  } else {
    button(canvas, exportRect, "SD UNAVAILABLE - EXPORT OFF", theme, true, false, u);
  }
  y += 30 * u + 4 * u;

  const int diagH = 34 * u;
  const Rect diag{area.x, y, area.w, diagH};
  panel(canvas, diag, theme, theme.card, theme.outline);
  std::snprintf(value, sizeof(value), "HEAP %lu  STACK %lu",
                static_cast<unsigned long>(snapshot.heap),
                static_cast<unsigned long>(snapshot.stack));
  canvas.text({diag.x + inner, diag.y + 4 * u, diag.w - inner * 2, lh},
              value, theme.ink, theme.card, u);
  canvas.text({diag.x + inner, diag.y + 4 * u + lh, diag.w - inner * 2, lh},
              "FIRMWARE  DEVELOPMENT", theme.muted, theme.card, u);
  y += diagH + 4 * u;

  const int formatH = 26 * u;
  const Rect format{area.x, y, area.w, formatH};
  panel(canvas, format, theme, theme.card, theme.outline);
  canvas.text({format.x + inner, format.y + 3 * u, format.w - inner * 2, lh},
              "FORMAT  WiGLE CSV", theme.ink, theme.card, u);
  canvas.text({format.x + inner, format.y + 3 * u + lh, format.w - inner * 2, lh},
              "LOCAL FILES ONLY", theme.muted, theme.card, u);
  scrollbar(canvas, area, kLogsHeight * u, scroll, u, theme);
  canvas.clearClip();
}


void drawSettingsPage(Canvas& canvas, const ScreenLayout& layout, const Snapshot& snapshot,
                      const UiState& ui, const Theme& theme) {
  const int u = layout.unit;
  const Rect area = layout.content;
  canvas.clip(area);
  canvas.fill(area, theme.bg);

  // Fixed Good Karma entry above the scrollable category list.
  Rect karmaEntry = layout.settingsKarmaEntry();
  button(canvas, karmaEntry, "GOOD KARMA >", theme, false, true, u);

  const Rect scrollArea = layout.settingsScrollArea();
  canvas.clip(scrollArea);
  canvas.fill(scrollArea, theme.bg);
  SettingsRow rows[kMaxSettingsRows];
  const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
  const int areaBottom = scrollArea.y + scrollArea.h;
  for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
    const SettingsRow& row = rows[i];
    if (row.rect.y + row.rect.h <= scrollArea.y || row.rect.y >= areaBottom) continue;
    const int category = row.category;
    if (row.kind == 0) {
      const Rect box = inset(row.rect, 1 * u);
      panel(canvas, box, theme, theme.card, theme.outline);
      if (ui.settingsOpen[category]) {
        canvas.fill({box.x, box.y, 3 * u, box.h}, theme.amber);
      }
      const int indicatorW = 10 * u;
      const int summaryW = 58 * u;
      const int titleW = std::max(24 * u, box.w - indicatorW - summaryW - 10 * u);
      canvas.text({box.x + 6 * u, box.y, titleW, box.h},
                  kCategoryTitles[category], theme.ink, theme.card, u);
      canvas.text({box.x + box.w - indicatorW - summaryW - 2 * u, box.y,
                   summaryW, box.h},
                  categorySummary(category, snapshot, ui), theme.muted, theme.card,
                  u, true);
      canvas.textCentered({box.x + box.w - indicatorW, box.y, indicatorW, box.h},
                          ui.settingsOpen[category] ? "-" : "+", theme.ink,
                          theme.card, u);
    } else if (row.kind == 1) {
      canvas.fill(row.rect, theme.card);
      canvas.fill({row.rect.x, row.rect.y + row.rect.h - 1, row.rect.w, 1},
                  theme.divider);
      const char* label = "";
      Action action = Action::None;
      fieldLabel(category, row.index, &label, &action);
      char value[40];
      fieldValue(category, row.index, snapshot, ui, value, sizeof(value));
      const int leftPad = 10 * u;
      const bool actionable = action != Action::None &&
                              fieldActionEnabled(action, snapshot);
      if (actionable) {
        int pillW = static_cast<int>(std::strlen(value)) * 8 * u + 8 * u;
        if (pillW < 32 * u) pillW = 32 * u;
        const int maxPill = row.rect.w * 58 / 100;
        if (pillW > maxPill) pillW = maxPill;
        const int pillH = 14 * u;
        const int pillX = row.rect.x + row.rect.w - pillW - 4 * u;
        const int pillY = row.rect.y + (row.rect.h - pillH) / 2;
        canvas.text({row.rect.x + leftPad, row.rect.y,
                     std::max(16 * u, pillX - row.rect.x - leftPad - 3 * u),
                     row.rect.h},
                    label, theme.ink, theme.card, u);
        button(canvas, {pillX, pillY, pillW, pillH}, value, theme, true, true, u);
      } else {
        const bool info = fieldIsInfo(category, row.index) &&
                          !(action == Action::Export);
        const int labelW = row.rect.w * 50 / 100 - leftPad;
        const int valueX = row.rect.x + row.rect.w * 50 / 100;
        const int valueW = row.rect.w * 50 / 100 - 4 * u;
        canvas.text({row.rect.x + leftPad, row.rect.y, labelW, row.rect.h},
                    label, theme.ink, theme.card, u);
        canvas.text({valueX, row.rect.y, valueW, row.rect.h}, value,
                    info ? theme.ink : theme.muted, theme.card, u, true);
      }
    } else if (row.kind == 2) {
      const Rect box{row.rect.x + 8 * u, row.rect.y, row.rect.w - 8 * u,
                     row.rect.h};
      panel(canvas, box, theme, theme.elevated, theme.outline);
      const int api = row.index;
      canvas.text({box.x + 6 * u, box.y, box.w - 24 * u, box.h},
                  kApiTitles[api], theme.ink, theme.elevated, u);
      canvas.textCentered({box.x + box.w - 16 * u, box.y, 14 * u, box.h},
                          ui.apiOpen[api] ? "-" : "+", theme.amber,
                          theme.elevated, u);
    } else {
      const Rect line{row.rect.x + 12 * u, row.rect.y, row.rect.w - 16 * u,
                      row.rect.h};
      canvas.fill(line, theme.card);
      canvas.fill({line.x, line.y + line.h - 1, line.w, 1}, theme.divider);
      const int api = row.index / kApiFieldCount;
      const int field = row.index % kApiFieldCount;
      const char* label = field == 0 ? "Status" : "Credentials";
      char value[32];
      if (field == 0) {
        std::snprintf(value, sizeof(value), "NOT IMPLEMENTED");
      } else {
        std::snprintf(value, sizeof(value), "NOT STORED");
      }
      canvas.text({line.x + 4 * u, line.y, line.w * 42 / 100, line.h},
                  label, theme.ink, theme.card, u);
      canvas.text({line.x + line.w * 42 / 100, line.y,
                   line.w * 58 / 100 - 4 * u, line.h},
                  value, field == 1 ? theme.ink : theme.muted, theme.card, u,
                  true);
      (void)api;
    }
  }
  scrollbar(canvas, scrollArea, settingsTotalHeight(layout, ui), ui.scroll[static_cast<int>(Page::Settings)],
            u, theme);
  canvas.clearClip();
}

void drawGoodKarmaPage(Canvas& canvas, const ScreenLayout& layout,
                       const Snapshot& snapshot, const Theme& theme) {
  const int u = layout.unit;
  canvas.clip(layout.content);
  canvas.fill(layout.content, theme.bg);
  const Rect status = layout.karmaStatusRow();
  panel(canvas, status, theme, theme.card, theme.outline);
  canvas.fill({status.x, status.y, 3 * u, status.h}, theme.amber);
  canvas.text({status.x + 8 * u, status.y, status.w * 48 / 100, status.h},
              "GOOD KARMA", theme.ink, theme.card, u);
  char value[64];
  if (snapshot.karmaApUp && snapshot.karmaTarget[0]) {
    std::snprintf(value, sizeof(value), "AP: %.20s", snapshot.karmaTarget);
  } else if (snapshot.karmaApUp) {
    std::snprintf(value, sizeof(value), "ATTACKING");
  } else {
    std::snprintf(value, sizeof(value), "%s %u",
                  snapshot.karmaCollecting ? "COLLECT" : "IDLE",
                  snapshot.karmaCollecting ? snapshot.karmaCount
                                           : snapshot.karmaProbes);
  }
  canvas.text({status.x + status.w * 44 / 100, status.y,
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
    const int textW = box.w - inner * 2 - markerW;
    const int half = box.h / 2;
    char line[64];
    if (item.ssid[0]) {
      std::snprintf(line, sizeof(line), "%.32s", item.ssid);
    } else {
      std::snprintf(line, sizeof(line), "NO PROBES");
    }
    canvas.text({textX, box.y + inner, textW, half - inner},
                line, item.ssid[0] ? theme.ink : theme.muted, theme.card, u);
    if (item.ssid[0]) {
      std::snprintf(line, sizeof(line), "%u probes", item.probes);
    } else {
      std::snprintf(line, sizeof(line), "slot %d empty",
                    static_cast<int>(snapshot.karmaOffset) + i + 1);
    }
    canvas.text({textX, box.y + half, textW, half - inner},
                line, theme.muted, theme.card, u);
    canvas.textCentered({textX + textW, box.y, markerW, box.h},
                        item.selected ? "[>]" : "[ ]",
                        item.selected ? theme.ink : theme.muted, theme.card, u);
  }

  const char* labels[] = {"<", snapshot.karmaApUp ? "STOP" : "GO", ">"};
  for (int i = 0; i < 3; ++i) {
    const Rect box = inset(layout.karmaButton(i), 2 * u);
    button(canvas, box, labels[i], theme, i == 1, true, u);
  }
  canvas.clearClip();
}

void drawConfirm(Canvas& canvas, const ScreenLayout& layout, const Theme& theme) {
  const int u = layout.unit;
  canvas.clearClip();
  canvas.fill({0, 0, layout.width, layout.height}, theme.bg);
  const Rect box = layout.confirmDialog();
  panel(canvas, box, theme, theme.card, theme.amber);
  canvas.fill({box.x, box.y, box.w, 3 * u}, theme.amber);
  canvas.textCentered({box.x + 8 * u, box.y + 8 * u, box.w - 16 * u, 16 * u},
                      "RESTART DEVICE?", theme.ink, theme.card, u);
  canvas.textCentered({box.x + 8 * u, box.y + 30 * u, box.w - 16 * u, 12 * u},
                      "Scanning pauses briefly.", theme.muted, theme.card, u);
  canvas.textCentered({box.x + 8 * u, box.y + 44 * u, box.w - 16 * u, 12 * u},
                      "Configuration is kept.", theme.muted, theme.card, u);
  const Rect cancel = layout.confirmButton(false);
  const Rect confirm = layout.confirmButton(true);
  button(canvas, cancel, "CANCEL", theme, false, true, u);
  button(canvas, confirm, "RESTART", theme, true, true, u);
}

}  // namespace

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
    case Page::Overview: drawOverview(canvas, layout, snapshot, ui, theme); break;
    case Page::Map: drawMapPage(canvas, layout, snapshot, ui, theme); break;
    case Page::Devices: drawDevicesPage(canvas, layout, snapshot, theme); break;
    case Page::Logs: drawLogsPage(canvas, layout, snapshot, ui, theme); break;
    case Page::Settings:
      drawSettingsPage(canvas, layout, snapshot, ui, theme);
      break;
    case Page::GoodKarma: drawGoodKarmaPage(canvas, layout, snapshot, theme); break;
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
                             Action::TabSettings};
  for (int i = 0; i < 5; ++i) {
    if (layout.tab(i).contains(x, y)) return tabs[i];
  }
  const int u = layout.unit;
  (void)u;
  switch (ui.page) {
    case Page::Overview: {
      const Action quick[] = {Action::ToggleWifi, Action::ToggleBle,
                              Action::ToggleActive};
      if (!layout.content.contains(x, y)) break;
      for (int i = 0; i < 3; ++i) {
        if (overviewQuickButton(layout, ui, i).contains(x, y)) return quick[i];
      }
      break;
    }
    case Page::Map: {
      const Action filters[] = {Action::MapFilterAll, Action::MapFilterWifi,
                                Action::MapFilterBle, Action::MapFilterOpen};
      for (int i = 0; i < 4; ++i) {
        if (layout.mapFilterChip(i).contains(x, y)) return filters[i];
      }
      break;
    }
    case Page::Devices: {
      const Action filters[] = {Action::DeviceFilterAll, Action::DeviceFilterWifi,
                                Action::DeviceFilterBle};
      for (int i = 0; i < 3; ++i) {
        if (layout.deviceFilterChip(i).contains(x, y)) return filters[i];
      }
      if (layout.deviceListArea().contains(x, y)) {
        const int row = layout.deviceRowAt(y);
        const int visible = layout.deviceVisibleRows();
        const unsigned remaining = snapshot.deviceRecords > snapshot.deviceOffset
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
      const bool canNext = snapshot.deviceRecords >
                           snapshot.deviceOffset +
                               static_cast<unsigned>(layout.deviceVisibleRows());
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
      if (layout.settingsKarmaEntry().contains(x, y)) return Action::GoodKarma;
      const Rect scrollArea = layout.settingsScrollArea();
      if (!scrollArea.contains(x, y)) break;
      SettingsRow rows[kMaxSettingsRows];
      const int count = buildSettingsRows(layout, ui, snapshot, rows, kMaxSettingsRows);
      for (int i = 0; i < count && i < kMaxSettingsRows; ++i) {
        const SettingsRow& row = rows[i];
        if (!row.rect.contains(x, y)) continue;
        if (row.kind == 0) return Action::SettingsCategory;
        if (row.kind == 1 && row.action != Action::None &&
            fieldActionEnabled(row.action, snapshot)) {
          return row.action;
        }
        if (row.kind == 2) return Action::SettingsApiToggle;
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
    if (row.kind == 0 && y >= row.rect.y && y < row.rect.y + row.rect.h) {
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
    if (row.kind == 2 && y >= row.rect.y && y < row.rect.y + row.rect.h) {
      return row.index;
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
      contentHeight = settingsTotalHeight(layout, ui);
      viewportHeight = layout.settingsScrollArea().h;
      break;
    case Page::Devices:
    case Page::GoodKarma:
      return 0;
  }
  (void)snapshot;
  return std::max(0, contentHeight - viewportHeight);
}

void clampScroll(const ScreenLayout& layout, UiState& ui,
                 const Snapshot& snapshot) {
  const int index = static_cast<int>(ui.page);
  const int maximum = maxScroll(layout, ui, snapshot);
  if (ui.scroll[index] < 0) ui.scroll[index] = 0;
  if (ui.scroll[index] > maximum) ui.scroll[index] = static_cast<std::int16_t>(maximum);
}

}  // namespace figlicious::ui
