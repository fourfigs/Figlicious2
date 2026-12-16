#pragma once

#include <cstdint>

namespace figlicious::bsp {
class Display;
}

namespace figlicious::ui {

// Destinations. GoodKarma is a sub-page reached from Settings; the fixed
// footer keeps the Settings destination highlighted while it is open.
enum class Page : std::uint8_t {
  Overview,
  Map,
  Devices,
  Logs,
  Settings,
  GoodKarma
};

enum class Action : std::uint8_t {
  None,
  TabOverview,
  TabMap,
  TabDevices,
  TabLogs,
  TabSettings,
  MapFilterAll,
  MapFilterWifi,
  MapFilterBle,
  MapFilterOpen,
  DeviceFilterAll,
  DeviceFilterWifi,
  DeviceFilterBle,
  DevicePrevious,
  DeviceNext,
  DeviceRow,
  Export,
  GoodKarma,
  KarmaPrevious,
  KarmaNext,
  KarmaAttack,
  KarmaFirst,
  KarmaSecond,
  SettingsCategory,
  SettingsApiToggle,
  ToggleWifi,
  ToggleBle,
  ToggleActive,
  ToggleTheme,
  Calibrate,
  RestartPrompt,
  ConfirmRestart,
  CancelRestart
};

inline constexpr int kSettingsCategoryCount = 13;
inline constexpr int kSettingsApiCount = 3;
inline constexpr int kMaxDeviceRows = 12;

struct Snapshot {
  bool wifiEnabled{true}, bleEnabled{true}, wifiUp{false}, bleUp{false}, sdUp{false};
  bool activeScan{false}, darkTheme{false};
  std::uint32_t wifi{0}, ble{0}, rid{0}, drops{0}, heap{0}, stack{0};
  std::uint32_t uptimeSeconds{0};
  bool hasWifiSignal{false}, hasBleSignal{false};
  int wifiRssi{0}, bleRssi{0};
  char latestWifi[33]{}, latestBle[33]{}, message[48]{};

  struct DeviceItem {
    char name[33]{};
    char address[18]{};
    int rssi{0};
    unsigned channel{0};
    bool hidden{false};
    bool ble{false};
    bool open{false};
  };
  DeviceItem deviceItems[kMaxDeviceRows]{};
  unsigned deviceOffset{0}, deviceRecords{0}, wifiRecords{0}, bleRecords{0};
  std::uint8_t deviceFilter{0};  // 0 all, 1 Wi-Fi, 2 BLE

  struct KarmaItem {
    char ssid[33]{};
    unsigned probes{0};
    bool selected{false};
  };
  KarmaItem karmaItems[2]{};
  unsigned karmaCount{0}, karmaProbes{0}, karmaClients{0}, karmaOffset{0};
  int karmaSelected{-1};
  bool karmaCollecting{false}, karmaApUp{false};
  char karmaTarget[33]{};
};

inline int signalLength(int rssi, int maxLength) {
  if (rssi <= -100) return 0;
  if (rssi >= -30) return maxLength;
  return (rssi + 100) * maxLength / 70;
}

struct Rect {
  int x, y, w, h;

  bool contains(int px, int py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
  }
};

struct UiState {
  Page page{Page::Overview};
  std::int16_t scroll[6]{};
  bool settingsOpen[kSettingsCategoryCount]{};
  bool apiOpen[kSettingsApiCount]{};
  std::uint8_t mapFilter{0};  // 0 all, 1 Wi-Fi, 2 BLE, 3 open
  bool confirmRestart{false};
};

struct ScreenLayout {
  int width, height, unit;
  Rect header, status, content, footer;

  explicit ScreenLayout(int w, int h)
      : width(w),
        height(h),
        unit((w >= 640 && h >= 480) ? 2 : 1),
        header{0, 0, w, 54 * unit},
        status{0, 40 * unit, w, 14 * unit},
        content{8 * unit, 58 * unit, w - 16 * unit, h - 106 * unit},
        footer{0, h - 44 * unit, w, 44 * unit} {}

  Rect tab(int index) const {
    const int left = width * index / 5;
    const int right = width * (index + 1) / 5;
    return {left, footer.y, right - left, footer.h};
  }

  // Fixed filter row + scrollable list + paging bar on the Devices page.
  Rect deviceFilterRow() const {
    return {content.x, content.y, content.w, 22 * unit};
  }
  Rect deviceFilterChip(int index) const {
    const Rect row = deviceFilterRow();
    const int left = row.x + row.w * index / 3;
    const int right = row.x + row.w * (index + 1) / 3;
    return {left, row.y, right - left, row.h};
  }
  Rect deviceListArea() const {
    const int top = content.y + 24 * unit;
    const int bottom = content.y + content.h - 24 * unit;
    return {content.x, top, content.w, bottom - top};
  }
  int deviceVisibleRows() const {
    const Rect area = deviceListArea();
    int rows = area.h / (18 * unit);
    if (rows < 1) rows = 1;
    if (rows > kMaxDeviceRows) rows = kMaxDeviceRows;
    return rows;
  }
  Rect deviceListRow(int index) const {
    const Rect area = deviceListArea();
    const int rows = deviceVisibleRows();
    const int top = area.y + area.h * index / rows;
    const int bottom = area.y + area.h * (index + 1) / rows;
    return {area.x, top, area.w, bottom - top};
  }
  int deviceRowAt(int y) const {
    const Rect area = deviceListArea();
    if (y < area.y || y >= area.y + area.h) return -1;
    const int rows = deviceVisibleRows();
    int index = (y - area.y) * rows / area.h;
    if (index < 0) index = 0;
    if (index >= rows) index = rows - 1;
    return index;
  }
  Rect deviceButtonBar() const {
    return {content.x, content.y + content.h - 24 * unit, content.w, 24 * unit};
  }
  Rect devicePrevButton() const {
    const Rect bar = deviceButtonBar();
    return {bar.x, bar.y, bar.w * 30 / 100, bar.h};
  }
  Rect deviceNextButton() const {
    const Rect bar = deviceButtonBar();
    const int left = bar.x + bar.w * 70 / 100;
    return {left, bar.y, bar.x + bar.w - left, bar.h};
  }

  // Settings page: fixed Good Karma entry, scrollable category list.
  Rect settingsKarmaEntry() const {
    return {content.x, content.y, content.w, 22 * unit};
  }
  Rect settingsScrollArea() const {
    const int top = content.y + 26 * unit;
    return {content.x, top, content.w, content.y + content.h - top};
  }

  // Restart confirmation dialog geometry.
  Rect confirmDialog() const {
    const int w = (width - 32 * unit < 224 * unit) ? width - 32 * unit : 224 * unit;
    const int h = (height - 32 * unit < 104 * unit) ? height - 32 * unit : 104 * unit;
    return {(width - w) / 2, (height - h) / 2, w, h};
  }
  Rect confirmButton(bool confirm) const {
    const Rect box = confirmDialog();
    const int pad = 8 * unit;
    const int gap = 6 * unit;
    const int buttonWidth = (box.w - pad * 2 - gap) / 2;
    const int y = box.y + box.h - 28 * unit;
    return {confirm ? box.x + pad + buttonWidth + gap : box.x + pad, y,
            buttonWidth, 22 * unit};
  }

  // Fixed filter row at the top of the Map page; the lower area scrolls.
  Rect mapFilterRow() const {
    return {content.x, content.y, content.w, 22 * unit};
  }
  Rect mapFilterChip(int index) const {
    const Rect row = mapFilterRow();
    const int left = row.x + row.w * index / 4;
    const int right = row.x + row.w * (index + 1) / 4;
    return {left, row.y, right - left, row.h};
  }
  Rect mapScrollArea() const {
    const int top = content.y + 24 * unit;
    return {content.x, top, content.w, content.y + content.h - top};
  }

  // Good Karma sub-page: status card, two selectable probe rows, button bar.
  Rect karmaStatusRow() const {
    return {content.x, content.y, content.w, 28 * unit};
  }
  Rect karmaItemRow(int index) const {
    const Rect status = karmaStatusRow();
    const Rect buttons = karmaButtonBar();
    const int top = status.y + status.h + 4 * unit;
    const int bottom = buttons.y - 4 * unit;
    const int height = bottom - top;
    const int rowTop = top + height * index / 2;
    const int rowBottom = top + height * (index + 1) / 2;
    return {content.x, rowTop, content.w, rowBottom - rowTop};
  }
  Rect karmaButtonBar() const {
    return {content.x, content.y + content.h - 28 * unit, content.w, 28 * unit};
  }
  Rect karmaButton(int index) const {
    const Rect bar = karmaButtonBar();
    const int left = bar.x + bar.w * index / 3;
    const int right = bar.x + bar.w * (index + 1) / 3;
    return {left, bar.y, right - left, bar.h};
  }
};

// Returns an ESP-IDF error code without requiring hardware headers here.
int drawAppScreen(bsp::Display& display, const Snapshot& snapshot,
                  const UiState& ui, bool fullRedraw = true);
int drawSplash(bsp::Display& display);

Action actionAt(const ScreenLayout& layout, const UiState& ui,
                const Snapshot& snapshot, int x, int y);
int settingsCategoryAt(const ScreenLayout& layout, const UiState& ui,
                       const Snapshot& snapshot, int y);
int settingsApiAt(const ScreenLayout& layout, const UiState& ui,
                  const Snapshot& snapshot, int y);
int maxScroll(const ScreenLayout& layout, const UiState& ui,
              const Snapshot& snapshot);
void clampScroll(const ScreenLayout& layout, UiState& ui,
                 const Snapshot& snapshot);

}  // namespace figlicious::ui
