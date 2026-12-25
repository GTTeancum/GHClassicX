// What the PC port's conversions report as they go (songs, outfits, text),
// kept for the installer to write into the library instead of a running game.
#include "library.h"

#include "content/band.h"
#include "content/campaigns.h"
#include "content/card.h"
#include "content/encores.h"
#include "content/locale.h"
#include "content/outfits.h"
#include "content/setlists.h"
#include "content/songs.h"
#include "gh1/face.h"
#include "hub/menu_guitarist.h"
#include "script.h"
#include "ui/classic_scene.h"

namespace library
{
    Added &added()
    {
        static Added all;
        return all;
    }
}

namespace gh2
{
    using library::added;

    void songs::add(const std::string &entry) { added().songs.push_back(entry); }
    void locale::add(const std::string &token, const std::string &text) { added().text.emplace(token, text); }
    void outfits::add(const std::string &game, const std::string &own, const std::string &character,
                      const std::string &outfit, const std::string &beside, const std::string &label)
    {
        // It plays the animations of the outfit it sits beside, by one path
        // (src/content/outfits.cpp).
        for (const char *suffix : {"", "_ui", "_horse"})
        {
            const std::string path = "char/" + outfit + "/og/gen/" + outfit + suffix + ".milo_ps2";
            const auto file = ark::readFile(path);
            auto scene = file ? milo::read(*file) : std::nullopt;
            if (!scene)
                continue;
            milo::replacePrefix(*scene, "../../anims/", "../../../" + beside + "/anims/");
            ark::addFile(path, milo::write(*scene));
        }
        library::added().outfits.push_back({game, own, character, outfit, beside, label});
    }
    void outfits::photosFrom(const std::string &outfit, size_t disc, const std::string &source)
    {
        for (int i = 0; i < 4; ++i)
            ark::rename("ui/image/og/gen/photo_" + outfit + std::to_string(i) + "_keep", disc,
                        "ui/image/og/gen/photo_" + source + std::to_string(i) + "_keep");
    }
    void outfits::portrait(const std::string &, bool, std::function<std::vector<uint8_t>(const std::vector<uint8_t> &)>) {}
    void outfits::pickerScene(std::function<bool(milo::Dir &)>) {}
    void setlists::add(const std::string &name, std::vector<Tier> tiers, const std::string &,
                       const std::array<std::string, 5> &, Required)
    {
        for (Tier &tier : tiers)
            added().setlists[name].emplace_back(tier.header, std::move(tier.songs));
    }
    // Another game that keeps its songs as GH2 does (src/content/setlists.cpp).
    void setlists::addDisc(const std::string &game, size_t disc, bool)
    {
        const dtb::Files files = [disc](const std::string &path) { return ark::readFile(disc, path); };
        dtb::Macros macros;
        const auto campaign = dtb::read("config/campaign.dta", macros, files), list = dtb::read("config/songs.dta", macros, files);
        const auto store = dtb::read("config/store.dta", macros, files), strings = dtb::read("ui/eng/locale.dta", macros, files);
        const dtb::Node *order = campaign ? dtb::find(*campaign, "order") : nullptr;
        const dtb::Node *bonus = store ? dtb::find(*store, "song") : nullptr;
        if (!order || !list || !strings)
            return;
        std::vector<const dtb::Node *> groups;
        for (size_t i = 1u; i < order->nodes.size(); ++i)
            groups.push_back(&order->nodes[i]);
        if (bonus)
            groups.push_back(bonus);
        for (const dtb::Node *group : groups)
        {
            if (group->nodes.size() < 2u)
                continue;
            const std::string name = group == bonus ? "store" : group->nodes[0].text, tier = game + "_" + name;
            if (const dtb::Node *header = dtb::find(*strings, "song_header_" + name); header && header->nodes.size() > 1u)
                locale::add("song_header_" + tier, header->nodes[1].text);
            std::vector<std::string> names;
            for (size_t s = 1u; s < group->nodes.size(); ++s)
            {
                const dtb::Node &item = group->nodes[s];
                const std::string song = item.type == dtb::kArray && !item.nodes.empty() ? item.nodes[0].text : item.text;
                const dtb::Node *entry = dtb::find(*list, song);
                if (!entry)
                    continue;
                songs::add(dtb::text(*entry));
                ark::rename("songs/" + song + "/", disc, "songs/" + song + "/");
                names.push_back(song);
            }
            added().setlists[game].emplace_back(tier, std::move(names));
        }
    }
    void setlists::zeroScores(const std::string &) {}
    void setlists::addLook(const std::string &, milo::Dir) {}
    setlists::Required setlists::required(const dtb::Node &) { return {}; }
    void band::add(const std::string &game, const std::string &member, const std::string &own, const std::string &)
    {
        added().bands[game + "/" + member] = own;
    }
    void encores::none(const std::string &) {}
    void campaigns::add(const std::string &game, size_t front) { added().fronts[game] = front; }
    void campaigns::over(size_t) {}
    const std::string &campaigns::venueGame()
    {
        static const std::string game = "gh2";
        return game;
    }
    void content::addCardGame(size_t, const std::string &, bool, uint32_t, const std::string &, int) {}
    bool campaigns::gh1Highway() { return true; } // asked of GH1's own files alone
    bool addClassicLogo(milo::Dir &, const std::string &, const std::string &) { return true; }
    bool gh1::addFace(const std::string &outfit, const dtb::Node &data) { added().faces.emplace_back(outfit, data); return true; }
    void gh1::addSinging(const std::string &song, std::vector<std::pair<float, float>> open) { added().sung[song] = std::move(open); }
    bool menu_guitarist::addWalkOns(milo::Dir &, const std::string &) { return true; }
    void script::addCommand(const char *, Command) {}
    std::string script::Call::symbol(int) const { return {}; }
}
