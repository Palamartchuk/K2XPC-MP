// Sign-in at an RPCN server, the PSN stand-in of the RPCS3 project (docs/ONLINE.md, "Sign-in"): it checks the player's account and gives the signed
// ticket that game servers ask for. Only that is used of it. Written from the protocol, version 34; blocking, at most about 15 seconds after the name was looked up.
#pragma once
#include <cstdint>
#include <string>

struct RpcnAccount {
    std::string host;   // name or address, ":port" if it is not 31313
    std::string user;   // the name of the account, which is the name online
    std::string secret; // what the server gets for a password (rpcn_secret): as good as the password itself
    std::string token;  // from the mail of the server, empty when it sends none
    std::string pin;    // SHA-256 of the server's certificate, 64 hex digits. The servers make their certificates themselves, so the first one seen is kept
    std::string seen;   // that of the certificate shown the last time
};
std::string rpcn_secret(const std::string& password); // PBKDF2 as RPCS3 does it, so that an account works in both; takes a moment
// Signs in, takes a ticket for the service, signs out. The result is what went wrong, in a sentence for the player; empty: nothing. An empty pin is filled in,
// before anything of the account is sent; another certificate than the one of the pin ends it there.
std::string rpcn_ticket(RpcnAccount& a, const std::string& service, const std::string& cookie, std::string& ticket);
// The certificate the server shows now (SHA-256, for the pin), with nothing of the account sent: for the player to compare it before the first sign-in. Text: what went wrong
std::string rpcn_look(const std::string& host, std::string& pin);
std::string rpcn_pin_text(const std::string& pin); // in groups to read aloud: "3F2A 91C0 ..."
// The secret on disk: only this Windows user on this PC can read it (DPAPI). Hex; empty: failed
std::string rpcn_seal(const std::string& secret);
std::string rpcn_unseal(const std::string& hex);
