"""launches.py ROUNDS SECONDS NAME=EXE+GAME[+nice:N][+set:SETTING ..][+ENV=VALUE ..] ..: starts Corinth Sands again and again with each of the settings in turn, measures the frame time over SECONDS from 5 s after play began, and tells means against the first.
EXE and GAME are files in ~/K2XPC/dev (K2XPC_*, *.so). For what cannot be switched in the running game (abn.py). set: a line of port_settings.txt. The results so far are in runs/launches.txt."""
import os, shutil, struct, subprocess, sys, time
R, S = int(sys.argv[1]), float(sys.argv[2]); V = [(a.partition('=')[0], a.partition('=')[2].split('+')) for a in sys.argv[3:]]; r = {n: [] for n, _ in V}; out = open('runs/launches.txt', 'w')
e = dict(os.environ, SETTINGS='aspect 2', H='800', FPS='-1', WALK='1', SHOT='20', KEEP='1', QUIET='1')
for i in range(R):
    for n, p in V if i % 2 == 0 else V[::-1]:
        for a, b in ((p[0], 'K2XPC'), (p[1], 'k2xpc_game.so')): shutil.copy2(a, 'k.t'); os.replace('k.t', b)
        for t in range(3):
            q = subprocess.run(['python3', 'section.py', 'lx', '0', '1'] + [x for x in p[2:] if not x.startswith(('nice:', 'set:'))], env=dict(e, SETTINGS=';'.join(['aspect 2'] + [x[4:] for x in p[2:] if x.startswith('set:')])), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if q.returncode == 0: break
            subprocess.run(['pkill', '-x', 'K2XPC']); time.sleep(1)
        else: print(n, 'did not start', file=out, flush=True); continue
        pid = subprocess.check_output(['pgrep', '-x', 'K2XPC'], text=True).split()[0]
        for x in p[2:]:
            if x.startswith('nice:'): [os.setpriority(os.PRIO_PROCESS, int(t), int(x[5:])) for t in os.listdir(f'/proc/{pid}/task') if open(f'/proc/{pid}/task/{t}/comm').read().startswith('SPURS 20064')]
        time.sleep(5); size = lambda: os.path.getsize('runs/lx/frames.ft') // 8 * 8; a = size(); time.sleep(S); d = open('runs/lx/frames.ft', 'rb').read()[a:size()]; f = [x[0] for x in struct.iter_unpack('<Q', d)]
        r[n].append((f[-1] - f[0]) / 1e6 / (len(f) - 1)); print(i, n, f'{r[n][-1]:.2f} ms', file=out, flush=True); subprocess.run(['pkill', '-x', 'K2XPC']); time.sleep(1)
b = r[V[0][0]]
for n, _ in V:
    v = r[n]; m = sum(v) / len(v); s = (sum((x - m) ** 2 for x in v) / max(1, len(v) - 1) / len(v)) ** .5; print(f'{n:12} {m:6.2f} ms +- {s:.2f}  {1000 / m:5.1f} fps  {m - sum(b) / len(b):+.2f} ms   ' + ' '.join(f'{x:.1f}' for x in v), file=out, flush=True)
