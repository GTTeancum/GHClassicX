#pragma once

#include "catalog.h"

namespace ghx {
struct ListRow { uint16_t index; Access access; uint32_t tier; };

// The outgoing paper keeps its original rows through the turn animation.
// The incoming screen calls take() once at the authored transition point.
class Setlist {
public:
    Setlist(const Catalog& library, Saves& storage, ListRow* scratch, unsigned capacity)
        : catalog(library), saves(storage), rows(scratch), limit(capacity) {}
    void attach(ListRow* scratch, unsigned capacity) {
        rows = scratch;
        limit = capacity;
        size = at = 0;
    }
    bool open(unsigned campaign, unsigned slot, Mode mode, Engine engine,
              Difficulty difficulty, bool allAccess);
    bool queue(unsigned game);
    bool take();
    void cancel() { next = shown; }
    unsigned current() const { return shown; }
    unsigned incoming() const { return next; }
    unsigned count() const { return size; }
    unsigned cursor() const { return at; }
    unsigned tier(unsigned row) const { return row < size ? rows[row].tier : UINT32_MAX; }
    bool focus(unsigned row);
    bool read(unsigned row, SongInfo& out) const;
    bool selection(Pick& out) const;
private:
    const Catalog& catalog;
    Saves& saves;
    ListRow* rows;
    unsigned limit, size = 0, at = 0;
    unsigned active = 0, shown = 0, next = 0, slot = 0;
    Mode mode = Mode::Quickplay;
    Engine engine = Engine::GH2;
    Difficulty difficulty = Difficulty::Easy;
    bool all = false;
    bool shared() const { return mode != Mode::Career && mode != Mode::Coop; }
    bool fill(unsigned game);
};
} // namespace ghx
