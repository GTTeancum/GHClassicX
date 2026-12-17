#include "session.h"

namespace ghx {

bool Session::connected() const {
    if (!set) return false;
    const Setup& setup = set->config();
    for (uint8_t i = 0; i < setup.count(); ++i)
        if (!pads.port(setup.player[i].port).connected) return false;
    return true;
}

bool Session::begin(const Set& loaded) {
    if (!loaded.used()) return false;
    stop();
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
    playback = {};
}

bool Session::restart() {
    if (!set) return false;
    if (running) finish(Phase::Idle);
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
    for (uint8_t i = 0; i < setup.count(); ++i) {
        players[i] = set->seats()[i];
        // Keep the original gem indices for the highway and hit callbacks.
        // A fret press just before the next section cannot hit its first gem.
        if (until < set->end())
            players[i].lane.count = players[i].lane.lowerBound(until);
    }
    if (!playback.begin(set->chart(), players, setup.count(), 0, rate))
        return fail(Phase::ChartError);
    if (stage.reset) stage.reset(stage.context, set->chart());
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
    dispatch();
    return true;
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

void Session::dispatch() {
    while (const Event* e = playback.nextCue()) {
        if (e->sample > until || (e->sample == until && until < set->end())) break;
        if (stage.event) stage.event(stage.context, set->chart(), *e, false);
    }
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
    dispatch();
    applyMix();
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
    }
    finish(Phase::Results);
    return state;
}

const SongResult* Session::result(uint8_t seat) const {
    if (state != Phase::Results || seat >= playback.playerCount()) return nullptr;
    return &results[seat];
}
} // namespace ghx
