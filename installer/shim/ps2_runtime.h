#pragma once
// What the conversion code in src/ names of the PC game it also runs in. The
// installer never runs the game, so nothing here does anything.
#include <cstdint>
#include <initializer_list>

struct R5900Context
{
    uint32_t pc = 0u, r[32] = {};
    float f[32] = {};
};

class PS2Runtime
{
public:
    struct Memory
    {
        uint8_t *getRDRAM() { return nullptr; }
    };
    Memory memory() { return {}; }
    using RecompiledFunction = void (*)(uint8_t *, R5900Context *, PS2Runtime *);
    void replaceFunction(uint32_t, RecompiledFunction) {}
    RecompiledFunction lookupFunction(uint32_t) { return nullptr; }
    uint64_t callGuestFunction(uint8_t *, R5900Context *, uint32_t, std::initializer_list<uint32_t>,
                               RecompiledFunction = nullptr) { return 0u; }
};

inline uint8_t *getMemPtr(uint8_t *memory, uint32_t address) { return memory + address; }
