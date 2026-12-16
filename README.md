# FIGlicious2

A platform-independent, **UI-free** C++17 core and an ESP-IDF CYD application for the features observed in the
supplied Figlicious2 v3.9.4 radare2 slices. It contains no display, LVGL/TFT,
touch, or physical-button code. State, counters, alerts, and logs are exposed as
plain structs/enums and injected callback sinks.

The production firmware compiles the same core into a FreeRTOS application and supplies ESP-IDF passive Wi-Fi and BLE adapters. It records actual observations, keeps bounded deduplication tables, offers an SD CSV export, persists scanner settings and XPT2046 calibration in NVS, and shows live state on the CYD display. The host runner remains simulated. [Firmware status and physical verification checklist](firmware/README.md) and the [implementation matrix](firmware/ARCHITECTURE_MATRIX.md) separate compiled functionality from features that still need hardware testing.

```text
src/core/
  common/    types, result, clock, log, alert, guard, config, version
  gps/       GPS model, statistics, fix correlation and no-fix policy
  wifi/      Wi-Fi observation types, radio contract, subsystem state machine
  ble/       BLE observation types, radio contract, custom-DB contract,
             subsystem state machine, RFID card hook
  signet/    headless Signet workflow hooks
  drone/     drone types, RF hooks, detect, RID spoof, deauth, jelly, hunter
  dedup.hpp  deduplication index and key helpers
  export.hpp WiGLE-style CSV, PCAP and manifest export contracts
  wardriver.hpp  session engine (GPS correlation, dedup, records, export)
  figlicious.hpp umbrella header
```

## Headless contract

Every hardware-facing concern is an interface that the integrator implements:

| Interface | Responsibility |
| --- | --- |
| `IWifiRadio` | scan, station scan, beacon spam, deauth |
| `IWifiStationLink` | station connect/disconnect for reconnect testing |
| `IBleRadio` | scan, beacon, spoofer, predator, jammer |
| `IBleCustomDb` | `/ble_custom.db` and embedded DB lookups |
| `ICardReader` | HF/LF card inventory hook; reports `CardReaderFamily` (`PN-532`, `Chameleon Ultra`, `ST25R3916`) |
| `IRfBackend` | CC1101 / NRF24 receive and TX modes |
| `IRidSpoofBackend` | RID spoof APSTA + BLE advertising lifecycle |
| `IDroneDeauthBackend` | drone deauth setup/start/stop/cleanup |
| `IDroneJellyBackend` | GFSK noise / CW carrier lifecycle |
| `ISignetWorkflow` | caller-defined Signet workflow |
| `IClock` / `ILogSink` / `IAlertSink` | time, structured logs, alerts |
| `ICsvSink` / `IPcapSink` / `IManifestSink` | export destinations |

The core ships small `Simulated*` reference backends for host tests only. They
perform no radio I/O and report only the state they were given.

## Host runner

The standalone CMake target `figlicious_runner` is a passive, simulated
command-line harness; it does not talk to hardware or transmit. It is outside
`src/` and is not included in the PlatformIO library build. File sinks are the
default; `--sinks memory` keeps CSV/PCAP/manifest data in memory for CI.
`--daemon` keeps the process alive after input EOF until SIGINT, SIGTERM, or a
`quit` command.

```sh
cmake -S . -B build -DCMAKE_CXX_STANDARD=17
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/figlicious_runner --output-dir ./capture --rollover 2
./build/figlicious_runner --sinks memory --script - < commands.txt
./build/figlicious_runner --daemon --script commands.txt
```

Options: `--output-dir DIR`, `--rollover ROWS`, `--script FILE|-`,
`--sinks file|memory`, `--ble-db PATH`, and `--daemon`. Commands can be typed
on standard input or supplied with `--script`. Each nonempty line is one
command; lines beginning with `#` are comments. Output is newline-delimited
JSON. Command errors are reported and make the process exit nonzero, but later
commands are still processed. EOF and `quit` stop a normal run; `--daemon`
waits after EOF.

```text
gps 37.0 -122.0 3d
sim-wifi
sim-ble
sim-ble-drone
sim-drone
sim-nrf
sim-card
arm
sim-signet
ble-lookup company 0x004C
ble-lookup uuid 0000fff0-0000-1000-8000-00805f9b34fb
rf-status
pa on
pa off
restore-rf
status
export
disarm
quit
```

`gps LAT LON nofix` invalidates the simulated fix. `arm` and `disarm` start
and stop **only the passive mock Signet workflow**; they do not arm offensive
capabilities. `sim-signet` requires `arm`. Simulated drone SSIDs, BLE Remote ID
advertisements, and NRF24 frames demonstrate detection, not real protocol
recognition. `rf-status` shows the simulated CC1101/NRF24 backend state;
`pa on`/`pa off` toggle the PA flag only (no transmission), and `restore-rf`
runs the PA restore-low teardown path. `export` writes Wi-Fi CSV,
rollover/overflow CSV as needed, IEEE 802.11 PCAP, and an inferred JSON
manifest. It also prints the same manifest to stdout. Memory sinks print an
export summary instead of writing files. Exports are snapshots while the
session is running and overwrite matching files in the selected directory;
export is not automatic on exit. The default rollover limit is 1000 rows and
can be changed with `--rollover ROWS`. The manifest reports earlier export
artifacts, not itself. BLE, drone, card, and Signet observations have no
evidenced CSV schema; their counts appear in status or the manifest instead.
Simulated PCAP frames are synthetic beacons.

`--ble-db PATH` loads a **host-only text descriptor** through the
`IBleCustomDb` boundary. It is not the firmware `/ble_custom.db` format:

```text
# host descriptor; not the device schema
company 0x004C Apple, Inc.
uuid 0000fff0-0000-1000-8000-00805f9b34fb Example Service
```

`ble-lookup` queries that descriptor. The real `/ble_custom.db` binary schema
and embedded DB remain [UNKNOWN]; a board-specific `IBleCustomDb` must replace
this host harness.

Hardware integration remains incomplete for GPS pins, baud and receiver behavior;
NRF24/CC1101 pin mapping, chip detection, RF behavior and PA safe-low wiring; `/ble_custom.db` binary
schema and embedded database; card reader protocols; Signet semantics; drone
SSID/vendor identifiers, decoded Remote ID wire formats and NRF24 payloads. The
simulated RF backend does not claim a chip is present. The firmware feeds Wi-Fi APs to
`WifiSubsystem::onAp` and BLE devices to `BleSubsystem::onDevice` via the wardriver; the runner's
subsystem sinks route observations to the engine and drone detector. Do not
also configure engine-to-subsystem forwarding for these same observations.
The linked
ESP32-C5 patched library is not needed by this passive host runner; its
firmware/ESP-IDF compatibility and licensing require separate verification.

## Offensive guard

Deauth, beacon spam, jammers, spoofers, predator mode, drone deauth/jelly/RID
spoof, and any offensive Signet workflow require an `OffensiveGuard` token:

```cpp
OffensiveGuard guard;                                  // policy + sinks
guard.acceptDisclaimer("operator acknowledgement");    // headless record
auto token = guard.arm(OffensiveCapability::WifiDeauth, clock);
if (token) {
  wifi.startDeauther(config, token.value());           // authorized
}
```

The slices show `"Offensive functions disabled"` (0x1193d), `"MODE ACTIVE"`
(0x11931), the VALHALLA disclaimer (`"DISCLAIMER"`, `"ACCEPT"`, `"DECLINE"`,
liability/federal-law text, 0x119ab–0x11acc), and `"Lock all offensive tools"`
(0x11b34). The exact arm timeout is **not** in the slices, so
`GuardPolicy::armDuration` defaults to `0` (no limit) and the policy is explicit
and caller-configurable. `Tap` / `HOLD 3s CONFIRM` are UI gestures and are
intentionally not implemented; the headless guard only records an
acknowledgement.

## Quick start

```cpp
#include "core/figlicious.hpp"

using namespace figlicious::core;

SystemClock clock;
CallbackLogSink log([](const LogRecord& r) { /* serial/USB/SD */ });
CallbackAlertSink alerts([](const Alert& a) { /* store/forward */ });

OffensiveGuard guard({}, &log, &alerts);

WardriverEngine engine(clock, &log, &alerts);
WardriverSessionConfig session;
session.sessionId = "run-1";
engine.start(session);

// Feed observations from your radio glue:
engine.onGpsFix(fix);
engine.onWifiAp(ap);          // GPS is attached automatically
engine.onBleDevice(device);
engine.onPcapFrame(frame);    // 802.11 frame record

// Export through injected sinks:
CsvRolloverPolicy rollover;
rollover.maxRowsPerFile = 1000;
rollover.overflowPath = engine.defaultOverflowCsvPath();
engine.exportCsvRolling(engine.defaultCsvPath(), rollover);
engine.exportPcap(engine.defaultPcapPath());
engine.exportManifest("/wardriving/run-1.json");
engine.stop();
```

`WardriverEngine` owns GPS correlation, no-fix fallback, and deduplication. It
forwards observations to attached `WifiSubsystem` / `BleSubsystem` instances,
so the data path stays one-directional (radio glue -> engine -> subsystem).

The controllers can also feed the engine directly through their observation
sinks, which is the path a real radio glue uses:

```cpp
wifi.setApSink([&engine](const WifiApObservation& ap) {
  engine.onWifiAp(ap);  // normalized + GPS-correlated by the engine
});
ble.setDeviceSink([&engine](const BleObservation& device) {
  engine.onBleDevice(device);
});
wifi.onAp(ap);                 // from IWifiRadio callback/glue
ble.onAdvertisement(device);   // from IBleRadio callback/glue
```

`WifiSubsystem` models scanner, station scanner, beacon spammer, guardian, and
deauther modes; `BleSubsystem` models scan, tracker scan, beacon, spoofer,
predator, and jammer modes. Both use explicit `Idle`/`Fault` transitions, reject
config changes while another mode is active, and expose `recover()` for a radio
fault. Offensive modes require a `GuardToken` for the matching capability.

EAPOL capture is a separate passive path, because the core does not decode
802.11 frames anywhere else:

```cpp
EapolCapture capture(&log);
capture.setPmkidSink([](const EapolHandshakeRecord& record) {
  // record.pmkid, record.bssid, record.station
});
capture.setHandshakeSink([](const EapolHandshakeRecord& record) {
  // M1..M4 slots; record.hasPair() is the minimum 4-way material
});

wifi.setFrameSink([&capture](const WifiFrame& frame) {
  (void)capture.onFrame(frame);  // NotFound for ordinary data traffic
});
```

`EapolCapture` walks the data-frame header, locates the LLC/SNAP `0x888E`
payload, validates the RSN EAPOL-Key layout, classifies M1-M4, extracts the
PMKID key-data element, and retains the raw EAPOL frames per peer.
`formatPmkidLine` emits an hc22000 PMKID line; the SSID is caller-supplied
because EAPOL does not carry it. Nothing here transmits or deauthenticates, and
non-EAPOL frames are counted separately from malformed EAPOL.

Reconnection testing uses a separate station-link contract:

```cpp
ReconnectTestConfig cfg;
cfg.request.ssid = "MyNet";
cfg.cycles = 3;                    // connect -> hold -> forced drop
cfg.retryDelay = Milliseconds{2000};
cfg.holdTime = Milliseconds{5000};

ReconnectTester tester(&stationLink, &clock, &log);
tester.start(cfg);
// call tester.tick() from the owner loop; backend events are accepted too
```

The harness retries within a cycle up to `maxAttemptsPerCycle`, times out a
stalled connect, and reports attempts, successes, failures, timeouts,
disconnects, completed/failed cycles, and connected time. The passphrase stays
in the connect request and is never copied into status or logs. Both modules
are `[INFERRED]`; the slices evidence neither workflow.

Inputs are validated before a radio call or sink: channel lists, dwell/interval
values, SSID/name lengths, addresses, frame/advertisement buffer caps, and empty
target/entry lists. Invalid input returns `InvalidArgument` (or increments the
subsystem's dropped counter for callback input) and leaves the mode unchanged.
Raw frame and TX hooks (`onFrame`, `onTx`, `IWifiRadio::setFrameCallback`,
`IBleRadio::setDeviceCallback`) stay headless: the backend supplies the frame or
advertisement classification, and the core only bounds-checks and forwards it.
The `CardScanner` hook lives under `ble/` for menu grouping only; it remains an
`ICardReader`/RFID path, not a BLE transport.

GPS is modeled as explicit `GpsState`/`GpsFixType` values (`NoFix`, `TwoD`,
`ThreeD`, `Unknown`) with satellite/HDOP quality and an age on every
attachment. A receiver no-fix event invalidates older coordinates as an
*exact* fix; the default `RecordWithoutFix` policy still keeps the row with
empty GPS fields, and `UseLastKnownFix` is an explicit opt-in that labels the
reuse `FixStatus::LastKnown`.

Deduplication is bounded by `DedupPolicy::capacity`. The evidenced failure
mode is `DedupOverflowPolicy::Fail` (seen-BSSID allocation failure); the
opt-in `EvictOldest` policy keeps the table bounded instead. Entries carry
first/last seen, a sighting count, and last/best/worst RSSI. The same policy
applies to Wi-Fi, BLE, and drone records (`setWifiDedupPolicy`,
`setBleDedupPolicy`, `setDroneDedupPolicy`); repeated drone sightings update
the existing record and its `seenCount`. `WardriverSessionConfig::maxPcapFrames`
optionally caps the in-memory PCAP buffer (`0` means caller policy/unbounded).

Export is sink-backed. `ExportCoordinator` writes WiGLE-shaped CSV rows,
IEEE 802.11 PCAP global/packet headers plus frame records, and the
`[INFERRED]` manifest/session summary. `CsvRolloverPolicy` splits rows across
the observed `"%s/%s%03d.csv"` sequence form or a caller-supplied overflow
path; the rollover trigger itself is caller policy, not firmware behavior.

Drone sightings reach the session through the `DroneHunter` sink:

```cpp
drone.setSightingSink(
    [&engine](const DroneSighting& sighting) {
      engine.onDroneSighting(sighting);  // GPS-correlated + stored
    });
drone.setSightingUpdateSink(
    [&engine](const DroneSighting& sighting) {
      engine.onDroneSighting(sighting);  // repeated sighting/RSSI update
    });

drone.startDetect(detectorConfig);
drone.observeWifiAp(ap);          // vendor-IE / SSID-prefix paths
drone.observeBle(bleDevice);      // DroneRemoteId / 0xFFFA path
drone.observeNrf24Frame(frame);   // presence only; payload not parsed
drone.observeRemoteId(payload, addr, rssi, channel,
                      DroneDetectionSource::WifiRemoteId, clock.nowUtc());
```

`DroneDetector` keeps first/last seen, sighting count, latest/best/worst RSSI,
and a bounded sighting table. It applies only caller-supplied SSID prefixes,
vendor-IE prefixes, and Remote ID rules; the slices do not contain the real
lists or the Remote ID wire schema. `DroneHunter` owns one mutually-exclusive
mode (`Detect`, `Deauth`, `Jelly`, `RidSpoof`) and exposes `stop()`, `abort()`,
`fault()`, and `recover()`. Deauth, Jelly, and RID Spoof validate their config
and require a matching `GuardToken`.

Signet is a generic headless workflow machine because no `Signet` symbol exists
in the slices:

```cpp
SignetSubsystem signet(&workflow, &guard, &log, &alerts, &clock);
signet.setHookSink([](const SignetHookEvent& event) { /* trace */ });
signet.setObservationSink([](const SignetObservation& obs) { /* store */ });

SignetConfig cfg;
cfg.workflowId = "passive";
signet.arm(cfg);          // Idle -> Armed; validates and gates if offensive
signet.start();           // Armed -> Running
signet.ingest(observation);
signet.pause();
signet.resume();
signet.stop();            // -> Idle
```

`arm/start/pause/resume/stop/abort/fault/recover` and the hook-point names are
`[INFERRED]` structural choices. An offensive Signet config must set
`passiveOnly = false`, `requiresGuard = true`, and present a
`OffensiveCapability::SignetWorkflow` token.

## Production firmware

`firmware/` is a PlatformIO ESP-IDF application that runs the headless core on
the ESP32-2432S028 CYD family. It keeps the old BSP smoke dashboard as a BOOT
button diagnostics mode. See [firmware/README.md](firmware/README.md) for the
supported paths, pin map, build environments, and physical checklist.

## Build

CMake:

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

PlatformIO: `library.json` sets the include root to `src`, so
`#include "core/..."` works unchanged.

Direct compile check:

```sh
c++ -std=c++17 -I src test/compile_smoke.cpp -o smoke && ./smoke
```

## Evidence discipline

Every behavior claim in the headers cites a slice string and offset in a
comment. Items that the slices do not establish are marked:

- `[UNKNOWN]` — no evidence exists in the supplied slices.
- `[INFERRED]` — a structural/default choice made by this core, not extracted
  firmware behavior.

Hard constraints applied here:

- No GPIO numbers, memory addresses, register values, or pin defaults are
  invented. `BoardConfig` fields are `std::optional` with no defaults.
- No BLE or drone CSV schema is asserted; only the Wi-Fi WiGLE-shaped header is
  emitted.
- No manifest format exists in the slices; manifest export is `[INFERRED]`.
- No Remote ID wire schema, NRF24 payload layout, drone SSID prefix list,
  vendor-IE identifier, `/ble_custom.db` binary schema, BLE advertising payload
  layout, GATT service schema, card-reader protocol, or jammer channel plan is
  fabricated.
- `Signet` does not appear in the slices as a symbol. It is user-provided
  terminology and is implemented only as generic passive/guarded workflow
  hooks.

See [EVIDENCE.md](EVIDENCE.md) for the feature-to-slice matrix.
See [MANIFEST.md](MANIFEST.md) for the complete capability, tool, and public-API
index.

## Intentionally absent

- Display, LVGL/TFT, touch, button, and menu rendering code.
- Any automatic RF transmission not gated by `OffensiveGuard`.
- Any hardcoded hardware wiring or chip addresses.
- Any classification rule the slices do not support.
- Probe Sniffer, Auth Flood, and Jam Detect workflows (menu labels only).
