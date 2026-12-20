#include "motion.h"
#include "material.h"
#include "checksum.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

namespace ghx {
namespace {
using namespace motion;
constexpr bool tempoCheck() {
    VenueTempo t{};
    t.division = 960;
    if (t.frame(12000) != 240) return false;
    t.change(960, 24000, 250000);
    if (t.frame(24000) != 480 || t.frame(36000) != 960) return false;
    t.change(1920, 36000, 1000000);
    return t.frame(60000) == 1200;
}
static_assert(tempoCheck());
struct Header {
    char magic[4];
    uint32_t bytes, nodes, skins, tracks, plays, workspace, crc, passes, clocks;
};
struct Point { uint32_t sample; float frame; };
enum Kind : unsigned { Position, Scale, Quaternion, Packed, AxisX, AxisY, AxisZ, Path, Spline, Turn,
                       TextureKey, Tint, UV, UVCenter, UVRotateCenter, UVRotateOrigin };
constexpr unsigned widths[] = {12, 12, 16, 8, 4, 4, 4, 16, 16, 20, 8, 20, 28, 28, 32, 32};
static_assert(sizeof(widths) / sizeof(widths[0]) == UVRotateOrigin + 1);
static_assert(sizeof(Header) == 40 && sizeof(SurfaceState) == 44 && sizeof(Track) == 24 && sizeof(Play) == 36 &&
              sizeof(Clock) == 8 && sizeof(Filter) == 20 &&
              sizeof(Rotation) == 32 && sizeof(Skin) == 208 && sizeof(Palette) == 196);

bool validFilter(const Filter& f) {
    return __builtin_isfinite(f.scale) && __builtin_isfinite(f.offset) &&
           __builtin_isfinite(f.low) && __builtin_isfinite(f.high) &&
           f.high >= f.low && f.loop <= 1;
}

bool finiteMatrix(const Transform& t) {
    for (const auto& row : t.m)
        for (float x : row) if (!__builtin_isfinite(x)) return false;
    return true;
}

bool validate(const Header& h, const uint8_t* data, const Track* tracks, const Play* plays,
              const Clock* clocks, unsigned at, const uint32_t* ids, const Materials& surfaces) {
    for (unsigned i = 0; i < h.passes; ++i)
        if (ids[i] >= surfaces.count() || (i && ids[i] <= ids[i - 1])) return false;
    for (unsigned i = 0; i < h.tracks; ++i) {
        const auto& t = tracks[i];
        if (t.node >= (t.kind >= TextureKey ? h.passes : h.nodes) || t.kind > UVRotateOrigin || !t.count || t.offset != at ||
            t.count > (h.bytes - at) / widths[t.kind] || !__builtin_isfinite(t.begin) ||
            !__builtin_isfinite(t.end) || (t.kind < Path && t.count > 1 && t.begin >= t.end))
            return false;
        for (unsigned k = 0; k < t.count; ++k, at += widths[t.kind]) {
            if (t.kind == Packed) {
                const auto* q = reinterpret_cast<const int16_t*>(data + at);
                if (!(q[0] | q[1] | q[2] | q[3])) return false;
                continue;
            }
            const auto* key = reinterpret_cast<const float*>(data + at);
            unsigned n = widths[t.kind] / 4;
            if (t.kind == TextureKey &&
                !surfaces.accepts(ids[t.node], *reinterpret_cast<const uint32_t*>(data + at))) return false;
            for (unsigned j = t.kind == TextureKey; j < n; ++j)
                if (!__builtin_isfinite(key[j])) return false;
            if (t.kind >= Path && k && key[n - 1] < key[-1]) return false;
            if ((t.kind == Turn || t.kind == Quaternion) &&
                !(key[0] || key[1] || key[2] || key[3])) return false;
        }
    }
    for (unsigned i = 0; i < h.clocks; ++i) {
        const Clock& c = clocks[i];
        if (c.offset != at || c.points < 2 || c.points > (h.bytes - at) / sizeof(Point)) return false;
        const auto* points = reinterpret_cast<const Point*>(data + at);
        for (unsigned j = 0; j < c.points; ++j)
            if (!__builtin_isfinite(points[j].frame) || (j && points[j-1].sample >= points[j].sample))
                return false;
        at += c.points * sizeof(Point);
    }
    for (unsigned i = 0; i < h.plays; ++i) {
        const auto& p = plays[i];
        if (p.begin >= p.end || p.fadeIn > p.end - p.begin || p.fadeOut > p.end - p.begin - p.fadeIn ||
            p.first >= h.tracks || !p.count || p.count > h.tracks - p.first || p.offset != at ||
            p.filters > (h.bytes - at) / sizeof(Filter)) return false;
        if (p.clock == UINT32_MAX) {
            if (p.begin || p.end != UINT32_MAX || p.fadeIn || p.fadeOut) return false;
        } else {
            if (p.clock >= h.clocks) return false;
            const Clock& c = clocks[p.clock];
            const auto* points = reinterpret_cast<const Point*>(data + c.offset);
            if (points[0].sample != p.begin || points[c.points - 1].sample != p.end) return false;
        }
        const auto* filters = reinterpret_cast<const Filter*>(data + at);
        for (unsigned j = 0; j < p.filters; ++j) {
            if (!validFilter(filters[j])) return false;
        }
        at += p.filters * sizeof(Filter);
    }
    return at == h.bytes;
}

float filtered(float frame, const Filter& f) {
    frame = frame * f.scale + f.offset;
    // An equal pair is unrestricted. Preserve the authored final frame of
    // a loop when a script or an outer filter holds exactly at that frame.
    if (f.low == f.high || (frame >= f.low && frame <= f.high)) return frame;
    if (!f.loop) return frame < f.low ? f.low : f.high;
    const float length = f.high - f.low;
    const float phase = fmodf(frame - f.low, length);
    return phase < 0 ? f.high + phase : f.low + phase;
}

float frameAt(const Point* points, unsigned count, unsigned sample) {
    unsigned lo = 0, hi = count - 1;
    while (hi - lo > 1) {
        const unsigned mid = (lo + hi) / 2;
        if (points[mid].sample <= sample) lo = mid;
        else hi = mid;
    }
    const auto& a = points[lo];
    const auto& b = points[hi];
    const float t = float(sample - a.sample) / (b.sample - a.sample);
    return a.frame + t * (b.frame - a.frame);
}

struct Interval { unsigned a, b; float t; };
Interval interval(const Track& track, const float* keys, float frame) {
    const unsigned last = track.count - 1;
    if (!last) return {};
    if (track.kind < Path) {
        if (frame <= track.begin) return {};
        if (frame >= track.end) return {last, last, 0};
        const float at = (frame - track.begin) * last / (track.end - track.begin);
        const unsigned i = unsigned(at);
        return i >= last ? Interval{last, last, 0} : Interval{i, i + 1, at - i};
    }
    const unsigned stride = widths[track.kind] / 4;
    auto time = [&](unsigned i) { return keys[(i + 1) * stride - 1]; };
    if (frame <= time(0)) return {};
    if (frame >= time(last)) return {last, last, 0};
    unsigned lo = 0, hi = last;
    while (hi - lo > 1) {
        const unsigned mid = (lo + hi) / 2;
        if (time(mid) < frame) lo = mid;
        else hi = mid;
    }
    if (frame == time(hi)) return {hi, hi, 0};
    return {lo, hi, (frame - time(lo)) / (time(hi) - time(lo))};
}

float tangent(const float* k, unsigned i, unsigned count) {
    auto v = [&](unsigned j) { return k[4 * j]; };
    if (count == 2) return v(1) - v(0);
    if (!i) return 1.5f * (v(1) - v(0)) - .25f * (v(2) - v(0));
    if (i + 1 == count) return 1.5f * (v(i) - v(i - 1)) - .25f * (v(i) - v(i - 2));
    return .5f * (v(i + 1) - v(i - 1));
}

struct UVMatrix { float v[6]; };

constexpr UVMatrix centered(UVMatrix m) {
    // PsMat::Update uses the opposite sign for horizontal translation.
    const float x = -m.v[4] - .5f, y = m.v[5] - .5f;
    m.v[4] = x*m.v[0] + y*m.v[2] + .5f;
    m.v[5] = x*m.v[1] + y*m.v[3] + .5f;
    return m;
}

constexpr UVMatrix uvRotation(float x, float y, float u, float v,
                              float sx, float cx, float sy, float cy, float sz, float cz) {
    // Assume XYZ row-vector rotations in radians for MatAnim 5. Flip
    // the two off-diagonals as in the installer's static UV conversion.
    return {{u*cy*cz, -u*cy*sz, v*(cx*sz - sx*sy*cz), v*(sx*sy*sz + cx*cz), x, y}};
}

constexpr auto quarter = uvRotation(0, 0, 2, 1, 0, 1, 0, 1, 1, 0);
static_assert(quarter.v[1] == -2 && quarter.v[2] == 1 &&
              centered(quarter).v[4] == 0 && centered(quarter).v[5] == 1.5f);
static_assert(centered({{1, 0, 0, 1, .25f, .5f}}).v[4] == -.25f);

UVMatrix uvAt(unsigned kind, const float* a, const float* b, float t) {
    auto key = [&](unsigned j) { return a[j] + (b[j] - a[j]) * t; };
    if (kind == UVCenter)
        return centered({{key(0), key(1), key(2), key(3), key(4), key(5)}});
    const float x = key(4), y = key(5), z = key(6);
    // Keep authored turns unwrapped. Interpolating the endpoint matrices
    // would collapse a half turn and erase complete revolutions.
    const UVMatrix m = uvRotation(key(0), key(1), key(2), key(3),
        x ? sinf(x) : 0, x ? cosf(x) : 1, y ? sinf(y) : 0, y ? cosf(y) : 1, sinf(z), cosf(z));
    return kind == UVRotateCenter ? centered(m) : m;
}

void normalize(float* q) {
    const float n = q[0]*q[0] + q[1]*q[1] + q[2]*q[2] + q[3]*q[3];
    if (n > 0) {
        const float factor = 1.f / sqrtf(n);
        for (unsigned i = 0; i < 4; ++i) q[i] *= factor;
    } else {
        q[0] = q[1] = q[2] = 0;
        q[3] = 1;
    }
}

void blend(float* a, const float* b, float t) {
    float dot = 0;
    for (unsigned i = 0; i < 4; ++i) dot += a[i] * b[i];
    for (unsigned i = 0; i < 4; ++i) a[i] += ((dot < 0 ? -b[i] : b[i]) - a[i]) * t;
    normalize(a);
}

void unpack(const Transform& m, Rotation& r) {
    // Decompose only nodes whose rotation or scale is animated. Translation
    // tracks leave even a sheared or reflected authored basis untouched.
    float a[3][3];
    for (unsigned i = 0; i < 3; ++i) {
        const float* row = m.m[i];
        const float len = sqrtf(row[0]*row[0] + row[1]*row[1] + row[2]*row[2]);
        r.scale[i] = len;
        for (unsigned j = 0; j < 3; ++j) a[i][j] = len > 0 ? row[j] / len : float(i == j);
    }
    float det = 0;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
        det += a[0][i] * (a[1][j]*a[2][k] - a[1][k]*a[2][j]);
    }
    if (det < 0) {
        for (float& x : a[2]) x = -x;
        r.scale[2] = -r.scale[2];
    }
    const float trace = a[0][0] + a[1][1] + a[2][2];
    if (trace > 0) {
        const float s = 2 * sqrtf(trace + 1);
        r.q[3] = s * .25f;
        r.q[0] = (a[1][2] - a[2][1]) / s;
        r.q[1] = (a[2][0] - a[0][2]) / s;
        r.q[2] = (a[0][1] - a[1][0]) / s;
    } else {
        unsigned i = a[0][0] > a[1][1] ? 0 : 1;
        if (a[2][2] > a[i][i]) i = 2;
        const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
        const float s = 2 * sqrtf(1 + a[i][i] - a[j][j] - a[k][k]);
        r.q[i] = s * .25f;
        r.q[j] = (a[i][j] + a[j][i]) / s;
        r.q[k] = (a[i][k] + a[k][i]) / s;
        r.q[3] = (a[j][k] - a[k][j]) / s;
    }
    normalize(r.q);
    r.changed = 1;
}

void composeRotation(const Rotation& r, Transform& result) {
    const float* q = r.q;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
        float* row = result.m[i];
        row[i] = (1 - 2 * (q[j]*q[j] + q[k]*q[k])) * r.scale[i];
        row[j] = 2 * (q[i]*q[j] + q[k]*q[3]) * r.scale[i];
        row[k] = 2 * (q[i]*q[k] - q[j]*q[3]) * r.scale[i];
    }
}
}

bool Motion::attach(StageEvents events, const Driver* slots, unsigned count) {
    if (count && !slots) return false;
    for (unsigned i = 0; i < count; ++i) {
        const auto& d = slots[i];
        if (d.first >= trackCount || !d.count || d.count > trackCount - d.first ||
            !validFilter(d.filter)) return false;
    }
    venue = events;
    drivers = slots;
    driverCount = count;
    return true;
}

bool Motion::load(const char* path, uint32_t offset, uint32_t bytes, void* arena, uint32_t capacity,
                  Materials& surfaces) {
    nodes = skins = playCount = 0;
    venue = {};
    drivers = nullptr;
    driverCount = trackCount = 0;
    tempo = {};
    sampled = false;
    if (!path || !arena || (uintptr_t(arena) & 3) || (bytes & 3) || bytes < sizeof(Header) ||
        bytes > capacity || bytes > 4 * 1024 * 1024 || offset > INT32_MAX - bytes) return false;
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    const bool read = !fseek(file, long(offset), SEEK_SET) && fread(arena, 1, bytes, file) == bytes;
    fclose(file);
    if (!read) return false;
    auto& h = *static_cast<Header*>(arena);
    const uint64_t fixed = sizeof(Header) + uint64_t(h.nodes) * 52 + uint64_t(h.skins) * sizeof(Skin)
        + uint64_t(h.tracks) * sizeof(Track) + uint64_t(h.plays) * sizeof(Play) + uint64_t(h.passes) * 4
        + uint64_t(h.clocks) * sizeof(Clock);
    if (memcmp(h.magic, "GXM3", 4) || h.bytes != bytes || !h.nodes || fixed > bytes ||
        uint64_t(h.nodes) * 128 + uint64_t(h.skins) * sizeof(Palette) +
            uint64_t(h.passes) * 2 * sizeof(SurfaceState) != h.workspace ||
        h.workspace > capacity - bytes || h.workspace > 4 * 1024 * 1024 - bytes) return false;
    const unsigned expected = h.crc;
    h.crc = 0;
    const unsigned actual = checksum(arena, bytes);
    h.crc = expected;
    if (actual != expected) return false;
    data = static_cast<uint8_t*>(arena);
    parents = reinterpret_cast<const uint32_t*>(data + sizeof(Header));
    rest = reinterpret_cast<const Transform*>(parents + h.nodes);
    bindings = reinterpret_cast<const Skin*>(rest + h.nodes);
    passIds = reinterpret_cast<const uint32_t*>(bindings + h.skins);
    tracks = reinterpret_cast<const Track*>(passIds + h.passes);
    plays = reinterpret_cast<const Play*>(tracks + h.tracks);
    clocks = reinterpret_cast<const Clock*>(plays + h.plays);
    if (!validate(h, data, tracks, plays, clocks, unsigned(fixed), passIds, surfaces)) return false;
    for (unsigned i = 0; i < h.nodes; ++i) if (!finiteMatrix(rest[i])) return false;
    for (unsigned i = 0; i < h.skins; ++i)
        for (const auto& b : bindings[i].bones) if (!finiteMatrix(b.bind)) return false;
    local = reinterpret_cast<Transform*>(static_cast<uint8_t*>(arena) + bytes);
    world = local + h.nodes;
    rotations = reinterpret_cast<Rotation*>(world + h.nodes);
    palette = reinterpret_cast<Palette*>(rotations + h.nodes);
    materials = &surfaces;
    passCount = h.passes;
    defaults = reinterpret_cast<SurfaceState*>(palette + h.skins);
    current = defaults + passCount;
    for (unsigned i = 0; i < passCount; ++i) {
        const Pass& pass = *surfaces.get(passIds[i]);
        defaults[i].image = pass.texture;
        memcpy(defaults[i].color, &pass.color, sizeof(pass.color));
        memcpy(defaults[i].uv, pass.uv, sizeof(pass.uv));
    }
    if (!pose(parents, rest, world, h.nodes, bindings, palette, h.skins)) return false;
    nodes = h.nodes;
    skins = h.skins;
    playCount = h.plays;
    trackCount = h.tracks;
    return true;
}

void Motion::apply(const Track& track, float frame, float weight) {
    const auto* keys = reinterpret_cast<const float*>(data + track.offset);
    const auto [lo, hi, t] = interval(track, keys, frame);
    const unsigned kind = track.kind, stride = widths[kind] / 4;
    if (kind >= TextureKey) {
        auto& state = current[track.node];
        if (kind == TextureKey) {
            state.image = reinterpret_cast<const uint32_t*>(data + track.offset)[lo * stride];
        } else if (kind >= UVCenter) {
            const UVMatrix m = uvAt(kind, keys + lo * stride, keys + hi * stride, t);
            for (unsigned j = 0; j < 6; ++j)
                state.uv[j] += (m.v[j] - state.uv[j]) * weight;
        } else {
            float* dst = kind == Tint ? state.color : state.uv;
            for (unsigned j = 0; j < stride - 1; ++j) {
                const float a = keys[lo * stride + j], b = keys[hi * stride + j];
                dst[j] += (a + (b - a) * t - dst[j]) * weight;
            }
        }
        return;
    }
    Transform& m = local[track.node];
    Rotation& r = rotations[track.node];
    if (kind == Position || kind == Path || kind == Spline || kind == Scale) {
        if (kind == Scale && !r.changed) unpack(m, r);
        float* dest = kind == Scale ? r.scale : m.m[3];
        for (unsigned j = 0; j < 3; ++j) {
            const float a = keys[lo * stride + j], b = keys[hi * stride + j];
            float value = a + (b - a) * t;
            if (kind == Spline && lo != hi) {
                const float s = tangent(keys + j, lo, track.count);
                const float e = tangent(keys + j, hi, track.count);
                value = a + t * (s + t * (3*(b-a) - 2*s - e + t * (2*(a-b) + s + e)));
            }
            dest[j] += (value - dest[j]) * weight;
        }
        return;
    }
    if (!r.changed) unpack(m, r);
    float q[4]{};
    if (kind >= AxisX && kind <= AxisZ) {
        const float half = .5f * (keys[lo] + t * (keys[hi] - keys[lo]));
        q[kind - AxisX] = sinf(half);
        q[3] = cosf(half);
    } else {
        float next[4];
        if (kind == Packed) {
            const auto* packed = reinterpret_cast<const int16_t*>(keys);
            for (unsigned i = 0; i < 4; ++i) {
                q[i] = packed[lo * 4 + i];
                next[i] = packed[hi * 4 + i];
            }
        } else {
            memcpy(q, keys + lo * stride, sizeof(q));
            memcpy(next, keys + hi * stride, sizeof(next));
        }
        blend(q, next, t);
    }
    if (weight == 1) memcpy(r.q, q, sizeof(q));
    else blend(r.q, q, weight);
}

namespace {
constexpr float elapsed(const Run& run, uint32_t sample, float beatFrame) {
    if (run.action.flags & Milliseconds) return float(sample - run.sample) / 48.f;
    return beatFrame > run.beatFrame ? beatFrame - run.beatFrame : 0.f;
}

constexpr float switchedFrame(const Switch& action, float time) {
    const float span = action.to - action.from;
    if (!span) return action.from;
    if (action.flags & Duration) {
        if (time >= action.rateOrDuration) return action.to;
        return action.from + span * (time / action.rateOrDuration);
    }
    const float duration = span < 0 ? -span : span;
    float progress = time * action.rateOrDuration;
    if (progress >= duration) {
        if (!(action.flags & Loop)) return action.to;
        progress = fmodf(progress, duration);
    }
    return action.from + (span < 0 ? -progress : progress);
}
static_assert(switchedFrame({8, 2, 2, 0, 0}, 1) == 6 &&
              switchedFrame({8, 2, 2, 0, 0}, 4) == 2 &&
              switchedFrame({5, 5, 1, 0, 1}, 30) == 5 &&
              elapsed({{0, 1, 1, 0, 2}, 4800, 0}, 9600, 0) == 100);

constexpr float runFrame(const Run& run, uint32_t sample, float beatFrame) {
    return run.action.rateOrDuration ?
        switchedFrame(run.action, elapsed(run, sample, beatFrame)) : 0.f;
}
constexpr Run beatTask{{32, 8, 480, 0, Duration}, 24000, 480};
constexpr Run panelTask{{8, 32, 200, 0, Duration | Milliseconds}, 24000, 480};
constexpr Run resumed{{runFrame(panelTask, 28800, 600), 12, 96, 0, Duration | FromCurrent}, 28800, 600};
static_assert(runFrame(beatTask, 28800, 600) == 26 &&
              runFrame(panelTask, 28800, 600) == 20 &&
              runFrame(beatTask, 48000, 960) == 8 &&
              runFrame(panelTask, 48000, 960) == 32 &&
              runFrame(resumed, 30720, 648) == 16 &&
              runFrame({}, 48000, 960) == 0);
}

bool motion::Driver::start(Switch command, uint32_t sample, float beatFrame) {
    // Evaluate at the event timestamp, even if no draw occurred between
    // commands (practice restoration or several cues in one refresh).
    if (command.flags & FromCurrent) {
        command.from = runFrame(current, sample, beatFrame);
        if (!__builtin_isfinite(command.to - command.from)) return false;
    }
    prior = current;
    current = {command, sample, beatFrame};
    return true;
}

bool Motion::sample(uint32_t at) {
    if (!nodes) return false;
    if (sampled && at == previous) return true;
    sampled = false;
    memcpy(current, defaults, passCount * sizeof(SurfaceState));
    memcpy(local, rest, nodes * sizeof(Transform));
    for (unsigned i = 0; i < nodes; ++i) rotations[i].changed = 0;
    unsigned lastClock = 0;
    bool clockReady = false;
    float sourceFrame = 0;
    for (unsigned i = 0; i < playCount; ++i) {
        const Play& play = plays[i];
        if (at < play.begin || at >= play.end) continue;
        float weight = 1;
        if (at - play.begin < play.fadeIn) weight = float(at - play.begin) / play.fadeIn;
        else if (play.end - at < play.fadeOut) weight = float(play.end - at) / play.fadeOut;
        if (!weight) continue;
        if (!clockReady || lastClock != play.clock) {
            if (play.clock == UINT32_MAX) {
                if (!tempo.division || at < tempo.anchor) return false;
                sourceFrame = tempo.frame(at);
            } else {
                const Clock& c = clocks[play.clock];
                sourceFrame = frameAt(reinterpret_cast<const Point*>(data + c.offset), c.points, at);
            }
            lastClock = play.clock;
            clockReady = true;
        }
        float frame = sourceFrame;
        const auto* filters = reinterpret_cast<const Filter*>(data + play.offset);
        for (unsigned k = 0; k < play.filters; ++k) frame = filtered(frame, filters[k]);
        if (!__builtin_isfinite(frame)) return false;
        for (unsigned j = 0; j < play.count; ++j) apply(tracks[play.first + j], frame, weight);
    }
    if (driverCount) {
        if (!tempo.division || at < tempo.anchor) return false;
        const float beatFrame = tempo.frame(at);
        for (unsigned i = 0; i < driverCount; ++i) {
            const auto& d = drivers[i];
            const auto& run = d.current;
            if (!run.action.rateOrDuration) continue;
            if (at < run.sample) return false;
            const float time = elapsed(run, at, beatFrame);
            const float weight = time < run.action.blend ? time / run.action.blend : 1.f;
            if (weight < 1 && d.prior.action.rateOrDuration) {
                const float old = filtered(runFrame(d.prior, at, beatFrame), d.filter);
                if (!__builtin_isfinite(old)) return false;
                for (unsigned j = 0; j < d.count; ++j) apply(tracks[d.first+j], old, 1);
            }
            if (!weight) continue;
            const float frame = filtered(switchedFrame(run.action, time), d.filter);
            if (!__builtin_isfinite(frame)) return false;
            for (unsigned j = 0; j < d.count; ++j) apply(tracks[d.first+j], frame, weight);
        }
    }
    for (unsigned i = 0; i < nodes; ++i)
        if (rotations[i].changed) composeRotation(rotations[i], local[i]);
    for (unsigned i = 0; i < passCount; ++i) {
        const auto& s = current[i];
        const auto& c = s.color;
        if (!materials->animate(passIds[i], s.image, {c[0], c[1], c[2], c[3]}, s.uv)) return false;
    }
    sampled = pose(parents, local, world, nodes, bindings, palette, skins);
    previous = at;
    return sampled;
}

StageEvents Motion::events(StageEvents cues) {
    downstream = cues;
    return {this,
        [](void* context, const Chart& chart) {
            auto& m = *static_cast<Motion*>(context);
            m.sampled = false;
            m.tempo = {};
            m.tempo.division = chart.division;
            if (m.venue.reset) m.venue.reset(m.venue.context, chart);
            const auto& d = m.downstream;
            if (d.reset) d.reset(d.context, chart);
        },
        [](void* context, const Chart& chart, const Event& event, bool restoring) {
            auto& m = *static_cast<Motion*>(context);
            if (m.venue.event) m.venue.event(m.venue.context, chart, event, restoring);
            if (!event.track && event.status == 255 && event.meta == 81) {
                uint32_t size;
                const auto* bytes = chart.payload(event, size);
                if (size >= 3) {
                    const unsigned value = (bytes[0] << 16) | (bytes[1] << 8) | bytes[2];
                    if (value) m.tempo.change(event.tick, event.sample, value);
                    m.sampled = false;
                }
            }
            const auto& d = m.downstream;
            if (d.event) d.event(d.context, chart, event, restoring);
        },
        [](void* context, uint32_t at) {
            auto& m = *static_cast<Motion*>(context);
            const auto& d = m.downstream;
            return (!m.venue.advance || m.venue.advance(m.venue.context, at)) &&
                   m.sample(at) && (!d.advance || d.advance(d.context, at));
        },
        [](void* context, StageHit hit) {
            auto& m = *static_cast<Motion*>(context);
            if (!m.venue.hit && !m.downstream.hit) return;
            hit.beatFrame = m.tempo.frame(hit.sample);
            if (m.venue.hit) {
                m.sampled = false;
                m.venue.hit(m.venue.context, hit);
            }
            if (m.downstream.hit) m.downstream.hit(m.downstream.context, hit);
        },
        [](void* context, uint32_t at, float value) {
            auto& m = *static_cast<Motion*>(context);
            if (m.venue.crowd) m.venue.crowd(m.venue.context, at, value);
            if (m.downstream.crowd) m.downstream.crowd(m.downstream.context, at, value);
        },
        [](void* context, uint32_t at) {
            auto& m = *static_cast<Motion*>(context);
            if (m.venue.won) {
                m.sampled = false;
                if (!m.venue.won(m.venue.context, at) || !m.sample(at)) return false;
            }
            return !m.downstream.won || m.downstream.won(m.downstream.context, at);
        }};
}
} // namespace ghx
