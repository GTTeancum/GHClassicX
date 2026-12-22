#pragma once
// A PS2 disc image (.iso): its ISO 9660 files, only ever read.
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class DiscImage
{
public:
    static constexpr uint32_t kSectorSize = 2048u;
    struct Extent
    {
        uint32_t lbn = 0u, size = 0u;
    };

    static std::unique_ptr<DiscImage> open(const std::filesystem::path &path, std::string &error);
    bool find(const std::string &path, Extent &out) const;
    size_t readExtent(const Extent &from, uint64_t offset, uint8_t *dst, size_t size);
    const std::map<std::string, Extent> &files() const { return m_files; } // by upper-case path

private:
    void list(uint32_t sector, uint32_t size, const std::string &prefix, int depth);

    std::ifstream m_in;
    std::mutex m_mutex;
    std::map<std::string, Extent> m_files;
};

DiscImage *ps2ConfiguredDisc();
