"""ffmpeg.py: builds FFmpeg 7.1.1's H.264 decoder for Linux into build/linux/ffmpeg/libffh264.so (a library of its own next to the program, so that a player can put another build of FFmpeg there: LGPL), from the unpacked source in build/linux/ffmpeg-src and the configuration in linux/ffmpeg (what its configure wrote
for: --disable-everything --enable-decoder=h264 --enable-parser=h264 --disable-x86asm --enable-pic ... on x86-64-v3 Linux). Reads the lists of objects from its Makefiles. Run from port/ after env.sh and linux/tc.sh."""
import os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
S, C, O = 'build/linux/ffmpeg-src', 'linux/ffmpeg', 'build/linux/ffmpeg'
if not os.path.exists(S + '/libavcodec'): S = next(S + '/' + d for d in os.listdir(S) if os.path.exists(f'{S}/{d}/libavcodec'))
on = {m[1] for f in ('config.h', 'config_components.h') for m in re.finditer(r'^#define (\w+) 1$', open(f'{C}/{f}').read(), re.M)}
def objs(lib, mk):
    t = open(f'{S}/{lib}/{mk}').read().replace('\\\n', ' '); r = set()
    for m in re.finditer(r'^(OBJS|[A-Z0-9]*-?OBJS)(-\$\((\w+)\))?\s*\+?=(.*)$', t, re.M):
        if m[1] not in ('OBJS',) or (m[3] and m[3] not in on): continue
        r |= {w for w in m[4].split('#')[0].split() if w.endswith('.o')}
    return {(lib, o if o.startswith('x86/') or mk == 'Makefile' else 'x86/' + o) for o in r}
todo = sorted({('libavcodec', 'aom_film_grain.o')} | objs('libavutil', 'Makefile') | objs('libavutil', 'x86/Makefile') | objs('libavcodec', 'Makefile') | objs('libavcodec', 'x86/Makefile'))
flags = os.environ['LX'].split() + f'-std=c17 -O3 -fPIC -march=x86-64-v3 -fno-math-errno -fno-signed-zeros -ffunction-sections -fdata-sections -pthread -w -DHAVE_AV_CONFIG_H -DZLIB_CONST -D_ISOC11_SOURCE -D_FILE_OFFSET_BITS=64 -D_LARGEFILE_SOURCE -D_POSIX_C_SOURCE=200112 -D_XOPEN_SOURCE=600 -D_GNU_SOURCE -DPIC -I{C} -I{S} -I{C}/libavcodec -I{C}/libavutil'.split()
flags = [f for f in flags if f != '-nostdinc++']
def one(j):
    lib, o = j; src = f'{S}/{lib}/{o[:-2]}.c'; out = f'{O}/{lib}/{o}'
    if not os.path.exists(src): return f'no source: {src}' if not os.path.exists(src[:-2] + '.asm') else None
    if os.path.exists(out) and '-f' not in sys.argv: return
    os.makedirs(os.path.dirname(out), exist_ok=True); r = subprocess.run(['clang', *flags, f'-DBUILDING_{lib[3:]}', '-c', src, '-o', out], capture_output=True, text=True); return r.stderr[:600] if r.returncode else None
with ThreadPoolExecutor(12) as p: bad = [e for e in p.map(one, todo) if e]
print(len(todo), 'objects', len(bad), 'failed'); print('\n'.join(bad[:8]))
if not bad:
    lib = O + '/libffh264.so'; ar = O + '/libffh264.a'; files = [f'{O}/{l}/{o}' for l, o in todo if os.path.exists(f'{O}/{l}/{o}')]
    open(O + '/list.rsp', 'w').write('\n'.join(files)); os.path.exists(ar) and os.remove(ar); subprocess.check_call(['llvm-ar', 'rcs', ar, '@' + O + '/list.rsp'])
    used = sorted(set(re.findall(r'\b((?:av_|avcodec_)\w+)\(', open('linux/src/h264.cpp').read()))) # what the program calls; the archive then gives what these need (some files hold code for decoders that are left out)
    open(O + '/exports.map', 'w').write('{ global: av_*; avcodec_*; local: *; };\n'); R = 'build/linux/sysroot/usr/lib/x86_64-linux-gnu'
    subprocess.check_call(['ld.lld.exe', '-m', 'elf_x86_64', '-shared', '--sysroot=build/linux/sysroot', '-soname', 'libffh264.so', '-Bsymbolic', '--gc-sections', '--strip-debug', '--version-script', O + '/exports.map', '-z', 'noexecstack', '-z', 'defs', '-o', lib, *[a for u in used for a in ('-u', u)], ar, '-L', R, '-L', 'build/linux/sysroot/lib/x86_64-linux-gnu', '-lm', '-lc', '-lpthread']); print(lib, os.path.getsize(lib) >> 10, 'KB')
