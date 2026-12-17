#include "saves.h"
#include "checksum.h"

#include <fileapi.h>
#include <handleapi.h>
#include <winerror.h>
#include <xboxkrnl/xboxkrnl.h>

namespace ghx {
namespace {
constexpr const char* paths[] = {"D:\\GHXSAVE0.BIN", "D:\\GHXSAVE1.BIN", "D:\\GHXSAVE.TMP"};
constexpr unsigned initial = 2;
constexpr uint32_t magic = 0x53584847; // GHXS
struct Header {
    uint32_t tag, version, generation, catalog, historyBytes;
};

// Explicit disk types keep compiler padding, pointers and bool encodings
// out of the save. CRC covers the entire stream except its own final word.
struct Score {
    uint64_t song;
    uint32_t profile;
    uint16_t numerator, denominator;
    uint8_t engine, part, difficulty, mode;
    uint32_t score, hits, notes, longest;
    uint8_t stars, pad, combo, failed;

    bool decode(Record& r) const {
        if (!song || profile > 7 || !numerator || !denominator || engine > 1 ||
            part > 3 || difficulty > 3 || mode > uint8_t(Mode::Coop) ||
            mode == uint8_t(Mode::Career) || mode == uint8_t(Mode::Practice) ||
            !notes || hits > notes || longest > hits || stars > 5 ||
            pad > 1 || combo > 1 || failed > 1) return false;
        r = {{song, profile, {numerator, denominator}, Engine(engine), Part(part),
              Difficulty(difficulty), Mode(mode), bool(pad)}, score, hits, notes,
             longest, stars, bool(combo), bool(failed)};
        return true;
    }
};
static_assert(sizeof(Header) == 20 && sizeof(Score) == 40);
}

struct Saves::Stream {
    HANDLE file;
    uint32_t crc = 0;
    ~Stream() { if (file != INVALID_HANDLE_VALUE) CloseHandle(file); }
    bool read(void* data, unsigned bytes) {
        DWORD got;
        if (!ReadFile(file, data, bytes, &got, nullptr) || got != bytes) return false;
        crc = checksum(data, bytes, crc);
        return true;
    }
    bool write(const void* data, unsigned bytes) {
        DWORD sent;
        if (!WriteFile(file, data, bytes, &sent, nullptr) || sent != bytes) return false;
        crc = checksum(data, bytes, crc);
        return true;
    }
    bool finish() {
        const uint32_t trailer = crc;
        IO_STATUS_BLOCK io;
        if (!write(&trailer, sizeof(trailer)) || !NT_SUCCESS(NtFlushBuffersFile(file, &io)))
            return false;
        const bool ok = CloseHandle(file);
        file = INVALID_HANDLE_VALUE;
        return ok;
    }
};

SaveStatus Saves::scan(unsigned file, uint32_t& sequence, bool load, Stream* copy, bool select) {
    static_assert(sizeof(Profile) == 40 && sizeof(Directory) == 1048);
    sequence = 0;
    Stream input{CreateFileA(paths[file], GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (input.file == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? SaveStatus::New : SaveStatus::Io;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(input.file, &size)) return SaveStatus::Io;
    Header h;
    if (size.QuadPart < int64_t(sizeof(h) + 4) || size.QuadPart > INT32_MAX)
        return SaveStatus::Corrupt;
    if (!input.read(&h, sizeof(h))) return SaveStatus::Io;
    if (h.tag != magic || !h.generation) return SaveStatus::Corrupt;
    unsigned left = unsigned(size.QuadPart) - sizeof(h) - 4;
    Score batch[64];
    const bool matches = h.version == 1 && h.catalog == catalog && h.historyBytes == length;
    const unsigned prefix = sizeof(directory) + length;
    if (matches && (left < prefix || (left - prefix) % sizeof(Score))) return SaveStatus::Corrupt;
    if (matches && load) {
        if (!input.read(&directory, sizeof(directory)) || !input.read(history, length))
            return SaveStatus::Io;
        left -= prefix;
    } else {
        // Read old state into scratch so a failed commit never overwrites
        // pending progress. Verify even an incompatible catalog's checksum.
        unsigned skip = matches ? prefix : left;
        left -= skip;
        while (skip) {
            const unsigned n = skip > sizeof(batch) ? sizeof(batch) : skip;
            if (!input.read(batch, n)) return SaveStatus::Io;
            skip -= n;
        }
    }
    while (left) {
        const unsigned bytes = left > sizeof(batch) ? sizeof(batch) : left;
        if (!input.read(batch, bytes)) return SaveStatus::Io;
        left -= bytes;
        unsigned keep = 0;
        for (unsigned i = 0; i < bytes / sizeof(Score); ++i) {
            Record r;
            if (!batch[i].decode(r)) return SaveStatus::Corrupt;
            if (deleted & (1u << r.key.profile)) continue;
            if (select) {
                for (unsigned j = 0; j < page.selectedCount; ++j) {
                    if (!(page.selected[j] == r.key)) continue;
                    if (page.size >= 2 || page.locate(r.key) != page.size) return SaveStatus::Corrupt;
                    rows[page.size++] = r;
                    break;
                }
            }
            if (copy && page.locate(r.key) == page.size) batch[keep++] = batch[i];
        }
        if (keep && !copy->write(batch, keep * sizeof(Score))) return SaveStatus::Io;
    }
    const uint32_t expected = input.crc;
    uint32_t stored;
    if (!input.read(&stored, sizeof(stored))) return SaveStatus::Io;
    if (stored != expected) return SaveStatus::Corrupt;
    if (!matches) return SaveStatus::Incompatible;
    sequence = h.generation;
    return SaveStatus::Ok;
}

SaveStatus Saves::commit() {
    if (!ready || generation == UINT32_MAX) return SaveStatus::Invalid;
    if (!pending()) return SaveStatus::Ok;
    for (unsigned g = 0; g < games; ++g)
        for (unsigned i = 0; i < slots * 2; ++i) {
            const auto& b = bands[g][i];
            directory.accounts[g][i] = {b.wallet, b.started, {}};
        }
    const unsigned target = 1 - current;
    // Publish the first generation only after the flush. An interrupted
    // first boot must not leave a truncated file in either recovery slot.
    const unsigned destination = generation ? target : initial;
    Stream output{CreateFileA(paths[destination], GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr)};
    const Header h{magic, 1, generation + 1, catalog, length};
    if (output.file == INVALID_HANDLE_VALUE || !output.write(&h, sizeof(h)) ||
        !output.write(&directory, sizeof(directory)) || !output.write(history, length))
        return SaveStatus::Io;
    uint32_t found;
    if (generation) {
        const auto prior = scan(current, found, false, &output, false);
        if (prior != SaveStatus::Ok || found != generation) return SaveStatus::Io;
    }
    for (unsigned i = 0; i < page.size; ++i) {
        const auto& r = rows[i];
        const auto& k = r.key;
        const Score s{k.song, k.profile, k.rate.numerator, k.rate.denominator,
                      uint8_t(k.engine), uint8_t(k.part), uint8_t(k.difficulty), uint8_t(k.mode),
                      r.score, r.hits, r.notes, r.longest, r.stars, k.pad, r.fullCombo, r.failed};
        Record check;
        if (!s.decode(check)) return SaveStatus::Invalid;
        if (!output.write(&s, sizeof(s))) return SaveStatus::Io;
    }
    if (!output.finish() || scan(destination, found, false, nullptr, false) != SaveStatus::Ok ||
        found != h.generation) return SaveStatus::Io;
    if (!generation && !MoveFileA(paths[initial], paths[target])) return SaveStatus::Io;
    current = target;
    generation = found;
    modified = page.changed = false;
    deleted = 0;
    return SaveStatus::Ok;
}
} // namespace ghx
