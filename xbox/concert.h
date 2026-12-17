#pragma once

#include "playback.h"

namespace ghx {
struct Extent {
    const char* path;
    uint32_t offset, bytes;
};

enum class LoadError : uint8_t { None, Memory, Set, Audio, Session };

// Application lifetime. Session must release the device before the bank
// closes, and the disk worker must exit before reclaiming scene storage.
class Concert {
public:
    Concert(Controllers& controllers, StageEvents stage, Records& records)
        : audio(bank), session(controllers, audio, stage, records) {}
    bool initialize() { return audio.initialize(); }
    LoadError load(const Setup& setup, Extent chart, Extent music, Career* career,
                   void* chartMemory, uint32_t chartBytes, void* streamMemory, uint32_t streamBytes);
    void unload();
    Session& play() { return session; }
    const Session& play() const { return session; }
    const Set* selection() const { return loaded ? &selected : nullptr; }
    SetError chartError() const { return error; }
    uint32_t emptyPolls() const { return bank.waitingPolls(); }
private:
    Set selected;
    Stems bank;
    Playback audio;
    Session session;
    SetError error = SetError::None;
    bool loaded = false;
};
} // namespace ghx
