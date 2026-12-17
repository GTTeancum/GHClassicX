#include "paper.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx {
namespace {
constexpr unsigned frames = 64, edge = 12;
struct Style {
    uint32_t font, node, material, align;
    float x, z, width, height, tracking, limit, color[4];
};
struct Sheet {
    char tag[4];
    uint32_t bytes, crc, artist;
    float height;
    uint16_t above, below, controls[4];
    uint32_t clock[frames];
    Style captions[4];
    uint32_t store, extras;
};
static_assert(sizeof(Style) == 56 && sizeof(Sheet) == 520);
}

bool PaperLayout::load(Extent file, void* storage, unsigned capacity, const Typeface* fonts,
                       unsigned fontCount, Stage& stage) {
    if (!storage || !fonts || !file.path || (uintptr_t(storage) & 3) ||
        file.bytes < sizeof(Sheet) + 4 || file.bytes > capacity || file.bytes > INT32_MAX ||
        file.offset > INT32_MAX - file.bytes) return false;
    FILE* f = fopen(file.path, "rb");
    if (!f) return false;
    const bool read = !fseek(f, long(file.offset), SEEK_SET) &&
                      fread(storage, 1, file.bytes, f) == file.bytes;
    fclose(f);
    auto& s = *static_cast<Sheet*>(storage);
    const auto* raw = static_cast<const char*>(storage);
    if (!read || memcmp(s.tag, "GXP1", 4) || s.bytes != file.bytes || s.artist > 1 ||
        !(s.height > 0 && __builtin_isfinite(s.height)) || s.store != sizeof(s) ||
        s.extras <= s.store + 1 || s.extras >= s.bytes - 1 || raw[s.bytes-1] ||
        raw[s.extras-1] || !raw[s.store] || !raw[s.extras]) return false;
    const auto expected = s.crc;
    s.crc = 0;
    const bool intact = checksum(storage, file.bytes) == expected;
    s.crc = expected;
    if (!intact || expected != file.crc) return false;
    PaperLayout temp{};
    Caption* targets[] = {&temp.header, &temp.title, &temp.focused, &temp.artist};
    unsigned mask = 0;
    for (unsigned i = 0; i < 4; ++i) {
        if (!s.controls[i] || (mask & s.controls[i])) return false;
        mask |= s.controls[i];
        if (i == 3 && !s.artist) continue;
        const Style& c = s.captions[i];
        const auto* pass = stage.materials().get(c.material);
        if (c.font >= fontCount || !fonts[c.font].ready() || c.node >= stage.nodeCount() || c.align > 2 ||
            !pass || pass->texture == UINT32_MAX || !(pass->flags & Pass::Prelit) ||
            !(c.width > 0 && c.height > 0 && c.limit >= 0) ||
            !__builtin_isfinite(c.x + c.z + c.width + c.height + c.tracking + c.limit)) return false;
        for (float v : c.color) if (!(v >= 0 && v <= 1)) return false;
        *targets[i] = {{fonts + c.font, c.node, c.material, c.width, c.height, c.tracking,
                        c.limit, {}, Align(c.align)}, c.x, c.z};
        memcpy(targets[i]->style.color, c.color, sizeof(c.color));
    }
    temp.store = raw + s.store;
    temp.extras = raw + s.extras;
    temp.rowHeight = s.height;
    temp.above = s.above;
    temp.below = s.below;
    temp.accept = s.controls[0];
    temp.back = s.controls[1];
    temp.previous = s.controls[2];
    temp.next = s.controls[3];
    memcpy(temp.samples, s.clock, sizeof(s.clock));
    *this = temp;
    return true;
}

bool Paper::open(const PaperLayout& look) {
    layout = nullptr;
    if (!list.count() || !(look.rowHeight > 0) || !__builtin_isfinite(look.rowHeight) ||
        !look.accept || !look.back || !look.previous || !look.next) return false;
    layout = &look;
    if (position(list.cursor(), true)) return true;
    layout = nullptr;
    return false;
}

bool Paper::position(unsigned at, bool center) {
    if (!layout || at >= list.count()) return false;
    // Match src/content/setlist_window.cpp. Edge tests are in song rows,
    // but the paper capacity and centering account for tier headings.
    if (center || at < first || at >= first + count ||
        (first && at < first + edge) ||
        (at + edge >= first + count && first + count < list.count())) {
        first = at;
        unsigned used = 0;
        while (first && used < frames / 2) {
            used += list.tier(first - 1) == list.tier(first) ? 1 : 2;
            --first;
        }
        count = used = 0;
        for (unsigned i = first; i < list.count(); ++i) {
            used += i == first || list.tier(i-1) != list.tier(i) ? 2 : 1;
            if (used > frames) break;
            ++count;
        }
    }
    if (at < first || at >= first + count || !list.focus(at)) return false;
    line = at - first + 1;
    for (unsigned i = first + 1; i <= at; ++i)
        if (list.tier(i-1) != list.tier(i)) ++line;
    return line < frames && compose();
}

bool Paper::compose() {
    lettering.clear();
    const auto& l = *layout;
    auto add = [&](const Caption& c, unsigned frame, const char* value) {
        if (frame + l.above < line || frame > line + l.below) return true;
        return value && lettering.add(c.style, c.x, c.z - frame*l.rowHeight, value);
    };
    unsigned frame = 0;
    for (unsigned i = first; i < first + count; ++i) {
        SongInfo info;
        if (!list.read(i, info)) return false;
        if (i == first || list.tier(i-1) != list.tier(i)) {
            const char* heading = info.tier ? info.tier : info.store ? l.store : l.extras;
            if (!add(l.header, frame++, heading)) return false;
        }
        if (info.access == Access::Playable) {
            if (!add(i == list.cursor() ? l.focused : l.title, frame, info.title)) return false;
            if (l.artist.style.face && !add(l.artist, frame, info.artist)) return false;
        }
        ++frame;
    }
    return frame <= frames;
}

bool Paper::jump(unsigned tier) {
    for (unsigned i = 0; i < list.count(); ++i)
        if (list.tier(i) == tier) return position(i, true);
    return false;
}

bool Paper::random(uint32_t entropy) {
    if (list.count() < 2) return false;
    unsigned at = unsigned((uint64_t(entropy) * (list.count() - 1)) >> 32);
    if (at >= list.cursor()) ++at;
    return position(at, true);
}

PaperEvent Paper::input(const Pad& pad) {
    if (!pad.connected) return PaperEvent::Disconnected;
    if (list.current() != list.incoming()) return PaperEvent::None;
    const auto pressed = pad.menu.pressed;
    if (pressed & layout->back) return PaperEvent::Back;
    if (pressed & layout->accept) {
        Pick pick;
        return list.selection(pick) ? PaperEvent::Accept : PaperEvent::Locked;
    }
    const bool up = pressed & layout->previous, down = pressed & layout->next;
    if (up == down || list.count() <= 1) return PaperEvent::None;
    const unsigned at = list.cursor(), total = list.count();
    const unsigned row = up ? (at ? at - 1 : total - 1) : (at + 1 == total ? 0 : at + 1);
    return position(row, false) ? PaperEvent::Move : PaperEvent::Error;
}

bool Paper::frame(Display& display, Controllers& pads, unsigned port, Stage& stage,
                  const Program (&programs)[5], const SceneFrame& scene, PaperEvent& event) {
    event = PaperEvent::Error;
    if (!layout || port >= 4 || !display.acquire()) return false;
    pads.poll();
    event = input(pads.port(port));
    const auto sample = layout->samples[line];
    if (event == PaperEvent::Error || !stage.sample(sample)) return display.frameError();
    display.menuSample(sample);
    const auto& v = display.info();
    DrawStats stats{};
    if (!stage.beginFrame(v.width, v.height, scene.clear) ||
        !stage.draw(scene.camera, scene.lights, programs, stats, scene.visibility))
        return display.frameError();
    if (lettering.size()) {
        DrawStats text{};
        if (!stage.draw(scene.camera, scene.lights, programs, text, nullptr,
                        nullptr, 0, lettering.data(), lettering.size())) return display.frameError();
        stats.draws += text.draws;
        stats.triangles += text.triangles;
    }
    return display.submit(stats);
}
} // namespace ghx
