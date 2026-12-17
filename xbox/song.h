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
};

struct Control {
    uint64_t consumed;
    uint32_t epoch;
    uint8_t seat, frets;
    bool swing;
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
    uint32_t position() const { return uint32_t(sourceQ32 >> 32); }
    const Streak& stats(uint8_t seat) const { return guitars[seat].stats(); }
    const Event* nextCue() { return cues.nextThrough(position()); }
    void setPower(uint8_t seat, bool active) {
        if (seat < seats) guitars[seat].setPower(active);
    }

private:
    Guitar guitars[2];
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
