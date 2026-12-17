#include "judgement.h"

namespace ghx {
namespace {
constexpr int64_t ms = 48;
constexpr int64_t slop = 100 * ms, grace = 60 * ms;

bool matches(uint8_t held, uint8_t frets) {
    // A single fret allows lower anchors. Chords require the exact set.
    if (frets & (frets - 1)) return held == frets;
    return (held & frets) && held < 2 * frets;
}
}

void Guitar::start(const Chart& chart, Lane source, Rules config, Scoring scoring,
                   uint8_t faceOffMask, ResultSink target) {
    performance.bind(chart, scoring);
    lane = source;
    rules = config;
    seats = faceOffMask;
    sink = target;
    seek(0);
}

void Guitar::seek(uint32_t songSample) {
    first = next = eligible(lane.lowerBound(songSample));
    lastHit = locked = pending = hammered = none;
    hitPoll = swingPoll = none;
    lastMiss = lastSwing = expires = before;
    held = chord = 0;
    strummed = inPhrase = lostPhrase = pendingAfterHammer = false;
    performance.reset(songSample);
    streak = {};
}

uint32_t Guitar::eligible(uint32_t from) const {
    while (from < lane.count && !(lane.gems[from].seats & seats)) ++from;
    return from;
}

uint32_t Guitar::closest(int64_t sample) const {
    if (first == lane.count) return none;
    uint32_t upper = sample <= 0 ? 0 :
        sample > UINT32_MAX ? lane.count : lane.lowerBound(uint32_t(sample));
    if (upper < first) upper = first;
    uint32_t after = eligible(upper);
    while (upper > first) {
        const uint32_t prior = --upper;
        if (!(lane.gems[prior].seats & seats)) continue;
        if (after == lane.count ||
            sample - lane.gems[prior].sample <= int64_t(lane.gems[after].sample) - sample)
            return prior;
        break;
    }
    return after;
}

bool Guitar::phrase(uint32_t index, Verdict verdict) {
    if (index >= lane.count) return false;
    const Gem& gem = lane.gems[index];
    if (!(gem.flags & Gem::Star)) return false;
    const bool gh1 = rules.engine == Engine::GH1;
    const bool start = gem.flags & Gem::First;
    const bool hitNote = verdict == Verdict::Strum || verdict == Verdict::Hammer;
    // GH2 forgives a bad strum before the first gem. GH1 keeps that loss
    // when the player subsequently hits the first gem.
    if (!gh1 && start && verdict == Verdict::Miss) return false;
    if (!inPhrase && (start || gh1)) {
        inPhrase = true;
        lostPhrase = false;
    }
    if (performance.state().active && !rules.overlap) {
        if (gh1) inPhrase = false;
        else lostPhrase = true;
    } else if (!hitNote) {
        lostPhrase = true;
    }
    if (!(gem.flags & Gem::Last) || verdict == Verdict::Miss) return false;
    const bool won = inPhrase && !lostPhrase && hitNote;
    inPhrase = false;
    return won;
}

void Guitar::report(uint32_t index, int64_t sample, Verdict verdict, uint8_t multiplier) {
    const bool won = phrase(index, verdict);
    if (won) ++streak.phrases;
    if (verdict == Verdict::Strum || verdict == Verdict::Hammer)
        performance.hit(lane.gems[index], multiplier, won);
    else
        performance.miss();
    if (sink.emit) sink.emit(sink.context, {index, sample, verdict, multiplier, won});
}

void Guitar::hit(uint32_t index, InputTime time, bool hammer) {
    pending = none;
    if (index >= next) {
        while (next < index) {
            miss(next, time.sample, true);
            next = eligible(next + 1);
        }
        next = eligible(index + 1);
    }
    lastHit = index;
    hitPoll = time.poll;
    hammered = hammer ? index : none;
    const uint8_t previous = streak.multiplier();
    ++streak.hits;
    ++streak.current;
    if (streak.current > streak.best) streak.best = streak.current;
    const uint8_t base = rules.engine == Engine::GH1 ? previous : streak.multiplier();
    report(index, time.sample, hammer ? Verdict::Hammer : Verdict::Strum,
           uint8_t(base * (performance.state().active ? 2 : 1)));
}

void Guitar::miss(uint32_t index, int64_t sample, bool pass) {
    if (pass) ++streak.passed;
    else {
        if (rules.engine == Engine::GH2 && sample - lastMiss < 50 * ms) return;
        lastMiss = sample;
        ++streak.misses;
    }
    streak.current = 0;
    report(index, sample, pass ? Verdict::Pass : Verdict::Miss, 0);
}

void Guitar::advance(InputTime time) {
    // Resolve crossed deadlines in song order. Score holds up to each
    // boundary before changing the multiplier or losing a phrase.
    while (true) {
        int64_t deadline = INT64_MAX;
        if (next < lane.count && !(rules.engine == Engine::GH2 && pending == next)) {
            const Gem& gem = lane.gems[next];
            const bool extra = rules.engine == Engine::GH2 && (gem.flags & Gem::Hopo);
            deadline = gem.sample + slop + (extra ? grace : 0);
        }
        if (pending != none && expires <= deadline && time.sample > expires) {
            performance.advance(expires, streak.multiplier());
            const uint32_t index = pending;
            pending = none;
            if (!pendingAfterHammer || rules.engine == Engine::GH1)
                miss(index, expires, false);
        } else if (time.sample > deadline) {
            performance.advance(deadline, streak.multiplier());
            miss(next, deadline, true);
            next = eligible(next + 1);
        } else break;
    }
    performance.advance(time.sample, streak.multiplier());
}

void Guitar::strum(InputTime time) {
    advance(time);
    strummed = true; // GH1 counts this even when the strum limiter drops it.
    if (lastSwing != before && (time.poll == swingPoll ||
        (rules.strumLimit && time.sample - lastSwing <= 52 * ms))) return;
    swingPoll = time.poll;
    lastSwing = time.sample;
    if (pending != none) {
        miss(pending, time.sample, false);
        pending = none;
    }
    uint32_t index = closest(time.sample);
    if (index == none) return;
    if (index < next) {
        if (hammered == index && time.sample <= lane.gems[index].sample + slop) {
            hammered = none;
            return;
        }
        if (rules.engine == Engine::GH1 || next == lane.count) {
            miss(next < lane.count ? next : none, time.sample, false);
            return;
        }
        index = next;
    }
    const Gem& gem = lane.gems[index];
    const int64_t delta = time.sample - gem.sample;
    if (delta < -slop || delta > slop) miss(index, time.sample, false);
    else if (matches(held, gem.frets)) hit(index, time, false);
    else if (held && !(gem.frets & (gem.frets - 1))) miss(index, time.sample, false);
    else {
        pending = index;
        expires = time.sample + grace;
        pendingAfterHammer = hammered != none;
    }
}

// Gamepad fret-downs supply their own swings. They are not guitar strums
// and never consume the optional 52 ms strum limiter. See gh1/watcher.cpp.
void Guitar::pad(InputTime time, uint8_t mask, uint8_t pressed) {
    advance(time);
    held = mask & 31;
    performance.changeFrets(held);
    pressed &= held;
    if (!pressed || first == lane.count) return;
    if (hitPoll == time.poll && lastHit != none) {
        const uint8_t prior = lane.gems[lastHit].frets;
        if (prior & (prior - 1)) return;
    }

    const bool gh1 = rules.engine == Engine::GH1;
    uint32_t index = pending;
    if (index == none) {
        index = closest(time.sample);
        if (index < next) {
            if (gh1 || next == lane.count) {
                miss(next < lane.count ? next : none, time.sample, false);
                return;
            }
            index = next;
        }
        if (index >= lane.count) return;
        const int64_t delta = time.sample - lane.gems[index].sample;
        if (delta < -slop || delta > slop) {
            miss(index, time.sample, false);
            return;
        }
        chord = 0;
    }

    const uint8_t required = lane.gems[index].frets;
    // GH1 permits holding one chord fret and pressing its partner again.
    // GH2 collects down edges within the chord window, even across releases.
    chord = gh1 ? held : uint8_t(chord | pressed);
    if (gh1 ? matches(chord, required) : chord == required) {
        hit(index, time, false);
    } else if (!(required & (required - 1)) || (!gh1 && (chord & ~required))) {
        pending = none;
        miss(index, time.sample, false);
    } else if (pending == none) {
        pending = index;
        expires = time.sample + grace;
        pendingAfterHammer = false;
    }
}

void Guitar::fret(InputTime time, uint8_t mask) {
    advance(time);
    mask &= 31;
    if (mask == held) return;
    const bool press = (mask & ~held) != 0;
    held = mask;
    performance.changeFrets(held);
    if (!held) strummed = false;
    if (pending != none && matches(held, lane.gems[pending].frets)) {
        hit(pending, time, false);
        return;
    }
    const bool gh1 = rules.engine == Engine::GH1;
    if (next == lane.count || (gh1 ? !strummed : hitPoll == time.poll)) return;
    uint32_t index = closest(time.sample);
    if (index < next && !gh1) index = next;
    if (index < next || index >= lane.count || index == locked || index == 0 ||
        lastHit != index - 1) return;
    const Gem& gem = lane.gems[index];
    const int64_t delta = time.sample - gem.sample;
    if (!(gem.flags & Gem::Hopo) || delta < (gh1 ? grace - slop : -slop) ||
        delta > slop + grace) return;
    if (matches(held, gem.frets)) hit(index, time, true);
    else if (gh1 || press) locked = index;
}
} // namespace ghx
