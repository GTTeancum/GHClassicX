#include "lettering.h"
#include "checksum.h"

#include <stdio.h>
#include <string.h>

namespace ghx {
namespace {
struct Header {
    char tag[4];
    uint32_t bytes, crc, count, pairs, fallback;
    float du, dv;
};
static_assert(sizeof(Header) == 32);

bool scalar(uint32_t c) {
    return c <= 0x10ffff && (c < 0xd800 || c > 0xdfff);
}

uint32_t decode(const uint8_t*& p) {
    const unsigned lead = *p++;
    if (lead < 128) return lead;
    if (lead < 194 || lead > 244) return 0xfffd;
    const unsigned n = lead < 224 ? 1 : lead < 240 ? 2 : 3;
    uint32_t c = lead & (63u >> n);
    for (unsigned i = 0; i < n; ++i) {
        if ((*p & 192) != 128) return 0xfffd;
        c = (c << 6) | (*p++ & 63);
    }
    if (!scalar(c) || (n == 2 && c < 2048) || (n == 3 && c < 65536)) return 0xfffd;
    return c;
}
}

bool Typeface::load(Extent file, void* storage, unsigned capacity) {
    static_assert(sizeof(Glyph) == 20 && sizeof(Pair) == 8);
    count = 0;
    if (!file.path || !storage || (uintptr_t(storage) & 3) || file.bytes > capacity ||
        file.bytes < sizeof(Header) || file.bytes > INT32_MAX || file.offset > INT32_MAX - file.bytes)
        return false;
    FILE* f = fopen(file.path, "rb");
    if (!f) return false;
    const bool ok = !fseek(f, long(file.offset), SEEK_SET) &&
                    fread(storage, 1, file.bytes, f) == file.bytes;
    fclose(f);
    auto& h = *static_cast<Header*>(storage);
    if (!ok || memcmp(h.tag, "GXF1", 4) || h.bytes != file.bytes ||
        !h.count || h.count > 65535 || h.fallback >= h.count ||
        sizeof(h) + uint64_t(h.count)*sizeof(Glyph) + uint64_t(h.pairs)*sizeof(Pair) != h.bytes ||
        !(h.du > 0 && h.du <= 1 && h.dv > 0 && h.dv <= 1)) return false;
    const auto expected = h.crc;
    h.crc = 0;
    const bool valid = checksum(storage, file.bytes) == expected;
    h.crc = expected;
    if (!valid || expected != file.crc) return false;
    glyphs = reinterpret_cast<const Glyph*>(&h + 1);
    pairs = reinterpret_cast<const Pair*>(glyphs + h.count);
    for (unsigned i = 0; i < h.count; ++i) {
        const auto& g = glyphs[i];
        if (!scalar(g.code) || (i && glyphs[i-1].code >= g.code) ||
            !(g.u >= 0 && g.v >= 0 && g.width >= 0 && g.advance >= 0 &&
              g.u + g.width*h.du <= 1.0001f && g.v + h.dv <= 1.0001f) ||
            !__builtin_isfinite(g.advance)) return false;
    }
    for (unsigned i = 0; i < h.pairs; ++i) {
        const auto& p = pairs[i];
        if ((i && pairs[i-1].key >= p.key) || (p.key >> 16) >= h.count ||
            (p.key & 65535) >= h.count || !__builtin_isfinite(p.adjust)) return false;
    }
    count = h.count;
    pairCount = h.pairs;
    fallback = h.fallback;
    du = h.du;
    dv = h.dv;
    return true;
}

unsigned Typeface::lookup(uint32_t code) const {
    unsigned a = 0, b = count;
    while (a < b) {
        const unsigned m = (a + b) / 2;
        if (glyphs[m].code < code) a = m + 1;
        else b = m;
    }
    return a < count && glyphs[a].code == code ? a : fallback;
}

float Typeface::kern(unsigned left, unsigned right) const {
    const unsigned key = (left << 16) | right;
    unsigned a = 0, b = pairCount;
    while (a < b) {
        const unsigned m = (a + b) / 2;
        if (pairs[m].key < key) a = m + 1;
        else b = m;
    }
    return a < pairCount && pairs[a].key == key ? pairs[a].adjust : 0;
}

bool Lettering::add(const TextStyle& s, float x, float top, const char* utf8) {
    if (!utf8 || !labels || !letters || !s.face || !s.face->count || s.align > Align::Right ||
        !(s.width > 0 && s.height > 0 && s.maxWidth >= 0) ||
        !__builtin_isfinite(x + top + s.width + s.height + s.maxWidth + s.tracking)) return false;
    const auto& face = *s.face;
    const auto* p = reinterpret_cast<const uint8_t*>(utf8);
    unsigned previous = UINT32_MAX, n = 0;
    float pen = 0;
    while (*p) {
        const uint32_t code = decode(p);
        if (code == 10 || code == 13) return false;
        const unsigned at = face.lookup(code);
        const auto& g = face.glyphs[at];
        if (previous != UINT32_MAX) pen += s.tracking + face.kern(previous, at)*s.width;
        if (g.width > 0) {
            if (n >= space - used) return false;
            letters[used + n++] = {pen, top, pen + g.width*s.width, top - s.height,
                                    g.u, g.v, g.u + g.width*face.du, g.v + face.dv};
        }
        pen += g.advance*s.width;
        previous = at;
    }
    if (!n) return true;
    if (count == capacity || !__builtin_isfinite(pen)) return false;
    const float scale = s.maxWidth && pen > s.maxWidth ? s.maxWidth / pen : 1;
    if (s.align == Align::Center) x -= pen * scale * .5f;
    if (s.align == Align::Right) x -= pen * scale;
    for (unsigned i = 0; i < n; ++i) {
        auto& q = letters[used + i];
        q.left = x + q.left * scale;
        q.right = x + q.right * scale;
    }
    Label& line = labels[count++];
    line = {s.node, s.material, letters + used, n, {}};
    memcpy(line.color, s.color, sizeof(line.color));
    used += n;
    return true;
}
} // namespace ghx
