# Legacy feature comparison

This compares the feature list in [the legacy README](README.md) with the
current ESP-IDF CYD application and platform-independent core as of
2026-12-14. It is an inventory, not a claim that the legacy source or every
current feature has been built or tested on hardware.

The legacy source is an Arduino-based project. Its original `platformio.ini`
and source entry point are not present in this folder, and cached build
artifacts are not proof that the current files build. The current application's
[component list](../firmware/src/CMakeLists.txt) does not compile these legacy
modules.

## Status key

- **Available**: connected to the current firmware; verification limits are
  stated below. This does not imply full legacy feature parity.
- **Partial**: some related functionality exists, but the legacy feature is
  incomplete or materially different.
- **Not available**: no corresponding working path was found in the current
  CYD application. Interfaces, placeholders, and host simulations alone do
  not count as available.

**Not available does not mean impossible to port.** The blockers and manual
implementation notes below identify the missing integration and verification;
they are not estimates or claims that a feature can never be implemented.

All legacy ports also share a build-context and framework gap: the original
manifest and entry point are missing, cached SDK paths are stale, and legacy
libraries and shared menu globals differ from the current application. An
[experimental native ESP-IDF build](../firmware/README.md#experimental-arduino-component)
now includes Arduino, but does not integrate the legacy modules or establish
hardware compatibility. The reasons below identify additional blockers.
See [board profiles](../firmware/src/board/board_profile.hpp) before assigning
external hardware pins, and do not treat core interfaces or cached artifacts
as proof of working device support.

## Wi-Fi

| Legacy feature | Current status | What exists and why the rest is not available |
| --- | --- | --- |
| Wi-Fi Scanner | Partial | AP discovery and SSID/BSSID display work; legacy target actions lack integrated workflows and supported radio backends. |
| Packet Monitor | Not available | The application has no production Wi-Fi frame input, decoder, or graph screen. |
| Station Scanner | Not available | The production adapter returns unsupported and has no station-frame observation path. |
| Beacon Spammer | Not available | The production adapter explicitly returns unsupported; the legacy UI and backend are not integrated. |
| Wi-Fi Deauther | Not available | The production adapter explicitly returns unsupported; the legacy UI and backend are not integrated. |
| Probe Sniffer | Not available | The application has no production probe-frame input or legacy handoff. |
| Captive Portal | Not available | The Arduino-dependent legacy portal and its network/UI workflow are not integrated. |
| Auth Flood | Not available | The legacy workflow has no production adapter or UI entry point. |

## Bluetooth

| Legacy feature | Current status | What exists and why the rest is not available |
| --- | --- | --- |
| BLE device scanning | Partial | Generic advertisements and counts are available, but legacy tracker classification and screens are not integrated. |
| Tracker Scan and AirTag Detect | Not available | Generic BLE discovery has no verified legacy tracker classification or dedicated workflow. |
| BLE Beacon, Spoofer, Predator, and Jammer | Not available | Production adapter methods explicitly return unsupported; legacy radio workflows are not integrated. |
| WhisperPair and Airoha RACE | Not available | The legacy modules depend on Arduino BLE and UI services that are not integrated into the application. |
| Phantom Flood and AirTag Replay | Not available | The legacy workflows and supporting radio behavior are not integrated. |

## 2.4 GHz and SubGHz radios

| Legacy feature | Current status | What exists and why the rest is not available |
| --- | --- | --- |
| NRF24 Scanner and Spectrum Analyzer | Not available | There is no production NRF24 driver, confirmed board pin mapping, or scanner UI. |
| NRF Sniffer and MouseJack | Not available | There is no production NRF24 backend or confirmed board pin mapping, and the legacy workflows are not integrated. |
| WLAN Jammer and Proto Kill | Not available | There is no production NRF24 backend or confirmed board pin mapping; these workflows are not enabled. |
| SubGHz Replay Attack and Brute Force | Not available | There is no production CC1101 backend or confirmed board pin mapping. |
| SubGHz Jammer and Spectrum Analyzer | Not available | There is no production CC1101 backend or confirmed board pin mapping. |
| Saved Profile, Tesla Charge, and .Sub Read | Not available | The legacy browser and CC1101 backend are absent; SD initialization also remains unverified. |

## RFID and detection

| Legacy feature | Current status | What exists and why the rest is not available |
| --- | --- | --- |
| Card Scanner | Not available | The core interface has no production PN532 backend or confirmed board pin mapping. |
| Card Reader, Clone, Key Brute Force, and Emulate | Not available | The application has no PN532 backend or confirmed board pin mapping, and the legacy workflows are not integrated. |
| WiFi Guardian | Not available | Core event hooks lack a production frame source and verified legacy detection rules. |
| SubGHz Sentinel, 2.4GHz Watchdog, and Full Spectrum | Not available | External radio backends, confirmed pin mappings, and legacy detection screens are absent; combined operation is unverified. |

## SIGINT and storage

| Legacy feature | Current status | What exists and why the rest is not available |
| --- | --- | --- |
| Wardriving | Partial | Bounded observations and CSV export code exist, but no GNSS receiver is integrated and SD initialization failed in earlier testing. |
| EAPOL Capture | Not available | Core parsing code has no production frame source or integrated capture/export workflow. |
| Good Karma (legacy Karma) | Partial | A native ESP-IDF workflow captures probe requests, keeps a bounded SSID/client pool, and starts an open SoftAP cloned to a selected SSID. The legacy captive portal, credential capture, and Arduino UI are not integrated. |
| Saved Captures | Not available | The legacy browser and file workflow are absent, and SD access has not been verified. |
| IoT Recon | Not available | The Arduino network, storage, and UI workflow is not integrated into the current application. |
| Loot | Not available | The legacy storage browser is absent and SD access has not been verified. |
| Flock You | Not available | Generic BLE observations do not include the verified legacy identification and GPS workflow. |
| SD storage | Partial | CSV export and logging code exist, but card initialization failed in prior device testing, so export remains unverified. |

## Tools, settings, and interface

| Legacy feature | Current status | What exists and why the rest is not available |
| --- | --- | --- |
| Touch Calibrate | Partial | XPT2046 uses a two-target NVS calibration rather than the legacy tool; the CST820 driver is absent. |
| Serial Monitor | Not available | The application has no passthrough screen or verified external UART allocation. |
| Update Firmware | Not available | The legacy Arduino update workflow is not integrated, and the current partition layout has no OTA slot. |
| GPS | Not available | No receiver driver, confirmed UART pin mapping, or live GPS screen is integrated. |
| Radio Test | Partial | BOOT diagnostics cover board peripherals, but external-radio backends and their legacy test screens are absent. |
| Brightness and Screen Timeout | Not available | The legacy controls and settings persistence are not connected to the current UI and BSP. |
| Swap Colors and Invert Display | Partial | The board/build profile controls display behavior; legacy runtime settings and panel validation are absent. |
| Color Mode and Rotation | Not available | The legacy runtime controls are not integrated with the current UI, display, and touch mapping. |
| Device Info | Partial | The dashboard exposes selected status values; the full legacy information screen is not integrated. |
| Set PIN and CC1101 Module | Not available | There is no boot-lock workflow, CC1101 backend, or external-radio selection control. |
| About | Not available | The legacy firmware and module inventory screen is not integrated. |
| Legacy safety-mode selection | Not available | Legacy Arduino globals and EEPROM settings are not integrated; the current app leaves disruptive radio operations unsupported. |

## Manual implementation notes

These are integration considerations, not commitments or proof of
compatibility. First restore and document the legacy build configuration,
verify third-party dependencies and licenses, and evaluate the experimental
Arduino foundation or an ESP-IDF rewrite for each module. Preserve
the current app's bounded queues, separate UI and radio work, explicit error
reporting, and disabled-by-default disruptive operations.

| Feature or group | Specific blocker | Manual work or decision needed |
| --- | --- | --- |
| Wi-Fi Scanner | Current scanning produces AP observations, not the legacy target workflows. | Compare the desired display and filtering behavior, extend the existing observation and UI paths, and test against known APs. |
| Packet Monitor, Station Scanner, Probe Sniffer | No production frame input, decoder, or corresponding screens; station scan returns unsupported. | Design bounded receive and parsing paths, connect validated observations to the core and UI, and test malformed input and sustained traffic. |
| WiFi Guardian | Core event hooks do not include a production frame source or established detection rules. | Define and validate detection criteria and feed them from a tested receive path; expose uncertain results honestly. |
| BLE device scanning, Tracker Scan, AirTag Detect, Flock You | Generic advertisements are received, but legacy identification rules and screens are not integrated. | Review available protocol evidence and privacy implications, implement verified classifications with an unknown fallback, and test against known devices and false positives. |
| NRF24 Scanner, Spectrum Analyzer, NRF Sniffer, and 2.4GHz Watchdog | No production NRF24 backend, board pin mapping, or external-radio UI. | Confirm the actual module, wiring, power, and shared-bus ownership; add a receive-oriented backend and validate readings on hardware. |
| SubGHz Spectrum Analyzer and Sentinel | No production CC1101 backend or board pin mapping. | Confirm the module and bus wiring, implement the receive-oriented backend and UI, and validate measurements on hardware. |
| Full Spectrum | Required external radio backends are missing, and simultaneous operation has not been validated. | First integrate and test each receive path separately; then assess bus ownership, scheduling, and coexistence before combining them. |
| Card Scanner and Card Reader | The core interface has no production PN532 backend or confirmed wiring. | Add and test the reader backend, board mapping, and read-only UI with hardware the user controls. |
| Wardriving and GPS | No configured GNSS receiver or UART mapping; SD export is unverified. | Select and verify receiver wiring, integrate a GPS input with the existing fix model, preserve no-fix records, and test export once SD works. |
| EAPOL Capture | The core parser has no production frame source or capture/export integration. | Treat capture handling, authorization, privacy, and storage as a separate design and review; no production workflow currently exists. |
| Saved Captures and Loot | No legacy file browser or compatible production storage workflow; SD is unverified. | Resolve SD initialization first, then define supported file formats, bounded browsing, error handling, and privacy expectations. |
| SD storage | The code exists, but card initialization failed on the connected hardware. | Diagnose the board, card, and SPI initialization without assuming the cause; verify mount, write, readback, and behavior with no card inserted. |
| Touch Calibrate | Existing calibration is for XPT2046; the capacitive CST820 profile has no driver. | Validate calibration and persistence on each resistive board; implement and test the correct capacitive driver separately if that board is targeted. |
| Serial Monitor | No production passthrough screen or verified external UART allocation. | Decide which UART and pins are available on the target board, then add a bounded display/input path with clear resource ownership. |
| Update Firmware | Legacy Arduino update APIs are not connected, and the current partition layout has no OTA slot. | Design a recoverable update and partition strategy, including image validation and power-loss testing, before implementing an update UI. |
| Radio Test | Existing BOOT diagnostics do not initialize or exercise the legacy external devices. | After each hardware backend exists, add non-disruptive health checks and board-specific wiring information. |
| Brightness, timeout, color mode, rotation, and display inversion | Legacy settings and drawing code are not integrated with the current BSP and settings UI. | Add supported settings and persistence individually; verify panel compatibility, redraw behavior, touch mapping, and recovery from unusable display settings. |
| Device Info and About | Current UI only exposes selected status values. | Identify reliable sources for each field and add responsive information screens without reporting unavailable devices as present. |
| Set PIN | No current boot-lock workflow or credential design. | Define recovery, secure storage, and lockout behavior before adding a PIN screen. |
| CC1101 Module setting | No production CC1101 hardware backend or verified module configuration. | Add the hardware backend and validated board profiles first, then expose only supported selections. |
| Legacy safety-mode selection | Legacy state is tied to Arduino globals and EEPROM; the current app has no equivalent mode workflow. | Define and test explicit mode and persistence semantics separately; do not imply that a UI toggle enables unsupported operations. |
| Beacon Spammer, Wi-Fi Deauther, Captive Portal, Auth Flood, BLE Beacon/Spoofer/Predator/Jammer, WhisperPair, Airoha RACE, Phantom Flood, AirTag Replay, MouseJack, WLAN Jammer, Proto Kill, SubGHz Replay/Brute Force/Jammer, Tesla Charge, card modification/emulation, and IoT Recon | These legacy workflows are not integrated; some are explicitly unsupported by the production adapters or lack hardware backends. | Their implementation is outside this inventory. Any future consideration requires separate authorization, safety, and legal review; do not enable them merely by connecting menu items. |
| Saved Profile and .Sub Read | The legacy file workflow and CC1101 backend are absent; SD access is unverified. | Review file-format compatibility and storage separately from any radio operation; validate parsing and error handling before exposing files in the UI. |

## Current functionality beyond the legacy menu

- A responsive dashboard has Home, Wi-Fi, BLE, Settings, and Tracker pages.
- The Wi-Fi list pages through observed APs and can exclude individual APs
  from the Tracker for the current session; this does not remove exports.
- The Tracker visualizes the last Wi-Fi and BLE signal strengths. Its angles
  are illustrative, not measured direction or location.
- Wi-Fi and BLE can be toggled in Settings. Active discovery is optional,
  transmits requests, and resets to passive after reboot.
- A banner and startup logo use the supplied branding assets.

## Improvements for implemented features

These are proposed improvements, not completed work. Items marked partial
above remain partial until their missing functionality and hardware
verification are addressed.

| Implemented feature | How to improve it | How to verify |
| --- | --- | --- |
| Wi-Fi discovery and AP list | Show signal strength, channel, and observation age per AP; make pagination and empty/error states clearer. Keep the bounded record limit visible. | Compare several known APs, including duplicate or hidden SSIDs, and exercise paging while records arrive or are evicted. |
| Wi-Fi visibility filter | Make the excluded state more recognizable and explain that it affects Tracker only and resets on reboot. Ensure the selected BSSID remains correct as the list changes. | Toggle multiple APs, change pages, add and evict records, and confirm the list and export still contain excluded APs. |
| BLE discovery | Add a bounded list of observations with address, signal strength, age, and explicit unknown labels; avoid inferring device type without verified evidence. | Compare with known nearby BLE devices, test duplicate and malformed advertisements, and check behavior when the bounded list fills. |
| Passive and active scanning | Make the transmit state and radio errors prominent; retain passive-by-default behavior and clearly explain that active discovery sends requests. | Switch each scanner and scan mode repeatedly, confirm status matches the radio, and verify active mode resets after reboot. |
| Wardriving observation records | Show record age and capacity/eviction information; keep location marked unavailable until a real fix is integrated. Avoid implying that a scan alone provides position. | Exercise record deduplication and eviction with repeated observations and inspect exported records for accurate no-fix values. |
| SD storage, CSV export, and logging | Diagnose the existing mount failure first. Surface specific mount and write errors, and make the CSV overwrite behavior clear before export. | With a suitable card, verify mount, export, readback, repeat export, full-card and absent-card errors; do not format a card automatically. |
| Touch calibration | Add clear retry/cancel feedback and a post-calibration alignment check; retain the previous valid calibration if a new attempt fails. | Check all screen edges and reversed axes, timeout and retry behavior, and persistence after reboot on each supported touch panel. |
| BOOT diagnostics | Show individual pass/fail results and actionable error details; keep unsupported external devices distinct from tested ones. | Test display, touch, LED, LDR, and SD outcomes individually, including absent SD, and confirm normal startup still works afterward. |
| Display profiles and color inversion | Improve profile identification and document a safe recovery path if colors are wrong; consider runtime selection only after panel behavior and persistence are tested. | Verify known color patterns and touch alignment on each supported panel, including the dual-USB non-inverted profile. |
| Device and resource status | Label heap, stack, radio, SD, and dropped-event values clearly, including units and unavailable states; avoid presenting unmeasured values as facts. | Compare displayed values with logs and exercise radio failure, queue pressure, and SD-absent conditions. |
| Dashboard and navigation | Improve contrast, text truncation, touch targets, and feedback when pages or controls are selected. Preserve responsive layouts at supported dimensions. | Test both orientations and supported sizes, long names, repeated navigation, and touch targets on the physical display. |
| Tracker visualization | Add last-seen age and stale/no-signal states; consider a short signal-strength history while retaining the explicit no-direction warning. | Stop each scanner and confirm old readings become visibly stale; test RSSI bounds and ensure graphics never imply measured direction. |
| Settings persistence | Distinguish settings that persist from session-only settings, and surface save failures instead of implying a setting was stored. | Toggle Wi-Fi and BLE, reboot, and verify persisted state; separately confirm active scan and visibility filters reset. |
| Branding and splash | Check banner and logo scaling, contrast, and rendering errors without delaying access to the application unnecessarily. | Inspect startup and header rendering on each supported display profile and size. |
| Remote ID indicator | Make clear that the current count represents observed service-data signals, not confirmed aircraft identities or locations. | Test known and unrelated advertisements; confirm unsupported or malformed data is not presented as a verified identification. |

## Evidence and limits

- [Firmware README](../firmware/README.md): current UI, radio behavior, board
  profiles, and physical verification checklist.
- [Production integration matrix](../firmware/ARCHITECTURE_MATRIX.md):
  firmware integration decisions and unsupported hardware.
- [Radio adapters](../firmware/src/app/radios.cpp) and
  [screen actions](../firmware/src/ui/app_screen.hpp): actual production
  radio entry points and available navigation.
- [Evidence matrix](../EVIDENCE.md): distinctions between observed strings,
  inferred behavior, and core interfaces. It describes a different set of
  legacy slices and should not be treated as proof of this folder's behavior.
- [Core source](../src/core/): shared models and interfaces, including
  simulations and unconnected features; their presence does not establish
  working device support.

On the connected dual-USB CYD, the dashboard, navigation, Wi-Fi list, and
active-scan control were observed during earlier testing. Other hardware
features should be considered unverified unless separately tested. The
firmware README's checklist gives the remaining verification steps.
