#include "highway.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx::track {
namespace {
// One bit per live group, in the installer's seat-major fret order.
constexpr unsigned hitMask(StageHit hit) {
    return hit.seat < 2 && hit.frets <= 31 ? unsigned(hit.frets) << (5 * hit.seat) : 0;
}
static_assert(hitMask({0, 0, 17}) == 17 && hitMask({0, 1, 17}) == 544 &&
              hitMask({0, 2, 1}) == 0 && hitMask({0, 0, 32}) == 0);
constexpr bool queueCheck() {
    const HitRoute routes[] = {{0, 240, 1, 0}, {0, 480, 1, 0}, {6, 120, 2, 0}};
    PendingHit storage[2]{};
    HitQueue queue{};
    if (!queue.bind(routes, 3, storage, 2) || !queue.schedule(0, 240) ||
        !queue.schedule(6, 360) || queue.schedule(0, 300)) return false;
    motion::VenueTempo clock{};
    clock.division = 96;
    if (clock.sampleAt(queue.next()) != 24000 || queue.pop() != 0 || queue.pop() != 2)
        return false;
    clock.change(96, 24000, 250000);
    if (clock.sampleAt(queue.next()) != 30000 || !queue.schedule(6, 500) ||
        queue.pop() != 1 || !queue.empty()) return false;
    if (!queue.schedule(0, 800)) return false;
    queue.clear();
    if (!queue.empty() || !queue.schedule(6, 100) || queue.next() != 220) return false;
    // A late song hit must survive the forward and inverse tempo mapping.
    return clock.sampleAt(clock.frame(28799999)) == 28799999;
}
static_assert(queueCheck());
constexpr bool lightingCheck() {
    LightRules r{{1, 2, 3, 4}, 25, 75, 1};
    LightState s{};
    s.crowd(r, 0, 120);
    if (s.due || !s.event(r, 1, 3840) || s.event(r, 1, 3850)) return false;
    s.event(r, 3, 3840);
    s.crowd(r, 75, 5000);
    if (s.due != 5760 || s.commit(r) != 15) return false;
    s.event(r, 4, 5800);
    s.event(r, 3, 6000);
    if (s.commit(r) != 0) return false;
    s.crowd(r, 25, 7680);
    if (s.due != 9600 || s.commit(r) != 12) return false;
    s.crowd(r, 24, 9700);
    if (s.commit(r) != 10) return false;
    r.players = 2;
    s.event(r, 4, 12000);
    return s.commit(r) == 16;
}
static_assert(lightingCheck());
}
unsigned VenueCues::load(Extent file, void* storage, unsigned capacity, unsigned nodes,
                         const VideoInfo& video) {
    struct Header { char magic[4]; uint32_t bytes, crc, groups, steps, overrides, actions, drivers; };
    static_assert(sizeof(Header) == 32 && sizeof(GroupState) == 12 &&
                  sizeof(Step) == 192 && sizeof(Override) == 8 &&
                  sizeof(Action) == 24 && sizeof(motion::Driver) == 84);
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
    if (!ok) return 0;
    const bool lights = !memcmp(h.magic, "GXQ7", 4);
    const bool delayed = !memcmp(h.magic, "GXQ6", 4);
    channels = lights ? 17 : (delayed || !memcmp(h.magic, "GXQ5", 4) ? 10 : 0);
    liveGroups = channels;
    const auto* extra = reinterpret_cast<const uint32_t*>(&h + 1);
    unsigned queueSize = 0, routes = 0;
    uint64_t prefix = sizeof(h);
    if (delayed || lights) {
        if (file.bytes < sizeof(h) + 8) return 0;
        routes = extra[0];
        queueSize = extra[1];
        if ((!routes && delayed) || bool(routes) != bool(queueSize) ||
            routes > file.bytes / sizeof(HitRoute)) return 0;
        if (lights) {
            if (file.bytes < sizeof(h) + 8 + sizeof(LightRules)) return 0;
            rules = reinterpret_cast<const LightRules*>(extra + 2);
            if (!__builtin_isfinite(rules->okay) || !__builtin_isfinite(rules->great) ||
                !(rules->okay < rules->great) || !rules->players || rules->players > 2) return 0;
            for (unsigned i = 0; i < 4; ++i) {
                if (rules->events[i] >= h.groups) return 0;
                for (unsigned j = 0; j < i; ++j)
                    if (rules->events[i] == rules->events[j]) return 0;
            }
            extra += sizeof(LightRules)/4;
            prefix += sizeof(LightRules);
        }
        liveGroups += routes;
        prefix += 8 + uint64_t(routes)*sizeof(HitRoute);
    }
    if ((!liveGroups && memcmp(h.magic, "GXQ4", 4)) || h.bytes != file.bytes || h.crc != file.crc ||
        prefix + (uint64_t(h.groups)+liveGroups)*2*sizeof(GroupState) + uint64_t(h.steps)*sizeof(Step) +
        uint64_t(h.overrides)*sizeof(Override) + uint64_t(h.actions)*sizeof(Action) +
        uint64_t(h.drivers)*sizeof(motion::Driver) != h.bytes) return 0;
    h.crc = 0;
    if (checksum(storage, h.bytes) != file.crc) return 0;
    groupCount = h.groups;
    nodeCount = nodes;
    groups = reinterpret_cast<GroupState*>(static_cast<uint8_t*>(storage) + unsigned(prefix));
    steps = reinterpret_cast<const Step*>(groups + 2*(groupCount + liveGroups));
    overrides = reinterpret_cast<const Override*>(steps + h.steps);
    actions = reinterpret_cast<const Action*>(overrides + h.overrides);
    driverCount = h.drivers;
    drivers = reinterpret_cast<motion::Driver*>(static_cast<uint8_t*>(storage) +
                                               h.bytes - h.drivers * sizeof(motion::Driver));
    visibility = static_cast<int8_t*>(storage) + h.bytes;
    unsigned used = (h.bytes + nodes + 3) & ~3u;
    if (routes) {
        if (uintptr_t(storage) & 7) return 0;
        used = (used + 7) & ~7u;
    }
    if (used > capacity || queueSize > (capacity-used)/sizeof(PendingHit)) return 0;
    if (routes) {
        const auto* table = reinterpret_cast<const HitRoute*>(extra+2);
        auto* heap = reinterpret_cast<PendingHit*>(static_cast<uint8_t*>(storage)+used);
        if (!pending.bind(table, routes, heap, queueSize) || table[routes-1].fret >= channels)
            return 0;
    }
    for (unsigned i = 0; i < 2*(groupCount + liveGroups); ++i) {
        const auto& g = groups[i];
        if (g.first > h.steps || g.count > h.steps - g.first || g.next) return 0;
    }
    for (unsigned i = 0; i < h.steps; ++i) {
        const auto& s = steps[i];
        Lens check{};
        if (s.flags > 3 || (!s.flags && !s.count && !s.actions) || (s.fade && !(s.flags & 2)) ||
            s.first > h.overrides || s.count > h.overrides - s.first ||
            s.action > h.actions || s.actions > h.actions - s.action ||
            ((s.flags & 1) && !s.camera.resolve(nodes, video, check))) return 0;
        float values[32];
        memcpy(values, &s.lights, sizeof(values));
        for (float v : values) if (!__builtin_isfinite(v)) return 0;
    }
    for (unsigned i = 0; i < h.overrides; ++i) {
        const auto& item = overrides[i];
        if (item.node >= nodes || item.value < -1 || item.value > 1) return 0;
    }
    for (unsigned i = 0; i < h.actions; ++i) {
        const auto& a = actions[i].command;
        const bool task = a.flags == motion::Duration ||
                          a.flags == (motion::Duration | motion::Milliseconds) ||
                          a.flags == (motion::Duration | motion::FromCurrent);
        if (actions[i].slot >= driverCount || (task ? a.blend != 0 : a.flags > 3) ||
            !(a.rateOrDuration > 0) || a.blend < 0 ||
            !__builtin_isfinite(a.rateOrDuration) || !__builtin_isfinite(a.blend) ||
            !__builtin_isfinite(a.from) || !__builtin_isfinite(a.to) ||
            !__builtin_isfinite(a.to - a.from)) return 0;
    }
    return used + queueSize*sizeof(PendingHit);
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

bool VenueCues::attach(Stage& stage, const Lighting& initial, unsigned players) {
    if (rules && rules->players != players) return false;
    base = initial;
    clock = &stage.venueTempo();
    return stage.attach({this,
        [](void* context, const Chart&) { static_cast<VenueCues*>(context)->reset(); },
        [](void* context, const Chart& chart, const Event& event, bool) {
            auto& cues = *static_cast<VenueCues*>(context);
            if (cues.valid) cues.valid = cues.drain(event.sample) && cues.dispatch(chart, event);
        },
        [](void* context, uint32_t sample) {
            auto& cues = *static_cast<VenueCues*>(context);
            return cues.valid && cues.drain(sample);
        },
        liveGroups ? hit : nullptr,
        rules ? crowd : nullptr,
        rules ? won : nullptr
    }, drivers, driverCount);
}

void VenueCues::reset() {
    pending.clear();
    for (unsigned i = 0; i < 2*(groupCount + liveGroups); ++i) groups[i].next = 0;
    for (unsigned i = 0; i < driverCount; ++i) {
        drivers[i].current = {};
        drivers[i].prior = {};
    }
    memset(visibility, -1, nodeCount);
    shot = nullptr;
    start = base;
    target = nullptr;
    cursor = 0;
    lighting = {};
    valid = !rules || live(10, 0, 0);
}

bool VenueCues::dispatch(const Chart& chart, const Event& event) {
    if (cursor == chart.cueCount) return true;
    const auto& cue = chart.timeline[cursor];
    const unsigned index = unsigned(&event - chart.events);
    if (index < cue.event) return true;
    if (index != cue.event || cue.id >= groupCount) return false;
    ++cursor;
    float frame = float(double(event.tick)*480 / chart.division);
    if (event.status == 0xff && event.meta == 0x7f) {
        uint32_t length;
        const auto* payload = chart.payload(event, length);
        if (length != sizeof(frame)) return false;
        memcpy(&frame, payload, sizeof(frame));
        if (!__builtin_isfinite(frame) || frame < 0) return false;
    }
    if (!trigger(cue.id, frame, event.sample)) return false;
    return !rules || !lighting.event(*rules, cue.id, frame) || live(11, frame, event.sample);
}

bool VenueCues::drain(uint32_t sample) {
    while (!pending.empty() || lighting.due) {
        const bool change = lighting.due && (pending.empty() || lighting.due < pending.next());
        const double frame = change ? lighting.due : pending.next();
        const uint32_t at = clock->sampleAt(frame);
        if (at > sample) break;
        if (change) {
            const unsigned id = lighting.commit(*rules);
            if (id && !live(id, frame, at)) return false;
        } else if (!trigger(groupCount + channels + pending.pop(), float(frame), at)) return false;
    }
    return true;
}

void VenueCues::crowd(void* context, uint32_t sample, float value) {
    auto& cues = *static_cast<VenueCues*>(context);
    cues.valid = cues.valid && cues.drain(sample);
    if (cues.valid) cues.lighting.crowd(*cues.rules, value, cues.clock->frame(sample));
}

bool VenueCues::won(void* context, uint32_t sample) {
    auto& cues = *static_cast<VenueCues*>(context);
    return cues.valid && cues.live(14, cues.clock->frame(sample), sample);
}

bool VenueCues::live(unsigned channel, double frame, uint32_t sample) {
    return trigger(groupCount + channel, float(frame), sample) &&
           (liveGroups == channels || pending.schedule(channel, frame));
}

void VenueCues::hit(void* context, StageHit hit) {
    auto& cues = *static_cast<VenueCues*>(context);
    unsigned mask = hitMask(hit);
    if (!cues.valid || !mask || !cues.drain(hit.sample)) {
        cues.valid = false;
        return;
    }
    while (mask && cues.valid) {
        const unsigned fret = __builtin_ctz(mask);
        mask &= mask - 1;
        cues.valid = cues.live(fret, cues.clock->frame(hit.sample), hit.sample);
    }
}

bool VenueCues::trigger(unsigned id, float frame, uint32_t sample) {
    return apply(groups[2*id], frame, sample) && apply(groups[2*id+1], frame, sample);
}

bool VenueCues::apply(GroupState& group, float frame, uint32_t sample) {
    if (!group.count) return true;
    const auto& step = steps[group.first + group.next];
    if (++group.next == group.count) group.next = 0;
    if (step.flags & 1) shot = &step.camera;
    if (step.flags & 2) {
        start = lightAt(sample);
        target = &step;
        since = sample;
    }
    for (unsigned i = 0; i < step.count; ++i) {
        const auto& item = overrides[step.first + i];
        visibility[item.node] = int8_t(item.value);
    }
    for (unsigned i = 0; i < step.actions; ++i) {
        const auto& item = actions[step.action + i];
        auto& driver = drivers[item.slot];
        if (!driver.start(item.command, sample, frame))
            return false;
    }
    return true;
}

bool VenueCues::prepare(uint32_t sample, const VideoInfo& video, SceneFrame& frame) const {
    if (!valid || (shot && !shot->resolve(nodeCount, video, frame.camera))) return false;
    frame.lights = lightAt(sample);
    frame.visibility = visibility;
    return true;
}
} // namespace ghx::track
