# FIGlicious2 Program Manifest

Scope: every header under `src/core/`, the host runner under `tools/`, and the
tests/tooling under `test/` and `CMakeLists.txt`. Generated from the current
tree (2026-12-13). Namespace is `figlicious::core`; all core headers are
header-only C++17.

| Area | Files | Lines |
| --- | --- | --- |
| Core headers | 30 headers + umbrella | 9,817 |
| Runner | `tools/runner.cpp` | 1,146 |
| Smoke test | `test/compile_smoke.cpp` | 1,625 |
| CTest script | `test/runner_test.cmake` | 143 |
| Total | | 12,731 |

Evidence markers used throughout: **grounded** = string/offset present in the
supplied Figlicious2 v3.9.4 slices; **[INFERRED]** = structural choice;
**[UNKNOWN]** = not present in the slices.

The method tables enumerate every public type and entry point; private helpers
are named where they implement a distinct workflow (for example `stopAll`,
`requireGuard`, `keyFor`).

---

## 1. Program shape

```text
src/core/                     headless core library (header-only, platform-free)
  common/                     time, errors, logging, alerts, config, guard
  wifi/                       Wi-Fi radio boundary, types, subsystem, EAPOL
                              capture, reconnect harness
  ble/                        BLE radio boundary, types, subsystem, descriptor DB,
                              card scanner
  gps/                        GPS monitor and fix correlator
  signet/                     passive Signet workflow state machine
  drone/                      detection, RF hooks, Hunter, Deauth, Jelly, RID spoof
  dedup.hpp                   bounded observation index
  export.hpp                  CSV / PCAP / manifest encoding and sinks
  wardriver.hpp               session engine tying everything together
  figlicious.hpp              umbrella include
tools/runner.cpp              standalone CLI/daemon simulator
test/compile_smoke.cpp         core behavior smoke test
test/runner_test.cmake         end-to-end runner integration test
CMakeLists.txt                 CMake build + CTest registration
library.json                   PlatformIO manifest (srcDir=src)
```

The core has **no** display, LVGL/TFT, touch, button, LED, buzzer, or menu code.
Every hardware interaction is behind an injected interface. All offensive
operations require an `OffensiveGuard` token.

---

## 2. Build, test, and verification tools

| Tool | Command / file | What it does |
| --- | --- | --- |
| CMake configure | `cmake -S . -B build -DCMAKE_CXX_STANDARD=17` | Configures the header-only library, runner, and tests. |
| CMake build | `cmake --build build -j` | Builds `figlicious_runner` and `figlicious_core_smoke`. |
| CTest | `ctest --test-dir build --output-on-failure` | Runs `figlicious_core_smoke` and `figlicious_runner_integration`. |
| Core target | `figlicious_core` / alias `figlicious::core` | INTERFACE library, include root `src`, C++17. |
| Runner target | `figlicious_runner` | Links core + `Threads::Threads`, compiled with `-Wall -Wextra`. |
| Smoke target | `figlicious_core_smoke` | Compile + behavior assertions using fake radios. |
| PlatformIO | `library.json` | `includeDir=src`, `srcDir=src`, `gnu++17`; `tools/` and `test/` are outside the library. |
| Strict warning check | `clang++ -std=c++17 -Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -I src tools/runner.cpp` | Manual host compile, currently warning-free. |
| Sanitizers | `clang++ ... -fsanitize=address,undefined` | Manual ASan/UBSan runs of core smoke and runner. |
| Evidence offset check | Python string search against `work/hh_base.bin` | Confirms quoted strings match the supplied slice offsets. |

---

## 3. Host runner (`tools/runner.cpp`)

### 3.1 Command-line options

| Option | Argument | Behavior |
| --- | --- | --- |
| `--help` | — | Prints usage and command list. |
| `--output-dir` | `DIR` | Destination for CSV/PCAP/manifest (default `figlicious-output`). |
| `--rollover` | `ROWS` | CSV rows per file (default `1000`, must be positive). |
| `--script` | `FILE` or `-` | Read commands from a file or stdin. |
| `--sinks` | `file` or `memory` | File exporters (default) or in-memory exporters. |
| `--ble-db` | `PATH` | Load a **host text descriptor** through `IBleCustomDb`. |
| `--daemon` | — | Keep running after input EOF until SIGINT/SIGTERM/`quit`. |

### 3.2 Commands

| Command | Effect | Output record |
| --- | --- | --- |
| `status` | Session/database/RF counters snapshot. | `status` |
| `rf-status` | CC1101/NRF24 backend snapshot. | `rf` |
| `gps LAT LON 3d` | Publish a valid 3D fix. | `gps` |
| `gps LAT LON nofix` | Publish a no-fix event. | `gps` |
| `sim-wifi` | Emit one simulated AP + synthetic beacon. | `simulation` |
| `sim-ble` | Emit one generic BLE device. | `simulation` |
| `sim-ble-drone` | Emit one BLE Remote ID-class device. | `simulation` + alert |
| `sim-drone` | Emit a `SimDrone-001` SSID AP. | `simulation` + alert |
| `sim-nrf` | Emit an NRF24 presence frame. | `simulation` + alert |
| `sim-card` | Emit a card observation. | `card` |
| `arm` | Accept disclaimer + arm passive Signet. | `log` |
| `disarm` | Stop/disarm Signet. | `log` |
| `sim-signet` | Ingest a passive Signet observation (requires `arm`). | `log` / alert |
| `ble-lookup company ID` | Query the host descriptor. | `ble-lookup` |
| `ble-lookup uuid UUID` | Query the host descriptor (case-insensitive). | `ble-lookup` |
| `pa on` / `pa off` | Toggle simulated CC1101 PA flag (no TX). | `rf` |
| `restore-rf` | Run PA restore-low + stop RX/TX path. | `rf` |
| `export` | Export Wi-Fi CSV, rollover/overflow CSV, PCAP, manifest. | `manifest`, `export` |
| `quit` | End the run. | — |

### 3.3 Output record types

| `type` | Fields (representative) |
| --- | --- |
| `log` | `time`, `level`, `category`, `message` |
| `alert` | `time`, `kind`, `severity`, `subject`, `detail` |
| `gps` | `state` |
| `simulation` | `source` (`wifi`, `ble`, `ble-drone`, `drone`, `nrf24`) |
| `status` | session counters, GPS, Signet, card count, BLE DB, RF, sink mode |
| `rf` | chip, initialized, connected, PA flags, tx mode, channel, NRF24 presence |
| `ble-db` | path, loaded, company/UUID counts, source label, hint |
| `ble-lookup` | kind, key, resolved name |
| `manifest` | full manifest JSON |
| `export` | memory sink summary (files/rows/bytes/frames) |
| `card` | UID |
| `daemon` | `ready` / `stopped` |
| `error` | operation, code, detail |

Exit code is `0` only if startup, every command, and shutdown succeed. A failed
command is reported but later commands still run. Output is newline-delimited
JSON on stdout.

### 3.4 Runner-internal classes

| Class | Role |
| --- | --- |
| `Runner` | Owns clock/sinks/guard/subsystems/engine; dispatches commands. |
| `MockWifi` | `IWifiRadio`; scan/start/stop/channel succeed, offensive starts return `Unsupported`, has `emitFrame`. |
| `MockBle` | `IBleRadio`; scan/start/stop succeed, offensive starts return `Unsupported`, has `emitDevice`. |
| `MockCardReader` | `ICardReader`; init/start/stop inventory. |
| `MockSignet` | `ISignetWorkflow`; accepts start/observation/stop. |
| `MockGps` | Converts `gps` command into `GpsFix` or `GpsNoFixEvent`. |
| `HostBleDescriptorDb` | Host text loader implementing `IBleCustomDb`; rejects binary data and unknown directives. |
| `FileCsv` / `FilePcap` / `FileManifest` | File sinks. |
| `MemoryCsv` / `MemoryPcap` / `MemoryManifest` | Bounded CI sinks. |

Runner-owned safety caps: 1 MiB descriptor, 1024-byte descriptor line, 4096
entries, 256-byte names, 16 MiB memory sink, 4096 memory files.

---

## 4. Core module manifest

### 4.1 `common/result.hpp` — errors and status

| Type | Members / values |
| --- | --- |
| `ErrorCode` | `None, InvalidArgument, Unsupported, NotReady, Busy, Timeout, AllocationFailed, LowHeap, RadioFailure, GuardDenied, ExportFailed, CorruptData, NotFound, Unknown` |
| `Error` | `code`, `detail`, `ok()` |
| `Status` | `ok()`, `fail(code, detail)`, `isOk()`, `operator bool` |
| `Result<T>` | `ok(value)`, `fail(code, detail)`, `hasValue()`, `operator bool`, `value()`, `take()`, `error()` |

### 4.2 `common/types.hpp` — addresses and counters

| Type | Members |
| --- | --- |
| `MacAddress` | `bytes[6]`; `fromBytes`, `fromArray`, `parse`, `isZero`, `toString`; `==`, `!=`, `<` |
| `RadioCounters` | `attempts`, `successes`, `failures`, `dropped` |
| Aliases | `SystemTime`, `SteadyTime`, `Milliseconds`, `Seconds` |

### 4.3 `common/clock.hpp` — injectable time

| Class | Methods |
| --- | --- |
| `IClock` | `nowUtc()`, `nowMonotonic()` |
| `SystemClock` | Real system/steady clocks. |
| `ManualClock` | `setUtc`, `setMonotonic`, `advance(Milliseconds)` for tests. |

### 4.4 `common/log.hpp` — structured logging

| Type | Members |
| --- | --- |
| `LogLevel` | `Trace, Debug, Info, Warn, Error, Critical` |
| `LogCategory` | `Core, Wifi, Ble, Signet, Drone, Gps, Export, Guard, Radio, Storage` |
| `LogRecord` | `utc`, `monotonic`, `level`, `category`, `message` |
| `ILogSink` | `write(const LogRecord&)` |
| `NullLogSink`, `CallbackLogSink` | No-op / `std::function` sink. |
| `LogBus` | `addSink`, `removeSink`, `emit`, `log(clock, level, category, message)` |

### 4.5 `common/alert.hpp` — operator alerts

| Type | Members |
| --- | --- |
| `AlertSeverity` | `Info, Notice, Warning, Critical` |
| `AlertKind` | `SessionStarted, SessionStopped, GpsFixAcquired, GpsFixLost, GpsNoFix, LowHeap, WifiRadioFault, BleRadioFault, DroneDetected, DroneFault, RemoteIdSeen, TrackerFollowing, FlockDetected, OffensiveStarted, OffensiveStopped, GuardDenied, ExportFailed, StorageFault, Unknown` |
| `Alert` | `at`, `kind`, `severity`, `subject`, `detail` |
| `IAlertSink` | `publish(const Alert&)` |
| `NullAlertSink`, `CallbackAlertSink` | No-op / callback sink. |
| `AlertBus` | `addSink`, `removeSink`, `publish` |

### 4.6 `common/config.hpp` — caller-supplied hardware configuration

Every pin is `std::optional<int>` with **no default**, because the slices do not
contain wiring.

| Struct | Fields |
| --- | --- |
| `PathConfig` | `wardrivingDir`, `bleCustomDbPath`, `predatorLootDir`, `raceLootDir` |
| `MemoryLimits` | `maxObservations`, `maxDedupEntries`, `maxGpsHistory` |
| `RadioInitPolicy` | `maxInitAttempts` (3, grounded), `retryDelay` |
| `Nrf24PinConfig` | `ce`, `csn`, `sck`, `miso`, `mosi` |
| `Cc1101PinConfig` | `txEn`, `rxEn`, `sck`, `miso`, `mosi`, `csn` |
| `GpsPinConfig` | `rxPin`, `txPin`, `baud` |
| `BoardConfig` | `nrf24`, `cc1101`, `gps` |
| `CoreConfig` | `paths`, `limits`, `radioInit`, `board` |

### 4.7 `common/guard.hpp` — offensive-operation guard

| Type | Members |
| --- | --- |
| `OffensiveCapability` | `WifiDeauth, WifiBeaconSpam, WifiAuthFlood, BleJammer, BleSpoofer, BleBeaconSpam, BlePredator, DroneDeauth, DroneJelly, DroneRidSpoof, Nrf24Tx, Cc1101Tx, SignetWorkflow` |
| `GuardState` | `Disabled, DisclaimerRequired, Armed, Active, Expired, Locked` |
| `GuardPolicy` | `requireDisclaimer` (true), `armDuration` (0 = unlimited), `lockAfterSession` |
| `GuardToken` | `value`, `capability`, `issuedAt`, `expiresAt`, `valid` |
| `GuardDecision` | `allowed`, `reason`, `detail` |
| `OffensiveGuard` | `acceptDisclaimer`, `arm`, `authorize`, `disarm`, `lock`, `reset`, `state`, `disclaimerAccepted` |

Enforcement: token must be valid, match the capability, come from the current
arm, and be unexpired. Denials emit `GuardDenied` alerts and logs.

### 4.8 `common/version.hpp`

`kFigliciousCoreVersion = "0.1.0"`.

### 4.9 `dedup.hpp` — repeated-observation index

| Type | Members |
| --- | --- |
| `DedupDisposition` | `New, Duplicate, Updated` |
| `DedupOverflowPolicy` | `Fail` (default), `EvictOldest` |
| `DedupEntry` | `firstSeen`, `lastSeen`, `count`, last/best/worst RSSI |
| `DedupResult` | `disposition`, `entry`, optional `evictedKey` |
| `DedupPolicy` | `capacity` (0 = unbounded caller policy), `ttl` (0 = no expiry), `refreshOnDuplicate`, `overflowPolicy` |
| `IDedupIndex` | `observe(key, at)`, `contains`, `size`, `clear` |
| `InMemoryDedupIndex` | Implements the interface; `eraseExpired`, `evictions`, `policy` |
| Key helpers | `wifiBssidKey`, `bleAddressKey`, `bleIdentityKey`, `droneRemoteIdKey`, `droneSsidKey` |

### 4.10 `wifi/wifi_types.hpp` — Wi-Fi data model and validation

Bounds: SSID 32 bytes, channels 1–14, frame 4096 bytes, 64-channel lists,
256 beacon entries, 256 deauth targets, burst 65535, preset name 64 bytes.

| Type | Members |
| --- | --- |
| `WifiFrameKind` | `Unknown, Management, Control, Data, Extension` |
| `WifiAuthMode` | `Unknown, Open, Wep, Wpa, Wpa2, Wpa3, Enterprise` |
| `WifiFrame` | `kind`, `channel`, `rssiDbm`, `at`, `data` |
| `WifiTxEvent` | `sequence`, `length`, `address`, `channel`, `at` |
| `WifiApObservation` | `bssid`, `ssid`, `authMode`, `channel`, `frequencyMhz`, `rssiDbm`, `firstSeen`, `lastSeen`, `hidden`, `typeTag`, `vendorIe` |
| `WifiStationObservation` | `station`, `bssid`, `channel`, `rssiDbm`, `firstSeen`, `lastSeen` |
| `WifiProbeObservation` | `transmitter`, `ssid`, `channel`, `rssiDbm`, `at`, `informationElements` |
| `WifiDeauthEvent` | `bssid`, `station`, `reasonCode`, `channel`, `at` |

Validators: `isValidWifiChannel`, `isValidObservedChannel`, `isValidSsid`,
`isUsableWifiAddress`, `validateWifiChannel`, `validateWifiChannelList`, and
`Status` validators for AP/station/probe/deauth/frame/TX.

### 4.11 `wifi/wifi_radio.hpp` — Wi-Fi hardware boundary

| Type | Members |
| --- | --- |
| Callbacks | `WifiFrameCallback`, `WifiTxCallback` |
| `WifiScanRequest` | `channels`, `perChannelDwell`, `passive`, `includeHidden` |
| `WifiStationScanConfig` | `channels`, `perChannelDwell`, `managementAndData` |
| `BeaconSpamEntry` | `ssid`, `bssid` |
| `BeaconSpamConfig` | `entries`, `channels`, `interval`, `nukeMode`, `maxInitAttempts` |
| `WifiDeauthTarget` | `bssid`, `station`, `channel` |
| `WifiDeauthConfig` | `targets`, `burst`, `interval`, `reasonCode`, `presetName`, `maxInitAttempts` |
| `WifiRadioStatus` | `initialized`, `monitorMode`, `channel`, `freeHeap` |
| `IWifiRadio` | `init`, `start`, `stop`, `setChannel`, `startScan`, `stopScan`, `startStationScan`, `stopStationScan`, `startBeaconSpam`, `stopBeaconSpam`, `startDeauth`, `stopDeauth`, `setFrameCallback`, `setTxCallback`, `status` |

### 4.12 `wifi/wifi_subsystem.hpp` — orchestration and validation

| Type | Members |
| --- | --- |
| `WifiMode` | `Idle, Scanner, StationScanner, BeaconSpammer, Deauther, Guardian, Fault` |
| Stats structs | `WifiScannerStats`, `WifiStationStats`, `WifiProbeStats`, `WifiFrameStats`, `WifiBeaconSpamStats`, `WifiDeauthStats`, `WifiGuardianStats` |
| `WifiSubsystemStatus` | mode, started, error, counters, radio status |
| `GuardianEventKind` | `ApSeen, StationSeen, ProbeSeen, DeauthSeen, FrameSeen` |
| `GuardianEvent` | `kind`, AP/station/probe/deauth/frame context |
| Sinks | AP, station, probe, frame, TX, guardian |
| `WifiSubsystem` | `set*Sink`, `start`, `stop`, `recover`, `startScanner`, `stopScanner`, `startStationScanner`, `stopStationScanner`, `startBeaconSpam`, `stopBeaconSpam`, `startDeauther`, `stopDeauther`, `startGuardian`, `stopGuardian`, `onAp`, `onStation`, `onProbe`, `onDeauth`, `onFrame`, `onTx`, `mode`, `started`, `status`, validators |

Internal workflows: `readyForMode`, `requireGuard`, `stopAll`, `fault`, `fail`,
`installCallbacks`, `clearCallbacks`, `publishAlert`, `publishOffensive`.

### 4.13 `wifi/wifi_eapol.hpp` — passive EAPOL capture and PMKID extraction

[INFERRED] from the public IEEE 802.11/802.1X layouts. The slices contain only
`"[EAPOL] PCAP saved: %s"` (0x3dc35); no parser, extractor, or hash format.

| Type | Members |
| --- | --- |
| `EapolMessage` | `Unknown, M1, M2, M3, M4, Group1, Group2` |
| `EapolKeyFrame` | version, descriptorType, keyInfo, keyLength, replayCounter, nonce, mic, optional pmkid, message, flags, keyData |
| `EapolHandshakeRecord` | bssid, station, received[4], frames[4], optional AP/station nonce, optional pmkid, first/last seen; `messageCount`, `hasPair`, `complete` |
| `EapolCaptureStats` | frames, eapol, handshakes, completed, pmkids, dropped, malformed |
| `EapolCapture` | `onFrame`, `onPayload`, `setHandshakeSink`, `setPmkidSink`, `handshakes`, `stats`, `reset` |
| Helpers | `parseEapolKey`, `classifyEapolMessage`, `findPmkidKde`, `locateEapolInDataFrame`, `formatPmkidLine` |

Bounds: 64 tracked peers, 1024-byte key data, RSN key descriptor only.
Passive: no transmit path.

### 4.14 `wifi/wifi_reconnect.hpp` — station link and reconnect harness

[INFERRED] contract and state machine. No station-connect or reconnect-test
logs exist in the slices.

| Type | Members |
| --- | --- |
| `WifiLinkState` | `Idle, Connecting, Connected, Disconnected, Failed, Fault` |
| `WifiConnectRequest` | `ssid`, `passphrase` (never logged), optional `bssid`, optional `channel` |
| `WifiLinkInfo` | `bssid`, `station`, `ssid`, `channel`, `rssiDbm`, `connectedAt` |
| `WifiLinkEvent` | `kind`, `link`, `status`, `at` |
| `IWifiStationLink` | `connect`, `disconnect`, `state`, `link`, `setEventCallback` |
| `ReconnectTestConfig` | `request`, `cycles`, `maxAttemptsPerCycle`, `connectTimeout`, `retryDelay`, `holdTime`, `forceDrop` |
| `ReconnectStats` | attempts, connects, connectFailures, timeouts, disconnects, cycles started/completed/failed, totalConnected |
| `ReconnectTester` | `start`, `stop`, `onEvent`, `tick`, `running`, `phase`, `status` |
| `SimulatedWifiStationLink` | Plan-driven host backend; `simulateDrop` |

Bounds: 1000 cycles, 100 attempts per cycle, 64-byte passphrase, delays at
most 24 hours.

### 4.15 `ble/ble_types.hpp` — BLE data model

Bounds: name 248 bytes, adv data 1650, service UUIDs 32, UUID string 64,
stable identity 128, company IDs 64, jammer channels 64, hops 65535, jammer
channel ≤ 125.

| Type | Members |
| --- | --- |
| `BleAddressType` | `Unknown, Public, Random` |
| `BleDeviceClass` | `Unknown, AirTag, FindMy, Tile, Chipolo, GoogleFindMy, Flock, DroneRemoteId, Wearable, AudioWearable, AirPods, Beacon` |
| `BleObservation` | address/type, name, RSSI, tx power, connectable, service UUIDs, company IDs, manufacturer/adv data, device class, stable identity, first/last seen, seen count |
| `BleTxEvent` | `sequence`, `length`, `address`, `at` |
| `BleScanRequest` | `duration`, `active`, `filterDuplicates` |
| `BleScanStats` | `scans`, `devicesSeen`, `duplicates`, `dropped` |

Validators: `isUsableBleAddress`, `isValidBleName`, `isValidBleAdvData`,
`validateBleObservation`, `validateBleScanRequest`.

### 4.16 `ble/ble_radio.hpp` — BLE hardware boundary

| Type | Members |
| --- | --- |
| `BleBeaconConfig` | `modeName`, `modeId`, `payload`, `interval`, `txPowerDbm`, `address`, `connectable` |
| `BleSpooferConfig` | mode name/id, payload, interval, tx power, address |
| `BlePredatorConfig` | `passiveScan`, `gattDump`, `connectableAdvertising`, `lootDir` |
| `BleJammerBand` | `Ble, BleAdv, Bluetooth, All` |
| `BleJammerConfig` | `band`, `channels`, `dwellUs`, `hops`, `cwCarrier`, `maxInitAttempts` |
| `BleRadioStatus` | `initialized`, `hostUp`, `maxTxPowerSet`, `freeHeap` |
| `IBleRadio` | `init`, `start`, `stop`, `startScan`, `stopScan`, beacon/spoofer/predator/jammer start/stop, `setDeviceCallback`, `setTxCallback`, `status` |

### 4.17 `ble/ble_subsystem.hpp` — orchestration and validation

| Type | Members |
| --- | --- |
| `BleMode` | `Idle, Scanner, TrackerScan, Beacon, Spoofer, Predator, Jammer, Fault` |
| Stats | `BleBeaconStats`, `BleSpooferStats`, `BlePredatorStats`, `BleJammerStats`, `BleAdvStats` |
| `BleSubsystemStatus` | mode, started, error, database info, radio status, stats |
| `BleSubsystem` | `setDeviceSink`, `setTxSink`, `start`, `stop`, `recover`, `startScan`, `stopScan`, `startTrackerScan`, `stopTrackerScan`, `startBeacon`, `stopBeacon`, `startSpoofer`, `stopSpoofer`, `startPredator`, `stopPredator`, `startJammer`, `stopJammer`, `onDevice`, `onAdvertisement`, `onTx`, `database`, `mode`, `started`, `status`, validators |

Every offensive start takes `(config, const GuardToken&)` and is guard-gated.

### 4.18 `ble/ble_custom_db.hpp` — descriptor boundary

| Type | Members |
| --- | --- |
| `kBleDbMarker` | `"HHBN"` — semantics **[INFERRED]**, binary layout **[UNKNOWN]** |
| `BleCustomDbInfo` | `path`, `embeddedAvailable`, `customLoaded`, `companyCount`, `uuidCount`, `sourceLabel`, `hasEntries()` |
| `validateBleDbPath` | Rejects empty/oversized paths. |
| `IBleCustomDb` | `loadEmbedded`, `load(path)`, `lookupCompany(id, name)`, `lookupUuid(uuid, name)`, `info`, `clear` |
| `EmptyBleCustomDb` | Reference implementation that reports unsupported. |

### 4.19 `ble/card_scanner.hpp` — RFID/NFC inventory

Bounds: UID 64 bytes, raw 256, key 64, 256 crackable keys.

| Type | Members |
| --- | --- |
| `CardTechnology` | `Unknown, Hf, Lf, Nfc, Ntag, Rfid` |
| `CardReaderFamily` | `Unknown, Pn532, ChameleonUltra, St25r3916` |
| `CardObservation` | `uid`, `technology`, `raw`, `writable`, `slot`, `at` |
| `CardKeyRecord` | `uid`, `block`, `key` |
| `CardScanConfig` | `scanHf`, `scanLf` |
| `CardReaderStatus` | `initialized`, `inventorying`, `family` |
| `ICardReader` | `init`, `startInventory`, `stopInventory`, `status` |
| `CardScanner` | `setSink`, `start`, `stop`, `onCard`, `onCrackableKey`, `active`, `cardsSeen`, `droppedCards`, `droppedKeys`, `crackableKeys`, `lastError` |

`cardReaderFamilyName` maps families to labels. Reader protocols are
**[UNKNOWN]**.

### 4.20 `gps/gps.hpp` — fixes, no-fix, correlation

| Type | Members |
| --- | --- |
| `GpsFixType` | `None, TwoD, ThreeD, Unknown` |
| `GpsNoFixReason` | `NoData, NoNmea, WaitingForSatellites, InvalidFix, NoReceiver, Disabled, Unknown` |
| `GpsState` | `Disabled, Searching, NoFix, TwoD, ThreeD, Unknown` |
| `GpsQuality` / `GpsStats` | `chars`, `fixes`, `failures`, `satellites`, `valid`, `hdop` |
| `GpsFix` | coordinates, altitude, accuracy, type, quality, UTC/monotonic, `valid`; `hasCoordinates()`, `ageAt()` |
| `GpsNoFixEvent` | `reason`, `at`, `detail` |
| `GpsStatus` | state, stats, last fix, last no-fix reason, last update |
| `GpsMonitor` | `onFix`, `onNoFix`, `onChars`, `lastFix`, `state`, `status`, `reset` |
| `NoFixPolicy` | `RecordWithoutFix`, `DropObservation`, `UseLastKnownFix` |
| `FixPolicy` | `noFixPolicy`, `maxFixAge`, `maxLastKnownAge`, `maxHistory` |
| `FixStatus` | `Exact, LastKnown, NoFix, Dropped` |
| `FixAttachment` | `status`, `fix`, `age` |
| `FixCorrelator` | `onFix`, `onNoFix`, `setPolicy`, `policy`, `correlate`, `fixCount`, `lastValidFix`, `lastNoFix`, `reset` |

Coordinate validation requires finite values, latitude ±90, longitude ±180.

### 4.21 `signet/signet.hpp` — passive workflow state machine

Bounds: text 256 bytes, payload 4096 bytes.

| Type | Members |
| --- | --- |
| `SignetState` | `Idle, Armed, Running, Paused, Fault` |
| `SignetHookPoint` | `BeforeArm, AfterArm, BeforeStart, AfterStart, Observation, BeforePause, AfterPause, BeforeResume, AfterResume, BeforeStop, AfterStop, Fault, Recovery` |
| `SignetObservation` | `signatureId`, `label`, `confidence`, `source`, `observedAt`, `payload` |
| `SignetHookEvent` | `point`, `at`, optional observation |
| `SignetConfig` | `workflowId`, `passiveOnly`, `requiresGuard` |
| `SignetStatus` | state, workflow ID, observations, dropped, last error |
| `ISignetWorkflow` | `onStart`, `onObservation`, `onStop`; optional `onArm`, `onPause`, `onResume` |
| `SignetSubsystem` | `setHookSink`, `setObservationSink`, `arm`, `disarm`, `start`, `start(config, token)`, `stop`, `abort`, `pause`, `resume`, `fault`, `recover`, `ingest`, `state`, `dropped`, `status` |

`start()` requires `Armed`; `abort()` is forced teardown; `fault()`/`recover()`
are explicit. The whole state machine is **[INFERRED]** structural safety; no
Signet symbol exists in the slices.

### 4.22 `drone/drone_types.hpp` — detection data model

Bounds: text 256, raw 2048, Wi-Fi channel ≤ 14, BLE channel ≤ 39, NRF24 ≤ 125,
1024 sightings, 256 targets, burst 65535, 64-channel lists.

| Type | Members |
| --- | --- |
| `DroneDetectionSource` | `Unknown, WifiRemoteId, BleRemoteId, Nrf24Presence, SsidPrefixMatch, VendorIe` |
| `DroneJellyMode` | `Focus, Band, Barrage` |
| `DroneSighting` | source, remote ID, SSID, address/label, RSSI, channels, first/last seen, seen count, best/worst RSSI, confidence, raw |
| `DroneDetectStats` | Wi-Fi mgmt/beacons/vendor IE, BLE events/drain, NRF24 frames, sightings, dropped, Remote ID signals |
| `DroneDetectorConfig` | SSID prefix matching, vendor IE prefixes, BLE RID class/UUID/company matching, NRF24 presence, channel lists, NRF24 channel, `maxSightings` |
| `Nrf24Frame` | `channel`, `rssiDbm`, `at`, `payload` |
| `DroneRidPayload` | UAS ID, category, position/altitude/speed/heading, operator position, raw hex, decoded |

Helpers: `defaultDroneWifiChannels`, `defaultDroneBleChannels`,
`isValidDroneWifiChannel`, `isValidDroneBleChannel`, `isValidDroneWifiTxChannel`,
`isValidNrf24Channel`, and validators for sighting/frame/RID/config.

### 4.23 `drone/rf_hooks.hpp` — RF backend and PA safety

| Type | Members |
| --- | --- |
| `RfChip` | `Unknown, Nrf24, Cc1101` |
| `RfTxMode` | `Off, GfskNoise, CwCarrier` |
| `RfStatus` | chip, initialized/connected, P-variant, PA, RX/TX, tx mode, channel, PA pins restored |
| `IRfBackend` | `init`, `startRx`, `stopRx`, `setChannel`, `restorePaPinsLow`, `present`, `startGfskNoise`, `startCwCarrier`, `stopTx`, `setPaEnabled`, `status` |
| `SimulatedRfBackend` | State-only reference implementation. |
| `RfPaRestoreGuard` | RAII `restore()` to force PA pins low on scope exit. |

### 4.24 `drone/drone_detect.hpp` — detection engine

`DroneDetector`: `setConfig`, `config`, `setSightingSink`,
`setSightingUpdateSink`, `start`, `stop`, `running`, `lastError`,
`observeWifiAp`, `observeBle`, `observeNrf24Frame`, `observeRemoteId`,
`onBleDrain`, `stats`, `sightings`, `clear`.

Internal: `baseSighting`, `matchesSsid`, `matchesVendorIe`, `record`, `keyFor`,
`toLower`, `hexToBytes`, `logLine`. Detection keys: Remote ID, BSSID/SSID,
BLE identity/address, NRF24 channel. Overflow drops new sightings.

### 4.25 `drone/drone_deauth.hpp` — gated drone deauth

| Type | Members |
| --- | --- |
| `DroneDeauthTarget` | `bssid`, `ssid`, `remoteId`, `channel` |
| `DroneDeauthConfig` | targets, burst, interval, reason code, SSID-prefix matching, preset name |
| `DroneDeauthStats` | sent, failed, restarts, setups, cleanups |
| `DroneDeauthStatus` | setUp, active, stats |
| `IDroneDeauthBackend` | `setup`, `start`, `stop`, `cleanup`, `status` |
| `SimulatedDroneDeauthBackend` | State-only backend. |
| `DroneDeauther` | `start(config, token)`, `stop`, `abort`, `active`, `status`, `onFrameSent`, `onFrameFailed`, `onRestart` |

Config validation runs before the guard/backend. Requires
`OffensiveCapability::DroneDeauth`.

### 4.26 `drone/drone_jelly.hpp` — gated drone jammer

| Type | Members |
| --- | --- |
| `DroneJellyConfig` | mode, focus channel, band channels, GFSK/CW flags, dwell, hops, NRF24 channel, PA use |
| `DroneJellyStats` / `DroneJellyStatus` | start/stop/setup/cleanup counts, active modes, P-variant |
| `IDroneJellyBackend` | `setup`, `startGfskNoise`, `startCwCarrier`, `stop`, `cleanup`, `status` |
| `SimulatedDroneJellyBackend` | State-only backend. |
| `DroneJelly` | `start(config, token)`, `stop`, `abort`, `active`, `status` |

Requires `OffensiveCapability::DroneJelly`.

### 4.27 `drone/drone_rid.hpp` — gated RID spoof

| Type | Members |
| --- | --- |
| `RidSpoofConfig` | Wi-Fi/BLE flags, SSID prefix, BSSID, channel, BLE name/payload, RID payload, interval, STA link |
| `RidSpoofStats` / `RidSpoofStatus` | starts/stops/teardowns/cleanups, degraded caps, prepared/active flags |
| `IRidSpoofBackend` | `init`, `startWifiApsta`, `startBleAdv`, `stopBleAdv`, `stopWifi`, `cleanup`, `status` |
| `SimulatedRidSpoofBackend` | State-only backend. |
| `DroneRidSpoofer` | `start(config, token)`, `stop`, `abort`, `active`, `status` |

Requires `OffensiveCapability::DroneRidSpoof`. Fault alerts use
`AlertKind::DroneFault`.

### 4.28 `drone/drone_hunter.hpp` — mutually exclusive drone modes

| Type | Members |
| --- | --- |
| `DroneHunterMode` | `Idle, Detect, Deauth, Jelly, RidSpoof, Fault` |
| `DroneHunterStatus` | mode, detect/deauth/jelly/RID stats, RF status, optional error |
| `DroneHunter` | `setBoardConfig`, `setPaEnabled`, `rfStatus`, `nrf24Present`, `shutdownRf`, `detector`, `sightings`, `deauther`, `jelly`, `ridSpoofer`, `setSightingSink`, `setSightingUpdateSink`, `mode`, `startDetect`, `stopDetect`, `startDeauth`, `stopDeauth`, `startJelly`, `stopJelly`, `startRidSpoof`, `stopRidSpoof`, `stop`, `abort`, `fault`, `recover`, `observeWifiAp`, `observeBle`, `observeNrf24Frame`, `onBleDrain`, `observeRemoteId`, `status` |

Only one mode can run at a time; `requireIdle` rejects overlaps. RF init failure
degrades detection instead of aborting it. `abort()`/`stop()` restore PA low.

### 4.29 `export.hpp` — CSV, PCAP, manifest

| Type | Members |
| --- | --- |
| CSV | `kWigleCsvHeader`, `csvField`, `wigleCsvRow`, `WifiCsvRecord` |
| Time | `utcTm`, `formatUtcIso8601` |
| `ExportFormat` | `CsvWigle, PcapIeee80211, Manifest` |
| `ExportArtifact` | format, path, records, bytes, status |
| `ExportReport` | artifacts, `ok()` |
| `PcapFrame` | timestamp, channel, RSSI, data, original length |
| `PcapLinkType` | `Ieee80211, Ieee80211Radiotap` |
| PCAP helpers | `encodePcapGlobalHeader`, `makePcapPacketHeader`, `encodePcapPacketHeader`, `makePcapRecord` |
| `ICsvSink` | `begin(path, header)`, `writeRow`, `end` |
| `IPcapSink` | `begin(path)`, `writeFrame`, `end` |
| `Manifest` | schema version, session ID, start/stop, duration, versions, counts, GPS stats, artifacts, notes |
| `IManifestSink` | `write(path, manifest)` |
| Filename helpers | `makeWardriveCsvPath`, `makeSequenceCsvPath`, `makeOverflowCsvPath`, `makePcapPath`, `parentDirectory` |
| `CsvRolloverPolicy` | `maxRowsPerFile`, `overflowPath`, `sequenceStart`, `sequencePrefix` |
| `ExportCoordinator` | `exportWifiCsv`, `exportWifiCsvRolling`, `exportPcap`, `exportManifest` |

Manifest schema and rollover trigger are **[INFERRED]**; no manifest/CSV
schema beyond the WiGLE-style header exists in the slices.

### 4.30 `wardriver.hpp` — session engine

| Type | Members |
| --- | --- |
| `SessionState` | `Idle, Running, Stopped, Fault` |
| `WardriverSessionConfig` | `sessionId`, `outputDir`, `csvPrefix`, `pcapStem`, `recordBle`, `recordDrones`, `recordPcap`, `maxPcapFrames` |
| `WifiRecord` / `BleRecord` / `DroneRecord` | observation/device/sighting + `FixAttachment` + `seenCount` |
| `SessionCounters` | Wi-Fi APs/duplicates, BLE devices/duplicates, drones, no-fix records/drops, dropped, PCAP frames |
| `WardriverStatus` | state, config, counters, GPS status, start/stop, last error |
| `WardriverEngine` | `setWifiSubsystem`, `setBleSubsystem`, `setSignetSubsystem`, `setDroneHunter`, `setExportCoordinator`, `setFixPolicy`, `fixPolicy`, `setWifiDedupPolicy`, `setBleDedupPolicy`, `setDroneDedupPolicy`, `start`, `stop`, `running`, `state`, `onGpsFix`, `onGpsNoFix`, `onGpsChars`, `onWifiAp`, `onWifiStation`, `onWifiProbe`, `onBleDevice`, `onDroneSighting`, `onPcapFrame`, `exportCsv`, `exportCsvRolling`, `exportPcap`, `exportManifest`, `defaultCsvPath`, `defaultOverflowCsvPath`, `defaultPcapPath`, `buildManifest`, `wifiRecords`, `bleRecords`, `droneRecords`, `pcapFrames`, `counters`, `gps`, `correlator`, `status` |

Behavior: dedups Wi-Fi/BLE/drone records, correlates fixes, drops or annotates
no-fix observations per policy, caps PCAP frames when configured, forwards
observations to configured subsystems exactly once (re-entrancy guard), and
records export artifacts for the manifest. `maxPcapFrames` is an **[INFERRED]**
caller policy (`0` = unbounded).

Key helpers: `ForwardingScope`, `bleKeyFor`, `droneKeyFor`, `dropWifiRecord`,
`dropBleRecord`, `dropDroneRecord`, `wifiCsvRows`, `recordArtifact`,
`defaultSessionId`, `fail`, `publishAlert`, `logLine`.

### 4.31 `figlicious.hpp`

Umbrella header including every module above.

---

## 5. Capability / skill matrix

| Capability | Entry points | Status |
| --- | --- | --- |
| Session lifecycle | `WardriverEngine::start/stop/status` | Implemented, grounded. |
| Wi-Fi AP wardriving | `onWifiAp`, CSV export | Implemented; BSSID dedup grounded. |
| Wi-Fi station/probe/frame capture | `onWifiStation/onWifiProbe/onPcapFrame` | Implemented. |
| Wi-Fi scanner / station scanner / guardian | `WifiSubsystem::start*` | Implemented; radio calls delegated. |
| Wi-Fi beacon spam / deauth | `WifiSubsystem::startBeaconSpam/startDeauther` | Guard-gated; backend-driven. |
| EAPOL/PMKID capture | `EapolCapture`, `parseEapolKey` | [INFERRED] passive parser; slices log only the PCAP save. |
| Station reconnect testing | `ReconnectTester`, `IWifiStationLink` | [INFERRED] harness; backend-driven. |
| BLE scan / tracker scan | `BleSubsystem::startScan/startTrackerScan` | Implemented. |
| BLE beacon/spoofer/predator/jammer | `BleSubsystem::start*` | Guard-gated; backend-driven. |
| BLE descriptor lookup | `IBleCustomDb`, `ble-lookup` | Host text harness; binary schema [UNKNOWN]. |
| Card inventory | `CardScanner` | Implemented; reader protocol [UNKNOWN]. |
| GPS monitoring and no-fix policy | `GpsMonitor`, `FixCorrelator` | Implemented. |
| Passive Signet workflow | `SignetSubsystem` | [INFERRED] state machine, mock backend. |
| Drone detection (SSID, vendor IE, BLE RID, NRF24) | `DroneDetector`, `DroneHunter::startDetect` | Implemented; identifier values caller-supplied. |
| Drone deauth | `DroneDeauther` | Guard-gated, simulated backend only. |
| Drone jelly | `DroneJelly` | Guard-gated, simulated backend only. |
| RID spoof | `DroneRidSpoofer` | Guard-gated, simulated backend only. |
| CC1101 PA control/restore | `IRfBackend`, `RfPaRestoreGuard`, `DroneHunter::setPaEnabled/shutdownRf` | Implemented boundary. |
| CSV/overflow/PCAP/manifest export | `ExportCoordinator`, `WardriverEngine::export*` | Implemented; schemas [INFERRED]. |
| Offensive authorization | `OffensiveGuard` | Token-scoped, disclaimer-gated. |

---

## 6. Test manifest

### `test/compile_smoke.cpp`

Uses fake Wi-Fi/BLE/GPS/export backends and asserts:

- `MacAddress` parsing/formatting and invalid input.
- `Status`/`Result` behavior.
- Guard arm/authorize/deny/lock flow.
- Dedup new/duplicate/updated, overflow `Fail` and `EvictOldest`.
- GPS valid/invalid/no-fix correlation and policies.
- Wi-Fi/BLE validation and subsystem transitions (including guard-gated
  offensive paths).
- EAPOL-Key parsing/classification, PMKID KDE extraction, handshake
  correlation and replay reset, hc22000 PMKID formatting.
- Reconnect retry/backoff, forced-drop cycles, connect timeout, external
  drop, and config validation.
- Drone detection by SSID, vendor IE, BLE Remote ID, NRF24; bounds/overflow.
- Drone Deauth/Jelly/RID guard and validation behavior.
- Signet state transitions and guarded start.
- Card validation/scanner behavior.
- Export CSV header/rows, PCAP bytes, manifest contents, rollover/overflow.
- Engine dedup, no-fix drop/record, PCAP cap, session counters.

### `test/runner_test.cmake`

Runs the real runner and checks:

- Scripted commands, status counts, GPS/no-fix CSV correlation.
- Alerts, card output, Signet running state.
- CSV header, rollover file `wardrive001.csv`, overflow file.
- PCAP global header and frame count/size.
- Manifest output and artifact list.
- Command-error exit propagation and export write failure.
- Memory sinks produce `sink:"memory"` without writing files.
- Host BLE descriptor load and `ble-lookup` for company and UUID.
- BLE Remote ID sighting increments `ble`/`drones` and emits `ble-rid`.
- RF status and PA restore-low flag.
- Daemon `ready`/`stopped` lifecycle with `quit`.

---

## 7. Remaining `[UNKNOWN]` items

| Item | Why it is unknown |
| --- | --- |
| GPS pins, baud, NMEA/UBX parsing, receiver timing | Slice logs existence only. |
| EAPOL/PMKID handling and hc22000 output | Slices log only an EAPOL PCAP save; layouts come from public standards. |
| Station connect/reconnect policy | No connect or reconnect workflow exists in the slices. |
| ESP32 Wi-Fi/BLE driver callbacks, scan dwell, region behavior | Firmware-specific. |
| NRF24/CC1101 pin mapping, chip detection, P-variant, PA timing | Values absent from slices. |
| `/ble_custom.db` binary layout and embedded DB | Host text descriptor only. |
| Card reader protocols (PN532, Chameleon Ultra, ST25R3916) | Not described in slices. |
| Signet semantics and real scan behavior | No Signet symbol/behavior in slices. |
| Drone SSID prefixes, vendor-IE IDs, Remote ID wire schema, NRF24 payloads | Caller-supplied; not evidenced. |
| Manifest schema, rollover trigger, BLE/drone CSV schemas | No format in slices; [INFERRED]/[UNKNOWN]. |
| Destructive menu actions (SD wipe, Blue Team mode) | Present as text only; not modeled. |

See `EVIDENCE.md` for the per-feature slice matrix and `README.md` for usage
notes and the hardware-integration contract.
