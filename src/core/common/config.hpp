// Core configuration. Every pin field is optional and has no default value:
// the provided slices log pin numbers at runtime but do not contain the board
// wiring, so the core must never invent GPIO assignments.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

namespace figlicious::core {

struct PathConfig {
  // Evidence: "/wardriving" (0x52b82), "/wardriving/figlicious_overflow.csv"
  // (0x620de), "/ble_custom.db" (0x1328f), "/wp_loot/ble_hp_%lu.txt" (0x39714),
  // "/race_loot" (0x12c48), "/race_loot/%s_%lu.txt" (0x12c53).
  std::string wardrivingDir{"/wardriving"};
  std::string bleCustomDbPath{"/ble_custom.db"};
  std::string predatorLootDir{"/wp_loot"};
  std::string raceLootDir{"/race_loot"};
};

struct MemoryLimits {
  // 0 means "caller/implementation decides"; it is not an assertion that the
  // firmware was unbounded. The observed "seenBSSIDs alloc failed" path shows
  // allocation failure must be predictable.
  std::size_t maxObservations{0};
  std::size_t maxDedupEntries{0};
  std::size_t maxGpsHistory{8};  // [INFERRED] small correlation window
};

struct RadioInitPolicy {
  // Evidence: "[PKTMON] FATAL: WiFi init failed after 3 attempts" (0x63aa8),
  // with the same message under [BEACON] (0x63bb1) and [STATION] (0x6409c).
  std::uint32_t maxInitAttempts{3};
  std::chrono::milliseconds retryDelay{0};  // [UNKNOWN] no delay visible
};

struct Nrf24PinConfig {
  // Evidence for existence: "[BLEJAM] CE=GPIO%d, CSN=GPIO%d,
  // SPI: SCK=%d MISO=%d MOSI=%d" (0x39c98). Values are NOT in the slices.
  std::optional<int> ce;
  std::optional<int> csn;
  std::optional<int> sck;
  std::optional<int> miso;
  std::optional<int> mosi;
};

struct Cc1101PinConfig {
  // Evidence: "[CC1101] PA module enabled - TX_EN/RX_EN pins active"
  // (0x117ec), "[INIT] CC1101 PA module - TX_EN/RX_EN pins initialized (RX
  // mode)" (0x11f2a), and "[WARDRIVING] PA module pins restored to OUTPUT
  // LOW" (0x62390). Values are NOT given.
  std::optional<int> txEn;
  std::optional<int> rxEn;
  std::optional<int> sck;
  std::optional<int> miso;
  std::optional<int> mosi;
  std::optional<int> csn;
};

struct GpsPinConfig {
  // Evidence: "[WD] tryGPSPin pin=%d baud=%d" (0x4509f) and GT-U7 wiring
  // text. The discovered pin/baud values are not in the slices.
  std::optional<int> rxPin;
  std::optional<int> txPin;
  std::optional<std::uint32_t> baud;
};

struct BoardConfig {
  Nrf24PinConfig nrf24;
  Cc1101PinConfig cc1101;
  GpsPinConfig gps;
};

struct CoreConfig {
  PathConfig paths;
  MemoryLimits limits;
  RadioInitPolicy radioInit;
  BoardConfig board;
};

}  // namespace figlicious::core
