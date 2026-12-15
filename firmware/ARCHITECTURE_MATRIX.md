# Production integration matrix

This matrix was prepared before changing the firmware. `src/core` is a header-only, platform-neutral library. `tools/runner.cpp` owns all current mock radios, simulated GPS, RF, and export sinks. The firmware initially compiled only its BSP and smoke UI; no core header was reached from `app_main`.

| Path | Before | Production integration decision |
| --- | --- | --- |
| Clock, logging, alerts | `IClock`, `ILogSink`, `IAlertSink`; host clock and mock sinks | ESP timer and valid UTC clock, UART/SD log, local status and LED alert sink |
| Wi-Fi discovery | `IWifiRadio`, `WifiSubsystem`; host `MockWifi` | ESP-IDF passive 2.4 GHz scan; real AP records through `WifiSubsystem` and `WardriverEngine` |
| Wi-Fi station/probe/frame paths | Core accepts caller observations; no production frame decoder | Unavailable until a bounded, validated receive parser exists |
| BLE discovery | `IBleRadio`, `BleSubsystem`; host `MockBle` | ESP-IDF passive GAP advertisements through bounded queue and core subsystem |
| BLE classification | Caller-provided class; no verified classification rules | Unknown except protocol identifiers verified in received advertisement data |
| Drone / Remote ID | `DroneDetector` accepts caller-classified signals; spoof and RF simulation backends exist | Conservative observed identifier only; no decoded Remote ID claim without a verified parser |
| GNSS | `GpsMonitor` and `FixCorrelator`; host `MockGps` | No GNSS receiver or UART pins in supplied CYD profiles; report unavailable, keep no-fix records |
| Wardriving and dedup | `WardriverEngine` stores records and bounded indexes when configured | Run in firmware with explicit memory limits; associate only actual GPS fixes |
| Exports | `ICsvSink`, `IPcapSink`, `IManifestSink`; host file/memory sinks | SD CSV for observed Wi-Fi; PCAP/manifest unavailable until native sinks are integrated |
| Config | In-memory `CoreConfig`; no persistent backend | NVS-backed scan settings and touch calibration |
| UI | BSP smoke screen only | Live application pages; smoke screen retained as diagnostics |
| Offensive and disruptive modes | Core has guarded beacon, spoof, deauth, jammer and interference workflows; host simulated backends | No production implementation or UI entry point; radio adapter returns `Unsupported` |
| Unsupported hardware | CST820 declared, no driver; no external NRF24/CC1101/GNSS | Report accurately; preserve all profile GPIOs |

Runtime trace: `app_main` initializes BSP and NVS, then ESP-IDF radio adapters. Radio callbacks copy bounded raw observations into a FreeRTOS queue. A core task converts them to typed core observations, feeds the Wi-Fi/BLE subsystems, drone detector where validated, and wardriver, then updates a mutex-protected UI snapshot. The UI task reads the snapshot and renders or handles touch. SD export and logging run outside radio callbacks. Stop paths clear callbacks before deinitializing radios.
