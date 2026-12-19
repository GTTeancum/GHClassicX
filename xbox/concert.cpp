#include "concert.h"

#include <stdio.h>

namespace ghx {
int SDLCALL Concert::playPreview(void* context) {
    auto& c = *static_cast<Concert*>(context);
    const auto& p = c.clip;
    Setup setup{};
    setup.songId = p.song;
    setup.mode = Mode::Quickplay;
    setup.player[0].part = Part::Guitar;
    char path[20];
    snprintf(path, sizeof(path), "D:\\%08u.GXP", p.pack);
    bool ok = c.bank.open(path, p.offset, p.bytes, setup, c.clipStorage, Stems::capacity) &&
              p.limit <= c.bank.length();
    if (ok && !SDL_AtomicGet(&c.cancel))
        ok = c.audio.startPreview(p.first, p.limit, c.clipRate, c.cancel);
    const uint64_t duration = (uint64_t(p.limit - p.first) * c.clipRate.denominator +
                               c.clipRate.numerator - 1) / c.clipRate.numerator;
    while (ok && !SDL_AtomicGet(&c.cancel)) {
        uint64_t played;
        ok = c.audio.cursor(played);
        if (!ok || played >= duration) break;
        SDL_Delay(4);
    }
    c.audio.stop();
    c.bank.close();
    const int result = ok || SDL_AtomicGet(&c.cancel) ? 0 : 1;
    SDL_AtomicSet(&c.done, 1);
    return result;
}

bool Concert::preview(Preview request, PlaybackRate speed, void* storage) {
    if (loaded) return false;
    if (!request.limit) request = {};
    if (request.song && (!storage || !speed.numerator || !speed.denominator ||
                         request.first >= request.limit)) return false;
    if (previewThread && SDL_AtomicGet(&done)) {
        joinPreview();
        // Remember a completed preview until the cursor moves.
        if (SDL_AtomicGet(&cancel)) clip = {};
    }
    if (clip.song == request.song && (!request.song ||
        (speed.numerator == clipRate.numerator && speed.denominator == clipRate.denominator)))
        return true;
    if (previewThread) {
        // Coalesce scrolling while an outstanding disk read finishes. The
        // next menu frame supplies the current selection, never a stale queue.
        SDL_AtomicSet(&cancel, 1);
        return true;
    }
    clip = request;
    if (!clip.song) return true;
    clipRate = speed;
    clipStorage = storage;
    SDL_AtomicSet(&done, 0);
    SDL_AtomicSet(&cancel, 0);
    previewThread = SDL_CreateThread(playPreview, "Song preview", this);
    if (!previewThread) failedPreview = clip.song;
    return true;
}

void Concert::joinPreview() {
    int result = 0;
    SDL_WaitThread(previewThread, &result);
    previewThread = nullptr;
    if (result) failedPreview = clip.song;
}

void Concert::stopPreview() {
    if (previewThread) {
        SDL_AtomicSet(&cancel, 1);
        joinPreview();
    }
    clip = {};
}

SaveStatus Concert::saveResults() {
    if (session.phase() != Phase::Results) return SaveStatus::Invalid;
    return saveStatus = saves.commit();
}

SaveStatus Concert::unload() {
    stopPreview();
    session.stop();
    bank.close();
    loaded = false;
    return saveStatus = saves.commit();
}

LoadError Concert::load(Setup setup, Extent chart, Extent music, unsigned game, unsigned slot,
                        void* chartMemory, uint32_t chartBytes,
                        void* streamMemory, uint32_t streamBytes) {
    const uintptr_t a = uintptr_t(chartMemory), b = uintptr_t(streamMemory);
    if (!a || !b || (a | b) & 3 || chartBytes > UINTPTR_MAX - a ||
        streamBytes > UINTPTR_MAX - b || streamBytes < Stems::capacity ||
        (a < b + streamBytes && b < a + chartBytes)) return LoadError::Memory;
    if (unload() != SaveStatus::Ok) return LoadError::Save;
    Career* career = nullptr;
    saveStatus = saves.prepare(setup, game, slot, career);
    if (saveStatus != SaveStatus::Ok) return LoadError::Save;
    error = selected.load(chart.path, chart.offset, chart.bytes, chartMemory, chartBytes, setup, chart.crc);
    if (error != SetError::None) return LoadError::Set;
    if (!bank.open(music.path, music.offset, music.bytes, selected.config(), streamMemory, streamBytes))
        return LoadError::Audio;
    // Keep the selection alive when a pad is absent. Session::resume
    // restarts the same chart when all assigned ports reconnect.
    if (!session.begin(selected, career) && session.phase() != Phase::ControllerLost) {
        const bool device = session.phase() == Phase::AudioError;
        unload();
        return device ? LoadError::Audio : LoadError::Session;
    }
    loaded = true;
    return LoadError::None;
}
} // namespace ghx
