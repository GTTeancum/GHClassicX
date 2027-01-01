// The pictures of a film: MPEG-2 video (ISO/IEC 13818-2), main profile, whole pictures only.
#include "film.h"
#include <xmmintrin.h>
#define memcpy(to, from, n) __builtin_memcpy(to, from, n)
#define memset(to, v, n) __builtin_memset(to, v, n)
void* (memmove)(void*, const void*, __SIZE_TYPE__);

enum { I = 1, P, B };
enum { SLACK = 64 }; // after the stream: what reads ahead finds nothing there
struct Film {
    float block[64] __attribute__((aligned(16)));
    float scale[64];
    u8 intra[64], inter[64]; // by place, not by order
    int wide, tall, across, down; // in dots, and in blocks of 16
    int rate_up, rate_down;
    u8* pictures; u32 pictures_size;
    struct FilmFrame frames[FILM_FRAMES];
    int count;
    struct FilmFrame *now, *before, *after; // being made; the two it may take from
    struct FilmFrame* queue[FILM_FRAMES];
    int queued;
    u32 numbers;
    int after_waits; // it is not given out yet
    // the picture's heading
    int type, reach[2][2], dc_bits, frame_only, conceal, steep, table_b, alternate, repeat, progressive, top_first, structure;
    int broad;
    int skipping; // pictures that take from one that is not there
    int hurry;
    u32 left_out, owed; // owed: the fields of those left out, which the next takes over
    int ended;
    const char* trouble;
    u32 from, to;
    u8 stream[FILM_STREAM + SLACK];
};
u32 film_size(void) { return sizeof(struct Film); }
u32 film_frame_size(int w, int h) { return (u32)(w * h * 3 / 2); }

// --- Tables of the standard ---
static const u8 zigzag[64] = {0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
static const u8 alternate[64] = {0, 8, 16, 24, 1, 9, 2, 10, 17, 25, 32, 40, 48, 56, 57, 49, 41, 33, 26, 18, 3, 11, 4, 12, 19, 27, 34, 42, 50, 58, 35, 43,
    51, 59, 20, 28, 5, 13, 6, 14, 21, 29, 36, 44, 52, 60, 37, 45, 53, 61, 22, 30, 7, 15, 23, 31, 38, 46, 54, 62, 39, 47, 55, 63};
static const u8 usual_intra[64] = {8, 16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
    22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};
static const u8 steep_scale[32] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 44, 48, 52, 56, 64, 72, 80, 88, 96, 104, 112};
// How many levels each run has, and the codes in that order: {code, bits}, the sign not counted.
static const u8 levels_of[32] = {40, 18, 5, 4, 3, 3, 3, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1};
enum { CODES = 111 };
static const u8 codes_a[CODES + 2][2] = { // table B.14; then the escape and the end
    {3, 2}, {4, 4}, {5, 5}, {6, 7}, {38, 8}, {33, 8}, {10, 10}, {29, 12}, {24, 12}, {19, 12}, {16, 12}, {26, 13}, {25, 13}, {24, 13}, {23, 13}, {31, 14},
    {30, 14}, {29, 14}, {28, 14}, {27, 14}, {26, 14}, {25, 14}, {24, 14}, {23, 14}, {22, 14}, {21, 14}, {20, 14}, {19, 14}, {18, 14}, {17, 14}, {16, 14}, {24, 15},
    {23, 15}, {22, 15}, {21, 15}, {20, 15}, {19, 15}, {18, 15}, {17, 15}, {16, 15},
    {3, 3}, {6, 6}, {37, 8}, {12, 10}, {27, 12}, {22, 13}, {21, 13}, {31, 15}, {30, 15}, {29, 15}, {28, 15}, {27, 15}, {26, 15}, {25, 15}, {19, 16}, {18, 16}, {17, 16}, {16, 16},
    {5, 4}, {4, 7}, {11, 10}, {20, 12}, {20, 13}, {7, 5}, {36, 8}, {28, 12}, {19, 13}, {6, 5}, {15, 10}, {18, 12}, {7, 6}, {9, 10}, {18, 13}, {5, 6}, {30, 12}, {20, 16},
    {4, 6}, {21, 12}, {7, 7}, {17, 12}, {5, 7}, {17, 13}, {39, 8}, {16, 13}, {35, 8}, {26, 16}, {34, 8}, {25, 16}, {32, 8}, {24, 16}, {14, 10}, {23, 16}, {13, 10}, {22, 16}, {8, 10}, {21, 16},
    {31, 12}, {26, 12}, {25, 12}, {23, 12}, {22, 12}, {31, 13}, {30, 13}, {29, 13}, {28, 13}, {27, 13}, {31, 16}, {30, 16}, {29, 16}, {28, 16}, {27, 16}, {1, 6}, {2, 2}};
static const u8 codes_b[CODES + 2][2] = { // table B.15
    {2, 2}, {6, 3}, {7, 4}, {28, 5}, {29, 5}, {5, 6}, {4, 6}, {123, 7}, {124, 7}, {35, 8}, {34, 8}, {250, 8}, {251, 8}, {254, 8}, {255, 8}, {31, 14},
    {30, 14}, {29, 14}, {28, 14}, {27, 14}, {26, 14}, {25, 14}, {24, 14}, {23, 14}, {22, 14}, {21, 14}, {20, 14}, {19, 14}, {18, 14}, {17, 14}, {16, 14}, {24, 15},
    {23, 15}, {22, 15}, {21, 15}, {20, 15}, {19, 15}, {18, 15}, {17, 15}, {16, 15},
    {2, 3}, {6, 5}, {121, 7}, {39, 8}, {32, 8}, {22, 13}, {21, 13}, {31, 15}, {30, 15}, {29, 15}, {28, 15}, {27, 15}, {26, 15}, {25, 15}, {19, 16}, {18, 16}, {17, 16}, {16, 16},
    {5, 5}, {7, 7}, {252, 8}, {12, 10}, {20, 13}, {7, 5}, {38, 8}, {28, 12}, {19, 13}, {6, 6}, {253, 8}, {18, 12}, {7, 6}, {4, 9}, {18, 13}, {6, 7}, {30, 12}, {20, 16},
    {4, 7}, {21, 12}, {5, 7}, {17, 12}, {120, 7}, {17, 13}, {122, 7}, {16, 13}, {33, 8}, {26, 16}, {37, 8}, {25, 16}, {36, 8}, {24, 16}, {5, 9}, {23, 16}, {7, 9}, {22, 16}, {13, 10}, {21, 16},
    {31, 12}, {26, 12}, {25, 12}, {23, 12}, {22, 12}, {31, 13}, {30, 13}, {29, 13}, {28, 13}, {27, 13}, {31, 16}, {30, 16}, {29, 16}, {28, 16}, {27, 16}, {1, 6}, {6, 4}};
static const u8 steps[35][2] = { // how many blocks further: 1 to 33, the escape, stuffing
    {1, 1}, {3, 3}, {2, 3}, {3, 4}, {2, 4}, {3, 5}, {2, 5}, {7, 7}, {6, 7}, {11, 8}, {10, 8}, {9, 8}, {8, 8}, {7, 8}, {6, 8}, {23, 10}, {22, 10}, {21, 10}, {20, 10},
    {19, 10}, {18, 10}, {35, 11}, {34, 11}, {33, 11}, {32, 11}, {31, 11}, {30, 11}, {29, 11}, {28, 11}, {27, 11}, {26, 11}, {25, 11}, {24, 11}, {8, 11}, {15, 11}};
static const u8 patterns[64][2] = {{1, 9}, {11, 5}, {9, 5}, {13, 6}, {13, 4}, {23, 7}, {19, 7}, {31, 8}, {12, 4}, {22, 7}, {18, 7}, {30, 8}, {19, 5}, {27, 8}, {23, 8}, {19, 8},
    {11, 4}, {21, 7}, {17, 7}, {29, 8}, {17, 5}, {25, 8}, {21, 8}, {17, 8}, {15, 6}, {15, 8}, {13, 8}, {3, 9}, {15, 5}, {11, 8}, {7, 8}, {7, 9},
    {10, 4}, {20, 7}, {16, 7}, {28, 8}, {14, 6}, {14, 8}, {12, 8}, {2, 9}, {16, 5}, {24, 8}, {20, 8}, {16, 8}, {14, 5}, {10, 8}, {6, 8}, {6, 9},
    {18, 5}, {26, 8}, {22, 8}, {18, 8}, {13, 5}, {9, 8}, {5, 8}, {5, 9}, {12, 5}, {8, 8}, {4, 8}, {4, 9}, {7, 3}, {10, 5}, {8, 5}, {12, 6}};
static const u8 motions[17][2] = {{1, 1}, {1, 2}, {1, 3}, {1, 4}, {3, 6}, {5, 7}, {4, 7}, {3, 7}, {11, 9}, {10, 9}, {9, 9}, {17, 10}, {16, 10}, {15, 10}, {14, 10}, {13, 10}, {12, 10}};
static const u16 dc_light[12][2] = {{4, 3}, {0, 2}, {1, 2}, {5, 3}, {6, 3}, {14, 4}, {30, 5}, {62, 6}, {126, 7}, {254, 8}, {510, 9}, {511, 9}};
static const u16 dc_colour[12][2] = {{0, 2}, {1, 2}, {2, 2}, {6, 3}, {14, 4}, {30, 5}, {62, 6}, {126, 7}, {254, 8}, {510, 9}, {1022, 10}, {1023, 10}};
enum { QUANT = 1, AHEAD = 2, BACK = 4, CODED = 8, INTRA = 16 };
static const struct { u8 code, bits, what; } kinds[4][11] = {{{0}},
    {{1, 1, INTRA}, {1, 2, INTRA | QUANT}},
    {{1, 1, AHEAD | CODED}, {1, 2, CODED}, {1, 3, AHEAD}, {3, 5, INTRA}, {2, 5, AHEAD | CODED | QUANT}, {1, 5, CODED | QUANT}, {1, 6, INTRA | QUANT}},
    {{2, 2, AHEAD | BACK}, {3, 2, AHEAD | BACK | CODED}, {2, 3, BACK}, {3, 3, BACK | CODED}, {2, 4, AHEAD}, {3, 4, AHEAD | CODED}, {3, 5, INTRA},
     {2, 5, AHEAD | BACK | CODED | QUANT}, {3, 6, AHEAD | CODED | QUANT}, {2, 6, BACK | CODED | QUANT}, {1, 6, INTRA | QUANT}}};

// The same to look up by the next bits. No bits: no such code.
enum { ESCAPE = 64, END = 65 };
struct Level { u8 run, bits; u8 level, spare; };
struct Code { u8 what, bits; };
static struct Level near_[2][512], far_[2][1024]; // by 9 bits, and by 16 where the first 6 are 0
static struct Code step_[2048], pattern_[512], motion_[1024], light_[512], colour_[1024], kind_[4][64];
static void put(struct Code* table, int width, int code, int bits, int what) {
    for (int i = code << (width - bits); i < (code + 1) << (width - bits); ++i) table[i] = (struct Code){(u8)what, (u8)bits};
}
static void put_level(int t, const u8 c[2], int run, int level) {
    const struct Level v = {(u8)run, c[1], (u8)level};
    if (c[1] <= 9) for (int i = c[0] << (9 - c[1]); i < (c[0] + 1) << (9 - c[1]); ++i) near_[t][i] = v;
    for (int i = c[0] << (16 - c[1]); i < (c[0] + 1) << (16 - c[1]) && i < 1024; ++i) far_[t][i] = v;
}
static void tables(void) {
    static int made;
    if (made) return;
    for (int t = 0; t < 2; ++t) {
        const u8 (*c)[2] = t ? codes_b : codes_a;
        for (int run = 0; run < 32; ++run) for (int level = 1; level <= levels_of[run]; ++level) put_level(t, *c++, run, level);
        put_level(t, *c++, ESCAPE, 0);
        put_level(t, *c, END, 0);
    }
    for (int i = 0; i < 35; ++i) put(step_, 11, steps[i][0], steps[i][1], i + 1);
    for (int i = 0; i < 64; ++i) put(pattern_, 9, patterns[i][0], patterns[i][1], i);
    for (int i = 0; i < 17; ++i) put(motion_, 10, motions[i][0], motions[i][1], i);
    for (int i = 0; i < 12; ++i) put(light_, 9, dc_light[i][0], dc_light[i][1], i), put(colour_, 10, dc_colour[i][0], dc_colour[i][1], i);
    for (int t = 1; t < 4; ++t) for (int i = 0; i < 11; ++i) if (kinds[t][i].bits) put(kind_[t], 6, kinds[t][i].code, kinds[t][i].bits, kinds[t][i].what);
    made = 1;
}

// --- Bits ---
struct Bits { const u8* data; u32 at, end; int bad; }; // in bits; what is past the end is read as far as the slack goes
static inline u32 look(const struct Bits* b) { // 25 of them at the top
    u32 v;
    memcpy(&v, b->data + (b->at >> 3), 4);
    return __builtin_bswap32(v) << (b->at & 7);
}
static inline u32 take(struct Bits* b, int n) { const u32 v = look(b) >> (32 - n); b->at += n; return v; } // 1 to 25
static inline int code(struct Bits* b, const struct Code* table, int width) {
    const struct Code c = table[look(b) >> (32 - width)];
    b->bad |= !c.bits;
    b->at += c.bits;
    return c.what;
}

// --- From frequencies to dots: Arai, Agui and Nakajima's, four at a time, its scales already in the block ---
static inline __attribute__((always_inline)) void turn(__m128* v, const __m128* in) { // every second of in
    const __m128 root = _mm_set1_ps(1.414213562f);
    const __m128 a = _mm_add_ps(in[0], in[8]), b = _mm_sub_ps(in[0], in[8]), c = _mm_add_ps(in[4], in[12]), d = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(in[4], in[12]), root), c);
    const __m128 e0 = _mm_add_ps(a, c), e3 = _mm_sub_ps(a, c), e1 = _mm_add_ps(b, d), e2 = _mm_sub_ps(b, d);
    const __m128 z13 = _mm_add_ps(in[10], in[6]), z10 = _mm_sub_ps(in[10], in[6]), z11 = _mm_add_ps(in[2], in[14]), z12 = _mm_sub_ps(in[2], in[14]);
    const __m128 o7 = _mm_add_ps(z11, z13), z5 = _mm_mul_ps(_mm_add_ps(z10, z12), _mm_set1_ps(1.847759065f));
    const __m128 o6 = _mm_sub_ps(_mm_sub_ps(z5, _mm_mul_ps(z10, _mm_set1_ps(2.613125930f))), o7);
    const __m128 o5 = _mm_sub_ps(_mm_mul_ps(_mm_sub_ps(z11, z13), root), o6);
    const __m128 o4 = _mm_add_ps(_mm_sub_ps(_mm_mul_ps(z12, _mm_set1_ps(1.082392200f)), z5), o5);
    v[0] = _mm_add_ps(e0, o7); v[7] = _mm_sub_ps(e0, o7);
    v[1] = _mm_add_ps(e1, o6); v[6] = _mm_sub_ps(e1, o6);
    v[2] = _mm_add_ps(e2, o5); v[5] = _mm_sub_ps(e2, o5);
    v[4] = _mm_add_ps(e3, o4); v[3] = _mm_sub_ps(e3, o4);
}
// One row of eight: rounded, added to what is there or not, kept within a byte.
#define ROUNDED "cvtps2pi (%0), %%mm0\n cvtps2pi 8(%0), %%mm1\n cvtps2pi 16(%0), %%mm2\n cvtps2pi 24(%0), %%mm3\n packssdw %%mm1, %%mm0\n packssdw %%mm3, %%mm2\n"
#define MMX_USED "memory", "mm0", "mm1", "mm2", "mm3", "mm4", "mm5", "mm6", "mm7"
static void transform(struct Film* f, u8* to, int stride, int add, int lower) { // the block lies on its side; lower: some of it is in the lower half
    __m128 *const in = (__m128*)f->block, half[2][8], out[16];
    turn(half[0], in);
    if (lower) turn(half[1], in + 1); else for (int i = 0; i < 8; ++i) half[1][i] = _mm_setzero_ps();
    for (int k = 0; k < 2; ++k) for (int j = 0; j < 2; ++j) {
        __m128 a = half[k][j * 4], b = half[k][j * 4 + 1], c = half[k][j * 4 + 2], d = half[k][j * 4 + 3];
        _MM_TRANSPOSE4_PS(a, b, c, d);
        in[k * 8 + j] = a; in[k * 8 + 2 + j] = b; in[k * 8 + 4 + j] = c; in[k * 8 + 6 + j] = d;
    }
    for (int j = 0; j < 2; ++j) {
        turn(half[0], in + j);
        for (int i = 0; i < 8; ++i) out[i * 2 + j] = half[0][i];
    }
    memset(in, 0, sizeof f->block);
    const float* row = (const float*)out;
    if (add) for (int i = 0; i < 8; ++i, row += 8, to += stride)
        __asm__ volatile(ROUNDED "pxor %%mm6, %%mm6\n movq (%1), %%mm4\n movq %%mm4, %%mm5\n punpcklbw %%mm6, %%mm4\n punpckhbw %%mm6, %%mm5\n paddsw %%mm4, %%mm0\n paddsw %%mm5, %%mm2\n"
                         "packuswb %%mm2, %%mm0\n movq %%mm0, (%1)" : : "r"(row), "r"(to) : MMX_USED);
    else for (int i = 0; i < 8; ++i, row += 8, to += stride)
        __asm__ volatile(ROUNDED "packuswb %%mm2, %%mm0\n movq %%mm0, (%1)" : : "r"(row), "r"(to) : MMX_USED);
}
static void flat(u8* to, int stride, int value, int add) { // a block of one value
    if (!add) { memset(&value, value < 0 ? 0 : value > 255 ? 255 : value, 4); for (int i = 0; i < 8; ++i, to += stride) memcpy(to, &value, 4), memcpy(to + 4, &value, 4); return; }
    if (!value) return;
    u32 v = (u32)(value < 0 ? value < -255 ? 255 : -value : value > 255 ? 255 : value) * 0x01010101u;
    __asm__ volatile("movd %0, %%mm7\n punpckldq %%mm7, %%mm7" : : "m"(v) : "mm7");
    if (value < 0) for (int i = 0; i < 8; ++i, to += stride) __asm__ volatile("movq (%0), %%mm0\n psubusb %%mm7, %%mm0\n movq %%mm0, (%0)" : : "r"(to) : "memory", "mm0");
    else for (int i = 0; i < 8; ++i, to += stride) __asm__ volatile("movq (%0), %%mm0\n paddusb %%mm7, %%mm0\n movq %%mm0, (%0)" : : "r"(to) : "memory", "mm0");
}

// --- Taking from other pictures ---
// The console waits long for what is not in its cache, and can wait for four such at once: what comes next is asked for early.
#define SOON(at) __asm__ volatile("prefetcht0 (%0)" : : "r"(at))
// Eight dots at a time. Of four the processor makes the middle of two middles, which is 1 too much where both were rounded up.
static const u8 ones[8] __attribute__((aligned(8))) = {1, 1, 1, 1, 1, 1, 1, 1};
#define ROWS(make, mix) for (const u8 *s = from + x, *below = s + stride, *const end = s + h * stride; s != end; s += stride, below += stride, d += stride) \
    __asm__ volatile(make mix "movq %%mm0, (%2)" : : "r"(s), "r"(below), "r"(d), "m"(*(const u64*)ones) : MMX_USED)
#define WAYS(make) if (mix) ROWS(make, "pavgb (%2), %%mm0\n"); else ROWS(make, "")
static void copy(u8* to, const u8* from, int stride, int w, int h, int between, int mix) { // between: 1 two beside each other, 2 two below
    for (int x = 0; x < w; x += 8) {
        u8* d = to + x;
        switch (between) {
        case 0: WAYS("movq (%0), %%mm0\n"); break;
        case 1: WAYS("movq (%0), %%mm0\n pavgb 1(%0), %%mm0\n"); break;
        case 2: WAYS("movq (%0), %%mm0\n pavgb (%1), %%mm0\n"); break;
        default: WAYS("movq (%0), %%mm0\n movq 1(%0), %%mm1\n movq (%1), %%mm2\n movq 1(%1), %%mm3\n movq %%mm0, %%mm4\n movq %%mm2, %%mm5\n pxor %%mm1, %%mm4\n pxor %%mm3, %%mm5\n pavgb %%mm1, %%mm0\n"
                      "pavgb %%mm3, %%mm2\n por %%mm5, %%mm4\n movq %%mm0, %%mm6\n pxor %%mm2, %%mm6\n pavgb %%mm2, %%mm0\n pand %%mm6, %%mm4\n pand %3, %%mm4\n psubb %%mm4, %%mm0\n");
        }
    }
}
static void part(u8* to, const u8* from, int stride, int wide, int tall, int x, int y, int w, int h, int mx, int my, int mix) { // in halves of a dot
    int sx = x * 2 + mx, sy = y * 2 + my;
    const int most_x = (wide - w) * 2, most_y = (tall - h) * 2; // a film that points outside gets the edge
    sx = sx < 0 ? 0 : sx > most_x ? most_x : sx;
    sy = sy < 0 ? 0 : sy > most_y ? most_y : sy;
    from += (sy >> 1) * stride + (sx >> 1);
    const u8* s = from;
    for (int i = h + (sy & 1); i; --i, s += stride) { SOON(s); SOON(s + w); SOON(s + w * 3); } // and what the block beside it will likely take
    to += y * stride + x;
    if (!mix) { s = to + w * 2; for (int i = h; i; --i, s += stride) SOON(s); }
    copy(to, from, stride, w, h, (sx & 1) | (sy & 1) << 1, mix);
}
// field: -1 the whole; else which lines of the one being made, from which lines of the other.
static void predict(const struct Film* f, const struct FilmFrame* from, int column, int row, int to_field, int of_field, const int v[2], int mix) {
    const int whole = to_field < 0, many = whole ? 1 : 2, W = f->wide, H = f->tall / many, x = column * 16, y = row * 16 / many;
    const int a = whole ? 0 : to_field, b = whole ? 0 : of_field;
    const struct FilmFrame* const to = f->now;
    part(to->y + a * W, from->y + b * W, W * many, W, H, x, y, 16, 16 / many, v[0], v[1], mix);
    const int cx = v[0] / 2, cy = v[1] / 2, w = W / 2;
    part(to->cb + a * w, from->cb + b * w, w * many, w, H / 2, x / 2, y / 2, 8, 8 / many, cx, cy, mix);
    part(to->cr + a * w, from->cr + b * w, w * many, w, H / 2, x / 2, y / 2, 8, 8 / many, cx, cy, mix);
}

// --- A slice: a row of blocks of 16 ---
struct Slice { struct Bits b; int dc[3], scale; int at[2][2][2]; }; // at: [first or second][from before or after][across, down]
static int moved(struct Slice* s, int from, int reach) {
    const int c = code(&s->b, motion_, 10);
    if (!c) return from;
    const int down = (int)take(&s->b, 1), r = reach - 1, range = 16 << r;
    int by = c;
    if (r) by = ((c - 1) << r) + (int)take(&s->b, r) + 1;
    from += down ? -by : by;
    return from < -range ? from + 2 * range : from >= range ? from - 2 * range : from;
}
static int coded(struct Film* f, struct Slice* s, int intra, int which, int* value) { // 0 nothing but the value, 1 upper half, 2 lower as well, -1 broken
    struct Bits b = s->b;
    const u8 *const scan = f->alternate ? alternate : zigzag, *const weigh = intra ? f->intra : f->inter;
    const int t = intra && f->table_b, scale = s->scale;
    int n = 0, lower = 0, sum = 0, first = 0, others = 0;
    if (intra) {
        const int k = which < 4 ? 0 : which - 3, size = code(&b, k ? colour_ : light_, k ? 10 : 9);
        if (size) {
            int d = (int)take(&b, size);
            if (!(d >> (size - 1))) d -= (1 << size) - 1;
            s->dc[k] += d;
        }
        first = s->dc[k] << (3 - f->dc_bits);
        first = first < -2048 ? -2048 : first > 2047 ? 2047 : first;
        sum = first;
        n = 1;
    }
    for (;; ++n) {
        const u32 v = look(&b);
        int run, level, minus;
        if (!n && v >> 31) { run = 0; level = 1; minus = v >> 30 & 1; b.at += 2; } // the first of all cannot be the end
        else {
            const struct Level l = v >> 26 ? near_[t][v >> 23] : far_[t][v >> 16];
            if (!l.bits) goto broken;
            b.at += l.bits;
            if (l.run == END) break;
            if (l.run == ESCAPE) {
                run = v >> 20 & 63;
                level = (s32)(v << 12) >> 20;
                b.at += 18;
                minus = level < 0;
                if (minus) level = -level;
            } else { run = l.run; level = l.level; minus = (int)take(&b, 1); }
        }
        n += run;
        if (n > 63) goto broken;
        const int p = scan[n];
        level = intra ? level * weigh[p] * scale >> 4 : (2 * level + 1) * weigh[p] * scale >> 5;
        if (level > 2047) level = 2047 + minus;
        sum += level;
        if (minus) level = -level;
        if (!p && !intra) { first = level; continue; }
        if (!level) continue;
        others = 1;
        lower |= p & 32;
        f->block[(p & 7) << 3 | p >> 3] = (float)level * f->scale[p];
    }
    s->b = b;
    *value = first;
    if (!(sum & 1)) { // the standard evens out what machines differ in: the last one changes by 1
        if (!others && (first & 7) != 4) return 0; // too little to show
        float* const last = &f->block[63];
        const int v = *last ? (int)(*last / f->scale[63] + (*last < 0 ? -.5f : .5f)) : 0;
        *last = (float)(v & 1 ? v - 1 : v + 1) * f->scale[63];
        others = lower = 1;
    }
    if (!others) return 0;
    f->block[0] = (float)first * f->scale[0];
    return lower ? 2 : 1;
broken:
    memset(f->block, 0, sizeof f->block);
    return -1;
}
static void none_moved(struct Slice* s) { memset(s->at, 0, sizeof s->at); }
static void fresh(const struct Film* f, struct Slice* s) { s->dc[0] = s->dc[1] = s->dc[2] = 1 << (7 + f->dc_bits); }
static int slice(struct Film* f, int row, const u8* data, u32 size) { // whether it is good
    struct Slice s = {.b = {data, 0, size * 8}};
    static const int still[2] = {0, 0};
    if (row >= f->down) return 0;
    fresh(f, &s);
#define SCALE() do { const int q = (int)take(&s.b, 5); s.scale = f->steep ? steep_scale[q] : q * 2; } while (0)
    SCALE();
    if (look(&s.b) >> 31) { s.b.at += 9; while (look(&s.b) >> 31 && s.b.at < s.b.end) s.b.at += 9; }
    ++s.b.at;
    int column = -1, what = 0;
    for (int begun = 0; s.b.at < s.b.end; begun = 1) {
        int step = 0, c;
        while ((c = code(&s.b, step_, 11)) >= 34 && !s.b.bad && s.b.at < s.b.end) if (c == 34) step += 33;
        if (s.b.bad) { if (!(look(&s.b) >> 9)) break; return 0; } // zeros: the next heading
        step += c;
        if (!begun) column += step;
        else for (; step > 0; --step) {
            if (++column >= f->across) return 0;
            if (step == 1) break;
            fresh(f, &s); // one left out is as it was, or as the one beside it
            if (f->type == I) return 0;
            if (f->type == P) { none_moved(&s); predict(f, f->before, column, row, -1, -1, still, 0); }
            else {
                if (what & INTRA) return 0;
                if (what & AHEAD) predict(f, f->before, column, row, -1, -1, s.at[0][0], 0);
                if (what & BACK) predict(f, f->after, column, row, -1, -1, s.at[0][1], what & AHEAD);
            }
        }
        if (column >= f->across) return 0;
        what = code(&s.b, kind_[f->type], 6);
        if (s.b.bad) return 0;
        int by_fields = 0, crossed = 0;
        if (what & (AHEAD | BACK) && !f->frame_only) {
            const u32 how = take(&s.b, 2);
            if (how != 1 && how != 2) { f->trouble = "a way of moving nobody uses"; return 0; }
            by_fields = how == 1;
        }
        if (what & (INTRA | CODED) && !f->frame_only) crossed = (int)take(&s.b, 1);
        if (what & QUANT) SCALE();
        int of[2][2] = {{0}};
        for (int k = 0; k < 2; ++k) if (what & (k ? BACK : AHEAD) || (!k && what & INTRA && f->conceal)) {
            if (by_fields) for (int i = 0; i < 2; ++i) {
                of[i][k] = (int)take(&s.b, 1);
                s.at[i][k][0] = moved(&s, s.at[i][k][0], f->reach[k][0]);
                s.at[i][k][1] = moved(&s, s.at[i][k][1] >> 1, f->reach[k][1]) * 2;
            } else {
                s.at[0][k][0] = moved(&s, s.at[0][k][0], f->reach[k][0]);
                s.at[0][k][1] = moved(&s, s.at[0][k][1], f->reach[k][1]);
                memcpy(s.at[1][k], s.at[0][k], sizeof s.at[0][k]);
            }
        }
        if (what & INTRA) { if (f->conceal) ++s.b.at; else none_moved(&s); }
        else {
            fresh(f, &s);
            if (!(what & (AHEAD | BACK))) { // only in one that takes from before
                none_moved(&s);
                predict(f, f->before, column, row, -1, -1, still, 0);
            }
            for (int k = 0; k < 2; ++k) if (what & (k ? BACK : AHEAD)) {
                const struct FilmFrame* const from = k ? f->after : f->before;
                const int mix = k && what & AHEAD;
                if (!by_fields) predict(f, from, column, row, -1, -1, s.at[0][k], mix);
                else for (int i = 0; i < 2; ++i) predict(f, from, column, row, i, of[i][k], (const int[2]){s.at[i][k][0], s.at[i][k][1] >> 1}, mix);
            }
        }
        const int pattern = what & INTRA ? 63 : what & CODED ? code(&s.b, pattern_, 9) : 0;
        if (s.b.bad) return 0;
        for (int i = 0; i < 6; ++i) if (pattern & 32 >> i) {
            u8* to;
            int stride, value;
            if (i < 4) {
                stride = crossed ? f->wide * 2 : f->wide;
                to = f->now->y + (row * 16 + (i >> 1) * (crossed ? 1 : 8)) * f->wide + column * 16 + (i & 1) * 8;
            } else {
                stride = f->wide / 2;
                to = (i == 4 ? f->now->cb : f->now->cr) + row * 8 * stride + column * 8;
            }
            const int how = coded(f, &s, what & INTRA, i, &value);
            if (how < 0) return 0;
            if (how) transform(f, to, stride, !(what & INTRA), how == 2);
            else flat(to, stride, (value + 4) >> 3, !(what & INTRA));
        }
    }
    return 1;
}

// --- Headings ---
static void weights(struct Bits* b, u8* to) { for (int i = 0; i < 64; ++i) to[zigzag[i]] = (u8)take(b, 8); }
static int fail_(struct Film* f, const char* why) { f->trouble = why; return FILM_BROKEN; }
static int sequence(struct Film* f, struct Bits* b) {
    static const u16 rates[9][2] = {{0}, {24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}};
    const int w = (int)take(b, 12), h = (int)take(b, 12), both = (int)take(b, 8), rate = both & 15;
    f->broad = both >> 4 == 3;
    b->at += 30;
    if (take(b, 1)) weights(b, f->intra); else memcpy(f->intra, usual_intra, 64);
    if (take(b, 1)) weights(b, f->inter); else memset(f->inter, 16, 64);
    if (rate < 1 || rate > 8) return fail_(f, "a rate of pictures there is not");
    f->rate_up = rates[rate][0];
    f->rate_down = rates[rate][1];
    if (f->wide) return w == f->wide && h <= f->tall && h > f->tall - 32 ? FILM_BUSY : fail_(f, "its size changes");
    if (w < 64 || h < 64 || w > FILM_WIDE || h > FILM_TALL || w & 15 || h & 15) return fail_(f, "its pictures are of a size that cannot be shown");
    f->wide = w; f->tall = h; f->across = w / 16; f->down = h / 16;
    const u32 dots = (u32)(w * h), one = film_frame_size(w, h);
    f->count = (int)(f->pictures_size / one);
    if (f->count > FILM_FRAMES) f->count = FILM_FRAMES;
    if (f->count < 4) return fail_(f, "no memory for its pictures");
    for (int i = 0; i < f->count; ++i) { u8* const at = f->pictures + (u32)i * one; f->frames[i] = (struct FilmFrame){at, at + dots, at + dots + dots / 4}; }
    return FILM_BUSY;
}
static int extension(struct Film* f, struct Bits* b) {
    switch (take(b, 4)) {
    case 1: b->at += 9; if (take(b, 2) != 1) return fail_(f, "its colours are finer than the PS2's"); break;
    case 3: if (take(b, 1)) weights(b, f->intra); if (take(b, 1)) weights(b, f->inter); break;
    case 8:
        for (int k = 0; k < 2; ++k) for (int i = 0; i < 2; ++i) f->reach[k][i] = (int)take(b, 4);
        f->dc_bits = (int)take(b, 2);
        f->structure = (int)take(b, 2);
        f->top_first = (int)take(b, 1);
        f->frame_only = (int)take(b, 1);
        f->conceal = (int)take(b, 1);
        f->steep = (int)take(b, 1);
        f->table_b = (int)take(b, 1);
        f->alternate = (int)take(b, 1);
        f->repeat = (int)take(b, 1);
        b->at += 1;
        f->progressive = (int)take(b, 1);
        if (f->structure != 3) return fail_(f, "it is made of half pictures");
        for (int k = 0; k < (f->type == I && !f->conceal ? 0 : f->type == B ? 2 : 1); ++k) for (int i = 0; i < 2; ++i) if (f->reach[k][i] < 1 || f->reach[k][i] > 9) return fail_(f, "it moves too far");
        break;
    }
    return FILM_BUSY;
}
static void give_out(struct Film* f, struct FilmFrame* p) {
    p->number = f->numbers++;
    p->fields = (u8)(p->fields + (f->owed < 200 ? f->owed : 200));
    f->owed = 0;
    p->held = 1;
    f->queue[f->queued++] = p; // there are no more of them than it has places
}
static void finished(struct Film* f) { // the picture being made
    if (!f->now) return;
    if (f->type == B) give_out(f, f->now);
    else { f->before = f->after; f->after = f->now; f->after_waits = 1; }
    f->now = 0;
}
static int begun(struct Film* f) { // at a picture's first slice
    if (f->now || f->skipping) return FILM_BUSY;
    if (!f->wide || !f->structure) return fail_(f, "it does not begin with a heading");
    if (f->type != B && f->after_waits) { give_out(f, f->after); f->after_waits = 0; } // those between are all done
    if (f->type == B && f->hurry) { f->skipping = 1; ++f->left_out; f->owed += 2u + (u32)f->repeat; return FILM_BUSY; }
    if ((f->type == P && !f->after) || (f->type == B && !(f->before && f->after))) { f->skipping = 1; return FILM_BUSY; }
    struct FilmFrame* p = 0;
    for (int i = 0; i < f->count; ++i) {
        struct FilmFrame* const q = &f->frames[i];
        if (!q->held && q != f->after && (q != f->before || f->type != B)) { p = q; break; }
    }
    if (!p) return FILM_FULL;
    if (p == f->before) f->before = 0;
    p->progressive = (u8)f->progressive;
    p->bottom_first = !f->top_first;
    p->fields = (u8)(2 + f->repeat);
    f->now = p;
    if (f->type == P) f->before = f->after; // it takes from the last that was made
    return FILM_BUSY;
}
static u32 heading(const u8* d, u32 from, u32 to) { // where the next begins, or to
    while (from + 3 < to) {
        if (d[from + 2] > 1) from += 3;
        else if (d[from + 2] == 1 && !d[from] && !d[from + 1]) return from;
        else ++from;
    }
    return to;
}
int film_step(struct Film* f) {
    if (f->trouble) return FILM_BROKEN;
    const u32 at = heading(f->stream, f->from, f->to);
    if (at == f->to) { // none is there
        if (!f->ended) { if (f->to - f->from > 3) f->from = f->to - 3; return FILM_HUNGRY; }
        finished(f);
        if (f->after_waits) { give_out(f, f->after); f->after_waits = 0; }
        f->from = f->to;
        return FILM_HUNGRY;
    }
    f->from = at;
    const u32 next = heading(f->stream, at + 4, f->to);
    if (next == f->to && !f->ended) return f->to - f->from > FILM_STREAM - 0x8000 ? fail_(f, "too much of it in one piece") : FILM_HUNGRY;
    const int what = f->stream[at + 3];
    struct Bits b = {f->stream + at + 4, 0, (next - at - 4) * 8};
    int how = FILM_BUSY;
    if (what >= 1 && what <= 0xaf) {
        how = begun(f);
        if (how != FILM_BUSY) return how;
        if (!f->skipping) {
            const unsigned was = _mm_getcsr();
            _mm_setcsr((was & ~0x6000u) | 0x1f80);
            slice(f, what - 1, b.data, next - at - 4); // a damaged one leaves the rest of its row as it was
            __asm__ volatile("emms");
            _mm_setcsr(was);
            if (f->trouble) how = FILM_BROKEN;
        }
    } else {
        finished(f);
        if (what == 0) { b.at = 10; f->type = (int)take(&b, 3); f->skipping = 0; f->structure = 0; if (f->type < I || f->type > B) return fail_(f, "a kind of picture there is not"); }
        else if (what == 0xb3) how = sequence(f, &b);
        else if (what == 0xb5) how = extension(f, &b);
    }
    f->from = next;
    return how;
}

// --- For the one who shows it ---
void film_begin(struct Film* f, u8* pictures, u32 size) {
    static const float s[8] = {1, 1.387039845f, 1.306562965f, 1.175875602f, 1, .785694958f, .541196100f, .275899379f};
    tables();
    memset(f, 0, __builtin_offsetof(struct Film, stream));
    memset(f->stream, 0, sizeof f->stream);
    for (int i = 0; i < 64; ++i) f->scale[i] = s[i >> 3] * s[i & 7] / 8;
    f->pictures = pictures;
    f->pictures_size = size;
}
void film_hurry(struct Film* f, int on) { f->hurry = on; }
u32 film_left_out(const struct Film* f) { return f->left_out; }
u32 film_room(const struct Film* f) { return FILM_STREAM - (f->to - f->from); }
void film_give(struct Film* f, const u8* data, u32 size) {
    if (size > film_room(f)) { f->trouble = "more of it than there is room for"; return; }
    if (f->to + size > FILM_STREAM) {
        (memmove)(f->stream, f->stream + f->from, f->to - f->from);
        f->to -= f->from;
        f->from = 0;
    }
    (__builtin_memcpy)(f->stream + f->to, data, size);
    f->to += size;
    memset(f->stream + f->to, 0, SLACK);
}
void film_ends(struct Film* f) { f->ended = 1; }
struct FilmFrame* film_next(struct Film* f) {
    if (!f->queued) return 0;
    struct FilmFrame* const p = f->queue[0];
    --f->queued;
    for (int i = 0; i < f->queued; ++i) f->queue[i] = f->queue[i + 1];
    return p;
}
void film_put_back(struct FilmFrame* p) { p->held = 0; }
int film_waiting(const struct Film* f) { return f->queued; }
int film_over(const struct Film* f) { return f->ended && f->from == f->to && !f->now && !f->after_waits && !f->queued; }
int film_broad(const struct Film* f) { return f->broad; }
int film_wide(const struct Film* f) { return f->wide; }
int film_tall(const struct Film* f) { return f->tall; }
void film_rate(const struct Film* f, u32* pictures, u32* seconds) { *pictures = (u32)f->rate_up; *seconds = (u32)f->rate_down; }
const char* film_trouble(const struct Film* f) { return f->trouble; }

// --- A dot of the other moment that is well outside the two it lies between has moved: theirs takes its place ---
enum { LITTLE = 4 };
static const u8 little[8] __attribute__((aligned(8))) = {LITTLE, LITTLE, LITTLE, LITTLE, LITTLE, LITTLE, LITTLE, LITTLE};
#define APART "prefetchnta 96(%1,%0)\n prefetchnta 96(%2,%0)\n prefetchnta 96(%3,%0)\n movq (%1,%0), %%mm0\n movq (%2,%0), %%mm1\n movq (%3,%0), %%mm3\n movq %%mm0, %%mm2\n movq %%mm0, %%mm5\n pminub %%mm1, %%mm0\n pmaxub %%mm1, %%mm2\n" \
              "movq %%mm3, %%mm4\n psubusb %%mm3, %%mm0\n psubusb %%mm2, %%mm4\n por %%mm4, %%mm0\n" /* mm0: how far outside */
static void within(u8* to, const u8* above, const u8* line, const u8* below, int n) {
    __SIZE_TYPE__ i = (__SIZE_TYPE__)-(__INTPTR_TYPE__)n;
    __asm__ volatile("pxor %%mm7, %%mm7\n movq %5, %%mm6\n 1:\n" APART "psubusb %%mm6, %%mm0\n pavgb %%mm1, %%mm5\n pcmpeqb %%mm7, %%mm0\n pand %%mm0, %%mm3\n pandn %%mm5, %%mm0\n por %%mm3, %%mm0\n"
                     "movq %%mm0, (%4,%0)\n add $8, %0\n js 1b" : "+r"(i) : "r"(above + n), "r"(below + n), "r"(line + n), "r"(to + n), "m"(*(const u64*)little) : MMX_USED);
}
static u32 outside(const u8* above, const u8* line, const u8* below, int n) { // in all, beyond a little
    __SIZE_TYPE__ i = (__SIZE_TYPE__)-(__INTPTR_TYPE__)n;
    u32 sum;
    __asm__ volatile("pxor %%mm7, %%mm7\n pxor %%mm6, %%mm6\n 1:\n" APART "psubusb %5, %%mm0\n psadbw %%mm6, %%mm0\n paddd %%mm0, %%mm7\n add $8, %0\n js 1b\n movd %%mm7, %4"
                     : "+r"(i) : "r"(above + n), "r"(below + n), "r"(line + n), "m"(sum), "m"(*(const u64*)little) : MMX_USED);
    return sum;
}
int film_combed(const struct Film* f, const struct FilmFrame* p) {
    u32 comb = 0, still = 0;
    const int w = f->wide;
    for (int y = 4; y < f->tall - 4; y += 4) { // a fine line that is only one line high is outside too, but not in one half more than between like lines
        const u8* const l = p->y + y * w;
        comb += outside(l - w, l, l + w, w);
        still += outside(l - 2 * w, l, l + 2 * w, w);
    }
    __asm__ volatile("emms");
    return comb > still + still / 4 + (u32)(w * f->tall) / 64;
}
// The PS2 chip's own sums for colour: whole numbers, in sixty-fourths and then halves.
#define FOUR(v) {v, v, v, v}
static const s16 sums[8][4] __attribute__((aligned(8))) = {FOUR(128), FOUR(149 * 32), FOUR(204 * 32), FOUR(-104 * 32), FOUR(-50 * 32), FOUR(258 * 32), FOUR(1), FOUR(0x1010)};
static void paint_line(const u8* y, const u8* cb, const u8* cr, u32* to, int n) {
    for (int x = 0; x < n; x += 8) __asm__ volatile(
        "prefetchnta 96(%0)\n prefetchnta 64(%1)\n prefetchnta 64(%2)\n pxor %%mm7, %%mm7\n movd (%1), %%mm0\n movd (%2), %%mm1\n punpcklbw %%mm7, %%mm0\n punpcklbw %%mm7, %%mm1\n psubw (%4), %%mm0\n psubw (%4), %%mm1\n psllw $5, %%mm0\n psllw $5, %%mm1\n"
        "movq %%mm0, %%mm2\n movq %%mm1, %%mm3\n pmulhw 32(%4), %%mm2\n pmulhw 24(%4), %%mm3\n pmulhw 40(%4), %%mm0\n pmulhw 16(%4), %%mm1\n paddw %%mm3, %%mm2\n" // mm0 blue, mm1 red, mm2 green
        "movq (%0), %%mm3\n psubusb 56(%4), %%mm3\n movq %%mm3, %%mm4\n punpcklbw %%mm7, %%mm3\n punpckhbw %%mm7, %%mm4\n psllw $5, %%mm3\n psllw $5, %%mm4\n pmulhw 8(%4), %%mm3\n pmulhw 8(%4), %%mm4\n"
        "paddw 48(%4), %%mm3\n paddw 48(%4), %%mm4\n"
        "movq %%mm0, %%mm5\n punpcklwd %%mm5, %%mm5\n punpckhwd %%mm0, %%mm0\n paddw %%mm3, %%mm5\n paddw %%mm4, %%mm0\n psraw $1, %%mm5\n psraw $1, %%mm0\n packuswb %%mm0, %%mm5\n"
        "movq %%mm1, %%mm6\n punpcklwd %%mm6, %%mm6\n punpckhwd %%mm1, %%mm1\n paddw %%mm3, %%mm6\n paddw %%mm4, %%mm1\n psraw $1, %%mm6\n psraw $1, %%mm1\n packuswb %%mm1, %%mm6\n"
        "movq %%mm2, %%mm0\n punpcklwd %%mm0, %%mm0\n punpckhwd %%mm2, %%mm2\n paddw %%mm3, %%mm0\n paddw %%mm4, %%mm2\n psraw $1, %%mm0\n psraw $1, %%mm2\n packuswb %%mm2, %%mm0\n"
        "movq %%mm5, %%mm1\n punpcklbw %%mm0, %%mm5\n punpckhbw %%mm0, %%mm1\n" // blue and green
        "pcmpeqb %%mm7, %%mm7\n movq %%mm6, %%mm2\n punpcklbw %%mm7, %%mm6\n punpckhbw %%mm7, %%mm2\n" // red and 255
        "movq %%mm5, %%mm3\n punpcklwd %%mm6, %%mm5\n punpckhwd %%mm6, %%mm3\n movq %%mm1, %%mm4\n punpcklwd %%mm2, %%mm1\n punpckhwd %%mm2, %%mm4\n"
        "movq %%mm5, (%3)\n movq %%mm3, 8(%3)\n movq %%mm1, 16(%3)\n movq %%mm4, 24(%3)"
        : : "r"(y + x), "r"(cb + x / 2), "r"(cr + x / 2), "r"(to + x), "r"(sums) : MMX_USED);
}
void film_paint(const struct Film* f, const struct FilmFrame* p, int field, u32* to, u32 stride) {
    static u8 lines[3][FILM_WIDE] __attribute__((aligned(16)));
    const int w = f->wide, h = f->tall, c = w / 2;
    for (int y = 0; y < h; ++y, to += stride) {
        const int row = p->progressive || field < 0 ? y >> 1 : (y >> 2) * 2 + (y & 1); // the colours of a half picture are its own
        const u8 *light = p->y + y * w, *cb = p->cb + row * c, *cr = p->cr + row * c;
        if (field >= 0 && (y & 1) != field) {
            within(lines[0], light - (y ? w : -w), light, light + (y < h - 1 ? w : -w), w);
            light = lines[0];
            const int up = row ? -c : c, down = row < h / 2 - 1 ? c : -c;
            within(lines[1], cb + up, cb, cb + down, c);
            within(lines[2], cr + up, cr, cr + down, c);
            cb = lines[1]; cr = lines[2];
        }
        paint_line(light, cb, cr, to, w);
    }
    __asm__ volatile("emms");
}
