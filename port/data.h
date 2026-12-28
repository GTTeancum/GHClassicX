// GH2's scripts and settings, as games.c and careers.c read them.
#pragma once
#include "runtime.h"
#include "functions.h"
#define A0 ((u32)R.r[4])
#define A1 ((u32)R.r[5])
#define A2 ((u32)R.r[6])
#define A3 ((u32)R.r[7])
#define GIVE(v) (R.r[2] = (s32)(v))
#define TEXT(a) ((const char*)AT(a))

// GH2's own
enum { GAME_CONFIG = 0x3e0000 - 23800, MODE = 60, VENUE = 612, SONG = 616, CAMPAIGN = 0x3e0000 - 23780, NOTHING = 0x3e0000 - 6520, // the empty name
       LOCALE = 0x520000 - 3656, TASKS = 0x51ee40, NUMBER = 0x3f8408, ARCHIVES = 0x3e0000 - 6412, DATA_BEGINS = 0x3d0000 };
enum { INTEGER = 0, FLOAT = 1, SYMBOL = 5, ARRAY = 16, COMMAND = 17 }; // kinds of value in a script

static u32 symbol(const char* text) {
    static u32 made;
    R.r[4] = (s32)(u32)&made;
    R.r[5] = (s32)(u32)text;
    f_002d3a48();
    return made;
}
static int is(u32 name, const char* text) { return name && !strcmp(TEXT(name), text); }
static int count(u32 array) { return array ? S16(array + 8) : 0; }
static u32 at(u32 array, int i) { return U32(array) + i * 8; }
static u32 value(u32 array, int i) { return i >= 0 && i < count(array) ? U32(at(array, i)) : 0; }
static u32 kind(u32 array, int i) { return i >= 0 && i < count(array) ? U32(at(array, i) + 4) : INTEGER; }
static u32 find(u32 array, const char* key) { // the array in it that begins with that word
    for (int i = 0; i < count(array); ++i) {
        const u32 one = kind(array, i) == ARRAY ? value(array, i) : 0;
        if (one && kind(one, 0) == SYMBOL && is(value(one, 0), key)) return one;
    }
    return 0;
}
static float number(u32 array, const char* key) {
    const u32 one = find(array, key);
    return !one ? 0 : kind(one, 1) == FLOAT ? ps2_float(value(one, 1)) : (float)(s32)value(one, 1);
}
static u32 setting(const char* what) { f_002a8680(); return find((u32)R.r[2], what); } // of the game's
static u32 added(const char* what) { return find(setting("ghc"), what); } // from the installer's list there
static u32 ask(void (*f)(void), u32 a, u32 b, u32 c) {
    R.r[4] = (s32)a; R.r[5] = (s32)b; R.r[6] = (s32)c;
    f();
    return (u32)R.r[2];
}
static u32 word(const char* token) { return ask(f_002cbaf8, LOCALE, symbol(token), 1); }
static int mode_is(const char* name) { const u32 config = U32(GAME_CONFIG); return config && is(U32(config + MODE), name); }
static void push(u32 list, u32 one, int size, void (*grow)(void)) { // to one of the game's lists
    const u32 end = U32(list + 4);
    if (end != U32(list + 12)) { memcpy(AT(end), AT(one), size); U32(list + 4) = end + size; return; }
    R.r[8] = R.r[9] = 1;
    ask(grow, list, end, one);
}
// Of a message a script sends: its whole numbers, names and texts, worked out.
static s32 whole_number(u32 message, int i) { return i < count(message) ? (s32)ask(f_002b7e28, at(message, i), message, 0) : 0; }
static const char* text_in(u32 array, int i) { return i < count(array) ? TEXT(ask(f_002b7eb0, at(array, i), array, 0)) : ""; }
static void let_go(u32 array) { // of one we hold
    if (!array) return;
    U16(array + 10) = (u16)(S16(array + 10) - 1);
    if (!U16(array + 10)) ask(f_002b07d0, array, 3, 0);
}
