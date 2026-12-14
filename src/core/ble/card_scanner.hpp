// Card/RFID headless hook.
//
// IMPORTANT BOUNDARY: the provided slices place "Card Scanner" under the RFID
// menu (0x12228), alongside Card Reader/Clone/Emulate/NTAG Tools. This is NOT
// evidence of a BLE card transport. It is grouped here only because the
// requested BLE subsystem list mentions "card". No BLE claim is made.
//
// Evidence: the RFID menu lists "PN-532" (0x12207), "Chameleon Ultra"
// (0x1220e), and "ST25R3916" (0x1221e) as reader selections, then
// "Card Scanner" (0x12228), "Card Reader" (0x12235), "Card Clone" (0x12241),
// "Key Brute Force" (0x1224c), "Card Emulate" (0x1225c), and "NTAG Tools"
// (0x12269). Scan/crack evidence: "Scanning HF..." (0x3c27d), "Scanning LF..."
// (0x3c28c), "HF/LF then SCAN" (0x3c1ae), "Crackable keys:" (0x3bf27), and
// "# a crackable key = two lines sharing uid + blk + key" (0x3c6fc).
//
// [UNKNOWN] The slices do not show how each reader family differs at runtime.
// The enum below records only the confirmed menu-selected families; behavior
// stays behind ICardReader.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/common/clock.hpp"
#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"

namespace figlicious::core {

// [INFERRED] Defensive bounds. The slices show UID/block/key text but do not
// define binary limits; these caps only prevent unbounded copies.
inline constexpr std::size_t kCardMaxUidBytes = 64;
inline constexpr std::size_t kCardMaxRawBytes = 256;
inline constexpr std::size_t kCardMaxKeyBytes = 64;
inline constexpr std::size_t kCardMaxCrackableKeys = 256;

enum class CardTechnology : std::uint8_t {
  Unknown = 0,
  Hf,
  Lf,
  Nfc,
  Ntag,
  Rfid,
};

// Confirmed reader selections from the RFID menu. "PN-532", "Chameleon Ultra",
// and "ST25R3916" are labels only; their protocol behavior is [UNKNOWN].
enum class CardReaderFamily : std::uint8_t {
  Unknown = 0,
  Pn532,
  ChameleonUltra,
  St25r3916,
};

inline const char* cardReaderFamilyName(CardReaderFamily family) noexcept {
  switch (family) {
    case CardReaderFamily::Pn532:
      return "PN-532";
    case CardReaderFamily::ChameleonUltra:
      return "Chameleon Ultra";
    case CardReaderFamily::St25r3916:
      return "ST25R3916";
    case CardReaderFamily::Unknown:
      break;
  }
  return "Unknown";
}

struct CardObservation {
  std::string uid{};
  CardTechnology technology{CardTechnology::Unknown};
  std::vector<std::uint8_t> raw{};
  std::optional<bool> writable{};
  std::optional<std::uint32_t> slot{};
  SystemTime at{};
};

struct CardKeyRecord {
  std::string uid{};
  std::optional<std::uint32_t> block{};
  std::string key{};
};

struct CardScanConfig {
  bool scanHf{true};
  bool scanLf{true};
};

inline Status validateCardScanConfig(const CardScanConfig& config) {
  if (!config.scanHf && !config.scanLf) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "card scan has no technology enabled");
  }
  return Status::ok();
}

inline Status validateCardObservation(const CardObservation& card) {
  if (card.uid.empty()) {
    return Status::fail(ErrorCode::InvalidArgument, "card UID is empty");
  }
  if (card.uid.size() > kCardMaxUidBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "card UID exceeds bound");
  }
  if (card.raw.size() > kCardMaxRawBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "card raw buffer exceeds bound");
  }
  return Status::ok();
}

inline Status validateCardKeyRecord(const CardKeyRecord& key) {
  if (key.uid.empty() || key.key.empty()) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "card key record is incomplete");
  }
  if (key.uid.size() > kCardMaxUidBytes ||
      key.key.size() > kCardMaxKeyBytes) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "card key record exceeds bound");
  }
  return Status::ok();
}

struct CardReaderStatus {
  bool initialized{false};
  bool inventorying{false};
  // Caller/backend-reported family; never inferred by the core.
  CardReaderFamily family{CardReaderFamily::Unknown};
};

class ICardReader {
 public:
  virtual ~ICardReader() = default;
  virtual Status init() = 0;
  virtual Status startInventory(const CardScanConfig& config) = 0;
  virtual Status stopInventory() = 0;
  virtual CardReaderStatus status() const = 0;
};

using CardSink = std::function<void(const CardObservation&)>;

class CardScanner final {
 public:
  CardScanner(ICardReader* reader, ILogSink* log, IClock* clock)
      : reader_(reader), log_(log), clock_(clock) {}

  void setSink(CardSink sink) { sink_ = std::move(sink); }

  Status start(const CardScanConfig& config) {
    if (reader_ == nullptr) {
      return Status::fail(ErrorCode::NotReady, "no card reader backend");
    }
    if (active_) {
      return Status::fail(ErrorCode::Busy, "card inventory already active");
    }
    if (auto valid = validateCardScanConfig(config); !valid.isOk()) {
      lastError_ = valid.error;
      return valid;
    }
    if (!reader_->status().initialized) {
      auto status = reader_->init();
      if (!status.isOk()) {
        lastError_ = status.error;
        return status;
      }
    }
    auto status = reader_->startInventory(config);
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    active_ = true;
    logLine("card inventory started");
    return Status::ok();
  }

  Status stop() {
    if (reader_ == nullptr || !active_) {
      active_ = false;
      return Status::ok();
    }
    auto status = reader_->stopInventory();
    active_ = false;
    if (!status.isOk()) {
      lastError_ = status.error;
      return status;
    }
    logLine("card inventory stopped");
    return Status::ok();
  }

  void onCard(const CardObservation& card) {
    if (!validateCardObservation(card).isOk()) {
      droppedCards_ += 1;
      return;
    }
    cardsSeen_ += 1;
    if (sink_) {
      sink_(card);
    }
  }

  void onCrackableKey(const CardKeyRecord& key) {
    if (!validateCardKeyRecord(key).isOk()) {
      droppedKeys_ += 1;
      return;
    }
    for (const CardKeyRecord& existing : crackableKeys_) {
      if (existing.uid == key.uid && existing.block == key.block &&
          existing.key == key.key) {
        return;
      }
    }
    if (crackableKeys_.size() >= kCardMaxCrackableKeys) {
      droppedKeys_ += 1;
      return;
    }
    crackableKeys_.push_back(key);
  }

  bool active() const noexcept { return active_; }
  std::uint64_t cardsSeen() const noexcept { return cardsSeen_; }
  std::uint64_t droppedCards() const noexcept { return droppedCards_; }
  std::uint64_t droppedKeys() const noexcept { return droppedKeys_; }
  const std::vector<CardKeyRecord>& crackableKeys() const noexcept {
    return crackableKeys_;
  }
  std::optional<Error> lastError() const noexcept { return lastError_; }

 private:
  void logLine(std::string message) {
    if (log_ == nullptr) {
      return;
    }
    LogRecord record;
    record.level = LogLevel::Info;
    record.category = LogCategory::Radio;
    record.message = std::move(message);
    if (clock_ != nullptr) {
      record.utc = clock_->nowUtc();
      record.monotonic = clock_->nowMonotonic();
    }
    log_->write(record);
  }

  ICardReader* reader_{nullptr};
  ILogSink* log_{nullptr};
  IClock* clock_{nullptr};
  bool active_{false};
  std::uint64_t cardsSeen_{0};
  std::uint64_t droppedCards_{0};
  std::uint64_t droppedKeys_{0};
  std::vector<CardKeyRecord> crackableKeys_{};
  CardSink sink_{};
  std::optional<Error> lastError_{};
};

}  // namespace figlicious::core
