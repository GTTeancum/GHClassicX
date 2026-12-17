#include "notes.h"

namespace ghx {
namespace {
bool named(const Chart& chart, const Event& e, const char* name) {
    uint32_t size;
    const uint8_t* bytes = chart.payload(e, size);
    while (size && !bytes[size-1]) --size;
    for (uint32_t i = 0; i < size; ++i)
        if (!name[i] || bytes[i] != name[i]) return false;
    return !name[size];
}

int findPart(const Chart& chart, Part part) {
    for (uint32_t i = 0; i < chart.count; ++i) {
        const Event& e = chart.events[i];
        if (e.status != 0xff || e.meta != 3) continue;
        switch (part) {
        case Part::Guitar:
            if (named(chart, e, "PART GUITAR") || named(chart, e, "T1 GEMS")) return e.track;
            break;
        case Part::CoopGuitar:
            if (named(chart, e, "PART GUITAR COOP")) return e.track;
            break;
        case Part::Rhythm:
            if (named(chart, e, "PART RHYTHM")) return e.track;
            break;
        case Part::Bass:
            if (named(chart, e, "PART BASS")) return e.track;
            break;
        }
    }
    return -1;
}

// src/gameplay/engine/gh1/watcher.cpp: GH1 accepts a single fret changing
// from a chord containing it. GH2 requires disjoint fret sets.
bool hammer(const Gem& last, const Gem& current, uint16_t ppq, const Rules& rules) {
    if (current.frets & (current.frets - 1)) return false;
    const uint64_t gap = uint64_t(current.tick - last.tick) * 480;
    if (rules.engine == Engine::GH1) {
        const uint32_t threshold = rules.hopoThreshold == 170 ? 159 : rules.hopoThreshold;
        return current.frets != last.frets && gap <= uint64_t(threshold) * ppq;
    }
    return !(current.frets & last.frets) && gap < uint64_t(rules.hopoThreshold) * ppq;
}
}

LoadResult loadLane(const Chart& chart, Part part, Difficulty difficulty,
                    const Rules& rules, Gem* arena, uint32_t capacity, Lane& out) {
    out = {};
    const int track = findPart(chart, part);
    if (track < 0) return LoadResult::MissingPart;
    const int base = 60 + 12 * static_cast<int>(difficulty);
    Gem* held[5] = {};
    Gem* phraseLast = nullptr;
    bool inStar = false, skipNext = false;
    uint8_t seats = 0;
    uint32_t count = 0;
    for (uint32_t i = 0; i < chart.count;) {
        const Event& first = chart.events[i];
        uint8_t frets = 0;
        // Apply marker changes across the whole tick. A phrase starting
        // alongside a chord can be authored after the chord in MIDI order.
        do {
            const Event& e = chart.events[i++];
            const int type = e.status >> 4;
            if (e.track != track || (type != 8 && type != 9)) continue;
            const bool on = type == 9 && (e.value >> 8);
            const int note = int(e.value & 127) - base;
            if (note == 7) {
                if (!on) {
                    if (phraseLast) phraseLast->flags |= Gem::Last;
                    skipNext = rules.engine == Engine::GH1;
                }
                inStar = on;
                phraseLast = nullptr;
            } else if (note == 9 || note == 10) {
                const uint8_t bit = 1u << (note - 9);
                if (on) seats |= bit;
                else seats &= ~bit;
            } else if (note >= 0 && note < 5) {
                if (on) {
                    frets |= 1u << note;
                } else if (Gem* g = held[note]) {
                    // Chord duration follows its longest lane. Original
                    // per-lane ends remain available in the source stream.
                    const uint64_t length = uint64_t(e.tick - g->tick) * 480;
                    const uint32_t cutoff = rules.engine == Engine::GH1 ? 121 : 161;
                    if (length >= cutoff * chart.division) {
                        g->endSample = e.sample;
                        g->endTick = e.tick;
                    }
                    held[note] = nullptr;
                }
            }
        } while (i < chart.count && chart.events[i].tick == first.tick);
        if (!frets) continue;
        if (!arena || count == capacity) return LoadResult::Capacity;
        Gem& g = arena[count];
        g = {first.sample, first.tick, first.sample, first.tick, frets,
             static_cast<uint8_t>(seats ? seats : 3), 0};
        if (count && hammer(arena[count-1], g, chart.division, rules)) g.flags |= Gem::Hopo;
        if (inStar && !skipNext) {
            g.flags |= Gem::Star;
            if (!phraseLast) g.flags |= Gem::First;
            phraseLast = &g;
        }
        skipNext = false;
        for (int lane = 0; lane < 5; ++lane) {
            if (!(frets & (1u << lane))) continue;
            if (held[lane]) return LoadResult::InvalidNotes;
            held[lane] = &g;
        }
        ++count;
    }
    for (Gem* g : held)
        if (g) return LoadResult::InvalidNotes;
    if (!count) return LoadResult::Empty;
    if (phraseLast) phraseLast->flags |= Gem::Last;
    uint32_t through = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (arena[i].endSample > through) through = arena[i].endSample;
        arena[i].through = through;
    }
    out = {arena, count};
    return LoadResult::Ready;
}

uint32_t Lane::lowerBound(uint32_t sample) const {
    uint32_t first = 0, end = count;
    while (first < end) {
        const uint32_t mid = first + (end - first) / 2;
        if (gems[mid].sample < sample) first = mid + 1;
        else end = mid;
    }
    return first;
}

uint32_t Lane::firstVisible(uint32_t sample) const {
    uint32_t first = 0, end = count;
    while (first < end) {
        const uint32_t mid = first + (end - first) / 2;
        if (gems[mid].through < sample) first = mid + 1;
        else end = mid;
    }
    return first;
}
} // namespace ghx
