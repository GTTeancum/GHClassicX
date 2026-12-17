#pragma once

#include "paper.h"

namespace ghx {
struct Budget {
    uint32_t catalogCrc, meshes, textures, motion, gameplay, scratch;
};

struct MemoryUse {
    uint32_t scene, availablePages, peakPages, meshes, textures, motion, gameplay, scratch;
};

// The installer's peak sizes describe mutually exclusive resident scenes.
// Chart, save and list memory stay separate from the GPU transition arena.
class Residency {
public:
    Residency() = default;
    Residency(const Residency&) = delete;
    Residency& operator=(const Residency&) = delete;
    ~Residency();
    bool allocate();
    SaveStatus library(Catalog& catalog, Saves& saves, Setlist& list);
    bool measure(MemoryUse& usage);
    const Budget& limits() const { return budget; }
    void* meshes() const { return geometry; }
    uint8_t* textures() const { return images; }
    void* motion() const { return poses; }
    void* chart() const { return data + fixed; }
    unsigned chartBytes() const { return budget.gameplay - fixed; }
    bool keep(unsigned bytes) {
        if (!bytes || (bytes & 3) || bytes >= chartBytes()) return false;
        fixed += bytes;
        return true;
    }
    void* streams() const { return stream; }
    void* scratch() const { return temporary; }
private:
    Budget budget{};
    uint8_t *geometry = nullptr, *images = nullptr, *poses = nullptr, *data = nullptr;
    void *stream = nullptr, *temporary = nullptr;
    unsigned fixed = 0, peak = 0;
};
} // namespace ghx
