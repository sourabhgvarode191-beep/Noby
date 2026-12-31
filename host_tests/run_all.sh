#!/usr/bin/env bash
# Compile and run every host test in host_tests/test_*.cpp.
# Binaries go to host_tests/out/; exits non-zero if any test fails.

set -u

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT" || exit 1

CXX="${CXX:-g++}"
CXXFLAGS=(-std=c++17 -Ihost_tests/stubs -I.)
OUT_DIR="host_tests/out"
mkdir -p "$OUT_DIR"

passed=0
failed=0
failed_names=()

for src in host_tests/test_*.cpp; do
    [ -e "$src" ] || continue
    name="$(basename "$src" .cpp)"
    bin="$OUT_DIR/$name"

    # Link only the modules each test needs (plus their transitive deps:
    # rtc_clock.cpp uses memoryFs, touch_dsp.cpp uses TOUCH_PINS).
    case "$name" in
        test_alarms|test_stopwatch|test_ntp_drift)
            modules=(robot_types.cpp memory_fs.cpp rtc_clock.cpp)
            ;;
        test_time_underflow)
            modules=(robot_types.cpp memory_fs.cpp rtc_clock.cpp motion_engine.cpp)
            ;;
        test_motors)
            modules=(robot_types.cpp motion_engine.cpp)
            ;;
        test_chords|test_fast_taps|test_touch_stuck)
            modules=(robot_types.cpp touch_dsp.cpp)
            ;;
        *)
            modules=(robot_types.cpp memory_fs.cpp)
            ;;
    esac

    ldflags=()
    if [ "$name" = "test_ntp_drift" ]; then
        ldflags=(-Wl,--wrap=gettimeofday -Wl,--wrap=settimeofday)
    fi

    if ! "$CXX" "${CXXFLAGS[@]}" "$src" "${modules[@]}" "${ldflags[@]}" -o "$bin"; then
        echo "FAIL (compile): $name"
        failed=$((failed + 1))
        failed_names+=("$name")
        continue
    fi

    if "$bin"; then
        echo "PASS: $name"
        passed=$((passed + 1))
    else
        echo "FAIL: $name"
        failed=$((failed + 1))
        failed_names+=("$name")
    fi
done

total=$((passed + failed))
echo "Summary: $passed/$total passed, $failed failed"
if [ "$failed" -gt 0 ]; then
    echo "Failed tests: ${failed_names[*]}"
    exit 1
fi
exit 0
