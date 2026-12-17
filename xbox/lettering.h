#pragma once

#include "stage.h"

namespace ghx {
class Typeface;
enum class Align : uint8_t { Left, Center, Right };

struct TextStyle {
    const Typeface* face;
    unsigned node, material;
    float width, height, tracking, maxWidth;
    float color[4];
    Align align;
};

// Cached for the duration of a screen. Layout changes only when text or
// focus changes. Animation moves each label through its parent scene node.
class Lettering {
public:
    Lettering(Label* lines, unsigned lineLimit, Letter* glyphs, unsigned glyphLimit)
        : labels(lines), letters(glyphs), capacity(lineLimit), space(glyphLimit) {}
    void clear() { count = used = 0; }
    bool add(const TextStyle& style, float x, float top, const char* utf8);
    const Label* data() const { return labels; }
    unsigned size() const { return count; }
private:
    Label* labels;
    Letter* letters;
    unsigned capacity, space, count = 0, used = 0;
};

class Typeface {
public:
    bool load(Extent file, void* storage, unsigned capacity);
    bool ready() const { return count != 0; }
private:
    friend class Lettering;
    struct Glyph { uint32_t code; float u, v, width, advance; };
    struct Pair { uint32_t key; float adjust; };
    const Glyph* glyphs = nullptr;
    const Pair* pairs = nullptr;
    unsigned count = 0, pairCount = 0, fallback = 0;
    float du = 0, dv = 0;
    unsigned lookup(uint32_t code) const;
    float kern(unsigned left, unsigned right) const;
};
} // namespace ghx
