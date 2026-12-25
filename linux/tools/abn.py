"""abn.py NAME ROUNDS SECONDS A B ..: like ab.py, in many short turns (A B B A ..), so that the battle's ups and downs fall on all alike; tells the mean and its error. In ~/K2XPC/dev, while section.py NAME .. KEEP=1 runs.
A setting is a comma list of: flip0, flip1 (kz_ab, with KZ_AB=0), cpus:LIST, batch:NAME (threads whose name begins so are scheduled as batch work), other:NAME (back to normal), gpu:MHZ or gpu:auto, nice:NAME:N (only upwards), slice:NAME:MICROSECONDS (the length of a turn, 100 to 100000, 0: the system's), none"""
import ctypes, glob, os, struct, subprocess, sys, time
n, R, s, sets = sys.argv[1], int(sys.argv[2]), float(sys.argv[3]), sys.argv[4:]; pid = int(subprocess.check_output(['pgrep', '-x', 'K2XPC'], text=True).split()[0]); state = 0
g = next(d for d in glob.glob('/sys/class/drm/card[0-9]/device') if os.path.exists(d + '/gpu_busy_percent')); h = glob.glob(g + '/hwmon/hwmon*')[0]; size = lambda: os.path.getsize(f'runs/{n}/frames.ft') // 8 * 8
cpu = lambda: sum(int(open(f'/sys/devices/system/cpu/cpu{c}/cpufreq/scaling_cur_freq').read()) for c in range(8)) / 8000; gpu = lambda: int(open(h + '/freq1_input').read()) / 1e6
def tids(name): return [int(t) for t in os.listdir(f'/proc/{pid}/task') if open(f'/proc/{pid}/task/{t}/comm').read().startswith(name)]
def turn(t, us): # sched_setattr
    a = ctypes.create_string_buffer(struct.pack('<IIQiIQQQ', 48, 0, 0, os.getpriority(os.PRIO_PROCESS, t), 0, us * 1000, 0, 0)); e = ctypes.CDLL(None, use_errno=True).syscall(314, t, a, 0)
    if e: sys.exit('sched_setattr: ' + os.strerror(ctypes.get_errno()))
def use(c):
    global state
    for x in c.split(','):
        k, _, v = x.partition(':')
        if k in ('flip0', 'flip1'):
            if state != int(k[4]): os.kill(pid, 12); state = int(k[4])
        elif k == 'gpu': # gpu:auto, or gpu:MHZ held, through SteamOS's own service
            b = lambda t, *a: subprocess.run(['busctl', '--user', 'set-property', 'com.steampowered.SteamOSManager1', '/com/steampowered/SteamOSManager1', 'com.steampowered.SteamOSManager1.GpuPerformanceLevel1', t, *a], check=True)
            b('GpuPerformanceLevel', 's', 'auto' if v == 'auto' else 'manual'); v == 'auto' or b('ManualGpuClock', 'u', v)
        elif k == 'cpus': subprocess.run(['taskset', '-a', '-p', '-c', v, str(pid)], stdout=subprocess.DEVNULL)
        elif k in ('batch', 'other'): [os.sched_setscheduler(t, os.SCHED_BATCH if k == 'batch' else os.SCHED_OTHER, os.sched_param(0)) for t in tids(v)]
        elif k == 'slice': [turn(t, int(v.split(':')[1])) for t in tids(v.split(':')[0])]
        elif k == 'nice': [os.setpriority(os.PRIO_PROCESS, t, int(v.split(':')[1])) for t in tids(v.split(':')[0])]
r = {c: [] for c in sets}
for i in range(R):
    for c in sets if i % 2 == 0 else sets[::-1]:
        use(c); time.sleep(.6); a = size(); t = time.time(); m = []
        while time.time() - t < s: m.append((cpu(), gpu())); time.sleep(.25)
        d = open(f'runs/{n}/frames.ft', 'rb').read()[a:size()]; f = [x[0] for x in struct.iter_unpack('<Q', d)]; r[c].append(((f[-1] - f[0]) / 1e6 / (len(f) - 1), sum(x[0] for x in m) / len(m), sum(x[1] for x in m) / len(m), [(y - x) / 1e6 for x, y in zip(f, f[1:])]))
def late(g): g.sort(); return '95 %% within %.1f, 99 %% %.1f; over 34 ms %.0f %%, over 40 %.0f %%' % (g[int(len(g) * .95)], g[int(len(g) * .99)], 100 * sum(x > 34.2 for x in g) / len(g), 100 * sum(x > 40 for x in g) / len(g)) # what a cap at 30 misses
base = [x[0] for x in r[sets[0]]]
for c in sets:
    v = [x[0] for x in r[c]]; d = [y - x for x, y in zip(base, v)]; md = sum(d) / len(d); e = (sum((x - md) ** 2 for x in d) / max(1, len(d) - 1) / len(d)) ** .5; av = sum(v) / len(v)
    print(f'{c:44} {av:6.2f} ms {1000 / av:5.1f} fps  against the first: {md:+.2f} ms +- {e:.2f}  processor {sum(x[1] for x in r[c]) / len(v):4.0f} MHz  graphics {sum(x[2] for x in r[c]) / len(v):4.0f} MHz  ' + late(sum((x[3] for x in r[c]), [])))
