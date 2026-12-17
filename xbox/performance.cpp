#include "performance.h"

namespace ghx {
namespace {
uint32_t fretCount(uint8_t frets) {
    uint32_t count = 0;
    while (frets) {
        frets &= frets - 1;
        ++count;
    }
    return count;
}

uint32_t tailValue(double ticks, uint8_t frets, uint16_t division, const Scoring& rules) {
    return uint32_t(ticks * rules.tailPoints * fretCount(frets) / division + 0.5);
}
}

ChartTotals totalsFor(Lane lane, uint8_t seats, uint16_t division, const Scoring& rules) {
    ChartTotals totals{};
    for (uint32_t i = 0; i < lane.count; ++i) {
        const Gem& gem = lane.gems[i];
        if (!(gem.seats & seats)) continue;
        ++totals.notes;
        totals.baseScore += rules.headPoints * fretCount(gem.frets);
        totals.baseScore += tailValue(gem.endTick - gem.tick, gem.frets, division, rules);
    }
    return totals;
}

uint8_t ChartTotals::stars(Engine engine, uint32_t points) const {
    if (!baseScore) return 0;
    const uint64_t base = baseScore;
    if (uint64_t(points) * 10 >= base * (engine == Engine::GH1 ? 30 : 28)) return 5;
    return points >= base * 2 ? 4 : 3;
}

void Performance::bind(const Chart& source, Scoring config) {
    chart = &source;
    rules = config;
}

void Performance::reset(uint32_t sample) {
    result = {};
    result.audible = rules.hearAtStart;
    sustain = nullptr;
    cursor = position = anchorSample = anchorTick = paid = 0;
    tick = measure = meterStart = expires = 0;
    ticksPerSample = chart->division / 24000.0;
    ticksPerMeasure = 4.0 * chart->division;
    armed = true;
    barPosition = 0;
    advance(sample, 1);
}

void Performance::advance(int64_t sample, uint8_t multiplier) {
    if (sample < position || (sample == position && cursor)) return;
    position = sample > UINT32_MAX ? UINT32_MAX : uint32_t(sample);
    while (cursor < chart->count && chart->events[cursor].sample <= position) {
        const Event& e = chart->events[cursor++];
        if (e.track || e.status != 0xff || (e.meta != 0x51 && e.meta != 0x58)) continue;
        uint32_t length;
        const auto* data = chart->payload(e, length);
        advanceTicks(e.tick, multiplier);
        if (e.meta == 0x51 && length >= 3) {
            const uint32_t us = (data[0] << 16) | (data[1] << 8) | data[2];
            if (us) {
                anchorSample = e.sample;
                anchorTick = e.tick;
                ticksPerSample = chart->division * 1000000.0 / (48000.0 * us);
            }
        } else if (e.meta == 0x58 && length >= 2 && data[0] && data[1] < 16) {
            measure += (tick - meterStart) / ticksPerMeasure;
            meterStart = tick;
            ticksPerMeasure = 4.0 * chart->division * data[0] / (1u << data[1]);
        }
    }
    double target = anchorTick + (position - anchorSample) * ticksPerSample;
    // Preserve the exact authored endpoint even when the nearest sample
    // falls fractionally before its MIDI tick.
    if (sustain && position >= sustain->endSample && target < sustain->endTick)
        target = sustain->endTick;
    advanceTicks(target, multiplier);
    if (sustain && position >= sustain->endSample) endHold(true);
}

void Performance::advanceTicks(double target, uint8_t multiplier) {
    if (target <= tick) return;
    // Reference the time signature boundary instead of summing per-frame
    // drain. At an exact measure boundary expiry is independent of poll rate.
    const double through = measure + (target - meterStart) / ticksPerMeasure;
    if (result.active) {
        if (expires <= through) {
            // Split the tail at the meter boundary, even if the input
            // poll covers both a powered and an unpowered interval.
            payThrough(meterStart + (expires - measure) * ticksPerMeasure,
                       uint8_t(multiplier * 2));
            result.active = false;
            result.energy = 0;
        } else {
            result.energy = (expires - through) / rules.fullMeasures;
        }
    }
    payThrough(target, uint8_t(multiplier * (result.active ? 2 : 1)));
    tick = target;
}

void Performance::payThrough(double target, uint8_t multiplier) {
    if (!sustain || target <= sustain->tick) return;
    if (target > sustain->endTick) target = sustain->endTick;
    // Accumulate from the original tick, never round per update.
    const double elapsed = target - sustain->tick;
    const uint32_t earned = tailValue(elapsed, sustain->frets, chart->division, rules);
    if (earned > paid) {
        result.tails += (earned - paid) * multiplier;
        paid = earned;
    }
}

void Performance::hit(const Gem& gem, uint8_t multiplier, bool won) {
    if (sustain) endHold(false);
    result.heads += rules.headPoints * fretCount(gem.frets) * multiplier;
    result.audible = true;
    if (won) {
        result.energy += rules.phraseGain;
        if (result.energy > 1) result.energy = 1;
        if (result.active)
            expires = measure + (tick - meterStart) / ticksPerMeasure + result.energy * rules.fullMeasures;
    }
    if (gem.endTick > gem.tick) {
        sustain = &gem;
        paid = 0;
        whammy(barPosition);
        payThrough(tick, multiplier);
        if (position >= gem.endSample) endHold(true);
    }
}

void Performance::endHold(bool completed) {
    if (completed) ++result.completed;
    else {
        ++result.releases;
        if (rules.muteOnMiss && sustain->endSample > position &&
            sustain->endSample - position > uint32_t(rules.releaseMs) * 48)
            result.audible = false;
    }
    sustain = nullptr;
    result.bend = 0;
    armed = !barPosition;
}

void Performance::miss() {
    if (sustain) endHold(false);
    if (rules.muteOnMiss) result.audible = false;
}

void Performance::changeFrets(uint8_t mask) {
    if (sustain && (mask & sustain->frets) != sustain->frets) endHold(false);
}

void Performance::whammy(uint8_t bar) {
    barPosition = bar;
    if (!bar) armed = true;
    result.bend = sustain && (armed || rules.holdWhammy) ? bar : 0;
}

void Performance::activate() {
    if (result.active || result.energy < rules.activation) return;
    result.active = true;
    expires = measure + (tick - meterStart) / ticksPerMeasure + result.energy * rules.fullMeasures;
}
} // namespace ghx
