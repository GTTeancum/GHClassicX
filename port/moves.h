// Animation retargeting (moves.c): the moves of one character of GH2's, for a body of another size.
#pragma once
#ifdef MOVES_ALONE // on a PC, for tools/dlc/characters/retarget.py
typedef unsigned char u8; typedef unsigned short u16; typedef short s16; typedef unsigned int u32;
#else
#include "ps2.h"
#endif
enum { BONES = 56 };
struct Body { float local[BONES][4][3]; u8 has[BONES], chest; }; // each bone in the one above it: three axes, then its place. chest: its collar bones hang from there, not from the neck
struct Things { u32 left, names, listed; int first; u8 list[24 << 10]; }; // where in a file's list of objects its blocks have come to
int body_ready(const struct Body* b);
int moves_fit(u8* at, u8* end, const struct Body* base, const struct Body* own); // one CharClipSamples, in place; 0: left as it was
int unpacked(const u8* from, u32 size, u8* to, u32 room);
int block_done(struct Things* t, u8* at, u32 size, int first, struct Body* body, const struct Body* base, const struct Body* own); // fills body, or fits the moves in it
