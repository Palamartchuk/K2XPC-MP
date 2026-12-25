// Keyboard and mouse as devices of their own. Nothing here goes through a controller: the engine asks "is the fire action down", "where does the player walk",
// "how far does the view turn" in a handful of functions (tools/ppurecomp/hooks.txt), and those are answered from the keys and from the raw mouse counts.
#pragma once
#include "runtime.h"
#include <string>
#include <vector>

// A key is its place on the keyboard (PC scan code, +0x100 for the extended ones), so WASD stays a block on every layout.
enum : int { KEY_NONE = 0, KEY_MOUSE1 = 0x200, KEY_MOUSE2, KEY_MOUSE3, KEY_MOUSE4, KEY_MOUSE5, KEY_WHEEL_UP, KEY_WHEEL_DOWN, KEY_COUNT };
enum Act : int { A_FORWARD, A_BACK, A_LEFT, A_RIGHT, A_FIRE, A_AIM, A_ALTFIRE, A_RELOAD, A_USE, A_SWITCH, A_CROUCH, A_SPRINT, A_JUMP, A_MELEE, A_GRENADE, A_PRIMARY, A_SIDEARM, A_HEAVY, A_C4, A_KNIFE, A_LIGHT, A_ZOOMIN, A_ZOOMOUT, A_DIRECTION, A_OBJECTIVES, A_PAUSE,
    A_VFIRE, A_VFIRE2, A_VZOOM, A_VBRAKE, A_VBOOST, A_VVIEW, A_VTURRETL, A_VTURRETR, A_VEXIT, A_COUNT };
struct ActInfo { const char* id, * label; int key; bool vehicle; };
extern const ActInfo kbm_actions[A_COUNT];

void kbm_init();                                                       // before the window opens
int kbm_binding(int act);
std::string kbm_key_name(int key);                                     // as printed on the user's keyboard: "W", "L SHIFT", "MOUSE 1"
bool kbm_active();                                                     // the keyboard or the mouse was used last, not a controller
bool kbm_cut_scene();                                                  // the game plays a cut scene now (it asks whether its skip button is down, not fire), whatever device is in use; not while the player lies wounded
bool kbm_in_play();                                                    // a mission is played now: the game reads the player's controls, whatever device is in use. Any thread
void kbm_pad_used();                                                   // a controller was used just now
// The rows of the options page: first the settings, then one per action, last "reset". Kept as text in userdata/controls.txt.
enum : int { ROW_INVERT, ROW_ASSIST, ROW_AIM, ROW_SPRINT, ROW_CROUCH, ROW_ACTIONS, ROW_RESET = ROW_ACTIONS + A_COUNT, ROW_COUNT };
const char* kbm_row_label(int row);
std::string kbm_row_value(int row);
void kbm_row_press(int row);                                           // changes the setting, or waits for the key that the action is to get
bool kbm_rows_changed();                                               // true once after a change
// The sliders above those rows, each with its value as a number beside it: the mouse, the mouse while aiming, and tanks, exoskeletons and mounted guns
enum : int { SLIDE_MOUSE, SLIDE_AIM, SLIDE_VEHICLE, SLIDE_COUNT };
const char* kbm_slider_label(int s); float kbm_slider_step(int s);     // one step as a part of the slider's length: 0.1, or one per cent
float kbm_slider(int s); void kbm_slider(int s, float v);              // 0..1
constexpr int GFX_SLIDER_WIDTH = 143; // the sliders of LEVEL OF DETAIL and, one wider, SATURATION (gfx_slider_row in port_settings.h) in the page
float kbm_slider_width(int s);                                         // in the page
std::string kbm_slider_value(int s);                                   // "10.0", "100%"
struct PadState; void kbm_menu_pad(PadState& p);                       // menus take keys as the buttons they know
int kbm_menu_side(bool take);                                          // left (-1) or right (1) was pressed in a menu, by any device; held, it comes again and again. `take` ends it
