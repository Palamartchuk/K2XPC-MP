// What Windows' bcrypt gives on Windows: SHA-256, MD5 and random bytes
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
void md5(const void* data, size_t n, uint8_t out[16]);
struct Sha256 { uint32_t h[8]; uint8_t buf[64]; uint64_t n = 0; Sha256(); void add(const void* data, size_t n); std::string hex(); }; // hex ends it
void random_bytes(void* out, size_t n);
