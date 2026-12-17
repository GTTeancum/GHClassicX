#include "song.h"

namespace ghx {
namespace {
bool valid(PlaybackRate speed) {
    return speed.numerator && speed.denominator;
}
}

bool Song::begin(const Chart& source, const Seat* players, uint8_t count,
                 uint64_t consumed, PlaybackRate speed) {
    if (!players || !count || count > 2 || !valid(speed) || !source.count || !source.division)
        return false;
    for (uint8_t i = 0; i < count; ++i) {
        const Seat& p = players[i];
        if (!p.lane.count || !p.lane.gems || !p.faceOffMask || p.faceOffMask > 3 ||
            !p.scoring.valid())
            return false;
    }
    seats = count;
    for (uint8_t i = 0; i < count; ++i) {
        const Seat& p = players[i];
        guitars[i].start(source, p.lane, p.rules, p.scoring, p.faceOffMask, p.sink);
        totals[i] = totalsFor(p.lane, p.faceOffMask, source.division, p.scoring);
        engines[i] = p.rules.engine;
        sync[i] = p.syncSamples;
    }
    rate = speed;
    jumped = false;
    paused = false;
    cues.seek(source, 0);
    sourceQ32 = remainder = poll = 0;
    lastDevice = consumed;
    ++generation;
    return true;
}

void Song::step(uint64_t consumed) {
    const uint64_t elapsed = consumed - lastDevice;
    lastDevice = consumed;
    if (paused || !elapsed) return;
    // Saturate instead of wrapping a damaged device cursor back to the intro.
    if (elapsed > UINT32_MAX) {
        sourceQ32 = UINT64_MAX;
        return;
    }
    if (rate.numerator == rate.denominator) {
        const uint64_t delta = elapsed << 32;
        sourceQ32 = delta > UINT64_MAX - sourceQ32 ? UINT64_MAX : sourceQ32 + delta;
        return;
    }
    const uint64_t scaled = elapsed * rate.numerator;
    const uint64_t whole = scaled / rate.denominator;
    const uint64_t fraction = ((scaled % rate.denominator) << 32) + remainder;
    remainder = uint32_t(fraction % rate.denominator);
    const uint64_t delta = (whole << 32) + fraction / rate.denominator;
    if (whole > UINT32_MAX || delta > UINT64_MAX - sourceQ32) sourceQ32 = UINT64_MAX;
    else sourceQ32 += delta;
}

bool Song::transport(uint64_t consumed, PlaybackRate speed, bool pause) {
    if (!seats || consumed < lastDevice || !valid(speed)) return false;
    step(consumed);
    if (!paused)
        for (uint8_t i = 0; i < seats; ++i) guitars[i].advance(now(i));
    if (paused != pause) ++generation;
    paused = pause;
    if (speed.denominator != rate.denominator) remainder = 0;
    rate = speed;
    return true;
}

void Song::seek(uint64_t consumed, uint32_t sample) {
    if (!seats) return;
    jumped = true;
    ++generation;
    sourceQ32 = uint64_t(sample) << 32;
    remainder = 0;
    lastDevice = consumed;
    cues.seek(*cues.chart, sample);
    for (uint8_t i = 0; i < seats; ++i) guitars[i].seek(sample);
}

bool Song::result(uint8_t seat, SongResult& out) const {
    if (seat >= seats || jumped || !totals[seat].notes || !guitars[seat].settled()) return false;
    const ChartTotals& total = totals[seat];
    const Streak& run = guitars[seat].stats();
    if (run.hits + run.passed < total.notes) return false;
    const uint32_t score = guitars[seat].state().score();
    out = {score, total.baseScore, total.notes, run.hits, run.passed, run.misses, run.best,
           run.phrases, total.stars(engines[seat], score),
           run.hits == total.notes && !run.passed && run.best == run.hits};
    return true;
}

bool Song::update(uint64_t consumed, const Control* controls, uint32_t count) {
    if (!seats || consumed < lastDevice || (count && !controls)) return false;
    // Reject malformed batches before any externally observable decisions.
    uint64_t previous = lastDevice;
    for (uint32_t i = 0; i < count; ++i) {
        const Control& c = controls[i];
        if (c.epoch != generation || paused) continue;
        if (c.seat >= seats || c.consumed < previous || c.consumed > consumed) return false;
        previous = c.consumed;
    }
    ++poll;
    if (!paused) {
        for (uint32_t i = 0; i < count; ++i) {
            const Control& c = controls[i];
            if (c.epoch != generation) continue;
            step(c.consumed);
            Guitar& player = guitars[c.seat];
            const InputTime at = now(c.seat);
            player.advance(at);
            player.whammy(c.whammy);
            if (c.activate) player.activate();
            if (c.joypad) {
                player.pad(at, c.frets, c.fretPresses);
            } else {
                player.fret(at, c.frets);
                if (c.swing) player.strum(at);
            }
        }
    }
    step(consumed);
    if (!paused)
        for (uint8_t i = 0; i < seats; ++i) guitars[i].advance(now(i));
    return true;
}
} // namespace ghx
