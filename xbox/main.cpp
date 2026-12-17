#define SDL_MAIN_HANDLED
#include "runtime.h"
#include <hal/video.h>
#include <new>
#include <stdlib.h>

#ifdef GHX_SYNTAX_ONLY
namespace ghx { extern const Program meshPrograms[5]; }
#else
#include "mesh_programs.h"
#endif

extern "C" int main(void) {
    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_TIMER) != 0) return 1;
    void* storage = malloc(sizeof(ghx::Runtime));
    bool success = false;
    if (storage) {
        auto* runtime = new (storage) ghx::Runtime(ghx::meshPrograms);
        const auto encoder = XVideoGetEncoderSettings();
        const auto mode = encoder & VIDEO_MODE_720P ? ghx::Resolution::P720 : ghx::Resolution::P480;
#ifdef GHX_BUILD
        char build[] = GHX_BUILD;
#else
        char build[] = __DATE__ "-" __TIME__;
        for (char& ch : build) if (ch == ' ') ch = '-';
#endif
        success = runtime->open(mode, build, "game") && runtime->execute();
        success = runtime->close() && success;
        runtime->~Runtime();
        free(storage);
    }
    SDL_Quit();
    return success ? 0 : 1;
}
