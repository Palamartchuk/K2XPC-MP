# padplay.py NAME "word&word~hold~after" .. : the controller's words of KZ_PAD_LIVE in a game that section.py left running (it needs KZ_PAD_LIVE=build/runs/NAME/pad.txt); "!x" a picture; prints what the log says meanwhile
import sys,time,glob,re,cv2
r='build/runs/%s/'%sys.argv[1]; F=[]
def put(s):
    for _ in range(100):
        try: open(r+'pad.txt','w').write(s); return
        except OSError: time.sleep(.005)
def text(): return open(r+'log.txt',errors='ignore').read()
for st in sys.argv[2:]:
    if st[0]=='=': put(st[1:].replace('&',' ')); time.sleep(.5); continue # held from now on; "=" lets go
    if st[0]=='!': time.sleep(.3); f=r+st[1:]+'.png'; cv2.imwrite(f,cv2.imread(sorted(glob.glob(r+'shots/[0-9]*.bmp'))[-2])); continue
    w,h,a=(st.split('~')+['.15','.3'])[:3] if st.count('~')<2 else st.split('~'); n=len(text()); put(w.replace('&',' ').replace('.','')); time.sleep(float(h)); put(''); time.sleep(float(a))
    said=[re.sub(r'^.*?\] ','',l) for l in text()[n:].splitlines() if re.search(r'asked: function| me |wrong$|asked: \w+ function|weapon |controller|kbm: ',l)]; print(st,'->',' | '.join(said)[:300])
