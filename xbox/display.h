#pragma once

#include "scanout.h"
#include "stage.h"

namespace ghx {
enum class Resolution { P480, P720 };
enum class VideoError : unsigned {
    None, Encoder, Mode, Graphics, Layout, LostEvents, Readback, Queue,
    Timeout, Ownership, Frame, Logging
};
struct VideoInfo {
    unsigned width, height, pitch, bpp, refresh, encoder;
    unsigned columns, rows, stride, pixel;
    GhxBuffers buffers;
    uint64_t frequency;
};
struct Frame {
    uint64_t start, acquired, simulated, submitted, completed, audio;
    uint32_t id, address, epoch, sample, poll, wraps, emptyPolls;
    Phase phase;
    Mode mode;
    uint8_t players;
    DrawStats draws;
};
struct Observation {
    Frame frame;
    uint64_t tick;
    uint32_t blank, periods, skipped;
    bool repeated;
};

// Receives the completed interval after the following blank confirms
// address continuity. Implementations must buffer without disk waits.
struct Trace {
    void* context;
    bool (*video)(void*, const VideoInfo&);
    bool (*interval)(void*, const Observation&);
    void (*error)(void*, VideoError);
};
struct SceneFrame {
    Lens camera;
    Lighting lights;
    uint32_t clear;
    const int8_t* visibility;
};

struct GameDraw {
    void* context;
    bool (*prepare)(void*, const Concert&, const VideoInfo&, SceneFrame&);
    bool (*overlay)(void*, const Concert&, const VideoInfo&, DrawStats&);
};

class Display {
public:
    Display() = default;
    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;
    ~Display() { close(); }
    bool open(Resolution resolution, Trace trace);
    void close();
    const VideoInfo& info() const { return video; }
    VideoError error() const { return failure; }
    // Reserve before polling input. The same frame stays owned until
    // submit, then the GPU owns it until the display advances past it.
    bool acquire();
    void simulation(const Concert& concert);
    void menuSample(uint32_t at);
    bool frameError() { return fail(VideoError::Frame); }
    bool submit(const DrawStats& stats);
    bool playFrame(Concert& concert, Stage& stage, const Program (&programs)[5], GameDraw game);
    bool retire();
    // Run a blocking scene change on the application thread after retirement.
    // The callback may read info(), but must not submit or poll the display.
    bool transition(bool (*load)(void*), void* context);
private:
    VideoInfo video{};
    Trace trace{};
    VideoError failure = VideoError::None;
    Frame pending[2]{}, front{}, next{};
    unsigned queued = 0, serial = 0, startWrap = 0;
    uint32_t blank = 0, distinctBlank = 0, observedId = 0, distinctEpoch = 0, distinctSample = 0;
    uint64_t tick = 0;
    bool initialized = false, recording = false, active = false;
    bool poll();
    bool observe(const GhxBlank& b);
    bool fail(VideoError error);
};
} // namespace ghx
