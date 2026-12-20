#include "scene.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx {
namespace {
struct Chunk { uint32_t pack, offset, bytes, crc; };
struct Header {
    char tag[4];
    uint32_t bytes, crc, id, catalog, players, fonts, clear;
    track::CameraBox camera;
    Lighting lights;
};
struct Descriptor { Header h; Chunk parts[68]; };
static_assert(sizeof(Header) == 200 && sizeof(Chunk) == 16);
static_assert(sizeof(Label) == 32 && sizeof(Letter) == 32 && sizeof(Placement) == 36);

bool read(unsigned id, unsigned players, const Catalog& catalog, Descriptor& d) {
    char path[20];
    snprintf(path, sizeof(path), "D:\\%08X.GXS", id);
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    auto& h = d.h;
    const bool ok = fread(&h, 1, sizeof(h), f) == sizeof(h) &&
        !memcmp(h.tag, "GXS2", 4) && h.id == id && h.catalog == catalog.checksumValue() &&
        players <= 2 && h.players == players && h.fonts <= 64 && !(players && h.fonts) &&
        h.bytes == sizeof(h) + (3 + unsigned(players || h.fonts) + unsigned(players != 0) + h.fonts)*sizeof(Chunk) &&
        fread(d.parts, 1, h.bytes - sizeof(h), f) == h.bytes - sizeof(h) &&
        fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) return false;
    const auto crc = h.crc;
    h.crc = 0;
    if (checksum(&d, h.bytes) != crc) return false;
    for (unsigned i = 0; i < (h.bytes - sizeof(h))/sizeof(Chunk); ++i) {
        const Chunk& c = d.parts[i];
        if (!catalog.contains(c.pack, c.offset, c.bytes)) return false;
    }
    return true;
}

Extent extent(const Chunk& c, char (&path)[20]) {
    snprintf(path, sizeof(path), "D:\\%08u.GXP", c.pack);
    return {path, c.offset, c.bytes, c.crc};
}
}

SceneError Scene::load(const Catalog& catalog, Residency& memory, const VideoInfo& video,
                       unsigned id, unsigned players, MemoryUse& usage) {
    Descriptor d;
    if (!read(id, players, catalog, d)) return SceneError::Descriptor;
    const auto& h = d.h;
    const auto& limit = memory.limits();
    char paths[4][20];
    const ScenePart parts[] = {
        {extent(d.parts[0], paths[0]), memory.meshes(), limit.meshes},
        {extent(d.parts[1], paths[1]), memory.textures(), limit.textures},
        {extent(d.parts[2], paths[2]), memory.motion(), limit.motion}
    };
    if (stage.load(parts[0], parts[1], parts[2]) != StageLoad::Ready) return SceneError::Graphics;
    // Each bank loader has already checked its own embedded CRC. Also
    // require the exact bank the installer resolved for this scene.
    for (const auto& p : parts)
        if (static_cast<const uint32_t*>(p.arena)[7] != p.file.crc) return SceneError::Reference;
    auto& frame = highway.venue();
    frame = {};
    if (!h.camera.resolve(stage.nodeCount(), video, frame.camera)) return SceneError::Camera;
    frame.lights = h.lights;
    frame.clear = h.clear;
    usage = {};
    usage.scene = id;
    usage.meshes = parts[0].file.bytes;
    usage.textures = parts[1].file.bytes;
    usage.motion = parts[2].file.bytes + static_cast<const uint32_t*>(parts[2].arena)[6];
    usage.gameplay = limit.gameplay - memory.chartBytes();
    usage.scratch = limit.scratch;
    text.clear();
    fieldCount = 0;
    faceCount = h.fonts;
    menu = !players && !h.fonts;
    if (menu) return SceneError::None;
    const auto ui = extent(d.parts[3], paths[3]);
    if (players) {
        char path[20];
        auto* scratch = static_cast<uint8_t*>(memory.scratch());
        const unsigned used = highway.cues.load(extent(d.parts[4], path), scratch, limit.scratch,
                                                stage.nodeCount(), video);
        if (!used || used >= limit.scratch || !highway.cues.attach(stage, frame.lights, players))
            return SceneError::Layout;
        auto* items = reinterpret_cast<Placement*>(scratch + used);
        if (!highway.load(ui, items, (limit.scratch - used) / sizeof(Placement)) ||
            highway.players() != players) return SceneError::Layout;
    } else {
        // Metrics and localized strings share the end of the texture arena.
        auto reserve = [&](unsigned bytes) -> void* {
            const unsigned start = (usage.textures + 3) & ~3u;
            if (start > limit.textures || bytes > limit.textures - start) return nullptr;
            usage.textures = start + bytes;
            return memory.textures() + start;
        };
        for (unsigned i = 0; i < h.fonts; ++i) {
            char path[20];
            const auto font = extent(d.parts[4+i], path);
            void* at = reserve(font.bytes);
            if (!at) return SceneError::Memory;
            if (!fonts[i].load(font, at, font.bytes)) return SceneError::Font;
        }
        void* at = reserve(ui.bytes);
        if (!at) return SceneError::Memory;
        menu = true;
        for (unsigned i = 0; i < catalog.count(); ++i)
            if (catalog.campaigns()[i].game == id) menu = false;
        if (menu) {
            struct Table { char magic[4]; uint32_t bytes, crc, count; };
            static_assert(sizeof(Field) == 64);
            FILE* f = fopen(ui.path, "rb");
            if (!f) return SceneError::Layout;
            const bool ok = !fseek(f, long(ui.offset), SEEK_SET) && fread(at, 1, ui.bytes, f) == ui.bytes;
            fclose(f);
            auto& table = *static_cast<Table*>(at);
            if (!ok || ui.bytes < sizeof(Table) || memcmp(table.magic, "GXD1", 4) ||
                table.bytes != ui.bytes || table.crc != ui.crc || table.count > 128 ||
                sizeof(Table) + table.count*sizeof(Field) != ui.bytes) return SceneError::Layout;
            table.crc = 0;
            if (checksum(at, ui.bytes) != ui.crc) return SceneError::Layout;
            table.crc = ui.crc;
            fields = reinterpret_cast<const Field*>(&table + 1);
            fieldCount = table.count;
        } else if (!layout.load(ui, at, ui.bytes, fonts, h.fonts, stage)) return SceneError::Layout;
        constexpr unsigned lines = 128, bytes = lines * sizeof(Label);
        if (limit.scratch <= bytes) return SceneError::Memory;
        auto* labels = static_cast<Label*>(memory.scratch());
        text = Lettering(labels, lines, reinterpret_cast<Letter*>(labels + lines),
                         (limit.scratch - bytes) / sizeof(Letter));
    }
    return SceneError::None;
}

bool Scene::compose(const MenuValues& values, const Setlist& list, const Saves& saves) {
    text.clear();
    SongInfo song{};
    list.read(list.cursor(), song);
    for (unsigned i = 0; i < fieldCount; ++i) {
        const auto& field = fields[i];
        const unsigned n = field.index;
        const char* value = nullptr;
        char number[16];
        switch (field.type) {
        case 0: value = values.input; break;
        case 1: value = saves.bandName(n); break;
        case 2: if (const auto* p = saves.profile(n)) value = p->name; break;
        case 3: value = song.title; break;
        case 4: value = song.artist; break;
        case 9: value = values.offer.song.title; break;
        case 10: value = values.offer.song.artist; break;
        case 11: case 12: case 13: case 14: {
            const auto& item = values.offer;
            if (!item.count && (field.type == 11 || field.type == 13)) continue;
            const unsigned numbers[] = {item.song.price, item.wallet, item.index + 1, item.count};
            snprintf(number, sizeof(number), "%u", numbers[field.type - 11]);
            value = number;
            break;
        }
        case 15: value = saves.bandName(values.offer.pick.slot); break;
        case 5: case 6: case 7: case 8: {
            if (n >= values.players) continue;
            const auto& result = values.results[n];
            const unsigned numbers[] = {result.score, result.stars, result.longestStreak,
                result.notes ? unsigned(uint64_t(result.hits) * 100 / result.notes) : 0};
            snprintf(number, sizeof(number), "%u", numbers[field.type-5]);
            value = number;
            break;
        }
        default: return false;
        }
        Caption c{};
        if (!field.caption.resolve(c, fonts, faceCount, stage)) return false;
        if (value && !text.add(c.style, c.x, c.z, value)) return false;
    }
    return true;
}
} // namespace ghx
