// GYRO AIMING: how far a controller was turned in the player's hands, from its gyroscope and accelerometer. The device code (ds4.cpp, linux/src/pads.cpp, linux/src/deck_gyro.cpp) feeds the samples, kbm.cpp turns the view by the sum.
// Axes as SDL has them, for a controller lying flat: x to the right, y up, z towards the player; turning is positive anticlockwise seen from the axis' tip. w in degrees a second, a in g (at rest it points up; only its direction counts).
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <deque>
#include <mutex>

inline std::atomic<bool> gyro_world{ false }; // GYRO TYPE: WORLD SPACE, else PLAYER SPACE. kbm.cpp sets it; it may change at any time, the sums go on from where they are

class GyroSense { // one controller. Times in seconds, of one clock
public:
    void add(const float* w, const float* a, double now) {
        const double dt = have ? now - at : 0; at = now; const bool first = !have; have = true;
        rest(w, a, now); float v[3]; for (int i = 0; i < 3; i++) v[i] = w[i] - zero[i];
        const float g = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
        if (g > .1f) { // which way is up: carried along by the turning, drawn towards the accelerometer, which alone would follow every jolt
            if (first || dt > .1) for (int i = 0; i < 3; i++) up[i] = a[i] / g; else {
                const float k = (float)dt / 57.29578f, x = up[0], y = up[1], z = up[2]; up[0] -= (v[1] * z - v[2] * y) * k; up[1] -= (v[2] * x - v[0] * z) * k; up[2] -= (v[0] * y - v[1] * x) * k;
                const float to = (float)std::min(dt / .7, 1.); for (int i = 0; i < 3; i++) up[i] += (a[i] / g - up[i]) * to; }
        }
        // PLAYER SPACE: up and down is the turn about the controller's own left-right axis. To the side is the turn about the world's upright, however far the controller is tipped back; the middle way between that and all the turning
        // that is not up or down keeps it as quick when the upright is not known exactly. Tilting it like a steering wheel while it lies flat turns nothing.
        const float about = v[1] * up[1] + v[2] * up[2], left = std::copysign(std::min(std::fabs(about) * 1.41f, std::hypot(v[1], v[2])), about); float r = -left, u = v[0];
        // WORLD SPACE: both by the room. To the side is exactly the turn about the upright, up and down the turn about the level line that the controller's left-right axis points along, so a controller held at a lean
        // still moves the view level and upright. Standing on its side that axis points along no level line any more: up and down fades out before it.
        if (gyro_world) { const float size = std::max(.1f, std::hypot(up[0], up[1], up[2])), x = up[0] / size, level = std::sqrt(std::max(0.f, 1 - x * x)), whole = (v[0] * up[0] + about) / size; r = -whole; u = level > .01f ? (v[0] - whole * x) / level * std::clamp((level - .125f) / .125f, 0.f, 1.f) : 0; }
        if (const float all = std::hypot(r, u); all < STILL) { r *= all / STILL; u *= all / STILL; } // the trembling of a hand that means to hold still fades out instead of stopping at an edge
        if (dt > 0 && dt <= .1) { right += (rate_r + r) * dt / 2; upward += (rate_u + u) * dt / 2; } rate_r = r; rate_u = u;
    }
    void way(double now, double& r, double& u) const { // degrees since the start. Between two samples it goes on as it went, so that a frame shows its own moment
        const double more = have ? std::clamp(now - at, 0., .012) : 0; r = right + rate_r * more; u = upward + rate_u * more;
    }
    static constexpr float STILL = .5f; float zero[3] = {};            // zero: what the gyroscope says at rest
private:
    void rest(const float* w, const float* a, double now) { // a second in which nothing moves tells the zero anew. Hands never hold that still; a table or a stand does
        const float s[6] = { w[0], w[1], w[2], a[0], a[1], a[2] }; if (!n || now - from > 2) { from = now; n = 0; } for (int i = 0; i < 6; i++) { if (!n) { lo[i] = hi[i] = s[i]; sum[i] = 0; } lo[i] = std::min(lo[i], s[i]); hi[i] = std::max(hi[i], s[i]); sum[i] += s[i]; } n++;
        const float g = std::max(.1f, std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2])); bool quiet = true; for (int i = 0; i < 6; i++) quiet &= hi[i] - lo[i] < (i < 3 ? 1.2f : .035f * g);
        if (!quiet) { n = 0; return; } if (now - from < 1 || n < 50) return;
        bool near_zero = true; for (int i = 0; i < 3; i++) near_zero &= std::fabs(sum[i] / n) < 4; if (near_zero) for (int i = 0; i < 3; i++) zero[i] = (float)(sum[i] / n); n = 0;
    }
    bool have = false; double at = 0, from = 0, right = 0, upward = 0; float up[3] = { 0, 1, 0 }, rate_r = 0, rate_u = 0, lo[6]{}, hi[6]{}; double sum[6]{}; int n = 0;
};
// All controllers of this run together. One that went away stays in the list, so the sum never jumps back.
inline std::mutex gyro_lock; inline std::deque<GyroSense> gyro_all;
inline GyroSense* gyro_new() { std::lock_guard g(gyro_lock); return &gyro_all.emplace_back(); }
inline void gyro_add(GyroSense* s, const float* w, const float* a, double now) { std::lock_guard g(gyro_lock); s->add(w, a, now); }
inline bool gyro_way(double now, double& r, double& u) { std::lock_guard g(gyro_lock); r = u = 0; for (auto& s : gyro_all) { double x, y; s.way(now, x, y); r += x; u += y; } return !gyro_all.empty(); }
