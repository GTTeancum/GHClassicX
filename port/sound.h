// The PS2's sound processor and Harmonix's program on it, as the game talks to them.
#pragma once
#include "ps2.h"
#ifdef __cplusplus
extern "C" {
#endif
void sound_start(void);
void sound_command(u32 command, const u8* data, u32 size);
void sound_upload(u32 address, const u8* data, u32 size);
// Next answer for the game: its size, or -1 when there is none.
// The place in a stream leaving the speakers now, in ADPCM lines, or -1.
float sound_heard(u32 stream);
u64 machine_heard(void); // how many frames have left the speakers
int sound_answer(u32* command, u8 data[16]);
void sound_film(const s16* ring, u32 frames, const u32* written); // a film's, in place of the game's, which waits. 0: no more
s64 sound_film_heard(void); // how many frames of it have left the speakers
void sound_render(s16* stereo, unsigned frames); // 48 kHz, on the machine's sound thread
void machine_lock(void); // between the game and that thread
void machine_unlock(void);
void* sound_memory(unsigned size, int for_good); // or until freed
#ifdef __cplusplus
}
#endif
