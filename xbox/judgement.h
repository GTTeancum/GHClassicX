#pragma once

#include "performance.h"

namespace ghx {

// Signed song samples include pre-roll and input calibration. A poll identifies
// one simulation input batch, independent of how often a buffer is presented.
struct InputTime {
    int64_t sample;
    uint32_t poll;
};

enum class Verdict : uint8_t { Strum, Hammer, Miss, Pass };
struct Decision {
    uint32_t index;
    int64_t sample;
    Verdict verdict;
    uint8_t multiplier;
    bool phraseWon;
};

struct ResultSink {
    void* context;
    void (*emit)(void*, const Decision&);
};

struct Streak {
    uint32_t current, best, hits, passed, misses, phrases;
    uint8_t multiplier() const {
        return current >= 30 ? 4 : uint8_t(1 + current / 10);
    }
};

class Guitar {
public:
    // faceOffMask is 1 or 2 in Face-Off and 3 when playing the whole lane.
    void start(const Chart& chart, Lane lane, Rules rules, Scoring scoring,
               uint8_t faceOffMask, ResultSink sink);
    void seek(uint32_t songSample);
    void fret(InputTime time, uint8_t mask);
    void pad(InputTime time, uint8_t mask, uint8_t pressed);
    void strum(InputTime time);
    void advance(InputTime time);
    void activate() { performance.activate(); }
    void whammy(uint8_t bar) { performance.whammy(bar); }
    const PerformanceState& state() const { return performance.state(); }
    bool settled() const {
        return next == lane.count && pending == none && !performance.holding();
    }
    const Streak& stats() const { return streak; }
    uint8_t frets() const { return held; }
    const Gem* sustain() const { return performance.heldGem(); }

private:
    static constexpr uint32_t none = 0xffffffffu;
    static constexpr int64_t before = -10000000000LL;
    Lane lane{};
    Rules rules{};
    ResultSink sink{};
    Streak streak{};
    Performance performance{};
    uint32_t first, next, lastHit, locked, pending, hammered;
    uint32_t hitPoll, swingPoll;
    int64_t lastMiss, lastSwing, expires;
    uint8_t held, seats, chord;
    bool strummed, inPhrase, lostPhrase, pendingAfterHammer;

    uint32_t eligible(uint32_t from) const;
    uint32_t closest(int64_t sample) const;
    void hit(uint32_t index, InputTime time, bool hammer);
    void miss(uint32_t index, int64_t sample, bool pass);
    bool phrase(uint32_t index, Verdict verdict);
    void report(uint32_t index, int64_t sample, Verdict verdict, uint8_t multiplier);
};

} // namespace ghx
