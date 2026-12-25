"""saturation.py NAME [ENV=..]: in a real window (Corinth Sands, standing still), each saturation next to 100 % just before it: how much stronger the colours became (should be the setting), what the brightness did (should stay), whether the picture moved. NAME.png"""
import ctypes,os,re,subprocess,sys,time
from ctypes import wintypes as w
import cv2,numpy as np
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); name=sys.argv[1]; r='build/runs/'+name; T='build/runs/l_'+name; os.makedirs(T,exist_ok=True); SET=T+'/set.txt'; open(SET,'w').close()
u=ctypes.windll.user32; g=ctypes.windll.gdi32; u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); u.GetDC.restype=g.CreateCompatibleDC.restype=g.CreateCompatibleBitmap.restype=ctypes.c_void_p
g.CreateCompatibleBitmap.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_int]; g.CreateCompatibleDC.argtypes=[ctypes.c_void_p]; g.SelectObject.argtypes=[ctypes.c_void_p]*2; u.PrintWindow.argtypes=[w.HWND,ctypes.c_void_p,w.UINT]; g.GetDIBits.argtypes=[ctypes.c_void_p,ctypes.c_void_p,w.UINT,w.UINT,ctypes.c_void_p,ctypes.c_void_p,w.UINT]; g.DeleteObject.argtypes=g.DeleteDC.argtypes=[ctypes.c_void_p]; u.ReleaseDC.argtypes=[w.HWND,ctypes.c_void_p]
env=dict(os.environ,FPS=os.environ.get('FPS','60'),H=os.environ.get('H','720'),KEEP='1',SHOT='15',LIFE='90',SETTINGS=os.environ.get('SETTINGS','display 0;film_grain 0;cheat_god 1')); out=open(T+'/out.txt','w')
q=subprocess.Popen([sys.executable,'tools/bench/section.py',name,os.environ.get('M','0'),os.environ.get('S','1'),'KZ_NO_WINDOW=0','KZ_SET_LIVE='+SET]+sys.argv[2:],env=env,stdout=out,stderr=out)
def put(f,s):
    for _ in range(300):
        try: open(f+'.n','w').write(s); os.replace(f+'.n',f); return
        except OSError: time.sleep(.005)
def grab():
    H=[]
    def f(h,_):
        b=ctypes.create_unicode_buffer(200); u.GetWindowTextW(h,b,200)
        if u.IsWindowVisible(h) and b.value.startswith('Killzone 2 -'): H.append(h)
        return True
    u.EnumWindows(ctypes.WINFUNCTYPE(ctypes.c_bool,w.HWND,w.LPARAM)(f),0); c=w.RECT(); u.GetClientRect(H[0],ctypes.byref(c)); W,Y=c.right,c.bottom
    d=u.GetDC(None); m=g.CreateCompatibleDC(d); b=g.CreateCompatibleBitmap(d,W,Y); g.SelectObject(m,b); u.PrintWindow(H[0],m,3); bi=(ctypes.c_uint32*10)(40,W,(-Y)&0xFFFFFFFF,1|32<<16,0,0,0,0,0,0); buf=ctypes.create_string_buffer(W*Y*4); g.GetDIBits(m,b,0,Y,buf,bi,0); g.DeleteDC(m); g.DeleteObject(b); u.ReleaseDC(None,d)
    return np.frombuffer(buf,np.uint8).reshape(Y,W,4)[:,:,:3].copy()
def formula(a,s): # glsl/saturation.frag
    a=a.astype(np.float32)/255; y=(a@K)[...,None]; d=(a-y)*s; room=np.where(d<0,y,1-y)/np.maximum(np.abs(d),1e-6); return (y+d*np.minimum(1,room.min(2,keepdims=True)))*255
X=os.environ.get('EXTRA','').replace(';','\n'); X+='\n' if X else ''; P=[]; K=np.array([.0722,.7152,.2126],np.float32)
try:
    t=time.time()
    while 'playing at' not in open(T+'/out.txt').read() and q.poll() is None and time.time()-t<80: time.sleep(.3)
    while os.environ.get('PLAY') and time.time()-t<80 and not re.search(r'\] me (?!0\.00 0\.00)',open(r+'/log.txt',errors='ignore').read()): time.sleep(.3)
    time.sleep(7 if os.environ.get('PLAY') else .3)
    for v in [int(x) for x in os.environ.get('V','101 0 50 125 150 200 100').split()]:
        put(SET,X+'saturation 100\n'); time.sleep(.25); a=grab(); put(SET,X+'saturation %d\n'%v); time.sleep(.2); b=grab(); A,B=[cv2.GaussianBlur(x.astype(np.float32),(0,0),6) for x in (a,b)]; ya,yb=A@K,B@K; ca,cb=A-ya[...,None],B-yb[...,None]
        ok=(ya>40)&(ya<200)&(np.abs(ca).max(2)<25); s,k=cv2.phaseCorrelate(ya*1,yb*1); print('%3d %%: colours x %.3f, brightness x %.3f, moved %+.2f %+.2f, size %s, against the formula %.2f, 99 %% below %.0f'%(v,(ca[ok]*cb[ok]).sum()/(ca[ok]**2).sum(),(ya[ok]*yb[ok]).sum()/(ya[ok]**2).sum(),*s,b.shape[1::-1],*(lambda D,k=int(b.shape[0]*.18),m=int(b.shape[0]*.66):(D[k:m].mean(),np.percentile(D[k:m],99)))(np.abs(formula(a,v/100)-b))),flush=True); c=cv2.resize(b,(640,b.shape[0]*640//b.shape[1])); cv2.putText(c,'%d %%'%v,(20,330),0,1,(255,255,255),2); P.append(c); a=cv2.resize(a,(640,b.shape[0]*640//b.shape[1])); os.environ.get('PAIRS') and P.append(a)
finally: put(r+'/kbm.txt','quit')
while len(P)%4: P.append(np.zeros_like(P[0]))
cv2.imwrite('build/runs/%s.png'%name,np.vstack([np.hstack(P[i:i+4]) for i in range(0,len(P),4)])); L=open(r+'/log.txt',errors='ignore').read(); print(re.findall('FATAL.*|.*[Vv]alidation.*',L)[:4])
