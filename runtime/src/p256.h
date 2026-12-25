// A P-256 key in Windows' hands (player_key.cpp, invite.cpp).
#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdint>
#include <cstring>
#include <string_view>
#pragma comment(lib, "bcrypt.lib")

struct P256 { // 64 bytes: the public half, to check; 96: to sign
    BCRYPT_ALG_HANDLE a = nullptr; BCRYPT_KEY_HANDLE k = nullptr;
    explicit P256(std::string_view key) {
        uint8_t blob[8 + 96]; const bool whole = key.size() == 96; if (!whole && key.size() != 64) return;
        const BCRYPT_ECCKEY_BLOB head{ whole ? (ULONG)BCRYPT_ECDSA_PRIVATE_P256_MAGIC : (ULONG)BCRYPT_ECDSA_PUBLIC_P256_MAGIC, 32 }; memcpy(blob, &head, 8); memcpy(blob + 8, key.data(), key.size());
        if (BCryptOpenAlgorithmProvider(&a, BCRYPT_ECDSA_P256_ALGORITHM, nullptr, 0) || BCryptImportKeyPair(a, nullptr, whole ? BCRYPT_ECCPRIVATE_BLOB : BCRYPT_ECCPUBLIC_BLOB, &k, blob, (ULONG)(8 + key.size()), 0)) k = nullptr;
        SecureZeroMemory(blob, sizeof blob); }
    ~P256() { if (k) BCryptDestroyKey(k); if (a) BCryptCloseAlgorithmProvider(a, 0); }
    P256(const P256&) = delete; P256& operator=(const P256&) = delete;
};
