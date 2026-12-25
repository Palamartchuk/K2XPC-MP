# The programs, read by ninja.py: K2XPC, the game module as made here for development, and the test programs (which hold the game code themselves)
GEN = 'build/linux/gen'; os.makedirs(GEN, exist_ok=True); subprocess.check_call([sys.executable, 'linux/game/exports.py', 'runtime/game/k2xpc_game.def', GEN])
GF = f'--target=x86_64-unknown-linux-gnu -nostdinc -isystem {E["CI"]} -isystem linux/game -include linux/game/prefix.h -fPIC -fvisibility=hidden -std=c++20 -O2 -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing -fno-math-errno -fno-exceptions -fno-rtti -fno-stack-protector -DKZ_GAME_DLL -D__MM_MALLOC_H -Iruntime/include -Wno-unused-label -Wno-unused-variable' # the player's: game_build.cpp
p('gf =', GF); p('rule gc\n  command = clang++ $gf $x -c $in -o $out\n  description = $in')
p(f'build build/linux/game/exports.o: gc {GEN}/exports.cpp'); p(f'build build/linux/game/game_module.o: gc runtime/game/game_module.cpp'); p(f'build {B}/trampolines.o: gc {GEN}/trampolines.S\n  gf = --target=x86_64-unknown-linux-gnu')
game = [f.replace('\\', '/') for d in ('ppu', 'spu') for f in sorted(glob.glob(f'build/linux/game/{d}/*.o'))] + ['build/linux/game/game_module.o', 'build/linux/game/exports.o']
p('rule so\n  command = ld.lld.exe @$out.rsp -o $out\n  rspfile = $out.rsp\n  rspfile_content = -shared -O1 --gc-sections --icf=safe -z now -z relro -z noexecstack --hash-style=gnu -soname k2xpc_game.so $in\n  description = $out'); p('build build/linux/k2xpc_game.so: so', ' '.join(game))
LIBS = 'build/linux/ffmpeg/libffh264.so ' + LIBS; EXP = '--export-dynamic-symbol=exit --export-dynamic-symbol=kz_* --export-dynamic-symbol=_Z*kz_* --export-dynamic-symbol=_Z12sub_* --export-dynamic-symbol=_ZN2kz*'
main = cc('runtime/src/main.cpp', '-DK2XPC_GUI', 'main_k2xpc'); rest = [o for s, o in OB.items() if not s.endswith('/main.cpp')]; gpu = [o for s, o in OB.items() if '/gpu/' in s] + [OB['linux/src/' + n] for n in ('winlite.cpp', 'window_thread.cpp', 'canvas.cpp', 'pads.cpp')] + [OB['runtime/src/port_text.cpp']]
link(OUT + '/K2XPC', [main, B + '/trampolines.o'] + rest, EXP + ' ' + LIBS)
T = '-Wno-unused-function -Iruntime/src'
link('build/linux/services_tests', [cc('tests/services/test.cpp', T)] + rest + game, LIBS); link('build/linux/spurs_tests', [cc('tests/spurs/test.cpp', T)] + rest + game, LIBS)
host = cc('tests/rsx/host.cpp', T)
link('build/linux/rsx_tests', [cc(f'tests/rsx/{n}.cpp', T) for n in ('test', 'programs', 'eval')] + [host] + gpu, LIBS); link('build/linux/post_tests', [cc('tests/post/test.cpp', T), host] + gpu, LIBS); link('build/linux/rsxreplay', [cc('tools/rsxreplay.cpp', T), host] + gpu, LIBS)
p('build all: phony build/linux/K2XPC build/linux/k2xpc_game.so build/linux/services_tests build/linux/spurs_tests build/linux/rsx_tests build/linux/post_tests build/linux/rsxreplay')
# ppurecomp, the PowerPC recompiler the player's Deck runs
link('build/linux/ppurecomp', [cc(f'tools/ppurecomp/{n}.cpp', '-O2') for n in ('main', 'emit', 'regs')])
