"""linux/ninja.py: writes build/linux/build.ninja, the Linux build of the runtime (docs/STEAMDECK.md). Run from port/ in the shell of env.sh; the flags come from linux/tc.sh.
Runtime sources are the same files as on Windows, but for those in WINDOWS_ONLY, whose Linux counterparts are in linux/src."""
import glob, os, sys, subprocess
W = 'dialogs display_sync ds4 friends invite join launcher launcher_entry launcher_online launcher_text local_server net net_settings player_key profile ps3pad public_news ranks rpcn sampler server_browse server_list tunnel two_copies warzone'.split() # on Linux linux/src has what these do
E = os.environ; LX = E['LX']; SR = E['SR']; GL = E['GL']; VK = E.get('VULKAN_SDK', 'C:/VulkanSDK/1.4.363.0').replace('\\', '/')
PGO = E.get('KZ_PGO_RT', ''); OUT = {'gen': 'build/linux/rt_gen', 'use': 'build/linux/rt_use'}.get(PGO, 'build/linux')  # as on Windows (docs/BUILD.md): gen counts, use builds with the counts and across files; only K2XPC
COUNTS = 'tools/pgo/runtime_linux.profdata'
B = OUT + '/obj'; q = lambda s: s.replace(' ', '$ ').replace(':', '$:')
import re
VERSION = re.search(r'"FileVersion",\s*"([0-9]+\.[0-9]+\.[0-9]+)', open('runtime/res/k2xpc.rc', encoding='utf-8', errors='ignore').read())[1]
CF = f'-isystem {VK}/Include {LX} -include linux/include/keywords.h -std=c++20 -O2 -g1 -fno-pie -march=x86-64-v3 -ffp-contract=off -fno-strict-aliasing -ffunction-sections -fdata-sections -pthread -Wall -fno-autolink -Wno-format -Wno-unused-variable -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-dangling-else -Wno-unknown-pragmas -Wno-ignored-pragmas -Wno-missing-braces -Wno-sign-compare -Wno-reorder-ctor -Wno-unused-but-set-variable -Wno-char-subscripts -Wno-logical-op-parentheses -Wno-unused-value -Wno-unused-result -Wno-unused-lambda-capture -Wno-unused-private-field -Wno-class-memaccess -Wno-duplicate-decl-specifier -Wno-unknown-warning-option -DKZ_RUNTIME -DK2XPC_LINUX -DK2XPC_VERSION=\\"{VERSION}\\" -Ilinux/include/winlite -Ilinux/include -Iruntime/include -Ibuild/linux/gpu -isystem {SR}/usr/include/freetype2'
CF += {'gen': ' -fprofile-generate -fprofile-update=atomic -DKZ_PGO_RT_GEN', 'use': f' -flto=thin -fprofile-use={COUNTS} -Wno-profile-instr-unprofiled -Wno-profile-instr-out-of-date -Wno-backend-plugin'}.get(PGO, '')
os.makedirs(OUT, exist_ok=True); o = open(OUT + '/build.ninja', 'w', newline='\n'); p = lambda *a: print(*a, file=o)
p('ninja_required_version = 1.8'); p('cf =', CF)
p('rule cc\n  command = clang++ $cf $x -MD -MF $out.d -c $in -o $out\n  depfile = $out.d\n  deps = gcc\n  description = $in')
p('rule link\n  command = ld.lld.exe @$out.rsp -o $out\n  rspfile = $out.rsp\n  rspfile_content = $args\n  description = $out')
p('rule glsl\n  command = cmake -DGLSLC=' + VK + '/Bin/glslc.exe -DSRC=runtime/src/gpu/glsl -DOUT=$out -P runtime/src/gpu/glsl/make.cmake\n  description = shaders')
p('build build/linux/gpu/util_shaders.inc: glsl |', ' '.join(q(f.replace('\\', '/')) for f in glob.glob('runtime/src/gpu/glsl/*')))
def cc(src, x='', to=None):
    src = src.replace('\\', '/'); ob = f'{B}/{to or src}.o'; p(f'build {q(ob)}: cc {q(src)} | {q("build/linux/gpu/util_shaders.inc") if "/gpu/" in src else ""}'); 
    if x: p('  x =', x)
    return ob
rt = [f for f in sorted(glob.glob('runtime/src/*.cpp') + glob.glob('runtime/src/gpu/*.cpp')) if f.replace('\\', '/')[len('runtime/src/'):-4] not in W]
OB = {f.replace('\\', '/'): cc(f, '-Ibuild/linux/ffmpeg-src -Ilinux/ffmpeg' if 'h264' in f else '') for f in rt + sorted(glob.glob('linux/src/*.cpp'))}
L = SR + '/usr/lib/x86_64-linux-gnu'
def link(out, objs, more='', deps=()):
    a = f'--no-dependent-libraries -dynamic-linker /lib64/ld-linux-x86-64.so.2 -no-pie --eh-frame-hdr --build-id=sha1 --gc-sections --icf=safe -O1 -z now -z relro -z noexecstack -z stack-size=16777216 --sysroot={SR} {L}/crt1.o {L}/crti.o {GL}/crtbegin.o {" ".join(objs)} {"build/linux/profrt/libclang_rt.profile.a -u __llvm_profile_runtime" if PGO == "gen" else "--lto-O2" if PGO == "use" else ""} {more} -L{GL} -L{L} -L{SR}/lib/x86_64-linux-gnu --start-group -lstdc++ -lgcc {SR}/lib/x86_64-linux-gnu/libgcc_s.so.1 --end-group -lm -lpthread -ldl -lrt -lc {GL}/crtend.o {L}/crtn.o'
    p(f'build {out}: link {" ".join(objs)} {" ".join(deps)}'); p('  args =', a)
LIBS = '-l:libSDL3.so.0 --allow-shlib-undefined -rpath $$ORIGIN/lib -l:libfreetype.a -l:libpng16.a -l:libbrotlidec.a -l:libbrotlicommon.a -l:libz.a -l:libbz2.a -lvulkan'
import json
if os.path.exists('linux/targets.py'): exec(open('linux/targets.py').read())
if PGO: p(f'default {OUT}/K2XPC')
p('build objs: phony', ' '.join(OB.values())); o.close()
