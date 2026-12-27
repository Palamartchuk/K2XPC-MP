# . begin.sh NAME MISSION SECTION [ENV=VALUE ..]: section.py for fight.py, in the background; goes on as soon as the player is in control
B=build/runs/begin_$1.txt; : > $B; LIFE=${LIFE:-90} python tools/bench/section.py "$@" KZ_LUA_LIVE=build/runs/$1/lua.txt > $B 2>&1 &
for k in $(seq 240); do sleep .25; [ -s $B ] && break; done; tail -1 $B
