// The Xbox graphics chip, as graphics.c uses it.
#pragma once
#include "ps2.h"

struct Vertex { // 32 bytes, read directly by the chip
    float position[3];
    u32 normal; // 11, 11 and 10 bits
    s16 color[4]; // or the four bone weights
    float uv[2];
};
// Corners on a 16-byte boundary so that sending them is quick: three to a
// triangle, or one strip of the same triangles in the same order.
struct Faces { u16* corners; u32 count, sent, strip, most, users, drawn; };
struct Mesh {
    struct Block* block; // vertices
    struct Faces* faces;
    const u16* indices; // without faces: sent with the drawing
    u32 vertices, count; // count: indices, three to a triangle
    u32 users;
    u8 solid; // no corner has a see-through colour
};
struct Image {
    struct Block* block;
    u32 width, height, format, levels;
    u32 shown_width, shown_height; // the part that is the game's picture
    u32 asked_width, asked_height; // of one drawn into: the size the game gave it
    u32 palette; // offset of the palette in the block, 0 without one
    u8 linear, target;
    u8 solid; // no dot of it can be seen through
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
    u8 blend, depth, bones, point, generate; // blend: the PS2's, or LAYER
    u8 wrap, cut, write_alpha, test_alpha, highlight, intensify;
};

enum { LAYER = 6 }; // colour already multiplied by how solid it is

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
void gpu_let_go(struct Faces* faces);
// Drawn between these two in LAYER, something goes to a side picture with half
// the dots each way, which then covers the screen once. Null when it can't.
int gpu_begin_layer(void);
void gpu_end_layer(void);
void gpu_range(float farthest, float closest); // what depths the game's camera gives, greater being nearer
void gpu_free(struct Block* block); // once the chip is done with it
extern volatile u32 gpu_trial;
u32 gpu_finished(void); // the last picture that reached the screen
u64 gpu_shown_at(u32 picture); // when, by KeQueryPerformanceCounter; kept for 64
enum { FILM_WIDTH = 512, FILM_HEIGHT = 384 }; // as many dots as the disk takes 60 times a second
void gpu_recording(u32 physical, u32 size); // where it may copy pictures
u32 record_picture(u32 frame);
void* gpu_memory(struct Block* block);
_Static_assert(sizeof(struct Vertex) == 32, "the chip's stride");
