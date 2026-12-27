# coverat.py NAME X/Y/FACING ..: in a game started with secrun.sh: walks to each cover spot (spots.sh lists them), holds COVER facing it and away from it; GPU time by pass and pictures (GitHub issue 110)
import sys,time,re,glob,shutil,os,math
from PIL import Image,ImageDraw
n=sys.argv[1]; r='build/runs/%s/'%n; pics=[]
def put(s):
    for _ in range(50):
        try: open(r+'kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
def me(): m=re.findall(r'\] me (\S+) (\S+) (\S+) looking (\S+)',open(r+'log.txt',errors='ignore').read()); return [float(x) for x in m[-1]]
def state(name):
    time.sleep(2.2); f=max(glob.glob(r+'p.txt*'),key=os.path.getmtime); shutil.copy(f,r+name+'.txt'); L=open(f).read().split('\n'); g=lambda k: sum(float(l.split()[0]) for l in L[1:] if k in l)
    s='%-10s %s | final %.2f far %.2f post %.2f | %s'%(name,L[0],g('post FINAL'),g('post FAR'),g('post '),me()); print(s); sys.stdout.flush()
    for q in sorted(glob.glob(r+'shots/[0-9]*.bmp'))[-2:-6:-1]:
        try: x=Image.open(q).convert('RGB').resize((640,360)); break
        except OSError: x=None
    if x: ImageDraw.Draw(x).text((6,4),s,fill=(255,255,0)); pics.append(x)
for i,a in enumerate(sys.argv[2:]):
    x,y,d=map(float,a.split('/')); t=time.time()
    while time.time()-t<9: # me() is renewed once in 1.1 s
        put('goto/%g/%g'%(x,y)); time.sleep(.6); p=me()
        if math.hypot(p[0]-x,p[1]-y)<1.1: break
    put(''); time.sleep(.2); state('s%d_there'%i)
    for k in (0,180):
        q=math.radians(d+k); put('face/%.2f/%.2f'%(x+50*math.sin(q),y+50*math.cos(q))); time.sleep(1); put('w c'); time.sleep(.35); put('c'); time.sleep(.6); state('s%d_%d'%(i,k)); put(''); time.sleep(.3)
put('quit'); o=Image.new('RGB',(1920,360*-(-len(pics)//3)))
for i,x in enumerate(pics): o.paste(x,(i%3*640,i//3*360))
o.save('build/runs/%s.png'%n)
