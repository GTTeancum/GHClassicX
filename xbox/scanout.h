#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
    uint64_t tick, completed;
    uint32_t blank, before, after, selected, frame;
} GhxBlank;
typedef struct {
    uint32_t front, depthPitch, depthBytes, colorBytes, colorFormat, depthFormat;
} GhxBuffers;

void ghx_begin_scanout(GhxBuffers* buffers);
void ghx_end_scanout(void);
int ghx_next_blank(GhxBlank* event);
int ghx_queue(uint32_t frame);
void ghx_wait_blank(void); // until a refresh since the last call has begun
uint32_t ghx_wrap_count(void);
#ifdef __cplusplus
}
#endif
