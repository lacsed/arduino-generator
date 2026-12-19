#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
build_dir=$(mktemp -d ./build.XXXXXXXX)
trap 'rm -f -- "$build_dir/test"; rmdir -- "$build_dir"' EXIT

templates=../../templates
core=("$templates/Automaton.cpp" "$templates/ScCore.cpp")

check() {
    local label=$1
    shift
    printf 'Testing %s...\n' "$label"
    g++ -std=c++17 -Wall -Wextra -Werror "$@" -I"$templates" "${core[@]}" -o "$build_dir/test"
    "$build_dir/test"
}

for count in 1 7 8 9 16 17 32; do
    check "host SC_NUM_EVENTS=$count" -DSC_NO_GENERATED_CONFIG -DSC_NUM_EVENTS="$count" test_sc_core.cpp
done

check 'AVR mock' -D__AVR__ -Imocks/avr test_avr_compile.cpp
check 'ESP32 mock' -DESP32 -DSC_ENABLE_ESP32_FREERTOS -DSC_ENABLE_ESP32_LIGHT_SLEEP \
    -DSC_ENABLE_TELEMETRY_SERIAL -Imocks/esp32 test_esp32_compile.cpp "$templates/ScEsp32Runner.cpp"

printf 'All C++ checks passed.\n'
