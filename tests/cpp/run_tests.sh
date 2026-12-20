#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
build_dir=$(mktemp -d ./build.XXXXXXXX)
trap 'rm -f -- "$build_dir/test"; rmdir -- "$build_dir"' EXIT

templates=../../templates
core=("$templates/Automaton.cpp" "$templates/ScCore.cpp")

check_standard() {
    local standard=$1 label=$2
    shift 2
    printf 'Testing %s...\n' "$label"
    g++ "$standard" -Wall -Wextra -Werror "$@" -I"$templates" "${core[@]}" -o "$build_dir/test"
    "$build_dir/test"
}

check() { check_standard -std=c++17 "$@"; }

check_fail() {
    local label=$1
    shift
    printf 'Testing negative guard: %s...\n' "$label"
    if g++ -std=c++17 -Wall -Wextra -Werror "$@" -I"$templates" -fsyntax-only 2>/dev/null; then
        printf 'ERROR: Expected compilation failure for %s\n' "$label" >&2
        exit 1
    fi
}

check_standard -std=c++11 'C++11 host 8-bit' -DSC_NO_GENERATED_CONFIG -DSC_ARCH_32BIT=0 -DSC_NUM_EVENTS=32 test_sc_core.cpp
check_standard -std=c++11 'C++11 host 32-bit' -DSC_NO_GENERATED_CONFIG -DSC_ARCH_32BIT=1 -DSC_NUM_EVENTS=32 test_sc_core.cpp
check_standard -std=c++11 'C++11 AVR mock' -D__AVR__ -Imocks/avr test_avr_compile.cpp

# Exercise flash-backed timeout rules and both 16-bit ID types in the runtime tests.
wide_ids=(-DSC_NO_GENERATED_CONFIG -DSC_NUM_EVENTS=257 -DSC_MAX_STATES=512)
check_standard -std=c++11 'C++11 AVR runtime, wide IDs' -D__AVR__ -Imocks/avr "${wide_ids[@]}" test_sc_core.cpp
check 'C++17 ESP8266 runtime, wide IDs' -DESP8266 -Imocks/esp8266 "${wide_ids[@]}" test_sc_core.cpp

for count in 1 7 8 9 16 17 32; do
    check "host 32-bit SC_NUM_EVENTS=$count" -DSC_NO_GENERATED_CONFIG -DSC_ARCH_32BIT=1 -DSC_NUM_EVENTS="$count" test_sc_core.cpp
    check "host 8-bit  SC_NUM_EVENTS=$count" -DSC_NO_GENERATED_CONFIG -DSC_ARCH_32BIT=0 -DSC_NUM_EVENTS="$count" test_sc_core.cpp
done

check 'AVR mock' -D__AVR__ -Imocks/avr test_avr_compile.cpp
check 'ESP32 mock' -DESP32 -DSC_ENABLE_ESP32_FREERTOS -DSC_ENABLE_ESP32_LIGHT_SLEEP \
    -DSC_ENABLE_TELEMETRY_SERIAL -Imocks/esp32 test_esp32_compile.cpp "$templates/ScEsp32Runner.cpp"

# All 9 platforms with compile-time capability assertions
check 'Platform: AVR' -DSC_NO_GENERATED_CONFIG -D__AVR__ -DTEST_EXPECT_AVR -Imocks/avr test_platforms_compile.cpp
check 'Platform: ESP8266' -DSC_NO_GENERATED_CONFIG -DESP8266 -DTEST_EXPECT_ESP8266 -Imocks/esp8266 test_platforms_compile.cpp
check 'Platform: ESP32 classic' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32 -DSC_ENABLE_ESP32_FREERTOS -DTEST_EXPECT_ESP32_CLASSIC -Imocks/esp32 test_platforms_compile.cpp "$templates/ScEsp32Runner.cpp"
check 'Platform: ESP32-S2' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32S2 -DCONFIG_FREERTOS_UNICORE -DSC_ENABLE_ESP32_FREERTOS -DTEST_EXPECT_ESP32_S2 -Imocks/esp32 test_platforms_compile.cpp "$templates/ScEsp32Runner.cpp"
check 'Platform: ESP32-S3' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32S3 -DSC_ENABLE_ESP32_FREERTOS -DTEST_EXPECT_ESP32_S3 -Imocks/esp32 test_platforms_compile.cpp "$templates/ScEsp32Runner.cpp"
check 'Platform: ESP32-C3' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32C3 -DCONFIG_FREERTOS_UNICORE -DSC_ENABLE_ESP32_FREERTOS -DTEST_EXPECT_ESP32_C3 -Imocks/esp32 test_platforms_compile.cpp "$templates/ScEsp32Runner.cpp"
check 'Platform: ESP32-C6' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32C6 -DCONFIG_FREERTOS_UNICORE -DSC_ENABLE_ESP32_FREERTOS -DTEST_EXPECT_ESP32_C6 -Imocks/esp32 test_platforms_compile.cpp "$templates/ScEsp32Runner.cpp"
check 'Platform: ESP32-H2' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32H2 -DCONFIG_FREERTOS_UNICORE -DSC_ENABLE_ESP32_FREERTOS -DTEST_EXPECT_ESP32_H2 -Imocks/esp32 test_platforms_compile.cpp "$templates/ScEsp32Runner.cpp"
check 'Platform: Arduino Generic' -DSC_NO_GENERATED_CONFIG -DARDUINO -DTEST_EXPECT_GENERIC -Imocks/generic test_platforms_compile.cpp

# Negative compile guards for unsupported transports
check_fail 'BLE on ESP32-S2 must fail' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32S2 -DSC_ENABLE_TELEMETRY_BLE -Imocks/esp32 test_platforms_compile.cpp
check_fail 'MQTT on ESP32-H2 must fail' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32H2 -DSC_ENABLE_TELEMETRY_MQTT -Imocks/esp32 test_platforms_compile.cpp
check_fail 'ESP-NOW on ESP32-H2 must fail' -DSC_NO_GENERATED_CONFIG -DESP32 -DCONFIG_IDF_TARGET_ESP32H2 -DSC_ENABLE_TELEMETRY_ESPNOW -Imocks/esp32 test_platforms_compile.cpp

# Footprint & speed benchmarks (8-bit and 32-bit layouts)
check 'Benchmark 8-bit layout' -O2 -DSC_NO_GENERATED_CONFIG -DSC_ARCH_32BIT=0 -DSC_NUM_EVENTS=32 test_footprint_bench.cpp
check 'Benchmark 32-bit layout' -O2 -DSC_NO_GENERATED_CONFIG -DSC_ARCH_32BIT=1 -DSC_NUM_EVENTS=32 test_footprint_bench.cpp

printf 'All C++ checks passed.\n'
