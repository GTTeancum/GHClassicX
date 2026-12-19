#pragma once

#include "session.h"
#include "stems.h"

namespace ghx {
// Exclusive owner of the NXDK audio backend. Initialize once at application
// startup without SDL_INIT_AUDIO. The open stem bank must outlive playback.
class Playback final : public SongAudio {
public:
    explicit Playback(Stems& bank) : stems(bank) {}
    Playback(const Playback&) = delete;
    Playback& operator=(const Playback&) = delete;
    ~Playback();
    bool initialize();
    bool start(uint32_t first, uint32_t limit, PlaybackRate rate, uint64_t& consumed) override;
    bool startPreview(uint32_t first, uint32_t limit, PlaybackRate rate, SDL_atomic_t& cancel);
    bool cursor(uint64_t& consumed) override;
    bool pause(uint64_t& consumed) override;
    bool resume(uint64_t& consumed) override;
    void mix(uint8_t seat, bool audible, uint8_t bend, bool powered) override;
    void stop() override;
private:
    static constexpr unsigned frames = 256, depth = 5;
    Stems& stems;
    Stereo* dma = nullptr;
    SDL_mutex* lock = nullptr;
    SDL_Thread* worker = nullptr;
    SDL_atomic_t quit{}, failed{}, control[2]{};
    uint64_t duration = 0, played = 0, submitted = 0;
    bool paused = false, silentTail = false;
    uint32_t lastProgress = 0;
    PlaybackRate speed{};
    uint32_t fraction = 0;
    StemSpan span{};
    unsigned used = 0;
    struct Frame { Stereo voice[3]; };
    Frame a{}, b{};
    int gain[3]{};
    bool previewing = false;
    bool begin(uint32_t first, uint32_t limit, PlaybackRate rate, uint64_t& consumed,
               SDL_atomic_t* cancel);
    bool read(Frame& frame);
    bool render(Stereo* dst, unsigned count);
    bool submit();
    bool observe();
    static int SDLCALL feed(void* context);
};
} // namespace ghx
