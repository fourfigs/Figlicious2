#include "core/figlicious.hpp"

#include <csignal>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {
using namespace figlicious::core;
namespace fs = std::filesystem;

// Runner-only defensive caps. They keep the host harness bounded even when a
// long script or a large descriptor is supplied.
inline constexpr std::size_t kHostBleDbMaxBytes = 1U << 20;      // 1 MiB
inline constexpr std::size_t kHostBleDbMaxEntries = 4096;
inline constexpr std::size_t kHostBleDbMaxLineBytes = 1024;
inline constexpr std::size_t kMemorySinkMaxBytes = 16U << 20;    // 16 MiB
inline constexpr std::size_t kMemorySinkMaxFiles = 4096;

std::string json(std::string_view text) {
  std::string out = "\"";
  const char* hex = "0123456789abcdef";
  for (char raw : text) {
    const unsigned char c = static_cast<unsigned char>(raw);
    if (c == '"' || c == '\\') {
      out += '\\';
      out += static_cast<char>(c);
    } else if (c < 0x20) {
      out += "\\u00";
      out += hex[c >> 4];
      out += hex[c & 15];
    } else {
      out += static_cast<char>(c);
    }
  }
  return out + '"';
}

void emit(const std::string& line) { std::cout << line << std::endl; }

bool check(const Status& status, std::string_view operation) {
  if (status.isOk()) return true;
  emit("{\"type\":\"error\",\"operation\":" + json(operation) +
       ",\"code\":" + std::to_string(static_cast<int>(status.error.code)) +
       ",\"detail\":" + json(status.error.detail) + "}");
  return false;
}

std::string trimAscii(std::string_view text) {
  std::size_t begin = 0;
  while (begin < text.size() &&
         (text[begin] == ' ' || text[begin] == '\t' || text[begin] == '\r')) {
    ++begin;
  }
  std::size_t end = text.size();
  while (end > begin &&
         (text[end - 1] == ' ' || text[end - 1] == '\t' ||
          text[end - 1] == '\r')) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

std::string upperAscii(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (const char c : text) {
    out.push_back((c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A')
                                         : c);
  }
  return out;
}

// Parses a 16-bit company identifier in decimal or 0x-prefixed hex form.
std::optional<std::uint16_t> parseCompanyId(std::string_view text) {
  if (text.empty()) return std::nullopt;
  std::size_t index = 0;
  unsigned base = 10;
  if (text.size() > 2 && text[0] == '0' &&
      (text[1] == 'x' || text[1] == 'X')) {
    base = 16;
    index = 2;
  }
  if (index >= text.size()) return std::nullopt;
  unsigned long value = 0;
  for (; index < text.size(); ++index) {
    int digit = -1;
    if (base == 16) {
      digit = hexNibble(text[index]);
    } else if (text[index] >= '0' && text[index] <= '9') {
      digit = text[index] - '0';
    }
    if (digit < 0) return std::nullopt;
    value = value * base + static_cast<unsigned long>(digit);
    if (value > 0xFFFFUL) return std::nullopt;
  }
  return static_cast<std::uint16_t>(value);
}

bool parsePositiveCount(const std::string& text, std::size_t& out) {
  if (text.empty() || text[0] == '-') return false;
  std::istringstream parser(text);
  std::size_t value = 0;
  parser >> value;
  if (!parser) return false;
  parser >> std::ws;
  if (!parser.eof() || value == 0) return false;
  out = value;
  return true;
}

Status unsupported() {
  return Status::fail(ErrorCode::Unsupported, "not supported by passive mock");
}

class MockWifi final : public IWifiRadio {
 public:
  Status init(const RadioInitPolicy&) override { state_.initialized = true; return Status::ok(); }
  Status start() override { state_.monitorMode = true; return Status::ok(); }
  Status stop() override { state_.monitorMode = false; return Status::ok(); }
  Status setChannel(std::uint8_t channel) override { state_.channel = channel; return Status::ok(); }
  Status startScan(const WifiScanRequest&) override { return Status::ok(); }
  Status stopScan() override { return Status::ok(); }
  Status startStationScan(const WifiStationScanConfig&) override { return unsupported(); }
  Status stopStationScan() override { return Status::ok(); }
  Status startBeaconSpam(const BeaconSpamConfig&) override { return unsupported(); }
  Status stopBeaconSpam() override { return Status::ok(); }
  Status startDeauth(const WifiDeauthConfig&) override { return unsupported(); }
  Status stopDeauth() override { return Status::ok(); }
  void setFrameCallback(WifiFrameCallback callback) override { frameCallback_ = std::move(callback); }
  bool emitFrame(const WifiFrame& frame) {
    if (!frameCallback_) return false;
    frameCallback_(frame);
    return true;
  }
  WifiRadioStatus status() const override { return state_; }
 private:
  WifiRadioStatus state_{};
  WifiFrameCallback frameCallback_{};
};

class MockBle final : public IBleRadio {
 public:
  Status init(const RadioInitPolicy&) override { state_.initialized = true; return Status::ok(); }
  Status start() override { state_.hostUp = true; return Status::ok(); }
  Status stop() override { state_.hostUp = false; return Status::ok(); }
  Status startScan(const BleScanRequest&) override { return Status::ok(); }
  Status stopScan() override { return Status::ok(); }
  Status startBeacon(const BleBeaconConfig&) override { return unsupported(); }
  Status stopBeacon() override { return Status::ok(); }
  Status startSpoofer(const BleSpooferConfig&) override { return unsupported(); }
  Status stopSpoofer() override { return Status::ok(); }
  Status startPredator(const BlePredatorConfig&) override { return unsupported(); }
  Status stopPredator() override { return Status::ok(); }
  Status startJammer(const BleJammerConfig&) override { return unsupported(); }
  Status stopJammer() override { return Status::ok(); }
  void setDeviceCallback(BleDeviceCallback callback) override { deviceCallback_ = std::move(callback); }
  bool emitDevice(const BleObservation& device) {
    if (!deviceCallback_) return false;
    deviceCallback_(device);
    return true;
  }
  BleRadioStatus status() const override { return state_; }
 private:
  BleRadioStatus state_{};
  BleDeviceCallback deviceCallback_{};
};

class MockCardReader final : public ICardReader {
 public:
  Status init() override { state_.initialized = true; return Status::ok(); }
  Status startInventory(const CardScanConfig&) override { state_.inventorying = true; return Status::ok(); }
  Status stopInventory() override { state_.inventorying = false; return Status::ok(); }
  CardReaderStatus status() const override { return state_; }
 private:
  CardReaderStatus state_{};
};

class MockSignet final : public ISignetWorkflow {
 public:
  Status onStart(const SignetConfig&) override { return Status::ok(); }
  Status onObservation(const SignetObservation&) override { return Status::ok(); }
  Status onStop() override { return Status::ok(); }
};

// Runner-owned BLE descriptor loader.
//
// The firmware file /ble_custom.db is a binary format whose schema is
// [UNKNOWN] in the supplied slices. This harness accepts a deliberately
// separate, text-only HOST descriptor so the IBleCustomDb boundary can be
// exercised end to end on a workstation:
//
//   # comment
//   company 0x004C Apple, Inc.
//   uuid 0000fff0-0000-1000-8000-00805f9b34fb Example Service
//
// The real device DB must be replaced by a board-specific parser; this text
// format is not claimed to match it.
class HostBleDescriptorDb final : public IBleCustomDb {
 public:
  HostBleDescriptorDb() { resetInfo(); }

  Status loadEmbedded() override {
    info_.embeddedAvailable = false;
    info_.sourceLabel = "NO EMBEDDED DB";
    return Status::fail(ErrorCode::Unsupported,
                        "no embedded BLE database in host reference");
  }

  Status load(const std::string& path) override {
    if (auto valid = validateBleDbPath(path); !valid.isOk()) {
      return valid;
    }
    clear();
    info_.path = path;
    std::ifstream file(path);
    if (!file) {
      return Status::fail(ErrorCode::NotFound,
                          "cannot open BLE descriptor: " + path);
    }
    file.seekg(0, std::ios::end);
    const std::streamoff fileSize = file.tellg();
    if (fileSize < 0 ||
        fileSize > static_cast<std::streamoff>(kHostBleDbMaxBytes)) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "BLE descriptor exceeds the host size cap");
    }
    file.seekg(0, std::ios::beg);
    std::string line;
    std::size_t lineNumber = 0;
    while (std::getline(file, line)) {
      ++lineNumber;
      if (line.size() > kHostBleDbMaxLineBytes) {
        return descriptorError(lineNumber, "line exceeds the host size cap");
      }
      for (const char raw : line) {
        const unsigned char c = static_cast<unsigned char>(raw);
        if (c < 0x09 || c > 0x7E) {
          return Status::fail(
              ErrorCode::Unsupported,
              "binary /ble_custom.db schema is [UNKNOWN] (line " +
                  std::to_string(lineNumber) +
                  "); pass a host text descriptor instead");
        }
      }
      const std::string trimmed = trimAscii(line);
      if (trimmed.empty() || trimmed[0] == '#') {
        continue;
      }
      std::istringstream parser(trimmed);
      std::string directive;
      parser >> directive;
      if (directive == "company") {
        std::string idText;
        parser >> idText;
        std::string name;
        std::getline(parser, name);
        name = trimAscii(name);
        const auto id = parseCompanyId(idText);
        if (!id.has_value() || name.empty() || name.size() > 256) {
          return descriptorError(lineNumber,
                                 "expected: company <id> <name>");
        }
        if (companies_.find(*id) == companies_.end() &&
            companies_.size() >= kHostBleDbMaxEntries) {
          return descriptorError(lineNumber,
                                 "company table exceeds the host cap");
        }
        companies_[*id] = name;
      } else if (directive == "uuid") {
        std::string uuid;
        parser >> uuid;
        std::string name;
        std::getline(parser, name);
        name = trimAscii(name);
        if (uuid.empty() || uuid.size() > kBleMaxUuidStringBytes ||
            name.empty() || name.size() > 256) {
          return descriptorError(lineNumber,
                                 "expected: uuid <uuid> <name>");
        }
        const std::string normalized = upperAscii(uuid);
        if (uuids_.find(normalized) == uuids_.end() &&
            uuids_.size() >= kHostBleDbMaxEntries) {
          return descriptorError(lineNumber,
                                 "UUID table exceeds the host cap");
        }
        uuids_[normalized] = name;
      } else {
        return descriptorError(lineNumber,
                               "unknown directive '" + directive + "'");
      }
    }
    if (file.bad()) {
      return Status::fail(ErrorCode::ExportFailed,
                          "read BLE descriptor failed: " + path);
    }
    info_.customLoaded = true;
    info_.companyCount = static_cast<std::uint32_t>(companies_.size());
    info_.uuidCount = static_cast<std::uint32_t>(uuids_.size());
    info_.sourceLabel = "host text descriptor [HOST-ONLY]";
    return Status::ok();
  }

  Status lookupCompany(std::uint16_t companyId,
                       std::string& nameOut) const override {
    const auto it = companies_.find(companyId);
    if (it == companies_.end()) {
      return Status::fail(ErrorCode::NotFound, "company not found");
    }
    nameOut = it->second;
    return Status::ok();
  }

  Status lookupUuid(std::string_view uuid,
                    std::string& nameOut) const override {
    if (uuid.empty()) {
      return Status::fail(ErrorCode::InvalidArgument, "UUID is empty");
    }
    if (uuid.size() > kBleMaxUuidStringBytes) {
      return Status::fail(ErrorCode::InvalidArgument,
                          "UUID exceeds bound");
    }
    const auto it = uuids_.find(upperAscii(uuid));
    if (it == uuids_.end()) {
      return Status::fail(ErrorCode::NotFound, "UUID not found");
    }
    nameOut = it->second;
    return Status::ok();
  }

  BleCustomDbInfo info() const override { return info_; }

  void clear() override {
    companies_.clear();
    uuids_.clear();
    resetInfo();
  }

 private:
  static Status descriptorError(std::size_t lineNumber,
                                std::string detail) {
    return Status::fail(ErrorCode::InvalidArgument,
                        "BLE descriptor line " + std::to_string(lineNumber) +
                            ": " + std::move(detail));
  }

  void resetInfo() {
    info_ = BleCustomDbInfo{};
    info_.path = "/ble_custom.db";
    info_.sourceLabel =
        "not loaded; binary /ble_custom.db schema is [UNKNOWN]";
  }

  std::unordered_map<std::uint16_t, std::string> companies_{};
  std::unordered_map<std::string, std::string> uuids_{};
  BleCustomDbInfo info_{};
};

class MockGps {
 public:
  MockGps(WardriverEngine& engine, IClock& clock) : engine_(engine), clock_(clock) {}
  void set(double latitude, double longitude, bool fixed) {
    if (!fixed) {
      engine_.onGpsNoFix({GpsNoFixReason::WaitingForSatellites, clock_.nowUtc(), "simulated"});
      return;
    }
    GpsFix fix;
    fix.latitude = latitude; fix.longitude = longitude; fix.type = GpsFixType::ThreeD;
    fix.valid = true; fix.utc = clock_.nowUtc(); fix.monotonic = clock_.nowMonotonic();
    fix.quality.valid = true;
    engine_.onGpsFix(fix);
  }
 private:
  WardriverEngine& engine_;
  IClock& clock_;
};

Status fileError(std::string_view action, const std::string& path) {
  return Status::fail(ErrorCode::ExportFailed, std::string(action) + ": " + path);
}

class FileCsv final : public ICsvSink {
 public:
  Status begin(const std::string& path, std::string_view header) override {
    path_ = path;
    stream_.clear();
    stream_.open(path, std::ios::out | std::ios::trunc);
    if (!stream_) return fileError("open CSV", path_);
    stream_ << header << '\n';
    if (!stream_) {
      stream_.close();
      return fileError("write CSV header", path_);
    }
    return Status::ok();
  }
  Status writeRow(std::string_view row) override {
    stream_ << row << '\n';
    return stream_ ? Status::ok() : fileError("write CSV", path_);
  }
  Status end() override {
    stream_.close();
    return stream_ ? Status::ok() : fileError("close CSV", path_);
  }
 private:
  std::ofstream stream_;
  std::string path_;
};

class FilePcap final : public IPcapSink {
 public:
  Status begin(const std::string& path) override {
    path_ = path;
    stream_.clear();
    stream_.open(path, std::ios::binary | std::ios::trunc);
    if (!stream_) return fileError("open PCAP", path_);
    const auto header = encodePcapGlobalHeader(PcapGlobalHeader{});
    stream_.write(reinterpret_cast<const char*>(header.data()),
                  static_cast<std::streamsize>(header.size()));
    if (!stream_) {
      stream_.close();
      return fileError("write PCAP header", path_);
    }
    return Status::ok();
  }
  Status writeFrame(const PcapFrame& frame) override {
    const auto header = encodePcapPacketHeader(makePcapPacketHeader(frame));
    stream_.write(reinterpret_cast<const char*>(header.data()),
                  static_cast<std::streamsize>(header.size()));
    if (!frame.data.empty())
      stream_.write(reinterpret_cast<const char*>(frame.data.data()),
                    static_cast<std::streamsize>(frame.data.size()));
    return stream_ ? Status::ok() : fileError("write PCAP", path_);
  }
  Status end() override {
    stream_.close();
    return stream_ ? Status::ok() : fileError("close PCAP", path_);
  }
 private:
  std::ofstream stream_;
  std::string path_;
};

std::string manifestJson(const Manifest& m) {
  std::ostringstream out;
  out << "{\"schemaVersion\":" << m.schemaVersion
      << ",\"sessionId\":" << json(m.sessionId)
      << ",\"startedAt\":" << json(formatUtcIso8601(m.startedAt))
      << ",\"stoppedAt\":";
  if (m.stoppedAt) out << json(formatUtcIso8601(*m.stoppedAt)); else out << "null";
  out << ",\"durationSeconds\":" << m.durationSeconds
      << ",\"coreVersion\":" << json(m.coreVersion)
      << ",\"firmware\":" << json(m.firmware)
      << ",\"board\":" << json(m.board)
      << ",\"counts\":{\"wifiAps\":" << m.counts.wifiAps
      << ",\"wifiStations\":" << m.counts.wifiStations
      << ",\"bleDevices\":" << m.counts.bleDevices
      << ",\"signetEvents\":" << m.counts.signetEvents
      << ",\"drones\":" << m.counts.drones
      << ",\"duplicates\":" << m.counts.duplicates
      << ",\"droppedNoFix\":" << m.counts.droppedNoFix
      << "},\"gps\":{\"chars\":" << m.gps.chars << ",\"fixes\":" << m.gps.fixes
      << ",\"failures\":" << m.gps.failures << ",\"satellites\":" << m.gps.satellites
      << ",\"valid\":" << (m.gps.valid ? "true" : "false")
      << ",\"hdop\":" << m.gps.hdop << "},\"artifacts\":[";
  bool first = true;
  for (const auto& a : m.artifacts) {
    if (!first) out << ',';
    first = false;
    out << "{\"kind\":" << json(a.kind) << ",\"path\":" << json(a.path)
        << ",\"records\":" << a.records << ",\"ok\":" << (a.ok ? "true" : "false") << '}';
  }
  out << "],\"notes\":[";
  first = true;
  for (const auto& note : m.notes) {
    if (!first) out << ',';
    first = false;
    out << json(note);
  }
  return out.str() + "]}";
}

class FileManifest final : public IManifestSink {
 public:
  Status write(const std::string& path, const Manifest& manifest) override {
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out) return fileError("open manifest", path);
    const auto data = manifestJson(manifest);
    out << data << '\n';
    out.close();
    if (!out) return fileError("write manifest", path);
    last_ = data;
    return Status::ok();
  }
  const std::string& last() const { return last_; }
 private:
  std::string last_;
};

// In-memory sinks mirror the file sinks without touching disk. They are meant
// for CI and for hosts that forward captures over the network.
class MemoryCsv final : public ICsvSink {
 public:
  Status begin(const std::string& path, std::string_view header) override {
    if (paths_.size() >= kMemorySinkMaxFiles) {
      return Status::fail(ErrorCode::AllocationFailed,
                          "memory CSV file cap reached");
    }
    if (bytes_ + header.size() + 1 > kMemorySinkMaxBytes) {
      return Status::fail(ErrorCode::AllocationFailed,
                          "memory CSV byte cap reached");
    }
    paths_.push_back(path);
    files_.emplace_back(header);
    files_.back().push_back('\n');
    bytes_ += header.size() + 1;
    return Status::ok();
  }
  Status writeRow(std::string_view row) override {
    if (files_.empty()) {
      return Status::fail(ErrorCode::NotReady, "memory CSV has no open file");
    }
    if (bytes_ + row.size() + 1 > kMemorySinkMaxBytes) {
      return Status::fail(ErrorCode::AllocationFailed,
                          "memory CSV byte cap reached");
    }
    files_.back().append(row);
    files_.back().push_back('\n');
    bytes_ += row.size() + 1;
    rows_ += 1;
    return Status::ok();
  }
  Status end() override { return Status::ok(); }
  std::size_t bytes() const noexcept { return bytes_; }
  std::size_t rows() const noexcept { return rows_; }
  std::size_t files() const noexcept { return files_.size(); }
 private:
  std::vector<std::string> paths_{};
  std::vector<std::string> files_{};
  std::size_t bytes_{0};
  std::size_t rows_{0};
};

class MemoryPcap final : public IPcapSink {
 public:
  Status begin(const std::string& path) override {
    path_ = path;
    data_.clear();
    frames_ = 0;
    const auto header = encodePcapGlobalHeader(PcapGlobalHeader{});
    if (header.size() > kMemorySinkMaxBytes) {
      return Status::fail(ErrorCode::AllocationFailed,
                          "memory PCAP byte cap reached");
    }
    data_.insert(data_.end(), header.begin(), header.end());
    return Status::ok();
  }
  Status writeFrame(const PcapFrame& frame) override {
    const auto header =
        encodePcapPacketHeader(makePcapPacketHeader(frame));
    if (data_.size() + header.size() + frame.data.size() >
        kMemorySinkMaxBytes) {
      return Status::fail(ErrorCode::AllocationFailed,
                          "memory PCAP byte cap reached");
    }
    data_.insert(data_.end(), header.begin(), header.end());
    data_.insert(data_.end(), frame.data.begin(), frame.data.end());
    frames_ += 1;
    return Status::ok();
  }
  Status end() override { return Status::ok(); }
  std::size_t bytes() const noexcept { return data_.size(); }
  std::size_t frames() const noexcept { return frames_; }
 private:
  std::string path_{};
  std::vector<std::uint8_t> data_{};
  std::size_t frames_{0};
};

class MemoryManifest final : public IManifestSink {
 public:
  Status write(const std::string& path, const Manifest& manifest) override {
    path_ = path;
    last_ = manifestJson(manifest);
    return Status::ok();
  }
  const std::string& last() const { return last_; }
 private:
  std::string path_{};
  std::string last_{};
};

MacAddress simulatedAddress(unsigned id, unsigned family) {
  char text[18];
  std::snprintf(text, sizeof(text), "02:%02X:%02X:%02X:%02X:%02X",
                family & 255U, (id >> 24) & 255U, (id >> 16) & 255U,
                (id >> 8) & 255U, id & 255U);
  return *MacAddress::parse(text);
}

class Runner {
 public:
  Runner(fs::path output, std::size_t rollover, bool memorySinks,
         std::string bleDbPath)
      : output_(std::move(output)), rollover_(rollover),
        memorySinks_(memorySinks), bleDbPath_(std::move(bleDbPath)),
        log_([](const LogRecord& r) {
          emit("{\"type\":\"log\",\"time\":" + json(formatUtcIso8601(r.utc)) +
               ",\"level\":" + std::to_string(static_cast<int>(r.level)) +
               ",\"category\":" + std::to_string(static_cast<int>(r.category)) +
               ",\"message\":" + json(r.message) + "}");
        }),
        alerts_([](const Alert& a) {
          emit("{\"type\":\"alert\",\"time\":" + json(formatUtcIso8601(a.at)) +
               ",\"kind\":" + std::to_string(static_cast<int>(a.kind)) +
               ",\"severity\":" + std::to_string(static_cast<int>(a.severity)) +
               ",\"subject\":" + json(a.subject) + ",\"detail\":" + json(a.detail) + "}");
        }),
        guard_({}, &log_, &alerts_),
        wifi_(&wifiRadio_, &guard_, &log_, &alerts_, &clock_),
        ble_(&bleRadio_, &db_, &guard_, &log_, &alerts_, &clock_),
        signet_(&signetBackend_, &guard_, &log_, &alerts_, &clock_),
        drone_(&rf_, &deauthBackend_, &jellyBackend_, &ridBackend_, &guard_,
               &log_, &alerts_, &clock_),
        cards_(&cardReader_, &log_, &clock_),
        exporter_(memorySinks ? static_cast<ICsvSink*>(&memCsv_)
                              : static_cast<ICsvSink*>(&csv_),
                  memorySinks ? static_cast<IPcapSink*>(&memPcap_)
                              : static_cast<IPcapSink*>(&pcap_),
                  memorySinks ? static_cast<IManifestSink*>(&memManifest_)
                              : static_cast<IManifestSink*>(&manifest_)),
        engine_(clock_, &log_, &alerts_), gps_(engine_, clock_) {}

  bool start() {
    std::error_code ec;
    if (!memorySinks_) {
      fs::create_directories(output_, ec);
      if (ec) {
        return check(Status::fail(ErrorCode::ExportFailed, ec.message()),
                     "create output directory");
      }
    }
    if (!bleDbPath_.empty()) {
      if (!check(db_.load(bleDbPath_), "load BLE descriptor")) {
        return false;
      }
    }
    emitBleDb();
    engine_.setSignetSubsystem(&signet_);
    engine_.setDroneHunter(&drone_);
    engine_.setExportCoordinator(&exporter_);
    wifi_.setApSink([this](const WifiApObservation& ap) {
      callbackOk_ = check(engine_.onWifiAp(ap), "wifi observation") && callbackOk_;
      drone_.observeWifiAp(ap);
    });
    ble_.setDeviceSink([this](const BleObservation& device) {
      callbackOk_ = check(engine_.onBleDevice(device), "ble observation") && callbackOk_;
      drone_.observeBle(device);
    });
    wifi_.setFrameSink([this](const WifiFrame& frame) {
      PcapFrame capture;
      capture.timestamp = frame.at;
      capture.channel = frame.channel;
      capture.rssiDbm = frame.rssiDbm;
      capture.data = frame.data;
      const auto dropped = engine_.counters().dropped;
      engine_.onPcapFrame(capture);
      if (engine_.counters().dropped != dropped) {
        callbackOk_ = check(Status::fail(ErrorCode::AllocationFailed,
                                         "PCAP frame limit reached"),
                            "capture") &&
                     callbackOk_;
      }
    });
    drone_.setSightingSink([this](const DroneSighting& sighting) {
      engine_.onDroneSighting(sighting);
    });
    drone_.setSightingUpdateSink([this](const DroneSighting& sighting) {
      engine_.onDroneSighting(sighting);
    });
    cards_.setSink([](const CardObservation& c) {
      emit("{\"type\":\"card\",\"uid\":" + json(c.uid) + "}");
    });
    WardriverSessionConfig session;
    session.outputDir = output_.string();
    // [INFERRED] Host harness cap; the engine treats 0 as unbounded.
    session.maxPcapFrames = 4096;
    DroneDetectorConfig detector;
    detector.ssidPrefixes = {"SimDrone-"};
    detector.nrf24Channel = 42;
    return check(engine_.start(session), "start session") &&
           check(wifi_.start({}), "start wifi") &&
           check(wifi_.startScanner({}), "start wifi scan") &&
           check(ble_.start({}), "start ble") &&
           check(ble_.startScan({}), "start ble scan") &&
           check(drone_.startDetect(detector), "start drone detection") &&
           check(cards_.start({}), "start card scanner");
  }

  bool command(const std::string& line, bool& quit) {
    std::istringstream input(line);
    std::string cmd, extra;
    if (!(input >> cmd) || cmd[0] == '#') return true;
    if (cmd == "gps") {
      double lat, lon;
      std::string mode;
      if (!(input >> lat >> lon >> mode) || (input >> extra) ||
          !std::isfinite(lat) || !std::isfinite(lon) ||
          lat < -90 || lat > 90 || lon < -180 || lon > 180 ||
          (mode != "3d" && mode != "nofix"))
        return check(Status::fail(ErrorCode::InvalidArgument, "usage: gps <latitude> <longitude> <3d|nofix>"), cmd);
      gps_.set(lat, lon, mode == "3d");
      emit("{\"type\":\"gps\",\"state\":" + json(mode) + "}");
      return true;
    }
    if (cmd == "pa") {
      std::string mode;
      if (!(input >> mode) || (input >> extra) ||
          (mode != "on" && mode != "off")) {
        return check(Status::fail(ErrorCode::InvalidArgument,
                                  "usage: pa on|off"),
                     cmd);
      }
      if (!check(drone_.setPaEnabled(mode == "on"), "set PA")) {
        return false;
      }
      rfStatus();
      return true;
    }
    if (cmd == "ble-lookup") {
      std::string kind;
      std::string key;
      if (!(input >> kind >> key) || (input >> extra) ||
          (kind != "company" && kind != "uuid")) {
        return check(
            Status::fail(ErrorCode::InvalidArgument,
                         "usage: ble-lookup company <id> | ble-lookup uuid <uuid>"),
            cmd);
      }
      std::string name;
      Status lookup;
      if (kind == "company") {
        const auto id = parseCompanyId(key);
        if (!id.has_value()) {
          return check(Status::fail(ErrorCode::InvalidArgument,
                                    "invalid company id"),
                       cmd);
        }
        lookup = db_.lookupCompany(*id, name);
      } else {
        lookup = db_.lookupUuid(key, name);
      }
      if (!check(lookup, cmd)) {
        return false;
      }
      emit("{\"type\":\"ble-lookup\",\"kind\":" + json(kind) +
           ",\"key\":" + json(key) + ",\"name\":" + json(name) + "}");
      return true;
    }
    if (input >> extra)
      return check(Status::fail(ErrorCode::InvalidArgument, "unexpected argument"), cmd);
    if (cmd == "quit") { quit = true; return true; }
    if (cmd == "status") { status(); return true; }
    if (cmd == "rf-status") { rfStatus(); return true; }
    if (cmd == "restore-rf") {
      if (!check(drone_.shutdownRf(), "restore RF")) {
        return false;
      }
      rfStatus();
      return true;
    }
    if (cmd == "sim-wifi") return simWifi(false);
    if (cmd == "sim-ble") return simBle();
    if (cmd == "sim-ble-drone") return simBleDrone();
    if (cmd == "sim-drone") return simWifi(true);
    if (cmd == "sim-nrf") {
      Nrf24Frame frame;
      frame.channel = 42; frame.rssiDbm = -70; frame.at = clock_.nowUtc(); frame.payload = {1, 2, 3};
      drone_.observeNrf24Frame(frame);
      emit("{\"type\":\"simulation\",\"source\":\"nrf24\"}");
      return true;
    }
    if (cmd == "sim-card") {
      CardObservation card;
      card.uid = "04A1B2C3"; card.technology = CardTechnology::Ntag; card.at = clock_.nowUtc();
      cards_.onCard(card);
      return true;
    }
    if (cmd == "arm") {
      SignetConfig config;
      config.workflowId = "host-passive";
      return check(signet_.arm(config), "arm passive signet") &&
             check(signet_.start(), "start passive signet");
    }
    if (cmd == "disarm") return check(signet_.stop(), "stop passive signet");
    if (cmd == "sim-signet") {
      SignetObservation observation;
      observation.signatureId = "simulated"; observation.label = "host event";
      observation.confidence = 0.5F; observation.observedAt = clock_.nowUtc();
      return check(signet_.ingest(observation), "sim-signet");
    }
    if (cmd == "export") return exportAll();
    return check(Status::fail(ErrorCode::InvalidArgument, "unknown command"), cmd);
  }

  bool stop() {
    bool ok = true;
    ok = check(signet_.stop(), "stop signet") && ok;
    ok = check(cards_.stop(), "stop card scanner") && ok;
    ok = check(drone_.stopDetect(), "stop drone detection") && ok;
    ok = check(drone_.shutdownRf(), "restore RF") && ok;
    ok = check(ble_.stop(), "stop ble") && ok;
    ok = check(wifi_.stop(), "stop wifi") && ok;
    ok = check(engine_.stop(), "stop session") && ok;
    return ok && callbackOk_;
  }

 private:
  bool simWifi(bool isDrone) {
    WifiApObservation ap;
    ap.bssid = simulatedAddress(++wifiId_, 1);
    ap.ssid = isDrone ? "SimDrone-001" : "Simulated WiFi";
    ap.authMode = WifiAuthMode::Wpa2; ap.channel = 6; ap.frequencyMhz = 2437;
    ap.rssiDbm = -55; ap.firstSeen = ap.lastSeen = clock_.nowUtc();
    wifi_.onAp(ap);
    if (!callbackOk_) return false;
    WifiFrame frame;
    frame.kind = WifiFrameKind::Management;
    frame.at = ap.lastSeen; frame.channel = ap.channel; frame.rssiDbm = ap.rssiDbm;
    frame.data = {0x80, 0x00, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    frame.data.insert(frame.data.end(), ap.bssid.bytes.begin(), ap.bssid.bytes.end());
    frame.data.insert(frame.data.end(), ap.bssid.bytes.begin(), ap.bssid.bytes.end());
    frame.data.insert(frame.data.end(), {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 100, 0, 1, 0,
                                         0, static_cast<std::uint8_t>(ap.ssid.size())});
    frame.data.insert(frame.data.end(), ap.ssid.begin(), ap.ssid.end());
    if (!wifiRadio_.emitFrame(frame))
      return check(Status::fail(ErrorCode::NotReady, "Wi-Fi frame callback is not installed"), "sim-wifi");
    emit("{\"type\":\"simulation\",\"source\":" + json(isDrone ? "drone" : "wifi") + "}");
    return true;
  }
  bool simBle() {
    BleObservation observation;
    observation.address = simulatedAddress(++bleId_, 2);
    observation.name = "Simulated BLE"; observation.rssiDbm = -60;
    observation.advData = {2, 1, 6};
    observation.firstSeen = observation.lastSeen = clock_.nowUtc();
    if (!bleRadio_.emitDevice(observation))
      return check(Status::fail(ErrorCode::NotReady, "BLE device callback is not installed"), "sim-ble");
    if (!callbackOk_) return false;
    emit("{\"type\":\"simulation\",\"source\":\"ble\"}");
    return true;
  }
  bool simBleDrone() {
    BleObservation observation;
    observation.address = simulatedAddress(++bleId_, 2);
    observation.addressType = BleAddressType::Random;
    observation.name = "Simulated Remote ID";
    observation.rssiDbm = -58;
    observation.companyIds = {0xFFFA};
    // Synthetic host bytes. The Remote ID wire layout is [UNKNOWN].
    observation.advData = {0xFA, 0xFF, 0x01, 0x02};
    observation.deviceClass = BleDeviceClass::DroneRemoteId;
    observation.stableIdentity = std::string("SIM-RID-0001");
    observation.firstSeen = observation.lastSeen = clock_.nowUtc();
    if (!bleRadio_.emitDevice(observation))
      return check(Status::fail(ErrorCode::NotReady,
                                "BLE device callback is not installed"),
                   "sim-ble-drone");
    if (!callbackOk_) return false;
    emit("{\"type\":\"simulation\",\"source\":\"ble-drone\"}");
    return true;
  }
  void rfStatus() {
    const auto rf = drone_.rfStatus();
    std::string channel = "null";
    if (rf.channel.has_value()) {
      channel = std::to_string(*rf.channel);
    }
    emit("{\"type\":\"rf\",\"chip\":" + json(toString(rf.chip)) +
         ",\"initialized\":" + (rf.initialized ? "true" : "false") +
         ",\"chipConnected\":" + (rf.chipConnected ? "true" : "false") +
         ",\"isPVariant\":" + (rf.isPVariant ? "true" : "false") +
         ",\"paEnabled\":" + (rf.paEnabled ? "true" : "false") +
         ",\"paPinsRestoredLow\":" +
         (rf.paPinsRestoredLow ? "true" : "false") +
         ",\"rxActive\":" + (rf.rxActive ? "true" : "false") +
         ",\"txActive\":" + (rf.txActive ? "true" : "false") +
         ",\"txMode\":" + std::to_string(static_cast<int>(rf.txMode)) +
         ",\"channel\":" + channel +
         ",\"nrf24Present\":" + (drone_.nrf24Present() ? "true" : "false") +
         "}");
  }
  void emitBleDb() {
    const auto info = db_.info();
    std::string payload =
        "{\"type\":\"ble-db\",\"path\":" + json(info.path) +
        ",\"loaded\":" + (info.customLoaded ? "true" : "false") +
        ",\"companies\":" + std::to_string(info.companyCount) +
        ",\"uuids\":" + std::to_string(info.uuidCount) +
        ",\"source\":" + json(info.sourceLabel);
    if (!info.customLoaded) {
      payload +=
          ",\"hint\":\"pass --ble-db with a host text descriptor; the binary "
          "/ble_custom.db schema is [UNKNOWN]\"";
    }
    payload += "}";
    emit(payload);
  }
  void status() {
    const auto s = engine_.status();
    const auto dbInfo = db_.info();
    const auto rf = drone_.rfStatus();
    emit("{\"type\":\"status\",\"sessionId\":" + json(s.config.sessionId) +
         ",\"wifi\":" + std::to_string(s.counters.wifiAps) +
         ",\"ble\":" + std::to_string(s.counters.bleDevices) +
         ",\"drones\":" + std::to_string(s.counters.drones) +
         ",\"pcapFrames\":" + std::to_string(s.counters.pcapFrames) +
         ",\"dropped\":" + std::to_string(s.counters.dropped) +
         ",\"gps\":" + json(toString(s.gps.state)) +
         ",\"signet\":" + json(toString(signet_.state())) +
         ",\"cardCount\":" + std::to_string(cards_.cardsSeen()) +
         ",\"bleDbPath\":" + json(dbInfo.path) +
         ",\"bleDbLoaded\":" + (dbInfo.customLoaded ? "true" : "false") +
         ",\"nrf24Present\":" + (drone_.nrf24Present() ? "true" : "false") +
         ",\"mock\":true" +
         ",\"bleDbCompanies\":" + std::to_string(dbInfo.companyCount) +
         ",\"bleDbUuids\":" + std::to_string(dbInfo.uuidCount) +
         ",\"bleDbSource\":" + json(dbInfo.sourceLabel) +
         ",\"sinks\":" + json(memorySinks_ ? "memory" : "file") +
         ",\"rfChip\":" + json(toString(rf.chip)) +
         ",\"rfInitialized\":" + (rf.initialized ? "true" : "false") +
         ",\"rfPaEnabled\":" + (rf.paEnabled ? "true" : "false") +
         ",\"rfPaPinsRestoredLow\":" +
         (rf.paPinsRestoredLow ? "true" : "false") + "}");
  }
  bool exportAll() {
    CsvRolloverPolicy policy;
    policy.maxRowsPerFile = rollover_;
    policy.overflowPath = (output_ / "wardrive_overflow.csv").string();
    auto report = engine_.exportCsvRolling((output_ / "wardrive.csv").string(), policy);
    bool ok = true;
    for (const auto& artifact : report.artifacts) ok = check(artifact.status, artifact.path) && ok;
    const auto pcap = engine_.exportPcap((output_ / "wardrive_0.pcap").string());
    ok = check(pcap.status, pcap.path) && ok;
    const auto manifest = engine_.exportManifest((output_ / "manifest.json").string());
    ok = check(manifest.status, manifest.path) && ok;
    if (manifest.status.isOk()) {
      if (memorySinks_) {
        emit("{\"type\":\"manifest\",\"data\":" + memManifest_.last() + "}");
        emit("{\"type\":\"export\",\"sink\":\"memory\",\"csvFiles\":" +
             std::to_string(memCsv_.files()) +
             ",\"csvRows\":" + std::to_string(memCsv_.rows()) +
             ",\"csvBytes\":" + std::to_string(memCsv_.bytes()) +
             ",\"pcapFrames\":" + std::to_string(memPcap_.frames()) +
             ",\"pcapBytes\":" + std::to_string(memPcap_.bytes()) +
             ",\"manifestBytes\":" +
             std::to_string(memManifest_.last().size()) + "}");
      } else {
        emit("{\"type\":\"manifest\",\"data\":" + manifest_.last() + "}");
      }
    }
    return ok;
  }

  fs::path output_;
  std::size_t rollover_;
  bool memorySinks_;
  std::string bleDbPath_;
  SystemClock clock_;
  CallbackLogSink log_;
  CallbackAlertSink alerts_;
  OffensiveGuard guard_;
  MockWifi wifiRadio_;
  MockBle bleRadio_;
  HostBleDescriptorDb db_;
  MockSignet signetBackend_;
  SimulatedRfBackend rf_;
  SimulatedDroneDeauthBackend deauthBackend_;
  SimulatedDroneJellyBackend jellyBackend_;
  SimulatedRidSpoofBackend ridBackend_;
  MockCardReader cardReader_;
  WifiSubsystem wifi_;
  BleSubsystem ble_;
  SignetSubsystem signet_;
  DroneHunter drone_;
  CardScanner cards_;
  FileCsv csv_;
  MemoryCsv memCsv_;
  FilePcap pcap_;
  MemoryPcap memPcap_;
  FileManifest manifest_;
  MemoryManifest memManifest_;
  ExportCoordinator exporter_;
  WardriverEngine engine_;
  MockGps gps_;
  bool callbackOk_{true};
  unsigned wifiId_{0}, bleId_{0};
};

volatile std::sig_atomic_t g_signalStop = 0;

}  // namespace

int main(int argc, char** argv) {
  fs::path output = "figlicious-output";
  std::string script;
  std::string bleDbPath;
  std::size_t rollover = 1000;
  bool memorySinks = false;
  bool daemon = false;
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto takeValue = [&](std::string& out) -> bool {
      if (i + 1 >= argc) {
        check(Status::fail(ErrorCode::InvalidArgument,
                           "missing value for " + arg),
              arg);
        return false;
      }
      out = argv[++i];
      return true;
    };
    if (arg == "--help") {
      std::cout
          << "Usage: figlicious_runner [--output-dir DIR] [--rollover ROWS]\n"
             "       [--script FILE|-] [--sinks file|memory] [--ble-db PATH]\n"
             "       [--daemon]\n"
             "Commands: status, rf-status, gps LAT LON 3d|nofix, sim-wifi,\n"
             "sim-ble, sim-ble-drone, sim-drone, sim-nrf, sim-card, arm,\n"
             "disarm, sim-signet, ble-lookup company|uuid KEY, pa on|off,\n"
             "restore-rf, export, quit\n"
             "--daemon keeps running after input EOF until SIGINT/SIGTERM or "
             "the quit command.\n";
      return 0;
    }
    if (arg == "--daemon") {
      daemon = true;
      continue;
    }
    if (arg == "--output-dir") {
      std::string value;
      if (!takeValue(value)) return 2;
      output = value;
      continue;
    }
    if (arg == "--rollover") {
      std::string value;
      if (!takeValue(value)) return 2;
      if (!parsePositiveCount(value, rollover)) {
        check(Status::fail(ErrorCode::InvalidArgument,
                           "rollover must be a positive integer"),
              arg);
        return 2;
      }
      continue;
    }
    if (arg == "--script") {
      std::string value;
      if (!takeValue(value)) return 2;
      script = value;
      continue;
    }
    if (arg == "--sinks") {
      std::string value;
      if (!takeValue(value)) return 2;
      if (value == "file") {
        memorySinks = false;
      } else if (value == "memory") {
        memorySinks = true;
      } else {
        check(Status::fail(ErrorCode::InvalidArgument,
                           "--sinks must be 'file' or 'memory'"),
              arg);
        return 2;
      }
      continue;
    }
    if (arg == "--ble-db") {
      std::string value;
      if (!takeValue(value)) return 2;
      bleDbPath = value;
      continue;
    }
    check(Status::fail(ErrorCode::InvalidArgument, "unknown option"), arg);
    return 2;
  }
  std::ifstream file;
  std::istream* input = &std::cin;
  if (!script.empty() && script != "-") {
    file.open(script);
    if (!file) {
      check(Status::fail(ErrorCode::NotFound, "cannot open script"), script);
      return 2;
    }
    input = &file;
  }
  const auto stopHandler = [](int) { g_signalStop = 1; };
  std::signal(SIGINT, stopHandler);
  std::signal(SIGTERM, stopHandler);

  Runner runner(output, rollover, memorySinks, bleDbPath);
  bool ok = runner.start();
  if (ok) {
    if (daemon) {
      emit("{\"type\":\"daemon\",\"state\":\"ready\"}");
    }
    std::string line;
    bool quit = false;
    while (!quit && g_signalStop == 0) {
      if (std::getline(*input, line)) {
        ok = runner.command(line, quit) && ok;
        continue;
      }
      if (!daemon) {
        break;
      }
      input->clear();
      if (g_signalStop != 0) {
        break;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (!daemon && input->bad()) {
      ok = check(Status::fail(ErrorCode::NotReady,
                              "command input read failed"),
                 "input") &&
           ok;
    }
  }
  ok = runner.stop() && ok;
  if (daemon) {
    emit("{\"type\":\"daemon\",\"state\":\"stopped\"}");
  }
  return ok ? 0 : 1;
}
