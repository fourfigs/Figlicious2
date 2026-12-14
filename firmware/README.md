# FIGlicious2 CYD bring-up firmware

A standalone **PlatformIO + ESP-IDF** application that exercises the
ESP32-2432S028 "Cheap Yellow Display" hardware. It is a board-support smoke
test, not the application UI, and it does not link against the headless core.

```
firmware/
  platformio.ini          envs for the three CYD variants
  sdkconfig.defaults      UART console, 4 MB flash, FATFS LFN
  src/
    main.cpp              boot order + polling loop
    board/board_profile.hpp   pin maps and variant constants
    bsp/display.*         ILI9341 / ST7789 over esp_lcd + SPI2
    bsp/backlight.*       LEDC PWM on the BL pin
    bsp/rgb_led.*         active-low RGB LED via LEDC
    bsp/touch.*           bit-banged XPT2046
    bsp/sd_card.*         microSD over SPI3, mount + write/read-back
    bsp/ldr.*             ADC1 oneshot light sensor
    ui/font8x8.hpp        public-domain 8x8 font
    ui/smoke_screen.*     on-screen dashboard
```

## Supported variants

| Env | Board | Panel | Touch | Backlight |
| --- | --- | --- | --- | --- |
| `cyd-2432s028r` | classic single micro-USB | ILI9341 | XPT2046 | GPIO21 |
| `cyd-2432s028-dualusb` (default) | micro-USB + USB-C "CYD2USB" | ST7789, inverted | XPT2046 | GPIO21 |
| `cyd-2432s028c` | USB-C capacitive | ST7789, inverted | CST820 (not driven) | GPIO27 |

If the panel shows mirrored/odd colors, the board is likely the other panel
controller; try the sibling environment. Some clones mix revisions, so treat
the profile as a starting point rather than a fuse.

## Pin map (all variants unless noted)

| Signal | GPIO |
| --- | --- |
| Display SCK / MOSI / MISO | 14 / 13 / 12 |
| Display CS / DC / RST | 15 / 2 / none (tied to EN) |
| Display backlight | 21 (27 on `-c`) |
| Touch CLK / MOSI / MISO / CS / IRQ | 25 / 32 / 39 / 33 / 36 |
| microSD SCK / MOSI / MISO / CS | 18 / 23 / 19 / 5 |
| RGB LED R / G / B (active low) | 4 / 16 / 17 |
| LDR (ADC1 channel 6) | 34 |
| BOOT button | 0 |
| Speaker | 26 |

The display owns SPI2, the SD card owns SPI3. The CYD exposes touch on a
third pin set, so the XPT2046 is clocked in software instead of sharing a
controller.

## Build, flash, monitor

The default environment is the dual-USB-C revision.

```sh
pio run -d firmware                                  # build default env
pio run -d firmware -t upload                        # flash over USB
pio device monitor -d firmware -b 115200             # serial log
```

Other boards:

```sh
pio run -d firmware -e cyd-2432s028r -t upload
pio run -d firmware -e cyd-2432s028c -t upload
```

The first build downloads the ESP-IDF framework and toolchain. `sdkconfig.*`
files are generated per environment and are git-ignored.

## What the smoke test covers

On reset: backlight ramps to 100%, the RGB LED flashes red/green/blue, the boot
screen appears, then the dashboard replaces it.

Dashboard status rows:

| Row | Pass condition |
| --- | --- |
| `DISPLAY` | panel initialized and the dashboard rendered |
| `TOUCH` | XPT2046 software-SPI init succeeded |
| `SD CARD` | card mounted and `figlicious_bringup.txt` written and read back |
| `RGB LED` | all three LEDC channels configured |
| `LDR` | ADC1 channel 6 configured |

Live fields:

- `TX` / `TY`: raw 12-bit touch values; `PRESS YES/NO` follows the IRQ line.
- A yellow crosshair tracks touches inside the touch pad.
- `BL`: current backlight duty in percent.
- `LDR RAW` / `LDR MV`: raw ADC counts and an uncalibrated millivolt estimate.
- Bottom strip: red, green, blue, white, black, yellow, cyan, magenta bars.

The BOOT button (GPIO0) cycles the backlight 100 → 50 → 10 → 0 → 100%. The
serial log mirrors every check at 115200 baud, including touch coordinates and
the SD read-back line.

Expected serial highlights:

```
I (xxx) CYD: board       : ESP32-2432S028 CYD2USB (ST7789) (esp32-2432s028-dualusb)
I (xxx) CYD-DISP: display ready: ST7789 320x240 rotation=1
I (xxx) CYD-SD: SD mounted at /sdcard: ...
I (xxx) CYD-SD: wrote and read back: FIGLICIOUS2 CYD BRINGUP ...
I (xxx) CYD: smoke dashboard ready: display=1 touch=1 sd=1 led=1 ldr=1
```

## Tests

The pure BSP logic runs on the host, no board required:

```sh
./firmware/test/run_host_tests.sh
```

It covers board-profile validation (duplicate and input-only pins), RGB565
byte order, touch calibration/clamping, and the embedded font.

To build every variant and prove the selected profile landed in each image:

```sh
./firmware/test/verify_builds.sh
```

The on-device checklist above still needs the actual panel, touch digitizer,
card, and light sensor.

## Known limits

- XPT2046 raw bounds (`rawMin`/`rawMax`, axis swap, inversion) are per-panel
  guesses in `board_profile.hpp`. The raw `TX`/`TY` values are authoritative;
  tune the mapping if the crosshair is clipped or mirrored.
- `CST820` capacitive touch is declared but returns `ESP_ERR_NOT_SUPPORTED`, so
  the `TOUCH` row shows `FAIL` on the `-c` variant.
- The SD test runs at boot. Insert a FAT-formatted card before reset; there is
  no hot-plug remount.
- Backlight polarity is active-high by default. If the firmware runs but the
  panel stays dark, build with `-DFIGLICIOUS_BACKLIGHT_ACTIVE_LOW=1`.
- Panel init sequences are in-tree, not from a managed component; they follow
  the common ILI9341/ST7789 register sets and may need tweaks for rare clones.
- Nothing in `src/core/` or the host CMake build is used or modified by this
  application.
