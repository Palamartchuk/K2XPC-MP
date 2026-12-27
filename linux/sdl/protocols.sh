mkdir -p /dev/shm/k2wp && cd /dev/shm/k2wp && tar xz && chmod +x wayland-scanner
F=$(ls -d ~/.local/share/Steam/steamapps/common/SteamLinuxRuntime_sniper/sniper_platform_3.0.20261110*/files | head -1)/lib/x86_64-linux-gnu
mkdir l; for f in "$F"/*.so.*; do n=${f##*/}; v=${n#*.so.}; ln -sf "$f" "l/${n%%.so.*}.so.${v%%.*}"; done; for f in "$F"/*-2.31.so; do n=${f##*/}; for v in 6 2 0 1; do ln -sf "$f" "l/${n%-2.31.so}.so.$v"; done; done
W="$F/ld-linux-x86-64.so.2"; [ -e "$W" ] || W="$F/ld-2.31.so"; w() { "$W" --library-path /dev/shm/k2wp/l /dev/shm/k2wp/wayland-scanner "$@"; }
w --version >&2 || { ls $F | grep "ld-\|xml2\|expat" >&2; rm -rf /dev/shm/k2wp; exit 1; }
cd wayland-protocols; for x in *.xml; do b=${x%.xml}; w client-header $x ../$b-client-protocol.h; w private-code $x ../$b-protocol.c; done; cd ..; tar cz *-client-protocol.h *-protocol.c; rm -rf /dev/shm/k2wp
