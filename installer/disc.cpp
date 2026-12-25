// The four discs: PS2 images read here, and the PC port's archive layer over
// all of them (src/disc/ark.cpp), which holds every file the conversions make.
#include "library.h"
#include "disc/ark.cpp"

#include <cctype>

namespace
{
    DiscImage *s_disc = nullptr;
    std::string upper(std::string s)
    {
        for (char &c : s)
            c = c == '\\' ? '/' : static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return s;
    }
}

DiscImage *ps2ConfiguredDisc() { return s_disc; }

std::unique_ptr<DiscImage> DiscImage::open(const std::filesystem::path &path, std::string &error)
{
    auto disc = std::make_unique<DiscImage>();
    disc->m_in.open(path, std::ios::binary);
    if (!disc->m_in)
    {
        error = "it could not be opened";
        return nullptr;
    }
    uint8_t volume[kSectorSize];
    if (disc->readExtent({16u, UINT32_MAX}, 0u, volume, sizeof volume) != sizeof volume ||
        std::memcmp(volume + 1, "CD001", 5u) != 0)
    {
        error = "it is not a PS2 or Xbox 360 disc image";
        return nullptr;
    }
    uint32_t root, size;
    std::memcpy(&root, volume + 158, 4u);
    std::memcpy(&size, volume + 166, 4u);
    disc->list(root, size, "", 0);
    return disc;
}

void DiscImage::list(uint32_t sector, uint32_t size, const std::string &prefix, int depth)
{
    if (depth > 8 || size > 1u << 24)
        return;
    std::vector<uint8_t> dir(size);
    dir.resize(readExtent({sector, size}, 0u, dir.data(), size));
    for (size_t at = 0u; at + 33u < dir.size();)
    {
        const size_t length = dir[at];
        if (length == 0u) // records never cross a sector
        {
            at = (at / kSectorSize + 1u) * kSectorSize;
            continue;
        }
        const size_t named = dir[at + 32u];
        if (length < 33u + named || at + length > dir.size())
            return;
        Extent file;
        std::memcpy(&file.lbn, dir.data() + at + 2u, 4u);
        std::memcpy(&file.size, dir.data() + at + 10u, 4u);
        std::string name(reinterpret_cast<const char *>(dir.data() + at + 33u), named);
        name = name.substr(0u, name.find(';'));
        if (named != 1u || dir[at + 33u] > 1u) // not the folder itself or its parent
        {
            if (dir[at + 25u] & 2u)
                list(file.lbn, file.size, prefix + upper(name) + "/", depth + 1);
            else
                m_files[prefix + upper(name)] = file;
        }
        at += length;
    }
}

bool DiscImage::find(const std::string &path, Extent &out) const
{
    std::string name = upper(path);
    name = name.substr(name.find_first_not_of('/') == std::string::npos ? 0u : name.find_first_not_of('/'));
    const auto it = m_files.find(name);
    if (it == m_files.end())
        return false;
    out = it->second;
    return true;
}

size_t DiscImage::readExtent(const Extent &from, uint64_t offset, uint8_t *dst, size_t size)
{
    if (offset >= from.size)
        return 0u;
    size = static_cast<size_t>(std::min<uint64_t>(size, from.size - offset));
    const std::lock_guard lock(m_mutex);
    m_in.clear();
    m_in.seekg(static_cast<std::streamoff>(uint64_t(from.lbn) * kSectorSize + offset));
    m_in.read(reinterpret_cast<char *>(dst), static_cast<std::streamsize>(size));
    return static_cast<size_t>(m_in.gcount());
}

namespace library
{
    using namespace gh2;

    void openDiscs(DiscImage &game)
    {
        s_disc = &game;
        PS2Runtime none;
        static const Addresses nowhere{};
        ark::install(none, nowhere);
    }

    // GH2's files the conversions add to (ark::addFix), before they are.
    std::vector<std::string> changed()
    {
        std::vector<std::string> out;
        for (const auto &[name, fixes] : gh2::ark::s_discs[0].fixes)
            out.push_back(name);
        return out;
    }

    static bool ofHighway(const std::string &name) { return name.rfind("track/", 0u) == 0u || name.rfind("hud/", 0u) == 0u; }
    std::vector<File> highway()
    {
        std::vector<File> out;
        for (const auto &[name, makers] : gh2::ark::s_discs[0].makers)
            if (ofHighway(name))
                out.push_back({name, 0u, 0u, nullptr, makers.back().make});
        return out;
    }

    std::vector<File> whenIn(size_t venuesOf)
    {
        std::map<std::string, File> all; // the disc searched first wins
        for (size_t d = gh2::ark::s_discs.size(); d-- > 0u;)
            if (d != venuesOf)
                for (const auto &[name, makers] : gh2::ark::s_discs[d].makers)
                    if (!ofHighway(name))
                        all[name] = {name, 0u, 0u, nullptr, makers.back().make};
        std::vector<File> out;
        for (auto &[name, file] : all)
            out.push_back(std::move(file));
        return out;
    }

    std::vector<File> made()
    {
        namespace a = gh2::ark;
        std::map<std::string, File> all;
        const auto put = [&](const std::string &name, const a::Entry &entry)
        {
            const auto open = a::openEntry(&entry);
            all[name] = {name, open->size, entry.uncompressedSize, open->read};
        };
        // A rename is every file it can reach, under the name it is asked by.
        // The first one a path matches is the one the game would take.
        for (auto it = a::s_renames.rbegin(); it != a::s_renames.rend(); ++it)
        {
            if (it->source.empty())
                continue;
            std::vector<std::string> names;
            for (const auto &[name, entry] : a::s_discs[it->disc].files)
                if (name.compare(0u, it->source.size(), it->source) == 0)
                    names.push_back(name);
            for (const std::string &name : names)
                if (name.ends_with(".mogg")) // encoded for the PS2's player instead
                    continue;
                else if (const a::Entry *entry = a::findOn(a::s_discs[it->disc], name))
                    put(it->as + name.substr(it->source.size()), *entry);
        }
        for (const auto &[name, entry] : a::s_loose)
            put(name, entry);
        for (const std::string &name : changed()) // GH2's own, added to
            if (const a::Entry *entry = a::ownOn(a::s_discs[0], name))
                put(name, *entry);
        // Songs from the 360, encoded as they are written.
        for (auto &[name, make] : a::s_made)
            all[name] = {name, 0u, 0u, nullptr, make};
        std::vector<File> out;
        for (auto &[name, file] : all)
            out.push_back(std::move(file));
        return out;
    }

    std::vector<File> layer(size_t which)
    {
        std::vector<File> out;
        for (const auto &[name, entry] : gh2::ark::s_layers[which].files)
        {
            const auto open = gh2::ark::openEntry(&entry);
            out.push_back({name, open->size, entry.uncompressedSize, open->read});
        }
        std::sort(out.begin(), out.end(), [](const File &a, const File &b) { return a.name < b.name; });
        return out;
    }

    std::vector<File> disc(size_t which, const std::string &prefix)
    {
        std::vector<File> out;
        for (const std::string &name : gh2::ark::paths(which, prefix))
        {
            const gh2::ark::Entry &entry = gh2::ark::s_discs[which].files.at(name);
            const auto open = gh2::ark::openEntry(&entry);
            out.push_back({name, open->size, entry.uncompressedSize, open->read});
        }
        return out;
    }
}
