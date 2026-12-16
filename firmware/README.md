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
| Good Karma | Promiscuous probe-request capture with a bounded SSID/client pool, channel hopping, and an open SoftAP cloned to a selected probed SSID; no captive portal or credential capture | Build and host tests only; physical validation pending |
| PCAP, WiGLE export, decoded Remote ID, Wi-Fi frame/station capture | No native production input/export path | Incomplete |
| Beacon spam, deauthentication, other disruptive TX or impersonation | Native adapters return `Unsupported`; no production UI controls | Disabled |

The classic ESP32 CYD radio supports 2.4 GHz Wi-Fi. These profiles do not include 5 GHz, Wi-Fi 6, NRF24, CC1101, or GNSS hardware. The `-c` board's CST820 touch is declared but the BSP has no driver, so touch navigation and calibration are unavailable on that variant. Its display and radio build still target the profile.

## Board profiles

| Environment | Display | Touch | Backlight |
| --- | --- | --- | --- |
| `cyd-2432s028r` | ILI9341 | XPT2046 | GPIO21 |
| `cyd-2432s028-dualusb` (default) | ST7789, inverted | XPT2046 | GPIO21 |
| `cyd-2432s028c` | ST7789, inverted | CST820, unsupported | GPIO27 |

`cyd-2432s028-dualusb-noninverted` is an alternative for dual-USB panels whose
colors appear inverted with the default profile.

`cyd-2432s028-dualusb-lab` uses the same CYD2USB hardware profile with a 128-event queue and 128 unique-record window per observation type, twice the production defaults. The limits are compile-time settings (`FIGLICIOUS_EVENT_QUEUE_CAPACITY` and `FIGLICIOUS_OBSERVATION_CAPACITY`, accepted range 16–256). Queue drops are shown on screen; when a record window fills, its oldest entry is evicted. These are RAM limits, not radio capability restrictions. The lab image retains passive scanning and the same Good Karma workflow; other disruptive modes remain disabled.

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

### Experimental Arduino component

The optional native ESP-IDF build adds Arduino-ESP32 3.3.7 while retaining the
existing ESP-IDF application entry point. Use a fully installed ESP-IDF 5.5.3
environment and run from this directory:

```sh
idf.py -B build-arduino -D IDF_TARGET=esp32 \
  -D FIGLICIOUS_ARDUINO_COMPAT=ON \
  -D SDKCONFIG=sdkconfig.arduino \
  -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.arduino.defaults' build
```

The first build downloads managed components. This opt-in build uses the
dual-USB, non-inverted display profile and the existing 3 MiB partition
layout. Its configuration and output are separate from the PlatformIO builds.
Arduino initialization preserves Bluetooth controller memory for the
application's ESP-IDF BLE adapter. This is a compatibility foundation only:
legacy modules and libraries are not automatically integrated, and
Arduino/ESP-IDF resource sharing still requires per-feature review. The build
has not been flashed or verified on hardware.

On first boot, tap the two displayed calibration targets on XPT2046 boards. Calibration detects reversed touch axes and is stored per portrait rotation; upgrading from the older calibration format requests two new taps. The touch UI is designed for the rotated 240x320 portrait panel (rotation 0). Insert a FAT-formatted SD card before reset. CSV export writes `/sdcard/figlicious_observations.csv` and overwrites it on each export; logs append to `/sdcard/figlicious.log`. Hold BOOT during reset to enter the original diagnostics screen.

The main interface follows the Figlicious2 design system: the original banner in
the header, a compact status strip (`WIFI`/`BLE` counts and `GPS N/A`), a
scrollable content area with drag-to-scroll, and a persistent 44 px bottom
navigation bar with five destinations: `Overview`, `Map`, `Devices`, `Logs`,
and `Settings`. The active tab uses an amber icon, cream label, and amber
underline; there is no hamburger menu. Actions fire on touch release when the
gesture was not a drag. The layout still scales for larger displays and other
orientations, while the CYD profile targets the 240x320 portrait screen.

The five pages show:

- **Overview** — live Wi-Fi/BLE totals, session uptime/heap/stack/drops, radio
  state, quick `WI-FI`, `BLE`, and `PASSIVE`/`ACTIVE` mode buttons, latest
  discovery, and hardware availability (`SD`, `GNSS N/A`, `BATTERY MONITOR N/A`).
- **Map** — an explicitly labelled illustrative `DEMO` map with `ALL`, `WIFI`,
  `BLE`, and `OPEN` marker filters, plus `NOT DETECTED` GNSS, `UNAVAILABLE`
  route, and `NOT IMPLEMENTED` offline-map notes. It is not live position data.
- **Devices** — one combined single-line Wi-Fi/BLE discovery list with `ALL`,
  `WIFI`, and `BLE` filter chips and `<`/`>` paging. Long Wi-Fi lists remain
  available as paged single-line AP entries. Tap a Wi-Fi row to toggle its
  Overview latest-signal visibility marker (`X` = excluded); BLE rows are not
  toggled. The marker stays in the list and exports, and the filter lasts until
  reboot; station-client capture is not supported.
- **Logs** — session/storage summary and the on-demand `EXPORT WiGLE CSV`
  control. Export is disabled with `SD UNAVAILABLE - EXPORT OFF` when no card is
  mounted.
- **Settings** — a fixed `GOOD KARMA >` entry followed by 13 independently
  collapsible categories, all collapsed by default with a one-line summary.
  `API integrations` nests the `WiGLE`, `WDGWars`, and `Wardrift` accordions.
  Interactive controls are limited to what the firmware supports: Wi-Fi/BLE
  scanner toggles, passive/active scan mode, Light/Dark theme, SD export when
  ready, touch calibration, and a confirmed restart dialog. Unsupported or
  unavailable features (GNSS, 5 GHz, OLED, buzzer, battery, uploads, config
  server, offline maps, etc.) are shown as `N/A`/`NOT SUPPORTED`/`DISABLED` and
  have no fake interactive controls.

Good Karma is reached from Settings. It listens for probe requests while hopping
channels, lists probed SSIDs two at a time with `<`/`>` paging, and `GO`/`STOP`
starts or stops an open rogue AP cloned to the selected probed SSID. Leaving the
subpage stops the rogue AP and restores the background Wi-Fi scanner when Wi-Fi
is enabled. Good Karma does not run a captive portal, collect credentials, or
deauthenticate clients. The fixed footer remains visible on the subpage with
Settings highlighted, and the separate BOOT diagnostics dashboard retains its
original fixed layout.

Scanning is passive by default. `Settings > Survey & scan > Scan mode` (or the
Overview `PASSIVE` button) enables active Wi-Fi and BLE discovery, which
transmits requests; it resets to passive on reboot. Wi-Fi/BLE enable toggles are
persisted in NVS.

The embedded UI uses the Fig & Cream palette by default and a Dark Fig palette
when `Settings > Display > Theme` is toggled. The theme choice is persisted in
NVS and survives a power cycle. Colors are approximated by the panels' RGB565
format. A one-second logo splash is shown at startup. Embedded artwork is
generated from `../assets/FigliciousBANNER.svg`,
`../assets/FigliciousBANNER_Dark.svg`, and `../assets/FigliciousLOGO.svg`; on
macOS, regenerate `src/ui/brand_assets.hpp` from the repository root with
`node firmware/tools/generate_brand_assets.js` (uses `sips` to rasterize the
SVGs and composite light/dark backgrounds). The SVG artwork is authoritative.

## Static WebUI handoff

The `web/` directory contains a standalone, local-first WebUI SPA
(`index.html`, `styles.css`, `app.js`, and local SVG assets) that implements the
same five-tab design, responsive layout, 13 settings categories with nested API
integrations, unsaved-change handling, validation, secret masking, and
device/map/logs views. It is a static handoff surface: it does not connect to
live firmware telemetry or API endpoints, uses an explicitly labelled `DEMO`
dataset, and masks/unavailable-labels unsupported hardware controls. The
firmware does not currently serve these files over HTTP. To inspect it locally
from the repository root, run `python3 -m http.server 8765 --directory web` and
open `http://127.0.0.1:8765/`.

## Physical verification checklist

1. Confirm the selected panel and touch controller match the actual board; check orientation and calibration after a power cycle.
2. Verify passive Wi-Fi observations against a known AP and confirm BLE addresses/RSSI against a nearby known device.
3. Check simultaneous Wi-Fi/BLE scanning, queue drops, heap, and stack readouts over a sustained run.
4. Insert SD, export, inspect records for actual addresses and `no_fix`, then repeat with SD absent.
5. Turn Wi-Fi and BLE off and on in Settings, power-cycle, and check NVS persistence and task recovery.
6. Toggle Light/Dark theme, power-cycle, and confirm the palette, banner, and persisted preference; check drag-scroll, footer navigation, Settings accordions/nested APIs, and the restart confirm/cancel dialog on touch.
7. Verify Good Karma in a controlled environment: probe capture, two-row SSID paging, `GO`/`STOP`, leaving the subpage stops the rogue AP and restores scanning, and no captive portal/credential flow exists.
8. Hold BOOT at reset and exercise the diagnostic display/touch/SD/LDR/LED paths.

Compilation and host tests do not establish physical verification. No board was flashed during this integration.
