# pccpu.sh LABEL SECONDS [ENV=VALUE ..]: the bridge fight on the PC, with the frame rate and the processor time per frame of the whole program
L=$1; S=$2; shift 2; . ./env.sh >/dev/null 2>&1; . tools/bench/begin.sh pc ${MS:-4 0} "$@" > /dev/null; python - $S <<'P' &
import ctypes as C,ctypes.wintypes as W,time,sys,os,subprocess
K=C.WinDLL('kernel32'); K.OpenProcess.restype=W.HANDLE; K.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD]; K.GetProcessTimes.argtypes=[W.HANDLE]+[C.POINTER(C.c_uint64)]*4; K.QueryFullProcessImageNameW.argtypes=[W.HANDLE,W.DWORD,W.LPWSTR,C.POINTER(W.DWORD)]; S=float(sys.argv[1]); h=None
for l in subprocess.run(['tasklist','/fi','imagename eq kz2.exe','/fo','csv','/nh'],capture_output=True,text=True).stdout.splitlines():
    if not l.startswith('"kz2'): continue
    q=K.OpenProcess(0x1000,False,int(l.split('","')[1])); b=C.create_unicode_buffer(600); n=W.DWORD(600); K.QueryFullProcessImageNameW(q,0,b,C.byref(n)); h=q if 'KILLZONE 2' in b.value else h
def cpu(): v=[C.c_uint64() for _ in range(4)]; K.GetProcessTimes(h,*map(C.byref,v)); return v[3].value/1e4,v[2].value/1e4
n=lambda: os.path.getsize('build/runs/pc/frames.ft')//8
time.sleep(5); a=cpu(); f=n(); t=time.time(); time.sleep(S-7); b=cpu(); g=n(); u=time.time(); us,sy=b[0]-a[0],b[1]-a[1]; c=os.cpu_count()
print('  processor %.1f ms a frame (%.1f in the program, %.1f in the system), %.0f %% of %d logical processors, %.1f fps'%((us+sy)/(g-f),us/(g-f),sy/(g-f),(us+sy)/(u-t)/10/c,c,(g-f)/(u-t)))
P
timeout 60 python tools/bench/fight.py pc $S > build/runs/pc_fight.txt; wait; echo "$L: $(grep fps build/runs/pc_fight.txt | head -1) $(grep -a FATAL build/runs/pc/log.txt | head -1)"
