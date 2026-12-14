// BLE observation types.
//
// Evidence: "BLE Devices:" (0x128ca), "[*] BLE SCAN ACTIVE" (0x12958),
// "Scan duration: %ds" (0x1297f), "BLE MAC: %s" (0x12cd5), and the device
// class labels AirPods/Tile/Chipolo/GoogleFMD/FLOCK/DroneRID/FindMy at
// 0x13083..0x130b1. Labels are used as observed; classification rules are not
// present in the slices.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "core/common/result.hpp"
#include "core/common/types.hpp"

namespace figlicious::core {

// [INFERRED] Defensive bounds. The slices do not define payload limits; these
// follow the Bluetooth advertising-data maxima and prevent unbounded copies.
inline constexpr std::size_t kBleMaxNameBytes = 248;
inline constexpr std::size_t kBleMaxAdvBytes = 1650;
inline constexpr std::size_t kBleMaxServiceUuids = 32;
inline constexpr std::size_t kBleMaxUuidStringBytes = 64;
inline constexpr std::size_t kBleMaxStableIdentityBytes = 128;
inline constexpr std::size_t kBleMaxCompanyIds = 64;
// [INFERRED] Defensive caps for caller-supplied jammer lists/counts.
inline constexpr std::size_t kBleMaxJammerChannels = 64;
inline constexpr std::uint32_t kBleMaxJammerHops = 65535;
// NRF24 channel range used by the observed BLE-jammer path [INFERRED].
inline constexpr std::uint8_t kBleJammerMaxChannel = 125;

enum class BleAddressType : std::uint8_t {
  Unknown = 0,
  Public,
  Random,
};

enum class BleDeviceClass : std::uint8_t {
  Unknown = 0,
  AirTag,
  FindMy,
  Tile,
  Chipolo,
  GoogleFindMy,
  Flock,
  DroneRemoteId,
  Wearable,
  AudioWearable,
  AirPods,
  Beacon,
};

inline std::string_view toString(BleDeviceClass value) noexcept {
  switch (value) {
    case BleDeviceClass::AirTag:
      return "AirTag";
    case BleDeviceClass::FindMy:
      return "FindMy";
    case BleDeviceClass::Tile:
      return "Tile";
    case BleDeviceClass::Chipolo:
      return "Chipolo";
    case BleDeviceClass::GoogleFindMy:
      return "GoogleFMD";
    case BleDeviceClass::Flock:
      return "FLOCK";
    case BleDeviceClass::DroneRemoteId:
      return "DroneRID";
    case BleDeviceClass::Wearable:
      return "Wearable";
    case BleDeviceClass::AudioWearable:
      return "Wearable Audio";
    case BleDeviceClass::AirPods:
      return "AirPods";
    case BleDeviceClass::Beacon:
      return "Beacon";
    case BleDeviceClass::Unknown:
      break;
  }
  return "Unknown";
}

struct BleObservation {
  MacAddress address{};
  BleAddressType addressType{BleAddressType::Unknown};
  std::string name{};
  int8_t rssiDbm{0};
  std::optional<int8_t> txPowerDbm{};
  std::optional<bool> connectable{};
  std::vector<std::string> serviceUuids{};
  std::vector<std::uint16_t> companyIds{};
  std::vector<std::uint8_t> manufacturerData{};
  std::vector<std::uint8_t> advData{};
  BleDeviceClass deviceClass{BleDeviceClass::Unknown};
  // Caller-supplied stable identity when the protocol exposes one. This is
  // separate from the (possibly randomized) address. [INFERRED]
  std::optional<std::string> stableIdentity{};
  SystemTime firstSeen{};
  SystemTime lastSeen{};
  std::uint32_t seenCount{0};
};

// [INFERRED] TX accounting hook for beacon/spoofer workflows. The slices show
// "TX #%lu mode=%d len=%d addr=..." but define no payload layout.
struct BleTxEvent {
  std::uint64_t sequence{0};
  std::size_t length{0};
  std::optional<MacAddress> address{};
  SystemTime at{};
};

inline bool isUsableBleAddress(const MacAddress& address) noexcept {
  return address.valid && !address.isZero();
}

inline bool isValidBleName(std::string_view name) noexcept {
  return name.size() <= kBleMaxNameBytes;
}

inline bool isValidBleAdvData(std::size_t length) noexcept {
  return length <= kBleMaxAdvBytes;
}

inline Status validateBleObservation(const BleObservation& device) {
  if (!isUsableBleAddress(device.address)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE device has no usable address");
  }
  if (!isValidBleName(device.name)) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE device name exceeds bound");
  }
  if (!isValidBleAdvData(device.advData.size()) ||
      !isValidBleAdvData(device.manufacturerData.size())) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE advertising buffer exceeds bound");
  }
  if (device.serviceUuids.size() > kBleMaxServiceUuids) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE service UUID list exceeds bound");
  }
  if (device.companyIds.size() > kBleMaxCompanyIds) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE company ID list exceeds bound");
  }
  for (const std::string& uuid : device.serviceUuids) {
    if (uuid.size() > kBleMaxUuidStringBytes) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "BLE service UUID exceeds bound");
    }
  }
  if (device.stableIdentity.has_value() &&
      device.stableIdentity->size() > kBleMaxStableIdentityBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE stable identity exceeds bound");
  }
  return Status::ok();
}

struct BleScanRequest {
  // Evidence: "Scan duration: %ds".
  Seconds duration{0};
  bool active{true};
  bool filterDuplicates{true};
};

inline Status validateBleScanRequest(const BleScanRequest& request) {
  if (request.duration.count() < 0) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE scan duration cannot be negative");
  }
  return Status::ok();
}

struct BleScanStats {
  std::uint64_t scans{0};
  std::uint64_t devicesSeen{0};
  std::uint64_t duplicates{0};
  std::uint64_t dropped{0};
};

}  // namespace figlicious::core
