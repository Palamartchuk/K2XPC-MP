"""hdr.py NAME [ENV=VALUE ..]: HDR switched on and off in a running game (Corinth Sands, standing still, a real window, no frame limit): what a frame costs with and without. Needs a screen with HDR on in Windows.
H: lines of the picture (2160), DISPLAY: 0 window, 1 borderless, 2 fullscreen (1), EXTRA: more settings ("counter 2;saturation 120"), N: turns (6)"""
import os,sys,time,subprocess,re
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); name=sys.argv[1]; r='build/runs/'+name; T='build/runs/l_'+name; os.makedirs(T,exist_ok=True); SET=T+'/set.txt'; open(SET,'w').close()
X=os.environ.get('EXTRA',''); env=dict(os.environ,FPS='60',H=os.environ.get('H','2160'),KEEP='1',SHOT='30',LIFE='100',SETTINGS='display %s;cheat_god 1'%os.environ.get('DISPLAY','1')+(';'+X if X else '')); out=open(T+'/out.txt','w')
q=subprocess.Popen([sys.executable,'tools/bench/section.py',name,os.environ.get('M','0'),os.environ.get('S','1'),'KZ_NO_WINDOW=0','KZ_SET_LIVE='+SET]+sys.argv[2:],env=env,stdout=out,stderr=out); marks=[]
def put(s):
    for _ in range(300):
        try: open(SET+'.n','w').write(s); os.replace(SET+'.n',SET); return
        except OSError: time.sleep(.005)
def ft(): return np.fromfile(r+'/frames.ft',np.uint64).astype(float)/1e6
try:
    t=time.time()
    while 'playing at' not in open(T+'/out.txt').read() and q.poll() is None and time.time()-t<80: time.sleep(.3)
    time.sleep(2)
    for i in range(int(os.environ.get('N','6'))*2):
        put('fps -1\nhdr %d\n'%(i&1)); time.sleep(1.6); a=len(ft()); time.sleep(3.0); marks.append((i&1,a,len(ft())))
finally:
    for _ in range(50):
        try: open(r+'/kbm.txt','w').write('quit'); break
        except OSError: time.sleep(.05)
    q.wait(30)
f=ft(); M=[[],[]]; Z=[[],[]]
for on,a,b in marks: M[on].append(np.median(np.diff(f[a:b]))); Z[on]+=list(np.diff(f[a:b]))
off,on=map(np.median,M); print('without HDR %.3f ms (%.0f fps), with %.3f ms (%.0f fps): %+.3f ms, turn by turn %s'%(off,1e3/off,on,1e3/on,on-off,' '.join('%+.3f'%(y-x) for x,y in zip(*M))))
print('single frames: '+'; '.join('%s: 99%% %.2f, 99.9%% %.2f, longest %.2f ms of %d'%(n,*np.percentile(z,[99,99.9]),max(z),len(z)) for n,z in zip(('without','with'),Z)))
print('\n'.join(re.findall(r'.*(?:hdr:|display:|FATAL|alidation).*',open(r+'/log.txt',errors='ignore').read())[:14]))
