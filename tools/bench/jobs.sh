# jobs.sh EVERY SECONDS MISSION:SECTION ..: KZ_JOBCHECK=EVERY in several missions at the same time (three at most); shows the last count and every difference
E=$1; S=$2; shift 2; for m in "$@"; do ( n=job${m/:/_}; . tools/bench/begin.sh $n ${m/:/ } KZ_JOBCHECK=$E; timeout 50 python tools/bench/fight.py $n $S > build/runs/$n.txt
  python - build/runs/$n/log.txt $n <<'P'
import sys,re
T=open(sys.argv[1],errors='ignore').read().split('\n'); a=[l for l in T if 'job check:' in l]; d=[l for l in T if 'job check ' in l]
if a: print(sys.argv[2],re.search(r'(\d+) jobs run twice',a[-1])[0],'; '.join('%s %s, %s differ'%x for x in re.findall(r'(\w+) (\d+) \((\d+) differ',a[-1])))
for l in d[:3]+d[-2:]: print('   DIFFERENT',l[:700])
for l in T:
    if 'FATAL' in l: print('   ',l[:300])
P
) & done; wait
