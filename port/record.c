// Footage: the chip copies each picture it finishes into a spare buffer, and a
// thread writes those to F: with the time each reached the screen, beside the very sound
// that was played. A picture the disk has no time for is counted and left out;
// the game is never held up or slowed to suit the recording.
#include "runtime.h"
#include "sound.h"
#include "gpu.h"
#include <hal/video.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

enum { BUFFERS = 6, PICTURE = FILM_WIDTH * FILM_HEIGHT * 2, SOUND = 1 << 18, PIECE_BYTES = 1920 };
volatile u32 recorder; // set from outside: 1 starts, 3 stops; 2 while it runs
static u8* pictures;
static u32 physical;
static volatile struct { u32 frame, state; } slot[BUFFERS]; // 0 free, 1 in use
static u8* sound; // a ring, each half written when full
static volatile u32 sound_in;
static u32 sound_out, next_slot, oldest, written, left_out;
static volatile u64 sound_from;
static u64 times[4096];

static HANDLE create(const char* path) {
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_FLAG_NO_BUFFERING, 0);
    if (f == INVALID_HANDLE_VALUE) say("recording: %s refused\n", path);
    return f;
}
// From the sound thread, in the order played. ahead: 1/100 s until this is heard.
void record_sound(const s16* piece, u32 bytes, u32 ahead) {
    if (recorder != 2 || sound_in - sound_out > SOUND - bytes) return;
    if (!sound_from) sound_from = KeQueryPerformanceCounter() + ahead * KeQueryPerformanceFrequency() / 100;
    for (u32 done = 0; done < bytes;) {
        const u32 at = sound_in % SOUND, n = SOUND - at < bytes - done ? SOUND - at : bytes - done;
        memcpy(sound + at, (const u8*)piece + done, n);
        done += n;
        sound_in += n;
    }
}
// At the end of drawing a picture: where the chip should copy it, or 0.
u32 record_picture(u32 frame) {
    if (recorder != 2) return 0;
    if (slot[next_slot].state || written >= 4096 - BUFFERS) { ++left_out; return 0; }
    slot[next_slot].frame = frame;
    slot[next_slot].state = 1;
    const u32 at = physical + next_slot * PICTURE;
    next_slot = (next_slot + 1) % BUFFERS;
    return at;
}
static DWORD WINAPI writer(LPVOID unused) {
    (void)unused;
    HANDLE video = 0, audio = 0;
    DWORD n;
    for (;; Sleep(1)) {
        if (recorder == 1) {
            video = create("D:\\video.raw");
            audio = create("D:\\sound.raw");
            sound_in = sound_out = next_slot = oldest = written = left_out = 0;
            sound_from = 0;
            recorder = 2;
        }
        if (!video) continue;
        if (slot[oldest].state && (s32)(gpu_finished() - slot[oldest].frame) >= 0) {
            times[written] = gpu_shown_at(slot[oldest].frame);
            WriteFile(video, pictures + oldest * PICTURE, PICTURE, &n, 0);
            ++written;
            slot[oldest].state = 0;
            oldest = (oldest + 1) % BUFFERS;
        }
        if (sound_in - sound_out >= SOUND / 4) {
            WriteFile(audio, sound + sound_out % SOUND, SOUND / 4, &n, 0);
            sound_out += SOUND / 4;
        }
        if (recorder == 3 && oldest == next_slot && !slot[oldest].state) {
            CloseHandle(video);
            CloseHandle(audio);
            video = 0;
            HANDLE f = CreateFileA("D:\\times.raw", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
            const u64 head[2] = {KeQueryPerformanceFrequency(), sound_from};
            WriteFile(f, head, 16, &n, 0);
            WriteFile(f, for_the_system(times), written * 8, &n, 0);
            CloseHandle(f);
            say("recorded %u pictures, %u left out\n", written, left_out);
            recorder = 0;
        }
    }
}
unsigned record_memory_wanted(void) { // only when asked for
    return GetFileAttributesA("D:\\record.txt") == INVALID_FILE_ATTRIBUTES ? 0 : BUFFERS * PICTURE + SOUND + (64 << 10);
}
void record_start(void) {
    if (!record_memory_wanted()) return;
    pictures = MmAllocateContiguousMemoryEx(BUFFERS * PICTURE, 0, 0x3ffffff, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE);
    sound = MmAllocateContiguousMemoryEx(SOUND, 0, 0x3ffffff, 4096, PAGE_READWRITE);
    if (!pictures || !sound) { say("no memory for recording\n"); return; }
    physical = MmGetPhysicalAddress(pictures);
    gpu_recording(physical, BUFFERS * PICTURE);
    const HANDLE t = CreateThread(0, 32 << 10, writer, 0, 0, 0);
    if (t) SetThreadPriority(t, THREAD_PRIORITY_HIGHEST);
}
