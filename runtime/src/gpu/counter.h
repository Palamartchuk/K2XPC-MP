// The FPS counter (PC SETTINGS > DISPLAY > FPS COUNTER). The frames' times come from the flips; the panel is drawn on the CPU by a thread of its own, four times a
// second, at the size of the window's picture, and laid over it when the frame is presented: not part of the frame, F9 pictures or the pause screen.
#pragma once
#include "vk.h"

namespace rsx {
void counter_present(Present& p);                                      // queue thread, backend_flip: notes the flip, and the panel to draw over it if the counter is on
extern std::atomic<u32> present_height;                                // vk.cpp: lines of the picture in the window, 0 without a window
}
