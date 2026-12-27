#!/bin/sh
# Builds and runs the SPU runtime and SPURS tests. usage: tests/spurs/run.sh [test name]
# environment: B = build directory (default build/spurs), JOBS
set -e
cd "$(dirname "$0")/../.."
. ./env.sh
B=${B:-build/spurs}
[ -f "$B/build.ninja" ] || cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl > /dev/null
ninja -C "$B" -j "${JOBS:-7}" spurs_tests > "$B/spurs_build.txt" || { grep -E "error|FAILED" "$B/spurs_build.txt"; echo "spurs tests: not built"; exit 1; }
python tests/spurs/make_data.py "$B/inflate.bin"
timeout 300 "$B/spurs_tests.exe" "../BCES00081/USRDIR/EBOOT.elf" "$B/inflate.bin" "$@"
# Once more with the unpacking left to the SPU task (docs/NATIVE.md, "Unpacking")
[ $# != 0 ] || KZ_NATIVE=0 timeout 300 "$B/spurs_tests.exe" "../BCES00081/USRDIR/EBOOT.elf" "$B/inflate.bin" inflate
