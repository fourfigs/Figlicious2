// GPS fix model and observation-to-fix correlation.
//
// Evidence:
//   0x44ff8  "[GPS] Chars:%lu  Fix:%lu  Fail:%lu  Sats:%d  Valid:%d  HDOP:%.1f"
//   0x61d23  "GPS:??", 0x61d2a "GPS:..", 0x61d31 "GPS:2D",
//   0x61d38  "GPS:--", 0x61d3f "GPS:3D"
//   0x38b68  "GPS:NO FIX", 0x38f37 "GPS: No Fix"
//   0x5ac7f  "GPS   fix logged", 0x5ac90 "GPS   no fix"
//
// The no-fix policy default is RecordWithoutFix: the slices show records being
// emitted/displayed with a no-fix marker rather than silently discarded.
// Staleness thresholds are NOT present in the slices; 0 means "no limit".
// A receiver no-fix event invalidates older coordinates as an exact fix; the
// caller can opt into FixStatus::LastKnown explicitly.
#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

#include "core/common/types.hpp"

namespace figlicious::core {

enum class GpsFixType : std::uint8_t {
  None = 0,
  TwoD,
  ThreeD,
  Unknown,
};

enum class GpsNoFixReason : std::uint8_t {
  NoData = 0,
  NoNmea,
  WaitingForSatellites,
  InvalidFix,
  NoReceiver,
  Disabled,
  Unknown,
};

enum class GpsState : std::uint8_t {
  Disabled = 0,
  Searching,
  NoFix,
  TwoD,
  ThreeD,
  Unknown,
};

// Label mapping is grounded in the display strings:
//   0x61d31 "GPS:2D"         -> TwoD
//   0x61d3f "GPS:3D"         -> ThreeD
//   0x38b68 "GPS:NO FIX"     -> NoFix
//   0x38f37 "GPS: No Fix"    -> NoFix
//   0x61d23 "GPS:??"         -> Unknown
//   0x61d2a "GPS:.."         -> Searching (partial data) [INFERRED]
//   0x61d38 "GPS:--"         -> Disabled (no marker)   [INFERRED]
inline std::string_view toString(GpsFixType type) noexcept {
  switch (type) {
    case GpsFixType::None:
      return "NONE";
    case GpsFixType::TwoD:
      return "2D";
    case GpsFixType::ThreeD:
      return "3D";
    case GpsFixType::Unknown:
      break;
  }
  return "??";
}

inline std::string_view toString(GpsState state) noexcept {
  switch (state) {
    case GpsState::Disabled:
      return "--";
    case GpsState::Searching:
      return "..";
    case GpsState::NoFix:
      return "NO FIX";
    case GpsState::TwoD:
      return "2D";
    case GpsState::ThreeD:
      return "3D";
    case GpsState::Unknown:
      break;
  }
  return "??";
}

inline std::string_view toString(GpsNoFixReason reason) noexcept {
  switch (reason) {
    case GpsNoFixReason::NoData:
      return "no data";
    case GpsNoFixReason::NoNmea:
      return "no NMEA";
    case GpsNoFixReason::WaitingForSatellites:
      return "waiting for satellites";
    case GpsNoFixReason::InvalidFix:
      return "invalid fix";
    case GpsNoFixReason::NoReceiver:
      return "no receiver";
    case GpsNoFixReason::Disabled:
      return "disabled";
    case GpsNoFixReason::Unknown:
      break;
  }
  return "unknown";
}

struct GpsQuality {
  std::uint32_t chars{0};
  std::uint32_t fixes{0};
  std::uint32_t failures{0};
  int satellites{0};
  bool valid{false};
  float hdop{0.0F};
};

struct GpsFix {
  double latitude{0.0};
  double longitude{0.0};
  double altitudeMeters{0.0};
  double accuracyMeters{0.0};
  GpsFixType type{GpsFixType::None};
  GpsQuality quality{};
  SystemTime utc{};
  SteadyTime monotonic{};
  bool valid{false};

  bool hasCoordinates() const noexcept {
    return valid && type != GpsFixType::None &&
           std::isfinite(latitude) && std::isfinite(longitude) &&
           latitude >= -90.0 && latitude <= 90.0 &&
           longitude >= -180.0 && longitude <= 180.0;
  }

  // Age of this fix relative to a later observation. Negative means the fix
  // post-dates the observation; callers should not back-date it.
  Milliseconds ageAt(SystemTime observedAt) const noexcept {
    if (utc == SystemTime{}) {
      return Milliseconds{0};
    }
    return std::chrono::duration_cast<Milliseconds>(observedAt - utc);
  }
};

struct GpsStats {
  std::uint32_t chars{0};
  std::uint32_t fixes{0};
  std::uint32_t failures{0};
  int satellites{0};
  bool valid{false};
  float hdop{0.0F};
};

struct GpsNoFixEvent {
  GpsNoFixReason reason{GpsNoFixReason::Unknown};
  SystemTime at{};
  std::string detail{};
};

struct GpsStatus {
  GpsState state{GpsState::Disabled};
  GpsStats stats{};
  std::optional<GpsFix> lastFix{};
  GpsNoFixReason lastNoFixReason{GpsNoFixReason::Unknown};
  std::optional<SystemTime> lastUpdate{};
};

class GpsMonitor final {
 public:
  void onFix(const GpsFix& fix) {
    if (!fix.hasCoordinates()) {
      onNoFix(GpsNoFixEvent{GpsNoFixReason::InvalidFix, fix.utc,
                            "fix has no coordinates"});
      return;
    }
    last_fix_ = fix;
    stats_.fixes += 1;
    stats_.satellites = fix.quality.satellites;
    stats_.valid = fix.quality.valid;
    stats_.hdop = fix.quality.hdop;
    last_update_ = fix.utc;
    switch (fix.type) {
      case GpsFixType::TwoD:
        state_ = GpsState::TwoD;
        break;
      case GpsFixType::ThreeD:
        state_ = GpsState::ThreeD;
        break;
      case GpsFixType::Unknown:
        state_ = GpsState::Unknown;
        break;
      case GpsFixType::None:
        state_ = GpsState::NoFix;
        break;
    }
  }

  void onNoFix(const GpsNoFixEvent& event) {
    stats_.failures += 1;
    stats_.valid = false;
    last_no_fix_reason_ = event.reason;
    last_update_ = event.at;
    state_ = (event.reason == GpsNoFixReason::Disabled) ? GpsState::Disabled
                                                        : GpsState::NoFix;
  }

  void onChars(std::uint32_t count) noexcept { stats_.chars += count; }

  const std::optional<GpsFix>& lastFix() const noexcept { return last_fix_; }
  GpsState state() const noexcept { return state_; }

  GpsStatus status() const {
    GpsStatus out;
    out.state = state_;
    out.stats = stats_;
    out.lastFix = last_fix_;
    out.lastNoFixReason = last_no_fix_reason_;
    out.lastUpdate = last_update_;
    return out;
  }

  void reset() {
    last_fix_.reset();
    stats_ = GpsStats{};
    state_ = GpsState::Disabled;
    last_no_fix_reason_ = GpsNoFixReason::Unknown;
    last_update_.reset();
  }

 private:
  GpsState state_{GpsState::Disabled};
  GpsStats stats_{};
  std::optional<GpsFix> last_fix_{};
  GpsNoFixReason last_no_fix_reason_{GpsNoFixReason::Unknown};
  std::optional<SystemTime> last_update_{};
};

enum class NoFixPolicy : std::uint8_t {
  // Evidence: no-fix records are represented as "GPS:NO FIX"/"GPS: No Fix".
  RecordWithoutFix = 0,
  DropObservation,
  // [INFERRED] Optional extension; requires an explicit max age.
  UseLastKnownFix,
};

struct FixPolicy {
  NoFixPolicy noFixPolicy{NoFixPolicy::RecordWithoutFix};
  // 0 == no age limit. [UNKNOWN] firmware threshold.
  Milliseconds maxFixAge{0};
  // Only used by UseLastKnownFix. 0 == no age limit. [INFERRED]
  Milliseconds maxLastKnownAge{0};
  std::size_t maxHistory{8};
};

enum class FixStatus : std::uint8_t {
  Exact = 0,
  LastKnown,
  NoFix,
  Dropped,
};

struct FixAttachment {
  FixStatus status{FixStatus::NoFix};
  std::optional<GpsFix> fix{};
  Milliseconds age{0};
};

class FixCorrelator final {
 public:
  explicit FixCorrelator(FixPolicy policy = {}) : policy_(policy) {}

  void onFix(const GpsFix& fix) {
    if (!fix.hasCoordinates()) {
      return;
    }
    if (policy_.maxHistory == 0) {
      policy_.maxHistory = 1;
    }
    fixes_.push_back(fix);
    while (fixes_.size() > policy_.maxHistory) {
      fixes_.pop_front();
    }
    last_valid_ = fix;
  }

  // A receiver-reported no-fix invalidates older coordinates as a *current*
  // exact fix. The firmware strings "GPS:NO FIX"/"GPS: No Fix" establish the
  // state; the exact staleness rule is [UNKNOWN]. Under UseLastKnownFix the
  // caller explicitly opts into reusing the older coordinate, labelled
  // FixStatus::LastKnown.
  void onNoFix(SystemTime at) {
    if (at != SystemTime{}) {
      last_no_fix_ = at;
    }
  }

  void setPolicy(FixPolicy policy) {
    policy_ = policy;
    while (fixes_.size() > policy_.maxHistory) {
      fixes_.pop_front();
    }
  }

  const FixPolicy& policy() const noexcept { return policy_; }

  FixAttachment correlate(SystemTime observedAt) const {
    // Prefer the newest fix at or before the observation. Future fixes are
    // never back-dated onto an earlier observation.
    const GpsFix* chosen = nullptr;
    for (auto it = fixes_.rbegin(); it != fixes_.rend(); ++it) {
      if (it->utc <= observedAt) {
        chosen = &(*it);
        break;
      }
    }

    const bool invalidated_by_no_fix =
        chosen != nullptr && last_no_fix_.has_value() &&
        chosen->utc <= *last_no_fix_;

    if (chosen != nullptr && chosen->hasCoordinates() &&
        !invalidated_by_no_fix) {
      const auto age = std::chrono::duration_cast<Milliseconds>(
          observedAt - chosen->utc);
      if (policy_.maxFixAge.count() == 0 || age <= policy_.maxFixAge) {
        FixAttachment out;
        out.status = FixStatus::Exact;
        out.fix = *chosen;
        out.age = age;
        return out;
      }
    }

    return noFixAttachment(observedAt);
  }

  std::size_t fixCount() const noexcept { return fixes_.size(); }
  const std::optional<GpsFix>& lastValidFix() const noexcept { return last_valid_; }
  const std::optional<SystemTime>& lastNoFix() const noexcept {
    return last_no_fix_;
  }

  void reset() {
    fixes_.clear();
    last_valid_.reset();
    last_no_fix_.reset();
  }

 private:
  FixAttachment noFixAttachment(SystemTime observedAt) const {
    switch (policy_.noFixPolicy) {
      case NoFixPolicy::DropObservation: {
        FixAttachment out;
        out.status = FixStatus::Dropped;
        return out;
      }
      case NoFixPolicy::UseLastKnownFix: {
        if (last_valid_.has_value()) {
          const auto age = std::chrono::duration_cast<Milliseconds>(
              observedAt - last_valid_->utc);
          if (observedAt >= last_valid_->utc &&
              (policy_.maxLastKnownAge.count() == 0 ||
               age <= policy_.maxLastKnownAge)) {
            FixAttachment out;
            out.status = FixStatus::LastKnown;
            out.fix = *last_valid_;
            out.age = age;
            return out;
          }
        }
        break;
      }
      case NoFixPolicy::RecordWithoutFix:
        break;
    }

    FixAttachment out;
    out.status = FixStatus::NoFix;
    return out;
  }

  FixPolicy policy_{};
  std::deque<GpsFix> fixes_{};
  std::optional<GpsFix> last_valid_{};
  std::optional<SystemTime> last_no_fix_{};
};

}  // namespace figlicious::core
