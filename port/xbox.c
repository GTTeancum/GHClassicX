// The Xbox underneath GH2's code.
#include "runtime.h"
#include "gpu.h"
#include "sound.h"
#include <hal/audio.h>
#include <hal/debug.h>
#include <hal/video.h>
#include <pbkit/pbkit.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#include <stdio.h>
#include <stdlib.h>

enum { HANDLES = 32, HOST_STACK = 128 << 10 };
static HANDLE handles[HANDLES], journal;

const char* function_name(u32 a) {
    static char text[12]; // the PC side knows the names
    sprintf(text, "%08x", (unsigned)a);
    return text;
}
// The log goes to the disk from a thread of its own, so nobody waits for it.
enum { LOG = 16 << 10 };
static char log_text[LOG];
static volatile LONG log_in, log_out, log_lock;
static KEVENT log_more;
static volatile int log_helped; // there is a thread to write it
static void write_log(void) {
    while (InterlockedExchange(&log_lock, 1)) Sleep(1);
    while (journal && log_out != log_in) {
        const u32 at = log_out % LOG;
        u32 n = log_in - log_out;
        if (n > LOG - at) n = LOG - at;
        DWORD done;
        WriteFile(journal, log_text + at, n, &done, 0);
        log_out += n;
    }
    log_lock = 0;
}
static DWORD WINAPI log_thread(LPVOID unused) {
    (void)unused;
    for (;;) { KeWaitForSingleObject(&log_more, Executive, KernelMode, FALSE, 0); write_log(); }
}
void machine_print(const char* text, unsigned n) {
    const KIRQL level = KeRaiseIrqlToDpcLevel(); // several threads have things to say
    for (; n && log_in - log_out < LOG; --n) { log_text[log_in % LOG] = *text++; ++log_in; }
    KfLowerIrql(level);
    if (log_helped) KeSetEvent(&log_more, 0, FALSE);
    else write_log();
}
void machine_stop(int code) {
    write_log();
    if (journal) { CloseHandle(journal); journal = 0; }
    debugPrint(code ? "\nStopped. See port.log\n" : "\nFinished\n");
    for (;;) Sleep(1000);
}
u64 machine_ticks(void) {
    static u64 first;
    u64 t;
    __asm__ volatile("rdtsc" : "=A"(t));
    if (!first) first = t;
    t -= first;
    const u32 ratio = 1727232804u; // 294.912 / 733.333, as a fraction of 2^32
    return (t >> 32) * ratio + (((t & 0xffffffffu) * ratio) >> 32);
}
// --- The television ---
enum { WIDE = 0x10000, PACK = 0xff, HDTV = 4, VGA = 5, REGION = 0xff00, PAL = 0x300, MODE_480I = 0x0801010d, MODE_480P = 0x88070701, COLOR = 0x12 };
static int progressive;
int machine_wide(void) { return (XVideoGetEncoderSettings() & WIDE) != 0; }
int machine_progressive(int want) {
    const DWORD tv = XVideoGetEncoderSettings();
    // Only component cables carry both.
    if (want < 0 || want == progressive || (tv & PACK) != HDTV || (tv & REGION) == PAL) return progressive;
    while (pb_busy()) {}
    XVideoSetVideoEnable(FALSE);
    for (ULONG step = 0; (step = AvSetDisplayMode((PVOID)VIDEO_BASE, step, want ? MODE_480P : MODE_480I, COLOR, 640 * 4, VIDEOREG(PCRTC_START) & 0x3ffffff));) {}
    XVideoSetVideoEnable(TRUE);
    say("television: 480%c\n", want ? 'p' : 'i');
    return progressive = want;
}
static void television(void) {
    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT); // 480p if the Xbox's menu allows it
    const DWORD tv = XVideoGetEncoderSettings();
    progressive = (tv & PACK) == VGA || ((tv & PACK) == HDTV && (tv & REGION) != PAL && (tv & VIDEO_MODE_480P));
}
void machine_wait_frame(void) {} // handing over a picture waits when the chip is behind

int machine_open(const char* name, u64* size) {
    char path[160];
    snprintf(path, sizeof path, "D:\\%s", name);
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return -1;
    LARGE_INTEGER n;
    GetFileSizeEx(h, &n);
    *size = n.QuadPart;
    for (int i = 0; i < HANDLES; ++i) if (!handles[i]) { handles[i] = h; return i; }
    CloseHandle(h);
    return -1;
}
// GH2's memory above its first 4 MB is mapped in 4 MB pages: the processor
// remembers where 64 small pages are, and the game's data is spread over 7000.
// The kernel only expects small ones, so the disk writes by the other address
// the same memory has.
enum { BIG = 4 << 20, BIGS = MEMORY_SIZE / BIG };
static u8* big[BIGS];
static void find_big_pages(void) { // first of all, while there is unbroken memory
    for (int i = 1; i < BIGS; ++i) big[i] = MmAllocateContiguousMemoryEx(BIG, 0, 0x3ffffff, BIG, PAGE_READWRITE);
}
unsigned machine_memory_wanted(void) {
    u32 n = 0;
    for (int i = 0; i < BIGS; ++i) if (!big[i]) n += BIG;
    return n;
}
static u32 use_big_pages(void) { // how many
    u32 n = 0;
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    u32 v;
    __asm__ volatile("movl %%cr4, %0\n orl $0x10, %0\n movl %0, %%cr4" : "=r"(v));
    for (int i = 1; i < BIGS; ++i) if (big[i]) {
        ((volatile u32*)0xc0300000)[(PS2_BASE >> 22) + i] = MmGetPhysicalAddress(big[i]) | 0xe3; // there, writable, used, big
        ++n;
    }
    __asm__ volatile("movl %%cr3, %0\n movl %0, %%cr3" : "=r"(v));
    KfLowerIrql(level);
    for (int i = 1; i < BIGS; ++i) if (big[i]) memset(big[i], 0, BIG);
    return n;
}
static int read_part(int f, u64 at, void* to, unsigned size);
int machine_read(int f, u64 at, void* to, unsigned size) {
    int done = 0;
    while (size) {
        const u32 offset = (u32)to - PS2_BASE, i = offset / BIG;
        u8* real = to;
        unsigned n = size;
        if (offset < MEMORY_SIZE) {
            if (n > BIG - offset % BIG) n = BIG - offset % BIG;
            if (big[i]) real = big[i] + offset % BIG;
        }
        const int got = read_part(f, at, real, n);
        if (got < 0) return got;
        done += got;
        if ((unsigned)got < n) break;
        at += n; to = (u8*)to + n; size -= n;
    }
    return done;
}
static int read_part(int f, u64 at, void* to, unsigned size) {
    IO_STATUS_BLOCK io;
    LARGE_INTEGER offset;
    offset.QuadPart = at;
    NTSTATUS s = NtReadFile(handles[f], 0, 0, 0, &io, to, size, &offset);
    if (s == STATUS_PENDING) { NtWaitForSingleObject(handles[f], FALSE, 0); s = io.Status; }
    if (s == STATUS_END_OF_FILE) return 0;
    return NT_SUCCESS(s) ? (int)io.Information : -1;
}
static struct { int file; u64 at; u8* to; unsigned size; volatile int busy; } later;
static KEVENT read_wanted, read_done;
static DWORD WINAPI read_thread(LPVOID unused) {
    (void)unused;
    for (;;) {
        KeWaitForSingleObject(&read_wanted, Executive, KernelMode, FALSE, 0);
        const int got = machine_read(later.file, later.at, later.to, later.size);
        if (got < 0) fail("the archive could not be read");
        memset(later.to + got, 0, later.size - got); // past the end of the file
        later.busy = 0;
        KeSetEvent(&read_done, 0, FALSE);
    }
}
int machine_reading(int wait) {
    while (wait && later.busy) KeWaitForSingleObject(&read_done, Executive, KernelMode, FALSE, 0);
    return later.busy;
}
void machine_read_later(int f, u64 at, void* to, unsigned size) {
    machine_reading(1);
    later.file = f; later.at = at; later.to = to; later.size = size;
    later.busy = 1;
    KeSetEvent(&read_wanted, 0, FALSE);
}
// Only once the graphics chip runs: disk traffic while it starts can stop the console.
static void helpers_start(void) {
    KeInitializeEvent(&log_more, SynchronizationEvent, FALSE);
    KeInitializeEvent(&read_wanted, SynchronizationEvent, FALSE);
    KeInitializeEvent(&read_done, SynchronizationEvent, FALSE);
    const HANDLE log = CreateThread(0, 16 << 10, log_thread, 0, 0, 0), read = CreateThread(0, 16 << 10, read_thread, 0, 0, 0);
    if (!log || !read) fail("no threads for the disk");
    SetThreadPriority(log, THREAD_PRIORITY_HIGHEST);
    SetThreadPriority(read, THREAD_PRIORITY_HIGHEST);
    log_helped = 1;
}
void* machine_keep(unsigned size) { return MmAllocateContiguousMemory(size); }
void machine_close(int f) { CloseHandle(handles[f]); handles[f] = 0; }

// --- Switching between GH2's threads: one native stack each ---
struct Stack { u32 esp, base, limit, chain; };
static struct Stack first, *running = &first;
__attribute__((naked, noinline)) static void swap(u32* save, u32 load) {
    __asm__("movl 4(%esp), %eax\n movl 8(%esp), %edx\n"
            "pushl %ebp\n pushl %ebx\n pushl %esi\n pushl %edi\n"
            "movl %esp, (%eax)\n movl %edx, %esp\n"
            "popl %edi\n popl %esi\n popl %ebx\n popl %ebp\n ret");
}
void* machine_current(void) { return running; }
void machine_switch(void* to) {
    struct Stack *from = running, *next = to;
    __asm__ volatile("movl %%fs:0, %0\n movl %%fs:4, %1\n movl %%fs:8, %2" : "=r"(from->chain), "=r"(from->base), "=r"(from->limit));
    __asm__ volatile("movl %0, %%fs:0\n movl %1, %%fs:4\n movl %2, %%fs:8" : : "r"(next->chain), "r"(next->base), "r"(next->limit));
    running = next;
    swap(&from->esp, next->esp);
}
static void unreachable_return(void) { fail("a thread's first function returned"); }
void* machine_thread(void (*entry)(void)) {
    struct Stack* s = calloc(1, sizeof *s);
    char* memory = malloc(HOST_STACK);
    if (!s || !memory) fail("no memory for a thread");
    s->limit = (u32)memory;
    s->base = ((u32)memory + HOST_STACK) & ~15u;
    s->chain = ~0u;
    u32* top = (u32*)s->base - 8;
    top[4] = (u32)entry; // under the four saved registers
    top[5] = (u32)unreachable_return;
    s->esp = (u32)top;
    return s;
}
void machine_float_mode(void) {
    // The system starts with rounding reported as an error on the older unit.
    static const unsigned short quiet = 0x027f;
    __asm__ volatile("fnclex\n fldcw %0" : : "m"(quiet));
    _mm_setcsr(0x1f80 | 0x6000 | 0x8000);
}

// --- Sound: a thread of its own keeps a few short pieces ahead of the player ---
enum { PIECES = 4, PIECE = 480 }; // 10 ms each
static RTL_CRITICAL_SECTION sound_guard;
static s16 (*pieces)[PIECE * 2];
void machine_lock(void) { RtlEnterCriticalSection(&sound_guard); }
void machine_unlock(void) { RtlLeaveCriticalSection(&sound_guard); }
void* sound_memory(unsigned n) {
    void* p = malloc(n);
    if (!p) fail("no memory for sound, %u bytes", n);
    return p;
}
// What the sound chip is doing is read from the chip. The toolkit counts its
// interrupts instead, and loses a piece whenever two end together.
static volatile u8* const sound_chip = (volatile u8*)0xfec00000;
static volatile u32 given, playing; // pieces handed over; the one being played
static u32 frames_left; // of that one
static void ask_sound_chip(void) {
    u8 now;
    do {
        now = sound_chip[0x114];
        frames_left = *(volatile u16*)(sound_chip + 0x118) / 2;
    } while (now != sound_chip[0x114]);
    playing += (now - playing) & 31; // it goes round 32 of them
}
u64 machine_heard(void) {
    const KIRQL level = KeRaiseIrqlToDpcLevel();
    ask_sound_chip();
    const u64 n = (u64)playing * PIECE + (frames_left < PIECE ? PIECE - frames_left : 0);
    KfLowerIrql(level);
    return n;
}
void record_sound(const s16* piece, u32 bytes, u32 ahead);
void record_start(void);
u32 sound_busy; // ticks spent making sound
static DWORD WINAPI sound_thread(LPVOID unused) {
    (void)unused;
    machine_float_mode();
    for (;;) {
        const KIRQL level = KeRaiseIrqlToDpcLevel();
        ask_sound_chip();
        const u32 waiting = given - playing;
        KfLowerIrql(level);
        if (given && waiting >= PIECES) { Sleep(1); continue; }
        const unsigned i = given % PIECES;
        const u64 from = machine_ticks();
        sound_render(pieces[i], PIECE);
        record_sound(pieces[i], sizeof pieces[i], PIECES - 1);
        XAudioProvideSamples((unsigned char*)pieces[i], sizeof pieces[i], 0);
        if (++given == PIECES) XAudioPlay();
        sound_busy += (u32)(machine_ticks() - from);
    }
}
static void sound_begin(void) {
    RtlInitializeCriticalSection(&sound_guard);
    sound_start();
    pieces = MmAllocateContiguousMemoryEx(PIECES * sizeof *pieces, 0, 0x3ffffff, 4096, PAGE_READWRITE);
    if (!pieces) fail("no memory for sound pieces");
    XAudioInit(16, 2, 0, 0);
    const HANDLE t = CreateThread(0, 32 << 10, sound_thread, 0, 0, 0);
    if (!t) fail("no sound thread");
    SetThreadPriority(t, THREAD_PRIORITY_TIME_CRITICAL);
}

static void reserve(u32 at, u32 size, u32 how) {
    PVOID base = (PVOID)at;
    SIZE_T n = size;
    const NTSTATUS s = NtAllocateVirtualMemory(&base, 0, &n, how, PAGE_READWRITE);
    if (!NT_SUCCESS(s) || (u32)base != at || n < size) fail("memory block %08x refused, %08x", at, (u32)s);
}
static void memory_left(const char* when) {
    MM_STATISTICS m = {.Length = sizeof m};
    MmQueryStatistics(&m);
    say("%s: %u KB free\n", when, (unsigned)m.AvailablePages * 4);
}
// --- Where the time goes: 1000 times a second, what was the game doing? ---
enum { SAMPLES = 8192, DEEP = 24 };
volatile u32 profiler; // set from outside to the number of samples wanted
u32 (*samples)[DEEP]; // the interrupted code, then its callers
static PKTHREAD game_thread;
static DWORD WINAPI profile(LPVOID unused) {
    (void)unused;
    const u32 *section = *(const u32**)0x10120, low = section[1], high = low + section[2]; // the program's code, from its header
    for (;; Sleep(profiler ? 1 : 100)) {
        static u32 n;
        if (!profiler) continue;
        if (!samples && !(samples = malloc(SAMPLES * sizeof *samples))) { say("no memory to profile\n"); profiler = 0; continue; }
        const u32 *at = game_thread->KernelStack, *end = at + 160;
        u32* to = samples[n];
        memset(to, 0, sizeof *samples);
        for (; at < end && !(at[0] >= low && at[0] < high && (at[1] & 0xffff) == 8); ++at) {}
        if (at < end) {
            unsigned k = 0;
            to[k++] = at[0];
            at += 3;
            for (end = at + 700; at < end && k < DEEP; ++at)
                if (*at >= low + 8 && *at < high && ((u8*)*at)[-5] == 0xe8) to[k++] = *at;
        }
        if (++n >= profiler || n == SAMPLES) { say("profiled %u\n", n); n = 0; profiler = 0; }
    }
}
void game_start(void);
static void begin(void) {
    game_thread = KeGetCurrentThread();
    const HANDLE t = CreateThread(0, 16 << 10, profile, 0, 0, 0);
    if (t) SetThreadPriority(t, THREAD_PRIORITY_TIME_CRITICAL);
    game_start(); machine_stop(0); }
int main(void) {
    television();
    journal = CreateFileA("D:\\port.log", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, 0);
    if (journal == INVALID_HANDLE_VALUE) journal = 0;
    say("television: 480%c, %s; settings %08x\n", progressive ? 'p' : 'i', machine_wide() ? "16:9" : "4:3", (unsigned)XVideoGetEncoderSettings());
    debugPrint("Starting Guitar Hero II\n");
    memory_left("program loaded");
    find_big_pages();
    gpu_start();
    helpers_start();
    memory_left("graphics started");
    // The PS2's own machine code stays out, and the system area it never uses:
    // the translated code does not read them, and touching them stops the game.
    reserve(PS2_BASE, MEMORY_SIZE, MEM_RESERVE);
    reserve(PS2_BASE, 0x10000, MEM_COMMIT);
    reserve(PS2_BASE + KERNEL_ARGUMENT, 0x1000, MEM_COMMIT);
    const u32 data = 0x3d0000; // small tables stand among the last functions, and in the first page
    reserve(PS2_BASE + CODE, 0x1000, MEM_COMMIT);
    reserve(PS2_BASE + data, BIG - data, MEM_COMMIT);
    for (int i = 1; i < BIGS; ++i) if (!big[i]) reserve(PS2_BASE + i * BIG, BIG, MEM_COMMIT);
    say("%u of %u big pages\n", use_big_pages(), BIGS - 1);
    reserve(PS2_BASE + 0x70000000u, 0x4000, MEM_RESERVE | MEM_COMMIT);
    memory_left("game memory set aside");
    sound_begin();
    memory_left("sound started");
    record_start();
    u64 size;
    const int f = machine_open("program.bin", &size);
    if (f < 0 || size > HEAP_START - 0x100000) fail("program.bin is missing or too big");
    if (machine_read(f, 0, AT(CODE), 0x1000) != 0x1000 || machine_read(f, data - 0x100000, AT(data), (unsigned)size - (data - 0x100000)) != (int)(size - (data - 0x100000))) fail("program.bin could not be read");
    machine_close(f);
    machine_switch(machine_thread(begin));
    return 0;
}
