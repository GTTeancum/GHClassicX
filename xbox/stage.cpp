#include "stage.h"

#include <math.h>
#include <pbkit/pbkit.h>

namespace ghx {
namespace {
bool separate(const ScenePart& a, const ScenePart& b) {
    const uintptr_t x = uintptr_t(a.arena), y = uintptr_t(b.arena);
    return x && y && a.capacity <= UINTPTR_MAX - x && b.capacity <= UINTPTR_MAX - y &&
           (x + a.capacity <= y || y + b.capacity <= x);
}

// Invert the camera basis and translation. A scaled camera parent must
// not be treated as an orthonormal transform.
bool inverse(const Transform& t, Transform& v) {
    for (unsigned i = 0; i < 3; ++i) {
        const float *a = t.m[(i + 1) % 3], *b = t.m[(i + 2) % 3];
        v.m[0][i] = a[1]*b[2] - a[2]*b[1];
        v.m[1][i] = a[2]*b[0] - a[0]*b[2];
        v.m[2][i] = a[0]*b[1] - a[1]*b[0];
    }
    const float det = t.m[0][0]*v.m[0][0] + t.m[0][1]*v.m[1][0] + t.m[0][2]*v.m[2][0];
    if (!__builtin_isfinite(det) || !det) return false;
    for (unsigned i = 0; i < 3; ++i) {
        v.m[3][i] = 0;
        for (unsigned j = 0; j < 3; ++j) {
            v.m[j][i] /= det;
            v.m[3][i] -= t.m[3][j] * v.m[j][i];
        }
    }
    return true;
}

bool project(View& view, Camera& camera, const Lens& l, float aspect) {
    Transform v;
    const float n = l.nearPlane, f = l.farPlane;
    if (l.node >= view.nodeCount || !(aspect > 0 && f > n && l.verticalFov >= 0 &&
        l.verticalFov < 3.14159265f && l.zStart >= 0 && l.zEnd <= 1 && l.zStart <= l.zEnd) ||
        !inverse(view.world[l.node], v)) return false;
    const auto& eye = view.world[l.node].m[3];
    camera.eye = {eye[0], eye[1], eye[2], 2.f};
    const bool perspective = l.verticalFov != 0;
    if (perspective && !(n > 0)) return false;
    const float sy = perspective ? 1.f / tanf(l.verticalFov * .5f) : 1.f / aspect;
    const float sx = perspective ? aspect * sy : 1.f;
    const float depth = (l.zEnd - l.zStart) / (f - n);
    const float z = perspective ? 1 - l.zEnd - n * depth : -depth;
    const float offset = perspective ? f * n * depth : 1 - l.zStart + n * depth;
    for (unsigned i = 0; i < 4; ++i) {
        const float* row = v.m[i];
        const float w = i == 3 ? 1.f : 0.f;
        const Vector clip{row[0] * sx, -row[2] * sy, row[1] * z + w * offset,
                          perspective ? row[1] : w};
        camera.projection[i] = clip;
        const float plane[] = {clip.w + clip.x, clip.w - clip.x, clip.w + clip.y,
                               clip.w - clip.y, row[1] - w*n, w*f - row[1]};
        for (unsigned j = 0; j < 6; ++j) {
            if (i == 3) view.planes[j].d = plane[j];
            else view.planes[j].n[i] = plane[j];
        }
    }
    camera.scale = {l.width * .5f, l.height * .5f, 16777215.f, 0};
    camera.offset = {l.x + camera.scale.x, l.y + camera.scale.y, 0, 0};
    return true;
}

void window(unsigned x, unsigned y, unsigned w, unsigned h) {
    auto* p = pb_begin();
    pb_push(p++, NV097_SET_WINDOW_CLIP_HORIZONTAL, 16);
    for (unsigned i = 0; i < 8; ++i) *p++ = x | ((x + w - 1) << 16);
    for (unsigned i = 0; i < 8; ++i) *p++ = y | ((y + h - 1) << 16);
    pb_end(p);
}
}

StageLoad Stage::load(ScenePart mesh, ScenePart tex, ScenePart anim) {
    loaded = false;
    width = height = 0;
    if (!separate(mesh, tex) || !separate(mesh, anim) || !separate(tex, anim)) return StageLoad::Memory;
    if (!surfaces.load(tex.file.path, tex.file.offset, tex.file.bytes, tex.arena, tex.capacity))
        return StageLoad::Materials;
    if (!motion.load(anim.file.path, anim.file.offset, anim.file.bytes, anim.arena, anim.capacity, surfaces))
        return StageLoad::Motion;
    const SceneLimits limits{motion.nodeCount(), surfaces.count(), motion.skinCount()};
    if (!geometry.load(mesh.file.path, mesh.file.offset, mesh.file.bytes, mesh.arena, mesh.capacity, limits))
        return StageLoad::Geometry;
    loaded = true;
    return StageLoad::Ready;
}

bool Stage::beginFrame(unsigned w, unsigned h, uint32_t argb) {
    width = height = 0;
    if (!loaded || !((w == 640 && h == 480) || (w == 1280 && h == 720)) ||
        w != pb_back_buffer_width() || h != pb_back_buffer_height()) return false;
    width = w;
    height = h;
    window(0, 0, w, h);
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_CONTROL0, NV097_SET_CONTROL0_TEXTURE_PERSPECTIVE_ENABLE);
    p = pb_push1(p, NV097_SET_FOG_ENABLE, 0);
    p = pb_push2(p, NV097_SET_CLEAR_RECT_HORIZONTAL, (w - 1) << 16, (h - 1) << 16);
    // The stock pbkit depth helper clears to maximum. Milo uses reversed Z.
    pb_end(pb_push3(p, NV097_SET_ZSTENCIL_CLEAR_VALUE, 0, argb, 0xf3));
    return true;
}

bool Stage::draw(const Lens& lens, const Lighting& lights, const Program (&programs)[5],
                 DrawStats& stats, const int8_t* visibility,
                 const Placement* placements, unsigned count,
                 const Label* labels, unsigned labelCount) const {
    if (!loaded || !lens.width || !lens.height || lens.x >= width || lens.y >= height ||
        lens.width > width - lens.x || lens.height > height - lens.y) return false;
    View view{};
    motion.view(view);
    view.visibility = visibility;
    view.placements = placements;
    view.placementCount = count;
    view.labels = labels;
    view.labelCount = labelCount;
    Camera camera{};
    const float aspect = (float(lens.height) / height) / (float(lens.width) / width) * lens.yRatio;
    if (!project(view, camera, lens, aspect)) return false;
    window(lens.x, lens.y, lens.width, lens.height);
    if (placements || labels) {
        // Isolate track depth and the highway stencil bit from the venue
        // and the other player. Preserve the colour under the overlay.
        auto* p = pb_begin();
        p = pb_push2(p, NV097_SET_CLEAR_RECT_HORIZONTAL,
                     lens.x | ((lens.x + lens.width - 1) << 16),
                     lens.y | ((lens.y + lens.height - 1) << 16));
        p = pb_push1(p, NV097_SET_ZSTENCIL_CLEAR_VALUE, 0);
        pb_end(pb_push1(p, NV097_CLEAR_SURFACE, 3));
    }
    return surfaces.draw(geometry, view, camera, motion.palettes(), motion.skinCount(),
                         programs, lights, stats);
}
} // namespace ghx
