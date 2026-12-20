#pragma once

#include <stdint.h>

namespace ghx::track {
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
    unsigned first[11]{}, occurrences[10]{};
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
        for (unsigned fret = 0; fret < 10; ++fret) {
            first[fret] = i;
            while (i < length && table[i].fret == fret) {
                const auto& r = table[i];
                if (!__builtin_isfinite(r.delay) || r.delay < 0 || r.phase >= r.period ||
                    (i > first[fret] && table[i-1].delay > r.delay)) return false;
                ++i;
            }
        }
        first[10] = i;
        return i == length;
    }
    constexpr bool schedule(unsigned fret, double frame) {
        if (fret >= 10 || occurrences[fret] > UINT16_MAX) return false;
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
