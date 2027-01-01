// The Xbox graphics chip, driven through pbkit's command buffer.
#include "gpu.h"
#include "runtime.h"
#include <hal/video.h>
#include <pbkit/pbkit.h>
#include <stddef.h>
#include <stdlib.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#include "programs.h"
#include "../xbox/scanout.h"

// The toolkit has these as calls that call others.
#define HEAD(method, count) ((count) << 18 | (method))
static inline uint32_t* push1(uint32_t* p, u32 m, u32 a) { p[0] = HEAD(m, 1); p[1] = a; return p + 2; }
static inline uint32_t* push2(uint32_t* p, u32 m, u32 a, u32 b) { p[0] = HEAD(m, 2); p[1] = a; p[2] = b; return p + 3; }
static inline uint32_t* push3(uint32_t* p, u32 m, u32 a, u32 b, u32 c) { p[0] = HEAD(m, 3); p[1] = a; p[2] = b; p[3] = c; return p + 4; }
static inline uint32_t* push4(uint32_t* p, u32 m, u32 a, u32 b, u32 c, u32 d) { p[0] = HEAD(m, 4); p[1] = a; p[2] = b; p[3] = c; p[4] = d; return p + 5; }
static inline void push(uint32_t* p, u32 m, u32 count) { *p = HEAD(m, count); }
enum { SPARE_MEMORY = 4096 << 10, LAG = 4, SCREEN_DMA = 9, DEPTH_DMA = 10, ARENA_DMA = 20, RECORD_DMA = 21, SHEET_DMA = 22 };

// --- State the chip already holds ---
static struct { float k[32][4]; u8 known[32]; struct State state; u32 vertices; int program; int valid; } now;
static struct { short start, count; } loaded[sizeof programs / sizeof *programs];
static unsigned program_room;
static struct Image* target;
static u32 width = 640, height = 480;
static u64 frame_began;
// The picture is drawn on a sheet the chip keeps in blocks of 4 by 4 dots, and
// copied to the screen's memory when done, which has to lie in plain rows. The
// chip fills blocks nearly twice as fast, and they come out the same.
static u32 sheet;
static int on_sheet = 1; // this picture is; trial bit 256 draws straight to the screen
static int marked; // something of this picture cleared the stencil bit, which all else sets
static u32 drawn_before; // by the pictures before this one
static struct { u32 frames, late, draws, triangles, disorder, behind, chip, chip_worst, chips, step_worst; u64 busy, worst; } tally;
volatile u32 gpu_shown, gpu_hold; // for taking a picture from outside: 1 asks, 2 means it stands still, 0 goes on

// --- Memory the chip reads: one physical block, handed out in pieces ---
struct Block { u32 at, size; struct Block *before, *after, *next; u8 used; };
static u8* arena;
static u32 arena_size, arena_physical, arena_used, arena_peak, refused;
static struct Block *free_lists[32], *spare, *waiting[LAG];
static u32 frame;
volatile u32 gpu_trial; // set from outside, to find what the chip spends its time on: 1 draws a corner only; from bit 16, how many draws to stop after

static struct Block* new_block(void) {
    if (!spare) {
        struct Block* more = calloc(256, sizeof *more);
        if (!more) fail("no memory to keep track of graphics memory");
        for (int i = 0; i < 256; ++i) { more[i].next = spare; spare = more + i; }
    }
    struct Block* b = spare;
    spare = b->next;
    memset(b, 0, sizeof *b);
    return b;
}
static u32 memory_free(void) {
    MM_STATISTICS m = {.Length = sizeof m};
    MmQueryStatistics(&m);
    return m.AvailablePages * 4;
}
static unsigned shelf(u32 size) { return 31 - __builtin_clz(size); }
static void put_free(struct Block* b) {
    b->used = 0;
    b->next = free_lists[shelf(b->size)];
    free_lists[shelf(b->size)] = b;
}
static void take_free(struct Block* b) {
    struct Block** p = &free_lists[shelf(b->size)];
    while (*p != b) p = &(*p)->next;
    *p = b->next;
}
static struct Block* find(u32 size) {
    for (unsigned s = shelf(size); s < 32; ++s)
        for (struct Block* b = free_lists[s]; b; b = b->next) if (b->size >= size) {
            take_free(b);
            if (b->size > size) {
                struct Block* rest = new_block();
                rest->at = b->at + size;
                rest->size = b->size - size;
                rest->before = b;
                rest->after = b->after;
                if (rest->after) rest->after->before = rest;
                b->after = rest;
                b->size = size;
                put_free(rest);
            }
            b->used = 1;
            arena_used += size;
            if (arena_used > arena_peak) arena_peak = arena_used;
            return b;
        }
    return 0;
}
static void join(struct Block* a, struct Block* b) { // b follows a, both out of the lists
    a->size += b->size;
    a->after = b->after;
    if (a->after) a->after->before = a;
    b->next = spare;
    spare = b;
}
static void release(struct Block* b) {
    arena_used -= b->size;
    if (b->after && !b->after->used) { take_free(b->after); join(b, b->after); }
    if (b->before && !b->before->used) { struct Block* a = b->before; take_free(a); join(a, b); b = a; }
    put_free(b);
}
static void release_waiting(unsigned i) {
    while (waiting[i]) { struct Block* b = waiting[i]; waiting[i] = b->next; release(b); }
}
static struct Faces* every; // all there are
// A hall or a menu has gone when much of the graphics memory was let go, and the next is on its way when
// it fills again. Between the two, what this program no longer needs itself goes back to the system.
// In a song it never varies by as much, so this does not happen there.
static void tidy(void) {
    enum { GONE = 3 << 20, COMING = 64 << 10 };
    static u32 high, low;
    if (arena_used > high) high = low = arena_used;
    if (arena_used < low) low = arena_used;
    if (high - low < GONE || arena_used < low + COMING) return;
    high = low = arena_used;
    graphics_tidy();
    machine_tidy();
}
static u32 go_without; // no lists are kept until this picture
static void drop_kept(void) { // the lists kept for the chip only save time: anything else that needs the room goes first
    for (struct Faces* f = every; f; f = f->next) for (int i = 0; i < 3; ++i) { gpu_free(f->kept[i].block); f->kept[i].block = 0; }
    go_without = frame + 600;
}
struct Block* gpu_allocate(u32 bytes) {
    const u32 size = (bytes + 127) & ~127u;
    if (!bytes) return 0;
    struct Block* b = find(size);
    if (!b) { // let the chip finish, then everything already let go is free
        drop_kept();
        while (pb_busy()) {}
        for (int i = 0; i < LAG; ++i) release_waiting(i);
        b = find(size);
    }
    if (!b && refused++ < 20) say("GRAPHICS MEMORY FULL: %u KB wanted, %u of %u KB used\n", size >> 10, arena_used >> 10, arena_size >> 10);
    return b;
}
void gpu_free(struct Block* b) {
    if (!b) return;
    now.valid = now.vertices = 0;
    b->next = waiting[frame % LAG];
    waiting[frame % LAG] = b;
}
void* gpu_memory(struct Block* b) { return arena + b->at; }
u32 gpu_place(const struct Block* b) { return b ? arena_physical + b->at : 0; }

// The numbers the chip works with: only what changed. Room for them is there already.
static inline uint32_t* constants(uint32_t* p, unsigned first, const float (*v)[4], unsigned rows) {
    for (const unsigned end = first + rows; first < end; ++first, ++v) {
        if (same(now.k[first], v, 4) && now.known[first]) continue;
        p = push1(p, NV097_SET_TRANSFORM_CONSTANT_LOAD, 96 + first);
        do {
            uint32_t* const head = p++;
            unsigned n = 0;
            do {
                *(m_vecu*)p = *(m_vecu*)now.k[first] = *(const m_vecu*)v;
                now.known[first] = 1;
                p += 4;
                ++n; ++first; ++v;
            } while (n < 4 && first < end && !(same(now.k[first], v, 4) && now.known[first]));
            push(head, NV097_SET_TRANSFORM_CONSTANT, n * 4);
        } while (first < end && !(same(now.k[first], v, 4) && now.known[first]));
        if (first == end) break;
    }
    return p;
}
extern uint32_t* ghx_reserve(unsigned words); // of the queue, in one piece
enum { ENOUGH = 32 * 7 + 200 }; // for all that a drawing sends besides its corners
static uint32_t* use_program(uint32_t* p, int want) {
    if (now.program == want) return p;
    if (loaded[want].start < 0) {
        pb_end(p);
        const unsigned n = programs[want].count;
        if (program_room + n > 136) program_room = 0;
        const unsigned at = program_room;
        for (u32 i = 0; i < sizeof loaded / sizeof *loaded; ++i)
            if (loaded[i].start >= 0 && loaded[i].start < (int)(at + n) && loaded[i].start + loaded[i].count > (int)at) loaded[i].start = -1;
        for (unsigned i = 0; i < n;) {
            uint32_t* p = push1(pb_begin(), NV097_SET_TRANSFORM_PROGRAM_LOAD, at + i);
            for (unsigned j = 0; j < 20 && i < n; ++j, ++i) {
                push(p++, NV097_SET_TRANSFORM_PROGRAM, 4);
                memcpy(p, programs[want].words + i * 4, 16);
                p += 4;
            }
            pb_end(p);
        }
        loaded[want].start = at;
        loaded[want].count = n;
        program_room = at + n;
        p = ghx_reserve(ENOUGH);
    }
    now.program = want;
    return push1(p, NV097_SET_TRANSFORM_PROGRAM_START, loaded[want].start);
}
static uint32_t* texture(uint32_t* p, const struct Image* t, int wrap) {
    if (!t) {
        p = push1(p, NV097_SET_SHADER_STAGE_PROGRAM, 0);
        return push1(p, NV097_SET_TEXTURE_CONTROL0, 0);
    }
    p = push1(p, NV097_SET_SHADER_STAGE_PROGRAM, NV097_SET_SHADER_STAGE_PROGRAM_STAGE0_2D_PROJECTIVE);
    const u32 at = t->block ? t->at : t->palette;
    if (t->linear) {
        p = push4(p, NV097_SET_TEXTURE_OFFSET, at, 0x1002a | t->format << 8, 0x30303, NV097_SET_TEXTURE_CONTROL0_ENABLE);
        p = push1(p, NV097_SET_TEXTURE_CONTROL1, t->width * 4 << 16);
        p = push1(p, NV097_SET_TEXTURE_IMAGE_RECT, t->width << 16 | t->height);
        return push1(p, NV097_SET_TEXTURE_FILTER, t->linear == 2 ? 0x01012000 : 0x02022000); // 2: each dot as it is
    }
    const u32 format = 0x2a | t->format << 8 | t->levels << 16 | __builtin_ctz(t->width) << 20 | __builtin_ctz(t->height) << 24;
    p = push4(p, NV097_SET_TEXTURE_OFFSET, at, format, wrap && !t->target ? 0x10101 : 0x30303, NV097_SET_TEXTURE_CONTROL0_ENABLE | (t->levels - 1) << 14);
    if (t->palette) p = push1(p, NV097_SET_TEXTURE_PALETTE, (at + t->palette) | 1);
    return push1(p, NV097_SET_TEXTURE_FILTER, t->levels > 1 ? 0x02062000 : 0x02022000);
}
// AB + CD into one register, which the last stage passes on. Each byte of
// an input word picks a register, a component and a mapping.
static uint32_t* combine(uint32_t* p, const struct State* s) {
    enum { FACTOR = 1, PRIMARY = 4, TEXTURE = 8, SPARE = 12, ONE = 0x20 };
    const u32 a = s->image ? TEXTURE : PRIMARY, b = s->image ? PRIMARY : ONE;
    const u32 extra = s->highlight ? FACTOR << 8 | ONE : 0;
    if (s->highlight) p = push1(p, NV097_SET_COMBINER_FACTOR0, s->intensify ? 0x08020202 : 0x08040404);
    p = push1(p, NV097_SET_COMBINER_CONTROL, s->unseen == 2 ? 2 : 1);
    p = push1(p, NV097_SET_COMBINER_COLOR_ICW, a << 24 | b << 16 | extra);
    p = push1(p, NV097_SET_COMBINER_ALPHA_ICW, ((s->image && !s->whole ? TEXTURE : ONE) << 24 | (s->highlight ? ONE : PRIMARY) << 16 | extra) | 0x10101010);
    p = push1(p, NV097_SET_COMBINER_COLOR_OCW, SPARE << 8 | (s->intensify ? 2 << 15 : 0));
    p = push1(p, NV097_SET_COMBINER_ALPHA_OCW, SPARE << 8);
    if (s->unseen == 2) { // a second step: red + green + blue, for the alpha test
        enum { SUM = 13 };
        p = push1(p, NV097_SET_COMBINER_COLOR_ICW + 4, SPARE << 24 | ONE << 16);
        p = push1(p, NV097_SET_COMBINER_ALPHA_ICW + 4, 0);
        p = push1(p, NV097_SET_COMBINER_COLOR_OCW + 4, SUM << 4 | NV097_SET_COMBINER_COLOR_OCW_AB_DOT_ENABLE | 1 << 19); // its blue into its alpha
        p = push1(p, NV097_SET_COMBINER_ALPHA_OCW + 4, 0);
        p = push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0, SPARE);
        return push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW1, SUM << 8 | NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_ALPHA);
    }
    // AB + (1 - A)C + D
    p = push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0, SPARE);
    return push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW1, SPARE << 8 | NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_ALPHA);
}
static uint32_t* raster(uint32_t* p, const struct State* s) {
    // Greater is nearer here, as on the PS2.
    enum { ALWAYS = NV097_SET_DEPTH_FUNC_V_ALWAYS, GEQUAL = NV097_SET_DEPTH_FUNC_V_GEQUAL, GREATER = NV097_SET_DEPTH_FUNC_V_GREATER };
    static const u16 depth[] = {ALWAYS, GREATER, GEQUAL, ALWAYS, GEQUAL};
    const int write = s->depth != 0 && s->depth != 2;
    p = push1(p, NV097_SET_DEPTH_FUNC, depth[s->depth]);
    p = push1(p, NV097_SET_DEPTH_MASK, write);
    const int cut = s->cut || (s->blend == 3 && !write) || s->unseen;
    p = push1(p, NV097_SET_ALPHA_TEST_ENABLE, cut);
    if (cut) { p = push1(p, NV097_SET_ALPHA_FUNC, GEQUAL); p = push1(p, NV097_SET_ALPHA_FUNC + 4, s->unseen ? 1 : 2); }
    // One stencil bit keeps what the PS2 kept in its picture's alpha bit.
    p = push1(p, NV097_SET_STENCIL_FUNC, s->test_alpha ? NV097_SET_DEPTH_FUNC_V_EQUAL : ALWAYS);
    p = push1(p, NV097_SET_STENCIL_FUNC + 4, !s->test_alpha);
    p = push1(p, NV097_SET_STENCIL_FUNC + 8, 1);
    p = push1(p, NV097_SET_STENCIL_OP_ZPASS, s->write_alpha ? NV097_SET_STENCIL_OP_V_ZERO :
              s->test_alpha ? NV097_SET_STENCIL_OP_V_INCRSAT : NV097_SET_STENCIL_OP_V_REPLACE);
    p = push1(p, NV097_SET_COLOR_MASK, s->blend ? 0x01010101 : 0);
    p = push1(p, NV097_SET_BLEND_ENABLE, s->blend >= 2);
    if (s->blend < 2) return p;
    p = push1(p, NV097_SET_BLEND_FUNC_SFACTOR, s->blend == 3 || s->blend == 4 ? NV097_SET_BLEND_FUNC_SFACTOR_V_SRC_ALPHA : NV097_SET_BLEND_FUNC_SFACTOR_V_ONE);
    p = push1(p, NV097_SET_BLEND_FUNC_DFACTOR, s->blend == 3 ? NV097_SET_BLEND_FUNC_DFACTOR_V_ONE_MINUS_SRC_ALPHA : NV097_SET_BLEND_FUNC_DFACTOR_V_ONE);
    return push1(p, NV097_SET_BLEND_EQUATION, s->blend == 5 ? NV097_SET_BLEND_EQUATION_V_FUNC_REVERSE_SUBTRACT : NV097_SET_BLEND_EQUATION_V_FUNC_ADD);
}

enum { MOST = 2047 };
static int has(const u16* t, u16 v) { return t[0] == v || t[1] == v || t[2] == v; }
static int left_out(const u16* t, u16 a, u16 b) { // the corner that is neither, or -1
    if (a == b || !has(t, a) || !has(t, b)) return -1;
    for (int i = 0; i < 3; ++i) if (t[i] != a && t[i] != b) return t[i];
    return -1;
}
// Join triangles that follow each other and share an edge. Nothing is
// reordered, and what joins them has no area, so it draws the same picture.
// Returns the corners used, or 0 if they would be more than most.
static u32 make_strip(u16* to, u32 most, const u16* t, u32 count) {
    u32 n = 0;
    for (u32 i = 0; i < count;) {
        if (n + 8 > most) return 0;
        const u16* now_at = t + i;
        const u16* next = i + 3 < count ? t + i + 3 : 0;
        const u16* after = i + 6 < count ? t + i + 6 : 0;
        int k = 0; // the corner the next triangle does not share goes first
        if (next) for (int c = 0; c < 3; ++c) if (left_out(next, now_at[(c + 1) % 3], now_at[(c + 2) % 3]) >= 0) { k = c; break; }
        u16 a = now_at[k], b = now_at[(k + 1) % 3], c = now_at[(k + 2) % 3];
        if (next && after) {
            const int d = left_out(next, b, c);
            if (d >= 0 && left_out(after, c, (u16)d) < 0 && left_out(after, b, (u16)d) >= 0) { const u16 x = b; b = c; c = x; }
        }
        if (n) { to[n] = to[n - 1]; to[n + 1] = a; n += 2; }
        to[n++] = a; to[n++] = b; to[n++] = c;
        for (i += 3; i < count; i += 3) {
            if (n + 2 > most) return 0;
            const u16 p = to[n - 2], q = to[n - 1];
            const int d = left_out(t + i, p, q);
            if (d < 0) break;
            const u16* then = i + 3 < count ? t + i + 3 : 0;
            if (then && left_out(then, q, (u16)d) < 0 && left_out(then, p, (u16)d) >= 0) to[n++] = p;
            to[n++] = (u16)d;
        }
    }
    return n;
}
struct Faces* gpu_faces(const u16* corner, u32 count) {
    u16* joined = malloc(count * 2);
    const u32 most = count - count / 8, n = joined ? make_strip(joined, most, corner, count) : 0, sent = n ? n : count;
    struct Faces* f = malloc(sizeof *f + sent * 2 + 32); // copied 16 bytes at a time
    if (!f) fail("no memory for %u corners", count);
    *f = (struct Faces){.corners = (u16*)(((u32)(f + 1) + 15) & ~15u), .count = count, .sent = sent, .strip = n != 0, .users = 1};
    memcpy(f->corners, n ? joined : corner, sent * 2);
    if ((f->next = every)) every->before = &f->next;
    *(f->before = &every) = f;
    free(joined);
    for (u32 i = 0; i < count; ++i) if (corner[i] > f->most) f->most = corner[i];
    return f;
}
// Both on 16-byte boundaries. Past the caches, which have better uses.
static void stream_again(uint32_t* to, const void* from, u32 words) { // and will be wanted again soon: through the caches
    typedef float four __attribute__((vector_size(16), may_alias));
    four* d = (four*)to;
    const four* s = from;
    for (s32 n = words; n > 0; n -= 16, d += 4, s += 4) {
        __builtin_prefetch(s + 12, 0, 3);
        __builtin_prefetch(s + 14, 0, 3);
        const four a = s[0], b = s[1], c = s[2], e = s[3];
        __asm__("movntps %1, %0" : "=m"(d[0]) : "x"(a));
        __asm__("movntps %1, %0" : "=m"(d[1]) : "x"(b));
        __asm__("movntps %1, %0" : "=m"(d[2]) : "x"(c));
        __asm__("movntps %1, %0" : "=m"(d[3]) : "x"(e));
    }
}
static void stream(uint32_t* to, const void* from, u32 words) {
    typedef float four __attribute__((vector_size(16), may_alias));
    four* d = (four*)to;
    const four* s = from;
    for (s32 n = words; n > 0; n -= 16, d += 4, s += 4) {
        __builtin_prefetch(s + 12, 0, 0); // a line is 32 bytes
        __builtin_prefetch(s + 14, 0, 0);
        const four a = s[0], b = s[1], c = s[2], e = s[3];
        __asm__("movntps %1, %0" : "=m"(d[0]) : "x"(a));
        __asm__("movntps %1, %0" : "=m"(d[1]) : "x"(b));
        __asm__("movntps %1, %0" : "=m"(d[2]) : "x"(c));
        __asm__("movntps %1, %0" : "=m"(d[3]) : "x"(e));
    }
}
// The chip can go and read a list where it is kept, if that ends with the way
// back. (Its call and return do not serve: it returns, but refuses the next
// call.) The way back is written for each drawing, so a list the chip may still
// have to read cannot be used again yet: up to three are kept, for the
// pictures that wait at once. Without a free one it is copied as before.
enum { LONGEST = 2047, WORTH = 16, ROOM_LEFT = 1 << 20 }; // of one command; pairs below which copying is as quick; graphics memory not to be used for this
static u32 lap, jumped, copied; // lap: goes up when the chip has nothing left to read
static uint32_t* go_and_read(uint32_t* p, struct Faces* f) { // p after it, or 0
    const u32 pairs = f->sent / 2, runs = (pairs + LONGEST - 1) / LONGEST, words = pairs + runs + (f->sent & 1) * 2;
    if (pairs < WORTH) return 0;
    struct Kept* k = f->kept;
    for (;; ++k) {
        if (k == f->kept + 3) return 0;
        if (!k->block) {
            if (arena_size - arena_used < ROOM_LEFT || (s32)(go_without - frame) > 0 || !(k->block = gpu_allocate(words * 4 + 4))) return 0;
            k->at = gpu_place(k->block);
            uint32_t* to = gpu_memory(k->block);
            for (u32 at = 0; at < pairs;) {
                const u32 n = pairs - at < LONGEST ? pairs - at : LONGEST;
                push(to++, 0x40000000u | NV097_ARRAY_ELEMENT16, n);
                memcpy(to, f->corners + at * 2, n * 4);
                to += n;
                at += n;
            }
            if (f->sent & 1) push1(to, NV097_ARRAY_ELEMENT32, f->corners[f->sent - 1]);
            break;
        }
        if (k->lap != lap || (s32)(k->picture - gpu_finished()) <= 0) break;
    }
    k->picture = frame;
    k->lap = lap;
    *p++ = k->at | 1;
    ((volatile uint32_t*)(arena + (k->at - arena_physical)))[words] = ((u32)p & 0x3ffffff) | 1;
    return p;
}
void gpu_let_go(struct Faces* f) {
    if (!f || --f->users) return;
    for (int i = 0; i < 3; ++i) gpu_free(f->kept[i].block);
    if ((*f->before = f->next)) f->next->before = f->before;
    free(f);
}
struct Note { u32 size, shown, count, vertices, format, on; struct State state; float tint[4]; u32 at; float clip[4][4]; } gpu_notes[1024];
u32 gpu_costs[1024]; // with those, how long each kept the chip, in microseconds
u32 gpu_dots[1024];  // and how many dots of it got as far as the screen
// To prove that a way of drawing faster gives the same picture: everything one
// picture was made of is kept, drawn again with and without it, and every dot
// compared. Only when asked from outside.
volatile u32 gpu_check[4]; // values of gpu_trial to compare with 0; the picture is judged against itself first
volatile u32 gpu_check_every = 60; // pictures from one to the next
volatile u32 gpu_curve; // the next picture that keeps the chip this many microseconds is drawn again up to each few of its drawings, to see what costs what
enum { DRAW, WINDOW, TARGET, CLEAR_DEPTH, COPY_SCREEN, TAPE = 900 << 10 };
u8 gpu_idle;
u32 gpu_left_out, gpu_crowd[4];
static u32 replaying;
static u8 early_now; // this drawing finds its hidden dots early, below
struct Op { u32 kind, size; u8 idle, early; union {
    struct { struct Mesh mesh; struct Constants constants; struct State state; } draw;
    float window[4];
    struct { struct Image* to; int x, y; } image;
}; };
static u8* tape;
static u32 taped, taping, inside; // inside: called from here, not by the game
static struct Op* keep(u32 kind, u32 size) {
    if (!taping || inside) return 0;
    size = (size + offsetof(struct Op, window) + 3) & ~3u;
    if (taped + size > TAPE) { say("check: too much in picture %u to keep\n", frame); taping = 0; return 0; }
    struct Op* op = (struct Op*)(tape + taped);
    taped += size;
    op->kind = kind;
    op->size = size;
    op->idle = gpu_idle;
    op->early = early_now;
    return op;
}
int gpu_keeping(void) { return taping; }
// --- Hidden dots: found early or late ---
// The chip can look for them before it reads their picture, or after. That is
// the same picture, but not the same time: early, a hidden dot takes a third
// of the time or far less, and a shown one up to half as long again. So the
// chip notes how long a drawing took and how many dots of it are shown. Where
// a shown dot costs too much, most of the others are hidden. Every note holds
// the chip up, so there are few: when the camera cuts, and now and then.
u32 gpu_who;
enum { HABITS = 1024, AT_ONCE = 24, NOTES = 40 };
enum { DEAR = 12, STILL_DEAR = 6, WORTHWHILE = 8000 }; // nanoseconds: a shown dot, one when found early already, and a drawing
enum { AGAIN = 48, SELDOM = 480, AWAY = 8, FIRST = 4 }; // in pictures
static struct Habit { u32 who, drawn, noted; u8 early, dear; } habits[HABITS];
static struct { struct Block* notes; u32 picture, count, notes_made; struct { u16 habit; u8 before, after; } of[AT_ONCE]; } noted[LAG];
static int noting, last_note; // this drawing is noted; the note just before it, or -1
u32 cut_at; // the picture when the camera last jumped
void gpu_cut(void) { cut_at = frame; }
static int note(void) {
    const u32 k = frame % LAG, n = noted[k].notes_made++;
    pb_end(push1(pb_begin(), NV097_GET_REPORT, noted[k].notes->at + n * 16 | NV097_GET_REPORT_TYPE_ZPASS_PIXEL_CNT << 24));
    return (int)n;
}
static void choose(const struct State* s) { // before a drawing
    early_now = noting = 0;
    if (!gpu_who || target || inside || gpu_idle || s->cut || !s->depth || s->depth == 3 || s->over == 1 || gpu_trial & 256) return;
    const u32 at = (gpu_who >> 4 ^ gpu_who >> 14 ^ gpu_who << 6) % HABITS, k = frame % LAG;
    struct Habit* h = &habits[at];
    if (h->who != gpu_who) *h = (struct Habit){.who = gpu_who, .noted = frame - SELDOM};
    const u32 since = frame - h->noted, away = frame - h->drawn;
    h->drawn = frame;
    early_now = h->early;
    if (taping || !noted[k].notes || noted[k].count >= AT_ONCE || noted[k].notes_made + 2 > NOTES) return;
    if (since < (h->dear ? AGAIN : SELDOM) && away < AWAY && !(since > frame - cut_at && (h->dear || frame - cut_at >= FIRST))) return;
    h->noted = frame;
    noting = 1;
    noted[k].of[noted[k].count].habit = (u16)at;
    noted[k].of[noted[k].count].before = (u8)(last_note >= 0 ? last_note : note());
}
static void chosen(void) { // and after it
    last_note = -1;
    if (!noting) return;
    noting = 0;
    noted[frame % LAG].of[noted[frame % LAG].count++].after = (u8)(last_note = note());
}
static void read_notes(void) { // of the picture that is LAG behind: the chip is done with it
    const u32 k = frame % LAG;
    if (!noted[k].notes) noted[k].notes = gpu_allocate(NOTES * 16);
    const volatile u32* r = noted[k].notes ? gpu_memory(noted[k].notes) : 0;
    if (r && frame - noted[k].picture == LAG) for (u32 i = 0; i < noted[k].count; ++i) {
        struct Habit* h = &habits[noted[k].of[i].habit];
        const volatile u32 *a = r + noted[k].of[i].before * 4, *b = r + noted[k].of[i].after * 4;
        const u32 spent = b[0] - a[0], dots = b[2] - a[2];
        h->early = h->early ? spent / STILL_DEAR > dots : spent > WORTHWHILE && spent / DEAR > dots;
        h->dear = h->early || spent > WORTHWHILE;
    }
    noted[k].picture = frame;
    noted[k].count = noted[k].notes_made = 0;
    last_note = -1;
    uint32_t* p = push1(pb_begin(), NV097_SET_CONTEXT_DMA_REPORT, ARENA_DMA);
    pb_end(push1(p, NV097_SET_ZPASS_PIXEL_COUNT_ENABLE, 1));
}
static void draw(const struct Mesh* m, const struct Constants* c, const struct State* s);
void gpu_draw(const struct Mesh* m, const struct Constants* c, const struct State* s) {
    static u32 missing;
    if (!replaying) choose(s);
    if (!gpu_idle && !inside && !replaying && s->image && s->image->unmade && missing++ < 20) say("CROWD PICTURE WRONG: shown, but was left out\n");
    if (taping && m && m->block && m->count) {
        const u32 corners = m->faces ? 0 : m->count * 2;
        struct Op* op = keep(DRAW, sizeof op->draw + corners);
        if (op) {
            op->draw.mesh = *m;
            op->draw.constants = *c;
            op->draw.state = *s;
            if (m->faces) ++m->faces->users;
            else memcpy(&op->draw + 1, m->indices, corners);
        }
    }
    if (gpu_idle) return;
    if (!(gpu_trial & 512)) {
        draw(m, c, s);
        chosen();
        return;
    }
    const u32 which = (tally.draws - drawn_before) & 1023;
    while (pb_busy()) {}
    static struct Block* report;
    if (!report && !(report = gpu_allocate(32))) return;
    uint32_t* p = push1(pb_begin(), NV097_SET_CONTEXT_DMA_REPORT, ARENA_DMA);
    p = push1(p, NV097_CLEAR_REPORT_VALUE, NV097_CLEAR_REPORT_VALUE_TYPE_ZPASS_PIXEL_CNT);
    pb_end(push1(p, NV097_SET_ZPASS_PIXEL_COUNT_ENABLE, 1));
    while (pb_busy()) {}
    const u64 from = machine_ticks();
    draw(m, c, s);
    while (pb_busy()) {}
    gpu_costs[which] = (u32)(machine_ticks() - from) * 10 / 2949;
    volatile u32* said = gpu_memory(report);
    said[2] = said[3] = ~0u;
    p = push1(pb_begin(), NV097_GET_REPORT, report->at | NV097_GET_REPORT_TYPE_ZPASS_PIXEL_CNT << 24);
    pb_end(push1(p, NV097_SET_ZPASS_PIXEL_COUNT_ENABLE, 0));
    for (const u64 began = machine_ticks(); said[3] == ~0u && machine_ticks() - began < 294912;) pb_busy();
    gpu_dots[which] = said[2];
}
_Static_assert(sizeof(struct State) == 20, "five words, compared as such");
static inline int same_state(const struct State* a, const struct State* b) {
    const m_u32 *x = (const m_u32*)a, *y = (const m_u32*)b;
    return x[4] == y[4] && same(x, y, 4);
}
static int culling; // hidden dots are left out early: quicker for cut-out cards behind each other, slower for most else
static int dark(const struct Constants* c) { // no light has any colour
    const u32* l = (const u32*)c->light;
    u32 any = 0;
    for (int i = 0; i < 12; ++i) any |= l[i];
    return !(any << 1);
}
static int nothing_through(const struct Mesh* m, const struct State* s, int own_colours, float alpha) {
    return (s->blend == 3 || s->cut) && !s->highlight && (own_colours ? s->bones || m->solid : alpha >= 1) && (!s->image || s->image->solid);
}
// Drawn again with the next layer's look, a model may lose all of what this
// one left: the next replaces every dot, wherever this one passes.
void gpu_layers(const struct Mesh* m, struct State* s, struct State* next, int own_colours, float alpha) { // the last two are the next one's
    if (next->depth != 2 || next->test_alpha || next->write_alpha || s->cut || s->test_alpha || s->write_alpha || (s->depth != 1 && s->depth != 2 && s->depth != 4)) return;
    if (!(next->blend == 1 && !next->cut) && !((next->blend == 1 || next->blend == 3) && nothing_through(m, next, own_colours, alpha))) return;
    next->over = s->depth == 2 && s->over != 2 ? 3 : 2;
    s->over = 1;
}
static void draw(const struct Mesh* m, const struct Constants* c, const struct State* s) {
    if (!m || !m->block || !m->count || (s->mask && gpu_trial & 64)) return;
    if (s->over == 1 && !(gpu_trial & 2)) return;
    struct State solid;
    if (!(gpu_trial & 4) && nothing_through(m, s, c->mode[0] != 0, c->tint[3])) {
        // Nothing shows through: the same picture without reading the screen back.
        solid = *s;
        solid.cut = 0;
        if (solid.blend == 3) solid.blend = 1;
        s = &solid;
    }
    if (s->over == 2 && !(gpu_trial & 2)) {
        solid = *s;
        solid.depth = 4; // it also passed where it was as near as what was there
        s = &solid;
    }
    // Light added to the picture, writing no depth: what adds none is left
    // out, whole drawings and single dots. The picture is the same.
    if (!(gpu_trial & 32768) && !marked && !target && (s->depth == 0 || s->depth == 2) && !s->cut && !s->write_alpha && !s->test_alpha) {
        const int own = c->mode[0] == 0; // one colour for all of it
        const int none = own && !s->highlight && c->tint[0] <= 0 && c->tint[1] <= 0 && c->tint[2] <= 0;
        if ((s->blend == 2 || s->blend == 4 || s->blend == 5) && none) return;
        if ((s->blend == 3 || s->blend == 4) && own && c->tint[3] <= 0) return;
        const int unseen = s->blend == 4 ? 1 : s->blend == 2 || s->blend == 5 ? 2 : 0;
        if (unseen) {
            solid = *s;
            solid.unseen = unseen;
            s = &solid;
        }
    }
    marked |= s->write_alpha;
    if ((gpu_trial & 1024 && !target && s->blend == 1 && !s->cut) || (gpu_trial & 2048 && !target && s->blend == 3) ||
        (gpu_trial & 4096 && !target && (s->blend == 2 || s->blend >= 4))) return;
    if (gpu_trial >> 16 && tally.draws - drawn_before >= gpu_trial >> 16) return;
    if (gpu_trial & 512) {
        struct Note* n = &gpu_notes[(tally.draws - drawn_before) & 1023];
        *n = (struct Note){.size = s->image ? s->image->width << 16 | s->image->height : 0, .count = m->count, .vertices = m->vertices,
            .format = s->image ? s->image->format | s->image->levels << 8 | s->image->linear << 16 : 0, .state = *s, .tint = {c->tint[0], c->tint[1], c->tint[2], c->tint[3]},
            .on = target != 0, .at = m->at, .shown = s->image ? s->image->shown_width << 16 | s->image->shown_height : 0};
    }
    if (gpu_trial & 512) memcpy(gpu_notes[(tally.draws - drawn_before) & 1023].clip, c->clip, 64);
    const float (*k)[4] = (const float (*)[4])c;
    uint32_t* p = ghx_reserve(ENOUGH);
    if (s->bones) p = constants(p, 0, k, 12);
    p = constants(p, 12, k + 12, 15);
    if (s->generate) p = constants(p, 27, k + 27, 5);
    int program = s->bones + 5 * s->point + 10 * s->generate;
    if (!(gpu_trial & 8192) && dark(c)) { // the same without the lights' part, and without bones' normals where nothing asks for them
        const int bones = s->bones && !s->generate ? 4 : s->bones > 1 && s->generate == 1 ? 4 : s->bones;
        program = 40 + bones + 5 * s->generate;
    }
    p = use_program(p, program);
    const int cull = gpu_trial & 16 || s->cut || (early_now && !(gpu_trial & 256));
    if (cull != culling) p = push1(p, NV097_SET_COMPRESS_ZBUFFER_EN + 4, culling = cull);
    if (!now.valid || !same_state(&now.state, s)) {
        p = texture(p, s->image, s->wrap);
        p = combine(p, s);
        p = raster(p, s);
        if (gpu_trial & 32) { p = texture(p, 0, 0); struct State u = *s; u.image = 0; p = combine(p, &u); }
        if (gpu_trial & 128) p = push1(p, NV097_SET_ALPHA_TEST_ENABLE, 0);
        now.state = *s;
        now.valid = 1;
    }
    const u32 at = m->at;
    if (now.vertices != at) {
        enum { ARRAY = NV097_SET_VERTEX_DATA_ARRAY_OFFSET };
        p = push1(p, ARRAY, at);
        p = push2(p, ARRAY + 8, at + 12, at + 16);
        p = push1(p, ARRAY + 36, at + 24);
        now.vertices = at;
    }
    p = push1(p, NV097_SET_BEGIN_END, m->faces && m->faces->strip ? NV097_SET_BEGIN_END_OP_TRIANGLE_STRIP : NV097_SET_BEGIN_END_OP_TRIANGLES);
    uint32_t* const back = m->faces ? go_and_read(p, m->faces) : 0;
    if (back) {
        pb_end(push1(back, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END));
        ++jumped;
        ++tally.draws;
        tally.triangles += m->count / 3;
        return;
    }
    if (m->faces) {
        ++copied;
        pb_end(p);
        const u16* from = m->faces->corners;
        const int again = frame == m->faces->drawn; // crowds share their shapes
        m->faces->drawn = frame;
        for (u32 pairs = m->faces->sent / 2; pairs;) {
            const u32 n = pairs > MOST - 15 ? MOST - 15 : pairs; // a multiple of 16
            p = ghx_reserve(n + 32);
            while (((u32)p & 15) != 12) *p++ = 0; // nothing, until the corners start on a boundary
            push(p++, 0x40000000u | NV097_ARRAY_ELEMENT16, n);
            if (again) stream_again(p, from, n); else stream(p, from, n);
            pb_end(p + n);
            from += n * 2;
            pairs -= n;
        }
        p = pb_begin();
        if (m->faces->sent & 1) p = push1(p, NV097_ARRAY_ELEMENT32, *from);
        pb_end(push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END));
        ++tally.draws;
        tally.triangles += m->count / 3;
        return;
    }
    pb_end(p);
    p = pb_begin();
    const u16* index = m->indices;
    unsigned pairs = m->count / 2, room = 120;
    while (pairs) {
        const unsigned n = pairs > room ? room : pairs;
        push(p++, 0x40000000u | NV097_ARRAY_ELEMENT16, n);
        memcpy(p, index, n * 4);
        p += n;
        index += n * 2;
        pairs -= n;
        if (!pairs) break;
        pb_end(p);
        p = pb_begin();
        room = 120;
    }
    if (m->count & 1) p = push1(p, NV097_ARRAY_ELEMENT32, *index);
    pb_end(push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END));
    ++tally.draws;
    tally.triangles += m->count / 3;
}

static void window(u32 x, u32 y, u32 w, u32 h) {
    if (gpu_trial & 1) { x = y = 0; w = h = 16; }
    uint32_t* p = pb_begin();
    push(p++, NV097_SET_WINDOW_CLIP_HORIZONTAL, 16);
    for (int i = 0; i < 8; ++i) *p++ = x | (x + w - 1) << 16;
    for (int i = 0; i < 8; ++i) *p++ = y | (y + h - 1) << 16;
    pb_end(p);
}
static u32 target_width(void) { return target ? target->width : width; }
static u32 target_height(void) { return target ? target->height : height; }
void gpu_window(float x, float y, float w, float h) {
    struct Op* op = keep(WINDOW, sizeof op->window);
    if (op) { op->window[0] = x; op->window[1] = y; op->window[2] = w; op->window[3] = h; }
    if (gpu_idle) return;
    const float W = target_width(), H = target_height();
    float l = x < 0 ? 0 : x, t = y < 0 ? 0 : y, r = x + w > W ? W : x + w, b = y + h > H ? H : y + h;
    if (r - l < 1 || b - t < 1) { l = t = 0; r = b = 1; }
    window(l + .5f, t + .5f, (u32)(r + .5f) - (u32)(l + .5f), (u32)(b + .5f) - (u32)(t + .5f));
}
// How an image that is drawn into lies in memory: by rows, or scattered as the
// chip likes to read it.
enum { BY_ROWS = NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8 | NV097_SET_SURFACE_FORMAT_ZETA_Z24S8 << 4 | NV097_SET_SURFACE_FORMAT_TYPE_PITCH << 8,
       SCATTERED = BY_ROWS ^ (NV097_SET_SURFACE_FORMAT_TYPE_PITCH ^ NV097_SET_SURFACE_FORMAT_TYPE_SWIZZLE) << 8 };
static void clear(u32 color, u32 what) {
    const int scattered = target && target->scattered;
    uint32_t* p = pb_begin();
    // The chip refuses to wipe a scattered one, but one value everywhere is the same in rows.
    if (scattered) p = push1(push1(p, NV097_WAIT_FOR_IDLE, 0), NV097_SET_SURFACE_FORMAT, BY_ROWS);
    p = push2(p, NV097_SET_CLEAR_RECT_HORIZONTAL, target_width() - 1 << 16, target_height() - 1 << 16);
    // Colour, then depth: both at once takes the chip half as long again.
    if (what & 3 && what & 0xf0 && !(gpu_trial & 2)) p = push1(push3(p, NV097_SET_ZSTENCIL_CLEAR_VALUE, 0, color, what & 0xf0), NV097_CLEAR_SURFACE, what & 3);
    else p = push3(p, NV097_SET_ZSTENCIL_CLEAR_VALUE, 0, color, what); // 0 is farthest
    if (scattered) p = push1(push1(p, NV097_WAIT_FOR_IDLE, 0), NV097_SET_SURFACE_FORMAT, SCATTERED | __builtin_ctz(target->width) << 16 | __builtin_ctz(target->height) << 24);
    pb_end(p);
}
void gpu_clear_depth(void) {
    keep(CLEAR_DEPTH, 0);
    if (gpu_idle) return;
    if (target && !target->depth) return;
    clear(0, 3);
}
void gpu_target(struct Image* t) {
    struct Op* op = keep(TARGET, sizeof op->image);
    if (op) op->image.to = t;
    if (gpu_idle) return;
    if (t == target || (t && !t->block)) return;
    uint32_t* p = push1(pb_begin(), NV097_WAIT_FOR_IDLE, 0);
    const u32 w = t ? t->width : width, h = t ? t->height : height;
    // Each of these three is one block of memory the chip cannot write outside.
    // An image without depth has the screen's bound, and nothing that writes it.
    const int depth = !t || t->depth;
    if (!depth && w * h > width * height) fail("a picture of %u x %u is drawn to without depth", w, h);
    // The places go to 0 first: one of the old block's could be past the end of the new.
    p = push2(p, NV097_SET_SURFACE_COLOR_OFFSET, 0, 0);
    p = push2(p, NV097_SET_CONTEXT_DMA_COLOR, t ? ARENA_DMA : on_sheet ? SHEET_DMA : SCREEN_DMA, t && depth ? ARENA_DMA : DEPTH_DMA);
    p = push4(p, NV097_SET_SURFACE_CLIP_HORIZONTAL, w << 16, h << 16, BY_ROWS, w * 4 << 16 | w * 4);
    p = push2(p, NV097_SET_SURFACE_COLOR_OFFSET, t ? t->block->at : 0, t && depth ? t->depth->at : 0);
    p = push1(p, NV097_SET_DEPTH_TEST_ENABLE, depth);
    p = push1(p, NV097_SET_STENCIL_TEST_ENABLE, depth);
    pb_end(p);
    target = t;
    now.valid = 0; // an image just drawn must be read again
    window(0, 0, w, h);
    if (t) clear(0, depth ? 0xf3 : 0xf0);
}
// Draw one rectangle of an image over all of the current target.
static void lay(const struct Image* from, float x, float y, float w, float h, int blend, int whole, float left, float top, float wide, float tall) {
    static const s16 white[4] = {32767, 32767, 32767, 32767};
    static u16 order[] = {0, 1, 2, 2, 1, 3};
    struct Mesh m = {.block = gpu_allocate(4 * sizeof(struct Vertex)), .indices = order, .vertices = 4, .count = 6};
    m.at = gpu_place(m.block);
    if (!m.block) return;
    struct Vertex v[4] = {0};
    for (int i = 0; i < 4; ++i) {
        const float a = i >> 1, b = i & 1;
        v[i].position[0] = left + a * wide;
        v[i].position[1] = top + b * tall;
        v[i].uv[0] = x + a * w;
        v[i].uv[1] = y + b * h;
        memcpy(v[i].color, white, 8);
    }
    memcpy(gpu_memory(m.block), v, sizeof v);
    struct Constants c = {.clip = {{1}, {0, 1}, {0, 0, 1}, {0, 0, 0, 1}}, .tint = {1, 1, 1, 1}, .ambient = {1, 1, 1, 1},
                          .mode = {1, 1, 0, 1}, .u = {1}, .v = {0, 1}};
    const struct State s = {.image = from, .blend = blend, .whole = whole};
    enum { CORNERS_KEPT = 0x1710 }; // the chip keeps corners by their number alone: these must not be those of the rectangle before
    pb_end(push1(pb_begin(), CORNERS_KEPT, 0));
    gpu_draw(&m, &c, &s);
    gpu_free(m.block);
}
static void cover(const struct Image* from, float x, float y, float w, float h, int blend, int whole) { lay(from, x, y, w, h, blend, whole, 0, 0, target_width(), target_height()); }
void gpu_show(const struct Image* from, float x, float y, float w, float h) { lay(from, 0, 0, from->width, from->height, 1, 1, x, y, w, h); }
static struct Image drawn_so_far(void) { // the picture, to be read
    return (struct Image){.width = width, .height = height, .format = IMAGE_SCREEN, .levels = 1, .linear = 1,
                          .palette = on_sheet ? sheet : MmGetPhysicalAddress(pb_back_buffer())};
}
static void hand_over(void) { // the finished picture, to the screen's memory
    if (!on_sheet) return;
    struct Image done = drawn_so_far();
    done.linear = 2;
    uint32_t* p = push1(pb_begin(), NV097_WAIT_FOR_IDLE, 0);
    p = push1(p, NV097_SET_SURFACE_COLOR_OFFSET, 0);
    p = push1(p, NV097_SET_CONTEXT_DMA_COLOR, SCREEN_DMA);
    p = push1(p, NV097_SET_DEPTH_TEST_ENABLE, 0);
    pb_end(push1(p, NV097_SET_STENCIL_TEST_ENABLE, 0));
    now.valid = 0;
    window(0, 0, width, height);
    const u32 was = gpu_trial, draws = tally.draws, triangles = tally.triangles;
    gpu_trial = 0;
    ++inside;
    cover(&done, 0, 0, width, height, 1, 1);
    --inside;
    gpu_trial = was;
    tally.draws = draws;
    tally.triangles = triangles;
    now.valid = 0;
}
void gpu_copy_screen(struct Image* to, int x, int y) {
    struct Image* was = target;
    if (was || !to->block) return;
    struct Op* op = keep(COPY_SCREEN, sizeof op->image);
    if (op) { op->image.to = to; op->image.x = x; op->image.y = y; }
    if (gpu_idle) return;
    ++inside;
    const struct Image screen = drawn_so_far();
    gpu_target(to);
    cover(&screen, x, y, to->width, to->height, 1, 1); // the screen's own alpha means nothing
    now.valid = 0;
    gpu_target(0);
    --inside;
}

static u32 record_at;
static volatile u32 last_shown;
static u64 shown_at[64], polled_at[64];
static u64 picture_lag; static u32 lag_count;
u32 gpu_finished(void) { return last_shown; }
u32 gpu_picture(void) { return frame; }
u64 gpu_shown_at(u32 picture) { return shown_at[picture % 64]; }
static u64 began_at[64];
struct Times { u32 frame, game, wait, draw, draws, triangles, chip, place; } gpu_times[256]; // each of the last pictures, in us; port/times.py reads them
static u32 late_at; // the picture that stood too long
static u64 missed_at, done_at[64], ended_at[64];
static void watch_screen(void) { // which picture each refresh of the screen began with
    for (GhxBlank b; ghx_next_blank(&b) > 0;) if (!b.selected) { ++tally.late; late_at = last_shown; missed_at = b.tick; }
    else {
        if (last_shown && b.frame != last_shown + 1) ++tally.disorder;
        shown_at[b.frame % 64] = b.tick;
        static u64 done; // the chip is busy from its first command, or the end of the picture before
        const u64 from = began_at[b.frame % 64] > done ? began_at[b.frame % 64] : done;
        done = done_at[b.frame % 64] = b.completed;
        const u32 chip = (u32)(done - from) * 8 / 27; // from 3.375 MHz
        gpu_times[b.frame % 256].chip = chip;
        tally.chip += chip;
        ++tally.chips;
        if (chip > tally.chip_worst) tally.chip_worst = chip;
        if (polled_at[b.frame % 64]) { picture_lag += (machine_ticks() - (KeQueryPerformanceCounter() - b.tick) * 294912 / 3375) - polled_at[b.frame % 64]; ++lag_count; }
        last_shown = b.frame;
    }
}
static void allow(u32 id, u32 at, u32 size) {
    struct s_CtxDma d;
    pb_create_dma_ctx(id, DMA_CLASS_3D, at, size - 1, &d);
    pb_bind_channel(&d);
}
void gpu_recording(u32 at, u32 size) { record_at = at; allow(RECORD_DMA, at, size); }
static void copy_for_recording(u32 to) { // as 16 bits a dot, dithered
    const struct Image screen = drawn_so_far();
    uint32_t* p = push1(pb_begin(), NV097_WAIT_FOR_IDLE, 0);
    p = push2(p, NV097_SET_CONTEXT_DMA_COLOR, RECORD_DMA, DEPTH_DMA);
    p = push4(p, NV097_SET_SURFACE_CLIP_HORIZONTAL, FILM_WIDTH << 16, FILM_HEIGHT << 16, 0x123, width * 4 << 16 | FILM_WIDTH * 2);
    p = push2(p, NV097_SET_SURFACE_COLOR_OFFSET, to - record_at, 0);
    p = push1(p, NV097_SET_DEPTH_TEST_ENABLE, 0);
    p = push1(p, NV097_SET_STENCIL_TEST_ENABLE, 0);
    pb_end(push1(p, NV097_SET_DITHER_ENABLE, 1));
    now.valid = 0;
    static struct Image film = {.width = FILM_WIDTH, .height = FILM_HEIGHT};
    target = &film; // so that the screen is set again afterwards
    window(0, 0, FILM_WIDTH, FILM_HEIGHT);
    cover(&screen, 0, 0, width, height, 1, 0);
    pb_end(push1(pb_begin(), NV097_SET_DITHER_ENABLE, 0));
    now.valid = 0;
    gpu_target(0);
}

static void tell_faults(void) {
    static u32 told;
    const u32 now_at = ghx_faults;
    if (now_at == told) return;
    for (u32 i = told; i < now_at && i < 8; ++i) {
        const volatile GhxFault* f = &ghx_fault_seen[i];
        say("CHIP ERROR %u near picture %u: source %08x, method %04x, data %08x\n", i + 1, frame, f->source, f->method, f->data);
        for (int r = 0; r < 32; r += 8) say("  %06x: %08x %08x %08x %08x %08x %08x %08x %08x\n", 0x400800 + r * 4, f->state[r], f->state[r + 1],
            f->state[r + 2], f->state[r + 3], f->state[r + 4], f->state[r + 5], f->state[r + 6], f->state[r + 7]);
    }
    if (now_at > 8) say("CHIP ERRORS so far: %u\n", now_at);
    told = now_at;
    if (told > 200) fail("the graphics chip keeps reporting errors");
}
static u64 frame_queued;
static struct { u64 game, game_worst, queue; } spent;
static void stuck(void);
// Of three pictures, the one to draw next is on the screen until the one after
// it is. Drawing sooner would show it being wiped and drawn.
static void wait_for_room(void) {
    const u64 began = machine_ticks();
    watch_screen();
    for (int n = 0; (s32)(frame - 2 - last_shown) > 0; ++n) {
        if (n > 600) stuck();
        pb_busy(); // tells the chip of all there is
        ghx_wait_blank();
        watch_screen();
    }
    spent.queue += machine_ticks() - began;
    gpu_times[frame % 256].wait = (u32)(machine_ticks() - began) * 10 / 2949;
}
static void start_drawing(u32 argb) { // the chip as every picture begins with it, and the screen wiped
    memset(&now, 0, sizeof now);
    marked = 0;
    now.program = -1;
    for (u32 i = 0; i < sizeof loaded / sizeof *loaded; ++i) loaded[i].start = -1;
    program_room = 0;
    target = 0;
    on_sheet = 1;
    uint32_t* p = push1(pb_begin(), NV097_WAIT_FOR_IDLE, 0);
    p = push1(p, NV097_SET_SURFACE_COLOR_OFFSET, 0);
    p = push1(p, NV097_SET_CONTEXT_DMA_COLOR, on_sheet ? SHEET_DMA : SCREEN_DMA);
    p = push2(p, NV097_SET_COMPRESS_ZBUFFER_EN, 1, 0);
    culling = 0;
    p = push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE, NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM |
              NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV << 2);
    p = push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0);
    p = push1(p, NV097_SET_CONTROL0, NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE_ENABLE);
    p = push1(p, NV097_SET_FOG_ENABLE, 0);
    p = push1(p, NV097_SET_CULL_FACE_ENABLE, 0);
    p = push1(p, NV097_SET_DEPTH_TEST_ENABLE, 1);
    p = push1(p, NV097_SET_STENCIL_TEST_ENABLE, 1);
    p = push1(p, NV097_SET_STENCIL_MASK, 1);
    p = push2(p, NV097_SET_STENCIL_OP_FAIL, NV097_SET_STENCIL_OP_V_KEEP, NV097_SET_STENCIL_OP_V_KEEP);
    p = push1(p, NV097_SET_SHADER_OTHER_STAGE_INPUT, 0);
    for (int i = 1; i < 4; ++i) p = push1(p, NV097_SET_TEXTURE_CONTROL0 + i * 64, 0);
    p = push1(p, NV097_SET_TRANSFORM_CONSTANT_LOAD, 96 + LITERAL);
    push(p++, NV097_SET_TRANSFORM_CONSTANT, 4 * LITERALS);
    memcpy(p, literals, sizeof literals);
    pb_end(p + 4 * LITERALS);
    p = pb_begin();
    push(p++, NV097_SET_VERTEX_DATA_ARRAY_FORMAT, 16);
    for (int i = 0; i < 16; ++i) // position, normal, colour, texture place
        *p++ = i == 0 ? 0x2032 : i == 2 ? 0x2016 : i == 3 ? 0x2041 : i == 9 ? 0x2022 : 2;
    pb_end(p);
    window(0, 0, width, height);
    clear(argb, 0xf3);
}
static int dark(const struct Constants* c);
static u32 wiped;
static void start_tape(u32 argb) {
    taping = 0;
    if (!gpu_curve && (!gpu_check[0] || !gpu_check_every || frame % gpu_check_every)) return;
    if (!tape && !(tape = malloc(TAPE + width * height * 4))) { say("check: no memory\n"); gpu_check[0] = gpu_curve = 0; return; }
    wiped = argb;
    taped = 0;
    taping = 1;
}
static u32 play_tape(u32 trial) { // gives the chip's time in microseconds
    const u32 was = gpu_trial;
    gpu_trial = trial;
    replaying = 1;
    while (pb_busy()) {}
    ++lap;
    const u64 from = machine_ticks();
    start_drawing(wiped);
    for (u32 at = 0; at < taped;) {
        const struct Op* op = (const struct Op*)(tape + at);
        at += op->size;
        if (op->idle && !(trial & 16384)) continue;
        if (op->kind == WINDOW) gpu_window(op->window[0], op->window[1], op->window[2], op->window[3]);
        else if (op->kind == TARGET) gpu_target(op->image.to);
        else if (op->kind == CLEAR_DEPTH) gpu_clear_depth();
        else if (op->kind == COPY_SCREEN) gpu_copy_screen(op->image.to, op->image.x, op->image.y);
        else {
            struct Mesh m = op->draw.mesh;
            if (!m.faces) m.indices = (const u16*)(&op->draw + 1);
            early_now = op->early;
            gpu_draw(&m, &op->draw.constants, &op->draw.state);
        }
    }
    gpu_target(0);
    hand_over();
    pb_end(push1(pb_begin(), NV097_WAIT_FOR_IDLE, 0));
    while (pb_busy()) {}
    gpu_trial = was;
    replaying = 0;
    return (u32)((machine_ticks() - from) * 1000 / 294912);
}
static void draw_curve(u32 whole, int whole_only) { // or each drawing after the other as well
    u32 at = 0, n = 0, before = 0;
    say("curve of picture %u, %u us\n", frame, whole);
    // The whole of it: as it is, corners' work only, without textures, without
    // mixing, and other ways being tried.
    for (int k = 0; k < 5; ++k) {
        static const u32 way[5] = {0, 1, 32768, 2048 | 4096, 16384};
        u32 least = ~0u;
        for (int i = 0; i < 3; ++i) { drawn_before = tally.draws; const u32 t = play_tape(way[k]); if (t < least) least = t; }
        say("way %x: %u us\n", way[k], least);
    }
    static u32 cost[4][1024];
    memset(cost, 255, sizeof cost);
    u32 many = 0;
    for (int k = 0; k < 12; ++k) { // each by itself: without its picture, its corners only, hidden dots left out early, as it is
        static const u32 way[4] = {512 | 32, 512 | 1, 512 | 16, 512};
        drawn_before = tally.draws;
        play_tape(way[k & 3]);
        many = tally.draws - drawn_before;
        for (u32 i = 0; i < many && i < 1024; ++i) if (gpu_costs[i] < cost[k & 3][i]) cost[k & 3][i] = gpu_costs[i];
    }
    for (u32 i = 0; i < many && i < 1024; ++i) {
        const struct Note* q = &gpu_notes[i];
        say("dots %u: %u in %u; no picture %u, corners %u, early %u, mix %u%u cut %u un %u to %u, %u corners %u sent, l%u b%u g%u, %x lv %x wa%u ta%u\n", i, gpu_dots[i], cost[3][i], cost[0][i], cost[1][i], cost[2][i], q->state.blend, q->state.depth, q->state.cut,
            q->state.unseen, q->on, q->vertices, q->count, q->state.point, q->state.bones, q->state.generate, q->size, q->format, q->state.write_alpha, q->state.test_alpha);
        if (i % 8 == 7) Sleep(3); // the log is written by another thread
    }
    if (whole_only) return;
    for (u32 stop = 1; stop < 1200; ++stop) {
        u32 least = ~0u;
        for (int i = 0; i < 3; ++i) { drawn_before = tally.draws; const u32 t = play_tape(gpu_trial | stop << 16); if (t < least) least = t; }
        const u32 made = tally.draws - drawn_before;
        say("curve %u: %u us, %d more\n", made, least, (int)(least - before));
        const u32 before_was = before;
        before = least;
        while (at < taped && n < made) {
            const struct Op* op = (const struct Op*)(tape + at);
            at += op->size;
            if (op->idle) continue;
            if (op->kind == TARGET) { if (op->image.to) say("  into %u x %u\n", op->image.to->width, op->image.to->height); else say("  onto the screen\n"); }
            else if (op->kind == CLEAR_DEPTH) say("  depth wiped\n");
            else if (op->kind == COPY_SCREEN) { say("  screen copied\n"); ++n; }
            else if (op->kind == DRAW) {
                const struct State* s = &op->draw.state;
                const struct Mesh* m = &op->draw.mesh;
                say("  %u: %u x %u, %u corners, %u triangles, sent %u, mix %u depth %u bones %u cut %u light %u%s gen %u, by one colour %u\n", n, s->image ? s->image->width : 0, s->image ? s->image->height : 0, m->vertices,
                    m->count / 3, m->faces ? m->faces->sent : m->count, s->blend, s->depth, s->bones, s->cut, s->point, dark(&op->draw.constants) ? " dark" : "", s->generate, op->draw.constants.mode[0] == 0);
                const float (*k)[4] = op->draw.constants.clip, *t = op->draw.constants.tint;
                say("    colour %d %d %d %d thousandths", (int)(t[0] * 1000), (int)(t[1] * 1000), (int)(t[2] * 1000), (int)(t[3] * 1000));
                if (!s->bones) { // where on the screen
                    const struct Vertex* v = gpu_memory(m->block);
                    float l = 1e9f, r = -1e9f, t = 1e9f, b = -1e9f;
                    u32 behind = 0;
                    for (u32 i = 0; i < m->vertices; ++i) {
                        const float p[3] = {v[i].position[0], v[i].position[1], v[i].position[2]};
                        float o[4];
                        for (int c = 0; c < 4; ++c) o[c] = p[0] * k[0][c] + p[1] * k[1][c] + p[2] * k[2][c] + k[3][c];
                        if (o[3] <= 0) { ++behind; continue; }
                        const float x = o[0] / o[3], y = o[1] / o[3];
                        if (x < l) l = x;
                        if (x > r) r = x;
                        if (y < t) t = y;
                        if (y > b) b = y;
                    }
                    say(", %d,%d to %d,%d, %u behind", (int)l, (int)t, (int)r, (int)b, behind);
                } else for (int i = 0; i < s->bones; ++i) {
                    const float (*b)[4] = op->draw.constants.bones[i];
                    float o[4];
                    for (int c = 0; c < 4; ++c) o[c] = b[0][3] * k[0][c] + b[1][3] * k[1][c] + b[2][3] * k[2][c] + k[3][c];
                    say(", bone at %d,%d,%d on %d,%d", (int)b[0][3], (int)b[1][3], (int)b[2][3], (int)(o[0] / o[3]), (int)(o[1] / o[3]));
                }
                if ((int)(least - before_was) > 250 && !s->bones && m->vertices <= 64) { // a dear one with few corners: all there is to know
                    const struct Vertex* v = gpu_memory(m->block);
                    if (s->image) say("\n    picture %u at %p, %u x %u, format %u, levels %u, palette %u, wrap %u", n, gpu_memory(s->image->block), s->image->width, s->image->height, s->image->format, s->image->levels, s->image->palette, s->wrap);
                    for (u32 i = 0; i < m->vertices; ++i) {
                        const float p[3] = {v[i].position[0], v[i].position[1], v[i].position[2]};
                        float o[4];
                        for (int c = 0; c < 4; ++c) o[c] = p[0] * k[0][c] + p[1] * k[1][c] + p[2] * k[2][c] + k[3][c];
                        say("\n    corner %u %u: %d %d %d %d colour %d %d %d %d place %d %d", n, i, (int)(o[0] * 100), (int)(o[1] * 100), (int)(o[2] / 100), (int)(o[3] * 100), v[i].color[0], v[i].color[1], v[i].color[2], v[i].color[3], (int)(v[i].uv[0] * 10000), (int)(v[i].uv[1] * 10000));
                    }
                }
                say("\n");
                ++n;
            }
        }
        if (made < stop) break;
    }
}
static void drop_tape(void) {
    for (u32 at = 0; at < taped;) {
        const struct Op* op = (const struct Op*)(tape + at);
        at += op->size;
        if (op->kind == DRAW) gpu_let_go(op->draw.mesh.faces);
    }
    taped = 0;
}
static void check_picture(void) {
    if (!taping) return;
    taping = 0;
    static u32 rest_until; // times of the pictures just after a replay are of the replay
    if (gpu_curve && (gpu_times[last_shown % 256].chip < gpu_curve || (int)(frame - rest_until) < 0)) { // the last one known was light enough
        drop_tape();
        return;
    }
    const u32 draws = tally.draws, triangles = tally.triangles, drew_before = drawn_before;
    u32 idle = 0;
    for (u32 at = 0; at < taped;) { const struct Op* op = (const struct Op*)(tape + at); at += op->size; idle += op->idle == IDLE && op->kind == DRAW; }
    u32* first = (u32*)(tape + TAPE);
    const u32 plain = play_tape(0);
    memcpy(first, (const void*)pb_back_buffer(), width * height * 4);
    if (gpu_curve && plain + 1000 < gpu_curve) {
        rest_until = frame + 8;
        drop_tape();
        tally.draws = draws;
        tally.triangles = triangles;
        drawn_before = drew_before;
        return;
    }
    if (gpu_curve) { draw_curve(plain, gpu_curve & 1); gpu_curve = 0; play_tape(0); memcpy(first, (const void*)pb_back_buffer(), width * height * 4); }
    for (int k = -1; k < 4; ++k) {
        const u32 trial = k < 0 ? 0 : gpu_check[k];
        if (k >= 0 && !trial) break;
        const u32 took = play_tape(trial);
        const u32* now_there = (const u32*)pb_back_buffer();
        u32 differ = 0, most = 0, where = 0;
        for (u32 i = 0; i < width * height; ++i) {
            const u32 a = first[i], b = now_there[i];
            if (!((a ^ b) & 0xffffff)) continue;
            ++differ;
            for (int c = 0; c < 24; c += 8) {
                const int d = abs((int)(a >> c & 255) - (int)(b >> c & 255));
                if ((u32)d > most) { most = d; where = i; }
            }
        }
        say("check picture %u with %x: %u dots differ, most by %u at %u,%u; %u us, plain %u us, %u draws, %u left out\n", frame, trial, differ, most, where % width, where / width, took, plain, draws - drew_before, idle);
    }
    play_tape(gpu_trial); // what is shown is as it would have been
    drop_tape();
    tally.draws = draws;
    tally.triangles = triangles;
    drawn_before = drew_before;
}
volatile u32 gpu_flip; // values of gpu_trial to have on for four pictures and off for four, to time a way of drawing
void gpu_begin(const float color[4]) {
    if (gpu_flip) gpu_trial = frame & 4 ? gpu_flip : 0;
    frame_began = machine_ticks();
    if (frame_queued) {
        const u64 t = frame_began - frame_queued;
        spent.game += t;
        if (t > spent.game_worst) spent.game_worst = t;
        gpu_times[(frame + 1) % 256].game = (u32)t * 10 / 2949;
    }
    tally.behind += pb_busy() != 0;
    ++frame;
    wait_for_room();
    drawn_before = tally.draws;
    frame_began = machine_ticks();
    began_at[frame % 64] = KeQueryPerformanceCounter();
    release_waiting(frame % LAG);
    u32 argb = 0xff;
    for (int i = 0; i < 3; ++i) argb = argb << 8 | (u32)((color[i] < 0 ? 0 : color[i] > 1 ? 1 : color[i]) * 255 + .5f);
    start_drawing(argb);
    start_tape(argb);
    read_notes();
}
void gpu_end(void) {
    gpu_idle = 0;
    gpu_target(0);
    check_picture();
    const u32 to = record_picture(frame);
    if (to) copy_for_recording(to);
    hand_over();
    const u64 took = machine_ticks() - frame_began;
    tally.busy += took;
    static u32 draws, triangles;
    struct Times* now_took = &gpu_times[frame % 256];
    now_took->frame = frame;
    now_took->place = MmGetPhysicalAddress(pb_back_buffer());
    now_took->draw = (u32)took * 10 / 2949;
    now_took->draws = tally.draws - (tally.frames ? draws : 0);
    now_took->triangles = tally.triangles - (tally.frames ? triangles : 0);
    draws = tally.draws;
    triangles = tally.triangles;
    if (took > tally.worst) tally.worst = took;
    if (now_took->game + now_took->draw > tally.step_worst) tally.step_worst = now_took->game + now_took->draw;
    gpu_shown = MmGetPhysicalAddress(pb_back_buffer());
    const u64 before = machine_ticks();
    polled_at[frame % 64] = song_clock.at;
    song_clock.at = 0;
    while (ghx_queue(frame)) pb_wait_for_vbl();
    ended_at[frame % 64] = KeQueryPerformanceCounter();
    frame_queued = machine_ticks();
    spent.queue += frame_queued - before;
    watch_screen();
    tell_faults();
    if (gpu_hold == 1) {
        while (pb_busy()) {}
        gpu_hold = 2;
        for (int i = 0; gpu_hold == 2 && i < 500; ++i) Sleep(10);
        gpu_hold = 0;
    }
    if (late_at && frame == late_at + 6) {
        for (u32 i = late_at - 24; i <= frame - 3; ++i) {
            const struct Times* t = &gpu_times[i % 256];
            say("  round a late one: picture %u game %u wait %u draw %u draws %u chip %u; from the miss: begun %d, sent %d, finished %d, shown %d\n", i, t->game, t->wait, t->draw, t->draws, t->chip,
                (s32)((s64)(began_at[i % 64] - missed_at) * 8 / 27), (s32)((s64)(ended_at[i % 64] - missed_at) * 8 / 27),
                (s32)((s64)(done_at[i % 64] - missed_at) * 8 / 27), (s32)((s64)(shown_at[i % 64] - missed_at) * 8 / 27));
        }
        late_at = 0;
    }
    tidy();
    if (++tally.frames == 60) {
        say("picture %u: %u late of 60, drawing took %u us, worst %u us, %u draws, %u triangles, %u KB graphics memory (peak %u), chip behind %u, %u KB free; between pictures %u us, worst %u; waiting to show %u us, out of order %u; refreshes caught late %u, missed %u\n", frame, tally.late,
            (u32)(tally.busy / 60 * 1000 / 294912), (u32)(tally.worst * 1000 / 294912), tally.draws / 60, tally.triangles / 60, arena_used >> 10, arena_peak >> 10, tally.behind, memory_free(),
            (u32)(spent.game / 60 * 1000 / 294912), (u32)(spent.game_worst * 1000 / 294912), (u32)(spent.queue / 60 * 1000 / 294912), tally.disorder, ghx_rescue_count(), ghx_missed_count());
        if (tally.chips) say("chip %u us, worst %u; processor's worst picture %u us\n", tally.chip / tally.chips, tally.chip_worst, tally.step_worst);
        say("left out %u drawings a picture; crowd members %u, not needed %u, with shadow %u, cards %u\n", gpu_left_out / 60, gpu_crowd[0], gpu_crowd[1], gpu_crowd[2], gpu_crowd[3]);
        say("lists read where they are %u, copied %u\n", jumped / 60, copied / 60);
        jumped = copied = 0;
        memset(gpu_crowd, 0, sizeof gpu_crowd);
        gpu_left_out = 0;
        tally.chip = tally.chip_worst = tally.chips = tally.step_worst = 0;
        if (lag_count) say("pictures shown %u us after their place in the song\n", (u32)(picture_lag / lag_count * 1000 / 294912));
        picture_lag = lag_count = 0;
        memset(&spent, 0, sizeof spent);
        tally.behind = 0;
        tally.frames = tally.late = tally.draws = tally.triangles = 0;
        tally.busy = tally.worst = 0;
    }
}
extern void (*ghx_stuck)(void);
extern volatile uint32_t ghx_reader[4];
static void stuck(void) {
    say("its reader gave up %u times: state %x at %x, to come back to %x\n", ghx_reader[0], ghx_reader[1], ghx_reader[2], ghx_reader[3]);
    #define PFIFO(at) (*(volatile u32*)(0xfd003200 + (at)))
    const u32 get = PFIFO(0x44), back = PFIFO(0x4c);
    say("chip reads at %x, told to %x, comes back to %x, state %x, error state %x, busy %x; its memory %x to %x\n", get, PFIFO(0x40), back, PFIFO(0x28), PFIFO(0x20), *(volatile u32*)0xfd400700, arena_physical, arena_physical + arena_size);
    for (int k = 0; k < 2; ++k) {
        const u32 at = (k ? back : get) & 0x3fffffc;
        if (at > 64) for (int i = -8; i < 8; ++i) say("  %x: %08x\n", at + i * 4, *(volatile u32*)(0x80000000 | (at + i * 4)));
    }
    fail("the graphics chip stopped");
}
extern void pb_assign_tile(int index, DWORD at, DWORD size, DWORD pitch, DWORD tag, DWORD offset, DWORD flags);
void gpu_start(void) {
    pb_set_color_format(NV097_SET_SURFACE_FORMAT_COLOR_LE_A8R8G8B8, 0);
    pb_size(1 << 20);
    const int failed = pb_init();
    if (failed) fail("the graphics chip did not start (%d)", failed);
    width = pb_back_buffer_width();
    height = pb_back_buffer_height();
    const u32 most = width * height * 4 + 0x3fff & ~0x3fffu;
    void* const sheet_at = MmAllocateContiguousMemoryEx(most, 0, 0x3ffffff, 0x4000, PAGE_READWRITE | PAGE_WRITECOMBINE);
    if (!sheet_at) fail("no memory to draw in");
    sheet = MmGetPhysicalAddress(sheet_at);
    pb_assign_tile(3, sheet, most, width * 4, 0, 0, 1); // 1: in blocks
    MM_STATISTICS m = {.Length = sizeof m};
    MmQueryStatistics(&m);
    arena_size = m.AvailablePages * 4096 - machine_memory_wanted() - record_memory_wanted() - SPARE_MEMORY;
    for (;; arena_size -= 256 << 10) {
        if ((s32)arena_size < 4 << 20) fail("no room for graphics memory");
        arena = MmAllocateContiguousMemoryEx(arena_size, 0, 0x3ffffff, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE);
        if (arena) break;
    }
    arena_physical = MmGetPhysicalAddress(arena);
    allow(ARENA_DMA, arena_physical, arena_size);
    struct Block* all = new_block();
    all->size = arena_size;
    put_free(all);
    allow(SHEET_DMA, sheet, width * height * 4);
    say("graphics: %u x %u, %u KB for textures and models\n", width, height, arena_size >> 10);
    ghx_stuck = stuck;
    GhxBuffers unused;
    ghx_begin_scanout(&unused);
    pb_show_front_screen();
}
