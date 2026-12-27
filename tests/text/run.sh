#!/bin/bash
# The port's texts in all languages, against the hints in the player's own archive. Needs the disc next to the project (KZ_DISC names it otherwise).
set -e; cd "$(dirname "$0")/../.."; . ./env.sh; W=build/tests/text; mkdir -p $W
D="${KZ_DISC:-../Killzone 2  BCES00081}"; [ -f $W/hints.txt ] || python tests/text/hints.py "$D/PS3_GAME/USRDIR/data_ps3.psarc" $W/hints.txt
clang-cl -nologo -std:c++20 -O1 -EHsc -D_CRT_SECURE_NO_WARNINGS -Iruntime/include tests/text/test.cpp runtime/src/port_text.cpp -Fe$W/test.exe -Fo$W/ 2>&1 | grep -E "error" || true
# every text the code asks for is in the table
python - <<'P'
import re,sys
t=open('runtime/src/port_text.cpp',encoding='utf-8').read(); have={m for m in re.findall(r'^    "([^"|]+)\|',t,re.M)}; miss=set()
for f in('port_menu','warzone','port_settings','kbm','pad_map','gpu/pause_screen','gpu/trophies'):
    s=open('runtime/src/%s.cpp'%f,encoding='utf-8').read()
    for c in re.findall(r'\b(?:tr|T|say|entry_text|entry)\(((?:[^()]|\([^()]*\))*)\)',s):
        for x in re.findall(r'"([^"\\]*)"',c):
            if x not in have and not x.startswith('listPort'): miss.add(x)
    if f=='kbm': miss|={x for x in re.findall(r'\{ "\w+", "([^"]+)", (?:0x|KEY_)',s) if x not in have}; miss|={x for x in re.findall(r'"([^"]+)"',re.search(r'kbm_row_label\(int r\) \{.*',s)[0]) if x not in have}
    if f=='pad_map': miss|={x for x in re.findall(r'\{ "([A-Z /]+)", \{ [\d, ]+\}',s) if x not in have}; miss|={x for x in re.findall(r'"([^"]+)"',re.search(r'names\[PR_BINDS\] = \{.*',s)[0]) if x not in have}; miss|={x for x in ('COPY THE GAME\'S CONTROLS','TRIANGLE','CIRCLE','CROSS','SQUARE') if x not in have}
    if f=='port_settings': miss|={x for x in re.findall(r'\{ "\w+", "([A-Z ]+)",',s) if x not in have}
miss-={''}
print('not in the table:',sorted(miss)) if miss else print('every text is in the table:',len(have)); sys.exit(bool(miss))
P
$W/test.exe $W/hints.txt "$@"
