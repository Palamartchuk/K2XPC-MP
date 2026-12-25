"""appdir_tar.py APPDIR: the AppDir as a tar on standard output, with Linux's permissions (Windows has none): programs, scripts and libraries may be run. For linux/package/pack.sh."""
import os, sys, tarfile
root = sys.argv[1]; out = tarfile.open(fileobj=sys.stdout.buffer, mode='w|', format=tarfile.GNU_FORMAT, bufsize=1 << 20)
for d, dirs, files in os.walk(root):
    dirs.sort(); rel = os.path.relpath(d, root).replace('\\', '/')
    if rel != '.': t = tarfile.TarInfo(rel); t.type = tarfile.DIRTYPE; t.mode = 0o755; out.addfile(t)
    for f in sorted(files):
        p = os.path.join(d, f); t = tarfile.TarInfo(f if rel == '.' else rel + '/' + f); t.size = os.path.getsize(p)
        with open(p, 'rb') as h: t.mode = 0o755 if h.read(4) == b'\x7fELF' or f == 'AppRun' else 0o644; h.seek(0); out.addfile(t, h)
out.close()
