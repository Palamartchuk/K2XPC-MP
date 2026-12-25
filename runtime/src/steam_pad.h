// The controls of a Steam Deck and of the Steam Controller of 2026, read from their own reports beside Steam for their motion sensors (GYRO AIMING), which the pad Steam makes of
// them for games lacks. linux/src/steam_hid.cpp and steam_hid.cpp (Windows) feed the reports, kbm.cpp turns the view by the sums. (The right trackpad stands in the same reports; aiming with it was built and taken out again on 24 December 2026: build/snapshots/src-with-trackpad.)
#pragma once
#include "gyro.h"
#include <atomic>
#include <cstddef>
#include <cstdint>

struct SteamReport { bool deck = false; float w[3] = {}, a[3] = {}; }; // w, a: as gyro.h wants them
inline bool steam_report(const uint8_t* b, size_t n, SteamReport& r) {
    auto s = [&](int at) { return (float)(int16_t)(b[at] | b[at + 1] << 8); }; int imu;
    if (n >= 60 && b[0] == 1 && !b[1] && b[2] == 9) { r.deck = true; imu = 24; } // {1, 0, 9 the kind, 60, +4 a number for each, +8 buttons, +16 left pad, +20 right pad, +24 acceleration, +30 turning, .., +48 left stick, +52 right stick}
    else if (n >= 46 && (b[0] == 0x42 || b[0] == 0x45 || b[0] == 0x47)) { r.deck = false; imu = 34; } // {kind, a number, +2 buttons, +6 triggers, +10 sticks, +18 pads with their pressure (47: a time before them), +30 a time (47: a shorter one), +34 acceleration, +40 turning}; 45 over Bluetooth
    else return false;
    constexpr float G = 1 / 16384.f, W = 2000 / 32768.f; r.a[0] = s(imu) * G; r.a[1] = s(imu + 4) * G; r.a[2] = -s(imu + 2) * G; r.w[0] = s(imu + 6) * W; r.w[1] = s(imu + 10) * W; r.w[2] = -s(imu + 8) * W; // theirs: x to the right, y to the upper edge, z out of the face
    return true;
}

struct SteamSense { // one of these controllers, for the code that reads it
    GyroSense* turned = nullptr; double moving = 0, asked = 0, heard = 0;
    bool feed(const uint8_t* b, size_t n, double now, bool& deck) { // false: not one of its reports
        SteamReport r; if (!steam_report(b, n, r)) return false; deck = r.deck; if (!turned) { turned = gyro_new(); moving = now; } heard = now;
        if (r.a[0] || r.a[1] || r.a[2]) { moving = now; gyro_add(turned, r.w, r.a, now); }
        return true;
    }
    bool asleep(double now) { if (now - moving < .3 || now - asked < 2) return false; asked = now; return true; } // the motion sensors say nothing: ask for them now
};
// The request for them: setting 30 (motion sensors), send acceleration and turning. The first byte is the report's number: 0 on the Deck, 1 on the controller. Steam switches them off for games that do not use them
inline void steam_wake(uint8_t* b, size_t n, bool deck) { for (size_t i = 0; i < n; i++) b[i] = 0; b[0] = deck ? 0 : 1; b[1] = 0x87; b[2] = 3; b[3] = 0x30; b[4] = 0x18; }
void steam_hid_start();                                               // begins looking for them; they are read while GYRO AIMING is on. KZ_HIDRAW=FILE (tests; a pipe on Windows): the reports come from there
bool steam_hid_live();                                                // one of them was heard within the last second
