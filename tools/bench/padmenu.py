# padmenu.py NAME (0 0): the controls page in a windowless game, a test helper. STEPS from stdin
# was section.py NAME MISSION SECTION [ENV=VALUE ..]: starts that section windowless (both counted from 0) and leaves it running with the player in control, for scout.py NAME OUT.png "w~3" ..; "quit" ends it.
# CONTINUE=1: takes CONTINUE instead, from the save in SAVE. LIFE: seconds until it is ended anyway (600). SAVE: folder with a userdata. EXE, H, FPS as in missions.py.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name,mission,section=sys.argv[1],int(sys.argv[2]),int(sys.argv[3]); r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree(os.environ.get('SAVE','build/runs/usr2/userdata')+'/dev_hdd0',r+'/userdata/dev_hdd0')
env=dict(os.environ,KZ_FAST_START='1',KZ_TEST_UNLOCK='1',KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT=os.environ.get('H','720'),KZ_FPS=os.environ.get('FPS','60'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',KZ_PAD_LIVE=r+'/pad.txt',KZ_LUA_LOG='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','15'),KZ_SHOT_DIR=r+'/shots')
for a in sys.argv[4:]: k,v=a.split('=',1); env[k]=v
open(r+'/userdata/port_settings.txt','w').write(os.environ.get('SETTINGS','').replace(';','\n')+'\n') if os.environ.get('SETTINGS') else None # "weapon_fov 80;msaa 2"
open(r+'/pad.txt','w').close(); open(r+'/kbm.txt','w').close(); log=open(r+'/log.txt','wb'); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=log,stderr=log,env=env); t0=time.time()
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

def putp(s):
    for _ in range(100):
        try: open(r+'/pad.txt','w').write(s); return
        except OSError: time.sleep(.005)
def newest():
    F=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); return F[-2]
pics=[]
def do(st): # "key~s" a key, "@button~s" on the controller, "!name" a picture, ".~s" wait, "=50" 50 times the next
    global rep
    w,_,t=st.partition('~'); t=float(t or .45)
    if w[0]=='!': time.sleep(.55); f=r+'/'+w[1:]+'.png'; cv2.imwrite(f,cv2.imread(newest())); pics.append(f); return
    if w!='.':
        (putp if w[0]=='@' else put)(w.lstrip('@').replace('&',' ')); time.sleep(.12); (putp if w[0]=='@' else put)('')
    time.sleep(t)
alive()
for st in sys.stdin.read().split():
    n,_,w=st.partition('*') if '*' in st else ('1','',st)
    for _ in range(int(n)): alive(); do(w)
print('\n'.join(pics))
if not os.environ.get('KEEP'): put('quit'); p.wait(20)
