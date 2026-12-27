// CUSTOM CONTROLS (PC SETTINGS > CONTROLLER): the player's own buttons, holding or toggling, sensitivities and presets for controllers. OFF at first. Switched on for the first time it takes over what
// the game's own OPTIONS > CONTROLS say (the layout, stick inversion, sensitivity, zooming); the game's profile is only read, never written.
// The engine has 55 functions (its EDeviceFunction) and a table that gives each of them one of 16 buttons; the hooks in kbm.cpp ask this table instead while it is on. Kept in userdata/controller.txt.
#pragma once
#include <string>
struct PadState;
constexpr int PAD_FN = 55;
enum : int { PB_TRIANGLE, PB_CIRCLE, PB_CROSS, PB_SQUARE, PB_L2, PB_R2, PB_L1, PB_R1, PB_START, PB_SELECT, PB_L3, PB_R3, PB_UP, PB_RIGHT, PB_DOWN, PB_LEFT, PB_COUNT }; // the engine's numbers; -1 none
struct PadLayout { signed char button[PAD_FN]; bool swap = false, invert_x = false, invert_y = false, aim_toggle = true, sprint_toggle = true, crouch_toggle = false; int look = 100, aim = 100, vertical = 100, vehicle = 100, curve = 0; }; // curve: stick_curve.h. The others per cent. look, aim: 100 is the middle of the game's own slider. vertical: of the sideways speed. vehicle: of what the game does
bool pad_game_layout(PadLayout& l);                                    // kbm.cpp: what the game's profile says now; false when none is loaded
PadLayout pad_first_layout();                                          // the game's first layout with its defaults
void pad_map_load();
bool pad_custom();                                                     // any thread, no lock, as all below
int pad_button(int fn);                                                // the button of an engine function, or -1
bool pad_swap(), pad_invert_x(), pad_invert_y(), pad_aim_toggle(), pad_sprint_toggle(), pad_crouch_toggle();
float pad_look_factor(bool aiming, bool vertical);                     // in the terms of the engine: 0.5 is the middle of its slider
float pad_vehicle_factor();
int pad_curve();                                                       // STICK ACCELERATION (stick_curve.h); the game's own while CUSTOM CONTROLS are off
unsigned pad_map_version();                                            // goes up with every change: the prompts are drawn again
// The rows of the page
enum : int { PR_CUSTOM, PR_LOOK, PR_AIM_SPEED, PR_VERTICAL, PR_VEHICLE, PR_CURVE, PR_AIM, PR_SPRINT, PR_CROUCH, PR_INVERT_X, PR_INVERT_Y, PR_SWAP, PR_PRESET, PR_LOAD, PR_SAVE, PR_SHARE, PR_BINDS }; // no slider as the page's fourteenth row: the one below the panel would show
int pad_rows(); const char* pad_row_label(int row); std::string pad_row_value(int row);
enum : int { PK_VALUE, PK_PRESS, PK_SLIDER }; int pad_row_kind(int row); // a value between two arrows; a row to press; a slider
void pad_row_press(int row); void pad_row_step(int row, int way);
constexpr int PAD_SLIDERS = PR_VEHICLE - PR_LOOK + 1; constexpr int PAD_SLIDER_WIDTH = 150; // the first one's width in the page; each is one wider than the one before, by which the mouse knows them
float pad_slider(int row); void pad_slider(int row, float v);          // 0..1
bool pad_rows_changed();                                               // true once after a change
bool pad_waiting(); void pad_wait_cancel();                            // a row waits for the button it is to get
void pad_capture(PadState& p);                                         // takes it, and keeps it from the menu until it is let go
std::string pad_button_name(int button);                               // as printed on the controller in use
