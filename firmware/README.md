# Figlicious2 CYD firmware

The ESP-IDF application compiles the platform-independent `src/core` headers into its production path. `app_main` initializes the selected board, NVS, display, XPT2046 touch where supported, SD, then starts a FreeRTOS core task. The core task uses native ESP-IDF Wi-Fi and BLE radio adapters. Controller callbacks only copy bounded observations into a 64-entry queue. The core task validates, deduplicates, and records them through `WifiSubsystem`, `BleSubsystem`, `WardriverEngine`, and the conservative BLE Remote ID signal detector. The UI polls a mutex-protected snapshot. Its render loop remains separate from radio scans and SD writes.

See [ARCHITECTURE_MATRIX.md](ARCHITECTURE_MATRIX.md) for the before/after service audit.

## Production feature status

| Feature | Production path | Verification |
| --- | --- | --- |
| 2.4 GHz Wi-Fi AP discovery | ESP-IDF passive scan by default; optional active scan, actual BSSID/SSID/channel/RSSI, bounded core dedup | Physical active scan pending |
| BLE device discovery | ESP-IDF passive GAP scan by default; optional active scan, actual address/advertisement/RSSI, bounded core dedup | Physical active scan pending |
| BLE Remote ID signal | Observed service-data UUID `0xFFFA` only; no aircraft identity or location decoded | Build only; protocol and physical validation pending |
| GNSS/location | No receiver or reserved UART pins in supplied board profiles; records carry `no_fix` | Unavailable |
| SD export | On-demand CSV of observed Wi-Fi and BLE records; no timestamp or coordinates are invented | Build only; card test pending |
| SD logging | Core log messages appended with monotonic milliseconds when SD mounted | Build only; card test pending |
| Config | Wi-Fi/BLE enable toggles persisted in NVS | Build only; power-cycle test pending |
| Touch calibration | Two targets on first boot and Settings; bounds saved in NVS | Build only; physical alignment test pending |
| Diagnostics | Hold BOOT during reset to run the original BSP smoke dashboard | Existing code; physical test pending |
| PCAP, WiGLE export, decoded Remote ID, Wi-Fi frame/probe/station capture | No native production input/export path | Incomplete |
| Disruptive TX, impersonation, forced disconnection | Native adapters return `Unsupported`; no production UI controls | Disabled |

The classic ESP32 CYD radio supports 2.4 GHz Wi-Fi. These profiles do not include 5 GHz, Wi-Fi 6, NRF24, CC1101, or GNSS hardware. The `-c` board's CST820 touch is declared but the BSP has no driver, so touch navigation and calibration are unavailable on that variant. Its display and radio build still target the profile.

## Board profiles

| Environment | Display | Touch | Backlight |
| --- | --- | --- | --- |
| `cyd-2432s028r` | ILI9341 | XPT2046 | GPIO21 |
| `cyd-2432s028-dualusb` (default) | ST7789, inverted | XPT2046 | GPIO21 |
| `cyd-2432s028c` | ST7789, inverted | CST820, unsupported | GPIO27 |

`cyd-2432s028-dualusb-noninverted` is an alternative for dual-USB panels whose
colors appear inverted with the default profile.

`cyd-2432s028-dualusb-lab` uses the same CYD2USB hardware profile with a 128-event queue and 128 unique-record window per observation type, twice the production defaults. The limits are compile-time settings (`FIGLICIOUS_EVENT_QUEUE_CAPACITY` and `FIGLICIOUS_OBSERVATION_CAPACITY`, accepted range 16–256). Queue drops are shown on screen; when a record window fills, its oldest entry is evicted. These are RAM limits, not radio capability restrictions. The lab image retains passive scanning and disabled disruptive modes.

All existing board profile GPIO assignments are preserved. Display uses SPI2 (GPIO14/13/12, CS15, DC2), SD uses SPI3 (18/23/19, CS5), XPT2046 uses software SPI (25/32/39, CS33, IRQ36), RGB LED uses 4/16/17, LDR 34, BOOT 0, speaker 26. See `src/board/board_profile.hpp` for the exact per-profile maps.

## Build and use

```sh
pio run -d firmware -e cyd-2432s028-dualusb
pio run -d firmware -e cyd-2432s028r
pio run -d firmware -e cyd-2432s028c
pio run -d firmware -e cyd-2432s028-dualusb-lab
./firmware/test/run_host_tests.sh
```

The custom `partitions.csv` reserves a 3 MiB factory application in the 4 MiB flash. This is a single-image layout with no OTA slot. No build command flashes a device.

On first boot, tap the two displayed calibration targets on XPT2046 boards. Calibration detects reversed touch axes; upgrading from the older calibration format requests two new taps. The Settings page can repeat calibration, toggle either passive scanner, and request CSV export. Insert a FAT-formatted SD card before reset. The CSV is `/sdcard/figlicious_observations.csv`; it is overwritten on each export. The log is `/sdcard/figlicious.log`. Hold BOOT during reset to enter the original diagnostics screen.

The main interface adjusts its layout and touch targets to the display dimensions
(minimum 240x240), including both 320x240 and 240x320 orientations. The Good
Karma page is an informational placeholder; opening it does not change the
background scanners. The separate BOOT diagnostics dashboard retains its
original fixed layout.

The Tracker tab shows the last observed Wi-Fi and BLE RSSI values. Longer lines
represent stronger signals; their fixed angles are illustrative and do not
indicate direction or location. Values can be stale when scanning stops.

The Wi-Fi page lists observed AP SSIDs and BSSIDs, two at a time; use the arrow
buttons to scroll. Tap a row to toggle its visibility in Tracker: `[X]` marks an
excluded AP, which remains in the list and exports. This filter lasts until
reboot; station-client capture is not supported.

Scanning is passive by default. Settings > SCAN TX enables active Wi-Fi and BLE
discovery, which transmits requests. The setting resets to passive on reboot.

The UI uses the Fig & Cream palette, with a banner header and a one-second logo
splash at startup. Colors are approximated by the panels' RGB565 format.
The embedded artwork is generated from the images in `../assets/`; on macOS,
regenerate it with `node firmware/tools/generate_brand_assets.js` from the
repository root.

## Physical verification checklist

1. Confirm the selected panel and touch controller match the actual board; check orientation and calibration after a power cycle.
2. Verify passive Wi-Fi observations against a known AP and confirm BLE addresses/RSSI against a nearby known device.
3. Check simultaneous Wi-Fi/BLE scanning, queue drops, heap, and stack readouts over a sustained run.
4. Insert SD, export, inspect records for actual addresses and `no_fix`, then repeat with SD absent.
5. Turn Wi-Fi and BLE off and on in Settings, power-cycle, and check NVS persistence and task recovery.
6. Hold BOOT at reset and exercise the diagnostic display/touch/SD/LDR/LED paths.

Compilation and host tests do not establish physical verification. No board was flashed during this integration.
