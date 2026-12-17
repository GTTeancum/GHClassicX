#include "career.h"

namespace ghx {
namespace {
bool compatible(const Campaign& plan, const Band& band) {
    return band.game == plan.game && band.slot < 8 && band.engine <= Engine::GH2 &&
           band.history && band.venuePaid && band.songs == plan.songCount &&
           band.venues == plan.venueCount;
}

unsigned tierOf(const Campaign& plan, unsigned song) {
    unsigned tier = 0;
    while (tier + 1 < plan.venueCount && song >= plan.venues[tier+1].first) ++tier;
    return tier;
}
}

bool Campaign::valid() const {
    if (!songs || !venues || !songCount || !venueCount) return false;
    uint32_t first = 0;
    for (unsigned d = 0; d < 4; ++d)
        if (!playable[d] || playable[d] > venueCount) return false;
    for (unsigned i = 0; i < venueCount; ++i) {
        const Venue& v = venues[i];
        if (v.first != first || !v.count) return false;
        first += v.count;
        for (unsigned d = 0; d < 4; ++d)
            if (i < playable[d] && (!v.required[d] || v.required[d] > v.count))
                return false;
    }
    return first == songCount;
}

bool Career::bind(const Campaign& campaign, Band& storage) {
    plan = nullptr;
    band = nullptr;
    if (!campaign.valid() || !compatible(campaign, storage)) return false;
    for (unsigned i = 0; i < campaign.songCount; ++i)
        for (unsigned d = 0; d < 4; ++d)
            if (storage.history[i].stars[d] > 5 || storage.history[i].paid[d] > 5) return false;
    plan = &campaign;
    band = &storage;
    return true;
}

int Career::lookup(uint64_t song) const {
    if (plan)
        for (unsigned i = 0; i < plan->songCount; ++i)
            if (plan->songs[i] == song) return int(i);
    return -1;
}

unsigned Career::passed(unsigned venue, unsigned d) const {
    const Venue& v = plan->venues[venue];
    unsigned n = 0;
    for (unsigned i = 0; i < v.count; ++i)
        n += band->history[v.first+i].stars[d] != 0;
    return n;
}

bool Career::cleared(unsigned venue, unsigned d) const {
    const Venue& v = plan->venues[venue];
    if (passed(venue, d) < v.required[d]) return false;
    return !plan->encores || !d || band->history[v.first+v.count-1].stars[d];
}

bool Career::open(unsigned venue, unsigned d) const {
    if (venue >= plan->playable[d]) return false;
    for (unsigned i = 0; i < venue; ++i)
        if (!cleared(i, d)) return false;
    return true;
}

bool Career::allows(uint64_t song, Engine engine, Difficulty difficulty) const {
    const int index = lookup(song);
    return index >= 0 && engine == band->engine && access(index, difficulty) == Access::Playable;
}

Access Career::access(uint16_t index, Difficulty difficulty) const {
    if (!plan || index >= plan->songCount || difficulty > Difficulty::Expert) return Access::Hidden;
    const unsigned d = unsigned(difficulty), t = tierOf(*plan, index);
    if (!open(t, d)) return Access::Hidden;
    const Venue& v = plan->venues[t];
    if (plan->encores && d && index + 1 == v.first + v.count && passed(t, d) + 1 < v.required[d])
        return Access::LockedEncore;
    return Access::Playable;
}

bool Career::complete(uint64_t song, Engine engine, Difficulty difficulty,
                      const SongResult& result, Award& award) {
    award = {};
    if (result.failed || result.stars < 3 || result.stars > 5 ||
        !allows(song, engine, difficulty)) return false;
    const unsigned index = unsigned(lookup(song)), d = unsigned(difficulty);
    const unsigned t = tierOf(*plan, index);
    const Venue& v = plan->venues[t];
    SongHistory& record = band->history[index];
    const bool fresh = !record.stars[d];
    const unsigned before = passed(t, d), after = before + fresh;
    const bool gated = plan->encores && d;
    const bool encore = index + 1 == unsigned(v.first + v.count);
    const bool clear = after >= v.required[d] &&
        (!gated || encore || band->history[v.first+v.count-1].stars[d]);
    const bool newlyCleared = clear && !cleared(t, d);

    // Pay improvements once, including unpaid lower difficulty rows.
    // Compute the whole award before changing the save.
    uint64_t cash = 0;
    for (unsigned row = 0; row <= d; ++row) {
        if (row && !(band->started & (1u << row))) cash += plan->starting;
        for (unsigned star = record.paid[row]; star < result.stars; ++star)
            cash += plan->stars[row][star];
        if (clear && !(band->venuePaid[t] & (1u << row))) cash += v.award[row];
    }
    if (cash > UINT32_MAX - band->wallet) return false;
    band->wallet += uint32_t(cash);
    for (unsigned row = 0; row <= d; ++row) {
        band->started |= 1u << row;
        if (clear) band->venuePaid[t] |= 1u << row;
        if (record.paid[row] < result.stars) record.paid[row] = uint8_t(result.stars);
    }
    if (record.stars[d] < result.stars) record.stars[d] = uint8_t(result.stars);
    if (result.fullCombo) record.fullCombos |= 1u << d;
    award = {uint32_t(cash), fresh, gated && fresh && !encore && after + 1 == v.required[d],
             newlyCleared, newlyCleared && t + 1 == plan->playable[d]};
    return true;
}

bool Career::won(Difficulty difficulty) const {
    if (!plan || difficulty > Difficulty::Expert) return false;
    const unsigned d = unsigned(difficulty), last = plan->playable[d] - 1;
    return open(last, d) && cleared(last, d);
}

unsigned Career::progress() const {
    if (!plan) return 0;
    unsigned quarters = 0;
    for (unsigned i = 0; i < plan->songCount; ++i)
        for (unsigned d = 4; d; --d)
            if (band->history[i].stars[d-1]) {
                quarters += d;
                break;
            }
    return 25 * quarters / plan->songCount;
}

Access Career::quickplay(const Campaign& plan, const Band* bands, unsigned count,
                         uint16_t song, bool allAccess) {
    if (song >= plan.songCount || !plan.valid() || (count && !bands)) return Access::Hidden;
    if (allAccess) return Access::Playable;
    const unsigned t = tierOf(plan, song);
    const Venue& v = plan.venues[t];
    const bool encore = plan.encores && song + 1 == v.first + v.count;
    bool visible = t < 2;
    if (visible && !encore) return Access::Playable;
    const SongHistory* history[8][2]{};
    for (unsigned i = 0; i < count; ++i)
        if (compatible(plan, bands[i]))
            history[bands[i].slot][unsigned(bands[i].engine)] = bands[i].history;
    for (const auto& slot : history) {
        if (!slot[0] && !slot[1]) continue;
        for (unsigned d = 0; d < 4; ++d) {
            if (t >= plan.playable[d]) continue;
            unsigned passedHere = 0;
            for (unsigned j = 0; j < v.count; ++j) {
                const unsigned index = v.first + j;
                passedHere += (slot[0] && slot[0][index].stars[d]) ||
                              (slot[1] && slot[1][index].stars[d]);
            }
            if (encore && passedHere + 1 >= v.required[d])
                return Access::Playable;
            if (passedHere) visible = true;
            if (t && !visible) {
                const Venue& prev = plan.venues[t-1];
                for (const auto* records : slot) {
                    if (!records) continue;
                    unsigned passedBefore = 0;
                    for (unsigned j = 0; j < prev.count; ++j)
                        passedBefore += records[prev.first+j].stars[d] != 0;
                    if (passedBefore >= prev.required[d] &&
                        (!plan.encores || !d || records[prev.first+prev.count-1].stars[d]))
                        visible = true;
                }
            }
            if (visible && !encore) return Access::Playable;
        }
    }
    return visible ? Access::LockedEncore : Access::Hidden;
}
} // namespace ghx
