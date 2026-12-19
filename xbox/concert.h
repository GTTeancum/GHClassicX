#pragma once

#include "playback.h"
#include "saves.h"

namespace ghx {
struct Extent {
    const char* path;
    uint32_t offset, bytes;
    uint32_t crc = 0;
};

struct Preview {
    uint64_t song;
    uint32_t pack, offset, bytes, first, limit;
};

enum class LoadError : uint8_t { None, Memory, Save, Set, Audio, Session, Selection };

// Application lifetime. Session must release the device before the bank
// closes, and the disk worker must exit before reclaiming scene storage.
class Concert {
public:
    Concert(Controllers& controllers, StageEvents stage, Saves& storage)
        : saves(storage), audio(bank), session(controllers, audio, stage, storage.records()) {}
    bool initialize() { return audio.initialize(); }
    ~Concert() { stopPreview(); }
    bool preview(Preview request, PlaybackRate speed, void* storage);
    uint64_t takePreviewError() {
        const auto id = failedPreview;
        failedPreview = 0;
        return id;
    }
    const Saves& storage() const { return saves; }
    SaveStatus unload();
    SaveStatus saveError() const { return saveStatus; }
    SaveStatus saveResults();
    Session& play() { return session; }
    const Session& play() const { return session; }
    const Set* selection() const { return loaded ? &selected : nullptr; }
    SetError chartError() const { return error; }
    uint32_t emptyPolls() const { return bank.waitingPolls(); }
private:
    friend class Catalog;
    LoadError load(Setup setup, Extent chart, Extent music, unsigned game, unsigned slot,
                   void* chartMemory, uint32_t chartBytes, void* streamMemory, uint32_t streamBytes);
    Saves& saves;
    SaveStatus saveStatus = SaveStatus::Ok;
    Set selected;
    Stems bank;
    Playback audio;
    Session session;
    SetError error = SetError::None;
    bool loaded = false;
    // The menu worker has exclusive use of the bank and audio device until
    // unload joins it. Only the two atomic flags change while it runs.
    Preview clip{};
    uint64_t failedPreview = 0;
    PlaybackRate clipRate{};
    void* clipStorage = nullptr;
    SDL_Thread* previewThread = nullptr;
    SDL_atomic_t cancel{}, done{};
    static int SDLCALL playPreview(void* context);
    void joinPreview();
    void stopPreview();
};
} // namespace ghx
