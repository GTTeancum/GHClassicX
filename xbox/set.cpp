#include "set.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx {
bool CrowdRules::valid(uint8_t count) const {
    if (!(minimum < lose && lose <= initial && initial <= maximum) || count > 2)
        return false;
    const float range = maximum - minimum;
    if (!(range > 0 && range <= 3.40282346e38f)) return false;
    for (uint8_t i = 0; i < count; ++i) {
        const auto& p = player[i];
        if (!(p.hit > 0 && p.hit <= range && p.poweredHit > 0 && p.poweredHit <= range &&
              p.miss < 0 && p.miss >= -range && p.pass < 0 && p.pass >= -range))
            return false;
    }
    return true;
}

namespace {
bool textIs(const Chart& chart, const Event& event, const char* token) {
    uint32_t size;
    const uint8_t* text = chart.payload(event, size);
    while (size && text[size - 1] == 0) --size;
    return size == strlen(token) && !memcmp(text, token, size);
}

bool sameLane(const PlayerSetup& a, const PlayerSetup& b) {
    return a.part == b.part && a.difficulty == b.difficulty &&
           a.rules.engine == b.rules.engine && a.rules.hopoThreshold == b.rules.hopoThreshold;
}

bool selectable(const Setup& config) {
    if (!config.easySpeed || !config.hardSpeed) return false;
    if (!config.rate.numerator || !config.rate.denominator || config.mode > Mode::Coop) return false;
    if (config.hasMeter() && !config.crowd.valid(config.count())) return false;
    for (unsigned i = 0; i < config.count(); ++i) {
        const PlayerSetup& p = config.player[i];
        if (p.port >= 4 || p.difficulty > Difficulty::Expert || p.part > Part::Bass ||
            p.rules.engine > Engine::GH2 || !p.scoring.valid()) return false;
    }
    return config.count() == 1 || config.player[0].port != config.player[1].port;
}
}

SetError Set::load(const char* path, uint32_t offset, uint32_t bytes,
                   void* storage, uint32_t capacity, const Setup& config, uint32_t chartCrc) {
    residentBytes = sections = finish = lines = 0;
    markers = nullptr;
    source = {};
    if (!selectable(config)) return SetError::InvalidSetup;
    if (!path || offset > INT32_MAX || bytes > INT32_MAX - offset) return SetError::File;
    if (!storage || (reinterpret_cast<uintptr_t>(storage) & 3) || bytes > capacity)
        return SetError::Capacity;
    // Loading only. No disk access in update or seek.
    FILE* file = fopen(path, "rb");
    if (!file) return SetError::File;
    const bool read = !fseek(file, long(offset), SEEK_SET) && fread(storage, 1, bytes, file) == bytes;
    fclose(file);
    if (!read) return SetError::File;
    if (checksum(storage, bytes) != chartCrc || !source.bind(storage, bytes)) return SetError::Chart;
    setup = config;
    const SetError status = index(storage, capacity, bytes);
    if (status != SetError::None) {
        source = {};
        sections = finish = 0;
    }
    return status;
}

SetError Set::index(void* storage, uint32_t capacity, uint32_t bytes) {
    int stage = -1;
    for (uint32_t i = 0; i < source.count; ++i) {
        const Event& e = source.events[i];
        if (e.status == 0xff && e.meta == 3 && textIs(source, e, "EVENTS")) {
            stage = e.track;
            break;
        }
    }
    uint32_t used = (bytes + 3u) & ~3u;
    if (used > capacity) return SetError::Capacity;
    auto* base = static_cast<uint8_t*>(storage);
    markers = reinterpret_cast<Section*>(base + used);
    for (uint32_t i = 0; i < source.count; ++i) {
        const Event& e = source.events[i];
        if (e.track != stage || e.status != 0xff || e.meta != 1) continue;
        if (textIs(source, e, "[end]") || textIs(source, e, "end")) {
            finish = e.sample;
            break;
        }
        uint32_t n;
        const uint8_t* text = source.payload(e, n);
        while (n && !text[n - 1]) --n;
        if (n <= 10 || memcmp(text, "[section ", 9) || text[n - 1] != ']') continue;
        if (sections && markers[sections - 1].sample == e.sample) continue;
        if (capacity - used < sizeof(Section)) return SetError::Capacity;
        markers[sections++] = {e.sample, text + 9, n - 10};
        used += sizeof(Section);
    }
    if (!finish) return SetError::MissingEnd;
    for (uint8_t i = 0; i < setup.count(); ++i) {
        const PlayerSetup& p = setup.player[i];
        Lane lane{};
        if (i && sameLane(p, setup.player[0])) lane = players[0].lane;
        else {
            auto* gems = reinterpret_cast<Gem*>(base + used);
            switch (loadLane(source, p.part, p.difficulty, p.rules, gems,
                             (capacity - used) / sizeof(Gem), lane)) {
            case LoadResult::Capacity: return SetError::Capacity;
            case LoadResult::MissingPart: return SetError::MissingPart;
            case LoadResult::InvalidNotes: return SetError::InvalidNotes;
            case LoadResult::Empty: return SetError::Empty;
            case LoadResult::Ready: break;
            }
            used += lane.count * sizeof(Gem);
        }
        if (lane.gems[lane.count - 1].sample > finish) return SetError::InvalidNotes;
        const uint8_t mask = setup.mode == Mode::FaceOff ? uint8_t(1u << i) : 3;
        players[i] = {lane, p.rules, p.sink, p.syncSamples, mask, p.scoring};
    }
    // Generate beat lines once. The integral clock is in 1/256 ticks so
    // signatures with a denominator up to 256 do not lose fractional ticks.
    grid = reinterpret_cast<Beat*>(base + used);
    const uint64_t denominator = uint64_t(source.division) * 256 * 125;
    uint64_t next = 0, anchor = 0, elapsed = 0, step = source.division * 256u;
    uint32_t tempo = 500000, numerator = 4, beat = 0;
    for (uint32_t i = 0; i <= source.count; ++i) {
        const Event* e = i < source.count ? source.events + i : nullptr;
        if (e && (e->track || e->status != 255 || (e->meta != 81 && e->meta != 88))) continue;
        const uint64_t boundary = e ? uint64_t(e->tick) * 256 : UINT64_MAX;
        while (next < boundary) {
            const uint64_t units = elapsed + (next - anchor) * tempo;
            // 48000/1000000 reduces to 6/125. Avoid overflow on long songs.
            if (units > (UINT64_MAX - denominator / 2) / 6) return SetError::Chart;
            const uint64_t sample = (units * 6 + denominator / 2) / denominator;
            if (sample >= finish) break;
            if (capacity - used < sizeof(Beat)) return SetError::Capacity;
            grid[lines++] = {uint32_t(sample), !beat};
            used += sizeof(Beat);
            next += step;
            beat = (beat + 1) % numerator;
        }
        if (!e || e->sample >= finish) break;
        elapsed += (boundary - anchor) * tempo;
        anchor = boundary;
        uint32_t size;
        const auto* p = source.payload(*e, size);
        if (e->meta == 81 && size >= 3) {
            const unsigned value = (p[0] << 16) | (p[1] << 8) | p[2];
            if (value) tempo = value;
        } else if (e->meta == 88 && size >= 2 && p[0] && p[1] <= 8) {
            numerator = p[0];
            step = (uint64_t(source.division) * 1024) >> p[1];
            next = anchor;
            beat = 0;
        }
    }
    for (unsigned i = 0; i < setup.count(); ++i) {
        const unsigned size = (players[i].lane.count + 7) / 8;
        if (size > capacity - used) return SetError::Capacity;
        hits[i] = base + used;
        used += size;
    }
    residentBytes = used;
    return SetError::None;
}
} // namespace ghx
