"""gpucost.py ROUNDS RECORDING LOOPS SETTING ..: replays a recording (KZ_CAPTURE) with each setting in turn and tells the graphics chip's work per frame: milliseconds, and those times its clock, which wanders with the power that is left.
A setting is NAME=PROGRAM[+ENV=VALUE ..], PROGRAM an rsxreplay in ~/K2XPC/dev. On the Deck, in that folder."""
import glob, os, re, subprocess, sys, time
R, rec, L = int(sys.argv[1]), sys.argv[2], sys.argv[3]; V = [(a.partition('=')[0], a.partition('=')[2].split('+')) for a in sys.argv[4:]]
g = next(d for d in glob.glob('/sys/class/drm/card[0-9]/device') if os.path.exists(d + '/gpu_busy_percent')); h = glob.glob(g + '/hwmon/hwmon*')[0]; r = {n: [] for n, _ in V}
for i in range(R):
    for n, p in V if i % 2 == 0 else V[::-1]:
        e = dict(os.environ, LD_LIBRARY_PATH='lib'); e.update(x.split('=', 1) for x in p[1:]); q = subprocess.Popen(['./' + p[0], rec, '--width', '1280', '--height', '800', '--loop', L], env=e, stdout=open('/dev/shm/gpucost.txt', 'w'), stderr=subprocess.DEVNULL, text=True); f = []; t = time.time()
        while q.poll() is None:
            time.sleep(.02); b = int(open(g + '/gpu_busy_percent').read()); c = int(open(h + '/freq1_input').read()) / 1e6
            if time.time() - t > 1.5 and b > 5: f.append(c)
        m = re.search(r'GPU ([\d.]+) ms a flip', open('/dev/shm/gpucost.txt').read())
        if m and f: r[n].append((float(m[1]), sum(f) / len(f)))
b = None
for n, _ in V:
    v = [a * c / 1e3 for a, c in r[n]]; m = sum(v) / len(v); s = (sum((x - m) ** 2 for x in v) / max(1, len(v) - 1) / len(v)) ** .5; b = b or m; print(f'{n:14} {sum(a for a, c in r[n]) / len(v):6.2f} ms at {sum(c for a, c in r[n]) / len(v):5.0f} MHz: {m:6.2f} Mcycles +- {s:.2f}  {100 * (m / b - 1):+.1f} %')
