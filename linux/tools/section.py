"""section.py NAME MISSION SECTION [ENV=VALUE ..]: tools/bench/section.py for the Deck, with nothing but Python. Starts that section (both from 0), walks about for WALK seconds (20), then tells the frame rate and ends.
Run on the Deck in ~/K2XPC/dev. WINDOW=1: on the Deck's screen, else without a window. SETTINGS: lines of port_settings.txt, apart by ';'. QUIET=1: no pictures while playing. SHOT: a picture every so many frames (15); they are kept in memory, because writing them made the disk stand still for seconds, and the game with it. KEEP=1: does not end. MISSION -1: CONTINUE, from the save in ~/K2XPC/dev/save (with cheat_levels 1 in SETTINGS the cheats' own)."""
import glob, os, re, shutil, struct, subprocess, sys, time
H = os.path.expanduser('~/K2XPC'); os.chdir(H + '/dev'); name, mission, section = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]); r = 'runs/' + name
M = '/dev/shm/k2shots'; shutil.rmtree(M, ignore_errors=True); os.makedirs(M); shutil.rmtree(r, ignore_errors=True); os.makedirs(r); os.symlink(M, r + '/shots'); os.makedirs(r + '/userdata'); shutil.copytree('save/dev_hdd0', r + '/userdata/dev_hdd0')
G = os.environ.get; env = dict(os.environ, KZ_DISC=H + '/files/Killzone 2  BCES00081', KZ_PROGRAMS='gamedata/shaders/programs.bin', KZ_FAST_START='1', KZ_TEST_UNLOCK='1', KZ_GPU_CACHE='gpu', KZ_MUTE='1', KZ_FRAMES=r + '/frames.ft', KZ_KBM_LIVE=r + '/kbm.txt', KZ_KBM_LOG='1', KZ_LOG_TIME='1', KZ_SHOT=G('SHOT', '15'), KZ_SHOT_DIR=r + '/shots')
if mission < 0: del env['KZ_TEST_UNLOCK']
if G('H'): env['KZ_HEIGHT'] = G('H'); env['KZ_ASPECT'] = G('ASPECT', '2')  # KZ_HEIGHT alone means 16:9: until 23 December 2026 (night) every run here was 1280x720
if G('FPS'): env['KZ_FPS'] = G('FPS')
x = glob.glob('/run/user/1000/xauth_*') # none in Game Mode, where gamescope has a display for the games
if G('WINDOW'): env.update(dict(DISPLAY=':0', WAYLAND_DISPLAY='wayland-0', XAUTHORITY=x[0]) if x else dict(DISPLAY=':1'), XDG_RUNTIME_DIR='/run/user/1000')
else: env['KZ_NO_WINDOW'] = '1'
for a in sys.argv[4:]: k, v = a.split('=', 1); env[k] = v
if G('SETTINGS'): open(r + '/userdata/port_settings.txt', 'w').write(G('SETTINGS').replace(';', '\n') + '\n')
open(r + '/kbm.txt', 'w').close(); log = open(r + '/log.txt', 'wb'); p = subprocess.Popen(['./K2XPC', H + '/files/BCES00081/USRDIR/EBOOT.elf', r + '/userdata'], stdout=log, stderr=log, env=env); t0 = time.time()
text = lambda: open(r + '/log.txt', errors='ignore').read()
def put(s): open(r + '/kbm.txt.new', 'w').write(s); os.replace(r + '/kbm.txt.new', r + '/kbm.txt')
def hold(w, s): put(w); time.sleep(s); put(''); time.sleep(.05)
def tap(w, after): hold(w, .15); time.sleep(after)
def end(why): print(name, why); p.poll() is None and p.kill(); sys.exit(1)
def alive():
    if p.poll() is not None: end('ended: ' + str(re.findall('FATAL.*', text())[:1]) + str(p.returncode))
def wait(s, limit, frm=0):
    t = time.time()
    while time.time() - t < limit:
        alive()
        if re.search(s, text()[frm:]): return True
        time.sleep(.1)
    return False
def mean(d, w, h, x0, x1, y0, y1): # of a 32-bit BMP, in 1280x720 of its 16:9 middle
    k = min(w / 1280, h / 720); ox, oy = (w - 1280 * k) / 2, (h - 720 * k) / 2; off, = struct.unpack_from('<I', d, 10); up = struct.unpack_from('<i', d, 22)[0] > 0; s = n = 0
    for y in range(int(oy + y0 * k), int(oy + y1 * k)):
        o = off + ((h - 1 - y) if up else y) * w * 4; row = d[o + int(ox + x0 * k) * 4:o + int(ox + x1 * k) * 4]; s += sum(row) - sum(row[3::4]); n += len(row) * 3 // 4
    return s / max(n, 1)
def row(): # which entry of CAMPAIGN is lit: 1 CONTINUE, 2 MISSION SELECT; None: another screen
    for f in sorted(glob.glob(r + '/shots/[0-9]*.bmp'))[-1:-3:-1]:
        d = open(f, 'rb').read()
        if len(d) < 60: return -1 # still being written
        w, h = struct.unpack_from('<ii', d, 18); h = abs(h)
        if len(d) < w * h * 4: continue
        v = [mean(d, w, h, 1000, 1100, y - 8, y + 8) for y in (222, 251, 280, 309)]; k = v.index(max(v)); o = [x for j, x in enumerate(v) if j != k]
        return k if v[k] > max(o) + 6 and max(o) - min(o) < 8 else None
wait('lets the film be skipped', 60); time.sleep(.5); tap('escape', .7)
for _ in range(14):
    if row() == 1 or time.sleep(.5) or row() == 1: break
    tap('enter', 1.6)
else: end('no menu')
if mission >= 0: tap('down', 1.2)
for _ in range(10 if mission >= 0 else 0):
    if row() == 2: break
    time.sleep(.4)
else: mission < 0 or end('MISSION SELECT is not lit')
if mission >= 0: tap('enter', 2.5)
for _ in range(mission): tap('down', .35)
if mission >= 0: tap('enter', 2.5)
for _ in range(section): tap('down', .35)
mark = len(text()); tap('enter', 2.5); tap('enter', 2)
me = lambda: [m for m in re.findall(r'me (\S+ \S+ \S+) looking', text()[mark:]) if m != '0.00 0.00 0.00']; t = time.time()
while time.time() - t < 90 and len(me()) < 2:
    alive(); time.sleep(.2)
    if 'a cut scene' in text()[mark:] and 'kbm: play' not in text()[mark:]: tap('enter', 1)
print(name, 'mission', mission, 'section', section, 'playing at', me()[-1:], 'after %.0f s' % (time.time() - t0)); sys.stdout.flush()
if not me(): end('not in play')
def frames(): d = open(r + '/frames.ft', 'rb').read(); return [x[0] for x in struct.iter_unpack('<Q', d[:len(d) // 8 * 8])]
if G('QUIET'): os.rename(r + '/shots', r + '/shots_menu')  # no more pictures: writing them is work for the disk
a = len(frames()); t = time.time(); n = 0
while time.time() - t < float(G('WALK', '20')): alive(); hold(('w', 'w~3', 'w', 'd~-4', 's')[n % 5], 1.2); n += 1
f = frames()[a:]; d = sorted((y - x) / 1e6 for x, y in zip(f, f[1:])); m = sum(d) / len(d)
print('%.1f fps on average; frame times: median %.2f ms, 95 %% %.2f, 99 %% %.2f, longest %.1f' % (1000 / m, d[len(d) // 2], d[int(len(d) * .95)], d[int(len(d) * .99)], d[-1]))
for l in re.findall(r'gpu: flip.*|gpu: us per frame.*', text())[-2:]: print(l[:220])
s = sorted(glob.glob(r + '/shots*/[0-9]*.bmp')); shutil.copy(s[-1], r + '/last.bmp')
if G('KEEP'): print('left running, pid', p.pid); sys.exit()
[os.remove(x) for x in s]; p.kill()
