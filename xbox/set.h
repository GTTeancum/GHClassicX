#pragma once

#include "controllers.h"

namespace ghx {

enum class Mode : uint8_t { Career, Quickplay, Practice, FaceOff, ProFaceOff, Coop };

// Co-op uses one meter with per-seat difficulty adjustments. Deltas are
// expressed in the same units as the installed meter range.
struct CrowdDeltas {
    float hit, poweredHit, miss, pass;
};

struct CrowdRules {
    float minimum, maximum, initial, lose;
    CrowdDeltas player[2];
    bool valid(uint8_t count) const;
};

struct PlayerSetup {
    Part part;
    Difficulty difficulty;
    Rules rules;
    Scoring scoring;
    ResultSink sink;
    int32_t syncSamples;
    uint8_t port;
    Layout layout;
    uint32_t profile = 0; // zero is the unassigned guest
    uint16_t speedTenths = 0; // zero inherits the difficulty mix
    bool leftHanded = false;
    uint16_t highwayLength = 0;
    bool alternatePart = false;
};

struct Setup {
    Mode mode;
    PlaybackRate rate;
    PlayerSetup player[2];
    CrowdRules crowd{};
    bool noFail = false;
    uint64_t songId = 0;
    uint16_t easySpeed = 43, hardSpeed = 60;
    bool hasMeter() const {
        return mode == Mode::Career || mode == Mode::Quickplay || mode == Mode::Coop;
    }
    uint8_t count() const {
        return mode == Mode::FaceOff || mode == Mode::ProFaceOff || mode == Mode::Coop ? 2 : 1;
    }
};

struct Section {
    uint32_t sample;
    const uint8_t* token;
    uint32_t length;
};

struct Beat {
    uint32_t sample;
    bool measure;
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
                  void* storage, uint32_t capacity, const Setup& config, uint32_t chartCrc);
    const Chart& chart() const { return source; }
    const Setup& config() const { return setup; }
    const Seat* seats() const { return players; }
    uint32_t end() const { return finish; }
    uint32_t used() const { return residentBytes; }
    uint32_t sectionCount() const { return sections; }
    const Section* section(uint32_t i) const { return i < sections ? &markers[i] : nullptr; }
    const Beat* beats() const { return grid; }
    uint32_t beatCount() const { return lines; }

private:
    Chart source{};
    Setup setup{};
    Seat players[2]{};
    Section* markers = nullptr;
    friend class Session;
    uint8_t* hits[2]{};
    Beat* grid = nullptr;
    uint32_t lines = 0;
    uint32_t sections = 0, finish = 0, residentBytes = 0;
    SetError index(void* storage, uint32_t capacity, uint32_t bytes);
};
} // namespace ghx
