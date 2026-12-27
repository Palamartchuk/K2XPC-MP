#!/bin/sh
# Builds and runs the test of the fast unpacking. usage: tests/unpack/run.sh [SEED]
set -e
cd "$(dirname "$0")/../.."; . ./env.sh; B=${B:-build/unpack}; mkdir -p "$B"
python tests/unpack/make_data.py "$B/data.bin" "${1:-1}"
clang-cl -nologo -O2 -std:c++20 -EHsc -clang:-march=x86-64-v3 -DNOMINMAX -D_CRT_SECURE_NO_WARNINGS -w -Iruntime/include -Iruntime/src tests/unpack/test.cpp "-Fo$B/" "-Fe$B/unpack_test.exe"
"$B/unpack_test.exe" "$B/data.bin" "${1:-1}"
