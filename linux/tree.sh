#!/bin/bash
# linux/tree.sh [OUT]: lays out what goes into the AppImage (default build/linux/AppDir), from the parts built and unpacked in build/linux. Nothing of the game goes in: the player's own Deck builds the game code.
# Run from port/ after env.sh. OUT is made anew each time.
O=${1:-build/linux/AppDir}; case "$O" in build/linux/*) ;; *) echo "only below build/linux"; exit 1;; esac
command -v llvm-objcopy > /dev/null || { echo "source env.sh first"; exit 1; }
set -e; rm -rf "$O"; K=$O/k2xpc; mkdir -p $K/lib $K/sdk/include/kz $K/sdk/game $K/sdk/shaders $K/tools/{spurecomp,shaders,psarc,versions} $K/toolchain/llvm $K/toolchain/python/{bin,lib} $K/licenses
KZ_PGO_RT=use bash linux/build.sh | grep -qx "errors: 0" || { echo "the build with counts failed: build/linux/t/log.txt"; exit 1; }
cp build/linux/rt_use/K2XPC $K/; llvm-objcopy --strip-debug $K/K2XPC; cp build/linux/sdl3/out/libSDL3.so.0 $K/lib/ # linux/sdl.sh: takes the desktop's libraries only when they are there
cp runtime/include/kz/*.h $K/sdk/include/kz/; cp runtime/game/game_module.cpp runtime/game/k2xpc_game.def build/linux/gen/exports.cpp linux/game/prefix.h linux/game/setjmp.h $K/sdk/game/; cp runtime/game/shaders/pipelines.k2x $K/sdk/shaders/
cp build/linux/ppurecomp $K/tools/; llvm-objcopy --strip-debug $K/tools/ppurecomp; cp tools/ppurecomp/hooks.txt $K/tools/
for f in spurecomp regflow floatrun spu_isa programs analyze; do cp tools/spurecomp/$f.py $K/tools/spurecomp/; done; for f in prepare extract sho; do cp tools/shaders/$f.py $K/tools/shaders/; done; cp tools/psarc/psarc.py $K/tools/psarc/; cp tools/versions/pspatch.py $K/tools/versions/
C=build/linux/clang-full; mkdir -p $K/toolchain/llvm/{bin,lib,libexec}; cp $C/bin/{clang,clang-19,ld.lld,lld} $K/toolchain/llvm/bin/; cp -r $C/lib/clang $K/toolchain/llvm/lib/; cp $C/libexec/*.so* $K/toolchain/llvm/libexec/; cp -r $C/distro-info/licenses $K/licenses/clang
P=build/linux/python-full; cp $P/bin/python3.12 $K/toolchain/python/bin/python3; cp -r $P/lib/python3.12 $K/toolchain/python/lib/; ls -d $P/lib/libpython* > /dev/null 2>&1 && cp $P/lib/libpython3.12.so.1.0 $K/toolchain/python/lib/
(cd $K/toolchain/python/lib/python3.12 && rm -rf test idlelib tkinter lib2to3 ensurepip turtledemo turtle.py site-packages config-3.12-* pydoc_data unittest __pycache__ && find . -name __pycache__ -prune -exec rm -rf {} +)
cp build/linux/ffmpeg/libffh264.so $K/lib/; cp linux/package/licenses/*.txt $K/licenses/; cp LICENSE $K/licenses/K2XPC-MP.txt; cp build/linux/python-full/lib/python3.12/LICENSE.txt $K/licenses/Python.txt; cp linux/package/THIRD_PARTY.txt $K/
cp linux/package/AppRun linux/package/k2xpc.desktop $O/; python linux/tools/icon.py runtime/res/k2xpc_1024.png $O/k2xpc.png 256; cp $O/k2xpc.png $O/.DirIcon
du -sm $K $K/* | sort -n
