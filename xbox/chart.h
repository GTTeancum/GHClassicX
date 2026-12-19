#pragma once

#include <stdint.h>

namespace ghx {

// Little endian GXC2 from tools/xbox_cues.py. The arena owns the data for
// the whole song. All seats and stage consumers share these immutable bytes.
struct Event {
    uint32_t sample, tick;
    uint16_t track;
    uint8_t status, meta;
    uint32_t value; // channel bytes low first, or offset of length-prefixed data
};
static_assert(sizeof(Event) == 16);

struct Cue { uint32_t sample, id; };
struct Chart {
    const Event* events;
    const uint8_t* pool;
    uint32_t count;
    uint16_t division, tracks;
    const Cue* timeline;
    uint32_t cueCount;

    bool bind(const void* data, uint32_t bytes);
    const uint8_t* payload(const Event& event, uint32_t& bytes) const;
    uint32_t lowerBound(uint32_t sample) const;
};

struct Cursor {
    const Chart* chart;
    uint32_t index;

    // Position at the first event due at or after the seek point. The caller
    // restores held notes and stage state separately before resuming playback.
    void seek(const Chart& source, uint32_t sample) {
        chart = &source;
        index = source.lowerBound(sample);
    }

    // sample is elapsed song audio, independent of rendering and refresh rate.
    const Event* nextThrough(uint32_t sample) {
        if (index >= chart->count || chart->events[index].sample > sample)
            return nullptr;
        return &chart->events[index++];
    }
};

} // namespace ghx
