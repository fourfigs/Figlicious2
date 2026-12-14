// Observation deduplication.
//
// Evidence: "[WARDRIVING] seenBSSIDs alloc failed" (0x62088) shows a
// seen-BSSID table with a failure path. The slice does not reveal its key
// rules, capacity, or TTL. Wi-Fi BSSID is the confirmed key. BLE/drone/Signet
// keys below are [INFERRED] and intentionally explicit.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>

#include "core/common/result.hpp"
#include "core/common/types.hpp"

namespace figlicious::core {

enum class DedupDisposition : std::uint8_t {
  New = 0,
  Duplicate,
  Updated,
};

// Capacity behavior is evidenced by the "[WARDRIVING] seenBSSIDs alloc
// failed" path (0x62088): a full table can fail explicitly. Eviction is an
// [INFERRED] opt-in policy because the slices do not define what the firmware
// does when its seen-table fills.
enum class DedupOverflowPolicy : std::uint8_t {
  Fail = 0,
  EvictOldest,
};

struct DedupEntry {
  std::string key{};
  SystemTime firstSeen{};
  SystemTime lastSeen{};
  std::uint32_t count{0};
  // RSSI tracking is [INFERRED]: the WiGLE header (0x62128) and the
  // "WiFi %ddBm ch%u" log (0x3d5bc) confirm RSSI exists, but the slices do not
  // define how a seen-table stores it. Nullopt means "not supplied".
  std::optional<std::int8_t> lastRssiDbm{};
  std::optional<std::int8_t> bestRssiDbm{};   // highest value (closest to 0)
  std::optional<std::int8_t> worstRssiDbm{};  // lowest value
};

struct DedupResult {
  DedupDisposition disposition{DedupDisposition::New};
  DedupEntry entry{};
  // Set only when the overflow policy evicted an entry to make room.
  std::optional<std::string> evictedKey{};
};

struct DedupPolicy {
  // 0 == unbounded (implementation-defined). A bound produces
  // ErrorCode::AllocationFailed (or an eviction) instead of silently dropping.
  std::size_t capacity{0};
  // 0 == no expiry. [UNKNOWN] firmware behavior.
  std::chrono::seconds ttl{0};
  bool refreshOnDuplicate{true};
  DedupOverflowPolicy overflowPolicy{DedupOverflowPolicy::Fail};
};

class IDedupIndex {
 public:
  virtual ~IDedupIndex() = default;
  virtual Result<DedupResult> observe(std::string key, SystemTime at) = 0;
  virtual bool contains(std::string_view key) const = 0;
  virtual std::size_t size() const noexcept = 0;
  virtual void clear() = 0;
};

class InMemoryDedupIndex final : public IDedupIndex {
 public:
  explicit InMemoryDedupIndex(DedupPolicy policy = {}) : policy_(policy) {}

  Result<DedupResult> observe(std::string key, SystemTime at) override {
    return observeWithRssi(std::move(key), at, std::nullopt);
  }

  // RSSI-aware overload used by the wardriver. The generic interface stays
  // RSSI-free so non-RF callers (Signet/drone identity) are unaffected.
  Result<DedupResult> observe(std::string key, SystemTime at,
                              std::optional<std::int8_t> rssiDbm) {
    return observeWithRssi(std::move(key), at, rssiDbm);
  }

  bool contains(std::string_view key) const override {
    return entries_.find(std::string(key)) != entries_.end();
  }

  std::size_t size() const noexcept override { return entries_.size(); }

  void clear() override {
    entries_.clear();
    evictions_ = 0;
  }

  void eraseExpired(SystemTime now) {
    for (auto it = entries_.begin(); it != entries_.end();) {
      if (isExpired(it->second, now)) {
        it = entries_.erase(it);
      } else {
        ++it;
      }
    }
  }

  // Number of entries displaced by DedupOverflowPolicy::EvictOldest.
  std::uint64_t evictions() const noexcept { return evictions_; }

  const DedupPolicy& policy() const noexcept { return policy_; }

 private:
  Result<DedupResult> observeWithRssi(std::string key, SystemTime at,
                                      std::optional<std::int8_t> rssiDbm) {
    if (key.empty()) {
      return Result<DedupResult>::fail(ErrorCode::InvalidArgument,
                                       "empty dedup key");
    }

    auto it = entries_.find(key);
    if (it != entries_.end()) {
      if (isExpired(it->second, at)) {
        entries_.erase(it);
      } else {
        if (policy_.refreshOnDuplicate) {
          it->second.lastSeen = at;
        }
        it->second.count += 1;
        applyRssi(it->second, rssiDbm);
        DedupResult out;
        out.disposition = DedupDisposition::Duplicate;
        out.entry = it->second;
        return Result<DedupResult>::ok(std::move(out));
      }
    }

    std::optional<std::string> evicted_key;
    if (policy_.capacity != 0 && entries_.size() >= policy_.capacity) {
      // Reclaim expired entries before deciding the table is full.
      eraseExpired(at);
    }
    if (policy_.capacity != 0 && entries_.size() >= policy_.capacity) {
      if (policy_.overflowPolicy == DedupOverflowPolicy::Fail) {
        return Result<DedupResult>::fail(
            ErrorCode::AllocationFailed,
            "dedup table full (seenBSSIDs-style allocation failure)");
      }
      auto victim = oldestEntry();
      if (victim == entries_.end()) {
        return Result<DedupResult>::fail(
            ErrorCode::AllocationFailed, "dedup table full, no evictable entry");
      }
      evicted_key = victim->first;
      entries_.erase(victim);
      evictions_ += 1;
    }

    DedupEntry entry;
    entry.key = key;
    entry.firstSeen = at;
    entry.lastSeen = at;
    entry.count = 1;
    applyRssi(entry, rssiDbm);

    DedupResult out;
    out.disposition = DedupDisposition::New;
    out.entry = entry;
    out.evictedKey = evicted_key;
    entries_.emplace(std::move(key), std::move(entry));
    return Result<DedupResult>::ok(std::move(out));
  }

  static void applyRssi(DedupEntry& entry,
                        std::optional<std::int8_t> rssiDbm) {
    if (!rssiDbm.has_value()) {
      return;
    }
    entry.lastRssiDbm = rssiDbm;
    if (!entry.bestRssiDbm.has_value() || *rssiDbm > *entry.bestRssiDbm) {
      entry.bestRssiDbm = rssiDbm;
    }
    if (!entry.worstRssiDbm.has_value() || *rssiDbm < *entry.worstRssiDbm) {
      entry.worstRssiDbm = rssiDbm;
    }
  }

  // Oldest by last-seen, then first-seen, then key for deterministic order.
  std::unordered_map<std::string, DedupEntry>::iterator oldestEntry() {
    auto victim = entries_.end();
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
      if (victim == entries_.end() || it->second.lastSeen < victim->second.lastSeen ||
          (it->second.lastSeen == victim->second.lastSeen &&
           it->second.firstSeen < victim->second.firstSeen) ||
          (it->second.lastSeen == victim->second.lastSeen &&
           it->second.firstSeen == victim->second.firstSeen &&
           it->first < victim->first)) {
        victim = it;
      }
    }
    return victim;
  }

  bool isExpired(const DedupEntry& entry, SystemTime now) const {
    if (policy_.ttl.count() == 0 || now < entry.lastSeen) {
      return false;
    }
    return now - entry.lastSeen > policy_.ttl;
  }

  DedupPolicy policy_{};
  std::unordered_map<std::string, DedupEntry> entries_{};
  std::uint64_t evictions_{0};
};

// Wi-Fi key: confirmed by the seenBSSIDs clue.
inline std::string wifiBssidKey(const MacAddress& bssid) {
  return "wifi:" + bssid.toString();
}

// [INFERRED] BLE randomization means address-only keys can overcount. A stable
// identity string may be supplied by the caller when the protocol exposes one.
inline std::string bleAddressKey(const MacAddress& address) {
  return "ble:" + address.toString();
}
inline std::string bleIdentityKey(std::string_view identity) {
  return "bleid:" + std::string(identity);
}

// [INFERRED] Drone identity is not defined by the slices beyond RID/SSID
// counters. Prefer a decoded Remote ID when available, else SSID.
inline std::string droneRemoteIdKey(std::string_view remoteId) {
  return "drone-rid:" + std::string(remoteId);
}
inline std::string droneSsidKey(std::string_view ssid) {
  return "drone-ssid:" + std::string(ssid);
}

// [INFERRED] "Signet" is a caller-supplied workflow concept; no Signet symbol
// exists in the provided slices.
inline std::string signetKey(std::string_view signatureId,
                             std::string_view subject) {
  return "signet:" + std::string(signatureId) + ":" + std::string(subject);
}

}  // namespace figlicious::core
