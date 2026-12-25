# skirrules.py NAME [ENV=VALUE ..]: SKIRMISH's setup page, windowless. RULES="body_count 0;bots 16" writes userdata/skirmish.txt first. STEPS: keys on the page ('down', 'right*20' twenty times, '=x' a picture), then with START=seconds it starts the match
# and lets it run that long. The log has what the page handed to the engine ("script: set .."). NAME.png: the pictures. SAVE: the userdata to copy, e.g. of a run that chose another language. MENU=300/340 opens another entry of the main menu (PC SETTINGS).
import os,sys,time,subprocess,shutil,re,glob
from PIL import Image
os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..'))
name=sys.argv[1]; r='build/runs/'+name; shutil.rmtree(r,ignore_errors=True); os.makedirs(r+'/shots'); os.makedirs(r+'/userdata'); shutil.copytree(os.environ.get('SAVE','build/runs/usr/userdata')+'/dev_hdd0',r+'/userdata/dev_hdd0')
if os.environ.get('RULES'): open(r+'/userdata/skirmish.txt','w').write(os.environ['RULES'].replace(';','\n')+'\n')
if os.environ.get('SETTINGS'): open(r+'/userdata/port_settings.txt','w').write(os.environ['SETTINGS'].replace(';','\n')+'\n')
env=dict(os.environ,KZ_GPU_CACHE='build/cache_svc',KZ_HEIGHT=os.environ.get('H','720'),KZ_FPS=os.environ.get('FPS','60'),KZ_NO_WINDOW='1',KZ_MUTE='1',KZ_KBM_LIVE=r+'/kbm.txt',KZ_KBM_LOG='1',KZ_LOG_TIME='1',KZ_LUA_LOG='1',KZ_SHOT='6',KZ_SHOT_DIR=r+'/shots')
for a in sys.argv[2:]: k,v=a.split('=',1); env[k]=v
if os.environ.get('NOFIX'): env.pop('KZ_FPS'); env.pop('KZ_HEIGHT') # nothing from outside: the port's own first start, and settings are saved
open(r+'/kbm.txt','w').close(); p=subprocess.Popen([os.path.abspath(os.environ.get('EXE','build/svc/kz2.exe')),'../BCES00081/USRDIR/EBOOT.elf',r+'/userdata'],stdout=open(r+'/log.txt','wb'),stderr=subprocess.STDOUT,env=env)
text=lambda:open(r+'/log.txt',errors='ignore').read()
def put(s):
    for _ in range(100):
        try: open(r+'/kbm.new','w').write(s); os.replace(r+'/kbm.new',r+'/kbm.txt'); return # in one go: the game must not read it half written
        except OSError: time.sleep(.005)
def key(w,a): put(w); time.sleep(.09); put(''); time.sleep(a)
def wait(s,l):
    t=time.time()
    while time.time()-t<l:
        if p.poll() is not None: print(name,'ended early',re.findall('FATAL.*',text())[:1]); return
        if s in text(): return
        time.sleep(.05)
    print(name,'never:',s)
P=[]
def pic():
    f=sorted(glob.glob(r+'/shots/[0-9]*.bmp'))
    if len(f)<2: return
    P.append(Image.open(f[-2]).convert('RGB')); [os.remove(x) for x in f[:-8]]
try:
    wait('lets the film be skipped',60); key('escape',.5); key('enter',0); wait('movie: closed',10); time.sleep(1.5); key('enter',2.5); MENU=os.environ.get('MENU'); put('cursor/'+(MENU or '300/282')); time.sleep(.6); key('enter',2)
    for st in os.environ.get('STEPS','=').split():
        w,_,n=st.partition('*')
        if w[0]=='=': time.sleep(.45); pic(); continue
        if w[0]=='~': time.sleep(float(w[1:])); continue
        if '/' in w: put('cursor/'+w); time.sleep(.25); put('cursor/'+w+' mouse1'); time.sleep(.09); put('cursor/'+w); time.sleep(.2); continue # '300/414': a click there
        for _ in range(int(n or 1)): key(w,.11)
    if os.environ.get('START'):
        key('enter',1); end=time.time()+float(os.environ['START']); k=0
        if os.environ.get('AFTER'): # once the level is there (faction, lobby, match): '~4' waits, 'tab=' a picture with the key held, '=' a picture, a word is a key
            t=time.time()
            while time.time()-t<30 and 'SYNCING CLIENTS' not in text(): time.sleep(.2)
            for w in os.environ['AFTER'].split():
                f=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); [os.remove(x) for x in f[:-8]]
                if w[0]=='~':
                    e2=time.time()+float(w[1:])
                    while time.time()<e2: time.sleep(.5); f=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); [os.remove(x) for x in f[:-8]]
                elif w=='=': pic()
                elif w[-1]=='=': put(w[:-1]); time.sleep(1); pic(); put('')
                else: key(w,.3)
        while time.time()<end and p.poll() is None:
            time.sleep(1); k+=1; f=sorted(glob.glob(r+'/shots/[0-9]*.bmp')); [os.remove(x) for x in f[:-8]]
            if k%int(os.environ.get('EVERY','10'))==0: pic()
finally:
    if p.poll() is not None: print(name,'had ended',p.returncode)
    put('quit'); time.sleep(.3)
    try: p.wait(12)
    except subprocess.TimeoutExpired: p.kill()
w=int(os.environ.get('W','640')); h=w*9//16; o=Image.new('RGB',(w*3,h*max(1,-(-len(P)//3))))
for i,x in enumerate(P): x=x.resize((w,h)); o.paste(x,(w*(i%3),h*(i//3)))
o.save('build/runs/%s.png'%name); shutil.rmtree(r+'/shots',ignore_errors=True)
t=text(); print(name,*[l for l in t.splitlines() if re.search('stays|cannot|skirmish|FATAL|lua error|Lua|script error',l)][:12],sep='\n  ')
