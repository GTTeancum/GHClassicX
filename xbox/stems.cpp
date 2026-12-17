#include "stems.h"

#include <string.h>

namespace ghx {
namespace {
constexpr uint32_t entry(unsigned value) {
    for (unsigned bit = 0; bit < 8; ++bit)
        value = (value >> 1) ^ ((value & 1) ? 0xedb88320u : 0);
    return value;
}
struct Crc {
    uint32_t table[256]{};
    constexpr Crc() {
        for (unsigned i = 0; i < 256; ++i) table[i] = entry(i);
    }
};
constexpr Crc crc{};
uint32_t checksum(const void* data, uint32_t bytes) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint32_t value = UINT32_MAX;
    while (bytes--) value = (value >> 8) ^ crc.table[(value ^ *p++) & 255];
    return ~value;
}
constexpr unsigned headerWords = 10;
}

bool Stems::open(const char* path, uint32_t offset, uint32_t length,
                 const Setup& setup, void* storage, uint32_t bytes) {
    close();
    if (!path || !storage || (uintptr_t(storage) & 3) || bytes < capacity ||
        (offset & 4095) || offset > INT32_MAX || length < 4096 ||
        length > INT32_MAX - offset || !setup.songId) return false;
    index = static_cast<uint32_t*>(storage);
    file = fopen(path, "rb");
    if (file && bind(offset, length, setup)) return true;
    close();
    return false;
}

bool Stems::bind(uint32_t offset, uint32_t length, const Setup& setup) {
    if (fseek(file, long(offset), SEEK_SET) || fread(index, 1, 4096, file) != 4096 ||
        memcmp(index, "GXA1", 4) || index[2] != 48000 || index[3] != blockFrames ||
        index[8] != uint32_t(setup.songId) || index[9] != uint32_t(setup.songId >> 32))
        return false;
    const unsigned size = index[1], blocks = index[6];
    total = index[4];
    channels = index[5];
    if (!total || blocks != 1 + (total - 1) / blockFrames ||
        channels < 2 || channels > 3 || size > maxIndex ||
        size != (((blocks + headerWords) * 4 + 4095) & ~4095u)) return false;
    stride = channels * blockFrames * sizeof(Stereo);
    if (uint64_t(blocks) * stride + size != length) return false;
    if (size > 4096 && fread(index + 1024, 1, size - 4096, file) != size - 4096) return false;
    const uint32_t expected = index[7];
    index[7] = 0;
    if (checksum(index, size) != expected) return false;
    dataOffset = offset + size;
    ring = reinterpret_cast<Stereo*>(index + maxIndex / 4);
    memset(seats, 0, sizeof(seats));
    for (unsigned i = 0; i < setup.count(); ++i) {
        const Part part = setup.player[i].part;
        const unsigned voice = (part == Part::Guitar || part == Part::CoopGuitar) ? 1 : 2;
        if (part > Part::Bass || voice >= channels) return false;
        seats[voice] |= uint8_t(1u << i);
    }
    return true;
}

void Stems::halt() {
    if (worker) {
        SDL_AtomicSet(&cancel, 1);
        SDL_SemPost(space);
        SDL_WaitThread(worker, nullptr);
        worker = nullptr;
    }
    if (space) SDL_DestroySemaphore(space);
    if (primed) SDL_DestroySemaphore(primed);
    space = primed = nullptr;
    sample = end = 0;
    SDL_AtomicSet(&ready, 0);
}

void Stems::close() {
    halt();
    if (file) fclose(file);
    file = nullptr;
    ring = nullptr;
    index = nullptr;
    channels = 0;
}

bool Stems::seek(uint32_t first, uint32_t limit) {
    halt();
    if (!file || first >= limit) return false;
    SDL_AtomicSet(&cancel, 0);
    SDL_AtomicSet(&error, 0);
    SDL_AtomicSet(&emptyPolls, 0);
    sample = first;
    end = limit < total ? limit : total;
    if (sample >= end) return true;
    firstBlock = sample / blockFrames;
    endBlock = 1 + (end - 1) / blockFrames;
    space = SDL_CreateSemaphore(slots);
    primed = SDL_CreateSemaphore(0);
    if (space && primed) worker = SDL_CreateThread(produce, "GXA1", this);
    if (worker && !SDL_SemWait(primed) && !SDL_AtomicGet(&error)) return true;
    halt();
    return false;
}

int SDLCALL Stems::produce(void* context) {
    auto& s = *static_cast<Stems*>(context);
    bool signalled = false;
    if (!fseek(s.file, long(s.dataOffset + s.firstBlock * s.stride), SEEK_SET)) {
        for (unsigned i = s.firstBlock; i < s.endBlock; ++i) {
            if (SDL_SemWait(s.space)) break;
            if (SDL_AtomicGet(&s.cancel)) return 0;
            auto* dst = s.ring + (i % slots) * blockFrames * s.channels;
            if (fread(dst, 1, s.stride, s.file) != s.stride ||
                checksum(dst, s.stride) != s.index[headerWords + i]) break;
            SDL_AtomicAdd(&s.ready, 1);
            if (i == s.firstBlock + 2 || i + 1 == s.endBlock) {
                if (!signalled) SDL_SemPost(s.primed);
                signalled = true;
            }
            if (i + 1 == s.endBlock) return 0;
        }
    }
    SDL_AtomicSet(&s.error, 1);
    if (!signalled) SDL_SemPost(s.primed);
    return -1;
}

StreamState Stems::peek(StemSpan& span) {
    span = {};
    if (!file || SDL_AtomicGet(&error)) return StreamState::Error;
    if (sample >= end) return StreamState::End;
    if (!SDL_AtomicGet(&ready)) {
        SDL_AtomicAdd(&emptyPolls, 1);
        return StreamState::Waiting;
    }
    const unsigned slot = (sample / blockFrames) % slots, at = sample % blockFrames;
    for (unsigned i = 0; i < channels; ++i)
        span.plane[i] = ring + (slot * channels + i) * blockFrames + at;
    span.frames = blockFrames - at;
    if (span.frames > end - sample) span.frames = end - sample;
    return StreamState::Ready;
}

bool Stems::consume(uint32_t frames) {
    if (!frames || sample >= end || frames > end - sample ||
        frames > blockFrames - sample % blockFrames || !SDL_AtomicGet(&ready)) return false;
    sample += frames;
    if (sample == end || sample % blockFrames == 0) {
        SDL_AtomicAdd(&ready, -1);
        if (SDL_SemPost(space)) return false;
    }
    return true;
}
} // namespace ghx
