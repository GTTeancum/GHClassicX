#pragma once

#include "highway.h"
#include "residency.h"

namespace ghx {
enum class SceneError {
    None, Descriptor, Reference, Graphics, Camera, Memory, Font, Layout
};

struct MenuValues {
    Offer offer{};
    char input[32]{};
    SongResult results[2]{};
    uint8_t players = 0;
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
    bool menu = false;
    bool compose(const MenuValues& values, const Setlist& list, const Saves& saves);
private:
    struct Field { uint32_t type, index; CaptionData caption; };
    const Field* fields = nullptr;
    unsigned fieldCount = 0, faceCount = 0;
    Typeface fonts[64];
};
} // namespace ghx
