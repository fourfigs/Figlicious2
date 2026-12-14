// Compile + behavior smoke test for the headless FIGlicious2 core.
//
// Build:
//   c++ -std=c++17 -I ../src compile_smoke.cpp -o compile_smoke
//   ./compile_smoke
//
// This test uses only simulated backends. It asserts the core compiles, links,
// and that the grounded session/GPS/dedup/export paths behave as documented.

#include <array>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

#include "core/figlicious.hpp"

namespace {

using namespace figlicious::core;

class FakeWifiRadio final : public IWifiRadio {
 public:
  Status init(const RadioInitPolicy&) override {
    status_.initialized = true;
    return Status::ok();
  }
  Status start() override {
    status_.monitorMode = true;
    return Status::ok();
  }
  Status stop() override {
    status_.monitorMode = false;
    return Status::ok();
  }
  Status setChannel(std::uint8_t channel) override {
    status_.channel = channel;
    return Status::ok();
  }
  Status startScan(const WifiScanRequest&) override { return Status::ok(); }
  Status stopScan() override { return Status::ok(); }
  Status startStationScan(const WifiStationScanConfig&) override {
    return Status::ok();
  }
  Status stopStationScan() override { return Status::ok(); }
  Status startBeaconSpam(const BeaconSpamConfig&) override { return Status::ok(); }
  Status stopBeaconSpam() override { return Status::ok(); }
  Status startDeauth(const WifiDeauthConfig&) override { return Status::ok(); }
  Status stopDeauth() override { return Status::ok(); }
  WifiRadioStatus status() const override { return status_; }

 private:
  WifiRadioStatus status_{};
};

class FakeBleRadio final : public IBleRadio {
 public:
  Status init(const RadioInitPolicy&) override {
    status_.initialized = true;
    return Status::ok();
  }
  Status start() override {
    status_.hostUp = true;
    return Status::ok();
  }
  Status stop() override {
    status_.hostUp = false;
    return Status::ok();
  }
  Status startScan(const BleScanRequest&) override { return Status::ok(); }
  Status stopScan() override { return Status::ok(); }
  Status startBeacon(const BleBeaconConfig&) override { return Status::ok(); }
  Status stopBeacon() override { return Status::ok(); }
  Status startSpoofer(const BleSpooferConfig&) override { return Status::ok(); }
  Status stopSpoofer() override { return Status::ok(); }
  Status startPredator(const BlePredatorConfig&) override { return Status::ok(); }
  Status stopPredator() override { return Status::ok(); }
  Status startJammer(const BleJammerConfig&) override { return Status::ok(); }
  Status stopJammer() override { return Status::ok(); }
  BleRadioStatus status() const override { return status_; }

 private:
  BleRadioStatus status_{};
};

class FakeSignetWorkflow final : public ISignetWorkflow {
 public:
  Status onStart(const SignetConfig&) override {
    starts += 1;
    return Status::ok();
  }
  Status onObservation(const SignetObservation&) override {
    observations += 1;
    return Status::ok();
  }
  Status onStop() override {
    stops += 1;
    return Status::ok();
  }
  Status onArm(const SignetConfig&) override {
    arms += 1;
    return Status::ok();
  }
  Status onPause() override {
    pauses += 1;
    return Status::ok();
  }
  Status onResume() override {
    resumes += 1;
    return Status::ok();
  }

  int arms{0};
  int starts{0};
  int observations{0};
  int stops{0};
  int pauses{0};
  int resumes{0};
};

class FakeCardReader final : public ICardReader {
 public:
  Status init() override {
    status_.initialized = true;
    status_.family = CardReaderFamily::ChameleonUltra;
    return Status::ok();
  }
  Status startInventory(const CardScanConfig&) override {
    status_.inventorying = true;
    return Status::ok();
  }
  Status stopInventory() override {
    status_.inventorying = false;
    return Status::ok();
  }
  CardReaderStatus status() const override { return status_; }

 private:
  CardReaderStatus status_{};
};

struct MemoryCsvFile {
  std::string path{};
  std::string header{};
  std::vector<std::string> rows{};
};

class MemoryCsvSink final : public ICsvSink {
 public:
  Status begin(const std::string& path, std::string_view header) override {
    MemoryCsvFile file;
    file.path = path;
    file.header = std::string(header);
    files_.push_back(std::move(file));
    return Status::ok();
  }
  Status writeRow(std::string_view row) override {
    if (files_.empty()) {
      return Status::fail(ErrorCode::NotReady, "writeRow before begin");
    }
    files_.back().rows.emplace_back(row);
    return Status::ok();
  }
  Status end() override { return Status::ok(); }

  const std::string& path() const {
    return files_.empty() ? emptyText_ : files_.back().path;
  }
  const std::string& header() const {
    return files_.empty() ? emptyText_ : files_.back().header;
  }
  const std::vector<std::string>& rows() const {
    return files_.empty() ? emptyRows_ : files_.back().rows;
  }
  const std::vector<MemoryCsvFile>& files() const { return files_; }

 private:
  std::string emptyText_{};
  std::vector<std::string> emptyRows_{};
  std::vector<MemoryCsvFile> files_{};
};

class MemoryPcapSink final : public IPcapSink {
 public:
  Status begin(const std::string& path) override {
    path_ = path;
    frames_ = 0;
    return Status::ok();
  }
  Status writeFrame(const PcapFrame&) override {
    frames_ += 1;
    return Status::ok();
  }
  Status end() override { return Status::ok(); }

  const std::string& path() const { return path_; }
  std::uint64_t frames() const { return frames_; }

 private:
  std::string path_{};
  std::uint64_t frames_{0};
};

class MemoryManifestSink final : public IManifestSink {
 public:
  Status write(const std::string& path, const Manifest& manifest) override {
    path_ = path;
    manifest_ = manifest;
    return Status::ok();
  }

  const std::string& path() const { return path_; }
  const Manifest& manifest() const { return manifest_; }

 private:
  std::string path_{};
  Manifest manifest_{};
};

GpsFix makeFix(double lat, double lon, GpsFixType type, SystemTime at) {
  GpsFix fix;
  fix.latitude = lat;
  fix.longitude = lon;
  fix.altitudeMeters = 10.0;
  fix.accuracyMeters = 3.0;
  fix.type = type;
  fix.quality.satellites = 9;
  fix.quality.valid = true;
  fix.quality.hdop = 0.9F;
  fix.utc = at;
  fix.valid = true;
  return fix;
}

WifiApObservation makeAp(const char* mac) {
  WifiApObservation ap;
  ap.bssid = *MacAddress::parse(mac);
  ap.ssid = "TestNet";
  ap.authMode = WifiAuthMode::Wpa2;
  ap.channel = 6;
  ap.frequencyMhz = 2437;
  ap.rssiDbm = -55;
  return ap;
}

// --- EAPOL / PMKID capture helpers ---------------------------------------

constexpr std::uint16_t kM1Info = 0x008A;  // pairwise, ACK, RSN v2
constexpr std::uint16_t kM2Info = 0x010A;  // pairwise, MIC
constexpr std::uint16_t kM3Info = 0x01CA;  // pairwise, install, ACK, MIC
constexpr std::uint16_t kM4Info = 0x030A;  // pairwise, MIC, secure

std::vector<std::uint8_t> makeEapolKey(
    std::uint16_t keyInfo, std::uint64_t replay,
    const std::array<std::uint8_t, kEapolNonceBytes>& nonce, bool withPmkid,
    const std::array<std::uint8_t, kEapolPmkidBytes>& pmkid) {
  std::vector<std::uint8_t> keyData;
  if (withPmkid) {
    keyData = {0xDD, 0x14, 0x00, 0x0F, 0xAC, 0x04};
    keyData.insert(keyData.end(), pmkid.begin(), pmkid.end());
  }

  std::vector<std::uint8_t> body(kEapolKeyDescriptorBytes, 0);
  body[0] = kEapolKeyDescriptorRsn;
  body[1] = static_cast<std::uint8_t>(keyInfo >> 8);
  body[2] = static_cast<std::uint8_t>(keyInfo & 0xFF);
  for (int i = 0; i < 8; ++i) {
    body[5 + i] =
        static_cast<std::uint8_t>((replay >> (8 * (7 - i))) & 0xFF);
  }
  for (std::size_t i = 0; i < nonce.size(); ++i) {
    body[13 + i] = nonce[i];
  }
  if ((keyInfo & 0x0100U) != 0) {
    body[77] = 0xA5;  // arbitrary non-zero MIC for classification tests
  }
  body[93] = static_cast<std::uint8_t>(keyData.size() >> 8);
  body[94] = static_cast<std::uint8_t>(keyData.size() & 0xFF);
  body.insert(body.end(), keyData.begin(), keyData.end());

  std::vector<std::uint8_t> frame;
  frame.push_back(kEapolVersion2);
  frame.push_back(kEapolTypeKey);
  frame.push_back(static_cast<std::uint8_t>(body.size() >> 8));
  frame.push_back(static_cast<std::uint8_t>(body.size() & 0xFF));
  frame.insert(frame.end(), body.begin(), body.end());
  return frame;
}

// Wraps an EAPOL payload in an 802.11 data header plus LLC/SNAP.
WifiFrame makeEapolDataFrame(const std::vector<std::uint8_t>& eapol,
                             const char* bssid, const char* station,
                             bool apToStation) {
  WifiFrame frame;
  frame.kind = WifiFrameKind::Data;
  frame.channel = 6;

  std::vector<std::uint8_t> data(24, 0);
  std::uint16_t fc = static_cast<std::uint16_t>(2U << 2);  // data, subtype 0
  fc |= apToStation ? 0x0200U : 0x0100U;  // FromDS or ToDS
  data[0] = static_cast<std::uint8_t>(fc & 0xFF);
  data[1] = static_cast<std::uint8_t>(fc >> 8);

  const auto ap = *MacAddress::parse(bssid);
  const auto sta = *MacAddress::parse(station);
  for (std::size_t i = 0; i < 6; ++i) {
    // FromDS (AP->STA): addr1=DA(STA), addr2=BSSID, addr3=SA(AP).
    // ToDS   (STA->AP): addr1=BSSID, addr2=SA(STA), addr3=DA(AP).
    data[4 + i] = apToStation ? sta.bytes[i] : ap.bytes[i];
    data[10 + i] = apToStation ? ap.bytes[i] : sta.bytes[i];
    data[16 + i] = ap.bytes[i];
  }

  const std::uint8_t llc[8] = {0xAA, 0xAA, 0x03, 0x00,
                               0x00, 0x00, 0x88, 0x8E};
  data.insert(data.end(), std::begin(llc), std::end(llc));
  data.insert(data.end(), eapol.begin(), eapol.end());

  frame.data = std::move(data);
  return frame;
}

std::array<std::uint8_t, kEapolNonceBytes> filledNonce(std::uint8_t value) {
  std::array<std::uint8_t, kEapolNonceBytes> nonce{};
  nonce.fill(value);
  return nonce;
}

std::array<std::uint8_t, kEapolPmkidBytes> filledPmkid() {
  std::array<std::uint8_t, kEapolPmkidBytes> pmkid{};
  for (std::size_t i = 0; i < pmkid.size(); ++i) {
    pmkid[i] = static_cast<std::uint8_t>(i);
  }
  return pmkid;
}

void testEapolParsing() {
  const auto apNonce = filledNonce(0x11);
  const auto pmkid = filledPmkid();
  const auto frame =
      makeEapolKey(kM1Info, 7, apNonce, true, pmkid);

  auto parsed = parseEapolKey(frame.data(), frame.size());
  assert(parsed.hasValue());
  assert(parsed.value().message == EapolMessage::M1);
  assert(parsed.value().pairwise);
  assert(parsed.value().ack);
  assert(!parsed.value().micSet);
  assert(parsed.value().replayCounter == 7);
  assert(parsed.value().pmkid.has_value());
  assert(*parsed.value().pmkid == pmkid);
  assert(toString(parsed.value().message) == "M1");

  assert(classifyEapolMessage(kM1Info) == EapolMessage::M1);
  assert(classifyEapolMessage(kM2Info) == EapolMessage::M2);
  assert(classifyEapolMessage(kM3Info) == EapolMessage::M3);
  assert(classifyEapolMessage(kM4Info) == EapolMessage::M4);
  assert(classifyEapolMessage(0x0082) == EapolMessage::Group1);
  assert(classifyEapolMessage(0x0102) == EapolMessage::Group2);

  // Malformed inputs.
  assert(!parseEapolKey(frame.data(), 10).hasValue());
  auto wrongType = frame;
  wrongType[1] = 4;
  assert(!parseEapolKey(wrongType.data(), wrongType.size()).hasValue());
  auto truncated = frame;
  truncated[2] = 0;
  truncated[3] = 10;
  assert(!parseEapolKey(truncated.data(), truncated.size()).hasValue());

  // Encryption flag suppresses PMKID interpretation.
  auto encrypted = frame;
  encrypted[5] |= 0x10;  // key info high byte: Encrypted Key Data
  auto encryptedParsed = parseEapolKey(encrypted.data(), encrypted.size());
  assert(encryptedParsed.hasValue());
  assert(!encryptedParsed.value().pmkid.has_value());

  // hc22000 PMKID line.
  EapolHandshakeRecord record;
  record.bssid = *MacAddress::parse("00:11:22:33:44:55");
  record.station = *MacAddress::parse("66:77:88:99:AA:BB");
  record.pmkid = pmkid;
  const std::string line = formatPmkidLine(record, "TestNet");
  assert(line.rfind("WPA*01*", 0) == 0);
  assert(line.find(eapolHex(pmkid.data(), pmkid.size())) !=
         std::string::npos);
  assert(line.find("001122334455") != std::string::npos);
  assert(line.find("66778899AABB") != std::string::npos);
  assert(line.find("546573744E6574") != std::string::npos);  // "TestNet"
  const std::string anonymous = formatPmkidLine(record);
  assert(anonymous.rfind("WPA*01*", 0) == 0);
  assert(anonymous.size() >= 4);
  assert(anonymous.compare(anonymous.size() - 4, 4, "****") == 0);

  EapolHandshakeRecord noPmkid;
  assert(formatPmkidLine(noPmkid).empty());
}

void testEapolCapture() {
  EapolCapture capture;
  int handshakeNotifications = 0;
  int pmkidNotifications = 0;
  capture.setHandshakeSink(
      [&](const EapolHandshakeRecord&) { ++handshakeNotifications; });
  capture.setPmkidSink(
      [&](const EapolHandshakeRecord&) { ++pmkidNotifications; });

  const char* ap = "00:11:22:33:44:55";
  const char* sta = "66:77:88:99:AA:BB";
  const auto apNonce = filledNonce(0x11);
  const auto staNonce = filledNonce(0x22);
  const auto pmkid = filledPmkid();

  const auto m1 = makeEapolKey(kM1Info, 100, apNonce, true, pmkid);
  WifiFrame f1 = makeEapolDataFrame(m1, ap, sta, true);
  assert(capture.onFrame(f1).isOk());
  assert(capture.stats().frames == 1);
  assert(capture.stats().eapol == 1);
  assert(capture.stats().pmkids == 1);
  assert(pmkidNotifications == 1);
  assert(capture.handshakes().size() == 1);
  assert(capture.handshakes()[0].pmkid.has_value());

  // Retransmitted M1 (same replay counter) must not double count.
  assert(capture.onFrame(f1).isOk());
  assert(pmkidNotifications == 1);
  assert(capture.stats().pmkids == 1);

  // M2 from the station.
  const auto m2 = makeEapolKey(kM2Info, 100, staNonce, false, pmkid);
  WifiFrame f2 = makeEapolDataFrame(m2, ap, sta, false);
  assert(capture.onFrame(f2).isOk());
  assert(capture.stats().handshakes == 1);
  assert(handshakeNotifications == 1);
  assert(capture.handshakes()[0].hasPair());
  assert(!capture.handshakes()[0].complete());
  assert(capture.handshakes()[0].apNonce.has_value());
  assert(*capture.handshakes()[0].apNonce == apNonce);
  assert(capture.handshakes()[0].stationNonce.has_value());
  assert(*capture.handshakes()[0].stationNonce == staNonce);

  // M3 and M4 complete the record.
  const auto m3 = makeEapolKey(kM3Info, 101, apNonce, false, pmkid);
  const auto m4 = makeEapolKey(kM4Info, 101, staNonce, false, pmkid);
  assert(capture.onFrame(makeEapolDataFrame(m3, ap, sta, true)).isOk());
  assert(capture.onFrame(makeEapolDataFrame(m4, ap, sta, false)).isOk());
  assert(capture.handshakes()[0].complete());
  assert(capture.stats().completed == 1);
  assert(capture.stats().handshakes == 1);

  // A new M1 with a new replay counter starts a fresh handshake.
  const auto m1b = makeEapolKey(kM1Info, 500, apNonce, true, pmkid);
  assert(capture.onFrame(makeEapolDataFrame(m1b, ap, sta, true)).isOk());
  assert(capture.handshakes()[0].messageCount() == 1);
  assert(!capture.handshakes()[0].complete());
  assert(capture.stats().handshakes == 1);  // no pair yet for the new one
  assert(capture.stats().pmkids == 2);

  const auto m2b = makeEapolKey(kM2Info, 500, staNonce, false, pmkid);
  assert(capture.onFrame(makeEapolDataFrame(m2b, ap, sta, false)).isOk());
  assert(capture.stats().handshakes == 2);

  // Non-EAPOL payload: dropped, not malformed.
  WifiFrame ipFrame = makeEapolDataFrame(m1, ap, sta, true);
  ipFrame.data[24 + 6] = 0x08;  // LLC/SNAP EtherType high byte -> IPv4
  const auto droppedBefore = capture.stats().dropped;
  assert(!capture.onFrame(ipFrame).isOk());
  assert(capture.stats().dropped == droppedBefore + 1);

  // Truncated/wrong EAPOL: malformed.
  WifiFrame shortFrame = makeEapolDataFrame(m1, ap, sta, true);
  shortFrame.data.resize(24 + 8 + 10);
  assert(!capture.onFrame(shortFrame).isOk());
  assert(capture.stats().malformed >= 1);

  // WDS frames are rejected.
  WifiFrame wds = makeEapolDataFrame(m1, ap, sta, true);
  wds.data[1] |= 0x01;  // set ToDS while FromDS is set
  assert(!capture.onFrame(wds).isOk());

  // Direct payload path.
  EapolCapture payloadCapture;
  assert(payloadCapture
             .onPayload(m1.data(), m1.size(), *MacAddress::parse(ap),
                        *MacAddress::parse(sta))
             .isOk());
  assert(payloadCapture.stats().eapol == 1);
  assert(!payloadCapture
              .onPayload(m1.data(), m1.size(), MacAddress{},
                         *MacAddress::parse(sta))
              .isOk());

  // IBSS/ad-hoc frame: no DS bits, BSSID in addr3, station in addr2.
  WifiFrame ibss = makeEapolDataFrame(m1, ap, sta, true);
  ibss.data[1] &= static_cast<std::uint8_t>(~0x03U);
  const auto apMac = *MacAddress::parse(ap);
  const auto staMac = *MacAddress::parse(sta);
  for (std::size_t i = 0; i < 6; ++i) {
    ibss.data[4 + i] = apMac.bytes[i];   // addr1: DA
    ibss.data[10 + i] = staMac.bytes[i]; // addr2: SA
    ibss.data[16 + i] = apMac.bytes[i];  // addr3: BSSID
  }
  EapolCapture ibssCapture;
  assert(ibssCapture.onFrame(ibss).isOk());
  assert(ibssCapture.handshakes().size() == 1);
  assert(ibssCapture.handshakes()[0].bssid == apMac);
  assert(ibssCapture.handshakes()[0].station == staMac);
}

// --- Reconnection test harness -------------------------------------------

ReconnectTestConfig makeReconnectConfig() {
  ReconnectTestConfig config;
  config.request.ssid = "TestNet";
  config.request.passphrase = "correct horse battery staple";
  config.cycles = 2;
  config.maxAttemptsPerCycle = 3;
  config.connectTimeout = Milliseconds{5000};
  config.retryDelay = Milliseconds{1000};
  config.holdTime = Milliseconds{2000};
  config.forceDrop = true;
  return config;
}

void testReconnectCycles() {
  ManualClock clock;
  SimulatedWifiStationLink link;
  NullLogSink log;
  ReconnectTester tester(&link, &clock, &log);

  auto config = makeReconnectConfig();
  link.setConnectPlan({false, true});
  assert(tester.start(config).isOk());
  assert(tester.phase() == ReconnectPhase::WaitingRetry);
  assert(tester.status().stats.attempts == 1);
  assert(tester.status().stats.connectFailures == 1);

  clock.advance(Milliseconds{999});
  tester.tick();
  assert(tester.status().stats.attempts == 1);

  clock.advance(Milliseconds{1});
  tester.tick();
  assert(tester.phase() == ReconnectPhase::Connected);
  assert(tester.status().stats.attempts == 2);
  assert(tester.status().stats.connects == 1);
  assert(tester.status().linkState == WifiLinkState::Connected);

  // Hold time expires; the harness forces a drop and schedules cycle two.
  clock.advance(Milliseconds{2000});
  tester.tick();
  assert(tester.phase() == ReconnectPhase::WaitingRetry);
  assert(tester.status().stats.cyclesCompleted == 1);
  assert(tester.status().stats.disconnects == 1);

  clock.advance(Milliseconds{1000});
  tester.tick();
  assert(tester.phase() == ReconnectPhase::Connected);

  clock.advance(Milliseconds{2000});
  tester.tick();
  assert(!tester.running());
  assert(tester.phase() == ReconnectPhase::Passed);
  assert(tester.status().stats.cyclesCompleted == 2);
  assert(tester.status().stats.connects == 2);
  assert(link.connectCalls() == 3);
  assert(tester.status().stats.totalConnected >= Milliseconds{4000});
}

void testReconnectTimeout() {
  ManualClock clock;
  SimulatedWifiStationLink link;
  ReconnectTester tester(&link, &clock);

  auto config = makeReconnectConfig();
  config.cycles = 1;
  config.maxAttemptsPerCycle = 2;
  config.connectTimeout = Milliseconds{1000};
  config.retryDelay = Milliseconds{500};

  link.setAutoRespond(false);
  assert(tester.start(config).isOk());
  assert(tester.phase() == ReconnectPhase::Connecting);

  clock.advance(Milliseconds{1000});
  tester.tick();
  assert(tester.phase() == ReconnectPhase::WaitingRetry);
  assert(tester.status().stats.timeouts == 1);
  assert(tester.status().lastError.has_value());

  clock.advance(Milliseconds{500});
  tester.tick();
  assert(tester.phase() == ReconnectPhase::Connecting);

  clock.advance(Milliseconds{1000});
  tester.tick();
  assert(!tester.running());
  assert(tester.phase() == ReconnectPhase::Failed);
  assert(tester.status().stats.timeouts == 2);
  assert(tester.status().stats.cyclesFailed == 1);
}

void testReconnectExternalDropAndValidation() {
  {
    ManualClock clock;
    SimulatedWifiStationLink link;
    ReconnectTester tester(&link, &clock);

    auto config = makeReconnectConfig();
    config.cycles = 1;
    config.forceDrop = false;
    assert(tester.start(config).isOk());
    assert(tester.phase() == ReconnectPhase::Connected);

    link.simulateDrop();  // backend-initiated disconnect
    assert(!tester.running());
    assert(tester.phase() == ReconnectPhase::Passed);
    assert(tester.status().stats.cyclesCompleted == 1);
    assert(tester.status().stats.disconnects == 1);
    assert(link.hasEventCallback());  // detach is deferred out of the callback
    tester.tick();                    // services the deferred detach
    assert(!link.hasEventCallback());
  }

  {
    ManualClock clock;
    SimulatedWifiStationLink link;
    ReconnectTester tester(&link, &clock);
    ReconnectTestConfig config;

    assert(!tester.start(config).isOk());  // empty SSID
    config = makeReconnectConfig();
    config.cycles = 0;
    assert(!tester.start(config).isOk());
    config.cycles = 1;
    config.maxAttemptsPerCycle = 0;
    assert(!tester.start(config).isOk());
    config.maxAttemptsPerCycle = 1;
    config.connectTimeout = Milliseconds{0};
    assert(!tester.start(config).isOk());
    config.connectTimeout = Milliseconds{1000};
    config.request.channel = 0;
    assert(!tester.start(config).isOk());
    config.request.channel = 6;
    assert(tester.start(config).isOk());
    assert(tester.stop().isOk());
    assert(!tester.running());
  }
}

}  // namespace

int main() {
  ManualClock clock;
  clock.setUtc(SystemTime{std::chrono::seconds{1700000000}});

  NullLogSink log;
  NullAlertSink alerts;

  // Address parsing.
  const auto parsed = MacAddress::parse("AA:BB:CC:DD:EE:FF");
  assert(parsed.has_value());
  assert(parsed->toString() == "AA:BB:CC:DD:EE:FF");

  // Guard requires disclaimer and then arms.
  OffensiveGuard guard;
  assert(!guard.arm(OffensiveCapability::WifiDeauth, clock).hasValue());
  assert(!guard.acceptDisclaimer("").isOk());
  assert(guard.acceptDisclaimer("host test acknowledgement").isOk());
  auto token = guard.arm(OffensiveCapability::WifiDeauth, clock);
  assert(token.hasValue());
  assert(guard.authorize(token.value(), OffensiveCapability::WifiDeauth, clock)
             .allowed);

  // --- GPS fix states, age, and no-fix invalidation -----------------------
  const SystemTime t0 = clock.nowUtc();
  GpsMonitor gpsMonitor;
  gpsMonitor.onFix(makeFix(37.0, -122.0, GpsFixType::TwoD, t0));
  assert(gpsMonitor.state() == GpsState::TwoD);
  assert(toString(gpsMonitor.state()) == "2D");
  gpsMonitor.onFix(makeFix(37.0, -122.0, GpsFixType::ThreeD, t0));
  assert(gpsMonitor.state() == GpsState::ThreeD);
  gpsMonitor.onNoFix(
      GpsNoFixEvent{GpsNoFixReason::WaitingForSatellites, t0, "test"});
  assert(gpsMonitor.state() == GpsState::NoFix);
  assert(toString(GpsNoFixReason::WaitingForSatellites) ==
         "waiting for satellites");

  // A non-finite or out-of-range coordinate is not a usable fix.
  GpsFix invalidFix = makeFix(37.0, -122.0, GpsFixType::ThreeD, t0);
  invalidFix.latitude = std::numeric_limits<double>::quiet_NaN();
  assert(!invalidFix.hasCoordinates());
  GpsMonitor invalidMonitor;
  invalidMonitor.onFix(invalidFix);
  assert(invalidMonitor.state() == GpsState::NoFix);
  invalidFix.latitude = 91.0;
  assert(!invalidFix.hasCoordinates());

  FixPolicy freshPolicy;
  freshPolicy.noFixPolicy = NoFixPolicy::RecordWithoutFix;
  freshPolicy.maxFixAge = Milliseconds{5000};
  FixCorrelator freshCorrelator(freshPolicy);
  freshCorrelator.onFix(makeFix(37.1, -122.1, GpsFixType::ThreeD, t0));
  const auto exact = freshCorrelator.correlate(t0 + Milliseconds{1000});
  assert(exact.status == FixStatus::Exact);
  assert(exact.fix.has_value());
  assert(exact.age == Milliseconds{1000});

  // Age beyond the policy must not reuse the coordinate.
  const auto tooOld = freshCorrelator.correlate(t0 + Milliseconds{6000});
  assert(tooOld.status == FixStatus::NoFix);
  assert(!tooOld.fix.has_value());

  // A receiver no-fix invalidates the older coordinate as an exact fix.
  freshCorrelator.onNoFix(t0 + Milliseconds{2000});
  const auto invalidated = freshCorrelator.correlate(t0 + Milliseconds{3000});
  assert(invalidated.status == FixStatus::NoFix);
  assert(!invalidated.fix.has_value());

  // The explicit last-known policy labels reuse instead of claiming exact.
  FixPolicy lastKnownPolicy;
  lastKnownPolicy.noFixPolicy = NoFixPolicy::UseLastKnownFix;
  lastKnownPolicy.maxLastKnownAge = Milliseconds{10000};
  FixCorrelator lastKnownCorrelator(lastKnownPolicy);
  lastKnownCorrelator.onFix(makeFix(37.2, -122.2, GpsFixType::ThreeD, t0));
  lastKnownCorrelator.onNoFix(t0 + Milliseconds{2000});
  const auto lastKnown = lastKnownCorrelator.correlate(t0 + Milliseconds{3000});
  assert(lastKnown.status == FixStatus::LastKnown);
  assert(lastKnown.fix.has_value());

  // --- Bounded dedup: overflow, RSSI tracking, first/last seen -------------
  DedupPolicy failPolicy;
  failPolicy.capacity = 2;
  InMemoryDedupIndex failIndex(failPolicy);
  assert(failIndex.observe("a", t0, std::int8_t{-70}).hasValue());
  assert(failIndex.observe("b", t0 + Milliseconds{1}, std::int8_t{-60}).hasValue());
  const auto overflow = failIndex.observe("c", t0 + Milliseconds{2}, std::int8_t{-50});
  assert(!overflow.hasValue());
  assert(overflow.error().code == ErrorCode::AllocationFailed);
  assert(failIndex.size() == 2);

  DedupPolicy evictPolicy;
  evictPolicy.capacity = 2;
  evictPolicy.overflowPolicy = DedupOverflowPolicy::EvictOldest;
  InMemoryDedupIndex evictIndex(evictPolicy);
  assert(evictIndex.observe("a", t0, std::int8_t{-70}).hasValue());
  assert(evictIndex.observe("b", t0 + Milliseconds{1}, std::int8_t{-60}).hasValue());
  const auto evicted =
      evictIndex.observe("c", t0 + Milliseconds{2}, std::int8_t{-50});
  assert(evicted.hasValue());
  assert(evicted.value().evictedKey.has_value());
  assert(*evicted.value().evictedKey == "a");
  assert(evictIndex.size() == 2);
  assert(evictIndex.evictions() == 1);

  const auto duplicate =
      evictIndex.observe("b", t0 + Milliseconds{3}, std::int8_t{-40});
  assert(duplicate.hasValue());
  assert(duplicate.value().disposition == DedupDisposition::Duplicate);
  assert(duplicate.value().entry.count == 2);
  assert(duplicate.value().entry.lastSeen == t0 + Milliseconds{3});
  assert(duplicate.value().entry.lastRssiDbm == std::int8_t{-40});
  assert(duplicate.value().entry.bestRssiDbm == std::int8_t{-40});
  assert(duplicate.value().entry.worstRssiDbm == std::int8_t{-60});

  // --- PCAP header/frame encoding ------------------------------------------
  PcapGlobalHeader globalHeader;
  const auto globalBytes = encodePcapGlobalHeader(globalHeader);
  // Little-endian 0xa1b2c3d4.
  assert(globalBytes[0] == 0xd4 && globalBytes[1] == 0xc3 &&
         globalBytes[2] == 0xb2 && globalBytes[3] == 0xa1);
  assert(globalBytes[20] == 0x69 && globalBytes[21] == 0x00 &&
         globalBytes[22] == 0x00 && globalBytes[23] == 0x00);  // DLT 105
  PcapFrame sampleFrame;
  sampleFrame.timestamp = t0;
  sampleFrame.data = {0x08, 0x00, 0x01, 0x02};
  sampleFrame.originalLength = 4;
  const PcapPacketHeader packetHeader = makePcapPacketHeader(sampleFrame);
  assert(packetHeader.includedLength == 4);
  assert(packetHeader.originalLength == 4);
  const auto packetBytes = encodePcapPacketHeader(packetHeader);
  assert(packetBytes[8] == 0x04 && packetBytes[9] == 0x00);
  const PcapRecord record = makePcapRecord(sampleFrame);
  assert(record.data.size() == 4);

  // CSV rollover composes the observed sequence form after the first
  // overflow chunk, so a sink never receives the same path twice.
  std::vector<WifiCsvRecord> threeRows;
  for (int i = 0; i < 3; ++i) {
    WifiCsvRecord row;
    row.ap = makeAp(i == 0 ? "20:00:00:00:00:01"
                           : (i == 1 ? "20:00:00:00:00:02"
                                     : "20:00:00:00:00:03"));
    row.fix.status = FixStatus::NoFix;
    threeRows.push_back(std::move(row));
  }
  MemoryCsvSink rolloverCsv;
  MemoryPcapSink rolloverPcap;
  MemoryManifestSink rolloverManifest;
  ExportCoordinator rolloverExporter(&rolloverCsv, &rolloverPcap,
                                     &rolloverManifest);
  CsvRolloverPolicy rolloverPolicy;
  rolloverPolicy.maxRowsPerFile = 1;
  rolloverPolicy.overflowPath = "/wardriving/overflow.csv";
  rolloverPolicy.sequenceStart = 3;
  const auto splitReport = rolloverExporter.exportWifiCsvRolling(
      "/wardriving/base.csv", threeRows, rolloverPolicy);
  assert(splitReport.ok());
  assert(splitReport.artifacts.size() == 3);
  assert(splitReport.artifacts[0].path == "/wardriving/base.csv");
  assert(splitReport.artifacts[1].path == "/wardriving/overflow.csv");
  assert(splitReport.artifacts[2].path == "/wardriving/wardrive003.csv");
  assert(rolloverCsv.files().size() == 3);

  // Radios and subsystems.
  FakeWifiRadio wifiRadio;
  FakeBleRadio bleRadio;
  EmptyBleCustomDb bleDb;
  assert(kBleDbMarker == "HHBN");
  assert(!bleDb.loadEmbedded().isOk());
  assert(bleDb.info().sourceLabel == "NO EMBEDDED DB");
  assert(!bleDb.load("/ble_custom.db").isOk());
  assert(bleDb.info().path == "/ble_custom.db");
  WifiSubsystem wifi(&wifiRadio, &guard, &log, &alerts, &clock);
  BleSubsystem ble(&bleRadio, &bleDb, &guard, &log, &alerts, &clock);
  FakeSignetWorkflow signetWorkflow;
  SignetSubsystem signet(&signetWorkflow, &guard, &log, &alerts, &clock);

  SimulatedRfBackend rf;
  SimulatedDroneDeauthBackend droneDeauth;
  SimulatedDroneJellyBackend droneJelly;
  SimulatedRidSpoofBackend ridSpoof;
  DroneHunter drone(&rf, &droneDeauth, &droneJelly, &ridSpoof, &guard, &log,
                    &alerts, &clock);

  MemoryCsvSink csv;
  MemoryPcapSink pcap;
  MemoryManifestSink manifest;
  ExportCoordinator exporter(&csv, &pcap, &manifest);

  WardriverEngine engine(clock, &log, &alerts);
  engine.setWifiSubsystem(&wifi);
  engine.setBleSubsystem(&ble);
  engine.setSignetSubsystem(&signet);
  engine.setDroneHunter(&drone);
  engine.setExportCoordinator(&exporter);

  assert(wifi.start(RadioInitPolicy{}).isOk());
  assert(ble.start(RadioInitPolicy{}).isOk());

  // Tracker scan is a distinct BLE workflow.
  BleScanRequest trackerRequest;
  assert(ble.startTrackerScan(trackerRequest).isOk());
  assert(ble.mode() == BleMode::TrackerScan);
  assert(ble.stopTrackerScan().isOk());

  // --- BLE input validation and advertisement/TX hooks ---------------------
  assert(toString(BleMode::TrackerScan) == "tracker-scan");
  BleScanRequest badBleScan;
  badBleScan.duration = Seconds{-1};
  assert(!ble.startScan(badBleScan).isOk());
  assert(ble.mode() == BleMode::Idle);

  const std::uint64_t bleDropsBefore = ble.status().adv.dropped;
  ble.onDevice(BleObservation{});
  assert(ble.status().adv.dropped == bleDropsBefore + 1);
  BleObservation oversizedAdv;
  oversizedAdv.address = *MacAddress::parse("D0:00:00:00:00:01");
  oversizedAdv.advData.assign(kBleMaxAdvBytes + 1, 0);
  ble.onDevice(oversizedAdv);
  assert(ble.status().adv.dropped == bleDropsBefore + 2);

  BleObservation advertisement;
  advertisement.address = *MacAddress::parse("D0:00:00:00:00:02");
  advertisement.name = "Advertised";
  advertisement.advData = {0x02, 0x01, 0x06};
  ble.onAdvertisement(advertisement);
  assert(ble.status().adv.advertisements == 1);

  int bleTx = 0;
  ble.setTxSink([&](const BleTxEvent&) { bleTx += 1; });
  BleTxEvent bleTxEvent;
  bleTxEvent.length = 31;
  ble.onTx(bleTxEvent);
  assert(bleTx == 1);
  assert(ble.status().adv.tx == 1);
  bleTxEvent.length = kBleMaxAdvBytes + 1;
  ble.onTx(bleTxEvent);
  assert(bleTx == 1);
  assert(ble.status().adv.dropped == bleDropsBefore + 3);

  // Card Scanner is an RFID-domain hook and reports the caller's reader family.
  FakeCardReader cardReader;
  CardScanner cardScanner(&cardReader, &log, &clock);
  CardScanConfig cardConfig;
  assert(cardScanner.start(cardConfig).isOk());
  assert(cardScanner.active());
  assert(cardReader.status().family == CardReaderFamily::ChameleonUltra);
  assert(std::string(cardReaderFamilyName(cardReader.status().family)) ==
         "Chameleon Ultra");
  CardObservation card;
  card.uid = "04A1B2C3";
  card.technology = CardTechnology::Ntag;
  int cards = 0;
  cardScanner.setSink([&](const CardObservation&) { cards += 1; });
  cardScanner.onCard(card);
  assert(cards == 1 && cardScanner.cardsSeen() == 1);
  assert(cardScanner.stop().isOk());
  CardScanConfig noTechnology;
  noTechnology.scanHf = false;
  noTechnology.scanLf = false;
  assert(!cardScanner.start(noTechnology).isOk());
  const std::uint64_t droppedCardsBefore = cardScanner.droppedCards();
  cardScanner.onCard(CardObservation{});
  assert(cardScanner.droppedCards() == droppedCardsBefore + 1);
  CardKeyRecord crackable;
  crackable.uid = "04A1B2C3";
  crackable.block = 4;
  crackable.key = "FFFFFFFFFFFF";
  cardScanner.onCrackableKey(crackable);
  cardScanner.onCrackableKey(crackable);
  assert(cardScanner.crackableKeys().size() == 1);

  // --- Wi-Fi input validation and frame/TX hooks ---------------------------
  assert(toString(WifiMode::Idle) == "idle");
  WifiScanRequest badScan;
  badScan.channels.push_back(0);
  assert(!wifi.startScanner(badScan).isOk());
  assert(wifi.mode() == WifiMode::Idle);
  WifiScanRequest negativeDwell;
  negativeDwell.perChannelDwell = Milliseconds{-1};
  assert(!wifi.startScanner(negativeDwell).isOk());
  assert(wifi.mode() == WifiMode::Idle);

  // Invalid observations are dropped before they reach a sink.
  const std::uint64_t wifiDropsBefore = wifi.status().scanner.dropped;
  wifi.onAp(WifiApObservation{});
  assert(wifi.status().scanner.dropped == wifiDropsBefore + 1);

  int wifiFrames = 0;
  wifi.setFrameSink([&](const WifiFrame&) { wifiFrames += 1; });
  WifiFrame validFrame;
  validFrame.kind = WifiFrameKind::Management;
  validFrame.channel = 6;
  validFrame.data = {0x80, 0x00, 0x00, 0x00};
  wifi.onFrame(validFrame);
  assert(wifiFrames == 1);
  WifiFrame oversizedFrame;
  oversizedFrame.channel = 6;
  oversizedFrame.data.assign(kWifiMaxFrameBytes + 1, 0);
  wifi.onFrame(oversizedFrame);
  assert(wifiFrames == 1);
  assert(wifi.status().frames.dropped == 1);

  int wifiTx = 0;
  wifi.setTxSink([&](const WifiTxEvent&) { wifiTx += 1; });
  WifiTxEvent txEvent;
  txEvent.length = 64;
  txEvent.channel = 6;
  wifi.onTx(txEvent);
  assert(wifiTx == 1);
  assert(wifi.status().frames.tx == 1);

  // Wi-Fi scanner and station scanner are non-offensive workflows.
  WifiScanRequest scanRequest;
  assert(wifi.startScanner(scanRequest).isOk());
  assert(wifi.mode() == WifiMode::Scanner);
  assert(wifi.stopScanner().isOk());

  WifiStationScanConfig stationConfig;
  assert(wifi.startStationScanner(stationConfig).isOk());
  assert(wifi.mode() == WifiMode::StationScanner);
  assert(wifi.stopStationScanner().isOk());

  // Wi-Fi deauth accepts the WifiDeauth token from the guard.
  WifiDeauthConfig wifiDeauth;
  WifiDeauthTarget wifiTarget;
  wifiTarget.bssid = *MacAddress::parse("00:11:22:33:44:55");
  wifiTarget.channel = 6;
  wifiDeauth.targets.push_back(wifiTarget);
  // An invalid target is rejected before the radio is touched.
  WifiDeauthTarget badTarget;
  badTarget.channel = 6;
  wifiDeauth.targets.push_back(badTarget);
  assert(!wifi.startDeauther(wifiDeauth, token.value()).isOk());
  assert(wifi.mode() == WifiMode::Idle);
  wifiDeauth.targets.pop_back();
  wifiTarget.channel = 0;
  wifiDeauth.targets.back() = wifiTarget;
  wifiTarget.channel = 99;
  wifiDeauth.targets.back() = wifiTarget;
  assert(!wifi.startDeauther(wifiDeauth, token.value()).isOk());
  assert(wifi.mode() == WifiMode::Idle);
  wifiTarget.channel = 6;
  wifiDeauth.targets.back() = wifiTarget;
  assert(wifi.startDeauther(wifiDeauth, token.value()).isOk());
  assert(wifi.mode() == WifiMode::Deauther);
  assert(wifi.stopDeauther().isOk());

  // Beacon spam needs its own token; an empty SSID list is rejected.
  auto spamToken = guard.arm(OffensiveCapability::WifiBeaconSpam, clock);
  assert(spamToken.hasValue());
  BeaconSpamConfig spamConfig;
  assert(!wifi.startBeaconSpam(spamConfig, spamToken.value()).isOk());
  assert(wifi.mode() == WifiMode::Idle);
  BeaconSpamEntry blankEntry;
  spamConfig.entries.push_back(blankEntry);
  assert(!wifi.startBeaconSpam(spamConfig, spamToken.value()).isOk());
  spamConfig.entries.back().ssid.assign(kWifiMaxSsidBytes + 1, 'A');
  assert(!wifi.startBeaconSpam(spamConfig, spamToken.value()).isOk());
  spamConfig.entries.back().ssid = "TestNet";
  spamConfig.entries.back().bssid = MacAddress{};
  assert(!wifi.startBeaconSpam(spamConfig, spamToken.value()).isOk());
  spamConfig.entries.back().bssid.reset();
  assert(wifi.startBeaconSpam(spamConfig, spamToken.value()).isOk());
  assert(wifi.mode() == WifiMode::BeaconSpammer);
  assert(wifi.stopBeaconSpam().isOk());

  // BLE Beacon/Spoofer/Predator/Jammer each need their own guard token and an
  // explicit stop. An empty token must be rejected without changing mode.
  BleBeaconConfig beaconConfig;
  assert(!ble.startBeacon(beaconConfig, GuardToken{}).isOk());
  assert(ble.mode() == BleMode::Idle);
  auto beaconToken = guard.arm(OffensiveCapability::BleBeaconSpam, clock);
  assert(beaconToken.hasValue());
  beaconConfig.payload.assign(kBleMaxAdvBytes + 1, 0);
  assert(!ble.startBeacon(beaconConfig, beaconToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  beaconConfig.payload.clear();
  beaconConfig.address = MacAddress{};
  assert(!ble.startBeacon(beaconConfig, beaconToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  beaconConfig.address.reset();
  assert(ble.startBeacon(beaconConfig, beaconToken.value()).isOk());
  assert(ble.mode() == BleMode::Beacon);
  BleTxEvent beaconTx;
  beaconTx.length = 31;
  ble.onTx(beaconTx);
  assert(ble.status().beacon.tx == 1);
  assert(ble.stopBeacon().isOk());

  BleSpooferConfig spooferConfig;
  auto spooferToken = guard.arm(OffensiveCapability::BleSpoofer, clock);
  assert(spooferToken.hasValue());
  spooferConfig.payload.assign(kBleMaxAdvBytes + 1, 0);
  assert(!ble.startSpoofer(spooferConfig, spooferToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  spooferConfig.payload.clear();
  assert(ble.startSpoofer(spooferConfig, spooferToken.value()).isOk());
  assert(ble.mode() == BleMode::Spoofer);
  assert(ble.stopSpoofer().isOk());

  BlePredatorConfig predatorConfig;
  auto predatorToken = guard.arm(OffensiveCapability::BlePredator, clock);
  assert(predatorToken.hasValue());
  BlePredatorConfig emptyPredator;
  emptyPredator.passiveScan = false;
  emptyPredator.gattDump = false;
  emptyPredator.connectableAdvertising = false;
  assert(!ble.startPredator(emptyPredator, predatorToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  emptyPredator.passiveScan = true;
  emptyPredator.lootDir.clear();
  assert(!ble.startPredator(emptyPredator, predatorToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  assert(ble.startPredator(predatorConfig, predatorToken.value()).isOk());
  assert(ble.mode() == BleMode::Predator);
  assert(ble.stopPredator().isOk());

  // A token for one capability must not authorize another.
  BleJammerConfig jammerConfig;
  assert(!ble.startJammer(jammerConfig, predatorToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  auto jammerToken = guard.arm(OffensiveCapability::BleJammer, clock);
  assert(jammerToken.hasValue());
  BleJammerConfig badJammer;
  badJammer.channels.push_back(kBleJammerMaxChannel + 1);
  assert(!ble.startJammer(badJammer, jammerToken.value()).isOk());
  assert(ble.mode() == BleMode::Idle);
  assert(ble.startJammer(jammerConfig, jammerToken.value()).isOk());
  assert(ble.mode() == BleMode::Jammer);
  assert(ble.stopJammer().isOk());
  assert(ble.status().jammer.starts == 1);
  assert(ble.status().jammer.stops == 1);

  WardriverSessionConfig config;
  config.sessionId = "smoke";
  config.outputDir = "/wardriving";
  assert(engine.start(config).isOk());

  // No-fix path: the observation is recorded with an empty GPS attachment.
  WifiApObservation ap = makeAp("00:11:22:33:44:55");
  ap.firstSeen = clock.nowUtc();
  ap.lastSeen = clock.nowUtc();
  assert(engine.onWifiAp(ap).isOk());
  assert(engine.wifiRecords().size() == 1);
  assert(engine.wifiRecords()[0].fix.status == FixStatus::NoFix);
  assert(engine.counters().noFixRecords == 1);

  // Duplicate dedup must not add a record.
  assert(engine.onWifiAp(ap).isOk());
  assert(engine.wifiRecords().size() == 1);
  assert(engine.counters().wifiDuplicates == 1);
  assert(engine.wifiRecords()[0].seenCount == 2);

  // Fix correlation for a later observation.
  engine.onGpsFix(makeFix(37.7749, -122.4194, GpsFixType::ThreeD,
                          clock.nowUtc()));
  WifiApObservation ap2 = makeAp("00:11:22:33:44:66");
  ap2.firstSeen = clock.nowUtc();
  ap2.lastSeen = clock.nowUtc();
  assert(engine.onWifiAp(ap2).isOk());
  assert(engine.wifiRecords().size() == 2);
  assert(engine.wifiRecords()[1].fix.status == FixStatus::Exact);
  assert(engine.wifiRecords()[1].fix.fix.has_value());

  // BLE path with a stable identity.
  BleObservation device;
  device.address = *MacAddress::parse("C0:FF:EE:00:00:01");
  device.addressType = BleAddressType::Random;
  device.name = "Tracked";
  device.stableIdentity = "stable-001";
  device.firstSeen = clock.nowUtc();
  device.lastSeen = clock.nowUtc();
  assert(engine.onBleDevice(device).isOk());
  assert(engine.bleRecords().size() == 1);
  assert(engine.onBleDevice(device).isOk());
  assert(engine.bleRecords().size() == 1);
  assert(engine.counters().bleDuplicates == 1);

  // --- Drone Detect: SSID prefix, vendor IE, BLE 0xFFFA, NRF24, RID --------
  DroneDetectorConfig detectorConfig;
  detectorConfig.ssidPrefixes.push_back("Drone-");
  detectorConfig.vendorIePrefixes.push_back({0xAC, 0x00});
  drone.setBoardConfig(BoardConfig{});
  DroneDetectorConfig invalidDetector;
  invalidDetector.maxSightings = 0;
  assert(!drone.startDetect(invalidDetector).isOk());
  assert(drone.mode() == DroneHunterMode::Idle);
  assert(!drone.rfStatus().initialized);
  assert(drone.startDetect(detectorConfig).isOk());
  assert(toString(DroneHunterMode::Detect) == "detect");

  int sightingCount = 0;
  int updateCount = 0;
  drone.setSightingSink([&](const DroneSighting&) { sightingCount += 1; });
  drone.setSightingUpdateSink([&](const DroneSighting&) { updateCount += 1; });

  WifiApObservation droneAp = makeAp("0A:0B:0C:0D:0E:0F");
  droneAp.ssid = "Drone-XYZ";
  droneAp.firstSeen = clock.nowUtc();
  droneAp.lastSeen = clock.nowUtc();
  drone.observeWifiAp(droneAp);
  assert(sightingCount == 1);
  assert(drone.detector().sightings().front().ssid == "Drone-XYZ");
  assert(drone.detector().sightings().front().source ==
         DroneDetectionSource::SsidPrefixMatch);

  // RSSI tracking on a repeat sighting of the same BSSID.
  droneAp.rssiDbm = -30;
  droneAp.lastSeen = clock.nowUtc() + Milliseconds{1};
  drone.observeWifiAp(droneAp);
  assert(sightingCount == 1);
  assert(updateCount == 1);
  droneAp.rssiDbm = -80;
  drone.observeWifiAp(droneAp);
  const DroneSighting& tracked = drone.detector().sightings().front();
  assert(tracked.seenCount == 3);
  assert(tracked.bestRssiDbm == -30);
  assert(tracked.worstRssiDbm == -80);
  assert(tracked.rssiDbm == -80);

  // Vendor-IE prefix path.
  WifiApObservation vendorAp = makeAp("0A:0B:0C:0D:0E:10");
  vendorAp.ssid = "TestNet";
  vendorAp.vendorIe = {0xAC, 0x00, 0x42};
  vendorAp.firstSeen = clock.nowUtc();
  vendorAp.lastSeen = clock.nowUtc();
  drone.observeWifiAp(vendorAp);
  assert(sightingCount == 2);
  assert(drone.detector().sightings().back().source ==
         DroneDetectionSource::VendorIe);
  assert(drone.detector().stats().wifiVendorIe == 1);

  // BLE Remote ID via the 0xFFFA company-ID hook.
  BleObservation bleRemote;
  bleRemote.address = *MacAddress::parse("D0:00:00:00:00:0A");
  bleRemote.name = "RID";
  bleRemote.rssiDbm = -44;
  bleRemote.companyIds.push_back(0xFFFA);
  bleRemote.firstSeen = clock.nowUtc();
  bleRemote.lastSeen = clock.nowUtc();
  drone.observeBle(bleRemote);
  assert(sightingCount == 3);
  assert(drone.detector().sightings().back().source ==
         DroneDetectionSource::BleRemoteId);
  assert(drone.detector().stats().remoteIdSignals == 1);

  // BLE Remote ID via the caller-classified DroneRemoteId class.
  BleObservation bleClass = bleRemote;
  bleClass.address = *MacAddress::parse("D0:00:00:00:00:0B");
  bleClass.companyIds.clear();
  bleClass.deviceClass = BleDeviceClass::DroneRemoteId;
  drone.observeBle(bleClass);
  assert(sightingCount == 4);
  assert(drone.detector().stats().remoteIdSignals == 2);

  // NRF24 presence path: payload is not interpreted.
  Nrf24Frame nrfFrame;
  nrfFrame.channel = 42;
  nrfFrame.rssiDbm = -71;
  nrfFrame.at = clock.nowUtc();
  nrfFrame.payload = {0x01, 0x02, 0x03};
  drone.observeNrf24Frame(nrfFrame);
  assert(sightingCount == 5);
  assert(drone.detector().sightings().back().source ==
         DroneDetectionSource::Nrf24Presence);
  assert(drone.detector().stats().nrf24Frames == 1);

  // Caller-decoded Remote ID input (the core does not parse the wire schema).
  DroneRidPayload ridPayload;
  ridPayload.decoded = true;
  ridPayload.uasId = "UAS-0001";
  ridPayload.latitude = 37.5;
  ridPayload.longitude = -122.1;
  ridPayload.rawHex = "AB";
  drone.observeRemoteId(ridPayload, *MacAddress::parse("D0:00:00:00:00:0C"),
                        -40, 6, DroneDetectionSource::WifiRemoteId,
                        clock.nowUtc());
  assert(sightingCount == 6);
  assert(drone.detector().sightings().back().remoteId == "UAS-0001");
  assert(drone.detector().stats().remoteIdSignals == 3);

  // A decoded sighting with no stable identity is dropped rather than
  // conflated with another emitter.
  const std::uint64_t identityDropsBefore =
      drone.detector().stats().dropped;
  DroneRidPayload anonymous;
  anonymous.decoded = true;
  drone.observeRemoteId(anonymous, MacAddress{}, -40, 0,
                        DroneDetectionSource::WifiRemoteId, clock.nowUtc());
  assert(drone.detector().stats().dropped == identityDropsBefore + 1);
  assert(drone.detector().sightings().size() == 6);
  assert(sightingCount == 6);

  // Non-finite confidence and RID coordinates are rejected.
  DroneSighting nanSighting;
  nanSighting.ssid = "NaN";
  nanSighting.confidence = std::numeric_limits<float>::quiet_NaN();
  assert(!validateDroneSighting(nanSighting).isOk());
  DroneRidPayload nanRid;
  nanRid.decoded = true;
  nanRid.latitude = std::numeric_limits<double>::quiet_NaN();
  assert(!validateDroneRidPayload(nanRid).isOk());

  // Invalid sighting input is dropped before the sink.
  const std::uint64_t droneDropsBefore = drone.detector().stats().dropped;
  WifiApObservation badDroneAp;
  badDroneAp.ssid = std::string(33, 'x');
  drone.observeWifiAp(badDroneAp);
  assert(drone.detector().stats().dropped == droneDropsBefore + 1);
  assert(sightingCount == 6);

  // GPS-correlated emission into the wardriver engine.
  engine.onDroneSighting(drone.detector().sightings().front());
  assert(engine.droneRecords().size() == 1);
  assert(engine.droneRecords().front().fix.status == FixStatus::Exact);
  engine.onDroneSighting(drone.detector().sightings().back());
  assert(engine.droneRecords().size() == 2);
  // A repeated sighting updates the existing drone record instead of growing
  // the record store again.
  engine.onDroneSighting(drone.detector().sightings().front());
  assert(engine.droneRecords().size() == 2);
  assert(engine.droneRecords().front().seenCount == 2);
  assert(drone.stop().isOk());
  assert(drone.mode() == DroneHunterMode::Idle);

  // Offensive guard path: drone deauth rejects an empty target list.
  DroneDeauthConfig deauthConfig;
  assert(!drone.startDeauth(deauthConfig, token.value()).isOk());
  assert(drone.mode() == DroneHunterMode::Idle);

  // A second capability needs its own token.
  auto deauthToken = guard.arm(OffensiveCapability::DroneDeauth, clock);
  assert(deauthToken.hasValue());
  DroneDeauthConfig validDeauth;
  DroneDeauthTarget target;
  target.bssid = droneAp.bssid;
  target.channel = 6;
  validDeauth.targets.push_back(target);
  assert(drone.startDeauth(validDeauth, deauthToken.value()).isOk());
  assert(drone.mode() == DroneHunterMode::Deauth);
  drone.deauther().onFrameSent();
  assert(drone.status().deauth.sent == 1);
  assert(drone.abort().isOk());
  assert(drone.mode() == DroneHunterMode::Idle);

  // Invalid target channel is rejected before the backend is called.
  DroneDeauthConfig badDeauth = validDeauth;
  badDeauth.targets.front().channel = 0;
  assert(!drone.startDeauth(badDeauth, deauthToken.value()).isOk());
  assert(drone.mode() == DroneHunterMode::Idle);

  // CC1101 PA toggle is a settings-level control and is reflected in status.
  // Drone Detect initialized the RF backend earlier.
  assert(drone.rfStatus().initialized);
  assert(!drone.rfStatus().paEnabled);
  assert(drone.setPaEnabled(true).isOk());
  assert(drone.rfStatus().paEnabled);
  assert(!drone.rfStatus().paPinsRestoredLow);
  assert(drone.nrf24Present() == drone.rfStatus().chipConnected);

  // The RAII PA guard restores TX_EN/RX_EN low without naming a pin.
  {
    RfPaRestoreGuard paGuard(&rf);
  }
  assert(drone.rfStatus().paPinsRestoredLow);
  assert(!drone.rfStatus().paEnabled);

  // Drone Jelly is guarded and has an explicit stop.
  DroneJellyConfig jellyConfig;
  jellyConfig.mode = DroneJellyMode::Focus;
  jellyConfig.focusChannel = 6;
  assert(!drone.startJelly(jellyConfig, GuardToken{}).isOk());
  assert(drone.mode() == DroneHunterMode::Idle);
  auto jellyToken = guard.arm(OffensiveCapability::DroneJelly, clock);
  assert(jellyToken.hasValue());
  DroneJellyConfig badJelly = jellyConfig;
  badJelly.focusChannel = 200;
  assert(!drone.startJelly(badJelly, jellyToken.value()).isOk());
  assert(drone.mode() == DroneHunterMode::Idle);
  assert(drone.startJelly(jellyConfig, jellyToken.value()).isOk());
  assert(drone.mode() == DroneHunterMode::Jelly);
  assert(drone.jelly().status().active);
  assert(drone.abort().isOk());
  assert(!drone.jelly().status().active);

  // RID Spoof is guarded, validates payload bounds, and has explicit stop.
  RidSpoofConfig ridConfig;
  ridConfig.wifiSsidPrefix = "RID";
  ridConfig.wifiChannel = 6;
  ridConfig.advertiseBle = false;
  assert(!drone.startRidSpoof(ridConfig, GuardToken{}).isOk());
  auto ridToken = guard.arm(OffensiveCapability::DroneRidSpoof, clock);
  assert(ridToken.hasValue());
  RidSpoofConfig emptyRid;
  emptyRid.advertiseWifi = false;
  emptyRid.advertiseBle = false;
  assert(!drone.startRidSpoof(emptyRid, ridToken.value()).isOk());
  RidSpoofConfig oversizedRid = ridConfig;
  oversizedRid.ridPayload.assign(kDroneMaxRawBytes + 1, 0);
  assert(!drone.startRidSpoof(oversizedRid, ridToken.value()).isOk());
  assert(drone.mode() == DroneHunterMode::Idle);
  assert(drone.startRidSpoof(ridConfig, ridToken.value()).isOk());
  assert(drone.mode() == DroneHunterMode::RidSpoof);
  assert(drone.ridSpoofer().status().active);
  assert(drone.stopRidSpoof().isOk());
  assert(drone.mode() == DroneHunterMode::Idle);

  // Fault/recover is an explicit umbrella transition.
  assert(!drone.fault("rf fault").isOk());
  assert(drone.mode() == DroneHunterMode::Fault);
  assert(drone.recover().isOk());
  assert(drone.mode() == DroneHunterMode::Idle);

  // --- Signet state machine, hooks, validation, and guard gate -------------
  std::vector<SignetHookPoint> signetHooks;
  signet.setHookSink([&](const SignetHookEvent& event) {
    signetHooks.push_back(event.point);
  });
  int signetObservations = 0;
  signet.setObservationSink(
      [&](const SignetObservation&) { signetObservations += 1; });

  SignetConfig signetConfig;
  signetConfig.workflowId = "passive-smoke";
  signetConfig.passiveOnly = true;

  assert(!signet.start().isOk());  // start requires Armed
  assert(signet.arm(signetConfig).isOk());
  assert(signet.state() == SignetState::Armed);
  assert(signet.start().isOk());
  assert(signet.state() == SignetState::Running);
  assert(signetWorkflow.arms == 1);
  assert(signetWorkflow.starts == 1);

  SignetObservation signetObservation;
  signetObservation.signatureId = "sig-1";
  signetObservation.label = "test";
  signetObservation.confidence = 0.5F;
  signetObservation.observedAt = clock.nowUtc();
  assert(signet.ingest(signetObservation).isOk());
  assert(signetObservations == 1);
  assert(signetWorkflow.observations == 1);
  assert(signet.status().observations == 1);

  SignetObservation oversizedSignet;
  oversizedSignet.label = "oversized";
  oversizedSignet.payload.assign(kSignetMaxPayloadBytes + 1, 'x');
  assert(!signet.ingest(oversizedSignet).isOk());
  assert(signet.dropped() == 1);
  assert(signetObservations == 1);

  assert(signet.pause().isOk());
  assert(signet.state() == SignetState::Paused);
  assert(!signet.ingest(signetObservation).isOk());
  assert(signet.resume().isOk());
  assert(signet.state() == SignetState::Running);
  assert(signetWorkflow.pauses == 1);
  assert(signetWorkflow.resumes == 1);
  assert(signet.stop().isOk());
  assert(signet.state() == SignetState::Idle);
  assert(signetWorkflow.stops == 1);
  assert(!signetHooks.empty());
  assert(signetHooks.front() == SignetHookPoint::BeforeArm);
  assert(signetHooks.back() == SignetHookPoint::AfterStop);

  // Offensive Signet requires the Signet capability token.
  SignetConfig offensiveSignet;
  offensiveSignet.workflowId = "offensive-smoke";
  offensiveSignet.passiveOnly = false;
  offensiveSignet.requiresGuard = true;
  assert(!signet.start(offensiveSignet, GuardToken{}).isOk());
  assert(signet.state() == SignetState::Idle);
  auto signetToken = guard.arm(OffensiveCapability::SignetWorkflow, clock);
  assert(signetToken.hasValue());
  assert(signet.start(offensiveSignet, signetToken.value()).isOk());
  assert(signet.state() == SignetState::Running);
  assert(signet.abort().isOk());
  assert(signet.state() == SignetState::Idle);

  // Explicit fault and recovery transitions.
  assert(signet.arm(signetConfig).isOk());
  assert(signet.start().isOk());
  assert(!signet.fault("backend fault").isOk());
  assert(signet.state() == SignetState::Fault);
  assert(signet.recover().isOk());
  assert(signet.state() == SignetState::Idle);

  // Export paths.
  engine.onPcapFrame(sampleFrame);
  const auto csvArtifact = engine.exportCsv("/wardriving/smoke.csv");
  assert(csvArtifact.status.isOk());
  assert(csvArtifact.records == 2);
  assert(csv.rows().size() == 2);
  assert(csv.header() == kWigleCsvHeader);

  const auto pcapArtifact = engine.exportPcap("/wardriving/smoke_0.pcap");
  assert(pcapArtifact.status.isOk());
  assert(pcapArtifact.records == 1);

  // CSV rollover: one row per file, first to the primary path, then to the
  // caller-supplied overflow path.
  CsvRolloverPolicy rollover;
  rollover.maxRowsPerFile = 1;
  rollover.overflowPath = "/wardriving/smoke_overflow.csv";
  const auto rolloverReport =
      engine.exportCsvRolling("/wardriving/smoke_roll.csv", rollover);
  assert(rolloverReport.ok());
  assert(rolloverReport.artifacts.size() == 2);
  assert(rolloverReport.artifacts[0].path == "/wardriving/smoke_roll.csv");
  assert(rolloverReport.artifacts[1].path ==
         "/wardriving/smoke_overflow.csv");
  assert(csv.files().size() == 3);
  assert(csv.files()[1].rows.size() == 1);
  assert(csv.files()[2].rows.size() == 1);

  // Without an overflow path, rollover uses the observed "%s/%s%03d.csv"
  // sequence form.
  CsvRolloverPolicy sequence;
  sequence.maxRowsPerFile = 1;
  sequence.sequenceStart = 7;
  const auto sequenceReport =
      engine.exportCsvRolling("/wardriving/sequence.csv", sequence);
  assert(sequenceReport.ok());
  assert(sequenceReport.artifacts.size() == 2);
  assert(sequenceReport.artifacts[1].path == "/wardriving/wardrive007.csv");

  // The manifest is written last so it can report the artifacts above.
  const auto manifestArtifact = engine.exportManifest("/wardriving/smoke.json");
  assert(manifestArtifact.status.isOk());
  assert(manifest.manifest().sessionId == "smoke");
  assert(manifest.manifest().counts.wifiAps == 2);
  assert(manifest.manifest().counts.bleDevices == 1);
  assert(manifest.manifest().artifacts.size() == 6);
  assert(manifest.manifest().durationSeconds == 0);

  // Session stop and counters.
  assert(engine.stop().isOk());
  assert(engine.state() == SessionState::Stopped);
  const auto status = engine.status();
  assert(status.counters.wifiAps == 2);
  assert(status.counters.bleDevices == 1);
  assert(status.counters.drones == 2);
  assert(status.gps.state == GpsState::ThreeD);

  assert(wifi.stop().isOk());
  assert(ble.stop().isOk());

  // Engine-level bounded dedup: EvictOldest keeps the record store bounded
  // and reindexes after the oldest record is dropped.
  ManualClock evictClock;
  evictClock.setUtc(t0);
  WardriverEngine evictEngine(evictClock, &log, &alerts);
  DedupPolicy engineEvictPolicy;
  engineEvictPolicy.capacity = 1;
  engineEvictPolicy.overflowPolicy = DedupOverflowPolicy::EvictOldest;
  evictEngine.setWifiDedupPolicy(engineEvictPolicy);
  WardriverSessionConfig evictConfig;
  evictConfig.sessionId = "evict";
  assert(evictEngine.start(evictConfig).isOk());
  WifiApObservation e1 = makeAp("10:11:12:13:14:01");
  e1.firstSeen = e1.lastSeen = evictClock.nowUtc();
  assert(evictEngine.onWifiAp(e1).isOk());
  WifiApObservation e2 = makeAp("10:11:12:13:14:02");
  evictClock.advance(Milliseconds{1});
  e2.firstSeen = e2.lastSeen = evictClock.nowUtc();
  assert(evictEngine.onWifiAp(e2).isOk());
  WifiApObservation e3 = makeAp("10:11:12:13:14:03");
  evictClock.advance(Milliseconds{1});
  e3.firstSeen = e3.lastSeen = evictClock.nowUtc();
  assert(evictEngine.onWifiAp(e3).isOk());
  assert(evictEngine.wifiRecords().size() == 1);
  assert(evictEngine.wifiRecords()[0].ap.bssid == e3.bssid);
  assert(evictEngine.counters().wifiAps == 1);
  assert(evictEngine.stop().isOk());

  // In-memory PCAP buffering can be bounded by caller policy.
  WardriverEngine pcapEngine(clock, &log, &alerts);
  WardriverSessionConfig pcapConfig;
  pcapConfig.sessionId = "pcap-cap";
  pcapConfig.maxPcapFrames = 1;
  assert(pcapEngine.start(pcapConfig).isOk());
  pcapEngine.onPcapFrame(sampleFrame);
  pcapEngine.onPcapFrame(sampleFrame);
  assert(pcapEngine.pcapFrames().size() == 1);
  assert(pcapEngine.counters().pcapFrames == 1);
  assert(pcapEngine.counters().dropped == 1);
  assert(pcapEngine.stop().isOk());

  // DropObservation must discard before dedup allocation: repeating the same
  // BSSID with no fix stays a drop, not a tracked duplicate.
  WardriverEngine dropEngine(clock, &log, &alerts);
  FixPolicy dropPolicy;
  dropPolicy.noFixPolicy = NoFixPolicy::DropObservation;
  dropEngine.correlator().setPolicy(dropPolicy);
  WardriverSessionConfig dropConfig;
  dropConfig.sessionId = "drop-nofix";
  assert(dropEngine.start(dropConfig).isOk());
  WifiApObservation noFixAp = makeAp("02:00:00:00:00:11");
  noFixAp.lastSeen = t0;
  assert(dropEngine.onWifiAp(noFixAp).isOk());
  assert(dropEngine.onWifiAp(noFixAp).isOk());
  assert(dropEngine.wifiRecords().empty());
  assert(dropEngine.counters().wifiAps == 0);
  assert(dropEngine.counters().wifiDuplicates == 0);
  assert(dropEngine.counters().droppedNoFix == 2);
  assert(dropEngine.stop().isOk());

  // --- Subsystem -> wardriver bridge ---------------------------------------
  // A controller emits normalized observations through its sink; the engine
  // correlates GPS and applies dedup exactly as for a direct radio callback.
  {
    FakeWifiRadio bridgeWifiRadio;
    FakeBleRadio bridgeBleRadio;
    WifiSubsystem bridgeWifi(&bridgeWifiRadio, &guard, &log, &alerts, &clock);
    BleSubsystem bridgeBle(&bridgeBleRadio, &bleDb, &guard, &log, &alerts,
                           &clock);
    WardriverEngine bridgeEngine(clock, &log, &alerts);
    // The engine may also forward to the same subsystem whose sink calls it.
    // The forwarding guard keeps that wiring from recursing.
    bridgeEngine.setWifiSubsystem(&bridgeWifi);
    bridgeEngine.setBleSubsystem(&bridgeBle);
    bridgeWifi.setApSink([&](const WifiApObservation& ap) {
      (void)bridgeEngine.onWifiAp(ap);
    });
    bridgeBle.setDeviceSink([&](const BleObservation& device) {
      (void)bridgeEngine.onBleDevice(device);
    });
    assert(bridgeWifi.start(RadioInitPolicy{}).isOk());
    assert(bridgeBle.start(RadioInitPolicy{}).isOk());
    WardriverSessionConfig bridgeConfig;
    bridgeConfig.sessionId = "bridge";
    assert(bridgeEngine.start(bridgeConfig).isOk());
    bridgeEngine.onGpsFix(
        makeFix(51.5, -0.12, GpsFixType::ThreeD, clock.nowUtc()));

    WifiApObservation bridgedAp = makeAp("B0:00:00:00:00:01");
    bridgedAp.firstSeen = clock.nowUtc();
    bridgedAp.lastSeen = clock.nowUtc();
    bridgeWifi.onAp(bridgedAp);
    assert(bridgeEngine.wifiRecords().size() == 1);
    assert(bridgeEngine.wifiRecords()[0].fix.status == FixStatus::Exact);

    BleObservation bridgedDevice;
    bridgedDevice.address = *MacAddress::parse("B0:00:00:00:00:02");
    bridgedDevice.firstSeen = clock.nowUtc();
    bridgedDevice.lastSeen = clock.nowUtc();
    bridgeBle.onAdvertisement(bridgedDevice);
    assert(bridgeEngine.bleRecords().size() == 1);
    assert(bridgeEngine.bleRecords()[0].fix.status == FixStatus::Exact);

    assert(bridgeEngine.stop().isOk());
    assert(bridgeWifi.stop().isOk());
    assert(bridgeBle.stop().isOk());
  }

  testEapolParsing();
  testEapolCapture();
  testReconnectCycles();
  testReconnectTimeout();
  testReconnectExternalDropAndValidation();

  // Lock denies further arming; reset clears the acknowledgement.
  assert(guard.lock().isOk());
  assert(!guard.arm(OffensiveCapability::WifiDeauth, clock).hasValue());
  assert(guard.reset().isOk());
  assert(guard.acceptDisclaimer("re-acknowledged after reset").isOk());

  std::cout << "figlicious core smoke test passed\n";
  return 0;
}
