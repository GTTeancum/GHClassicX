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
        !memcmp(h.tag, "GXS1", 4) && h.id == id && h.catalog == catalog.checksumValue() &&
        players <= 2 && h.players == players && h.fonts <= 64 && (players ? !h.fonts : h.fonts) &&
        h.bytes == sizeof(h) + (4 + h.fonts)*sizeof(Chunk) &&
        fread(d.parts, sizeof(Chunk), 4 + h.fonts, f) == 4 + h.fonts &&
        fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok) return false;
    const auto crc = h.crc;
    h.crc = 0;
    if (checksum(&d, h.bytes) != crc) return false;
    for (unsigned i = 0; i < 4 + h.fonts; ++i) {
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
    const auto ui = extent(d.parts[3], paths[3]);
    usage = {};
    usage.scene = id;
    usage.meshes = parts[0].file.bytes;
    usage.textures = parts[1].file.bytes;
    usage.motion = parts[2].file.bytes + static_cast<const uint32_t*>(parts[2].arena)[6];
    usage.gameplay = limit.gameplay - memory.chartBytes();
    usage.scratch = limit.scratch;
    if (players) {
        auto* items = static_cast<Placement*>(memory.scratch());
        if (!highway.load(ui, items, limit.scratch / sizeof(Placement)) ||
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
        if (!layout.load(ui, at, ui.bytes, fonts, h.fonts, stage)) return SceneError::Layout;
        constexpr unsigned lines = 128, bytes = lines * sizeof(Label);
        if (limit.scratch <= bytes) return SceneError::Memory;
        auto* labels = static_cast<Label*>(memory.scratch());
        text = Lettering(labels, lines, reinterpret_cast<Letter*>(labels + lines),
                         (limit.scratch - bytes) / sizeof(Letter));
    }
    return SceneError::None;
}
} // namespace ghx
