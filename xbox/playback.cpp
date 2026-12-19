#include "playback.h"

#include <hal/audio.h>
#include <xboxkrnl/xboxkrnl.h>
#include <string.h>

extern "C" AC97_DEVICE ac97Device;

namespace ghx {
namespace {
// NXDK's AC97 driver exports the descriptor lists. Poll CIV and PICB
// directly because completion callbacks can coalesce across descriptors.
constexpr unsigned pcm = 0x110, digital = 0x170;
volatile uint8_t* bus(unsigned base) {
    return reinterpret_cast<volatile uint8_t*>(ac97Device.mmio) + base;
}
bool reset(unsigned base, volatile AC97_DESCRIPTOR* descriptors) {
    auto* r = bus(base);
    r[11] = 2;
    for (unsigned n = 0; n < 10000; ++n) {
        if (r[11] & 2) continue;
        r[6] = 0xff;
        ac97Device.mmio[base / 4] = MmGetPhysicalAddress(const_cast<AC97_DESCRIPTOR*>(descriptors));
        return true;
    }
    return false;
}
void run(bool enabled) {
    bus(pcm)[11] = enabled ? 1 : 0;
    bus(digital)[11] = enabled ? 1 : 0;
}
void describe(volatile AC97_DESCRIPTOR& d, unsigned address, unsigned count) {
    d.bufferStartAddress = address;
    d.bufferLengthInSamples = count * 2;
    d.bufferControl = 0;
}
int16_t clip(int value) {
    return int16_t(value < -32768 ? -32768 : value > 32767 ? 32767 : value);
}
struct Guard {
    SDL_mutex* mutex;
    explicit Guard(SDL_mutex* m) : mutex(m) { SDL_LockMutex(m); }
    ~Guard() { SDL_UnlockMutex(mutex); }
};
}

bool Playback::initialize() {
    if (dma) return true;
    if (!lock) lock = SDL_CreateMutex();
    if (!lock || ac97Device.mmio) return false;
    dma = static_cast<Stereo*>(MmAllocateContiguousMemory(32 * frames * sizeof(Stereo)));
    if (!dma) return false;
    XAudioInit(16, 2, nullptr, nullptr);
    return true;
}

Playback::~Playback() {
    stop();
    if (dma) {
        // Never release memory still visible to a running bus master.
        if (reset(pcm, ac97Device.pcmOutDescriptor) &&
            reset(digital, ac97Device.pcmSpdifDescriptor)) MmFreeContiguousMemory(dma);
    }
    if (lock) SDL_DestroyMutex(lock);
}

void Playback::stop() {
    if (!dma) return;
    SDL_AtomicSet(&quit, 1);
    run(false);
    if (worker) SDL_WaitThread(worker, nullptr);
    worker = nullptr;
    paused = false;
}

void Playback::mix(uint8_t seat, bool audible, uint8_t bend, bool powered) {
    if (seat < 2) SDL_AtomicSet(control + seat, int(audible) | (int(powered) << 1) | (bend << 8));
}

bool Playback::read(Frame& frame) {
    frame = {};
    if (silentTail) return true;
    if (used == span.frames) {
        if (used && !stems.consume(used)) return false;
        used = 0;
        StreamState state = stems.peek(span);
        // A late disk block can still arrive while queued DMA plays. Only
        // the producer waits here. Never insert silence into an active song.
        const auto since = SDL_GetTicks();
        while (state == StreamState::Waiting && !SDL_AtomicGet(&quit)) {
            if (SDL_GetTicks() - since >= 250) return false;
            SDL_Delay(1);
            state = stems.peek(span);
        }
        if (state == StreamState::End) {
            silentTail = true;
            return true;
        }
        if (state != StreamState::Ready) return false;
    }
    for (unsigned i = 0; i < stems.voices(); ++i) frame.voice[i] = span.plane[i][used];
    ++used;
    return true;
}

bool Playback::render(Stereo* dst, unsigned count) {
    const unsigned audible = (SDL_AtomicGet(control) & 1) | ((SDL_AtomicGet(control + 1) & 1) << 1);
    const unsigned voices = stems.voices();
    int target[3]{};
    for (unsigned i = 0; i < voices; ++i) {
        const unsigned mask = stems.seatMask(i);
        target[i] = (!mask || (mask & audible)) ? 256 : 0;
        if (!submitted) gain[i] = target[i];
    }
    for (unsigned j = 0; j < count; ++j) {
        int left = 0, right = 0;
        const int weight = fraction ? int((fraction << 15) / speed.denominator) : 0;
        for (unsigned i = 0; i < voices; ++i) {
            // Slew mute transitions over 64 samples to avoid discontinuities.
            if (gain[i] != target[i]) gain[i] += gain[i] < target[i] ? 4 : -4;
            int l = a.voice[i].left, r = a.voice[i].right;
            if (weight) {
                l += ((b.voice[i].left - l) * weight) >> 15;
                r += ((b.voice[i].right - r) * weight) >> 15;
            }
            left += l * gain[i];
            right += r * gain[i];
        }
        if (previewing) {
            // Ramp the cut edges over 256 output samples without shifting the cue.
            const uint64_t at = submitted + j;
            const uint64_t edge = at < duration - at - 1 ? at : duration - at - 1;
            if (edge < 256) {
                left = (left >> 8) * int(edge);
                right = (right >> 8) * int(edge);
            }
        }
        dst[j] = {clip(left >> 8), clip(right >> 8)};
        fraction += speed.numerator;
        while (fraction >= speed.denominator) {
            fraction -= speed.denominator;
            a = b;
            if (!read(b)) return false;
        }
    }
    return true;
}

bool Playback::submit() {
    const unsigned slot = unsigned(submitted / frames) & 31;
    Stereo* dst = dma + slot * frames;
    const unsigned count = duration - submitted < frames ? unsigned(duration - submitted) : frames;
    if (!render(dst, count)) return false;
    // The final descriptor stays full length. Clamp the logical cursor at
    // the exact chart boundary even for a fractional practice rate.
    if (count < frames) memset(dst + count, 0, (frames - count) * sizeof(Stereo));
    const unsigned address = MmGetPhysicalAddress(dst);
    describe(ac97Device.pcmOutDescriptor[slot], address, frames);
    describe(ac97Device.pcmSpdifDescriptor[slot], address, frames);
    SDL_MemoryBarrierRelease();
    Guard guard(lock);
    if (worker && ((bus(pcm)[6] | bus(digital)[6]) & 0x14)) return false;
    submitted += frames;
    bus(pcm)[5] = uint8_t(slot);
    bus(digital)[5] = uint8_t(slot);
    return true;
}

// Caller holds lock. At most depth descriptors can be outstanding, so
// the most recent submitted epoch disambiguates the 5-bit hardware index.
bool Playback::observe() {
    if (played == duration) return true;
    // A stuck cursor fails the session. Wall time is never used to
    // advance the chart or to infer a number of played samples.
    const auto tick = SDL_GetTicks();
    auto* r = bus(pcm);
    for (unsigned attempt = 0; attempt < 8; ++attempt) {
        const unsigned current = r[4] & 31;
        const unsigned words = *reinterpret_cast<volatile uint16_t*>(r + 8);
        const unsigned status = r[6];
        if ((r[4] & 31) != current || words > frames * 2) continue;
        if (status & 0x10) return false; // FIFO error
        if (status & 4) {
            if (submitted < duration) return false;
            played = duration;
            return true;
        }
        // A zero before the first DMA fetch must not advance the clock.
        if (!words) continue;
        const uint64_t last = submitted / frames - 1;
        const unsigned behind = (unsigned(last) - current) & 31;
        if (behind > last || behind >= depth) return false;
        const uint64_t now = (last - behind + 1) * frames - (words + 1) / 2;
        if (now > played) {
            played = now < duration ? now : duration;
            lastProgress = tick;
        }
        return tick - lastProgress < 250;
    }
    return tick - lastProgress < 250;
}

int SDLCALL Playback::feed(void* context) {
    auto& p = *static_cast<Playback*>(context);
    while (!SDL_AtomicGet(&p.quit)) {
        bool fill = false;
        {
            Guard guard(p.lock);
            if (p.submitted >= p.duration) return 0;
            if (!p.paused) {
                if (!p.observe()) break;
                fill = p.submitted / frames - p.played / frames < depth;
            }
        }
        if (!fill) SDL_Delay(1);
        else if (!p.submit()) break;
    }
    if (!SDL_AtomicGet(&p.quit)) SDL_AtomicSet(&p.failed, 1);
    return 0;
}

bool Playback::start(uint32_t first, uint32_t limit, PlaybackRate rate, uint64_t& consumed) {
    return begin(first, limit, rate, consumed, nullptr);
}

bool Playback::startPreview(uint32_t first, uint32_t limit, PlaybackRate rate, SDL_atomic_t& cancel) {
    uint64_t consumed;
    mix(0, true, 0, false);
    mix(1, true, 0, false);
    return begin(first, limit, rate, consumed, &cancel);
}

bool Playback::begin(uint32_t first, uint32_t limit, PlaybackRate rate, uint64_t& consumed,
                     SDL_atomic_t* cancel) {
    stop();
    previewing = cancel != nullptr;
    if (!dma || !rate.numerator || !rate.denominator || first >= limit ||
        !reset(pcm, ac97Device.pcmOutDescriptor) ||
        !reset(digital, ac97Device.pcmSpdifDescriptor) || !stems.seek(first, limit)) return false;
    speed = rate;
    silentTail = false;
    duration = (uint64_t(limit - first) * rate.denominator + rate.numerator - 1) / rate.numerator;
    submitted = played = consumed = fraction = used = 0;
    span = {};
    SDL_AtomicSet(&failed, 0);
    SDL_AtomicSet(&quit, 0);
    if (!read(a) || !read(b)) return false;
    while (submitted < duration && submitted < depth * frames)
        if (!submit()) return false;
    Guard guard(lock);
    worker = SDL_CreateThread(feed, "AC97", this);
    if (!worker || (cancel && SDL_AtomicGet(cancel))) return false;
    lastProgress = SDL_GetTicks();
    run(true);
    return true;
}

bool Playback::cursor(uint64_t& consumed) {
    if (!worker || SDL_AtomicGet(&failed)) return false;
    Guard guard(lock);
    if (!paused && !observe()) return false;
    consumed = played;
    return true;
}

bool Playback::pause(uint64_t& consumed) {
    if (!worker || SDL_AtomicGet(&failed)) return false;
    Guard guard(lock);
    run(false);
    paused = true;
    if (!observe()) return false;
    consumed = played;
    return true;
}

bool Playback::resume(uint64_t& consumed) {
    if (!worker || SDL_AtomicGet(&failed)) return false;
    Guard guard(lock);
    if (!paused) return false;
    consumed = played;
    paused = false;
    lastProgress = SDL_GetTicks();
    run(true);
    return true;
}
} // namespace ghx
