// FIGlicious2 headless core - common value types.
//
// Evidence note: HaleHound-CYD v3.9.4 exposes MAC/address formatting as
// "%02X:%02X:%02X:%02X:%02X:%02X" (slice 0x11c72) and logs BLE/Wi-Fi
// addresses in the same form. No hardware addresses or pin numbers are
// defined here.
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace figlicious::core {

using SystemTime = std::chrono::system_clock::time_point;
using SteadyTime = std::chrono::steady_clock::time_point;
using Milliseconds = std::chrono::milliseconds;
using Seconds = std::chrono::seconds;

// Six-byte link-layer address used for Wi-Fi BSSID/station and BLE peers.
// valid=false is a deliberate "absent" value, not 00:00:00:00:00:00.
struct MacAddress {
  std::array<std::uint8_t, 6> bytes{};
  bool valid{false};

  static MacAddress fromBytes(const std::uint8_t* data) noexcept {
    MacAddress out;
    if (data == nullptr) {
      return out;
    }
    for (std::size_t i = 0; i < out.bytes.size(); ++i) {
      out.bytes[i] = data[i];
    }
    out.valid = true;
    return out;
  }

  static MacAddress fromArray(const std::array<std::uint8_t, 6>& data) noexcept {
    MacAddress out;
    out.bytes = data;
    out.valid = true;
    return out;
  }

  // Accepts "AA:BB:CC:DD:EE:FF" or "AABBCCDDEEFF".
  static std::optional<MacAddress> parse(std::string_view text) noexcept;

  bool isZero() const noexcept {
    for (const auto byte : bytes) {
      if (byte != 0) {
        return false;
      }
    }
    return true;
  }

  std::string toString() const {
    if (!valid) {
      return {};
    }
    char buffer[18]{};
    std::snprintf(buffer, sizeof(buffer), "%02X:%02X:%02X:%02X:%02X:%02X",
                  static_cast<unsigned>(bytes[0]), static_cast<unsigned>(bytes[1]),
                  static_cast<unsigned>(bytes[2]), static_cast<unsigned>(bytes[3]),
                  static_cast<unsigned>(bytes[4]), static_cast<unsigned>(bytes[5]));
    return std::string(buffer);
  }
};

inline bool operator==(const MacAddress& lhs, const MacAddress& rhs) noexcept {
  return lhs.valid == rhs.valid && lhs.bytes == rhs.bytes;
}
inline bool operator!=(const MacAddress& lhs, const MacAddress& rhs) noexcept {
  return !(lhs == rhs);
}
inline bool operator<(const MacAddress& lhs, const MacAddress& rhs) noexcept {
  if (lhs.valid != rhs.valid) {
    return lhs.valid < rhs.valid;
  }
  return lhs.bytes < rhs.bytes;
}

inline int hexNibble(char c) noexcept {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

inline std::optional<MacAddress> MacAddress::parse(std::string_view text) noexcept {
  std::array<std::uint8_t, 6> bytes{};
  std::size_t byte_index = 0;
  int high = -1;

  for (const char c : text) {
    if (c == ':' || c == '-' || c == '.') {
      continue;
    }
    const int nibble = hexNibble(c);
    if (nibble < 0 || byte_index >= bytes.size()) {
      return std::nullopt;
    }
    if (high < 0) {
      high = nibble;
    } else {
      bytes[byte_index++] =
          static_cast<std::uint8_t>((high << 4) | nibble);
      high = -1;
    }
  }

  if (byte_index != bytes.size() || high >= 0) {
    return std::nullopt;
  }
  return MacAddress::fromArray(bytes);
}

// Radio/scan counters shared by status snapshots.
struct RadioCounters {
  std::uint64_t attempts{0};
  std::uint64_t successes{0};
  std::uint64_t failures{0};
  std::uint64_t dropped{0};
};

}  // namespace figlicious::core
