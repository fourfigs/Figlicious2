#pragma once

#include <cstdint>

namespace figlicious::bsp {
class Display;
}

namespace figlicious::ui {

// Primary destinations mirror the six mockup footer tabs. Settings,
// GoodKarma, CollectionsEap and Gps remain reachable as secondary pages.
enum class Page : std::uint8_t {
  Overview,
  Wardrive,
  Wifi,
  Bluetooth,
  Drone,
  Lora,
  Settings,
  GoodKarma,
  CollectionsEap,
  Gps
};

inline constexpr int kPageCount = 10;

enum class Action : std::uint8_t {
  None,
  TabOverview,
  TabMap,
  TabDevices,
  TabLogs,
  TabSettings,
  TabGps,
  TabWardrive,
  TabWifi,
  TabBluetooth,
  TabDrone,
  TabLora,
  HeaderMenu,
  HeaderClose,
  HeaderWifi,
  HeaderBle,
  HeaderLora,
  OverviewLive,
  OverviewAllTime,
  OverviewRecent,
  RecentFilterAll,
  RecentFilterWifi,
  RecentFilterBle,
  RecentToggle,
  WardriveLive,
  WardriveMapTab,
  WardriveHistory,
  WifiDiscover,
  WifiChannels,
  WifiEapol,
  WifiTools,
  BleNearby,
  BleSignals,
  BleHistory,
  DroneRemoteId,
  DroneAlerts,
  DroneHistory,
  LoraStatus,
  LoraTraffic,
  LoraHistory,
  OpenGps,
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
  CancelRestart,
  GoingPublic,
  ConfirmGoingPublic,
  CancelGoingPublic,
  ConfirmReconnect,
  CancelReconnect,
  ConfirmDeauth,
  CancelDeauth,
  ConfirmEapolCapture,
  CancelEapolCapture,
  WifiStop
};

inline constexpr int kSettingsCategoryCount = 13;
inline constexpr int kSettingsApiCount = 3;
inline constexpr int kMaxDeviceRows = 12;
// Settings rows are stored in a shared static scratch buffer in
// app_screen.cpp instead of on the stack, so the full expanded settings tree
// fits without risking the ESP32's limited stack.
inline constexpr int kMaxSettingsRows = 160;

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
    char type[12]{};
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
  double wardriveDistanceMeters{0.0};
  unsigned sessionRuns{0};
  // Recent BLE RSSI samples for the Bluetooth signal trend card.
  int bleSignalHistory[12]{};
  std::uint8_t bleSignalHistoryCount{0};

  struct DroneItem {
    char remoteId[20]{};
    char type[16]{};
    char lastSeen[12]{};
    float distanceMeters{0.0f};
    float altitudeMeters{0.0f};
    int rssi{0};
  };
  DroneItem droneItems[6]{};
  std::uint8_t droneItemCount{0};

  // Optional LoRa telemetry (honest unavailable defaults when no module).
  bool loraModulePresent{false};
  char loraModule[16]{};
  int loraRssi{-127};
  float loraSnr{0.0f};
  bool loraLinkUp{false};
  std::uint8_t loraRx[16]{};
  std::uint8_t loraTx[16]{};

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
  bool labOnlyTestsEnabled{true};  // Lab-only test features enabled; set false when "going public"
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

  // EAPOL / handshake capture state
  bool eapolCapturing{false};      // EAPOL capture active
  bool eapolDeauthActive{false};   // Deauth transmission active
  std::uint32_t handshakesCaptured{0};  // Complete WPA handshakes captured
  std::uint32_t pmkidsCaptured{0};      // PMKIDs captured
  std::uint32_t deauthSent{0};     // Total deauth frames sent

  // EAPOL target list (up to 8 targets)
  struct EapolTargetItem {
    char bssid[18]{};              // "AA:BB:CC:DD:EE:FF"
    std::uint8_t channel{0};
    std::uint8_t state{0};         // EapolHandshakeState value
    bool pmkid{false};
    std::uint32_t m1{0}, m2{0}, m3{0}, m4{0};
    std::uint32_t deauthSent{0};
  };
  EapolTargetItem eapolTargets[8]{};
  std::uint8_t eapolTargetCount{0};
  std::uint8_t eapolChannel{0};    // Currently selected EAPOL channel

  // Selected target / client for EAPOL operations
  char eapolSelectedBssid[18]{};
  bool eapolHasTarget{false};
  char eapolSelectedClient[18]{};
  bool eapolHasClient{false};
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
  std::int16_t scroll[kPageCount]{};
  bool settingsOpen[kSettingsCategoryCount]{};
  bool apiOpen[kSettingsApiCount]{};
  bool apiReveal[kSettingsApiCount]{};
  // Pending Settings edits; -1 means "use current runtime value".
  std::int8_t wifiDraft{-1};
  std::int8_t bleDraft{-1};
  std::int8_t activeDraft{-1};
  std::uint8_t mapFilter{0};  // retained for legacy action compatibility
  std::uint8_t mapZoom{1};
  bool confirmRestart{false};
  bool confirmGoingPublic{false};
  bool confirmReconnect{false};
  bool headerMenuOpen{false};
  std::int8_t reconnectTargetIndex{-1};  // Index into deviceItems, -1 = none
  char reconnectStatus[32]{};            // "Connecting...", "Connected", "Failed"
  // EAPOL tab UI state
  bool eapolDeauthMode{true};           // true = deauth+handshake, false = deauth only
  bool eapolDeauthAll{false};           // deauth all on channel if no target selected
  std::int8_t eapolSelectedIndex{-1};   // Selected network index in EAPOL tab
  bool eapolLongPress{false};           // Long press detected on a row
  char eapolStatus[32]{};               // Status message for EAPOL tab
  bool confirmDeauth{false};            // Deauth confirmation dialog open
  bool confirmEapolCapture{false};      // EAPOL capture confirmation dialog open
  std::uint8_t eapolChannel{0};          // Selected channel for EAPOL capture (0 = all)
  bool recentExpanded{true};
  std::uint8_t overviewTab{0};   // 0 Live, 1 All time, 2 Recent
  std::uint8_t recentFilter{0};  // 0 all, 1 Wi-Fi, 2 BLE
  std::uint8_t wardriveTab{0};   // 0 Live, 1 Map, 2 History
  std::uint8_t wifiTab{0};       // 0 Discover, 1 Channels, 2 EAPOL, 3 Tools
  std::uint8_t bleTab{0};        // 0 Nearby, 1 Signals, 2 History
  std::uint8_t droneTab{0};      // 0 Remote ID, 1 Alerts, 2 History
  std::uint8_t loraTab{0};       // 0 Status, 1 Traffic, 2 History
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
        header{0, 0, w, 44 * unit},
        status{0, 0, w, 0},
        content{4 * unit, 46 * unit, w - 8 * unit, h - 42 * unit - 48 * unit},
        footer{0, h - 42 * unit, w, 42 * unit} {}

  // Footer tabs are slightly wider for longer labels so "Overview" and
  // "Bluetooth" fit at 240 px without clipping.
  Rect tab(int index) const {
    static constexpr int kWeights[6] = {40, 40, 34, 46, 40, 40};
    int totalWeight = 0;
    int beforeWeight = 0;
    for (int i = 0; i < 6; ++i) totalWeight += kWeights[i];
    for (int i = 0; i < index && i < 6; ++i) beforeWeight += kWeights[i];
    const int left = width * beforeWeight / totalWeight;
    const int right =
        index >= 5 ? width : width * (beforeWeight + kWeights[index]) / totalWeight;
    return {left, footer.y, right - left, footer.h};
  }

  // Shared page chrome: fixed title row, sub-tab strip, and scrolling body.
  Rect pageTitle() const {
    return {content.x, content.y, content.w, 20 * unit};
  }
  Rect pageTabs() const {
    return {content.x, content.y + 20 * unit, content.w, 16 * unit};
  }
  Rect pageBody() const {
    const int top = content.y + 38 * unit;
    return {content.x, top, content.w, content.y + content.h - top};
  }
  Rect subTab(int index, int count) const {
    const Rect tabs = pageTabs();
    const int gap = unit;
    const int usable = tabs.w - gap * (count - 1);
    const int left = tabs.x + usable * index / count + gap * index;
    const int right = tabs.x + usable * (index + 1) / count + gap * index;
    return {left, tabs.y, right - left, tabs.h};
  }
  Rect headerBrand() const {
    const int hotspot = width / 2 < 140 * unit ? width / 2 : 140 * unit;
    return {0, 0, hotspot, header.h};
  }
  Rect headerChevron() const {
    const int size = 12 * unit;
    return {width - size - 4 * unit, (header.h - size) / 2, size, size};
  }
  Rect headerPopover() const {
    const int w = width - 4 * unit < 86 * unit ? width - 4 * unit : 86 * unit;
    return {width - w - 2 * unit, header.h - unit, w, 48 * unit};
  }
  Rect headerPopoverRow(int index) const {
    const Rect pop = headerPopover();
    const int pad = 3 * unit;
    const int rowH = (pop.h - pad * 2) / 4;
    return {pop.x + pad, pop.y + pad + index * rowH, pop.w - pad * 2, rowH};
  }
  Rect headerSwitch(int index) const {
    if (index == 3) return {};  // Settings row has no switch
    const Rect row = headerPopoverRow(index);
    const int w = 22 * unit;
    const int h = 10 * unit;
    return {row.x + row.w - w, row.y + (row.h - h) / 2, w, h};
  }
  Rect headerPopoverRect() const { return headerPopover(); }

  // Device tables on the Wi-Fi / Bluetooth pages share compact rows.
  Rect deviceListArea() const { return pageBody(); }
  int deviceVisibleRows() const {
    const int rows = deviceListArea().h / (15 * unit);
    return rows < 1 ? 1 : (rows > kMaxDeviceRows ? kMaxDeviceRows : rows);
  }
  Rect deviceListRow(int index) const {
    const Rect area = deviceListArea();
    return {area.x, area.y + 12 * unit + index * 15 * unit, area.w, 15 * unit};
  }
  int deviceRowAt(int y) const {
    const Rect area = deviceListArea();
    const int rel = y - (area.y + 12 * unit);
    if (rel < 0) return -1;
    const int index = rel / (15 * unit);
    return index >= 0 && index < kMaxDeviceRows ? index : -1;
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
// Redraws only the page body (and optionally the footer) without clearing the
// whole panel or repainting the brand banner. Used for touch/UI changes.
int drawAppScreenContent(bsp::Display& display, const Snapshot& snapshot,
                         const UiState& ui, bool redrawFooter);
// Refreshes live values in place. On the Overview page only cards whose data
// changed are repainted, so periodic updates do not flash the screen.
int drawAppScreenLive(bsp::Display& display, const Snapshot& snapshot,
                      const Snapshot& previous, const UiState& ui);
// Bitmask for drawAppScreenOverviewUpdate: touch interactions repaint only the
// affected Overview regions instead of blanking the whole content area.
inline constexpr std::uint8_t kOverviewDirtySummary = 1u << 0;
inline constexpr std::uint8_t kOverviewDirtyAllTime = 1u << 1;
inline constexpr std::uint8_t kOverviewDirtyChart = 1u << 2;
inline constexpr std::uint8_t kOverviewDirtyRecent = 1u << 3;
inline constexpr std::uint8_t kOverviewDirtyTabs = 1u << 4;
inline constexpr std::uint8_t kOverviewDirtyHeaderStrip = 1u << 5;
inline constexpr std::uint8_t kOverviewDirtyClearPopover = 1u << 6;
inline constexpr std::uint8_t kOverviewDirtyCards =
    kOverviewDirtySummary | kOverviewDirtyAllTime | kOverviewDirtyChart |
    kOverviewDirtyRecent;
int drawAppScreenOverviewUpdate(bsp::Display& display, const Snapshot& snapshot,
                                const UiState& ui, std::uint8_t mask);
// Header-only updates (quick-toggle popover open/close, chevron) for pages
// other than Overview, without repainting the page body.
inline constexpr std::uint8_t kHeaderDirtyChevron = 1u << 0;
inline constexpr std::uint8_t kHeaderDirtyPopover = 1u << 1;
int drawAppScreenHeaderUpdate(bsp::Display& display, const Snapshot& snapshot,
                              const UiState& ui, std::uint8_t mask);
// Granular touch/scroll update masks for non-Overview pages. Every path paints
// only the affected region (never a whole content/body background clear).
inline constexpr std::uint8_t kUiDirtyBody = 1u << 0;
inline constexpr std::uint8_t kUiDirtyTabs = 1u << 1;
inline constexpr std::uint8_t kUiDirtyFooter = 1u << 2;
inline constexpr std::uint8_t kUiDirtyHeader = 1u << 3;
inline constexpr std::uint8_t kUiDirtyPopover = 1u << 4;
inline constexpr std::uint8_t kUiDirtyPage = 1u << 5;
int drawAppScreenUpdate(bsp::Display& display, const Snapshot& snapshot,
                        const UiState& ui, std::uint8_t mask,
                        Page previousPage);
int drawSplash(bsp::Display& display);

Action actionAt(const ScreenLayout& layout, UiState& ui,
                const Snapshot& snapshot, int x, int y);
int settingsCategoryAt(const ScreenLayout& layout, const UiState& ui,
                       const Snapshot& snapshot, int y);
int settingsApiAt(const ScreenLayout& layout, const UiState& ui,
                  const Snapshot& snapshot, int y);
int settingsApiRevealAt(const ScreenLayout& layout, const UiState& ui,
                        const Snapshot& snapshot, int y);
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
