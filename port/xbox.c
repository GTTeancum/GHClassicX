// The Xbox underneath GH2's code.
#include "runtime.h"
#include "gpu.h"
#include "sound.h"
#include <hal/audio.h>
#include <nxdk/mount.h>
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
// --- Memory ---
// GH2's memory lies at the addresses it had on the PS2, so that the translated
// code needs no reckoning to get at it. This program lies where the PS2's own
// machine code was, which nothing reads any more: it has to end before the
// game's data begins. Both are mapped in 4 MB pages: the processor remembers
// where 64 small pages of data and 32 of code are, and the game's are spread
// over thousands.
// The kernel only expects small ones, so it and the disk and the sound chip get
// the other address the same memory has.
enum { BIG = 4 << 20, BIGS = MEMORY_SIZE / BIG, DATA = 0x3d0000 }; // small tables stand among the last functions
static u8* big[BIGS];
static u8 *left_over, *left_over_end; // where this program was loaded, before it moved
void* for_the_system(void* p) { return (u32)p < MEMORY_SIZE && big[(u32)p / BIG] ? big[(u32)p / BIG] + (u32)p % BIG : p; }
static u32 program_end(void) { return 0x10000 + *(const u32*)0x1010c; } // from its header
static void reserve(u32 at, u32 size, u32 how) {
    PVOID base = (PVOID)at;
    SIZE_T n = size;
    const NTSTATUS s = NtAllocateVirtualMemory(&base, 0, &n, how, PAGE_READWRITE);
    if (!NT_SUCCESS(s) || (u32)base != at || n < size) fail("memory block %08x refused, %08x", at, (u32)s);
}
// Before anything else runs, or it would be given to whoever asks first.
extern void WinMainCRTStartup(void);
static NTSTATUS set_aside;
void program_entry(void) {
    PVOID base = (PVOID)((program_end() + 0xffff) & ~0xffffu);
    SIZE_T n = MEMORY_SIZE - (u32)base;
    set_aside = NtAllocateVirtualMemory(&base, 0, &n, MEM_RESERVE, PAGE_READWRITE);
    WinMainCRTStartup();
}
#define DIRECTORY ((volatile u32*)0xc0300000)
#define PAGES ((volatile u32*)0xc0000000)
// Moves this program, as it runs, into one big page of its own with the first
// of the game's data. Nothing else may happen meanwhile.
static __attribute__((noinline)) void move_program(u8* home) {
    const u32 there = MmGetPhysicalAddress(home) | 0xe3, end = program_end(); // there, writable, used, big
    memset(home, 0, 0x10000);
    memset(home + end, 0, BIG - end);
    u32 v, was;
    __asm__ volatile("cli");
    for (u32 at = 0x10000; at < end; at += 4096) {
        const u32* from = (const u32*)at;
        u32* to = (u32*)(home + at);
        const int known = PAGES[at >> 12] & 1;
        for (int i = 0; i < 1024; ++i) to[i] = known ? from[i] : 0;
    }
    was = DIRECTORY[0];
    __asm__ volatile("movl %%cr4, %0\n orl $0x10, %0\n movl %0, %%cr4" : "=r"(v) : : "memory");
    DIRECTORY[0] = there;
    // Changing the bit for lasting pages, and back, forgets those as well.
    __asm__ volatile("movl %%cr4, %0\n xorl $0x80, %0\n movl %0, %%cr4\n xorl $0x80, %0\n movl %0, %%cr4\n"
                     "movl %%cr3, %0\n movl %0, %%cr3\n sti" : "=r"(v) : : "memory");
    // The pages it came in are still good for something.
    enum { OLD = 0x0e000000 };
    reserve(OLD, BIG, MEM_RESERVE);
    DIRECTORY[OLD >> 22] = was;
    left_over = left_over_end = (u8*)OLD + 0x11000; // after the header
    for (u32 at = OLD + 0x11000; at + 4096 <= OLD + end && PAGES[at >> 12] & 1; at += 4096) {
        PAGES[at >> 12] |= 2; // code could not be written to
        left_over_end = (u8*)at + 4096;
    }
    __asm__ volatile("movl %%cr3, %0\n movl %0, %%cr3" : "=r"(v) : : "memory");
}
int dlmallopt(int what, int value); // of the toolkit's malloc
int dlmalloc_trim(size_t spare);
size_t dlmalloc_footprint(void);
void machine_tidy(void) {
    const size_t before = dlmalloc_footprint();
    const u64 from = machine_ticks();
    dlmalloc_trim(0);
    say("tidied: %u KB of the port's own became %u, in %u us\n", (unsigned)(before >> 10), (unsigned)(dlmalloc_footprint() >> 10), (unsigned)((machine_ticks() - from) * 1000 / 294912));
}
static void find_big_pages(void) { // first of all, while there is unbroken memory
    if (!NT_SUCCESS(set_aside)) fail("the game's memory is taken, %08x", (u32)set_aside);
    if (program_end() > DATA) fail("this program is too long: it ends at %08x", program_end());
    for (int i = 0; i < BIGS; ++i) big[i] = MmAllocateContiguousMemoryEx(BIG, 0, 0x3ffffff, BIG, PAGE_READWRITE);
    if (!big[0]) fail("no unbroken memory for the program");
    move_program(big[0]);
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
        WriteFile(journal, for_the_system(log_text + at), n, &done, 0);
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
    if (log_helped && !journal && log_in - log_out > LOG - (LONG)n) log_out = log_in - (LOG - (LONG)n); // from a disc nothing is written: the newest is kept, for a debugger
    for (; n && log_in - log_out < LOG; --n) { log_text[log_in % LOG] = *text++; ++log_in; }
    KfLowerIrql(level);
    if (log_helped) KeSetEvent(&log_more, 0, FALSE);
    else write_log();
}
#ifdef ROBOT
#define LOG_FILE "D:\\robot.log" // not lost when another build starts
static volatile u32 robot_alive; // goes up as long as the game looks at its controller
static const char* volatile robot_screen;
static volatile int robot_leaving;
struct Pool { size_t arena, pieces, small, mapped, mapped_bytes, most, small_bytes, used, unused, top; } dlmallinfo(void);
void machine_pool(void) { // this program's own small things, and what is left of the console's memory
    MM_STATISTICS m = {.Length = sizeof m};
    MmQueryStatistics(&m);
    say("robot: the port's own: %u KB in use of %u KB; %u KB of the console's free\n", (unsigned)(dlmallinfo().used >> 10), (unsigned)(dlmalloc_footprint() >> 10), (unsigned)m.AvailablePages * 4);
}
void machine_robot(const char* screen) { robot_screen = screen; ++robot_alive; }
void machine_save_log(void) { // what is written stays, whatever happens to the power
    write_log();
    IO_STATUS_BLOCK io;
    if (journal) NtFlushBuffersFile(journal, &io);
}
static _Noreturn void restart(void) { // back to the dashboard, so that the console is free without anybody touching it
    machine_save_log();
    if (journal) { CloseHandle(journal); journal = 0; }
    Sleep(1000);
    HalReturnToFirmware(HalRebootRoutine);
    for (;;) {}
}
void machine_robot_leave(void) { robot_leaving = 1; for (;;) Sleep(1000); }
#else
#define LOG_FILE "D:\\port.log"
#endif
void machine_stop(int code) {
    write_log();
#ifdef ROBOT
    if (robot_alive) restart();
#endif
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

static int open_path(const char* path, u64* size) {
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (h == INVALID_HANDLE_VALUE) return -1;
    LARGE_INTEGER n;
    GetFileSizeEx(h, &n);
    *size = n.QuadPart;
    for (int i = 0; i < HANDLES; ++i) if (!handles[i]) { handles[i] = h; return i; }
    CloseHandle(h);
    return -1;
}
int machine_open(const char* name, u64* size) {
    char path[160];
    snprintf(path, sizeof path, "D:\\%s", name);
    return open_path(path, size);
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
        DIRECTORY[i] = MmGetPhysicalAddress(big[i]) | 0xe3;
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
        unsigned n = size;
        if ((u32)to < MEMORY_SIZE && n > BIG - (u32)to % BIG) n = BIG - (u32)to % BIG;
        const int got = read_part(f, at, for_the_system(to), n);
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
void machine_drop(void* kept) { MmFreeContiguousMemory(kept); }
int machine_list(const char* what, int nth, char* name, unsigned room) {
    char path[160];
    WIN32_FIND_DATAA found;
    snprintf(path, sizeof path, "D:\\%s", what);
    const HANDLE h = FindFirstFileA(path, &found);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int there = 1;
    while (there && ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || nth-- > 0)) there = FindNextFileA(h, &found);
    if (there) snprintf(name, room, "%s", found.cFileName);
    FindClose(h);
    return there;
}
void machine_close(int f) { CloseHandle(handles[f]); handles[f] = 0; }

// --- The save folder ---
// UDATA is where the Xbox keeps what its games save, a folder for each by its number. The makers' numbers begin with
// two capital letters; this one is "ghCx", in small ones, so it is nobody else's.
#define SAVE_FOLDER "E:\\UDATA\\67684378"
#define SAVE_PLACE SAVE_FOLDER "\\000000000001"
static const unsigned char save_picture[] = {
#include "icon.h"
};
static int ready_to_save; // 1 yes, -1 no
static volatile int saving;
static int put_file(const char* path, const void* const* parts, const unsigned* sizes, int n) {
    const HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, 0);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int fine = 1;
    for (int i = 0; i < n; ++i)
        for (unsigned at = 0, piece; at < sizes[i] && fine; at += piece) {
            const u8* from = (const u8*)parts[i] + at;
            piece = sizes[i] - at;
            if ((u32)from < MEMORY_SIZE && piece > BIG - (u32)from % BIG) piece = BIG - (u32)from % BIG;
            DWORD done = 0;
            fine = WriteFile(h, for_the_system((void*)from), piece, &done, 0) && done == piece;
        }
    IO_STATUS_BLOCK io;
    fine = fine && NT_SUCCESS(NtFlushBuffersFile(h, &io));
    CloseHandle(h);
    return fine;
}
static void put_words(const char* path, const char* text) { // the Xbox's own menus read these, in two bytes a letter
    u16 wide[80];
    unsigned n = 0;
    wide[n++] = 0xfeff;
    while (*text && n < 80) wide[n++] = (u8)*text++;
    const void* const parts[] = {wide};
    const unsigned sizes[] = {n * 2};
    if (!put_file(path, parts, sizes, 1)) say("saves: %s refused\n", path);
}
int machine_save_ready(void) {
    if (ready_to_save) return ready_to_save > 0;
    ready_to_save = -1;
    if (!nxIsDriveMounted('E') && !nxMountDrive('E', "\\Device\\Harddisk0\\Partition1\\")) { say("saves: no drive E\n"); return 0; }
    CreateDirectoryA("E:\\UDATA", 0);
    const int new = CreateDirectoryA(SAVE_FOLDER, 0);
    CreateDirectoryA(SAVE_PLACE, 0);
    const DWORD is = GetFileAttributesA(SAVE_PLACE);
    if (is == INVALID_FILE_ATTRIBUTES || !(is & FILE_ATTRIBUTE_DIRECTORY)) { say("saves: no folder\n"); return 0; }
    if (new || GetFileAttributesA(SAVE_PLACE "\\SaveMeta.xbx") == INVALID_FILE_ATTRIBUTES) {
        const void* const parts[] = {save_picture};
        const unsigned sizes[] = {sizeof save_picture};
        put_words(SAVE_FOLDER "\\TitleMeta.xbx", "TitleName=Guitar Hero Classic\r\n");
        if (sizeof save_picture > 1) put_file(SAVE_FOLDER "\\TitleImage.xbx", parts, sizes, 1);
        put_words(SAVE_PLACE "\\SaveMeta.xbx", "Name=Guitar Hero Classic\r\n");
    }
    ready_to_save = 1;
    return 1;
}
u32 machine_save_room(void) {
    ULARGE_INTEGER mine, all, spare;
    if (!machine_save_ready() || !GetDiskFreeSpaceExA("E:\\", &mine, &all, &spare)) return 0;
    return mine.QuadPart > 0x7ffffc00 ? 0x7ffffc00 : (u32)mine.QuadPart;
}
static void save_path(char* to, unsigned n, const char* name, const char* kind) { snprintf(to, n, SAVE_PLACE "\\%s.%s", name, kind); }
int machine_saved(const char* name, int older, void* head, unsigned head_size, void* rest, unsigned rest_size) {
    char path[80];
    u64 size;
    if (!machine_save_ready()) return -1;
    save_path(path, sizeof path, name, older ? "old" : "bin");
    const int f = open_path(path, &size);
    if (f < 0) return -1;
    int n = machine_read(f, 0, head, head_size);
    if (n == (int)head_size && rest_size) { const int m = machine_read(f, head_size, rest, rest_size); n = m < 0 ? 0 : n + m; }
    machine_close(f);
    return n < 0 ? 0 : size > head_size + (u64)rest_size && rest_size ? 0 : n;
}
static int save_all(const char* name, const void* head, unsigned head_size, const void* rest, unsigned rest_size) {
    char new[80], now[80], old[80];
    if (!machine_save_ready()) return 0;
    save_path(new, sizeof new, name, "new");
    save_path(now, sizeof now, name, "bin");
    save_path(old, sizeof old, name, "old");
    const void* const parts[] = {head, rest};
    const unsigned sizes[] = {head_size, rest_size};
    if (!put_file(new, parts, sizes, 2)) { DeleteFileA(new); return 0; }
    // Whatever moment the power goes at, one whole file is there under one of the two names.
    if (GetFileAttributesA(now) != INVALID_FILE_ATTRIBUTES) {
        DeleteFileA(old);
        if (!MoveFileA(now, old)) return 0;
    }
    return MoveFileA(new, now) != 0;
}
int machine_save(const char* name, const void* head, unsigned head_size, const void* rest, unsigned rest_size) {
    saving = 1;
    const int fine = save_all(name, head, head_size, rest, rest_size);
    saving = 0;
    return fine;
}
// Out of the program, to the dashboard or to its own beginning. A save is finished first, and the graphics chip its picture.
static void leave(int home) {
    extern volatile u32 gpu_hold;
    say(home ? "leaving for the dashboard\n" : "beginning again\n");
    for (int i = 0; saving && i < 500; ++i) Sleep(10);
    gpu_hold = 1;
    for (int i = 0; gpu_hold != 2 && i < 100; ++i) Sleep(10);
    const int still = gpu_hold == 2;
    XAudioPause();
    Sleep(50); // the log's last line
    if (!LaunchDataPage) LaunchDataPage = MmAllocateContiguousMemory(4096);
    if (!LaunchDataPage || !still) HalReturnToFirmware(HalRebootRoutine);
    MmPersistContiguousMemory(LaunchDataPage, 4096, TRUE);
    memset((void*)LaunchDataPage, 0, 4096);
    LaunchDataPage->Header.dwLaunchDataType = home ? LDT_LAUNCH_DASHBOARD : LDT_TITLE;
    LaunchDataPage->Header.dwTitleId = CURRENT_XBE_HEADER->CertificateHeader->TitleID;
    if (!home) { // \\Device\\Harddisk0\\Partition6\\GHClassicX;default.xbe
        char* const path = (char*)LaunchDataPage->Header.szLaunchPath;
        snprintf(path, sizeof LaunchDataPage->Header.szLaunchPath, "%.*s", XeImageFileName->Length, XeImageFileName->Buffer);
        char* const last = strrchr(path, '\\');
        if (last) *last = ';';
    }
    __asm__ volatile("sfence\n wbinvd" : : : "memory"); // it has to be in memory itself before the restart
    HalReturnToFirmware(HalQuickRebootRoutine);
}
void machine_go_home(void) { leave(1); }
// The game asks for this in the middle of a picture, which has to be finished first: so not from its own thread.
static DWORD WINAPI again_thread(void* unused) { leave(0); return 0; }
void machine_again(void) { if (!CreateThread(0, 16 << 10, again_thread, 0, 0, 0)) fail("no thread to begin again"); }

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
    int* system_top;
    char* memory = malloc(HOST_STACK);
    if (!s || !memory) fail("no memory for a thread");
    s->limit = (u32)memory;
    s->base = ((u32)memory + HOST_STACK) & ~15u;
    s->chain = ~0u;
    // The toolkit finds a thread's own variables, such as the last error, by a word a fixed way from where its stack
    // begins. GH2's threads are all one to the system, so they share them; without the word it wrote to anywhere.
    extern int _tls_index; // in words, below zero
    __asm__ volatile("movl %%fs:4, %0" : "=r"(system_top));
    if (_tls_index >= 0 || _tls_index < -1024) fail("the toolkit keeps a thread's variables elsewhere, %d", _tls_index);
    ((int*)s->base)[_tls_index] = system_top[_tls_index];
    u32* top = (u32*)((s->base + _tls_index * 4) & ~15u) - 8;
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
void* sound_memory(unsigned n, int for_good) { // the rest is given back with free
    if (for_good && ((n + 63) & ~63u) <= left_over_end - left_over) return memset(left_over_end -= (n + 63) & ~63u, 0, n);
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

void pads_start(void); // pads.c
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
#ifdef ROBOT
// Nobody is there to see a freeze. When the game has not looked at its
// controller for a minute, write down where it stands and start the console again.
static DWORD WINAPI watch(LPVOID unused) {
    (void)unused;
    const u32 *section = *(const u32**)0x10120, low = section[1], high = low + section[2];
    for (u32 seen = 0, still = 0;;) {
        Sleep(1000);
        if (robot_leaving) { say("robot: leaving\n"); restart(); }
        if (!robot_alive || robot_alive != seen) { seen = robot_alive; still = 0; continue; }
        if (++still < 60) continue;
        say("robot: FROZEN for a minute on %s\n", robot_screen ? robot_screen : "no screen");
        for (int look = 0; look < 3; ++look, Sleep(300)) { // what the game's thread is in the middle of
            const u32 *at = game_thread->KernelStack, *end = at + 700;
            say("robot: at");
            for (int n = 0; at < end && n < 30; ++at) if (*at >= low && *at < high) { say(" %x", *at); ++n; }
            say("\n");
        }
        restart();
    }
}
#endif
void game_start(void);
static void begin(void) {
    game_thread = KeGetCurrentThread();
#ifdef ROBOT
    const HANDLE w = CreateThread(0, 16 << 10, watch, 0, 0, 0);
    if (w) SetThreadPriority(w, THREAD_PRIORITY_TIME_CRITICAL);
#endif
    const HANDLE t = CreateThread(0, 16 << 10, profile, 0, 0, 0);
    if (t) SetThreadPriority(t, THREAD_PRIORITY_TIME_CRITICAL);
    game_start(); machine_stop(0); }
int main(void) {
    television();
    journal = CreateFileA(LOG_FILE, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_FLAG_WRITE_THROUGH, 0);
    if (journal == INVALID_HANDLE_VALUE) journal = 0;
    say("television: 480%c, %s; settings %08x\n", progressive ? 'p' : 'i', machine_wide() ? "16:9" : "4:3", (unsigned)XVideoGetEncoderSettings());
    memory_left("program loaded");
    find_big_pages();
    // What is large and soon given back, such as a picture being rearranged, comes from the system and goes
    // back to it. Among the thousands of small things it found no gap, and the pool grew for it for good.
    enum { TAKE_ALONE_FROM = -3 };
    dlmallopt(TAKE_ALONE_FROM, 64 << 10);
    gpu_start();
    helpers_start();
    memory_left("graphics started");
    for (int i = 1; i < BIGS; ++i) if (!big[i]) reserve(i * BIG, BIG, MEM_COMMIT);
    say("%u of %u big pages; the program ends at %08x, %u KB left over\n", 1 + use_big_pages(), BIGS, program_end(), (left_over_end - left_over) >> 10);
    reserve(0x70000000u, 0x4000, MEM_RESERVE | MEM_COMMIT);
    memory_left("game memory set aside");
    sound_begin();
    memory_left("sound started");
    pads_start();
    record_start();
    u64 size;
    const int f = machine_open("program.bin", &size);
    if (f < 0 || size > HEAP_START - 0x100000) fail("program.bin is missing or too big");
    const unsigned before = DATA - CODE; // the PS2's machine code
    if (machine_read(f, before, AT(DATA), (unsigned)size - before) != (int)size - (int)before) fail("program.bin could not be read");
    machine_close(f);
    machine_switch(machine_thread(begin));
    return 0;
}
