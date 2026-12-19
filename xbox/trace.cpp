#include "trace.h"
#include <xboxkrnl/xboxkrnl.h>

namespace ghx {
namespace {
bool label(const char* s) {
    if (!s || !*s) return false;
    for (unsigned i = 0; s[i]; ++i)
        if (i >= 80 || s[i] <= ' ' || s[i] > '~') return false;
    return true;
}
}

bool TraceLog::open(const char* build, const char* scenario) {
    if (file || !label(build) || !label(scenario)) return false;
    head = tail = 0;
    runtimeFailed = false;
    SDL_AtomicSet(&quit, 0);
    SDL_AtomicSet(&ready, 0);
    SDL_AtomicSet(&failed, 0);
    SDL_AtomicSet(&fault, 0);
    file = fopen("D:\\GHClassicX.log", "ab");
    if (!file) return false;
    if (fprintf(file, "\nGXR 1 %s %s %llu\n", build, scenario,
                (unsigned long long)KeQueryPerformanceCounter()) > 0 && !fflush(file)) {
        wake = SDL_CreateSemaphore(0);
        if (wake) thread = SDL_CreateThread(write, "GHX log", this);
    }
    if (thread) return true;
    close();
    return false;
}

bool TraceLog::push(const Entry& e) {
    if (!thread || SDL_AtomicGet(&failed) || SDL_AtomicGet(&ready) >= int(capacity)) return false;
    entries[head++ % capacity] = e;
    const int waiting = SDL_AtomicAdd(&ready, 1) + 1;
    if (waiting == 16 || e.type == Entry::Video || e.type == Entry::PreviewFailure) SDL_SemPost(wake);
    return true;
}

Trace TraceLog::sink() {
    return {this,
        [](void* context, const VideoInfo& v) {
            Entry e{};
            e.type = Entry::Video;
            e.video = v;
            return static_cast<TraceLog*>(context)->push(e);
        },
        [](void* context, const Observation& obs) {
            Entry e{};
            e.type = Entry::Blank;
            e.observation = obs;
            return static_cast<TraceLog*>(context)->push(e);
        },
        [](void* context, VideoError reason) {
            auto& log = *static_cast<TraceLog*>(context);
            SDL_AtomicSet(&log.fault, int(reason));
            if (log.wake) SDL_SemPost(log.wake);
        }};
}

bool TraceLog::memory(const MemoryUse& snapshot) {
    Entry e{};
    e.type = Entry::Memory;
    e.memory = snapshot;
    return push(e);
}

bool TraceLog::previewError(uint64_t song) {
    if (!song) return true;
    Entry e{};
    e.type = Entry::PreviewFailure;
    e.song = song;
    return push(e);
}

bool TraceLog::output(const Entry& e) {
    if (e.type == Entry::PreviewFailure)
        return fprintf(file, "GXE preview %llu\n", (unsigned long long)e.song) > 0;
    if (e.type == Entry::Memory) {
        const auto& m = e.memory;
        return fprintf(file, "GXM %u %u %u %u %u %u %u %u\n", m.scene, m.availablePages,
                       m.peakPages, m.meshes, m.textures, m.motion, m.gameplay, m.scratch) > 0;
    }
    if (e.type == Entry::Video) {
        const auto& v = e.video;
        const auto& b = v.buffers;
        return fprintf(file, "GXV %u %u %u %u %u %u %u %u %u %u %u %u %u %u %u %llu\n",
            v.width, v.height, v.pitch, v.bpp, v.refresh, v.encoder, v.columns, v.rows, v.stride,
            v.pixel, b.depthPitch, b.depthBytes, b.colorBytes, b.colorFormat, b.depthFormat,
            (unsigned long long)v.frequency) > 0;
    }
    const auto& o = e.observation;
    const auto& f = o.frame;
    return fprintf(file, "GXF %u %llu %u %u %u %u %u %u %u %u %llu %u %u %u "
                         "%llu %llu %llu %llu %llu %u %u %u %u %u %u %u %u\n",
        o.blank, (unsigned long long)o.tick, f.id, f.address, unsigned(f.phase),
        unsigned(f.mode), unsigned(f.players), f.epoch, f.sample, f.poll, (unsigned long long)f.audio,
        o.periods, o.skipped, unsigned(o.repeated), (unsigned long long)f.start,
        (unsigned long long)f.acquired, (unsigned long long)f.simulated, (unsigned long long)f.submitted,
        (unsigned long long)f.completed, f.wraps, f.emptyPolls, f.draws.hidden, f.draws.culled,
        f.draws.draws, f.draws.triangles, f.draws.uploads, f.draws.evictions) > 0;
}

int SDLCALL TraceLog::write(void* context) {
    auto& log = *static_cast<TraceLog*>(context);
    int reported = 0;
    for (;;) {
        SDL_SemWaitTimeout(log.wake, 250);
        const bool stopping = SDL_AtomicGet(&log.quit);
        const int count = SDL_AtomicGet(&log.ready);
        for (int i = 0; i < count; ++i) {
            if (!log.output(log.entries[log.tail++ % capacity])) {
                SDL_AtomicSet(&log.failed, 1);
                return 1;
            }
            SDL_AtomicAdd(&log.ready, -1);
        }
        const int fault = SDL_AtomicGet(&log.fault);
        const bool error = fault && fault != reported;
        if (error && fprintf(log.file, "GXE video %d\n", fault) < 0) SDL_AtomicSet(&log.failed, 1);
        reported = fault;
        if ((count || error || stopping) && fflush(log.file)) SDL_AtomicSet(&log.failed, 1);
        if (SDL_AtomicGet(&log.failed)) return 1;
        if (stopping && !SDL_AtomicGet(&log.ready)) return 0;
    }
}

void TraceLog::runtimeError(unsigned screen, unsigned scene, unsigned song, unsigned save) {
    if (runtimeFailed) return;
    failure[0] = screen;
    failure[1] = scene;
    failure[2] = song;
    failure[3] = save;
    runtimeFailed = true;
}

bool TraceLog::close() {
    if (!file) return true;
    if (thread) {
        SDL_AtomicSet(&quit, 1);
        SDL_SemPost(wake);
        SDL_WaitThread(thread, nullptr);
    }
    bool ok = thread && !runtimeFailed && !SDL_AtomicGet(&failed) && !SDL_AtomicGet(&fault);
    if (runtimeFailed)
        fprintf(file, "GXE runtime %u %u %u %u\n", failure[0], failure[1], failure[2], failure[3]);
    if (fprintf(file, "GXZ %u\n", unsigned(ok)) < 0) ok = false;
    if (fclose(file)) ok = false;
    if (wake) SDL_DestroySemaphore(wake);
    file = nullptr;
    thread = nullptr;
    wake = nullptr;
    return ok;
}
} // namespace ghx
