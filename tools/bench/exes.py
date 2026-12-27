"""exes.py NAME=EXE ..: K2XPC.exe files in turn (each with the installed game module and a shader cache of its own), at the start of a mission, standing still, in a real window: frame rate, what the graphics card and the processor do.
SETTINGS: lines of port_settings.txt, apart by ';'. M, S: mission and section (0 1). LEN: seconds measured (10). TURNS: how often all of them (1). ENVS: "A=1 B=2" for all"""
import ctypes as C,os,re,shutil,subprocess,sys,time
import numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); G=os.environ.get; L=float(G('LEN','10')); K=C.windll.kernel32; K.GetProcessTimes.argtypes=[C.c_void_p]+[C.c_void_p]*4
S=G('SETTINGS','display 1;aspect 1;resolution 1440;fps -1;counter 1;fov 110;weapon_fov 70;aim_fov 70;msaa 0;lod 300;post_resolution 1440;input_delay 0;vibration 0'); mod=os.path.abspath('build/package/K2XPC/game/k2xpc_game.dll')
def one(n,exe,xs):
    c='build/runs/cache_'+n; os.path.isdir(c) or shutil.copytree('build/cache_svc',c); r='build/runs/x_'+n; o='build/runs/x_%s.txt'%n
    x=['KZ_GAME_MODULE='+mod] if 'K2XPC' in exe else []; q=subprocess.Popen([sys.executable,'tools/bench/section.py','x_'+n,G('M','0'),G('S','1'),'KZ_NO_WINDOW=0','KZ_GPU_CACHE='+c]+x+xs+G('ENVS','').split(),env=dict(os.environ,EXE=exe,SETTINGS=S,FPS='-1',H='1440',SHOT=G('SHOT','60'),KEEP='1',LIFE=str(L+12)),stdout=open(o,'w'),stderr=subprocess.STDOUT); t=time.time()
    try:
        while 'playing at' not in open(o).read():
            if q.poll() is not None or time.time()-t>80: print(n,'did not start:',open(o).read()[-200:]); return
            time.sleep(.2)
        time.sleep(4); pid=int(subprocess.run(['powershell','-NoProfile','-Command',"(Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*x_%s*' -and $_.Name -match 'k2xpc|kz2' } | Select-Object -First 1).ProcessId"%n],capture_output=True,text=True).stdout or 0); h=K.OpenProcess(0x1000,False,pid)
        def cpu(): v=[C.c_uint64() for _ in range(4)]; K.GetProcessTimes(h,*[C.byref(z) for z in v]); return (v[2].value+v[3].value)/1e4
        N=lambda:os.path.getsize(r+'/frames.ft')//8; a,c0,t0=N(),cpu(),time.time(); g=[]
        while time.time()-t0<L: g.append(float(subprocess.run(['nvidia-smi','--query-gpu=utilization.gpu','--format=csv,noheader,nounits'],capture_output=True,text=True).stdout)); time.sleep(.4)
        b,c1,t1=N(),cpu(),time.time(); f=np.diff(np.fromfile(r+'/frames.ft',np.uint64)[a:b].astype(float))/1e6; f=f[f<30]; T=open(r+'/log.txt',errors='ignore').read()
        print('%-8s %6.1f fps, median %.2f ms, 99 %% %.2f | graphics card %.0f %% | processor %.1f ms a frame, %.1f cores | %s'%(n,1e3/f.mean(),np.median(f),np.percentile(f,99),np.mean(g),(c1-c0)/max(b-a,1),(c1-c0)/(t1-t0)/1e3,(re.findall(r'(\d+) draws',T) or ['?'])[-1]+' draws'),flush=True)
    finally:
        for _ in range(60):
            try: open(r+'/kbm.txt','w').write('quit'); break
            except OSError: time.sleep(.05)
        try: q.wait(25)
        except subprocess.TimeoutExpired: q.kill()
for _ in range(int(G('TURNS','1'))):
    for a in sys.argv[1:]: n,e=a.split('=',1); e,*xs=e.split('+'); one(n,e,xs)
