// Export contracts: WiGLE-style Wi-Fi CSV, IEEE 802.11 PCAP, and a session
// manifest.
//
// Evidence:
//   0x62128 exact Wi-Fi CSV header
//   0x620ad CSV name "%s/%s%04d%02d%02d_%02d%02d%02d.csv"
//   0x620d0 CSV name "%s/%s%03d.csv"
//   0x620de "/wardriving/figlicious_overflow.csv"
//   0x3dc16 PCAP name "%s/%s_%d.pcap"
//   0x3dc35 "[EAPOL] PCAP saved: %s"
//   0x5980d "VALID PCAP  |  ~%lu FRAMES"; 0x599b3 "FORMAT: PCAP (IEEE 802.11)"
//
// There is NO manifest string or manifest schema in the provided slices.
// Manifest support below is therefore [INFERRED] session metadata, not a
// claimed FIGlicious file format. No CSV schema for BLE/drone records is
// asserted; only the Wi-Fi header is confirmed.
//
// PCAP: the slices confirm the format label ("FORMAT: PCAP (IEEE 802.11)",
// 0x599b3) and the magic check ("INVALID PCAP MAGIC", 0x59828), but not the
// byte values. The encoders below implement the public libpcap file format
// (little-endian, magic 0xa1b2c3d4) and use DLT_IEEE802_11 (105). Choosing
// that link type is [INFERRED] from the two labels; no firmware byte layout is
// claimed.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/common/result.hpp"
#include "core/common/types.hpp"
#include "core/gps/gps.hpp"
#include "core/wifi/wifi_types.hpp"

namespace figlicious::core {

inline constexpr std::string_view kWigleCsvHeader =
    "MAC,SSID,AuthMode,FirstSeen,Channel,Frequency,RSSI,CurrentLatitude,"
    "CurrentLongitude,AltitudeMeters,AccuracyMeters,RCOIs,MfgrId,Type";

inline std::string csvField(std::string_view value) {
  bool needs_quotes = false;
  for (const char c : value) {
    if (c == ',' || c == '"' || c == '\r' || c == '\n') {
      needs_quotes = true;
      break;
    }
  }
  if (!needs_quotes) {
    return std::string(value);
  }
  std::string out;
  out.reserve(value.size() + 2);
  out.push_back('"');
  for (const char c : value) {
    if (c == '"') {
      out.push_back('"');
    }
    out.push_back(c);
  }
  out.push_back('"');
  return out;
}

// Host-side UTC conversion. Both std::gmtime and the platform reentrant forms
// can fail for an out-of-range time_t; a failed conversion falls back to the
// Unix epoch instead of dereferencing a null pointer. The reentrant form also
// keeps concurrent exporters from sharing one static std::tm.
inline std::tm utcTm(SystemTime time) {
  std::tm tm{};
  tm.tm_year = 70;  // 1970-01-01T00:00:00Z fallback
  tm.tm_mon = 0;
  tm.tm_mday = 1;
  const std::time_t as_time_t = std::chrono::system_clock::to_time_t(time);
#if defined(_WIN32)
  if (gmtime_s(&tm, &as_time_t) != 0) {
    tm = std::tm{};
    tm.tm_year = 70;
    tm.tm_mday = 1;
  }
#else
  if (gmtime_r(&as_time_t, &tm) == nullptr) {
    tm = std::tm{};
    tm.tm_year = 70;
    tm.tm_mday = 1;
  }
#endif
  return tm;
}

// [INFERRED] The header names are confirmed; the timestamp serialization is
// not. ISO-8601 UTC is explicit and lossless for host consumers.
inline std::string formatUtcIso8601(SystemTime time) {
  const std::tm tm = utcTm(time);
  char buffer[32]{};
  std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02dT%02d:%02d:%02dZ",
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec);
  return std::string(buffer);
}

// Builds one WiGLE-shaped row. Missing GPS is represented by empty fields,
// matching the no-fix behavior evidenced by "GPS:NO FIX"/"GPS: No Fix".
inline std::string wigleCsvRow(const WifiApObservation& ap,
                               const FixAttachment& fix) {
  const bool has_fix = fix.fix.has_value() && fix.fix->hasCoordinates() &&
                       fix.status != FixStatus::Dropped;
  std::string row;
  row += csvField(ap.bssid.toString());
  row += ',';
  row += csvField(ap.ssid);
  row += ',';
  row += csvField(toString(ap.authMode));
  row += ',';
  row += csvField(formatUtcIso8601(ap.firstSeen));
  row += ',';
  row += std::to_string(ap.channel);
  row += ',';
  row += std::to_string(ap.frequencyMhz);
  row += ',';
  row += std::to_string(static_cast<int>(ap.rssiDbm));
  row += ',';
  row += has_fix ? std::to_string(fix.fix->latitude) : std::string();
  row += ',';
  row += has_fix ? std::to_string(fix.fix->longitude) : std::string();
  row += ',';
  row += has_fix ? std::to_string(fix.fix->altitudeMeters) : std::string();
  row += ',';
  row += has_fix ? std::to_string(fix.fix->accuracyMeters) : std::string();
  row += ',';  // RCOIs: not exposed by the slices.
  row += ',';  // MfgrId: not exposed by the slices.
  row += csvField(ap.typeTag);
  return row;
}

struct WifiCsvRecord {
  WifiApObservation ap{};
  FixAttachment fix{};
};

enum class ExportFormat : std::uint8_t {
  CsvWigle = 0,
  PcapIeee80211,
  Manifest,
};

inline std::string_view toString(ExportFormat format) noexcept {
  switch (format) {
    case ExportFormat::CsvWigle:
      return "csv-wigle";
    case ExportFormat::PcapIeee80211:
      return "pcap-ieee80211";
    case ExportFormat::Manifest:
      return "manifest";
  }
  return "unknown";
}

struct ExportArtifact {
  ExportFormat format{ExportFormat::CsvWigle};
  std::string path{};
  std::uint64_t records{0};
  std::uint64_t bytes{0};
  Status status{};
};

struct ExportReport {
  std::vector<ExportArtifact> artifacts{};

  bool ok() const noexcept {
    for (const auto& artifact : artifacts) {
      if (!artifact.status.isOk()) {
        return false;
      }
    }
    return true;
  }
};

struct PcapFrame {
  SystemTime timestamp{};
  std::uint8_t channel{0};
  int8_t rssiDbm{0};
  std::vector<std::uint8_t> data{};
  // 0 means "same as data.size()". Callers that truncate at snaplen set the
  // original on-wire length here.
  std::uint32_t originalLength{0};
};

// Public libpcap constants. DLT_IEEE802_11 is the headerless 802.11 link type;
// DLT_IEEE802_11_RADIO is exposed for callers that supply radiotap bytes.
enum class PcapLinkType : std::uint32_t {
  Ieee80211 = 105,
  Ieee80211Radiotap = 127,
};

inline constexpr std::uint32_t kPcapMagicMicroseconds = 0xa1b2c3d4U;
inline constexpr std::uint16_t kPcapVersionMajor = 2;
inline constexpr std::uint16_t kPcapVersionMinor = 4;
inline constexpr std::uint32_t kPcapDefaultSnapLen = 65535;

struct PcapGlobalHeader {
  std::uint32_t magic{kPcapMagicMicroseconds};
  std::uint16_t versionMajor{kPcapVersionMajor};
  std::uint16_t versionMinor{kPcapVersionMinor};
  std::int32_t thisZoneSeconds{0};
  std::uint32_t sigFigs{0};
  std::uint32_t snapLen{kPcapDefaultSnapLen};
  std::uint32_t network{static_cast<std::uint32_t>(PcapLinkType::Ieee80211)};
};

struct PcapPacketHeader {
  std::uint32_t tsSeconds{0};
  std::uint32_t tsMicroseconds{0};
  std::uint32_t includedLength{0};
  std::uint32_t originalLength{0};
};

using PcapGlobalHeaderBytes = std::array<std::uint8_t, 24>;
using PcapPacketHeaderBytes = std::array<std::uint8_t, 16>;

namespace detail {
inline void writeLe16(std::uint8_t* out, std::uint16_t value) noexcept {
  out[0] = static_cast<std::uint8_t>(value & 0xFFU);
  out[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
}
inline void writeLe32(std::uint8_t* out, std::uint32_t value) noexcept {
  out[0] = static_cast<std::uint8_t>(value & 0xFFU);
  out[1] = static_cast<std::uint8_t>((value >> 8) & 0xFFU);
  out[2] = static_cast<std::uint8_t>((value >> 16) & 0xFFU);
  out[3] = static_cast<std::uint8_t>((value >> 24) & 0xFFU);
}
}  // namespace detail

inline PcapGlobalHeaderBytes encodePcapGlobalHeader(
    const PcapGlobalHeader& header) {
  PcapGlobalHeaderBytes bytes{};
  detail::writeLe32(bytes.data() + 0, header.magic);
  detail::writeLe16(bytes.data() + 4, header.versionMajor);
  detail::writeLe16(bytes.data() + 6, header.versionMinor);
  detail::writeLe32(bytes.data() + 8, static_cast<std::uint32_t>(header.thisZoneSeconds));
  detail::writeLe32(bytes.data() + 12, header.sigFigs);
  detail::writeLe32(bytes.data() + 16, header.snapLen);
  detail::writeLe32(bytes.data() + 20, header.network);
  return bytes;
}

inline PcapPacketHeader makePcapPacketHeader(const PcapFrame& frame) {
  PcapPacketHeader header;
  header.includedLength = static_cast<std::uint32_t>(frame.data.size());
  header.originalLength = frame.originalLength != 0
                              ? frame.originalLength
                              : header.includedLength;
  if (frame.timestamp <= SystemTime{}) {
    return header;
  }
  const auto since_epoch = frame.timestamp.time_since_epoch();
  const auto seconds =
      std::chrono::duration_cast<std::chrono::seconds>(since_epoch);
  const auto micros =
      std::chrono::duration_cast<std::chrono::microseconds>(since_epoch -
                                                            seconds);
  header.tsSeconds = static_cast<std::uint32_t>(seconds.count());
  header.tsMicroseconds = static_cast<std::uint32_t>(micros.count());
  return header;
}

inline PcapPacketHeaderBytes encodePcapPacketHeader(
    const PcapPacketHeader& header) {
  PcapPacketHeaderBytes bytes{};
  detail::writeLe32(bytes.data() + 0, header.tsSeconds);
  detail::writeLe32(bytes.data() + 4, header.tsMicroseconds);
  detail::writeLe32(bytes.data() + 8, header.includedLength);
  detail::writeLe32(bytes.data() + 12, header.originalLength);
  return bytes;
}

// A complete record as a sink would serialize it. Kept separate from PcapFrame
// so callers can inspect the header without re-deriving it.
struct PcapRecord {
  PcapPacketHeader header{};
  std::vector<std::uint8_t> data{};
};

inline PcapRecord makePcapRecord(const PcapFrame& frame) {
  PcapRecord record;
  record.header = makePcapPacketHeader(frame);
  record.data = frame.data;
  return record;
}

class ICsvSink {
 public:
  virtual ~ICsvSink() = default;
  virtual Status begin(const std::string& path, std::string_view header) = 0;
  virtual Status writeRow(std::string_view row) = 0;
  virtual Status end() = 0;
};

class IPcapSink {
 public:
  virtual ~IPcapSink() = default;
  virtual Status begin(const std::string& path) = 0;
  virtual Status writeFrame(const PcapFrame& frame) = 0;
  virtual Status end() = 0;
};

struct ManifestCounts {
  std::uint64_t wifiAps{0};
  std::uint64_t wifiStations{0};
  std::uint64_t bleDevices{0};
  std::uint64_t signetEvents{0};
  std::uint64_t drones{0};
  std::uint64_t duplicates{0};
  std::uint64_t droppedNoFix{0};
};

struct ManifestArtifact {
  std::string kind{};
  std::string path{};
  std::uint64_t records{0};
  bool ok{false};
};

// [INFERRED] No manifest structure exists in the slices.
struct Manifest {
  std::uint32_t schemaVersion{1};
  std::string sessionId{};
  SystemTime startedAt{};
  std::optional<SystemTime> stoppedAt{};
  std::uint64_t durationSeconds{0};
  std::string coreVersion{};
  std::string firmware{};
  std::string board{};
  ManifestCounts counts{};
  GpsStats gps{};
  std::vector<ManifestArtifact> artifacts{};
  std::vector<std::string> notes{};
};

class IManifestSink {
 public:
  virtual ~IManifestSink() = default;
  virtual Status write(const std::string& path, const Manifest& manifest) = 0;
};

// Forward declarations so ExportCoordinator can compose paths.
inline std::string makeSequenceCsvPath(std::string_view dir,
                                       std::string_view prefix,
                                       std::uint32_t index);
inline std::string makeOverflowCsvPath(std::string_view dir,
                                       std::string_view stem);

inline std::string parentDirectory(std::string_view path) {
  const auto slash = path.find_last_of('/');
  if (slash == std::string_view::npos) {
    return ".";
  }
  if (slash == 0) {
    return "/";
  }
  return std::string(path.substr(0, slash));
}

// [INFERRED] Rollover is an explicitly opt-in host policy. The slices only
// show the filename formats ("%s/%s%03d.csv", "/wardriving/*_overflow.csv");
// they do not define when the firmware rolls over or what triggers overflow.
struct CsvRolloverPolicy {
  // 0 == never split.
  std::size_t maxRowsPerFile{0};
  // When non-empty, the first overflow chunk is written here. Any further
  // chunks fall back to the sequence form so no path is written twice.
  std::string overflowPath{};
  // Used when overflowPath is empty: "<dir>/<prefix><NNN>.csv".
  std::uint32_t sequenceStart{1};
  std::string sequencePrefix{"wardrive"};
};

class ExportCoordinator final {
 public:
  ExportCoordinator(ICsvSink* csv, IPcapSink* pcap, IManifestSink* manifest)
      : csv_(csv), pcap_(pcap), manifest_(manifest) {}

  ExportArtifact exportWifiCsv(const std::string& path,
                               const std::vector<WifiCsvRecord>& records) {
    ExportArtifact artifact;
    artifact.format = ExportFormat::CsvWigle;
    artifact.path = path;
    if (csv_ == nullptr) {
      artifact.status = Status::fail(ErrorCode::NotReady, "no CSV sink");
      return artifact;
    }
    artifact.status = csv_->begin(path, kWigleCsvHeader);
    if (!artifact.status.isOk()) {
      return artifact;
    }
    for (const auto& record : records) {
      const auto row = wigleCsvRow(record.ap, record.fix);
      artifact.bytes += row.size() + 1;
      auto status = csv_->writeRow(row);
      if (!status.isOk()) {
        artifact.status = std::move(status);
        (void)csv_->end();
        return artifact;
      }
      artifact.records += 1;
    }
    artifact.status = csv_->end();
    return artifact;
  }

  // Writes WiGLE rows across one or more files. The first chunk goes to
  // primaryPath; later chunks go to overflowPath when set, otherwise to the
  // observed "%s/%s%03d.csv" sequence form. A failure stops the rollover and
  // is returned in that artifact; already-written chunks remain reported.
  ExportReport exportWifiCsvRolling(const std::string& primaryPath,
                                    const std::vector<WifiCsvRecord>& records,
                                    const CsvRolloverPolicy& policy) {
    ExportReport report;
    if (policy.maxRowsPerFile == 0 ||
        records.size() <= policy.maxRowsPerFile) {
      report.artifacts.push_back(exportWifiCsv(primaryPath, records));
      return report;
    }

    const std::string dir = parentDirectory(primaryPath);
    std::size_t offset = 0;
    std::uint32_t chunk = 0;
    while (offset < records.size()) {
      const std::size_t count =
          std::min(policy.maxRowsPerFile, records.size() - offset);
      const auto begin = records.begin() +
                         static_cast<std::ptrdiff_t>(offset);
      const auto end = begin + static_cast<std::ptrdiff_t>(count);
      std::vector<WifiCsvRecord> slice(begin, end);
      std::string path;
      if (chunk == 0) {
        path = primaryPath;
      } else if (chunk == 1 && !policy.overflowPath.empty()) {
        path = policy.overflowPath;
      } else {
        const std::uint32_t sequenceOffset =
            (!policy.overflowPath.empty() && chunk >= 2) ? chunk - 2
                                                         : chunk - 1;
        path = makeSequenceCsvPath(dir, policy.sequencePrefix,
                                   policy.sequenceStart + sequenceOffset);
      }
      report.artifacts.push_back(exportWifiCsv(path, slice));
      if (!report.artifacts.back().status.isOk()) {
        break;
      }
      offset += count;
      ++chunk;
    }
    return report;
  }

  ExportArtifact exportPcap(const std::string& path,
                            const std::vector<PcapFrame>& frames) {
    ExportArtifact artifact;
    artifact.format = ExportFormat::PcapIeee80211;
    artifact.path = path;
    if (pcap_ == nullptr) {
      artifact.status = Status::fail(ErrorCode::NotReady, "no PCAP sink");
      return artifact;
    }
    artifact.status = pcap_->begin(path);
    if (!artifact.status.isOk()) {
      return artifact;
    }
    for (const auto& frame : frames) {
      artifact.bytes += frame.data.size();
      auto status = pcap_->writeFrame(frame);
      if (!status.isOk()) {
        artifact.status = std::move(status);
        (void)pcap_->end();
        return artifact;
      }
      artifact.records += 1;
    }
    artifact.status = pcap_->end();
    return artifact;
  }

  ExportArtifact exportManifest(const std::string& path,
                                const Manifest& manifest) {
    ExportArtifact artifact;
    artifact.format = ExportFormat::Manifest;
    artifact.path = path;
    artifact.records = 1;
    if (manifest_ == nullptr) {
      artifact.status = Status::fail(ErrorCode::NotReady, "no manifest sink");
      return artifact;
    }
    artifact.status = manifest_->write(path, manifest);
    return artifact;
  }

 private:
  ICsvSink* csv_{nullptr};
  IPcapSink* pcap_{nullptr};
  IManifestSink* manifest_{nullptr};
};

// Exact evidence: "%s/%s%04d%02d%02d_%02d%02d%02d.csv" (0x620ad).
inline std::string makeWardriveCsvPath(std::string_view dir,
                                       std::string_view prefix,
                                       SystemTime at) {
  const std::tm tm = utcTm(at);
  char tail[96]{};
  std::snprintf(tail, sizeof(tail), "%.*s%04d%02d%02d_%02d%02d%02d.csv",
                static_cast<int>(prefix.size()), prefix.data(),
                tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour,
                tm.tm_min, tm.tm_sec);
  return std::string(dir) + "/" + tail;
}

// Exact evidence: "%s/%s%03d.csv" (0x620d0).
inline std::string makeSequenceCsvPath(std::string_view dir,
                                       std::string_view prefix,
                                       std::uint32_t index) {
  char tail[96]{};
  std::snprintf(tail, sizeof(tail), "%.*s%03u.csv",
                static_cast<int>(prefix.size()), prefix.data(),
                static_cast<unsigned>(index));
  return std::string(dir) + "/" + tail;
}

// Evidence: "/wardriving/figlicious_overflow.csv" (0x620de). The stem is
// caller-supplied; the core does not hardcode another product's name.
inline std::string makeOverflowCsvPath(std::string_view dir,
                                       std::string_view stem) {
  return std::string(dir) + "/" + std::string(stem) + "_overflow.csv";
}

// Exact evidence: "%s/%s_%d.pcap" (0x3dc16).
inline std::string makePcapPath(std::string_view dir, std::string_view stem,
                                std::uint32_t index) {
  return std::string(dir) + "/" + std::string(stem) + "_" +
         std::to_string(index) + ".pcap";
}

}  // namespace figlicious::core
