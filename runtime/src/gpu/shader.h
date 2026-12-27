// RSX (NV40 family) vertex and fragment microcode to SPIR-V. Pure functions: no Vulkan objects, no guest memory.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace rsx {
using u8 = uint8_t; using u16 = uint16_t; using u32 = uint32_t; using u64 = uint64_t; using s32 = int32_t;
struct Unhandled : std::runtime_error { using std::runtime_error::runtime_error; };

// ---- descriptor layout shared with the renderer
enum : u32 { SET_STATE = 0, SET_TEX = 1, SET_CAPTURE = 2,               // set numbers
             B_VERTEX = 0, B_VS = 1, B_FS = 2,                          // set 0 bindings
             VTEX_BINDING = 16 };                                       // set 1: fragment units 0..15, vertex units 16..19

// ---- vertex programs
enum : u8 { VT_NONE = 0, VT_S1 = 1, VT_F = 2, VT_SF = 3, VT_UB = 4, VT_S32K = 5, VT_CMP = 6, VT_UB256 = 7, VT_NATIVE = 8 }; // NATIVE: constant host float4
struct VertexAttrib {
    u8 type = VT_NATIVE, size = 4;
    u8 freq = 0;                                                        // 0 per vertex, 1 index / divisor, 2 index % divisor
    u8 flags = 0;                                                       // 1 = address and stride are multiples of four
    bool operator==(const VertexAttrib&) const = default;
};
struct VpInfo {                                                         // facts derived from the microcode
    u32 in_mask = 0, out_mask = 0;                                      // v[] read, o[] written
    u32 tex_mask = 0;
    bool indexed = false;                                               // c[A0 + n]: needs all 512 constants
    std::vector<u16> consts;                                            // used c[] slots, ascending; the uniform block holds just these
    u32 count = 0;                                                      // instructions up to and including END
};
struct VpOptions {
    VertexAttrib attr[16];                                              // only the entries in VpInfo::in_mask matter
    u32 reads = 0;                                                      // FP inputs (bit = FP input number) that must exist as outputs
    bool points = false;                                                // write the point size
    bool capture = false;                                               // tests: store every o[] to a buffer instead of drawing
};
VpInfo vp_scan(const u8* code, u32 max_instructions);                   // big-endian microcode; stops at END
std::vector<u32> vp_translate(const u8* code, const VpInfo& info, const VpOptions& opt);
// Uniform block VS: vec4 clip_scale, clip_offset; uvec4 attr[popcount(in_mask)] {byte base, stride, divisor, 0}; vec4 c[]
inline u32 vs_block_vec4s(const VpInfo& i) { return 2 + __builtin_popcount(i.in_mask) + (i.indexed ? 512 : (u32)i.consts.size()); }

// ---- fragment programs
enum : u8 { TK_2D = 0, TK_3D = 1, TK_CUBE = 2, TK_SHADOW = 3, TK_QUINCUNX = 4, TK_1D = 5, TK_UNNORM = 8, TK_SAMPLES = 16, TK_MS = 32, TK_MSD = 64, TK_BOX = 128 }; // TK_UNNORM: coordinates in texels, combined with the rest
// TK_SAMPLES: a full-screen pass reads the samples of a multisampled surface as neighbouring texels, and the internal resolution is raised. See Fp::samples.
// TK_MS, with TK_SAMPLES: the image itself is multisampled (two samples). TK_MSD: and it is the depth, read as the three bytes the engine's programs expect (remap AA93).
// TK_BOX, with TK_2D and TK_MS: the texture unit's linear filter between the samples as texels, done by the program. With TK_QUINCUNX: the plain mean of the two samples instead of the filter; with TK_SAMPLES as well: the first of them alone.
constexpr u8 TK_SCALE = TK_UNNORM | TK_SAMPLES;
constexpr u8 SAMPLES_MORE = 0x80, SAMPLES_RAISED = 0x40, SAMPLES_COUNT = 0x3F; // RAISED: the count stands for the engine's two (MSAA OFF, 4X, 8X)
struct FpInfo {
    u32 size = 0;                                                       // bytes up to END, including a trailing constant
    u32 in_mask = 0, tex_mask = 0, out_mask = 0;
    bool kill = false;
    std::vector<u16> consts;                                            // every inline constant quad, ascending
    u8 tex_used[16] = {};                                               // per unit: components of the sampled value (x = 1 .. w = 8) that can influence a result
};
struct FpOptions {
    u32 control = 0;                                                    // SET_SHADER_CONTROL
    u8 tex[16] = {};                                                    // TK_*
    u8 outputs = 15;                                                    // colour targets that exist; the rest are not exported
    u8 alpha_func = 0;                                                  // 0 = no test, else 1 + (NEVER..ALWAYS = 0..7)
    u16 point_sprite = 0;                                               // TEXn replaced by the point coordinate
    u16 centroid = 0;                                                   // TEXn sampled at the centroid
    u8 samples = 1;                                                     // of the target. SAMPLES_MORE: the images read with TK_MS have more than two. A program that reads them into a target with more than two runs once for each two samples: see Fp::pair
    bool stipple = false;                                               // drop pixels by a 32x32 pattern, appended to the uniform block as 32 words
    bool srgb = false;                                                  // encode the colour outputs as sRGB
    // Round each write to a half register to fp16. The packed bits go through an integer XOR with a uniform that is always zero,
    // because NVIDIA's compiler turns both unpackHalf2x16(packHalf2x16(x)) and a conversion to a real fp16 type and back into plain x.
    bool exact_half = true;
    bool depth32 = false;    // the depth (TK_MSD) is a 32-bit float
    bool real_half = false;  // round through a real fp16 type (vk.real_half)
    bool operator==(const FpOptions&) const = default;
};
FpInfo fp_scan(const u8* code, u32 max_bytes, u32 control);             // microcode as stored in guest memory
// buffered: ascending subset of FpInfo::consts that is read from the uniform block; the rest become literals.
// Uniform block FS: vec4 wpos, misc {ddy sign, alpha reference, integer 0, 0}; vec4 c[buffered]; vec4 texel scale {1 / texture size, 1 / target size}[one per unit in tex_mask with TK_UNNORM or TK_SAMPLES]; uvec4 pattern[8] if stipple
std::vector<u32> fp_translate(const u8* code, const FpInfo& info, const std::vector<u16>& buffered, const FpOptions& opt);
inline u32 fp_word(const u8* p) { return (u32)p[2] << 24 | (u32)p[3] << 16 | (u32)p[0] << 8 | p[1]; } // 16-bit halves are stored swapped
}
