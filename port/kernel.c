// The PS2 kernel, disc and peripheral calls GH2 makes, answered natively.
#include "runtime.h"
#include "sound.h"
#include "functions.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

struct Registers R;
#define A0 ((u32)R.r[4])
#define A1 ((u32)R.r[5])
#define A2 ((u32)R.r[6])
#define A3 ((u32)R.r[7])
#define GIVE(v) (R.r[2] = (s32)(v))
#define TEXT(a) ((char*)AT(a))

void say(const char* format, ...) {
    char text[512];
    va_list v;
    va_start(v, format);
    int n = vsnprintf(text, sizeof text, format, v);
    va_end(v);
    if (n > (int)sizeof text - 1) n = sizeof text - 1;
    if (n > 0) machine_print(text, n);
}
void fail(const char* format, ...) {
    char text[512];
    va_list v;
    va_start(v, format);
    vsnprintf(text, sizeof text, format, v);
    va_end(v);
    say("STOPPED: %s\n", text);
    machine_stop(1);
}

// --- Finding functions by address ---
// What was looked for lately is kept here, so that a call through an address
// costs one look at one place.
static struct Lately { u32 address; void* code; } lately[1024];
static __attribute__((noinline)) void* PASS look_up(u32 a, struct Lately* l) {
    unsigned from = 0, to = ps2_entry_count;
    while (from < to) {
        const unsigned mid = (from + to) / 2;
        if (ps2_entries[mid].address < a) from = mid + 1; else to = mid;
    }
    if (from == ps2_entry_count || ps2_entries[from].address != a) fail("call to %08x, which nothing said would be called this way", a);
    l->address = a;
    return l->code = ps2_entries[from].code;
}
void* PASS ps2_find(u32 a) {
    struct Lately* const l = &lately[(a >> 3 ^ a >> 13) & 1023];
    return __builtin_expect(l->address == a, 1) ? l->code : look_up(a, l);
}
void ps2_call(u32 a) {
    R.r[2] = ((ps2_code*)ps2_find(a))((s32)R.r[4], (s32)R.r[5], (s32)R.r[6], R.f[12], R.f[13], R.f[14], R.f[15]);
}
void ps2_trap(u32 a) { fail("jump out of a function at %08x", a); }
void ps2_missing(u32 a) { fail("%08x still needs a replacement", a); }
void ps2_break(void) { fail("the game hit one of its own stop checks"); }
volatile u32 clock_hold; // set from outside, to time one picture: the game's clock stands still, and goes on from there after
u32 ps2_count(void) {
    static u32 held, behind;
    static int holding;
    const u32 now = (u32)machine_ticks() - behind;
    if (clock_hold) {
        if (!holding) { held = now; holding = 1; }
        return held;
    }
    if (!holding) return now;
    holding = 0;
    behind += now - held;
    return held;
}

// --- Threads ---
// The PS2 always runs the most important ready thread and only changes when
// one waits or wakes a more important one. Doing exactly that needs no timer.
enum { THREADS = 16, SEMAPHORES = 64 };
struct Thread { u32 entry, argument, stack, priority, saved_sp; void* native; int used, ready, waiting; };
static struct Thread threads[THREADS] = {[1] = {.priority = 1, .used = 1, .ready = 1}};
static int current = 1;
static struct { int used, count, maximum; } semaphores[SEMAPHORES];

static void run(int next) {
    if (next == current) return;
    static struct Registers saved[THREADS];
    const int self = current;
    saved[self] = R;
    threads[self].native = machine_current();
    current = next;
    R = saved[next];
    if (!threads[next].stack && next != 1) fail("thread %d has no stack", next);
    machine_switch(threads[next].native);
    R = saved[self]; // resumed
    machine_float_mode();
}
static void schedule(int must) {
    int best = must ? 0 : current;
    for (int i = 1; i < THREADS; ++i)
        if (threads[i].used && threads[i].ready && i != current && (!best || threads[i].priority < threads[best].priority)) best = i;
    if (!best) fail("every thread is waiting");
    // A resumed thread's registers are put back after its own switch.
    run(best);
}
static void thread_main(void) {
    struct Thread* t = &threads[current];
    machine_float_mode();
    memset(&R, 0, sizeof R);
    R.sp = t->stack;
    R.r[4] = (s32)t->argument;
    ps2_call(t->entry);
    t->ready = t->used = 0;
    schedule(1);
    fail("a finished thread was resumed");
}
void n_CreateThread(void) {
    for (int i = 2; i < THREADS; ++i) {
        if (threads[i].used) continue;
        threads[i] = (struct Thread){.entry = U32(A0 + 4), .stack = (U32(A0 + 8) + U32(A0 + 12) - 32) & ~15u, .priority = U32(A0 + 20), .used = 1};
        say("thread %d: %s, priority %u\n", i, function_name(threads[i].entry), threads[i].priority);
        GIVE(i);
        return;
    }
    GIVE(-1);
}
void n_StartThread(void) {
    const u32 id = A0;
    if (id < 2 || id >= THREADS || !threads[id].used) { GIVE(-1); return; }
    threads[id].argument = A1;
    threads[id].native = machine_thread(thread_main);
    threads[id].ready = 1;
    GIVE(id);
    if (threads[id].priority < threads[current].priority) run(id);
}
void n_DeleteThread(void) { if (A0 > 1 && A0 < THREADS) threads[A0].used = 0; GIVE(A0); }
void n_TerminateThread(void) { if (A0 > 1 && A0 < THREADS) threads[A0].ready = 0; GIVE(A0); }
void n_ChangeThreadPriority(void) {
    if (!A0 || A0 >= THREADS) { GIVE(-1); return; }
    const u32 old = threads[A0].priority;
    threads[A0].priority = A1;
    GIVE(old);
    schedule(0);
}
void n_GetThreadId(void) { GIVE(current); }
void n_SleepThread(void) { threads[current].ready = 0; GIVE(current); schedule(1); }
void n_CreateSema(void) {
    for (int i = 1; i < SEMAPHORES; ++i) {
        if (semaphores[i].used) continue;
        semaphores[i].used = 1;
        semaphores[i].maximum = S32(A0 + 4);
        semaphores[i].count = S32(A0 + 8);
        GIVE(i);
        return;
    }
    GIVE(-1);
}
void n_DeleteSema(void) { if (A0 < SEMAPHORES) semaphores[A0].used = 0; GIVE(A0); }
void n_SignalSema(void) {
    const u32 id = A0;
    if (id >= SEMAPHORES || !semaphores[id].used) { GIVE(-1); return; }
    GIVE(id);
    for (int i = 1; i < THREADS; ++i) {
        if (!threads[i].used || threads[i].waiting != (int)id) continue;
        threads[i].waiting = 0;
        threads[i].ready = 1;
        schedule(0);
        return;
    }
    if (semaphores[id].count < semaphores[id].maximum) ++semaphores[id].count;
}
void n_WaitSema(void) {
    const u32 id = A0;
    if (id >= SEMAPHORES || !semaphores[id].used) { GIVE(-1); return; }
    GIVE(id);
    if (semaphores[id].count > 0) { --semaphores[id].count; return; }
    threads[current].waiting = id;
    threads[current].ready = 0;
    schedule(1);
}

// --- Memory and console output ---
void n_sbrk(void) {
    static u32 top = HEAP_START;
    const s32 more = (s32)A0;
    if (more > 0 ? (u32)more > HEAP_END - top : (u32)-more > top - HEAP_START) { GIVE(-1); return; }
    GIVE(top);
    top += more;
}
void n_write(void) { machine_print(TEXT(A1), A2); GIVE(A2); }
void n_read(void) { GIVE(0); }
void n_close(void) { GIVE(0); }
void n_lseek(void) { GIVE(0); }
void n_fstat(void) { S32(A1 + 4) = 0x2000; GIVE(0); } // a character device
void n_Exit(void) { say("the game ended with %d\n", (s32)A0); machine_stop(0); }
void n_FlushCache(void) {}
void n_SyncDCache(void) {}
void n_DIntr(void) { GIVE(1); }
void n_EIntr(void) { GIVE(1); }
void n_AddDmacHandler(void) { GIVE(1); }
void n_AddDmacHandler2(void) { GIVE(1); }
void n_RemoveDmacHandler(void) { GIVE(0); }
void n_EnableDmac(void) { GIVE(1); }
void n_DisableDmac(void) { GIVE(1); }

// --- Files, always the disc's own ---
enum { FILES = 16 };
static struct { int native; u64 at, size; int used; } files[FILES];
static int disc_open(const char* name, u64* size) {
    const char* p = strchr(name, ':');
    if (p) name = p + 1;
    while (*name == '\\' || *name == '/') ++name;
    char clean[128];
    unsigned n = 0;
    for (; *name && *name != ';' && n < sizeof clean - 1; ++name) clean[n++] = *name == '/' ? '\\' : *name >= 'a' && *name <= 'z' ? *name - 32 : *name;
    clean[n] = 0;
    return machine_open(clean, size);
}
void n_sceOpen(void) {
    for (int i = 0; i < FILES; ++i) {
        if (files[i].used) continue;
        files[i].native = disc_open(TEXT(A0), &files[i].size);
        say("open %s: %s\n", TEXT(A0), files[i].native < 0 ? "not found" : "ok");
        if (files[i].native < 0) { GIVE(-2); return; }
        files[i].used = 1;
        files[i].at = 0;
        GIVE(i);
        return;
    }
    GIVE(-24);
}
#define FILE_OR_FAIL if (A0 >= FILES || !files[A0].used) { GIVE(-9); return; }
void n_sceClose(void) { FILE_OR_FAIL machine_close(files[A0].native); files[A0].used = 0; GIVE(0); }
static s64 seek(u32 f, s64 to, u32 from) {
    files[f].at = (from == 1 ? files[f].at : from == 2 ? files[f].size : 0) + to;
    return files[f].at;
}
void n_sceLseek(void) { FILE_OR_FAIL GIVE(seek(A0, (s32)A1, A2)); }
void n_sceLseek64(void) { FILE_OR_FAIL R.r[2] = seek(A0, R.r[5], A2); }
void n_sceRead(void) {
    FILE_OR_FAIL
    u64 n = files[A0].at < files[A0].size ? files[A0].size - files[A0].at : 0;
    if (n > A2) n = A2;
    if (A1 < CODE || A1 + n > MEMORY_SIZE) fail("read of %u bytes to %08x", (unsigned)n, A1);
    const int got = machine_read(files[A0].native, files[A0].at, AT(A1), (unsigned)n);
    if (got < 0) { GIVE(-5); return; }
    files[A0].at += got;
    GIVE(got);
}
void n_sceWrite(void) { GIVE(-13); }
void n_sceIoctl(void) { if (A1 == 1) S32(A2) = 0; GIVE(0); } // 1: still busy?
void n_sceMkdir(void) { GIVE(-13); }
void n_sceGetstat(void) {
    u64 size;
    const int file = disc_open(TEXT(A0), &size);
    if (file < 0) { GIVE(-2); return; }
    machine_close(file);
    memset(AT(A1), 0, 64);
    U32(A1) = 0x2000; // an ordinary file
    U32(A1 + 8) = (u32)size;
    U32(A1 + 36) = (u32)(size >> 32);
    GIVE(0);
}
void n_sceFsReset(void) { GIVE(0); }

// --- Disc drive ---
void n_sceCdInit(void) { GIVE(1); }
void n_sceCdGetDiskType(void) { GIVE(20); } // PS2 DVD
void n_sceCdMmode(void) { GIVE(1); }
void n_sceCdGetError(void) { GIVE(0); }
void n_sceCdSync(void) { GIVE(machine_reading(!A0)); } // 0 waits for it, others ask
void n_sceCdReadClock(void) {
    static const unsigned char noon[8] = {0, 0, 0, 0x12, 0, 0x07, 0x11, 0x06};
    memcpy(AT(A0), noon, 8);
    GIVE(1);
}
#define TODO(name) void n_##name(void) { fail(#name " is not written yet"); }
// GH2 reads its archive by disc sector. Each file gets its own range of them.
enum { SECTOR = 2048, RANGE = 1 << 21, ON_DISC = 8 };
static struct { char name[64]; int native; u64 size; } on_disc[ON_DISC];
void n_sceCdSearchFile(void) {
    const char* name = TEXT(A1);
    for (int i = 0; i < ON_DISC; ++i) {
        if (!on_disc[i].name[0]) {
            u64 size;
            const int file = disc_open(name, &size);
            say("locate %s: %s\n", name, file < 0 ? "not found" : "ok");
            if (file < 0) break;
            snprintf(on_disc[i].name, sizeof on_disc[i].name, "%s", name);
            on_disc[i].native = file;
            on_disc[i].size = size;
        }
        if (strcmp(on_disc[i].name, name)) continue;
        memset(AT(A0), 0, 32);
        U32(A0) = (i + 1) * RANGE;
        U32(A0 + 4) = (u32)on_disc[i].size;
        GIVE(1);
        return;
    }
    GIVE(0);
}
void n_sceCdRead(void) {
    const u32 file = A0 / RANGE - 1, bytes = A1 * SECTOR;
    if (file >= ON_DISC || !on_disc[file].name[0] || A2 < CODE || A2 + bytes > MEMORY_SIZE)
        fail("disc read of sector %08x, %u bytes to %08x", A0, bytes, A2);
    machine_read_later(on_disc[file].native, (u64)(A0 % RANGE) * SECTOR, AT(A2), bytes);
    GIVE(1);
}

// --- The library the installer adds (installer/prepare.cpp) ---
// GEN/ADDED.HDR says where each added file is. Its archives follow GH2's own
// in the game's numbering, and a file in it is found before one of GH2's.
enum { ADDED_PARTS = 16, GH2_ARCHIVE_BLOCK = 0x450000 - 1728 };
static struct Added { u64 hash; u32 part, at, size, unpacked; } *added; // in the order of hash
static struct { int file; u32 size; } added_part[ADDED_PARTS];
static u32 added_files, added_parts;
static void added_open(void) {
    static int tried;
    if (tried) return;
    tried = 1;
    u64 size;
    const int f = machine_open("GEN\\ADDED.HDR", &size);
    if (f < 0) { say("no added library\n"); return; }
    u32 head[4], sizes[ADDED_PARTS];
    if (machine_read(f, 0, head, sizeof head) != sizeof head || head[0] != 0x41434847 || head[1] != 1 || head[2] > ADDED_PARTS ||
        size != sizeof head + head[2] * 4 + (u64)head[3] * sizeof *added) fail("GEN\\ADDED.HDR is not this version's");
    const unsigned bytes = head[3] * sizeof *added;
    if (machine_read(f, sizeof head, sizes, head[2] * 4) != (int)(head[2] * 4) || !(added = machine_keep(bytes)) ||
        machine_read(f, sizeof head + head[2] * 4, added, bytes) != (int)bytes) fail("GEN\\ADDED.HDR could not be read");
    machine_close(f);
    for (u32 i = 0; i < head[2]; ++i) {
        char name[32];
        snprintf(name, sizeof name, "GEN\\ADDED_%u.ARK", (unsigned)i);
        added_part[i].file = machine_open(name, &size);
        added_part[i].size = sizes[i];
        if (added_part[i].file < 0 || size != sizes[i]) fail("%s is missing or cut short", name);
    }
    for (u32 i = 0; i < head[3]; ++i)
        if (added[i].part >= head[2] || (u64)added[i].at + added[i].size > sizes[added[i].part] || (i && added[i - 1].hash >= added[i].hash)) fail("GEN\\ADDED.HDR is damaged");
    added_parts = head[2];
    added_files = head[3];
    say("added library: %u files in %u archives\n", (unsigned)added_files, (unsigned)added_parts);
}
static u32 gh2_parts(u32 archive) { return U32(archive); }
static const struct Added* added_find(const char* in, const char* name) {
    added_open();
    u64 hash = 0xcbf29ce484222325ull;
    for (; *in; ++in) hash = (hash ^ (u8)*in) * 0x100000001b3ull;
    for (; *name; ++name) hash = (hash ^ (u8)*name) * 0x100000001b3ull;
    u32 from = 0, to = added_files;
    while (from < to) {
        const u32 mid = (from + to) / 2;
        if (added[mid].hash < hash) from = mid + 1; else to = mid;
    }
    return from < added_files && added[from].hash == hash ? &added[from] : 0;
}
static int library_size(const char* name) { const struct Added* f = added_find("", name); return f ? (int)f->size : -1; }
int added_size(const char* name) { const int size = library_size(name); return size < 0 ? packs_size(name) : size; }
int added_read(const char* name, u32 at, void* to, u32 size) {
    const struct Added* f = added_find("", name);
    if (!f || at > f->size || size > f->size - at) return -1;
    return machine_read(added_part[f->part].file, (u64)f->at + at, to, size);
}
void n_GetFileInfo__7ArchivePCcRiRUiT2T2(void) { // archive, name, &part, &offset, &size, &unpacked size
    const char *name = A1 ? TEXT(A1) : "", *in[3];
    while (name[0] == '.' && name[1] == '/') name += 2;
    added_open();
    char lent[160];
    if (packs_lent(name, lent, sizeof lent)) { // the game's own look needs the name in its memory: as one of its words
        const __typeof__(R) kept = R;
        const u32 word = game_word(lent);
        R = kept;
        R.r[5] = (s32)word;
        name = TEXT(word);
    }
    for (int i = 0, n = *name && added_files ? game_places(name, in) : 0; i < n; ++i) {
        u32 part, at, size;
        const int packed = !*in[i] ? packs_find(name, library_size, added_read, &part, &at, &size) : 0; // players' packs, after what a guest career or venue has of its own
        if (packed) {
            U32(A2) = packed == 2 ? part : gh2_parts(A0) + ADDED_PARTS + part;
            U32(A3) = at;
            U32(R.r[8]) = size;
            U32(R.r[9]) = 0;
            GIVE(1);
            return;
        }
        const struct Added* f = added_find(in[i], name);
        if (!f) continue;
        U32(A2) = gh2_parts(A0) + f->part;
        U32(A3) = f->at;
        U32(R.r[8]) = f->size;
        U32(R.r[9]) = f->unpacked;
        GIVE(1);
        return;
    }
    o_GetFileInfo__7ArchivePCcRiRUiT2T2();
    if (!R.r[2]) say("not in the archives: %s\n", name);
}
void n_IsValidBlock__7Archiveii(void) { // archive, part, block
    const u32 part = A1 - gh2_parts(A0);
    if ((s32)A1 >= (s32)gh2_parts(A0) && part >= ADDED_PARTS && packs_part_size(part - ADDED_PARTS)) {
        GIVE((s32)A2 >= 0 && A2 <= (packs_part_size(part - ADDED_PARTS) - 1) / U32(GH2_ARCHIVE_BLOCK));
        return;
    }
    if ((s32)A1 < (s32)gh2_parts(A0) || part >= added_parts) { o_IsValidBlock__7Archiveii(); return; }
    GIVE((s32)A2 >= 0 && A2 <= (added_part[part].size - 1) / U32(GH2_ARCHIVE_BLOCK));
}
void n_CDRead__FiiiPv(void) { // part, sector, sectors, to; 1 when it could not start
    const u32 part = A0 - gh2_parts(U32(0x3e0000 - 6412)), bytes = A2 * SECTOR; // TheArchive
    const int packed = (s32)part >= ADDED_PARTS && packs_part_size(part - ADDED_PARTS);
    if (!packed && ((s32)part < 0 || part >= added_parts)) { o_CDRead__FiiiPv(); return; }
    if (A3 < CODE || A3 + bytes > MEMORY_SIZE) fail("added read of %u bytes to %08x", bytes, A3);
    if (packed) { packs_read(part - ADDED_PARTS, (u64)A1 * SECTOR, AT(A3), bytes); GIVE(0); return; }
    machine_read_later(added_part[part].file, (u64)A1 * SECTOR, AT(A3), bytes);
    GIVE(0);
}
TODO(sceCdStInit) TODO(sceCdStStart) TODO(sceCdStRead) TODO(sceCdStStop)

// --- The second processor, which this machine does not have ---
#define ANSWER(name, v) void n_##name(void) { GIVE(v); }
ANSWER(sceSifInitRpc, 0) ANSWER(sceSifInitIopHeap, 0) ANSWER(sceSifSyncIop, 1) ANSWER(sceSifRebootIop, 1)
ANSWER(sceSifLoadModule, 1) ANSWER(sceSifFreeIopHeap, 0) ANSWER(sceSifCheckStatRpc, 0)
ANSWER(sceSifSetRpcQueue, 0) ANSWER(sceSifRegisterRpc, 0) ANSWER(sceSifDmaStat, -1) ANSWER(sceSifSetDma, 1)
TODO(sceSifAllocIopHeap)
static u32 synth_client; // what the game talks to the sound program through
void n_sceSifBindRpc(void) {
    if ((u32)R.r[5] == 0x75433178) synth_client = A0;
    S32(A0 + 36) = 1;
    GIVE(0);
}
void n_sceSifCallRpc(void) {
    if (A0 == synth_client) for (u32 at = (u32)R.r[7], end = at + (u32)R.r[8]; at + 8 <= end;) {
        const u32 command = U32(at), n = U32(at + 4);
        at += 8;
        if (n > end - at) break;
        sound_command(command, AT(at), n);
        at = (at + n + 3) & ~3u;
    }
    GIVE(0);
}
// The answers go to the function the game set for them, through the buffer
// its own server receives into.
void n_CtlClientPoll__Fv(void) {
    const u32 handler = U32(0x3de454);
    u32 command;
    u8 data[16];
    for (int n; handler && (n = sound_answer(&command, data)) >= 0;) {
        memcpy(AT(0x484340), data, n);
        R.r[4] = (s32)command;
        R.r[5] = n ? 0x484340 : 0;
        R.r[6] = n;
        ps2_call(handler);
    }
    o_CtlClientPoll__Fv();
}
// The game runs its song clock by itself and only sets it right when it is a
// tenth of a second out. The sound here is heard a little after it is made, and
// so are pictures seen: this far ahead of the sound, the notes arrive with it.
enum { CLOCK_AHEAD = 42, CLOCK_SLACK = 8 };
struct Clock song_clock;
void n_Poll__8StreamEE(void) {
    const u32 self = A0, sp = R.sp;
    o_Poll__8StreamEE();
    R.sp = sp;
    if (U32(self + 76) != 4 || U32(self + 300) || S32(self + 292) != 0) return; // playing, from the start of the song
    const float line = sound_heard(U32(self + 40));
    if (line < 0) return;
    const s64 kept = R.r[2];
    R.r[4] = (s32)self; R.r[5] = 0;
    f_002314e8();
    const float heard = line * 28000 / (s32)R.r[2];
    R.r[4] = (s32)(self + 304);
    f_002d4018();
    const float ahead = R.f[0] - heard;
    R.r[2] = kept;
    song_clock.ms = R.f[0];
    song_clock.at = machine_ticks();
    static struct { u32 id; float sum, low, high; int n; } of[4], *c;
    c = &of[U32(self + 40) % 4];
    if (c->id != U32(self + 40)) { memset(c, 0, sizeof *c); c->id = U32(self + 40); }
    if (!c->n || ahead < c->low) c->low = ahead;
    if (!c->n || ahead > c->high) c->high = ahead;
    c->sum += ahead;
    if (++c->n == 60) { say("stream %u: clock ahead of the sound by %d us, %d to %d\n", c->id, (int)(c->sum / 60 * 1000), (int)(c->low * 1000), (int)(c->high * 1000)); 
        const float slack = CLOCK_SLACK * song_pace, out = c->sum / 60 - CLOCK_AHEAD * song_pace; // the clock is the song's, which may be slowed down
        if (c->high - c->low < slack && (out > slack || out < -slack)) {
            R.r[4] = (s32)(self + 304);
            R.f[12] = song_clock.ms - out;
            f_002d3f58();
            R.r[2] = kept;
        }
        c->n = 0; c->sum = 0;
    }
}
void n_SPUStartSend__FPvii(void) { sound_upload((u32)R.r[6], AT(A0), (u32)R.r[5]); }
void n_sceSifRpcLoop(void) { for (;;) n_SleepThread(); }
ANSWER(sceSdRemote, 0) ANSWER(sceSdRemoteInit, 0)

// --- Controllers are in remote.c. Keyboard, memory cards: nothing plugged in yet ---
ANSWER(sceMtapInit, 1) ANSWER(sceMtapPortOpen, 0) ANSWER(sceMtapPortClose, 0) ANSWER(sceMtapGetConnection, 0)
ANSWER(sceUsbKbInit, -1) ANSWER(sceUsbKbEnd, 0) ANSWER(sceUsbKbGetInfo, -1) ANSWER(sceUsbKbRead, -1) ANSWER(sceUsbKbSync, 0)
ANSWER(sceUsbKbSetLEDMode, 0) ANSWER(sceUsbKbSetRepeat, 0) ANSWER(sceUsbKbSetCodeType, 0)
ANSWER(sceUsbKbSetArrangement, 0) ANSWER(sceUsbKbSetReadMode, 0) ANSWER(sceUsbKbClearRbuf, 0)
ANSWER(sceMcInit, 0) ANSWER(sceMcEnd, 0) ANSWER(sceMcOpen, -10) ANSWER(sceMcMkdir, -10) ANSWER(sceMcClose, -10)
ANSWER(sceMcRead, -10) ANSWER(sceMcWrite, -10) ANSWER(sceMcSync, -1) ANSWER(sceMcGetInfo, -10) ANSWER(sceMcGetDir, -10)
ANSWER(sceMcFormat, -10) ANSWER(sceMcDelete, -10)

ANSWER(sceScfGetSummerTime, 0) ANSWER(sceScfGetLocalTimefromRTC, 0) ANSWER(sceScfGetLanguage, 1) ANSWER(sceScfSetT10kConfig, 0)

// --- Screen hardware: replaced by the renderer in the next stage ---
ANSWER(sceGsResetPath, 0) ANSWER(sceGsResetGraph, 0) ANSWER(sceGsSyncPath, 0) ANSWER(sceGsSyncVCallback, 0)
ANSWER(sceGsExecStoreImage, 0) ANSWER(sceDmaReset, 0)
void n_sceGsSyncV(void) { machine_wait_frame(); GIVE(0); }

// Sphere > Frustum: is the sphere wholly behind any of the six planes?
// The original read this from the vector unit's sign flag.
void n___gt__FRC6SphereRC7Frustum(void) {
    const float x = F32(A0), y = F32(A0 + 4), z = F32(A0 + 8), radius = F32(A0 + 16);
    int outside = 0;
    for (u32 p = A1; p < A1 + 96; p += 16)
        outside |= x * F32(p) + F32(p + 12) + y * F32(p + 4) + z * F32(p + 8) + radius < 0;
    GIVE(outside ? 0x80 : 0);
}

void f_00100000(void); // GH2's own main
void game_start(void) {
    machine_float_mode();
    strcpy(TEXT(KERNEL_ARGUMENT), "cdrom0:\\SLUS_214.47;1");
    R.sp = MEMORY_SIZE - 64;
    R.r[4] = 1;
    // Where the original start-up code keeps the argument list.
    S32(0x467200) = 1;
    U32(0x467204) = KERNEL_ARGUMENT;
    R.r[5] = 0x467204;
    f_00100000();
    say("main returned\n");
}
