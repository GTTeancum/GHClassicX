#include "records.h"

namespace ghx {
namespace {
RecordKey keyFor(const Setup& setup, unsigned seat) {
    const auto& player = setup.player[seat];
    // src/save/results.cpp modeBests groups solo runs together.
    const Mode mode = setup.mode == Mode::Career ? Mode::Quickplay : setup.mode;
    return {setup.songId, player.profile, setup.rate, player.rules.engine, player.part,
            player.difficulty, mode, player.layout.joypad};
}
}

bool RecordKey::operator==(const RecordKey& other) const {
    return song == other.song && profile == other.profile && engine == other.engine &&
           part == other.part && difficulty == other.difficulty && mode == other.mode &&
           pad == other.pad && uint32_t(rate.numerator) * other.rate.denominator ==
                               uint32_t(other.rate.numerator) * rate.denominator;
}

unsigned Records::locate(const RecordKey& key) const {
    for (unsigned i = 0; i < size; ++i)
        if (rows[i].key == key) return i;
    return size;
}

const Record* Records::lookup(const Setup& setup, unsigned player) const {
    if (!rows || size > limit || player >= setup.count() || setup.mode == Mode::Practice)
        return nullptr;
    const unsigned index = locate(keyFor(setup, player));
    return index < size ? rows + index : nullptr;
}

bool Records::fits(const Setup& setup) const {
    if (setup.mode == Mode::Practice) return true;
    if (!rows || size > limit || !setup.songId || !setup.rate.numerator || !setup.rate.denominator)
        return false;
    const RecordKey first = keyFor(setup, 0);
    unsigned extra = locate(first) == size;
    if (setup.count() == 2) {
        const RecordKey second = keyFor(setup, 1);
        if (!(second == first) && locate(second) == size) ++extra;
    }
    return extra <= limit - size;
}

bool Records::keep(const Setup& setup, const SongResult* results) {
    if (!results || setup.mode == Mode::Practice || !fits(setup)) return false;
    for (unsigned i = 0; i < setup.count(); ++i) {
        const SongResult& run = results[i];
        const RecordKey key = keyFor(setup, i);
        const unsigned at = locate(key);
        bool combo = run.fullCombo;
        if (at < size) {
            Record& old = rows[at];
            // Keep the score, stars and streak from the same performance.
            // Full combo is a lifetime achievement, independent of score.
            combo |= old.fullCombo;
            if (old.failed != run.failed ? run.failed : run.score <= old.score) {
                old.fullCombo = combo;
                continue;
            }
        } else ++size;
        rows[at] = {key, run.score, run.hits, run.notes, run.longestStreak,
                    uint8_t(run.stars), combo, run.failed};
    }
    return true;
}
} // namespace ghx
