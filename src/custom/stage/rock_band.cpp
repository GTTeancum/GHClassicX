// A Rock Band song's own show, from its VENUE track (RB3's texts, or RB2's
// notes for all but its lights and directed cuts), as GH2 puts one on: its light presets as GH2's lighting of nearest look, its
// [next] and the like as TRIGGERS' keyframes, its bursts as the venue's
// effect, and its camera cuts on CAMERA, a track of ours: a note a kind of
// picture, 36 + who * 4 + how near (port/camera.c shows GH2's shot for it).

#include "custom/stage/parts.h"

#include <algorithm>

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
            for (const char *how : {"do_directed_cut ", "do_optional_cut "})
                if (cut.starts_with(how))
                    cut = cut.substr(std::char_traits<char>::length(how));
            if (cut.starts_with("directed_duo_"))
                cut = "directed_" + cut.substr(13u);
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

        // RB2's cut (its note 60), by the notes held with it: who is to be
        // in it (61 the bassist, 62 the drummer, 63 the guitarist, 64 the
        // singer) and how near (70 not from behind, 71 far, 72 close, 73 not
        // close). Its own midi_parsers.dta says so (focus_parser).
        uint8_t cutOf(const std::vector<Chart::Mark> &marks, uint32_t tick)
        {
            const auto held = [&](uint8_t pitch)
            { return std::any_of(marks.begin(), marks.end(), [&](const Chart::Mark &m)
                                 { return m.pitch == pitch && m.tick <= tick && tick < m.tick + std::max(m.length, 1u); }); };
            const bool bass = held(61u), drums = held(62u), guitar = held(63u), singer = held(64u);
            const int people = bass + drums + guitar + singer;
            const uint8_t who = people > 2 ? 0u : guitar && singer ? 5u : bass && singer ? 6u : bass && guitar ? 7u
                                : guitar ? 1u : singer ? 2u : bass ? 3u : drums ? 4u : 0u;
            const uint8_t how = held(71u) ? 0u : held(72u) ? 2u : who ? 1u : 0u;
            return static_cast<uint8_t>(kCamera + who * 4u + how);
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
        const auto show = [&](uint32_t tick, uint8_t shot)
        {
            if (cut && tick < *cut + kCutsApart)
                return;
            addNote(band.camera, tick, tick + 1u, shot);
            cut = tick;
        };
        const auto light = [&](uint32_t tick, const std::string &now)
        {
            lit = true;
            // The same again only holds it, for Rock Band to blend from.
            if (now != lights)
                band.events.events.push_back(midi::text(tick, "[lighting " + now + "]"));
            lights = now;
        };
        // RB2's cuts with its directed ones, by tick, a directed one first.
        std::vector<std::pair<uint32_t, uint8_t>> cuts;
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
                light(tick, lightsFor(text.substr(10u)));
            else if (text == "verse" || text == "chorus") // RB2's lights for one
                light(tick, text == "verse" ? "()" : "(color2)");
            else if (const auto shot = camera(text))
                cuts.emplace_back(tick, *shot);
        }
        for (const Chart::Mark &m : venue->marks)
        {
            const uint32_t tick = band.in.toGh2(m.tick);
            if (m.pitch >= 48u && m.pitch <= 50u)
                addShortNote(band.triggers, tick, m.pitch);
            else if (m.pitch == 60u)
                cuts.emplace_back(tick, cutOf(venue->marks, m.tick));
        }
        std::stable_sort(cuts.begin(), cuts.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (const auto &[tick, shot] : cuts)
            show(tick, shot);
        band.camera.name = "CAMERA";
        return lit;
    }
}
