# secrun.sh NAME MISSION SECTION LIFE [ENV=VALUE ..]: section.py with the settings of GitHub issue 110 in the background, until the player has control; GPU times by pass in build/runs/NAME/p.txt.N, one a second
n=$1 m=$2 s=$3 life=$4; shift 4; for i in $(seq 20); do tasklist | grep -q kz2.exe || break; sleep 1; done; rm -f build/runs/$n.out; R=build/runs/$n
H=${H:-2160} FPS=${FPS:--1} SHOT=${SHOT:-60} LIFE=$life SETTINGS="${SETTINGS:-lod 300;post_resolution 2160;fov 90;weapon_fov 70;aim_fov 70}" python tools/bench/section.py $n $m $s KZ_GPU_PASSES=12,1,$R/p.txt KZ_SET_LIVE=$R/set.txt "$@" > build/runs/$n.out 2>&1 &
for i in $(seq 120); do sleep .5; grep -q "playing at\|ended\|no menu\|rror" build/runs/$n.out 2>/dev/null && break; done
for i in $(seq 12); do grep -q "kbm: play" $R/log.txt && break; echo enter > $R/kbm.txt; sleep .15; echo > $R/kbm.txt; sleep .8; done; tail -1 build/runs/$n.out
