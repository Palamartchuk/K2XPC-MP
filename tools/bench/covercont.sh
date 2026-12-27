# covercont.sh NAME LIFE [ENV=VALUE ..]: continues from a copy of a save (SAVE), windowless, until the player has control
n=$1 life=$2; shift 2; R=build/runs/$n; for i in $(seq 20); do tasklist | grep -q kz2.exe || break; sleep 1; done; rm -f build/runs/$n.out
H=${H:-2160} FPS=${FPS:--1} SHOT=${SHOT:-60} LIFE=$life CONTINUE=1 SAVE=${SAVE:-build/runs/usrcov/userdata} SETTINGS="${SETTINGS:-lod 300;post_resolution 2160;fov 90;weapon_fov 70;aim_fov 70}" python tools/bench/section.py $n 0 0 KZ_GPU_PASSES=12,1,$R/p.txt KZ_SET_LIVE=$R/set.txt "$@" > build/runs/$n.out 2>&1 &
for i in $(seq 120); do sleep .5; grep -q "playing at\|ended\|no menu\|rror" build/runs/$n.out 2>/dev/null && break; done
for i in $(seq 18); do [ $(grep -c "\] me [^0]" $R/log.txt) -gt 1 ] && break; echo enter > $R/kbm.txt; sleep .15; echo > $R/kbm.txt; sleep .9; done; tail -1 build/runs/$n.out; grep "\] me " $R/log.txt | tail -1
