#include "chart.h"

namespace ghx {
namespace {
struct Header {
    uint32_t magic;
    uint16_t division, tracks;
    uint32_t rate, count, poolBytes, cues;
};
static_assert(sizeof(Header) == 24);

uint32_t readLength(const uint8_t* p) {
    return p[0] | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
}

bool Chart::bind(const void* data, uint32_t bytes) {
    *this = {};
    if (!data || (reinterpret_cast<uintptr_t>(data) & 3) || bytes < sizeof(Header))
        return false;
    const Header& h = *static_cast<const Header*>(data);
    if (h.magic != 0x32435847u || h.rate != 48000 || h.cues > h.count ||
        !h.tracks || !h.division || h.division >= 32768 || !h.count)
        return false;
    bytes -= sizeof(Header);
    if (h.cues > bytes / sizeof(Cue)) return false;
    const auto* timeline = reinterpret_cast<const Cue*>(&h + 1);
    bytes -= h.cues * sizeof(Cue);
    if (h.count > bytes / sizeof(Event) || bytes - h.count * sizeof(Event) != h.poolBytes)
        return false;
    const auto* records = reinterpret_cast<const Event*>(timeline + h.cues);
    for (unsigned i = 0; i < h.cues; ++i)
        if ((i && timeline[i].sample < timeline[i-1].sample) ||
            timeline[i].sample > records[h.count-1].sample) return false;
    const auto* strings = reinterpret_cast<const uint8_t*>(records + h.count);
    for (uint32_t i = 0; i < h.count; ++i) {
        const Event& e = records[i];
        if (e.track >= h.tracks || e.status < 0x80 ||
            (i && (e.sample < records[i-1].sample || e.tick < records[i-1].tick)))
            return false;
        if (e.status < 0xf0) {
            if (e.meta || (e.value & 0xffff8080u))
                return false;
        } else {
            if (e.status != 0xff && e.status != 0xf0 && e.status != 0xf7)
                return false;
            if (e.value > h.poolBytes || h.poolBytes - e.value < 4 ||
                readLength(strings + e.value) > h.poolBytes - e.value - 4)
                return false;
        }
    }
    *this = {records, strings, h.count, h.division, h.tracks, timeline, h.cues};
    return true;
}

const uint8_t* Chart::payload(const Event& event, uint32_t& bytes) const {
    if (event.status < 0xf0) {
        bytes = event.status >= 0xc0 && event.status < 0xe0 ? 1 : 2;
        return reinterpret_cast<const uint8_t*>(&event.value);
    }
    const auto* p = pool + event.value;
    bytes = readLength(p);
    return p + 4;
}

uint32_t Chart::lowerBound(uint32_t sample) const {
    uint32_t first = 0, end = count;
    while (first < end) {
        const uint32_t mid = first + (end - first) / 2;
        if (events[mid].sample < sample)
            first = mid + 1;
        else
            end = mid;
    }
    return first;
}
} // namespace ghx
