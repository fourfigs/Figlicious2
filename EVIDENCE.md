# Evidence Matrix

Source: the supplied Figlicious2 v3.9.4 radare2 slices in `slices/`.
Offsets below are **string-table/file offsets printed by radare2**, not core
memory addresses and not hardware addresses. They are cited only to make each
claim traceable to a slice.

Conventions used in the headers and this file:

- **Confirmed** — the literal string or format appears in the slices.
- **Structural** — the interface/state machine is required to host a confirmed
  feature, but the slice does not define the internals.
- `[INFERRED]` — a choice made by this core (default, grouping, or extension).
- `[UNKNOWN]` — the slices do not contain the information; the value is
  caller-supplied or intentionally absent.

---

## 1. Session, CSV, PCAP, manifest

| Evidence | Offset | Where used |
| --- | --- | --- |
| `MAC,SSID,AuthMode,FirstSeen,Channel,Frequency,RSSI,CurrentLatitude,CurrentLongitude,AltitudeMeters,AccuracyMeters,RCOIs,MfgrId,Type` | 0x62128 | `kWigleCsvHeader`, `wigleCsvRow` (exact header) |
| `%s/%s%04d%02d%02d_%02d%02d%02d.csv` | 0x620ad | `makeWardriveCsvPath` |
| `%s/%s%03d.csv` | 0x620d0 | `makeSequenceCsvPath` |
| `/wardriving/figlicious_overflow.csv` | 0x620de | `makeOverflowCsvPath` (stem caller-supplied) |
| `%s/%s_%d.pcap` | 0x3dc16 | `makePcapPath` |
| `VALID PCAP  \|  ~%lu FRAMES`; `FORMAT: PCAP (IEEE 802.11)` | 0x5980d; 0x599b3 | `ExportFormat::PcapIeee80211`, `PcapGlobalHeader`/`PcapPacketHeader`, manifest artifact naming |
| `INVALID PCAP MAGIC` | 0x59828 | confirms a magic check; byte value is `[INFERRED]` (libpcap `0xa1b2c3d4`) |
| `"[WARDRIVING] Session started: "` | 0x621ac | `WardriverEngine::start` log |
| `[WARDRIVING] Session stopped. WiFi networks: %lu` | 0x61fbf | `WardriverEngine::stop` log |
| `[WARDRIVING] seenBSSIDs alloc failed` | 0x62088 | `InMemoryDedupIndex` capacity failure path (`DedupOverflowPolicy::Fail`) |
| `[WARDRIVING] SD card initialized OK`; `[WARDRIVING] PA module pins restored to OUTPUT LOW` | 0x61f80; 0x62390 | storage/RF lifecycle comments and config |

**Not evidenced:** any JSON/manifest file. `Manifest` and
`IManifestSink` are `[INFERRED]` session metadata, clearly marked in
`export.hpp`. Timestamp serialization inside CSV is `[INFERRED]` ISO-8601 UTC;
only the column names are confirmed. `Manifest::durationSeconds` and the
artifact list are `[INFERRED]` session-summary fields. CSV rollover and the
overflow trigger are `[INFERRED]` caller policy: the slices show the
`"%s/%s%03d.csv"` sequence form and an `*_overflow.csv` path, but not when the
firmware switches files.

## 2. GPS and no-fix correlation

| Evidence | Offset | Where used |
| --- | --- | --- |
| `[GPS] Chars:%lu  Fix:%lu  Fail:%lu  Sats:%d  Valid:%d  HDOP:%.1f` | 0x44ff8 | `GpsQuality`, `GpsStats`, `GpsMonitor` |
| `GPS:??`, `GPS:..`, `GPS:2D`, `GPS:--`, `GPS:3D` | 0x61d23, 0x61d2a, 0x61d31, 0x61d38, 0x61d3f | `GpsState`, `GpsFixType` |
| `GPS:NO FIX`, `GPS: No Fix` | 0x38b68, 0x38f37 | `GpsNoFixReason`, empty CSV coordinate fields |
| `GPS   fix logged`, `GPS   no fix` | 0x5ac7f, 0x5ac90 | monitor lifecycle comments |
| `GPS:%.4f,%.4f` | 0x38b5a | coordinate formatting evidence |
| `[WD] tryGPSPin pin=%d baud=%d` | 0x4509f | optional `GpsPinConfig` fields |

`NoFixPolicy::RecordWithoutFix` is the **confirmed-behavior default** because
the slices show no-fix records/indicators rather than silent deletion. The
age thresholds (`maxFixAge`, `maxLastKnownAge`) are `[UNKNOWN]`; `0` means no
limit. `GpsPinConfig` values are caller-supplied; none are asserted.

`FixCorrelator::onNoFix` records the no-fix epoch. A coordinate older than that
epoch is not reported as `FixStatus::Exact`; it becomes `NoFix` under the
default policy, or `LastKnown` only when the caller opts into
`NoFixPolicy::UseLastKnownFix`. The exact firmware staleness rule is
`[UNKNOWN]`; this core never presents a pre-no-fix coordinate as a current
exact fix.

## 3. Wi-Fi

| Evidence | Offset | Where used |
| --- | --- | --- |
| `WiFi Scanner`, `Station Scanner`, `Beacon Spammer`, `WiFi Deauther`, `WiFi Guardian` | 0x123f3, 0x12400, 0x123c8, 0x123d7, 0x121cb | `WifiMode` |
| `Flock You`, `SubGHz Sentinel`, `2.4GHz Watchdog`, `Full Spectrum` | 0x121c1, 0x121d9, 0x121e9, 0x121f9 | sibling menu entries beside WiFi Guardian; not merged into it |
| `[STATION] Scanning started (MGMT+DATA)` / `stopped` | 0x63715 / 0x6373c | `WifiStationScanConfig::managementAndData` |
| `[STATION] Initializing Station Scanner...`; `[STATION] esp_wifi_init failed (0x%x), retry %d`; `[STATION] FATAL: WiFi init failed after 3 attempts` | 0x64041; 0x6406b; 0x6409c | station lifecycle, `RadioInitPolicy::maxInitAttempts = 3` |
| `"[BEACON] Ready on channel "`; `[BEACON] esp_wifi_init failed (0x%x), retry %d` | 0x63b96; 0x63b66 | beacon lifecycle and retry |
| `[BEACON] DUAL-CORE Started - CH: %d, Core 0 TX task launched`; `[BEACON] Core 0 TX task stopped`; `[BEACON] Core 0: NUKE TX task started - MAXIMUM CHAOS` | 0x62b9d; 0x62c71; 0x62d3b | dual-core beacon/NUKE lifecycle comments |
| `[DEAUTH] ====== scanNetworks BEGIN ======`; `[DEAUTH] WiFi.scanNetworks found %d networks`; `[DEAUTH] Scan complete: %d networks` | 0x63c06; 0x63c30; 0x63c5e | deauth target discovery evidence; core takes caller-supplied targets |
| `Probe Sniffer`, `Auth Flood`, `Jam Detect` | 0x123e5, 0x12410, 0x12420 | adjacent Wi-Fi menu entries; behavior `[UNKNOWN]`, not modeled |
| `[BEACON] Spam STARTED - dual-core TX active` / `STOPPED` | 0x633e4 / 0x63410 | `startBeaconSpam` / `stopBeaconSpam` |
| `[BEACON] Initializing Beacon Spammer...` | 0x63b3e | beacon lifecycle |
| `[BEACON] NUKE MODE ACTIVATED - dual-core` | 0x637a8 | `BeaconSpamConfig::nukeMode` |
| `[DEAUTH] DUAL-CORE Started - CH: %d, Burst: %d` | 0x62bdb | `WifiDeauthConfig` |
| `[DEAUTH] Target preset: %s on ch%d` | 0x63632 | `WifiDeauthConfig::presetName` |
| `[DEAUTH] Core 0: 10+ failures - restarting WiFi` | 0x6332f | `WifiDeauthStats::restarts` |
| `WiFi ch1-13 + BLE 37/38/39 in parallel`; `WiFi 2.4GHz` | 0x3d64a; 0x5198a | caller-supplied `channels` vectors |
| `via WiFi Beacon vendor IE +` | 0x3d1a6 | `WifiApObservation::vendorIe` |
| `drone SSID prefix match.` | 0x3d1c2 | drone SSID matching hook |
| `[FLOCK] NEW WiFi probe`; `WiFi promiscuous scan started (probe-request fingerprint)` | 0x38d45; 0x38e2e | `WifiProbeObservation`, guardian probe input |
| `[PKTMON]` / `[BEACON]` / `[STATION]` + `FATAL: WiFi init failed after 3 attempts` | 0x63aa8, 0x63bb1, 0x6409c | `RadioInitPolicy::maxInitAttempts = 3` |
| `[PORTAL] Core 0: HEAP LOW - stopping deauth task` | 0x62e41 | heap-aware task lifecycle notes |
| `[DEAUTH] Core 0: HEAP LOW - stopping TX task` | 0x63302 | same heap-aware deauth shutdown path |

Guardian detection rules are **not** in the slices. `WifiSubsystem::startGuardian`
therefore exposes a generic event sink (`ApSeen`, `StationSeen`, `ProbeSeen`,
`DeauthSeen`, `FrameSeen`) and performs no invented classification. Retry delay,
reason codes, exact channel list, and burst counts are caller-supplied.

The promiscuous/RX callback symbols (`esp_wifi_register_if_rxcb` 0x886fb,
`esp_wifi_internal_reg_rxcb` 0x888cb) confirm that raw frame delivery exists but
do not define a parser. `WifiFrame` therefore carries caller-classified
`WifiFrameKind` bytes; `onFrame` only bounds-checks the buffer and forwards it.
`WifiTxEvent` records the observed beacon TX lifecycle without claiming a
per-frame payload layout. Channel lists, dwell times, SSID octet length (32),
and target addresses are validated before the radio is called; invalid inputs
return `InvalidArgument` and leave the mode unchanged. `[INFERRED]` bounds:
2.4 GHz channel 1..14 and a 4096-byte defensive frame cap.

| Evidence | Offset | Where used |
| --- | --- | --- |
| `[EAPOL] PCAP saved: %s` | 0x3dc35 | evidence that EAPOL frames reach a capture path; no parser or hash format follows |

`EapolCapture` / `parseEapolKey` / `formatPmkidLine` are `[INFERRED]`. The slice
confirms only that EAPOL traffic is saved to a PCAP; the 802.1X layout,
four-way classification, PMKID KDE, and hc22000 output come from IEEE
802.11-2016 §12.7 and the public hashcat format. `IWifiStationLink` and
`ReconnectTester` are also `[INFERRED]`: the slices contain station-scanner
startup but no station connect, disconnect, or reconnect-test workflow. No
EAPOL key material is logged, and the reconnect harness never copies the
passphrase into status or log output.

## 4. BLE

| Evidence | Offset | Where used |
| --- | --- | --- |
| `Tracker Scan`, `AirTag Detect`, `AirTag Replay`, `AirTag Scream` | 0x12312, 0x1231f, 0x1233b, 0x12349 | `BleDeviceClass`, tracker hooks |
| `Phantom Flood` | 0x1232d | adjacent BLE menu entry; behavior `[UNKNOWN]`, not modeled |
| `BLE Beacon`; `[BEACON] Initializing BLE Beacon...`; `[*] BLE Beacon ready` | 0x1236e; 0x3909a; 0x390ef | `BleMode::Beacon`, lifecycle comments |
| `BLE Spoofer`; `[BLESPOOF] Initializing Multi-Platform BLE Spoofer...`; `[*] BLE Spoofer ready` | 0x12362; 0x398d8; 0x39941 | `BleMode::Spoofer`, lifecycle comments |
| `BLE Jammer`; `[BLEJAM] Initializing BLE Jammer...`; `[BLEJAM] NRF24 initialized - BLE Jammer ready` | 0x12357; 0x39c08; 0x39cd5 | `BleMode::Jammer`, lifecycle comments |
| `WhisperPair`, `Airoha RACE`, `Lunatic Fringe`, `SkeletonKey`, `Packet Monitor` | 0x12386, 0x12392, 0x1239e, 0x123ad, 0x123b9 | adjacent BLE menu entries; behavior `[UNKNOWN]`, not modeled |
| `BLE Predator`; `[PREDATOR] Initializing BLE Predator...` | 0x12379; 0x38893 | `BlePredatorConfig` |
| `FIGlicious BLE Predator - GATT DUMP` | 0x395e0 | predator GATT mode comment |
| `/wp_loot/ble_hp_%lu.txt` | 0x39714 | `BlePredatorConfig::lootDir` |
| `Scanning for AirTags`; `[*] Scanning for AirTags...` | 0x37573; 0x378fe | scan workflow comments |
| `[BEACON] Started - Mode: %s (Core 0)` | 0x37441 | `BleBeaconConfig::modeName` |
| `RANDOM iBEACON` | 0x3a00f | iBeacon mode note |
| `[BLESPOOF] Started - Mode: %s (Core 0)` | 0x39981 | `BleSpooferConfig::modeName` |
| `[BLEJAM] DUAL-CORE Started - Mode: %s, Channels: %d, Core0 task launched` | 0x39d0a | `BleJammerConfig` |
| `BLE ADV` | 0x39f7d | `BleJammerBand::BleAdv` |
| `BLE: BLE / BLE ADV / BLUETOOTH /` | 0x56726 | `BleJammerBand` |
| `[*] BLE SCAN ACTIVE`, `Scan duration: %ds` | 0x12958, 0x1297f | `BleScanRequest` |
| `BLE MAC: %s`, `BLE Devices: %lu` | 0x12cd5, 0x52cc4 | observation model / counters |
| `AirPods`, `Tile`, `Chipolo`, `GoogleFMD`, `FLOCK`, `DroneRID`, `FindMy` | 0x13083–0x130b1 | `BleDeviceClass` labels |
| `[BLEJAM] NRF24 INIT OK - isPVariant: %d, chipConnected: %d` | 0x39c5c | RF status fields |
| `[BLEJAM] CE=GPIO%d, CSN=GPIO%d, SPI: SCK=%d MISO=%d MOSI=%d` | 0x39c98 | `Nrf24PinConfig` (existence only) |
| `[BLEJAM] Core 0: SPI + NRF24 initialized, CW carrier active, isPVariant=%d` | 0x368b9 | `BleJammerConfig::cwCarrier` |
| `/ble_custom.db`; `" (+ /ble_custom.db)"`; `embedded`; `NO EMBEDDED DB`; `[BLENUM] %s: %u companies, %u UUIDs%s`; `HHBN` | 0x1328f; 0x1327b; 0x13263; 0x1326c; 0x1329e; 0x132cc | `BleCustomDbInfo`, `IBleCustomDb`, `kBleDbMarker` |

`/ble_custom.db` is confirmed at 0x1328f and inside `" (+ /ble_custom.db)"`
at 0x1327b (path substring at 0x1327d); a search for the bare path therefore
reports two matches, which is why by_target slices 21 and 22 window the same
parent string. The `[BLENUM] ... %s` suffix is that source label.

The binary schema is **not** established. At 0x132c8 the observed bytes are
`68 2D 02 00 48 48 42 4E 01 00 00 00 00`, i.e. `HHBN` with a 4-byte value
before it and `01 00 00 00` after it. `ble_custom_db.hpp` records this only as
observed data and `kBleDbMarker = "HHBN"` is an `[INFERRED]` marker; nothing
parses or emits that layout. Vendor mode IDs, advertising payload layouts,
GATT services, and jammer channels/timing remain `[UNKNOWN]`.

`BleSubsystem` validates scan durations, advertised payload bounds, mode names,
and optional peer addresses before calling the radio. `BleObservation` carries
caller-classified device data; `onDevice`/`onAdvertisement` only bound-check and
forward it. `BleTxEvent` accounts for beacon/spoofer TX without inventing the
advertising payload. `[INFERRED]` defensive bounds: 248-byte name, 1650-byte
advertisement, 32 service UUIDs, 64-byte UUID strings, 128-byte stable identity,
64 company IDs, and NRF24 channel 0..125 for the jammer path. No BLE channel
plan, vendor mode ID, or payload schema is asserted.

**Card Scanner boundary:** `Card Scanner` (0x12228) sits in the RFID menu next
to Card Reader/Clone/Emulate/NTAG tools. The menu's reader choices are
`PN-532` (0x12207), `Chameleon Ultra` (0x1220e), and `ST25R3916` (0x1221e);
`CardReaderFamily` records those labels only, and `[UNKNOWN]` runtime
differences stay behind `ICardReader`. `NTAG Tools` (0x12269) is the basis for
`CardTechnology::Ntag`. It is modeled as `ICardReader` / `CardScanner`, **not**
as a BLE transport. HF/LF evidence: `Scanning HF...` (0x3c27d),
`Scanning LF...` (0x3c28c), `HF/LF then SCAN` (0x3c1ae), `Crackable keys:`
(0x3bf27).

`CardScanner` rejects an empty technology selection and empty/oversized UIDs,
caps the raw buffer, and de-duplicates crackable-key records. The observed
`# a crackable key = two lines sharing uid + blk + key` (0x3c6fc) is why the
dedup key is exactly `(uid, block, key)`. These caps are `[INFERRED]` defensive
limits, not firmware constants.

## 5. Signet

**No `Signet` symbol exists in the supplied slices.** The nearest evidence is
the `> SIGINT` menu (0x11882) and the offensive-tool gate
(0x11931–0x11b66). Therefore:

- `SignetSubsystem`, `SignetConfig`, and `ISignetWorkflow` are **Structural**.
- The default is `passiveOnly = true` (`[INFERRED]`).
- An offensive Signet workflow is opt-in via `requiresGuard` and
  `OffensiveCapability::SignetWorkflow` (`[INFERRED]`).
- The `Idle -> Armed -> Running -> Paused -> Fault` split is `[INFERRED]`
  structural safety, not extracted behavior. `Armed` means the config was
  validated and, for an offensive workflow, a token authorized; `Running` means
  the caller's `ISignetWorkflow::onStart` accepted. `arm()`, `disarm()`,
  `start()`, `pause()`, `resume()`, `stop()`, `abort()`, `fault()`, and
  `recover()` are explicit transitions; `abort()` never refuses on state.
- Hook points (`BeforeArm`, `AfterArm`, `BeforeStart`, `AfterStart`,
  `Observation`, `BeforePause`/`AfterPause`, `BeforeResume`/`AfterResume`,
  `BeforeStop`, `AfterStop`, `Fault`, `Recovery`) are `[INFERRED]` callback
  names, not slice symbols.
- Observation text is bounded by `[INFERRED]` caps (256-byte id/label, 4096-byte
  payload) and confidence is checked to `0..1`; rejected observations increment
  a dropped counter and never reach the observation sink.
- No detection rule, signature, radio action, or payload format is claimed.

## 6. Drone Hunter

| Evidence | Offset | Where used |
| --- | --- | --- |
| `Drone Detect`, `RID Spoof`, `Drone Jelly`, `Drone Deauth` | 0x120b7, 0x120c4, 0x120ce, 0x120da | `DroneHunterMode` |
| `Drone` (top-level menu) | 0x12439 | drone menu header; the by_target/17 "Drone" target matched `Drone Detect` 10 times as a substring |
| `DroneRID` | 0x130a8 | `BleDeviceClass::DroneRemoteId` |
| `via WiFi Beacon vendor IE +` | 0x3d1a6 | `DroneDetectorConfig::vendorIePrefixes` hook |
| `drone SSID prefix match.` | 0x3d1c2 | `DroneDetectorConfig::ssidPrefixes` hook |
| `BLE 0xFFFA (NRF24 sniffer).` | 0x3d62e | NRF24 presence hook |
| `WiFi ch1-13 + BLE 37/38/39 in parallel` | 0x3d64a | `defaultDroneWifiChannels()`, `defaultDroneBleChannels()` |
| `[DD-STAT] phase=%c ch=%u nrf24Ch=%u  WiFi: mgmt=%lu beac=%lu vendIE=%lu  BLE: evt=%lu drain=%lu  NRF24: frames=%lu  sightings=%d` | 0x3d817 | `DroneDetectStats` |
| `[DRONE-DETECT] droneRadioTask started on Core 0` | 0x3d2f1 | detect lifecycle comment |
| `[DRONE-DETECT] NRF24 BLE-presence monitor up on Core 0` | 0x3d321 | NRF24 presence |
| `No drones detected`; `%d/%d drones`; `DRONE DETECT: heap alloc failed` | 0x3d5fc; 0x3d67c; 0x3d6a6 | status/counter semantics |
| `No drone targets`; `RID:%lu  SSID:%lu`; `[DRONE-DEAUTH] setup complete`; `cleanup complete`; `calloc failed` | 0x3d172; 0x3d12b; 0x3d21e; 0x3d0e7; 0x3d1db | deauth validation and lifecycle |
| `[DRONE-JAM] start requested`; `GFSK NOISE active, isPVariant=%d`; `CW carrier active, isPVariant=%d`; `stop complete`; `cleanup() complete`; `setup() complete` | 0x3d92d; 0x3d9ad; 0x3d9db; 0x3d90a; 0x3da5e; 0x3daa0 | `DroneJellyConfig` |
| `Drone: FOCUS / BAND / BARRAGE.`; `Drone Jelly - 2.4GHz drone` | 0x56764; 0x56652 | `DroneJellyMode` |
| `[RID-SPOOF] rsInitWifi: WiFi.mode(OFF)`; `esp_wifi_stop + deinit`; `init + APSTA + start` | 0x5939d; 0x593c4; 0x593f3 | `IRidSpoofBackend::init` / `startWifiApsta` |
| `[RID-SPOOF] radioTask: init complete, idle until START` | 0x59463 | RID lifecycle comment |
| `RID-%s` | 0x5949a | `RidSpoofConfig::wifiSsidPrefix` default `"RID"` |
| `[RID-SPOOF] rsTeardownBle (soft: stop adv, leave shared host up)`; `rsTeardownWifi`; `cleanup complete` | 0x594a1; 0x594e2; 0x59518 | stop order (BLE soft, then Wi-Fi, then cleanup) |
| `[RID-SPOOF] heap fragmented - drone cap degraded to %u of %u (module still opens)` | 0x59591 | `RidSpoofStats::degraded` fields |
| `RID SPOOF`; `RidSpoof`; `[RID-SPOOF] setup complete`; `calloc failed`; `RID Fail` | 0x595e4; 0x595ee; 0x595f7; 0x59612; 0x577d3 | RID lifecycle/status naming |

**Not evidenced:** the drone SSID prefix list, vendor-IE identifiers, Remote ID
wire format, NRF24 payload layout, deauth reason/burst/channel values, jelly
band lists/hop timing, and all hardware pins. These are `[UNKNOWN]` and
caller-supplied. Detection therefore applies caller rules only; it does not
invent fingerprints. `DroneSighting::confidence` is explicitly `[INFERRED]`.

Hardening added on top of those hooks:

- `DroneDetector` tracks de-duplicated sightings keyed by Remote ID, address,
  SSID, or NRF24 channel, and keeps `firstSeen`, `lastSeen`, `seenCount`, latest
  RSSI, plus `bestRssiDbm`/`worstRssiDbm` (`[INFERRED]` tracking fields). The
  table is bounded by `DroneDetectorConfig::maxSightings` (default 1024,
  `[INFERRED]`); new keys beyond the cap increment `dropped`.
- The BLE path accepts a caller-classified `DroneRemoteId` device or a company
  ID in `0xFFFA`. Mapping `0xFFFA` to a BLE company ID is `[INFERRED]`; callers
  can replace or clear `bleRemoteIdCompanyIds`.
- `observeWifiAp` / `observeBle` / `observeNrf24Frame` / `observeRemoteId`
  validate against the Wi-Fi, BLE, and drone bounds first. Invalid input
  increments `DroneDetectStats::dropped` and never reaches a sink.
- `DroneDeauthConfig`, `DroneJellyConfig`, and `RidSpoofConfig` are validated
  (target identity/channel/text, NRF24 channel `0..125`, payload caps, negative
  intervals) before any backend call. All three workflows expose `abort()`
  alongside `stop()`. `DroneHunter` adds `abort()`, `fault()`, and `recover()`.
- The Remote ID wire payload remains `[UNKNOWN]`; `observeRemoteId` accepts only
  caller-decoded fields and never parses raw bytes.

## 7. RF hooks (CC1101 / NRF24)

| Evidence | Offset | Where used |
| --- | --- | --- |
| `[CC1101] PA module enabled - TX_EN/RX_EN pins active` | 0x117ec | `Cc1101PinConfig`, `IRfBackend::setPaEnabled`, `DroneHunter::setPaEnabled` |
| `[CC1101] PA module disabled - standard mode` | 0x11821 | `IRfBackend::setPaEnabled(false)`, `DroneHunter::setPaEnabled(false)` |
| `[INIT] CC1101 PA module - TX_EN/RX_EN pins initialized (RX mode)` | 0x11f2a | `RfStatus::rxActive` |
| `[WARDRIVING] PA module pins restored to OUTPUT LOW` | 0x62390 | `IRfBackend::restorePaPinsLow`, `RfPaRestoreGuard`, `DroneHunter::shutdownRf` |
| `[INIT] NRF24 check: STATUS=0x%02X SETUP_AW=0x%02X` | 0x11d53 | `RfStatus::chipConnected` intent |
| `[INIT] WARNING: NRF24 not found on compiled pins!` | 0x11d8d | optional-pin failure path, `IRfBackend::present` |
| `NRF24 pins: CE=%d CSN=%d`; `[INIT] Compiled for: %s (CE=%d, CSN=%d)` | 0x11e2e; 0x11dbf | `Nrf24PinConfig` existence only |
| `Enable: Settings > CC1101 > E07 PA` | 0x57d7f | PA enablement is a caller setting |

`IRfBackend::setChannel` and `present()` are `[INFERRED]` structural hooks for
NRF24 channel tuning and presence. `restorePaPinsLow()` is the teardown action
implied by 0x62390; it never names a pin, because no pin value is in the
slices. `RfPaRestoreGuard` is an `[INFERRED]` RAII helper that calls it on
destruction, and `DroneHunter::shutdownRf()` stops RX/TX, disables PA, then
calls it. A backend that cannot perform the restore returns `Unsupported`
rather than pretending the pins are low.

No GPIO number, SPI pin, register value, or `isPVariant` value is hardcoded.
`BoardConfig` fields are `std::optional<int>` with no defaults.

## 8. Offensive guard

| Evidence | Offset | Where used |
| --- | --- | --- |
| `Offensive functions disabled` | 0x1193d | guard policy / denial reason |
| `MODE ACTIVE` | 0x11931 | armed/active state concept |
| `VALHALLA protocol engaged`; `Tap offensive tool to unlock`; `via disclaimer acceptance` | 0x1195a; 0x11974; 0x11991 | disclaimer/arming flow comments |
| `LIABILITY`, `DISCLAIMER`, `ACCEPT`, `DECLINE` | 0x119ab–0x119c7 | `GuardPolicy::requireDisclaimer`, `acceptDisclaimer` |
| `This device contains offensive security tools...`; `Unauthorized use of jamming, deauth, replay, and exploit tools violates federal law.`; `Use ONLY on systems you own or have written permission to test.` | 0x119cf–0x11acc | exact disclaimer fragments retained in comments |
| `- Lock all offensive tools` | 0x11b34 | `OffensiveGuard::lock` |
| `HOLD 3s CONFIRM`; `Tap offensive tool to unlock` | 0x11b66; 0x11974 | UI gestures, intentionally not implemented |
| `ACTIVATE SCORCHED EARTH?`, `- Wipe SD card`, `- Enter Blue Team mode` | 0x11b0c–0x11b4f | `[UNKNOWN]` destructive/mode actions, not modeled |
| `> SIGINT` (deauth/replay/exploit) | 0x11882 / 0x11a5d | offensive capability scope |

The exact disclaimer **text fragments** are present (quoted above), but the
full rendered layout, arm duration, and gesture flow are **not** established.
`Tap`/`HOLD 3s` are touch gestures and are excluded by the headless rule; the
guard is a structural enforcement point that records an acknowledgement.

## 9. Deduplication

`[WARDRIVING] seenBSSIDs alloc failed` (0x62088) confirms a seen-BSSID table
with an allocation-failure path. Wi-Fi BSSID is therefore the confirmed key.
BLE identity keys, drone RID/SSID keys, and Signet keys are `[INFERRED]` and
documented as such in `dedup.hpp`. Table capacity and TTL are `[UNKNOWN]`.

Bounded tracking supports two overflow policies: `Fail` (the evidenced
allocation-failure behavior, and the default) and `EvictOldest` (`[INFERRED]`
opt-in). Entries track first/last seen and a sighting count; RSSI last/best/
worst fields are `[INFERRED]` tracking data because the slices confirm RSSI
exists (WiGLE header 0x62128, `WiFi %ddBm ch%u` 0x3d5bc) but not how a seen
table stores it. The wardriver passes each observation's RSSI into the RSSI
overload.

The engine applies the same dedup path to Wi-Fi, BLE, and drone sightings
(`setWifiDedupPolicy`, `setBleDedupPolicy`, `setDroneDedupPolicy`), so a
repeated drone sighting updates the existing `DroneRecord` and its
`seenCount` instead of allocating a new record. Engine inputs are validated
against the Wi-Fi/BLE/drone bounds before dedup or record allocation; invalid
input increments `counters.dropped`. In-memory PCAP buffering is optionally
bounded by `WardriverSessionConfig::maxPcapFrames` (`0` = caller policy /
unbounded, `[INFERRED]`).

## 10. Explicitly not claimed

| Topic | Status |
| --- | --- |
| Manifest/JSON schema | `[INFERRED]`; no slice evidence |
| PCAP magic byte value / link type | `[INFERRED]`; `FORMAT: PCAP (IEEE 802.11)` implies DLT 105, bytes follow libpcap |
| CSV rollover trigger | `[UNKNOWN]`; `CsvRolloverPolicy` is caller policy |
| Seen-table RSSI storage | `[INFERRED]`; RSSI is evidenced, storage layout is not |
| BLE CSV schema | `[UNKNOWN]`; not emitted |
| Drone CSV schema | `[UNKNOWN]`; not emitted |
| Remote ID wire format | `[UNKNOWN]`; caller-decoded payload only |
| NRF24 frame payload format | `[UNKNOWN]`; presence only |
| `/ble_custom.db` binary layout | `[UNKNOWN]`; interface only |
| Host BLE descriptor text format | Runner-only harness (`tools/runner.cpp`); not the firmware schema |
| `HHBN` meaning/layout | `[INFERRED]` marker only; adjacent bytes observed, schema `[UNKNOWN]` |
| Drone SSID prefixes / vendor IE IDs | `[UNKNOWN]`; caller-supplied |
| GPS no-fix age threshold | `[UNKNOWN]`; `0` = unlimited |
| GPIO/SPI pin values | `[UNKNOWN]`; optional caller fields |
| Signet semantics | `[UNKNOWN]`; user terminology, generic hooks |
| Blue Team mode / Scorched Earth / SD wipe | `[UNKNOWN]`; menu labels only, not modeled |
| Disclaimer rendering, Tap / HOLD 3s gestures | Out of scope; headless guard records an acknowledgement only |
| Card Scanner as BLE | Not claimed; RFID-domain hook |
| Phantom Flood / AirTag Replay / AirTag Scream behavior | `[UNKNOWN]`; labels only, not modeled |
| WhisperPair / Airoha RACE / Lunatic Fringe / SkeletonKey / Packet Monitor | `[UNKNOWN]`; menu labels only, not modeled |
| Probe Sniffer / Auth Flood / Jam Detect behavior | `[UNKNOWN]`; menu labels only, not modeled |
| BLE jammer init retry count | `[UNKNOWN]`; `0` = backend default |
| Card reader family runtime behavior | `[UNKNOWN]`; labels only (`PN-532`, `Chameleon Ultra`, `ST25R3916`) |
| UI, TFT, touch, buttons | Out of scope; headless core only |
