#pragma once

#include "geometry.h"

namespace ghx {
constexpr uint32_t noNode = UINT32_MAX;
struct Bone {
    uint32_t node;
    Transform bind;
};
struct Skin { Bone bones[4]; };
struct Palette {
    Transform matrices[4];
    unsigned count;
};

// Installer sorts parents before children. Animation writes local transforms
// once per simulation step. Both players and all cameras share the result.
bool pose(const uint32_t* parents, const Transform* local, Transform* world, unsigned nodes,
          const Skin* skins, Palette* palettes, unsigned skinCount);

// Upload mesh.vs.cg c0..c11. Program selection uses the returned bone
// count (zero for a rigid draw). Instance skin IDs are one-based.
unsigned uploadPose(const Transform& world, const Palette* palette);
} // namespace ghx
