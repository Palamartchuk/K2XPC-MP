#!/bin/sh
# Builds and runs the tests of the native system services. usage: tests/services/run.sh [test name]
# environment: B = build directory (default build/svc), JOBS. Audio is muted; nothing is written outside the build directory.
set -e
cd "$(dirname "$0")/../.."
. ./env.sh
B=${B:-build/svc}
[ -f "$B/build.ninja" ] || cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl > /dev/null
ninja -C "$B" -j "${JOBS:-7}" services_tests > "$B/services_build.txt" || { grep -E "error|FAILED" "$B/services_build.txt"; echo "services tests: not built"; exit 1; }
rm -rf "$B/services_userdata"
KZ_MUTE=1 timeout 300 "$B/services_tests.exe" "../BCES00081/USRDIR/EBOOT.elf" "$B/services_userdata" "$@"
