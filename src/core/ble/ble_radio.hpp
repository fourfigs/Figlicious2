// Hardware-facing BLE radio contract.
//
// Evidence: BLE Beacon ("bleBeacon", "RANDOM iBEACON", "BLE ADV", menu label
// 0x1236e), BLE Spoofer ("Multi-Platform BLE Spoofer", "mode=%d len=%d addr=...",
// menu label 0x12362), BLE Predator ("passive scan started", "Connectable
// advertising", GATT dump, menu label 0x12379), and BLE Jammer ("BLE / BLE ADV /
// BLUETOOTH", NRF24, "CW carrier active", menu label 0x12357). No GPIO values,
// payload layouts, or vendor mode IDs are asserted.
#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/common/config.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/ble/ble_types.hpp"

namespace figlicious::core {

using BleDeviceCallback = std::function<void(const BleObservation&)>;
using BleTxCallback = std::function<void(const BleTxEvent&)>;

struct BleBeaconConfig {
  std::string modeName{};
  std::optional<std::uint32_t> modeId{};
  std::vector<std::uint8_t> payload{};
  Milliseconds interval{0};
  int8_t txPowerDbm{0};
  std::optional<MacAddress> address{};
  bool connectable{false};
};

struct BleSpooferConfig {
  std::string modeName{};
  std::optional<std::uint32_t> modeId{};
  std::vector<std::uint8_t> payload{};
  Milliseconds interval{0};
  int8_t txPowerDbm{0};
  std::optional<MacAddress> address{};
};

struct BlePredatorConfig {
  bool passiveScan{true};
  bool gattDump{false};
  bool connectableAdvertising{false};
  // Evidence: "/wp_loot/ble_hp_%lu.txt" (0x39714).
  std::string lootDir{"/wp_loot"};
};

// Evidence: "BLE / BLE ADV / BLUETOOTH /" help text (0x56726).
enum class BleJammerBand : std::uint8_t {
  Ble = 0,
  BleAdv,
  Bluetooth,
  All,
};

inline std::string_view toString(BleJammerBand band) noexcept {
  switch (band) {
    case BleJammerBand::Ble:
      return "BLE";
    case BleJammerBand::BleAdv:
      return "BLE ADV";
    case BleJammerBand::Bluetooth:
      return "BLUETOOTH";
    case BleJammerBand::All:
      return "ALL";
  }
  return "UNKNOWN";
}

struct BleJammerConfig {
  BleJammerBand band{BleJammerBand::Ble};
  std::vector<std::uint8_t> channels{};
  std::uint32_t dwellUs{0};
  std::uint32_t hops{0};
  bool cwCarrier{false};
  // [UNKNOWN] No BLE-jammer init retry count is visible in the slices.
  // 0 lets the backend decide; the Wi-Fi value of 3 is not reused here.
  std::uint32_t maxInitAttempts{0};
};

struct BleRadioStatus {
  bool initialized{false};
  bool hostUp{false};
  bool maxTxPowerSet{false};
  std::optional<std::uint32_t> freeHeap{};
};

class IBleRadio {
 public:
  virtual ~IBleRadio() = default;

  virtual Status init(const RadioInitPolicy& policy) = 0;
  virtual Status start() = 0;
  virtual Status stop() = 0;

  virtual Status startScan(const BleScanRequest& request) = 0;
  virtual Status stopScan() = 0;

  virtual Status startBeacon(const BleBeaconConfig& config) = 0;
  virtual Status stopBeacon() = 0;
  virtual Status startSpoofer(const BleSpooferConfig& config) = 0;
  virtual Status stopSpoofer() = 0;
  virtual Status startPredator(const BlePredatorConfig& config) = 0;
  virtual Status stopPredator() = 0;
  virtual Status startJammer(const BleJammerConfig& config) = 0;
  virtual Status stopJammer() = 0;

  // Optional headless hooks. A backend may push advertisement/device
  // observations and TX accounting here; the core validates before forwarding.
  virtual void setDeviceCallback(BleDeviceCallback) {}
  virtual void setTxCallback(BleTxCallback) {}

  virtual BleRadioStatus status() const = 0;
};

}  // namespace figlicious::core
