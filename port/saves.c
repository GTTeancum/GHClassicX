// What is kept from one time to the next: GH2's own save, and how late the television and the speakers are.
// GH2 filled a buffer and wrote it to a memory card; here the buffer goes to the Xbox's hard drive, checked, and the
// one before it stays until the new one is whole. Its menus, their answers and its career are as they were.
//
// The two latenesses are milliseconds from the program to the player and back, as GH2's lag screen measured its one.
// GH2 has one number, below zero for a late player, which only moves when a strum counts. So the strums follow the
// picture, and the song's clock runs picture - sound ahead of what is heard, so that both arrive together.
#include "runtime.h"
#include "functions.h"
#include <stdio.h>
#include <stdlib.h>
#define A0 ((u32)R.r[4])
#define A1 ((u32)R.r[5])
#define A2 ((u32)R.r[6])
#define GIVE(v) (R.r[2] = (s32)(v))

// GH2's own
enum { SAVE_SIZE = 0x21c00, SAVE_BUFFER = 0x3e0000 - 23704, SAVE_VERSION = 0x3e0000 - 23784, SAVE_REPLACE = 0x3e0000 - 23660,
       OPTIONS = 0x3e0000 - 23832, SYNC_OFFSET = 60, SCREEN_NOW = 0x473860, CLOCKS = 0x51ee40 + 40, SCRIPT_TASK = 0x3f3510, SCRIPT_OF_TASK = 0x4c, DATA_BEGINS = 0x3d0000 };
enum { FINE = 0, FAILED = -104, DAMAGED = -105, THERE_IS_ONE = -120, NOTHING_THERE = -110 }; // ui/mem_card.dta
enum { INTEGER = 0, FLOAT = 1, SYMBOL = 5, ARRAY = 16, COMMAND = 17, PROPERTY = 19 }; // kinds of value in a script

struct Head { u32 magic, version, size, sum; };
enum { MAGIC = 0x53434847, VERSION = 1, WHOLE = SAVE_SIZE + sizeof(struct Head) };
static u32 sum_of(const u8* p, u32 n) {
    u32 h = 2166136261u;
    while (n--) h = (h ^ *p++) * 16777619u;
    return h;
}
// 0, or what is wrong
int load_checked(const char* name, void* to, u32 size) {
    struct Head h;
    int wrong = NOTHING_THERE;
    for (int older = 0; older < 2; ++older) {
        const int n = machine_saved(name, older, &h, sizeof h, to, size);
        if (n == -1) continue;
        if (n == (int)(sizeof h + size) && h.magic == MAGIC && h.version == VERSION && h.size == size && h.sum == sum_of(to, size)) {
            if (older) say("saves: %s was damaged, the one before it is taken\n", name);
            return 0;
        }
        wrong = DAMAGED;
    }
    return wrong;
}
int save_checked(const char* name, const void* from, u32 size) {
    const struct Head h = {MAGIC, VERSION, size, sum_of(from, size)};
    return machine_save(name, &h, sizeof h, from, size);
}

void n_MCGetInfo__FiRi(void) { // slot, &bytes free
    const u32 to = A1;
    if (to) S32(to) = (s32)machine_save_room();
    GIVE(machine_save_ready() && !playing_by_itself() ? FINE : -101); // no hard drive to write to: as if no card were in
}
void n_SaveData1__Fv(void) {
    const u32 from = U32(SAVE_BUFFER);
    struct Head h;
    if (!from || U32(from) != U32(SAVE_VERSION)) { GIVE(FINE); return; } // with everything unlocked by a cheat it saves nothing
    const int there = machine_saved(game_save(), 0, &h, sizeof h, 0, 0) != -1;
    if (there && !U32(SAVE_REPLACE)) { GIVE(THERE_IS_ONE); return; }
    const int ok = save_checked(game_save(), AT(from), SAVE_SIZE);
    say("saves: the game %s\n", ok ? "is saved" : "could NOT be saved");
    GIVE(ok ? FINE : FAILED);
}
void n_LoadData1__Fv(void) {
    const int wrong = load_checked(game_save(), AT(U32(SAVE_BUFFER)), SAVE_SIZE);
    say("saves: %s\n", !wrong ? "the game is loaded" : wrong == DAMAGED ? "the save is damaged" : "no save yet");
    GIVE(wrong);
}

// --- Lateness ---
static struct { s32 video, audio, asked; } late;
enum { LATEST = 850 }; // ms
static s32 kept[3];
static void late_known(void) {
    static int tried;
    if (tried) return;
    tried = 1;
    s32 v[3];
    if (load_checked("timing", v, sizeof v) == 0 && v[0] >= 0 && v[0] <= LATEST && v[1] >= 0 && v[1] <= LATEST) memcpy(&late, v, sizeof late);
    memcpy(kept, &late, sizeof kept);
    say("saves: picture %d ms late, sound %d ms, %s\n", late.video, late.audio, late.asked ? "as set" : "never set");
}
// GH2 takes both off the song's own clock. Slowed down in practice, less of the song goes by while the picture and the
// sound are on their way.
float song_pace = 1;
void n_SetSyncOffset__7Optionsf(void) {
    late_known();
    R.f[12] = (float)-late.video * song_pace;
    o_SetSyncOffset__7Optionsf();
}
void n___9BeatMatch(void) { // reads it for the song it begins
    late_known();
    song_pace = 1;
    if (U32(OPTIONS)) F32(U32(OPTIONS) + SYNC_OFFSET) = (float)-late.video;
    o___9BeatMatch();
}
void n_SetPracticeSpeed__9BeatMatchf(void) { // once the song is there, before it plays
    const float pace = R.f[12];
    o_SetPracticeSpeed__9BeatMatchf();
    if (pace > 0) song_pace = pace;
    if (!U32(OPTIONS)) return;
    F32(U32(OPTIONS) + SYNC_OFFSET) = (float)-late.video * song_pace; // the same setting, so nothing to save
    R.r[4] = (s32)U32(OPTIONS);
    n_SetSyncOffset__7Optionsf(); // and on to those who play
}
// --- How the strums of a song sat on its notes, for the log ---
// Two early or late readings can both be believed for eleven strums, not for a song's hundreds. Nothing of the game's is touched.
enum { STRUMS = 2048, ROW = 10, FAR_OFF = 250, NOW = 164, PLAYER = 12, NOTES = 4, FIRST = 8, LAST = 12, NOTE = 16, SYNC = 40 };
static struct { s16 off[STRUMS]; int n, all; float now; u32 player; char row[256]; int in_row, at; s32 before; } swung;
static int nearest(const u8* note, int notes, float ms) { // the notes are in order
    int low = 0, high = notes;
    while (low < high) { const int mid = (low + high) / 2; if (*(const float*)(note + mid * NOTE) < ms) low = mid + 1; else high = mid; }
    if (low == notes || (low && ms - *(const float*)(note + (low - 1) * NOTE) < *(const float*)(note + low * NOTE) - ms)) --low;
    return low;
}
static void row_said(void) {
    if (swung.in_row) say("strums, ms into the song and off the note:%s\n", swung.row);
    swung.in_row = swung.at = 0;
}
static void moves_said(void);
static void strums_said(void) {
    row_said();
    moves_said();
    const int n = swung.n;
    if (n >= 8) {
        for (int i = 1; i < n; ++i) { // in order; what is sorted already stays, and the next strums go behind it
            const s16 v = swung.off[i];
            int k = i;
            for (; k && swung.off[k - 1] > v; --k) swung.off[k] = swung.off[k - 1];
            swung.off[k] = v;
        }
        say("strums: %d, %d of them near a note; the middle one %d ms late, half of them from %d to %d; picture set %d, sound %d\n",
            swung.all, n, swung.off[n / 2], swung.off[n / 4], swung.off[n * 3 / 4], late.video, late.audio);
    }
}
static void strummed(u32 watcher) {
    const u32 list = U32(watcher + NOTES), from = U32(list + FIRST), to = U32(list + LAST);
    if (swung.player || to <= from || (to - from) / NOTE > 20000) return;
    const float ms = swung.now + F32(watcher + SYNC); // as the game judges it
    if ((s32)ms < swung.before - 1000) { strums_said(); swung.n = swung.all = 0; } // begun again
    swung.before = (s32)ms;
    const u8* const note = AT(from);
    const int notes = (int)((to - from) / NOTE), i = nearest(note, notes, ms);
    const float off = ms - *(const float*)(note + i * NOTE);
    ++swung.all;
    if (off > FAR_OFF || off < -FAR_OFF) return;
    if (swung.n < STRUMS) swung.off[swung.n++] = (s16)off;
    const int wrote = snprintf(swung.row + swung.at, sizeof swung.row - swung.at, " %d%+d", (int)ms, (int)off);
    if (wrote > 0 && wrote < (int)sizeof swung.row - swung.at) swung.at += wrote;
    if (++swung.in_row == ROW) row_said();
}
// The bar itself, whatever the game made of it: which way, when in the song, how long it was touched, how long after the last.
static struct { u32 bits; int known[2], in_row, at; float began[2], gap[2], ended; char row[256]; } moved;
static void moves_said(void) {
    if (moved.in_row) say("bar, U or D, ms into the song, held, since the last:%s\n", moved.row);
    moved.in_row = moved.at = 0;
}
static void bar_heard(float ms) {
    u32 ago, bits;
    while (machine_bar(&ago, &bits)) {
        const float at = ms - (float)ago;
        for (int k = 0; k < 2; ++k) {
            const u32 one = 1u << k;
            if (ago > 500) moved.known[k] = 0; // from a menu, or from before a pause
            else if (bits & ~moved.bits & one) { moved.known[k] = 1; moved.began[k] = at; moved.gap[k] = at - moved.ended; }
            else if (moved.bits & ~bits & one) {
                if (moved.known[k]) {
                    const float gap = moved.gap[k] > 9999 || moved.gap[k] < -9999 ? 9999 : moved.gap[k];
                    const int wrote = snprintf(moved.row + moved.at, sizeof moved.row - moved.at, " %c%d/%d/%d", k ? 'D' : 'U', (int)moved.began[k], (int)(at - moved.began[k]), (int)gap);
                    if (wrote > 0 && wrote < (int)sizeof moved.row - moved.at) moved.at += wrote;
                    if (++moved.in_row == ROW) moves_said();
                }
                moved.known[k] = 0;
                moved.ended = at;
            }
        }
        moved.bits = bits;
    }
}
void n_Swing__11BeatMatcherib(void) {
    swung.now = F32(A0 + NOW);
    swung.player = U32(A0 + PLAYER);
    o_Swing__11BeatMatcherib();
}
void n_Swing__22GuitarTrackWatcherImplib(void) { strummed(A0); o_Swing__22GuitarTrackWatcherImplib(); }
void n_Swing__22JoypadTrackWatcherImplib(void) { strummed(A0); o_Swing__22JoypadTrackWatcherImplib(); }

// Taken up over a second from where the music starts: the clock never goes back, and a song waits for a time before its start.
static void song_ms(u32 self) {
    if (late.video == late.audio) return;
    static int running;
    static float from;
    const u32 state = U32(U32(U32(self + 52) + 8) + 12) + 76;
    if (U32(state) != 4 && U32(state) != 5) { running = 0; return; }
    if (!running) { running = 1; from = R.f[0]; }
    float in = (R.f[0] - from) / 1000;
    in = in < 0 ? 0 : in > 1 ? 1 : in;
    R.f[0] += in * (float)(late.video - late.audio) * song_pace;
}
void n_GetSongMs__13PlayerMatcher(void) {
    const u32 self = A0;
    o_GetSongMs__13PlayerMatcher();
    song_ms(self);
    bar_heard(R.f[0]);
}

// The crowd's clap in star power is timed by that clock and heard with the music, so it has to set off as much sooner.
static int plays_sound(u32 array, int depth) {
    if (!array || depth > 8) return 0;
    for (int i = 0, n = S16(array + 8); i < n; ++i) {
        const u32 value = U32(U32(array) + i * 8), type = U32(U32(array) + i * 8 + 4);
        if (type == SYMBOL && value && !strcmp((const char*)AT(value), "play_sfx")) return 1;
        if ((type == ARRAY || type == COMMAND || type == PROPERTY) && plays_sound(value, depth + 1)) return 1;
    }
    return 0;
}
void n_AddTask__7TaskMgrP4TaskQ24Task5Unitsf(void) { // task, units, delay
    if (late.video != late.audio && R.r[6] == 1 && U32(A1) == SCRIPT_TASK && plays_sound(U32(A1 + SCRIPT_OF_TASK), 0)) {
        const u32 clocks = U32(CLOCKS), beats = clocks + 20;
        const float beat = F32(beats + 12) - F32(beats + 16), second = F32(clocks + 12) - F32(clocks + 16);
        if (beat > 0 && second > 0) {
            const float sooner = R.f[12] - (float)(late.audio - late.video) / 1000 * beat / second;
            R.f[12] = sooner > 0 ? sooner : 0;
        }
    }
    o_AddTask__7TaskMgrP4TaskQ24Task5Unitsf();
}

// --- The set-up screen (setup.dta) ---
static int came_from; // the start of the game, the video settings, or those of the pause menu
// How late the strums came, in ms. A television or a long way for the sound can take most of a second, while nobody
// strums much ahead: so a strum belongs to the last beat before it, or to one that comes within the next 0.2 s.
// The one in the middle says where they gather; those near it are averaged, and there must be enough of them.
enum { NO_READING = -500, AHEAD = 200, NEAR = 90, ENOUGH = 6 };
static int lateness(const float* hit, int hits, const float* beat, int beats, float apart) {
    int found[32], n = 0, sum = 0, near = 0;
    for (int i = 0; i < hits && n < 32; ++i)
        for (int k = beats - 1; k >= 0; --k) {
            const int ms = (int)((hit[i] - beat[k]) * 1000);
            if (ms < -AHEAD) continue;
            if (ms < (int)(apart * 1000) - AHEAD) {
                int at = n++;
                for (; at && found[at - 1] > ms; --at) found[at] = found[at - 1];
                found[at] = ms;
            }
            break;
        }
    say("setup: %d strums for %d beats, late by", hits, beats);
    for (int i = 0; i < n; ++i) say(" %d", found[i]);
    for (int i = 0; i < n; ++i) if (abs(found[i] - found[n / 2]) <= NEAR) { sum += found[i]; ++near; }
    const int late = near >= ENOUGH && sum / near <= LATEST ? sum / near : NO_READING;
    say(": %d\n", late);
    return late;
}
struct Value { u32 value, type; };
static struct Value argument(u32 array, int i) {
    struct Value v = {0, INTEGER};
    if (i >= S16(array + 8)) return v;
    R.r[4] = (s32)(U32(array) + i * 8);
    f_002b7d38();
    v.value = U32((u32)R.r[2]);
    v.type = U32((u32)R.r[2] + 4);
    return v;
}
static int is(struct Value v, const char* word) { return v.type == SYMBOL && v.value && !strcmp((const char*)AT(v.value), word); }
void n_Handle__8LagPanelP9DataArrayb(void) { // answer, panel, message
    const u32 to = A0, message = A2, name = S16(message + 8) > 1 ? U32(U32(message) + 8) : 0;
    const int games = name && !strcmp((const char*)AT(name), "games");
    if (S16(message + 8) < 3 || U32(U32(message) + 12) != SYMBOL || !name || (!games && strcmp((const char*)AT(name), "latency"))) { o_Handle__8LagPanelP9DataArrayb(); return; }
    const u32 sp = R.sp;
    if (games) {
        struct Value answer = {0, INTEGER};
        const struct Value which = argument(message, 3); // the word in front of it is never one to work out
        if (!game_answer(U32(U32(message) + 16), which.type == SYMBOL ? which.value : 0, message, &answer.value, &answer.type)) say("games: asked for what is not known\n");
        R.sp = sp;
        U32(to) = answer.value;
        U32(to + 4) = answer.type;
        GIVE(to);
        return;
    }
    const struct Value what = argument(message, 2), which = argument(message, 3);
    s32* const one = is(which, "video") ? &late.video : is(which, "audio") ? &late.audio : 0;
    struct Value answer = {0, INTEGER};
    late_known();
    if (is(what, "from")) answer.value = came_from;
    else if (is(what, "gamepad")) answer.value = playing_with_gamepad(); // it has no strum bar: A will do
    else if (is(what, "get") && one) answer.value = *one;
    else if (is(what, "set") && one) {
        const struct Value v = argument(message, 4);
        const s32 ms = v.type == FLOAT ? (s32)ps2_float(v.value) : (s32)v.value;
        *one = ms < 0 ? 0 : ms > LATEST ? LATEST : ms;
        say("setup: %s is %d ms\n", one == &late.video ? "picture" : "sound", *one);
        answer.value = *one;
    } else if (is(what, "at") && one) { // in a round of 0.733 s: the note lands 0.6 s after it sets off, the click is there at once
        float at = (one == &late.audio ? .6f : 0) - (float)*one / 1000;
        if (at < 0) at += .733f;
        answer.value = ps2_bits(at);
        answer.type = FLOAT;
    } else if (is(what, "reading")) { // strums, beats, seconds from one beat to the next: ms late, or none could be told
        const struct Value hits = argument(message, 3), beats = argument(message, 4), apart = argument(message, 5);
        answer.value = (u32)NO_READING;
        if (hits.type == ARRAY && beats.type == ARRAY && apart.type == FLOAT) {
            float at[2][32];
            int n[2];
            for (int k = 0; k < 2; ++k) {
                const u32 list = k ? beats.value : hits.value;
                n[k] = S16(list + 8) < 32 ? S16(list + 8) : 32;
                for (int m = 0; m < n[k]; ++m) at[k][m] = F32(U32(list) + m * 8);
            }
            answer.value = (u32)lateness(at[0], n[0], at[1], n[1], ps2_float(apart.value));
        }
    } else if (is(what, "keep")) {
        late.asked = 1;
        if (memcmp(kept, &late, sizeof kept)) {
            memcpy(kept, &late, sizeof kept);
            say("saves: picture %d ms late, sound %d ms: %s\n", late.video, late.audio, save_checked("timing", kept, sizeof kept) ? "kept" : "could NOT be kept");
        }
        if (U32(OPTIONS)) { R.r[4] = (s32)U32(OPTIONS); R.f[12] = 0; n_SetSyncOffset__7Optionsf(); } // for a song that is being played
    }
    R.sp = sp;
    U32(to) = answer.value;
    U32(to + 4) = answer.type;
    GIVE(to);
}

static const char setup[] =
#include "setup.h"
;
static u32 setup_screen, pause_setup_screen;
static const char* name_of(u32 screen) {
    if (screen < DATA_BEGINS || screen > MEMORY_SIZE - 64) return "";
    const u32 text = U32(screen + 20);
    return text >= DATA_BEGINS && text < MEMORY_SIZE - 64 ? (const char*)AT(text) : "";
}
void setup_begin(void) { // once, when the first screen is up and scripts can be run
    u32 made[8];
    const int n = run_quietly(setup, made, 8);
    games_begin();
    late_known();
    if (n != 3) { say("setup: the screens could not be made, %d\n", n); return; }
    setup_screen = made[1];
    pause_setup_screen = made[2];
    say("setup: %s, %s\n", name_of(setup_screen), name_of(pause_setup_screen));
}
void n_GotoScreen__9UIManagerP8UIScreenbT2(void) { // this, screen, ...
    strums_said();
    const char* to = name_of(A1);
    if (A1) {
        const s64 kept_r[4] = {R.r[4], R.r[5], R.r[6], R.r[7]};
        const s32 other = game_screen(name_of(U32(SCREEN_NOW)), to, A1);
        if (other == -1) return;
        for (int i = 0; i < 4; ++i) R.r[4 + i] = kept_r[i];
        if (other) R.r[5] = other;
    }
    if (setup_screen && A1) {
        const char* at = name_of(U32(SCREEN_NOW));
        if (!strcmp(to, "lag_screen")) { came_from = 1; R.r[5] = (s32)setup_screen; }
        else if (!strcmp(to, "pause_lag_screen")) { came_from = 2; R.r[5] = (s32)pause_setup_screen; }
        else if (!strcmp(to, "splash_screen") && !late.asked && !playing_by_itself() && (!strcmp(at, "guitar_help_screen") || !strcmp(at, "cut_scene_screen"))) {
            came_from = 0;
            R.r[5] = (s32)setup_screen;
        }
    }
    o_GotoScreen__9UIManagerP8UIScreenbT2();
}

// --- What GH2 says about its memory card, said about the Xbox's hard drive ---
#ifndef PS2_HOST
static const char* const words[][2] = {
    {"mc_title_error", "save error"},
    {"bootup_caution_ps2", "Caution! Guitar Hero II uses an Autosave feature. Continue without saving?"},
    {"bootup_caution_nodata_ps2", "Caution! No Guitar Hero II save data found on the Xbox hard disk. Continue without saving?"},
    {"bootup_corrupt_data_ps2", "The Guitar Hero II save data on the Xbox hard disk is damaged and cannot be used. Replace the damaged file and create a new save file?"},
    {"bootup_create_save_ps2", "Creating Guitar Hero II save file on the Xbox hard disk. Please don't turn off your Xbox console."},
    {"bootup_create_save_check_ps2", "No Guitar Hero II save data present on the Xbox hard disk. Guitar Hero II uses an Autosave feature. Do you want to create a save file now?"},
    {"bootup_create_save_no_space_ps2", "Insufficient space on the Xbox hard disk. Free some space from the Xbox Dashboard. Continue without saving?"},
    {"bootup_nocard_ps2", "The Xbox hard disk is not available. Guitar Hero II uses an Autosave feature. Do you want to start the game without saving?"},
    {"bootup_nospace_ps2", "Insufficient space on the Xbox hard disk. Free some space from the Xbox Dashboard. Continue without saving?"},
    {"bootup_replace_save_check_ps2", "A Guitar Hero II save file already exists on the Xbox hard disk. Select REPLACE to create a brand new save file, or LOAD to use that save data."},
    {"bootup_save_card_removed_ps2", "The Xbox hard disk is not available. Do you want to start the game without saving?"},
    {"bootup_space_check_failed_ps2", "Insufficient space on the Xbox hard disk. Do you want to start the game without saving?"},
    {"different_card_ps2", "The status of the Xbox hard disk has changed.  Data may be overwritten.  Proceed with save?"},
    {"file_exists_error_ps2", "Guitar Hero II data already exists on the Xbox hard disk. Overwrite previous data?"},
    {"load_loading_ps2", "Loading Guitar Hero II data from the Xbox hard disk. Please don't turn off your Xbox console."},
    {"mc_card_removed_error_ps2", "LOAD FAILED: The Xbox hard disk is not available. Try loading again?"},
    {"mc_checking_ps2", "Checking the Xbox hard disk. Please don't turn off your Xbox console."},
    {"mc_corrupt_error_ps2", "LOAD FAILED: The Guitar Hero II save data on the Xbox hard disk is damaged. Try loading again?"},
    {"mc_nocard_error_ps2", "The Xbox hard disk is not available. Try loading again?"},
    {"mc_nodata_error_ps2", "No Guitar Hero II save data on the Xbox hard disk. Try loading again?"},
    {"mc_load_confirm_ps2", "WARNING: \nIf you load data from the Xbox hard disk, you will lose your current game progress. Continue with load?"},
    {"mc_save_confirm_ps2", "WARNING: Saving will overwrite any existing Guitar Hero II data on the Xbox hard disk. Are you sure you want to save?"},
    {"no_card_error_ps2", "SAVE ERROR: The Xbox hard disk is not available. Do you wish to continue the game without saving?"},
    {"no_space_error_ps2", "SAVE ERROR: Insufficient space on the Xbox hard disk. Do you want to continue without saving?"},
    {"pre_delete_confirm_ps2", "Before deleting a band, your current progress must be saved to the Xbox hard disk.  Any existing Guitar Hero II data may be overwritten."},
    {"save_error_ps2", "SAVE ERROR: Data was not saved successfully to the Xbox hard disk. Retry or Continue without saving?"},
    {"save_saving_ps2", "Saving Guitar Hero II data to the Xbox hard disk. Please don't turn off your Xbox console."},
};
// The words, with the name of the game that is played. They are kept, as the game's own are.
static const char* spoken(unsigned i) {
    static char* said[sizeof words / sizeof *words];
    static const char named[] = "Guitar Hero II";
    const char* const title = game_title();
    if (!said[i]) {
        const unsigned room = (unsigned)strlen(words[i][1]) + 2 * (unsigned)strlen(title) + 1;
        char* to = said[i] = malloc(room);
        if (!to) return words[i][1];
        for (const char* from = words[i][1]; *from;) {
            const int name = !strncmp(from, named, sizeof named - 1) && to + strlen(title) < said[i] + room - strlen(from);
            if (name) { memcpy(to, title, strlen(title)); to += strlen(title); from += sizeof named - 1; }
            else *to++ = *from++;
        }
        *to = 0;
    }
    return said[i];
}
#endif
void n_Localize__C6LocaleG6Symbolb(void) { // this, word
#ifndef PS2_HOST // where the program's own text has an address the game can read
    const char* word = A1 ? (const char*)AT(A1) : "";
    if (!strcmp(word, "ghc_more_songs")) { GIVE((u32)games_next()); return; } // games.dta
    const u32 n = (u32)strlen(word);
    if ((n > 4 && !strcmp(word + n - 4, "_ps2")) || !strncmp(word, "mc_title", 8) || !strncmp(word, "ghc_", 4))
        for (unsigned i = 0; i < sizeof words / sizeof *words; ++i)
            if (!strcmp(words[i][0], word)) { GIVE((u32)spoken(i)); return; }
#endif
    o_Localize__C6LocaleG6Symbolb();
}
