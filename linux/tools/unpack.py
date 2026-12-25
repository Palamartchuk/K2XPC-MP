"""unpack.py ARCHIVE OUT KEEP_REGEX [STRIP]: the matching files of a tar archive as plain files. Links inside the archive become copies, because Windows makes none
without special rights. Nothing is written outside OUT. STRIP: leading path parts to leave out."""
import sys, tarfile, os, re, posixpath, shutil
src, out, keep, strip = sys.argv[1], os.path.abspath(sys.argv[2]), re.compile(sys.argv[3]), int(sys.argv[4]) if len(sys.argv) > 4 else 0
t = tarfile.open(src); M = {}
def norm(n): return posixpath.normpath(n.lstrip('/')).lstrip('/')
for m in t: M[norm(m.name)] = m
def follow(n, depth=0): # the file a name stands for, through links to files and to folders
    if depth > 20: return None
    p = n.split('/')
    for i in range(1, len(p) + 1):
        a = '/'.join(p[:i]); m = M.get(a)
        if m and (m.issym() or m.islnk()):
            to = norm(m.linkname) if m.islnk() or m.linkname.startswith('/') else norm(posixpath.join(posixpath.dirname(a), m.linkname))
            return follow('/'.join([to] + p[i:]), depth + 1)
    return n if n in M else None
n = 0; todo = {}
for name, m in M.items():
    if m.isdir() or not keep.search(name): continue
    real = follow(name)
    if real is None: continue
    if M[real].isdir():
        for k, v in M.items():
            if k.startswith(real + '/') and not v.isdir():
                r = follow(k)
                if r and M[r].isreg(): todo.setdefault(r, []).append(name + k[len(real):])
    elif M[real].isreg(): todo.setdefault(real, []).append(name)
for real in sorted(todo, key=lambda r: M[r].offset): # in the archive's order: one pass
    d = t.extractfile(M[real]).read()
    for name in todo[real]:
        f = os.path.abspath(os.path.join(out, *name.split('/')[strip:]))
        if not f.startswith(out + os.sep): sys.exit('outside: ' + name)
        os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'wb').write(d); n += 1
print(n, 'files')
