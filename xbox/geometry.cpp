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
    uint32_t length, ranges, draws, drawOffset, vertexBytes, rangeBytes, crc;
};
static_assert(sizeof(Header) == 32);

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
    if (memcmp(h.magic, "GXG1", 4) || h.length != bytes || !h.ranges || !h.draws ||
        h.vertexBytes != stride || h.rangeBytes != sizeof(MeshRange) ||
        h.ranges > (bytes - sizeof(Header)) / sizeof(MeshRange) ||
        h.drawOffset != sizeof(Header) + h.ranges * sizeof(MeshRange) ||
        h.draws > (bytes - h.drawOffset) / sizeof(Instance)) return false;
    const uint32_t expected = h.crc;
    h.crc = 0;
    const auto actual = checksum(storage, bytes);
    h.crc = expected;
    if (actual != expected) return false;
    ranges = reinterpret_cast<const MeshRange*>(data + sizeof(Header));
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
        if (d.geometry >= h.ranges || d.node >= limits.nodes || d.material >= limits.materials ||
            d.skin > limits.skins || d.showing > 1) return false;
    }
    base = data;
    draws = h.draws;
    nodes = limits.nodes;
    return true;
}

void Geometry::submit(const MeshRange& range) const {
    const uint32_t vertex = address + range.vertices;
    auto* p = pb_begin();
    constexpr unsigned format = NV097_SET_VERTEX_DATA_ARRAY_FORMAT_TYPE_F;
    pb_push(p++, NV097_SET_VERTEX_DATA_ARRAY_FORMAT, 16);
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned size = i == 0 || i == 2 ? 3 : i == 3 ? 4 : i == 9 ? 2 : 0;
        *p++ = format | (size << 4) | (size ? stride << 8 : 0);
    }
    constexpr unsigned offset = NV097_SET_VERTEX_DATA_ARRAY_OFFSET;
    p = pb_push1(p, offset, vertex);
    p = pb_push2(p, offset + 8, vertex + 12, vertex + 24);
    p = pb_push1(p, offset + 36, vertex + 40);
    p = pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_TRIANGLES);
    pb_end(p);

    // Stock pbkit permits 128 DWORDs per pb_begin/pb_end pair. Keep
    // each non-incrementing element packet below that limit.
    const auto* indices = base + range.indices;
    unsigned pairs = range.indexCount / 2;
    while (pairs) {
        const unsigned n = pairs > 126 ? 126 : pairs;
        p = pb_begin();
        pb_push(p++, 0x40000000u | NV097_ARRAY_ELEMENT16, n);
        memcpy(p, indices, n * 4);
        pb_end(p + n);
        indices += n * 4;
        pairs -= n;
    }
    p = pb_begin();
    if (range.indexCount & 1)
        p = pb_push1(p, NV097_ARRAY_ELEMENT32, *reinterpret_cast<const uint16_t*>(indices));
    pb_end(pb_push1(p, NV097_SET_BEGIN_END, NV097_SET_BEGIN_END_OP_END));
}

bool Geometry::draw(const View& view, Bind bind, void* context, DrawStats& stats) const {
    stats = {};
    if (!draws || !bind || !view.world || view.nodeCount < nodes) return false;
    for (unsigned i = 0; i < draws; ++i) {
        const auto& d = instances[i];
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
        if (!bind(context, d, world)) return false;
        submit(range);
        ++stats.draws;
        stats.triangles += range.indexCount / 3;
    }
    return true;
}
} // namespace ghx
