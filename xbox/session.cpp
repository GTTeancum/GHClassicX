#include "session.h"
#include <string.h>

namespace ghx {

void Session::receive(void* context, const Decision& decision) {
    const auto& listener = *static_cast<const Listener*>(context);
    listener.session->judge(listener.seat, decision);
}

void Session::judge(uint8_t seat, const Decision& decision) {
    const Setup& setup = set->config();
    if (decision.verdict == Verdict::Strum || decision.verdict == Verdict::Hammer) {
        const unsigned i = decision.index;
        set->hits[seat][i >> 3] |= uint8_t(1u << (i & 7));
        const auto frets = set->seats()[seat].lane.gems[i].frets;
        const int64_t time = decision.sample - setup.player[seat].syncSamples;
        for (unsigned j = 0; j < 5; ++j)
            if (frets & (1u << j)) strikes[seat][j] = time < 0 ? 0 : uint32_t(time);
        // A late fret can resolve a pending strum. Apply its effect when
        // judgement succeeds, without rewinding the cue cursor.
        if (stage.hit && playback.position() < until) {
            dispatchChart();
            stage.hit(stage.context, {playback.position(), seat, uint8_t(frets)});
        }
    }
    if (setup.hasMeter() && !meter.failed) {
        const auto& rules = setup.crowd;
        const auto& delta = rules.player[seat];
        switch (decision.verdict) {
        case Verdict::Hammer:
        case Verdict::Strum:
            meter.value += playback.performance(seat).active ? delta.poweredHit : delta.hit;
            break;
        case Verdict::Miss: meter.value += delta.miss; break;
        case Verdict::Pass: meter.value += delta.pass; break;
        }
        if (meter.value > rules.maximum) meter.value = rules.maximum;
        if (meter.value < rules.minimum) meter.value = rules.minimum;
        if (stage.crowd && playback.position() < until) {
            dispatchChart();
            stage.crowd(stage.context, playback.position(), meter.value);
        }
        if (meter.value < rules.lose) {
            meter.failed = true;
            const int64_t at = decision.sample - setup.player[seat].syncSamples;
            meter.failedAt = at < 0 ? 0 : uint32_t(at);
        }
    }
    const auto& sink = setup.player[seat].sink;
    if (sink.emit) sink.emit(sink.context, decision);
}

bool Session::connected() const {
    if (!set) return false;
    const Setup& setup = set->config();
    for (uint8_t i = 0; i < setup.count(); ++i)
        if (!pads.port(setup.player[i].port).connected) return false;
    return true;
}

bool Session::begin(const Set& loaded, Career* active) {
    if (!loaded.used()) return false;
    const Setup& setup = loaded.config();
    if (!bests.fits(setup)) return false;
    const PlayerSetup& lead = setup.player[0];
    if (setup.mode == Mode::Career &&
        (!active || !active->allows(setup.songId, lead.rules.engine, lead.difficulty)))
        return false;
    stop();
    career = setup.mode == Mode::Career ? active : nullptr;
    set = &loaded;
    from = 0;
    until = set->end();
    rate = set->config().rate;
    return restart();
}

void Session::finish(Phase target) {
    if (running) audio.stop();
    running = false;
    state = target;
    pads.enterMenu();
}

bool Session::fail(Phase error) {
    finish(error);
    return false;
}

void Session::stop() {
    if (!set) return;
    finish(Phase::Idle);
    pads.unassign(0);
    pads.unassign(1);
    set = nullptr;
    career = nullptr;
    earned = {};
    playback = {};
}

bool Session::restart() {
    if (!set) return false;
    earned = {};
    if (running) finish(Phase::Idle);
    memset(strikes, 0xff, sizeof(strikes));
    for (unsigned i = 0; i < set->config().count(); ++i)
        memset(set->hits[i], 0, (set->seats()[i].lane.count + 7) / 8);
    pads.poll();
    if (!connected()) return fail(Phase::ControllerLost);
    const Setup& setup = set->config();
    pads.unassign(0);
    pads.unassign(1);
    for (uint8_t i = 0; i < setup.count(); ++i) {
        const auto& p = setup.player[i];
        if (!pads.assign(i, p.port, p.layout)) return fail(Phase::ControllerLost);
    }
    // Prepare both watchers and restore stage state before starting audio.
    Seat players[2]{};
    meter = {setup.crowd.initial, false, 0};
    for (uint8_t i = 0; i < setup.count(); ++i) {
        players[i] = set->seats()[i];
        listeners[i] = {this, i};
        players[i].sink = {&listeners[i], receive};
        // Keep the original gem indices for the highway and hit callbacks.
        // A fret press just before the next section cannot hit its first gem.
        if (until < set->end())
            players[i].lane.count = players[i].lane.lowerBound(until);
    }
    if (!playback.begin(set->chart(), players, setup.count(), 0, rate))
        return fail(Phase::ChartError);
    if (stage.reset) stage.reset(stage.context, set->chart());
    if (setup.hasMeter() && stage.crowd) stage.crowd(stage.context, 0, meter.value);
    if (from) {
        playback.seek(0, from);
        if (stage.event) {
            const Chart& chart = set->chart();
            const uint32_t limit = chart.lowerBound(from);
            for (uint32_t i = 0; i < limit; ++i)
                stage.event(stage.context, chart, chart.events[i], true);
        }
    }
    uint64_t consumed;
    applyMix();
    if (!audio.start(from, until, rate, consumed)) {
        audio.stop();
        return fail(Phase::AudioError);
    }
    running = true;
    playback.anchor(consumed);
    state = Phase::Playing;
    return dispatch();
}

bool Session::practice(uint32_t first, uint32_t last, PlaybackRate speed) {
    if (!set || set->config().mode != Mode::Practice || first > last ||
        !speed.numerator || !speed.denominator || last >= set->sectionCount()) return false;
    const Section* next = set->section(last + 1);
    const uint32_t start = set->section(first)->sample;
    const uint32_t end = next ? next->sample : set->end();
    if (start >= end) return false;
    const Lane& lane = set->seats()[0].lane;
    if (lane.lowerBound(start) == lane.lowerBound(end)) return false;
    from = start;
    until = end;
    rate = speed;
    return restart();
}

void Session::dispatchChart() {
    while (const Event* e = playback.nextCue()) {
        if (e->sample > until || (e->sample == until && until < set->end())) break;
        if (stage.event) stage.event(stage.context, set->chart(), *e, false);
    }
}

bool Session::dispatch() {
    dispatchChart();
    const uint32_t at = playback.position() < until ? playback.position() : until;
    if (stage.advance && !stage.advance(stage.context, at)) return fail(Phase::StageError);
    return true;
}

void Session::applyMix() {
    for (uint8_t i = 0; i < playback.playerCount(); ++i) {
        const auto& p = playback.performance(i);
        audio.mix(i, p.audible, p.bend, p.active);
    }
}

bool Session::resume() {
    if (!set || (state != Phase::Paused && state != Phase::ControllerLost)) return false;
    if (!running) return restart();
    pads.poll();
    if (!connected()) {
        state = Phase::ControllerLost;
        return false;
    }
    uint64_t consumed;
    if (!audio.resume(consumed) || !playback.transport(consumed, rate, false))
        return fail(Phase::AudioError);
    state = Phase::Playing;
    return true;
}

Phase Session::update() {
    if (!set) return state;
    pads.poll();
    if (state == Phase::Paused && !connected()) state = Phase::ControllerLost;
    if (state != Phase::Playing) return state;
    uint64_t consumed;
    if (!audio.cursor(consumed)) {
        finish(Phase::AudioError);
        return state;
    }
    const InputStatus input = pads.play(playback, consumed);
    if (input == InputStatus::InvalidTime) {
        finish(Phase::AudioError);
        return state;
    }
    if (input == InputStatus::StartPressed || input == InputStatus::Disconnected) {
        if (!audio.pause(consumed) || !playback.transport(consumed, rate, true)) {
            finish(Phase::AudioError);
            return state;
        }
        state = input == InputStatus::Disconnected ? Phase::ControllerLost : Phase::Paused;
        pads.enterMenu();
    }
    if (!dispatch()) return state;
    applyMix();
    if (meter.failed && !(set->config().mode == Mode::Quickplay && set->config().noFail)) {
        finish(Phase::Lost);
        return state;
    }
    if (playback.position() < until) return state;
    if (set->config().mode == Mode::Practice) {
        finish(Phase::PracticeEnd);
        return state;
    }
    for (uint8_t i = 0; i < playback.playerCount(); ++i) {
        if (!playback.result(i, results[i])) {
            finish(Phase::ChartError);
            return state;
        }
        results[i].failed = meter.failed;
    }
    if (!meter.failed && stage.won && !stage.won(stage.context, until)) {
        finish(Phase::StageError);
        return state;
    }
    const Setup& setup = set->config();
    if (!bests.fits(setup)) {
        finish(Phase::RecordError);
        return state;
    }
    if (career) {
        const PlayerSetup& lead = setup.player[0];
        if (!career->complete(setup.songId, lead.rules.engine, lead.difficulty, results[0], earned)) {
            finish(Phase::CareerError);
            return state;
        }
    }
    if (!bests.keep(setup, results)) {
        finish(Phase::RecordError);
        return state;
    }
    finish(Phase::Results);
    return state;
}

bool Session::hit(uint8_t seat, uint32_t index) const {
    return set && seat < set->config().count() && index < set->seats()[seat].lane.count &&
           (set->hits[seat][index >> 3] & (1u << (index & 7)));
}

const SongResult* Session::result(uint8_t seat) const {
    if (state != Phase::Results || seat >= playback.playerCount()) return nullptr;
    return &results[seat];
}
} // namespace ghx
