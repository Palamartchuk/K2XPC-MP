# walk.py RUN: kills every enemy the script knows, waits upstairs until Rico has come, walks (no teleport) from the hack panel into the airlock
import sys,os,time,re,math; sys.path.insert(0,'tools/bench'); import lift
n=lift.n; run=lambda s: lift.run(n,s); T=time.time()
KILL="local k,l=0,0 local function K(m) if m then l=l+1 if not m:IsDead() then m:Kill() k=k+1 end end end for _,n in ipairs({'staticGroup1','rushGroup','staticGroup2'}) do local g=S06_Interogation[n] if g then for i=g:GetSize()-1,0,-1 do K(g:GetMember(i)) end end end for _,n in ipairs({'controlGroup','sentryBots','sentryBotsFinal'}) do local e=S06_Interogation[n] if e then AIEmitterSetEnabled(e,false) for _,m in pairs(AIEmitterGetSpawnedAI(e) or {}) do K(m) end end end return 'listed '..l..' killed '..k"
def me(): return [float(x) for x in re.findall(r'\] me (\S+) (\S+) (\S+) looking (\S+)',open('build/runs/%s/log.txt'%n,errors='ignore').read())[-1]]
if __name__=='__main__':
    print(run(KILL)); lift.go('MM_NATKOHACK'); t=time.time()
    while time.time()-t<float(os.environ.get('W','30')):
        s=lift.st()
        if 'hacked true' in s and re.search(r'rico (areaControl|AirlockHold)|rico \S+ d[0-8]\.',s): break
        time.sleep(2.5)
    print('now walking from',me())
    best=None
    for k in range(14):
        a=me(); tx,ty=-544.0,116.25; d=math.hypot(tx-a[0],ty-a[1])
        if d<1.2: break
        lift.put('w' if k%2==0 else best or 'w'); time.sleep(.35); lift.put(''); time.sleep(.35); b=me(); e=math.hypot(tx-b[0],ty-b[1])
        if e>d-.2: # wrong way: try the other keys
            for w in 'asd':
                lift.put(w); time.sleep(.35); lift.put(''); time.sleep(.35); c=me(); f=math.hypot(tx-c[0],ty-c[1])
                if f<e-.2: best=w; break
                e=f
    print('at',me()); t=time.time()
    while time.time()-t<22:
        if lift.st()[:5] in ('67352','67348','67356','67359','67358','62236','62237','67353','67357'): print('THROUGH'); break
        time.sleep(2.5)
