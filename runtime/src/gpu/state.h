// The RSX as seen through its methods. Numbers are the hardware's: class NV4097 on subchannel 0 and the two-dimensional classes.
#pragma once
#include "memory.h"

namespace rsx {
enum Method : u32 {
    DMA_COLOR_B = 0x18C, DMA_COLOR_A = 0x194, DMA_ZETA = 0x198, DMA_REPORT = 0x1A8, DMA_COLOR_C = 0x1B4, DMA_COLOR_D = 0x1B8,
    RT_HORIZ = 0x200, RT_VERT = 0x204, RT_FORMAT = 0x208, PITCH_A = 0x20C, OFFSET_A = 0x210, OFFSET_ZETA = 0x214, OFFSET_B = 0x218, PITCH_B = 0x21C, RT_ENABLE = 0x220, PITCH_ZETA = 0x22C,
    PITCH_C = 0x280, PITCH_D = 0x284, OFFSET_C = 0x288, OFFSET_D = 0x28C, WINDOW_OFFSET = 0x2B8,
    ALPHA_TEST = 0x304, ALPHA_FUNC = 0x308, ALPHA_REF = 0x30C, BLEND_ENABLE = 0x310, BLEND_SRC = 0x314, BLEND_DST = 0x318, BLEND_COLOR = 0x31C, BLEND_EQUATION = 0x320, COLOR_MASK = 0x324,
    STENCIL_TEST = 0x328, STENCIL_MASK = 0x32C, STENCIL_FUNC = 0x330, STENCIL_REF = 0x334, STENCIL_FUNC_MASK = 0x338, STENCIL_FAIL = 0x33C, STENCIL_ZFAIL = 0x340, STENCIL_ZPASS = 0x344, STENCIL_BACK = 0x348, // + 0x20 for the back face
    BLEND_ENABLE_MRT = 0x36C, COLOR_MASK_MRT = 0x370, LOGIC_OP_ENABLE = 0x374, LOGIC_OP = 0x378, BLEND_COLOR2 = 0x37C, BOUNDS_TEST = 0x380, BOUNDS_MIN = 0x384, BOUNDS_MAX = 0x388, CLIP_MIN = 0x394, CLIP_MAX = 0x398,
    LINE_WIDTH = 0x3B8, SCISSOR_H = 0x8C0, SCISSOR_V = 0x8C4, SHADER_PROGRAM = 0x8E4, VIEWPORT_H = 0xA00, VIEWPORT_V = 0xA04, VIEWPORT_OFFSET = 0xA20, VIEWPORT_SCALE = 0xA30,
    POLY_OFFSET_FILL = 0xA68, DEPTH_FUNC = 0xA6C, DEPTH_WRITE = 0xA70, DEPTH_TEST = 0xA74, POLY_OFFSET_FACTOR = 0xA78, POLY_OFFSET_UNITS = 0xA7C, TEXCOORD_CONTROL = 0xB40, VP_UPLOAD = 0xB80,
    VTXBUF = 0x1680, VB_BASE_OFFSET = 0x1738, VB_BASE_INDEX = 0x173C, VTXFMT = 0x1740, CLEAR_REPORT = 0x17C8, COUNT_ENABLE = 0x17CC, GET_REPORT = 0x1800, BEGIN_END = 0x1808, ELEMENT_U16 = 0x180C, ELEMENT_U32 = 0x1810, VERTEX_BATCH = 0x1814, INLINE_ARRAY = 0x1818,
    INDEX_OFFSET = 0x181C, INDEX_FORMAT = 0x1820, INDEX_BATCH = 0x1824, POLY_MODE_FRONT = 0x1828, POLY_MODE_BACK = 0x182C, CULL_FACE = 0x1830, FRONT_FACE = 0x1834, CULL_ENABLE = 0x183C, TEX_CONTROL3 = 0x1840, TEX = 0x1A00,
    SHADER_CONTROL = 0x1D60, Z_CONTROL = 0x1D78, AA_CONTROL = 0x1D7C, SHADER_WINDOW = 0x1D88, CLEAR_DEPTH = 0x1D8C, CLEAR_COLOR = 0x1D90, CLEAR_BUFFERS = 0x1D94, RESTART_ENABLE = 0x1DAC, RESTART_INDEX = 0x1DB0,
    RENDER_ENABLE = 0x1E98, VP_LOAD = 0x1E9C, VP_START = 0x1EA0, POINT_SIZE = 0x1EE0, POINT_SPRITE = 0x1EE8, CONST_LOAD = 0x1EFC, CONST_DATA = 0x1F00, FREQ_OPERATION = 0x1FC0, SHADER_PACKER = 0x1FEC,
};
constexpr u32 LOCAL_EA = 0xC0000000;
u32 dma_ea(u32 dma, u32 offset, const char* what);                     // FEED0000 video memory, FEED0001 main memory; unmapped or unknown is fatal
void aside_write(u32 ea, u32 size, const char* what);                  // call before a transfer writes guest memory: see "the end of a frame, set aside" in state.cpp
void guest_write(u32 ea, u32 size);                                    // call before the renderer itself writes guest memory
bool transfer_method(u32 m, u32 v, bool run = true);                                  // transfer.cpp: the classes on subchannels 1 to 6; false when unknown

struct FrameStats { u32 draws, clears, passes, batches; u64 decode_ns; };
extern FrameStats frame_stats;

struct VulkanOptions { bool window = true, validate = false, load_programs = true; std::string cache_dir; u32 height = 720, width = 0; };                              // height: lines of the internal resolution
void backend_start(const VulkanOptions& o);                            // what rsx_init does, with explicit options; for tools and tests
void backend_method(u32 m, u32 v); void backend_methods(u32 m, const u32* w, u32 n, bool same); // one packet, big-endian words
void backend_sync();
void backend_set_register(u32 m, u32 v);                               // stores a register without triggering anything
bool backend_is_trigger(u32 m);
void backend_flip(u32 offset, u32 pitch, u32 w, u32 h);
void backend_tick(int why);
void backend_report();
void backend_wait();                                                   // the GPU has finished everything
}
