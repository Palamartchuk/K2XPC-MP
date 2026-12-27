// Settings of the port itself: what the "PC SETTINGS" pages change. Kept as text in userdata/port_settings.txt; KZ_HEIGHT and KZ_FPS override them for a run.
#pragma once
#include <atomic>
#include <string>
struct PortSettings { int width = 1280, height = 720; int fps = 30; int fov = 80; int weapon_fov = 60; int aim_fov = 70; bool direct_input = true; int display = 1; bool vibration = true; int counter = 0; int msaa = 0, post_height = 0; unsigned fx_off = 0; int cut_fps = 30; bool trophies = true; int shadows = 0, lod = 100; }; // cut_fps: 30 cut scenes at the console's rate (ORIGINAL), 1 at FRAME RATE (UNLOCKED) // fps: 30, 45, 60, 75, 90, 120, 0 the monitor's refresh, -2 half of it, -1 UNCAPPED. counter: 0 off, 1 FPS, 2 DETAILED // display: 0 a window, 1 borderless over the whole monitor, 2 exclusive fullscreen // direct_input: the controller turns the view in every frame, as the mouse does (kbm.cpp); off: the console's 15 Hz // these are what the console does. The last three are horizontal angles: the world, the weapon and arms, the world while aiming
extern std::atomic<int> shot_live;                                     // tests: the next frame goes to live_N.bmp (gpu/state.cpp)
PortSettings port_settings();                                          // any thread
void port_settings_load();
bool gpu_integrated();                                                 // gpu/vk.cpp: no graphics card of its own, only what is built into the processor. Makes a Vulkan instance: not for every frame
// The rows of the pages DISPLAY (up to GFX_QUALITY), GRAPHICS (up to GFX_PAD), CONTROLLER (up to GFX_CHEATS), CHEATS (up to GFX_TROPHIES; from GFX_LEVELS on in the main menu only) and TROPHIES > OPTIONS, each a value between two arrows; SATURATION and LEVEL OF DETAIL are sliders
enum { GFX_DISPLAY, GFX_ASPECT, GFX_RESOLUTION, GFX_FPS, GFX_CUT_FPS, GFX_COUNTER, GFX_SATURATION, GFX_HDR, GFX_HDR_WHITE, GFX_HDR_PEAK, GFX_FOV, GFX_WEAPON_FOV, GFX_AIM_FOV, GFX_QUALITY, GFX_MSAA = GFX_QUALITY, GFX_SHADOWS, GFX_LOD, GFX_POST_RES, GFX_MOTION, GFX_DOF, GFX_BLOOM, GFX_LENS, GFX_GRAIN, GFX_COLOR, GFX_VIGNETTE, GFX_PAD, GFX_VIBRATION = GFX_PAD, GFX_INPUT, GFX_GYRO, GFX_GYRO_TYPE, GFX_GYRO_SENS, GFX_ZONE_LEFT, GFX_ZONE_RIGHT, GFX_CHEATS, GFX_AMMO = GFX_CHEATS, GFX_GRENADES, GFX_GOD, GFX_CROSSHAIR, GFX_LEVELS, GFX_ELITE, GFX_TROPHIES, GFX_ROWS };
// shadows: the width of the largest shadow map, 0: as many times the console's 1024 as the picture is larger. lod: how far detail reaches, in per cent of the console's (spurs.cpp, detail_view)
// GFX_ZONE_LEFT, GFX_ZONE_RIGHT: how far a stick may stand off its middle without doing anything, per cent, 0 the console's 29 (stick_zone.h)
// GFX_GYRO: 0 off, 1 while looking through a weapon's sights and in vehicles, whose guns always aim, 2 always. It turns the view as INPUT DELAY: REDUCED does the stick, so the two go together. GFX_GYRO_TYPE: 0 player space, 1 world space (gyro.h). GFX_GYRO_SENS: how far the view turns for the controller's own turn, per cent
// msaa: 0 the console's two samples and its filter, 2, 4, 8 (1, one sample shown, only for tests: KZ_MSAA=1; it was no faster). post_height: 0 the console's 640x360, or the lines of the pictures the post effects work on. fx_off: gpu/post.h, GFX_MOTION is bit 0 and so on
void display_mode_changed(); // gpu/vk.cpp: the window takes the new DISPLAY MODE
void picture_shape_changed(); // gpu/vk.cpp: a window takes the shape of the picture
void pad_rumble_stop();     // input.cpp: all motors off
extern std::atomic<unsigned> msaa_unsafe;                              // samples (2 | 4 | 8) this card cannot be trusted with (gpu/depth_test.cpp): the menu shows OFF for them and passes them over
const char* gfx_label(int row);
std::string gfx_value(int row);
int gfx_now(int row);                                                  // a row's value as it is kept; any thread and without a lock
void gfx_step(int row, int way);                                       // the next value (1) or the one before (-1); saved at once. Resolution and frame rate go round, angles stop at their limits
bool gfx_cut_warning();                                                // true once after CUTSCENE FRAME RATE was set to UNLOCKED: the menu asks whether the player means it
void gfx_cut_original();                                               // the answer was no
float picture_shape();                                                 // width / height of the picture: 16 / 9, or what ASPECT RATIO makes it. Any thread
constexpr int GFX_SLIDERS = 2; constexpr int gfx_slider_row(int k) { return k ? GFX_SATURATION : GFX_LOD; }
float gfx_slider(int row); void gfx_slider(int row, float v); int gfx_slider_steps(int row); int lod_percent(); // one of the two as a place on its slider, 0..1; the steps between both ends; LEVEL OF DETAIL's value for the visibility program, any thread and without a lock
// GFX_SATURATION: how strong the colours of the whole picture are, per cent, 100 the game's own. Applied as the picture goes to the screen (gpu/saturation.cpp); at 100 nothing is done at all
// GFX_HDR: 1 the picture goes to the screen as HDR10, if the screen shows HDR (gpu/hdr.cpp). GFX_HDR_WHITE, GFX_HDR_PEAK: how bright white and the brightest lights are, nits; 0 AUTO: the desktop's white, the screen's peak
void gfx_default();                                                    // the angles of the console
