// Key caps and mouse pictures for the prompts. The game keeps its HUD icons on one 1024x512 texture, with the lower right part empty. While keyboard and mouse are in use the renderer
// shows a copy of that texture, four times as fine, with the caps drawn into the empty part; the game's own data stays untouched.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace rsx {
struct KeyCap { std::string text; int mouse = 0; bool over = false; int x = 0, y = 0, w = 0, h = 0; int pad = 0; uint32_t color = 0xFFFFFF; bool dim = false; };
// pad: a controller button of our own drawing, in the dark style of the game's caps, with `text` on it in `color` (0xRRGGBB): 1 a round face button, 2 a shoulder button, 3 a trigger,
// 4 a stick, 5 a small round button, 6 7 a stick with an arrow going round it anticlockwise and clockwise, 8 9 a Steam Deck's View and Menu buttons (two windows, three lines; no text), 10 to 13 triangle, circle, cross and square, 14 to 17 the d-pad with its upper, right, lower or left arm lit (no text). dim: greyed, as the game's pictures of a button that cannot be used. // mouse: 1..3 button, 4 wheel up, 5 wheel down, 6 movement, 7 8 going round anticlockwise and clockwise, 0 a key with this text.
// The place is in texels of the original. It is filled in, or given with `over` to replace a picture of the original
bool icon_caps(uint32_t ea, std::vector<KeyCap>& caps);               // lays them out and draws them in the background; false when they do not fit. ea: the texture
void icon_caps_show(bool on);
uint32_t icon_sheet_seen();                                            // where the renderer last met the sheet, 0 before
struct TexDesc; struct Image;
Image* icon_sheet_image(const TexDesc& d);                             // renderer thread: the copy to use for this texture, or null
bool icon_sheet_changed();                                             // renderer thread, once per frame: texture units must look again
}
