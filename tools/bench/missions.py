# missions.py NAME MISSION SECTION [ENV=VALUE ..]: starts that section windowless (both counted from 0), skips its scenes, then turns, aims, shoots, throws and walks for 45 s.
# Prints the frame rate, the post-effect check (KZ_POST_CHECK=1) and writes NAME.png with 8 pictures to build/runs. EXE, H, FPS from the environment.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name,mission,section=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree('build/runs/usr2/userdata/dev_hdd0',r+'/userdata/dev_hdd0')
env=dict(os.environ,KZ_FAST_START='1',KZ_TEST_UNLOCK='1',KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','240'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','61'),KZ_SHOT_DIR=r+'/shots')
for a in sys.argv[4:]: k,v=a.split('=',1); env[k]=v
open(r+'/kbm.txt','w').close(); log=open(r+'/log.txt','wb'); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=log,stderr=log,env=env); t0=time.time()
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def hold(w,s): put(w); time.sleep(s); put(''); time.sleep(.05)
def tap(w,after): hold(w,.15); time.sleep(after)
def alive():
    if p.poll() is not None: print(name,'ended:',re.findall('FATAL.*',text())[:1]); sys.exit(1)
def wait(s,limit,frm=0):
    t=time.time()
    while time.time()-t<limit:
        alive()
        if re.search(s,text()[frm:]): return True
        time.sleep(.1)
    return False
import cv2
def row(): # which entry of CAMPAIGN is lit in the newest picture: 1 CONTINUE, 2 MISSION SELECT; None: another screen
    F=sorted(glob.glob(r+'/shots/[0-9]*.bmp'))
    for f in F[-1:-3:-1]:
        i=cv2.imread(f)
        if i is None: continue
        i=cv2.resize(i,(1280,720),interpolation=cv2.INTER_AREA).astype(int); v=[i[y-8:y+8,1000:1100].mean() for y in (222,251,280,309)]; k=int(np.argmax(v)); o=[x for j,x in enumerate(v) if j!=k]
        return k if v[k]>max(o)+6 and max(o)-min(o)<8 else None
wait('lets the film be skipped',60); time.sleep(.5); tap('escape',.7)
for _ in range(12):
    if row()==1: break
    tap('enter',1.6)
else: print(name,'no menu'); p.kill(); sys.exit(1)
tap('down',1.2)
for _ in range(10):
    if row()==2: break
    time.sleep(.4)
else: print(name,'MISSION SELECT is not lit:',row()); p.kill(); sys.exit(1)
tap('enter',2.5)
for _ in range(mission): tap('down',.35)
tap('enter',2.5)
for _ in range(section): tap('down',.35)
if os.environ.get('MENU'): print(len(glob.glob(r+'/shots/*.bmp')),'shots so far')
mark=len(text()); tap('enter',2.5); tap('enter',2)
wait('a cut scene|kbm: play|write CHECKPNT.DAT, 501008',90,mark); time.sleep(4) # a section without a scene: its checkpoint
for _ in range(int(os.environ.get('SKIPS','14'))):
    if 'kbm: play' in text()[mark:]: break
    tap('enter',1.5)
playing='kbm: play' in text()[mark:]; time.sleep(2); shots0=len(glob.glob(r+'/shots/[0-9]*.bmp')); qb=time.perf_counter_ns()
for k in range(2):
    hold('look/500/0',1.5); hold('look/-900/0',1.5); hold('mouse1',1.2); time.sleep(.3); tap('mouse2',.7); hold('look/120/0',1.2); hold('mouse1',1); hold('look/-200/30',1); tap('mouse2',.6); hold('w',2); hold('w look/300/0',1.5); tap('g',1.5); hold('look/-600/0',1.5); hold('s',1); hold('w shift',2); alive()
qe=time.perf_counter_ns(); put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
t=np.fromfile(r+'/frames.ft',dtype='<u8'); t=t[(t>=qb)&(t<=qe)]/1e6; d=np.diff(t); L=text()
print('%-8s mission %d section %d %s %6.1f fps, 99%% %.1f ms, longest %.1f'%(name,mission,section,'' if playing else '(no "play" seen)',1000/d.mean(),np.percentile(d,99),d.max()))
for ea in ('21D67F00','21AB6E00'):
    m=re.findall('post check: %s: (.*)'%ea,L)
    if m: print('    ',ea,m[-1],'| frames that differ more:',len(re.findall('post check: %s differs'%ea,L)))
for l in re.findall('(?:post effects: left|FATAL|draw left out).*',L)[:4]: print('    ',l[:200])
import cv2
F=sorted(glob.glob(r+'/shots/[0-9]*.bmp'))[shots0:]
if len(F)>=8: P=[cv2.resize(cv2.imread(F[int(len(F)*q/8)]),(640,360),interpolation=cv2.INTER_AREA) for q in range(8)]; cv2.imwrite('build/runs/%s.png'%name,np.vstack([np.hstack(P[:4]),np.hstack(P[4:])]))
if not os.environ.get('KEEP'): [os.remove(f) for f in glob.glob(r+'/shots/*.bmp')]
