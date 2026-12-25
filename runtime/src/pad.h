// Host controllers, in PS3 terms. Buttons use the cellPad bit layout; sensors are in PS3 units (512 = zero, 113 per g, 123 per 90 deg/s).
#pragma once
#include <cstddef>
#include <cstdint>

struct PadState {
    uint8_t d1 = 0, d2 = 0;                          // cellPad digital 1 (select..left) and digital 2 (L2..square)
    uint8_t lx = 128, ly = 128, rx = 128, ry = 128;  // 0 = left/up
    uint8_t l2 = 0, r2 = 0;
    uint16_t sx = 512, sy = 399, sz = 512, sg = 512; // accelerometer x/y/z and yaw gyro
    bool motion = false;                             // sensors come from real hardware
    bool gyro = false; float w[3] = {}, a[3] = {};    // all three axes of a PS4 or PS5 controller's gyroscope and accelerometer, as gyro.h wants them
    bool pressure = false; uint8_t press[12] = {};   // how hard each button is pressed (PS3 controllers), in the order of cellPad's data: right, left, up, down, triangle, circle, cross, square, L1, R1, L2, R2
};
// How hard a button is pressed, for the game: `pressed` is 0 or the force of a button without a sensor, `sensor` a PS3 controller's. The buttons decide whether it is pressed at all, as K2XPC
// presses some itself (keyboard and mouse, SKIP's X during a film) and takes others away: those have no force, or a force without a press.
inline uint16_t pad_pressure(uint16_t pressed, uint8_t sensor) { return !pressed ? 0 : sensor ? sensor : pressed; }

// DualShock 4. Calibration comes from the controller's own factory data.
struct Ds4Calib { float acc_bias[3] = {}, acc_per_g[3] = { 8192, 8192, 8192 }, gyro_bias = 0, gyro_per_dps = 16.4f; float zero[3] = {}, per_dps[3] = { 16.4f, 16.4f, 16.4f }; }; // gyro_bias and gyro_per_dps are those of the yaw; zero, per_dps: all three, pitch, yaw, roll
bool ds4_parse_calib(const uint8_t* report, size_t n, bool bluetooth, Ds4Calib& out); // false: implausible, out is unchanged
bool ds4_decode(const uint8_t* report, size_t n, const Ds4Calib& c, PadState& out);   // false: not an input report
// DualSense (PS5), read as itself: its own reports, sensors and motors. Its factory calibration has the layout ds4_parse_calib reads for USB.
bool ds5_decode(const uint8_t* report, size_t n, const Ds4Calib& c, PadState& out);   // false: not a full input report (Bluetooth sends short ones until asked for calibration)

void ds4_start();                                    // begins looking for PS3, PS4 and PS5 controllers; they may come and go
int ds4_count();
bool ds4_get(int index, PadState& out);              // index counts connected controllers
void ds4_rumble(int index, uint8_t small_on, uint8_t large);
const char* ds4_kind(int index);                     // "PS3", "PS4" or "PS5", nullptr when there is no such controller

// Tilt for pads without sensors: turn is -1 (90 degrees anticlockwise) to 1 (90 degrees clockwise).
void pad_tilt(PadState& s, float turn);
