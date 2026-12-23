// The controller, and a way to steer the console from the PC for tests: the
// debug monitor writes buttons and a line of the game's own script into here.
// Both take the same road a player's presses and the game's scripts do.
#include "runtime.h"
#include "functions.h"

volatile struct { u32 buttons, script; char line[504]; u32 second, buttons2, mash, mashed, star; } remote = {.buttons = 0}; // second: a second guitar is plugged in; mash: press rubbish on every one; star: press for star power every half second
static int analogue[2];

// The screen the game is on (TheUI, 0x473820, + 64); none until the first is up.
// Before that a script can ask for things not made yet, which stops the game.
#define SCREEN U32(0x473860)

// Rubbish from both hands, for as long as the screen it began on is up: frets,
// strums, the whammy bar, now and then star power. Never start, which pauses.
static u32 mash(u32 port, u8* sticks) {
    static u32 at, seed = 1, held[2], left[2], bar[2];
    if (!remote.mash) { at = 0; return 0; }
    if (!at) at = SCREEN;
    if (SCREEN != at) return 0;
    #define ANY(n) ((seed = seed * 1664525 + 1013904223) >> 16) % (n)
    if (!left[port]) { // a new grip and a strum the other way, thirty times a second
        static const u16 fret[5] = {2, 0x20, 0x10, 0x40, 0x80};
        held[port] = held[port] & 0x1000 ? 0x4000 : 0x1000;
        for (int i = 0; i < 5; ++i) if (ANY(5) < 2) held[port] |= fret[i];
        if (ANY(150) == 0) held[port] |= 0x100;
        left[port] = 2;
        ++remote.mashed;
    }
    --left[port];
    bar[port] = (bar[port] + 9 + ANY(30)) & 511;
    memset(sticks, bar[port] < 256 ? bar[port] : 511 - bar[port], 4);
    return held[port];
}

// Autoplay hits the notes and never uses the star power it earns.
static u32 star(u32 port) {
    static u32 at, reads[2];
    if (!remote.star) { at = 0; return 0; }
    if (!at) at = SCREEN;
    return SCREEN == at && ++reads[port] % 30 < 4 ? 0x100 : 0;
}
void n_SetUsing__9StarPowerb(void) {
    const u32 self = (u32)R.r[4], use = (u32)R.r[5];
    if (!U32(self + 44) != !use) say("star power %s\n", use ? "on" : "off");
    o_SetUsing__9StarPowerb();
}

static void run_script(void) {
    char line[sizeof remote.line];
    memcpy(line, (const char*)remote.line, sizeof line);
    line[sizeof line - 1] = 0;
    remote.script = 0;
    const u32 n = (u32)strlen(line) + 1;
    say("script: %s\n", line);
    R.r[4] = n;
    f_002cf138();
    const u32 text = (u32)R.r[2];
    memcpy(AT(text), line, n);
    R.r[4] = (s32)text;
    f_002b28d0();
    const u32 script = (u32)R.r[2];
    R.r[4] = (s32)text;
    f_002cf160();
    if (!script) { say("script: not understood\n"); return; }
    for (int i = 0; i < S16(script + 8); ++i) {
        R.r[4] = (s32)(U32(script) + i * 8);
        f_002b7d38();
        const u32 value = (u32)R.r[2], type = U32(value + 4);
        if (type == 5 && U32(value)) say("script: = %s\n", (char*)AT(U32(value)));
        else if (type == 18 && U32(value)) say("script: = %s\n", (char*)AT(U32(U32(value))));
        else if (type == 1) say("script: = %d.%03d\n", (int)F32(value), (int)(F32(value) * 1000) % 1000);
        else say("script: = %d (type %u)\n", S32(value), type);
    }
    U16(script + 10) = (u16)(S16(script + 10) - 1);
    if (!U16(script + 10)) { R.r[4] = (s32)script; R.r[5] = 3; f_002b07d0(); }
}

#define ANSWER(name, v) void n_##name(void) { R.r[2] = v; }
#define PORT ((u32)R.r[4])
#define THERE (PORT == 0 || (PORT == 1 && remote.second))
ANSWER(scePadInit, 1) ANSWER(scePadPortOpen, 1) ANSWER(scePadGetReqState, 0) ANSWER(scePadInfoAct, 0) ANSWER(scePadInfoPressMode, 0)
ANSWER(scePadEnterPressMode, 0) ANSWER(scePadSetActAlign, 0) ANSWER(scePadSetActDirect, 0)
ANSWER(scePadGetState, THERE ? 6 : 0)
ANSWER(scePadInfoMode, !THERE ? 0 : R.r[6] == 1 || R.r[6] == 2 ? analogue[PORT] ? 7 : 4 : 1)
void n_scePadSetMainMode(void) { if (PORT < 2) analogue[PORT] = R.r[6] != 0; R.r[2] = 1; }
void n_scePadRead(void) {
    if (!THERE) { R.r[2] = 0; return; }
    u8 sticks[4] = {128, 128, 128, 128};
    const u32 buttons = (PORT ? remote.buttons2 : remote.buttons) | mash(PORT, sticks) | star(PORT);
    const u32 to = (u32)R.r[6];
    if (!PORT && remote.script && SCREEN) run_script();
    // The guitar holds "left" down at all times, which is how the game knows it.
    const u16 up = (u16)~(buttons | 0x8000);
    const u8 data[8] = {0, 0x73, (u8)(up >> 8), (u8)up, sticks[0], sticks[1], sticks[2], sticks[3]};
    memset(AT(to), 0, 32);
    memcpy(AT(to), data, sizeof data);
    R.r[2] = 32;
}
