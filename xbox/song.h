#pragma once

#include "judgement.h"

namespace ghx {

// Source position is derived from *consumed* output frames. The device
// supplies a monotonically extended 48 kHz cursor, never its write pointer.
// Playback rate is a rational number to avoid drift at practice speeds.
struct PlaybackRate {
    uint16_t numerator, denominator;
};

struct Seat {
    Lane lane;
    Rules rules;
    ResultSink sink;
    int32_t syncSamples;
    uint8_t faceOffMask;
    Scoring scoring;
};

struct Control {
    uint64_t consumed;
    uint32_t epoch;
    uint8_t seat, frets;
    bool swing;
    uint8_t whammy = 0;
    bool activate = false;
    bool joypad = false;
    uint8_t fretPresses = 0;
};

struct SongResult {
    uint32_t score, baseScore, notes, hits, passed, misses, longestStreak, phrases;
    uint8_t stars;
    bool fullCombo;
    bool failed = false; // finished after the meter ran out in Quickplay
};

class Song {
public:
    bool begin(const Chart& source, const Seat* players, uint8_t count,
               uint64_t consumed, PlaybackRate speed);
    // Pause and rate changes take effect at the device boundary given.
    bool transport(uint64_t consumed, PlaybackRate speed, bool pause);
    void seek(uint64_t consumed, uint32_t sample);
    // Pass a chronological batch from one input poll. All events in that
    // batch share a poll number even if no video frame was submitted.
    bool update(uint64_t consumed, const Control* controls, uint32_t count);
    uint32_t epoch() const { return generation; }
    uint32_t inputPoll() const { return poll; }
    uint64_t consumedFrames() const { return lastDevice; }
    uint8_t playerCount() const { return seats; }
    bool isPaused() const { return paused; }
    uint32_t position() const { return uint32_t(sourceQ32 >> 32); }
    const Streak& stats(uint8_t seat) const { return guitars[seat].stats(); }
    const Event* nextCue() { return cues.nextThrough(position()); }
    const PerformanceState& performance(uint8_t seat) const { return guitars[seat].state(); }
    uint8_t frets(uint8_t seat) const { return guitars[seat].frets(); }
    const Gem* sustain(uint8_t seat) const { return guitars[seat].sustain(); }
    // Called only after the song's end event. Practice jumps invalidate a
    // full-song result. The caller decides which modes may save results.
    bool result(uint8_t seat, SongResult& out) const;

private:
    friend class Session;
    // The hardware cursor is only available after both players and the
    // stage have been prepared. Loading time must never advance the song.
    void anchor(uint64_t consumed) { lastDevice = consumed; }
    Guitar guitars[2];
    ChartTotals totals[2]{};
    Engine engines[2]{};
    bool jumped = false;
    int32_t sync[2]{};
    Cursor cues{};
    uint64_t sourceQ32 = 0, lastDevice = 0;
    uint32_t generation = 0, poll = 0, remainder = 0;
    uint8_t seats = 0;
    bool paused = false;
    PlaybackRate rate{1, 1};
    void step(uint64_t consumed);
    InputTime now(uint8_t seat) const {
        return {int64_t(position()) + sync[seat], poll};
    }
};
} // namespace ghx
