"""same_names.py: types with one name and different contents in two source files. The language allows a name one meaning in the whole program: the linker keeps one copy of what the library makes for such a type (std::deque<Job>), and the
other file then works with the wrong size. That was the crash of 24 December 2026 (trophy.cpp's Job and window_thread.cpp's). Run from port/; the answer has to be 0. Types in an unnamed namespace or in a function are apart anyway."""
import collections, glob, re, sys
files = [f for p in ('runtime/src/**/*', 'runtime/game/*', 'linux/src/*', 'linux/include/**/*') for f in glob.glob(p, recursive=True) if f.endswith(('.cpp', '.h', '.inc'))]
found = collections.defaultdict(dict); files = [f for f in files if not f.endswith('audio_device.inc')] # audio_out.cpp takes it in place of its Windows half
for f in files:
    s = open(f, encoding='utf-8', errors='ignore').read(); s = re.sub(r'//[^\n]*|/\*.*?\*/', '', s, flags=re.S); s = re.sub(r"L?\"(?:\\.|[^\"\\\n])*\"|'(?:\\.|[^'\\\n])+'", '""', s)
    names, depth, at = [], [], 0 # what each open brace belongs to
    for m in re.finditer(r'(?:\bnamespace\s*([\w:]*)\s*\{)|(?:\b(struct|class|union|enum(?:\s+(?:class|struct))?)\s+(?:alignas\([^)]*\)\s*)?(\w+)\b(?!\s*::)(?:\s+final)?\s*(?::[^;{()]*)?\{)|(\{)|(\})', s):
        if m[5]: depth and depth.pop(); continue
        if m[2] is not None and all(d[0] == 'n' for d in depth):
            i, n = m.end(), 1
            while n and i < len(s): n += {'{': 1, '}': -1}.get(s[i], 0); i += 1
            if not any(d[1] == '' for d in depth): found['::'.join([d[1] for d in depth] + [m[3]])][f] = re.sub(r'\s+', '', s[m.end():i])
        depth.append(('n', m[1]) if m[1] is not None else ('x', ''))
bad = {n: d for n, d in found.items() if len(set(d.values())) > 1}
for n, d in sorted(bad.items()): print(f'{n}: ' + ', '.join(f'{f} ({len(b)})' for f, b in d.items()))
print(len(found), 'types,', len(bad), 'names with several meanings'); sys.exit(bool(bad))
