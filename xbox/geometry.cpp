#include "geometry.h"
#include "checksum.h"

#include <pbkit/pbkit.h>
#include <stdio.h>
#include <string.h>
#include <xboxkrnl/xboxkrnl.h>

namespace ghx {
namespace {
constexpr uint32_t stride = 48;
struct Header {
    char magic[4];
    uint32_t length, ranges, draws, drawOffset, vertexBytes, rangeBytes, crc, environments;
};
static_assert(sizeof(Header) == 36);

// Inline quads are copied to the command stream before the caller reuses
// the text arena. No GPU-facing allocation or per-glyph state changes.
void printLabel(const Label& label) {
    const auto* c = label.color;
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_QUADS);
    for (unsigned at = 0; at < label.count;) {
        const unsigned n = label.count - at > 2 ? 2 : label.count - at;
        pb_push(p++, 0x40000000u | NV097_INLINE_ARRAY, 48 * n);
        auto vertex = [&](float x, float z, float u, float v) {
            const float values[] = {x, 0, z, 0, -1, 0, c[0], c[1], c[2], c[3], u, v};
            memcpy(p, values, stride);
            p += 12;
        };
        for (unsigned i = 0; i < n; ++i) {
            const auto& q = label.letters[at++];
            vertex(q.left, q.top, q.u0, q.v0);
            vertex(q.right, q.top, q.u1, q.v0);
            vertex(q.right, q.bottom, q.u1, q.v1);
            vertex(q.left, q.bottom, q.u0, q.v1);
        }
        if (at != label.count) {
            pb_end(p);
            p = pb_begin();
        }
    }
    pb_end(pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END));
}

bool valid(const MeshRange& range, const uint8_t* data, uint32_t start, uint32_t bytes) {
    if (!range.vertexCount || range.vertexCount > 65536 || !range.indexCount ||
        range.indexCount % 3 || range.vertices != ((start + 63) & ~63u) ||
        range.indices != range.vertices + range.vertexCount * stride ||
        range.indices > bytes || range.indexCount > (bytes - range.indices) / 2) return false;
    for (unsigned axis = 0; axis < 3; ++axis) {
        const float lo = range.bounds.low[axis], hi = range.bounds.high[axis];
        if (!(__builtin_isfinite(lo) && __builtin_isfinite(hi) && lo <= hi)) return false;
    }
    const auto* indices = reinterpret_cast<const uint16_t*>(data + range.indices);
    for (unsigned i = 0; i < range.indexCount; ++i)
        if (indices[i] >= range.vertexCount) return false;
    return true;
}

float dot(const float* a, const float* b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
bool outside(const Bounds& box, const Transform& world, const Plane* planes) {
    // Test the furthest corner along each plane normal in object space.
    // This also handles non-uniform and mirrored transforms.
    for (unsigned i = 0; i < 6; ++i) {
        const Plane& p = planes[i];
        float farthest = dot(world.m[3], p.n) + p.d;
        for (unsigned j = 0; j < 3; ++j) {
            const float axis = dot(world.m[j], p.n);
            farthest += axis * (axis < 0 ? box.low[j] : box.high[j]);
        }
        if (farthest < 0) return true;
    }
    return false;
}
}

bool Geometry::load(const char* path, uint32_t offset, uint32_t bytes, void* storage,
                    uint32_t capacity, SceneLimits limits) {
    draws = 0;
    if (!storage || !path || (uintptr_t(storage) & 63) || bytes > capacity ||
        bytes < sizeof(Header) || bytes > 6 * 1024 * 1024 || offset > INT32_MAX - bytes)
        return false;
    auto* data = static_cast<uint8_t*>(storage);
    address = MmGetPhysicalAddress(data);
    if (address > 0x04000000u - bytes) return false;
    for (unsigned i = 4096 - (uintptr_t(data) & 4095); i < bytes; i += 4096)
        if (MmGetPhysicalAddress(data + i) != address + i) return false;
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    const bool read = !fseek(file, long(offset), SEEK_SET) && fread(data, 1, bytes, file) == bytes;
    fclose(file);
    if (!read) return false;
    auto& h = *static_cast<Header*>(storage);
    if (memcmp(h.magic, "GXG3", 4) || h.length != bytes || !h.ranges || !h.draws ||
        h.vertexBytes != stride || h.rangeBytes != sizeof(MeshRange) ||
        h.ranges > (bytes - sizeof(Header)) / sizeof(MeshRange) ||
        h.drawOffset < sizeof(Header) + h.ranges * sizeof(MeshRange) || h.drawOffset > bytes ||
        h.draws > (bytes - h.drawOffset) / sizeof(Instance)) return false;
    const uint32_t expected = h.crc;
    h.crc = 0;
    const auto actual = checksum(storage, bytes);
    h.crc = expected;
    if (actual != expected) return false;
    ranges = reinterpret_cast<const MeshRange*>(data + sizeof(Header));
    const unsigned extra = h.drawOffset - sizeof(Header) - h.ranges * sizeof(MeshRange);
    if (h.environments > extra / sizeof(Environment)) return false;
    environments = reinterpret_cast<const Environment*>(ranges + h.ranges);
    for (unsigned i = 0; i < h.environments; ++i) {
        const auto& e = environments[i];
        if (e.count > 4 || !__builtin_isfinite(e.range) || (e.count == 4 && e.range <= 0)) return false;
        for (float c : e.ambient) if (!__builtin_isfinite(c)) return false;
        for (unsigned j = 0; j < (e.count == 4 ? 1u : e.count); ++j) {
            if (e.nodes[j] >= limits.nodes) return false;
            for (float c : e.colors[j]) if (!__builtin_isfinite(c)) return false;
        }
    }
    const unsigned spanBytes = extra - h.environments * sizeof(Environment);
    if (spanBytes % sizeof(Span)) return false;
    spans = reinterpret_cast<const Span*>(environments + h.environments);
    spanCount = spanBytes / sizeof(Span);
    for (unsigned i = 0; i < spanCount; ++i) {
        const Span& s = spans[i];
        if (s.first >= s.end || s.end > h.draws || s.node >= limits.nodes || s.showing > 1 ||
            (i && s.first < spans[i - 1].first)) return false;
    }
    instances = reinterpret_cast<const Instance*>(data + h.drawOffset);
    uint32_t at = h.drawOffset + h.draws * sizeof(Instance);
    for (unsigned i = 0; i < h.ranges; ++i) {
        const MeshRange& range = ranges[i];
        if (!valid(range, data, at, bytes)) return false;
        at = range.indices + range.indexCount * 2;
    }
    if (at != bytes) return false;
    for (unsigned i = 0; i < h.draws; ++i) {
        const Instance& d = instances[i];
        if (d.showing == 3) {
            if (d.geometry >= h.environments || d.node >= limits.nodes || d.material || d.skin) return false;
            continue;
        }
        if (d.geometry >= h.ranges || d.node >= limits.nodes || d.material >= limits.materials ||
            d.skin > limits.skins || d.showing > 2 || (d.showing == 2 && d.skin)) return false;
    }
    base = data;
    draws = h.draws;
    nodes = limits.nodes;
    return true;
}

void Geometry::submit(const MeshRange& range) const {
    const uint32_t vertex = address + range.vertices;
    auto* p = pb_begin();
    constexpr unsigned offset = NV097_SET_VERTEX_DATA_ARRAY_OFFSET;
    p = pb_push1(p, offset, vertex);
    p = pb_push2(p, offset + 8, vertex + 12, vertex + 24);
    p = pb_push1(p, offset + 36, vertex + 40);
    p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_TRIANGLES);
    // Small groups fit in one 128-DWORD packet including offsets (7),
    // begin/end (4), element header (1) and optional odd index (2).
    const auto* indices = base + range.indices;
    unsigned pairs = range.indexCount / 2;
    unsigned available = 112;
    while (pairs) {
        const unsigned n = pairs > available ? available : pairs;
        pb_push(p++, 0x40000000u | NV097_ARRAY_ELEMENT16, n);
        memcpy(p, indices, n * 4);
        p += n;
        indices += n * 4;
        pairs -= n;
        if (!pairs) break;
        pb_end(p);
        p = pb_begin();
        available = 122;
    }
    if (range.indexCount & 1)
        p = pb_push1(p, NV097_ARRAY_ELEMENT32, *reinterpret_cast<const uint16_t*>(indices));
    pb_end(pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END));
}

bool Geometry::draw(const View& view, Bind bind, void* context, DrawStats& stats) const {
    stats = {};
    if (!draws || !bind || !view.world || view.nodeCount < nodes) return false;
    // Vertex layout is identical across the entire scene and track templates.
    auto* formats = pb_begin();
    pb_push(formats++, NV097_SET_VERTEX_DATA_ARRAY_FORMAT, 16);
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned size = i == 0 || i == 2 ? 3 : i == 3 ? 4 : i == 9 ? 2 : 0;
        *formats++ = NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F | (size << 4) | (size ? stride << 8 : 0);
    }
    pb_end(formats);
    if (view.placements || view.labels) {
        if ((view.placementCount && !view.placements) || (view.labelCount && !view.labels)) return false;
        // Rigid templates share the original vertex buffers and pass order.
        // Place the already evaluated group relative to its authored origin.
        for (unsigned i = 0; i < view.placementCount; ++i) {
            const auto& p = view.placements[i];
            if (p.group.first >= draws || !p.group.count || p.group.count > draws - p.group.first)
                return false;
            for (unsigned j = 0; j < p.group.count; ++j) {
                const auto& d = instances[p.group.first + j];
                if (d.skin || d.showing != 2) return false;
                Transform t = view.world[d.node];
                for (auto& row : t.m) {
                    row[0] *= p.sx;
                    row[1] *= p.sy;
                    row[2] *= p.sz;
                }
                t.m[3][0] += p.x;
                t.m[3][1] += p.y;
                t.m[3][2] += p.z;
                if (!bind(context, d, t, p.tileV, nullptr)) return false;
                const auto& range = ranges[d.geometry];
                submit(range);
                ++stats.draws;
                stats.triangles += range.indexCount / 3;
            }
        }
        for (unsigned i = 0; i < view.labelCount; ++i) {
            const Label& label = view.labels[i];
            if (label.node >= view.nodeCount || !label.letters || !label.count) return false;
            const Instance d{0, label.node, label.material, 0, 1};
            if (!bind(context, d, view.world[label.node], 1, nullptr)) return false;
            printLabel(label);
            ++stats.draws;
            stats.triangles += 2 * label.count;
        }
        return true;
    }
    // Each group covers a contiguous run, including every material pass.
    // A hidden ancestor skips its descendants without walking the scene graph.
    unsigned next = 0;
    const Environment* environment = nullptr;
    for (unsigned i = 0; i < draws; ++i) {
        while (next < spanCount && spans[next].first <= i) {
            const Span& s = spans[next++];
            if (s.first < i) continue;
            const int state = view.visibility ? view.visibility[s.node] : -1;
            if (!(state < 0 ? s.showing : state != 0)) {
                stats.hidden += s.end - i;
                i = s.end;
            }
        }
        if (i == draws) break;
        const auto& d = instances[i];
        // An Environ's span includes this selection and its children. If the
        // span was hidden, the previous selection remains in effect.
        if (d.showing == 3) {
            environment = environments + d.geometry;
            continue;
        }
        if (d.showing == 2) continue;
        const int showing = view.visibility ? view.visibility[d.node] : -1;
        if (!(showing < 0 ? d.showing : showing != 0)) {
            ++stats.hidden;
            continue;
        }
        const auto& world = view.world[d.node];
        const auto& range = ranges[d.geometry];
        // Bind-pose boxes cannot safely reject animated limbs.
        if (!d.skin && outside(range.bounds, world, view.planes)) {
            ++stats.culled;
            continue;
        }
        if (!bind(context, d, world, 1, environment)) return false;
        submit(range);
        ++stats.draws;
        stats.triangles += range.indexCount / 3;
    }
    return true;
}
} // namespace ghx
