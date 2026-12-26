// Models and pictures: two of the processor's cache lines each, and side by side. Taken 128 at a time;
// tidy_lines gives back every such batch nothing of which is in use any more.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
union Line { union Line* next; uint8_t bytes[16 * sizeof(void*)]; }; // 64 on the Xbox
enum { BATCH = 128, BATCHES = 256 };
static union Line* free_lines;
static struct Batch { uint8_t* taken; union Line* first; uint32_t unused; } batches[BATCHES];
static uint32_t batch_count;
static void* new_line(void) {
    if (!free_lines) {
        uint8_t* more = malloc((BATCH + 1) * sizeof(union Line));
        if (!more) fail("no memory for models and pictures");
        union Line* const first = (union Line*)(more + (-(uintptr_t)more & 63));
        if (batch_count < BATCHES) batches[batch_count++] = (struct Batch){more, first, 0}; // one too many is simply kept
        for (int i = BATCH; i--;) { first[i].next = free_lines; free_lines = first + i; }
    }
    union Line* l = free_lines;
    free_lines = l->next;
    memset(l, 0, sizeof *l);
    return l;
}
static void free_line(void* p) { union Line* l = p; l->next = free_lines; free_lines = l; }
static struct Batch* batch_of(const union Line* l) {
    for (uint32_t i = 0; i < batch_count; ++i) if ((uintptr_t)l - (uintptr_t)batches[i].first < BATCH * sizeof *l) return &batches[i];
    return 0;
}
static uint32_t tidy_lines(void) { // how many batches went
    uint32_t gone = 0, kept = 0;
    for (uint32_t i = 0; i < batch_count; ++i) batches[i].unused = 0;
    for (union Line* l = free_lines; l; l = l->next) { struct Batch* b = batch_of(l); if (b) ++b->unused; }
    for (union Line** p = &free_lines; *p;) {
        const struct Batch* b = batch_of(*p);
        if (b && b->unused == BATCH) *p = (*p)->next; else p = &(*p)->next;
    }
    for (uint32_t i = 0; i < batch_count; ++i) {
        if (batches[i].unused == BATCH) { free(batches[i].taken); ++gone; }
        else batches[kept++] = batches[i];
    }
    batch_count = kept;
    return gone;
}
