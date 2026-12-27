# [LOOP=N] [MORE="options of the new one"] oldnew.sh OLD.exe NEW.exe HEIGHT [ENV=.. ..]: replays every capture with two builds of rsxreplay and compares the pictures; three captures at a time
cd "$(dirname "$0")/../.."; O=$1; N=$2; H=$3; shift 3; T=build/runs/oldnew; mkdir -p $T/old $T/new; rm -f $T/old/*.bmp $T/new/*.bmp
one() { b=$(basename "$1" .kzc); "$O" "$1" --height $H ${LOOP:+--loop $LOOP} --shot $T/old/${b}_ > $T/old/$b.txt 2>&1; env "${@:2}" "$N" "$1" --height $H ${LOOP:+--loop $LOOP} $MORE --shot $T/new/${b}_ > $T/new/$b.txt 2>&1 || echo "$b: $(grep -a 'FATAL\|ERROR\|validation errors' $T/new/$b.txt | head -3)"; }
n=0; for f in bug_reports/*.kzc build/runs/caps/*.kzc; do one "$f" "$@" & n=$((n+1)); [ $((n%3)) = 0 ] && wait; done; wait
python - $T/old $T/new <<'P'
import sys,glob,os,numpy as np,cv2
n=b=0
for p in sorted(glob.glob(sys.argv[1]+'/*.bmp')):
    q=sys.argv[2]+'/'+os.path.basename(p); n+=1
    if not os.path.exists(q): print('missing',q); b+=1; continue
    d=cv2.absdiff(cv2.imread(p),cv2.imread(q))
    if d.max(): b+=1; print('%-34s differs: max %d, %d pixels'%(os.path.basename(p),d.max(),(d.max(2)>0).sum()))
print('%d pictures compared, %d differ'%(n,b))
P
