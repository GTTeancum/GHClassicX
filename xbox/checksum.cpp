#include "checksum.h"

namespace ghx {
namespace {
constexpr uint32_t entry(unsigned value) {
    for (unsigned bit = 0; bit < 8; ++bit)
        value = (value >> 1) ^ ((value & 1) ? 0xedb88320u : 0);
    return value;
}
struct Crc {
    uint32_t table[256]{};
    constexpr Crc() {
        for (unsigned i = 0; i < 256; ++i) table[i] = entry(i);
    }
};
constexpr Crc crc{};
}

uint32_t checksum(const void* data, uint32_t bytes, uint32_t previous) {
    const auto* p = static_cast<const uint8_t*>(data);
    uint32_t value = ~previous;
    while (bytes--) value = (value >> 8) ^ crc.table[(value ^ *p++) & 255];
    return ~value;
}
}
