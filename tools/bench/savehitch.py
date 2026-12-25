"""ACT="script;script" (instead of N checkpoints: these, one after another; S:NAME streams that section in). savehitch.py NAME [N] [GAP]: in a running section.py game (KZ_LUA_LIVE=build/runs/NAME/lua.txt) makes N checkpoints (gGame:CreateSaveGame) and prints the frames around each: the usual frame, the longest ones and when they came after the call, beside the log's save lines"""
import os,re,sys,time; import numpy as np; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..')); import lua
n=sys.argv[1]; N=int((sys.argv+[0,6])[2] if len(sys.argv)>2 else 6); G=float(sys.argv[3] if len(sys.argv)>3 else 4); r='build/runs/%s/'%n; log=lambda:open(r+'log.txt',errors='ignore').read(); K=[]
A=[('gModule:LoadSection("%s")'%x[2:] if x[:2]=='S:' else 'gModule:HintSection("%s")'%x[2:] if x[:2]=='H:' else x)+' return "done"' for x in os.environ['ACT'].split(';')] if os.environ.get('ACT') else ['gGame:CreateSaveGame() return "saved"']*N
for x in A: b=len(log()); a=lua.run(n,x); time.sleep(G); K.append((x[:44],log()[b:]))
q=np.fromfile(r+'frames.ft',dtype='<u8')/1e6; L=log(); d=np.diff(q)
F=[(int(a),int(b)) for a,b in re.findall(r'(\d+) \[\w+\] gpu: last \d+ frames.*?flip (\d+)',L)]; off=np.median([q[min(f,len(q))-1]-t for t,f in F if f<=len(q)]) # the log's clock against the frames'
for a,t in K:
    s=[(int(x),y) for x,y in re.findall(r'(?m)^\s*(\d+) \[\w+\] (.*)$',t)]; l=[x for x,y in s if 'lua:' in y]
    if not l: print('no answer',a); continue
    c=l[0]+off; m=(q[1:]>c-100)&(q[1:]<c+G*1000-200); b=(q[1:]>c-1500)&(q[1:]<c-100); e=q[1:][m]-c; w=d[m]; o=np.argsort(-w)[:5]
    print(a,'\n   usual %.1f, longest before %.1f | after the call:'%(np.median(d[b]),d[b].max()),', '.join('%.0f ms at +%.0f'%(w[k],e[k]) for k in sorted(o)),'|',' '.join('+%d %s'%(x-l[0],y.split(': ')[1][:26]) for x,y in s if 'save data' in y)[:400])
