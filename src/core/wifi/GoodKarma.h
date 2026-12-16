// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
// FIGLICIOUS Good Karma
// Probe-request listener and SSID pool for the Karma workflow.
//
// This is the platform-neutral part of Good Karma. A radio backend captures
// probe requests, feeds them into this engine, and performs the actual AP
// creation when the caller starts the attack. Keeping the pool here makes the
// behaviour testable without a radio or display.
// ~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~
#pragma once

#include <array>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

inline constexpr std::size_t kGoodKarmaMaxSsids = 32;
inline constexpr std::size_t kGoodKarmaMaxClients = 64;
inline constexpr std::size_t kGoodKarmaMaxSsidBytes = 32;

enum class GoodKarmaPhase : std::uint8_t {
  Idle = 0,
  Collecting,
  Attacking,
};

inline std::string_view toString(GoodKarmaPhase phase) noexcept {
  switch (phase) {
    case GoodKarmaPhase::Idle:
      return "idle";
    case GoodKarmaPhase::Collecting:
      return "collecting";
    case GoodKarmaPhase::Attacking:
      return "attacking";
  }
  return "unknown";
}

struct GoodKarmaEntry {
  std::string ssid{};
  MacAddress lastClient{};
  std::uint32_t probes{0};
  std::uint8_t channel{0};
  std::int8_t rssiDbm{0};
  SystemTime lastSeen{};
};

struct GoodKarmaStatus {
  GoodKarmaPhase phase{GoodKarmaPhase::Idle};
  std::size_t ssidCount{0};
  std::uint32_t probes{0};
  std::uint32_t dropped{0};
  std::size_t clients{0};
  int selected{-1};
  std::string selectedSsid{};
  std::string apSsid{};
  bool apActive{false};
};

// Bounded probe-request pool. The engine deliberately treats the SSID as
// case-insensitive (as the legacy firmware did) and ignores broadcast probes.
class GoodKarmaEngine final {
 public:
  using Entries = std::array<GoodKarmaEntry, kGoodKarmaMaxSsids>;
  using Clients = std::array<MacAddress, kGoodKarmaMaxClients>;

  Status observeProbe(const WifiProbeObservation& probe) {
    if (!validateWifiProbeObservation(probe).isOk()) {
      ++dropped_;
      return Status::fail(ErrorCode::InvalidArgument, "invalid probe request");
    }
    const std::string ssid = normalizedSsid(probe.ssid);
    if (ssid.empty()) {
      // Broadcast probes do not identify a network to answer.
      ++dropped_;
      return Status::fail(ErrorCode::InvalidArgument, "probe has no SSID");
    }

    if (!clientSeen(probe.transmitter)) {
      if (clients_ < kGoodKarmaMaxClients) {
        seenClients_[clients_++] = probe.transmitter;
      }
    }

    if (GoodKarmaEntry* entry = find(ssid)) {
      ++entry->probes;
      entry->lastClient = probe.transmitter;
      entry->channel = probe.channel;
      entry->rssiDbm = probe.rssiDbm;
      entry->lastSeen = probe.at;
      ++probes_;
      return Status::ok();
    }

    if (ssidCount_ >= kGoodKarmaMaxSsids) {
      ++dropped_;
      return Status::fail(ErrorCode::Busy, "Good Karma SSID pool is full");
    }

    GoodKarmaEntry& entry = entries_[ssidCount_];
    entry = {};
    entry.ssid = ssid;
    entry.lastClient = probe.transmitter;
    entry.probes = 1;
    entry.channel = probe.channel;
    entry.rssiDbm = probe.rssiDbm;
    entry.lastSeen = probe.at;
    ++ssidCount_;
    ++probes_;
    return Status::ok();
  }

  void beginCollection() noexcept {
    if (phase_ != GoodKarmaPhase::Attacking) {
      phase_ = GoodKarmaPhase::Collecting;
    }
  }

  Status select(std::size_t index) {
    if (index >= ssidCount_) {
      return Status::fail(ErrorCode::NotFound, "Good Karma SSID not found");
    }
    selected_ = static_cast<int>(index);
    return Status::ok();
  }

  Status selectSsid(std::string_view ssid) {
    const std::string wanted = normalizedSsid(ssid);
    for (std::size_t i = 0; i < ssidCount_; ++i) {
      if (sameSsid(entries_[i].ssid, wanted)) {
        selected_ = static_cast<int>(i);
        return Status::ok();
      }
    }
    return Status::fail(ErrorCode::NotFound, "Good Karma SSID not found");
  }

  void clearSelection() noexcept { selected_ = -1; }

  Status startAttack() {
    if (selected_ < 0 || static_cast<std::size_t>(selected_) >= ssidCount_) {
      return Status::fail(ErrorCode::NotReady, "select an SSID first");
    }
    phase_ = GoodKarmaPhase::Attacking;
    return Status::ok();
  }

  void stopAttack() noexcept {
    if (phase_ == GoodKarmaPhase::Attacking) {
      phase_ = GoodKarmaPhase::Collecting;
    }
  }

  void reset() noexcept {
    for (std::size_t i = 0; i < kGoodKarmaMaxSsids; ++i) {
      entries_[i] = {};
    }
    for (std::size_t i = 0; i < kGoodKarmaMaxClients; ++i) {
      seenClients_[i] = {};
    }
    ssidCount_ = 0;
    clients_ = 0;
    probes_ = 0;
    dropped_ = 0;
    selected_ = -1;
    phase_ = GoodKarmaPhase::Idle;
  }

  GoodKarmaStatus status() const {
    GoodKarmaStatus out;
    out.phase = phase_;
    out.ssidCount = ssidCount_;
    out.probes = probes_;
    out.dropped = dropped_;
    out.clients = clients_;
    out.selected = selected_;
    if (const GoodKarmaEntry* entry = selectedEntry()) {
      out.selectedSsid = entry->ssid;
    }
    if (phase_ == GoodKarmaPhase::Attacking) {
      out.apActive = true;
      out.apSsid = out.selectedSsid;
    }
    return out;
  }

  const Entries& entries() const noexcept { return entries_; }
  std::size_t ssidCount() const noexcept { return ssidCount_; }
  std::uint32_t probes() const noexcept { return probes_; }
  std::uint32_t dropped() const noexcept { return dropped_; }
  std::size_t clients() const noexcept { return clients_; }
  int selectedIndex() const noexcept { return selected_; }
  GoodKarmaPhase phase() const noexcept { return phase_; }

  const GoodKarmaEntry* selectedEntry() const noexcept {
    if (selected_ < 0 || static_cast<std::size_t>(selected_) >= ssidCount_) {
      return nullptr;
    }
    return &entries_[static_cast<std::size_t>(selected_)];
  }

 private:
  static bool sameSsid(std::string_view left, std::string_view right) {
    if (left.size() != right.size()) {
      return false;
    }
    for (std::size_t i = 0; i < left.size(); ++i) {
      const auto a = static_cast<unsigned char>(left[i]);
      const auto b = static_cast<unsigned char>(right[i]);
      if (std::tolower(a) != std::tolower(b)) {
        return false;
      }
    }
    return true;
  }

  static std::string normalizedSsid(std::string_view ssid) {
    std::string out;
    if (ssid.empty() || ssid.size() > kGoodKarmaMaxSsidBytes) {
      return out;
    }
    out.reserve(ssid.size());
    for (const char c : ssid) {
      const auto value = static_cast<unsigned char>(c);
      if (value < 0x20 || value > 0x7E) {
        return {};
      }
      out.push_back(static_cast<char>(value));
    }
    return out;
  }

  GoodKarmaEntry* find(std::string_view ssid) {
    for (std::size_t i = 0; i < ssidCount_; ++i) {
      if (sameSsid(entries_[i].ssid, ssid)) {
        return &entries_[i];
      }
    }
    return nullptr;
  }

  bool clientSeen(const MacAddress& address) const noexcept {
    for (std::size_t i = 0; i < clients_; ++i) {
      if (seenClients_[i] == address) {
        return true;
      }
    }
    return false;
  }

  Entries entries_{};
  Clients seenClients_{};
  std::size_t ssidCount_{0};
  std::size_t clients_{0};
  std::uint32_t probes_{0};
  std::uint32_t dropped_{0};
  int selected_{-1};
  GoodKarmaPhase phase_{GoodKarmaPhase::Idle};
};

}  // namespace figlicious::core
