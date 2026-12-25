#!/bin/bash
# cost.sh NAME [ENV=VALUE ..]: Corinth Sands (mission 0, section 1), standing at its start: frame rate and processor cycles per frame, by group and by SPU program, over SEC (8) seconds from AT (12) after play begins. In ~/K2XPC/dev on the Deck.
cd ~/K2XPC/dev; n=$1; shift; SETTINGS="${SET:-aspect 2}" H=${H:-800} FPS=${FPS:--1} WALK=1 SHOT=20 KEEP=1 QUIET=1; export SETTINGS H FPS WALK SHOT KEEP QUIET
for t in 1 2 3; do timeout 90 python3 section.py $n ${M:-0} ${S:-1} "$@" > runs/$n.txt 2>&1 && break; pkill -x K2XPC; sleep 1; done; p=$(pgrep -x K2XPC) || { cat runs/$n.txt; exit 1; }
sleep $((${AT:-12} - 1)); a=$(stat -c %s runs/$n/frames.ft); perf record -q -e cycles:u,instructions:u -c 2000003 -p $p -o perf_$n.data -- sleep ${SEC:-8} > /dev/null 2>&1; z=$(stat -c %s runs/$n/frames.ft); [ -n "$KEEPON" ] || pkill -x K2XPC
python3 - $n $(( (z-a)/8 )) ${SEC:-8} $V <<'P'
import re, subprocess, sys
n, fr, s = sys.argv[1], int(sys.argv[2]), float(sys.argv[3]); o = subprocess.run(['perf', 'script', '-i', f'perf_{n}.data', '-F', 'comm,event,ip,sym'], capture_output=True, text=True, errors='ignore').stdout
ot = {}; t = {}; i = {}; c = {}; tot = [0, 0]
for l in o.splitlines():
    ins = 'instructions' in l; m = re.search(r'gen_([a-z0-9]+)::', l); g = m[1] if m else None; th = l.split(' cycles')[0].split(' instructions')[0].strip()[:15]
    if not g: g = 'PPU code' if re.search(r'(sub|orig)_[0-9A-F]{8}', l) else 'renderer' if 'rsx::' in l else 'dma' if re.search('spu_transfer|spu_mfc|spu_rdch|spu_wrch', l) else 'ext' if 'ext_' in l else 'other'
    d = i if ins else c
    if g == 'other' and not ins: k = th[:9] + '|' + re.sub(r'^.*?cycles:u?:?\s*[0-9a-f]+\s*', '', l).strip()[:34]; ot[k] = ot.get(k, 0) + 2.000003 / fr
    d[g] = d.get(g, 0) + 2.000003 / fr; tot[ins] += 2.000003 / fr
    if not ins: t[th] = t.get(th, 0) + 2.000003 / fr
print(f'{n}: {fr / s:.1f} fps  {tot[0]:.1f} Mcycles, {tot[1]:.1f} Minstructions a frame, IPC {tot[1] / tot[0]:.2f}'); print('  ' + '  '.join(f'{k}: {v:.1f}' for k, v in sorted(t.items(), key=lambda x: -x[1])[:6])); print('  ' + '  '.join(f'{k} {v:.1f}/{i.get(k, 0) / v:.2f}' for k, v in sorted(c.items(), key=lambda x: -x[1])[:22]))
if '-v' in sys.argv: print('  ' + '\n  '.join(f'{v:.1f} {k}' for k, v in sorted(ot.items(), key=lambda x: -x[1])[:26]))
P
rm -f perf_$n.data
