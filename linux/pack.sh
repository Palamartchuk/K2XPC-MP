#!/bin/bash
# linux/pack.sh: build/linux/AppDir (linux/tree.sh) becomes K2XPC-x86_64.AppImage. mksquashfs exists on the Deck, not here, so it is packed there, over SSH, in /dev/shm/k2pack (PACKDIR); build/linux/deck.sh says how to reach it (SO: ssh's options, HOST).
# LEVEL: zstd's, 19 for a release, 3 is quick.
set -e; . build/linux/deck.sh; H=$HOST; ssh $SO $H 'mkdir -p ${PACKDIR:-/dev/shm/k2pack}'; scp $SO -q linux/package/pack.sh build/linux/dl/appimage/runtime-x86_64 $H:${PACKDIR:-/dev/shm/k2pack}/
python linux/tools/appdir_tar.py build/linux/AppDir | ssh $SO $H "cd ${PACKDIR:-/dev/shm/k2pack} && LEVEL=${LEVEL:-19} bash pack.sh - runtime-x86_64 K2XPC-x86_64.AppImage"
