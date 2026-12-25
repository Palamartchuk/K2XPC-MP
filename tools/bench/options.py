# options.py NAME "lod 50" "shadows 4096" ... [ENV=VALUE ...]: several values of our own settings in one run, in the opening view of Corinth Sands (about 1,900 draws). For each: 5 s of frame times standing still,
# then a picture (build/runs/NAME/shots/live_N.bmp). A set may hold several lines: "lod 50;msaa 4". TURN=1 turns the view while it measures. H (height, 1440), FPS (limit, none), EXE from the environment.
import os,sys,time,subprocess,shutil,re,glob
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata')
S=os.environ.get('SAVE','build/runs/usr'); shutil.copytree(S+'/userdata/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')] # SAVE: another save, with its settings
cache=os.environ.get('CACHE','build/cache_svc')
env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE=cache,KZ_HEIGHT=os.environ.get('H','1440'),KZ_FPS=os.environ.get('FPS','-1'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_FRAMES=r+'/frames.ft',
         KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_SHOT=os.environ.get('SHOT','0'),KZ_SHOT_DIR=r+'/shots')
marks={}
import ctypes
def cpu(): # processor time the game has used so far, all threads, in ms
    t=[ctypes.c_uint64() for _ in range(4)]; ctypes.windll.kernel32.GetProcessTimes(int(p._handle),*[ctypes.byref(x) for x in t]); return (t[2].value+t[3].value)/1e4
for a in sys.argv[2:]:
    if re.match(r'^\w+=',a): k,v=a.split('=',1); env[k]=v
sets=[a for a in sys.argv[2:] if not re.match(r'^\w+=',a)]; env['KZ_SET_LIVE']=r+'/set.txt'; open(r+'/set.txt','w').close()
open(r+'/kbm.txt','w').close(); log=open(r+'/log.txt','wb')
p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=log,stderr=log,env=env); t0=time.time()
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def hold(w,s): put(w); time.sleep(s); put('')
def tap(w,after): hold(w,.15); time.sleep(after)
def wait(s,limit):
    t=time.time()
    while time.time()-t<limit:
        if p.poll() is not None: print(name,'ended early:',re.findall('FATAL.*',text())[:1]); sys.exit(1)
        if s in text(): return True
        time.sleep(.1)
    return False
def fail(w): p.kill(); print(name,'stuck:',w); sys.exit(1)
wait('lets the film be skipped',60) or fail('intro'); time.sleep(.5)
tap('escape',.7); tap('enter',1.5)
for _ in range(12):                                             # title, main menu, CAMPAIGN, CONTINUE: until the level loads
    tap('enter',1.4)
    if 'CHECKPNT.DAT, 501008' in text() or re.search('a cut scene',text()): break
wait('a cut scene',90) or fail('loading'); time.sleep(1.5)
for _ in range(8):
    tap('enter',.8)
    if 'kbm: play' in text(): break
else: fail('landing scene')
time.sleep(2); S=float(os.environ.get('SECONDS','5')); base=os.environ.get('BASE','lod 100;shadows 0')
def gpu(a): m=re.findall(r'^ *(\d+) .*?gpu: flip \d+, .*?GPU ([\d.]+) ms per frame, buffer \w+, (\d+) draws',text(),re.M); m=[x for x in m if int(x[0])>=a]; return m[-1][1:] if m else ('-','-')
for k,q in enumerate(sets):
    lines=dict(x.split(' ') for x in (base+';'+q).split(';')); f=lambda n:open(r+'/set.txt','w').write('\n'.join('%s %s'%x for x in lines.items())+n)
    f('\n'); time.sleep(1.5); a=time.perf_counter_ns()/1e6; c0=cpu(); ms=(time.time()-t0)*1000+300
    if os.environ.get('TURN'):
        for n in range(int(S)): hold('look/%d/0'%(500 if n%2==0 else -500),1)
    else: time.sleep(S)
    b=time.perf_counter_ns()/1e6; c1=cpu(); g=gpu(ms); f('\nshot %d\n'%(k+1)); time.sleep(.5)
    t=np.fromfile(r+'/frames.ft',dtype='<u8')/1e6; d=np.diff(t[(t>=a)&(t<=b)]); print('%-24s %6.1f fps  median %.2f  99%% %.2f ms  cpu %.1f ms  gpu %s ms  %s draws'%(q,1000/d.mean(),np.median(d),np.percentile(d,99),(c1-c0)/len(d),*g),flush=True)
put('quit')
try: p.wait(20)
except subprocess.TimeoutExpired: p.kill()
print(len(re.findall('validation: ',text())),'validation lines;',re.findall('FATAL.*',text())[:1])
