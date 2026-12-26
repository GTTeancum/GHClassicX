// A Rock Band song's own show, from its VENUE track (RB3's texts), as GH2
// puts one on: its light presets as GH2's lighting of nearest look, its
// [next] and the like as TRIGGERS' keyframes, its bursts as the venue's
// effect, and its camera cuts on CAMERA, a track of ours: a note a kind of
// picture, 36 + who * 4 + how near (port/camera.c shows GH2's shot for it).

#include "custom/stage/parts.h"

namespace gh2::custom
{
    namespace
    {
        constexpr uint8_t kCamera = 36u;
        constexpr const char *kNear[] = {"far", "near", "closeup", "behind"};

        // Who is in a cut (coop_<who>_<how>, directed_<who>...). GH2 has no
        // keyboard player to speak of: its cuts are whoever is with it.
        std::optional<uint8_t> pictured(const std::string &who)
        {
            static const std::map<std::string, uint8_t> kWho = {
                {"all", 0}, {"front", 0}, {"g", 1}, {"v", 2}, {"b", 3}, {"d", 4}, {"gv", 5}, {"bv", 6}, {"bg", 7}, {"gb", 7},
                {"gk", 1}, {"kg", 1}, {"kv", 2}, {"bk", 3}, {"kb", 3}, {"k", 0}, {"dg", 1}, {"dv", 2}, {"bd", 3},
                {"guitar", 1}, {"vocals", 2}, {"bass", 3}, {"drums", 4}, {"keys", 0}, {"crowd", 0}, {"duo", 5}};
            const auto it = kWho.find(who);
            return it == kWho.end() ? std::nullopt : std::optional(it->second);
        }

        std::optional<uint8_t> camera(std::string cut)
        {
            if (cut.starts_with("directed_"))
            {
                cut = cut.substr(9u);
                const bool close = cut.find("_cls") != std::string::npos || cut.find("_cam") != std::string::npos;
                const auto who = pictured(cut.substr(0u, cut.find('_')));
                return static_cast<uint8_t>(kCamera + who.value_or(uint8_t(0)) * 4u + (close ? 2u : 1u));
            }
            if (!cut.starts_with("coop_"))
                return std::nullopt;
            const size_t mid = cut.rfind('_');
            const auto who = mid > 5u ? pictured(cut.substr(5u, mid - 5u)) : std::nullopt;
            for (uint8_t how = 0u; who && how < 4u; ++how)
                if (cut.substr(mid + 1u) == kNear[how])
                    return static_cast<uint8_t>(kCamera + *who * 4u + how);
            return std::nullopt;
        }

        // GH2's lighting adjectives (world_objects.dta) for a preset.
        const char *lightsFor(const std::string &preset)
        {
            static constexpr std::pair<const char *, const char *> kLike[] = {
                {"blackout", "(blackout)"}, {"strobe", "(strobe)"}, {"flare", "(flare)"}, {"bre", "(strobe)"},
                {"frenzy", "(strobe)"}, {"dischord", "(strobe)"}, {"stomp", "(flare)"}, {"sweep", "(sweep)"},
                {"searchlights", "(sweep)"}, {"chorus", "(color2 sweep)"}, {"warm", "(color2)"}, {"cool", "(color1)"},
                {"silhouettes", "(color1)"}, {"harmony", "(color1)"}, {"intro", "(color1)"}, {"verse", "()"}};
            for (const auto &[like, lights] : kLike)
                if (preset.find(like) != std::string::npos)
                    return lights;
            return "()";
        }
    }

    bool addRockBandShow(BandTracks &band)
    {
        const Chart::StageTrack *venue = stageTrack(band.in.chart, "VENUE");
        if (!venue)
            return false;
        // GH2 changes what is seen no more often than this.
        constexpr uint32_t kCutsApart = 2u * kBeat;
        std::optional<uint32_t> cut;
        std::string lights;
        bool lit = false;
        for (const Chart::Cue &c : venue->cues)
        {
            const uint32_t tick = band.in.toGh2(c.tick);
            if (c.text.size() < 3u || c.text.front() != '[' || c.text.back() != ']')
                continue;
            const std::string text = c.text.substr(1u, c.text.size() - 2u);
            if (text == "next" || text == "prev" || text == "first")
                addShortNote(band.triggers, tick, text == "next" ? 48u : text == "prev" ? 49u : 50u);
            else if (text.starts_with("bonusfx"))
                addShortNote(band.triggers, tick, 52u);
            else if (text.starts_with("lighting ("))
            {
                lit = true;
                // The same again only holds it, for Rock Band to blend from.
                const std::string now = lightsFor(text.substr(10u));
                if (now != lights)
                    band.events.events.push_back(midi::text(tick, "[lighting " + now + "]"));
                lights = now;
            }
            else if (const auto shot = camera(text); shot && (!cut || tick >= *cut + kCutsApart))
            {
                addNote(band.camera, tick, tick + 1u, *shot);
                cut = tick;
            }
        }
        band.camera.name = "CAMERA";
        return lit;
    }
}
