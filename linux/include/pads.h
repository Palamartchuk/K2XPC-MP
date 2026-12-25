// Controllers that are not PlayStation ones (pads.cpp); those are ds4_* in pad.h
#pragma once
#include <cstdint>
struct PadState;
int xpad_kind(int i);        // 3 a Steam Deck's own controls or a Steam Controller of 2026, 2 any other
bool steam_deck_pad();       // one of those is there as Steam passes it on: without motion sensors
int xpad_count(); bool xpad_get(int i, PadState& s); void xpad_rumble(int i, uint8_t small, uint8_t large);
