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
void say(const char* format, ...);
_Noreturn void fail(const char* format, ...);
const char* function_name(u32 address);

// One per machine: pc.c and xbox.c.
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
// One read at a time goes on while the game does, as the disc drive did it.
void machine_read_later(int file, u64 at, void* to, unsigned size);
int machine_reading(int wait);
void* machine_thread(void (*entry)(void));
void machine_switch(void* thread);
void* machine_current(void);
void machine_float_mode(void);
