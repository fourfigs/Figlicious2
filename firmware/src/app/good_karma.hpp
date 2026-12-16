#pragma once

#include <cstddef>
#include <cstdint>

#include "core/common/result.hpp"
#include "core/wifi/GoodKarma.h"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::app {

class WifiRadio;

// Bridges the platform-neutral GoodKarmaEngine to the ESP-IDF radio. The
// service owns the collection/attack transition, but not the display.
class GoodKarmaService final {
 public:
  explicit GoodKarmaService(WifiRadio& radio) : radio_(radio) {}

  core::Status start();
  core::Status stop();
  core::Status select(std::size_t index);
  core::Status toggleAttack();

  // Called by the application worker for each validated probe observation.
  void observeProbe(const core::WifiProbeObservation& probe);

  // Advances the collection channel hop. Safe to call while attacking.
  void tick(std::uint32_t nowMs);

  bool collecting() const noexcept { return collecting_; }
  bool attacking() const noexcept { return attacking_; }
  const core::GoodKarmaEngine& engine() const noexcept { return engine_; }

 private:
  void beginCollection();
  void endCollection();

  WifiRadio& radio_;
  core::GoodKarmaEngine engine_{};
  std::uint32_t lastHopMs_{0};
  std::uint8_t hopIndex_{0};
  bool collecting_{false};
  bool attacking_{false};
};

}  // namespace figlicious::app
