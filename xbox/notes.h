#pragma once

#include "chart.h"

namespace ghx {

enum class Engine : uint8_t { GH1, GH2 };
enum class Part : uint8_t { Guitar, CoopGuitar, Rhythm, Bass };
enum class Difficulty : uint8_t { Easy, Medium, Hard, Expert };

struct Rules {
    Engine engine;
    uint32_t hopoThreshold = 170; // in 480 PPQ units
    bool strumLimit = false;
    bool overlap = true;
};

struct Gem {
    uint32_t sample, tick, endSample, endTick;
    uint8_t frets, seats, flags;
    uint32_t through = 0; // maximum tail endpoint up to and including this chord
    enum : uint8_t { Hopo = 1, Star = 2, First = 4, Last = 8 };
};
static_assert(sizeof(Gem) == 24);

struct Lane {
    const Gem* gems;
    uint32_t count;
    uint32_t lowerBound(uint32_t sample) const;
    uint32_t firstVisible(uint32_t sample) const;
};

enum class LoadResult { Ready, MissingPart, Empty, Capacity, InvalidNotes };

// Materialize only the selected difficulty at song load. Seats sharing a
// part, difficulty and engine may reuse a single immutable Lane.
LoadResult loadLane(const Chart& chart, Part part, Difficulty difficulty,
                    const Rules& rules, Gem* arena, uint32_t capacity, Lane& out);

} // namespace ghx
