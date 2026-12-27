# padrate.py NAME [poke:OFFSET:HEX ..] "label=words" ..: in a game that section.py left running with KZ_LATENCY=1 and KZ_PAD_LIVE, holds the words and prints how fast the view turned (degrees a second, right and up positive) and how far the player went.
# "+words" first holds these throughout (aiming). poke: bytes of the player's profile in this test copy's memory.
import sys,time,re,struct,ctypes,numpy as np
sys.path.insert(0,'tools/bench'); from pm import Mem
n=sys.argv[1]; r='build/runs/%s/'%n; keep=''; out=[]; m=None
def put(s):
    for _ in range(100):
        try: open(r+'pad.txt','w').write(s); return
        except OSError: time.sleep(.005)
q=ctypes.c_longlong(); now=lambda:(ctypes.windll.kernel32.QueryPerformanceCounter(ctypes.byref(q)),q.value)[1]; H=[]
for a in sys.argv[2:]:
    if a.startswith('poke:'):
        m=m or Mem(n); _,o,h=a.split(':'); pr=struct.unpack('>I',m.rd(0x11B0540+0x240,4))[0]; m.wr(pr+int(o,16),bytes.fromhex(h)); print('  profile +%s: %s'%(o,m.rd(pr+int(o,16),len(h)//2).hex())); time.sleep(.3); continue
    if a.startswith('+'): keep=a[1:]; put(keep.replace('&',' ')); time.sleep(.6); continue
    l,_,w=a.partition('='); t=now(); put((keep+' '+w).replace('&',' ')); time.sleep(.7); put(keep.replace('&',' ')); H.append((l+(' ['+keep+']' if keep else ''),t)); time.sleep(.45 if 'walk' not in w else 1)
put(''); time.sleep(.6); T=open(r+'log.txt',errors='ignore').read().splitlines()
V=[(int(x[1])*100,float(x[2]),float(x[4]),x[3]) for s in T for x in [re.search(r'lat view (\d+) (\S+) \d (\S+) \S+ (\S+)',s)] if x]
who=max(set(v[3] for v in V),key=[v[3] for v in V].count); C=[v for v in V if v[3]==who]
K=[(int(x[1])*100,float(x[2])) for s in T for x in [re.search(r'lat cam (\d+) (\S+)',s)] if x]
for l,t in H:
    t*=100; W=[v for v in C if t-2e8<v[0]<t+9e8]
    if len(W)<8: print('  %-34s no view'%l); continue
    c=np.array([v[0] for v in W],float); y=np.unwrap(np.radians([v[1] for v in W]))*57.29578; p=np.array([v[2] for v in W]); f=lambda v:(np.interp(t+6.5e8,c,v)-np.interp(t+3.5e8,c,v))/.3
    k=[v for v in K if t-2e8<v[0]<t+9e8]; kc=np.array([v[0] for v in k],float); ky=np.unwrap(np.radians([v[1] for v in k]))*57.29578; g=(np.interp(t+6.5e8,kc,ky)-np.interp(t+3.5e8,kc,ky))/.3 if len(k)>8 else 0
    late=''; v=f(y) if abs(f(y))>=abs(f(p)) else f(p); q=y if abs(f(y))>=abs(f(p)) else p
    if abs(v)>1: late='   %4.0f ms'%((6.5e8-(np.interp(t+6.5e8,c,q)-np.interp(t,c,q))/v*1e9)/1e6) # how much later than at once: the delay and half the time the speed takes to rise
    print('  %-34s sideways %8.1f   up %8.1f   picture sideways %8.1f'%(l,f(y),f(p),g)+late)
