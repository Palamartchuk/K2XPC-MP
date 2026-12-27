"""spucode.py [KEEP]: which parts of each SPU program's image are nothing but instructions, never read as data. Those are the runs of recompiled instructions, less KEEP bytes (256) after every address inside them that
an ila names and that is not the start of a function (jump tables in the text; compilers load no address with the shorter il). Prints them as the table in runtime/src/spu_code_spans.inc: {program, {from, to}, ..}, local store addresses, whole 128 bytes."""
import pickle,re,sys
A=pickle.load(open('build/runs/allspu.pkl','rb')); keep=int(sys.argv[1]) if len(sys.argv)>1 else 256; rep='-v' in sys.argv; tot=[0,0]; out=[]
for p in sorted(A):
    try: T=open('build/v129/spu/%s_table.cpp'%p).read()
    except FileNotFoundError: continue
    m=re.search(r'"%s", "[^"]*", 0x([0-9a-f]+), 0x([0-9a-f]+), 0x([0-9a-f]+), 0x([0-9a-f]+), 0x([0-9a-f]+)'%p,T); ea,base,size,mem,entry=(int(x,16) for x in m.groups())
    code=set(); named=set(); read=set()
    for f,L in A[p].items():
        for a,t in L:
            code.add(int(a,16)); op=t.split(' ')[0]; x=re.search(r'(-?(?:0x)?[0-9a-f]+)$',t)
            if op in('lqr','stqr','lqa','stqa') and x: read.add(int(x[1],16))
            elif op=='ila' and x and x[1].lstrip('-')[:1].isdigit():
                v=int(x[1],0); named.add(v); 
    fns={int(f[2:],16) for f in A[p]}; hold=set()
    for a in named-fns:
        if a in code or a-4 in code: hold.update(range(a&~3,a+keep,4))
    for a in read: hold.update(range(a&~15,(a&~15)+16,4))
    good=code-hold; runs=[]; s=None
    for a in range(base&~127,base+size+128,128):
        ok=all(b in good for b in range(a,a+128,4)) and a>=base+128
        if ok and s is None: s=a
        if not ok and s is not None:
            if a-s>=512: runs.append((s,a))
            s=None
    n=sum(b-a for a,b in runs); tot[0]+=n; tot[1]+=size; out.append((p,runs))
    if rep: print('%s image %X..%X (memory to %X): %d of %d KB pure code in %d runs; read inside code: %s'%(p,base,base+size,base+mem,n>>10,size>>10,len(runs),[hex(a) for a in sorted(read) if a in code][:5]))
print('// %d of %d KB'%(tot[0]>>10,tot[1]>>10))
if not rep:
    for p,r in out:
        if r: print('{ "%s", { %s } },'%(p,', '.join('{ 0x%x, 0x%x }'%x for x in r)))
