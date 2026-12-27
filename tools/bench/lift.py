# lift.py RUN: takes the player through the interrogation part by placing them on the level's own markers, then presses the lift button for real; prints where Rico and Natko are
import sys,time; sys.path.insert(0,'tools/bench'); from lua import run
n=sys.argv[1]; r='build/runs/%s/'%n; T=time.time()
def put(s):
    for _ in range(100):
        try: open(r+'kbm.txt','w').write(s); return
        except OSError: time.sleep(.005)
ST="local function a(h) if not h then return '-' end return tostring(h:GetAIAreaName())..' d'..tostring(h:GetDistanceToPlayer())..' hp'..tostring(h:GetHealth())..(h:IsInTrigger('T_Airlock') and ' AIRLOCK' or '')..(h:IsInTrigger('T_NatkoCheck') and ' chk' or '') end local p=GetPlayer() "
def st():
    s=run(n,ST+"return S06_Interogation.currentStateID..' '..S06_Interogation.currentState.name..' | me '..(p and tostring(p:GetAIAreaName()) or 'dead')..' | rico '..a(Rico)..' | natko '..a(Natko)..' | lift '..tostring(elevatorState)..' hacked '..tostring(doorHacked)"); print('%4.0f'%(time.time()-T),s,flush=True); return s or ''
def go(m): run(n,"GetPlayer():PlaceOnMarker('%s') return 1"%m)
def until(ids,limit,places=()):
    t=time.time(); k=0
    while time.time()-t<limit:
        s=st()
        if s.split(' ')[0] in ids: return True
        if places: go(places[k%len(places)]); k+=1
        time.sleep(1.5)
    return False
if __name__=='__main__':
    for _ in range(6):
        if st().split(' ')[0]!='23': break
        put('enter'); time.sleep(.2); put(''); time.sleep(1.5)
    print('intro over',until(['7'],25,['MM_INIT_RICO','MM_INIT_NATKO'])); print('bots',until(['67340','8','67336'],20,['MM_RUSH1','MM_GROUP1_2','MS_HGH_GROUP1']))
    print('second',until(['67336','16','67338','67344'],25,['MM_GROUP1_2','MS_HGH_GROUP1','MS_HGH_GROUP1B1','MM_RUSH1'])); print('upper',until(['67344','67346','67343'],40,['MM_GROUP2','MM_GROUP2_2','MS_HGH_GROUP2','MM_GARZAHOLD1','MM_RICOHOLD1','M_S6_3M1']))
