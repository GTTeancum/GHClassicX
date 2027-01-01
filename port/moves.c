// Another character's moves on a character of its own size (animation retargeting; "base_character" in a pack, packs.c).
// GH2's moves say how every joint is turned and only where the hips, the guitar and the spot on stage are. The turns stay
// as they are. The hips go as high as these legs are long, the feet keep to the floor, the guitar hangs where it did on
// this body, and the arms are solved again so that the hands meet it. Every number is put back where it was: a set of
// moves keeps its size and all else in it. Nothing here knows the game's memory; it is given bytes and their end. One at a time:
// what is large is kept here and not on the stack, for the game loads on a thread with little of it.
#include "moves.h"
#include <string.h>

#define PI 3.14159265f
#define root(f) __builtin_sqrtf(f)
#define size_of_(f) __builtin_fabsf(f)
static float least(float a, float b) { return a < b ? a : b; }
static float most(float a, float b) { return a > b ? a : b; }
static void turn_of(float a, float* s, float* c) { // sine and cosine
    a -= 2 * PI * (float)(int)(a / (2 * PI) + (a < 0 ? -.5f : .5f));
    float sign = 1;
    if (a > PI / 2) { a = PI - a; sign = -1; } else if (a < -PI / 2) { a = -PI - a; sign = -1; }
    const float q = a * a;
    *s = a * (1 + q * (-1 / 6.f + q * (1 / 120.f + q * (-1 / 5040.f + q * (1 / 362880.f)))));
    *c = sign * (1 + q * (-.5f + q * (1 / 24.f + q * (-1 / 720.f + q * (1 / 40320.f - q * (1 / 3628800.f))))));
}
static float angle_of(float y, float x) {
    const float ax = size_of_(x), ay = size_of_(y), big = most(ax, ay), small = least(ax, ay);
    if (big < 1e-12f) return 0;
    float t = small / big, more = 0;
    if (t > .41421356f) { t = (t - 1) / (t + 1); more = PI / 4; }
    const float q = t * t;
    float a = more + t * (1 + q * (-1 / 3.f + q * (1 / 5.f + q * (-1 / 7.f + q * (1 / 9.f + q * (-1 / 11.f + q * (1 / 13.f)))))));
    if (ay > ax) a = PI / 2 - a;
    if (x < 0) a = PI - a;
    return y < 0 ? -a : a;
}

typedef struct { float x, y, z; } V;
static V v3(const float* f) { return (V){f[0], f[1], f[2]}; }
static V add(V a, V b) { return (V){a.x + b.x, a.y + b.y, a.z + b.z}; }
static V sub(V a, V b) { return (V){a.x - b.x, a.y - b.y, a.z - b.z}; }
static V by(V a, float k) { return (V){a.x * k, a.y * k, a.z * k}; }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V cross(V a, V b) { return (V){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float far(V a) { return root(dot(a, a)); }
static V unit(V a, V otherwise) { const float n = far(a); return n > 1e-6f ? by(a, 1 / n) : otherwise; }
// Where something is: its three axes, then its place. a in b: a's, seen from where b is seen from.
typedef struct { V x, y, z, at; } M;
static V turned(V v, const M* b) { return add(add(by(b->x, v.x), by(b->y, v.y)), by(b->z, v.z)); }
static V back(V v, const M* b) { return (V){dot(v, b->x), dot(v, b->y), dot(v, b->z)}; } // axes at right angles
static M in(const M* a, const M* b) { return (M){turned(a->x, b), turned(a->y, b), turned(a->z, b), add(turned(a->at, b), b->at)}; }
static M from(const M* a, const M* b) { return (M){back(a->x, b), back(a->y, b), back(a->z, b), back(sub(a->at, b->at), b)}; }

// --- A body: the bones moves are about, out of a character's model ---
static const char* const names[BONES] = {"pelvis", "spine1", "spine2", "spine3", "neck", "pos_guitar",
#define SIDE(s) s "-clavicle", s "-upperArm", s "-foreArm", s "-hand", s "-thigh", s "-knee", s "-ankle", s "-toe"
    SIDE("L"), SIDE("R"), "strum", "fret", "strum_hand", "fret_hand",
#define HAND(s) s "-thumb01", s "-thumb02", s "-thumb03", s "-index01", s "-index02", s "-index03", s "-middlefinger01", s "-middlefinger02", s "-middlefinger03", \
    s "-ringfinger01", s "-ringfinger02", s "-ringfinger03", s "-pinky01", s "-pinky02", s "-pinky03"
    HAND("L"), HAND("R")};
enum { PELVIS, SPINE1, SPINE2, SPINE3, NECK, GUITAR, LEFT, CLAVICLE = 0, UPPER, FORE, PALM, THIGH, KNEE, ANKLE, TOE, SIDE_, RIGHT = LEFT + SIDE_, STRUM = RIGHT + SIDE_,
    FRET, STRUM_HAND, FRET_HAND, LEFT_FINGERS, FINGERS = 15, RIGHT_FINGERS = LEFT_FINGERS + FINGERS };
_Static_assert(RIGHT_FINGERS + FINGERS == BONES, "names");
static const signed char above[LEFT_FINGERS] = {-1, PELVIS, SPINE1, SPINE2, SPINE3, PELVIS,
    NECK, LEFT, LEFT + 1, LEFT + 2, PELVIS, LEFT + 4, LEFT + 5, LEFT + 6, NECK, RIGHT, RIGHT + 1, RIGHT + 2, PELVIS, RIGHT + 4, RIGHT + 5, RIGHT + 6, GUITAR, GUITAR, STRUM, FRET};
static int over(const struct Body* b, int bone) { return b->chest && (bone == LEFT || bone == RIGHT) ? SPINE3 : bone < LEFT_FINGERS ? above[bone] : (bone - LEFT_FINGERS) % 3 ? bone - 1 : bone < RIGHT_FINGERS ? LEFT + PALM : RIGHT + PALM; }

typedef struct { const u8 *at, *end; int bad; } Read;
static u32 whole(Read* r) { u32 v = 0; if (r->end - r->at < 4) { r->bad = 1; r->at = r->end; return 0; } memcpy(&v, r->at, 4); r->at += 4; return v; }
static void past(Read* r, u32 n) { if ((u32)(r->end - r->at) < n) { r->bad = 1; r->at = r->end; } else r->at += n; }
static const char* letters(Read* r, u32* n) { *n = whole(r); const char* const s = (const char*)r->at; past(r, *n); if (r->bad) *n = 0; return s; }
static int bone_of(const char* s, u32 n) { // "bone_<name>", what is after a dot left out
    if (n < 6 || memcmp(s, "bone_", 5)) return -1;
    s += 5; n -= 5;
    for (u32 i = 0; i < n; ++i) if (s[i] == '.') n = i;
    for (int i = 0; i < BONES; ++i) if (strlen(names[i]) == n && !memcmp(names[i], s, n)) return i;
    return -1;
}
static int body_part(struct Body* b, const char* kind, u32 kind_n, const char* name, u32 name_n, const u8* at, const u8* end) {
    const int mesh = kind_n == 4 && !memcmp(kind, "Mesh", 4), bone = bone_of(name, name_n);
    if (bone < 0 || !(mesh || (kind_n == 5 && !memcmp(kind, "Trans", 5)))) return 1;
    Read r = {at, end, 0};
    if (mesh) past(&r, 13);
    if (whole(&r) != 9) return 1;
    if (!mesh) past(&r, 9);
    if (r.end - r.at < 48) return 0;
    memcpy(b->local[bone], r.at, 48);
    past(&r, 96);
    whole(&r);
    u32 n;
    letters(&r, &n);
    past(&r, 1);
    const char* const up = letters(&r, &n);
    if (r.bad) return 0;
    const int is = bone_of(up, n);
    if (bone == LEFT || bone == RIGHT) { // GH2 has both ways
        const u8 chest = is == SPINE3;
        if (b->has[LEFT + RIGHT - bone] && b->chest != chest) return 0;
        b->chest = chest;
    }
    const int want = over(b, bone);
    if (want >= 0 && is != want) return 0; // hung otherwise: not a skeleton moves can be fitted to
    b->has[bone] = 1;
    return 1;
}
int body_ready(const struct Body* b) {
    for (int i = 0; i < BONES; ++i) if (!b->has[i]) return 0;
    for (int s = LEFT; s <= RIGHT; s += SIDE_) for (int k = 0; k < 4; ++k) { // arms and legs go along their bones' own first axis
        static const u8 along[4] = {FORE, PALM, KNEE, ANKLE};
        const float* const f = b->local[s + along[k]][3];
        if (size_of_(f[0]) < .5f || size_of_(f[1]) + size_of_(f[2]) > .02f * size_of_(f[0])) return 0;
    }
    return 1;
}
static M place(const struct Body* b, int bone) { const float(*l)[3] = b->local[bone]; return (M){v3(l[0]), v3(l[1]), v3(l[2]), v3(l[3])}; }
static M standing(const struct Body* b, int bone) { M m = place(b, bone); for (int up = over(b, bone); up >= 0; up = over(b, up)) { const M u = place(b, up); m = in(&m, &u); } return m; }

// --- A move ---
enum { SETS = 3, CHANNELS = 128 };
enum Kind { POS, SCALE, QUAT, TURN };
typedef struct { signed char bone; u8 kind; u16 at; } Channel; // bone: -1 none of ours, -2 the spot on stage
typedef struct { int n, comp, frames; u32 stride; u8* data; Channel ch[CHANNELS]; } Set;
static struct { u8 set; u16 at; } found[BONES + 2][4]; // of the move being read: the set a bone's number is in and 1, 0 for none; and where in a frame
static const float FULL = 32767, ANGLE = 20; // of small numbers: what they are parts of
static float small_(const u8* p) { s16 v; memcpy(&v, p, 2); return (float)v / FULL; }
static void put_small(u8* p, float f) { f *= FULL; const s16 v = (s16)(f >= FULL ? 32767 : f <= -FULL ? -32767 : f < 0 ? f - .5f : f + .5f); memcpy(p, &v, 2); }
static void quat_read(const Set* s, const u8* p, float q[4]) {
    if (s->comp) for (int i = 0; i < 4; ++i) q[i] = small_(p + 2 * i); else memcpy(q, p, 16);
    const float n = root(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n > 1e-6f) for (int i = 0; i < 4; ++i) q[i] /= n; else { q[0] = q[1] = q[2] = 0; q[3] = 1; }
}
static void quat_axes(const float q[4], M* m) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    m->x = (V){1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)};
    m->y = (V){2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)};
    m->z = (V){2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)};
}
static void axes_quat(const M* m, float q[4]) {
    const float r[3][3] = {{m->x.x, m->x.y, m->x.z}, {m->y.x, m->y.y, m->y.z}, {m->z.x, m->z.y, m->z.z}}, t = r[0][0] + r[1][1] + r[2][2];
    if (t > 0) { const float s = root(t + 1) * 2; q[0] = (r[1][2] - r[2][1]) / s; q[1] = (r[2][0] - r[0][2]) / s; q[2] = (r[0][1] - r[1][0]) / s; q[3] = s / 4; }
    else {
        const int i = r[1][1] > r[0][0] ? (r[2][2] > r[1][1] ? 2 : 1) : (r[2][2] > r[0][0] ? 2 : 0), j = (i + 1) % 3, k = (i + 2) % 3;
        const float s = root(most(1 + r[i][i] - r[j][j] - r[k][k], 1e-12f)) * 2;
        q[i] = s / 4; q[j] = (r[i][j] + r[j][i]) / s; q[k] = (r[i][k] + r[k][i]) / s; q[3] = (r[j][k] - r[k][j]) / s;
    }
}
static int sets_read(u8* at, u8* end, Set set[SETS]) { // the sets of numbers in a CharClipSamples; 0 when it is not one that is known
    Read r = {at, end, 0};
    u32 n;
    const u32 rev = whole(&r);
    if (rev < 8 || rev > 11) return 0;
    past(&r, 13 + 12 + 4 + 13);
    for (u32 i = whole(&r); i-- && !r.bad;) { letters(&r, &n); const u32 k = whole(&r); if (k > 4096) return 0; past(&r, 8 * k); }
    letters(&r, &n); letters(&r, &n);
    for (u32 i = whole(&r); i-- && !r.bad;) { past(&r, 4); letters(&r, &n); }
    for (int k = 0; k < SETS && !r.bad; ++k) {
        Set* const s = &set[k];
        const u32 many = whole(&r);
        if (many > CHANNELS) return 0;
        s->n = (int)many;
        for (u32 i = 0; i < many; ++i) {
            const char* const c = letters(&r, &n);
            u32 dot = n;
            while (dot && c[dot - 1] != '.') --dot;
            if (!dot || r.bad) return 0;
            const char* const kind = c + dot;
            const u32 left = n - dot;
            s->ch[i].kind = left == 3 ? POS : left == 5 ? SCALE : left == 4 && !memcmp(kind, "quat", 4) ? QUAT : TURN;
            s->ch[i].bone = (signed char)(dot == 12 && !memcmp(c, "bone_facing.", 12) ? -2 : bone_of(c, n));
        }
        if (rev >= 10) past(&r, 40);
        s->comp = (int)whole(&r); s->frames = (int)whole(&r);
        if (rev < 10) { const int t = s->comp; s->comp = s->frames; s->frames = t; }
        if (s->frames < 0 || s->frames > 100000) return 0;
        s->stride = 0;
        for (u32 i = 0; i < many; ++i) { s->ch[i].at = (u16)s->stride; s->stride += s->ch[i].kind <= SCALE ? 12 : s->ch[i].kind == QUAT ? (s->comp ? 8 : 16) : s->comp ? 2 : 4; }
    }
    for (int k = 0; k < SETS && !r.bad; ++k) {
        set[k].data = at + (r.at - at);
        if (set[k].stride && (u32)set[k].frames > (u32)(r.end - r.at) / set[k].stride) return 0;
        past(&r, set[k].stride * (u32)set[k].frames);
    }
    memset(found, 0, sizeof found);
    for (int k = 0; k < 2; ++k) if (set[k].frames) for (int i = 0; i < set[k].n; ++i) {
        const Channel c = set[k].ch[i];
        if (c.bone != -1 && !found[c.bone + 2][c.kind].set) { found[c.bone + 2][c.kind].set = (u8)(k + 1); found[c.bone + 2][c.kind].at = c.at; }
    }
    return !r.bad;
}
static u8* number_at(Set* set, int bone, int kind, int frame, Set** in_) { // where a bone's number is, in the first set that has it
    const int k = found[bone + 2][kind].set;
    if (!k) return 0;
    Set* const s = *in_ = &set[k - 1];
    return s->data + s->stride * (u32)(frame < s->frames ? frame : s->frames - 1) + found[bone + 2][kind].at;
}
static void posed(Set* set, const struct Body* b, int frame, M l[], int first, int last) { // the bones as this frame has them, each in the one above it
    for (int i = first; i < last; ++i) {
        Set* s;
        const u8* p;
        l[i] = place(b, i);
        if ((p = number_at(set, i, POS, frame, &s))) { float f[3]; memcpy(f, p, 12); l[i].at = v3(f); }
        if ((p = number_at(set, i, QUAT, frame, &s))) { float q[4]; quat_read(s, p, q); quat_axes(q, &l[i]); }
        else if ((p = number_at(set, i, TURN, frame, &s))) {
            float a, sn, cs;
            if (s->comp) a = small_(p) * ANGLE; else memcpy(&a, p, 4);
            turn_of(a, &sn, &cs);
            l[i].x = (V){cs, sn, 0}; l[i].y = (V){-sn, cs, 0}; l[i].z = (V){0, 0, 1};
        }
    }
}
static void put_axes(Set* set, int bone, int frame, const M* l) {
    Set* s;
    u8* p = number_at(set, bone, QUAT, frame, &s);
    if (p) {
        float q[4], old[4];
        if (frame >= s->frames) return; // one for all the move: as at its start
        axes_quat(l, q);
        quat_read(s, p, old);
        const float way = q[0] * old[0] + q[1] * old[1] + q[2] * old[2] + q[3] * old[3] < 0 ? -1.f : 1.f; // the same turn has two spellings; the move's own stays
        for (int i = 0; i < 4; ++i) { q[i] *= way; if (s->comp) put_small(p + 2 * i, q[i]); }
        if (!s->comp) memcpy(p, q, 16);
    } else if ((p = number_at(set, bone, TURN, frame, &s)) && frame < s->frames) {
        float old, a = angle_of(l->x.y, l->x.x);
        if (s->comp) old = small_(p) * ANGLE; else memcpy(&old, p, 4);
        while (a - old > PI) a -= 2 * PI;
        while (a - old < -PI) a += 2 * PI;
        if (s->comp) put_small(p, a / ANGLE); else memcpy(p, &a, 4);
    }
}
static void put_place(Set* set, int bone, int frame, V v) {
    Set* s;
    u8* const p = number_at(set, bone, POS, frame, &s);
    if (p && frame < s->frames) { const float f[3] = {v.x, v.y, v.z}; memcpy(p, f, 12); }
}
// A limb of two bones, from its joint to a place, bent in the plane and the way it was: the upper's and the lower's axes.
static void limb(V joint, V to, float a, float b, V hinge, float bent, M* upper, M* lower) {
    V u = sub(to, joint);
    float l = far(u);
    if (l < 1e-4f) { u = upper->x; l = 1e-4f; } else u = by(u, 1 / l);
    if (a < 0) u = by(u, -1);
    const float A = size_of_(a), B = size_of_(b);
    l = most(least(l, (A + B) * .9995f), size_of_(A - B) * 1.001f + 1e-3f);
    const V z = unit(sub(hinge, by(u, dot(hinge, u))), upper->y), y = cross(z, u);
    const float c = most(-1, least(1, (l * l - A * A - B * B) / (2 * A * B))), s = root(1 - c * c) * (bent < 0 ? -1.f : 1.f), way = angle_of(B * s, A + B * c);
    float sn, cs;
    turn_of(way, &sn, &cs);
    upper->x = sub(by(u, cs), by(y, sn)); upper->y = add(by(y, cs), by(u, sn)); upper->z = z; upper->at = joint;
    lower->x = add(by(upper->x, c), by(upper->y, s)); lower->y = sub(by(upper->y, c), by(upper->x, s)); lower->z = z; lower->at = add(joint, by(upper->x, a));
}
static float reach(const struct Body* b, int side, int first) { return size_of_(b->local[side + first][3][0]) + size_of_(b->local[side + first + 1][3][0]); }
static float ease(float from_, float to, float v) { const float t = most(0, least(1, (v - from_) / (to - from_))); return t * t * (3 - 2 * t); }
static V fingertips(const struct Body* b, const M l[], int side) { // the middle of the tips that hold a string or a pick, from the hand
    const int first = side == LEFT ? LEFT_FINGERS : RIGHT_FINGERS, from_ = side == LEFT ? 1 : 0, to = side == LEFT ? 5 : 2;
    V all = {0, 0, 0};
    (void)b;
    for (int f = from_; f < to; ++f) { const M *a = &l[first + 3 * f]; const M two = in(&a[1], &a[0]), three = in(&a[2], &two); all = add(all, three.at); }
    return by(all, 1.f / (float)(to - from_));
}
static void hands_on_guitar(Set* set, const struct Body* base, const struct Body* own) { // the moves of the fingers: a longer hand holds further back
    static const int hold[2] = {FRET_HAND, STRUM_HAND};
    static M a[BONES], b[BONES];
    Set* s;
    for (int k = 0; k < 2; ++k) if (number_at(set, hold[k], POS, 0, &s)) {
        const int side = k ? RIGHT : LEFT, first = k ? RIGHT_FINGERS : LEFT_FINGERS, frames = s->frames;
        for (int i = 0; i < frames; ++i) {
            posed(set, base, i, a, first, first + FINGERS); posed(set, own, i, b, first, first + FINGERS); posed(set, base, i, &a[0], hold[k], hold[k] + 1);
            const V longer = sub(fingertips(own, b, side), fingertips(base, a, side));
            put_place(set, hold[k], i, sub(a[hold[k]].at, turned(longer, &a[hold[k]])));
        }
    }
}
int moves_fit(u8* at, u8* end, const struct Body* base, const struct Body* own) {
    static Set set[SETS]; // one move at a time
    Set* s;
    if (base->chest != own->chest || !sets_read(at, end, set)) return 0;
    if (!number_at(set, PELVIS, POS, 0, &s)) { hands_on_guitar(set, base, own); return 1; }
    const int frames = set[0].frames;
    const float legs = (reach(own, LEFT, KNEE) + reach(own, RIGHT, KNEE)) / (reach(base, LEFT, KNEE) + reach(base, RIGHT, KNEE));
    const float arms = (reach(own, LEFT, FORE) + reach(own, RIGHT, FORE)) / (reach(base, LEFT, FORE) + reach(base, RIGHT, FORE));
    const float ankle = standing(base, LEFT + ANKLE).at.z, own_ankle = standing(own, LEFT + ANKLE).at.z;
    static M a[LEFT_FINGERS], b[LEFT_FINGERS], A[LEFT_FINGERS], B[LEFT_FINGERS]; // as it was, as it will be: in the bone above, and in the room
    for (int i = 0; i < frames; ++i) {
        u8* const spot = number_at(set, -2, POS, i, &s);
        if (spot) { float f[3]; memcpy(f, spot, 12); f[0] *= legs; f[1] *= legs; memcpy(spot, f, 12); }
        posed(set, base, i, a, 0, LEFT_FINGERS);
        for (int k = 0; k < LEFT_FINGERS; ++k) {
            A[k] = over(base, k) < 0 ? a[k] : in(&a[k], &A[over(base, k)]);
            b[k] = a[k];
            if (k != PELVIS && k != GUITAR && k != STRUM && k != FRET && k != STRUM_HAND && k != FRET_HAND) b[k].at = v3(own->local[k][3]);
        }
        b[PELVIS].at = (V){a[PELVIS].at.x * legs, a[PELVIS].at.y * legs, own_ankle + (a[PELVIS].at.z - ankle) * legs};
        for (int k = 0; k < LEFT_FINGERS; ++k) if (k != GUITAR) B[k] = over(base, k) < 0 ? b[k] : over(base, k) == GUITAR || over(base, k) == STRUM || over(base, k) == FRET ? A[k] : in(&b[k], &B[over(base, k)]);
        // The guitar: from a point between hips and shoulders, as it was from that point.
        const V was = add(by(A[PELVIS].at, .65f), by(add(A[LEFT + UPPER].at, A[RIGHT + UPPER].at), .175f)), is = add(by(B[PELVIS].at, .65f), by(add(B[LEFT + UPPER].at, B[RIGHT + UPPER].at), .175f));
        B[GUITAR] = A[GUITAR];
        B[GUITAR].at = add(is, sub(A[GUITAR].at, was));
        b[GUITAR] = from(&B[GUITAR], &B[PELVIS]);
        put_place(set, PELVIS, i, b[PELVIS].at);
        put_place(set, GUITAR, i, b[GUITAR].at);
        for (int side = LEFT; side <= RIGHT; side += SIDE_) {
            // The leg, to where the foot was for legs this long; the foot itself stays level.
            const V foot = A[side + ANKLE].at, to = {foot.x * legs, foot.y * legs, own_ankle + (foot.z - ankle) * legs};
            limb(B[side + THIGH].at, to, own->local[side + KNEE][3][0], own->local[side + ANKLE][3][0], A[side + THIGH].z, a[side + KNEE].x.y, &B[side + THIGH], &B[side + KNEE]);
            // The arm, to the same place on the guitar when the hand was near it, and else out as far as it was for arms this long.
            const M* const hold = side == LEFT ? &A[FRET] : &A[STRUM];
            const M hand = from(&A[side + PALM], &A[GUITAR]), string = from(hold, &A[GUITAR]);
            const V off = {hand.at.x - string.at.x, hand.at.y - string.at.y, side == LEFT ? 0 : hand.at.z - string.at.z}; // the neck runs along the last
            const float near_ = 1 - ease(12, 22, far(off));
            const V on = add(turned(hand.at, &B[GUITAR]), B[GUITAR].at), out = add(B[side + UPPER].at, by(sub(A[side + PALM].at, A[side + UPPER].at), arms));
            limb(B[side + UPPER].at, add(by(on, near_), by(out, 1 - near_)), own->local[side + FORE][3][0], own->local[side + PALM][3][0], A[side + UPPER].z, a[side + FORE].x.y, &B[side + UPPER], &B[side + FORE]);
            static const u8 changed[6] = {UPPER, FORE, PALM, THIGH, KNEE, ANKLE};
            for (int k = 0; k < 6; ++k) {
                const int bone = side + changed[k];
                if (k % 3 == 2) { const V at_ = add(turned(v3(own->local[bone][3]), &B[over(base, bone)]), B[over(base, bone)].at); B[bone] = A[bone]; B[bone].at = at_; } // hands and feet turned as they were
                b[bone] = from(&B[bone], &B[over(base, bone)]);
            }
        }
        for (int side = LEFT; side <= RIGHT; side += SIDE_) for (int k = UPPER; k <= ANKLE; ++k) put_axes(set, side + k, i, &b[side + k]);
    }
    return 1;
}

// --- The file they come in ---
// A header, then blocks of whole objects, each packed on its own; after each object ad de ad de.
struct Bits { const u8 *at, *end; u32 hold; int n, bad; };
static u32 bits(struct Bits* b, int n) {
    while (b->n < n) { if (b->at < b->end) b->hold |= (u32)*b->at++ << b->n; else if (++b->bad > 4) return 0; b->n += 8; }
    const u32 v = b->hold & ((1u << n) - 1);
    b->hold >>= n; b->n -= n;
    return v;
}
enum { QUICK = 9 };
struct Tree { u16 quick[1 << QUICK], count[16], symbol[288]; };
static void tree(struct Tree* t, const u8* lengths, int n) {
    u16 at[16], code[16];
    memset(t, 0, sizeof *t);
    for (int i = 0; i < n; ++i) ++t->count[lengths[i]];
    t->count[0] = 0;
    at[1] = 0; code[1] = 0;
    for (int i = 1; i < 15; ++i) { at[i + 1] = at[i] + t->count[i]; code[i + 1] = (u16)((code[i] + t->count[i]) << 1); }
    for (int i = 0; i < n; ++i) if (lengths[i]) {
        const int l = lengths[i];
        const u32 c = code[l]++;
        t->symbol[at[l]++] = (u16)i;
        if (l > QUICK) continue;
        u32 r = 0;
        for (int k = 0; k < l; ++k) r |= (c >> k & 1) << (l - 1 - k);
        for (; r < 1 << QUICK; r += 1u << l) t->quick[r] = (u16)(i << 4 | l);
    }
}
static int symbol_(struct Bits* b, const struct Tree* t) {
    while (b->n < 15) { if (b->at < b->end) b->hold |= (u32)*b->at++ << b->n; else if (++b->bad > 4) return -1; b->n += 8; }
    const u16 q = t->quick[b->hold & ((1 << QUICK) - 1)];
    if (q) { b->hold >>= q & 15; b->n -= q & 15; return q >> 4; }
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; ++l) {
        code |= b->hold >> (l - 1) & 1;
        const int count = t->count[l];
        if (code - count < first) { b->hold >>= l; b->n -= l; return t->symbol[index + code - first]; }
        index += count; first = (first + count) << 1; code <<= 1;
    }
    return -1;
}
int unpacked(const u8* from_, u32 size, u8* to, u32 room) { // raw deflate; how many bytes it makes (none are kept without a place for them: to may be 0), or -1
    static struct Tree lit, dist;
    static const u16 more_l[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258}, more_d[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const u8 bits_l[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0}, bits_d[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13}, order[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    struct Bits b = {from_, from_ + size, 0, 0, 0};
    u32 n = 0;
    for (int last = 0; !last;) {
        last = (int)bits(&b, 1);
        const u32 way = bits(&b, 2);
        if (way == 0) {
            bits(&b, b.n & 7);
            const u32 l = bits(&b, 16);
            if ((bits(&b, 16) ^ l) != 0xffff || (to && n + l > room)) return -1;
            for (u32 i = 0; i < l; ++i, ++n) { const u8 v = (u8)bits(&b, 8); if (to) to[n] = v; }
            if (b.bad) return -1;
            continue;
        }
        if (way == 3) return -1;
        static u8 l[320];
        int many = 288, far_ = 30;
        if (way == 1) { for (int i = 0; i < 288; ++i) l[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8; for (int i = 0; i < 30; ++i) l[288 + i] = 5; }
        else {
            many = (int)bits(&b, 5) + 257; far_ = (int)bits(&b, 5) + 1;
            const int codes = (int)bits(&b, 4) + 4;
            if (many > 286 || far_ > 30) return -1;
            memset(l, 0, 19);
            for (int i = 0; i < codes; ++i) l[order[i]] = (u8)bits(&b, 3);
            tree(&lit, l, 19);
            for (int i = 0; i < many + far_;) {
                const int s = symbol_(&b, &lit);
                if (s < 0 || b.bad > 4) return -1;
                if (s < 16) { l[i++] = (u8)s; continue; }
                if (s == 16 && !i) return -1;
                const u8 v = s == 16 ? l[i - 1] : 0;
                int again = s == 16 ? 3 + (int)bits(&b, 2) : s == 17 ? 3 + (int)bits(&b, 3) : 11 + (int)bits(&b, 7);
                if (i + again > many + far_) return -1;
                while (again--) l[i++] = v;
            }
        }
        tree(&lit, l, many); tree(&dist, l + many, far_);
        for (;;) {
            const int s = symbol_(&b, &lit);
            if (s < 0 || s > 285 || b.bad > 4) return -1;
            if (s < 256) { if (to) { if (n >= room) return -1; to[n] = (u8)s; } ++n; continue; }
            if (s == 256) break;
            const u32 l_ = more_l[s - 257] + bits(&b, bits_l[s - 257]);
            const int d = symbol_(&b, &dist);
            if (d < 0 || d > 29) return -1;
            const u32 off = more_d[d] + bits(&b, bits_d[d]);
            if (off > n || (to && l_ > room - n)) return -1;
            if (to) for (u32 i = 0; i < l_; ++i) to[n + i] = to[n + i - off];
            n += l_;
        }
    }
    return (int)n;
}
static const u8 mark[4] = {0xad, 0xde, 0xad, 0xde};
static int begins(const struct Things* t, const u8* at, const u8* end) { // is that how the next object in the list begins: with its kind's version
    static const struct { const char* kind; u32 version; } known[] = {{"Mesh", 28}, {"Trans", 9}, {"Mat", 27}, {"Group", 12}};
    Read list = {t->list + t->names, t->list + t->listed, 0}, r = {at, end, 0};
    u32 n;
    const char* const kind = letters(&list, &n);
    const u32 version = whole(&r);
    if (!t->left || list.bad || r.bad) return 0;
    for (int i = 0; i < 4; ++i) if (strlen(known[i].kind) == n && !memcmp(known[i].kind, kind, n)) return version == known[i].version;
    return version < 64;
}
int block_done(struct Things* t, u8* at, u32 size, int first, struct Body* body, const struct Body* base, const struct Body* own) {
    u8 *const end = at + size, *p = at;
    if (size < 4 || memcmp(end - 4, mark, 4)) return 0; // an object goes on in the next block: not as the game packs them
    if (first) {
        Read r = {at, end, 0};
        u32 n;
        if (whole(&r) != 24) return 0;
        letters(&r, &n); letters(&r, &n); past(&r, 8);
        t->left = whole(&r);
        t->names = 0;
        const u8* const names_ = r.at;
        for (u32 i = 0; i < t->left && !r.bad; ++i) { letters(&r, &n); letters(&r, &n); }
        const u32 bytes = (u32)(r.at - names_);
        if (r.bad || bytes > sizeof t->list) return 0;
        memcpy(t->list, names_, bytes);
        t->listed = bytes;
        t->first = 1; // the folder's own object, ahead of those in the list
        p = at + (r.at - at);
    }
    while (p < end) {
        const char *kind = 0, *name = 0;
        u32 kind_n = 0, name_n = 0;
        if (t->first) t->first = 0;
        else {
            Read r = {t->list + t->names, t->list + t->listed, 0};
            if (!t->left) return 0;
            kind = letters(&r, &kind_n); name = letters(&r, &name_n);
            if (r.bad) return 0;
            t->names = (u32)(r.at - t->list);
            --t->left;
        }
        u8* q = p;
        for (;; ++q) { // to the mark after it: one that the next object begins behind, for the same bytes can be among an object's own
            while (q[0] != mark[0] || q[1] != mark[1] || q[2] != mark[2] || q[3] != mark[3]) ++q; // there is one at the end
            if (q + 4 == end || begins(t, q + 4, end)) break;
        }
        if (kind && body) { if (!body_part(body, kind, kind_n, name, name_n, p, q)) return 0; }
        else if (kind_n == 15 && !memcmp(kind, "CharClipSamples", 15) && !moves_fit(p, q, base, own)) return 0;
        p = q + 4;
    }
    return 1;
}
