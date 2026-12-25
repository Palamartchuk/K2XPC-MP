# trophies.py NAME: the page TROPHIES and the pop-up in the main menu, steered with STEPS as in menucursor.py ('x,y' cursor, 'c' click, a word is a key or trophy/ID, ~s waits); NAME.png shows the
# game's pictures with what the port lays over them (KZ_SHOT's .ov files). SAVE: folder with a userdata; LANG_ID, H, EXE; further NAME=VALUE are variables. FULL=1 keeps each picture whole as well.
import os,sys,time,subprocess,shutil,re,glob
from PIL import Image
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); S=os.environ.get('SAVE','build/runs/usr/userdata'); shutil.copytree(S+'/dev_hdd0',r+'/userdata/dev_hdd0'); [shutil.copy(x,r+'/userdata') for x in glob.glob(S+'/*.txt')]
H=os.environ.get('H','720'); env=dict(os.environ,KZ_FAST_START='1',KZ_GPU_CACHE='build/cache_svc',KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_MENU_LOG='1',KZ_SHOT='4',KZ_SHOT_DIR=r+'/shots')
if os.environ.get('WINDOW'): del env['KZ_NO_WINDOW']
if H!='0': env['KZ_HEIGHT']=H # 0: what the save's port_settings.txt says, with its ASPECT RATIO
if os.environ.get('FPS','60')!='0': env['KZ_FPS']=os.environ.get('FPS','60')
for a in sys.argv[2:]: k,v=a.split('=',1); env[k]=v
if os.environ.get('PAD'): open(r+'/pad.txt','w').close(); env['KZ_PAD_LIVE']=r+'/pad.txt' # steps like pad:right are a controller's
open(r+'/kbm.txt','w').close(); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=open(r+'/log.txt','wb'),stderr=subprocess.STDOUT,env=env)
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def wait(s,l):
    t=time.time()
    while time.time()-t<l:
        if p.poll() is not None: print('ended early',re.findall('FATAL.*',text())[:1]); sys.exit(1)
        if s in text(): return
        time.sleep(.05)
    print('never:',s)
def over(f): # the game's picture f with the port's overlays
    im=Image.open(f).convert('RGB'); w,h=im.size; ov=f[:-4]+'.ov'
    if not os.path.exists(ov): return im
    k=min(w/1280,h/720); x0=(w-1280*k)/2; y0=(h-720*k)/2; m=max(4,h*3//100); sheet=None
    def img(q): d=open(q,'rb').read(); return Image.open(q)
    toasts=sorted(glob.glob(r+'/shots/toast*.bmp'))
    for l in open(ov):
        v=[float(x) for x in l.split()]; page,x,y,W,HH,a,b,c,d,sx,sy,fade=v
        if page:
            if sheet is None: sheet=Image.open(r+'/shots/sheet.bmp').convert('RGB') if os.path.exists(r+'/shots/sheet.bmp') else False
            if not sheet: continue
            X,Y=round(x0+x*k),round(y0+y*k); box=(max(X,round(x0+a*k)),max(Y,round(y0+b*k)),min(X+int(W),round(x0+c*k)),min(Y+int(HH),round(y0+d*k)))
            if box[2]<=box[0] or box[3]<=box[1]: continue
            s=sheet.crop((int(sx)+box[0]-X,int(sy)+box[1]-Y,int(sx)+box[2]-X,int(sy)+box[3]-Y)); bg=im.crop(box); im.paste(Image.blend(s,bg,fade),box[:2])
        elif toasts:
            t=Image.open(toasts[-1]).convert('RGB'); X=w-m-int(W)+round(x); im.paste(Image.blend(t,im.crop((X,m,X+t.width,m+t.height)),max(fade,.2)),(X,m))
    return im
P=[]; SKIP=int(os.environ.get('SKIP','0'))
def pic():
    f=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); P.append(over(f[-3])); os.environ.get('KEEP') or [os.remove(x) for x in f[:-10]]
try:
    wait('lets the film be skipped',60); put('escape'); time.sleep(.15); put(''); time.sleep(.5); put('enter'); time.sleep(.15); put(''); wait('movie: closed',10); time.sleep(2.6); put('enter'); time.sleep(.15); put(''); time.sleep(2.5); pic()
    last='cursor/640/700'
    for st in os.environ.get('STEPS','').split():
        w,_,a=st.partition('~')
        if ',' in w: last='cursor/'+w.replace(',','/'); put(last)
        elif w[:4]=='pad:': f=r+'/pad.txt'; open(f,'w').write(w[4:]); time.sleep(.12); open(f,'w').close()
        elif w[:4]=='set:': open(env['KZ_SET_LIVE'],'w').write(w[4:].replace('=',' ').replace(';','\n')+'\n') # set:cheat_elite=1;msaa=2: settings, with KZ_SET_LIVE=file
        elif w=='c': put(last+' mouse1'); time.sleep(.1); put(last)
        elif '*' in w: # word*N: that often, one picture
            for _ in range(int(w.split('*')[1])): put(w.split('*')[0]); time.sleep(.07); put(''); time.sleep(.07)
        else: put(w); time.sleep(.12); put('')
        time.sleep(float(a or .5)); pic()
finally:
    put('quit'); time.sleep(.3)
    try: p.wait(12)
    except subprocess.TimeoutExpired: p.kill()
P=P[SKIP:]; C=int(os.environ.get('COLS','3')); w=int(os.environ.get('W','640')); h=round(w*P[0].height/P[0].width); o=Image.new('RGB',(w*C,h*-(-len(P)//C)))
for i,x in enumerate(P): o.paste(x.resize((w,h),Image.LANCZOS),(w*(i%C),h*(i//C)))
o.save('build/runs/%s.png'%name)
if os.environ.get('FULL'): [x.save('build/runs/%s_%d.png'%(name,i)) for i,x in enumerate(P)]
t=text(); print('\n'.join(re.findall(r'.*(?:stays as|trophy|FATAL).*',t)[:40]))
