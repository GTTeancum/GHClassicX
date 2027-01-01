// film_check.c: the film decoder by itself, on a PC: film_check <video.m2v> <pictures> [out.yuv | -paint out.bgra]
// The pictures go to a file, to be held against those of another decoder (film_check.py).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "film.h"
int main(int n, char** a) {
    FILE *in = fopen(a[1], "rb"), *out = n > 3 ? fopen(a[n - 1], "wb") : 0;
    const int most = atoi(a[2]), paint = n > 4;
    static u8 piece[16384];
    static u32 dots[FILM_WIDE * FILM_TALL] __attribute__((aligned(16)));
    const u32 room = 8 * film_frame_size(640, 448);
    struct Film* f = _mm_malloc(film_size(), 16);
    film_begin(f, _mm_malloc(room, 16), room);
    int shown = 0, combed = 0;
    while (shown < most && !film_over(f)) {
        int how = film_step(f);
        if (how == FILM_BROKEN) { printf("broken: %s\n", film_trouble(f)); return 1; }
        for (struct FilmFrame* p; (p = film_next(f)) && shown < most; ++shown) {
            const int w = film_wide(f), h = film_tall(f);
            const int c = film_combed(f, p);
            combed += c;
            if (out && !paint) fwrite(p->y, 1, film_frame_size(w, h), out);
            if (out && paint) for (int k = 0; k < 2; ++k) { film_paint(f, p, c ? k ^ p->bottom_first : -1, dots, w); fwrite(dots, 4, w * h, out); }
            film_put_back(p);
        }
        if (how == FILM_HUNGRY) { const size_t got = fread(piece, 1, sizeof piece, in); if (got) film_give(f, piece, (u32)got); else film_ends(f); }
    }
    printf("%d pictures, %d of two moments\n", shown, combed);
    return 0;
}
