# Source after env.sh, from port/: flags for building Linux programs here with the clang of the BuildTools and the sysroot unpacked in build/linux/sysroot (docs/STEAMDECK.md)
SR=build/linux/sysroot; CI=$(cygpath -ms "$VS/VC/Tools/Llvm/x64/lib/clang/19/include"); G14=$SR/usr/lib/gcc-14; CX=$G14/x86_64-linux-gnu/include/c++/14; GL=$G14/lib/gcc/x86_64-linux-gnu/14
export SR G14 CX GL CI LX
LX="--target=x86_64-linux-gnu --sysroot=$SR -nostdinc -nostdinc++ -isystem $CX -isystem $CX/x86_64-linux-gnu -isystem $CI -isystem $SR/usr/include/x86_64-linux-gnu -isystem $SR/usr/include"
