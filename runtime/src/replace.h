// Replaces a function of the game module, which players have built from their own copy, by one of the runtime (docs/NATIVE.md).
#pragma once
namespace kz {
// The first bytes of fn become a jump to with. Returns where the original can still be called, or nullptr if fn does not begin as compilers begin
// functions, or its memory cannot be changed; fn is then as it was. Only while nothing runs in it: when the module has just been loaded.
void* replace_function(void* fn, void* with);
void native_code_start(); // spu_native.cpp: all replacements; after the module is linked
}
