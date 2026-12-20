#pragma once

#include "concert.h"
#include "material.h"
#include "motion.h"

namespace ghx {
struct ScenePart {
    Extent file;
    void* arena;
    uint32_t capacity;
};
struct Lens {
    uint32_t node;
    float nearPlane, farPlane, verticalFov, zStart, zEnd;
    // Physical pixel rectangle and the full display's height/width ratio.
    unsigned x, y, width, height;
    float yRatio;
};
enum class StageLoad : uint8_t { Ready, Memory, Motion, Materials, Geometry };

class Stage {
public:
    // Pass events() to Concert. Keep the stage and its three arenas alive
    // across the session and through GPU retirement of the last use.
    StageEvents events(StageEvents cues = {}) { return motion.events(cues); }
    const motion::VenueTempo& venueTempo() const { return motion.venueTempo(); }
    bool attach(StageEvents cues, const motion::Driver* slots, unsigned count) {
        return loaded && motion.attach(cues, slots, count);
    }
    StageLoad load(ScenePart meshes, ScenePart textures, ScenePart animation);
    Materials& materials() { return surfaces; }
    bool beginFrame(unsigned width, unsigned height, uint32_t argb);
    bool sample(uint32_t at) { return loaded && motion.sample(at); }
    bool draw(const Lens& lens, const Lighting& lights, const Program (&programs)[5],
              DrawStats& stats, const int8_t* visibility = nullptr,
              const Placement* placements = nullptr, unsigned count = 0,
              const Label* labels = nullptr, unsigned labelCount = 0) const;
    unsigned drawCount() const { return geometry.count(); }
    unsigned nodeCount() const { return motion.nodeCount(); }
private:
    Motion motion;
    Geometry geometry;
    Materials surfaces;
    unsigned width = 0, height = 0;
    bool loaded = false;
};
} // namespace ghx
