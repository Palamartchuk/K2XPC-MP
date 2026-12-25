// Read before every file of the game module on Linux (-include): what the headers in runtime/include say in Microsoft's words. Those headers stay as they are,
// because the Windows launcher builds the game code again whenever one of them changes.
#pragma once
#define KZ_DECLSPEC_noinline __attribute__((noinline))
#define KZ_DECLSPEC_dllimport
#define KZ_DECLSPEC_dllexport __attribute__((visibility("default")))
#define KZ_DECLSPEC_thread __thread
#define __declspec(what) KZ_DECLSPEC_##what
#define __vectorcall
#define __cdecl
#define __stdcall
#define __forceinline inline __attribute__((always_inline))
