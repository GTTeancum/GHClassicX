#pragma once

#include <stdint.h>

namespace ghx {
// Milo row vectors. Rows 0..2 are the axes and row 3 is translation.
struct Transform { float m[4][3]; };
struct Plane { float n[3], d; };
struct Bounds { float low[3], high[3]; };
struct MeshRange {
    uint32_t vertices, vertexCount, indices, indexCount;
    Bounds bounds;
};
struct Instance {
    uint32_t geometry, node, material, skin, showing;
};
// count 0..3 selects ambient/directional lights, 4 selects one point.
struct Environment {
    float ambient[3];
    uint32_t count, nodes[3];
    float colors[3][3], range;
};
static_assert(sizeof(Environment) == 68);
static_assert(sizeof(MeshRange) == 40 && sizeof(Instance) == 20);

struct SceneLimits { uint32_t nodes, materials, skins; };
struct Group { uint32_t first, count; };
struct Placement {
    Group group;
    float x, y, z;
    float sx = 1, sy = 1, sz = 1;
    float tileV = 1;
};
// Local X/Z coordinates in the animated label node's plane.
struct Letter {
    float left, top, right, bottom, u0, v0, u1, v1;
};
struct Label {
    uint32_t node, material;
    const Letter* letters;
    unsigned count;
    float color[4];
};
struct View {
    Plane planes[6]; // inward-facing world planes
    const Transform* world;
    const int8_t* visibility; // by node, -1 inherits authored state
    uint32_t nodeCount;
    const Placement* placements = nullptr;
    unsigned placementCount = 0;
    const Label* labels = nullptr;
    unsigned labelCount = 0;
};
struct DrawStats {
    uint32_t hidden, culled, draws, triangles, uploads, evictions;
    void add(const DrawStats& batch) {
        hidden += batch.hidden;
        culled += batch.culled;
        draws += batch.draws;
        triangles += batch.triangles;
        uploads += batch.uploads;
        evictions += batch.evictions;
    }
};

class Geometry {
public:
    // Load into a contiguous GPU-visible scene arena. The application
    // retains this memory through completion of the final GPU reference.
    bool load(const char* path, uint32_t offset, uint32_t bytes, void* storage,
              uint32_t capacity, SceneLimits limits);
    using Bind = bool (*)(void*, const Instance&, const Transform&, float tileV, const Environment*);
    // Binder selects material, shader and transform constants for this draw.
    bool draw(const View& view, Bind bind, void* context, DrawStats& stats) const;
    uint32_t count() const { return draws; }
private:
    struct Span { uint32_t first, end, node, showing; };
    const Span* spans = nullptr;
    const Environment* environments = nullptr;
    uint32_t spanCount = 0;
    const uint8_t* base = nullptr;
    const MeshRange* ranges = nullptr;
    const Instance* instances = nullptr;
    uint32_t address = 0, draws = 0, nodes = 0;
    void submit(const MeshRange& range) const;
};
} // namespace ghx
