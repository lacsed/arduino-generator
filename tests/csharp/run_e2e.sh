#!/usr/bin/env bash
set -euo pipefail

cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
output=$(mktemp -d)
trap 'rm -rf -- "$output"' EXIT

dotnet=/home/box/.dotnet/dotnet
if [[ ! -x $dotnet ]]; then
    dotnet=dotnet
fi
"$dotnet" run --project GeneratorTests.csproj -- "$output"

check_sketch() {
    local board=$1 macro=$2 dir="$output/$1"
    shift 2
    printf 'Building and running %s sketch...\n' "$board"
    g++ -std=c++17 -Wall -Wextra -Werror -D"$macro" -I"../cpp/mocks/$board" -I"$dir" \
        -x c++ "$dir/main.ino" "$dir/ScGeneratedModel.cpp" "$dir/UserHooks.cpp" \
        "$dir/ScCore.cpp" "$dir/Automaton.cpp" "$@" test_sketch.cpp -o "$dir/test"
    "$dir/test"
}

check_sketch avr __AVR__
check_sketch esp32 ESP32 "$output/esp32/ScEsp32Runner.cpp"
printf 'All generator and sketch checks passed.\n'
