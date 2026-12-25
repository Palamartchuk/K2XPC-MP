#!/bin/bash
# power.sh SECONDS: the Deck's mean graphics clock, processor clock, power and load, once a second (for runs of section.py KEEP=1)
g=$(for d in /sys/class/drm/card[0-9]/device; do [ -e $d/gpu_busy_percent ] && echo $d; done | head -1); h=$(ls -d $g/hwmon/hwmon* | head -1); n=0; s=0; p=0; c=0; b=0
for i in $(seq ${1:-10}); do f=$(cat $h/freq1_input); w=$(cat $h/power1_average 2>/dev/null || cat $h/power1_input); k=$(awk '{t+=$1;n++} END{printf "%d",t/n/1000}' /sys/devices/system/cpu/cpu*/cpufreq/scaling_cur_freq); u=$(cat $g/gpu_busy_percent); s=$((s+f/1000000)); p=$((p+w/1000)); c=$((c+k)); b=$((b+u)); n=$((n+1)); sleep 1; done
echo "graphics $((s/n)) MHz, busy $((b/n)) %, processor $((c/n)) MHz, package $((p/n)) mW"; pid=$(pgrep -x K2XPC); a=$(cut -d' ' -f14,15 /proc/$pid/stat | tr ' ' +); sleep 4; z=$(cut -d' ' -f14,15 /proc/$pid/stat | tr ' ' +); echo "processor load $(( ((z)-(a))/4 )) % of one core"
