#!/usr/bin/env bash
# Build every CYD environment and assert that the selected board profile ended
# up in the image. Requires PlatformIO and the ESP32 toolchain (first run
# downloads the framework).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
firmware="$(cd "${here}/.." && pwd)"

if ! command -v pio >/dev/null 2>&1; then
  echo "pio not found on PATH" >&2
  exit 1
fi

profile_for() {
  case "$1" in
    cyd-2432s028r) echo "classic CYD" ;;
    cyd-2432s028-dualusb|cyd-2432s028-dualusb-lab) echo "CYD2USB" ;;
    cyd-2432s028c) echo "capacitive" ;;
    *) echo "unknown environment: $1" >&2; return 1 ;;
  esac
}

for env in cyd-2432s028r cyd-2432s028-dualusb cyd-2432s028c cyd-2432s028-dualusb-lab; do
  echo "==> building ${env}"
  pio run -d "${firmware}" -e "${env}"

  elf="${firmware}/.pio/build/${env}/firmware.elf"
  needle="$(profile_for "${env}")"
  if ! grep -aq "${needle}" "${elf}"; then
    echo "profile marker \"${needle}\" missing from ${env} image" >&2
    exit 1
  fi
  nm_tool="${PLATFORMIO_CORE_DIR:-${HOME}/.platformio}/packages/toolchain-xtensa-esp-elf/bin/xtensa-esp32-elf-nm"
  if "${nm_tool}" -C --defined-only "${elf}" | grep -Eq \
      'Mock(Wifi|Ble|Gps)|Simulated(Wifi|Ble|Rf|Drone|Rid)'; then
    echo "simulated observation provider linked into ${env}" >&2
    exit 1
  fi
done

echo "CYD build matrix passed"
