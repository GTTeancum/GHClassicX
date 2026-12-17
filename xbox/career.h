#pragma once

#include "song.h"

namespace ghx {

// Installed song IDs identify the game and chart variant, including 360
// versions of PS2 songs. The order follows the game's career setlist.
struct Venue {
    uint16_t first, count;
    uint16_t required[4];
    uint32_t award[4];
};

struct Campaign {
    uint32_t game;
    const uint64_t* songs;
    const Venue* venues;
    uint16_t songCount, venueCount;
    uint16_t playable[4]; // the last venue may be absent on Easy
    bool encores;
    uint32_t starting;
    uint32_t stars[4][5]; // incremental payout for each new star
    uint16_t bonusCount = 0; // store IDs follow the career IDs in songs
    bool valid() const;
};

struct SongHistory {
    uint8_t stars[4]; // earned on this difficulty, not inferred from higher ones
    uint8_t paid[4];
    uint8_t fullCombos;
};

struct Band {
    uint32_t game;
    Engine engine;
    uint8_t slot, started;
    uint32_t wallet;
    SongHistory* history;
    uint8_t* venuePaid;
    uint16_t songs, venues;
    uint8_t* purchased = nullptr;
};

struct Award {
    uint32_t cash;
    bool firstPass, encoreOpened, venuePassed, careerWon;
};

enum class Access : uint8_t { Hidden, LockedEncore, Playable };

class Career {
public:
    // Storage is owned by the loaded band save. An initialized empty band
    // has zeroed history, venuePaid, started and wallet.
    bool bind(const Campaign& campaign, Band& band);
    bool allows(uint64_t song, Engine engine, Difficulty difficulty) const;
    Access access(uint16_t index, Difficulty difficulty) const;
    bool complete(uint64_t song, Engine engine, Difficulty difficulty,
                  const SongResult& result, Award& award);
    unsigned progress() const;
    bool won(Difficulty difficulty) const;
    // Quickplay shares access across bands and note engines, but never
    // pools passes from separate bands to satisfy an encore requirement.
    static Access quickplay(const Campaign& plan, const Band* bands, unsigned count,
                            uint16_t song, bool allAccess);
private:
    const Campaign* plan = nullptr;
    Band* band = nullptr;
    int lookup(uint64_t song) const;
    unsigned passed(unsigned venue, unsigned difficulty) const;
    bool cleared(unsigned venue, unsigned difficulty) const;
    bool open(unsigned venue, unsigned difficulty) const;
};
} // namespace ghx
