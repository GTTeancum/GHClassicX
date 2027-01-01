// What the machine underneath provides to GH2's code.
#pragma once
#include "ps2.h"

// The PS2 kernel owns everything below 1 MB and the game never touches it.
// This is the only place that hands any of it out. On the Xbox only the first
// 64 KB of it exist; from there on the Xbox's own program lies (xbox.c).
enum {
    CODE = 0x100000, CODE_END = 0x3d9000, // the PS2's own machine code, not kept on the Xbox
    KERNEL_ARGUMENT = 0xff00, // the program's own name, 64 bytes
    MEMORY_SIZE = 32 << 20,
    STACK_SIZE = 0x80000,      // what the original start-up code asks for
    HEAP_START = 0x5374b4,     // end of the program, from the same code
    HEAP_END = MEMORY_SIZE - STACK_SIZE,
};

extern struct Clock { float ms; u64 at; } song_clock; // what the song clock said when last asked
extern float song_pace; // how much of the song goes by in a second: less than 1 when practice is slowed down
void say(const char* format, ...);
_Noreturn void fail(const char* format, ...);
const char* function_name(u32 address);

// What the machine does: xbox.c.
void machine_start(void);
void machine_print(const char* text, unsigned size);
_Noreturn void machine_stop(int code);
u64 machine_ticks(void); // 294.912 MHz
void machine_wait_frame(void);
unsigned machine_memory_wanted(void); // still to be set aside for the game
unsigned record_memory_wanted(void); // and for recording
void machine_tidy(void); // give what is no longer used back to the system
void graphics_tidy(void);
void* machine_keep(unsigned size); // memory of the machine's own, for good
void* for_the_system(void* p); // the address the kernel and the hardware know memory of ours by
int machine_wide(void); // as set in the Xbox's own menu
int machine_progressive(int want); // switch to it, or -1 to ask
int machine_open(const char* name, u64* size);
int machine_read(int file, u64 at, void* to, unsigned size);
void machine_close(int file);
// The Xbox's save folder. A file is two parts, read or written together; the one before it is kept as the older.
int machine_save_ready(void);
u32 machine_save_room(void); // bytes free, as far as the game can count
int machine_saved(const char* name, int older, void* head, unsigned head_size, void* rest, unsigned rest_size); // bytes read; -1 there is none
int machine_save(const char* name, const void* head, unsigned head_size, const void* rest, unsigned rest_size);
// A guitar or gamepad in the player's socket: 0 none, 1 gamepad, 2 guitar; buttons and sticks as the PS2 has them.
int machine_pad(int player, u32* buttons, u8 sticks[4]);
int machine_pad_there(int player);
int machine_bar(u32* ago, u32* bits); // player 1's strum bar, for the log
void machine_players(int two); // who has which, once a picture
void setup_begin(void); // saves.c
int load_checked(const char* name, void* to, u32 size); // saves.c: 0, or what is wrong
int save_checked(const char* name, const void* from, u32 size); // whether it is kept
int run_quietly(const char* text, u32* last, int most); // remote.c: the objects its lines made
int playing_with_gamepad(void);
int playing_by_itself(void); // a test, which knows its way without a save and must not touch the player's
u8* load_whole(const char* name, u32* size); // of any size, to be freed; 0 when there is none
// games.c: what the other games bring to GH2.
int movie_answer(u32 what, u32 message, u32* value, u32* type); // movies.c
int packs_movie(int nth, char* token, unsigned room); // packs.c: 0 past the last
int packs_film(const char* name, int* file, u64* at, u64* size);
u32 pads_now(void); // remote.c
void games_begin(void);
void games_draw(void); // before each picture
int game_places(const char* name, const char* in[3]);
s32 game_screen(const char* from, const char* to, u32 screen);
const char* games_set(void); // the song list that is shown
int game_answer(u32 what, u32 which, u32 message, u32* value, u32* type); // names
// careers.c: GH2's career is number 0, the guests' follow.
int careers(void);
const char* career_name(int c);
const char* career_title(int c);
u32 career_set(int c); // its songs, as the installer lists them
int career_on(void); // the one being played
int career_is(const char* name); // whether that is it
int career_songs(void); // how many it has
int career_ends_with(u32 song);
int career_beaten(const char* name, void (*how)(void), u32 hard);
int career_goes(const char* from, const char* to);
int career_answer(u32 what, u32 which, u32 message, u32* value, u32* type);
const char* career_front(const char* name); // where a file is looked for before all else, or 0
const char* career_word(const char* token); // its own text for one of GH2's, or 0
void careers_save(void);
int second_part(u32 song);
int added_size(const char* name); // kernel.c: of a file of the installer's library, or -1
int added_read(const char* name, u32 at, void* to, u32 size);
int packs_find(const char* name, int (*size_of)(const char* name), int (*read)(const char* name, u32 at, void* to, u32 size), u32* part, u32* at, u32* size); // packs.c: 0 not theirs, 1 a part of theirs, 2 a part of GH2's own archives
int packs_size(const char* name);
u32 packs_part_size(u32 part);
int packs_read(u32 part, u64 at, void* to, u32 size);
void packs_settled(void);
int packs_song_venue(const char* song, char* to, unsigned room);
int packs_venue(int nth, char* token, unsigned room, const char** name, const char** of);
const char* packs_venue_like(const char* token);
u32 game_word(const char* text); // careers.c: the game's own of it, in its memory
int packs_lent(const char* name, char* to, unsigned room);
enum { CAMERA_KINDS = 32 }; // who (all, guitar, singer, bass, drums, guitar and singer, bass and singer, bass and guitar), four of each: far, near, close, from behind
void camera_shot(int kind); // camera.c
int machine_list(const char* what, int nth, char* name, unsigned room); // files beside the game, by a pattern
void machine_drop(void* kept);
// One read at a time goes on while the game does, as the disc drive did it.
void machine_read_later(int file, u64 at, void* to, unsigned size);
int machine_reading(int wait);
void* machine_thread(void (*entry)(void));
void machine_switch(void* thread);
void* machine_current(void);
void machine_float_mode(void);
