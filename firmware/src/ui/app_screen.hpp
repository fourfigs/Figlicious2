#pragma once

#include <cstdint>

namespace figlicious::bsp {
class Display;
}

namespace figlicious::ui {

enum class Page : std::uint8_t { Home, Wifi, Ble, Settings, Tracker, GoodKarma };
enum class Action : std::uint8_t {
  None, Home, Wifi, Ble, Settings, Tracker, GoodKarma, ToggleWifi, ToggleBle,
  ToggleActive, WifiPrevious, WifiNext, WifiFirst, WifiSecond, Export, Calibrate
};

struct Snapshot {
  bool wifiEnabled{true}, bleEnabled{true}, wifiUp{false}, bleUp{false}, sdUp{false};
  bool activeScan{false};
  std::uint32_t wifi{0}, ble{0}, rid{0}, drops{0}, heap{0}, stack{0};
  bool hasWifiSignal{false}, hasBleSignal{false};
  int wifiRssi{0}, bleRssi{0};
  char latestWifi[33]{}, latestBle[33]{}, message[48]{};
  struct WifiItem { char ssid[33]{}, bssid[18]{}; bool hidden{false}; };
  WifiItem wifiItems[2]{};
  unsigned wifiOffset{0}, wifiRecords{0};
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

struct ScreenLayout {
  int width, height, unit;
  Rect header, navigation, content, footer;

  explicit ScreenLayout(int w, int h)
      : width(w), height(h),
        unit((w >= 640 && h >= 480) ? 2 : 1),
        header{0, 0, w, 44 * unit},
        navigation{0, 44 * unit, w, 28 * unit},
        content{6 * unit, 76 * unit, w - 12 * unit, h - 96 * unit},
        footer{0, h - 16 * unit, w, 16 * unit} {}

  Rect tab(int index) const {
    const int left = width * index / 5;
    const int right = width * (index + 1) / 5;
    return {left, navigation.y, right - left, navigation.h};
  }

  Rect row(int index, int count) const {
    const int top = content.y + content.h * index / count;
    const int bottom = content.y + content.h * (index + 1) / count;
    return {content.x, top, content.w, bottom - top};
  }
  Rect wifiButton(int index) const {
    const Rect r = row(3, 4);
    const int left = r.x + r.w * index / 3;
    const int right = r.x + r.w * (index + 1) / 3;
    return {left, r.y, right - left, r.h};
  }
};

inline Action actionAt(const ScreenLayout& layout, Page page, int x, int y) {
  if (layout.width < 240 || layout.height < 240) return Action::None;
  constexpr Action tabs[] = {Action::Home, Action::Wifi, Action::Ble,
                             Action::Settings, Action::Tracker};
  for (int i = 0; i < 5; ++i) {
    if (layout.tab(i).contains(x, y)) return tabs[i];
  }
  if (page == Page::Wifi) {
    if (layout.row(1, 4).contains(x, y)) return Action::WifiFirst;
    if (layout.row(2, 4).contains(x, y)) return Action::WifiSecond;
    constexpr Action buttons[] = {Action::WifiPrevious, Action::WifiNext,
                                  Action::GoodKarma};
    for (int i = 0; i < 3; ++i)
      if (layout.wifiButton(i).contains(x, y)) return buttons[i];
  }
  if (page == Page::GoodKarma && layout.row(3, 4).contains(x, y))
    return Action::Wifi;
  if (page == Page::Settings) {
    constexpr Action settings[] = {Action::ToggleWifi, Action::ToggleBle,
                                   Action::ToggleActive, Action::Export, Action::Calibrate};
    for (int i = 0; i < 5; ++i) {
      if (layout.row(i, 6).contains(x, y)) return settings[i];
    }
  }
  return Action::None;
}

// Returns an ESP-IDF error code without requiring hardware headers here.
int drawAppScreen(bsp::Display& display, const Snapshot& snapshot, Page page,
                  bool fullRedraw = true);
int drawSplash(bsp::Display& display);

}  // namespace figlicious::ui
