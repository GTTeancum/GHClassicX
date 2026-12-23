// What translated GH2 functions are written in. No processor is modelled:
// R holds the stack pointer, and what passes between the game's functions and those written by hand.
#pragma once
#include <stdint.h>
#include <string.h>

// The toolkit compiles without built-ins, which makes a call of each of these
// even for four bytes. These are done in place when the size is known.
#define memcpy(to, from, n) __builtin_memcpy(to, from, n)
#define memset(to, v, n) __builtin_memset(to, v, n)
#define memcmp(a, b, n) __builtin_memcmp(a, b, n)

typedef int32_t s32;
typedef uint32_t u32;
typedef uint8_t u8;
typedef uint16_t u16;
typedef int16_t s16;
typedef int64_t s64;
typedef uint64_t u64;
typedef float vec __attribute__((vector_size(16)));
typedef s32 veci __attribute__((vector_size(16)));

struct Registers {
    s64 r[12];     // results in 2 and 3, arguments in 4..11
    s64 saved[20]; // only read by split-off function parts
    float f[32];
    u32 sp;
};
extern struct Registers R;

// GH2 keeps its own addresses. The whole block sits at one fixed offset, so
// an access costs nothing beyond the original displacement.
#ifdef PS2_HOST
extern unsigned char* ps2_base;
#define AT(a) (ps2_base + (u32)(a))
#else
#define AT(a) ((unsigned char*)(u32)(a)) // the game's memory lies where it did on the PS2 (xbox.c)
#endif
typedef int8_t __attribute__((may_alias)) m_s8;
typedef uint8_t __attribute__((may_alias)) m_u8;
typedef int16_t __attribute__((may_alias)) m_s16;
typedef uint16_t __attribute__((may_alias)) m_u16;
typedef s32 __attribute__((may_alias)) m_s32;
typedef u32 __attribute__((may_alias)) m_u32;
typedef s64 __attribute__((may_alias, aligned(1))) m_s64;
typedef float __attribute__((may_alias)) m_f32;
typedef float __attribute__((vector_size(16), may_alias)) m_vec;
typedef float __attribute__((vector_size(16), may_alias, aligned(4))) m_vecu;
#define S8(a) (*(m_s8*)AT(a))
#define U8(a) (*(m_u8*)AT(a))
#define S16(a) (*(m_s16*)AT(a))
#define U16(a) (*(m_u16*)AT(a))
#define S32(a) (*(m_s32*)AT(a))
#define U32(a) (*(m_u32*)AT(a))
#define S64(a) (*(m_s64*)AT(a))
#define F32(a) (*(m_f32*)AT(a))
#define VEC(a) (*(m_vec*)AT(a))

// The game's functions pass what they take and give in the processor's registers. Those that may be called through
// their address, which could be any of them there, share one pattern; what does not fit it goes through R, and so do
// their float results.
#ifdef PS2_HOST
#define PASS
#else
#define PASS __attribute__((regcall))
#endif
#ifdef __i386__
#define NAMED(name) asm("_" name)
#else
#define NAMED(name) asm(name)
#endif
typedef s32 PASS ps2_code(s32, s32, s32, float, float, float, float);
#define UNSET ({ s32 u; u; }) // a register nobody looks at (needs -no-enable-noundef-analysis)
#define UNSET_F ({ float u; u; })
struct ps2_entry { u32 address; void* code; };
#ifdef PS2_HOST
struct ps2_known { u32 address; void (*code)(void); int gives, gives_float; };
#endif
extern const struct ps2_entry ps2_entries[]; // in order of address
extern const unsigned ps2_entry_count;
void* PASS ps2_find(u32 address) __attribute__((const)) NAMED("ps2_find");
void ps2_call(u32 address); // for code written by hand: arguments and results in R
_Noreturn void ps2_trap(u32 address);
_Noreturn void ps2_missing(u32 address);
_Noreturn void ps2_break(void);
u32 ps2_count(void); // 294.912 MHz

#define PS2_INLINE static inline __attribute__((always_inline, unused))
PS2_INLINE u32 ps2_bits(float f) { u32 v; memcpy(&v, &f, 4); return v; }
PS2_INLINE float ps2_float(u32 v) { float f; memcpy(&f, &v, 4); return f; }
// Nor has it anything that is not a number: every pattern has its place in the
// order and equals itself. GH2 relies on it, comparing slots it never filled.
PS2_INLINE s32 ps2_rank(float f) { const u32 v = ps2_bits(f); return v >> 31 ? -(s32)(v & 0x7fffffff) : (s32)v; }
#define PS2_COMPARE(name, op) PS2_INLINE int name(float a, float b) { \
    return __builtin_expect(__builtin_isunordered(a, b), 0) ? ps2_rank(a) op ps2_rank(b) : a op b; }
PS2_COMPARE(ps2_eq, ==)
PS2_COMPARE(ps2_lt, <)
PS2_COMPARE(ps2_le, <=)
PS2_INLINE float ps2_abs(float f) { return ps2_float(ps2_bits(f) & 0x7fffffff); }
// The PS2 has no infinities. Division by zero gives its largest number.
PS2_INLINE float ps2_fdiv(float a, float b) {
    if (__builtin_expect(b == 0, 0)) return ps2_float(((ps2_bits(a) ^ ps2_bits(b)) & 0x80000000u) | 0x7f7fffffu);
    return a / b;
}
PS2_INLINE float ps2_sqrt(float a) { return __builtin_sqrtf(ps2_abs(a)); }
PS2_INLINE u32 ps2_trunc(float f) {
    if (__builtin_expect(f >= 2147483648.f, 0)) return 0x7fffffffu;
    if (__builtin_expect(f <= -2147483648.f, 0)) return 0x80000000u;
    return (u32)(s32)f;
}
PS2_INLINE void ps2_div(s32 a, s32 b, s64* lo, s64* hi) {
    if (!b) { *lo = a < 0 ? 1 : -1; *hi = a; }
    else if (b == -1) { *lo = (s32)(0u - (u32)a); *hi = 0; }
    else { *lo = a / b; *hi = a % b; }
}
PS2_INLINE void ps2_divu(u32 a, u32 b, s64* lo, s64* hi) {
    if (!b) { *lo = -1; *hi = (s32)a; }
    else { *lo = (s32)(a / b); *hi = (s32)(a % b); }
}
PS2_INLINE s64 ps2_ldl(u32 a, s64 v) {
    const unsigned n = 8 * (7 - (a & 7));
    return (s64)((u64)S64(a & ~7u) << n | ((u64)v & (((u64)1 << n) - 1)));
}
PS2_INLINE s64 ps2_ldr(u32 a, s64 v) {
    const unsigned n = 8 * (a & 7);
    return n ? (s64)((u64)S64(a & ~7u) >> n | ((u64)v & ~(~(u64)0 >> n))) : S64(a);
}
PS2_INLINE s64 ps2_lwl(u32 a, s64 v) {
    const unsigned n = 8 * (3 - (a & 3));
    return (s32)(U32(a & ~3u) << n | ((u32)v & ((1u << n) - 1)));
}
PS2_INLINE s64 ps2_lwr(u32 a, s64 v) {
    const unsigned n = 8 * (a & 3);
    return n ? (s64)(((u64)v & 0xffffffff00000000ull) | (U32(a & ~3u) >> n | ((u32)v & ~(~0u >> n)))) : S32(a);
}
PS2_INLINE void ps2_sdl(u32 a, s64 v) {
    const unsigned n = (a & 7) + 1;
    const u64 x = (u64)v >> (8 * (8 - n));
    memcpy(AT(a & ~7u), &x, n);
}
PS2_INLINE void ps2_sdr(u32 a, s64 v) { memcpy(AT(a), &v, 8 - (a & 7)); }
PS2_INLINE void ps2_swl(u32 a, s64 v) {
    const unsigned n = (a & 3) + 1;
    const u32 x = (u32)v >> (8 * (4 - n));
    memcpy(AT(a & ~3u), &x, n);
}
PS2_INLINE void ps2_swr(u32 a, s64 v) { memcpy(AT(a), &v, 4 - (a & 3)); }

// Vector maths. Lane 0 is x. A write mask names x first, in its top bit.
#define SPLAT(v, i) __builtin_shufflevector(v, v, i, i, i, i)
// Will be read soon: port/early.txt. Any address will do, it never faults.
#define EARLY(a) __builtin_prefetch(AT(a), 0, 3)
PS2_INLINE vec ps2_splat(float f) { return (vec){f, f, f, f}; }
#define ps2_lane(m, i) ((m) & (8 >> (i)) ? 4 + (i) : (i))
#define ps2_blend(a, b, m) __builtin_shufflevector(a, b, ps2_lane(m, 0), ps2_lane(m, 1), ps2_lane(m, 2), ps2_lane(m, 3))
#ifdef __SSE__
#include <xmmintrin.h>
PS2_INLINE vec ps2_vmax(vec a, vec b) { return (vec)_mm_max_ps((__m128)a, (__m128)b); }
PS2_INLINE vec ps2_vmini(vec a, vec b) { return (vec)_mm_min_ps((__m128)a, (__m128)b); }
PS2_INLINE vec ps2_vabs(vec a) {
    static const veci sign = {(s32)0x80000000, (s32)0x80000000, (s32)0x80000000, (s32)0x80000000};
    return (vec)_mm_andnot_ps((__m128)sign, (__m128)a);
}
#else
#error the Xbox processor has SSE
#endif
PS2_INLINE vec ps2_rotate(vec a) { return __builtin_shufflevector(a, a, 1, 2, 3, 0); }
PS2_INLINE vec ps2_cross(vec a, vec b) {
    return __builtin_shufflevector(a, a, 1, 2, 0, 3) * __builtin_shufflevector(b, b, 2, 0, 1, 3);
}
PS2_INLINE vec ps2_itof(vec a, int shift) {
    const float s = 1.f / (1 << shift);
    s32 v[4];
    memcpy(v, &a, 16);
    return (vec){(float)v[0] * s, (float)v[1] * s, (float)v[2] * s, (float)v[3] * s};
}
PS2_INLINE vec ps2_ftoi(vec a, int shift) {
    const float s = 1 << shift;
    return (vec){ps2_float(ps2_trunc(a[0] * s)), ps2_float(ps2_trunc(a[1] * s)),
                 ps2_float(ps2_trunc(a[2] * s)), ps2_float(ps2_trunc(a[3] * s))};
}
PS2_INLINE vec ps2_to_vec(s64 lo, u64 hi) { vec v; memcpy(&v, &lo, 8); memcpy((char*)&v + 8, &hi, 8); return v; }
PS2_INLINE void ps2_from_vec(vec v, s64* lo, u64* hi) { memcpy(lo, &v, 8); memcpy(hi, (char*)&v + 8, 8); }
