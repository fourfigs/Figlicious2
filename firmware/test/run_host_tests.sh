#!/usr/bin/env bash
# Build and run the host-side CYD tests (no board required).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
firmware="$(cd "${here}/.." && pwd)"
output="${firmware}/.pio/host-tests"
compiler="${CXX:-c++}"

mkdir -p "${output}"
"${compiler}" -std=c++17 -Wall -Wextra -Werror -I "${firmware}/src" \
  "${here}/host_tests.cpp" -o "${output}/host_tests"
"${output}/host_tests"
