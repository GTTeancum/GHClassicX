#pragma once

#include "pose.h"

namespace ghx {
struct Microcode {
    const uint32_t* words;
    unsigned instructions;
};
struct Program { Microcode directional, point; };
struct Vector { float x, y, z, w; };
struct Camera {
    Vector projection[4]; // row-vector world to clip
    Vector scale, offset;
};
struct Surface {
    Vector u, v, tint, ambient;
    Vector lights[3], diffuse[4];
    Vector mode;
};

// Select textures, blending and depth state and return current lighting
// and UV constants. This callback must leave vertex program memory intact.
using MaterialBind = bool (*)(void*, uint32_t material, float tileV, Surface&);
bool drawMeshes(const Geometry& geometry, const View& view, const Camera& camera,
                const Palette* palettes, uint32_t count, const Program (&programs)[5],
                MaterialBind material, void* context, DrawStats& stats);
} // namespace ghx
