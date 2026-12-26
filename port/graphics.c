// GH2's PS2 drawing layer, done by the Xbox's graphics chip.
// The game's own code decides what is drawn, where and with what; this reads
// its models, pictures, materials, lights and cameras as they stand.
#include "runtime.h"
#include "functions.h"
#include "gpu.h"
#include <math.h>
#include <stdlib.h>
#define fabsf(f) __builtin_fabsf(f)
#define sqrtf(f) __builtin_sqrtf(f)

#define A0 ((u32)R.r[4])
#define GIVE(v) (R.r[2] = (s32)(v))
#define CALL(address, a, b) (R.r[4] = (s32)(a), R.r[5] = (s32)(b), f_##address())

enum { CAMERA_NOW = 0x3de348, DEFAULT_MATERIAL = 0x3da4f0, STRIPS = 0x471dd8, SPHERE_ROWS = 0x46d490,
       SWIZZLE8 = 0x3de1c8, SWIZZLE4 = 0x3de248, RENDERER = 0x46cb20 };
// The renderer.
enum { CLEAR = 48, WIDTH = 64, HEIGHT = 68, DEPTH = 72, ASPECT = 212, SHADOW = 240, INTERLACE = 1288, PROGRESSIVE = 1292 };
typedef float Matrix[4][4] __attribute__((aligned(16))); // row vectors
// What the Xbox has made of a thing of the game's, by its address.
struct Known { u32 key; void* value; };
static struct Table { struct Known* all; u32 mask, count; } meshes, images;
static struct { u32 unknown_images, fog; } noted;

static u32 slot_of(const struct Table* t, u32 key) { return (key >> 4 ^ key >> 14) & t->mask; }
static void* get(const struct Table* t, u32 key) {
    if (t->all && key) for (u32 i = slot_of(t, key); t->all[i].key; i = (i + 1) & t->mask) if (t->all[i].key == key) return t->all[i].value;
    return 0;
}
static void put(struct Table* t, u32 key, void* value) {
    if (!key) return;
    if (2 * t->count >= t->mask) { // half of it stays free, so that most are where they are first looked for
        const struct Table was = *t;
        t->mask = was.all ? was.mask * 2 + 1 : 1023;
        t->count = 0;
        if (!(t->all = calloc(t->mask + 1, sizeof *t->all))) fail("no memory to remember a drawing");
        if (was.all) for (u32 i = 0; i <= was.mask; ++i) if (was.all[i].key) put(t, was.all[i].key, was.all[i].value);
        free(was.all);
    }
    u32 i = slot_of(t, key);
    while (t->all[i].key && t->all[i].key != key) i = (i + 1) & t->mask;
    t->count += !t->all[i].key;
    t->all[i] = (struct Known){key, value};
}
static void drop(struct Table* t, u32 key) {
    if (!t->all || !key) return;
    u32 gap = slot_of(t, key);
    while (t->all[gap].key && t->all[gap].key != key) gap = (gap + 1) & t->mask;
    if (!t->all[gap].key) return;
    --t->count;
    for (u32 i = (gap + 1) & t->mask; t->all[i].key; i = (i + 1) & t->mask) // those that had to make way for it move up
        if (((i - slot_of(t, t->all[i].key)) & t->mask) >= ((i - gap) & t->mask)) { t->all[gap] = t->all[i]; gap = i; }
    t->all[gap] = (struct Known){0};
}
#include "lines.h"
_Static_assert(sizeof(struct Mesh) <= 64 && sizeof(struct Image) <= 64, "fits");
void graphics_tidy(void) { tidy_lines(); }
// --- Models ---
static void let_go(struct Mesh* m) {
    if (!m || --m->users) return;
    gpu_free(m->block);
    gpu_let_go(m->faces);
    free(m->slots);
    free_line(m);
}
static s16 whole(float f) { return f >= 1 ? 32767 : f <= -1 ? -32768 : (s16)(f * 32767.f + (f < 0 ? -.5f : .5f)); }
static struct Block* hold(struct Mesh* m, struct Block* b) {
    m->at = gpu_place(b);
    return m->block = b;
}
static struct Mesh* new_mesh(u32 vertices) {
    struct Mesh* m = new_line();
    m->users = m->parts = 1;
    m->vertices = vertices;
    if (vertices) hold(m, gpu_allocate(vertices * sizeof(struct Vertex)));
    return m;
}
// The corners as the chip reads them, and what box they fill. Some models change
// shape every picture, so this does each corner's numbers at once.
// Guitar Hero's have corners that follow one bone by more than all and another
// by less than nothing (1.27 and -.27). The chip's numbers end at 1, so all the
// weights of such a model are halved, or more, and its bones made up for that.
static void write_vertices(struct Mesh* m, u32 at, int on_bones) {
    if (!m->block) return;
    const __m128 one = _mm_set1_ps(1), minus = _mm_set1_ps(-1), half = _mm_set1_ps(.5f), sign = _mm_set1_ps(-0.f), far = _mm_set1_ps(1e8f), nothing = _mm_setzero_ps(),
                 colors = _mm_set1_ps(32767), part = _mm_set1_ps(1.f / m->parts), normals = _mm_mul_ps(_mm_setr_ps(1023, 1023, 511, 0), part);
    const u32 first = at;
    __m128 heaviest = nothing;
    static const u32 bits_11[2] __attribute__((aligned(8))) = {2047, 2047};
    u8* to = gpu_memory(m->block);
    __m128 low = _mm_set1_ps(1e30f), high = _mm_set1_ps(-1e30f), slots[4][2];
    for (int b = 0; b < 4; ++b) { slots[b][0] = low; slots[b][1] = high; }
    int weights = m->vertices != 0; // are the colours that: none below 0, together 1
    int solid = 1, boxed = 7;
    for (u32 i = 0; i < m->vertices; ++i, at += 64, to += sizeof(struct Vertex)) {
        const float* f = (const float*)AT(at);
        __builtin_prefetch(f + 64, 0, 0);
        __builtin_prefetch(f + 72, 0, 0);
        const __m128 place = _mm_loadu_ps(f), color = _mm_loadu_ps(f + 8);
        // Between -1 and 1, to whole numbers, halves away from 0. A colour of -1 is -32768.
        __m128 n = _mm_max_ps(minus, _mm_min_ps(one, _mm_loadu_ps(f + 4)));
        n = _mm_add_ps(_mm_mul_ps(n, normals), _mm_or_ps(_mm_and_ps(n, sign), half));
        __m128 c = _mm_max_ps(minus, _mm_min_ps(one, _mm_and_ps(_mm_mul_ps(color, part), _mm_cmpeq_ps(color, color))));
        heaviest = _mm_max_ps(_mm_andnot_ps(sign, color), heaviest);
        c = _mm_add_ps(_mm_add_ps(_mm_mul_ps(c, colors), _mm_or_ps(_mm_and_ps(c, sign), half)), _mm_and_ps(_mm_cmple_ps(c, minus), minus));
        u32 alpha, none; // none: two bits for each colour that came out 0
        _mm_storeu_ps((float*)to, place);
        __asm__("cvttps2pi %[c], %%mm0\n movhlps %[c], %[c]\n cvttps2pi %[c], %%mm1\n packssdw %%mm1, %%mm0\n"
                "cvttps2pi %[n], %%mm2\n movhlps %[n], %[n]\n cvttps2pi %[n], %%mm3\n pand %[eleven], %%mm2\n"
                "movq %%mm2, %%mm4\n psrlq $21, %%mm4\n pslld $22, %%mm3\n por %%mm4, %%mm2\n por %%mm3, %%mm2\n"
                "movd %%mm2, 12(%[to])\n movq %%mm0, 16(%[to])\n pextrw $3, %%mm0, %[alpha]\n"
                "pxor %%mm5, %%mm5\n pcmpeqw %%mm0, %%mm5\n pmovmskb %%mm5, %[none]"
                : [c] "+x"(c), [n] "+x"(n), [alpha] "=r"(alpha), [none] "=r"(none) : [to] "r"(to), [eleven] "m"(bits_11)
                : "mm0", "mm1", "mm2", "mm3", "mm4", "mm5", "memory");
        ((u32*)to)[6] = ((const u32*)f)[12];
        ((u32*)to)[7] = ((const u32*)f)[13];
        solid &= alpha == 32767;
        boxed &= _mm_movemask_ps(_mm_cmplt_ps(_mm_andnot_ps(sign, place), far));
        low = _mm_min_ps(place, low);
        high = _mm_max_ps(place, high);
        if (!weights) continue;
        if (_mm_movemask_ps(_mm_cmpge_ps(color, nothing)) != 15 || !(__builtin_fabsf(f[8] + f[9] + f[10] + f[11] - 1) < 1e-3f)) { weights = 0; continue; }
        for (int b = 0; b < 4; ++b) if (!(none >> b * 2 & 1)) {
            slots[b][0] = _mm_min_ps(place, slots[b][0]);
            slots[b][1] = _mm_max_ps(place, slots[b][1]);
        }
    }
    __asm__("emms");
    const float* const heavy = (const float*)&heaviest;
    if (on_bones && m->parts < 16 && (heavy[0] > m->parts + 1e-4f || heavy[1] > m->parts + 1e-4f || heavy[2] > m->parts + 1e-4f || heavy[3] > m->parts + 1e-4f)) {
        m->parts *= 2;
        write_vertices(m, first, 1);
        return;
    }
    m->solid = solid;
    m->boxed = boxed == 7;
    for (int k = 0; k < 3; ++k) { m->box[0][k] = ((const float*)&low)[k]; m->box[1][k] = ((const float*)&high)[k]; }
    if (weights && m->boxed && (m->slots = malloc(4 * sizeof *m->slots)))
        for (int b = 0; b < 4; ++b) for (int e = 0; e < 2; ++e) for (int k = 0; k < 3; ++k) m->slots[b][e][k] = ((const float*)&slots[b][e])[k];
}
enum { TRACK = 92, TRACK_SURFACE = 96 }; // of a track: groups
enum { SHOWING = 8, VERTS = 256, VERT_COUNT = 260, FACES = 264, FACES_END = 268, MATERIAL = 288, GROUPS = 296, OWNER = 312, BONES = 316 };
void n_Sync__6PsMeshi(void) {
    const u32 mesh = A0, flags = (u32)R.r[5];
    if (U32(mesh + OWNER) == mesh && flags & 0x3f) {
        struct Mesh* old = get(&meshes, mesh);
        const u32 begin = U32(mesh + FACES), end = U32(mesh + FACES_END), from = U32(mesh + VERTS);
        const s32 n = S32(mesh + VERT_COUNT);
        const int verts = flags & 0x1f || !old, faces = flags & 0x20 || !old;
        struct Mesh* m = new_mesh(verts && n > 0 && from ? n : 0);
        if (verts) write_vertices(m, from, U32(mesh + BONES) != 0);
        else { // only the faces are new
            m->vertices = old->vertices;
            m->solid = old->solid;
            m->boxed = old->boxed;
            m->parts = old->parts;
            memcpy(m->box, old->box, sizeof m->box);
            if (old->slots && (m->slots = malloc(4 * sizeof *m->slots))) memcpy(m->slots, old->slots, 4 * sizeof *m->slots);
            if (old->users == 1) { hold(m, old->block); old->block = 0; }
            else if (old->block && hold(m, gpu_allocate(old->vertices * sizeof(struct Vertex))))
                memcpy(gpu_memory(m->block), gpu_memory(old->block), old->vertices * sizeof(struct Vertex));
        }
        if (!faces) { if ((m->faces = old->faces)) ++m->faces->users; }
        else if (end > begin) m->faces = gpu_faces((const u16*)AT(begin), (end - begin) / 6 * 3);
        if (m->faces && m->faces->most < m->vertices) m->count = m->faces->count;
        put(&meshes, mesh, m);
        let_go(old);
        R.r[4] = (s32)mesh;
        R.r[5] = (s32)flags;
    }
    o_Sync__6PsMeshi();
}
// The strips a file came with are only used to build the PS2's own command
// lists. Take them off their list, as building those did.
void n_UpdateFacePacket__6PsMesh(void) {
    const u32 mesh = A0, groups = mesh + GROUPS, strips = STRIPS + 4;
    if (U32(mesh + FACES) == U32(mesh + FACES_END) || !U32(mesh + VERT_COUNT)) return;
    for (u32 g = U32(groups); g != groups; g = U32(g)) {
        const u32 node = U32(strips);
        if (node == strips) return;
        R.r[4] = S32(node + 12);
        f_002ceb48();
        const u32 next = U32(node), before = U32(node + 4);
        U32(before) = next;
        U32(next + 4) = before;
        CALL(002cf210, 24, node);
    }
}
void n_Copy__6PsMeshPCQ23Hmx6ObjectQ33Hmx6Object8CopyType(void) {
    const u32 mesh = A0, from = (u32)R.r[5];
    o_Copy__6PsMeshPCQ23Hmx6ObjectQ33Hmx6Object8CopyType();
    if (!from || U32(mesh + OWNER) != mesh) return;
    struct Mesh* source = get(&meshes, from + S16(U32(from)));
    struct Mesh* own = get(&meshes, mesh);
    if (!source || (own && own->vertices)) return;
    ++source->users;
    put(&meshes, mesh, source);
    let_go(own);
}
void n__$_6PsMesh(void) {
    let_go(get(&meshes, A0));
    drop(&meshes, A0);
    o__$_6PsMesh();
}

// --- Pictures ---
enum { BITMAP = 40, TYPE = 72, TEX_WIDTH = 76, TEX_HEIGHT = 80 };
static void forget_image(struct Image* t) {
    if (!t) return;
    gpu_free(t->block);
    gpu_free(t->depth);
    free_line(t);
}
static u32 up(u32 n) { u32 p = 1; while (p < n) p *= 2; return p; }
struct Bitmap { u32 width, height, row, bits, order, pixels, palette; };
static struct Bitmap bitmap(u32 at) {
    return (struct Bitmap){U16(at), U16(at + 2), U16(at + 4), U8(at + 6), U32(at + 8), U32(at + 12), U32(at + 16)};
}
static u32 color32(const struct Bitmap* b, const u8* p) { // to blue, green, red, alpha
    const u32 a = b->order & 2 ? (p[3] * 255 >> 7 > 255 ? 255 : p[3] * 255 >> 7) : p[3];
    return b->order & 1 ? a << 24 | p[0] << 16 | p[1] << 8 | p[2] : a << 24 | p[2] << 16 | p[1] << 8 | p[0];
}
// Where a picture element is, and which half of the byte.
static u32 element(const struct Bitmap* b, u32 x, u32 y, u32* high) {
    *high = x & 1;
    if (!(b->order & 4) || b->bits > 8) return y * b->row + (x * b->bits >> 3);
    if (b->bits == 8) {
        u32 t = U8(SWIZZLE8 + (y >> 2 & 1) * 64 + (y & 3) * 16 + (x & 15));
        if (t >= 32) t += 2 * b->row - 32;
        return (y >> 2) * 4 * b->row + (x >> 4) * 32 + t;
    }
    const u32 quad = y >> 2 & 3;
    u32 stripe, row, col;
    if (b->width > 128 && b->height > 128) {
        stripe = (b->width >> 7) * 256 + (b->height * 2 & 0xe0);
        row = (y >> 7) * 32 + ((x & 127) >> 5) * 8 + quad * 2;
        col = ((x >> 7) * 64 + ((y & 127) >> 4) * 64) * 4;
    } else {
        stripe = b->height * 2;
        row = (x >> 5) * 8 + quad * 2;
        col = (y >> 4) * 32;
    }
    const u32 entry = U8(SWIZZLE4 + (quad & 1) * 128 + (y & 3) * 32 + (x & 31));
    *high = entry & 1;
    u32 t = entry >> 1;
    if (t >= 32) t += stripe - 32;
    return row * stripe + col + t;
}
// The Xbox's own order: the bits of x and y take turns.
static void spread(u32 w, u32 h, u32* xs, u32* ys) {
    u32 mx = 0, my = 0, bit = 1;
    for (u32 s = 1; s < w || s < h; s <<= 1) {
        if (s < w) { mx |= bit; bit <<= 1; }
        if (s < h) { my |= bit; bit <<= 1; }
    }
    u32 v = 0;
    for (u32 x = 0; x < w; ++x) { xs[x] = v; v = (v - mx) & mx; }
    v = 0;
    for (u32 y = 0; y < h; ++y) { ys[y] = v; v = (v - my) & my; }
}
static void decode(const struct Bitmap* b, u32 w, u32 h, u8* to, u32 size) {
    static u32 xs[1024], ys[1024];
    spread(w, h, xs, ys);
    const u8* from = AT(b->pixels);
    const u32 limit = b->row * b->height;
    for (u32 y = 0; y < b->height; ++y) for (u32 x = 0; x < b->width; ++x) {
        u32 high;
        const u32 at = element(b, x, y, &high), out = xs[x] | ys[y];
        if (at + (b->bits + 7) / 8 > limit) continue;
        const u8* p = from + at;
        if (size == 1) to[out] = b->bits == 4 ? high ? *p >> 4 : *p & 15 : *p;
        else if (size == 2) {
            const u32 v = p[0] | p[1] << 8;
            ((u16*)to)[out] = b->order & 1 ? (v & 0x83e0) | (v & 31) << 10 | (v >> 10 & 31) : v;
        } else if (b->bits == 24) {
            const u8 q[4] = {p[0], p[1], p[2], 255};
            const struct Bitmap plain = {.order = b->order & 1};
            ((u32*)to)[out] = color32(&plain, q);
        } else ((u32*)to)[out] = color32(b, p);
    }
}
static int usable(const struct Bitmap* b) {
    return b->width && b->height && b->width <= 1024 && b->height <= 1024 && b->pixels &&
           (b->bits == 4 || b->bits == 8 || b->bits == 16 || b->bits == 24 || b->bits == 32) && (b->bits > 8 || b->palette);
}
static struct Image* read_picture(u32 at) {
    struct Bitmap level[10];
    u32 levels = 0, bytes = 0;
    for (u32 m = at; m && levels < 10; m = U32(m + 24), ++levels) {
        struct Bitmap* b = &level[levels];
        *b = bitmap(m);
        if (!usable(b)) break;
        if (!levels) continue;
        const u32 w = level[levels - 1].width / 2, h = level[levels - 1].height / 2;
        if (b->width != (w ? w : 1) || b->height != (h ? h : 1) || b->bits != level->bits) break;
        if (b->bits <= 8 && b->palette != level->palette && memcmp(AT(b->palette), AT(level->palette), 4 << b->bits)) break;
    }
    if (!levels) return 0;
    const u32 w = up(level->width), h = up(level->height), size = level->bits <= 8 ? 1 : level->bits == 16 ? 2 : 4;
    if (w != level->width || h != level->height) levels = 1;
    for (u32 i = 0; i < levels; ++i) bytes += (w >> i ? w >> i : 1) * (h >> i ? h >> i : 1) * size;
    const u32 palette = size == 1 ? (bytes + 63) & ~63u : 0;
    struct Image* t = new_line();
    u8* work = calloc(1, bytes);
    if (!work) fail("no memory to rearrange a picture of %u KB", bytes >> 10);
    t->width = w;
    t->height = h;
    t->levels = levels;
    t->format = size == 1 ? IMAGE_I8 : size == 2 ? IMAGE_A1R5G5B5 : IMAGE_A8R8G8B8;
    t->palette = palette;
    t->shown_width = level->width;
    t->shown_height = level->height;
    t->block = gpu_allocate(palette ? palette + 1024 : bytes);
    t->at = gpu_place(t->block);
    if (t->block) {
        u8* to = gpu_memory(t->block);
        u8* p = work;
        for (u32 i = 0; i < levels; ++i) {
            const u32 lw = w >> i ? w >> i : 1, lh = h >> i ? h >> i : 1;
            decode(&level[i], lw, lh, p, size);
            p += lw * lh * size;
        }
        memcpy(to, work, bytes);
        if (palette) {
            u32 colors[256] = {0};
            for (u32 i = 0; i < 1u << level->bits; ++i) {
                u32 from = i; // the PS2 keeps large palettes in its own order
                if (level->order & 2 && level->bits == 8 && ((i & 24) == 8 || (i & 24) == 16)) from = i ^ 24;
                colors[i] = color32(level, AT(level->palette + from * 4));
            }
            memcpy(to + palette, colors, sizeof colors);
            u8 used[256] = {0};
            for (u32 i = 0; i < bytes; ++i) used[work[i]] = 1;
            t->solid = 1;
            for (u32 i = 0; i < 256; ++i) if (used[i] && colors[i] >> 24 != 255) t->solid = 0;
        }
    }
    free(work);
    return t;
}
static struct Image* drawn_image(u32 tex, int depth) { // one that is drawn into
    struct Image* t = get(&images, tex);
    u32 w = U32(tex + TEX_WIDTH), h = U32(tex + TEX_HEIGHT);
    if (t && t->target && t->asked_width == w && t->asked_height == h && (!depth || t->depth)) return t;
    forget_image(t);
    if (!w || !h || w > 1024 || h > 1024) { drop(&images, tex); return 0; }
    t = new_line();
    t->asked_width = w;
    t->asked_height = h;
    if (!depth) { // for a copy of the screen, which has more dots than the game's
        w = (w * 640 + U32(RENDERER + WIDTH) - 1) / U32(RENDERER + WIDTH);
        h = (h * 480 + U32(RENDERER + HEIGHT) - 1) / U32(RENDERER + HEIGHT);
    }
    t->shown_width = w;
    t->shown_height = h;
    t->width = (w + 15) & ~15u; // rows of 64 bytes
    t->height = h;
    t->levels = t->target = 1;
    t->scattered = depth && w == t->width && !(w & w - 1) && !(h & h - 1);
    t->linear = !t->scattered;
    t->format = t->scattered ? IMAGE_A8R8G8B8 : IMAGE_SCREEN;
    t->block = gpu_allocate(t->width * h * 4);
    t->at = gpu_place(t->block);
    if (depth) t->depth = gpu_allocate(t->width * h * 4);
    put(&images, tex, t);
    return t;
}
void n_SyncBitmap__5PsTex(void) {
    const u32 tex = A0;
    forget_image(get(&images, tex));
    drop(&images, tex);
    if (!(U32(tex + TYPE) & 14)) {
        struct Image* t = read_picture(tex + BITMAP);
        if (t) put(&images, tex, t);
    }
    R.r[4] = (s32)tex;
    o_SyncBitmap__5PsTex();
}
void n__$_5PsTex(void) {
    forget_image(get(&images, A0));
    drop(&images, A0);
    o__$_5PsTex();
}
void n_MakeDrawTarget__5PsTex(void) { gpu_target(drawn_image(A0, 1)); }
void n_MakeDrawTarget__5PsRnd(void) { gpu_target(0); }
void n_FinishDrawTarget__5PsTex(void) { gpu_target(0); }
static void watch_copy(int below);
void n_CopyFromScreen__5PsTexii(void) {
    struct Image* t = drawn_image(A0, 0);
    static int told;
    if (t && told++ < 4) say("screen copied from %d, %d: %u x %u\n", (s32)R.r[5], (s32)R.r[6], t->asked_width, t->asked_height);
    if (t) watch_copy((s32)R.r[6] * 480 / S32(RENDERER + HEIGHT) + (int)t->height);
    if (t) gpu_copy_screen(t, (s32)R.r[5] * 640 / S32(RENDERER + WIDTH), (s32)R.r[6] * 480 / S32(RENDERER + HEIGHT));
}

// --- Cameras and lights ---
static void times(Matrix out, const Matrix a, const Matrix b) {
    const vec b0 = *(const m_vecu*)b[0], b1 = *(const m_vecu*)b[1], b2 = *(const m_vecu*)b[2], b3 = *(const m_vecu*)b[3];
    vec m[4];
    for (int r = 0; r < 4; ++r) {
        const vec v = *(const m_vecu*)a[r];
        m[r] = SPLAT(v, 0) * b0 + SPLAT(v, 1) * b1 + SPLAT(v, 2) * b2 + SPLAT(v, 3) * b3;
    }
    for (int r = 0; r < 4; ++r) *(m_vecu*)out[r] = m[r];
}
static void read_matrix(Matrix m, u32 at) {
    static const vec zero = {0}, one = {1, 1, 1, 1};
    for (int r = 0; r < 4; ++r) {
        const vec v = ps2_blend(*(const m_vecu*)AT(at + r * 16), r == 3 ? one : zero, 1);
        *(m_vecu*)m[r] = v;
    }
}
static void world_of(Matrix m, u32 transformable) {
    R.r[4] = (s32)transformable;
    f_003d8ea0();
    read_matrix(m, (u32)R.r[2]);
}
static const Matrix unit = {{1}, {0, 1}, {0, 0, 1}, {0, 0, 0, 1}};
static struct {
    u32 id; u8 seen[64 + 48];
    Matrix view, clip; // to pixels of the current target, before dividing
    float eye[3], window[4], low, high; // the depths it gives
} camera;
static float screen_width(void) { return (float)S32(RENDERER + WIDTH); }
static float screen_height(void) { return (float)S32(RENDERER + HEIGHT); }
static float y_ratio(void) { static const float r[] = {1, .75f, .5625f}; const u32 a = U32(RENDERER + ASPECT); return r[a < 3 ? a : 1]; }
static const float FARTHEST = 16777215.f;
// Pixels of the picture being drawn for each of the game's.
static void pixel_scale(float* x, float* y) { *x = 640 / screen_width(); *y = 480 / screen_height(); }
extern volatile u32 clock_hold;
// The game leaves models out by a ball round them, which is loose. By their
// boxes many more are wholly past one edge of the view, and put no dot there.
// All four edges are worked out together, and most models stop at their first
// box: this is asked of every one, and must cost less than it saves.
struct Edges { __m128 x, y, z, w; float back[4]; }; // the four sides, each 0 on the edge and below 0 past it; and the camera's own plane
static struct Edges edges; // of the present camera
static void view_edges(void) {
    const float l = camera.window[0] - 2, t = camera.window[1] - 2, r = camera.window[0] + camera.window[2] + 2, b = camera.window[1] + camera.window[3] + 2;
    const __m128 by_w = _mm_setr_ps(-l, r, -t, b);
    __m128* to = &edges.x;
    for (int i = 0; i < 4; ++i) {
        const float x = camera.clip[i][0], y = camera.clip[i][1];
        to[i] = _mm_add_ps(_mm_setr_ps(x, -x, y, -y), _mm_mul_ps(_mm_set1_ps(camera.clip[i][3]), by_w));
        edges.back[i] = camera.clip[i][3];
    }
}
#define SIZE(v) _mm_andnot_ps(_mm_set1_ps(-0.f), v)
// Which sides a box is wholly past. m[r][k]: place r in the world by axis k of the box, the last its middle's shift.
static inline int sides_past(const float box[2][3], const float m[3][4]) {
    __m128 most = _mm_add_ps(_mm_add_ps(_mm_mul_ps(edges.x, _mm_set1_ps(m[0][3])), _mm_mul_ps(edges.y, _mm_set1_ps(m[1][3]))), _mm_mul_ps(edges.z, _mm_set1_ps(m[2][3])));
    __m128 size = _mm_add_ps(SIZE(most), SIZE(edges.w)); // of what is added up: for rounding, and weights a little off 1
    size = _mm_add_ps(size, size);
    most = _mm_add_ps(most, edges.w);
    for (int k = 0; k < 3; ++k) {
        const __m128 q = _mm_add_ps(_mm_add_ps(_mm_mul_ps(edges.x, _mm_set1_ps(m[0][k])), _mm_mul_ps(edges.y, _mm_set1_ps(m[1][k]))), _mm_mul_ps(edges.z, _mm_set1_ps(m[2][k])));
        const __m128 a = _mm_mul_ps(q, _mm_set1_ps(box[0][k])), b = _mm_mul_ps(q, _mm_set1_ps(box[1][k]));
        most = _mm_add_ps(most, _mm_max_ps(a, b));
        size = _mm_add_ps(size, _mm_max_ps(SIZE(a), SIZE(b)));
    }
    return _mm_movemask_ps(_mm_cmplt_ps(most, _mm_mul_ps(size, _mm_set1_ps(-1e-3f))));
}
static inline int behind(const float box[2][3], const float m[3][4]) {
    const float *e = edges.back, shift = e[0] * m[0][3] + e[1] * m[1][3] + e[2] * m[2][3];
    float most = shift + e[3], size = 2 * (fabsf(shift) + fabsf(e[3]));
    for (int k = 0; k < 3; ++k) {
        const float q = e[0] * m[0][k] + e[1] * m[1][k] + e[2] * m[2][k], a = q * box[0][k], b = q * box[1][k];
        most += a > b ? a : b;
        size += fabsf(a) > fabsf(b) ? fabsf(a) : fabsf(b);
    }
    return most < -1e-3f * size;
}
static int out_of_view(const struct Mesh* m, const float bones[4][3][4], int count) { // count 0: moved as one, by the first
    if ((count ? !m->slots : !m->boxed) || (gpu_trial & 16384 && !gpu_keeping())) return 0;
    if (!count) return sides_past(m->box, bones[0]) || behind(m->box, bones[0]);
    int all = 15, back = 1; // a corner lies between where its bones put it: past an edge if they all are
    for (int b = 0; b < 4 && (all || back); ++b) {
        if (m->slots[b][0][0] > m->slots[b][1][0]) continue;
        if (all) all &= sides_past(m->slots[b], bones[b]);
        if (back) back = behind(m->slots[b], bones[b]);
    }
    return all || back;
}
static int moved_out(const struct Mesh* m, const Matrix w) {
    float by[1][3][4];
    for (int r = 0; r < 3; ++r) for (int k = 0; k < 4; ++k) by[0][r][k] = w[k][r];
    return out_of_view(m, (const float (*)[3][4])by, 0);
}
static int use_camera(void) {
    const u32 cam = U32(CAMERA_NOW);
    if (!cam) return 0;
    for (int i = 0; i < 3; ++i) camera.eye[i] = F32(cam + 0x90 + i * 4);
    if (cam == camera.id && same(camera.seen, AT(cam + 0xc0), 16) && same(camera.seen + 64, AT(cam + 0x2c0), 12)) return 1;
    if (clock_hold) { // a picture is being compared with itself: without the shaking of the camera
        static struct { u32 id; u8 place[64]; } stood[8];
        static u32 many;
        if (clock_hold != 2) { many = 0; clock_hold = 2; }
        u32 i = 0;
        while (i < many && stood[i].id != cam) ++i;
        if (i < many) memcpy(AT(cam + 0xc0), stood[i].place, 64);
        else if (many < 8) { stood[many].id = cam; memcpy(stood[many++].place, AT(cam + 0xc0), 64); }
    }
    camera.id = cam;
    memcpy(camera.seen, AT(cam + 0xc0), 64);
    memcpy(camera.seen + 64, AT(cam + 0x2c0), 48);
    read_matrix(camera.view, cam + 0xc0);
    static struct { u32 id; float way[3], eye[3]; } last[16]; // where each looked before
    const u32 slot = cam >> 4 ^ cam >> 10;
    float turned = 0, moved = 0;
    for (int i = 0; i < 3; ++i) {
        turned += fabsf(last[slot % 16].way[i] - camera.view[i][1]);
        moved += fabsf(last[slot % 16].eye[i] - camera.eye[i]);
        last[slot % 16].way[i] = camera.view[i][1];
        last[slot % 16].eye[i] = camera.eye[i];
    }
    if (last[slot % 16].id == cam && (turned > .2f || moved > 100)) gpu_cut();
    last[slot % 16].id = cam;
    const float n = F32(cam + 0x2c0), f = F32(cam + 0x2c4), fov = F32(cam + 0x2c8), z0 = F32(cam + 0x2cc), z1 = F32(cam + 0x2d0);
    const float *rect = (const float*)AT(cam + 0x2d4);
    const u32 tex = U32(cam + 0x2ec);
    float W, H, ratio;
    if (tex && U32(tex + TEX_WIDTH)) {
        W = (float)U32(tex + TEX_WIDTH);
        H = (float)U32(tex + TEX_HEIGHT);
        ratio = H / W;
    } else {
        float sx, sy;
        pixel_scale(&sx, &sy);
        W = screen_width() * sx;
        H = screen_height() * sy;
        ratio = y_ratio();
    }
    const float aspect = rect[2] ? rect[3] / rect[2] * ratio : ratio, k = (z1 - z0) * .5f, cz = 1 - z0 - k;
    Matrix p = {{0}};
    if (fov) {
        const float t = tanf(fov * .5f);
        p[0][0] = aspect / t;
        p[2][1] = -1 / t;
        p[1][2] = cz - k * (f + n) / (f - n);
        p[3][2] = k * 2 * f * n / (f - n);
        p[1][3] = 1;
    } else {
        p[0][0] = 1;
        p[2][1] = -1 / aspect;
        p[1][2] = -2 * k / (f - n);
        p[3][2] = cz + k * (f + n) / (f - n);
        p[3][3] = 1;
    }
    const float hw = rect[2] * W * .5f, hh = rect[3] * H * .5f;
    const Matrix pixels = {{hw}, {0, hh}, {0, 0, FARTHEST}, {rect[0] * W + hw, rect[1] * H + hh, 0, 1}};
    times(p, p, pixels);
    times(camera.clip, camera.view, p);
    const float window[4] = {rect[0] * W, rect[1] * H, rect[2] * W, rect[3] * H};
    memcpy(camera.window, window, sizeof window);
    camera.low = (cz - fabsf(k)) * FARTHEST;
    camera.high = (cz + fabsf(k)) * FARTHEST;
    view_edges();
    gpu_window(window[0], window[1], window[2], window[3]);
    return 1;
}
// The game draws each kind of crowd member into a small picture, and that on
// flat cards. Known before it starts: which of those have a card in the view.
static struct { u32 cam, next, count; u8 shown[32]; } crowd;
void n_Select__5PsCam(void) {
    const u32 cam = A0, before = U32(CAMERA_NOW), was = before ? U32(before + 0x2ec) : 0, to = U32(cam + 0x2ec);
    if (was && was != to) gpu_target(0);
    if (crowd.cam) gpu_idle = 0;
    R.r[4] = (s32)cam;
    f_001b1358();
    if (to) {
        struct Image* t = drawn_image(to, 1);
        if (t) t->unmade = 0;
        if (cam == crowd.cam && crowd.next < crowd.count && !crowd.shown[crowd.next++] && t) { t->unmade = 1; gpu_idle = IDLE; }
        gpu_target(t);
    }
    camera.id = 0;
}
static struct { u32 kind, count; float ambient[4], color[3][4], toward[3][4], position[3], range; } lights;
void n_Select__9PsEnviron(void) {
    const u32 env = A0;
    memset(&lights, 0, sizeof lights);
    memcpy(lights.ambient, AT(env + 0x40), 12);
    u32 point = 0;
    for (u32 n = U32(env + 0x30); n && !point; n = U32(n + 4)) if (!U32(U32(n) + 0xd4)) point = U32(n);
    if (point) {
        Matrix w;
        world_of(w, point);
        lights.kind = 2;
        memcpy(lights.position, w[3], 12);
        memcpy(lights.color[0], AT(point + 0xc0), 12);
        lights.range = F32(point + 0xd0);
    } else for (u32 n = U32(env + 0x30); n && lights.count < 3; n = U32(n + 4)) {
        const u32 light = U32(n);
        if (U32(light + 0xd4) != 1) continue;
        Matrix w;
        world_of(w, light);
        const float len = sqrtf(w[1][0] * w[1][0] + w[1][1] * w[1][1] + w[1][2] * w[1][2]);
        for (int c = 0; c < 3; ++c) lights.toward[lights.count][c] = len > 0 ? -w[1][c] / len : 0;
        memcpy(lights.color[lights.count++], AT(light + 0xc0), 12);
        lights.kind = 1;
    }
    if (U8(env + 0x50) && !noted.fog++) say("NOT DRAWN YET: fog\n");
    R.r[4] = (s32)env;
    f_001b6378();
}

// --- Materials ---
struct Look { float tint[4], rows[4][4], uv[2][4]; struct State state; float scale; u8 lit, prelit; } __attribute__((aligned(16)));
enum { NEXT_PASS = 176 };
static void read_look(struct Look* m, u32 mat) {
    for (u32 i = 0; i < sizeof *m; i += 16) _mm_store_ps((float*)((u8*)m + i), _mm_setzero_ps());
    struct State* s = &m->state;
    const u32 blend = U32(mat + 44), depth = U32(mat + 68), generate = U32(mat + 72);
    s->blend = blend < 6 ? blend : 3;
    s->depth = depth < 5 ? depth : 1;
    s->wrap = U32(mat + 76) != 0;
    s->cut = U32(mat + 160) != 0;
    s->write_alpha = U32(mat + 164) != 0;
    s->test_alpha = U32(mat + 288) != 0;
    m->lit = U32(mat + 64) != 0;
    m->prelit = U32(mat + 156) != 0;
    memcpy(m->tint, AT(mat + 48), 16);
    if (!(m->tint[3] < 65536) || !(m->tint[3] > -65536)) m->tint[3] = U32(mat + 60) >> 31 ? 0 : 1; // never filled in by the game
    m->uv[0][0] = m->uv[1][1] = m->scale = 1;
    const u32 tex = s->blend ? U32(mat + 152) : 0;
    if (!tex) return;
    const u32 type = U32(tex + TYPE);
    struct Image* image = get(&images, tex);
    if (!image && noted.unknown_images++ < 10) say("no picture for texture %08x of type %u\n", tex, type);
    s->image = image && image->block ? image : 0;
    s->highlight = !(type & 8) && s->blend == 2 && !m->prelit;
    if (U32(mat + 40)) { s->intensify = 1; m->scale = 255.f / 256.f; }
    const float *x = (const float*)AT(mat + 80);
    if (generate == 1 || generate == 4) {
        const float px = x[12], py = x[13];
        float (*u)[4] = m->uv;
        u[0][0] = x[0]; u[1][0] = -x[1]; u[0][1] = -x[4]; u[1][1] = x[5];
        if (generate == 1) {
            const float a = -px - .5f, b = py - .5f;
            u[0][2] = a * x[0] + b * -x[4] + .5f;
            u[1][2] = a * -x[1] + b * x[5] + .5f;
        } else { u[0][2] = px; u[1][2] = py; }
    } else if (generate == 2) { // sphere: finished by the game's own code
        for (int r = 0; r < 3; ++r) for (int c = 0; c < 3; ++c) F32(mat + 0x170 + r * 16 + c * 4) = x[c * 4 + r];
        R.r[4] = (s32)mat;
        f_0019cb78();
        for (int r = 0; r < 4; ++r) memcpy(m->rows[r], AT(SPHERE_ROWS + r * 16), 12);
        s->generate = 3;
    } else if (generate == 5) { // reflections
        for (int i = 0; i < 3; ++i) { m->rows[i][0] = x[i]; m->rows[i][1] = -x[8 + i]; m->rows[i][2] = x[4 + i]; }
        s->generate = 2;
    } else if (generate == 3) { // projected
        float inv[4][3];
        for (int j = 0; j < 3; ++j) {
            const float* row = x + j * 4;
            const float len = row[0] * row[0] + row[1] * row[1] + row[2] * row[2];
            for (int i = 0; i < 3; ++i) inv[i][j] = len ? row[i] / len : 0;
        }
        for (int c = 0; c < 3; ++c) inv[3][c] = -x[12] * inv[0][c] - x[13] * inv[1][c] - x[14] * inv[2][c];
        for (int i = 0; i < 4; ++i) { m->rows[i][0] = inv[i][0]; m->rows[i][1] = -inv[i][2]; m->rows[i][2] = inv[i][1]; }
        s->generate = 1;
    }
    if (!s->image) return;
    // The part of the stored picture that is really the texture's.
    const float su = image->linear ? image->shown_width : (float)image->shown_width / image->width;
    const float sv = image->linear ? image->shown_height : (float)image->shown_height / image->height;
    for (int i = 0; i < 3; ++i) { m->uv[0][i] *= su; m->uv[1][i] *= sv; }
}
static void rotate(float out[4][4], const Matrix w, const float m[4][4]) { // the turning part of w, then m
    const vec a = *(const m_vecu*)m[0], b = *(const m_vecu*)m[1], c = *(const m_vecu*)m[2];
    for (int r = 0; r < 3; ++r) {
        const vec v = ps2_splat(w[r][0]) * a + ps2_splat(w[r][1]) * b + ps2_splat(w[r][2]) * c;
        *(m_vecu*)out[r] = ps2_blend(v, *(const m_vecu*)out[r], 1);
    }
}
// Fill in one pass and draw. w: where lighting happens, relative to the world.
// --- What the highway hides ---
// The highway is solid, in front of the whole scene and drawn after it, so what
// the chip draws of the scene there is painted over. Its shape is put into the
// depth first, between the depths of the scene and its own: the scene then
// stops at its edge and the picture is the same. That holds only if it comes
// where it was expected, and nothing before it looks at or covers the place, so
// both are watched all the time, and it is done only while they have held for
// some pictures. The far end is let be: the game copies it for its fade.
enum { FRONTS = 2, SETTLED = 8 };
static struct Front {
    u32 track, cam, kind, mesh;
    const struct Mesh* shape;
    const struct Block* block;
    Matrix clip, stand; // where it is on the screen, and its camera in the world
    float window[4], depth;
    int copied, copying; // the row below what is copied from the screen: known, and this time
    u32 good, drawn; // pictures it has held for; the last picture it was in
    u8 placed, seen;
} fronts[FRONTS];
static struct Front* front; // the highway being drawn
static u32 pictures, masks_wrong;
static int mask_top;
static int masked(void) { for (int i = 0; i < FRONTS; ++i) if (fronts[i].placed && !fronts[i].seen) return 1; return 0; }
static void spoil(const char* why) {
    for (int i = 0; i < FRONTS; ++i) {
        if (fronts[i].placed && masks_wrong++ < 20) say("HIGHWAY MASK WRONG: %s, picture %u, highway %d of track %x, mesh %x camera %x, now %x\n", why, pictures, i, fronts[i].track, fronts[i].mesh, fronts[i].cam, U32(CAMERA_NOW));
        fronts[i].good = fronts[i].placed = 0;
    }
}
static void watch_copy(int below) { // the screen is about to be read down to this row
    if (front && !front->seen && below > front->copying) front->copying = below;
    if (masked() && below > mask_top) spoil("the screen is copied");
}
static int within(const struct Mesh* m, const Matrix clip, float low) { // all of it between the camera's ends
    const struct Vertex* v = gpu_memory(m->block);
    for (u32 i = 0; i < m->vertices; ++i) {
        const float p[3] = {v[i].position[0], v[i].position[1], v[i].position[2]};
        const float z = p[0] * clip[0][2] + p[1] * clip[1][2] + p[2] * clip[2][2] + clip[3][2], w = p[0] * clip[0][3] + p[1] * clip[1][3] + p[2] * clip[2][3] + clip[3][3];
        if (!(w > 1e-3f) || !(z > (low + 8) * w) || !(z < FARTHEST * w)) return 0;
    }
    return 1;
}
void n_Draw__5Track(void) {
    const u32 track = A0;
    front = 0;
    for (int i = 0; i < FRONTS && !front; ++i) if (fronts[i].track == track) front = &fronts[i];
    for (int i = 0; i < FRONTS && !front; ++i) if (fronts[i].drawn + 1 < pictures) { front = &fronts[i]; memset(front, 0, sizeof *front); front->track = track; }
    if (front) front->copying = 0;
    o_Draw__5Track();
    if (front && !front->seen) front->good = 0;
    front = 0;
}
static void meet_front(u32 mesh, const struct Mesh* m, const Matrix clip) { // the first solid thing of a highway is about to be drawn
    struct Front* f = front;
    const int same = f->mesh == mesh && f->cam == U32(CAMERA_NOW) && f->shape == m && f->block == m->block && !memcmp(f->clip, clip, sizeof f->clip) &&
                     !memcmp(f->window, camera.window, sizeof f->window);
    if (f->placed && (!same || f->copying > f->copied)) spoil(same ? "more of the screen is copied" : f->mesh != mesh || f->cam != U32(CAMERA_NOW) ? "it is drawn otherwise" : f->shape != m || f->block != m->block ? "its shape changed" : memcmp(f->window, camera.window, sizeof f->window) ? "its window moved" : "it moved");
    if (!same) f->good = 0;
    if (f->copying != f->copied) { f->copied = f->copying; f->good = 0; }
    f->seen = 1;
    f->drawn = pictures;
    world_of(f->stand, f->cam);
    if (same) { ++f->good; return; }
    f->mesh = mesh;
    f->cam = U32(CAMERA_NOW);
    f->kind = U32(f->cam);
    f->shape = m;
    f->block = m->block;
    f->depth = camera.low - 16;
    memcpy(f->clip, clip, sizeof f->clip);
    memcpy(f->window, camera.window, sizeof f->window);
}
static int hides(u32 mat) { // nothing shows through what is drawn with it
    if (!mat) return 0;
    struct Look look;
    read_look(&look, mat);
    return look.state.blend == 1 && look.state.depth == 1 && !look.state.cut && !look.state.test_alpha;
}
static void place_fronts(void) { // the picture has just begun
    ++pictures;
    int copied = 0;
    for (int i = 0; i < FRONTS; ++i) if (fronts[i].copied > copied) copied = fronts[i].copied;
    for (int i = 0; i < FRONTS; ++i) {
        struct Front* f = &fronts[i];
        f->placed = f->seen = 0;
        if (f->good < SETTLED || f->drawn + 1 != pictures || !f->mesh || U32(f->cam) != f->kind) continue;
        if (get(&meshes, U32(f->mesh + OWNER)) != f->shape || f->shape->block != f->block) { f->good = 0; continue; }
        // The whole track and what lies on its surface can be hidden: the end of a won song blows it up.
        if (!U32(U32(f->track + TRACK) + 16 + SHOWING) || !U32(U32(f->track + TRACK_SURFACE) + 16 + SHOWING) || !U32(f->mesh + SHOWING) || !hides(U32(f->mesh + MATERIAL))) { f->good = 0; continue; } // taken away, or fading
        const u32 was = U32(CAMERA_NOW);
        Matrix w, clip;
        world_of(w, f->cam);
        // Its view is only worked out when it is next chosen: has it moved since?
        if (memcmp(w, f->stand, sizeof w)) { f->good = 0; static int told; if (!told++) say("the highway leaves its place\n"); continue; }
        U32(CAMERA_NOW) = f->cam;
        camera.id = 0;
        use_camera();
        U32(CAMERA_NOW) = was;
        camera.id = 0;
        world_of(w, f->mesh + 64);
        times(clip, w, camera.clip);
        if (memcmp(clip, f->clip, sizeof clip) || memcmp(camera.window, f->window, sizeof f->window)) { f->good = 0; continue; }
        if (f->good == SETTLED && !within(f->shape, clip, f->depth)) { f->good = 0; continue; }
        const float top = f->window[1] > copied + 2 ? f->window[1] : copied + 2, bottom = f->window[1] + f->window[3];
        if (bottom - top < 32) continue;
        for (int r = 0; r < 4; ++r) clip[r][2] = clip[r][3] * f->depth;
        static struct Constants c __attribute__((aligned(16)));
        memcpy(c.clip, clip, sizeof clip);
        c.tint[0] = c.tint[1] = c.tint[2] = c.tint[3] = 1;
        for (int k = 0; k < 4; ++k) c.ambient[k] = 1;
        const struct State s = {.depth = 3, .mask = 1};
        gpu_window(f->window[0], top, f->window[2], bottom - top);
        gpu_draw(f->shape, &c, &s);
        gpu_window(0, 0, 640, 480);
        f->placed = 1;
        mask_top = (int)top;
        static int told;
        if (!told++) say("the highway hides what is behind it from row %d\n", (int)top);
    }
}
static inline void no_rows(float (*to)[4], int n) { for (int i = 0; i < n; ++i) *(m_vecu*)to[i] = (vec){0}; }
static void draw_pass(const struct Mesh* mesh, struct Constants* on_16, struct Look* m, const Matrix w) {
    struct Constants* const c = __builtin_assume_aligned(on_16, 16);
    struct State* s = &m->state;
    memcpy(c->tint, m->tint, 16);
    c->mode[0] = m->prelit;
    c->mode[1] = m->scale;
    c->mode[3] = 1;
    memcpy(c->u, m->uv, 32);
    c->u[3] = c->u[2]; // the program multiplies the last by 1, and the one before by 0
    c->v[3] = c->v[2];
    no_rows(c->direction, 3);
    no_rows(c->light, 3);
    s->point = 0;
    if (!m->lit) for (int i = 0; i < 4; ++i) c->ambient[i] = 1;
    else {
        memcpy(c->ambient, lights.ambient, 16);
        memcpy(c->light, lights.color, sizeof c->light);
        if (lights.kind == 2) {
            s->point = 1;
            float d[3];
            for (int i = 0; i < 3; ++i) d[i] = lights.position[i] - w[3][i];
            for (int r = 0; r < 3; ++r) c->direction[0][r] = w[r][0] * d[0] + w[r][1] * d[1] + w[r][2] * d[2];
            c->direction[0][3] = lights.range ? -1 / lights.range : 0;
            c->direction[1][0] = 1e-30f;
        } else for (u32 i = 0; i < lights.count; ++i) for (int r = 0; r < 3; ++r)
            c->direction[r][i] = w[r][0] * lights.toward[i][0] + w[r][1] * lights.toward[i][1] + w[r][2] * lights.toward[i][2];
    }
    if (s->generate) {
        no_rows(c->generate, 4);
        rotate(c->generate, w, m->rows);
        if (s->generate == 1) for (int i = 0; i < 3; ++i)
            c->generate[3][i] = w[3][0] * m->rows[0][i] + w[3][1] * m->rows[1][i] + w[3][2] * m->rows[2][i] + m->rows[3][i];
        else if (s->generate == 3) memcpy(c->generate[3], m->rows[3], 12);
        else {
            for (int i = 0; i < 3; ++i) for (int k = 0; k < 3; ++k) c->generate[3][i] += (camera.eye[k] - w[3][k]) * m->rows[k][i];
            const float len = sqrtf(w[0][0] * w[0][0] + w[0][1] * w[0][1] + w[0][2] * w[0][2]);
            c->generate[3][3] = len > 1e-6f ? 1 / len : 1;
        }
        c->half[0] = .5f;
        c->half[1] = 1e-30f;
    }
    if (gpu_idle != IDLE && s->depth & 5 && masked() && (!front || !front->seen) && !U32(camera.id + 0x2ec)) for (int i = 0; i < FRONTS; ++i)
        if (fronts[i].placed && !fronts[i].seen && camera.high > fronts[i].depth + 64) { spoil("something is in front of it"); break; }
    gpu_draw(mesh, c, s);
}
static void draw_passes(const struct Mesh* mesh, struct Constants* c, u32 mat, u32 bones, const Matrix w) {
    if (!mat) mat = U32(DEFAULT_MATERIAL);
    struct Look looks[2], *look = &looks[0], *next = &looks[1];
    read_look(look, mat);
    look->state.bones = bones;
    for (int n = 0; n < 16; ++n) {
        mat = U32(mat + NEXT_PASS);
        if (mat) {
            read_look(next, mat);
            next->state.bones = bones;
            gpu_layers(mesh, &look->state, &next->state, next->prelit, next->tint[3]);
        }
        draw_pass(mesh, c, look, w);
        if (!mat) break;
        if (gpu_who) ++gpu_who;
        struct Look* const x = look; look = next; next = x;
    }
    gpu_who = 0;
}

// --- What the game asks to be drawn ---
static int leave_out(int unseen) { // 1: nothing more to do. Undone by setting gpu_idle back
    if (!unseen) return 0;
    ++gpu_left_out;
    if (!gpu_keeping()) return 1;
    gpu_idle = IDLE;
    return 0;
}
// The game walks lists of things to draw that lie all over its memory, and the
// processor would wait for each in turn. They are asked for a few ahead, in
// steps, as each says where the next part is. Only asked for: nothing depends
// on it, and an address that makes no sense is let be.
enum { SHOWN_BY = 52, AHEAD = 5, TEXTURE = 152 }; // the routines of a drawable; steps; a material's picture
static u32 mesh_kind; // the routines of a model
static struct { u32 node, end, at; struct Ahead { u32 object, owner, material, bones, texture; } things[AHEAD]; } walk;
static inline int sane(u32 a) { return a - 4096 < (32u << 20) - 8192 && !(a & 3); }
#define ASK(p) __builtin_prefetch(p, 0, 3)
static inline void ask_known(const struct Table* t, u32 key) { if (t->all) ASK(t->all + slot_of(t, key)); }
static inline void* known(const struct Table* t, u32 key) { // if it is where it is first looked for
    if (!t->all) return 0;
    const struct Known* k = t->all + slot_of(t, key);
    return k->key == key ? k->value : 0;
}
static void look_ahead(void) {
    #define STEP(n) (&walk.things[walk.at + (n) < AHEAD ? walk.at + (n) : walk.at + (n) - AHEAD])
    walk.at = walk.at ? walk.at - 1 : AHEAD - 1;
    struct Ahead* a = STEP(0);
    a->object = 0;
    if (walk.node != walk.end && sane(walk.node)) {
        const u32 o = U32(walk.node + 8);
        walk.node = U32(walk.node);
        if (sane(walk.node)) ASK(AT(walk.node));
        if (sane(o)) { a->object = o; ASK(AT(o)); ASK(AT(o + 32)); }
    }
    a = STEP(1);
    if (a->object) {
        const u32 o = a->object;
        if (!U32(o + SHOWING) || U32(o + SHOWN_BY) != mesh_kind) a->object = 0;
        else for (u32 i = 64; i < 320; i += 32) ASK(AT(o + i));
    }
    a = STEP(2);
    if (a->object) {
        const u32 o = a->object, mat = U32(o + MATERIAL), bones = U32(o + BONES);
        ask_known(&meshes, a->owner = U32(o + OWNER));
        a->material = sane(mat) ? mat : 0;
        if (a->material) { for (u32 i = 32; i < 192; i += 32) ASK(AT(mat + i)); ASK(AT(mat + 288)); }
        a->bones = sane(bones) ? bones : 0;
        if (a->bones) for (u32 i = 0; i < 304; i += 32) ASK(AT(bones + i));
    }
    a = STEP(3);
    if (a->object) {
        const void* m = known(&meshes, a->owner);
        if (m) { ASK(m); ASK((const char*)m + 32); }
        const u32 tex = a->material ? U32(a->material + TEXTURE) : 0;
        a->texture = sane(tex) ? tex : 0;
        if (a->texture) { ASK(AT(tex + TYPE)); ask_known(&images, tex); }
        if (a->bones) for (u32 b = 0; b < 4; ++b) {
            const u32 bone = U32(a->bones + 8 + b * 12);
            if (sane(bone)) { ASK(AT(bone + 96)); ASK(AT(bone + 128)); ASK(AT(bone + 160)); }
        }
    }
    a = STEP(4);
    if (a->object) {
        const struct Mesh* m = known(&meshes, a->owner);
        if (m && m->faces) { ASK(m->faces); ASK((const char*)m->faces + 32); }
        const char* i = a->texture ? known(&images, a->texture) : 0;
        if (i) { ASK(i); ASK(i + 32); }
    }
    #undef STEP
}
static void look_along(u32 list, void (*go)(void)) {
    const __typeof__(walk) was = walk;
    memset(&walk, 0, sizeof walk);
    walk.end = list;
    walk.node = U32(list);
    for (int i = 0; i < AHEAD - 1; ++i) look_ahead();
    go();
    walk = was;
}
void n_DrawShowing__8RndGroupQ211RndDrawable8DrawType(void) { look_along(A0 + 336, o_DrawShowing__8RndGroupQ211RndDrawable8DrawType); }
void n_DrawShowing__6RndDirQ211RndDrawable8DrawType(void) { look_along(A0 + 464, o_DrawShowing__6RndDirQ211RndDrawable8DrawType); }
void n_func_003d8e08(void) { look_ahead(); o_func_003d8e08(); }
void n_DrawShowing__6PsMeshQ211RndDrawable8DrawType(void) {
    const u32 mesh = A0;
    mesh_kind = U32(mesh + SHOWN_BY);
    const struct Mesh* m = get(&meshes, U32(mesh + OWNER));
    if (!m || !m->count || !m->block || !use_camera()) return;
    static struct Constants c __attribute__((aligned(16)));
    const u32 bones = U32(mesh + BONES);
    Matrix w;
    if (!bones) {
        world_of(w, mesh + 64);
        times(c.clip, w, camera.clip);
        if (front && !front->seen && U32(mesh + MATERIAL) && !U32(camera.id + 0x2ec)) {
            if (hides(U32(mesh + MATERIAL))) meet_front(mesh, m, c.clip);
        }
        const u8 was = gpu_idle;
        if (leave_out(moved_out(m, w))) return;
        gpu_who = mesh;
        draw_passes(m, &c, U32(mesh + MATERIAL), 0, w);
        gpu_idle = was;
        return;
    }
    u32 count = 1;
    Matrix bone[4];
    for (int b = 0; b < 4; ++b) {
        const u32 object = U32(bones + 8 + b * 12);
        if (!object) {
            if (!b) return;
            memcpy(bone[b], bone[0], sizeof bone[b]);
            continue;
        }
        count = b + 1;
        Matrix bind;
        read_matrix(bind, bones + 48 + b * 64);
        world_of(w, object);
        times(bone[b], bind, w);
    }
    if (m->parts > 1 && count == 1) count = 2; // with one the corners' normals are taken as they are
    const __m128 more = _mm_set1_ps(m->parts);
    for (int b = 0; b < 4; ++b) {
        __m128 r0 = _mm_loadu_ps(bone[b][0]), r1 = _mm_loadu_ps(bone[b][1]), r2 = _mm_loadu_ps(bone[b][2]), r3 = _mm_loadu_ps(bone[b][3]);
        _MM_TRANSPOSE4_PS(r0, r1, r2, r3);
        _mm_storeu_ps(c.bones[b][0], _mm_mul_ps(r0, more));
        _mm_storeu_ps(c.bones[b][1], _mm_mul_ps(r1, more));
        _mm_storeu_ps(c.bones[b][2], _mm_mul_ps(r2, more));
    }
    memcpy(c.clip, camera.clip, 64);
    const u8 was = gpu_idle;
    if (leave_out(out_of_view(m, (const float (*)[3][4])c.bones, 4))) return;
    gpu_who = mesh;
    draw_passes(m, &c, U32(mesh + MATERIAL), count, count > 1 ? unit : bone[0]);
    gpu_idle = was;
}
static u16* quads(u32 n);
// Many copies of one flat card, all turned to the camera, as one drawing.
// Not when they are lit from a point, which is different for each.
static int flat_crowd(const struct Mesh* m, u32 mesh, u32 list, const Matrix eye) {
    enum { MOST = 1024 };
    const u32 mat = U32(mesh + MATERIAL) ? U32(mesh + MATERIAL) : U32(DEFAULT_MATERIAL);
    if (!eye || m->vertices != 4 || !m->faces || m->faces->count != 6 || m->faces->sent != 6 || m->faces->strip || U32(mat + NEXT_PASS) || gpu_trial & 8) return 0;
    for (int i = 0; i < 6; ++i) if (m->faces->corners[i] > 3) return 0;
    struct Look look;
    read_look(&look, mat);
    if (look.state.generate || (look.lit && lights.kind == 2)) return 0;
    u32 count = 0;
    for (u32 n = U32(list); n != list; n = U32(n)) if (++count > MOST) return 0;
    if (count < 2) return 0;
    struct Mesh all = {.vertices = count * 4, .solid = m->solid};
    if (!hold(&all, gpu_allocate(count * 4 * sizeof(struct Vertex)))) return 0;
    static u16 order[MOST * 6], gone[MOST * 6];
    struct Vertex card[4], *to = gpu_memory(all.block);
    memcpy(card, gpu_memory(m->block), sizeof card);
    float turned[4][3], room[2][3] = {{1e30f, 1e30f, 1e30f}, {-1e30f, -1e30f, -1e30f}};
    for (int i = 0; i < 4; ++i) for (int c = 0; c < 3; ++c) {
        turned[i][c] = card[i].position[0] * eye[0][c] + card[i].position[1] * eye[1][c] + card[i].position[2] * eye[2][c];
        if (card[i].position[c] < room[0][c]) room[0][c] = card[i].position[c];
        if (card[i].position[c] > room[1][c]) room[1][c] = card[i].position[c];
    }
    // The card's own box, turned with it: the test for its picture has the same
    // box but larger, so a card is never kept that its picture was left out for.
    float place[3][4];
    for (int c = 0; c < 3; ++c) for (int i = 0; i < 3; ++i) place[c][i] = eye[i][c];
    const int keeping = gpu_keeping();
    u32 k = 0, seen = 0, out = 0;
    for (u32 n = U32(list); n != list; n = U32(n), ++k) {
        const float* at = (const float*)AT(n + 16 + 48);
        for (int c = 0; c < 3; ++c) place[c][3] = at[c];
        const int past_one = sides_past((const float (*)[3])room, (const float (*)[4])place) || behind((const float (*)[3])room, (const float (*)[4])place);
        if (past_one && !keeping) continue;
        for (int i = 0; i < 4; ++i) {
            for (int c = 0; c < 3; ++c) card[i].position[c] = turned[i][c] + at[c];
            to[k * 4 + i] = card[i];
        }
        if (past_one) { for (int i = 0; i < 6; ++i) gone[out * 6 + i] = (u16)(k * 4 + m->faces->corners[i]); ++out; continue; }
        for (int i = 0; i < 6; ++i) order[seen * 6 + i] = (u16)(k * 4 + m->faces->corners[i]);
        ++seen;
    }
    static struct Constants c __attribute__((aligned(16)));
    memcpy(c.clip, camera.clip, 64);
    const u8 was = gpu_idle;
    if (!seen) ++gpu_left_out;
    if (seen) {
        all.count = seen * 6;
        all.indices = order;
        draw_pass(&all, &c, &look, eye);
    }
    if (out) {
        all.count = out * 6;
        all.indices = gone;
        gpu_idle = IDLE;
        draw_pass(&all, &c, &look, eye);
    }
    gpu_idle = was;
    gpu_free(all.block);
    return 1;
}
void n_DrawShowing__10WorldCrowdQ211RndDrawable8DrawType(void) {
    const u32 self = A0, end = self + 96;
    const s64 type = R.r[5];
    memset(&crowd, 0, sizeof crowd);
    if (!gpu_idle && !type && U32(self + 88) && !U32(self + 144) && U32(self + 156) && U32(CAMERA_NOW) && !U32(U32(CAMERA_NOW) + 0x2ec) && use_camera()) {
        Matrix eye;
        world_of(eye, U32(CAMERA_NOW));
        for (u32 n = U32(end); n != end && crowd.count < 32; n = U32(n)) {
            const u32 member = U32(n + 16), multi = U32(n + 32);
            if (!member || !multi) continue;
            // A card reaches half its height up and down and a quarter to each
            // side, along the camera's axes when turned to it. A tenth to spare.
            const float height = fabsf(F32(n + 20)), up = height * .55f, side = height * .275f;
            const int faces = U32(multi + 72) && U32(U32(multi + 72) + 0xe4) == 8;
            const float card[2][3] = {{faces ? -side : -height, faces ? -1 : -height, faces ? -up : -height}, {faces ? side : height, faces ? 1 : height, faces ? up : height}};
            int shown = U32(member + 592) != 0; // with a shadow drawn on the way: as ever
            for (u32 i = U32(multi + 80); i != multi + 80 && !shown; i = U32(i)) {
                const float* at = (const float*)AT(i + 16 + 48);
                ++gpu_crowd[3];
                float by[3][4];
                for (int r = 0; r < 3; ++r) { for (int c = 0; c < 3; ++c) by[r][c] = faces ? eye[c][r] : r == c; by[r][3] = at[r]; }
                shown = !sides_past((const float (*)[3])card, (const float (*)[4])by) && !behind((const float (*)[3])card, (const float (*)[4])by);
            }
            ++gpu_crowd[0];
            gpu_crowd[1] += !shown;
            gpu_crowd[2] += U32(member + 592) != 0;
            if (gpu_trial & 16384 && !gpu_keeping()) shown = 1;
            crowd.shown[crowd.count++] = shown;
        }
        crowd.cam = U32(self + 156);
    }
    R.r[4] = (s32)self;
    R.r[5] = type;
    o_DrawShowing__10WorldCrowdQ211RndDrawable8DrawType();
    if (crowd.cam) gpu_idle = 0;
    crowd.cam = 0;
}
void n_DrawShowing__9CharacterQ211RndDrawable8DrawType(void) {
    if (crowd.cam && gpu_idle == IDLE) {
        ++gpu_left_out;
        if (!gpu_keeping()) return;
    }
    o_DrawShowing__9CharacterQ211RndDrawable8DrawType();
}
void n_DrawShowing__11PsMultiMeshQ211RndDrawable8DrawType(void) {
    const u32 multi = A0, mesh = U32(multi + 72), list = multi + 80;
    const struct Mesh* m = mesh ? get(&meshes, U32(mesh + OWNER)) : 0;
    if (!m || !m->count || !m->block || U32(list) == list || !use_camera()) return;
    static struct Constants c __attribute__((aligned(16)));
    Matrix eye, w;
    world_of(eye, U32(CAMERA_NOW));
    const int faces = U32(mesh + 0xe4) == 8;
    if (crowd.cam && crowd.next && !crowd.shown[crowd.next - 1] && !gpu_keeping()) { ++gpu_left_out; return; }
    if (flat_crowd(m, mesh, list, faces ? eye : 0)) return;
    for (u32 n = U32(list); n != list; n = U32(n)) {
        read_matrix(w, n + 16);
        if (faces) memcpy(w, eye, 48);
        times(c.clip, w, camera.clip);
        const u8 was = gpu_idle;
        if (leave_out(moved_out(m, w))) continue;
        draw_passes(m, &c, U32(mesh + MATERIAL), 0, w);
        gpu_idle = was;
    }
}
static u16* quads(u32 n) { // corners of n four-cornered shapes
    static u16* order;
    static u32 room;
    if (n > room) {
        room = n + 256;
        order = realloc(order, room * 12);
        if (!order) fail("no memory for %u sprites", n);
        for (u32 i = 0; i < room; ++i) {
            static const u8 corner[6] = {0, 1, 2, 2, 1, 3};
            for (int k = 0; k < 6; ++k) order[i * 6 + k] = (u16)(i * 4 + corner[k]);
        }
    }
    return order;
}
static void sprite(struct Vertex* to, const float* color, const float* at, float half, const Matrix world, int lit) {
    // Written past the caches, sixteen bytes at a time.
    typedef __m128 four;
    const four place = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_set1_ps(at[0]), _mm_loadu_ps(world[0])), _mm_mul_ps(_mm_set1_ps(at[1]), _mm_loadu_ps(world[1]))),
                                  _mm_add_ps(_mm_mul_ps(_mm_set1_ps(at[2]), _mm_loadu_ps(world[2])), _mm_loadu_ps(world[3])));
    const four size = _mm_set1_ps(half);
    const four x = _mm_mul_ps(size, _mm_setr_ps(camera.view[0][0], camera.view[1][0], camera.view[2][0], 0));
    const four y = _mm_mul_ps(size, _mm_setr_ps(camera.view[0][2], camera.view[1][2], camera.view[2][2], 0));
    four shade = _mm_loadu_ps(color);
    if (lit) shade = _mm_mul_ps(shade, _mm_setr_ps(lights.ambient[0], lights.ambient[1], lights.ambient[2], 1));
    shade = _mm_mul_ps(_mm_min_ps(_mm_max_ps(shade, _mm_set1_ps(-1)), _mm_set1_ps(1)), _mm_set1_ps(32767));
    union { four v; s32 i[4]; float f[4]; } tail = {.v = shade};
    s16 rgba[4];
    for (int c = 0; c < 4; ++c) rgba[c] = (s16)_mm_cvtss_si32(_mm_load_ss(&tail.f[c]));
    memcpy(tail.i, rgba, 8);
    // The normal, which nothing reads here, is the place's fourth number.
    const four low = _mm_sub_ps(place, x), high = _mm_add_ps(place, x);
    float* out = (float*)to;
    tail.f[2] = 0; tail.f[3] = 1;
    _mm_stream_ps(out, _mm_sub_ps(low, y)); _mm_stream_ps(out + 4, tail.v);
    tail.f[3] = 0;
    _mm_stream_ps(out + 8, _mm_add_ps(low, y)); _mm_stream_ps(out + 12, tail.v);
    tail.f[2] = 1; tail.f[3] = 1;
    _mm_stream_ps(out + 16, _mm_sub_ps(high, y)); _mm_stream_ps(out + 20, tail.v);
    tail.f[3] = 0;
    _mm_stream_ps(out + 24, _mm_add_ps(high, y)); _mm_stream_ps(out + 28, tail.v);
}
void n_DrawShowing__13PsParticleSysQ211RndDrawable8DrawType(void) {
    const u32 system = A0, first = U32(system + 0x110), kept = U32(system + 0x2d0);
    if ((!first && !kept) || !use_camera()) return;
    R.r[4] = (s32)system;
    f_001cf7b0();
    Matrix world;
    read_matrix(world, system + 0x1f0);
    u32 mat = U32(system + 0x1e4), count = 0;
    if (!mat) mat = U32(DEFAULT_MATERIAL);
    const int lit = mat && U32(mat + 64);
    const u32 start = kept ? U32(kept) + 16 : 0, end = start + (kept ? U32(system + 0x2d4) * 16 : 0);
    if (kept) for (u32 at = start; at + 48 <= end; at += 48 + U32(at + 16) * 32) { if (U32(at + 16) > 127) break; count += U32(at + 16); }
    else for (u32 p = first; p; p = U32(p + 0x6c)) { ++count; __builtin_prefetch(AT(p), 0, 3); __builtin_prefetch(AT(p + 32), 0, 3); }
    if (!count) return;
    if (count > 16000) count = 16000;
    struct Mesh m = {.indices = quads(count), .vertices = count * 4, .count = count * 6};
    if (!hold(&m, gpu_allocate(count * 4 * sizeof(struct Vertex)))) return;
    struct Vertex* to = gpu_memory(m.block);
    if (kept) {
        for (u32 at = start, n = 0; at + 48 <= end && n < count;) {
            const u32 some = U32(at + 16);
            if (some > 127) break;
            at += 32;
            for (u32 i = 0; i < some && n < count; ++i, at += 32, ++n)
                sprite(to + n * 4, (float*)AT(at), (float*)AT(at + 16), F32(at + 28), world, lit);
            at += 16;
        }
    } else {
        u32 n = 0;
        for (u32 p = first; p && n < count; p = U32(p + 0x6c), ++n)
            sprite(to + n * 4, (float*)AT(p), (float*)AT(p + 32), F32(p + 0x60) * .5f, world, lit);
    }
    static struct Constants c __attribute__((aligned(16)));
    memcpy(c.clip, camera.clip, 64);
    for (int n = 0; mat && n < 16; mat = U32(mat + NEXT_PASS), ++n) {
        struct Look look;
        read_look(&look, mat);
        look.state.highlight = look.state.generate = look.lit = 0;
        look.prelit = 1;
        memset(look.uv, 0, sizeof look.uv);
        const struct Image* t = look.state.image;
        look.uv[0][0] = !t ? 1 : t->linear ? t->shown_width : (float)t->shown_width / t->width;
        look.uv[1][1] = !t ? 1 : t->linear ? t->shown_height : (float)t->shown_height / t->height;
        draw_pass(&m, &c, &look, unit);
    }
    gpu_free(m.block);
}
void n_DrawRect__5PsRndRCQ23Hmx4RectRCQ23Hmx5ColorP6RndMatPCQ23Hmx5ColorT4(void) {
    const float *rect = (const float*)AT((u32)R.r[5]);
    const u32 color = (u32)R.r[6], right = (u32)R.r[8], below = (u32)R.r[9];
    u32 mat = (u32)R.r[7];
    u32 corner[4] = {color, color, color, color};
    if (mat && !U32(mat + 156)) for (int i = 0; i < 4; ++i) corner[i] = mat + 48;
    else if (right) corner[2] = corner[3] = right;
    else if (below) corner[1] = corner[3] = below;
    struct Mesh m = {.indices = quads(1), .vertices = 4, .count = 6};
    if (!hold(&m, gpu_allocate(4 * sizeof(struct Vertex)))) return;
    float sx, sy;
    pixel_scale(&sx, &sy);
    struct Vertex* to = gpu_memory(m.block);
    for (int i = 0; i < 4; ++i) {
        struct Vertex v = {.position = {(rect[0] + (i & 2 ? rect[2] : 0)) * sx, (rect[1] + (i & 1 ? rect[3] : 0)) * sy, FARTHEST},
                           .uv = {i >> 1, i & 1}};
        for (int c = 0; c < 4; ++c) v.color[c] = whole(F32(corner[i] + c * 4));
        to[i] = v;
    }
    static struct Constants c __attribute__((aligned(16)));
    memcpy(c.clip, unit, 64);
    gpu_window(0, 0, 4096, 4096); // the whole screen, whatever the camera
    camera.id = 0;
    if (!mat) {
        struct Look look = {.state = {.blend = 3}, .tint = {1, 1, 1, 1}, .uv = {{1}, {0, 1}}, .scale = 1, .prelit = 1};
        draw_pass(&m, &c, &look, unit);
    }
    for (int n = 0; mat && n < 16; mat = U32(mat + NEXT_PASS), ++n) {
        struct Look look;
        read_look(&look, mat);
        look.lit = look.state.generate = 0;
        look.prelit = 1;
        draw_pass(&m, &c, &look, unit);
    }
    gpu_free(m.block);
}

// --- The frame ---
void n_Reset__5PsRndiiibT4(void) {
    static int started;
    if (!started++) U32(A0 + ASPECT) = machine_wide() ? 2 : 1;
    U32(A0 + WIDTH) = (u32)R.r[5];
    U32(A0 + HEIGHT) = (u32)R.r[6];
    U32(A0 + DEPTH) = (u32)R.r[7];
    U32(A0 + INTERLACE) = (u32)R.r[8];
    U32(A0 + PROGRESSIVE) = (u32)R.r[9];
    memset(AT(A0 + SHADOW), 0, 1024);
    say("screen %d x %d, %d bits\n", (s32)R.r[5], (s32)R.r[6], (s32)R.r[7]);
}
// The game's own copy of the graphics chip's settings stays correct.
void n_SetRegister__5PsRndiUlUl(void) {
    const u32 at = A0 + SHADOW + ((u32)R.r[5] & 127) * 8;
    const u64 value = R.r[6], mask = R.r[7];
    S64(at) = mask ? (S64(at) & ~mask) | (value & mask) : value;
}
// The game's options begin with what the Xbox is set to, and change it from there.
void n___7Optionsi(void) {
    const u32 self = A0, sp = R.sp;
    o___7Optionsi();
    R.sp = sp;
    U32(self + 52) = machine_progressive(-1);
    U32(self + 56) = machine_wide();
}
void n_SetProgressiveScan__7Optionsb(void) {
    const int want = R.r[5] != 0;
    const u32 sp = R.sp;
    o_SetProgressiveScan__7Optionsb();
    R.sp = sp;
    machine_progressive(want);
}
static int drawing;
void n_BeginDrawing__5PsRnd(void) {
    const u32 self = A0, sp = R.sp;
    games_draw();
    R.sp = sp;
    R.r[4] = (s32)self;
    machine_wait_frame();
    f_001d58d0(); // the shared renderer's own BeginDrawing
    R.sp = sp;
    U32(0x3da4f4) = 0;
    R.r[4] = 0x417fa0;
    f_002cecf0();
    R.r[4] = R.r[2]; R.r[5] = 40000; R.r[6] = 0;
    f_002cef00();
    R.r[4] = (s32)self;
    camera.id = 0;
    gpu_begin((const float*)AT(self + CLEAR));
    place_fronts();
    drawing = 1;
}
void n_StopDrawing__5PsRnd(void) {
    if (drawing) gpu_end();
    drawing = 0;
}
void n_ClearZBuffer__5PsRnd(void) { gpu_clear_depth(); }
#define NOTHING(name) void n_##name(void) { GIVE(0); }
NOTHING(Terminate__5PsRnd) NOTHING(DoPointTests__5PsRnd) NOTHING(VSync__5PsRnd)
NOTHING(SwapBuffers__5PsRnd) NOTHING(CopyBuf__5PsRndbffffUlUi)
NOTHING(DrawString__5PsRndPCcRC7Vector2RCQ23Hmx5Color) NOTHING(DrawLine__5PsRndRC7Vector3T1RCQ23Hmx5Colorb)
NOTHING(FlushPacket__5PsRnd) NOTHING(Select__5PsMatRUl)
NOTHING(Select__5PsTexQ25PsTex5Blend) NOTHING(LoadImage__5PsTexiiiiiPv) NOTHING(LoadMovie__5PsTexP5QWordiiiii)
NOTHING(LoadVram__5PsTex) NOTHING(ClearVram__5PsTexb) NOTHING(DrawFaces__6PsMesh)
NOTHING(sceMpegInit) NOTHING(sceIpuInit)
void n_OnPlayMovie__9MetaPanelG6Symbol(void) { say("movie %s: left out, not written yet\n", (const char*)AT((u32)R.r[4])); }
