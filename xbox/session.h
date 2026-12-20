#pragma once

#include "set.h"
#include "career.h"
#include "records.h"

namespace ghx {

// Cursors count consumed stereo frames, including at non-unit speed.
// A seek starts a new cursor epoch. Pause returns the final consumed frame.
class SongAudio {
public:
    // Stop the stream at the exclusive source limit. If the recorded
    // stems end earlier, keep clocking silence through the chart outro.
    virtual bool start(uint32_t sourceSample, uint32_t limit, PlaybackRate rate,
                       uint64_t& consumed) = 0;
    virtual bool cursor(uint64_t& consumed) = 0;
    virtual bool pause(uint64_t& consumed) = 0;
    virtual bool resume(uint64_t& consumed) = 0;
    virtual void mix(uint8_t seat, bool audible, uint8_t bend, bool powered) = 0;
    virtual void stop() = 0;
protected:
    ~SongAudio() = default;
};

struct StageHit {
    uint32_t sample;
    uint8_t seat, frets;
    float beatFrame = 0; // filled by Motion after dispatching tempo events
};

struct StageEvents {
    void* context;
    // Reset persistent stage state on restart, then replay preceding cues
    // with restoring=true so one-shot effects do not fire during a seek.
    void (*reset)(void*, const Chart&);
    void (*event)(void*, const Chart&, const Event&, bool restoring);
    // Called once after dispatch, including at the initial practice seek.
    bool (*advance)(void*, uint32_t sample) = nullptr;
    void (*hit)(void*, StageHit) = nullptr;
    void (*crowd)(void*, uint32_t sample, float value) = nullptr;
    bool (*won)(void*, uint32_t sample) = nullptr;
};

enum class Phase : uint8_t {
    Idle, Playing, Paused, ControllerLost, PracticeEnd, Results, Lost, AudioError, ChartError,
    CareerError, RecordError, StageError
};

struct CrowdState {
    float value;
    bool failed;
    uint32_t failedAt;
};

// Dependencies are owned by the application and must outlive the session.
class Session {
public:
    Session(Controllers& input, SongAudio& device, StageEvents events, Records& records)
        : pads(input), audio(device), stage(events), bests(records) {}
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;
    ~Session() { stop(); }
    bool begin(const Set& loaded, Career* career = nullptr);
    bool restart();
    bool practice(uint32_t firstSection, uint32_t lastSection, PlaybackRate speed);
    bool resume();
    void stop();
    Phase update();
    Phase phase() const { return state; }
    const Song& song() const { return playback; }
    const CrowdState& crowd() const { return meter; }
    const Award& award() const { return earned; }
    const SongResult* result(uint8_t seat) const;
    uint32_t startSample() const { return from; }
    uint32_t endSample() const { return until; }
    bool hit(uint8_t seat, uint32_t index) const;
    uint32_t strike(uint8_t seat, unsigned fret) const { return strikes[seat][fret]; }
private:
    Controllers& pads;
    SongAudio& audio;
    StageEvents stage;
    Records& bests;
    const Set* set = nullptr;
    Career* career = nullptr;
    Award earned{};
    Song playback{};
    SongResult results[2]{};
    uint32_t strikes[2][5]{};
    struct Listener { Session* session; uint8_t seat; };
    Listener listeners[2]{};
    CrowdState meter{};
    static void receive(void* context, const Decision& decision);
    void judge(uint8_t seat, const Decision& decision);
    Phase state = Phase::Idle;
    PlaybackRate rate{};
    uint32_t from = 0, until = 0;
    bool running = false;
    bool connected() const;
    bool fail(Phase error);
    void finish(Phase target);
    bool dispatch();
    void dispatchChart();
    void applyMix();
};
} // namespace ghx
