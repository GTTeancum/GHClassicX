#include "pose.h"

#include <pbkit/pbkit.h>
#include <string.h>

namespace ghx {
namespace {
Transform compose(const Transform& a, const Transform& b) {
    Transform t;
    for (unsigned j = 0; j < 3; ++j) {
        for (unsigned i = 0; i < 4; ++i)
            t.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
        t.m[3][j] += b.m[3][j];
    }
    return t;
}
}

bool pose(const uint32_t* parents, const Transform* local, Transform* world, unsigned nodes,
          const Skin* skins, Palette* palettes, unsigned skinCount) {
    if (!nodes || !parents || !local || !world || (skinCount && (!skins || !palettes))) return false;
    for (unsigned i = 0; i < nodes; ++i) {
        const uint32_t parent = parents[i];
        if (parent != noNode && parent >= i) return false;
        world[i] = parent == noNode ? local[i] : compose(local[i], world[parent]);
    }
    for (unsigned i = 0; i < skinCount; ++i) {
        auto& p = palettes[i];
        for (unsigned j = 0; j < 4; ++j) {
            const Bone& b = skins[i].bones[j];
            if (j && b.node == noNode) {
                p.matrices[j] = p.matrices[0];
                continue;
            }
            if (b.node >= nodes) return false;
            p.matrices[j] = compose(b.bind, world[b.node]);
            p.count = j + 1;
        }
    }
    return true;
}

unsigned uploadPose(const Transform& world, const Palette* palette) {
    const unsigned count = palette ? 4 : 1;
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_CONSTANT_LOAD, 96);
    for (unsigned i = 0; i < count; ++i) {
        const Transform& t = palette ? palette->matrices[i] : world;
        pb_push(p++, NV097_SET_TRANSFORM_CONSTANT, 12);
        for (unsigned axis = 0; axis < 3; ++axis) {
            const float row[] = {t.m[0][axis], t.m[1][axis], t.m[2][axis], t.m[3][axis]};
            memcpy(p, row, sizeof(row));
            p += 4;
        }
    }
    pb_end(p);
    return palette ? palette->count : 0;
}
} // namespace ghx
