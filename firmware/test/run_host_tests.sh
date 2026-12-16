#!/usr/bin/env bash
# Build and run the host-side CYD tests (no board required).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
firmware="$(cd "${here}/.." && pwd)"
output="${firmware}/.pio/host-tests"
compiler="${CXX:-c++}"

mkdir -p "${output}"
"${compiler}" -std=c++17 -Wall -Wextra -Werror -I "${here}/fakes" -I "${firmware}/src" \
  -I "${firmware}/../src" \
  "${here}/host_tests.cpp" "${firmware}/src/ui/app_screen.cpp" -o "${output}/host_tests"
"${output}/host_tests"
