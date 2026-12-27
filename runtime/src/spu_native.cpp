// The heaviest SPU routines of the game, written for this processor: docs/NATIVE.md. They replace recompiled functions of the game module when it is loaded (replace.h) and leave
// exactly what those would have left in the local store: KZ_NATIVE=check runs both and compares. KZ_NATIVE=0 uses the recompiled ones, KZ_NATIVE=<names> only those named.
#include "replace.h"
#include "runtime.h"
#include "spu.h"
#include <kz/game_link.h>
#include <kz/spu_ops.h>
#include <atomic>
#include <bit>
#include <chrono>
#include <array>
#include <map>
#include <mutex>
#include <string>
using namespace kz; using namespace kz::spu;
namespace {
constexpr u32 LS = 0x3ffff;
__forceinline u32 bs(u32 v) { return __builtin_bswap32(v); }
__forceinline V splat(int v) { return _mm_set1_epi32(v); }
__forceinline u32 lw(const u8* ls, u32 a) { u32 v; memcpy(&v, ls + (a & (LS & ~3u)), 4); return __builtin_bswap32(v); }
__forceinline void sw(u8* ls, u32 a, u32 v) { v = __builtin_bswap32(v); memcpy(ls + (a & (LS & ~3u)), &v, 4); }
__forceinline float lane(V v, u32 axis) { alignas(16) float x[4]; _mm_store_ps(x, f(v)); return x[3 - axis]; }
SpuFn function_at(const SpuProgram& p, u32 pc) { return spu_lookup(p, 0, pc); }
const SpuProgram* program(const char* name) { for (u32 i = 0; i < kSpuProgramCount; i++) if (!strcmp(kSpuPrograms[i]->name, name)) return kSpuPrograms[i]; return nullptr; }

// Numbers this large (or beyond the host's range) do not occur; the recompiled function would take them as the console did.
thread_local u64 given_up; // how often a native routine left the work to the recompiled one: KZ_NATIVE=check tells
__forceinline bool usual(V v) { return !_mm_movemask_ps(_mm_cmp_ps(f(_mm_and_si128(v, splat(0x7fffffff))), _mm_set1_ps(1073741824.0f), _CMP_NLT_UQ)); }

// ---- rays through the world's collision mesh ("MOPP" byte code: a tree of planes that ends in triangles). The physics engine has it in three programs, only at other addresses.
struct Mopp { const char* program; u32 self, shapes, filter, cache, miss; SpuFn filter_fn, miss_fn; };
Mopp mopps[] = { { "wws04", 0xc9c8, 0x11640, 0x76f0, 0x11ad0, 0x107f8 }, { "elf04", 0x15860, 0x19d00, 0xe070, 0x19c90, 0x13a00 }, { "elf02", 0x1fdf0, 0x26180, 0x12138, 0x288a0, 0x13d20 } };

struct Ray { V a, b; };                                 // its two ends, in the space of the current part of the tree: 256 units wide
struct Space { V off; float factor; u32 shift, first; }; // from the mesh's space to that one, and what to add to the numbers of the triangles
// The physics engine keeps pieces of the game's memory in small caches in the local store: four places for each address, the one not asked for the longest goes. at: the cache's description.
// Where the piece at ea is; 0: control goes back to the caller with *out.
__forceinline u32 piece_at(SpuContext& c, u8* ls, u32 at, V ea, u32 size, u32 tag, SpuFn miss_fn, u32 miss, u32 sp, u32 back, u32* out) {
    const u32 h = lw(ls, at), line = lw(ls, h + 80) + (w0(ea) >> 3 & lw(ls, h + 32)); const V hit = _mm_cmpeq_epi32(ea, ld(ls, line + 16)), place = _mm_and_si128(hit, ld(ls, line));
    st(ls, line + 32, _mm_andnot_si128(hit, _mm_add_epi32(ld(ls, line + 32), splat(1)))); if (const u32 p = w0(orx(place))) [[likely]] return p;
    c.r[0] = pref(back); c.r[1] = pref(sp); c.r[3] = ld(ls, at); c.r[4] = ea; c.r[5] = il((int)size); c.r[6] = il((int)tag); c.r[7] = pref(line); c.r[8] = il(1);
    const u32 r = spu_call(c, ls, miss_fn, miss, back); if (r != back) [[unlikely]] { *out = r; return 0; } return w0(c.r[3]);
}
struct Walk { SpuContext& c; u8* ls; u32 vm, sp; const Mopp& m; };

// Where the segment crosses a plane, from the distances p and q of its ends: the console's steps, in its order.
__forceinline V cut(const Ray& s, float p, float q) {
    const __m128 P = _mm_set_ss(p), d = _mm_sub_ss(P, _mm_set_ss(q)), y = _mm_div_ss(_mm_set_ss(1.0f), d), e = _mm_mul_ss(P, y), t1 = _mm_fmadd_ss(_mm_fnmadd_ss(e, d, P), y, e);
    const __m128 t = _mm_shuffle_ps(t1, t1, 0), u = _mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1.0f), t), f(s.a)); return i(_mm_fmadd_ps(t, f(s.b), u));
}
// Piece n of the program, 512 bytes.
__forceinline u32 piece(Walk& w, u32 n, u32 back, u32* out) { return piece_at(w.c, w.ls, w.m.cache, splat((int)(lw(w.ls, w.vm + 240) + (n << 9))), 0x200, 5, w.m.miss_fn, w.m.miss, w.sp, w.m.self + back, out); }
// A triangle (or another shape) was reached: the engine's own functions find out whether the ray hits it. 0, or what to return.
__declspec(noinline) u32 reached(Walk& w, u32 number, u32 n, const Space& q) {
    SpuContext& c = w.c; u8* ls = w.ls; const u32 vm = w.vm, sp = w.sp, self = w.m.self; const V box = ld(ls, vm + 208), key = _mm_or_si128(_mm_and_si128(splat((int)(n << 8)), ld(ls, vm + 224)), splat((int)(number + q.first)));
    const auto method = [&](u32 shape, u32 at) { return lw(ls, w.m.shapes + (lw(ls, shape + 12) << 6) + at) & 0x3fffc; };
    #define CALL(ret, call) { const u32 back = self + (ret); c.r[0] = pref(back); c.r[1] = pref(sp); const u32 r = call; if (r != back) [[unlikely]] return r; }
    c.r[3] = box; c.r[4] = key; c.r[5] = pref(sp + 128); CALL(0x340, spu_call_indirect(c, ls, method(w0(box), 36), back))
    const V shape = c.r[3];
    if (const V fl = ld(ls, vm + 112); _mm_extract_epi32(fl, 2)) {
        c.r[3] = _mm_add_epi32(rotqbyi(fl, 4), splat(-16)); c.r[4] = pref(vm + 80); c.r[5] = shape; c.r[6] = box; c.r[7] = key; CALL(0x378, spu_call(c, ls, w.m.filter_fn, w.m.filter, back))
        if (!(w0(c.r[3]) >> 24)) return 0;
    }
    if (const V col = ld(ls, vm + 160); w0(col)) {
        const u32 at = w0(col); st(ls, at + 64, _mm_add_epi32(ld(ls, at + 64), splat(1)));
        c.r[3] = shape; c.r[4] = pref(vm + 80); c.r[5] = col; CALL(0x3e8, spu_call_indirect(c, ls, method(w0(shape), 28), back))
        const u32 to = w0(ld(ls, vm + 160)); st(ls, to + 64, _mm_add_epi32(ld(ls, to + 64), splat(-1))); if (!(w0(c.r[3]) >> 24)) return 0;
        st(ls, vm + 128, il(1)); st(ls, vm + 144, ld(ls, to + 16)); sw(ls, to + (lw(ls, to + 64) << 2) + 80, w0(key)); return 0;
    }
    const V res = ld(ls, vm + 192); st(ls, sp + 80, key); st(ls, sp + 64, shape); st(ls, sp + 112, res); st(ls, sp + 96, ld(ls, w0(res) + 32));
    c.r[3] = shape; c.r[4] = pref(vm + 80); c.r[5] = pref(sp + 64); c.r[6] = ld(ls, vm + 176); CALL(0x1750, spu_call_indirect(c, ls, lw(ls, lw(ls, w0(shape)) + 12) & 0x3fffc, back))
    const u32 at = w0(ld(ls, vm + 176)) + 4; st(ls, vm + 144, rotqby(ld(ls, at), pref(at))); return 0;
    #undef CALL
}
// The end of the ray moves to the nearest hit so far.
__forceinline void shorten(Walk& w, Ray& s, const Space& q, float hit) {
    const u8* ls = w.ls; const __m128 t = _mm_set1_ps(hit), u = _mm_mul_ps(_mm_sub_ps(_mm_set1_ps(1.0f), t), f(ld(ls, w.vm + 80))), e = _mm_sub_ps(_mm_fmadd_ps(t, f(ld(ls, w.vm + 96)), u), f(ld(ls, lw(ls, w.vm + 48) + 16)));
    s.b = i(_mm_sub_ps(_mm_mul_ps(e, _mm_set1_ps(q.factor)), f(q.off)));
}
__forceinline float hit_at(const Walk& w) { return std::bit_cast<float>(lw(w.ls, w.vm + 144)); }

// Follows the program at pc (in piece n) with the ray s. 0, or a control value to hand on.
__declspec(noinline) u32 follow(Walk& w, u32 pc, u32 n, Space q, Ray s) {
    #define X(o) &&o
    #define X4(o) X(o), X(o), X(o), X(o)
    #define X16(o) X4(o), X4(o), X4(o), X4(o)
    static const void* const ops[256] = { X(end), X4(scale), X(jump8), X(jump16), X(jump24), X(bad), X(first8), X(first16), X(first32), X(piece16), X(skip5), X(bad), X(bad), // 0
        X(split), X(split), X(split), X(yz_add), X(yz_sub), X(xz_add), X(xz_sub), X(xy_add), X(xy_sub), X(add_add), X(add_sub), X(sub_add), X(sub_sub), X(bad), X(bad), X(bad), // 16
        X(half), X(half), X(half), X(split_far), X(split_far), X(split_far), X(cut8), X(cut8), X(cut8), X(cut24), X(cut24), X(cut24), X4(bad), // 32
        X16(shape_n), X16(shape_n), // 48
        X(shape8), X(shape16), X(shape24), X(shape32), X4(bad), X4(bad), X4(bad), // 80
        X4(tag8), X4(tag16), X4(tag32), X4(bad), // 96
        X16(bad), X16(bad), X16(bad), X16(bad), X16(bad), X16(bad), X16(bad), X16(bad), X16(bad) };
    #undef X16
    #undef X4
    #undef X
    u8* const ls = w.ls; const u8* p; u32 code, near_, far_, axis; float A, B, x, y; // the split planes: everything below A may be in the part at code + near_, everything above B in that at code + far_
    #define NEXT(to) { pc = (to) & LS; p = ls + pc; goto *ops[*p]; }
    #define A_(k) _mm_cvtss_f32(_mm_castsi128_ps(_mm_shuffle_epi32(s.a, 3 - (k))))
    #define B_(k) _mm_cvtss_f32(_mm_castsi128_ps(_mm_shuffle_epi32(s.b, 3 - (k))))
    NEXT(pc)
end: return 0;
bad: kz_log("SPU: the collision mesh has no instruction %u (at %05X, piece %u)", *p, pc, n); spu_fatal(w.c, w.m.self, "bad collision mesh");
scale: {
    const u32 by = *p; const __m128 k = _mm_set1_ps((float)(1 << by)); u32 d; memcpy(&d, p, 4); // the opcode comes first, then x, y, z: from the highest lane down
    const __m128 o = _mm_cvtepi32_ps(_mm_shuffle_epi8(_mm_cvtsi32_si128((int)d), _mm_set_epi32((int)0x80808001, (int)0x80808002, (int)0x80808003, (int)0x80808080)));
    s.a = i(_mm_mul_ps(_mm_sub_ps(f(s.a), o), k)); s.b = i(_mm_mul_ps(_mm_sub_ps(f(s.b), o), k)); q.off = i(_mm_mul_ps(_mm_add_ps(f(q.off), o), k)); q.shift += by; q.factor *= (float)(1 << by); NEXT(pc + 4) }
jump8: NEXT(pc + 2 + p[1])
jump16: NEXT(pc + 3 + (p[1] << 8 | p[2]))
jump24: NEXT(pc + 4 + (p[1] << 16 | p[2] << 8 | p[3]))
first8: q.first += p[1]; NEXT(pc + 2)
first16: q.first += p[1] << 8 | p[2]; NEXT(pc + 3)
first32: q.first = (u32)p[1] << 24 | p[2] << 16 | p[3] << 8 | p[4]; NEXT(pc + 5)
skip5: tag32: NEXT(pc + 5)
tag16: NEXT(pc + 3)                                     // properties of the triangles, which rays do not look at
tag8: NEXT(pc + 2)
piece16: { n = p[1] << 8 | p[2]; u32 r = 0; const u32 at = piece(w, n, 0x1638, &r); if (!at) [[unlikely]] return r; NEXT(at) }
shape_n: return reached(w, *p - 48u, n, q);
shape8: return reached(w, p[1], n, q);
shape16: return reached(w, p[1] << 8 | p[2], n, q);
shape24: return reached(w, p[1] << 16 | p[2] << 8 | p[3], n, q);
shape32: return reached(w, (u32)p[1] << 24 | p[2] << 16 | p[3] << 8 | p[4], n, q);
{   __m128 lo, hi; u32 k;                               // the part of the ray between two planes
cut8: k = *p - 38u; lo = _mm_set_ss((float)p[1]); hi = _mm_set_ss((float)p[2]); pc += 3; goto cut_;
cut24: { k = *p - 41u; const __m128 g = _mm_set_ss(std::bit_cast<float>(lw(ls, w.vm + 64))), fa = _mm_set_ss(q.factor), o = _mm_castsi128_ps(_mm_cvtsi32_si128(k == 0 ? _mm_extract_epi32(q.off, 3) : k == 1 ? _mm_extract_epi32(q.off, 2) : _mm_extract_epi32(q.off, 1)));
    lo = _mm_fmsub_ss(_mm_mul_ss(_mm_set_ss((float)(p[1] << 16 | p[2] << 8 | p[3])), g), fa, o); hi = _mm_fmsub_ss(_mm_mul_ss(_mm_set_ss((float)(p[4] << 16 | p[5] << 8 | p[6])), g), fa, o); pc += 7; }
cut_: { const float l = _mm_cvtss_f32(lo), h = _mm_cvtss_f32(hi); switch (k) { case 0: x = A_(0); y = B_(0); break; case 1: x = A_(1); y = B_(1); break; default: x = A_(2); y = B_(2); }
    const bool up = y > x; if (up ? l > y || x > h : l > x || y > h) return 0;
    const Ray o = s; const float yh = y - h, xh = x - h, yl = y - l, xl = x - l;
    if (xh * yh < 0) (up ? s.b : s.a) = cut(o, xh, yh);
    if (xl * yl < 0) (up ? s.a : s.b) = cut(o, xl, yl); }
    NEXT(pc) }
half: axis = *p - 32u; A = (float)p[1]; B = A + 1.0f; near_ = 0; far_ = p[2]; code = pc + 3; goto one;
split_far: axis = *p - 35u; B = (float)p[1]; A = (float)p[2]; near_ = p[3] << 8 | p[4]; far_ = p[5] << 8 | p[6]; code = pc + 7; goto one;
#define TWO(m, d) B = (float)((int)(p[1] * m) - d); A = (float)((int)(p[2] * m) - d); goto many;
yz_add: x = A_(1) + A_(2); y = B_(1) + B_(2); TWO(2, 0)
yz_sub: x = A_(1) - A_(2); y = B_(1) - B_(2); TWO(2, 255)
xz_add: x = A_(0) + A_(2); y = B_(0) + B_(2); TWO(2, 0)
xz_sub: x = A_(0) - A_(2); y = B_(0) - B_(2); TWO(2, 255)
xy_add: x = A_(0) + A_(1); y = B_(0) + B_(1); TWO(2, 0)
xy_sub: x = A_(0) - A_(1); y = B_(0) - B_(1); TWO(2, 255)
add_add: x = A_(0) + A_(1) + A_(2); y = B_(0) + B_(1) + B_(2); TWO(3, 0)
add_sub: x = A_(0) + A_(1) - A_(2); y = B_(0) + B_(1) - B_(2); TWO(3, 255)
sub_add: x = A_(0) - A_(1) + A_(2); y = B_(0) - B_(1) + B_(2); TWO(3, 255)
sub_sub: x = A_(0) - A_(1) - A_(2); y = B_(0) - B_(1) - B_(2); TWO(3, 510)
#undef TWO
many: axis = 999; near_ = 0; far_ = p[3]; code = pc + 4; goto test;
split: axis = *p - 16u; B = (float)p[1]; A = (float)p[2]; near_ = 0; far_ = p[3]; code = pc + 4;
one: switch (axis) { case 0: x = A_(0); y = B_(0); break; case 1: x = A_(1); y = B_(1); break; default: x = A_(2); y = B_(2); }
test: {
    if (A > x && A > y) NEXT(code + near_)
    if (x > B && y > B) NEXT(code + far_)
    const float xB = x - B, yB = y - B, xA = x - A, yA = y - A; u32 r; Ray half = s;
    if (yB > xB) {                                      // from the near part into the far one
        if (xB * yB < 0) half.b = cut(s, xB, yB);
        if ((r = follow(w, code + near_, n, q, half))) [[unlikely]] return r;
        const u32 at = piece(w, n, 0x17b8, &r); if (!at) [[unlikely]] return r;
        if (xA * yA < 0) s.a = cut(s, xA, yA);
        if (const float hit = hit_at(w); 1.0f > hit) { shorten(w, s, q, hit); if (axis <= 2 && A > lane(s.b, axis)) return 0; }
        NEXT(((code + far_) & 511) | at)
    }
    if (xA * yA < 0) half.b = cut(s, xA, yA);
    if ((r = follow(w, code + far_, n, q, half))) [[unlikely]] return r;
    const u32 at = piece(w, n, 0x1798, &r); if (!at) [[unlikely]] return r;
    if (xB * yB < 0) s.a = cut(s, xB, yB);
    if (const float hit = hit_at(w); 1.0f > hit) { shorten(w, s, q, hit); if (axis <= 2 && lane(s.b, axis) > B) return 0; }
    NEXT((((code + far_) & 511) | at) - far_ + near_) }
    #undef NEXT
    #undef A_
    #undef B_
}

template <u32 N> SpuFn mopp_original;                   // the recompiled function
template <u32 N> u32 mopp_ray(SpuContext& c, u8* ls, u32 pc) {
    const Mopp& m = mopps[N]; const u32 vm = w0(c.r[3]), qa = w0(c.r[4]), ra = w0(c.r[6]); const V r0 = c.r[0], r1 = c.r[1];
    if (pc != m.self) [[unlikely]] return given_up++, mopp_original<N>(c, ls, pc);
    Ray s{ ld(ls, ra), ld(ls, ra + 16) }; Space q{ ld(ls, qa), std::bit_cast<float>(lw(ls, qa + 20)), lw(ls, qa + 16), lw(ls, qa + 24) };
    if (!usual(s.a) || !usual(s.b) || !usual(q.off) || !usual(ld(ls, vm + 80)) || !usual(ld(ls, vm + 96)) || !usual(ld(ls, lw(ls, vm + 48) + 16)) || !usual(splat(std::bit_cast<int>(q.factor))) || !usual(splat((int)lw(ls, vm + 64)))) [[unlikely]] return given_up++, mopp_original<N>(c, ls, pc);
    const u32 sp = w0(r1) - 672; st(ls, sp, r1); Walk w{ c, ls, vm, sp, m };
    if (const u32 r = follow(w, w0(c.r[5]), w0(c.r[7]), q, s)) [[unlikely]] return r;
    c.r[0] = r0; c.r[1] = r1; return w0(r0) & 0x3fffc;
}

// ---- rays through the trees of static meshes: inner nodes split along an axis (two overlapping halves), leaves hold a box and what lies in it. Two programs have it.
struct Tree { const char* program; u32 self, cache, stack, miss, nearest, any; SpuFn miss_fn; }; // nearest and any: what the user's functions nearly always are, namely words of its own
Tree trees[] = { { "wws04", 0x6c58, 0x11a40, 0x11af0, 0x107f8, 0x4838, 0x47c0 }, { "elf04", 0xd5d8, 0x1a100, 0x1a1a0, 0x13a00, 0x48f0, 0x4878 } };
template <u32 N> SpuFn tree_original;
template <u32 N> u32 tree_ray(SpuContext& c, u8* ls, u32 pc) { // (root, scale, offset, from, to, what to do with the leaves, how deep)
    const Tree& m = trees[N]; const V r0 = c.r[0], r1 = c.r[1], user = c.r[8], from = ld(ls, w0(c.r[6])), to = ld(ls, w0(c.r[7])), size = ld(ls, w0(c.r[4])), low = ld(ls, w0(c.r[5])); const u32 deep = w0(c.r[9]), me = w0(user);
    if (pc != m.self || deep > 256 || !usual(from) || !usual(to) || !usual(size) || !usual(low)) [[unlikely]] return given_up++, tree_original<N>(c, ls, pc);
    const __m128 one = _mm_set1_ps(1.0f); __m128 d = _mm_sub_ps(f(to), f(from)); float len = 0;
    {   const __m128 q = _mm_mul_ps(d, d), l = _mm_add_ss(_mm_add_ss(_mm_shuffle_ps(q, q, 3), _mm_shuffle_ps(q, q, 1)), _mm_shuffle_ps(q, q, 2));
        if (_mm_cvtss_f32(l) != 0) { const __m128 y = _mm_div_ss(one, _mm_sqrt_ss(l)), e = _mm_fnmadd_ss(l, _mm_mul_ss(y, y), one), k = _mm_fmadd_ss(e, _mm_mul_ss(y, _mm_set_ss(0.5f)), y); len = _mm_cvtss_f32(_mm_mul_ss(l, k)); d = _mm_mul_ps(d, _mm_shuffle_ps(k, k, 0)); } }
    const __m128 none = _mm_or_ps(_mm_cmpeq_ps(d, _mm_setzero_ps()), f(_mm_setr_epi32(-1, 0, 0, 0))), r = _mm_div_ps(one, d), inv = _mm_andnot_ps(none, _mm_fmadd_ps(_mm_fnmadd_ps(r, d, one), r, r)); // 1/direction, 0 where there is none
    if (_mm_movemask_ps(_mm_cmp_ps(_mm_and_ps(inv, f(splat(0x7fffffff))), _mm_set1_ps(1099511627776.0f), _CMP_NLT_UQ))) [[unlikely]] return given_up++, tree_original<N>(c, ls, pc);
    const __m128 unit = f(splat(0x37800080)), flat = _mm_cmpeq_ps(inv, _mm_setzero_ps()), forth = _mm_cmp_ps(inv, _mm_setzero_ps(), _CMP_GE_OQ), units = _mm_mul_ps(f(size), unit); // 1/65535: the planes are 16-bit numbers
    alignas(16) float A[4], B[4], D[4], S[4], L[4], F[4]; _mm_store_ps(A, _mm_mul_ps(_mm_mul_ps(f(size), inv), unit)); _mm_store_ps(B, _mm_mul_ps(_mm_sub_ps(f(low), f(from)), inv)); _mm_store_ps(D, d); _mm_store_ps(S, f(size)); _mm_store_ps(L, f(low)); _mm_store_ps(F, f(from));
    const u32 sp = w0(r1) - 496; st(ls, sp, r1); u32 bad;
    #define PIECE(var, ea, ret) const u32 var = piece_at(c, ls, m.cache, splat((int)((ea) & ~255u)), 0x100, 0, m.miss_fn, m.miss, sp, m.self + (ret), &bad); if (!var) [[unlikely]] return bad;
    #define METHOD(at, ret) { const u32 back = m.self + (ret); c.r[0] = pref(back); c.r[1] = pref(sp); c.r[3] = user; const u32 r = spu_call_indirect(c, ls, lw(ls, lw(ls, me) + (at)) & 0x3fffc, back); if (r != back) [[unlikely]] return r; }
    #define NODE(p) { const u32 a_ = (p) + (node & 255); n0 = lw(ls, a_); n1 = lw(ls, a_ + 4); }
    #define NEAREST(x, ret) float x; if (lw(ls, lw(ls, me) + 16) == m.nearest) [[likely]] x = std::bit_cast<float>(lw(ls, me + 80)); else { METHOD(16, ret) x = std::bit_cast<float>(w0(c.r[3])); } x = len * x; // the nearest hit so far
    struct Later { u32 node; float from, to; } later[256]; u32 n = 0, node = w0(c.r[3]), n0, n1; float t0 = 0, t1, end; // the part of the ray in the node: from t0 to t1; no farther than end
    { PIECE(p, node, 0x878) NODE(p) } const V top = ld(ls, m.stack); st(ls, m.stack, _mm_add_epi32(top, splat((int)((deep * 16 + 127) & ~127u)))); // its own stack is not in the local store, but the place is taken as before
    { NEAREST(x, 0x210) t1 = len; end = len > x ? x : len; }
    for (;;) {
        while ((int)n0 < 0) {
            const u32 k = 3 - (n0 & 3), a = node + (n0 & 0x7ffffffc), b = a + 8; const float q1 = (float)(int)(n1 >> 16), q2 = (float)(int)(n1 & 0xffff);
            if (D[k] == 0) [[unlikely]] {
                const auto part = [&](float q) { const __m128 w = _mm_set_ss(65535.0f), y = _mm_div_ss(one, w), x = _mm_mul_ss(_mm_set_ss(q), y); return _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(S[k]), _mm_fmadd_ss(_mm_fnmadd_ss(x, w, _mm_set_ss(q)), y, x), _mm_set_ss(L[k]))); };
                const float eps = std::bit_cast<float>(0x38d1b717u); const bool in1 = !(part(q1) - eps > F[k]), in2 = !(F[k] > part(q2) + eps);
                if (!in1 && !in2) goto next; if (in1 && in2) { if (n >= deep) [[unlikely]] goto deeper; later[n++] = { b, t0, t1 }; node = a; } else node = in2 ? a : b;
            } else {
                const bool up = D[k] > 0; const float p1 = _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(q1), _mm_set_ss(A[k]), _mm_set_ss(B[k]))), p2 = _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(A[k]), _mm_set_ss(q2), _mm_set_ss(B[k])));
                const u32 first = up ? a : b, second = up ? b : a; const float leaves = up ? p2 : p1, enters = up ? p1 : p2; // the ray leaves the first half, enters the second
                if (t0 > leaves) node = second; else if (enters > end) node = first;
                else {
                    if (n >= deep) [[unlikely]] goto deeper;
                    later[n++] = { second, enters > t0 ? enters : t0, t1 }; if (t1 > leaves) t1 = leaves; NEAREST(x, 0x8f0) end = t1 > x ? x : t1; node = first;
                }
            }
            PIECE(p, node, 0x820) NODE(p)
        }
        if (n0 != 0x7fffffff) {                         // a leaf with something in it
            const u32 at = node + n1; PIECE(p, at, 0x898) const V box = _mm_load_si128((const V*)(ls + ((p + (at & 255)) & 0x3fff0)));
            const __m128 lo = _mm_fmadd_ps(units, _mm_cvtepi32_ps(_mm_shuffle_epi8(box, _mm_set_epi32((int)0x80800001, (int)0x80800203, (int)0x80800405, (int)0x80800607))), f(low)), hi = _mm_fmadd_ps(units, _mm_cvtepi32_ps(_mm_shuffle_epi8(box, _mm_set_epi32((int)0x80800809, (int)0x80800a0b, (int)0x80800c0d, (int)0x80800e0f))), f(low));
            const __m128 inside = _mm_andnot_ps(_mm_or_ps(_mm_cmpgt_ps(lo, f(from)), _mm_cmpgt_ps(f(from), hi)), f(splat(-1))), h = _mm_mul_ps(_mm_sub_ps(hi, f(from)), inv), l = _mm_mul_ps(_mm_sub_ps(lo, f(from)), inv);
            const __m128 out = _mm_blendv_ps(_mm_blendv_ps(l, h, forth), f(splat(0x7f7fffed)), flat), in = _mm_blendv_ps(_mm_blendv_ps(h, l, forth), f(splat((int)0xff7fffed)), flat);
            const __m128 o = _mm_min_ss(_mm_min_ss(_mm_min_ss(_mm_shuffle_ps(out, out, 3), _mm_shuffle_ps(out, out, 2)), _mm_shuffle_ps(out, out, 1)), _mm_set_ss(end)), i_ = _mm_max_ss(_mm_max_ss(_mm_max_ss(_mm_shuffle_ps(in, in, 3), _mm_shuffle_ps(in, in, 2)), _mm_shuffle_ps(in, in, 1)), _mm_set_ss(t0));
            const __m128 met = _mm_blendv_ps(_mm_cvtss_f32(o) > _mm_cvtss_f32(i_) ? f(splat(-1)) : _mm_setzero_ps(), inside, flat);
            if ((_mm_movemask_ps(met) & 14) == 14) { c.r[4] = pref(n0); METHOD(8, 0x750) }
        }
    next:
        do { if (!n) goto done; const Later& e = later[--n]; node = e.node; t0 = e.from; t1 = e.to; PIECE(p, node, 0x32c) NODE(p) NEAREST(x, 0x28c) end = t1 > x ? x : t1; } while (!(end > t0));
    }
deeper: kz_log("SPU: a mesh's tree is deeper than the %u levels it says", deep); spu_fatal(c, m.self, "bad collision tree");
done:
    st(ls, m.stack, top); bool hit; if (lw(ls, lw(ls, me) + 12) == m.any) [[likely]] hit = lw(ls, me + 96) != 0; else { METHOD(12, 0x520) hit = w0(c.r[3]) >> 24; }
    c.r[3] = splat(hit); c.r[0] = r0; c.r[1] = r1; return w0(r0) & 0x3fffc;
    #undef PIECE
    #undef METHOD
    #undef NODE
    #undef NEAREST
}

// ---- skinning: a vertex follows three bones. Its position, now and one frame ago (for motion blur), its normal, and in one of the two forms two tangents.
struct Bone { __m256 row[4]; };                         // this frame's matrix in the lower half, the last frame's in the upper one, in the host's byte order
constexpr u32 skin_at[] = { 0x50c0, 0x54c0 };           // without and with tangents. Functions with one entry do not look at pc, and the compiler then lets their callers pass anything
template <bool T> SpuFn skin_original;
template <bool T> u32 skin(SpuContext& c, u8* ls, u32 pc) { // (out, positions, normals, the rest, matrices, last frame's, how many)
    constexpr u32 step = T ? 20 : 14; const u32 out = w0(c.r[3]) & 0x3fff0, pos = w0(c.r[4]) & 0x3fff0, nor = w0(c.r[5]) & 0x3fff0, att = (w0(c.r[6]) + 6) & LS, now = w0(c.r[7]), last = w0(c.r[8]), n = w0(c.r[9]);
    const auto apart = [&](u32 at, u32 size) { return at + size <= 0x40000 && (at + size <= out || out + 32 * n <= at); };
    if (!n || n > 8192 || out + 32 * n > 0x40000 || !apart(pos, 16 * n) || !apart(nor, 16 * n) || !apart(att, step * n + 16)) [[unlikely]] return given_up++, skin_original<T>(c, ls, pc);
    alignas(32) Bone bones[256]; u8 known[256] = {}; int odd = 0; // odd: a number that recompiled code would have to look at closely
    const __m256 mag = _mm256_castsi256_ps(_mm256_set1_epi32(0x7fffffff)), limit = _mm256_set1_ps(1073741824.0f);
    const auto bone = [&](u32 b) -> const Bone& {
        Bone& o = bones[b]; if (known[b]) [[likely]] return o; known[b] = 1; __m256 bad = _mm256_setzero_ps();
        for (u32 k = 0; k < 4; k++) { o.row[k] = _mm256_insertf128_ps(_mm256_castps128_ps256(f(ld(ls, now + b * 64 + k * 16))), f(ld(ls, last + b * 64 + k * 16)), 1); bad = _mm256_or_ps(bad, _mm256_cmp_ps(_mm256_and_ps(o.row[k], mag), limit, _CMP_NLT_UQ)); }
        odd |= _mm256_movemask_ps(bad) & 0xee; return o;
    };
    const __m128 byte = f(splat(0x3b808081)), sbyte = f(splat(0x3c010204)), one = _mm_set1_ps(1.0f), two31 = _mm_set1_ps(2147483648.0f), top = f(splat(0x7fffffff));
    const auto fixed = [&](__m128 x) { const __m128 y = _mm_mul_ps(x, two31); return _mm_xor_si128(_mm_cvttps_epi32(y), _mm_cmpgt_epi32(i(y), splat(0x4effffff))); }; // 1.0 = 2^31
    __m128 bad = _mm_setzero_ps();
    for (u32 v = 0; v < n; v++) {
        const u8* a = ls + att + v * step; const V raw = _mm_loadu_si128((const V*)a), pv = ld(ls, pos + v * 16), nv = ld(ls, nor + v * 16); const Bone& b0 = bone(a[5]), & b1 = bone(a[6]), & b2 = bone(a[7]);
        bad = _mm_or_ps(bad, _mm_or_ps(_mm_cmp_ps(_mm_and_ps(f(pv), top), _mm256_castps256_ps128(limit), _CMP_NLT_UQ), _mm_cmp_ps(_mm_and_ps(f(nv), top), _mm256_castps256_ps128(limit), _CMP_NLT_UQ)));
        const __m128 w = _mm_mul_ps(_mm_cvtepi32_ps(_mm_cvtepu8_epi32(raw)), byte), w1 = _mm_shuffle_ps(w, w, 0x55); const __m256 W0 = _mm256_broadcastss_ps(w), W1 = _mm256_broadcastss_ps(w1), W2 = _mm256_broadcastss_ps(_mm_sub_ss(one, _mm_add_ss(w, w1)));
        const auto blend = [&](__m256 x, __m256 y, __m256 z) { return _mm256_fmadd_ps(z, W2, _mm256_fmadd_ps(y, W1, _mm256_mul_ps(x, W0))); };
        const __m256 P = _mm256_castsi256_ps(_mm256_broadcastsi128_si256(pv)), px = _mm256_permute_ps(P, 0xff), py = _mm256_permute_ps(P, 0xaa), pz_ = _mm256_permute_ps(P, 0x55);
        const auto moved = [&](const Bone& b) { return _mm256_add_ps(_mm256_fmadd_ps(b.row[2], pz_, _mm256_fmadd_ps(b.row[1], py, _mm256_mul_ps(b.row[0], px))), b.row[3]); };
        const __m256 where = _mm256_add_ps(blend(moved(b0), moved(b1), moved(b2)), _mm256_setzero_ps()); const __m128 here = _mm256_castps256_ps128(where); // + 0: no -0
        const V motion = fixed(_mm_sub_ps(here, _mm256_extractf128_ps(where, 1)));
        const __m128 nx = _mm_shuffle_ps(f(nv), f(nv), 0xff), ny = _mm_shuffle_ps(f(nv), f(nv), 0xaa), nz_ = _mm_shuffle_ps(f(nv), f(nv), 0x55);
        const auto low = [](__m256 x) { return _mm256_castps256_ps128(x); }; const auto turned = [&](const Bone& b) { return _mm_fmadd_ps(low(b.row[2]), nz_, _mm_fmadd_ps(low(b.row[1]), ny, _mm_mul_ps(low(b.row[0]), nx))); };
        const __m128 N = _mm_fmadd_ps(turned(b2), low(W2), _mm_fmadd_ps(turned(b1), low(W1), _mm_mul_ps(turned(b0), low(W0))));
        __m128 S1 = N, S2 = N;
        if constexpr (T) { // both tangents, signed bytes
            const __m256i t = _mm256_srai_epi32(_mm256_shuffle_epi8(_mm256_broadcastsi128_si256(raw), _mm256_setr_epi32((int)0x80808080, (int)0x0a808080, (int)0x09808080, (int)0x08808080, (int)0x80808080, (int)0x0d808080, (int)0x0c808080, (int)0x0b808080)), 24);
            const __m256 t2 = _mm256_mul_ps(_mm256_cvtepi32_ps(t), _mm256_broadcastss_ps(sbyte)), tx = _mm256_permute_ps(t2, 0xff), ty = _mm256_permute_ps(t2, 0xaa), tz = _mm256_permute_ps(t2, 0x55);
            const auto turn2 = [&](const Bone& b) { const auto row = [&](u32 k) { return _mm256_broadcast_ps((const __m128*)&b.row[k]); }; return _mm256_fmadd_ps(row(2), tz, _mm256_fmadd_ps(row(1), ty, _mm256_mul_ps(row(0), tx))); };
            const __m256 both = blend(turn2(b0), turn2(b1), turn2(b2)); S1 = _mm256_castps256_ps128(both); S2 = _mm256_extractf128_ps(both, 1);
        }
        const __m128 h1 = _mm_unpackhi_ps(N, S1), h2 = _mm_unpackhi_ps(S2, S2); __m128 X = _mm_movehl_ps(h2, h1), Y = _mm_movelh_ps(h1, h2), Z = _mm_movehl_ps(_mm_unpacklo_ps(S2, S2), _mm_unpacklo_ps(N, S1)); // the three x, y and z
        const __m128 l = _mm_add_ps(_mm_add_ps(_mm_mul_ps(X, X), _mm_mul_ps(Y, Y)), _mm_mul_ps(Z, Z));
        if (_mm_movemask_ps(_mm_cmpeq_ps(l, _mm_setzero_ps()))) [[unlikely]] { const V r = rsqrt(i(l)); X = f(fm(i(X), r)); Y = f(fm(i(Y), r)); Z = f(fm(i(Z), r)); }
        else { const __m128 r = _mm_div_ps(one, _mm_sqrt_ps(l)); X = _mm_mul_ps(X, r); Y = _mm_mul_ps(Y, r); Z = _mm_mul_ps(Z, r); }
        if constexpr (T) { const __m128 k = f(_mm_setr_epi32(0x3f800000, 0x3f7fe000, 0x3f7fe000, 0x3f7fe000)); X = _mm_mul_ps(X, k); Y = _mm_mul_ps(Y, k); Z = _mm_mul_ps(Z, f(_mm_setr_epi32(0x3f800000, 0x3f7fc000, 0x3f7fc000, 0x3f7fc000))); }
        const V xi = fixed(X), yi = fixed(Y), zi = fixed(Z), front = _mm_unpacklo_epi64(_mm_unpacklo_epi32(xi, yi), _mm_unpacklo_epi32(zi, _mm_shuffle_epi32(motion, 0x55))); // normal and the motion's z: 16 bits each
        V second = _mm_shuffle_epi8(front, _mm_setr_epi8(15, 14, 3, 2, 7, 6, 11, 10, -1, -1, -1, -1, -1, -1, -1, -1));
        if constexpr (T) second = _mm_or_si128(second, _mm_shuffle_epi8(_mm_or_si128(_mm_or_si128(_mm_and_si128(zi, splat((int)0xffc00000)), _mm_and_si128(_mm_srli_epi32(yi, 10), splat(0x3ff800))), _mm_srli_epi32(xi, 21)), _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, 7, 6, 5, 4, 11, 10, 9, 8))); // 11, 11 and 10 bits
        V* const to = (V*)(ls + out + v * 32); _mm_store_si128(to, _mm_or_si128(_mm_shuffle_epi8(i(here), _mm_setr_epi8(15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, -1, -1, -1, -1)), _mm_shuffle_epi8(motion, _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, 15, 14, 11, 10)))); _mm_store_si128(to + 1, second);
    }
    if (odd | (_mm_movemask_ps(bad) & 14)) [[unlikely]] return given_up++, skin_original<T>(c, ls, pc); // nothing it reads was changed
    return w0(c.r[0]) & 0x3fffc;
}

// ---- light probes: the up to four probes nearest to a point, from a tree of some 2,000 (96 bytes each, the first quadword is the place and the axis the node splits). The rest of the job only reads the
// ones found, so the tree stays in main memory: "loads" in spu.cpp.
SpuFn probes_original;
__forceinline V i_(__m128 x) { return _mm_castps_si128(x); }
u32 probes(SpuContext& c, u8* ls, u32 pc) { // (description, out, point)
    SpuThread& t = *(SpuThread*)c.user; const u32 d = w0(c.r[3]), n = lw(ls, d + 12), base = lw(ls, d + 20) & LS; const V point = c.r[5]; const u8* nodes = ls + base; bool away = false;
    if (n > 1 << 16 || base & 15 || base + 96 * n > 0x40000 || !n) { spu_settle(t); return given_up++, probes_original(c, ls, pc); }
    for (u32 k = 0; k < t.later_n; k++) if (const auto& l = t.later[k]; base < l.ls + l.size && l.ls < base + 96 * n) { if (base < l.ls || base + 96 * n > l.ls + l.size) { spu_settle(t); break; } nodes = g_mem + l.ea + (base - l.ls); away = true; }
    const auto fetch = [&](u32 a) { if (away && a) memcpy(ls + a, nodes + (a - base), 96); };
    if (n <= 5) { for (u32 k = 1; k < n; k++) fetch(base + 96 * k); return given_up++, probes_original(c, ls, pc); } // takes them all
    const float far_ = std::bit_cast<float>(lw(ls, d + 8)); if (!usual(point) || !(far_ <= 3.40282347e38f)) [[unlikely]] { // far_ is the largest number there is
         spu_settle(t); return given_up++, probes_original(c, ls, pc); }
    // The four nearest so far, the nearest first (from the lowest lane up). Which way the search goes cannot be foretold, so there are as few branches as possible.
    __m128 dist = _mm_set1_ps(far_), largest = _mm_setzero_ps(); V found = _mm_setzero_si128(); alignas(16) struct { u32 child; float gap; } way[40]; u32 deep = 0, i = 1; const u32 last = (n - 1) >> 1;
    const auto node = [&](u32 k) { return _mm_shuffle_epi8(_mm_loadu_si128((const V*)(nodes + k * 96)), _mm_set_epi32(0x00010203, 0x04050607, 0x08090a0b, 0x0c0d0e0f)); };
    const auto visit = [&](u32 k) {
        const __m128 x = _mm_sub_ps(f(point), f(node(k))), q = _mm_mul_ps(x, x), r = _mm_add_ss(_mm_add_ss(_mm_shuffle_ps(q, q, 3), _mm_shuffle_ps(q, q, 2)), _mm_shuffle_ps(q, q, 1)), R = _mm_shuffle_ps(r, r, 0); largest = _mm_max_ps(largest, R);
        const V behind = i_(_mm_cmpgt_ps(dist, R)), further = _mm_slli_si128(behind, 4); // the places after the new one; those after the first of them get what was before them
        dist = _mm_blendv_ps(dist, _mm_blendv_ps(R, f(_mm_slli_si128(i_(dist), 4)), f(further)), f(behind)); found = _mm_blendv_epi8(found, _mm_blendv_epi8(splat((int)(base + 96 * k)), _mm_slli_si128(found, 4), further), behind);
    };
    for (;;) {
        while (i <= last) { // to the leaf the point is in
            const V q = node(i); alignas(16) float x[4]; _mm_store_ps(x, _mm_sub_ps(f(point), f(q))); const float g = x[3 - (_mm_cvtsi128_si32(q) & 3)]; i = 2 * i + (g > 0); way[deep++] = { i, g * g };
        }
        if (i < n) visit(i); const float reach = _mm_cvtss_f32(_mm_shuffle_ps(dist, dist, 3));
        u32 up = i >> 1; for (;;) { // back, until the other side of a node can hold something nearer
            deep--; if ((way[deep].child == i) & (reach > way[deep].gap)) break;
            i = up; up >>= 1; if (!up) goto done;
        }
        visit(up); i ^= 1; deep++;
    }
done:
    const bool odd = !(_mm_cvtss_f32(largest) < 1e30f);
    if (odd) [[unlikely]] { spu_settle(t); return given_up++, probes_original(c, ls, pc); }
    alignas(16) u32 four[4]; _mm_store_si128((V*)four, found); for (const u32 a : four) fetch(a); st(ls, w0(c.r[4]), _mm_shuffle_epi32(found, 0x1b)); return w0(c.r[0]) & 0x3fffc;
}

// ---- the synthesiser's resampler (elf19, 4800): each sample is four neighbours weighed by one of 256 sets of four numbers. 8 at a time here, with the additions in the console's order.
constexpr u32 RESAMPLE = 0x4800; SpuFn resample_original;
constexpr u8 WINDOWS[64] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27 };
__forceinline float big(const u8* p) { u32 v; memcpy(&v, p, 4); return std::bit_cast<float>(__builtin_bswap32(v)); }
u32 resample(SpuContext& c, u8* ls, u32 pc) {
    // (state: step, position, ..; samples, one before the first; out; how many)
    const u32 state = w0(c.r[3]) & (LS & ~15u), first = w0(c.r[4]) - 12, to = w0(c.r[5]) & (LS & ~15u), n = w0(c.r[6]); const float step = big(ls + state), from = big(ls + state + 4); const u8* weights = ls + 0x104f0;
    if (pc != RESAMPLE || (first & 3) || !n || (n & 7) || n > 4096 || !(step >= 0) || !(from >= 0) || !(step <= 64) || !(from <= 65536)) return given_up++, resample_original(c, ls, pc);
    const float end = _mm_cvtss_f32(_mm_fmadd_ss(_mm_set_ss(step), _mm_set_ss((float)n), _mm_set_ss(from))); const u32 in = first & LS, used = (u32)end * 4 + 64;
    if (in + used > 0x40000 || to + n * 4 > 0x40000 || (in < to + n * 4 && to < in + used) || (state < to + n * 4 && to < state + 16) || memcmp(ls + 0x11570, WINDOWS, 64)) return given_up++, resample_original(c, ls, pc);
    const __m128 steps = _mm_set1_ps(4.0f * step), k = _mm_set_ps(3, 2, 1, 0); __m128 at = _mm_fmadd_ps(k, _mm_set1_ps(step), _mm_set1_ps(from));
    const __m256i order = _mm256_broadcastsi128_si256(_mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3)); __m256 most = _mm256_setzero_ps(); const u8* s = ls + in; u8* d = ls + to; const __m256 sign = _mm256_set1_ps(-0.0f);
    for (u32 i = 0; i < n; i += 8, d += 32) {
        const __m128 next = _mm_add_ps(at, steps); const __m256 both = _mm256_set_m128(next, at); at = _mm_add_ps(next, steps);
        alignas(32) u32 a[8], w[8]; _mm256_store_si256((__m256i*)a, _mm256_cvttps_epi32(both)); _mm256_store_si256((__m256i*)w, _mm256_and_si256(_mm256_cvttps_epi32(_mm256_mul_ps(both, _mm256_set1_ps(4096))), _mm256_set1_epi32(0xff0)));
        const auto tap = [&](u32 j) { const auto two = [&](const u8* x, const u8* y) { return _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_inserti128_si256(_mm256_castsi128_si256(_mm_loadu_si128((const V*)x)), _mm_loadu_si128((const V*)y), 1), order)); }; return _mm256_mul_ps(two(weights + w[j], weights + w[j + 4]), two(s + a[j] * 4, s + a[j + 4] * 4)); };
        const __m256 m0 = tap(0), m1 = tap(1), m2 = tap(2), m3 = tap(3), l0 = _mm256_unpacklo_ps(m0, m1), l1 = _mm256_unpacklo_ps(m2, m3), h0 = _mm256_unpackhi_ps(m0, m1), h1 = _mm256_unpackhi_ps(m2, m3);
        const auto low = [](__m256 x, __m256 y) { return _mm256_shuffle_ps(x, y, 0x44); }; const auto high = [](__m256 x, __m256 y) { return _mm256_shuffle_ps(x, y, 0xee); };
        const __m256 r = _mm256_add_ps(_mm256_add_ps(_mm256_add_ps(high(l0, l1), high(h0, h1)), _mm256_add_ps(low(l0, l1), low(h0, h1))), _mm256_setzero_ps()); most = _mm256_max_ps(_mm256_andnot_ps(sign, r), most); // a number that is none is left out by max, so it comes first below
        most = _mm256_or_ps(most, _mm256_cmp_ps(r, r, _CMP_UNORD_Q)); _mm256_store_si256((__m256i*)d, _mm256_shuffle_epi8(_mm256_castps_si256(r), order));
    }
    if (_mm256_movemask_ps(_mm256_cmp_ps(most, _mm256_set1_ps(1099511627776.0f), _CMP_NLT_UQ))) [[unlikely]] return given_up++, resample_original(c, ls, pc); // beyond what the host's numbers hold as the console's do: from the start, nothing it reads has changed
    sw(ls, state + 4, std::bit_cast<u32>(_mm_cvtss_f32(_mm_add_ss(_mm_sub_ss(_mm_set_ss(end), _mm_set_ss((float)(u32)end)), _mm_setzero_ps())))); return w0(c.r[0]) & 0x3fffc;
}

// ---- light probes, second half (wws05, 4c98): what comes out of the first is nine colours; each of the 8x8 texels is their sum, weighed by nine numbers of its own.
constexpr u32 TEXELS = 0x4c98, COLOURS = 0x44b0; SpuFn texels_original, colours_fn;
struct Weights { u8 raw[3312]; bool usual = false; alignas(32) __m256 of[32][9]; }; // the table, two texels side by side
const Weights& weights_of(const u8* table) {
    static thread_local Weights* t = new (_mm_malloc(sizeof(Weights), 64)) Weights(); if (t->usual && !memcmp(t->raw, table, sizeof t->raw)) [[likely]] return *t;
    memcpy(t->raw, table, sizeof t->raw); bool good = true; for (u32 i = 0; i < 64; i++) for (u32 j = 0; j < 9; j++) { const float w = big(t->raw + i * 52 + j * 4); good &= w > -65536 && w < 65536; for (u32 k = 0; k < 4; k++) ((float*)&t->of[i / 2][j])[(i & 1) * 4 + k] = w; } t->usual = good; return *t;
}
u32 texels(SpuContext& c, u8* ls, u32 pc) {
    if (pc != TEXELS) return texels_original(c, ls, pc);
    const u32 sp = w0(c.r[1]); st(ls, sp - 16, c.r[80]); c.r[80] = c.r[3]; st(ls, sp - 32, c.r[81]); c.r[81] = c.r[5]; st(ls, sp + 16, c.r[0]); st(ls, sp - 208, c.r[1]); c.r[1] = ai(c.r[1], -208); c.r[5] = ai(c.r[1], 32); c.r[0] = pref(TEXELS + 0x28);
    if (const u32 n = spu_call_flow(c, ls, colours_fn, COLOURS, TEXELS + 0x28); n != TEXELS + 0x28) [[unlikely]] return n;
    const u32 me = w0(c.r[80]), table = lw(ls, me + 16) + 16, floats = lw(ls, me + 28), out = w0(c.r[81]); bool fine = !(table & 3) && (table & LS) + 3312 <= 0x40000 && !(floats & 15) && (floats & LS) + 1024 <= 0x40000 && !(out & 15) && (out & LS) + 256 <= 0x40000;
    const __m256i order = _mm256_broadcastsi128_si256(_mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3)); __m256 C[9]; for (u32 j = 0; j < 9; j++) { C[j] = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_broadcastsi128_si256(_mm_load_si128((const V*)(ls + ((sp - 208 + 32 + j * 16) & (LS & ~15u))))), order)); fine &= usual(i(_mm256_castps256_ps128(C[j]))); }
    const Weights* w = fine ? &weights_of(ls + (table & LS)) : nullptr; if (!fine || !w->usual) [[unlikely]] return given_up++, texels_original(c, ls, TEXELS + 0x28); // it goes on behind the call
    const __m256 full = _mm256_set1_ps(256), top = _mm256_set1_ps(255); u8* f = ls + (floats & LS), * d = ls + (out & LS);
    for (u32 p = 0; p < 32; p += 4, f += 128, d += 32) {
        const auto& W = w->of; __m256 a[4]; for (u32 q = 0; q < 4; q++) a[q] = _mm256_mul_ps(C[1], W[p + q][1]); for (u32 q = 0; q < 4; q++) a[q] = _mm256_fmadd_ps(C[0], W[p + q][0], a[q]);
        for (u32 j = 2; j < 9; j++) for (u32 q = 0; q < 4; q++) a[q] = _mm256_fmadd_ps(C[j], W[p + q][j], a[q]);
        __m256i b[4]; for (u32 q = 0; q < 4; q++) { a[q] = _mm256_add_ps(a[q], _mm256_setzero_ps()); _mm256_storeu_si256((__m256i*)(f + q * 32), _mm256_shuffle_epi8(_mm256_castps_si256(a[q]), order)); b[q] = _mm256_cvttps_epi32(_mm256_max_ps(_mm256_min_ps(_mm256_mul_ps(a[q], full), top), _mm256_setzero_ps())); }
        const __m256i x = _mm256_packus_epi16(_mm256_packs_epi32(b[0], b[1]), _mm256_packs_epi32(b[2], b[3])); _mm256_storeu_si256((__m256i*)d, _mm256_permutevar8x32_epi32(x, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7)));
    }
    c.r[0] = ld(ls, sp + 16); c.r[1] = ai(c.r[1], 208); c.r[80] = ld(ls, sp - 16); c.r[81] = ld(ls, sp - 32); return w0(c.r[0]) & 0x3fffc;
}

// ---- both, one after the other
struct Range { u32 from, size; };                       // of the local store: what a routine used for itself and nobody reads afterwards
struct Compared { const char* name; Range (*own)(SpuContext& c, const u8* ls); std::atomic<u64> runs, other, given_up, native_ns, recompiled_ns; std::map<std::pair<u32, u32>, std::array<u64, 5>> places; };
u64 now() { return (u64)std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
u32 compare(Compared& k, SpuFn native, SpuFn recompiled, SpuContext& c, u8* ls, u32 pc) {
    struct Copy { alignas(64) u8 ls[0x40000]; SpuContext c; }; static thread_local Copy* before = (Copy*)_mm_malloc(sizeof(Copy), 64), * after = (Copy*)_mm_malloc(sizeof(Copy), 64);
    static thread_local bool inside; if (inside) return recompiled(c, ls, pc); // the recompiled function calls itself through the same entry
    inside = true; memcpy(before->ls, ls, sizeof before->ls); memcpy(&before->c, &c, sizeof c); for (u32 i = 0; i < 0x40000; i += 64) _mm_prefetch((const char*)ls + i, _MM_HINT_T0); const u32 sp = w0(c.r[1]); const Range own = k.own(c, ls);
    // Who comes second finds the memory in the processor's caches: they take turns. "after" gets what the first has left, ls and c what the second has.
    const bool turn = k.runs++ & 1; const auto run = [&](bool nat) { const u64 t = now(), g = given_up; const u32 r = (nat ? native : recompiled)(c, ls, pc); if (nat && given_up != g) k.given_up++; (nat ? k.native_ns : k.recompiled_ns) += now() - t; return r; };
    u32 a = run(!turn); memcpy(after->ls, ls, sizeof after->ls); memcpy(&after->c, &c, sizeof c); memcpy(ls, before->ls, sizeof before->ls); memcpy(&c, &before->c, sizeof c); for (u32 i = 0; i < 0x40000; i += 64) _mm_prefetch((const char*)ls + i, _MM_HINT_T0);
    u32 b = run(turn); inside = false;
    // Where the two differ, and how often in each of the four words: 0 a place in the local store, 1 one above the caller's stack pointer, 2 a register (all four together), 3 the address returned to
    static std::mutex lock; bool any = false; const auto place = [&](u32 kind, u32 at, const void* x, const void* y) { u32 v[4], u[4]; memcpy(v, x, 16); memcpy(u, y, 16); any = true; std::lock_guard g(lock); auto& e = k.places[{ kind, at }]; if (!e[4]++ && (kind || at < 0x1a200 || at >= 0x1e000)) kz_log("native %s: %s %05X: %08X %08X %08X %08X, not %08X %08X %08X %08X", k.name, kind == 2 ? "register" : kind == 1 ? "stack" : "at", at, bs(v[0]), bs(v[1]), bs(v[2]), bs(v[3]), bs(u[0]), bs(u[1]), bs(u[2]), bs(u[3])); for (u32 w = 0; w < 4; w++) e[w] += v[w] != u[w]; };
    if (turn) std::swap(a, b); const auto differ = [&](u32 kind, u32 at, const void* x, const void* y) { turn ? place(kind, at, y, x) : place(kind, at, x, y); }; // (native, recompiled)
    if (a != b) { const u32 x[4] = { a }, y[4] = { b }; place(3, pc, x, y); }
    for (u32 r = 1; r < 128; r++) if ((r < 2 || r >= 80) && memcmp(&c.r[r], &after->c.r[r], 16)) differ(2, r, &after->c.r[r], &c.r[r]);
    for (u32 at = 0; at < sizeof before->ls; at += 16) if ((at >= sp ? at != sp + 16 : at < sp - 0x6000) && at - own.from >= own.size && memcmp(ls + at, after->ls + at, 16)) at >= sp ? differ(1, at - sp, after->ls + at, ls + at) : differ(0, at, after->ls + at, ls + at);
    if (any) k.other++;
    if (const u64 n = k.runs; !(n & (n - 1)) && n >= 64) {
        std::string say; char line[100]; std::lock_guard g(lock); u64 clock = 0; for (auto& [w, e] : k.places) { if (!w.first && w.second >= 0x1a200 && w.second < 0x1e000) { clock += e[4]; continue; } snprintf(line, sizeof line, " %s%X(%llu %llu %llu %llu)", w.first == 2 ? "r" : w.first == 1 ? "sp+" : w.first == 3 ? "to " : "", w.first == 2 ? w.second / 10 * 16 + w.second % 10 : w.second, (unsigned long long)e[0], (unsigned long long)e[1], (unsigned long long)e[2], (unsigned long long)e[3]); if (say.size() < 700) say += line; }
        kz_log("native %s: %llu runs, %llu with other results, %llu left to the recompiled one; %.2f us instead of %.2f; places:%s; time stamps %llu", k.name, (unsigned long long)n, (unsigned long long)k.other, (unsigned long long)k.given_up.load(), k.native_ns / 1e3 / n, k.recompiled_ns / 1e3 / n, say.c_str(), (unsigned long long)clock);
    }
    return b;
}
Range mopp_own(SpuContext& c, const u8*) { return { w0(c.r[6]), 32 }; } // the ray, which becomes shorter
Compared mopp_compared[] = { { "rays wws04", mopp_own }, { "rays elf04", mopp_own }, { "rays elf02", mopp_own } };
// KZ_NATIVE=check,junk: the recompiled function against itself, with other leftovers in the stack below and in the registers a caller does not fill. What differs then is what nothing gave a value.
bool junk() { static const char* e = getenv("KZ_NATIVE"); return e && strstr(e, "junk"); }
void litter(SpuContext& c, u8* ls) { const u32 sp = w0(c.r[1]); for (u32 a = sp - 0x3000; a < sp; a += 16) st(ls, a, splat(0x01010101 * (a >> 4 & 63))); for (u32 r = 8; r < 80; r++) c.r[r] = splat(0x00100401 * r); }
template <u32 N> u32 mopp_junk(SpuContext& c, u8* ls, u32 pc) { litter(c, ls); return mopp_original<N>(c, ls, pc); }
template <u32 N> u32 mopp_both(SpuContext& c, u8* ls, u32 pc) { return pc != mopps[N].self ? mopp_original<N>(c, ls, pc) : compare(mopp_compared[N], junk() ? &mopp_junk<N> : &mopp_ray<N>, mopp_original<N>, c, ls, pc); }

template <u32 N> Range tree_own(SpuContext& c, const u8* ls) { return { lw(ls, trees[N].stack), w0(c.r[9]) * 16 + 128 }; } // its list of nodes to come
Compared tree_compared[] = { { "trees wws04", tree_own<0> }, { "trees elf04", tree_own<1> } };
template <u32 N> u32 tree_junk(SpuContext& c, u8* ls, u32 pc) { const V r8 = c.r[8], r9 = c.r[9]; litter(c, ls); c.r[8] = r8; c.r[9] = r9; return tree_original<N>(c, ls, pc); }
template <u32 N> u32 tree_both(SpuContext& c, u8* ls, u32 pc) { return pc != trees[N].self ? tree_original<N>(c, ls, pc) : compare(tree_compared[N], junk() ? &tree_junk<N> : &tree_ray<N>, tree_original<N>, c, ls, pc); }

Range nothing(SpuContext&, const u8*) { return {}; }
Compared skin_compared[] = { { "skinning", nothing }, { "skinning with tangents", nothing } };
template <bool T> u32 skin_both(SpuContext& c, u8* ls, u32 pc) { return compare(skin_compared[T], &skin<T>, skin_original<T>, c, ls, pc); }

Compared probes_compared = { "probes", nothing };
u32 probes_both(SpuContext& c, u8* ls, u32 pc) { return compare(probes_compared, &probes, probes_original, c, ls, pc); }

Compared resample_compared = { "resampler", nothing }, texels_compared = { "texels", nothing };
u32 resample_whole(SpuContext& c, u8* ls, u32 pc) { do pc = resample_original(c, ls, pc); while (pc == 0x4980); return pc; } // the recompiled one comes back after every eight samples
u32 resample_both(SpuContext& c, u8* ls, u32 pc) { return pc != RESAMPLE ? resample_original(c, ls, pc) : compare(resample_compared, &resample, resample_whole, c, ls, pc); }
u32 texels_both(SpuContext& c, u8* ls, u32 pc) { return pc != TEXELS ? texels_original(c, ls, pc) : compare(texels_compared, &texels, texels_original, c, ls, pc); }

bool wanted(const char* name) { static const char* e = getenv("KZ_NATIVE"); return !e || !strcmp(e, "check") || strstr(e, name); }
bool checking(const char* name = nullptr) { static const char* e = getenv("KZ_NATIVE"), * only = getenv("KZ_NATIVE_CHECK"); return e && strstr(e, "check") && (!only || !name || strstr(only, name)); } // KZ_NATIVE_CHECK: compares only these, the others run
template <u32 N> u32 mopp_start() {
    Mopp& m = mopps[N]; const SpuProgram* p = program(m.program); if (!p) return 0;
    const SpuFn fn = function_at(*p, m.self); m.filter_fn = function_at(*p, m.filter); m.miss_fn = function_at(*p, m.miss); if (!fn || !m.filter_fn || !m.miss_fn) return 0;
    mopp_original<N> = (SpuFn)replace_function((void*)fn, (void*)(checking("rays") ? &mopp_both<N> : &mopp_ray<N>)); return mopp_original<N> != nullptr;
}
template <u32 N> u32 tree_start() {
    Tree& m = trees[N]; const SpuProgram* p = program(m.program); if (!p) return 0; const SpuFn fn = function_at(*p, m.self); m.miss_fn = function_at(*p, m.miss); if (!fn || !m.miss_fn) return 0;
    tree_original<N> = (SpuFn)replace_function((void*)fn, (void*)(checking("trees") ? &tree_both<N> : &tree_ray<N>)); return tree_original<N> != nullptr;
}
template <bool T> u32 skin_start() {
    const SpuProgram* p = program("wws23"); const SpuFn fn = p ? function_at(*p, skin_at[T]) : nullptr; if (!fn) return 0;
    skin_original<T> = (SpuFn)replace_function((void*)fn, (void*)(checking("skinning") ? &skin_both<T> : &skin<T>)); return skin_original<T> != nullptr;
}
u32 replace(const char* prog, u32 at, SpuFn& original, SpuFn native, SpuFn both, const char* name) {
    const SpuProgram* p = program(prog); const SpuFn fn = p ? function_at(*p, at) : nullptr; if (!fn) return 0; original = (SpuFn)replace_function((void*)fn, (void*)(checking(name) ? both : native)); return original != nullptr;
}
u32 texels_start() { const SpuProgram* p = program("wws05"); colours_fn = p ? function_at(*p, COLOURS) : nullptr; return colours_fn ? replace("wws05", TEXELS, texels_original, &texels, &texels_both, "texels") : 0; }
u32 probes_start() {
    const SpuProgram* p = program("wws05"); const SpuFn fn = p ? function_at(*p, 0x4178) : nullptr; if (!fn) return 0; const bool both = checking("probes");
    probes_original = (SpuFn)replace_function((void*)fn, (void*)(both ? &probes_both : &probes)); spu_probes_in_place = probes_original && !both; return probes_original != nullptr;
}
}
bool spu_probes_in_place;
void ppu_native_start(); // ppu_native.cpp
void kz::native_code_start() {
    ppu_native_start();
    u32 n = 0, of = 0;
    if (wanted("rays")) { n += mopp_start<0>() + mopp_start<1>() + mopp_start<2>(); of += 3; }
    if (wanted("trees")) { n += tree_start<0>() + tree_start<1>(); of += 2; }
    if (wanted("probes")) { n += probes_start(); of++; }
    if (wanted("skinning")) { n += skin_start<false>() + skin_start<true>(); of += 2; }
    if (wanted("texels")) { n += texels_start(); of++; }
    if (wanted("resampler")) { n += replace("elf19", RESAMPLE, resample_original, &resample, &resample_both, "resampler"); of++; }
    kz_log("native code: %u of %u routines%s", n, of, checking() ? ", compared with the recompiled ones" : "");
}
