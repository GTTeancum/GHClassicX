// GH2's PS2 drawing layer, done by the Xbox's graphics chip.
// The game's own code decides what is drawn, where and with what; this reads
// its models, pictures, materials, lights and cameras as they stand.
#include "runtime.h"
#include "functions.h"
#include "gpu.h"
#include <math.h>
#include <stdlib.h>

#define A0 ((u32)R.r[4])
#define GIVE(v) (R.r[2] = (s32)(v))
#define CALL(address, a, b) (R.r[4] = (s32)(a), R.r[5] = (s32)(b), f_##address())

enum { CAMERA_NOW = 0x3de348, DEFAULT_MATERIAL = 0x3da4f0, STRIPS = 0x471dd8, SPHERE_ROWS = 0x46d490,
       SWIZZLE8 = 0x3de1c8, SWIZZLE4 = 0x3de248, RENDERER = 0x46cb20 };
// The renderer.
enum { CLEAR = 48, WIDTH = 64, HEIGHT = 68, DEPTH = 72, ASPECT = 212, SHADOW = 240, INTERLACE = 1288, PROGRESSIVE = 1292 };
typedef float Matrix[4][4]; // row vectors
struct Things { u32 key; void* value; struct Things* next; };
static struct Things *meshes[1024], *images[256];
static struct { u32 unknown_images, fog; } noted;

static struct Things** place(struct Things** table, u32 buckets, u32 key) {
    struct Things** t = &table[(key >> 4 ^ key >> 14) & (buckets - 1)];
    while (*t && (*t)->key != key) t = &(*t)->next;
    return t;
}
#define PLACE(table, key) place(table, sizeof table / sizeof *table, key)
static void* get(struct Things** t) { return *t ? (*t)->value : 0; }
static void put(struct Things** t, u32 key, void* value) {
    if (!*t) {
        if (!(*t = malloc(sizeof **t))) fail("no memory to remember a drawing");
        **t = (struct Things){.key = key};
    }
    (*t)->value = value;
}
static void drop(struct Things** t) { struct Things* gone = *t; if (gone) { *t = gone->next; free(gone); } }

// --- Models ---
static void let_go(struct Mesh* m) {
    if (!m || --m->users) return;
    gpu_free(m->block);
    gpu_let_go(m->faces);
    free(m);
}
static s16 whole(float f) { return f >= 1 ? 32767 : f <= -1 ? -32768 : (s16)(f * 32767.f + (f < 0 ? -.5f : .5f)); }
static u32 pack_normal(const float* n) {
    s32 v[3];
    for (int i = 0; i < 3; ++i) {
        const float f = n[i] > 1 ? 1 : n[i] < -1 ? -1 : n[i], most = i == 2 ? 511 : 1023;
        v[i] = (s32)(f * most + (f < 0 ? -.5f : .5f));
    }
    return (v[0] & 2047) | (v[1] & 2047) << 11 | (u32)(v[2] & 1023) << 22;
}
static struct Mesh* new_mesh(u32 vertices) {
    struct Mesh* m = calloc(1, sizeof *m);
    if (!m) fail("no memory for a model");
    m->users = 1;
    m->vertices = vertices;
    if (vertices) m->block = gpu_allocate(vertices * sizeof(struct Vertex));
    return m;
}
static void write_vertices(struct Mesh* m, u32 at) {
    if (!m->block) return;
    struct Vertex* to = gpu_memory(m->block);
    m->solid = 1;
    for (u32 i = 0; i < m->vertices; ++i, at += 64) {
        const float *f = (const float*)AT(at);
        struct Vertex v = {.position = {f[0], f[1], f[2]}, .normal = pack_normal(f + 4), .uv = {f[12], f[13]}};
        for (int c = 0; c < 4; ++c) v.color[c] = whole(f[8 + c]);
        if (v.color[3] != 32767) m->solid = 0;
        to[i] = v;
    }
}
enum { VERTS = 256, VERT_COUNT = 260, FACES = 264, FACES_END = 268, MATERIAL = 288, GROUPS = 296, OWNER = 312, BONES = 316 };
void n_Sync__6PsMeshi(void) {
    const u32 mesh = A0, flags = (u32)R.r[5];
    if (U32(mesh + OWNER) == mesh && flags & 0x3f) {
        struct Things** at = PLACE(meshes, mesh);
        struct Mesh* old = get(at);
        const u32 begin = U32(mesh + FACES), end = U32(mesh + FACES_END), from = U32(mesh + VERTS);
        const s32 n = S32(mesh + VERT_COUNT);
        const int verts = flags & 0x1f || !old, faces = flags & 0x20 || !old;
        struct Mesh* m = new_mesh(verts && n > 0 && from ? n : 0);
        if (verts) write_vertices(m, from);
        else { // only the faces are new
            m->vertices = old->vertices;
            m->solid = old->solid;
            if (old->users == 1) { m->block = old->block; old->block = 0; }
            else if (old->block && (m->block = gpu_allocate(old->vertices * sizeof(struct Vertex))))
                memcpy(gpu_memory(m->block), gpu_memory(old->block), old->vertices * sizeof(struct Vertex));
        }
        if (!faces) { if ((m->faces = old->faces)) ++m->faces->users; }
        else if (end > begin) m->faces = gpu_faces((const u16*)AT(begin), (end - begin) / 6 * 3);
        if (m->faces && m->faces->most < m->vertices) m->count = m->faces->count;
        put(at, mesh, m);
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
    struct Mesh* source = get(PLACE(meshes, from + S16(U32(from))));
    struct Things** at = PLACE(meshes, mesh);
    struct Mesh* own = get(at);
    if (!source || (own && own->vertices)) return;
    ++source->users;
    put(at, mesh, source);
    let_go(own);
}
void n__$_6PsMesh(void) {
    struct Things** at = PLACE(meshes, A0);
    let_go(get(at));
    drop(at);
    o__$_6PsMesh();
}

// --- Pictures ---
enum { BITMAP = 40, TYPE = 72, TEX_WIDTH = 76, TEX_HEIGHT = 80 };
static void forget_image(struct Image* t) {
    if (!t) return;
    gpu_free(t->block);
    gpu_free(t->depth);
    free(t);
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
    struct Image* t = calloc(1, sizeof *t);
    u8* work = calloc(1, bytes);
    if (!t || !work) fail("no memory to rearrange a picture of %u KB", bytes >> 10);
    t->width = w;
    t->height = h;
    t->levels = levels;
    t->format = size == 1 ? IMAGE_I8 : size == 2 ? IMAGE_A1R5G5B5 : IMAGE_A8R8G8B8;
    t->palette = palette;
    t->shown_width = level->width;
    t->shown_height = level->height;
    t->block = gpu_allocate(palette ? palette + 1024 : bytes);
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
    struct Things** at = PLACE(images, tex);
    struct Image* t = get(at);
    u32 w = U32(tex + TEX_WIDTH), h = U32(tex + TEX_HEIGHT);
    if (t && t->target && t->asked_width == w && t->asked_height == h && (!depth || t->depth)) return t;
    forget_image(t);
    if (!w || !h || w > 1024 || h > 1024) { drop(at); return 0; }
    t = calloc(1, sizeof *t);
    if (!t) fail("no memory for a drawn picture");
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
    t->levels = t->linear = t->target = 1;
    t->format = IMAGE_SCREEN;
    t->block = gpu_allocate(t->width * h * 4);
    if (depth) t->depth = gpu_allocate(t->width * h * 4);
    put(at, tex, t);
    return t;
}
void n_SyncBitmap__5PsTex(void) {
    const u32 tex = A0;
    struct Things** at = PLACE(images, tex);
    forget_image(get(at));
    drop(at);
    if (!(U32(tex + TYPE) & 14)) {
        struct Image* t = read_picture(tex + BITMAP);
        if (t) put(PLACE(images, tex), tex, t);
    }
    R.r[4] = (s32)tex;
    o_SyncBitmap__5PsTex();
}
void n__$_5PsTex(void) {
    struct Things** at = PLACE(images, A0);
    forget_image(get(at));
    drop(at);
    o__$_5PsTex();
}
void n_MakeDrawTarget__5PsTex(void) { gpu_target(drawn_image(A0, 1)); }
void n_MakeDrawTarget__5PsRnd(void) { gpu_target(0); }
void n_FinishDrawTarget__5PsTex(void) { gpu_target(0); }
void n_CopyFromScreen__5PsTexii(void) {
    struct Image* t = drawn_image(A0, 0);
    static int told;
    if (t && told++ < 4) say("screen copied from %d, %d: %u x %u\n", (s32)R.r[5], (s32)R.r[6], t->asked_width, t->asked_height);
    if (t) gpu_copy_screen(t, (s32)R.r[5] * 640 / S32(RENDERER + WIDTH), (s32)R.r[6] * 480 / S32(RENDERER + HEIGHT));
}

// --- Cameras and lights ---
static void times(Matrix out, const Matrix a, const Matrix b) {
    Matrix m;
    for (int r = 0; r < 4; ++r) {
        const vec v = ps2_splat(a[r][0]) * *(const m_vecu*)b[0] + ps2_splat(a[r][1]) * *(const m_vecu*)b[1] +
                      ps2_splat(a[r][2]) * *(const m_vecu*)b[2] + ps2_splat(a[r][3]) * *(const m_vecu*)b[3];
        *(m_vecu*)m[r] = v;
    }
    memcpy(out, m, sizeof m);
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
    float eye[3];
} camera;
static float screen_width(void) { return (float)S32(RENDERER + WIDTH); }
static float screen_height(void) { return (float)S32(RENDERER + HEIGHT); }
static float y_ratio(void) { static const float r[] = {1, .75f, .5625f}; const u32 a = U32(RENDERER + ASPECT); return r[a < 3 ? a : 1]; }
static const float FARTHEST = 16777215.f;
// Pixels of the picture being drawn for each of the game's.
static void pixel_scale(float* x, float* y) { *x = 640 / screen_width(); *y = 480 / screen_height(); }
static int use_camera(void) {
    const u32 cam = U32(CAMERA_NOW);
    if (!cam) return 0;
    for (int i = 0; i < 3; ++i) camera.eye[i] = F32(cam + 0x90 + i * 4);
    if (cam == camera.id && !memcmp(camera.seen, AT(cam + 0xc0), 64) && !memcmp(camera.seen + 64, AT(cam + 0x2c0), 48)) return 1;
    camera.id = cam;
    memcpy(camera.seen, AT(cam + 0xc0), 64);
    memcpy(camera.seen + 64, AT(cam + 0x2c0), 48);
    read_matrix(camera.view, cam + 0xc0);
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
    gpu_window(rect[0] * W, rect[1] * H, rect[2] * W, rect[3] * H);
    gpu_range((cz - fabsf(k)) * FARTHEST, (cz + fabsf(k)) * FARTHEST);
    return 1;
}
void n_Select__5PsCam(void) {
    const u32 cam = A0, before = U32(CAMERA_NOW), was = before ? U32(before + 0x2ec) : 0, to = U32(cam + 0x2ec);
    if (was && was != to) gpu_target(0);
    R.r[4] = (s32)cam;
    f_001b1358();
    if (to) gpu_target(drawn_image(to, 1));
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
struct Look { struct State state; float tint[4], rows[4][4], uv[2][4], scale; u8 lit, prelit; };
enum { NEXT_PASS = 176 };
static void read_look(struct Look* m, u32 mat) {
    memset(m, 0, sizeof *m);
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
    struct Image* image = get(PLACE(images, tex));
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
static void draw_pass(const struct Mesh* mesh, struct Constants* c, struct Look* m, const Matrix w) {
    struct State* s = &m->state;
    memcpy(c->tint, m->tint, 16);
    c->mode[0] = m->prelit;
    c->mode[1] = m->scale;
    memcpy(c->u, m->uv, 32);
    memset(c->direction, 0, sizeof c->direction + sizeof c->light);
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
        memset(c->generate, 0, sizeof c->generate);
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
    gpu_draw(mesh, c, s);
}
static void draw_passes(const struct Mesh* mesh, struct Constants* c, u32 mat, u32 bones, const Matrix w) {
    if (!mat) mat = U32(DEFAULT_MATERIAL);
    for (int n = 0; mat && n < 16; mat = U32(mat + NEXT_PASS), ++n) {
        struct Look look;
        read_look(&look, mat);
        look.state.bones = bones;
        draw_pass(mesh, c, &look, w);
    }
}

// --- What the game asks to be drawn ---
void n_DrawShowing__6PsMeshQ211RndDrawable8DrawType(void) {
    const u32 mesh = A0;
    const struct Mesh* m = get(PLACE(meshes, U32(mesh + OWNER)));
    if (!m || !m->count || !m->block || !use_camera()) return;
    static struct Constants c;
    const u32 bones = U32(mesh + BONES);
    Matrix w;
    if (!bones) {
        world_of(w, mesh + 64);
        times(c.clip, w, camera.clip);
        draw_passes(m, &c, U32(mesh + MATERIAL), 0, w);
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
    for (int b = 0; b < 4; ++b) {
        __m128 r0 = _mm_loadu_ps(bone[b][0]), r1 = _mm_loadu_ps(bone[b][1]), r2 = _mm_loadu_ps(bone[b][2]), r3 = _mm_loadu_ps(bone[b][3]);
        _MM_TRANSPOSE4_PS(r0, r1, r2, r3);
        _mm_storeu_ps(c.bones[b][0], r0);
        _mm_storeu_ps(c.bones[b][1], r1);
        _mm_storeu_ps(c.bones[b][2], r2);
    }
    memcpy(c.clip, camera.clip, 64);
    draw_passes(m, &c, U32(mesh + MATERIAL), count, count > 1 ? unit : bone[0]);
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
    struct Mesh all = {.block = gpu_allocate(count * 4 * sizeof(struct Vertex)), .vertices = count * 4, .count = count * 6, .solid = m->solid};
    if (!all.block) return 0;
    static u16 order[MOST * 6];
    all.indices = order;
    struct Vertex card[4], *to = gpu_memory(all.block);
    memcpy(card, gpu_memory(m->block), sizeof card);
    float turned[4][3];
    for (int i = 0; i < 4; ++i) for (int c = 0; c < 3; ++c)
        turned[i][c] = card[i].position[0] * eye[0][c] + card[i].position[1] * eye[1][c] + card[i].position[2] * eye[2][c];
    u32 k = 0;
    for (u32 n = U32(list); n != list; n = U32(n), ++k) {
        const float* at = (const float*)AT(n + 16 + 48);
        for (int i = 0; i < 4; ++i) {
            for (int c = 0; c < 3; ++c) card[i].position[c] = turned[i][c] + at[c];
            to[k * 4 + i] = card[i];
        }
        for (int i = 0; i < 6; ++i) order[k * 6 + i] = (u16)(k * 4 + m->faces->corners[i]);
    }
    static struct Constants c;
    memcpy(c.clip, camera.clip, 64);
    draw_pass(&all, &c, &look, eye);
    gpu_free(all.block);
    return 1;
}
void n_DrawShowing__11PsMultiMeshQ211RndDrawable8DrawType(void) {
    const u32 multi = A0, mesh = U32(multi + 72), list = multi + 80;
    const struct Mesh* m = mesh ? get(PLACE(meshes, U32(mesh + OWNER))) : 0;
    if (!m || !m->count || !m->block || U32(list) == list || !use_camera()) return;
    static struct Constants c;
    Matrix eye, w;
    world_of(eye, U32(CAMERA_NOW));
    const int faces = U32(mesh + 0xe4) == 8;
    if (flat_crowd(m, mesh, list, faces ? eye : 0)) return;
    for (u32 n = U32(list); n != list; n = U32(n)) {
        read_matrix(w, n + 16);
        if (faces) memcpy(w, eye, 48);
        times(c.clip, w, camera.clip);
        draw_passes(m, &c, U32(mesh + MATERIAL), 0, w);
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
static float covered; // how many dots the sprites being made would touch
static float smallest; // the width of the smallest that shows
static void measure(const float* at, float half, const Matrix world) {
    float p[3];
    for (int i = 0; i < 3; ++i) p[i] = at[0] * world[0][i] + at[1] * world[1][i] + at[2] * world[2][i] + world[3][i];
    const float (*c)[4] = (const float (*)[4])camera.clip;
    const float w = p[0] * c[0][3] + p[1] * c[1][3] + p[2] * c[2][3] + c[3][3];
    if (w <= 0) return;
    const float x = (p[0] * c[0][0] + p[1] * c[1][0] + p[2] * c[2][0] + c[3][0]) / w, y = (p[0] * c[0][1] + p[1] * c[1][1] + p[2] * c[2][1] + c[3][1]) / w;
    float size = 0; // from its middle to its side, in dots
    for (int i = 0; i < 3; ++i) size += camera.view[i][0] * (c[i][0] - x * c[i][3]);
    size = fabsf(size * half / w);
    const float l = x - size > 0 ? x - size : 0, r = x + size < 640 ? x + size : 640, t = y - size > 0 ? y - size : 0, b = y + size < 480 ? y + size : 480;
    if (l >= r || t >= b) return;
    covered += (r - l) * (b - t);
    if (size * 2 < smallest) smallest = size * 2;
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
    struct Mesh m = {.block = gpu_allocate(count * 4 * sizeof(struct Vertex)), .indices = quads(count), .vertices = count * 4, .count = count * 6};
    if (!m.block) return;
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
    static struct Constants c;
    memcpy(c.clip, camera.clip, 64);
    // Smoke right in front of the eye covers the whole screen many times over,
    // each puff far bigger than its picture. Those are mixed in a side picture.
    covered = 0;
    smallest = 1e9f;
    int side = 0;
    if (!kept && count >= 16 && mat && !U32(mat + NEXT_PASS)) {
        for (u32 p = first, n = 0; p && n < count; p = U32(p + 0x6c), ++n) measure((float*)AT(p + 32), F32(p + 0x60) * .5f, world);
        struct Look look;
        read_look(&look, mat);
        side = covered > 3 * 640 * 480 && look.state.blend == 3 && look.state.depth == 2 && !look.state.cut && !look.state.write_alpha && !look.state.test_alpha
            && look.state.image && smallest >= look.state.image->shown_width && gpu_begin_layer();
    }
    if (side) for (int r = 0; r < 4; ++r) for (int i = 0; i < 2; ++i) c.clip[r][i] *= .5f;
    for (int n = 0; mat && n < 16; mat = U32(mat + NEXT_PASS), ++n) {
        struct Look look;
        read_look(&look, mat);
        look.state.highlight = look.state.generate = look.lit = 0;
        look.prelit = 1;
        if (side) look.state.blend = LAYER;
        memset(look.uv, 0, sizeof look.uv);
        const struct Image* t = look.state.image;
        look.uv[0][0] = !t ? 1 : t->linear ? t->shown_width : (float)t->shown_width / t->width;
        look.uv[1][1] = !t ? 1 : t->linear ? t->shown_height : (float)t->shown_height / t->height;
        draw_pass(&m, &c, &look, unit);
    }
    if (side) gpu_end_layer();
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
    struct Mesh m = {.block = gpu_allocate(4 * sizeof(struct Vertex)), .indices = quads(1), .vertices = 4, .count = 6};
    if (!m.block) return;
    float sx, sy;
    pixel_scale(&sx, &sy);
    struct Vertex* to = gpu_memory(m.block);
    for (int i = 0; i < 4; ++i) {
        struct Vertex v = {.position = {(rect[0] + (i & 2 ? rect[2] : 0)) * sx, (rect[1] + (i & 1 ? rect[3] : 0)) * sy, FARTHEST},
                           .uv = {i >> 1, i & 1}};
        for (int c = 0; c < 4; ++c) v.color[c] = whole(F32(corner[i] + c * 4));
        to[i] = v;
    }
    static struct Constants c;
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
