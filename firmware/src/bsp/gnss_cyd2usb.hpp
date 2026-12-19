// GNSS driver for CYD2USB (HaleHound wiring):
// GNSS TX -> GPIO1 (UART0 RX), receive-only.
// Requires console handoff: release UART0 from console, use as RX-only.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "core/gps/nmea_parser.hpp"
#include "driver/uart.h"
#include "esp_err.h"

namespace figlicious::bsp {

class GnssCyd2Usb final {
public:
  struct Config {
    uint32_t baud = 38400;  // LC29 common default; auto-detect sequence runs
    std::size_t rxBufferSize = 1024;
    // Auto-detect sequence: try each baud for 2s
    const uint32_t* autoBaudList = nullptr;  // default: {9600, 38400, 115200}
    std::size_t autoBaudCount = 0;

    Config() = default;
  };

  enum class State : std::uint8_t {
    Disabled = 0,
    DetectingBaud,
    NoReceiver,
    ReceivingNoFix,
    Fix2D,
    Fix3D,
  };

  explicit GnssCyd2Usb(Config cfg = {});
  ~GnssCyd2Usb();

  // Acquire GPIO1 from console, start UART0 RX-only
  esp_err_t begin();
  // Release GPIO1 back to console, restore full UART0
  void end();

  // Call periodically from app task to process received lines
  void poll();

  State state() const noexcept { return state_; }
  const core::NmeaFix& lastFix() const noexcept { return lastFix_; }
  const core::NmeaStats& stats() const noexcept { return stats_; }

private:
  bool tryBaud(uint32_t baud);
  void processLine(std::string_view line);
  void setState(State s);

  Config cfg_;
  core::NmeaParser parser_;
  core::NmeaFix lastFix_{};
  core::NmeaStats stats_{};
  State state_ = State::Disabled;
  uint32_t currentBaud_ = 38400;
  bool consoleReleased_ = false;
  std::size_t baudIndex_ = 0;
  uint32_t lastBaudSwitch_ = 0;
  // Line buffer for poll()
  char lineBuf_[256];
  std::size_t lineLen_ = 0;
};

} // namespace figlicious::bsp