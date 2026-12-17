#pragma once

#include "highway.h"
#include "residency.h"

namespace ghx {
enum class SceneError {
    None, Descriptor, Reference, Graphics, Camera, Memory, Font, Layout
};

class Scene {
public:
    explicit Scene(const Program (&programs)[5]) : highway(stage, programs) {}
    SceneError load(const Catalog& catalog, Residency& memory, const VideoInfo& video,
                    unsigned id, unsigned players, MemoryUse& usage);
    Stage stage;
    Highway highway;
    PaperLayout layout{};
    Lettering text{nullptr, 0, nullptr, 0};
private:
    Typeface fonts[64];
};
} // namespace ghx
