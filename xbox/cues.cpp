#include "highway.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx::track {
unsigned VenueCues::load(Extent file, void* storage, unsigned capacity, unsigned nodes,
                         const VideoInfo& video) {
    struct Header { char magic[4]; uint32_t bytes, crc, groups, steps, overrides; };
    static_assert(sizeof(Header) == 24 && sizeof(GroupState) == 12 &&
                  sizeof(Step) == 184 && sizeof(Override) == 8);
    *this = {};
    if (!file.path || !storage || (uintptr_t(storage) & 3) || !nodes ||
        file.bytes < sizeof(Header) || file.bytes > capacity || nodes > capacity - file.bytes ||
        file.bytes > INT32_MAX || file.offset > INT32_MAX - file.bytes) return 0;
    FILE* f = fopen(file.path, "rb");
    if (!f) return 0;
    const bool ok = !fseek(f, long(file.offset), SEEK_SET) &&
                    fread(storage, 1, file.bytes, f) == file.bytes;
    fclose(f);
    auto& h = *static_cast<Header*>(storage);
    if (!ok || memcmp(h.magic, "GXQ1", 4) || h.bytes != file.bytes || h.crc != file.crc ||
        sizeof(h) + uint64_t(h.groups)*sizeof(GroupState) + uint64_t(h.steps)*sizeof(Step) +
        uint64_t(h.overrides)*sizeof(Override) != h.bytes) return 0;
    h.crc = 0;
    if (checksum(storage, h.bytes) != file.crc) return 0;
    groupCount = h.groups;
    nodeCount = nodes;
    groups = reinterpret_cast<GroupState*>(&h + 1);
    steps = reinterpret_cast<const Step*>(groups + h.groups);
    overrides = reinterpret_cast<const Override*>(steps + h.steps);
    visibility = static_cast<int8_t*>(storage) + h.bytes;
    for (unsigned i = 0; i < h.groups; ++i) {
        const auto& g = groups[i];
        if (g.first > h.steps || g.count > h.steps - g.first || g.next) return 0;
    }
    for (unsigned i = 0; i < h.steps; ++i) {
        const auto& s = steps[i];
        Lens check{};
        if (s.flags > 3 || (!s.flags && !s.count) || (s.fade && !(s.flags & 2)) ||
            s.first > h.overrides || s.count > h.overrides - s.first ||
            ((s.flags & 1) && !s.camera.resolve(nodes, video, check))) return 0;
        float values[32];
        memcpy(values, &s.lights, sizeof(values));
        for (float v : values) if (!__builtin_isfinite(v)) return 0;
    }
    for (unsigned i = 0; i < h.overrides; ++i) {
        const auto& item = overrides[i];
        if (item.node >= nodes || item.value < -1 || item.value > 1) return 0;
    }
    return (h.bytes + nodes + 3) & ~3u;
}

Lighting VenueCues::lightAt(uint32_t sample) const {
    if (!target) return start;
    if (sample - since >= target->fade) return target->lights;
    const float t = float(sample - since) / target->fade;
    auto blend = [t](Vector a, Vector b) -> Vector {
        return {a.x + t*(b.x-a.x), a.y + t*(b.y-a.y),
                a.z + t*(b.z-a.z), a.w + t*(b.w-a.w)};
    };
    Lighting out{};
    const auto& end = target->lights;
    out.ambient = blend(start.ambient, end.ambient);
    for (unsigned i = 0; i < 3; ++i) out.directions[i] = blend(start.directions[i], end.directions[i]);
    for (unsigned i = 0; i < 4; ++i) out.diffuse[i] = blend(start.diffuse[i], end.diffuse[i]);
    return out;
}

bool VenueCues::prepare(const Chart& chart, uint32_t sample, const VideoInfo& video, SceneFrame& frame) {
    if (!groups) return false;
    if (!initialized || sample < previous) {
        for (unsigned i = 0; i < groupCount; ++i) groups[i].next = 0;
        memset(visibility, -1, nodeCount);
        camera = frame.camera;
        start = frame.lights;
        target = nullptr;
        cursor = 0;
        initialized = true;
    }
    previous = sample;
    while (cursor < chart.cueCount && chart.timeline[cursor].sample <= sample) {
        const auto& cue = chart.timeline[cursor++];
        if (cue.id >= groupCount) return false;
        auto& group = groups[cue.id];
        if (!group.count) continue;
        const auto& step = steps[group.first + group.next];
        if (++group.next == group.count) group.next = 0;
        if ((step.flags & 1) && !step.camera.resolve(nodeCount, video, camera)) return false;
        if (step.flags & 2) {
            // An interrupted fade begins at its exact cue time, even when
            // several events occur between adjacent display refreshes.
            start = lightAt(cue.sample);
            target = &step;
            since = cue.sample;
        }
        for (unsigned i = 0; i < step.count; ++i) {
            const auto& item = overrides[step.first + i];
            visibility[item.node] = int8_t(item.value);
        }
    }
    frame.camera = camera;
    frame.lights = lightAt(sample);
    frame.visibility = visibility;
    return true;
}
} // namespace ghx::track
