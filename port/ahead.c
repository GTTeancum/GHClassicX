// Functions of the game that mostly wait for memory, written again so that
// what they need next is on its way while they work. They do the same, in the
// same order of arithmetic: port/check.sh compares them with the original.
#include "ps2.h"

#define A0 ((u32)R.r[4])
#define A1 ((u32)R.r[5])
#define A2 ((u32)R.r[6])

// A thing that has moved, and all that hangs on it, must work out its place again.
enum { CHILDREN = 24, DIRTY = 160 };
static s32 set_dirty(u32 thing) { // what it leaves behind is not looked at, but the same
    if (U32(thing + DIRTY)) return S32(thing + DIRTY);
    s32 left = 1;
    U32(thing + DIRTY) = 1;
    const u32 end = thing + CHILDREN;
    for (u32 n = U32(end), next; n != end; n = next) {
        next = U32(n);
        if (next != end) { EARLY(U32(next + 8) + DIRTY); EARLY(U32(next)); }
        left = set_dirty(U32(n + 8));
    }
    return left;
}
void n_SetDirty__16RndTransformable(void) { R.r[2] = set_dirty(A0); }

// The corners of a model that changes shape: between two sets of places, by
// t, and between that and where they are, by much.
static vec between(vec from, vec to, float t) { // the fourth number is the second's
    const vec sum = to * ps2_splat(t) + from * ps2_splat(1 - t);
    return ps2_blend(to, sum, 0xe);
}
void n_InterpVerts__FRCQ211stlpmtx_stdt6vector2Z7Vector3ZQ211stlpmtx_stdt12StlNodeAlloc1Z7Vector3T0fRQ27RndMesh10VertVectorf(void) {
    const u32 a = U32(A0), b = U32(A1), to = U32(A2), all = S32(A0 + 4) - S32(A0) >> 4, room = U32(A2 + 4), n = room < all ? room : all;
    const float t = R.f[12], much = R.f[13];
    // What it leaves behind is not looked at, but the same.
    R.f[0] = !n ? 1 : much != 0 && much != 1 ? 1 - much : t != 0 && t != 1 ? 1 - t : 1;
    if (much == 0) return;
    #define EACH(what) for (u32 i = 0; i < n; ++i) { \
        EARLY(to + i * 64 + 384); EARLY(a + i * 16 + 128); EARLY(b + i * 16 + 128); \
        const vec now = VEC(to + i * 64 & ~15u), first = VEC(a + i * 16 & ~15u), second = VEC(b + i * 16 & ~15u); \
        VEC(to + i * 64 & ~15u) = what; }
    if (much == 1) {
        if (t == 0) EACH(first)
        else if (t == 1) EACH(second)
        else EACH(between(first, second, t))
    } else {
        if (t == 0) EACH(between(now, first, much))
        else if (t == 1) EACH(between(now, second, much))
        else EACH(between(now, between(first, second, t), much))
    }
}
