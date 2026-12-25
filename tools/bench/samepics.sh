# samepics.sh WIDTHxHEIGHT "ENV A" "ENV B" [CAPTURES..]: replays recordings with the current build both ways, validation on, and compares every picture bit for bit
cd "$(dirname "$0")/../.."; W=${1%x*} H=${1#*x} A=$2 B=$3; shift 3; T=build/runs/same; rm -rf build/runs/same; mkdir -p $T/a $T/b; [ $# = 0 ] && set -- build/runs/caps/*.kzc bug_reports/*.kzc
for f in "$@"; do [ -f "$f" ] || continue; b=$(basename "$f" .kzc); for v in a b; do echo "$v|$f|$b"; done; done | xargs -P ${P:-4} -I{} sh -c 'IFS="|" read v f b <<X
{}
X
[ $v = a ] && e="'"$A"'" || e="'"$B"'"; env $e ${EXE:-build/svc/rsxreplay.exe} "$f" --width '$W' --height '$H' --validate --shot '$T'/$v/${b}_ > '$T'/$v/$b.txt 2>&1 || echo "$v $b failed: $(grep -a "FATAL\|ERROR" '$T'/$v/$b.txt | head -2)"; grep -aoE "[1-9][0-9]* validation errors" '$T'/$v/$b.txt'
python - $T <<'P'
import sys,glob,os,numpy as np,cv2
n=b=0
for p in sorted(glob.glob(sys.argv[1]+'/a/*.bmp')):
    x=cv2.imread(p); y=cv2.imread(p.replace('\\','/').replace('/a/','/b/')); n+=1
    if y is None: print('missing',p); b+=1; continue
    d=cv2.absdiff(x,y)
    if d.max(): b+=1; print('%s differs: max %d, %d pixels'%(os.path.basename(p),d.max(),(d.max(2)>0).sum()))
print(n,'pictures,',b,'differ')
P
