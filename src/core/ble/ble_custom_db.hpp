// BLE custom company/UUID database contract.
//
// Evidence:
//   0x1327b  " (+ /ble_custom.db)"  (the path substring starts at 0x1327d)
//   0x1328f  "/ble_custom.db"       (standalone; the path target matches twice
//                                    because of these two occurrences)
//   0x1329e  "[BLENUM] %s: %u companies, %u UUIDs%s"
//   0x13263  "embedded"; 0x1326c "NO EMBEDDED DB"
//   0x132cc  "HHBN", preceded by bytes 68 2D 02 00 and followed by
//            01 00 00 00 00 at 0x132c8
//
// The slice does NOT define the file schema. The 0x132c8 byte run is recorded
// only as observed data; "HHBN" is treated as an [INFERRED] marker, never as a
// parsed layout. In the [BLENUM] format the trailing %s is the source suffix
// (" (+ /ble_custom.db)" or "embedded") and the counts come from that log line.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "core/common/result.hpp"

namespace figlicious::core {

inline constexpr std::string_view kBleDbMarker = "HHBN";  // [INFERRED] semantics

struct BleCustomDbInfo {
  std::string path{"/ble_custom.db"};
  bool embeddedAvailable{false};
  bool customLoaded{false};
  std::uint32_t companyCount{0};
  std::uint32_t uuidCount{0};
  // Observed labels: "embedded", "NO EMBEDDED DB", " (+ /ble_custom.db)".
  std::string sourceLabel{};

  bool hasEntries() const noexcept {
    return companyCount != 0 || uuidCount != 0;
  }
};

// Descriptor only: the core does not parse /ble_custom.db bytes. The observed
// "HHBN" marker is recorded but its schema is [UNKNOWN].
inline Status validateBleDbPath(std::string_view path) {
  if (path.empty()) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE custom DB path is empty");
  }
  if (path.size() > 512) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE custom DB path is too long");
  }
  return Status::ok();
}

class IBleCustomDb {
 public:
  virtual ~IBleCustomDb() = default;

  virtual Status loadEmbedded() = 0;
  virtual Status load(const std::string& path) = 0;
  virtual Status lookupCompany(std::uint16_t companyId,
                               std::string& nameOut) const = 0;
  virtual Status lookupUuid(std::string_view uuid,
                            std::string& nameOut) const = 0;
  virtual BleCustomDbInfo info() const = 0;
  virtual void clear() = 0;
};

// A deliberately small host-side reference implementation for tests. It does
// not claim to parse the real /ble_custom.db file.
class EmptyBleCustomDb final : public IBleCustomDb {
 public:
  Status loadEmbedded() override {
    info_.embeddedAvailable = false;
    info_.sourceLabel = "NO EMBEDDED DB";
    return Status::fail(ErrorCode::Unsupported,
                        "no embedded BLE database in reference core");
  }

  Status load(const std::string& path) override {
    if (auto valid = validateBleDbPath(path); !valid.isOk()) {
      return valid;
    }
    info_.path = path;
    info_.customLoaded = false;
    return Status::fail(ErrorCode::Unsupported,
                        "BLE custom DB parser not implemented");
  }

  Status lookupCompany(std::uint16_t, std::string&) const override {
    return Status::fail(ErrorCode::NotFound, "company not found");
  }

  Status lookupUuid(std::string_view uuid, std::string&) const override {
    if (uuid.empty()) {
      return Status::fail(ErrorCode::InvalidArgument, "UUID is empty");
    }
    return Status::fail(ErrorCode::NotFound, "UUID not found");
  }

  BleCustomDbInfo info() const override { return info_; }
  void clear() override { info_ = BleCustomDbInfo{}; }

 private:
  BleCustomDbInfo info_{};
};

}  // namespace figlicious::core
