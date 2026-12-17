#pragma once

#include "career.h"
#include "records.h"

namespace ghx {
enum class SaveStatus : uint8_t {
    Ok, New, Recovered, Corrupt, Incompatible, Io, Memory, Invalid, Pending
};

struct Profile {
    char name[32];
    uint16_t speed, length; // zero inherits the current settings
    uint8_t lefty; // inherit, right, left
    uint8_t reserved[3];
};

// Bind once to installed campaign tables and a permanent history arena.
// All disk access happens during menu/loading transitions. Keep this object
// alive for the lifetime of Concert, which references its score page.
class Saves {
public:
    Saves() = default;
    Saves(const Saves&) = delete;
    Saves& operator=(const Saves&) = delete;
    static uint32_t bytes(const Campaign* games, unsigned count);
    SaveStatus open(const Campaign* games, unsigned count, void* arena, unsigned capacity);
    SaveStatus commit();
    bool pending() const { return modified || page.changed; }
    Records& records() { return page; }
    const Profile* profile(unsigned id) const;
    bool edit(unsigned id, const Profile& value);
    bool erase(unsigned id);
    bool signIn(unsigned port, unsigned id);
    void signOut(unsigned port);
    bool signedIn(unsigned port) const { return port < 4 && ports[port] != 255; }
    const char* bandName(unsigned slot) const;
    bool nameBand(unsigned slot, const char* name);
    bool eraseBand(unsigned slot);
    Access access(unsigned game, uint16_t song, bool allAccess) const;
    const Band* band(unsigned game, unsigned slot, Engine engine) const;
    // Applies session-only sign-ins to a fresh copy of the menu selection.
    SaveStatus prepare(Setup& setup, unsigned game, unsigned slot, Career*& career);
private:
    friend class Catalog;
    friend class Setlist;
    bool purchase(unsigned game, unsigned slot, Engine engine, unsigned bonus, uint32_t price);
    static constexpr unsigned maxGames = 4, slots = 8;
    struct Account {
        uint32_t wallet;
        uint8_t started, reserved[3];
    };
    struct Directory {
        uint64_t lastSong[maxGames];
        uint32_t campaign, shown;
        Profile people[7];
        char names[slots][32];
        Account accounts[maxGames][slots * 2];
    } directory{};
    const Campaign* plans = nullptr;
    unsigned games = 0;
    uint8_t* history = nullptr;
    unsigned length = 0;
    Band bands[maxGames][slots * 2]{};
    Career active;
    uint8_t ports[4]{255, 255, 255, 255};
    Record rows[2]{};
    Records page{rows, 0, 2};
    uint32_t catalog = 0, generation = 0;
    unsigned current = 0, deleted = 0;
    bool modified = false, ready = false;
    bool restore();
    struct Stream;
    SaveStatus scan(unsigned file, uint32_t& sequence, bool load, Stream* copy, bool select);
};
} // namespace ghx
