#!/bin/sh
# Builds and runs the renderer tests. usage: tests/rsx/run.sh [scenes | programs | bench | all]
# Needs a Vulkan graphics card, the Vulkan SDK (validation layer) and, for "programs", gamedata/shaders/programs.bin (tools/shaders/pack.py).
# environment: B = build directory (default build/vk), JOBS
cd "$(dirname "$0")/../.." || exit 1
. ./env.sh
B=${B:-build/vk}; export QUIET=1; bad=0
[ -f "$B/build.ninja" ] || cmake -S . -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl > /dev/null || exit 1
ninja -C "$B" -j "${JOBS:-7}" rsx_tests > "$B/rsx_build.txt" || { grep -E "error|FAILED" "$B/rsx_build.txt"; echo "renderer tests: not built"; exit 1; }
t="$B/rsx_tests.exe"; what=${1:-all}
if [ "$what" = scenes ] || [ "$what" = all ]; then
  "$t" scenes || bad=1
  for v in KZ_NO_EDS=1 KZ_D32=1 KZ_NO_CONDITIONAL=1; do echo "-- $v"; env $v "$t" scenes | tail -1; env $v "$t" scenes > /dev/null || bad=1; done
  echo "-- unsupported input must stop the program"
  for d in method class window-offset format opcode surface; do "$t" die $d > /dev/null 2>&1; [ $? -eq 3 ] || { echo "'$d' was accepted"; bad=1; }; done
fi
if [ "$what" = programs ] || [ "$what" = all ]; then "$t" programs || bad=1; fi
if [ "$what" = bench ] || [ "$what" = all ]; then "$t" bench || bad=1; fi
[ $bad -eq 0 ] && echo "renderer tests: passed" || echo "renderer tests: FAILED"
exit $bad
