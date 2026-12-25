// Online play is only on Windows: what the rest of the runtime asks of net.cpp and two_copies.cpp, without it.
#include "../../runtime/src/net.h"
ImportFn net_lookup(const char*) { return nullptr; }
void net_callbacks(PPUContext&) {}
bool pad_mine() { return true; }
PPU_FUNC(orig_004CA098); PPU_FUNC(sub_004CA098); PPU_FUNC(sub_004CA098) { orig_004CA098(ctx, base); } // the answer to the sign-in
