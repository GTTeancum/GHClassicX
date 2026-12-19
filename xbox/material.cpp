#include "material.h"
#include "checksum.h"

#include <pbkit/pbkit.h>
#include <stdio.h>
#include <string.h>
#include <xboxkrnl/xboxkrnl.h>

namespace ghx {
namespace {
struct Header {
    char magic[4];
    uint32_t length, textures, passes, table, imageSize, passSize, crc;
};
static_assert(sizeof(Header) == 32);
constexpr unsigned argb = NV097_SET_TEXTURE_FORMAT_COLOR_SZ_A8R8G8B8;
constexpr unsigned bc1 = NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT1_A1R5G5B5;
constexpr unsigned bc3 = NV097_SET_TEXTURE_FORMAT_COLOR_L_DXT45_A8R8G8B8;

bool dimension(unsigned logical, unsigned allocated) {
    return allocated && allocated <= 4096 && !(allocated & (allocated - 1)) &&
           logical > allocated / 2 && logical <= allocated;
}

bool checkImage(const Image& t, unsigned previous, unsigned size) {
    unsigned w = t.allocatedWidth, h = t.allocatedHeight;
    if (!dimension(t.width, w) || !dimension(t.height, h) ||
        !t.levels || t.levels > 13 || (t.format != argb && t.format != bc1 && t.format != bc3) ||
        t.offset != ((previous + 127) & ~127u) || t.offset > size || t.bytes > size - t.offset)
        return false;
    unsigned total = 0;
    for (unsigned i = 0; i < t.levels; ++i) {
        if (t.format == argb) total += w * h * 4;
        else {
            if (w < 4 || h < 4) return false;
            total += w * h / (t.format == bc1 ? 2 : 1);
        }
        if (w == 1 && h == 1 && i + 1 != t.levels) return false;
        if (w > 1) w >>= 1;
        if (h > 1) h >>= 1;
    }
    return total == t.bytes;
}

void sample(uint32_t*& p, const Image* t, uint32_t base, unsigned flags) {
    p = pb_push1(p, NV097_SET_SHADER_STAGE_PROGRAM,
                 t ? NV097_SET_SHADER_STAGE_PROGRAM_STAGE0_2D_PROJECTIVE : 0);
    if (!t) {
        p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0, 0);
        return;
    }
    const unsigned format = 0x2au | (t->format << 8) | (t->levels << 16) |
        (unsigned(__builtin_ctz(t->allocatedWidth)) << 20) |
        (unsigned(__builtin_ctz(t->allocatedHeight)) << 24);
    const unsigned control = NV097_SET_TEXTURE_CONTROL0_ENABLE | ((t->levels - 1) << 14);
    const unsigned wrap = flags & Pass::Wrap ? 0x30101 : 0x30303;
    p = pb_push4(p, NV097_SET_TEXTURE_OFFSET, base + t->offset, format, wrap, control);
    const unsigned filter = flags & Pass::Nearest ? 0x01012000 :
                            t->levels > 1 ? 0x02062000 : 0x02022000;
    p = pb_push1(p, NV097_SET_TEXTURE_FILTER, filter);
}

// Each byte selects a register, component and input mapping. Route AB+CD
// to spare0, then use it for both final colour and alpha.
void combine(uint32_t*& p, bool texture, unsigned flags) {
    constexpr unsigned primary = 4, tex = 8, one = 0x20, spare = 12, factor = 1;
    const unsigned a = texture ? tex : primary;
    const unsigned b = texture && !(flags & Pass::Decal) ? primary : one;
    const bool highlight = flags & Pass::Highlight;
    const unsigned input = (a << 24) | (b << 16) | (highlight ? (factor << 8) | one : 0);
    const unsigned alpha = (texture ? tex : one) << 24 |
        ((flags & (Pass::Decal | Pass::Highlight) ? one : primary) << 16) |
        (highlight ? (factor << 8) | one : 0) | 0x10101010u;
    if (highlight) p = pb_push1(p, NV097_SET_COMBINER_FACTOR0,
                                flags & Pass::Intensify ? 0x08020202 : 0x08040404);
    p = pb_push1(p, NV097_SET_COMBINER_CONTROL, 1);
    p = pb_push1(p, NV097_SET_COMBINER_COLOR_ICW, input);
    p = pb_push1(p, NV097_SET_COMBINER_ALPHA_ICW, alpha);
    const unsigned scale = flags & Pass::Intensify ? 2u << 15 : 0;
    p = pb_push1(p, NV097_SET_COMBINER_COLOR_OCW, (spare << 8) | scale);
    p = pb_push1(p, NV097_SET_COMBINER_ALPHA_OCW, spare << 8);
    p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW0, spare);
    p = pb_push1(p, NV097_SET_COMBINER_SPECULAR_FOG_CW1,
                 (spare << 8) | NV097_SET_COMBINER_SPECULAR_FOG_CW1_G_ALPHA);
}

void raster(uint32_t*& p, const Pass& m) {
    // Milo's depth range is reversed. Clear depth and stencil to zero.
    constexpr unsigned always = NV097_SET_DEPTH_FUNC_V_ALWAYS;
    constexpr unsigned gequal = NV097_SET_DEPTH_FUNC_V_GEQUAL;
    constexpr unsigned depth[] = {always, NV097_SET_DEPTH_FUNC_V_GREATER, gequal, always, gequal};
    const bool write = m.depth != 0 && m.depth != 2;
    p = pb_push1(p, NV097_SET_DEPTH_FUNC, depth[m.depth]);
    p = pb_push1(p, NV097_SET_DEPTH_MASK, write);
    const bool cut = (m.flags & (Pass::Cut | Pass::CutHalf)) || (m.blend == 3 && !write);
    p = pb_push1(p, NV097_SET_ALPHA_TEST_ENABLE, cut);
    if (cut) p = pb_push2(p, NV097_SET_ALPHA_FUNC, gequal, m.flags & Pass::CutHalf ? 128 : 2);
    // Stencil bit zero tracks the original framebuffer's alpha bit.
    const bool test = m.flags & Pass::TestDest;
    p = pb_push3(p, NV097_SET_STENCIL_FUNC, test ? NV097_SET_DEPTH_FUNC_V_EQUAL : always,
                 test ? 0 : 1, 1);
    p = pb_push1(p, NV097_SET_STENCIL_OP_ZPASS, m.flags & Pass::WriteAlpha ?
                 NV097_SET_STENCIL_OP_V_ZERO : test ? NV097_SET_STENCIL_OP_V_INCRSAT :
                 NV097_SET_STENCIL_OP_V_REPLACE);
    p = pb_push1(p, NV097_SET_COLOR_MASK, m.blend ? 0x01010101 : 0);
    p = pb_push1(p, NV097_SET_BLEND_ENABLE, m.blend >= 2);
    if (m.blend >= 2) {
        const bool srcAlpha = m.blend == 3 || m.blend == 4;
        p = pb_push2(p, NV097_SET_BLEND_FUNC_SFACTOR,
                     srcAlpha ? NV097_SET_BLEND_FUNC_SFACTOR_V_SRC_ALPHA : NV097_SET_BLEND_FUNC_SFACTOR_V_ONE,
                     m.blend == 3 ? NV097_SET_BLEND_FUNC_DFACTOR_V_ONE_MINUS_SRC_ALPHA :
                                    NV097_SET_BLEND_FUNC_DFACTOR_V_ONE);
        p = pb_push1(p, NV097_SET_BLEND_EQUATION, m.blend == 5 ?
                     NV097_SET_BLEND_EQUATION_V_FUNC_REVERSE_SUBTRACT : NV097_SET_BLEND_EQUATION_V_FUNC_ADD);
    }
}
}

bool Materials::valid(const Pass& m) const {
    if (m.flags >= 4096 || m.blend >= 6 || m.depth >= 5 || m.texgen > 2) return false;
    for (const auto& row : m.coordinates)
        if (!__builtin_isfinite(row.x) || !__builtin_isfinite(row.y) ||
            !__builtin_isfinite(row.z) || !__builtin_isfinite(row.w)) return false;
    if (!__builtin_isfinite(m.color.x) || !__builtin_isfinite(m.color.y) ||
        !__builtin_isfinite(m.color.z) || !__builtin_isfinite(m.color.w)) return false;
    for (float x : m.uv) if (!__builtin_isfinite(x)) return false;
    if (m.texture == UINT32_MAX) return true;
    if (m.texture >= textures) return false;
    const auto& t = images[m.texture];
    return !(m.flags & Pass::Wrap) || (t.width == t.allocatedWidth && t.height == t.allocatedHeight);
}

bool Materials::load(const char* path, uint32_t offset, uint32_t bytes, void* storage, uint32_t capacity) {
    passes = 0;
    if (!path || !storage || (uintptr_t(storage) & 127) || bytes < sizeof(Header) ||
        bytes > capacity || bytes > 10 * 1024 * 1024 || offset > INT32_MAX - bytes) return false;
    auto* data = static_cast<uint8_t*>(storage);
    address = MmGetPhysicalAddress(data);
    if (address > 0x04000000u - bytes) return false;
    for (unsigned i = 4096 - (uintptr_t(data) & 4095); i < bytes; i += 4096)
        if (MmGetPhysicalAddress(data + i) != address + i) return false;
    FILE* file = fopen(path, "rb");
    if (!file) return false;
    const bool read = !fseek(file, long(offset), SEEK_SET) && fread(data, 1, bytes, file) == bytes;
    fclose(file);
    if (!read) return false;
    auto& h = *static_cast<Header*>(storage);
    if (memcmp(h.magic, "GXT2", 4) || h.length != bytes || !h.passes ||
        h.imageSize != sizeof(Image) || h.passSize != sizeof(Pass) ||
        h.textures > (bytes - sizeof(Header)) / sizeof(Image) ||
        h.table != sizeof(Header) + h.textures * sizeof(Image) ||
        h.passes > (bytes - h.table) / sizeof(Pass)) return false;
    const uint32_t expected = h.crc;
    h.crc = 0;
    const auto actual = checksum(data, bytes);
    h.crc = expected;
    if (actual != expected) return false;
    images = reinterpret_cast<const Image*>(data + sizeof(Header));
    records = reinterpret_cast<Pass*>(data + h.table);
    textures = h.textures;
    unsigned end = h.table + h.passes * sizeof(Pass);
    for (unsigned i = 0; i < textures; ++i) {
        if (!checkImage(images[i], end, bytes)) return false;
        end = images[i].offset + images[i].bytes;
    }
    if (end != bytes) return false;
    for (unsigned i = 0; i < h.passes; ++i)
        if (!valid(records[i])) return false;
    passes = h.passes;
    return true;
}

bool Materials::accepts(uint32_t id, uint32_t image) const {
    if (id >= passes) return false;
    Pass m = records[id];
    m.texture = image;
    return valid(m);
}

bool Materials::animate(uint32_t id, uint32_t image, Vector color, const float (&uv)[6]) {
    if (id >= passes) return false;
    Pass m = records[id];
    m.texture = image;
    m.color = color;
    memcpy(m.uv, uv, sizeof(m.uv));
    if (!valid(m)) return false;
    records[id] = m;
    return true;
}

bool Materials::bind(void* context, uint32_t material, float tileV, Surface& s) {
    auto& state = *static_cast<Binding*>(context);
    const auto& bank = state.bank;
    if (material >= bank.passes) return false;
    const Pass& m = bank.records[material];
    const Image* t = m.texture == UINT32_MAX ? nullptr : bank.images + m.texture;
    auto* p = pb_begin();
    sample(p, t, bank.address, m.flags);
    combine(p, t != nullptr, m.flags);
    raster(p, m);
    pb_end(p);
    const float u = t ? float(t->width) / t->allocatedWidth : 1;
    const float v = t ? float(t->height) / t->allocatedHeight : 1;
    s.u = {u * m.uv[0], u * m.uv[2], u * m.uv[4], 0};
    s.v = {v * m.uv[1], v * m.uv[3], v * m.uv[5], 0};
    // Extend tiled board art from the fret line without scaling the
    // animated scroll offset or modifying the other seat's material.
    if (m.flags & Pass::Wrap) {
        s.u.y *= tileV;
        s.v.y *= tileV;
    }
    s.tint = m.color;
    s.texgen = m.texgen;
    if (s.texgen) memcpy(s.coordinates, m.coordinates, sizeof(s.coordinates));
    // The register combiner doubles RGB after sampling. Together with
    // this scale that gives the authored 255/128 intensify factor.
    s.mode = {float(bool(m.flags & Pass::Prelit)), float(bool(m.flags & Pass::VertexDynamic)),
              m.flags & Pass::Intensify ? 255.f / 256.f : 1.f, 0};
    if (m.flags & Pass::Environ) {
        s.mode.w = 1;
        s.ambient = state.lights.ambient;
        memcpy(s.lights, state.lights.directions, sizeof(s.lights));
        memcpy(s.diffuse, state.lights.diffuse, sizeof(s.diffuse));
    } else s.ambient = {1, 1, 1, 1};
    return true;
}

bool Materials::draw(const Geometry& geometry, const View& view, const Camera& camera,
                     const Palette* palettes, uint32_t count, const Program (&programs)[5],
                     const Lighting& lights, DrawStats& stats) const {
    if (!passes) return false;
    auto* p = pb_begin();
    p = pb_push1(p, NV097_SET_CULL_FACE_ENABLE, 0);
    p = pb_push1(p, NV097_SET_DEPTH_TEST_ENABLE, 1);
    p = pb_push1(p, NV097_SET_STENCIL_TEST_ENABLE, 1);
    p = pb_push1(p, NV097_SET_STENCIL_MASK, 1);
    p = pb_push2(p, NV097_SET_STENCIL_OP_FAIL, NV097_SET_STENCIL_OP_V_KEEP, NV097_SET_STENCIL_OP_V_KEEP);
    p = pb_push1(p, NV097_SET_SHADER_OTHER_STAGE_INPUT, 0);
    for (unsigned i = 1; i < 4; ++i) p = pb_push1(p, NV097_SET_TEXTURE_CONTROL0 + i * 64, 0);
    pb_end(p);
    Binding state{*this, lights};
    return drawMeshes(geometry, view, camera, palettes, count, programs, bind, &state, stats);
}
} // namespace ghx
