#include "program.h"

#include <pbkit/pbkit.h>
#include <math.h>
#include <string.h>

namespace ghx {
namespace {
static_assert(sizeof(Vector) == 16 && sizeof(Camera) == 112 && sizeof(Surface) == 244);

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

void upload(unsigned start, const Microcode& program) {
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
    const Transform* world;
    DrawStats& stats;
    unsigned texgen = 0;
    const Microcode* resident[2] = {};
    const Microcode* active = nullptr;
    const Environment* environment = nullptr;
    bool point = false;
    uint32_t lastMaterial = UINT32_MAX;
    float lastTile = 1;
};

Vector color(const float* c) { return {c[0], c[1], c[2], 0}; }

void selectLights(Surface& surface, const Environment& env, const Transform* world) {
    surface.ambient = color(env.ambient);
    surface.ambient.w = 1;
    memset(surface.lights, 0, sizeof(surface.lights));
    memset(surface.diffuse, 0, sizeof(surface.diffuse));
    if (env.count == 4) {
        surface.lights[1].x = 1.e-30f; // bound rsqrt at coincident vertices
        surface.diffuse[0] = color(env.colors[0]);
        return;
    }
    float directions[3][4]{};
    for (unsigned i = 0; i < env.count; ++i) {
        const auto& axis = world[env.nodes[i]].m[1];
        const float len = sqrtf(axis[0]*axis[0] + axis[1]*axis[1] + axis[2]*axis[2]);
        if (len > 0) for (unsigned j = 0; j < 3; ++j) directions[j][i] = -axis[j] / len;
        surface.diffuse[i] = color(env.colors[i]);
    }
    memcpy(surface.lights, directions, sizeof(directions));
}

Vector pointPosition(const Environment& env, const Transform* nodes, const Transform* local) {
    const auto& p = nodes[env.nodes[0]].m[3];
    const float inverse = -1.f / env.range;
    if (!local) return {p[0], p[1], p[2], inverse};
    const auto& m = local->m;
    const float x = p[0] - m[3][0], y = p[1] - m[3][1], z = p[2] - m[3][2];
    auto axis = [&](unsigned i) { return m[i][0]*x + m[i][1]*y + m[i][2]*z; };
    return {axis(0), axis(1), axis(2), inverse};
}

bool bind(void* context, const Instance& instance, const Transform& world, float tileV,
          const Environment* env) {
    auto& state = *static_cast<Pipeline*>(context);
    if (instance.skin > state.count) return false;
    const Palette* palette = instance.skin ? state.palettes + instance.skin - 1 : nullptr;
    if (palette && (!palette->count || palette->count > 4)) return false;
    // Pose and program switches leave the surface constant range intact.
    if (instance.material != state.lastMaterial || tileV != state.lastTile || env != state.environment) {
        Surface surface{};
        if (!state.material(state.context, instance.material, tileV, surface)) return false;
        state.environment = env;
        state.point = env && surface.mode.w && env->count == 4;
        if (env && surface.mode.w) selectLights(surface, *env, state.world);
        state.texgen = surface.texgen;
        constants(18, &surface, surface.texgen ? 15 : 12);
        state.lastMaterial = instance.material;
        state.lastTile = tileV;
    }
    const unsigned bones = uploadPose(world, palette);
    if (state.point) {
        const Transform* local = !bones ? &world : bones == 1 ? palette->matrices : nullptr;
        const Vector position = pointPosition(*env, state.world, local);
        constants(22, &position, 1);
    }
    if (state.texgen == 2) {
        const Transform* basis = !bones ? &world : bones == 1 ? palette->matrices : nullptr;
        float scale = 1;
        if (basis) {
            const auto& a = basis->m[0];
            const float length = sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]);
            if (length > 1.e-6f) scale = 1.f / length;
        }
        const Vector reflection{scale, .5f, 1.e-30f, 0};
        constants(34, &reflection, 1);
    }
    const Microcode* code = &state.programs[bones].variants[state.texgen * 2 + state.point];
    if (state.active != code) {
        // Grow the two resident programs from opposite ends. Some reflection
        // pairs exceed the 136 instruction store when combined.
        const unsigned start = bones ? 136 - code->instructions : 0;
        auto& slot = state.resident[bones != 0];
        if (slot != code) {
            auto& other = state.resident[bones == 0];
            if (other && other->instructions + code->instructions > 136) {
                other = nullptr;
                ++state.stats.evictions;
            }
            upload(start, *code);
            ++state.stats.uploads;
            slot = code;
        }
        pb_end(pb_push1(pb_begin(), NV097_SET_TRANSFORM_PROGRAM_START, start));
        state.active = code;
    }
    return true;
}
}

bool drawMeshes(const Geometry& geometry, const View& view, const Camera& camera,
                const Palette* palettes, uint32_t count, const Program (&programs)[5],
                MaterialBind material, void* context, DrawStats& stats) {
    if (!material || (count && !palettes)) return false;
    for (const auto& program : programs)
        for (const auto& variant : program.variants)
            if (!variant.words || !variant.instructions || variant.instructions > 136) return false;
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_TRANSFORM_EXECUTION_MODE,
                 NV097_SET_TRANSFORM_EXECUTION_MODE_MODE_PROGRAM |
                 (NV097_SET_TRANSFORM_EXECUTION_MODE_RANGE_MODE_PRIV << 2));
    pb_end(pb_push1(p, NV097_SET_TRANSFORM_PROGRAM_CXT_WRITE_EN, 0));
    constants(12, &camera, 6);
    constexpr Vector literals{0, 1, 0, 0};
    constants(33, &camera.eye, 1);
    constants(36, &literals, 1);
    Pipeline pipeline{palettes, count, programs, material, context, view.world, stats};
    return geometry.draw(view, bind, &pipeline, stats);
}
} // namespace ghx
