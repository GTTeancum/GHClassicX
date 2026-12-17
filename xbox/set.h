#pragma once

#include "controllers.h"

namespace ghx {

enum class Mode : uint8_t { Career, Quickplay, Practice, FaceOff, ProFaceOff, Coop };

struct PlayerSetup {
    Part part;
    Difficulty difficulty;
    Rules rules;
    Scoring scoring;
    ResultSink sink;
    int32_t syncSamples;
    uint8_t port;
    Layout layout;
};

struct Setup {
    Mode mode;
    PlaybackRate rate;
    PlayerSetup player[2];
    uint8_t count() const {
        return mode == Mode::FaceOff || mode == Mode::ProFaceOff || mode == Mode::Coop ? 2 : 1;
    }
};

struct Section {
    uint32_t sample;
    const uint8_t* token;
    uint32_t length;
};

enum class SetError : uint8_t {
    None, InvalidSetup, File, Capacity, Chart, MissingEnd, MissingPart, Empty, InvalidNotes
};

// A single scene allocation owns the chart, section index and selected
// lanes. No per-event allocations. The set and backing store must stay
// at stable addresses until the session releases them.
class Set {
public:
    Set() = default;
    Set(const Set&) = delete;
    Set& operator=(const Set&) = delete;
    SetError load(const char* path, uint32_t offset, uint32_t bytes,
                  void* storage, uint32_t capacity, const Setup& config);
    const Chart& chart() const { return source; }
    const Setup& config() const { return setup; }
    const Seat* seats() const { return players; }
    uint32_t end() const { return finish; }
    uint32_t used() const { return residentBytes; }
    uint32_t sectionCount() const { return sections; }
    const Section* section(uint32_t i) const { return i < sections ? &markers[i] : nullptr; }

private:
    Chart source{};
    Setup setup{};
    Seat players[2]{};
    Section* markers = nullptr;
    uint32_t sections = 0, finish = 0, residentBytes = 0;
    SetError index(void* storage, uint32_t capacity, uint32_t bytes);
};
} // namespace ghx
