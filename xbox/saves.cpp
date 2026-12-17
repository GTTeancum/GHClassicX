#include "saves.h"
#include "checksum.h"

#include <string.h>

namespace ghx {
namespace {
bool named(const char* s) {
    if (!s || !*s) return false;
    for (unsigned i = 0; i < 32; ++i) {
        if (!s[i]) return true;
        if (uint8_t(s[i]) < 32) return false;
    }
    return false;
}

bool valid(const Profile& p) {
    return named(p.name) && p.lefty <= 2 &&
           (!p.speed || (p.speed >= 43 && p.speed <= 500)) &&
           (!p.length || (p.length >= 50 && p.length <= 500));
}
}

uint32_t Saves::bytes(const Campaign* plans, unsigned count) {
    static_assert(sizeof(SongHistory) == 9 && alignof(SongHistory) == 1);
    if (!plans || !count || count > maxGames) return 0;
    uint32_t n = 0;
    for (unsigned g = 0; g < count; ++g) {
        if (!plans[g].valid()) return 0;
        for (unsigned j = 0; j < g; ++j)
            if (plans[g].game == plans[j].game) return 0;
        n += (plans[g].songCount * sizeof(SongHistory) + plans[g].venueCount +
              (plans[g].bonusCount + 7) / 8) * slots * 2;
    }
    return n;
}

SaveStatus Saves::open(const Campaign* list, unsigned count, void* arena, unsigned capacity) {
    if (ready) return SaveStatus::Invalid;
    length = bytes(list, count);
    if (!length) return SaveStatus::Invalid;
    if (!arena || capacity < length) return SaveStatus::Memory;
    plans = list;
    games = count;
    history = static_cast<uint8_t*>(arena);
    page.paged = true;
    // Keep the save bound to ordered song IDs and venue boundaries. Never
    // silently credit an old pass to a replacement chart after reinstall.
    catalog = 0;
    for (unsigned i = 0; i < games; ++i) {
        const auto& p = plans[i];
        const uint32_t key[] = {p.game, p.songCount, p.venueCount, p.encores, p.bonusCount};
        catalog = checksum(key, sizeof(key), catalog);
        catalog = checksum(p.songs, (p.songCount + p.bonusCount) * sizeof(*p.songs), catalog);
        for (unsigned j = 0; j < p.venueCount; ++j)
            catalog = checksum(&p.venues[j].count, sizeof(uint16_t), catalog);
    }
    uint32_t seq[2]{};
    SaveStatus status[2];
    for (unsigned i = 0; i < 2; ++i) {
        status[i] = scan(i, seq[i], false, nullptr, false);
        if (status[i] == SaveStatus::Io || status[i] == SaveStatus::Incompatible) return status[i];
        if (status[i] != SaveStatus::Ok) seq[i] = 0;
    }
    current = seq[1] > seq[0];
    generation = seq[current];
    SaveStatus result = SaveStatus::Ok;
    if (!generation) {
        if (status[0] != SaveStatus::New || status[1] != SaveStatus::New) return SaveStatus::Corrupt;
        directory = {};
        memset(history, 0, length);
        result = SaveStatus::New;
    } else {
        uint32_t found;
        const auto read = scan(current, found, true, nullptr, false);
        if (read != SaveStatus::Ok || found != generation) return SaveStatus::Io;
        if (status[1-current] == SaveStatus::Corrupt) result = SaveStatus::Recovered;
    }
    if (!restore()) return SaveStatus::Corrupt;
    ready = true;
    return result;
}

bool Saves::restore() {
    for (const auto& p : directory.people)
        if (*p.name && !valid(p)) return false;
    uint8_t* at = history;
    for (unsigned g = 0; g < games; ++g) {
        const Campaign& plan = plans[g];
        for (unsigned i = 0; i < slots * 2; ++i) {
            const char* name = directory.names[i / 2];
            if (*name && !named(name)) return false;
            const auto& a = directory.accounts[g][i];
            if (a.started > 15) return false;
            auto* songs = reinterpret_cast<SongHistory*>(at);
            at += plan.songCount * sizeof(SongHistory);
            Band& b = bands[g][i];
            b = {plan.game, Engine(i % 2), uint8_t(i / 2), a.started, a.wallet,
                 songs, at, plan.songCount, plan.venueCount};
            for (unsigned j = 0; j < b.venues; ++j)
                if (at[j] > 15) return false;
            at += b.venues;
            b.purchased = at;
            at += (plan.bonusCount + 7) / 8;
            Career check;
            if (!check.bind(plan, b)) return false;
        }
    }
    return at == history + length;
}

const Profile* Saves::profile(unsigned id) const {
    if (!ready || !id || id > 7) return nullptr;
    const auto& p = directory.people[id - 1];
    return *p.name ? &p : nullptr;
}

bool Saves::edit(unsigned id, const Profile& value) {
    if (!ready || !id || id > 7 || !valid(value)) return false;
    directory.people[id - 1] = value;
    modified = true;
    return true;
}

bool Saves::erase(unsigned id) {
    if (!profile(id) || page.changed) return false;
    directory.people[id - 1] = {};
    for (auto& port : ports) if (port == id) port = 0;
    deleted |= 1u << id;
    page.size = page.selectedCount = 0;
    modified = true;
    return true;
}

bool Saves::signIn(unsigned port, unsigned id) {
    if (!ready || port >= 4 || (id && !profile(id))) return false;
    if (id) for (auto& prior : ports) if (prior == id) prior = 0;
    ports[port] = uint8_t(id);
    return true;
}

void Saves::signOut(unsigned port) {
    if (port < 4) ports[port] = 255;
}

const char* Saves::bandName(unsigned slot) const {
    if (!ready || slot >= slots) return nullptr;
    const auto* s = directory.names[slot];
    return *s ? s : nullptr;
}

bool Saves::nameBand(unsigned slot, const char* name) {
    if (!ready || slot >= slots || !named(name)) return false;
    char copy[32]{};
    memcpy(copy, name, strlen(name));
    memcpy(directory.names[slot], copy, sizeof(copy));
    modified = true;
    return true;
}

bool Saves::eraseBand(unsigned slot) {
    if (!bandName(slot) || page.changed) return false;
    memset(directory.names[slot], 0, 32);
    for (unsigned game = 0; game < games; ++game) {
        for (unsigned i = slot * 2; i < slot * 2 + 2; ++i) {
            Band& b = bands[game][i];
            b.wallet = b.started = 0;
            memset(b.history, 0, b.songs * sizeof(SongHistory));
            memset(b.venuePaid, 0, b.venues);
            memset(b.purchased, 0, (plans[game].bonusCount + 7) / 8);
        }
    }
    active = {};
    modified = true;
    return true;
}

Access Saves::access(unsigned game, uint16_t song, bool allAccess) const {
    if (!ready || game >= games) return Access::Hidden;
    const auto& p = plans[game];
    if (song >= p.songCount) {
        const unsigned index = song - p.songCount;
        if (index >= p.bonusCount) return Access::Hidden;
        if (allAccess) return Access::Playable;
        for (const auto& b : bands[game])
            if (b.purchased[index / 8] & (1u << (index % 8))) return Access::Playable;
        return Access::Hidden;
    }
    return Career::quickplay(plans[game], bands[game], slots * 2, song, allAccess);
}

const Band* Saves::band(unsigned game, unsigned slot, Engine engine) const {
    if (!bandName(slot) || game >= games || engine > Engine::GH2) return nullptr;
    return &bands[game][slot * 2 + unsigned(engine)];
}

bool Saves::purchase(unsigned game, unsigned slot, Engine engine, unsigned bonus, uint32_t price) {
    if (!band(game, slot, engine) || bonus >= plans[game].bonusCount) return false;
    auto& b = bands[game][slot * 2 + unsigned(engine)];
    auto& flags = b.purchased[bonus / 8];
    const unsigned bit = 1u << (bonus % 8);
    if (b.wallet < price || (flags & bit)) return false;
    b.wallet -= price;
    flags |= bit;
    modified = true;
    return true;
}

SaveStatus Saves::prepare(Setup& setup, unsigned game, unsigned slot, Career*& career) {
    career = nullptr;
    if (!ready || game >= games || !setup.songId || setup.mode > Mode::Coop ||
        !setup.rate.numerator || !setup.rate.denominator) return SaveStatus::Invalid;
    if (page.changed) return SaveStatus::Pending;
    Setup next = setup;
    page.size = page.selectedCount = 0;
    for (unsigned i = 0; i < next.count(); ++i) {
        auto& player = next.player[i];
        if (player.port >= 4 || (i && next.player[0].port == player.port) ||
            player.rules.engine > Engine::GH2 || player.difficulty > Difficulty::Expert ||
            player.part > Part::Bass) return SaveStatus::Invalid;
        player.profile = signedIn(player.port) ? ports[player.port] : 0;
        if (const auto* p = profile(player.profile)) {
            if (p->lefty) player.leftHanded = p->lefty == 2;
            if (p->speed) player.speedTenths = p->speed;
            if (p->length) player.highwayLength = p->length;
        }
        page.selected[i] = RecordKey::forSeat(next, i);
    }
    if (next.mode == Mode::Career) {
        const auto& p = next.player[0];
        if (!bandName(slot) ||
            !active.bind(plans[game], bands[game][slot * 2 + unsigned(p.rules.engine)]) ||
            !active.allows(next.songId, p.rules.engine, p.difficulty)) return SaveStatus::Invalid;
    }
    if (next.mode != Mode::Practice) {
        page.selectedCount = next.count();
        if (generation) {
            uint32_t found;
            const auto read = scan(current, found, false, nullptr, true);
            if (read != SaveStatus::Ok || found != generation) {
                page.size = page.selectedCount = 0;
                return read == SaveStatus::Corrupt ? read : SaveStatus::Io;
            }
        }
    }
    setup = next;
    if (next.mode == Mode::Career) career = &active;
    return SaveStatus::Ok;
}
} // namespace ghx
