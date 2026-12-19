#pragma once

#include "pose.h"
#include "session.h"

namespace ghx {
class Materials;
namespace motion {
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
    StageEvents downstream{};
    void apply(const motion::Track& track, float frame, float weight);
};
} // namespace ghx
