// The controller, and a way to steer the console from the PC for tests: the
// debug monitor writes buttons and a line of the game's own script into here.
// Both take the same road a player's presses and the game's scripts do.
#include "runtime.h"
#include "functions.h"
#include <stdio.h>

volatile struct { u32 buttons, script; char line[504]; u32 second, buttons2, mash, mashed, star, robot; } remote = {.buttons = 0}; // second: a second guitar is plugged in; mash: press rubbish on every one; star: press for star power every half second; robot: see robot.h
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
static u32 stars;
void n_SetUsing__9StarPowerb(void) {
    const u32 self = (u32)R.r[4], use = (u32)R.r[5];
    if (!U32(self + 44) != !use) { say("star power %s\n", use ? "on" : "off"); stars += use != 0; }
    o_SetUsing__9StarPowerb();
}

// Has the game read and carry out a line of its own script; the last answer as text.
static int tell(const char* line, char* answer, int size) {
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
    if (!script) { say("script: not understood\n"); return 0; }
    for (int i = 0; i < S16(script + 8); ++i) {
        R.r[4] = (s32)(U32(script) + i * 8);
        f_002b7d38();
        const u32 value = (u32)R.r[2], type = U32(value + 4);
        if (type == 5 && U32(value)) snprintf(answer, size, "%s", (char*)AT(U32(value)));
        else if (type == 18 && U32(value)) snprintf(answer, size, "%s", (char*)AT(U32(U32(value))));
        else if (type == 1) snprintf(answer, size, "%d.%03d", (int)F32(value), (int)(F32(value) * 1000) % 1000);
        else snprintf(answer, size, type ? "%d (type %u)" : "%d", S32(value), type);
        say("script: = %s\n", answer);
    }
    U16(script + 10) = (u16)(S16(script + 10) - 1);
    if (!U16(script + 10)) { R.r[4] = (s32)script; R.r[5] = 3; f_002b07d0(); }
    return 1;
}
int run_quietly(const char* line, u32* made, int most) { // how many objects it made
    const u32 n = (u32)strlen(line) + 1;
    int count = 0;
    R.r[4] = n;
    f_002cf138();
    const u32 text = (u32)R.r[2];
    memcpy(AT(text), line, n);
    R.r[4] = (s32)text;
    f_002b28d0();
    const u32 script = (u32)R.r[2];
    R.r[4] = (s32)text;
    f_002cf160();
    if (!script) return -1;
    for (int i = 0; i < S16(script + 8); ++i) {
        R.r[4] = (s32)(U32(script) + i * 8);
        f_002b7d38();
        const u32 value = (u32)R.r[2];
        if (U32(value + 4) == 4 && count < most) made[count++] = U32(value);
    }
    U16(script + 10) = (u16)(S16(script + 10) - 1);
    if (!U16(script + 10)) { R.r[4] = (s32)script; R.r[5] = 3; f_002b07d0(); }
    return count;
}
static void run_script(void) {
    char line[sizeof remote.line], answer[256];
    memcpy(line, (const char*)remote.line, sizeof line);
    line[sizeof line - 1] = 0;
    remote.script = 0;
    tell(line, answer, sizeof answer);
}

static const char* name_at(u32 object) { // of a thing with a name, only read
    if (object < CODE || object > MEMORY_SIZE - 64) return 0;
    const u32 text = U32(object + 20);
    return text >= CODE && text < MEMORY_SIZE - 64 && U8(text) ? (const char*)AT(text) : 0;
}
#ifdef ROBOT // the test that plays the whole career by itself (robot.h)
#include "robot.c"
void machine_robot(const char* screen); // xbox.c: it is alive, and where
void machine_robot_leave(void);
void machine_save_log(void);
void machine_pool(void);
int robot_ask(const char* line, char* answer, int size) { return tell(line, answer, size); }
void robot_leave(void) { machine_robot_leave(); }
int robot_songs(void) { return career_songs(); }
void robot_note(int save) { // the game's own memory: how much is free, and the largest piece
    char line[200];
    int n = 0;
    for (u32 i = 0, count = U32(0x3e0000 - 6200); i < count && i < 5; ++i) {
        u32 all = 0, most = 0, pieces = 0;
        for (u32 at = U32(0x520000 + 12896 + i * 32); at >= CODE && at < MEMORY_SIZE - 16 && pieces < 100000; at = U32(at + 8), ++pieces) {
            const u32 size = U32(at) * 4;
            all += size;
            if (size > most) most = size;
        }
        n += snprintf(line + n, sizeof line - n, "%s%u KB in %u pieces, the largest %u KB", i ? "; " : "", all >> 10, pieces, most >> 10);
    }
    say("robot: the game's memory free: %s\n", line);
    machine_pool();
    if (save) machine_save_log();
}
static u32 robot_holds;
static u32 robot_buttons(void) {
    if (!remote.robot) return 0;
    struct Sight see = {.ms = (u32)(machine_ticks() / 294912), .song = song_clock.ms, .stars = stars};
    const u32 screen = SCREEN;
    if (screen) {
        see.screen = name_at(screen);
        see.moving = U32(0x473820 + 40) != 0;
        const u32 panel = U32(screen + 52), items = panel >= CODE && panel < MEMORY_SIZE - 64 ? U32(panel + 4) : 0;
        const u32 lit = items >= CODE && items < MEMORY_SIZE - 600 ? U32(items + 528) : 0;
        if (lit >= CODE && lit < MEMORY_SIZE - 64) see.button = name_at(U32(lit));
    }
    machine_robot(see.screen);
    if (remote.robot >= ROBOT_DUETS) remote.second = 1;
    return robot_holds = robot(&see, remote.robot);
}
#endif

#define ANSWER(name, v) void n_##name(void) { R.r[2] = v; }
#define PORT ((u32)R.r[4])
// A player's own guitar or gamepad counts from its first press; the tests' buttons take over when they come.
static int tested;
static struct { int kind; u32 buttons; u8 sticks[4]; } pad[2];
int playing_with_gamepad(void) { return (pad[0].kind ? pad[0].kind : pad[1].kind) == 1; } // whoever is there
int playing_by_itself(void) { return remote.robot != 0; }
// Two play from what the two-player menu leads to until the main menu is back.
static int two_play(void) {
    static u32 was;
    static int two;
    const u32 screen = SCREEN;
    if (screen != was) {
        const char* const name = name_at(was = screen);
        if (!name) return two;
        if (!strcmp(name, "main_screen")) two = 0;
        else if (!strncmp(name, "multi_", 6) && strcmp(name, "multi_screen")) two = 1;
    }
    return two;
}
static void look(u32 port) {
    if (!port) machine_players(two_play());
    pad[port].kind = machine_pad((int)port, &pad[port].buttons, pad[port].sticks);
    if (remote.robot || remote.mash || remote.star || (port ? remote.buttons2 : remote.buttons)) tested = 1;
    else if (pad[port].kind && pad[port].buttons) tested = 0;
    if (tested) pad[port].kind = 0;
}
u32 pads_now(void) { // what either player holds or has pressed, while the game does not ask
    u32 b = remote.buttons, one;
    u8 sticks[4];
    for (int i = 0; i < 2; ++i) if (machine_pad(i, &one, sticks)) b |= one;
    return b;
}
// Asked before the game reads the second port, which it only does once told that something is there.
#define THERE ((PORT == 0 && (tested || machine_pad_there(0))) || (PORT == 1 && (remote.second || pad[1].kind || (!remote.robot && machine_pad_there(1)))))
ANSWER(scePadInit, 1) ANSWER(scePadPortOpen, 1) ANSWER(scePadGetReqState, 0) ANSWER(scePadInfoAct, 0) ANSWER(scePadInfoPressMode, 0)
ANSWER(scePadEnterPressMode, 0) ANSWER(scePadSetActAlign, 0) ANSWER(scePadSetActDirect, 0)
ANSWER(scePadGetState, THERE ? 6 : 0)
ANSWER(scePadInfoMode, !THERE ? 0 : R.r[6] == 1 || R.r[6] == 2 ? analogue[PORT] ? 7 : 4 : 1)
void n_scePadSetMainMode(void) { if (PORT < 2) analogue[PORT] = R.r[6] != 0; R.r[2] = 1; }
void n_scePadRead(void) {
    if (PORT < 2) look(PORT);
    if (!THERE) { R.r[2] = 0; return; }
    u8 sticks[4] = {128, 128, 128, 128};
    u32 buttons = (PORT ? remote.buttons2 : remote.buttons) | mash(PORT, sticks) | star(PORT);
    const u32 to = (u32)R.r[6], port = PORT;
    static int set_up;
    if (!port && SCREEN && !set_up) { set_up = 1; setup_begin(); }
    if (!port && remote.script && SCREEN) run_script();
#ifdef ROBOT
    if (!port) buttons |= robot_buttons();
    else if (remote.robot >= ROBOT_DUETS) buttons |= robot_holds & SELECT; // the two share their star power and have to ask for it together
#endif
    // The guitar holds "left" down at all times, which is how the game knows it.
    if (pad[port].kind) { buttons |= pad[port].buttons; memcpy(sticks, pad[port].sticks, sizeof sticks); }
    const u16 up = (u16)~(buttons | (pad[port].kind == 1 ? 0 : 0x8000));
    const u8 data[8] = {0, 0x73, (u8)(up >> 8), (u8)up, sticks[0], sticks[1], sticks[2], sticks[3]};
    memset(AT(to), 0, 32);
    memcpy(AT(to), data, sizeof data);
    R.r[2] = 32;
}
