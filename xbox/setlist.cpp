#include "setlist.h"

namespace ghx {
bool Setlist::open(unsigned campaign, unsigned band, Mode type, Engine rules,
                   Difficulty level, bool allAccess) {
    size = at = 0;
    if (!saves.ready || saves.plans != catalog.campaigns() || !rows ||
        campaign >= catalog.count() || type > Mode::Coop || rules > Engine::GH2 ||
        level > Difficulty::Expert) return false;
    active = campaign;
    mode = type;
    slot = band;
    engine = rules;
    difficulty = level;
    all = allAccess && type != Mode::Career;
    const auto& prefs = saves.directory;
    unsigned game = active;
    if (shared() && prefs.campaign == catalog.campaigns()[active].game)
        for (unsigned i = 0; i < catalog.count(); ++i)
            if (catalog.campaigns()[i].game == prefs.shown) game = i;
    return fill(game);
}

bool Setlist::queue(unsigned game) {
    if (!size || !shared() || game == shown || game >= catalog.count() ||
        catalog.rows(game) > limit) return false;
    next = game;
    return true;
}

bool Setlist::take() {
    return size && next != shown && fill(next);
}

bool Setlist::fill(unsigned game) {
    const auto& plan = catalog.campaigns()[game];
    const unsigned count = mode == Mode::Career ? plan.songCount : catalog.rows(game);
    if (count > limit) return false;
    Career career;
    Band view{};
    if (mode == Mode::Career) {
        const auto* b = saves.band(game, slot, engine);
        if (!b) return false;
        view = *b;
        if (!career.bind(plan, view)) return false;
    }
    auto& prefs = saves.directory;
    unsigned selected = 0, visible = 0, tier = 0;
    for (unsigned i = 0; i < count; ++i) {
        SongInfo info;
        if (!catalog.describe(saves, {game, i, slot, all}, info, mode)) return false;
        const auto access = mode == Mode::Career ? career.access(i, difficulty) : info.access;
        if (access == Access::Hidden) continue;
        if (mode == Mode::Coop && (!(info.lanes & 0xff) || !(info.lanes & 0xff00))) continue;
        if (shared() && info.id == prefs.lastSong[game]) selected = visible;
        while (tier < plan.venueCount && i >= unsigned(plan.venues[tier].first + plan.venues[tier].count))
            ++tier;
        const unsigned group = tier + (tier == plan.venueCount && !info.store);
        rows[visible++] = {uint16_t(i), access, group};
    }
    if (!visible) return false;
    size = visible;
    shown = next = game;
    if (shared()) {
        const auto campaign = catalog.campaigns()[active].game;
        if (prefs.shown != plan.game || prefs.campaign != campaign) {
            prefs.shown = plan.game;
            prefs.campaign = campaign;
            saves.modified = true;
        }
    }
    return focus(selected);
}

bool Setlist::focus(unsigned row) {
    if (row >= size) return false;
    if (shared()) {
        SongInfo info;
        if (!catalog.metadata({shown, rows[row].index, slot, all}, info)) return false;
        if (saves.directory.lastSong[shown] != info.id) {
            saves.directory.lastSong[shown] = info.id;
            saves.modified = true;
        }
    }
    at = row;
    return true;
}

bool Setlist::read(unsigned row, SongInfo& out) const {
    if (row >= size || !catalog.metadata({shown, rows[row].index, slot, all}, out, mode))
        return false;
    out.access = rows[row].access;
    if (out.access == Access::LockedEncore) {
        out.symbol = out.title = out.artist = "";
        out.id = out.lanes = 0;
        out.preview = {};
    }
    return true;
}

bool Setlist::selection(Pick& out) const {
    if (at >= size || shown != next || rows[at].access != Access::Playable) return false;
    out = {shown, rows[at].index, slot, all};
    return true;
}
} // namespace ghx
