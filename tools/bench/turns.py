# turns.py FRAMES.ft [FROM_FRAME]: frame times of a run in which something was switched every two seconds (KZ_LOADS=2): on in the even ones, off in the odd ones. The half second after each switch is left out.
import sys,struct
d=open(sys.argv[1],'rb').read(); f=[x[0] for x in struct.iter_unpack('<Q',d[:len(d)//8*8])][int(sys.argv[2]) if len(sys.argv)>2 else 0:]; S=2000000000; T={0:[],1:[]}; pairs=[]
import collections; W=collections.defaultdict(list)
for a,b in zip(f,f[1:]):
    if a//S==b//S and a%S>S//4: T[a//S%2].append((b-a)/1e6); W[a//S].append((b-a)/1e6)
for k,n in ((0,'on '),(1,'off')):
    t=sorted(T[k]); m=len(t); print('%s %5d frames, %.2f ms on average (%.1f fps), median %.2f, 95 %% %.2f, 99 %% %.2f'%(n,m,sum(t)/m,1000*m/sum(t),t[m//2],t[int(m*.95)],t[int(m*.99)]))
avg={k:sum(v)/len(v) for k,v in W.items() if len(v)>5}; g=sorted((avg[k-1]+avg[k+1])/2-avg[k] for k in avg if k%2==0 and k-1 in avg and k+1 in avg); n=len(g)
if n>2: m=sum(g)/n; e=(sum((x-m)**2 for x in g)/(n-1)/n)**.5; print('on against the off ones before and after it: %.2f ms a frame less (+- %.2f, %d pairs), %.1f %%'%(m,e,n,100*m/(sum(T[1])/len(T[1]))))
