#include "highway.h"
#include "checksum.h"

#include <hal/video.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace ghx {
namespace {
using track::CameraBox;

struct Header { char magic[4]; uint32_t seats, stride, crc; };
static_assert(sizeof(CameraBox) == 40 && sizeof(track::Layout) == 1108);

bool cameraValid(const CameraBox& c, unsigned nodes) {
    return c.node < nodes && c.nearPlane < c.farPlane && c.fov >= 0 && c.fov < 3.14159265f &&
           (c.fov == 0 || c.nearPlane > 0) && 0 <= c.zStart && c.zStart <= c.zEnd && c.zEnd <= 1 &&
           0 <= c.left && c.left < c.right && c.right <= 1 &&
           0 <= c.top && c.top < c.bottom && c.bottom <= 1;
}

bool valid(const track::Layout& layout, const Stage& stage) {
    if (!cameraValid(layout.board, stage.nodeCount()) || !cameraValid(layout.hud, stage.nodeCount()) ||
        !(layout.horizon > 0 && layout.behind >= 0 && layout.tailUnit > 0) || !layout.burstSamples ||
        !__builtin_isfinite(layout.horizon + layout.behind + layout.tailUnit)) return false;
    for (float x : layout.fret) if (!__builtin_isfinite(x)) return false;
    for (const auto& c : layout.numbers)
        if (!__builtin_isfinite(c.x + c.y + c.z + c.step)) return false;
    const auto* bytes = reinterpret_cast<const uint8_t*>(&layout);
    for (unsigned at = offsetof(track::Layout, surface); at < sizeof(layout); at += sizeof(Group)) {
        Group g;
        memcpy(&g, bytes + at, sizeof(g));
        if (!g.count || g.first >= stage.drawCount() || g.count > stage.drawCount() - g.first) return false;
    }
    return true;
}

Lens lens(const CameraBox& c, const VideoInfo& v) {
    const unsigned x = unsigned(c.left * v.width + .5f), y = unsigned(c.top * v.height + .5f);
    const unsigned right = unsigned(c.right * v.width + .5f), bottom = unsigned(c.bottom * v.height + .5f);
    const bool wide = v.height == 720 || (v.encoder & VIDEO_WIDESCREEN);
    return {c.node, c.nearPlane, c.farPlane, c.fov, c.zStart, c.zEnd,
            x, y, right - x, bottom - y, wide ? 9.f/16.f : 3.f/4.f};
}

float speed(unsigned tenths) { return tenths == 43 ? 1.f : tenths * (1.4f / 60.f); }

float unitsPerSample(const Setup& setup, unsigned seat) {
    const unsigned own = setup.player[seat].speedTenths;
    if (own) return speed(own) / 800.f;
    float total = 0;
    for (unsigned i = 0; i < setup.count(); ++i)
        total += speed(setup.player[i].difficulty <= Difficulty::Medium ? setup.easySpeed : setup.hardSpeed);
    return total / (800.f * setup.count());
}

unsigned firstBeat(const Set& set, unsigned at) {
    unsigned first = 0, end = set.beatCount();
    while (first < end) {
        const unsigned mid = first + (end - first) / 2;
        if (set.beats()[mid].sample < at) first = mid + 1;
        else end = mid;
    }
    return first;
}
}

bool track::CameraBox::resolve(unsigned nodes, const VideoInfo& video, Lens& result) const {
    if (!cameraValid(*this, nodes) || !__builtin_isfinite(nearPlane) ||
        !__builtin_isfinite(farPlane)) return false;
    result = lens(*this, video);
    return result.width && result.height;
}

bool Highway::load(Extent file, Placement* scratch, unsigned capacity) {
    seats = 0;
    if (!file.path || !scratch || !capacity || file.bytes > sizeof(Header) + sizeof(layouts) ||
        file.bytes < sizeof(Header) || file.offset > INT32_MAX - file.bytes) return false;
    struct Bank { Header header; track::Layout body[2]; } bank;
    FILE* input = fopen(file.path, "rb");
    if (!input) return false;
    const bool ok = !fseek(input, long(file.offset), SEEK_SET) && fread(&bank, 1, file.bytes, input) == file.bytes;
    fclose(input);
    auto& h = bank.header;
    if (!ok || memcmp(h.magic, "GXH1", 4) || h.seats < 1 || h.seats > 2 ||
        h.stride != sizeof(track::Layout) || file.bytes != sizeof(h) + h.seats * sizeof(track::Layout)) return false;
    const auto crc = h.crc;
    h.crc = 0;
    if (crc != file.crc || checksum(&bank, file.bytes) != crc) return false;
    for (unsigned i = 0; i < h.seats; ++i) {
        if (!valid(bank.body[i], stage)) return false;
        layouts[i] = bank.body[i];
    }
    seats = h.seats;
    items = scratch;
    limit = capacity;
    return true;
}

bool Highway::put(Group group, float x, float y, float z, float sx, float sy, float sz) {
    if (used >= limit) return false;
    items[used++] = {group, x, y, z, sx, sy, sz};
    return true;
}

bool Highway::notes(const Concert& concert, uint8_t seat) {
    const auto& set = *concert.selection();
    const auto& setup = set.config();
    const auto& session = concert.play();
    const auto& song = session.song();
    const auto& l = layouts[seat];
    const auto& player = set.seats()[seat];
    const auto lane = player.lane;
    const bool power = song.performance(seat).active;
    const bool left = setup.player[seat].leftHanded;
    const uint32_t now = song.position();
    const float scale = unitsPerSample(setup, seat);
    auto distance = [&](uint32_t at) { return float(int64_t(at) - now) * scale; };
    auto x = [&](unsigned fret) { return l.fret[left ? 4 - fret : fret]; };
    const float horizon = setup.player[seat].highwayLength ?
        float(setup.player[seat].highwayLength) : l.horizon;
    if (!put(l.surface[power], 0, 0, 0, 1, horizon / l.horizon)) return false;
    items[used - 1].tileV = horizon / l.horizon;
    const auto behind = l.behind / scale;
    const auto nearSample = behind >= now ? 0u : now - uint32_t(behind);
    const uint32_t stop = session.endSample();
    for (unsigned i = firstBeat(set, nearSample); i < set.beatCount(); ++i) {
        const Beat& beat = set.beats()[i];
        const float y = distance(beat.sample);
        if (beat.sample >= stop || y > horizon) break;
        if (!put(l.line[beat.measure], 0, y)) return false;
    }
    const unsigned start = lane.lowerBound(session.startSample());
    unsigned first = lane.firstVisible(nearSample);
    if (first < start) first = start;
    unsigned end = first;
    while (end < lane.count && lane.gems[end].sample < stop &&
           distance(lane.gems[end].sample) <= horizon) ++end;
    const Gem* held = song.sustain(seat);
    // Keep tail blending behind the heads. Draw translucent parts far to near.
    for (unsigned pass = 0; pass < 2; ++pass) {
        for (unsigned i = end; i > first;) {
            const auto& gem = lane.gems[--i];
            if (!(gem.seats & player.faceOffMask)) continue;
            const bool hit = session.hit(seat, i);
            const bool star = (gem.flags & Gem::Star) && (!power || player.rules.overlap);
            const float y = distance(gem.sample);
            if (!pass) {
                if (gem.endSample == gem.sample) continue;
                float finish = distance(gem.endSample < stop ? gem.endSample : stop);
                if (finish > horizon) finish = horizon;
                const float base = hit ? 0.f : y < -l.behind ? -l.behind : y;
                if (finish <= base) continue;
                const unsigned style = hit && held != &gem ? 3 : power ? 2 : star ? 1 : 0;
                for (unsigned f = 0; f < 5; ++f)
                    if ((gem.frets & (1u << f)) &&
                        !put(l.tail[style][f], x(f), base, 0, 1, (finish - base) / l.tailUnit)) return false;
            } else {
                if (hit || y < -l.behind) continue;
                const unsigned style = (power ? 4 : 0) | (star ? 2 : 0) | (gem.flags & Gem::Hopo);
                for (unsigned f = 0; f < 5; ++f)
                    if ((gem.frets & (1u << f)) && !put(l.head[style][f], x(f), y)) return false;
            }
        }
    }
    for (unsigned f = 0; f < 5; ++f) {
        const unsigned bit = 1u << f;
        if (!put(l.button[bool(song.frets(seat) & bit)][f], x(f))) return false;
        const unsigned hit = session.strike(seat, f);
        if ((held && (held->frets & bit)) || (hit <= now && now - hit < l.burstSamples))
            if (!put(l.flame[power][f], x(f))) return false;
    }
    return true;
}

bool Highway::hud(const Concert& concert, uint8_t seat) {
    const auto& session = concert.play();
    const auto& setup = concert.selection()->config();
    const auto& p = session.song().performance(seat);
    const auto& streak = session.song().stats(seat);
    const auto& l = layouts[seat];
    if (!put(l.panel[p.active])) return false;
    const unsigned values[] = {p.score(), streak.current, unsigned(streak.multiplier()) * (p.active ? 2u : 1u)};
    for (unsigned i = 0; i < 3; ++i) {
        const auto& c = l.numbers[i];
        float x = c.x;
        unsigned n = values[i];
        do {
            if (!put(l.digit[i][n % 10], x, c.y, c.z)) return false;
            x -= c.step;
            n /= 10;
        } while (n);
    }
    if (p.energy > 0 && !put(l.energy, 0, 0, 0, float(p.energy))) return false;
    if (setup.hasMeter()) {
        const auto& meter = setup.crowd;
        const float fraction = (session.crowd().value - meter.minimum) / (meter.maximum - meter.minimum);
        if (fraction > 0 && !put(l.crowd, 0, 0, 0, fraction)) return false;
    }
    return true;
}

bool Highway::render(const Concert& concert, const VideoInfo& video, DrawStats& stats) {
    stats = {};
    if (!seats || !concert.selection() || seats != concert.selection()->config().count()) return false;
    const bool ready = concert.play().song().playerCount() != 0;
    if (!ready && concert.play().phase() != Phase::ControllerLost) return false;
    for (unsigned pass = 0; ready && pass < 2; ++pass) {
        for (uint8_t i = 0; i < seats; ++i) {
            used = 0;
            if (!(pass ? hud(concert, i) : notes(concert, i))) return false;
            DrawStats batch{};
            const auto& box = pass ? layouts[i].hud : layouts[i].board;
            if (!stage.draw(lens(box, video), scene.lights, programs, batch, nullptr, items, used)) return false;
            stats.draws += batch.draws;
            stats.triangles += batch.triangles;
        }
    }
    if (panel) {
        Lens camera;
        DrawStats batch{};
        const Placement item{panel->group, 0, 0, 0};
        if (!panel->camera.resolve(stage.nodeCount(), video, camera) ||
            !stage.draw(camera, scene.lights, programs, batch, nullptr, &item, 1)) return false;
        stats.draws += batch.draws;
        stats.triangles += batch.triangles;
    }
    return true;
}

GameDraw Highway::gameDraw() {
    return {this,
        [](void* context, const Concert& concert, const VideoInfo& video, SceneFrame& frame) {
            auto& highway = *static_cast<Highway*>(context);
            frame = highway.scene;
            const auto& session = concert.play();
            const unsigned at = session.song().position();
            const auto& set = *concert.selection();
            // The first event of the next practice section belongs to that section.
            const unsigned end = session.endSample();
            const unsigned last = end && end < set.end() ? end - 1 : end;
            return highway.cues.prepare(set.chart(), at < last ? at : last, video, frame);
        },
        [](void* context, const Concert& concert, const VideoInfo& video, DrawStats& stats) {
            return static_cast<Highway*>(context)->render(concert, video, stats);
        }};
}
} // namespace ghx
