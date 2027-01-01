// The preparation itself. The folder it makes:
//
//   default.xbe        the game, last of all: a folder left unfinished does not start
//   program.bin        GH2's data, laid out in memory as its disc's program has it
//   GEN\MAIN.*         GH2's own archive, byte for byte
//   GEN\ADDED.HDR      where each added file is (below)
//   GEN\ADDED_<n>.ARK  the added files, one after another from the start of a sector
//
// Nothing added takes the place of a file of GH2's but its lists of songs,
// characters, guitars, venues and words, which keep all they had.
//
// GH1 and Rocks the 80s are games of their own besides: what each has that is
// not GH2's own file is under front/<game>/, and found before all else once
// that game is the one picked (port/kernel.c). A file two of them share is
// written once.
//
// ADDED.HDR, little-endian: "GHCA", version 1, how many parts, how many files,
// each part's size, then the files in the order of `hash`: u64 hash of the
// name (FNV-1a), u32 part, offset, size, unpacked size.
#include "prepare.h"

#include "library.h"
#include "slowed.h"

#include "content/games.h"
#include "content/hidden_guitars.h"
#include "content/locale.h"
#include "content/mogg.h"
#include "content/setlists.h"
#include "content/songs.h"
#include "custom/lipsync.h"
#include "disc/sha1.h"
#include "disc/volume.h"
#include "formats/bitmap.h"
#include "formats/dtb.h"
#include "gh1/career.h"
#include "gh1/clips.h"
#include "gh1/guitars.h"
#include "gh1/install.h"
#include "gh1/venues.h"
#include "gh80s/install.h"
#include "milo/milo.h"
#include "miniz.h"
#include "ps2_runtime.h"
#include "runtime/ps2_disc_image.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <stdexcept>

namespace prepare
{
    namespace
    {
        using namespace gh2;
        namespace fs = std::filesystem;

        constexpr const char *kGame[kDiscs] = {"gh2", "gh2x", "gh1", "gh80s"};
        constexpr const char *kExecutable = "SLUS_214.47", *kExecutableSha1 = "aea7bbb01eb6e56056c3a33771ed046090d39168";
        constexpr uint32_t kSector = 2048u, kMostInPart = 2000000000u;
        constexpr size_t kChunk = 4u << 20;

        struct Failure : std::runtime_error
        {
            std::wstring words;
            explicit Failure(std::wstring w) : std::runtime_error("prepare"), words(std::move(w)) {}
        };
        struct Stopped {};

        // One step's share of the progress bar.
        class Step
        {
        public:
            Step(Job &job, int from, int to, const std::wstring &text) : m_job(job), m_from(from), m_to(to) { job.say(text); at(0u, 1u); }
            void at(uint64_t done, uint64_t of)
            {
                if (m_job.stop)
                    throw Stopped{};
                m_job.done = m_from + static_cast<int>((m_to - m_from) * std::min(done, of) / std::max<uint64_t>(of, 1u));
            }
            void say(const std::wstring &text) { m_job.say(text); }

        private:
            Job &m_job;
            int m_from, m_to;
        };

        // GH1's venues, and the ones of GH2's its career plays in their place.
        constexpr std::pair<const char *, const char *> kGh1Venues[] = {
            {"basement", "battle"}, {"small_club", "small1"}, {"big_club", "big"}, {"theatre", "theatre"},
            {"fest", "fest"}, {"arena", "arena"}, {"small_club_multi", "small2"}};

        std::wstring wide(const std::string &s) { return {s.begin(), s.end()}; }

        // A file being written. Anything short of all of it is a failure.
        class Out
        {
        public:
            explicit Out(const fs::path &path) : m_path(path), m_out(path, std::ios::binary | std::ios::trunc) { check(); }
            void write(const void *data, size_t size)
            {
                m_out.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
                check();
                m_size += size;
            }
            void pad()
            {
                static const char none[kSector] = {};
                if (m_size % kSector)
                    write(none, kSector - m_size % kSector);
            }
            void close()
            {
                m_out.close();
                check();
            }
            uint64_t size() const { return m_size; }

        private:
            void check()
            {
                if (!m_out)
                    throw Failure(L"Could not write " + m_path.wstring() + L". Is the drive full or the folder protected?");
            }
            fs::path m_path;
            std::ofstream m_out;
            uint64_t m_size = 0u;
        };

        // The program's parts where they sit in memory, from 0x100000 on.
        std::vector<uint8_t> memoryOf(const std::vector<uint8_t> &elf)
        {
            const auto u32 = [&](size_t at) { uint32_t v; std::memcpy(&v, elf.data() + at, 4u); return v; };
            const auto u16 = [&](size_t at) { uint16_t v; std::memcpy(&v, elf.data() + at, 2u); return v; };
            constexpr uint32_t kBase = 0x100000u;
            std::vector<uint8_t> out;
            const size_t table = u32(28), each = u16(42), count = u16(44);
            for (size_t i = 0u; i < count; ++i)
            {
                const size_t p = table + i * each;
                const uint32_t from = u32(p + 4u), to = u32(p + 8u), size = u32(p + 16u);
                if (u32(p) != 1u || size == 0u)
                    continue;
                if (to < kBase || uint64_t(from) + size > elf.size() || to - kBase + uint64_t(size) > 32u << 20)
                    throw Failure(L"Guitar Hero II's program on the disc image is damaged.");
                out.resize(std::max<size_t>(out.size(), to - kBase + size));
                std::copy_n(elf.begin() + from, size, out.begin() + (to - kBase));
            }
            return out;
        }

        void copyFromDisc(DiscImage &disc, const std::string &name, const fs::path &to, Step &step, uint64_t before, uint64_t all)
        {
            DiscImage::Extent file;
            if (!disc.find(name, file))
                throw Failure(L"The Guitar Hero II disc image has no " + wide(name) + L".");
            Out out(to);
            std::vector<uint8_t> buffer(kChunk);
            for (uint64_t at = 0u; at < file.size;)
            {
                const size_t want = static_cast<size_t>(std::min<uint64_t>(kChunk, file.size - at));
                if (disc.readExtent(file, at, buffer.data(), want) != want)
                    throw Failure(L"The Guitar Hero II disc image ends too soon. It may be a bad copy.");
                out.write(buffer.data(), want);
                at += want;
                step.at(before + at, all);
            }
            out.close();
        }

        uint64_t hash(const std::string &name)
        {
            uint64_t h = 0xcbf29ce484222325u;
            for (const unsigned char c : name)
                h = (h ^ c) * 0x100000001b3u;
            return h;
        }

        std::string keyOf(const dtb::Node &n) { return n.type == dtb::kArray ? n.nodes.empty() ? "" : n.nodes[0].text : n.text; }
        dtb::Node *child(dtb::Node &in, const std::string &key) { return const_cast<dtb::Node *>(dtb::find(in, key)); }

        dtb::Node lists(const std::string &path)
        {
            const auto file = ark::readFile(0u, path);
            auto root = file ? dtb::raw(*file) : std::nullopt;
            if (!root)
                throw Failure(L"Guitar Hero II's " + wide(path) + L" could not be read.");
            return *root;
        }

        // What the game calls itself. Its notice of who owns Guitar Hero II,
        // the name of a guitar that is that game's controller, and its two
        // videos, which are of that game, stay.
        void rename(dtb::Node &words)
        {
            static const std::set<std::string> stays = {"splash_legal", "guitar_red_octane_gh2", "video2", "video3", "video2_shop_desc", "video3_shop_desc"};
            const std::string was = "Guitar Hero II", now = "Guitar Hero Classic";
            for (dtb::Node &line : words.nodes)
                if (line.type == dtb::kArray && stays.count(keyOf(line)) == 0u)
                    for (size_t i = 1u; i < line.nodes.size(); ++i)
                        for (size_t at = 0u; (at = line.nodes[i].text.find(was, at)) != std::string::npos; at += now.size())
                            line.nodes[i].text.replace(at, was.size(), now);
        }

        // The 360's songs that the PS2 game does not have, in its own order.
        void addXboxSongs(size_t disc)
        {
            const dtb::Files theirs = [disc](const std::string &path) { return ark::readFile(disc, path); };
            const dtb::Files game = [](const std::string &path) { return ark::readFile(0u, path); };
            dtb::Macros none, none2;
            const auto songs = dtb::read("config/songs.dta", none, theirs), own = dtb::read("config/songs.dta", none2, game);
            const auto campaign = dtb::read("config/campaign.dta", none, theirs), store = dtb::read("config/store.dta", none, theirs);
            const auto strings = dtb::read("ui/eng/locale.dta", none, theirs);
            const dtb::Node *order = campaign ? dtb::find(*campaign, "order") : nullptr;
            const dtb::Node *bonus = store ? dtb::find(*store, "song") : nullptr;
            if (!songs || !own || !order || !bonus || !strings)
                throw Failure(L"The Xbox 360 disc's song list could not be read.");
            std::vector<setlists::Tier> tiers;
            for (size_t i = 1u; i <= order->nodes.size(); ++i)
            {
                const bool isStore = i == order->nodes.size();
                const dtb::Node &list = isStore ? *bonus : order->nodes[i];
                if (list.nodes.empty())
                    continue;
                const std::string group = isStore ? "store" : list.nodes[0].text;
                setlists::Tier tier{group, "gh2x_" + group, {}, !isStore};
                if (const dtb::Node *header = dtb::find(*strings, "song_header_" + group); header && header->nodes.size() > 1u)
                    locale::add("song_header_" + tier.header, header->nodes[1].text);
                for (size_t s = 1u; s < list.nodes.size(); ++s)
                {
                    const std::string name = keyOf(list.nodes[s]);
                    const dtb::Node *found = dtb::find(*songs, name);
                    if (!found || dtb::find(*own, name))
                        continue;
                    dtb::Node entry = *found;
                    // The 360 slows a song down itself: what these name is not there.
                    std::erase_if(entry.nodes, [](const dtb::Node &n)
                                  { return keyOf(n) == "practice_speeds" || keyOf(n).rfind("song_practice_", 0u) == 0u; });
                    for (const char *key : {"song", "song_coop"})
                    {
                        const dtb::Node *audio = dtb::find(entry, key), *path = audio ? dtb::find(*audio, "name") : nullptr;
                        if (path && path->nodes.size() > 1u)
                            mogg::serveAsVgs(path->nodes[1].text + ".vgs", disc, path->nodes[1].text + ".mogg");
                    }
                    songs::add(dtb::text(entry));
                    ark::rename("songs/" + name + "/", disc, "songs/" + name + "/");
                    tier.songs.push_back(name);
                }
                if (!tier.songs.empty())
                    tiers.push_back(std::move(tier));
            }
            setlists::add("gh2x", std::move(tiers), "", {});
        }

        // GH1's finishes as more of GH2's guitars, beside all GH2 has.
        void addGuitarList(size_t gh1Disc, std::vector<library::File> &out)
        {
            const dtb::Files theirs = [gh1Disc](const std::string &path) { return ark::readFile(gh1Disc, path); };
            dtb::Macros none;
            const auto list = dtb::read("config/guitars.dta", none, theirs), words = dtb::read("ghui/eng/locale.dta", none, theirs);
            if (!list || !words)
                throw Failure(L"Guitar Hero's guitars could not be read.");
            dtb::Node guitars = lists("config/gen/guitars.dtb");
            const auto add = [&](const std::string &guitar, const char *key, const char *outfit, const char *mat)
            {
                dtb::Node *ours = child(guitars, guitar == "battleaxe" ? "battleaxe_reward" : guitar);
                dtb::Node *skins = ours ? child(*ours, "skins") : nullptr;
                if (skins && !dtb::find(*skins, key))
                    skins->nodes.push_back(dtb::array({dtb::symbol(key), dtb::array({dtb::symbol("outfit"), dtb::symbol(outfit)}),
                                                       dtb::array({dtb::symbol("mat"), dtb::symbol(mat)})}));
                else if (!skins)
                    std::cerr << "[installer] no guitar " << guitar << " for " << key << std::endl;
            };
            for (const dtb::Node &guitar : list->nodes)
                if (const dtb::Node *skins = dtb::find(guitar, "skins"))
                    for (size_t i = 1u; i < skins->nodes.size(); ++i)
                        if (const gh1::Finish *f = gh1::finish(keyOf(skins->nodes[i])); f && f->outfit)
                        {
                            add(gh1::body(keyOf(guitar)), f->key, f->outfit, f->mat);
                            for (const char *kind : {"", "_desc", "_shop_desc"})
                                if (const dtb::Node *line = dtb::find(*words, std::string(f->skin) + kind); line && line->nodes.size() > 1u)
                                    locale::add(std::string(f->key) + kind, line->nodes[1].text);
                        }
            for (const gh1::Unoffered &u : gh1::kUnoffered)
                add(u.guitar, u.finish.key, u.finish.outfit, u.finish.mat);
            const auto made = ark::held(dtb::write(guitars));
            out.push_back({"config/gen/guitars.dtb", made.size, 0u, made.read});
        }

        // A song's pick for quickplay, (venue <x>) or the like: its value, to change.
        dtb::Node *pickOf(dtb::Node &song, const char *what)
        {
            dtb::Node *picks = child(song, "quickplay"), *pick = picks ? child(*picks, what) : nullptr;
            return pick && pick->nodes.size() > 1u ? &pick->nodes[1] : nullptr;
        }

        // Beside GH2 another game's song plays with what its own game picked
        // for it, under the names those have here.
        void ownPicks(dtb::Node &song)
        {
            const library::Added &added = library::added();
            for (const char *game : {"gh1", "gh80s"})
            {
                const auto set = added.setlists.find(game);
                bool its = false;
                for (size_t t = 0u; set != added.setlists.end() && t < set->second.size(); ++t)
                    for (const std::string &name : set->second[t].second)
                        its = its || name == keyOf(song);
                if (!its)
                    continue;
                if (dtb::Node *outfit = pickOf(song, "character_outfit"))
                    for (const library::Outfit &o : added.outfits)
                        if (o.game == game && o.own == outfit->text)
                        {
                            outfit->text = o.name;
                            break;
                        }
                if (dtb::Node *venue = pickOf(song, "venue"))
                {
                    std::string own = venue->text;
                    if (std::string(game) == "gh1")
                        for (const auto &[name, slot] : kGh1Venues)
                            if (own == slot)
                            {
                                own = name;
                                break;
                            }
                    venue->text = std::string(game) + "_" + own;
                }
            }
        }

        // What was added and whose it is, for the program on the Xbox
        // (port/games.c), which finds it in the game's own settings:
        //   (ghc (songs (gh1 (gh1_basement iloverockandroll ...) ...) ...)
        //        (outfits (<outfit> <game> <character>) ...)
        //        (faces (<outfit> (blend 0.2) (length 1.0) (sung 3) (ahead 0.05) (poses (0 1 4) ...)) ...))
        // A face's poses are by their place among its morph's frames; sung is
        // the one a singer's mouth is open in (src/gh1/face.cpp).
        dtb::Node addedList()
        {
            const library::Added &added = library::added();
            dtb::Node sets = dtb::array({dtb::symbol("songs")}), outfits = dtb::array({dtb::symbol("outfits")}), faces = dtb::array({dtb::symbol("faces")});
            for (const auto &[game, tiers] : added.setlists)
            {
                dtb::Node set = dtb::array({dtb::symbol(game)});
                for (const auto &[tier, names] : tiers)
                {
                    dtb::Node list = dtb::array({dtb::symbol(tier)});
                    for (const std::string &name : names)
                        list.nodes.push_back(dtb::symbol(name));
                    set.nodes.push_back(std::move(list));
                }
                sets.nodes.push_back(std::move(set));
            }
            for (const library::Outfit &o : added.outfits)
                outfits.nodes.push_back(dtb::array({dtb::symbol(o.name), dtb::symbol(o.game), dtb::symbol(o.character)}));
            for (const auto &[outfit, data] : added.faces)
            {
                const auto number = [&, &from = data](const char *key, float otherwise)
                {
                    const dtb::Node *found = dtb::find(from, key);
                    const auto value = found && found->nodes.size() > 1u ? dtb::number(found->nodes[1]) : std::nullopt;
                    return value ? static_cast<float>(*value) : otherwise;
                };
                const dtb::Node *poses = dtb::find(data, "poses"), *excitement = dtb::find(data, "excitement_poses"), *events = dtb::find(data, "event_list");
                const auto place = [&](const std::string &pose)
                {
                    for (size_t i = 1u; poses && i < poses->nodes.size(); ++i)
                        if (poses->nodes[i].text == pose)
                            return static_cast<int>(i) - 1;
                    return -1;
                };
                if (!poses || (!excitement && !events) || number("blend_time", 0.0f) <= 0.0f)
                {
                    std::cerr << "[installer] no face for " << outfit << std::endl;
                    continue;
                }
                const auto one = [](const char *key, dtb::Node value) { return dtb::array({dtb::symbol(key), std::move(value)}); };
                dtb::Node face = dtb::array({dtb::symbol(outfit), one("blend", dtb::real(number("blend_time", 0.0f))), one("length", dtb::real(number("pose_length", 1.0f))),
                                             one("sung", dtb::integer(events ? place("open") : -1)), one("ahead", dtb::real(events ? number("event_offset", 0.0f) / 1000.0f : 0.0f))});
                dtb::Node levels = dtb::array({dtb::symbol("poses")});
                for (const dtb::Node &level : excitement ? excitement->nodes : std::vector<dtb::Node>())
                    if (level.type == dtb::kArray && !level.nodes.empty() && level.nodes[0].type == dtb::kInt)
                    {
                        dtb::Node list = dtb::array({level.nodes[0]});
                        for (size_t i = 1u; i < level.nodes.size(); ++i)
                            if (const int at = place(level.nodes[i].text); at >= 0)
                                list.nodes.push_back(dtb::integer(at));
                        levels.nodes.push_back(std::move(list));
                    }
                face.nodes.push_back(std::move(levels));
                faces.nodes.push_back(std::move(face));
            }
            return dtb::array({dtb::symbol("ghc"), sets, outfits, faces});
        }

        // GH2's lists with everything added after what they had.
        std::vector<std::string> s_venues; // added, by name

        // The songs that come without practice's slowed recordings.
        std::vector<slowed::Song> addLists(std::vector<library::File> &out)
        {
            std::vector<slowed::Song> slow;
            const library::Added &added = library::added();
            const auto put = [&](const std::string &name, const dtb::Node &root)
            {
                const auto made = ark::held(dtb::write(root));
                out.push_back({name, made.size, 0u, made.read});
            };
            dtb::Node songs = lists("config/gen/songs.dtb");
            for (const std::string &text : added.songs)
            {
                auto entry = dtb::parse(text);
                if (entry && entry->nodes.size() == 1u && !dtb::find(songs, keyOf(entry->nodes[0])))
                {
                    ownPicks(entry->nodes[0]);
                    if (!dtb::find(entry->nodes[0], "practice_speeds"))
                        slow.push_back(slowed::addTo(entry->nodes[0]));
                    songs.nodes.push_back(entry->nodes[0]);
                }
                else
                    std::cerr << "[installer] song left out: " << text.substr(0u, 40u) << std::endl;
            }
            put("config/gen/songs.dtb", songs);

            dtb::Node config = lists("config/gen/gh2.dtb");
            dtb::Node *characters = child(config, "characters");
            // The menus load only the outfits this one names (LOAD_CHARACTERS).
            dtb::Node menus = lists("ui/gen/ui.dtb");
            dtb::Node *order = nullptr;
            for (size_t i = 0u; i + 1u < menus.nodes.size() && !order; ++i)
                if (menus.nodes[i].type == dtb::kDefine && menus.nodes[i].text == "LOAD_CHARACTERS" && !menus.nodes[i + 1u].nodes.empty())
                    order = &menus.nodes[i + 1u].nodes[0];
            if (!characters || !order)
                throw Failure(L"Guitar Hero II's list of characters could not be read.");
            for (const library::Outfit &o : added.outfits)
            {
                dtb::Node *character = child(*characters, o.character);
                const auto beside = std::find_if(order->nodes.begin(), order->nodes.end(), [&](const dtb::Node &n) { return n.text == o.beside; });
                if (!character || beside == order->nodes.end())
                    throw Failure(L"Guitar Hero II has no character " + wide(o.character) + L".");
                character->nodes.push_back(dtb::array({dtb::symbol(o.name), dtb::array({dtb::symbol("name"), dtb::string(o.label)})}));
                order->nodes.insert(beside + 1, dtb::symbol(o.name));
            }
            dtb::Node *venues = child(config, "venues");
            // Each venue's script joins the types of world as GH2's do.
            dtb::Node worlds = lists("world/gen/world_objects.dtb");
            const auto last = std::find_if(worlds.nodes.rbegin(), worlds.nodes.rend(), [](const dtb::Node &n) { return n.type == dtb::kMerge; });
            if (!venues || last == worlds.nodes.rend())
                throw Failure(L"Guitar Hero II's list of venues could not be read.");
            const dtb::Node merge = *last;
            for (const std::string &name : s_venues)
            {
                venues->nodes.push_back(dtb::symbol(name));
                worlds.nodes.push_back(merge);
                worlds.nodes.back().text = name + "/" + name + ".dta";
            }
            put("world/gen/world_objects.dtb", worlds);
            config.nodes.push_back(addedList());
            put("config/gen/gh2.dtb", config);
            put("ui/gen/ui.dtb", menus);

            dtb::Node words = lists("ui/eng/gen/locale.dtb");
            std::set<std::string> known;
            for (const dtb::Node &line : words.nodes)
                known.insert(keyOf(line));
            for (const auto &[token, text] : added.text)
                if (known.insert(token).second)
                    words.nodes.push_back(dtb::array({dtb::symbol(token), dtb::string(text)}));
            rename(words);
            put("ui/eng/gen/locale.dtb", words);
            return slow;
        }

        std::vector<uint8_t> whole(const library::File &file)
        {
            std::vector<uint8_t> out(file.size);
            if (file.read(0u, out.data(), out.size()) != out.size())
                throw Failure(L"Could not read " + wide(file.name) + L" from its disc image. It may be a bad copy.");
            return out;
        }

        // Every length-prefixed `from` in a scene as `to`; how many.
        size_t swap(milo::Bytes &raw, const std::string &from, const std::string &to)
        {
            milo::Bytes old, now;
            milo::putStr(old, from);
            milo::putStr(now, to);
            size_t n = 0u;
            for (auto at = raw.begin(); (at = std::search(at, raw.end(), old.begin(), old.end())) != raw.end(); ++n)
            {
                const auto where = at - raw.begin();
                raw.erase(at, at + static_cast<std::ptrdiff_t>(old.size()));
                raw.insert(raw.begin() + where, now.begin(), now.end());
                at = raw.begin() + where + static_cast<std::ptrdiff_t>(now.size());
            }
            return n;
        }

        // A scene's bytes as a file, unpacked, in blocks that end where
        // objects do (as milo::write, for one that is not taken apart).
        milo::Bytes stored(const milo::Bytes &raw)
        {
            static const uint8_t kMark[4] = {0xad, 0xde, 0xad, 0xde};
            constexpr size_t kBlock = 0x10000u;
            std::vector<uint32_t> blocks;
            uint32_t largest = 0u;
            for (size_t from = 0u; from < raw.size();)
            {
                auto end = raw.size();
                if (from + kBlock < raw.size())
                    if (const auto at = std::search(raw.begin() + static_cast<std::ptrdiff_t>(from + kBlock - 4u), raw.end(), kMark, kMark + 4); at != raw.end())
                        end = static_cast<size_t>(at - raw.begin()) + 4u;
                blocks.push_back(static_cast<uint32_t>(end - from));
                largest = std::max(largest, blocks.back());
                from = end;
            }
            milo::Bytes file;
            const uint32_t first = std::max<uint32_t>(0x210u, 16u + 4u * static_cast<uint32_t>(blocks.size()));
            for (const uint32_t v : {0xCABEDEAFu, first, static_cast<uint32_t>(blocks.size()), largest})
                milo::putU32(file, v);
            for (const uint32_t size : blocks)
                milo::putU32(file, size);
            file.resize(first, 0u);
            file.insert(file.end(), raw.begin(), raw.end());
            return file;
        }

        // Another game's venue as one of its own, `name`, from its files for
        // GH2's `slot`. What a venue's files say of each other goes by their
        // folder, so only its name changes: the files the game asks for by
        // it (gen/<slot>*), the type its scenes have and its sound bank.
        void addVenue(std::vector<library::File> &to, const std::vector<library::File> &theirs, const std::string &slot,
                      const std::string &name)
        {
            const std::string from = "world/" + slot + "/", gen = from + "gen/";
            const auto renamed = [&](const std::string &path)
            {
                std::string rest = path.substr(from.size());
                for (const char *kind : {".milo_ps2", "_mp.milo_ps2", "_coop.milo_ps2", "_bank.milo_ps2", ".dtb"})
                    if (path == gen + slot + kind)
                        rest = "gen/" + name + kind;
                return "world/" + name + "/" + rest;
            };
            std::string all; // what they hold, for the names in it
            std::set<std::string> have;
            const auto add = [&](const library::File &file)
            {
                have.insert(file.name);
                library::File out = file;
                out.name = renamed(file.name);
                if (file.name.ends_with(".milo_ps2"))
                {
                    auto raw = milo::inflate(whole(file));
                    if (!raw)
                        throw Failure(L"Could not read the venue file " + wide(file.name) + L".");
                    const bool top = out.name.find("/gen/" + name + ".") != std::string::npos ||
                                     out.name.find("/gen/" + name + "_mp.") != std::string::npos ||
                                     out.name.find("/gen/" + name + "_coop.") != std::string::npos;
                    if (top && swap(*raw, slot, name) != 1u)
                        throw Failure(L"The venue file " + wide(file.name) + L" is not as expected.");
                    swap(*raw, "../../" + slot + "_bank.milo", "../../" + name + "_bank.milo");
                    all.append(raw->begin(), raw->end());
                    const auto made = ark::held(stored(*raw));
                    out.size = made.size, out.unpacked = 0u, out.read = made.read;
                }
                else if (file.name == gen + slot + ".dtb")
                {
                    auto root = dtb::raw(whole(file));
                    dtb::Node *world = root ? child(*root, "WorldDir") : nullptr, *types = world ? child(*world, "types") : nullptr;
                    dtb::Node *type = types ? child(*types, slot) : nullptr, *sound = type ? child(*type, "sound") : nullptr;
                    dtb::Node *bank = sound ? child(*sound, "bank") : nullptr;
                    if (!bank || bank->nodes.size() < 2u)
                        throw Failure(L"The venue script " + wide(file.name) + L" is not as expected.");
                    type->nodes[0].text = name;
                    bank->nodes[1].text = name + "_bank";
                    all += dtb::text(*root);
                    const auto made = ark::held(dtb::write(*root));
                    out.size = made.size, out.unpacked = 0u, out.read = made.read;
                }
                to.push_back(std::move(out));
            };
            for (const library::File &file : theirs)
                if (file.name.rfind(from, 0u) == 0u)
                    add(file);
            if (have.count(gen + slot + ".milo_ps2") == 0u)
                throw Failure(L"A venue is missing from its disc: " + wide(name) + L".");
            // Those of GH2's that they use and do not replace.
            const auto ours = library::disc(0u, from);
            for (size_t before = 0u; before != have.size();)
            {
                before = have.size();
                for (const library::File &file : ours)
                {
                    const std::string base = file.name.substr(file.name.rfind('/') + 1u), stem = base.substr(0u, base.find('.'));
                    if (have.count(file.name) == 0u && (file.name.rfind(gen + slot, 0u) == 0u || all.find(stem) != std::string::npos))
                        add(file);
                }
            }
            s_venues.push_back(name);
        }

        // The help bar's yellow fret. GH2's is a flat placeholder with nothing
        // see-through, which none of its own screens shows: the red one with
        // its colour turned instead, as on the PC (src/ui/help_bar.cpp).
        void addYellowFret()
        {
            const std::string path = "ui/gen/helpbar.milo_ps2", image = "../image/helpbar_fret2.png";
            const auto file = ark::readFile(0u, path);
            auto scene = file ? milo::read(*file) : std::nullopt;
            const auto red = scene ? milo::find(*scene, "hb_fret2.tex") : std::nullopt, yellow = scene ? milo::find(*scene, "hb_fret3.tex") : std::nullopt;
            if (!red || !yellow)
                throw Failure(L"Guitar Hero II's help bar is not as expected.");
            milo::Bytes tex = scene->bodies[*red];
            const auto name = std::search(tex.begin(), tex.end(), image.begin(), image.end());
            // 9 bytes, the bitmap's 32 of which the second is its depth, and 256 colours.
            const size_t palette = static_cast<size_t>(name - tex.begin()) + image.size() + 9u + 32u;
            if (name == tex.end() || palette + 1024u > tex.size() || tex[palette - 31u] != 8u)
                throw Failure(L"Guitar Hero II's help bar is not as expected.");
            for (size_t c = 0u; c < 256u; ++c)
            {
                uint8_t *rgb = tex.data() + palette + 4u * c;
                const float max = std::max({rgb[0], rgb[1], rgb[2]}), min = std::min({rgb[0], rgb[1], rgb[2]});
                if (max <= 0.0f || (max - min) / max <= 0.15f)
                    continue; // the grey rim
                const float bright = std::min(255.0f, max * 1.35f), depth = bright * (max - min) / max;
                rgb[0] = static_cast<uint8_t>(std::lround(bright));
                rgb[1] = static_cast<uint8_t>(std::lround(bright - depth * (1.0f - 55.0f / 60.0f)));
                rgb[2] = static_cast<uint8_t>(std::lround(bright - depth));
            }
            scene->bodies[*yellow] = std::move(tex);
            ark::addFile(path, milo::write(*scene));
        }

        // The same in its pictures: tools/brand.py's patches over its logo,
        // in the nearest of each picture's own colours.
        void addBrand()
        {
            static constexpr uint8_t packed[] = {
#include "brand.inc"
            };
            const auto wrong = [] { return Failure(L"Guitar Hero II's pictures of its name are not as expected."); };
            uint32_t size;
            std::memcpy(&size, packed + 4, 4u);
            std::vector<uint8_t> all(size);
            if (tinfl_decompress_mem_to_mem(all.data(), all.size(), packed + 8, sizeof packed - 8u, TINFL_FLAG_PARSE_ZLIB_HEADER) != all.size())
                throw wrong();
            size_t at = 0u;
            const auto take = [&](size_t n) { if (n > all.size() - at) throw wrong(); const uint8_t *p = all.data() + at; at += n; return p; };
            const auto word = [&] { uint32_t v; std::memcpy(&v, take(4u), 4u); return v; };
            const auto half = [&] { uint16_t v; std::memcpy(&v, take(2u), 2u); return size_t{v}; };
            const auto name = [&] { const size_t n = word(); const uint8_t *p = take(n); return std::string(p, p + n); };
            for (uint32_t left = word(); left != 0u; --left)
            {
                const std::string path = name(), picture = name();
                const auto file = ark::readFile(0u, path);
                auto scene = file ? milo::read(*file) : std::nullopt;
                const auto which = scene ? milo::find(*scene, picture) : std::nullopt;
                if (!which)
                    throw wrong();
                milo::Bytes &tex = scene->bodies[*which];
                constexpr uint8_t begins[] = {1u, 8u, 3u, 0u, 0u, 0u, 0u}; // a bitmap of 256 colours, without smaller ones
                const size_t head = static_cast<size_t>(std::search(tex.begin(), tex.end(), std::begin(begins), std::end(begins)) - tex.begin());
                if (head + 32u > tex.size())
                    throw wrong();
                const size_t wide = tex[head + 7u] | tex[head + 8u] << 8, high = tex[head + 9u] | tex[head + 10u] << 8;
                const size_t colours = head + 32u, dots = colours + 1024u;
                if (dots + wide * high > tex.size())
                    throw wrong();
                const auto colour = [&](size_t index) { return tex.data() + colours + 4u * bitmap::paletteSlot(index, 8u); };
                std::vector<uint8_t> rgb(wide * high * 3u);
                for (size_t i = 0u; i < wide * high; ++i)
                    std::copy_n(colour(tex[dots + i]), 3u, rgb.data() + 3u * i);
                const std::vector<uint8_t> was = rgb;
                for (uint32_t layers = word(); layers != 0u; --layers)
                {
                    const bool copies = *take(1u) != 0u;
                    const size_t x = half(), y = half(), w = half(), h = half();
                    size_t fromX = 0u, fromY = 0u, stepX = 0u, stepY = 0u;
                    if (copies)
                        fromX = half(), fromY = half(), stepX = half(), stepY = half();
                    if (w == 0u || h == 0u || x + w > wide || y + h > high || fromX + (w - 1u) * stepX >= wide || fromY + (h - 1u) * stepY >= high)
                        throw wrong();
                    const uint8_t *paint = take(w * h * (copies ? 1u : 4u));
                    const std::vector<uint8_t> before = copies ? rgb : std::vector<uint8_t>();
                    for (size_t j = 0u; j < h; ++j)
                        for (size_t i = 0u; i < w; ++i)
                        {
                            const uint8_t *from = copies ? before.data() + 3u * ((fromY + j * stepY) * wide + fromX + i * stepX) : paint + 4u * (j * w + i);
                            const uint32_t much = copies ? paint[j * w + i] : from[3];
                            uint8_t *to = rgb.data() + 3u * ((y + j) * wide + x + i);
                            for (size_t c = 0u; c < 3u; ++c)
                                to[c] = static_cast<uint8_t>((from[c] * much + to[c] * (255u - much) + 127u) / 255u);
                        }
                }
                for (size_t i = 0u; i < wide * high; ++i)
                {
                    const uint8_t *want = rgb.data() + 3u * i;
                    if (std::equal(want, want + 3, was.data() + 3u * i))
                        continue;
                    int best = INT_MAX;
                    for (size_t k = 0u; k < 256u; ++k)
                    {
                        const uint8_t *has = colour(k);
                        const int r = has[0] - want[0], g = has[1] - want[1], b = has[2] - want[2], off = r * r + g * g + b * b;
                        if (has[3] >= 127u && off < best)
                            best = off, tex[dots + i] = static_cast<uint8_t>(k);
                    }
                }
                ark::addFile(path, milo::write(*scene));
            }
        }

        // Five rows on the bonus screen for its two, like its second and closer:
        // the port's script gives each its film, and turns the list when there
        // are more.
        void addFilmRows()
        {
            const auto wrong = [] { return Failure(L"Guitar Hero II's bonus screen is not as expected."); };
            const std::string path = "ui/gen/bonus_material.milo_ps2";
            const auto file = ark::readFile(0u, path);
            auto scene = file ? milo::read(*file) : std::nullopt;
            const auto second = scene ? milo::find(*scene, "bm_video2.btn") : std::nullopt, first = scene ? milo::find(*scene, "bm_video3.btn") : std::nullopt;
            const auto hidden = scene ? milo::find(*scene, "bm_hidden.btn") : std::nullopt, rows = scene ? milo::find(*scene, "bm_buttons.view") : std::nullopt;
            if (!second || !first || !hidden || !rows)
                throw wrong();
            const milo::Bytes like = scene->bodies[*second];
            const auto height = [&](milo::Bytes &button, float z) // after its font's name: its place, then that in the whole
            {
                const std::string font = "helveticablackcondensed";
                const auto at = std::search(button.begin(), button.end(), font.begin(), font.end());
                const size_t here = static_cast<size_t>(at - button.begin()) + font.size() + 5u + 44u;
                if (here + 52u > button.size())
                    throw wrong();
                float was, whole;
                std::memcpy(&was, button.data() + here, 4u);
                std::memcpy(&whole, button.data() + here + 48u, 4u);
                whole += (z - was) * 0.85f;
                std::memcpy(button.data() + here, &z, 4u);
                std::memcpy(button.data() + here + 48u, &whole, 4u);
            };
            constexpr float kTop = 88.0f, kApart = 27.0f;
            bool good = milo::replaceStr(scene->bodies[*first], "bm_hidden.btn", "bm_video2.btn") && milo::replaceStr(scene->bodies[*hidden], "bm_video2.btn", "bm_video3.btn") &&
                        milo::replaceStr(scene->bodies[*second], "bm_video3.btn", "bm_movie2.btn");
            height(scene->bodies[*first], kTop);
            height(scene->bodies[*second], kTop - kApart);
            std::string before = "bm_video2.btn";
            for (int i = 2; i < 5; ++i)
            {
                const std::string button = "bm_movie" + std::to_string(i) + ".btn";
                milo::Bytes body = like;
                good = good && milo::replaceStr(body, "bm_video3.btn", i < 4 ? "bm_movie" + std::to_string(i + 1) + ".btn" : "bm_hidden.btn") && milo::addAfter(scene->bodies[*rows], before, button);
                height(body, kTop - kApart * static_cast<float>(i));
                milo::add(*scene, "BandButton", button, std::move(body));
                before = button;
            }
            if (!good)
                throw wrong();
            ark::addFile(path, milo::write(*scene));
        }

        // Guitar Hero's three videos of its making, in GH2's shop at their own
        // price and on its bonus screen under its own two (port/games.dta). The
        // films themselves go beside the archives: copyFilms.
        constexpr const char *kGh1Videos[] = {"video1", "video2", "video3"};
        void nameGh1Videos(const dtb::Node &words)
        {
            for (const char *video : kGh1Videos)
            {
                const dtb::Node *name = dtb::find(words, video), *about = dtb::find(words, std::string(video) + "_shop_desc");
                if (!name || name->nodes.size() < 2u || !about || about->nodes.size() < 2u)
                    throw Failure(L"Guitar Hero's videos are not as expected.");
                locale::add(std::string("gh1_") + video, "Guitar Hero: " + name->nodes[1].text);
                locale::add(std::string("gh1_") + video + "_shop_desc", about->nodes[1].text);
            }
        }
        void addGh1Videos(size_t disc, const std::vector<library::File> &files, std::vector<library::File> &out)
        {
            const auto wrong = [] { return Failure(L"Guitar Hero's videos are not as expected."); };
            const auto put = [&](const std::string &name, const dtb::Node &root)
            {
                const auto made = ark::held(dtb::write(root));
                out.push_back({name, made.size, 0u, made.read});
            };
            // The shop.
            dtb::Macros none;
            const auto sold = dtb::read("config/store.dta", none, [disc](const std::string &path) { return ark::readFile(disc, path); });
            const dtb::Node *theirs = sold ? dtb::find(*sold, "video") : nullptr;
            const auto its = std::find_if(files.rbegin(), files.rend(), [](const library::File &f) { return f.name == "config/gen/store.dtb"; });
            auto store = its != files.rend() ? dtb::raw(whole(*its)) : std::optional(lists("config/gen/store.dtb"));
            dtb::Node *ours = store ? child(*store, "video") : nullptr;
            if (!theirs || !ours)
                throw wrong();
            for (const char *video : kGh1Videos)
            {
                const dtb::Node *one = dtb::find(*theirs, video);
                if (!one)
                    throw wrong();
                dtb::Node as = *one;
                as.nodes[0].text = std::string("gh1_") + video;
                ours->nodes.push_back(std::move(as));
            }
            put("config/gen/store.dtb", *store);

            // The tape in the shop with their own label on.
            dtb::Node career = lists("ui/gen/career.dtb");
            dtb::Node *shop = nullptr;
            for (dtb::Node &n : career.nodes)
                if (n.type == dtb::kCommand && n.nodes.size() > 2u && n.nodes[0].text == "new" && n.nodes[2].text == "store_panel")
                    shop = &n;
            dtb::Node *shown = shop ? child(*shop, "update_store_item_display") : nullptr;
            const auto line = dtb::parse("(video {{store_video_panel find store_video.mat} set diffuse_tex {store_video_panel find {if_else {find_elem (gh1_video1 gh1_video2 gh1_video3) [item_name]} gh1_video.tex store_video.tex}}})");
            if (!shown || shown->nodes.size() < 2u || shown->nodes[1].nodes.empty() || !line || line->nodes.size() != 1u)
                throw wrong();
            // Before its last, which is what it answers to any other kind.
            shown->nodes[1].nodes.insert(shown->nodes[1].nodes.end() - 1, line->nodes[0]);
            put("ui/gen/career.dtb", career);

            const std::string tapes = "ui/gen/store_video.milo_ps2", picture = "../image/videocass.bmp";
            const auto held = ark::readFile(0u, tapes), label = ark::readFile(disc, "ghui/image/gen/videocass.bmp_ps2");
            auto tape = held ? milo::read(*held) : std::nullopt;
            const auto tex = tape ? milo::find(*tape, "store_video.tex") : std::nullopt;
            if (!tex || !label)
                throw wrong();
            milo::Bytes body = tape->bodies[*tex];
            const auto name = std::search(body.begin(), body.end(), picture.begin(), picture.end());
            const size_t at = static_cast<size_t>(name - body.begin()) + picture.size() + 9u;
            if (name == body.end() || at + label->size() != body.size() || !std::equal(label->begin(), label->begin() + 14, body.begin() + static_cast<std::ptrdiff_t>(at)))
                throw wrong();
            std::copy(label->begin(), label->end(), body.begin() + static_cast<std::ptrdiff_t>(at));
            milo::add(*tape, "Tex", "gh1_video.tex", std::move(body));
            ark::addFile(tapes, milo::write(*tape));
        }

        // The venue picker's pictures: those that come with the installer
        // (tools/venue_photos.py), and the page of GH2's own setlist.
        void addVenuePhotos(const fs::path &from)
        {
            const auto wrong = [&] { return Failure(L"The venue photos that come with the installer are missing or damaged:\n" + from.wstring()); };
            std::ifstream in(from, std::ios::binary);
            const std::vector<uint8_t> packed((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            const auto word = [](const std::vector<uint8_t> &b, size_t at) { uint32_t v; std::memcpy(&v, b.data() + at, 4u); return v; };
            if (packed.size() < 8u || std::memcmp(packed.data(), "GHCV", 4u) != 0 || word(packed, 4u) > (64u << 20) || word(packed, 4u) < 4u)
                throw wrong();
            std::vector<uint8_t> all(word(packed, 4u));
            if (tinfl_decompress_mem_to_mem(all.data(), all.size(), packed.data() + 8u, packed.size() - 8u, TINFL_FLAG_PARSE_ZLIB_HEADER) != all.size())
                throw wrong();
            size_t at = 4u;
            const auto next = [&]
            {
                if (all.size() - at < 4u || word(all, at) > all.size() - at - 4u)
                    throw wrong();
                const auto begin = all.begin() + static_cast<std::ptrdiff_t>(at + 4u);
                const auto end = begin + word(all, at);
                at = static_cast<size_t>(end - all.begin());
                return std::vector<uint8_t>(begin, end);
            };
            for (uint32_t left = word(all, 0u); left != 0u; --left)
            {
                const auto name = next();
                ark::addFile(std::string(name.begin(), name.end()), next());
            }
            const std::string image = "setlist2.png";
            const auto file = ark::readFile(0u, "ui/gen/sel_song_quickplay.milo_ps2");
            const auto scene = file ? milo::read(*file) : std::nullopt;
            const auto page = scene ? milo::find(*scene, "setlist2.tex") : std::nullopt;
            if (!page)
                throw Failure(L"Guitar Hero II's setlist is not as expected.");
            const milo::Bytes &tex = scene->bodies[*page];
            const auto name = std::search(tex.begin(), tex.end(), image.begin(), image.end());
            if (static_cast<size_t>(tex.end() - name) < image.size() + 9u + 32u)
                throw Failure(L"Guitar Hero II's setlist is not as expected.");
            ark::addFile("ui/image/gen/ghc_paper.png_ps2", {name + static_cast<std::ptrdiff_t>(image.size() + 9u), tex.end()});
        }

        // A script's screens after the panels they name. A screen finds its
        // panels as it is made, and one that is not there yet stops the game:
        // the PC port gives a screen others once all are made (GH1's win
        // screen the guitar display of the one for an unlocked guitar).
        bool panelsFirst(dtb::Node &script)
        {
            const auto made = [](const dtb::Node &n)
            { return n.type == dtb::kCommand && n.nodes.size() > 2u && n.nodes[0].text == "new" ? n.nodes[2].text : std::string(); };
            bool moved = false;
            for (size_t i = 0u; i < script.nodes.size(); ++i)
            {
                const dtb::Node *panels = made(script.nodes[i]).empty() ? nullptr : dtb::find(script.nodes[i], "panels");
                std::set<std::string> named;
                for (size_t n = 1u; panels && n < panels->nodes.size(); ++n)
                    named.insert(panels->nodes[n].text);
                size_t to = i;
                for (size_t later = i + 1u; later < script.nodes.size() && !named.empty(); ++later)
                    if (const std::string name = made(script.nodes[later]); !name.empty() && named.count(name) != 0u)
                    {
                        std::rotate(script.nodes.begin() + to, script.nodes.begin() + later, script.nodes.begin() + later + 1u);
                        ++to;
                        moved = true;
                    }
                i = to;
            }
            return moved;
        }

        // A game as itself: `theirs`, less what GH2 has byte for byte. GH2's
        // lists as its disc has them stand in for those added to (`listed`).
        void addFront(std::map<std::string, library::File> &all, const std::string &game, std::map<std::string, library::File> theirs,
                      const std::vector<library::File> &listed)
        {
            const std::map<std::string, library::File> shared = all;
            std::map<std::string, library::File> own;
            for (library::File &file : library::disc(0u, ""))
                own[file.name] = std::move(file);
            const auto keep = [&](const std::string &name, const dtb::Node &root)
            {
                const auto made = ark::held(dtb::write(root));
                theirs[name] = {name, made.size, 0u, made.read, {}};
            };
            if (theirs.count("config/gen/songs.dtb") == 0u) // GH2's songs that no list of its has (the lessons'), then its own
            {
                dtb::Node songs = lists("config/gen/songs.dtb");
                std::set<std::string> gone;
                const dtb::Node campaign = lists("config/gen/campaign.dtb"), store = lists("config/gen/store.dtb");
                if (const dtb::Node *order = dtb::find(campaign, "order"))
                    for (const dtb::Node &tier : order->nodes)
                        for (const dtb::Node &song : tier.nodes)
                            gone.insert(keyOf(song));
                if (const dtb::Node *sold = dtb::find(store, "song"))
                    for (const dtb::Node &song : sold->nodes)
                        gone.insert(keyOf(song));
                std::erase_if(songs.nodes, [&](const dtb::Node &n) { return n.type == dtb::kArray && gone.count(keyOf(n)) != 0u; });
                std::set<std::string> its;
                for (const auto &[tier, names] : library::added().setlists[game])
                    its.insert(names.begin(), names.end());
                for (const std::string &text : library::added().songs)
                    if (const auto entry = dtb::parse(text); entry && entry->nodes.size() == 1u && its.count(keyOf(entry->nodes[0])) != 0u)
                        songs.nodes.push_back(entry->nodes[0]);
                keep("config/gen/songs.dtb", songs);
            }
            if (const auto settings = theirs.find("config/gen/gh2.dtb"); settings != theirs.end())
            {
                auto config = dtb::raw(whole(settings->second));
                if (!config)
                    throw Failure(L"The settings of " + wide(game) + L" could not be read.");
                config->nodes.push_back(addedList());
                keep("config/gen/gh2.dtb", *config);
            }
            std::vector<std::pair<std::string, dtb::Node>> ordered;
            for (const auto &[name, file] : theirs)
                if (name.rfind("ui/gen/", 0u) == 0u && name.ends_with(".dtb"))
                    if (auto script = dtb::raw(whole(file)); script && panelsFirst(*script))
                        ordered.emplace_back(name, std::move(*script));
            for (const auto &[name, script] : ordered)
                keep(name, script);
            const std::string locale = "ui/eng/gen/locale.dtb";
            const auto its = theirs.find(locale);
            auto words = its != theirs.end() ? dtb::raw(whole(its->second)) : std::optional(lists(locale));
            if (!words)
                throw Failure(L"The words of " + wide(game) + L" could not be read.");
            rename(*words);
            std::set<std::string> known;
            for (const dtb::Node &line : words->nodes)
                known.insert(keyOf(line));
            for (const auto &[token, text] : library::added().text)
                if (known.insert(token).second)
                    words->nodes.push_back(dtb::array({dtb::symbol(token), dtb::string(text)}));
            // A guitar or finish nobody has written about says nothing, where
            // the game would show the word's own name.
            for (const char *path : {"config/gen/guitars.dtb", "config/gen/store.dtb"})
            {
                const auto it = theirs.find(path);
                const auto list = it != theirs.end() ? dtb::raw(whole(it->second)) : std::nullopt;
                std::vector<std::string> keys;
                for (const char *shelf : {"guitar", "skin"})
                    if (const dtb::Node *sold = list ? dtb::find(*list, shelf) : nullptr)
                        for (const dtb::Node &n : sold->nodes)
                            keys.push_back(keyOf(n));
                for (const dtb::Node &guitar : list ? list->nodes : std::vector<dtb::Node>())
                    if (const dtb::Node *skins = guitar.type == dtb::kArray ? dtb::find(guitar, "skins") : nullptr)
                    {
                        keys.push_back(keyOf(guitar));
                        for (const dtb::Node &n : skins->nodes)
                            keys.push_back(keyOf(n));
                    }
                for (const std::string &key : keys)
                    for (const char *kind : {"_desc", "_shop_desc", "_locked_desc"})
                        if (known.count(key) != 0u && known.insert(key + kind).second)
                            words->nodes.push_back(dtb::array({dtb::symbol(key + kind), dtb::string("")}));
            }
            keep(locale, *words);
            for (const library::File &file : listed)
                if (theirs.count(file.name) == 0u && own.count(file.name) != 0u)
                    theirs[file.name] = own[file.name];
            size_t kept = 0u, same = 0u;
            uint64_t size = 0u;
            for (auto &[name, file] : theirs)
            {
                if (name.ends_with(".pss") || (name.rfind("songs/", 0u) == 0u && shared.count(name) != 0u))
                    continue;
                if (name.rfind("char/og/guitars/", 0u) == 0u && shared.count(name) != 0u && own.count(name) != 0u)
                    continue; // GH2's model as it was made over for all (installHiddenGuitars)
                if (const auto ours = own.find(name); ours != own.end() && shared.count(name) == 0u && !file.make && ours->second.size == file.size &&
                                                      ours->second.unpacked == file.unpacked && whole(ours->second) == whole(file))
                {
                    ++same;
                    continue;
                }
                ++kept;
                size += file.size;
                library::File out = std::move(file);
                out.name = "front/" + game + "/" + name;
                all[out.name] = std::move(out);
            }
            std::cerr << "[installer] " << game << " as itself: " << kept << " files, " << (size >> 20) << " MB; " << same << " are GH2's own" << std::endl;
        }

        // When the singer's mouth is open in every song, for a singer whose
        // face has one pose for it, ghc/sung.bin: "GSUN", how many songs, for
        // each in the order of its name's hash {hash, first, count}, then
        // all their {from, to} in ms.
        library::File sungFile(const std::map<std::string, library::File> &all)
        {
            auto sung = library::added().sung;
            const auto add = [&](const std::string &path, const auto &bytes)
            {
                const std::string stem = path.substr(path.rfind('/') + 1u);
                if (path.rfind("songs/", 0u) == 0u && path.ends_with(".voc") && !sung.count(stem.substr(0u, stem.size() - 4u)))
                    sung[stem.substr(0u, stem.size() - 4u)] = custom::vocMouthOpen(bytes());
            };
            for (const auto &[name, file] : all)
                if (file.read)
                    add(name, [&, &from = file] { return whole(from); });
            for (const library::File &file : library::disc(0u, "songs/"))
                add(file.name, [&] { return whole(file); });
            std::map<uint64_t, const std::vector<std::pair<float, float>> *> order;
            for (const auto &[song, open] : sung)
                if (!open.empty())
                    order[hash(song)] = &open;
            milo::Bytes head, times;
            milo::putU32(head, 0x4e555347u);
            milo::putU32(head, static_cast<uint32_t>(order.size()));
            uint32_t first = 0u;
            for (const auto &[of, open] : order)
            {
                for (const uint32_t v : {static_cast<uint32_t>(of), static_cast<uint32_t>(of >> 32u), first, static_cast<uint32_t>(open->size())})
                    milo::putU32(head, v);
                first += static_cast<uint32_t>(open->size());
                for (const auto &[from, to] : *open)
                    for (const float at : {from, to})
                        milo::putU32(times, static_cast<uint32_t>(static_cast<int32_t>(std::lround(at * 1000.0f))));
            }
            head.insert(head.end(), times.begin(), times.end());
            std::cerr << "[installer] " << order.size() << " songs with singing, " << first << " times a mouth opens" << std::endl;
            const auto made = ark::held(std::move(head));
            return {"ghc/sung.bin", made.size, 0u, made.read, {}};
        }

        std::vector<library::File> convert(Job &job, const std::optional<size_t> (&at)[kDiscs])
        {
            std::vector<library::File> venues, files, listed;
            gh1::ownMotionOnly = true;
            if (at[kGh1])
            {
                Step step(job, 330, 420, L"Converting Guitar Hero: songs, characters and guitars");
                installGh1();
                step.at(1u, 2u);
                step.say(L"Converting Guitar Hero: venues");
                const auto career = library::added().fronts.find("gh1");
                if (career == library::added().fronts.end())
                    throw Failure(L"Guitar Hero's career could not be read from its disc.");
                const size_t layer = career->second;
                dtb::Macros none;
                const auto words = dtb::read("ghui/eng/locale.dta", none, [&](const std::string &path) { return ark::readFile(*at[kGh1], path); });
                const auto theirs = library::layer(layer);
                for (const auto &[name, slot] : kGh1Venues)
                {
                    addVenue(venues, theirs, slot, std::string("gh1_") + name);
                    const dtb::Node *line = words ? dtb::find(*words, std::string(name) == "small_club_multi" ? "small_club" : name) : nullptr;
                    if (line && line->nodes.size() > 1u)
                        locale::add(std::string("gh1_") + name, line->nodes[1].text);
                }
                if (words)
                    nameGh1Videos(*words);
                addGuitarList(*at[kGh1], listed);
            }
            if (at[kGh80s])
            {
                Step step(job, 420, 440, L"Adding Rocks the 80s");
                installEighties();
                dtb::Macros none;
                const auto words = dtb::read("ui/eng/locale.dta", none, [&](const std::string &path) { return ark::readFile(*at[kGh80s], path); });
                const auto theirs = library::disc(*at[kGh80s], "world/");
                for (const char *slot : {"battle", "small1", "small2", "theatre", "fest", "arena"})
                {
                    addVenue(venues, theirs, slot, std::string("gh80s_") + slot);
                    for (const char *kind : {"", "_address"})
                        if (const dtb::Node *line = words ? dtb::find(*words, std::string(slot) + kind) : nullptr; line && line->nodes.size() > 1u)
                            locale::add(std::string("gh80s_") + slot + kind, line->nodes[1].text);
                }
            }
            if (at[kGh2x])
            {
                Step step(job, 440, 450, L"Adding the Xbox 360 songs");
                addXboxSongs(*at[kGh2x]);
            }
            installGuitarCopy();
            const auto slow = addLists(listed);
            installHiddenGuitars(); // the two models of them that each game shares
            addYellowFret();
            addBrand();
            addVenuePhotos(job.program.parent_path() / "venues.bin");
            addFilmRows();
            files = library::made();
            if (at[kGh1])
            {
                addGh1Videos(*at[kGh1], files, listed);
                files = library::made();
            }
            const auto sound = [from = files, xbox = at[kGh2x]](const std::string &name) -> std::unique_ptr<vgs::Pcm>
            {
                const auto its = std::find_if(from.begin(), from.end(), [&](const library::File &f) { return f.name == name; });
                if (its == from.end())
                    return nullptr;
                // One of the 360's is encoded when it is written: slowed from what that is made of.
                return its->make && xbox ? mogg::open(*xbox, name.substr(0u, name.size() - 4u) + ".mogg") : slowed::decoded(whole(*its));
            };
            for (library::File &file : slowed::files(slow, sound))
                files.push_back(std::move(file));
            if (at[kGh1])
                for (library::File &file : library::whenIn(*at[kGh1]))
                {
                    file.name = "gh1/" + file.name;
                    venues.push_back(std::move(file));
                }
            // GH1's unused Stratocaster (gh1::kExtra): Rock Band 2's will do better.
            const std::string unused = std::string("/") + gh1::kExtra.finish.outfit + ".";
            for (auto *from : {&files, &venues})
                std::erase_if(*from, [&](const library::File &f) { return f.name.find(unused) != std::string::npos; });
            // The lists last: they hold everything.
            std::map<std::string, library::File> all;
            for (auto *from : {&files, &venues, &listed})
                for (library::File &file : *from)
                    all[file.name] = file;
            const auto byName = [](std::vector<library::File> from)
            {
                std::map<std::string, library::File> to;
                for (library::File &file : from)
                    to[file.name] = std::move(file);
                return to;
            };
            if (at[kGh1])
            {
                gh1::addHighway(*at[kGh1]);
                auto theirs = byName(library::layer(library::added().fronts.at("gh1")));
                for (library::File &file : library::highway())
                    if (auto made = file.make())
                        theirs[file.name] = {file.name, made->size, 0u, made->read, {}};
                // The Stratocaster has no place in its list either.
                const auto guitars = theirs.find("config/gen/guitars.dtb");
                auto list = guitars != theirs.end() ? dtb::raw(whole(guitars->second)) : std::nullopt;
                if (!list || std::erase_if(list->nodes, [](const dtb::Node &n) { return keyOf(n) == gh1::kExtra.guitar; }) != 1u)
                    throw Failure(L"Guitar Hero's guitars are not as expected.");
                const auto fewer = ark::held(dtb::write(*list));
                theirs["config/gen/guitars.dtb"] = {"config/gen/guitars.dtb", fewer.size, 0u, fewer.read, {}};
                // The menus' music, streamed off its disc.
                const auto settings = theirs.find("config/gen/synth.dtb"); // without it they have GH2's
                auto synth = settings != theirs.end() ? dtb::raw(whole(settings->second)) : std::nullopt;
                dtb::Node *music = synth ? child(*synth, "metamusic") : nullptr;
                if (const dtb::Node *loops = music ? dtb::find(*music, "music") : nullptr)
                    for (size_t i = 1u; i < loops->nodes.size(); ++i)
                    {
                        const std::string name = "sfx/streams/" + loops->nodes[i].text + ".vgs";
                        for (library::File &file : library::disc(*at[kGh1], name))
                            theirs[name] = std::move(file);
                        if (theirs.count(name) == 0u)
                            throw Failure(L"Guitar Hero's menu music is missing from its disc: " + wide(name) + L".");
                    }
                addFront(all, "gh1", std::move(theirs), listed);
            }
            if (at[kGh80s])
            {
                auto theirs = byName(library::disc(*at[kGh80s], ""));
                if (const auto front = library::added().fronts.find("gh80s"); front != library::added().fronts.end())
                    for (library::File &file : library::layer(front->second))
                        theirs[file.name] = std::move(file);
                addFront(all, "gh80s", std::move(theirs), listed);
            }
            all["ghc/sung.bin"] = sungFile(all);
            std::vector<library::File> out;
            for (auto &[name, file] : all)
                out.push_back(std::move(file));
            return out;
        }

        struct Place
        {
            uint64_t hash;
            uint32_t part, offset, size, unpacked;
        };
        static_assert(sizeof(Place) == 24u);

        void writeLibrary(Job &job, std::vector<library::File> &files)
        {
            Step step(job, 450, 920, L"Writing the added songs, characters and venues");
            // A song still to be encoded counts as an usual one's size.
            uint64_t all = 0u, done = 0u;
            for (const library::File &file : files)
                all += file.make ? 30u << 20 : file.size;
            const fs::path gen = job.to / "GEN";
            for (int n = 0;; ++n) // what an earlier run left
                if (std::error_code none; !fs::remove(gen / ("ADDED_" + std::to_string(n) + ".ARK"), none))
                    break;
            std::vector<uint32_t> parts;
            std::vector<Place> places;
            std::optional<Out> out;
            const auto close = [&]
            {
                if (!out)
                    return;
                out->pad();
                parts.push_back(static_cast<uint32_t>(out->size()));
                out->close();
                out.reset();
            };
            std::vector<uint8_t> buffer(kChunk);
            // Songs first, in parts of their own: the rest is small and changes more.
            std::stable_partition(files.begin(), files.end(), [](const library::File &f) { return f.name.rfind("songs/", 0u) == 0u; });
            bool songs = false; // what the open part holds
            std::map<std::pair<uint32_t, std::string>, Place> written; // by size and contents, all but the songs
            for (library::File &file : files)
            {
                std::optional<ark::Made> made;
                if (file.make)
                {
                    step.say(L"Converting " + wide(file.name.substr(file.name.rfind('/') + 1u)));
                    made = file.make();
                    if (!made)
                    {
                        std::cerr << "[installer] nothing made for " << file.name << std::endl;
                        done += 30u << 20;
                        continue;
                    }
                    file.size = made->size;
                    file.read = made->read;
                }
                else if (file.name.rfind("songs/", 0u) == 0u)
                    step.say(L"Writing " + wide(file.name));
                else
                    step.say(L"Writing the added songs, characters and venues");
                const bool song = file.name.rfind("songs/", 0u) == 0u;
                if (out && (out->size() + file.size > kMostInPart || (!song && songs)))
                    close();
                if (!song)
                {
                    const auto bytes = whole(file);
                    const auto [place, first] = written.try_emplace({file.size, sha1Hex(bytes.data(), bytes.size())}, Place{});
                    if (!first && place->second.unpacked == file.unpacked)
                    {
                        places.push_back(place->second);
                        places.back().hash = hash(file.name);
                        done += made ? 30u << 20 : file.size;
                        file.read = nullptr;
                        continue;
                    }
                    if (out && out->size() + file.size > kMostInPart)
                        close();
                    if (!out)
                        out.emplace(gen / ("ADDED_" + std::to_string(parts.size()) + ".ARK"));
                    place->second = {0u, static_cast<uint32_t>(parts.size()), static_cast<uint32_t>((out->size() + kSector - 1u) / kSector * kSector), file.size, file.unpacked};
                }
                if (!out)
                    out.emplace(gen / ("ADDED_" + std::to_string(parts.size()) + ".ARK"));
                songs = song;
                out->pad();
                places.push_back({hash(file.name), static_cast<uint32_t>(parts.size()), static_cast<uint32_t>(out->size()), file.size, file.unpacked});
                const uint64_t weight = made ? 30u << 20 : file.size;
                for (uint32_t at = 0u; at < file.size;)
                {
                    const size_t want = std::min<size_t>(made ? 256u << 10 : kChunk, file.size - at);
                    if (file.read(at, buffer.data(), want) != want)
                        throw Failure(L"Could not read " + wide(file.name) + L" from its disc image. It may be a bad copy.");
                    out->write(buffer.data(), want);
                    at += static_cast<uint32_t>(want);
                    step.at(done + weight * at / file.size, all);
                }
                done += weight;
                file.read = nullptr;
            }
            close();
            std::sort(places.begin(), places.end(), [](const Place &a, const Place &b) { return a.hash < b.hash; });
            for (size_t i = 1u; i < places.size(); ++i)
                if (places[i].hash == places[i - 1u].hash)
                    throw Failure(L"Two added files share a name. This is a fault in the installer.");
            Out list(gen / "ADDED.HDR");
            const uint32_t head[4] = {0x41434847u, 1u, static_cast<uint32_t>(parts.size()), static_cast<uint32_t>(places.size())};
            list.write(head, sizeof head);
            list.write(parts.data(), parts.size() * 4u);
            list.write(places.data(), places.size() * sizeof(Place));
            list.close();
        }

        // The films the shop sells, as they are on their discs. Not the games'
        // openings, which are never shown.
        void copyFilms(Job &job, DiscImage &game, const std::optional<size_t> &gh1)
        {
            Step step(job, 920, 960, L"Copying the videos");
            const fs::path to = job.to / "VIDEOS";
            std::error_code none;
            fs::create_directories(to, none);
            constexpr uint64_t kAll = 1800u << 20;
            uint64_t done = 0u;
            for (const char *name : {"HMX.PSS", "WG.PSS"})
            {
                copyFromDisc(game, std::string("VIDEOS/") + name, to / name, step, done, kAll);
                done += fs::file_size(to / name);
            }
            if (!gh1)
                return;
            size_t copied = 0u;
            std::vector<uint8_t> buffer(kChunk);
            for (const library::File &file : library::disc(*gh1, "videos/"))
                for (const auto &[name, as] : {std::pair("videos/wavegroup.pss", "WAVEGROUP.PSS"), std::pair("videos/character.pss", "CHARACTER.PSS"), std::pair("videos/venues.pss", "VENUES.PSS")})
                    if (file.name == name)
                    {
                        step.say(L"Copying the videos: Guitar Hero");
                        Out out(to / as);
                        for (uint32_t at = 0u; at < file.size;)
                        {
                            const size_t want = std::min<size_t>(kChunk, file.size - at);
                            if (file.read(at, buffer.data(), want) != want)
                                throw Failure(L"The Guitar Hero disc image ends too soon. It may be a bad copy.");
                            out.write(buffer.data(), want);
                            at += static_cast<uint32_t>(want);
                            step.at(done += want, kAll);
                        }
                        out.close();
                        ++copied;
                    }
            if (copied != std::size(kGh1Videos))
                throw Failure(L"Guitar Hero's videos are not as expected.");
        }

        void copyLocal(const fs::path &from, const fs::path &to)
        {
            std::ifstream in(from, std::ios::binary);
            const std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (bytes.empty())
                throw Failure(L"The Xbox program that comes with the installer is missing:\n" + from.wstring());
            Out out(to);
            out.write(bytes.data(), bytes.size());
            out.close();
        }

        void all(Job &job)
        {
            Step first(job, 0, 10, L"Checking the discs");
            if (!fs::is_regular_file(job.program))
                throw Failure(L"The Xbox program that comes with the installer is missing:\n" + job.program.wstring());
            for (int d = 0; d < kDiscs; ++d)
            {
                if (job.disc[d].empty())
                {
                    if (d == kGh2)
                        throw Failure(L"Guitar Hero II (PS2) is needed: it is the game everything else is added to.");
                    continue;
                }
                std::wstring why;
                const Disc is = identify(job.disc[d], why);
                if (is != d)
                    throw Failure(std::wstring(L"The file picked for ") + kNames[d] + L" is not that disc.\n" +
                                  (is == kDiscs ? why : std::wstring(L"It is ") + kNames[is] + L"."));
            }
            std::string error;
            const auto game = DiscImage::open(job.disc[kGh2], error);
            DiscImage::Extent program;
            if (!game || !game->find(kExecutable, program))
                throw Failure(L"This needs the American Guitar Hero II disc (SLUS-21447).");
            std::vector<uint8_t> elf(program.size);
            if (game->readExtent(program, 0u, elf.data(), elf.size()) != elf.size() || sha1Hex(elf.data(), elf.size()) != kExecutableSha1)
                throw Failure(L"This Guitar Hero II disc image has been changed or is a bad copy.");

            std::error_code none;
            fs::create_directories(job.to / "GEN", none);
            if (!fs::is_directory(job.to / "GEN"))
                throw Failure(L"Could not make the folder " + job.to.wstring() + L".");
            fs::remove(job.to / "default.xbe", none); // back once all else is there
            DiscImage::Extent hdr, arc;
            game->find("GEN/MAIN.HDR", hdr);
            game->find("GEN/MAIN_0.ARK", arc);
            const auto room = [&](const char *name) { const auto n = fs::file_size(job.to / "GEN" / name, none); return none ? 0u : n; };
            uint64_t needed = 64u << 20, have = room("MAIN_0.ARK");
            for (int n = 0; const auto size = room(("ADDED_" + std::to_string(n) + ".ARK").c_str()); ++n)
                have += size;
            needed += uint64_t(arc.size) + (820u << 20); // and its films
            for (const auto &film : fs::directory_iterator(job.to / "VIDEOS", none))
                have += film.file_size(none);
            if (!job.disc[kGh1].empty()) needed += 2150u << 20;
            if (!job.disc[kGh80s].empty()) needed += 1500u << 20;
            if (!job.disc[kGh2x].empty()) needed += 700u << 20;
            const auto space = fs::space(job.to, none);
            if (!none && space.available + have < needed)
                throw Failure(L"There is not enough room there. It needs " + std::to_wstring((needed - have) >> 20) + L" MB free.");

            {
                Step step(job, 10, 330, L"Copying Guitar Hero II");
                const auto memory = memoryOf(elf);
                Out out(job.to / "program.bin");
                out.write(memory.data(), memory.size());
                out.close();
                const uint64_t both = uint64_t(hdr.size) + arc.size;
                copyFromDisc(*game, "GEN/MAIN.HDR", job.to / "GEN" / "MAIN.HDR", step, 0u, both);
                copyFromDisc(*game, "GEN/MAIN_0.ARK", job.to / "GEN" / "MAIN_0.ARK", step, hdr.size, both);
            }
            for (const Disc d : {kGh80s, kGh1, kGh2x}) // the order the PC port searches them in
                if (!job.disc[d].empty() && !ark::addDisc(job.disc[d]))
                    throw Failure(std::wstring(L"Could not open ") + kNames[d] + L".");
            library::openDiscs(*game);
            std::optional<size_t> at[kDiscs];
            for (int d = 0; d < kDiscs; ++d)
                if (!job.disc[d].empty() && !(at[d] = games::disc(kGame[d])))
                    throw Failure(std::wstring(L"Could not read the archive of ") + kNames[d] + L".");
            auto files = convert(job, at);
            writeLibrary(job, files);
            copyFilms(job, *game, at[kGh1]);

            Step last(job, 960, 999, L"Checking what was written");
            std::vector<uint8_t> ours(kChunk), disc(kChunk);
            std::ifstream copy(job.to / "GEN" / "MAIN_0.ARK", std::ios::binary);
            for (uint64_t from = 0u; from < arc.size; from += kChunk)
            {
                const size_t want = static_cast<size_t>(std::min<uint64_t>(kChunk, arc.size - from));
                copy.read(reinterpret_cast<char *>(ours.data()), static_cast<std::streamsize>(want));
                if (static_cast<size_t>(copy.gcount()) != want || game->readExtent(arc, from, disc.data(), want) != want ||
                    std::memcmp(ours.data(), disc.data(), want) != 0)
                    throw Failure(L"The copy of Guitar Hero II does not match its disc. Check the drive it was written to.");
                last.at(from + want, arc.size);
            }
            copyLocal(job.program, job.to / "default.xbe");
        }
    }

    Disc identify(const std::filesystem::path &image, std::wstring &why)
    {
        std::string error;
        const auto volume = gh2::Volume::open(image, error);
        if (!volume)
        {
            why = L"It could not be read: " + wide(error) + L".";
            return kDiscs;
        }
        const std::string game = gh2::games::of(volume->serial());
        for (int d = 0; d < kDiscs; ++d)
            if (game == kGame[d])
                return static_cast<Disc>(d);
        why = L"It is not one of the four Guitar Hero discs.";
        return kDiscs;
    }

    std::wstring run(Job &job)
    {
        try
        {
            all(job);
            job.done = 1000;
            job.say(L"Ready. Copy the folder to your Xbox.");
            return {};
        }
        catch (const Failure &f)
        {
            return f.words;
        }
        catch (const Stopped &)
        {
            return L"Stopped. The folder is not finished; run the installer again to finish it.";
        }
        catch (const std::exception &e)
        {
            return L"Something went wrong: " + wide(e.what());
        }
    }
}
