#pragma once

#include <cstdint>

namespace figlicious::bsp {
class Display;
}

namespace figlicious::ui {

// Destinations. GoodKarma is a sub-page reached from Settings > About
// Figlicious; the fixed footer keeps the Settings destination highlighted
// while it is open.
enum class Page : std::uint8_t {
  Overview,
  Map,
  Devices,
  Logs,
  Settings,
  GoodKarma,
  CollectionsEap,
  Gps
};

enum class Action : std::uint8_t {
  None,
  TabOverview,
  TabMap,
  TabDevices,
  TabLogs,
  TabSettings,
  TabGps,
  MapFilterAll,
  MapFilterWifi,
  MapFilterBle,
  MapFilterOpen,
  MapZoomIn,
  MapZoomOut,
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
  CollectionsEap,
  SettingsCategory,
  SettingsApiToggle,
  SettingsApiReveal,
  SettingsExpandAll,
  SettingsApply,
  SettingsDiscard,
  SettingsWifi,
  SettingsBle,
  SettingsActive,
  ThemeLight,
  ThemeDark,
  ToggleTheme,
  ToggleWifi,
  ToggleBle,
  ToggleActive,
  ToggleWardrive,
  ToggleLoRa,
  ToggleUpload,
  OverviewWifi,
  OverviewEdroneHome,
  OverviewBle,
  OverviewGameTime,
  Calibrate,
  RestartPrompt,
  ConfirmRestart,
  CancelRestart
};

inline constexpr int kSettingsCategoryCount = 13;
inline constexpr int kSettingsApiCount = 3;
inline constexpr int kMaxDeviceRows = 12;
// Reduced from 160 to fix stack overflow in settings page rendering.
// Each SettingsRow is ~24 bytes; 160 × 24 = 3.8KB per stack buffer.
// Multiple call sites (drawSettingsPage, maxScroll, actionAt, etc.)
// allocate this simultaneously during settings navigation, exhausting
// the ESP32's limited stack. 64 rows is more than enough for visible
// content on a 240×320 screen (~14 rows fit in the content area).
inline constexpr int kMaxSettingsRows = 64;

struct Snapshot {
  bool wifiEnabled{true}, bleEnabled{true}, wifiUp{false}, bleUp{false}, sdUp{false};
  bool activeScan{false}, darkTheme{false};
  std::uint32_t wifi{0}, ble{0}, rid{0}, drops{0}, heap{0}, stack{0};
  std::uint32_t uptimeSeconds{0};
  bool hasWifiSignal{false}, hasBleSignal{false};
  int wifiRssi{0}, bleRssi{0};
  char latestWifi[33]{}, latestBle[33]{}, message[48]{};

  // Opening-dashboard status (populated by Runtime in main.cpp)
  std::uint8_t batteryPercent{255};  // 0-100, 255 = unknown/no monitor
  bool wardriveActive{false};        // Wardrive scan running
  bool loraActive{false};            // LoRa scan running
  bool uploadActive{false};          // Wardrive API uploads active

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
  unsigned wifiOpenRecords{0};
  std::uint8_t deviceFilter{0};  // 0 all, 1 Wi-Fi, 2 BLE
  // Session discovery trend (oldest -> newest) for the Overview chart.
  unsigned historyWifi[12]{};
  unsigned historyBle[12]{};
  std::uint8_t historyCount{0};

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

  // GPS fix data (populated by Runtime from GnssCyd2Usb / NmeaParser)
  bool gpsEnabled{false};          // GPS receiver enabled
  bool gpsHasFix{false};           // GPS has a valid fix
  double gpsLatitude{0.0};         // Decimal degrees
  double gpsLongitude{0.0};        // Decimal degrees
  double gpsAltitude{0.0};         // Meters above sea level
  double gpsSpeed{0.0};            // km/h
  double gpsCourse{0.0};           // Degrees (0-360)
  int gpsSatellites{0};            // Number of satellites
  double gpsHdop{0.0};             // Horizontal dilution of precision
  int gpsFixQuality{0};            // 0=none, 1=GPS, 2=DGPS, 4=RTK fixed, 5=RTK float
  char gpsStatusText[16]{};        // "NO FIX", "2D", "3D", "SEARCHING"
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
  bool apiReveal[kSettingsApiCount]{};
  // Pending Settings edits; -1 means "use current runtime value".
  std::int8_t wifiDraft{-1};
  std::int8_t bleDraft{-1};
  std::int8_t activeDraft{-1};
  std::uint8_t mapFilter{0};  // 0 all, 1 Wi-Fi, 2 BLE, 3 open
  std::uint8_t mapZoom{1};    // 1x, 2x, 3x
  bool confirmRestart{false};
};

inline bool effectiveWifi(const Snapshot& snapshot, const UiState& ui) {
  return ui.wifiDraft >= 0 ? ui.wifiDraft != 0 : snapshot.wifiEnabled;
}
inline bool effectiveBle(const Snapshot& snapshot, const UiState& ui) {
  return ui.bleDraft >= 0 ? ui.bleDraft != 0 : snapshot.bleEnabled;
}
inline bool effectiveActive(const Snapshot& snapshot, const UiState& ui) {
  return ui.activeDraft >= 0 ? ui.activeDraft != 0 : snapshot.activeScan;
}
inline int settingsPendingChanges(const Snapshot& snapshot, const UiState& ui) {
  int pending = 0;
  if (effectiveWifi(snapshot, ui) != snapshot.wifiEnabled) ++pending;
  if (effectiveBle(snapshot, ui) != snapshot.bleEnabled) ++pending;
  if (effectiveActive(snapshot, ui) != snapshot.activeScan) ++pending;
  return pending;
}

struct ScreenLayout {
  int width, height, unit;
  Rect header, status, content, footer;

  explicit ScreenLayout(int w, int h)
      : width(w),
        height(h),
        unit((w >= 640 && h >= 480) ? 2 : 1),
        header{0, 0, w, 58 * unit},
        status{0, 42 * unit, w, 15 * unit},
        content{8 * unit, 61 * unit, w - 16 * unit, h - 61 * unit - 42 * unit},
        footer{0, h - 42 * unit, w, 42 * unit} {}

  Rect tab(int index) const {
    const int left = width * index / 6;
    const int right = width * (index + 1) / 6;
    return {left, footer.y, right - left, footer.h};
  }

  // Devices page: heading + compact search + filter row stay fixed above a
  // paged discovery list; the paging bar sits just above the footer.
  Rect deviceHeading() const {
    return {content.x, content.y, content.w, 20 * unit};
  }
  Rect deviceSearchRow() const {
    return {content.x, content.y + 20 * unit, content.w, 20 * unit};
  }
  Rect deviceFilterRow() const {
    return {content.x, content.y + 42 * unit, content.w, 20 * unit};
  }
  Rect deviceFilterChip(int index) const {
    const int gap = 2 * unit;
    const int chipW = (content.w - gap * 2) / 3;
    return {content.x + index * (chipW + gap), deviceFilterRow().y, chipW,
            deviceFilterRow().h};
  }
  Rect deviceButtonBar() const {
    return {content.x, content.y + content.h - 22 * unit, content.w, 22 * unit};
  }
  Rect deviceListArea() const {
    const int top = content.y + 64 * unit;
    const int bottom = deviceButtonBar().y - 2 * unit;
    return {content.x, top, content.w, bottom - top};
  }
  int deviceVisibleRows() const {
    const Rect area = deviceListArea();
    int rows = area.h / (30 * unit);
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
  Rect devicePrevButton() const {
    const Rect bar = deviceButtonBar();
    return {bar.x, bar.y, bar.w * 26 / 100, bar.h};
  }
  Rect deviceNextButton() const {
    const Rect bar = deviceButtonBar();
    const int left = bar.x + bar.w * 74 / 100;
    return {left, bar.y, bar.x + bar.w - left, bar.h};
  }

  // Map page: heading and filter chips are fixed; the map and location
  // details scroll beneath them.
  Rect mapHeading() const {
    return {content.x, content.y, content.w, 20 * unit};
  }
  Rect mapFilterRow() const {
    return {content.x, content.y + 20 * unit, content.w, 20 * unit};
  }
  Rect mapFilterChip(int index) const {
    const int gap = 2 * unit;
    const int chipW = (content.w - gap * 3) / 4;
    return {content.x + index * (chipW + gap), mapFilterRow().y, chipW,
            mapFilterRow().h};
  }
  Rect mapScrollArea() const {
    const int top = content.y + 42 * unit;
    return {content.x, top, content.w, content.y + content.h - top};
  }
  Rect mapBox(const UiState& ui) const {
    const Rect area = mapScrollArea();
    return {area.x,
            area.y - static_cast<int>(ui.scroll[static_cast<int>(Page::Map)]),
            area.w, 150 * unit};
  }
  Rect mapZoomButton(const UiState& ui, bool zoomIn) const {
    const Rect box = mapBox(ui);
    const int size = 18 * unit;
    const int x = box.x + box.w - size - 4 * unit;
    const int y = box.y + 5 * unit + (zoomIn ? 0 : (size + 2 * unit));
    return {x, y, size, size};
  }

  // Settings page: the heading, search hint, configuration row, category
  // cards, nested API accordions and the Apply block all scroll under the
  // fixed header and above the footer.
  Rect settingsScrollArea() const { return content; }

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
int settingsApiRevealAt(const ScreenLayout& layout, const UiState& ui,
                        const Snapshot& snapshot, int y);
Rect logsExportButton(const ScreenLayout& layout, const UiState& ui);
Rect settingsApplyButton(const ScreenLayout& layout, const UiState& ui,
                         const Snapshot& snapshot);
Rect settingsDiscardButton(const ScreenLayout& layout, const UiState& ui,
                           const Snapshot& snapshot);
Rect settingsExpandAllButton(const ScreenLayout& layout, const UiState& ui,
                             const Snapshot& snapshot);
int maxScroll(const ScreenLayout& layout, const UiState& ui,
              const Snapshot& snapshot);
void clampScroll(const ScreenLayout& layout, UiState& ui,
                 const Snapshot& snapshot);

}  // namespace figlicious::ui
