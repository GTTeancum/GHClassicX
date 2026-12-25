#pragma once
// Everything the installer adds beside GH2's own files: one library, each
// game's things under names of their own, so that any goes with any other.
#include "disc/ark.h"
#include "formats/dtb.h"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

class DiscImage;

namespace library
{
    struct File
    {
        std::string name;
        uint32_t size = 0u, unpacked = 0u; // unpacked: 0 unless the archive keeps it packed
        std::function<size_t(uint64_t offset, uint8_t *dst, size_t size)> read;
        std::function<std::optional<gh2::ark::Made>()> make; // or made when it is written
    };

    // What the conversions said about what they made (answers.cpp).
    struct Outfit
    {
        std::string game, own, character, name, beside, label;
    };
    struct Added
    {
        std::vector<std::string> songs;                       // songs.dta entries
        std::map<std::string, std::string> text;              // locale tokens
        std::vector<Outfit> outfits;
        std::map<std::string, std::vector<std::pair<std::string, std::vector<std::string>>>> setlists; // game: tier, songs
        std::map<std::string, std::string> bands;             // game/member, its own
        std::map<std::string, size_t> fronts;                 // game: the layer that makes it a game of its own
        std::vector<std::pair<std::string, gh2::dtb::Node>> faces; // outfit, its face_data as its disc has it
        std::map<std::string, std::vector<std::pair<float, float>>> sung; // song, when its singer's mouth is open, in seconds
    };
    Added &added();

    void openDiscs(DiscImage &game);        // the game's, and those ark::addDisc took
    std::vector<File> made();               // by the conversions, under their final names
    std::vector<File> layer(size_t which);  // one layer's own files
    std::vector<File> whenIn(size_t venuesOf); // other games' files as that game's venues need them
    std::vector<File> disc(size_t which, const std::string &prefix);
    std::vector<File> highway();            // GH1's art on GH2's track and HUD (gh1::addHighway)
}
