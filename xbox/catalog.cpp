#include "catalog.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx {
namespace {
struct Header {
    char tag[4];
    uint32_t bytes, games, tracks, venues, packs, pool, crc;
};
static_assert(sizeof(Header) == 32 && sizeof(Venue) == 28);

constexpr Mode versionFor(Mode mode, Part part) {
    if (mode == Mode::FaceOff || mode == Mode::ProFaceOff) return mode;
    return part == Part::Guitar ? mode : Mode::Coop;
}

constexpr bool resolve(uint32_t lanes, Difficulty level, Part& part, bool alternate) {
    if (part > Part::Bass || level > Difficulty::Expert) return false;
    const unsigned bit = 4 * unsigned(part) + unsigned(level);
    if (lanes & (1u << bit)) return true;
    // Guitar and co-op guitar share one plane. Rhythm and bass share the other.
    if (!alternate || !(lanes & (1u << (bit ^ 4)))) return false;
    part = Part(unsigned(part) ^ 1);
    return true;
}

constexpr bool checkParts() {
    Part lead = Part::CoopGuitar, second = Part::Bass;
    return !resolve(0x408, Difficulty::Expert, lead, false) &&
           resolve(0x408, Difficulty::Expert, lead, true) && lead == Part::Guitar &&
           resolve(0x408, Difficulty::Hard, second, true) && second == Part::Rhythm &&
           !resolve(0x408, Difficulty::Expert, second, true) &&
           resolve(0xffff, Difficulty::Hard, second, true) && second == Part::Rhythm &&
           versionFor(Mode::Practice, Part::Bass) == Mode::Coop &&
           versionFor(Mode::FaceOff, Part::Bass) == Mode::FaceOff;
}
static_assert(checkParts());
}

bool Catalog::load(void* arena, unsigned capacity) {
    static_assert(sizeof(Game) == 136 && sizeof(Track) == 136);
    if (games || !arena || (uintptr_t(arena) & 7) || capacity < sizeof(Header)) return false;
    auto* raw = static_cast<uint8_t*>(arena);
    FILE* f = fopen("D:\\00000000.GXL", "rb");
    if (!f) return false;
    auto& h = *reinterpret_cast<Header*>(raw);
    const bool ok = fread(raw, 1, sizeof(h), f) == sizeof(h) && !memcmp(h.tag, "GXL3", 4) &&
        h.bytes >= sizeof(h) && h.bytes <= capacity && h.bytes <= INT32_MAX &&
        fread(raw + sizeof(h), 1, h.bytes - sizeof(h), f) == h.bytes - sizeof(h) &&
        fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok || !h.games || h.games > 4 || !h.packs || h.packs > 99999999 || !h.pool ||
        sizeof(h) + uint64_t(h.tracks) * (8 + sizeof(Track)) + uint64_t(h.games) * sizeof(Game) +
        uint64_t(h.venues) * (sizeof(Venue) + 4) + uint64_t(h.packs) * 4 + h.pool != h.bytes)
        return false;
    const uint32_t crc = h.crc;
    h.crc = 0;
    const bool intact = checksum(raw, h.bytes) == crc;
    h.crc = crc;
    if (!intact) return false;
    ids = reinterpret_cast<const uint64_t*>(raw + sizeof(h));
    lists = reinterpret_cast<const Game*>(ids + h.tracks);
    tracks = reinterpret_cast<const Track*>(lists + h.games);
    const auto* venues = reinterpret_cast<const Venue*>(tracks + h.tracks);
    labels = reinterpret_cast<const uint32_t*>(venues + h.venues);
    sizes = labels + h.venues;
    strings = reinterpret_cast<const char*>(sizes + h.packs);
    if (strings[0] || strings[h.pool - 1]) return false;
    auto text = [&](unsigned offset) {
        return offset && offset < h.pool && !strings[offset - 1] && strings[offset];
    };
    auto valid = [&](const Chunk& c) {
        return c.pack < h.packs && !(c.offset & 4095) && c.bytes &&
               c.offset < sizes[c.pack] && c.bytes <= sizes[c.pack] - c.offset;
    };
    for (unsigned i = 0; i < h.packs; ++i)
        if (!sizes[i] || sizes[i] > INT32_MAX) return false;
    unsigned first = 0, tier = 0;
    for (unsigned g = 0; g < h.games; ++g) {
        const Game& game = lists[g];
        if (!game.id || !text(game.label) || game.first != first || game.venue != tier ||
            game.count > UINT16_MAX || game.count > h.tracks - first ||
            game.career > game.count || game.bonus > game.count - game.career ||
            game.tiers > UINT16_MAX || game.tiers > h.venues - tier || game.encores > 1)
            return false;
        for (unsigned j = 0; j < g; ++j) if (lists[j].id == game.id) return false;
        auto& plan = plans[g];
        plan = {game.id, ids + first, venues + tier, uint16_t(game.career), uint16_t(game.tiers),
                {}, bool(game.encores), game.starting, {}, uint16_t(game.bonus)};
        for (unsigned d = 0; d < 4; ++d) {
            if (game.playable[d] > game.tiers) return false;
            plan.playable[d] = uint16_t(game.playable[d]);
        }
        memcpy(plan.stars, game.stars, sizeof(plan.stars));
        if (!plan.valid()) return false;
        for (unsigned i = 0; i < game.tiers; ++i) if (!text(labels[tier + i])) return false;
        for (unsigned j = 0; j < game.count; ++j) {
            const auto& t = tracks[first + j];
            if (!ids[first + j] || !text(t.symbol) || !text(t.title) || (t.artist && !text(t.artist)) ||
                ((t.previewFirst || t.previewLimit) && t.previewFirst >= t.previewLimit) ||
                (t.price && (j < game.career || j >= game.career + game.bonus))) return false;
            const Arrangement* versions[] = {&t.solo, &t.coop, &t.versus};
            for (const auto* v : versions)
                if (!v->lanes || v->lanes > UINT16_MAX || !valid(v->chart) || !valid(v->audio))
                    return false;
        }
        tier += game.tiers;
        first += game.count;
    }
    if (first != h.tracks || tier != h.venues) return false;
    games = h.games;
    packs = h.packs;
    resident = h.bytes;
    fingerprint = crc;
    return true;
}

bool Catalog::contains(unsigned pack, unsigned offset, unsigned length) const {
    return pack < packs && !(offset & 4095) && length && offset < sizes[pack] &&
           length <= sizes[pack] - offset;
}

const char* Catalog::name(unsigned game) const {
    return game < games ? strings + lists[game].label : nullptr;
}

unsigned Catalog::rows(unsigned game) const {
    return game < games ? lists[game].count : 0;
}

bool Catalog::metadata(Pick pick, SongInfo& out, Mode mode) const {
    if (pick.row >= rows(pick.game)) return false;
    const auto& list = lists[pick.game];
    const unsigned index = list.first + pick.row;
    const auto& t = tracks[index];
    const char* tier = nullptr;
    if (pick.row < list.career) {
        const auto* venues = plans[pick.game].venues;
        unsigned i = 0;
        while (i + 1 < list.tiers && venues[i+1].first <= pick.row) ++i;
        tier = strings + labels[list.venue + i];
    }
    const bool extra = pick.row >= list.career + list.bonus;
    const auto& music = t.solo.audio;
    out = {ids[index], strings + t.symbol, strings + t.title, strings + t.artist, tier,
           t.price, t.select(mode).lanes, Access::Playable, !extra && pick.row >= list.career,
           {ids[index], music.pack, music.offset, music.bytes, t.previewFirst, t.previewLimit}};
    return true;
}

bool Catalog::describe(const Saves& saves, Pick pick, SongInfo& out, Mode mode) const {
    if (!saves.ready || saves.plans != plans || !metadata(pick, out, mode)) return false;
    if (out.tier || out.store) out.access = saves.access(pick.game, pick.row, pick.allAccess);
    return true;
}

bool Catalog::offer(const Saves& saves, unsigned game, unsigned slot, Engine engine,
                    unsigned index, Offer& out) const {
    out = {};
    if (!saves.ready || saves.plans != plans || game >= games) return false;
    const auto* band = saves.band(game, slot, engine);
    if (!band) return false;
    const auto& list = lists[game];
    out.wallet = band->wallet;
    out.count = list.bonus;
    out.pick = {game, list.career, slot, false};
    if (!out.count) return true;
    if (index >= out.count) return false;
    out.index = index;
    out.pick.row += index;
    if (!metadata(out.pick, out.song) || !out.song.store) return false;
    // Quickplay pools unlocks across bands. The shop has its own per-wallet receipt.
    const bool owned = band->purchased[index / 8] & (1u << (index % 8));
    out.state = owned ? OfferState::Owned : out.wallet < out.song.price ?
                OfferState::Insufficient : OfferState::Available;
    return true;
}

bool Catalog::buy(Saves& saves, Pick pick, Engine engine) const {
    SongInfo info;
    return !pick.allAccess && describe(saves, pick, info) && info.store &&
           saves.purchase(pick.game, pick.slot, engine, pick.row - lists[pick.game].career, info.price);
}

bool Catalog::resolveParts(Pick pick, Setup& setup) const {
    if (pick.row >= rows(pick.game) || setup.mode > Mode::Coop) return false;
    const auto& track = tracks[lists[pick.game].first + pick.row];
    const auto lanes = track.select(versionFor(setup.mode, setup.player[0].part)).lanes;
    Part parts[2]{};
    for (unsigned i = 0; i < setup.count(); ++i) {
        const auto& p = setup.player[i];
        parts[i] = p.part;
        if (!resolve(lanes, p.difficulty, parts[i], setup.mode == Mode::Coop && p.alternatePart))
            return false;
    }
    if (setup.mode == Mode::Coop && (parts[0] <= Part::CoopGuitar) == (parts[1] <= Part::CoopGuitar))
        return false;
    for (unsigned i = 0; i < setup.count(); ++i) setup.player[i].part = parts[i];
    return true;
}

LoadError Catalog::start(Concert& concert, Pick pick, Setup setup, void* chart,
                         unsigned chartBytes, void* streams, unsigned streamBytes) const {
    SongInfo info;
    if (!describe(concert.storage(), pick, info)) return LoadError::Selection;
    if (setup.mode == Mode::Career) {
        if (!info.tier || pick.allAccess) return LoadError::Selection;
        // Saves::prepare checks the chosen band's own difficulty and engine.
    } else if (info.access != Access::Playable) return LoadError::Selection;
    const auto& track = tracks[lists[pick.game].first + pick.row];
    setup.songId = info.id;
    if (!resolveParts(pick, setup)) return LoadError::Selection;
    const auto& arrangement = track.select(versionFor(setup.mode, setup.player[0].part));
    for (unsigned i = 0; i < setup.count(); ++i) {
        auto& p = setup.player[i];
        p.rules.hopoThreshold = track.hopo;
    }
    const auto& audio = arrangement.audio;
    const auto& midi = arrangement.chart;
    char chartPath[20], audioPath[20];
    // Both streams open their file handles synchronously in Concert::load.
    snprintf(chartPath, sizeof(chartPath), "D:\\%08u.GXP", midi.pack);
    snprintf(audioPath, sizeof(audioPath), "D:\\%08u.GXP", audio.pack);
    return concert.load(setup, {chartPath, midi.offset, midi.bytes, midi.crc},
                        {audioPath, audio.offset, audio.bytes, audio.crc}, pick.game, pick.slot,
                        chart, chartBytes, streams, streamBytes);
}
} // namespace ghx
