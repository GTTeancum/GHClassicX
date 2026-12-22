// The controller, and a way to steer the console from the PC for tests: the
// debug monitor writes buttons and a line of the game's own script into here.
// Both take the same road a player's presses and the game's scripts do.
#include "runtime.h"
#include "functions.h"

volatile struct { u32 buttons, script; char line[504]; } remote = {.buttons = 0};
static int analogue;

// The screen the game is on (TheUI, 0x473820, + 64); none until the first is up.
// Before that a script can ask for things not made yet, which stops the game.
#define SCREEN U32(0x473860)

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
#define FIRST ((u32)R.r[4] == 0)
ANSWER(scePadInit, 1) ANSWER(scePadPortOpen, 1) ANSWER(scePadGetReqState, 0) ANSWER(scePadInfoAct, 0) ANSWER(scePadInfoPressMode, 0)
ANSWER(scePadEnterPressMode, 0) ANSWER(scePadSetActAlign, 0) ANSWER(scePadSetActDirect, 0)
ANSWER(scePadGetState, FIRST ? 6 : 0)
ANSWER(scePadInfoMode, !FIRST ? 0 : R.r[6] == 1 || R.r[6] == 2 ? analogue ? 7 : 4 : 1)
void n_scePadSetMainMode(void) { analogue = R.r[6] != 0; R.r[2] = 1; }
void n_scePadRead(void) {
    if (!FIRST) { R.r[2] = 0; return; }
    const u32 to = (u32)R.r[6];
    if (remote.script && SCREEN) run_script();
    // The guitar holds "left" down at all times, which is how the game knows it.
    const u16 up = (u16)~(remote.buttons | 0x8000);
    const u8 data[8] = {0, 0x73, (u8)(up >> 8), (u8)up, 128, 128, 128, 128};
    memset(AT(to), 0, 32);
    memcpy(AT(to), data, sizeof data);
    R.r[2] = 32;
}
