#include "residency.h"
#include "checksum.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xboxkrnl/xboxkrnl.h>

namespace ghx {
namespace {
constexpr unsigned mb = 1024 * 1024;
struct Header { char tag[4]; Budget limits; uint32_t crc; };
static_assert(sizeof(Header) == 32 && sizeof(ListRow) == 8);

uint8_t* gpu(unsigned bytes) {
    // Cached CPU reads are required for validating and walking the scene
    // tables. Both vertex and texture addresses must fit stock RAM.
    return static_cast<uint8_t*>(MmAllocateContiguousMemoryEx(bytes, 0, 0x03ffffff,
                                                             4096, PAGE_READWRITE));
}
}

Residency::~Residency() {
    free(temporary);
    free(stream);
    free(data);
    free(poses);
    if (geometry) MmFreeContiguousMemory(geometry);
    if (images) MmFreeContiguousMemory(images);
}

bool Residency::allocate() {
    if (images || geometry) return false;
    FILE* f = fopen("D:\\00000000.GXB", "rb");
    if (!f) return false;
    Header h;
    const bool ok = fread(&h, 1, sizeof(h), f) == sizeof(h) && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!ok || memcmp(h.tag, "GXB1", 4) || checksum(&h, sizeof(h) - 4) != h.crc) return false;
    const auto& b = h.limits;
    if (!b.meshes || b.meshes > 6*mb || !b.textures || b.textures > 10*mb ||
        !b.motion || b.motion > 4*mb || !b.gameplay || b.gameplay > 2*mb ||
        !b.scratch || b.scratch > 2*mb) return false;
    budget = b;
    if (b.textures >= b.meshes) {
        images = gpu(b.textures);
        if (images) geometry = gpu(b.meshes);
    } else {
        geometry = gpu(b.meshes);
        if (geometry) images = gpu(b.textures);
    }
    if (!images || !geometry) return false;
    poses = static_cast<uint8_t*>(malloc(b.motion));
    data = static_cast<uint8_t*>(malloc(b.gameplay));
    stream = malloc(Stems::capacity);
    temporary = malloc(b.scratch);
    return poses && data && !(uintptr_t(data) & 7) && stream && temporary;
}

SaveStatus Residency::library(Catalog& catalog, Saves& saves, Setlist& list) {
    if (!data || !catalog.load(data, budget.gameplay) || catalog.checksumValue() != budget.catalogCrc)
        return SaveStatus::Incompatible;
    unsigned rows = 0;
    for (unsigned i = 0; i < catalog.count(); ++i)
        if (catalog.rows(i) > rows) rows = catalog.rows(i);
    const unsigned start = (catalog.bytes() + 7) & ~7u;
    const unsigned history = Saves::bytes(catalog.campaigns(), catalog.count());
    fixed = start + rows * sizeof(ListRow) + ((history + 7) & ~7u);
    if (!history || fixed >= budget.gameplay) return SaveStatus::Memory;
    list.attach(reinterpret_cast<ListRow*>(data + start), rows);
    return saves.open(catalog.campaigns(), catalog.count(), data + start + rows*sizeof(ListRow), history);
}

bool Residency::measure(MemoryUse& usage) {
    MM_STATISTICS stats{};
    stats.Length = sizeof(stats);
    if (!NT_SUCCESS(MmQueryStatistics(&stats)) || stats.AvailablePages > stats.TotalPhysicalPages)
        return false;
    const unsigned used = stats.TotalPhysicalPages - stats.AvailablePages;
    if (used > peak) peak = used;
    usage.availablePages = stats.AvailablePages;
    usage.peakPages = peak;
    return used <= 64 * mb / 4096;
}
} // namespace ghx
