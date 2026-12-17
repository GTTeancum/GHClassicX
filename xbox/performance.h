#pragma once

#include "notes.h"

namespace ghx {

// Values from the selected scoring and star power configuration. Meter
// amounts are fractions of one full bar. Tail points are per quarter note.
struct Scoring {
    uint16_t headPoints, tailPoints;
    float phraseGain, activation, fullMeasures;
    uint16_t releaseMs = 0;
    bool muteOnMiss = true, hearAtStart = false, holdWhammy = false;

    bool valid() const {
        return headPoints && tailPoints && phraseGain > 0 && phraseGain <= 1 &&
               activation > 0 && activation <= 1 && fullMeasures > 0 &&
               fullMeasures <= 65535 && releaseMs <= 500;
    }
};

struct PerformanceState {
    uint32_t heads, tails, releases, completed;
    double energy;
    bool active, audible;
    uint8_t bend;
    uint32_t score() const { return heads + tails; }
};

struct ChartTotals {
    uint32_t notes, baseScore;
    // Rating for a completed performance. GH1 scoring.cpp uses 3.0 for the
    // fifth star and GH2 uses 2.8. Compare ratios without floating error.
    uint8_t stars(Engine engine, uint32_t points) const;
};

ChartTotals totalsFor(Lane lane, uint8_t seats, uint16_t division, const Scoring& rules);

// One forward-only cursor per calibrated input timeline. Consume tempo and
// meter changes from track zero independently of the stage and lyric cursor.
class Performance {
public:
    void bind(const Chart& chart, Scoring config);
    void reset(uint32_t sample);
    void advance(int64_t sample, uint8_t multiplier);
    void hit(const Gem& gem, uint8_t multiplier, bool won);
    void miss();
    void changeFrets(uint8_t mask);
    void whammy(uint8_t bar);
    void activate();
    const PerformanceState& state() const { return result; }
    bool holding() const { return sustain != nullptr; }
    const Gem* heldGem() const { return sustain; }

private:
    const Chart* chart = nullptr;
    Scoring rules{};
    PerformanceState result{};
    const Gem* sustain = nullptr;
    uint32_t cursor, position, anchorSample, anchorTick, paid;
    double tick, ticksPerSample, ticksPerMeasure, measure, meterStart, expires;
    uint8_t barPosition;
    bool armed;
    void endHold(bool completed);
    void advanceTicks(double target, uint8_t multiplier);
    void payThrough(double target, uint8_t multiplier);
};

} // namespace ghx
