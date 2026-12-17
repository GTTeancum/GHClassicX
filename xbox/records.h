#pragma once

#include "set.h"

namespace ghx {

struct RecordKey {
    static RecordKey forSeat(const Setup& setup, unsigned seat);
    uint64_t song;
    uint32_t profile;
    PlaybackRate rate;
    Engine engine;
    Part part;
    Difficulty difficulty;
    Mode mode;
    bool pad;

    bool operator==(const RecordKey& other) const;
};

struct Record {
    RecordKey key;
    uint32_t score, hits, notes, longest;
    uint8_t stars;
    bool fullCombo, failed;
};

// Caller-owned storage is a page of profile records. Only load the keys
// needed for the current selection on installations with large catalogs.
class Records {
public:
    Records(Record* entries, unsigned used, unsigned capacity)
        : rows(entries), size(used), limit(capacity) {}
    const Record* lookup(const Setup& setup, unsigned player) const;
    bool fits(const Setup& setup) const;
    bool keep(const Setup& setup, const SongResult* results);
    unsigned count() const { return size; }
private:
    friend class Saves;
    RecordKey selected[2]{};
    unsigned selectedCount = 0;
    bool paged = false, changed = false;
    Record* rows;
    unsigned size, limit;
    unsigned locate(const RecordKey& key) const;
};
} // namespace ghx
