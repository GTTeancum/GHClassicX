#pragma once

#include "concert.h"

namespace ghx {
struct Pick {
    unsigned game, row, slot;
    bool allAccess;
};

struct SongInfo {
    uint64_t id;
    const char *symbol, *title, *artist, *tier;
    uint32_t price, lanes;
    Access access;
    bool store;
    Preview preview;
};

enum class OfferState { Empty, Available, Owned, Insufficient };
struct Offer {
    SongInfo song{};
    Pick pick{};
    unsigned wallet = 0, index = 0, count = 0;
    OfferState state = OfferState::Empty;
};

// Metadata stays in one caller-owned allocation across scene changes.
// Row indices are local to the displayed setlist, independent of menu theme.
class Catalog {
public:
    Catalog() = default;
    Catalog(const Catalog&) = delete;
    Catalog& operator=(const Catalog&) = delete;
    bool load(void* arena, unsigned capacity);
    unsigned count() const { return games; }
    unsigned bytes() const { return resident; }
    unsigned checksumValue() const { return fingerprint; }
    bool contains(unsigned pack, unsigned offset, unsigned length) const;
    const Campaign* campaigns() const { return plans; }
    const char* name(unsigned game) const;
    unsigned rows(unsigned game) const;
    bool describe(const Saves& saves, Pick pick, SongInfo& out, Mode mode = Mode::Quickplay) const;
    bool resolveParts(Pick pick, Setup& setup) const;
    bool buy(Saves& saves, Pick pick, Engine engine) const;
    bool offer(const Saves& saves, unsigned game, unsigned slot, Engine engine,
               unsigned index, Offer& out) const;
    LoadError start(Concert& concert, Pick pick, Setup setup,
                    void* chart, unsigned chartBytes, void* streams, unsigned streamBytes) const;
private:
    friend class Setlist;
    bool metadata(Pick pick, SongInfo& out, Mode mode = Mode::Quickplay) const;
    struct Game {
        uint32_t id, label, first, count, career, bonus, venue, tiers, encores, starting;
        uint32_t playable[4], stars[4][5];
    };
    struct Chunk { uint32_t pack, offset, bytes, crc; };
    struct Arrangement { uint32_t lanes; Chunk chart, audio; };
    struct Track {
        uint32_t symbol, title, artist, price, hopo, previewFirst, previewLimit;
        Arrangement solo, coop, versus;
        const Arrangement& select(Mode mode) const {
            if (mode == Mode::FaceOff || mode == Mode::ProFaceOff) return versus;
            return mode == Mode::Coop ? coop : solo;
        }
    };
    Campaign plans[4]{};
    const Game* lists = nullptr;
    const Track* tracks = nullptr;
    const uint64_t* ids = nullptr;
    const uint32_t* labels = nullptr;
    const char* strings = nullptr;
    const uint32_t* sizes = nullptr;
    unsigned games = 0, resident = 0, packs = 0, fingerprint = 0;
};
} // namespace ghx
