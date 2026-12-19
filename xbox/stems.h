#pragma once

#include "set.h"
#include <SDL.h>
#include <stdio.h>

namespace ghx {
struct Stereo {
    int16_t left, right;
};
static_assert(sizeof(Stereo) == 4);

struct StemSpan {
    const Stereo* plane[3]; // backing, lead, rhythm/bass
    uint32_t frames;
};

enum class StreamState : uint8_t { Ready, Waiting, End, Error };

// One disk producer and one audio consumer. The caller supplies a persistent
// arena. Open, seek and close only at load boundaries with the consumer idle.
class Stems {
public:
    static constexpr unsigned blockFrames = 8192, slots = 8;
    static constexpr unsigned maxIndex = 128 * 1024;
    static constexpr unsigned capacity = maxIndex + slots * blockFrames * 3 * sizeof(Stereo);
    Stems() = default;
    Stems(const Stems&) = delete;
    Stems& operator=(const Stems&) = delete;
    ~Stems() { close(); }
    bool open(const char* path, uint32_t offset, uint32_t length,
              const Setup& setup, void* storage, uint32_t bytes);
    bool seek(uint32_t first, uint32_t limit);
    void close();
    // A span remains valid until consumed. Never wait on I/O in this pair.
    StreamState peek(StemSpan& span);
    bool consume(uint32_t frames);
    uint8_t seatMask(unsigned plane) const { return plane < 3 ? seats[plane] : 0; }
    unsigned voices() const { return channels; }
    uint32_t position() const { return sample; }
    uint32_t length() const { return total; }
    uint32_t waitingPolls() const { return uint32_t(SDL_AtomicGet(&emptyPolls)); }

private:
    FILE* file = nullptr;
    uint32_t* index = nullptr;
    Stereo* ring = nullptr;
    uint32_t dataOffset = 0, total = 0, stride = 0, channels = 0;
    uint32_t firstBlock = 0, endBlock = 0, sample = 0, end = 0;
    mutable SDL_atomic_t emptyPolls{};
    uint8_t seats[3]{};
    SDL_Thread* worker = nullptr;
    SDL_sem *space = nullptr, *primed = nullptr;
    SDL_atomic_t ready{}, cancel{}, error{};
    static int SDLCALL produce(void* context);
    void halt();
    bool bind(uint32_t offset, uint32_t length, const Setup& setup);
};
} // namespace ghx
