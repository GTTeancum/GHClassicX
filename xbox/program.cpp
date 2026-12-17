#include "program.h"

#include <pbkit/pbkit.h>
#include <string.h>

namespace ghx {
namespace {
static_assert(sizeof(Vector) == 16 && sizeof(Camera) == 96 && sizeof(Surface) == 192);

void constants(unsigned first, const void* values, unsigned vectors) {
    const auto* src = static_cast<const uint8_t*>(values);
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_CONSTANT_LOAD, 96 + first);
    while (vectors) {
        const unsigned n = vectors > 4 ? 4 : vectors;
        pb_push(p++, NV097_SET_TRANSFORM_CONSTANT, n * 4);
        memcpy(p, src, n * 16);
        p += n * 4;
        src += n * 16;
        vectors -= n;
    }
    pb_end(p);
}

void upload(unsigned start, const Program& program) {
    for (unsigned i = 0; i < program.instructions;) {
        auto* p = pb_begin();
        p = pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_LOAD, start + i);
        for (unsigned j = 0; j < 24 && i < program.instructions; ++j, ++i) {
            pb_push(p++, NV097_SET_TRANSFORM_PROGRAM, 4);
            memcpy(p, program.words + i * 4, 16);
            p += 4;
        }
        pb_end(p);
    }
}

struct Pipeline {
    const Palette* palettes;
    uint32_t count;
    const Program* programs;
    MaterialBind material;
    void* context;
    unsigned resident = 0, active = UINT32_MAX;
    uint32_t lastMaterial = UINT32_MAX;
    float lastTile = 1;
};

bool bind(void* context, const Instance& instance, const Transform& world, float tileV) {
    auto& state = *static_cast<Pipeline*>(context);
    if (instance.skin > state.count) return false;
    const Palette* palette = instance.skin ? state.palettes + instance.skin - 1 : nullptr;
    if (palette && (!palette->count || palette->count > 4)) return false;
    // Pose and program switches leave the surface constant range intact.
    if (instance.material != state.lastMaterial || tileV != state.lastTile) {
        Surface surface{};
        if (!state.material(state.context, instance.material, tileV, surface)) return false;
        constants(18, &surface, 12);
        state.lastMaterial = instance.material;
        state.lastTile = tileV;
    }
    const unsigned bones = uploadPose(world, palette);
    if (state.active != bones) {
        // Keep the rigid program resident alongside the current skin variant.
        const unsigned start = bones ? state.programs[0].instructions : 0;
        if (bones && state.resident != bones) {
            upload(start, state.programs[bones]);
            state.resident = bones;
        }
        pb_end(pb_push1(pb_begin(), NV097_SET_TRANSFORM_PROGRAM_START, start));
        state.active = bones;
    }
    return true;
}
}

bool drawMeshes(const Geometry& geometry, const View& view, const Camera& camera,
                const Palette* palettes, uint32_t count, const Program (&programs)[5],
                MaterialBind material, void* context, DrawStats& stats) {
    if (!material || (count && !palettes)) return false;
    for (unsigned i = 0; i < 5; ++i) {
        const auto& p = programs[i];
        if (!p.words || !p.instructions || p.instructions > 136 ||
            (i && p.instructions + programs[0].instructions > 136)) return false;
    }
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
                 NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM |
                 (NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV << 2));
    pb_end(pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0));
    upload(0, programs[0]);
    constants(12, &camera, 6);
    constexpr Vector literals{0, 1, 0, 0};
    constants(30, &literals, 1);
    Pipeline pipeline{palettes, count, programs, material, context};
    return geometry.draw(view, bind, &pipeline, stats);
}
} // namespace ghx
