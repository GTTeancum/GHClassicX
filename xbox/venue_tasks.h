#pragma once

#include <stdint.h>

namespace ghx::track {
struct LightRules {
    uint32_t events[4]; // music start, verse, chorus, solo
    float okay, great;
    uint32_t players;
};
static_assert(sizeof(LightRules) == 28);

// src/gh1/scripts.dta coalesces section and excitement changes until the
// next multiple of four beats. Pre-music changes only set the baseline.
struct LightState {
    unsigned level = 1, section = 0, litLevel = 1, litSection = 0;
    bool music = false;
    double due = 0;
    constexpr void changed(double frame) {
        if (music && !due) due = (uint64_t(frame / 1920.) + 1) * 1920.;
    }
    constexpr void crowd(const LightRules& rules, float value, double frame) {
        unsigned next = value < rules.okay ? 0 : value < rules.great ? 1 : 2;
        if (next == level) return;
        level = next;
        changed(frame);
    }
    constexpr bool event(const LightRules& rules, unsigned id, double frame) {
        if (id == rules.events[0] && !music) {
            music = true;
            litLevel = level;
            litSection = section;
            return true;
        }
        for (unsigned i = 0; i < 3; ++i)
            if (id == rules.events[i+1] && section != i) {
                section = i;
                changed(frame);
            }
        return false;
    }
    constexpr unsigned commit(const LightRules& rules) {
        due = 0;
        if (litLevel == level && litSection == section) return 0;
        litLevel = level;
        litSection = section;
        if (rules.players == 2 || level == 2) return 14 + section;
        return level == 0 ? 10 : 11 + section;
    }
};
struct HitRoute {
    uint32_t fret;
    float delay;
    uint32_t period, phase;
};

// A chain holds only its next action. Route order is fixed during installation.
struct PendingHit {
    double start;
    uint32_t serial;
    uint16_t occurrence, route;
};
static_assert(sizeof(HitRoute) == 16 && sizeof(PendingHit) == 16);

class HitQueue {
    const HitRoute* routes = nullptr;
    PendingHit* heap = nullptr;
    unsigned first[18]{}, occurrences[17]{};
    unsigned capacity = 0, count = 0, serial = 0;

    constexpr double due(PendingHit h) const {
        return h.start + routes[h.route].delay;
    }
    constexpr bool before(PendingHit a, PendingHit b) const {
        return due(a) < due(b) || (due(a) == due(b) && a.serial < b.serial);
    }
    constexpr bool insert(PendingHit h, unsigned end) {
        while (h.route < end) {
            const auto& r = routes[h.route];
            if (h.occurrence % r.period == r.phase) break;
            ++h.route;
        }
        if (h.route == end) return true;
        if (count == capacity) return false;
        unsigned at = count++;
        while (at) {
            unsigned parent = (at - 1) / 2;
            if (!before(h, heap[parent])) break;
            heap[at] = heap[parent];
            at = parent;
        }
        heap[at] = h;
        return true;
    }
public:
    constexpr void clear() {
        count = serial = 0;
        for (auto& n : occurrences) n = 0;
    }
    constexpr bool bind(const HitRoute* table, unsigned length, PendingHit* storage, unsigned limit) {
        if (length > UINT16_MAX || limit > UINT16_MAX) return false;
        routes = table;
        heap = storage;
        capacity = limit;
        clear();
        unsigned i = 0;
        for (unsigned fret = 0; fret < 17; ++fret) {
            first[fret] = i;
            while (i < length && table[i].fret == fret) {
                const auto& r = table[i];
                if (!__builtin_isfinite(r.delay) || r.delay < 0 || r.phase >= r.period ||
                    (i > first[fret] && table[i-1].delay > r.delay)) return false;
                ++i;
            }
        }
        first[17] = i;
        return i == length;
    }
    constexpr bool schedule(unsigned fret, double frame) {
        if (fret >= 17 || occurrences[fret] > UINT16_MAX) return false;
        return insert({frame, serial++, uint16_t(occurrences[fret]++), uint16_t(first[fret])},
                      first[fret+1]);
    }
    constexpr bool empty() const { return !count; }
    constexpr double next() const { return due(heap[0]); }
    constexpr unsigned pop() {
        const auto h = heap[0];
        const auto last = heap[--count];
        unsigned at = 0;
        while (2*at + 1 < count) {
            unsigned child = 2*at + 1;
            if (child+1 < count && before(heap[child+1], heap[child])) ++child;
            if (!before(heap[child], last)) break;
            heap[at] = heap[child];
            at = child;
        }
        if (count) heap[at] = last;
        // The pop just freed the slot required by the next action.
        insert({h.start, h.serial, h.occurrence, uint16_t(h.route+1)}, first[routes[h.route].fret+1]);
        return h.route;
    }
};
} // namespace ghx::track
