#pragma once

#include "display.h"
#include "lettering.h"
#include "setlist.h"

namespace ghx {
struct Caption {
    TextStyle style;
    float x, z;
};

struct CaptionData {
    uint32_t font, node, material, align;
    float x, z, width, height, tracking, limit, color[4];
    bool resolve(Caption& out, const Typeface* faces, unsigned count, Stage& stage) const;
};

struct PaperLayout {
    Caption header, title, focused, artist;
    const char *store, *extras;
    float rowHeight;
    // Time in the compiled sel_song.view clip for each line on the sheet.
    // The installer resolves the extra GH1 frame when building this map.
    uint32_t samples[64];
    uint16_t above, below; // rows intersecting the view, including partials
    uint16_t accept, back, previous, next;
    // Storage owns the two localized headings for the life of the layout.
    bool load(Extent file, void* storage, unsigned capacity, const Typeface* fonts,
              unsigned fontCount, Stage& stage);
};

enum class PaperEvent { None, Move, Locked, Accept, Back, Disconnected, Error };

class Paper {
public:
    Paper(Setlist& songs, Lettering& text) : list(songs), lettering(text) {}
    bool open(const PaperLayout& look);
    bool jump(unsigned tier);
    bool random(uint32_t entropy);
    // The caller loads the next scene and calls open after Setlist::take.
    // Keep the outgoing scene resident until Display::retire succeeds.
    bool frame(Display& display, Controllers& pads, unsigned port, Stage& stage,
               const Program (&programs)[5], const SceneFrame& scene, PaperEvent& event);
    unsigned firstRow() const { return first; }
    unsigned rowCount() const { return count; }
    unsigned viewFrame() const { return line; }
private:
    Setlist& list;
    Lettering& lettering;
    const PaperLayout* layout = nullptr;
    unsigned first = 0, count = 0, line = 0;
    bool position(unsigned at, bool center);
    bool compose();
    PaperEvent input(const Pad& pad);
};
} // namespace ghx
