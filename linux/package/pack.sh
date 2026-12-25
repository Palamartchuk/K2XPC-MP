#!/bin/bash
# pack.sh TAR RUNTIME OUT (on a Linux system with mksquashfs 4.6 or newer, a Steam Deck has it): an AppImage is the runtime followed by a squashfs of the AppDir. TAR: linux/tools/appdir_tar.py's, - for standard input.
set -e; T=$1 R=$2 O=$3; S=$O.squashfs; rm -f "$S"
if [ "$T" = - ]; then T=/dev/stdin; fi
mksquashfs - "$S" -tar -all-root -comp zstd -Xcompression-level ${LEVEL:-19} -b 256K -noappend -no-xattrs -no-progress -quiet < "$T"
cat "$R" "$S" > "$O.new"; chmod 755 "$O.new"; mv "$O.new" "$O"; rm "$S"; ls -l "$O"
