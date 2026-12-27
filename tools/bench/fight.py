# fight.py NAME SECONDS ["keys;keys;.."]: drives a game that section.py started (with KZ_LUA_LIVE=build/runs/NAME/lua.txt): the player cannot die, walks and shoots; tells the frame rate and ends it
import sys,os,time,struct,re
name,L=sys.argv[1],float(sys.argv[2]); W=(sys.argv[3] if len(sys.argv)>3 else 'mouse1;mouse1 a;mouse1;mouse1 d').split(';'); r='build/runs/'+name
def put(f,s):
    open(r+f+'.n','w').write(s)
    for _ in range(100): # the game may be reading it
        try: os.replace(r+f+'.n',r+f); return
        except OSError: time.sleep(.01)
put('/lua.txt','GetPlayer():SetInvulnerable(true) return "ready"\n'); time.sleep(2)
fr=lambda:[x[0] for x in struct.iter_unpack('<Q',(lambda d:d[:len(d)//8*8])(open(r+'/frames.ft','rb').read()))]
a=len(fr()); t=time.time(); k=0
while time.time()-t<L: put('/kbm.txt',W[k%len(W)]); k+=1; time.sleep(.6)
f=fr()[a:]; d=sorted((y-x)/1e6 for x,y in zip(f,f[1:])); put('/kbm.txt','quit')
if d: print('%s: %.1f fps; median %.1f ms, 95 %% %.1f, longest %.1f'%(name,1000*len(d)/sum(d),d[len(d)//2],d[int(len(d)*.95)],d[-1]))
time.sleep(1.5); T=open(r+'/log.txt',errors='ignore').read()
for l in T.split('\n'):
    if re.search('native |FATAL|lua:|SPU:|fatal',l): print(l[:900])
