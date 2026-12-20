#pragma once

#include "pose.h"
#include "session.h"

namespace ghx {
class Materials;
namespace motion {
// Track zero, in the same tick-microsecond units as the chart compiler.
// Reset and replay before practice playback so seeking costs nothing per draw.
struct VenueTempo {
    uint64_t elapsed = 0;
    uint32_t division = 0, tick = 0, micros = 500000, anchor = 0;
    constexpr void change(uint32_t at, uint32_t sample, uint32_t value) {
        elapsed += uint64_t(at - tick) * micros;
        tick = at;
        anchor = sample;
        micros = value;
    }
    constexpr double frame(uint32_t sample) const {
        // 48000 samples per 10^6 microseconds reduces to 6/125.
        const double delta = sample == anchor ? 0. :
            (double(sample) * division * 125. - double(elapsed) * 6.) / (6. * micros);
        return (tick + delta) * 480. / division;
    }
    // Invert only the active tempo segment. Pending tasks are drained
    // through its last sample before installing the next tempo.
    constexpr uint32_t sampleAt(double frame) const {
        const double delta = frame * division / 480. - tick;
        const double sample = (double(elapsed) + delta * micros) * 6. / (division * 125.);
        return sample <= anchor ? anchor : sample >= UINT32_MAX ? UINT32_MAX : uint32_t(sample + .5);
    }
};
struct SurfaceState {
    uint32_t image;
    float color[4], uv[6];
};
struct Track {
    uint32_t node, kind, offset, count;
    float begin, end;
};
struct Play {
    uint32_t begin, end, fadeIn, fadeOut, first, count, clock, offset, filters;
};
struct Clock { uint32_t offset, points; };
enum SwitchFlag : uint32_t { Loop = 1, Milliseconds = 2, Duration = 4, FromCurrent = 8 };
struct Switch {
    float from, to, rateOrDuration, blend;
    uint32_t flags;
};
struct Run {
    Switch action;
    uint32_t sample;
    float beatFrame;
};
struct Filter { float scale, offset, low, high; uint32_t loop; };
struct Driver {
    uint32_t first, count;
    Run current, prior;
    Filter filter;
    bool start(Switch command, uint32_t sample, float beatFrame);
};
struct Rotation {
    float q[4], scale[3];
    uint32_t changed;
};
}

class Motion {
public:
    // A single persistent arena holds the immutable bank and live pose.
    bool load(const char* path, uint32_t offset, uint32_t bytes, void* arena, uint32_t capacity,
              Materials& surfaces);
    bool sample(uint32_t songSample);
    StageEvents events(StageEvents cues = {});
    const motion::VenueTempo& venueTempo() const { return tempo; }
    bool attach(StageEvents events, const motion::Driver* slots, unsigned count);
    void view(View& v) const { v.world = world; v.nodeCount = nodes; }
    const Palette* palettes() const { return palette; }
    unsigned skinCount() const { return skins; }
    unsigned nodeCount() const { return nodes; }
private:
    const uint8_t* data = nullptr;
    const uint32_t* parents = nullptr;
    const Transform* rest = nullptr;
    const Skin* bindings = nullptr;
    const motion::Track* tracks = nullptr;
    const motion::Play* plays = nullptr;
    const motion::Clock* clocks = nullptr;
    Transform *local = nullptr, *world = nullptr;
    motion::Rotation* rotations = nullptr;
    Palette* palette = nullptr;
    Materials* materials = nullptr;
    const uint32_t* passIds = nullptr;
    motion::SurfaceState *defaults = nullptr, *current = nullptr;
    unsigned passCount = 0;
    uint32_t nodes = 0, skins = 0, playCount = 0, previous = 0;
    bool sampled = false;
    motion::VenueTempo tempo{};
    StageEvents downstream{};
    StageEvents venue{};
    const motion::Driver* drivers = nullptr;
    unsigned driverCount = 0, trackCount = 0;
    void apply(const motion::Track& track, float frame, float weight);
};
} // namespace ghx
