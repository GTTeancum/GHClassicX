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

// An error the graphics chip reported, and what it held then.
typedef struct { uint32_t source, method, data, state[32]; } GhxFault; // state: registers from 0x400800
extern volatile uint32_t ghx_faults;   // so far
extern volatile GhxFault ghx_fault_seen[8]; // the first ones
void ghx_begin_scanout(GhxBuffers* buffers);
void ghx_end_scanout(void);
int ghx_next_blank(GhxBlank* event);
int ghx_queue(uint32_t frame);
void ghx_wait_blank(void); // until a refresh since the last call has begun
uint32_t ghx_wrap_count(void);
uint32_t ghx_rescue_count(void); // refreshes whose interrupt came late, picture shown all the same
uint32_t ghx_missed_count(void); // and too late
#ifdef __cplusplus
}
#endif
