# Build and run (Git Bash, from port/)
Needs VS 2022 BuildTools with the clang-cl, CMake and Windows SDK components, plus Python 3.

You also need the decrypted EBOOT.elf of update 1.29 from your own copy of the game: the game's code is translated from it, and nothing here can decrypt it.
**`env.sh` has the paths of one PC.** Change `VS`, `MSVC_VER`, `SDK_VER` and `KIT` in it to where yours are, and `VULKAN_SDK` if it is another version.
`tools/package/get_toolchain.sh`, for the package, checks signatures with `gpg` (Git for Windows has it). The game server for online play needs the .NET SDK 10 ([ONLINE-SETUP.md](ONLINE-SETUP.md)).

    . ./env.sh
    mkdir -p build/tools
    clang-cl -nologo -std:c++20 -O2 -EHsc -D_CRT_SECURE_NO_WARNINGS tools/ppurecomp/main.cpp tools/ppurecomp/emit.cpp tools/ppurecomp/regs.cpp -Febuild/tools/ppurecomp.exe -Fobuild/tools/
    ./build/tools/ppurecomp.exe "../BCES00081/USRDIR/EBOOT.elf" generated/ppu tools/ppurecomp/hooks.txt
    python tools/nidgen.py generated/ppu/ppu_table.cpp tools/names.txt runtime/src/nid_names.inc
    cmake -S . -B build/rel -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang-cl
    bash run.sh

`hooks.txt` lists engine functions the runtime replaces: the recompiled one is then called `orig_X`, and `sub_X` is native. Running the recompiler again touches only files that change.

Use dash-style flags with clang-cl: Git Bash rewrites /flags into paths.

The renderer needs the Vulkan SDK at build time (VULKAN_SDK, default C:/VulkanSDK/1.4.363.0). Once, after the shader extraction in GRAPHICS.md:

    python tools/shaders/pack.py gamedata/shaders/shaders.pkl gamedata/shaders/programs.bin

Renderer tests: `bash tests/rsx/run.sh`. Switches are in RENDERER.md.

## Play
Build with `run.sh`, then start `Play Killzone 2.cmd`. F11 or Alt+Enter: window or fullscreen. Closing the window quits. Messages go to `last_run.log`.

## Runtime with counts (profile-guided)
The package exe is built with `-DKZ_PGO_RT=use` and `tools/pgo/runtime.profdata`. To renew the counts after larger changes: configure `build/rt_gen` with `-DKZ_PGO_RT=gen`, run
`EXE=build/rt_gen/kz2.exe python tools/bench/sands.py pg KZ_PGO_OUT=build/pgo_raw/rt.profraw`, then `llvm-profdata merge --sparse -o tools/pgo/runtime.profdata build/pgo_raw/rt.profraw`. Old counts do no harm: functions that changed are built without.
Linux has counts of its own (`tools/pgo/runtime_linux.profdata`): `KZ_PGO_RT=gen bash linux/build.sh` makes `build/linux/rt_gen/K2XPC`; on the Deck start it with `KZ_PGO_OUT=runs/pg.raw`, make `runs/pg.raw.start` when a mission runs and `runs/pg.raw.stop` 25 s later, fetch the file and merge it as above. `KZ_PGO_RT=use bash linux/build.sh` builds with them into `build/linux/rt_use`; `linux/tree.sh` does that itself.

New hooks need three lists: `tools/ppurecomp/hooks.txt`, `runtime/game/k2xpc_game.def` (what the runtime calls) and `runtime/game/exe_exports.txt` (the hook itself); then run the recompiler, `cmake build/svc` and build `kz2 k2xpc_game`. `tools/bench/fnof.py ADDR` prints the recompiled function that contains an address.
`build/ref/rsxreplay.exe` is the renderer pictures are compared with (`tools/bench/replaycmp.sh HEIGHT`); copy a known good build there before changing the renderer.
