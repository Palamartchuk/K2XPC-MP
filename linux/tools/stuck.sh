#!/bin/bash
# stuck.sh NAME (in ~/K2XPC/dev, beside a section.py NAME .. KZ_PTRACE=1): when the frames stop for 2 s, writes every thread's stack to runs/NAME/stuck.txt, up to four times
f=runs/$1/frames.ft; sleep 40; last=0; n=0
for i in $(seq 160); do s=$(stat -c %s $f 2>/dev/null || echo 0); if [ "$s" = "$last" ]; then q=$((q+1)); else q=0; fi; last=$s
  if [ "$q" = 4 ] || [ "$q" = 10 ]; then n=$((n+1)); echo "=== $(date +%T) frames stopped" >> runs/$1/stuck.txt; gdb -p $(pgrep -x K2XPC) -batch -ex "set pagination off" -ex "set debuginfod enabled off" -ex "thread apply all bt 16" >> runs/$1/stuck.txt 2>&1; fi
  [ $n -ge 4 ] && break; sleep .5; done
