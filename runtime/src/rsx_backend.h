// A renderer as seen by rsx_main.cpp. KZ_GPU selects one: vulkan (default) or null.
#pragma once
#include "runtime.h"
enum { RSX_IDLE, RSX_NEW_COMMANDS, RSX_ACQUIRED };                     // reasons for tick
struct RsxBackend {
    void (*init)();
    void (*method)(u32 method, u32 value);
    void (*methods)(u32 method, const u32* values, u32 count, bool same); // big-endian values for consecutive methods, or all for the same one
    void (*sync)();                                                    // results of everything so far are in guest memory on return
    void (*flip)(u32 offset, u32 pitch, u32 width, u32 height);
    void (*tick)(int why);                                             // the queue is waiting, or the guest may have changed memory since the last command
    void (*report)();                                                  // print what was recorded but not acted on
    void (*discard)(u32 ea, u32 size);                                 // guest memory was released or remapped (any thread)
    bool (*release)(u32 ea, u32 value);                                // a label follows everything so far. True: the renderer stores it once results before it exist; false: store it now
    bool (*aside_begin)(const u32* pairs, u32 count);                  // the end of a frame is set aside (gcm.cpp): its methods change the registers for what follows, and run later
    void (*aside_play)(bool begin);                                    // before and after its methods run
};
inline void (*rsx_need_aside)();                                       // the renderer needs that part done: waits for the job and runs it
constexpr u32 RSX_USER_SIGNAL = 1;                                      // in place of a label: the user interrupt with this value, through rsx_user_signal
inline void (*rsx_user_signal)(u32 value);
extern const RsxBackend rsx_null, rsx_vulkan;

// Capture (KZ_CAPTURE=file [KZ_CAPTURE_FROM=flip KZ_CAPTURE_FLIPS=count]): the command stream and the memory the renderer reads.
bool rsx_capturing();
inline void words_swapped(uint32_t* __restrict d, const uint32_t* __restrict s, uint32_t n) { // big-endian words to host order
    const __m256i sw = _mm256_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12, 3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12); uint32_t i = 0;
    for (; i + 8 <= n; i += 8) _mm256_storeu_si256((__m256i*)(d + i), _mm256_shuffle_epi8(_mm256_loadu_si256((const __m256i*)(s + i)), sw));
    if (i + 4 <= n) { _mm_storeu_si128((__m128i*)(d + i), _mm_shuffle_epi8(_mm_loadu_si128((const __m128i*)(s + i)), _mm256_castsi256_si128(sw))); i += 4; } for (; i < n; i++) d[i] = __builtin_bswap32(s[i]);
}
void rsx_capture_memory(u32 ea, u32 size);                             // called by the renderer before it reads guest memory
