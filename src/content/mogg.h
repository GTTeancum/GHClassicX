#pragma once

// 360 GH2's song audio, a .mogg (Ogg Vorbis behind a small header), served
// as the .vgs the game streams: made as it is read, never stored.

#include "content/vgs.h"

#include <cstddef>
#include <memory>
#include <string>

namespace gh2::mogg
{
    // `mogg` on that disc, decoded as it is read; none if it is not one.
    std::unique_ptr<vgs::Pcm> open(size_t disc, const std::string &mogg);
    // `vgs` (songs/x/x.vgs) made from `mogg` on that disc.
    void serveAsVgs(const std::string &vgs, size_t disc, const std::string &mogg);
}
