# padcheck.py NAME [button ..]: presses each button of the controller in a game that section.py left running with KZ_PAD_CHECK=1 and CUSTOM CONTROLS on, and compares the actions that go down with userdata/controller.txt
import sys,time,re
r='build/runs/%s/'%sys.argv[1]; names=open('build/runs/fnames.txt').read().split(); B='triangle circle cross square l2 r2 l1 r1 select l3 r3 up right down left'.split(); want=sys.argv[2:] or B
bind={}
for l in open(r+'userdata/controller.txt'):
    w=l.split()
    if len(w)==2 and w[0] in names: bind[w[0]]=w[1].lower()
def put(s):
    for _ in range(100):
        try: open(r+'pad.txt','w').write(s); return
        except OSError: time.sleep(.005)
text=lambda:open(r+'log.txt',errors='ignore').read(); bad=0; seen={}
for b in want:
    n=len(text()); put(b); time.sleep(.3); put(''); time.sleep(.45)
    for f in map(int,re.findall(r'asked: function (\d+) is down',text()[n:])):
        k=bind.get(names[f]); ok=k==b or k is None; seen[f]=b; bad+=not ok; print('  %-9s %-22s %s'%(b,names[f],'' if ok and k else 'not in the file' if ok else 'WRONG, it is on '+k))
print(sys.argv[1],len(seen),'actions,',bad,'on a wrong button')
