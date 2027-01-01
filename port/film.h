// The pictures of a film: MPEG-2 video, 4:2:0, a whole picture at a time, as the PS2's films are.
// Knows nothing of the game or the Xbox, so that it can be held against another decoder (film_check.c).
#pragma once
#include <stdint.h>
typedef uint8_t u8;
typedef uint16_t u16;
typedef int16_t s16;
typedef int32_t s32;
typedef uint32_t u32;
typedef int64_t s64;
typedef uint64_t u64;

enum { FILM_WIDE = 720, FILM_TALL = 576, FILM_STREAM = 640 << 10, FILM_FRAMES = 12 };
enum { FILM_HUNGRY, FILM_BUSY, FILM_FULL, FILM_BROKEN }; // wants more of the stream; go on; no free picture; cannot be played

struct FilmFrame {
    u8 *y, *cb, *cr;
    u8 held;         // by the one who shows it
    u8 progressive;  // said so by the film, which need not be true
    u8 bottom_first;
    u8 fields;       // how many it stands for
    u32 number;      // in the order they are shown
};
struct Film;
u32 film_size(void);                            // of all but the pictures
u32 film_frame_size(int wide, int tall);
void film_begin(struct Film* f, u8* pictures, u32 size); // their number is as many as fit, once the film says how large they are
u32 film_room(const struct Film* f);            // how much of the stream it can take
void film_give(struct Film* f, const u8* data, u32 size);
void film_ends(struct Film* f);                 // no more comes
void film_hurry(struct Film* f, int on);        // leave out pictures no other takes from
u32 film_left_out(const struct Film* f);
int film_step(struct Film* f);                  // does a slice or a heading
struct FilmFrame* film_next(struct Film* f);    // the next to be shown, or 0; held until put back
void film_put_back(struct FilmFrame* p);
int film_waiting(const struct Film* f);         // pictures ready to be shown
int film_over(const struct Film* f);            // all have been given out
int film_broad(const struct Film* f); // made for a 16:9 screen
int film_wide(const struct Film* f);
int film_tall(const struct Film* f);
void film_rate(const struct Film* f, u32* pictures, u32* seconds);
const char* film_trouble(const struct Film* f);

// As 32-bit dots. field: -1 the whole as it is, 0 and 1 the upper's and the lower's moment: the other's lines are kept
// where they fit between, which is everywhere that nothing moved.
int film_combed(const struct Film* f, const struct FilmFrame* p); // its two halves are of different moments
void film_paint(const struct Film* f, const struct FilmFrame* p, int field, u32* to, u32 stride);
