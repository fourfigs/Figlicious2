// Headless EAPOL-Key (802.1X) capture and PMKID extraction.
//
// Evidence: the supplied slices expose only the log string
//   "[EAPOL] PCAP saved: %s" (0x3dc35)
// and the PCAP format labels. They do not contain an EAPOL parser, a PMKID
// extractor, a handshake tracker, or a hash export format. Everything below is
// [INFERRED] from the public IEEE 802.11 / 802.1X frame layouts, not extracted
// firmware behavior.
//
// This module is passive: it never transmits, deauthenticates, or associates.
// A radio backend feeds captured 802.11 data frames (or bare EAPOL payloads)
// into EapolCapture, which classifies the four-way handshake, extracts the
// PMKID key-data element, and can retain the raw EAPOL frames for export.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/common/log.hpp"
#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

// Public protocol constants (IEEE 802.1X / 802.11).
inline constexpr std::uint16_t kEtherTypeEapol = 0x888E;
inline constexpr std::uint8_t kEapolVersion1 = 1;
inline constexpr std::uint8_t kEapolVersion2 = 2;
inline constexpr std::uint8_t kEapolTypeKey = 3;
inline constexpr std::uint8_t kEapolKeyDescriptorRsn = 2;

inline constexpr std::size_t kEapolHeaderBytes = 4;
inline constexpr std::size_t kEapolKeyDescriptorBytes = 95;
inline constexpr std::size_t kEapolKeyFixedBytes =
    kEapolHeaderBytes + kEapolKeyDescriptorBytes;
inline constexpr std::size_t kEapolNonceBytes = 32;
inline constexpr std::size_t kEapolMicBytes = 16;
inline constexpr std::size_t kEapolPmkidBytes = 16;
// [INFERRED] Defensive bound for retained key data. Real RSN key data is a
// handful of KDEs; the cap only prevents unbounded copies.
inline constexpr std::size_t kEapolMaxKeyDataBytes = 1024;
// [INFERRED] Peers tracked concurrently. A bring-up capture pass sees very few.
inline constexpr std::size_t kEapolMaxTrackedPeers = 64;

// Key Information field bits (IEEE 802.11-2016, 12.7.2).
enum class EapolKeyInfoBit : std::uint16_t {
  DescriptorVersionMask = 0x0007,
  KeyTypePairwise = 0x0008,
  Install = 0x0040,
  Ack = 0x0080,
  Mic = 0x0100,
  Secure = 0x0200,
  Error = 0x0400,
  Request = 0x0800,
  EncryptedKeyData = 0x1000,
  SmkMessage = 0x2000,
};

enum class EapolMessage : std::uint8_t {
  Unknown = 0,
  M1,
  M2,
  M3,
  M4,
  Group1,
  Group2,
};

inline std::string_view toString(EapolMessage message) noexcept {
  switch (message) {
    case EapolMessage::M1:
      return "M1";
    case EapolMessage::M2:
      return "M2";
    case EapolMessage::M3:
      return "M3";
    case EapolMessage::M4:
      return "M4";
    case EapolMessage::Group1:
      return "group-1";
    case EapolMessage::Group2:
      return "group-2";
    case EapolMessage::Unknown:
      break;
  }
  return "unknown";
}

inline std::uint16_t readBe16(const std::uint8_t* data) noexcept {
  return static_cast<std::uint16_t>(
      (static_cast<std::uint16_t>(data[0]) << 8) | data[1]);
}

inline std::uint64_t readBe64(const std::uint8_t* data) noexcept {
  std::uint64_t value = 0;
  for (int i = 0; i < 8; ++i) {
    value = (value << 8) | data[i];
  }
  return value;
}

inline bool hasKeyInfoBit(std::uint16_t keyInfo,
                          EapolKeyInfoBit bit) noexcept {
  return (keyInfo & static_cast<std::uint16_t>(bit)) != 0;
}

// Classifies the four-way (pairwise) handshake from the Key Information flags.
// Group-key messages are labelled separately because they are not part of the
// PMKID/4-way material.
inline EapolMessage classifyEapolMessage(std::uint16_t keyInfo) noexcept {
  const bool pairwise = hasKeyInfoBit(keyInfo, EapolKeyInfoBit::KeyTypePairwise);
  const bool install = hasKeyInfoBit(keyInfo, EapolKeyInfoBit::Install);
  const bool ack = hasKeyInfoBit(keyInfo, EapolKeyInfoBit::Ack);
  const bool mic = hasKeyInfoBit(keyInfo, EapolKeyInfoBit::Mic);
  const bool secure = hasKeyInfoBit(keyInfo, EapolKeyInfoBit::Secure);
  const bool request = hasKeyInfoBit(keyInfo, EapolKeyInfoBit::Request);

  if (request) {
    return EapolMessage::Unknown;  // EAPOL-Key Request (not a handshake msg)
  }
  if (!pairwise) {
    if (ack && !mic) {
      return EapolMessage::Group1;
    }
    if (!ack && mic) {
      return EapolMessage::Group2;
    }
    return EapolMessage::Unknown;
  }
  if (ack && mic) {
    // M3 acknowledgement. Install is normally set, but some APs omit it.
    (void)install;
    return EapolMessage::M3;
  }
  if (ack && !mic && !secure) {
    return EapolMessage::M1;
  }
  if (!ack && mic && secure) {
    return EapolMessage::M4;
  }
  if (!ack && mic && !secure) {
    return EapolMessage::M2;
  }
  return EapolMessage::Unknown;
}

struct EapolKeyFrame {
  std::uint8_t version{0};
  std::uint8_t descriptorType{0};
  std::uint16_t keyInfo{0};
  std::uint16_t keyLength{0};
  std::uint64_t replayCounter{0};
  std::array<std::uint8_t, kEapolNonceBytes> nonce{};
  std::array<std::uint8_t, kEapolMicBytes> mic{};
  std::optional<std::array<std::uint8_t, kEapolPmkidBytes>> pmkid{};
  EapolMessage message{EapolMessage::Unknown};
  std::uint8_t descriptorVersion{0};
  bool pairwise{false};
  bool install{false};
  bool ack{false};
  bool micSet{false};
  bool secure{false};
  bool error{false};
  bool request{false};
  bool encryptedKeyData{false};
  std::vector<std::uint8_t> keyData{};
};

// Finds the first PMKID key-data element. The KDE layout is
// type(0xDD), length, OUI 00-0F-AC, data type 4, 16-byte PMKID.
inline std::optional<std::array<std::uint8_t, kEapolPmkidBytes>> findPmkidKde(
    const std::uint8_t* data, std::size_t size) noexcept {
  std::size_t offset = 0;
  while (offset + 2 <= size) {
    const std::uint8_t type = data[offset];
    const std::size_t length = data[offset + 1];
    const std::size_t end = offset + 2 + length;
    if (end > size) {
      break;
    }
    if (type == 0xDD && length >= 20 && data[offset + 2] == 0x00 &&
        data[offset + 3] == 0x0F && data[offset + 4] == 0xAC &&
        data[offset + 5] == 0x04) {
      std::array<std::uint8_t, kEapolPmkidBytes> pmkid{};
      for (std::size_t i = 0; i < pmkid.size(); ++i) {
        pmkid[i] = data[offset + 6 + i];
      }
      return pmkid;
    }
    offset = end;
  }
  return std::nullopt;
}

// Parses a bare EAPOL-Key frame (the 802.1X payload, not the 802.11 header).
inline Result<EapolKeyFrame> parseEapolKey(const std::uint8_t* data,
                                           std::size_t size) {
  if (data == nullptr) {
    return Result<EapolKeyFrame>::fail(ErrorCode::InvalidArgument,
                                       "EAPOL frame is null");
  }
  if (size < kEapolKeyFixedBytes) {
    return Result<EapolKeyFrame>::fail(ErrorCode::CorruptData,
                                       "EAPOL-Key frame is too short");
  }
  if (data[0] != kEapolVersion1 && data[0] != kEapolVersion2) {
    return Result<EapolKeyFrame>::fail(ErrorCode::Unsupported,
                                       "unsupported EAPOL version");
  }
  if (data[1] != kEapolTypeKey) {
    return Result<EapolKeyFrame>::fail(ErrorCode::Unsupported,
                                       "not an EAPOL-Key frame");
  }

  const std::size_t declaredBody = readBe16(data + 2);
  if (declaredBody < kEapolKeyDescriptorBytes) {
    return Result<EapolKeyFrame>::fail(ErrorCode::CorruptData,
                                       "EAPOL-Key body is too short");
  }
  if (declaredBody > size - kEapolHeaderBytes) {
    return Result<EapolKeyFrame>::fail(ErrorCode::CorruptData,
                                       "EAPOL-Key body is truncated");
  }

  const std::uint8_t* body = data + kEapolHeaderBytes;
  if (body[0] != kEapolKeyDescriptorRsn) {
    return Result<EapolKeyFrame>::fail(ErrorCode::Unsupported,
                                       "EAPOL key descriptor is not RSN");
  }

  const std::size_t keyDataLength =
      readBe16(body + kEapolKeyDescriptorBytes - 2);
  if (keyDataLength > declaredBody - kEapolKeyDescriptorBytes) {
    return Result<EapolKeyFrame>::fail(ErrorCode::CorruptData,
                                       "EAPOL key data length is invalid");
  }
  if (keyDataLength > kEapolMaxKeyDataBytes) {
    return Result<EapolKeyFrame>::fail(ErrorCode::InvalidArgument,
                                       "EAPOL key data exceeds bound");
  }

  EapolKeyFrame frame;
  frame.version = data[0];
  frame.descriptorType = body[0];
  frame.keyInfo = readBe16(body + 1);
  frame.keyLength = readBe16(body + 3);
  frame.replayCounter = readBe64(body + 5);

  for (std::size_t i = 0; i < frame.nonce.size(); ++i) {
    frame.nonce[i] = body[13 + i];
  }
  for (std::size_t i = 0; i < frame.mic.size(); ++i) {
    frame.mic[i] = body[77 + i];
  }

  frame.descriptorVersion =
      frame.keyInfo & static_cast<std::uint16_t>(
                          EapolKeyInfoBit::DescriptorVersionMask);
  frame.pairwise = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::KeyTypePairwise);
  frame.install = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::Install);
  frame.ack = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::Ack);
  frame.micSet = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::Mic);
  frame.secure = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::Secure);
  frame.error = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::Error);
  frame.request = hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::Request);
  frame.encryptedKeyData =
      hasKeyInfoBit(frame.keyInfo, EapolKeyInfoBit::EncryptedKeyData);
  frame.message = classifyEapolMessage(frame.keyInfo);

  const std::uint8_t* keyData = body + kEapolKeyDescriptorBytes;
  frame.keyData.assign(keyData, keyData + keyDataLength);
  if (!frame.encryptedKeyData) {
    frame.pmkid = findPmkidKde(frame.keyData.data(), frame.keyData.size());
  }

  return Result<EapolKeyFrame>::ok(std::move(frame));
}

// Location of an EAPOL payload inside a captured 802.11 data frame.
struct EapolFrameLocation {
  MacAddress bssid{};
  MacAddress station{};
  std::size_t offset{0};
  std::size_t length{0};
};

// Minimal 802.11 data-frame walk: header length, addresses, LLC/SNAP
// EtherType. It decodes nothing beyond what EAPOL capture needs.
inline Result<EapolFrameLocation> locateEapolInDataFrame(
    const std::vector<std::uint8_t>& data) {
  if (data.size() < 24) {
    return Result<EapolFrameLocation>::fail(ErrorCode::CorruptData,
                                            "802.11 frame is too short");
  }

  const std::uint16_t frameControl =
      static_cast<std::uint16_t>(data[0]) |
      static_cast<std::uint16_t>(static_cast<std::uint16_t>(data[1]) << 8);
  const std::uint8_t type = (frameControl >> 2) & 0x03U;
  if (type != 2) {
    return Result<EapolFrameLocation>::fail(ErrorCode::NotFound,
                                            "not an 802.11 data frame");
  }
  const std::uint8_t subtype = (frameControl >> 4) & 0x0FU;
  const bool toDs = (frameControl & 0x0100U) != 0;
  const bool fromDs = (frameControl & 0x0200U) != 0;
  const bool protectedFrame = (frameControl & 0x4000U) != 0;
  const bool order = (frameControl & 0x8000U) != 0;

  if (protectedFrame) {
    return Result<EapolFrameLocation>::fail(ErrorCode::Unsupported,
                                            "protected frame is encrypted");
  }
  if (toDs && fromDs) {
    return Result<EapolFrameLocation>::fail(ErrorCode::Unsupported,
                                            "WDS data frame has no clear BSSID");
  }

  std::size_t header = 24;
  if (subtype & 0x08U) {  // QoS data
    header += 2;
  }
  if (order) {
    header += 4;
  }
  if (data.size() < header) {
    return Result<EapolFrameLocation>::fail(ErrorCode::CorruptData,
                                            "802.11 header is truncated");
  }

  const auto macAt = [&data](std::size_t offset) {
    return MacAddress::fromBytes(data.data() + offset);
  };

  EapolFrameLocation location;
  if (toDs) {
    location.bssid = macAt(4);    // addr1
    location.station = macAt(10); // addr2
  } else if (fromDs) {
    location.station = macAt(4);   // addr1
    location.bssid = macAt(10);    // addr2
  } else {
    location.bssid = macAt(16);    // addr3 (IBSS BSSID)
    location.station = macAt(10);  // addr2 (SA)
  }

  if (!isUsableWifiAddress(location.bssid) ||
      !isUsableWifiAddress(location.station) ||
      location.bssid == location.station) {
    return Result<EapolFrameLocation>::fail(
        ErrorCode::CorruptData, "802.11 frame has no usable peer addresses");
  }

  // LLC/SNAP: AA AA 03 00 00 00 88 8E.
  if (data.size() < header + 8) {
    return Result<EapolFrameLocation>::fail(ErrorCode::NotFound,
                                            "no LLC/SNAP payload");
  }
  const std::uint8_t* llc = data.data() + header;
  if (llc[0] != 0xAA || llc[1] != 0xAA || llc[2] != 0x03 || llc[3] != 0x00 ||
      llc[4] != 0x00 || llc[5] != 0x00 || readBe16(llc + 6) != kEtherTypeEapol) {
    return Result<EapolFrameLocation>::fail(ErrorCode::NotFound,
                                            "payload is not EAPOL");
  }

  location.offset = header + 8;
  location.length = data.size() - location.offset;
  return Result<EapolFrameLocation>::ok(location);
}

// One peer's observed four-way handshake. Message slots are indexed M1..M4.
struct EapolHandshakeRecord {
  MacAddress bssid{};
  MacAddress station{};
  std::array<bool, 4> received{{false, false, false, false}};
  std::array<std::vector<std::uint8_t>, 4> frames{};
  std::optional<std::array<std::uint8_t, kEapolNonceBytes>> apNonce{};
  std::optional<std::array<std::uint8_t, kEapolNonceBytes>> stationNonce{};
  std::optional<std::array<std::uint8_t, kEapolPmkidBytes>> pmkid{};
  std::uint64_t m1Replay{0};
  bool haveM1Replay{false};
  bool pairNotified{false};
  bool pmkidNotified{false};
  bool completeNotified{false};
  SystemTime firstSeen{};
  SystemTime lastSeen{};

  std::size_t messageCount() const noexcept {
    std::size_t count = 0;
    for (const bool seen : received) {
      if (seen) {
        ++count;
      }
    }
    return count;
  }

  // The minimum material for a 4-way hash: M1+M2 or M2+M3.
  bool hasPair() const noexcept {
    return (received[0] && received[1]) || (received[1] && received[2]);
  }

  bool complete() const noexcept {
    return received[0] && received[1] && received[2] && received[3];
  }
};

struct EapolCaptureStats {
  std::uint64_t frames{0};       // frames offered to the capture
  std::uint64_t eapol{0};        // EAPOL-Key frames parsed
  std::uint64_t handshakes{0};   // peer handshakes with a usable pair
  std::uint64_t completed{0};    // peer handshakes with all four messages
  std::uint64_t pmkids{0};       // peer handshakes with an extracted PMKID
  std::uint64_t dropped{0};      // non-EAPOL frames or invalid peers
  std::uint64_t malformed{0};    // EAPOL-looking frames that failed to parse
};

using EapolHandshakeSink = std::function<void(const EapolHandshakeRecord&)>;
using EapolPmkidSink = std::function<void(const EapolHandshakeRecord&)>;

// Captures EAPOL-Key frames and correlates them per (BSSID, station) pair.
//
// Feed either complete 802.11 data frames via onFrame() or bare EAPOL payloads
// via onPayload(). The class performs no radio I/O and never logs key material.
class EapolCapture final {
 public:
  explicit EapolCapture(ILogSink* log = nullptr) : log_(log) {}

  void setHandshakeSink(EapolHandshakeSink sink) {
    handshakeSink_ = std::move(sink);
  }
  void setPmkidSink(EapolPmkidSink sink) { pmkidSink_ = std::move(sink); }

  Status onFrame(const WifiFrame& frame) {
    if (!validateWifiFrame(frame).isOk()) {
      stats_.dropped += 1;
      return Status::fail(ErrorCode::InvalidArgument,
                          "Wi-Fi frame failed validation");
    }
    stats_.frames += 1;

    auto located = locateEapolInDataFrame(frame.data);
    if (!located.hasValue()) {
      stats_.dropped += 1;
      return Status::fail(located.error().code, located.error().detail);
    }

    const auto& location = located.value();
    return onPayload(frame.data.data() + location.offset, location.length,
                     location.bssid, location.station, frame.at);
  }

  Status onPayload(const std::uint8_t* eapol, std::size_t size,
                   const MacAddress& bssid, const MacAddress& station,
                   SystemTime at = {}) {
    if (eapol == nullptr || !isUsableWifiAddress(bssid) ||
        !isUsableWifiAddress(station) || bssid == station) {
      stats_.dropped += 1;
      return Status::fail(ErrorCode::InvalidArgument,
                          "EAPOL capture needs usable peer addresses");
    }

    auto parsed = parseEapolKey(eapol, size);
    if (!parsed.hasValue()) {
      stats_.malformed += 1;
      return Status::fail(parsed.error().code, parsed.error().detail);
    }
    stats_.eapol += 1;

    auto* record = recordFor(bssid, station);
    if (record == nullptr) {
      stats_.dropped += 1;
      return Status::fail(ErrorCode::Busy,
                          "EAPOL capture peer table is full");
    }

    apply(*record, parsed.value(), eapol, size, at);
    return Status::ok();
  }

  const std::vector<EapolHandshakeRecord>& handshakes() const noexcept {
    return records_;
  }

  const EapolCaptureStats& stats() const noexcept { return stats_; }

  void reset() {
    records_.clear();
    stats_ = EapolCaptureStats{};
  }

 private:
  EapolHandshakeRecord* recordFor(const MacAddress& bssid,
                                  const MacAddress& station) {
    for (auto& record : records_) {
      if (record.bssid == bssid && record.station == station) {
        return &record;
      }
    }
    if (records_.size() >= kEapolMaxTrackedPeers) {
      return nullptr;
    }
    EapolHandshakeRecord record;
    record.bssid = bssid;
    record.station = station;
    records_.push_back(std::move(record));
    return &records_.back();
  }

  static int slotFor(EapolMessage message) noexcept {
    switch (message) {
      case EapolMessage::M1:
        return 0;
      case EapolMessage::M2:
        return 1;
      case EapolMessage::M3:
        return 2;
      case EapolMessage::M4:
        return 3;
      default:
        return -1;
    }
  }

  void resetMessages(EapolHandshakeRecord& record) {
    record.received = {{false, false, false, false}};
    for (auto& frame : record.frames) {
      frame.clear();
    }
    record.apNonce.reset();
    record.stationNonce.reset();
    record.pmkid.reset();
    record.pairNotified = false;
    record.pmkidNotified = false;
    record.completeNotified = false;
    record.haveM1Replay = false;
  }

  void apply(EapolHandshakeRecord& record, const EapolKeyFrame& frame,
             const std::uint8_t* raw, std::size_t size, SystemTime at) {
    const int slot = slotFor(frame.message);
    if (frame.message == EapolMessage::M1) {
      // A new M1 replay counter starts a new handshake for this peer.
      if (record.haveM1Replay && record.m1Replay != frame.replayCounter &&
          record.messageCount() > 0) {
        resetMessages(record);
      }
      record.m1Replay = frame.replayCounter;
      record.haveM1Replay = true;
      record.apNonce = frame.nonce;
    } else if (frame.message == EapolMessage::M2) {
      record.stationNonce = frame.nonce;
    } else if (frame.message == EapolMessage::M3) {
      record.apNonce = frame.nonce;
    } else if (frame.message == EapolMessage::M4) {
      record.stationNonce = frame.nonce;
    }

    if (slot >= 0) {
      record.received[static_cast<std::size_t>(slot)] = true;
      record.frames[static_cast<std::size_t>(slot)].assign(raw, raw + size);
    }

    if (frame.pmkid.has_value() && !record.pmkid.has_value()) {
      record.pmkid = frame.pmkid;
      if (!record.pmkidNotified) {
        record.pmkidNotified = true;
        stats_.pmkids += 1;
        logLine("PMKID captured");
        if (pmkidSink_) {
          pmkidSink_(record);
        }
      }
    }

    const bool first = record.firstSeen == SystemTime{};
    if (first) {
      record.firstSeen = at;
    }
    record.lastSeen = at;

    if (record.hasPair() && !record.pairNotified) {
      record.pairNotified = true;
      stats_.handshakes += 1;
      logLine("EAPOL handshake captured");
      if (handshakeSink_) {
        handshakeSink_(record);
      }
    }
    if (record.complete() && !record.completeNotified) {
      record.completeNotified = true;
      stats_.completed += 1;
      logLine("EAPOL handshake complete (M1-M4)");
    }
  }

  void logLine(const char* message) {
    if (log_ != nullptr) {
      LogRecord record;
      record.level = LogLevel::Info;
      record.category = LogCategory::Wifi;
      record.message = message;
      log_->write(record);
    }
  }

  ILogSink* log_{nullptr};
  EapolHandshakeSink handshakeSink_{};
  EapolPmkidSink pmkidSink_{};
  std::vector<EapolHandshakeRecord> records_{};
  EapolCaptureStats stats_{};
};

// Uppercase hex for hash export. Accepts arbitrary bytes; used for PMKID,
// MAC addresses, and the SSID field.
inline std::string eapolHex(const std::uint8_t* data, std::size_t size) {
  static constexpr char kHex[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(size * 2);
  for (std::size_t i = 0; i < size; ++i) {
    out.push_back(kHex[data[i] >> 4]);
    out.push_back(kHex[data[i] & 0x0F]);
  }
  return out;
}

inline std::string eapolMacHex(const MacAddress& address) {
  if (!address.valid) {
    return {};
  }
  return eapolHex(address.bytes.data(), address.bytes.size());
}

// hc22000 PMKID line:
//   WPA*01*PMKID*MAC_AP*MAC_CLIENT*ESSID***
// Returns an empty string when the record has no PMKID or usable addresses.
// The SSID is caller-supplied because EAPOL itself does not carry it.
inline std::string formatPmkidLine(const EapolHandshakeRecord& record,
                                  std::string_view ssid = {}) {
  if (!record.pmkid.has_value() || !isUsableWifiAddress(record.bssid) ||
      !isUsableWifiAddress(record.station)) {
    return {};
  }
  std::string line = "WPA*01*";
  line += eapolHex(record.pmkid->data(), record.pmkid->size());
  line += '*';
  line += eapolMacHex(record.bssid);
  line += '*';
  line += eapolMacHex(record.station);
  line += '*';
  line += eapolHex(reinterpret_cast<const std::uint8_t*>(ssid.data()),
                   ssid.size());
  line += "***";
  return line;
}

}  // namespace figlicious::core
