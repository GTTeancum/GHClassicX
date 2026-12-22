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
// ADDED.HDR, little-endian: "GHCA", version 1, how many parts, how many files,
// each part's size, then the files in the order of `hash`: u64 hash of the
// name (FNV-1a), u32 part, offset, size, unpacked size.
#include "prepare.h"

#include "library.h"

#include "content/games.h"
#include "content/hidden_guitars.h"
#include "content/locale.h"
#include "content/mogg.h"
#include "content/setlists.h"
#include "content/songs.h"
#include "disc/sha1.h"
#include "disc/volume.h"
#include "formats/dtb.h"
#include "gh1/clips.h"
#include "gh1/guitars.h"
#include "gh1/install.h"
#include "gh1/venues.h"
#include "gh80s/install.h"
#include "milo/milo.h"
#include "ps2_runtime.h"
#include "runtime/ps2_disc_image.h"

#include <algorithm>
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
                    // The 360 slows a song down itself; it has no practice audio.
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

        // GH2's lists with everything added after what they had.
        std::vector<std::string> s_venues; // added, by name

        void addLists(std::vector<library::File> &out)
        {
            const library::Added &added = library::added();
            const auto put = [&](const std::string &name, const dtb::Node &root)
            {
                const auto made = ark::held(dtb::write(root));
                out.push_back({name, made.size, 0u, made.read});
            };
            dtb::Node songs = lists("config/gen/songs.dtb");
            for (const std::string &text : added.songs)
            {
                const auto entry = dtb::parse(text);
                if (entry && entry->nodes.size() == 1u && !dtb::find(songs, keyOf(entry->nodes[0])))
                    songs.nodes.push_back(entry->nodes[0]);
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
            put("config/gen/gh2.dtb", config);
            put("ui/gen/ui.dtb", menus);

            dtb::Node words = lists("ui/eng/gen/locale.dtb");
            std::set<std::string> known;
            for (const dtb::Node &line : words.nodes)
                known.insert(keyOf(line));
            for (const auto &[token, text] : added.text)
                if (known.insert(token).second)
                    words.nodes.push_back(dtb::array({dtb::symbol(token), dtb::string(text)}));
            put("ui/eng/gen/locale.dtb", words);

            // What was added and whose it is, for the game's menus to offer.
            dtb::Node all = dtb::array({}), sets = dtb::array({dtb::symbol("songs")}), outfits = dtb::array({dtb::symbol("outfits")});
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
            all.nodes = {sets, outfits};
            put("ghc/gen/library.dtb", all);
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

        std::vector<library::File> convert(Job &job, const std::optional<size_t> (&at)[kDiscs])
        {
            std::vector<library::File> venues, files, listed;
            if (at[kGh1])
            {
                Step step(job, 330, 420, L"Converting Guitar Hero: songs, characters and guitars");
                gh1::ownMotionOnly = true;
                installGh1();
                step.at(1u, 2u);
                step.say(L"Converting Guitar Hero: venues");
                const size_t layer = ark::addLayer(at[kGh1]);
                gh1::addVenues(layer, *at[kGh1]);
                static const std::pair<const char *, const char *> kVenues[] = {
                    {"basement", "battle"}, {"small_club", "small1"}, {"big_club", "big"}, {"theatre", "theatre"},
                    {"fest", "fest"}, {"arena", "arena"}, {"small_club_multi", "small2"}};
                dtb::Macros none;
                const auto words = dtb::read("ghui/eng/locale.dta", none, [&](const std::string &path) { return ark::readFile(*at[kGh1], path); });
                const auto theirs = library::layer(layer);
                for (const auto &[name, slot] : kVenues)
                {
                    addVenue(venues, theirs, slot, std::string("gh1_") + name);
                    const dtb::Node *line = words ? dtb::find(*words, std::string(name) == "small_club_multi" ? "small_club" : name) : nullptr;
                    if (line && line->nodes.size() > 1u)
                        locale::add(std::string("gh1_") + name, line->nodes[1].text);
                }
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
            addLists(listed);
            files = library::made();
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
                    all[file.name] = std::move(file);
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
            Step step(job, 450, 960, L"Writing the added songs, characters and venues");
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
            needed += uint64_t(arc.size);
            if (!job.disc[kGh1].empty()) needed += 1300u << 20;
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
