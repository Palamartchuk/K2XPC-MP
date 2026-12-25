// For the game module on Linux, which is built without a C library's headers: the size and call of glibc's _setjmp (x86-64). See kz/base.h.
#pragma once
struct alignas(16) KzJumpBuffer { unsigned long long part[26]; }; // glibc's jmp_buf is 200 bytes
typedef KzJumpBuffer jmp_buf[1];
extern "C" int _setjmp(jmp_buf) __attribute__((returns_twice));
