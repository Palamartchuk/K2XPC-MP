#!/bin/bash
# linux/sdl.sh: SDL 3 for the AppImage, from its own source (build/linux/dl/sdl). The one in Valve's sysroot needs 17 libraries of a desktop to start at all, and libdecor 0.2 or newer: K2XPC 1.1.0 did not start on
# Ubuntu 22.04 for that. This one asks for each of them while it runs and does without. Run from port/. A Linux machine with Steam's sniper runtime (deck.sh) runs the old wayland-scanner. Out: build/linux/sdl3/out/libSDL3.so.0
. ./env.sh; . linux/tc.sh; . build/linux/deck.sh; B=build/linux/sdl3; A=$(cygpath -ms "$PWD"); export SDLR=$A; mkdir -p $B/{src,gen,sys,inc/dbus,wp,out}
[ -e $B/src/CMakeLists.txt ] || tar xzf build/linux/dl/sdl/SDL3-3.4.22.tar.gz -C $B/src --strip-components=1; [ -e $B/wp/wayland-scanner ] || python linux/sdl/files.py
[ "$(ls $B/gen | wc -l)" = 48 ] || { cp -r $B/src/wayland-protocols $B/wp/; tar czf $B/wp.tgz -C $B/wp .; ssh $SO $HOST "$(cat linux/sdl/protocols.sh)" < $B/wp.tgz 2> $B/scanner.txt | tar xz -C $B/gen; }
for n in pc ws; do printf '@python "%s/linux/sdl/%s.py" %%*\r\n' $A $n > $B/$n.bat; done
sed "s#@A@#$A#g; s#@CI@#$CI#g; s#@SR@#$SR#g; s#@GL@#$GL#g; s#@B@#$B#g" linux/sdl/toolchain.cmake > $B/tc.cmake
L=(); for f in $B/sys/lib*.so.*; do n=$(basename $f); L+=("-D$(echo ${n%%.so*} | sed 's/^lib//' | tr a-z A-Z | tr - _)_LIB=$A/$f"); done
[ -e $B/b/build.ninja ] || cmake -S $A/$B/src -B $A/$B/b -G Ninja -DCMAKE_TOOLCHAIN_FILE=$A/$B/tc.cmake -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_INSTALL=OFF -DSDL_DEPS_SHARED=ON -DALSA_LIBRARY=$A/$B/sys/libasound.so.2 "${L[@]}" > $B/cfg.txt 2>&1
ninja -C $B/b -j 12 > $B/build.txt 2>&1 || { tail -5 $B/build.txt; exit 1; }
llvm-strip --strip-unneeded -o $B/out/libSDL3.so.0 $B/b/libSDL3.so.0.4.22; grep "drivers:" $B/cfg.txt; ls -la $B/out
