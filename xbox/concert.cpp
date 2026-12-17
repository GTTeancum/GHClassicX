#include "concert.h"

namespace ghx {
SaveStatus Concert::saveResults() {
    if (session.phase() != Phase::Results) return SaveStatus::Invalid;
    return saveStatus = saves.commit();
}

SaveStatus Concert::unload() {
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
