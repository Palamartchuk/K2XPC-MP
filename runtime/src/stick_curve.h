// STICK ACCELERATION (CUSTOM CONTROLS): how far the looking stick is pushed -> which part of the top turning speed. The game's own way is steep: half a push is 3 % of the speed, 80 % of one 36 %; it draws the direction
// towards the axes and lets the speed rise by only 2.3 of the top speed a second. LINEAR and DYNAMIC do neither (kbm.cpp): the direction is the stick's and the speed is there at once.
#pragma once
#include <algorithm>
#include <cmath>
enum : int { CURVE_ORIGINAL, CURVE_LINEAR, CURVE_DYNAMIC, CURVE_COUNT };
struct Push { float x = 0, y = 0; };

inline float stick_speed(int curve, float t) { // t: 0 at the edge of the dead zone, 1 at a full push. DYNAMIC is a reverse S: 2.5 times as steep as LINEAR at first, flattest (half as steep) at two thirds of the way, as steep as LINEAR at the rim, where both reach the top speed
    t = std::clamp(t, 0.f, 1.f); return curve == CURVE_DYNAMIC ? t * (2.5f + t * (1.5f * t - 3)) : t;
}
inline Push stick_curve(int curve, float x, float y, float dead) { // the axes, -1 to 1
    const float length = std::sqrt(x * x + y * y); if (length <= dead) return {}; const float v = stick_speed(curve, (std::min(length, 1.f) - dead) / (1 - dead)) / length; return { x * v, y * v };
}
