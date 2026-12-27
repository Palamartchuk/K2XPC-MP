# section.py NAME MISSION SECTION [ENV=VALUE ..]: starts that section windowless (both counted from 0) and leaves it running with the player in control, for scout.py NAME OUT.png "w~3" ..; "quit" ends it.
# CONTINUE=1: takes CONTINUE instead, from the save in SAVE. LIFE: seconds until it is ended anyway (600). SAVE: folder with a userdata. EXE, H, FPS as in missions.py.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name,mission,section=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree(os.environ.get('SAVE','build/runs/usr2/userdata')+'/dev_hdd0',r+'/userdata/dev_hdd0')
env=dict(os.environ,KZ_FAST_START='1',KZ_TEST_UNLOCK='1',KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT=os.environ.get('H','720'),KZ_FPS=os.environ.get('FPS','60'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','15'),KZ_SHOT_DIR=r+'/shots')
for a in sys.argv[4:]: k,v=a.split('=',1); env[k]=v
open(r+'/userdata/port_settings.txt','w').write(os.environ.get('SETTINGS','').replace(';','\n')+'\n') if os.environ.get('SETTINGS') else None # "weapon_fov 80;msaa 2"
open(r+'/userdata/controller.txt','w').write('custom 1\npreset 1\nlayout 0\n'+os.environ['CTL'].replace(';','\n').replace('=',' ')+'\n') if os.environ.get('CTL') else None # CUSTOM CONTROLS: "PrimaryFire=R2;crouch_toggle=1"
open(r+'/pad.txt','w').close()
open(r+'/kbm.txt','w').close(); log=open(r+'/log.txt','wb'); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=log,stderr=log,env=env); t0=time.time(); open(r+'/pid.txt','w').write(str(p.pid))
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
if not os.environ.get('CONTINUE'):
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
mark=len(text()); tap('enter',2.5)
for _ in range(int(os.environ.get('DIFF','1'))-1): tap('down',.5) # DIFF: 1 trooper .. 3 elite
tap('enter',2)
me=lambda:re.findall(r'me (\S+ \S+ \S+) looking',text()[mark:]); t=time.time()
while time.time()-t<90 and len(me())<2:
    alive(); time.sleep(.2)
    if 'a cut scene' in text()[mark:] and 'kbm: play' not in text()[mark:]: tap('enter',1)
print(name,'mission',mission,'section',section,'playing at',me()[-1:],'after %.0f s'%(time.time()-t0))
end=time.time()+float(os.environ.get('LIFE','600'))
sys.stdout.flush()
while time.time()<end and p.poll() is None:
    time.sleep(1); F=sorted(glob.glob(r+'/shots/[0-9]*.bmp'))
    if not os.environ.get('KEEP'): [os.remove(f) for f in F[:-40]]
if p.poll() is None: put('quit'); time.sleep(8); p.poll() is None and p.kill()
