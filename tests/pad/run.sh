# bash tests/pad/run.sh [live [seconds]]
cd "$(dirname "$0")/../.." && . ./env.sh && mkdir -p build/tests/pad && clang-cl -nologo -std:c++20 -O2 -EHsc -W3 -MT tests/pad/test_pad.cpp runtime/src/ds4.cpp runtime/src/ps3pad.cpp -Febuild/tests/pad/test_pad.exe -Fobuild/tests/pad/ && ./build/tests/pad/test_pad.exe "$@" &&
[ -z "$1" ] && clang-cl -nologo -std:c++20 -O1 -EHsc -MT -D_CRT_SECURE_NO_WARNINGS -Iruntime/include tests/pad/test_map.cpp runtime/src/pad_map.cpp -Febuild/tests/pad/test_map.exe -Fobuild/tests/pad/ && ./build/tests/pad/test_map.exe &&
[ -z "$1" ] && clang-cl -nologo -std:c++20 -O1 -EHsc -W3 -MT tests/pad/test_share.cpp -Febuild/tests/pad/test_share.exe -Fobuild/tests/pad/ && ./build/tests/pad/test_share.exe
