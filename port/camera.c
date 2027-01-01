// The cameras of a song that says what it wants seen, as Rock Band's do: a note on its track CAMERA is a kind of picture
// (packs.c, runtime.h), and a shot of GH2's own for the venue that is played shows it. Which show what: shots.py.
#include "runtime.h"
#include "functions.h"
#include <stdio.h>
#include "shots.h"
enum { WHO = CAMERA_KINDS / 4, SHOTS = 4, HELD_BARS = 6 }; // GH2 picks for itself again after so many bars with no cue
void camera_shot(int kind) {
    static u32 seed = 7;
    static const char* last;
    if (kind < 0 || kind >= CAMERA_KINDS) return;
    const u32 config = U32(0x3e0000 - 23800), venue = config ? U32(config + 612) : 0;
    if (!venue) return;
    const char *const own = (const char*)AT(venue), *const like = packs_venue_like(own), *const at = like ? like : own; // a pack's has the cameras of the one it is like
    for (unsigned v = 0; v < sizeof table / sizeof *table; ++v) {
        if (strcmp(at, table[v].venue)) continue;
        // the one asked for, then the same people nearer or further, then the whole band
        const int who = kind / 4, how = kind % 4;
        const int instead[] = {kind, who * 4 + 1, who * 4 + 2, who * 4 + 3, how, 1, 0};
        for (unsigned i = 0; i < sizeof instead / sizeof *instead; ++i) {
            const char* const* const of = table[v].shots[instead[i]];
            const char* others[SHOTS];
            int n = 0;
            for (int k = 0; k < SHOTS; ++k) if (of[k] && of[k] != last) others[n++] = of[k];
            if (!n) continue;
            seed = seed * 1664525 + 1013904223;
            last = others[(seed >> 16) % (u32)n];
            char line[200];
            snprintf(line, sizeof line, "{if {&& {exists world} {! {player0 in_star_mode}}} {do ($shot {world find \"%s\" FALSE}) {if $shot {world do_force_shot $shot} {world set camera_bars_left %d}}}}", last, HELD_BARS);
            run_quietly(line, 0, 0);
            say("camera: kind %d, %s\n", kind, last);
            return;
        }
        return;
    }
}
