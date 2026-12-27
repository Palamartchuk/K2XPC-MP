// Online play is only on Windows: what the rest of the runtime asks of net.cpp, two_copies.cpp and warzone.cpp, without it.
#include "../../runtime/src/net.h"
#include "../../runtime/src/warzone.h"
ImportFn net_lookup(const char*) { return nullptr; }
void net_callbacks(PPUContext&) {}
bool net_interrupted() { return false; }
bool pad_mine() { return true; }
std::string warzone_call(const char*) { return {}; }
void warzone_search(const std::vector<MatchFilter>&) {}
PPU_FUNC(orig_004CA098); PPU_FUNC(sub_004CA098); PPU_FUNC(sub_004CA098) { orig_004CA098(ctx, base); } // the answer to the sign-in
PPU_FUNC(orig_004B1EC8); PPU_FUNC(sub_004B1EC8); PPU_FUNC(sub_004B1EC8) { orig_004B1EC8(ctx, base); } // the list of servers
PPU_FUNC(orig_004B1FA0); PPU_FUNC(sub_004B1FA0); PPU_FUNC(sub_004B1FA0) { orig_004B1FA0(ctx, base); } // the server that was chosen
PPU_FUNC(orig_00082CB8); PPU_FUNC(sub_00082CB8); PPU_FUNC(sub_00082CB8) { orig_00082CB8(ctx, base); } // the group of ranks
