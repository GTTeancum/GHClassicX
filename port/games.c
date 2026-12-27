// Which game is played. Guitar Hero and Rocks the 80s are GH2's own program over other files: the installer puts each
// game's under front/<game>/ in the added library (installer/prepare.cpp), and those are found before all else while it
// is the one picked. Each has its save. Going over to another begins the program again, straight into its career.
// Beside GH2 every game's songs, players and venues are there at once: here are GH2's song lists for them, and what
// Guitar Hero did otherwise than GH2, wherever its venues or its own files are played (src/content, src/gh1 on the PC).
#include "runtime.h"
#include "functions.h"
#include <math.h>
#include <stdio.h>
#define A0 ((u32)R.r[4])
#define A1 ((u32)R.r[5])
#define A2 ((u32)R.r[6])
#define A3 ((u32)R.r[7])
#define GIVE(v) (R.r[2] = (s32)(v))
#define TEXT(a) ((const char*)AT(a))

enum { GH2, GH1, GH80S, GAMES };
static const struct { const char *name, *front, *save, *title; } game[GAMES] = {
    {"gh2", "", "save", "Guitar Hero II"},
    {"gh1", "front/gh1/", "save_gh1", "Guitar Hero"},
    {"gh80s", "front/gh80s/", "save_gh80s", "Guitar Hero Encore: Rocks the 80s"},
};
// GH2's own
enum { GAME_CONFIG = 0x3e0000 - 23800, MODE = 60, VENUE = 612, SONG = 616, CAMPAIGN = 0x3e0000 - 23780, NOTHING = 0x3e0000 - 6520, // the empty name
       LOCALE = 0x520000 - 3656, TASKS = 0x51ee40, NUMBER = 0x3f8408, ARCHIVES = 0x3e0000 - 6412, DATA_BEGINS = 0x3d0000 };
enum { INTEGER = 0, FLOAT = 1, SYMBOL = 5, ARRAY = 16, COMMAND = 17 }; // kinds of value in a script

static struct { u32 now, career; } chosen; // career: straight into it, once
static int there(int g) {
    char name[64];
    snprintf(name, sizeof name, "%sconfig/gen/gh2.dtb", game[g].front);
    return !g || added_size(name) > 0;
}
static u32 now(void) {
    static int known;
    if (!known) {
        known = 1;
        if (load_checked("game", &chosen, sizeof chosen) || chosen.now >= GAMES || !there(chosen.now)) chosen.now = chosen.career = 0;
        say("games: %s%s\n", game[chosen.now].title, chosen.career ? ", straight into its career" : "");
    }
    return chosen.now;
}
const char* game_save(void) { return game[now()].save; }
const char* game_title(void) { return game[now()].title; }
int game_songs(void) { return now() == GH2 ? 40 : 30; } // of its career

static int in_gh1(void) { // its venues, whoever's song it is
    if (now() == GH1) return 1;
    const u32 config = U32(GAME_CONFIG), venue = config ? U32(config + VENUE) : 0;
    return venue && !strncmp(TEXT(venue), "gh1_", 4);
}
int game_places(const char* name, const char* in[3]) { // where a file is looked for before GH2's archive, in order
    int n = 0;
    const u32 g = now();
    if (!strncmp(name, "songs/", 6) && in_gh1()) in[n++] = "gh1/"; // charts with the drummer's rests, which its venues show
    if (g) in[n++] = game[g].front;
    in[n++] = "";
    return n;
}

static u32 symbol(const char* text) {
    static u32 made;
    R.r[4] = (s32)(u32)&made;
    R.r[5] = (s32)(u32)text;
    f_002d3a48();
    return made;
}
static int is(u32 name, const char* text) { return name && !strcmp(TEXT(name), text); }
static int count(u32 array) { return array ? S16(array + 8) : 0; }
static u32 at(u32 array, int i) { return U32(array) + i * 8; }
static u32 value(u32 array, int i) { return i < count(array) ? U32(at(array, i)) : 0; }
static u32 kind(u32 array, int i) { return i < count(array) ? U32(at(array, i) + 4) : INTEGER; }
static u32 find(u32 array, const char* key) { // the array in it that begins with that word
    for (int i = 0; i < count(array); ++i) {
        const u32 one = kind(array, i) == ARRAY ? value(array, i) : 0;
        if (one && kind(one, 0) == SYMBOL && is(value(one, 0), key)) return one;
    }
    return 0;
}
static float number(u32 array, const char* key) {
    const u32 one = find(array, key);
    return !one ? 0 : kind(one, 1) == FLOAT ? ps2_float(value(one, 1)) : (float)(s32)value(one, 1);
}
static u32 setting(const char* what) { f_002a8680(); return find((u32)R.r[2], what); } // of the game's
static u32 added(const char* what) { return find(setting("ghc"), what); } // from the installer's list there

// --- Guitar Hero's own band, crowd and cameras ---
void n_AddLoadChar__FRQ211stlpmtx_stdt4list2ZP9CharacterZQ211stlpmtx_stdt12StlNodeAlloc1ZP9CharacterPCcT1(void) { // list, as whom, which
    const s64 list = R.r[4], whom = R.r[5];
    if (in_gh1() && strncmp(TEXT(A1), "guitarist", 9)) {
        char path[128], name[48];
        for (int room = 1; room >= 0; --room) { // its drummer sits at the kit of the room
            snprintf(name, sizeof name, "%sgh1%s", TEXT(A2), room ? "_room" : "");
            snprintf(path, sizeof path, "char/%s/og/gen/%s.milo_ps2", name, name);
            if (added_size(path) <= 0) continue;
            const u32 own = symbol(name);
            R.r[4] = list; R.r[5] = whom; R.r[6] = (s32)own;
            break;
        }
    }
    o_AddLoadChar__FRQ211stlpmtx_stdt4list2ZP9CharacterZQ211stlpmtx_stdt12StlNodeAlloc1ZP9CharacterPCcT1();
}
void n_SetFullness__10WorldCrowdff(void) { // its people are cut out by how solid they are, not by a hard edge
    enum { CARD = 0xb4, BLEND = 0x2c, BY_ALPHA = 3 };
    const u32 mat = U32(A0 + CARD);
    if (mat && in_gh1()) U32(mat + BLEND) = BY_ALPHA;
    o_SetFullness__10WorldCrowdff();
}
void n_func_0019a798(void) { // camera, distance, nearest, farthest, amount: its blur grew over twice the distance
    if (R.f[15] > 0 && in_gh1()) R.f[14] = 2 * R.f[12] / R.f[15];
    o_func_0019a798();
}
void n_Interp__12CamShotFrameP7CamShotRC12CamShotFrameffP6RndCam(void) { // its shots hold their spot by the picture's width
    enum { X = 0x100, Y = 0x124, W = 0x2d4 + 8, H = 0x2d4 + 12, SPOT = 0x60 };
    const u32 cam = A3, from = A0 + SPOT, to = A2 + SPOT;
    const float y = -F32(cam + Y), w = F32(cam + W), h = F32(cam + H);
    if (!in_gh1() || y <= 0 || w <= 0 || h <= 0) { o_Interp__12CamShotFrameP7CamShotRC12CamShotFrameffP6RndCam(); return; }
    const float wide = F32(cam + X) / y / (.75f * h / w), was[2] = {F32(from), F32(to)};
    F32(from) = was[0] * wide;
    if (to != from) F32(to) = was[1] * wide;
    o_Interp__12CamShotFrameP7CamShotRC12CamShotFrameffP6RndCam();
    F32(from) = was[0];
    F32(to) = was[1];
}

// --- Guitar Hero's faces: src/gh1/face.cpp, which tells whose they are and how they go ---
enum { FACES = 24, MORPHS = 32, NAME = 0x14, DIR = 0x18, TIMER = 0x28, MOUTHS = 1024 };
static struct Data { const char* outfit; unsigned letters; float blend, length, ahead; s32 sung; u32 poses; } face_data[FACES];
static int face_datas = -1;
static struct Morph { u32 self; const struct Data* data; u32 dir; int known, pose, next; float blend; } morphs[MORPHS]; // the pose on it now
static struct Face { u32 dir; const struct Data* data; float timer, blend; int pose, next, used; } faces[8];
static s32 excitement = -1; // as a song set it for this picture
void n___8RndMorphi(void) {
    for (int i = 0; i < MORPHS; ++i) if (!morphs[i].self) { memset(&morphs[i], 0, sizeof morphs[i]); morphs[i].self = A0; morphs[i].pose = -1; break; }
    o___8RndMorphi();
}
void n__$_8RndMorph(void) {
    for (int i = 0; i < MORPHS; ++i) if (morphs[i].self == A0) morphs[i].self = 0;
    o__$_8RndMorph();
}
void n_SetExcitementLevel__9GamePanel15ExcitementLevel(void) {
    excitement = (s32)A1;
    o_SetExcitementLevel__9GamePanel15ExcitementLevel();
}
static void faces_known(void) {
    const u32 list = added("faces");
    face_datas = 0;
    for (int i = 1; i < count(list) && face_datas < FACES; ++i) {
        const u32 one = value(list, i);
        struct Data* const d = &face_data[face_datas];
        if (kind(list, i) != ARRAY || kind(one, 0) != SYMBOL) continue;
        d->outfit = TEXT(value(one, 0));
        d->letters = (unsigned)strlen(d->outfit);
        d->blend = number(one, "blend");
        d->length = number(one, "length");
        d->ahead = number(one, "ahead");
        d->sung = (s32)number(one, "sung");
        d->poses = find(one, "poses");
        if (d->blend > 0) ++face_datas;
    }
    say("games: %d faces of Guitar Hero's\n", face_datas);
}
static int mouth_open(float seconds) { // of the singer of the song that is played
    static u32 song;
    static s32 open[MOUTHS][2];
    static int opens;
    const u32 config = U32(GAME_CONFIG), name = config ? U32(config + SONG) : 0;
    if (!name) return 0;
    if (name != song) { // {hash, first, count} of each song in order, then all their times
        struct { u32 magic, songs; } head;
        struct { u32 hash[2], first, count; } one;
        song = name;
        opens = 0;
        u64 hash = 0xcbf29ce484222325ull;
        for (const char* c = TEXT(name); *c; ++c) hash = (hash ^ (u8)*c) * 0x100000001b3ull;
        if (added_read("ghc/sung.bin", 0, &head, sizeof head) != sizeof head || head.magic != 0x4e555347) return 0;
        for (u32 from = 0, to = head.songs; from < to;) {
            const u32 mid = (from + to) / 2;
            if (added_read("ghc/sung.bin", sizeof head + mid * sizeof one, &one, sizeof one) != sizeof one) return 0;
            const u64 its = one.hash[0] | (u64)one.hash[1] << 32;
            if (its == hash) {
                const u32 n = one.count < MOUTHS ? one.count : MOUTHS;
                if (added_read("ghc/sung.bin", sizeof head + head.songs * sizeof one + one.first * 8, open, n * 8) == (int)(n * 8)) opens = (int)n;
                break;
            }
            if (its < hash) from = mid + 1; else to = mid;
        }
        say("games: %s, a mouth that opens %d times\n", TEXT(name), opens);
    }
    const s32 ms = (s32)(seconds * 1000);
    int low = 0, high = opens;
    while (low < high) { const int mid = (low + high) / 2; if (open[mid][0] <= ms) low = mid + 1; else high = mid; }
    return low && open[low - 1][1] >= ms;
}
static void to_pose(struct Face* f, int p) { // half way there and back again, the way it came
    if (f->blend != 1 && f->pose == p) { f->pose = f->next; f->next = p; f->blend = 1 - f->blend; }
    else if (f->blend == 1 ? f->pose != p : f->next != p) { f->next = p; f->blend = 0; }
}
static void face_goes(struct Face* f, float passed, float seconds) {
    static u32 seed = 1;
    const struct Data* const d = f->data;
    f->timer += passed;
    if (d->sung >= 0) to_pose(f, mouth_open(seconds + d->ahead) ? d->sung : 0);
    else if (f->timer > d->length)
        for (int i = 1; i < count(d->poses); ++i) {
            const u32 level = value(d->poses, i);
            const int n = count(level) - 1;
            if ((s32)value(level, 0) != excitement || n < 1) continue;
            f->timer = 0;
            seed = seed * 1664525 + 1013904223;
            int k = (int)((seed >> 16) % (u32)n);
            if ((int)value(level, 1 + k) == f->pose) k = (k + 1) % n;
            to_pose(f, (int)value(level, 1 + k));
        }
    if (f->blend != 1) {
        f->blend += passed / d->blend;
        if (f->blend > 1) { f->blend = 1; f->pose = f->next; }
    }
}
static float eased(float x) { // half a cosine: (1 - cos(pi x)) / 2
    const float a = (x - .5f) * 3.14159265f, b = a * a;
    return .5f + .5f * a * (1 + b * (-1.f / 6 + b * (1.f / 120 + b * (-1.f / 5040 + b / 362880))));
}
static void set_frame(u32 morph, int pose, float blend) {
    R.r[4] = (s32)morph;
    R.f[12] = (float)pose;
    R.f[13] = blend;
    f_00201048();
}
static void faces_drawn(void) {
    const u32 timer = U32(TASKS + TIMER);
    const float seconds = F32(timer + 12), passed = seconds - F32(timer + 16);
    for (int k = 0; k < 8; ++k) faces[k].used = 0;
    for (int i = 0; i < MORPHS; ++i) {
        struct Morph* const m = &morphs[i];
        if (!m->self) continue;
        if (!m->known) { // by its name, <outfit>_face.mrf, once it has one
            const u32 object = U32(m->self), name = object ? U32(object + NAME) : 0, dir = object ? U32(object + DIR) : 0;
            if (!name || !dir || !U8(name)) continue;
            m->known = 1;
            m->dir = dir;
            for (int k = 0; k < face_datas; ++k)
                if (!strncmp(TEXT(name), face_data[k].outfit, face_data[k].letters) && U8(name + face_data[k].letters) == '_') m->data = &face_data[k];
        }
        if (!m->data) continue;
        if (m->data->sung >= 0) mouth_open(0); // read while the song is loading, not as it begins
        struct Face *f = 0, *spare = 0;
        for (int k = 0; k < 8 && !f; ++k) {
            if (faces[k].dir == m->dir) f = &faces[k];
            else if (!faces[k].dir && !spare) spare = &faces[k];
        }
        if (!f && !(f = spare)) continue;
        if (f->dir != m->dir || excitement < 0) { memset(f, 0, sizeof *f); f->dir = m->dir; f->blend = 1; }
        f->data = m->data;
        if (!f->used && excitement >= 0) face_goes(f, passed, seconds);
        f->used = 1;
        if (m->pose == f->pose && m->blend == f->blend && (f->blend == 1 || m->next == f->next)) continue; // as it is already
        set_frame(m->self, f->pose, 1);
        if (f->blend != 1) set_frame(m->self, f->next, eased(f->blend));
        m->pose = f->pose;
        m->next = f->next;
        m->blend = f->blend;
    }
    for (int k = 0; k < 8; ++k) if (!faces[k].used) faces[k].dir = 0;
    excitement = -1;
}
void games_draw(void) { if (face_datas > 0) faces_drawn(); } // before each picture

// --- Careers: Guitar Hero has no encores, and the last song of Rocks the 80s is not Free Bird ---
void n_IsEncoreSong__C13CampaignStateG6Symbol(void) { if (now() == GH1) GIVE(0); else o_IsEncoreSong__C13CampaignStateG6Symbol(); }
void n_IsEncoreUnlockPossible__13CampaignStateG6Symbol(void) { if (now() == GH1) GIVE(0); else o_IsEncoreUnlockPossible__13CampaignStateG6Symbol(); }
void n_IsNewEncoreUnlock__13CampaignStateG6SymbolRb(void) { // this, venue, &is it the last of all
    const s64 self = R.r[4], venue = R.r[5];
    const u32 last = A2;
    o_IsNewEncoreUnlock__13CampaignStateG6SymbolRb();
    if (now() != GH80S) return;
    const s64 answer = R.r[2];
    R.r[4] = self; R.r[5] = venue;
    f_00132ca8();
    if (is((u32)R.r[2], "playwithme")) U32(last) = 1;
    R.r[2] = answer;
}
static u32 ask(void (*f)(void), u32 a, u32 b, u32 c) {
    R.r[4] = (s32)a; R.r[5] = (s32)b; R.r[6] = (s32)c;
    f();
    return (u32)R.r[2];
}
void n_CheckUnlockVenue__13CampaignStateG6Symbol(void) { // as GH2 does it on easy: any songs will do, and the next venue opens
    if (now() != GH1) { o_CheckUnlockVenue__13CampaignStateG6Symbol(); return; }
    const u32 self = A0, song = A1, data = U32(self), hard = U32(self + 36);
    u32 opened = U32(NOTHING);
    if (!ask(f_00131388, data, song, 0)) {
        const u32 venue = ask(f_001312a0, data, song, 0);
        if ((s32)ask(f_00132450, self, venue, 0) >= (s32)ask(f_001313d8, data, hard, venue)) ask(f_00140a90, ask(f_00140cf8, self + 20, venue, 0), 1, 0);
        if (ask(f_00132428, self, venue, 0)) {
            const u32 next = ask(f_001310c8, data, venue, hard);
            if (next != U32(NOTHING) && !ask(f_00131c70, self, next, 0)) { ask(f_00132500, self, next, 1); opened = next; }
        }
    }
    GIVE(opened);
}
static u32 word(const char* token) { return ask(f_002cbaf8, LOCALE, symbol(token), 1); }
static int packs_listed(void);
void n_GetBlurb__C12SongProvideri(void) { // under the last song: GH2 speaks of its encore
    if (packs_listed()) R.r[5] = -1; // a career opens none of the packs' songs: as under a song that is not the last
    o_GetBlurb__C12SongProvideri();
    if (now() != GH1) return;
    const u32 blurb = (u32)R.r[2], easy = word("song_win_easy");
    const char* const beat = TEXT(easy);
    const unsigned same = (unsigned)strcspn(beat, "%");
    const char* line = 0;
    if (blurb == word("song_current_venue_encore")) line = "Beat %i/5 songs to continue";
    else if (blurb == word("song_win_other") || (same && beat[same] && !strncmp(TEXT(blurb), beat, same))) line = "Beat %i/5 songs to win";
    if (line) ask(f_003147a8, (u32)line, ask(f_0012e2d8, U32(CAMPAIGN), 0, 0), 0);
    else GIVE(blurb);
}
static int mode_is(const char* name) { const u32 config = U32(GAME_CONFIG); return config && is(U32(config + MODE), name); }
void n_GetHighScore__C12SongProvideri(void) { // Guitar Hero shows a song not played yet as 0
    const u32 self = A0;
    o_GetHighScore__C12SongProvideri();
    if (now() == GH1 && !U8((u32)R.r[2]) && (!U32(self + 48) || mode_is("multi_coop"))) ask(f_003147a8, NUMBER, 0, 0);
}

// --- Who can be picked, and in what ---
// A character of GH2's has outfits from every game here, as many as there are: GH2's own first, in its own order, then
// each game's that was added. The menus list those that may be worn (not one the store still sells).
enum { PLACES = 0x3c, PLACES_END = 0x40, PLACE_SIZE = 0x30, STEP = 0, WORN = 0x28, // where a panel's characters stand
       MODELS = 0x5c, MODELS_END = 0x60, MODEL = 0x1c, HELD = 8, RANK = 16 }; // what it can show, an outfit each
static u32 outfits(u32 character) { // in the game's settings: the character, then each
    const u32 list = setting("characters");
    for (int i = 1; i < count(list); ++i) if (kind(list, i) == ARRAY && value(value(list, i), 0) == character) return value(list, i);
    return 0;
}
static int unlocked(u32 outfit) { return ask(f_0012d490, U32(CAMPAIGN), outfit, 0) != 0; }
static int wearable(u32 character, int nth, u32* found) { // how many there are, and the nth
    const u32 own = outfits(character);
    int n = 0;
    for (int i = 1; i < count(own); ++i) {
        const u32 outfit = value(value(own, i), 0);
        if (unlocked(outfit) && n++ == nth && found) *found = outfit;
    }
    return n;
}
static u32 whose(u32 outfit, int* place) { // the character's, and how far along among all of its
    const s32 sp = R.sp;
    const u32 at = (u32)sp - 16;
    R.sp = sp - 32;
    const u32 character = ask(f_00114030, outfit, at, 0);
    R.sp = sp;
    if (place) *place = S32(at);
    return character;
}
static u32 outfit_name(u32 outfit) { // what the menus call it: the words given with it, or GH2's own for it
    int place = 0;
    const u32 own = outfits(whose(outfit, &place));
    for (int i = 1; i < count(own); ++i) {
        const u32 one = value(own, i), name = value(one, 0) == outfit ? find(one, "name") : 0;
        if (name) return symbol(TEXT(ask(f_002b7eb0, at(name, 1), name, 0)));
    }
    char token[64];
    snprintf(token, sizeof token, "%s_outfit", TEXT(outfit));
    return symbol(place || word(token) ? token : "GUITAR HERO II"); // it has no name for the only one a character has
}
// Whose turn it is in the list of characters when the next one that way cannot be picked, or there is no next one: GH2's
// list stops there, and a pack's characters come after those the store still sells. -1 when it goes on by itself.
static int past_locked(u32 character, int way) {
    const u32 list = setting("characters");
    const int n = count(list) - 1;
    int now = 0;
    while (now < n && value(value(list, now + 1), 0) != character) ++now;
    if (now == n || !way) return -1;
    for (int step = 1; step < n; ++step) {
        const int next = ((now + way * step) % n + n) % n;
        if (unlocked(value(value(list, next + 1), 0))) return step == 1 && next == now + way ? -1 : next;
    }
    return -1;
}
// The menus' lists that go round without end: a column of portraits for each player, and one of outfits. The one picked
// keeps its place and the rest move past there. Rows are counted on and on, so that the same one can be seen at either end.
static struct Column { float at, to; u64 last; int round, shows[4]; } column[4]; // portraits of player 1 and 2, outfits of player 1 and 2
static float column_opens(struct Column* c, int picked, int round) {
    c->round = round;
    c->at = c->to = (float)(picked + 4 * round);
    c->last = machine_ticks();
    for (int i = 0; i < 4; ++i) c->shows[i] = -1;
    return c->at;
}
static float column_moves(struct Column* c) { // the row in the place of the one picked
    const u64 now_ = machine_ticks();
    const float passed = (float)(now_ - c->last) / 294912000.f, turn = (float)(4 * c->round); // four rounds: a row keeps its button
    const float left = c->to - c->at, step = fmaxf(fabsf(left) * (1 - expf(-10 * passed)), 2 * passed); // slower and slower, but not for ever
    c->at = passed > .5f || step >= fabsf(left) ? c->to : c->at + copysignf(step, left);
    if (turn > 0) while (c->to < turn) { c->to += turn; c->at += turn; }
    if (turn > 0) while (c->to >= 2 * turn) { c->to -= turn; c->at -= turn; }
    c->last = now_;
    return c->at;
}
// A row of outfits on its way in or out is drawn fainter: GH2's buttons have no such thing of their own.
static struct { u32 button, near_; float seen; u64 told; } faint[8]; // four for each player, as told for the picture being made
static u32 row_answer(u32 what, u32 message, u32* type_out) { // {setup_panel games row_... <player> ...}
    if (count(message) < 4) return 0;
    const u32 player = ask(f_002b7e28, at(message, 3), message, 0);
    if (player >= 2) return 0;
    struct Column* c = &column[2 + player];
    const int given = count(message) > 4 ? (s32)ask(f_002b7e28, at(message, 4), message, 0) : 0;
    if (is(what, "row_open")) return count(message) < 6 ? 0 : (u32)(int)column_opens(c, given, (s32)ask(f_002b7e28, at(message, 5), message, 0)); // the one picked, how many
    if (is(what, "row_step")) { c->to += (float)given; column_moves(c); return (u32)(int)c->to; } // up or down: the row now picked
    if (is(what, "row_at")) { *type_out = FLOAT; return ps2_bits(column_moves(c)); }
    if (is(what, "row_new")) { // whether a button has to be given this row's name
        if (given < 0 || c->shows[given % 4] == given) return 0;
        c->shows[given % 4] = given;
        return 1;
    }
    if (is(what, "row_faint") && count(message) >= 7 && given >= 0) { // its row, the button, and how much of it is seen
        const u32 button = ask(f_002b7d38, at(message, 5), message, 0), thing = U32(button + 4) == 4 ? U32(button) : 0;
        R.r[4] = (s32)at(message, 6);
        R.r[5] = (s32)message;
        f_002b7f10();
        const u32 k = player * 4 + (u32)given % 4;
        faint[k].button = thing;
        faint[k].seen = R.f[0];
        faint[k].near_ = fabsf((float)given - c->at) < .5f;
        faint[k].told = machine_ticks();
    }
    return 0;
}
void n_DrawShowing__10BandButtonQ211RndDrawable8DrawType(void) {
    const u32 button = A0, state = U32(button + 272);
    int i = 0;
    while (i < 8 && !(faint[i].button && faint[i].button == U32(button) && machine_ticks() - faint[i].told < 294912000 / 10)) ++i;
    const u32 text = i < 8 ? U32(button + 320) : 0, looks = text ? U32(text + 284) : 0, paint = looks ? U32(looks + 48) : 0;
    if (!paint) { o_DrawShowing__10BandButtonQ211RndDrawable8DrawType(); return; }
    const float whole = F32(paint + 60); // its letters' colour, which the button sets as it is drawn, but for this
    if (state < 2) U32(button + 272) = faint[i].near_; // it looks picked while it is in the place of the one picked
    F32(paint + 60) = whole * faint[i].seen;
    o_DrawShowing__10BandButtonQ211RndDrawable8DrawType();
    F32(paint + 60) = whole;
    U32(paint + 284) |= 1;
    if (state < 2) U32(button + 272) = state;
}
static u32 outfit_answer(u32 what, u32 which, u32 message, u32* type_out) { // of a character, or of an outfit
    u32 found = U32(NOTHING);
    if (is(what, "outfits")) return (u32)wearable(which, -1, 0);
    if (is(what, "outfit")) { wearable(which, (s32)ask(f_002b7e28, at(message, 4), message, 0), &found); *type_out = SYMBOL; return found; }
    if (is(what, "outfit_name")) { *type_out = SYMBOL; return outfit_name(which); }
    if (is(what, "outfit_past")) return (u32)past_locked(which, (s32)ask(f_002b7e28, at(message, 4), message, 0));
    int place = 0;
    const u32 character = whose(which, &place);
    if (is(what, "outfit_place")) return (u32)place; // among all of them, as GH2 counts
    for (int i = wearable(character, -1, 0); i-- > 0;) if (wearable(character, i, &found), found == which) return (u32)i;
    return 0; // "outfit_at": among those listed
}

// The characters in the order the menus have them.
static u32 person(int i) { const u32 list = setting("characters"); return i >= 0 && i + 1 < count(list) ? value(value(list, i + 1), 0) : U32(NOTHING); }
static int people(void) { return count(setting("characters")) - 1; }
static int drawn_for(u32 character, char* name, size_t room) { // its portrait's file, for one GH2 has none of
    snprintf(name, room, "ui/image/og/gen/char_%s_gw.bmp_ps2", TEXT(character));
    const s32 sp = R.sp;
    const u32 told = (u32)sp - 32, path = (u32)sp - 160;
    if (strlen(name) >= 128) return 0;
    strcpy(AT(path), name);
    R.sp = sp - 176;
    R.r[4] = (s32)U32(ARCHIVES); R.r[5] = (s32)path; R.r[6] = (s32)told; R.r[7] = (s32)(told + 4); R.r[8] = (s32)(told + 8); R.r[9] = (s32)(told + 12);
    f_002ac618();
    R.sp = sp;
    snprintf(name, room, "ui/image/og/char_%s_gw.bmp", TEXT(character));
    return R.r[2] != 0;
}

// The next of a panel's models that is another character's than the one at `start`: GH2 looks for it for ever. Rocks the
// 80s sells one character, and Guitar Hero's two go by names no character has as an outfit's: the one it began with, then.
void n_NextCharacter__12CharsysPaneliiR6Symbol(void) { // panel, start, step, the character found
    const u32 self = A0, start = A1, step = A2, out = A3, models = U32(self + MODELS), n = (U32(self + MODELS_END) - models) / MODEL;
    if (start >= n) { o_NextCharacter__12CharsysPaneliiR6Symbol(); return; }
    const u32 character = whose(U32(models + start * MODEL), 0);
    int other = 0;
    for (u32 i = 0; i < n && !other; ++i) {
        const u32 outfit = U32(models + i * MODEL);
        other = whose(outfit, 0) != character && ask(f_00142bc0, self, outfit, 0);
    }
    if (!other) { U32(out) = character; GIVE(start); return; }
    R.r[4] = (s32)self; R.r[5] = (s32)start; R.r[6] = (s32)step; R.r[7] = (s32)out;
    o_NextCharacter__12CharsysPaneliiR6Symbol();
}
// Which of a panel's models are wanted, the shown ones (0) before all. GH2 takes every character to have two outfits.
enum { UNWANTED = 1000 };
static void wanted(u32 panel, u32 outfit, int rank) { ask(f_00142790, panel, outfit, (u32)rank); }
static u32 next_character(u32 panel, u32 from, int step, u32* character) {
    const s32 sp = R.sp;
    const u32 out = (u32)sp - 16;
    R.sp = sp - 32;
    R.r[7] = (s32)out;
    const u32 at = ask(f_00142c70, panel, from, (u32)step);
    R.sp = sp;
    *character = U32(out);
    return at;
}
void n_PrioritizeModels__12CharsysPanel(void) {
    const u32 self = A0;
    for (u32 m = U32(self + MODELS); m < U32(self + MODELS_END); m += MODEL) U32(m + RANK) = UNWANTED;
    for (u32 p = U32(self + PLACES); p < U32(self + PLACES_END); p += PLACE_SIZE) {
        const u32 worn = U32(p + WORN), models = U32(self + MODELS), n = (U32(self + MODELS_END) - models) / MODEL;
        const int step = S32(p + STEP) < 0 ? -1 : 1;
        u32 at = 0;
        while (at < n && U32(models + at * MODEL) != worn) ++at;
        if (at == n || !ask(f_00142bc0, self, worn, 0)) continue;
        U32(models + at * MODEL + RANK) = 0;
        int place;
        u32 character = whose(worn, &place);
        const u32 own = outfits(character);
        const int all = count(own) - 1;
        for (int way = 1; way >= -1; way -= 2) // the one below it in its list, then the one above
            for (int i = 1; i < all; ++i) {
                const u32 beside = value(value(own, 1 + (place + way * i + all) % all), 0);
                if (!ask(f_00142bc0, self, beside, 0)) continue;
                wanted(self, beside, way > 0 ? 1 : 2);
                break;
            }
        next_character(self, at, -step, &character);
        wanted(self, ask(f_00114160, character, 0, 0), 5);
        at = next_character(self, at, step, &character);
        wanted(self, ask(f_00114160, character, 0, 0), 2);
        wanted(self, ask(f_00114160, character, 1, 0), 4);
        for (int rank = 3; rank <= 12; rank += 3) {
            at = next_character(self, at, step, &character);
            wanted(self, ask(f_00114160, character, 0, 0), rank);
        }
    }
}
// GH2 and Rocks the 80s keep six of these at once, whatever they are, of up to 840 KB. Guitar Hero's are twice that. So
// it is the memory those six have that is shared out here, in the order they are wanted: the rest go when it is needed.
enum { KEPT = 6, USUAL = 840 << 10, ROOM = KEPT * USUAL };
static u32 weight(u32 model) {
    char path[128];
    const char* const outfit = TEXT(U32(model));
    snprintf(path, sizeof path, "char/%s/og/gen/%s_ui.milo_ps2", outfit, outfit);
    const int size = added_size(path);
    return size > USUAL ? (u32)size : USUAL;
}
void n_PollCharLoading__12CharsysPanel(void) {
    const u32 self = A0, first = U32(self + MODELS), end = U32(self + MODELS_END);
    for (u32 m = first; m < end; m += MODEL) if (ask(f_00141730, m, 0, 0)) { ask(f_001413a0, m, 0, 0); return; } // on its way
    u32 keep[KEPT], want = 0, size = 0;
    int n = 0;
    while (n < KEPT) {
        u32 best = 0;
        for (u32 m = first; m < end; m += MODEL) {
            int had = S32(m + RANK) >= UNWANTED;
            for (int i = 0; i < n; ++i) had |= keep[i] == m;
            if (!had && (!best || S32(m + RANK) < S32(best + RANK))) best = m;
        }
        if (!best || (U32(best + RANK) && size + weight(best) > ROOM)) break;
        size += weight(best);
        if (!want && !U32(best + HELD)) want = best;
        keep[n++] = best;
    }
    if (!want) return;
    u32 last = 0, held = weight(want);
    int many = 1;
    for (u32 m = first; m < end; m += MODEL) {
        if (!U32(m + HELD)) continue;
        held += weight(m);
        ++many;
        int kept = 0;
        for (int i = 0; i < n; ++i) kept |= keep[i] == m;
        if (!kept && (!last || S32(m + RANK) >= S32(last + RANK))) last = m;
    }
    if (last && (many > KEPT || held > ROOM)) ask(f_00141250, last, 0, 0); // one a picture
    else ask(f_001413a0, want, 0, 0);
}

// The door the characters come through turns as a bone in their entrance does. For one whose never opens it, or has no
// such bone, it stands open from the start, as it does behind most of Guitar Hero's.
static int opens(u32 character) { // whether its entrance leaves the door open
    enum { DRIVER = 580, CLIPS = 48, BEGINS = 24 };
    const u32 driver = U32(character + DRIVER);
    if (!driver || !U32(driver + CLIPS)) return 1;
    const s32 sp = R.sp;
    const u32 told = (u32)sp - 16;
    R.sp = sp - 32;
    U32(told) = symbol("ui_loop"); U32(told + 4) = SYMBOL;
    const u32 clip = ask(f_0016c1b0, U32(driver + CLIPS), told, 0), track = clip ? ask(f_0016b0b0, clip, symbol("bone_door.rotz"), 0) : 0;
    F32(told) = 0;
    if (track) { R.f[12] = F32(clip + BEGINS); ask(f_0016b128, clip, told, track); }
    const float turn = F32(told);
    R.sp = sp;
    return !clip || fabsf(turn) > .05f;
}
void n_Poll__12CharsysPanel(void) {
    enum { STATE = 8, AWAY = 2, STANDS = 12, DOOR = 36, TURN = 32 }; // of a panel, of a place in it, of the door
    const u32 self = A0;
    o_Poll__12CharsysPanel();
    if (U32(self + STATE) == AWAY) return;
    for (u32 p = U32(self + PLACES); p < U32(self + PLACES_END); p += PLACE_SIZE) {
        const u32 door = U32(p + DOOR), character = door && U32(p + STANDS) ? ask(f_00142040, self, U32(p + WORN), 0) : 0;
        if (!character || opens(character)) continue;
        const s32 sp = R.sp;
        const u32 angles = (u32)sp - 16;
        R.sp = sp - 32;
        ask(f_001dd748, door, 0, 0); // it is to be placed again
        F32(angles) = 1.57079637f; F32(angles + 4) = 0; F32(angles + 8) = 2.53f; // upright, and open as far as those
        ask(f_002da888, angles, door + TURN, 0);
        R.sp = sp;
    }
}

// The line under a difficulty. GH2's has the songs beaten and the songs there are; Guitar Hero's the status before them.
void n_GetStatusProgress__8Campaign10Difficulty(void) { // campaign, difficulty
    const u32 self = A0, hard = A1, form = word("status_progress"), state = ask(f_0012e5e0, self, hard, 0);
    const s32 beat = (s32)ask(f_00132f00, state, 0, 0);
    const char *with = TEXT(form), *first = strchr(with, '%'); // no other shape is filled here
    char kinds[8] = "";
    for (const char* at = with; (at = strchr(at, '%')) && at[1]; at += 2) if (strlen(kinds) + 1 < sizeof kinds) kinds[strlen(kinds)] = at[1];
    if (!beat || strcmp(kinds, "sii")) { R.r[4] = (s32)self; R.r[5] = (s32)hard; o_GetStatusProgress__8Campaign10Difficulty(); return; }
    const s32 songs = (s32)ask(f_00133020, state, 0, 0);
    const char* const status = TEXT(ask(f_002cbaf8, LOCALE, ask(f_00132760, state, 0, 0), 1));
    char line[160];
    snprintf(line, sizeof line, "%.*s%s", (int)(first - with), with, status);
    const size_t had = strlen(line);
    snprintf(line + had, sizeof line - had, first + 2, beat, songs); // "(%i OF %i SONGS)"
    GIVE(symbol(line));
}
// A guitar in the shops from a difficulty's tour on, or any harder one's: the installer adds OR_HARDER to it.
enum { OR_HARDER = 0x100, HARDEST = 3 };
static void or_harder(void (*of)(void)) {
    const u32 self = A0, asked = A1;
    u32 hard = asked & ~(u32)OR_HARDER;
    do { R.r[4] = (s32)self; R.r[5] = (s32)hard; of(); } while ((asked & OR_HARDER) && !(u32)R.r[2] && ++hard <= HARDEST);
}
void n_AllSongsPassed__C8Campaign10Difficulty(void) { or_harder(o_AllSongsPassed__C8Campaign10Difficulty); }
void n_AllSongsFiveStars__C8Campaign10Difficulty(void) { or_harder(o_AllSongsFiveStars__C8Campaign10Difficulty); }

// --- The pool of light under Guitar Hero's guitarist (src/content/floor_spot.cpp) ---
// Its venues turn a light to where the guitarist stands, and lay a square of light on the floor there, drawn out along
// the way the light falls. Their scripts name the three: {floor_spot <mesh> <light> <character>}, games.dta.
static struct { u32 mesh, light, who; } pool; // what stands somewhere (RndTransformable) of each; none while mesh is 0
enum { PLACE = 0x20, MESH_STANDS = 0x40, CHARACTER_STANDS = 0xe0 }; // its place in what holds it, three rows and a position
struct Vec { float x, y, z; };
static struct Vec cross(struct Vec a, struct Vec b) { return (struct Vec){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static struct Vec unit(struct Vec v) {
    const float n = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    return n > 0 ? (struct Vec){v.x / n, v.y / n, v.z / n} : v;
}
static struct Vec times(struct Vec v, float by) { return (struct Vec){v.x * by, v.y * by, v.z * by}; }
static struct Vec position(u32 place) { return (struct Vec){F32(place + 48), F32(place + 52), F32(place + 56)}; }
static void put(u32 at, struct Vec v) { F32(at) = v.x; F32(at + 4) = v.y; F32(at + 8) = v.z; }
static void turn(struct Vec ahead, struct Vec rows[3]) { // y along it, x to its right, z up
    rows[1] = unit(ahead);
    rows[0] = unit(cross(rows[1], (struct Vec){0, 0, 1}));
    rows[2] = cross(rows[0], rows[1]);
}
static void place(u32 what, const struct Vec rows[3], const struct Vec* at) {
    for (int i = 0; i < 3; ++i) put(what + PLACE + i * 16, rows[i]);
    if (at) put(what + PLACE + 48, *at);
    ask(f_001dd748, what, 0, 0); // it has moved
}
static u32 object_named(u32 array, int i) { return ask(f_002b7f80, at(array, i), array, 0); }
static u32 whole(u32 object) { return object ? object + (u32)(s32)S16(U32(object)) : 0; } // all of it, from the part a script holds
static void pool_from(u32 message) {
    const u32 mesh = whole(object_named(message, 3)), light = whole(object_named(message, 4)), who = whole(object_named(message, 5));
    if (!mesh || !light || !who) { say("games: no pool of light, %x %x %x\n", mesh, light, who); return; }
    pool.mesh = mesh + MESH_STANDS;
    pool.light = light;
    pool.who = who + CHARACTER_STANDS;
    say("games: a pool of light under the guitarist\n");
}
void n_DrawShowing__8WorldDirQ211RndDrawable8DrawType(void) {
    if (pool.mesh) {
        const s64 self = R.r[4], how = R.r[5], more = R.r[6];
        const struct Vec base = position(pool.who + PLACE), from = position(ask(f_003d8ea0, pool.light, 0, 0));
        const struct Vec fall = {base.x - from.x, base.y - from.y, base.z - from.z};
        struct Vec rows[3];
        turn(fall, rows);
        place(pool.light, rows, 0);
        if (fall.z != 0) { // one level with the guitarist falls on no floor
            const float drawn_out = sqrtf(fall.x * fall.x + fall.y * fall.y + fall.z * fall.z) / fabsf(fall.z);
            turn((struct Vec){fall.x, fall.y, 0}, rows);
            rows[0] = times(rows[0], 100);
            rows[1] = times(rows[1], 100 * drawn_out);
            const struct Vec at = {base.x + rows[1].x / 4, base.y + rows[1].y / 4, base.z + 1.5f};
            place(pool.mesh, rows, &at);
        }
        R.r[4] = self; R.r[5] = how; R.r[6] = more;
    }
    o_DrawShowing__8WorldDirQ211RndDrawable8DrawType();
}
void n__$_8WorldDir(void) { pool.mesh = 0; o__$_8WorldDir(); }

// --- Song lists beside GH2's own, in quickplay, practice and face-off, and the packs' in co-op ---
enum { ROWS = 200, QUICK = 48, HEADERS = 56, LAST_ROW = 72, SONGS = 76, SCENE = 92 };
static const char* const sets[] = {"gh2", "gh1", "gh80s", "dlc"}; // as they come round; one with nothing to list is passed over
static const char* const set_names[] = {"GH2", "GH1", "GH80s", "DLC"}; // beside the yellow fret
enum { SETS = sizeof sets / sizeof *sets };
static int set_now;
static u8 tier_of[ROWS];
static int rows; // of a list of ours, or none
static int for_two(u32 set) { // has it a song co-op can play
    for (int t = 1; t < count(set); ++t) for (int i = 1; i < count(value(set, t)); ++i) if (packs_song_for_two(TEXT(value(value(set, t), i)))) return 1;
    return 0;
}
static u32 set_of(int s) { // its list
    if (s && now() == GH2 && mode_is("multi_coop")) { // GH1's songs have no second part
        const u32 set = strcmp(sets[s], "dlc") ? 0 : find(added("songs"), sets[s]);
        return set && for_two(set) ? set : 0;
    }
    if (!s || now() != GH2 || !(mode_is("quickplay") || mode_is("multi_vs") || mode_is("multi_fo") || mode_is("practice"))) return 0;
    return find(added("songs"), sets[s]);
}
static int next_set(void) { for (int i = 1; i < SETS; ++i) { const int s = (set_now + i) % SETS; if (!s || set_of(s)) return s; } return 0; }
const char* games_set(void) { return set_names[set_now]; }
static void push(u32 list, u32 one, int size, void (*grow)(void)) { // to one of the game's lists
    const u32 end = U32(list + 4);
    if (end != U32(list + 12)) { memcpy(AT(end), AT(one), size); U32(list + 4) = end + size; return; }
    R.r[8] = R.r[9] = 1;
    ask(grow, list, end, one);
}
// The Xbox 360's songs are among GH2's own, each at the end of the tier it has on its disc, before the encore (which is
// in the list as an empty row until it is earned). GH2 works the headings and gaps out from the list.
static u32 listing; // the list being made or measured
static u32 of_the_360(void) { return now() == GH2 && listing && U32(listing + QUICK) ? find(added("songs"), "gh2x") : 0; }
void n_IsStoreSong__C12CampaignDataG6Symbol(void) { // its two bonus songs are under GH2's heading for those
    const u32 song = A1;
    o_IsStoreSong__C12CampaignDataG6Symbol();
    const s64 sold = R.r[2];
    const u32 set = (u32)sold ? 0 : of_the_360(), bonus = set ? find(set, "gh2x_store") : 0;
    R.r[2] = sold;
    for (int i = 1; i < count(bonus); ++i) if (value(bonus, i) == song) GIVE(1);
}
static int tier_for(u32 data, u32 song) { // where in GH2's list
    static const char* const order[] = {"battle", "small1", "small2", "big", "theatre", "fest", "arena", "stone"};
    enum { TIERS = sizeof order / sizeof *order };
    if (ask(f_00131388, data, song, 0)) return TIERS;
    const char* const venue = TEXT(ask(f_001312a0, data, song, 0));
    for (int t = 0; t < TIERS; ++t) if (!strcmp(venue, order[t])) return t;
    return TIERS;
}
void n_GetQuickplaySongs__C8CampaignRQ211stlpmtx_stdt6vector2ZP9DataArrayZQ211stlpmtx_stdt12StlNodeAlloc1ZP9DataArray(void) { // campaign, the list
    const u32 data = A0 + 44, list = A1;
    static u32 song;
    o_GetQuickplaySongs__C8CampaignRQ211stlpmtx_stdt6vector2ZP9DataArrayZQ211stlpmtx_stdt12StlNodeAlloc1ZP9DataArray();
    const u32 set = of_the_360();
    for (int t = 1; t < count(set); ++t)
        for (int i = 1; i < count(value(set, t)); ++i) {
            const u32 name = value(value(set, t), i);
            if (!(song = ask(f_00118318, listing, name, 0))) continue;
            const int tier = tier_for(data, name);
            push(list, (u32)&song, 4, f_003177e0);
            const u32 last = U32(list + 4) - 4;
            u32 to = last;
            while (to > U32(list)) {
                const u32 before = value(U32(to - 4), 0);
                const int its = tier_for(data, before);
                if (its < tier || (its == tier && !ask(f_0012d7a8, data - 44, before, 0))) break;
                U32(to) = U32(to - 4);
                to -= 4;
            }
            U32(to) = song;
        }
}
static int packs_listed(void) { return rows && !strcmp(sets[set_now], "dlc"); }
void n_InitData__12SongProviderP6RndDir(void) {
    const u32 self = A0, scene = A1;
    static struct { u32 row, name; } header;
    static u32 song;
    rows = 0;
    u32 set = U32(self + QUICK) ? set_of(set_now) : 0;
    if (!set) { if (U32(self + QUICK)) set_now = 0; listing = self; R.r[4] = (s32)self; R.r[5] = (s32)scene; o_InitData__12SongProviderP6RndDir(); listing = 0; return; }
    U32(self + SCENE) = scene;
    U32(self + SONGS + 4) = U32(self + SONGS);
    U32(self + HEADERS + 4) = U32(self + HEADERS);
    for (int t = 1; t < count(set); ++t) {
        const u32 tier = value(set, t);
        int first = 1;
        for (int i = 1; i < count(tier) && rows < ROWS; ++i) {
            if (mode_is("multi_coop") && !packs_song_for_two(TEXT(value(tier, i)))) continue;
            if (!(song = ask(f_00118318, self, value(tier, i), 0))) continue;
            if (first) { header.row = (u32)rows; header.name = value(tier, 0); push(self + HEADERS, (u32)&header, 8, f_003175d8); first = 0; }
            push(self + SONGS, (u32)&song, 4, f_003177e0);
            tier_of[rows++] = (u8)t;
        }
    }
    U32(self + LAST_ROW) = (u32)(rows - 1);
    say("games: %d songs of %s listed\n", rows, sets[set_now]);
}
void n_IsActive__C12SongProvideri(void) { if (rows) GIVE(A1 < (u32)rows); else o_IsActive__C12SongProvideri(); }
void n_GapSize__C12SongProvideri(void) {
    if (!rows) { listing = A0; o_GapSize__C12SongProvideri(); listing = 0; return; }
    R.f[0] = A1 + 1 < (u32)rows && tier_of[A1] != tier_of[A1 + 1] ? 40 : 0;
}
void n_GetVenueForSong__C12CampaignDataG6Symbol(void) { // of a song no career here has: its own game's for it
    const u32 song = A1;
    o_GetVenueForSong__C12CampaignDataG6Symbol();
    const s64 none = R.r[2];
    if (U8((u32)none) || now() != GH2) return;
    const u32 list = added("songs");
    for (int s = 1; s < count(list); ++s)
        for (int t = 1, n = count(value(list, s)); t < n; ++t) {
            const u32 set = value(list, s), tier = value(set, t);
            for (int i = 1; i < count(tier); ++i) if (value(tier, i) == song) {
                static char own[48];
                if (packs_song_venue(TEXT(song), own, sizeof own)) { R.r[2] = (s32)symbol(own); return; }
                const char* name = TEXT(value(tier, 0));
                if (strstr(name, "_store")) name = TEXT(value(value(set, 1), 0));
                R.r[2] = (s32)symbol(!strncmp(name, "gh2x_", 5) ? name + 5 : name);
                return;
            }
        }
    R.r[2] = none;
}
void n_IsVenueUnlockedQuickplay__C8CampaignG6Symbol(void) {
    const char* const venue = TEXT(A1);
    if (now() == GH2 && (!strncmp(venue, "gh1_", 4) || !strncmp(venue, "gh80s_", 6))) GIVE(1);
    else o_IsVenueUnlockedQuickplay__C8CampaignG6Symbol();
}

// --- The menus (games.dta) ---
static const char menus[] =
#include "games.h"
;
static u32 onward, pick_screen; // the screen a career begins on; ours, to pick whose
static int going; // to which game
// (amend <object> (<handler> ...) ...): each takes the place of the object's own of that name, or joins them. What it
// had stays the game's: the object gets a list of its own with the same things in it. (amend_lists ...) is for when GH2
// has another game's songs to turn to, (amend_packs ...) when a pack has songs.
static void amend(u32 edit) {
    enum { TYPE = 4, SET_TYPE = 0x58, PICKERS = 0x139500, BOXES = 108 }; // SetTypeDef of a MultiSelectScreen
    const u32 object = object_named(edit, 1), type = object ? U32(object + TYPE) : 0;
    if (!type) { say("games: nothing to amend, %s\n", TEXT(value(edit, 1))); return; }
    const u32 own = ask(f_002b0558, type, 0, 0);
    for (int i = 2; i < count(edit); ++i) {
        const u32 handler = value(edit, i);
        if (is(value(handler, 0), "char_navigator")) { // those a screen goes through: all there are
            const u32 all = value(handler, 1);
            ask(f_002afbd8, all, (u32)people(), 0);
            for (int one = 0; one < people(); ++one) ask(f_002b8298, at(all, one), at(value(setting("characters"), one + 1), 0), 0);
        }
        int k = 0;
        const int n = count(own);
        while (k < n && !(kind(own, k) == ARRAY && kind(value(own, k), 0) == SYMBOL && value(value(own, k), 0) == value(handler, 0))) ++k;
        if (k == n) ask(f_002afbd8, own, n + 1, 0);
        ask(f_002b8298, at(own, k), at(edit, i), 0);
    }
    const u32 table = U32(object), self = object + (u32)(s32)S16(table + SET_TYPE);
    if (U32(table + SET_TYPE + 4) == PICKERS) U32(self + BOXES + 4) = U32(self + BOXES); // it adds its players' boxes to those it has
    R.r[4] = (s32)self;
    R.r[5] = (s32)own;
    ps2_call(U32(table + SET_TYPE + 4));
    U16(own + 10) = (u16)(S16(own + 10) - 1);
    if (!U16(own + 10)) ask(f_002b07d0, own, 3, 0);
}
void games_begin(void) { // once, when the first screen is up and scripts can be run
    now();
    packs_settled();
    faces_known();
    const u32 n = (u32)strlen(menus) + 1, text = ask(f_002cf138, n, 0, 0);
    memcpy(AT(text), menus, n);
    const u32 script = ask(f_002b28d0, text, 0, 0);
    ask(f_002cf160, text, 0, 0);
    if (!script) { say("games: the menus are not understood\n"); return; }
    const int more = now() == GH2 && count(added("songs")) > 1; // lists to turn to
    for (int i = 0; i < count(script); ++i)
        if (kind(script, i) == ARRAY) {
            const u32 how = value(value(script, i), 0);
            if (is(how, "amend") ? now() == GH2 : is(how, "amend_packs") ? more && find(added("songs"), "dlc") : more) amend(value(script, i));
        }
        else if (kind(script, i) == COMMAND) {
            const u32 made = ask(f_002b7d38, at(script, i), 0, 0);
            if (U32(made + 4) == 4 && U32(made) && is(U32(U32(made) + 20), "ghc_games_screen")) pick_screen = U32(made);
        }
    U16(script + 10) = (u16)(S16(script + 10) - 1);
    if (!U16(script + 10)) ask(f_002b07d0, script, 3, 0);
    say("games: the menus are %s\n", pick_screen ? "ready" : "NOT ready");
}
// A screen the game goes to: 0 as it wants to, another in its place, or -1 when a script has gone elsewhere.
s32 game_screen(const char* from, const char* to, u32 screen) {
    if (!pick_screen) return 0;
    if (chosen.career && !strcmp(from, "cut_scene_screen")) {
        chosen.career = 0;
        save_checked("game", &chosen, sizeof chosen);
        static u32 made[1];
        run_quietly("{ghc_career}", made, 1);
        return -1;
    }
    if (strcmp(from, "main_screen") || (strcmp(to, "chooseprof_screen") && strcmp(to, "nameprof_screen")) || playing_by_itself()) return 0;
    if (!there(GH1) && !there(GH80S)) return 0;
    onward = screen;
    return (s32)pick_screen;
}
// Slowed down in practice, GH2 plays the practised part and clicks for the drums, and silences what belongs to no
// player. Its own slowed recordings hold nothing of that kind. GH1's songs have no such clicks: theirs hold the band,
// left as loud as practice has it at full speed (installer/slowed.cpp).
void n_SetBackgroundVolume__9BeatMatchf(void) {
    const u32 beat = A0;
    const float volume = R.f[12];
    o_SetBackgroundVolume__9BeatMatchf();
    if (!mode_is("practice")) return;
    R.r[4] = S32(U32(beat + 132) + 28); // its MasterAudio
    R.f[12] = volume;
    f_002397e0();
}
static u32 people_answer(u32 what, u32 message, u32* type_out) {
    if (is(what, "people")) return (u32)people();
    if (count(message) < 4) return 0;
    const int which = kind(message, 3) == SYMBOL ? 0 : (s32)ask(f_002b7e28, at(message, 3), message, 0);
    if (is(what, "person")) { *type_out = SYMBOL; return person(which); }
    if (is(what, "person_at")) { const u32 who = ask(f_002b7e50, at(message, 3), message, 0); for (int i = 0; i < people(); ++i) if (person(i) == who) return (u32)i; return 0; }
    if (is(what, "person_drawn")) { char name[128]; *type_out = SYMBOL; return drawn_for(ask(f_002b7e50, at(message, 3), message, 0), name, sizeof name) ? symbol(name) : U32(NOTHING); }
    if (count(message) < 6 || (u32)which >= 2 || people() < 1) return 0; // "people_glide": whose column, the one picked, whether it only opens
    struct Column* c = &column[which];
    const int picked = (s32)ask(f_002b7e28, at(message, 4), message, 0);
    *type_out = FLOAT;
    if (ask(f_002b7e28, at(message, 5), message, 0) || c->round != people()) return ps2_bits(column_opens(c, picked, people()));
    c->to += remainderf((float)picked - c->to, (float)c->round); // the short way round
    return ps2_bits(column_moves(c));
}
// {setup_panel games ...}, asked by the menus
int game_answer(u32 what, u32 which, u32 message, u32* value_out, u32* type_out) {
    *type_out = INTEGER;
    if (is(what, "now")) { *value_out = symbol(game[now()].name); *type_out = SYMBOL; }
    else if (is(what, "has")) { *value_out = 0; for (int g = 0; g < GAMES; ++g) if (is(which, game[g].name)) *value_out = there(g); }
    else if (is(what, "onward")) { *value_out = U32(onward + 20); *type_out = SYMBOL; }
    else if (is(what, "next")) { *value_out = (u32)(next_set() != set_now); }
    else if (is(what, "turn")) { set_now = next_set(); *value_out = (u32)set_now; }
    else if (is(what, "go")) { for (int g = 0; g < GAMES; ++g) if (is(which, game[g].name) && there(g)) going = g; *value_out = 1; }
    else if (is(what, "leave")) {
        chosen.now = (u32)going;
        chosen.career = 1;
        say("games: over to %s\n", game[going].title);
        if (save_checked("game", &chosen, sizeof chosen)) machine_again();
        *value_out = 0;
    } else if (is(what, "spot")) { pool_from(message); *value_out = 0; }
    else if (is(what, "shot")) { camera_shot((int)ask(f_002b7e28, at(message, 3), message, 0)); *value_out = 0; }
    else if (!strncmp(TEXT(what), "people", 6) || !strncmp(TEXT(what), "person", 6)) *value_out = people_answer(what, message, type_out);
    else if (!strncmp(TEXT(what), "row_", 4)) *value_out = row_answer(what, message, type_out);
    else if (!strncmp(TEXT(what), "outfit", 6)) *value_out = outfit_answer(what, which, message, type_out);
    else return 0;
    return 1;
}
