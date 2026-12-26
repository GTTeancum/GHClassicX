// Runs GH2's code on this PC without a screen, to find faults quickly.
#include "runtime.h"
#include "sound.h"
#include <windows.h>
#include <dbghelp.h>
#include <stdio.h>
#include <stdlib.h>

unsigned char* ps2_base;
static LARGE_INTEGER began, rate;
static HANDLE handles[32];
static u64 deadline;
static unsigned frames;

const char* function_name(u32 a) {
    static char text[200];
    static char* all;
    if (!all) {
        FILE* f = fopen("build/port/gen/names.txt", "rb");
        all = calloc(1, 4 << 20);
        fread(all, 1, (4 << 20) - 1, f);
        fclose(f);
    }
    char key[12];
    sprintf(key, "%08x ", a);
    char* p = strstr(all, key);
    if (!p) return key[0] ? "?" : "";
    sscanf(p + 9, "%190[^\r\n]", text);
    return text;
}
void machine_print(const char* text, unsigned n) { fwrite(text, 1, n, stdout); }
static void trace(CONTEXT c) {
    // Walk the native stack and name each translated function on it.
    for (int n = 0; n < 40 && c.Rip; ++n) {
        DWORD64 image;
        const DWORD64 at = c.Rip;
        PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(at, &image, 0);
        if (!f) break;
        const DWORD64 start = image + f->BeginAddress;
        for (unsigned i = 0; i < ps2_entry_count; ++i)
            if ((DWORD64)ps2_entries[i].code == start) { printf("  %08x %s\n", ps2_entries[i].address, function_name(ps2_entries[i].address)); break; }
        void* data; DWORD64 frame;
        RtlVirtualUnwind(0, image, at, f, &c, &data, &frame, 0);
    }
}
void machine_stop(int code) {
    CONTEXT c;
    RtlCaptureContext(&c);
    if (code) trace(c);
    printf("%u frames waited\n", frames);
    fflush(stdout);
    ExitProcess(code);
}
static LONG CALLBACK fault(EXCEPTION_POINTERS* e) {
    if (e->ExceptionRecord->ExceptionCode < 0xc0000000) return EXCEPTION_CONTINUE_SEARCH;
    printf("FAULT %08lx at game address %llx\n", e->ExceptionRecord->ExceptionCode,
           e->ExceptionRecord->NumberParameters > 1 ? (u64)e->ExceptionRecord->ExceptionInformation[1] - (u64)ps2_base : 0);
    trace(*e->ContextRecord);
    fflush(stdout);
    ExitProcess(2);
}
u64 machine_ticks(void) {
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    const u64 real = (u64)((double)(t.QuadPart - began.QuadPart) * 294912000.0 / rate.QuadPart);
    if (deadline && real > deadline) { deadline = 0; say("time limit reached\n"); machine_stop(3); }
    // The game's clock follows the pictures, so runs repeat and go faster than life.
    static u64 asked;
    const u64 now = (u64)frames * 4915200 + ++asked * 40;
    return now;
}
void pc_sound(void);
// Lines of "<picture> <buttons in hex> [player 2's]" or "<picture> {script}", in order; "q" ends it.
extern volatile struct { u32 buttons, script; char line[504]; u32 second, buttons2, mash, mashed, star, robot; } remote;
static FILE* steps;
static void step(void) {
    static char line[600];
    static u32 at;
    if (!steps) return;
    for (;;) {
        if (!at) {
            if (!fgets(line, sizeof line, steps)) { steps = 0; return; }
            at = (u32)atoi(line);
            if (!at) continue;
        }
        if ((u32)frames < at || remote.script) return;
        char* what = strchr(line, ' ');
        if (what && what[1] == 'q') machine_stop(0);
        else if (what && what[1] == '{') { snprintf((char*)remote.line, sizeof remote.line, "%s", what + 1); remote.script = 1; }
        else if (what) { // a second number: a second guitar is there from then on
            char* more;
            remote.buttons = strtoul(what + 1, &more, 16);
            if (*more == ' ') { remote.buttons2 = strtoul(more, 0, 16); remote.second = 1; }
        }
        at = 0;
    }
}
void machine_wait_frame(void) { ++frames; step(); pc_sound(); }
static const char* disc = "build/installer/Guitar Hero Classic X"; // the folder the installer made
int machine_open(const char* name, u64* size) {
    char path[300];
    snprintf(path, sizeof path, "%s/%s", disc, name);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (h == INVALID_HANDLE_VALUE) return -1;
    GetFileSizeEx(h, (LARGE_INTEGER*)size);
    for (int i = 0; i < 32; ++i) if (!handles[i]) { handles[i] = h; return i; }
    CloseHandle(h);
    return -1;
}
int machine_read(int f, u64 at, void* to, unsigned size) {
    OVERLAPPED o = {.Offset = (DWORD)at, .OffsetHigh = (DWORD)(at >> 32)};
    DWORD got = 0;
    return ReadFile(handles[f], to, size, &got, &o) ? (int)got : -1;
}
int machine_wide(void) { return 0; }
int machine_progressive(int want) { return want > 0; }
void machine_read_later(int f, u64 at, void* to, unsigned size) {
    const int got = machine_read(f, at, to, size);
    if (got < 0) fail("the archive could not be read");
    memset((u8*)to + got, 0, size - got);
}
int machine_reading(int wait) { (void)wait; return 0; }
void machine_close(int f) { CloseHandle(handles[f]); handles[f] = 0; }
static void CALLBACK begin(void* entry) { ((void (*)(void))entry)(); }
void* machine_thread(void (*entry)(void)) { return CreateFiber(1 << 20, begin, entry); }
void machine_switch(void* t) { SwitchToFiber(t); }
void* machine_current(void) { return GetCurrentFiber(); }
void machine_float_mode(void) { _mm_setcsr(0x1f80 | 0x6000 | 0x8000); }

void game_start(void);
int main(int argc, char** argv) {
    setvbuf(stdout, 0, _IOFBF, 1 << 16);
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&began);
    deadline = 294912000ull * (argc > 1 ? atoi(argv[1]) : 20);
    // The game's 4 GB begin where this program's do (pc.sh places it), so that the game can be handed what the program
    // itself holds, as on the Xbox.
    ps2_base = (unsigned char*)((uintptr_t)&ps2_base & ~0xffffffffull);
    if (!ps2_base || !VirtualAlloc(ps2_base, MEMORY_SIZE, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) ||
        !VirtualAlloc(ps2_base + 0x70000000, 0x4000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) { printf("the game's memory is taken\n"); return 1; }
    FILE* f = fopen("build/port/image.bin", "rb");
    fread(ps2_base + 0x100000, 1, MEMORY_SIZE - 0x100000, f);
    fclose(f);
    AddVectoredExceptionHandler(1, fault);
    if (argc > 2 && !(steps = fopen(argv[2], "r"))) { printf("no %s\n", argv[2]); return 1; }
    remote.robot = 1; // it knows its way without a save (remote.c)
    sound_start();
    ConvertThreadToFiber(0);
    game_start();
    machine_stop(0);
}

// --- No graphics chip here: count what would be drawn ---
#include "gpu.h"
#include <math.h>
struct Block { u32 bytes; u32 unused[3]; }; // what follows is on 16 bytes, as the chip's memory is
static struct { u32 pictures, draws, triangles, copies, targets, bad; u64 bytes; } shown;
struct Block* gpu_allocate(u32 n) {
    struct Block* b = calloc(1, sizeof *b + n);
    b->bytes = n;
    shown.bytes += n;
    return b;
}
void gpu_free(struct Block* b) { if (b) { shown.bytes -= b->bytes; free(b); } }
void* gpu_memory(struct Block* b) { return b + 1; }
u32 gpu_place(const struct Block* b) { return b != 0; }
struct Faces* gpu_faces(const u16* corners, u32 count) {
    struct Faces* f = calloc(1, sizeof *f + count * 2);
    *f = (struct Faces){.corners = (u16*)(f + 1), .count = count, .sent = count, .users = 1};
    memcpy(f->corners, corners, count * 2);
    for (u32 i = 0; i < count; ++i) if (corners[i] > f->most) f->most = corners[i];
    return f;
}
void gpu_let_go(struct Faces* f) { if (f && !--f->users) free(f); }
u8 gpu_idle;
u32 gpu_left_out, gpu_who, gpu_crowd[4];
volatile u32 gpu_trial;
int gpu_keeping(void) { return 0; }
void gpu_cut(void) {}
void gpu_layers(const struct Mesh* m, struct State* s, struct State* next, int own_colours, float alpha) {}
void* machine_keep(unsigned size) { return calloc(1, size); }
void gpu_begin(const float c[4]) { (void)c; }
void gpu_end(void) {
    if (++shown.pictures % 60) return;
    say("picture %u: %u draws, %u triangles, %u copies, %u targets, %u with bad numbers, %u KB\n", shown.pictures, shown.draws / 60, shown.triangles / 60,
        shown.copies, shown.targets, shown.bad, (u32)(shown.bytes >> 10));
    shown.draws = shown.triangles = shown.copies = shown.targets = shown.bad = 0;
}
void gpu_clear_depth(void) {}
void gpu_window(float x, float y, float w, float h) { (void)x; (void)y; (void)w; (void)h; }
void gpu_target(struct Image* t) { if (t) ++shown.targets; }
void gpu_copy_screen(struct Image* t, int x, int y) { (void)t; (void)x; (void)y; ++shown.copies; }
void gpu_draw(const struct Mesh* m, const struct Constants* c, const struct State* s) {
    const float* k = (const float*)c;
    ++shown.draws;
    shown.triangles += m->count / 3;
    for (int i = s->bones ? 0 : 48; i < 108; ++i) if (!isfinite(k[i])) { ++shown.bad; break; }
}

// --- Sound goes to a file if SOUND names one, 1/60 s for each picture ---
#include "sound.h"
void machine_lock(void) {}
void machine_unlock(void) {}
void machine_tidy(void) {}
void* sound_memory(unsigned n, int for_good) { (void)for_good; return calloc(1, n); }
static u64 heard;
u64 machine_heard(void) { return heard; }
void pc_sound(void) {
    static FILE* out;
    static s16 piece[800 * 2];
    if (!out && getenv("SOUND")) out = fopen(getenv("SOUND"), "wb");
    sound_render(piece, 800);
    heard += 800;
    if (out) fwrite(piece, 1, sizeof piece, out);
}

int machine_save_ready(void) { return 0; } // saving and controllers are the Xbox's
void machine_again(void) { exit(0); }
u32 machine_save_room(void) { return 0; }
int machine_saved(const char* name, int older, void* head, unsigned head_size, void* rest, unsigned rest_size) { return -1; }
int machine_save(const char* name, const void* head, unsigned head_size, const void* rest, unsigned rest_size) { return 0; }
int machine_pad(int player, u32* buttons, u8 sticks[4]) { return 0; }
int machine_pad_there(int player) { return !player; }
int machine_bar(u32* ago, u32* bits) { return 0; }
void machine_players(int two) {}
