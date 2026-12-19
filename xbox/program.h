#pragma once

#include "pose.h"

namespace ghx {
struct Microcode {
    const uint32_t* words;
    unsigned instructions;
};
// Each coordinate mode has a directional and a point-light variant.
struct Program { Microcode variants[6]; };
struct Vector { float x, y, z, w; };
struct Camera {
    Vector projection[4]; // row-vector world to clip
    Vector scale, offset;
    Vector eye;
};
struct Surface {
    Vector u, v, tint, ambient;
    Vector lights[3], diffuse[4];
    Vector mode;
    Vector coordinates[3];
    unsigned texgen;
};

// Select textures, blending and depth state and return current lighting
// and UV constants. This callback must leave vertex program memory intact.
using MaterialBind = bool (*)(void*, uint32_t material, float tileV, Surface&);
bool drawMeshes(const Geometry& geometry, const View& view, const Camera& camera,
                const Palette* palettes, uint32_t count, const Program (&programs)[5],
                MaterialBind material, void* context, DrawStats& stats);
} // namespace ghx
