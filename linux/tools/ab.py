"""ab.py NAME SECONDS CPUS ..: while section.py NAME .. KEEP=1 runs (in ~/K2XPC/dev), gives the game these processor lists in turn (taskset's, such as 0-7 or 0,2,4,6), twice round, and tells frame rate, graphics clock and power of each."""
import glob, os, struct, subprocess, sys, time
n, s, sets = sys.argv[1], float(sys.argv[2]), sys.argv[3:]; pid = subprocess.check_output(['pgrep', '-x', 'K2XPC'], text=True).split()[0]
g = next(d for d in glob.glob('/sys/class/drm/card[0-9]/device') if os.path.exists(d + '/gpu_busy_percent')); h = glob.glob(g + '/hwmon/hwmon*')[0]; rd = lambda f: int(open(f).read())
size = lambda: os.path.getsize(f'runs/{n}/frames.ft') // 8 * 8; state = 1
for r in range(2):
    for c in (sets if r == 0 else sets[::-1] if sets[0] != 'flip' else sets):
        if c.startswith('flip'): os.kill(int(pid), 12); state = 1 - state; c = f'kz_ab {state}'
        elif c.startswith('set:'): open(f'runs/{n}/live.txt', 'w').write(c[4:].replace(',', '\n') + '\n')
        else: subprocess.run(['taskset', '-a', '-p', '-c', c, pid], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(1.5); a = size(); mhz = []; mw = []; t = time.time()
        while time.time() - t < s: mhz.append(rd(h + '/freq1_input') / 1e6); mw.append(rd(h + '/power1_average') / 1e6 if os.path.exists(h + '/power1_average') else rd(h + '/power1_input') / 1e6); time.sleep(.2)
        d = open(f'runs/{n}/frames.ft', 'rb').read()[a:size()]; f = [x[0] for x in struct.iter_unpack('<Q', d)]; v = sorted((y - x) / 1e6 for x, y in zip(f, f[1:])); m = sum(v) / len(v)
        print(f'{c:34} {1000 / m:5.1f} fps  median {v[len(v) // 2]:5.2f}  95 % {v[int(len(v) * .95)]:5.2f}  graphics {sum(mhz) / len(mhz):5.0f} MHz  {sum(mw) / len(mw):4.1f} W', flush=True)
