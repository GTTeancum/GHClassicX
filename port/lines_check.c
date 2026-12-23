// Tries lines.h out: things taken and given back at random, tidied now and then; nothing in use may be touched or given out twice.
//   clang -O1 -g -fsanitize=address -Iport port/lines_check.c -o build/port/lines_check.exe
#include <stdio.h>
#define fail(...) (printf(__VA_ARGS__), exit(1))
#include "lines.h"
int main(void) {
    enum { MOST = 40000 }; // more than the batches that are kept track of
    static uint64_t* have[MOST]; static uint64_t mark[MOST];
    uint32_t n = 0, seed = 1, gone = 0, peak = 0; uint64_t marks = 0;
    for (int round = 0; round < 400; ++round) {
        const uint32_t goal = round % 40 == 39 ? 0 : (seed = seed * 1664525u + 1013904223u) >> 8 & (round % 50 == 7 ? 0xffff : 0xfff);
        while (n < goal && n < MOST) { uint64_t* p = new_line(); for (int i = 0; i < 8; ++i) if (p[i]) fail("not empty\n"); mark[n] = ++marks; for (int i = 0; i < 8; ++i) p[i] = marks; have[n++] = p; }
        while (n > goal) { seed = seed * 1664525u + 1013904223u; const uint32_t k = (seed >> 8) % n; for (int i = 0; i < 8; ++i) if (have[k][i] != mark[k]) fail("overwritten\n"); free_line(have[k]); have[k] = have[--n]; mark[k] = mark[n]; }
        if (batch_count > peak) peak = batch_count;
        gone += tidy_lines();
        if (!n && peak < BATCHES && batch_count) fail("%u batches left with nothing in use\n", batch_count);
        for (uint32_t k = 0; k < n; ++k) for (int i = 0; i < 8; ++i) if (have[k][i] != mark[k]) fail("overwritten by tidying\n");
    }
    printf("fine: %llu taken, %u batches given back, at most %u at once\n", (unsigned long long)marks, gone, peak);
}
