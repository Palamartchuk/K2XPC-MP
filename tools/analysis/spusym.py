"""spusym.py PROG FUNC LOOPS [FROM]: what a straight SPU loop computes. Runs the instructions of a function (build/runs/allspu.pkl: {program: {function: [(address, text)]}}) with symbols instead of numbers, following
its backward branch LOOPS times, and prints every value that the last iteration stores, as a list of steps (each value once). For writing a native version of it (docs/NATIVE.md)."""
import pickle,re,sys,struct
prog,fn,loops=sys.argv[1],sys.argv[2],int(sys.argv[3]); L=pickle.load(open('build/runs/allspu.pkl','rb'))[prog][fn]; at={int(a,16):i for i,(a,t) in enumerate(L)}
img=open('../BCES00081/USRDIR/EBOOT.elf','rb').read(); T=open('build/v129/spu/%s_table.cpp'%prog).read(); m=re.search(r'"%s", "[^"]*", 0x([0-9a-f]+), 0x([0-9a-f]+), 0x([0-9a-f]+)'%prog,T); ea,base,size=(int(x,16) for x in m.groups()); FO=ea-0x10000-base
def const(a): return struct.unpack('>4I',img[FO+a:FO+a+16])
nodes={}; names=[]
def N(*k):
    if k not in nodes: nodes[k]=len(names); names.append(k)
    return ('n',nodes[k])
def C(v): return ('c',v&0xffffffff)
def isc(x): return x[0]=='c'
def add(x,v):
    if isc(x): return C(x[1]+v)
    k=names[x[1]]
    if k[0]=='+' and isc(k[2]): return add(k[1],k[2][1]+v)
    return N('+',x,C(v)) if v&0xffffffff else x
R={r:[N('r%d.%d'%(r,w)) for w in range(4)] for r in range(128)}; stores=[]; out=[]
def byte(q,b):
    w=q[b>>2]
    if isc(w): return ('c',w[1]>>(24-8*(b&3))&255)
    k=names[w[1]]
    if k[0]=='bytes': return k[1+(b&3)]
    return ('b',w[1],b&3)
def word(bs):
    if all(b[0]=='c' for b in bs): return C(bs[0][1]<<24|bs[1][1]<<16|bs[2][1]<<8|bs[3][1])
    if all(b[0]=='b' and b[1]==bs[0][1] and b[2]==i for i,b in enumerate(bs)): return ('n',bs[0][1])
    return N('bytes',*bs)
def shuf(a,b,c):
    p=[byte(c,i) for i in range(16)]
    if any(x[0]!='c' for x in p): return [N('shufb%d'%w,*a,*b,*c) for w in range(4)]
    o=[]
    for x in p:
        v=x[1]; o.append(('c',0) if v>>6==2 else ('c',255) if v>>5==6 else ('c',128) if v>>5==7 else byte(b if v&16 else a,v&15))
    return [word(o[i:i+4]) for i in range(0,16,4)]
def load(addr): return [N('mem',addr,w) for w in range(4)]
i=0; n=0; mem={}
F={'fa':'+f','fs':'-f','fm':'*f','a':'a','and':'and','or':'or','ceq':'ceq','fcgt':'>f','xor':'xor','rotm':'rotm','shl':'shl','sf':'sf','nor':'nor','andc':'andc','cgt':'cgt','fceq':'==f'}
while i<len(L):
    a,t=L[i]; a=int(a,16); i+=1; p=t.split(None,1); op=p[0]; x=[y.strip() for y in p[1].split(',')] if len(p)>1 else []; g=lambda k:R[int(x[k][1:])]; im=lambda k:int(x[k],0)
    if op in('nop','lnop','hbr','hbrr'): continue
    if op in('brnz','brz','br','brhnz'):
        d=int(x[-1],16)
        if d<=a:
            n+=1
            if n<loops: i=at[d]; stores.append(None)
            continue
        out.append('?? forward branch %x %s'%(a,t)); continue
    if op=='bi': break
    d=int(x[0][1:]) if x[0][0]=='$' else None
    def bin3(nm): R[d]=[N(nm,g(1)[w],g(2)[w]) for w in range(4)]
    if op=='ai': R[d]=[add(v,im(2)) for v in g(1)]
    elif op=='il': v=im(1); v=v-65536 if v>=32768 else v; R[d]=[C(v)]*4
    elif op=='ila': R[d]=[C(im(1))]*4
    elif op=='ilhu': R[d]=[C(im(1)<<16)]*4
    elif op=='iohl': R[d]=[C(v[1]|im(1)) for v in R[d]]
    elif op=='fsmbi': v=im(1); R[d]=[C(sum(255<<(24-8*b) for b in range(4) if v>>(15-4*w-b)&1)) for w in range(4)]
    elif op=='lqr': R[d]=[C(v) for v in const(im(1))]
    elif op in('lqd','stqd'):
        m=re.match(r'(-?\d+)\(\$(\d+)\)',x[1]); ad=add(R[int(m[2])][0],int(m[1]))
        if op=='lqd': R[d]=load(ad)
        else: stores.append((ad,R[d]))
    elif op=='lqx': R[d]=load(N('addr',g(1)[0],g(2)[0]))
    elif op=='shufb': R[d]=shuf(g(1),g(2),g(3))
    elif op=='shlqbyi': k=im(2); q=g(1); R[d]=[word([byte(q,4*w+b+k) if 4*w+b+k<16 else ('c',0) for b in range(4)]) for w in range(4)]
    elif op=='rotqbyi': k=im(2); q=g(1); R[d]=[word([byte(q,(4*w+b+k)&15) for b in range(4)]) for w in range(4)]
    elif op in('shlqby','rotqmby','rotqby','frsqest','frest'): R[d]=[N(op,*(g(1) if op!='frsqest' and op!='frest' else [g(1)[w]]),*( [g(2)[0]] if len(x)>2 else []),w if op[0]!='f' else 0) for w in range(4)]
    elif op=='andi' or op=='shli': R[d]=[C(v[1]&im(2)) if isc(v) and op=='andi' else N(op,v,C(im(2))) for v in g(1)]
    elif op in('rotmai','rotmi','ori','ceqi','cgti','xori'): R[d]=g(1) if op=='ori' and im(2)==0 else [N(op,v,C(im(2))) for v in g(1)]
    elif op in('xsbh','xshw'): R[d]=[N(op,v) for v in g(1)]
    elif op in('csflt','cuflt','cflts','cfltu'): R[d]=[N(op+(str(155-im(2)) if op[1]!='f' else str(173-im(2))),v) for v in g(1)]
    elif op in F: bin3(F[op])
    elif op=='mpya': R[d]=[N('mpya',g(1)[w],g(2)[w],g(3)[w]) for w in range(4)]
    elif op in('fma','fms','fnms'): R[d]=[N(op,g(1)[w],g(2)[w],g(3)[w]) for w in range(4)]
    elif op=='fi': R[d]=[N('fi',g(1)[w],g(2)[w]) for w in range(4)]
    elif op=='fsm': v=g(1)[0]; R[d]=[C(-(v[1]>>(3-w)&1)) for w in range(4)] if isc(v) else [N('fsm%d'%w,v) for w in range(4)]
    elif op=='selb':
        c=g(3); R[d]=[g(1)[w] if c[w]==C(0) else g(2)[w] if c[w]==C(-1) else N('selb',g(1)[w],g(2)[w],c[w]) for w in range(4)]
    else: out.append('?? %x %s'%(a,t)); 
if None in stores: stores=stores[len(stores)-stores[::-1].index(None):]
seen={}; 
import struct as S
def show(x):
    if isinstance(x,int): return str(x)
    if x[0]=='c': v=x[1]; f=S.unpack('>f',S.pack('>I',v))[0]; return '%x'%v+('(%g)'%f if 1e-9<abs(f)<1e9 else '')
    if x[0]=='b': need(x[1]); return 'v%d.b%d'%(x[1],x[2])
    if x[0]=='n':
        k=names[x[1]]
        if re.match(r'r\d+\.\d$',k[0]): return k[0]
        need(x[1]); return 'v%d'%x[1]
    return str(x)
def need(j):
    if j in seen: return
    seen[j]=1; k=names[j]; s=k[0]+' '+', '.join(show(y) for y in k[1:]); out.append('v%d = %s'%(j,s))
for ad,q in stores: 
    s='STORE [%s] = '%show(ad)+' | '.join(show(w) for w in q); out.append(s)
print('\n'.join(out))
