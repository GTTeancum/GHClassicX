// The Xbox graphics chip, as graphics.c uses it.
#pragma once
#include "ps2.h"

// Are these the same, bit for bit? Four at a time, without the compiler making single bytes of it.
static inline int same(const void* a, const void* b, u32 words) {
    const m_u32 *x = a, *y = b;
    for (; words; words -= 4, x += 4, y += 4) {
        u32 d = x[0] ^ y[0], e = x[1] ^ y[1], f = x[2] ^ y[2], g = x[3] ^ y[3];
        __asm__("orl %1, %0\n orl %3, %2\n orl %2, %0" : "+r"(d), "+r"(e), "+r"(f), "+r"(g) : : "cc");
        if (d) return 0;
    }
    return 1;
}

struct Vertex { // 32 bytes, read directly by the chip
    float position[3];
    u32 normal; // 11, 11 and 10 bits
    s16 color[4]; // or the four bone weights
    float uv[2];
};
// Corners on a 16-byte boundary so that sending them is quick: three to a
// triangle, or one strip of the same triangles in the same order.
struct Faces { u16* corners; u32 count, sent, strip, most, users, drawn;
    struct Kept { struct Block* block; u32 at, picture, lap; } kept[3];
    struct Faces *next, **before; }; // the same as commands the chip reads there itself, and when it last did
struct Mesh { // what a drawing needs of it is in its first 32 bytes
    struct Block* block; // vertices
    u32 at; // where that is in the chip's memory
    struct Faces* faces;
    const u16* indices; // without faces: sent with the drawing
    u32 vertices, count; // count: indices, three to a triangle
    u32 users;
    u8 solid; // no corner has a see-through colour
    u8 boxed; // the box below holds all of it
    u8 parts; // its bone weights and normals are kept as so many times less, and its bones are to be sent as so many times more
    float box[2][3]; // lowest and highest
    float (*slots)[2][3]; // the same by bone weight, four of them: what each moves at all. 0: not to be relied on
};
// Set around what is proven to put no dot on the screen. It is not drawn, only
// kept with the rest when a picture is being compared, to be drawn there.
extern u8 gpu_idle;
enum { IDLE = 1 };
extern u32 gpu_left_out; // how many drawings that was
void gpu_cut(void); // the camera has jumped
extern u32 gpu_who; // what is being drawn: any number that is the same from one picture to the next. 0: not known
extern u32 gpu_crowd[4]; // crowd members: asked for, not needed, kept for a shadow, and the cards looked at
int gpu_keeping(void); // a picture is being kept for that
struct Image {
    struct Block* block;
    u32 at;
    u32 width, height, format, levels;
    u32 shown_width, shown_height; // the part that is the game's picture
    u32 asked_width, asked_height; // of one drawn into: the size the game gave it
    u32 palette; // offset of the palette in the block, 0 without one
    u8 linear, target;
    u8 solid; // no dot of it can be seen through
    u8 unmade; // drawn into, but left out as nothing shows it
    u8 scattered; // drawn into, and kept as the chip likes to read pictures: much quicker where it is shown smaller
    struct Block* depth; // for an image that is drawn into
};
enum { IMAGE_A1R5G5B5 = 2, IMAGE_A8R8G8B8 = 6, IMAGE_I8 = 11, IMAGE_SCREEN = 0x12 };

// Constants of port/mesh.vs.cg, by row.
struct Constants {
    float bones[4][3][4];
    float clip[4][4];
    float tint[4], ambient[4], direction[3][4], light[3][4], mode[4], u[4], v[4], generate[4][4], half[4];
};
_Static_assert(sizeof(struct Constants) == 32 * 16, "matches the program");
struct State {
    const struct Image* image;
    u8 blend, depth, bones, point, generate; // blend: the PS2's
    u8 wrap, cut, write_alpha, test_alpha, highlight, intensify;
    u8 unseen; // set by gpu_draw: 1 leaves out dots of no strength, 2 those that come out black
    u8 whole; // solid whatever the image says
    u8 mask; // only keeps what is behind it from being drawn
    u8 over; // 1: the drawing after this one paints over all of it. 2: paints over the one before, and takes over its depth; 3: its colour only
    u8 rest; // 0: states are compared whole
};

void gpu_start(void);
void gpu_begin(const float clear[4]); // starts the next picture
void gpu_end(void);                   // hands it over for display
void gpu_clear_depth(void);
void gpu_window(float x, float y, float w, float h); // in pixels
void gpu_target(struct Image* image); // null: the screen
void gpu_copy_screen(struct Image* to, int x, int y);
void gpu_draw(const struct Mesh* mesh, const struct Constants* c, const struct State* s);
struct Block* gpu_allocate(u32 bytes);
struct Faces* gpu_faces(const u16* corners, u32 count);
void gpu_layers(const struct Mesh* mesh, struct State* s, struct State* next, int own_colours, float alpha); // of one model, before the first is drawn
void gpu_let_go(struct Faces* faces);
void gpu_free(struct Block* block); // once the chip is done with it
extern volatile u32 gpu_trial;
void gpu_show(const struct Image* image, float x, float y, float w, float h); // all of it, over that part of the screen
u32 gpu_picture(void); // the one being drawn, or drawn last
u32 gpu_finished(void); // the last picture that reached the screen
u64 gpu_shown_at(u32 picture); // when, by KeQueryPerformanceCounter; kept for 64
enum { FILM_WIDTH = 512, FILM_HEIGHT = 384 }; // as many dots as the disk takes 60 times a second
void gpu_recording(u32 physical, u32 size); // where it may copy pictures
u32 record_picture(u32 frame);
void* gpu_memory(struct Block* block);
u32 gpu_place(const struct Block* block); // where the chip finds it; 0 for none
_Static_assert(sizeof(struct Vertex) == 32, "the chip's stride");
