#pragma once

#include "program.h"

namespace ghx {
struct Image {
    uint32_t offset, bytes, width, height, allocatedWidth, allocatedHeight, levels, format;
};
struct Pass {
    uint32_t texture, blend, depth, flags;
    Vector color;
    float uv[6];
    uint32_t texgen;
    Vector coordinates[3];
    enum : uint32_t {
        Wrap = 1, Nearest = 2, Cut = 4, WriteAlpha = 8, TestDest = 16, Decal = 32,
        Prelit = 64, VertexDynamic = 128, Environ = 256, Intensify = 512,
        Highlight = 1024, CutHalf = 2048
    };
};
static_assert(sizeof(Image) == 32 && sizeof(Pass) == 108);

struct Lighting {
    Vector ambient;
    Vector directions[3]; // four directional lights packed by axis
    Vector diffuse[4];
};

class Materials {
public:
    // The arena and its bank stay resident until the last draw retires.
    bool load(const char* path, uint32_t offset, uint32_t bytes, void* storage, uint32_t capacity);
    uint32_t count() const { return passes; }
    // Animation can select another resident image or change colour/UVs.
    bool animate(uint32_t id, uint32_t image, Vector color, const float (&uv)[6]);
    bool accepts(uint32_t id, uint32_t image) const;
    const Pass* get(uint32_t id) const { return id < passes ? records + id : nullptr; }
    bool draw(const Geometry& geometry, const View& view, const Camera& camera,
              const Palette* palettes, uint32_t count, const Program (&programs)[5],
              const Lighting& lights, DrawStats& stats) const;
private:
    struct Binding {
        const Materials& bank;
        const Lighting& lights;
    };
    static bool bind(void* context, uint32_t material, float tileV, Surface& surface);
    bool valid(const Pass& pass) const;
    const Image* images = nullptr;
    Pass* records = nullptr;
    uint32_t address = 0, textures = 0, passes = 0;
};
} // namespace ghx
