#pragma once

#include "display.h"
#include <stdio.h>

namespace ghx {
// Single producer on the application thread. The display ISR uses a
// separate small ring so it never touches SDL, the allocator or the HDD.
class TraceLog {
public:
    TraceLog() = default;
    TraceLog(const TraceLog&) = delete;
    TraceLog& operator=(const TraceLog&) = delete;
    ~TraceLog() { close(); }
    bool open(const char* build, const char* scenario);
    Trace sink();
    bool close();
private:
    struct Entry {
        enum Type { Video, Blank } type;
        union { VideoInfo video; Observation observation; };
    };
    static constexpr unsigned capacity = 512;
    Entry entries[capacity]{};
    FILE* file = nullptr;
    SDL_Thread* thread = nullptr;
    SDL_sem* wake = nullptr;
    SDL_atomic_t ready{}, quit{}, failed{}, fault{};
    unsigned head = 0, tail = 0;
    bool push(const Entry& entry);
    static int SDLCALL write(void* context);
    bool output(const Entry& e);
};
} // namespace ghx
