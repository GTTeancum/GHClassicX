#pragma once

// The slowed recordings practice plays, for songs that come without: GH1's,
// whose game had no practice, and the Xbox 360's, which slowed a song as it
// played. Made as GH2's are: a file a speed, its instruments mixed to a
// channel each, stretched with their pitch kept, as loud as they go.

#include "library.h"

#include "content/vgs.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace slowed
{
    // GH2's speeds for most of its songs, in percent.
    constexpr int kSpeeds[] = {85, 65, 50};

    // One channel of the slowed files: these of a recording, mixed.
    struct Part
    {
        size_t recording; // of Song::recordings
        std::vector<int> channels;
        double gain; // in dB, against the song's other parts
    };
    struct Song
    {
        std::string path; // songs/x/x
        std::vector<std::string> recordings; // .vgs
        std::vector<Part> parts;
        // The parts keep to each other as in the song. GH2's do not: each
        // instrument is as loud as it goes.
        bool balanced = false;
    };

    // What practice needs in the songs.dta entry of a song without, and what
    // to make for it.
    Song addTo(gh2::dtb::Node &entry);

    // <path>_p<speed>.vgs of each song, made as they are written, a few songs
    // at once. `open` is asked for a recording by name, on that thread.
    std::vector<library::File> files(std::vector<Song> songs, std::function<std::unique_ptr<gh2::vgs::Pcm>(const std::string &)> open);

    // A .vgs decoded, its channels all of one rate.
    std::unique_ptr<gh2::vgs::Pcm> decoded(const std::vector<uint8_t> &vgs);
}
