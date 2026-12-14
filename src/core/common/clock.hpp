// Injectable time source; keeps the core testable and free of UI event loops.
#pragma once

#include <chrono>

#include "core/common/types.hpp"

namespace figlicious::core {

class IClock {
 public:
  virtual ~IClock() = default;
  virtual SystemTime nowUtc() const = 0;
  virtual SteadyTime nowMonotonic() const = 0;
};

class SystemClock final : public IClock {
 public:
  SystemTime nowUtc() const override { return std::chrono::system_clock::now(); }
  SteadyTime nowMonotonic() const override { return std::chrono::steady_clock::now(); }
};

// Host/test clock. Not a substitute for a battery-backed RTC.
class ManualClock final : public IClock {
 public:
  ManualClock() = default;

  SystemTime nowUtc() const override { return utc_; }
  SteadyTime nowMonotonic() const override { return mono_; }

  void setUtc(SystemTime value) noexcept { utc_ = value; }
  void setMonotonic(SteadyTime value) noexcept { mono_ = value; }
  void advance(Milliseconds delta) noexcept {
    utc_ += delta;
    mono_ += delta;
  }

 private:
  SystemTime utc_{};
  SteadyTime mono_{};
};

}  // namespace figlicious::core
