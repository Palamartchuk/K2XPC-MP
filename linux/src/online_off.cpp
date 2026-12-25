// Online play is only on Windows: what the rest of the runtime asks of net.cpp and two_copies.cpp, without it.
#include "../../runtime/src/net.h"
ImportFn net_lookup(const char*) { return nullptr; }
void net_callbacks(PPUContext&) {}
bool pad_mine() { return true; }
