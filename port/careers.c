// The careers. GH2's is the game's own; Guitar Hero's, Rocks the 80s' and any other the added library brings are guests in
// it: a list of venues, each with its songs, played with GH2's menus, band, cash and shop. The progress of each is its own.
//
// All that GH2 knows of a career hangs from two places: three lists in its Campaign (what the career pays and asks for,
// its venues and songs, the songs the shop sells), and in each band's profile a state for each difficulty. A guest is
// played by having its own in both; GH2's are put aside whole and come back as they were. Cash, the shop's goods and the
// high scores belong to the band or the game, so they are the same ones throughout.
//
// What the guests have is kept in a file of its own, "careers", beside GH2's save, which stays as GH2 writes it: by name, so
// that a career that is not there today keeps its progress for when it is. The best scores of songs GH2 does not know are
// there too.
#include "data.h"
#include <stdio.h>
#include <stdlib.h>

enum { MOST = 16, SLOTS = 8, HARDS = 4, NAME = 40 };
enum { DATA = 44, PROFILES = 56, SLOT = 72, WON = 120, NEEDS_SAVE = 124, AWARDS = 140 }; // of the Campaign
enum { PAYS = 0, ORDER = 4, SOLD = 8, DATA_SIZE = 12 }; // of what it knows of the career
enum { EMPTY = 4, STATES = 32, STATES_SIZE = 16 }; // of a profile
enum { WEARS = 4, WORN = 4, ITEMS = 20, HARD = 36, STATE = 40 }; // of a state: who plays, in what, on which guitar
enum { KIND = 0, CALLED = 4, SCORE = 8, FLAGS = 12, ITEM = 16 }; // of a thing in it: a venue, a song
enum { THINGS = 56, IN_SHOP = 1 << 16, HAD = 1 << 17, KNOWN = 1 << 18 }; // a profile's list {first, end, , room} of guitars and finishes, which are things too, and their flags
static struct Career {
    char name[24], title[48], front[40];
    u32 set; // its list in the added library
    u32 data[3]; // DATA, while it is not the one played
    u32 states[SLOTS][STATES_SIZE / 4]; // and each profile's STATES
    int built; // whether it has states yet
    u32 *fresh[HARDS]; // the score and flags of each thing in a new state
    int things[HARDS];
    struct Word { char *token, *text; } *words; // its own for some of GH2's
    int spoken; // how many; -1 not looked for yet
} career[MOST];
static int careers_, on;

static u32 profile(int slot) { const u32 list = U32(CAMPAIGN) + PROFILES; return slot < (int)(U32(list + 4) - U32(list)) / 4 ? U32(U32(list) + slot * 4) : 0; }
static int has_file(int c, const char* name) { char path[128]; snprintf(path, sizeof path, "%s%s", career[c].front, name); return c && added_size(path) > 0; }
static int not_a_tier(u32 tier) { return kind(tier, 0) != SYMBOL || is(value(tier, 0), "career") || strstr(TEXT(value(tier, 0)), "_store") != 0; }
static u32 without(u32 list, int keep) { // a copy with the first `keep` things in it
    const u32 own = ask(f_002b0558, list, 0, 0);
    ask(f_002afbd8, own, (u32)keep, 0);
    return own;
}
int careers(void) { // how many there are; found out the first time
    if (careers_ || !U32(CAMPAIGN)) return careers_ ? careers_ : 1;
    careers_ = 1;
    strcpy(career[0].name, "gh2");
    strcpy(career[0].title, "GUITAR HERO II");
    career[0].built = 1;
    const u32 list = added("songs");
    for (int i = 1; i < count(list) && careers_ < MOST; ++i) {
        const u32 set = kind(list, i) == ARRAY ? value(list, i) : 0, about = find(set, "career");
        if (!set || kind(set, 0) != SYMBOL) continue;
        struct Career* const c = &career[careers_];
        const char* const name = TEXT(value(set, 0));
        const int gh1 = !strcmp(name, "gh1"), gh80s = !strcmp(name, "gh80s");
        if ((!gh1 && !gh80s && !about) || strlen(name) >= sizeof c->name) continue;
        const u32 order = ask(f_002b0558, set, 0, 0);
        int kept = 1;
        for (int t = 1; t < count(set); ++t)
            if (kind(set, t) == ARRAY && !not_a_tier(value(set, t))) ask(f_002b8298, at(order, kept++), at(set, t), 0);
        if (kept < 2) continue;
        ask(f_002afbd8, order, (u32)kept, 0);
        strcpy(c->name, name);
        snprintf(c->front, sizeof c->front, "front/%s/", name);
        const u32 title = find(about, "title");
        snprintf(c->title, sizeof c->title, "%s", gh1 ? "GUITAR HERO" : gh80s ? "ROCKS THE 80S" : title ? text_in(title, 1) : name);
        c->set = set;
        c->spoken = -1;
        char path[64];
        snprintf(path, sizeof path, "%sconfig/campaign.dta", c->front);
        const u32 pays = has_file(careers_, "config/gen/campaign.dtb") ? ask(f_002b2928, (u32)path, 0, 0) : 0;
        c->data[PAYS / 4] = pays ? pays : about && find(about, "required_songs") && find(about, "cash") ? about : U32(U32(CAMPAIGN) + DATA + PAYS);
        c->data[ORDER / 4] = order;
        c->data[SOLD / 4] = without(U32(U32(CAMPAIGN) + DATA + SOLD), 1); // the shop sells for all from GH2's list
        ++careers_;
    }
    say("careers: %d\n", careers_);
    return careers_;
}
const char* career_name(int c) { return career[c].name; }
const char* career_title(int c) { return career[c].title; }
u32 career_set(int c) { return career[c].set; }
int career_on(void) { return on; }
int career_is(const char* name) { return !strcmp(career[on].name, name) || (!on && !strcmp(name, "gh2")); }
static u32 order_of(int c) { return c == on ? U32(U32(CAMPAIGN) + DATA + ORDER) : career[c].data[ORDER / 4]; }
int career_songs(void) {
    int n = 0;
    for (int t = 1; t < count(order_of(on)); ++t) n += count(value(order_of(on), t)) - 1;
    return n;
}
int career_ends_with(u32 song) { // whether it is the last of all
    const u32 order = order_of(on), last = value(order, count(order) - 1);
    return song && value(last, count(last) - 1) == song;
}

// --- The shop is one for all: what only the guests' shops sold is in GH2's, at the price it had ---
// Rocks the 80s' come first, for its band earned what GH2's does.
static struct { const char* of; char name[24]; int finish; } goods[40];
static int goods_;
static u32 finish_in(u32 guitars, const char* name, u32* body) { // among the finishes of all guitars
    for (int i = 1; i < count(guitars); ++i) {
        const u32 one = kind(guitars, i) == ARRAY ? value(guitars, i) : 0, found = find(find(one, "skins"), name);
        if (found) { *body = value(one, 0); return found; }
    }
    return 0;
}
static u32 grown(u32 array, u32 from, int i) { // by the same as is at i there
    const int n = count(array);
    ask(f_002afbd8, array, (u32)n + 1, 0);
    ask(f_002b8298, at(array, n), at(from, i), 0);
    return array;
}
static u32 read_script(const char* of, const char* name) {
    char path[64];
    snprintf(path, sizeof path, "front/%s/config/gen/%s.dtb", of, name);
    if (added_size(path) <= 0) return 0;
    snprintf(path, sizeof path, "front/%s/config/%s.dta", of, name);
    return ask(f_002b2928, (u32)path, 0, 0);
}
static void goods_from(const char* of) {
    static const char* const shelves[] = {"guitar", "skin"};
    const u32 ours = setting("store"), guitars = setting("guitars"), theirs = read_script(of, "store"), wall = theirs ? read_script(of, "guitars") : 0;
    for (int s = 0; s < 2 && wall && ours && guitars; ++s) {
        const u32 to = find(ours, shelves[s]), from = find(theirs, shelves[s]);
        for (int i = 1; to && i < count(from) && goods_ < (int)(sizeof goods / sizeof *goods); ++i) {
            const char* const name = kind(from, i) == ARRAY ? TEXT(value(value(from, i), 0)) : "";
            if (!*name || strlen(name) >= sizeof goods->name || find(to, name)) continue;
            if (s) { // a finish, of a guitar GH2 has
                u32 body = 0;
                if (!finish_in(guitars, name, &body)) {
                    const u32 finish = finish_in(wall, name, &body), its = finish ? find(find(guitars, TEXT(body)), "skins") : 0;
                    if (!its) continue;
                    for (int k = 1; k < count(find(find(wall, TEXT(body)), "skins")); ++k)
                        if (value(find(find(wall, TEXT(body)), "skins"), k) == finish) grown(its, find(find(wall, TEXT(body)), "skins"), k);
                }
            } else { // a guitar GH2 has not, or has for a cheat: it is to be had as there
                const u32 one = find(guitars, name), as = find(wall, name);
                if (!as) continue;
                for (int k = 1; !one && k < count(wall); ++k) if (value(wall, k) == as) grown(guitars, wall, k);
                for (int k = 1; one && k < count(as); ++k) {
                    const u32 what = value(as, k);
                    if (kind(as, k) != ARRAY || is(value(what, 0), "skins")) continue;
                    int at_ = 1;
                    while (at_ < count(one) && !(kind(one, at_) == ARRAY && value(value(one, at_), 0) == value(what, 0))) ++at_;
                    if (at_ == count(one)) grown(one, as, k); else ask(f_002b8298, at(one, at_), at(as, k), 0);
                }
            }
            grown(to, from, i);
            goods[goods_].of = of;
            goods[goods_].finish = s;
            strcpy(goods[goods_++].name, name);
        }
    }
    let_go(theirs);
    let_go(wall);
}

// --- Co-op: the songs that are not GH2's and have a second part ---
// They stand behind GH2's own in its list of what was played together, and are out of sight when it saves, loads, or counts
// what a bass is won for.
enum { TOGETHER_ = 76, DUETS = 24, A_SONG = 1 }; // the co-op campaign, and its list
static u32 duets, own_duets; // the list, and the bytes of it that are GH2's
int second_part(u32 song) { // whether it has one
    const u32 parts = value(find(find(find(setting("songs"), TEXT(song)), "song"), "tracks"), 1);
    return find(parts, "bass") || find(parts, "rhythm");
}
static void duets_known(u32 campaign) {
    const u32 list = added("songs"), scores = find(find(find(setting("scoring"), "star_ratings"), "coop"), "max_scores");
    duets = U32(campaign + TOGETHER_) + DUETS;
    own_duets = U32(duets + 4) - U32(duets);
    for (int s = 1; s < count(list); ++s) {
        const u32 set = kind(list, s) == ARRAY ? value(list, s) : 0;
        for (int t = 1; t < count(set); ++t)
            for (int i = 1; kind(set, t) == ARRAY && !is(value(value(set, t), 0), "career") && i < count(value(set, t)); ++i) {
                static u32 one[ITEM / 4] __attribute__((aligned(8)));
                const u32 song = kind(value(set, t), i) == SYMBOL ? value(value(set, t), i) : 0;
                u32 it = U32(duets);
                while (song && it != U32(duets + 4) && U32(it + CALLED) != song) it += ITEM;
                if (!song || it != U32(duets + 4) || !second_part(song)) continue;
                one[0] = A_SONG; one[1] = song; one[2] = 0; one[3] = KNOWN;
                push(duets, (u32)one, ITEM, f_0031ecc0);
            }
        const u32 theirs = set && scores ? read_script(TEXT(value(set, 0)), "coop_max_scores") : 0; // what its game says they come to
        for (int i = 0; i < count(theirs); ++i) if (kind(theirs, i) == ARRAY && !find(scores, TEXT(value(value(theirs, i), 0)))) grown(scores, theirs, i);
        if (theirs) let_go(theirs);
    }
    say("careers: %d songs more to play together\n", (int)(U32(duets + 4) - U32(duets) - own_duets) / ITEM);
}
static u32 duet(u32 song) { // its place there, when it is not GH2's
    for (u32 it = duets ? U32(duets) + own_duets : 0; duets && it != U32(duets + 4); it += ITEM) if (U32(it + CALLED) == song) return it;
    return 0;
}
static void only_gh2s(void (*what)(void)) {
    const u32 end = duets ? U32(duets + 4) : 0;
    if (duets) U32(duets + 4) = U32(duets) + own_duets;
    what();
    if (duets) U32(duets + 4) = end;
}
void n_Save__12CoopCampaignR9BinStream(void) { only_gh2s(o_Save__12CoopCampaignR9BinStream); }
void n_Load__12CoopCampaignR9BinStreami(void) { only_gh2s(o_Load__12CoopCampaignR9BinStreami); }
void n_UnlockBasses__12CoopCampaignP9SymbolVec(void) { only_gh2s(o_UnlockBasses__12CoopCampaignP9SymbolVec); }
// The stars of two go by a table of what each song comes to: all notes of both parts. One that is not in it is worked out
// from the song, which gives the very numbers of the table for those that are.
static void comes_to(void) {
    static u32 row;
    const s64 asked = R.r[4];
    const u32 config = U32(GAME_CONFIG), song = config ? U32(config + SONG) : 0, notes = U32(0x3e0000 - 23816);
    const u32 scores = find(find(find(setting("scoring"), "star_ratings"), "coop"), "max_scores");
    const u32 have = song && scores && notes ? find(scores, TEXT(song)) : 1;
    if (!have || have == row) {
        const u32 all = ask(f_0011cee8, notes, 0, 0) + ask(f_0011cee8, notes, 1, 0);
        if (!have) { // made after another, which is copied whole
            const int last = count(scores);
            const u32 before = value(scores, last - 1);
            row = ask(f_002b0558, before, 1, 0);
            U32(at(row, 0)) = song;
            grown(scores, scores, last - 1);
            U32(at(scores, last)) = row;
            let_go(before);
        }
        for (int i = 0; i < count(value(row, 1)); ++i) U32(at(value(row, 1), i)) = all;
        if (!have) say("careers: %s comes to %u for two\n", TEXT(song), all);
    }
    R.r[4] = asked;
}
void n_GetCoopScoreForStars__Fi(void) { comes_to(); o_GetCoopScoreForStars__Fi(); }
void n_GetStarsForCoopScore__Fi(void) { comes_to(); o_GetStarsForCoopScore__Fi(); }

void n___8Campaign(void) { // the bands' things are listed as it is made
    const s64 self = R.r[4];
    goods_from("gh80s");
    goods_from("gh1");
    say("careers: %d more things in the shop\n", goods_);
    R.r[4] = self;
    o___8Campaign();
    duets_known((u32)self);
}
static void goods_known(void) { // a save from before the shop had them: a band keeps the finishes it could already play
    for (int slot = 0; slot < SLOTS; ++slot) {
        const u32 who = profile(slot), list = who + THINGS;
        for (int i = 0; who && i < goods_; ++i) {
            const u32 name = symbol(goods[i].name);
            u32 it = U32(list);
            while (it != U32(list + 4) && U32(it + CALLED) != name) it += ITEM;
            if (it != U32(list + 4)) {
                if (U32(it + FLAGS) & IN_SHOP) continue;
                U32(it + FLAGS) |= IN_SHOP;
                if (U8(who + EMPTY) || !goods[i].finish) U32(it + FLAGS) &= ~(u32)HAD;
            }
        }
    }
}
static const char* good(const char* token) { // whose goods a word is about, or 0
    for (int i = 0; i < goods_; ++i) {
        const size_t n = strlen(goods[i].name);
        if (!strncmp(token, goods[i].name, n) && (!token[n] || token[n] == '_')) return goods[i].of;
    }
    return 0;
}

// --- What is kept ---
struct Line { u16 whose, what; u8 slot, hard, sort, nth; s32 score; u32 flags; }; // names by their place among them
struct Entry { s32 score; char name[24]; };
struct Board { char song[NAME]; u32 hard; struct Entry best[5]; };
enum { THING, WORE, DUET }; // sorts of line; a duet is of no band's or career's
static char (*names)[NAME];
static struct Line* lines;
static struct Board* boards;
static int name_count, line_count, board_count;
static char last_played[24];
static int name_at(const char* name) { // -1 when there is no place for it
    static int room;
    if (!*name || strlen(name) >= NAME) return -1;
    for (int i = 0; i < name_count; ++i) if (!strcmp(names[i], name)) return i;
    if (name_count >= room) {
        void* const more = realloc(names, (size_t)(name_count + 128) * NAME);
        if (!more) return -1;
        names = more;
        room = name_count + 128;
    }
    memset(names[name_count], 0, NAME);
    strcpy(names[name_count], name);
    return name_count++;
}
static struct { struct Line* at; int n, room; } made; // the lines of the next file
static int line_add(struct Line one) {
    if (made.n == made.room) {
        void* const more = realloc(made.at, (size_t)(made.room + 512) * sizeof one);
        if (!more) return 0;
        made.at = more;
        made.room += 512;
    }
    made.at[made.n++] = one;
    return 1;
}
static u32 state_of(u32 states, int hard) { const u32 s = states + (u32)hard * STATE; return s; }
static u32 states_of(int c, int slot) { const u32 p = profile(slot); return c == on ? p ? U32(p + STATES) : 0 : career[c].states[slot][0]; }
static int things(u32 state) { return (int)(U32(state + ITEMS + 4) - U32(state + ITEMS)) / ITEM; }
static void anew(int c, int slot) { // as no song had been played
    const u32 states = states_of(c, slot);
    for (int h = 0; h < HARDS && states; ++h) {
        const u32 state = state_of(states, h);
        for (int i = 0; i < WORN; ++i) U32(state + WEARS + i * 4) = U32(NOTHING);
        for (int i = 0; i < things(state) && i < career[c].things[h]; ++i) {
            U32(U32(state + ITEMS) + i * ITEM + SCORE) = career[c].fresh[h][i * 2];
            U32(U32(state + ITEMS) + i * ITEM + FLAGS) = career[c].fresh[h][i * 2 + 1];
        }
    }
}
static void remembered(int c) { // what the file has of it, into its states
    int whose = -1, n = 0;
    for (int i = 0; i < name_count; ++i) if (!strcmp(names[i], career[c].name)) whose = i;
    for (int i = 0; i < line_count && whose >= 0; ++i) {
        const struct Line* const l = &lines[i];
        const u32 states = l->whose == whose && l->slot < SLOTS && l->hard < HARDS && l->what < name_count ? states_of(c, l->slot) : 0;
        if (!states) continue;
        const u32 state = state_of(states, l->hard), name = symbol(names[l->what]);
        if (l->sort == WORE && l->nth < WORN) { U32(state + WEARS + l->nth * 4) = name; ++n; }
        if (l->sort != THING) continue;
        for (u32 one = U32(state + ITEMS); one < U32(state + ITEMS + 4); one += ITEM)
            if (U32(one + CALLED) == name) { S32(one + SCORE) = l->score; U32(one + FLAGS) = l->flags; ++n; break; }
    }
    say("careers: %s, %d things remembered\n", career[c].name, n);
}
static void build(int c) { // the states of a guest, with its lists in place
    struct Career* const one = &career[c];
    const u32 data = U32(CAMPAIGN) + DATA;
    for (int slot = 0; slot < SLOTS; ++slot) {
        const u32 states = ask(f_002cf138, HARDS * STATE, 0, 0);
        for (int h = 0; h < HARDS; ++h) ask(f_00131650, state_of(states, h), (u32)h, data);
        one->states[slot][0] = states;
        one->states[slot][1] = states + HARDS * STATE;
        one->states[slot][2] = 0;
        one->states[slot][3] = states + HARDS * STATE;
    }
    for (int h = 0; h < HARDS; ++h) {
        const u32 state = state_of(one->states[0][0], h);
        const int n = things(state);
        if (!(one->fresh[h] = malloc((size_t)n * 8))) fail("careers: no memory");
        one->things[h] = n;
        for (int i = 0; i < n; ++i) {
            one->fresh[h][i * 2] = U32(U32(state + ITEMS) + i * ITEM + SCORE);
            one->fresh[h][i * 2 + 1] = U32(U32(state + ITEMS) + i * ITEM + FLAGS);
        }
    }
    one->built = 1;
}
static void play(int c) { // the career there is from now on
    if (c == on || c >= careers()) return;
    const u32 campaign = U32(CAMPAIGN);
    memcpy(career[on].data, AT(campaign + DATA), DATA_SIZE);
    for (int s = 0; s < SLOTS; ++s) if (profile(s)) memcpy(career[on].states[s], AT(profile(s) + STATES), STATES_SIZE);
    memcpy(AT(campaign + DATA), career[c].data, DATA_SIZE);
    const int new = !career[c].built;
    if (new) build(c);
    for (int s = 0; s < SLOTS; ++s) if (profile(s)) memcpy(AT(profile(s) + STATES), career[c].states[s], STATES_SIZE);
    on = c;
    if (new) remembered(c);
}

struct Kept { u32 version, names, lines, boards; char last[24]; };
enum { KEPT_VERSION = 1 };
void careers_save(void) { // with GH2's
    made.n = 0;
    int fine = 1;
    for (int i = 0; i < line_count; ++i) { // of one whose states are not here, as it was
        int here = lines[i].sort == DUET && duet(symbol(names[lines[i].what]));
        for (int c = 1; c < careers(); ++c) here |= career[c].built && !strcmp(career[c].name, names[lines[i].whose]);
        if (!here) fine &= line_add(lines[i]);
    }
    for (int c = 1; c < careers(); ++c) {
        if (!career[c].built) continue;
        const int whose = name_at(career[c].name);
        for (int slot = 0; slot < SLOTS; ++slot)
            for (int h = 0; h < HARDS; ++h) {
                const u32 states = states_of(c, slot), state = states ? state_of(states, h) : 0;
                if (!state) continue;
                struct Line one = {(u16)whose, 0, (u8)slot, (u8)h, WORE, 0, 0, 0};
                for (int i = 0; i < WORN; ++i) {
                    const int what = name_at(TEXT(U32(state + WEARS + i * 4)));
                    one.what = (u16)what;
                    one.nth = (u8)i;
                    if (what >= 0) fine &= line_add(one);
                }
                one.sort = THING;
                one.nth = 0;
                for (int i = 0; i < things(state) && i < career[c].things[h]; ++i) {
                    const u32 it = U32(state + ITEMS) + i * ITEM;
                    if (U32(it + SCORE) == career[c].fresh[h][i * 2] && U32(it + FLAGS) == career[c].fresh[h][i * 2 + 1]) continue;
                    const int what = name_at(TEXT(U32(it + CALLED)));
                    one.what = (u16)what;
                    one.score = S32(it + SCORE);
                    one.flags = U32(it + FLAGS);
                    fine &= what >= 0 && line_add(one);
                }
            }
    }
    for (u32 it = duets ? U32(duets) + own_duets : 0; duets && it != U32(duets + 4); it += ITEM) { // played together
        const int what = name_at(TEXT(U32(it + CALLED)));
        const struct Line one = {(u16)what, (u16)what, 0, 0, DUET, 0, S32(it + SCORE), U32(it + FLAGS)};
        if (one.score || one.flags != KNOWN) fine &= what >= 0 && line_add(one);
    }
    struct Kept head = {KEPT_VERSION, (u32)name_count, (u32)made.n, (u32)board_count};
    memcpy(head.last, last_played, sizeof head.last);
    const u32 a = head.names * NAME, b = head.lines * sizeof *lines, c = head.boards * sizeof *boards;
    u8* const all = malloc(sizeof head + a + b + c);
    if (!all || !fine) say("careers: NOT kept, no memory\n");
    else {
        memcpy(all, &head, sizeof head);
        if (a) memcpy(all + sizeof head, names, a);
        if (b) memcpy(all + sizeof head + a, made.at, b);
        if (c) memcpy(all + sizeof head + a + b, boards, c);
        say("careers: %u things and %u lists of scores %s\n", (unsigned)head.lines, (unsigned)head.boards, save_checked("careers", all, sizeof head + a + b + c) ? "kept" : "could NOT be kept");
    }
    free(all);
}
static void careers_load(void) { // after GH2's
    u32 size = 0;
    u8* const all = load_whole("careers", &size);
    struct Kept head = {0};
    if (all && size >= sizeof head) memcpy(&head, all, sizeof head);
    const u64 want = sizeof head + (u64)head.names * NAME + (u64)head.lines * sizeof *lines + (u64)head.boards * sizeof *boards;
    if (all && (head.version != KEPT_VERSION || head.names > 60000 || want != size)) { say("careers: not this version's\n"); memset(&head, 0, sizeof head); }
    free(names); free(lines); free(boards);
    names = 0; lines = 0; boards = 0;
    name_count = line_count = board_count = 0;
    const u8* from = all + sizeof head;
    for (u32 i = 0; i < head.names; ++i, from += NAME) { char one[NAME]; memcpy(one, from, NAME); one[NAME - 1] = 0; if (name_at(one) != (int)i) { head.lines = head.boards = 0; break; } }
    if (head.lines && (lines = malloc(head.lines * sizeof *lines))) {
        for (u32 i = 0; i < head.lines; ++i, from += sizeof *lines) {
            struct Line one;
            memcpy(&one, from, sizeof one);
            const u32 p = one.slot < SLOTS ? profile(one.slot) : 0;
            if (one.whose < name_count && one.what < name_count && (one.sort == DUET || (p && !U32(p + EMPTY)))) lines[line_count++] = one; // a band that is gone took its careers along
        }
    }
    if (head.boards && (boards = malloc(head.boards * sizeof *boards))) { memcpy(boards, from, head.boards * sizeof *boards); board_count = (int)head.boards; }
    memcpy(last_played, head.last, sizeof last_played);
    last_played[sizeof last_played - 1] = 0;
    free(all);
    say("careers: %d things and %d lists of scores on the disk\n", line_count, board_count);
    for (int c = 1; c < careers(); ++c) if (career[c].built) { for (int s = 0; s < SLOTS; ++s) anew(c, s); remembered(c); }
    for (u32 it = duets ? U32(duets) + own_duets : 0; duets && it != U32(duets + 4); it += ITEM) { U32(it + SCORE) = 0; U32(it + FLAGS) = KNOWN; }
    for (int i = 0; i < line_count; ++i) {
        const u32 it = lines[i].sort == DUET ? duet(symbol(names[lines[i].what])) : 0;
        if (it) { S32(it + SCORE) = lines[i].score; U32(it + FLAGS) = lines[i].flags; }
    }
}
// GH2 saves, loads and forgets its own.
void n_Save__8CampaignR9BinStream(void) {
    const s64 self = R.r[4], to = R.r[5];
    const int was = on;
    play(0);
    R.r[4] = self; R.r[5] = to;
    o_Save__8CampaignR9BinStream();
    play(was);
}
void n_Load__8CampaignR9BinStream(void) {
    const s64 self = R.r[4], from = R.r[5];
    const int was = on;
    play(0);
    R.r[4] = self; R.r[5] = from;
    o_Load__8CampaignR9BinStream();
    goods_known();
    careers_load();
    play(was);
}
void n_DeleteSlot__8Campaigni(void) {
    const s64 self = R.r[4];
    const int was = on, slot = (int)A1;
    play(0);
    R.r[4] = self; R.r[5] = slot;
    o_DeleteSlot__8Campaigni();
    int left = 0;
    for (int i = 0; i < line_count; ++i) if (lines[i].slot != slot || lines[i].sort == DUET) lines[left++] = lines[i];
    line_count = left;
    for (int c = 1; c < careers(); ++c) if (career[c].built && slot >= 0 && slot < SLOTS) anew(c, slot);
    play(was);
}

// --- The best scores of a song GH2 has no list for ---
enum { LIST = 4, NODE_SCORE = 8, NODE_NAME = 12 }; // a chain of five, each {next, one before, score, name}
static u32 our_list, our_song; // one of the game's lists, with the scores of that song in it
static int our_hard;
static struct Entry usual[5]; // what GH2 puts in a new one
static u32 entry(u32 list, int nth) { u32 n = U32(list + LIST); while (nth-- > 0 && n != list + LIST) n = U32(n); return n == list + LIST ? 0 : n; }
static struct Board* board_of(const char* song, u32 hard) { for (int i = 0; i < board_count; ++i) if (boards[i].hard == hard && !strcmp(boards[i].song, song)) return &boards[i]; return 0; }
static void read_entry(struct Entry* to, u32 node) { memset(to, 0, sizeof *to); to->score = S32(node + NODE_SCORE); snprintf(to->name, sizeof to->name, "%.20s", TEXT(node + NODE_NAME)); }
void n_CurrentList__11HighScoreDB(void) {
    o_CurrentList__11HighScoreDB();
    const u32 config = U32(GAME_CONFIG), song = config ? U32(config + SONG) : 0;
    if (R.r[2] || !song || !U8(song) || strlen(TEXT(song)) >= NAME) return;
    const int hard = (int)ask(f_00126510, config, 0, 0);
    if (!our_list) {
        const u32 whole = ask(f_002cf138, 52, 0, 0);
        ask(f_0013cc20, whole, U32(NOTHING), 0);
        our_list = ask(f_0013ce00, whole, 0, 0);
        for (int i = 0; i < 5; ++i) if (entry(our_list, i)) read_entry(&usual[i], entry(our_list, i));
    }
    if (song != our_song || hard != our_hard) {
        const struct Board* const b = board_of(TEXT(song), (u32)hard);
        for (int i = 0; i < 5; ++i) {
            const u32 node = entry(our_list, i);
            const struct Entry* const e = b ? &b->best[i] : &usual[i];
            if (!node) break;
            S32(node + NODE_SCORE) = e->score;
            for (int k = 0; k < 21; ++k) U8(node + NODE_NAME + k) = k < 20 ? (u8)e->name[k] : 0;
        }
        our_song = song;
        our_hard = hard;
    }
    GIVE(our_list);
}
void n_AddHighScore__11HighScoreDBPCci(void) {
    const s64 self = R.r[4];
    const float f0 = R.f[0];
    o_AddHighScore__11HighScoreDBPCci();
    if (ask(f_0013d0c0, (u32)self, 0, 0) == our_list && our_list) {
        const char* const song = TEXT(our_song);
        struct Board* b = board_of(song, (u32)our_hard);
        if (!b) {
            struct Board* const more = realloc(boards, (size_t)(board_count + 1) * sizeof *boards);
            if (!more) return;
            boards = more;
            b = &boards[board_count++];
            memset(b, 0, sizeof *b);
            strcpy(b->song, song);
            b->hard = (u32)our_hard;
        }
        for (int i = 0; i < 5; ++i) if (entry(our_list, i)) read_entry(&b->best[i], entry(our_list, i));
    }
    R.f[0] = f0;
}

// --- A song is finished ---
void n_OnFinishCareerSong__8CampaignPC9DataArray(void) { // answer, campaign, message
    const u32 campaign = A1, won = U32(campaign + WON);
    const s64 to = R.r[4], message = R.r[6];
    const int gh1 = career_is("gh1");
    const u32 hard = on ? ask(f_00126510, U32(GAME_CONFIG), 0, 0) : 0;
    static u32 axe;
    const int had = on ? (int)ask(f_0012e288, campaign, hard, 0) : 0;
    R.r[4] = to; R.r[5] = (s32)campaign; R.r[6] = message;
    o_OnFinishCareerSong__8CampaignPC9DataArray();
    if (!on) return;
    U32(campaign + WON) = won; // GH2's own career opens Pro Face-Off
    if (!gh1) return;
    U32(campaign + AWARDS + 4) = U32(campaign + AWARDS); // Guitar Hero gives one guitar, for expert
    if (!had && hard == HARDS - 1 && ask(f_0012e288, campaign, hard, 0)) {
        axe = symbol("battleaxe_reward");
        push(campaign + AWARDS, (u32)&axe, 4, f_00313a40);
        ask(f_0013b938, ask(f_0012e5b0, campaign, 0, 0), axe, 0);
    }
    R.r[2] = to;
}
int career_beaten(const char* name, void (*how)(void), u32 hard) { // asked of another career than the one played
    const int was = on;
    int c = 1, answer;
    while (c < careers() && strcmp(career[c].name, name)) ++c;
    if (c == careers()) return 0;
    if (!career[c].built) {
        int any = 0;
        for (int i = 0; i < line_count; ++i) any |= !strcmp(names[lines[i].whose], name);
        if (!any) return 0;
    }
    play(c);
    answer = ask(how, U32(CAMPAIGN), hard, 0) != 0;
    play(was);
    return answer;
}

// --- Its own scenes and words ---
static int starts(const char* name, const char* with) { return !strncmp(name, with, strlen(with)); }
const char* career_front(const char* name) { // where a file is looked for first, or 0
    if (!starts(name, "ui/")) return 0;
    if (on && (!strcmp(name, "ui/gen/sel_venue.milo_ps2") || starts(name, "ui/gen/win_") || starts(name, "ui/gen/sponsorship") || starts(name, "ui/gen/unlockvenue") || starts(name, "ui/gen/endgame_encore") ||
               starts(name, "ui/image/gen/gh1_status_"))) return career[on].front;
    return 0;
}
static int own_word(const char* w, const char* of) {
    static const char* const begin[] = {"win_", "sponsor_", "status_", "song_win", "endgame_encore_", "finalsong_", "headline_", "unlock_venue"};
    static const char* const whole[] = {"battle", "small1", "small2", "big", "theatre", "fest", "arena", "basement", "big_club", "small_club"};
    for (unsigned i = 0; i < sizeof begin / sizeof *begin; ++i) if (starts(w, begin[i])) return 1;
    for (unsigned i = 0; i < sizeof whole / sizeof *whole; ++i) if (!strcmp(w, whole[i])) return 1;
    const size_t n = strlen(w);
    const char* const sells = good(w);
    return (n > 8 && !strcmp(w + n - 8, "_ADDRESS")) || (sells && !strcmp(sells, of));
}
static void words_known(int c) {
    struct Career* const one = &career[c];
    if (one->spoken >= 0) return;
    one->spoken = 0;
    if (!has_file(c, "ui/eng/gen/locale.dtb")) return;
    char path[64];
    snprintf(path, sizeof path, "%sui/eng/locale.dta", one->front);
    const u32 all = ask(f_002b2928, (u32)path, 0, 0);
    int n = 0;
    for (int pass = 0; pass < 2; ++pass) { // counted, then kept
        if (pass && !(one->words = malloc((size_t)n * sizeof *one->words))) break;
        for (int i = 0; i < count(all) && (!pass || one->spoken < n); ++i) {
            const u32 line = kind(all, i) == ARRAY ? value(all, i) : 0;
            if (!line || kind(line, 0) != SYMBOL || !own_word(TEXT(value(line, 0)), one->name)) continue;
            if (!pass) { ++n; continue; }
            const char *token = TEXT(value(line, 0)), *text = text_in(line, 1);
            const size_t a = strlen(token) + 1, b = strlen(text) + 1;
            char* const both = malloc(a + b);
            if (!both) break;
            memcpy(both, token, a);
            memcpy(both + a, text, b);
            one->words[one->spoken++] = (struct Word){both, both + a};
        }
    }
    let_go(all);
    say("careers: %d words of %s\n", one->spoken, one->name);
}
static const char* said(int c, const char* token) {
    for (int i = 0; i < career[c].spoken; ++i) if (!strcmp(career[c].words[i].token, token)) return career[c].words[i].text;
    return 0;
}
const char* career_word(const char* token) { // or 0: GH2's own will do
    const int c = on;
    const char* const of = good(token);
    for (int i = 1; of && i < careers(); ++i) if (!strcmp(career[i].name, of)) { words_known(i); return said(i, token); }
    if (!c || career[c].spoken <= 0) return 0;
    const size_t n = strlen(token);
    if (starts(token, "gh1_") && n > 12 && n < 40 && !strcmp(token + n - 8, "_address")) {
        char own[40];
        for (size_t i = 4; i <= n; ++i) own[i - 4] = (char)(token[i] >= 'a' && token[i] <= 'z' ? token[i] - 32 : token[i]);
        return said(c, own);
    }
    return said(c, token);
}

// --- The wall of venues, one for each career ---
static const char* const slots[] = {"battle", "small1", "small2", "big", "theatre", "fest", "arena", "stone"}; // as GH2's has them
enum { WALL = sizeof slots / sizeof *slots };
static int own_wall(int c) { return !c || has_file(c, "ui/gen/sel_venue.milo_ps2"); }
static int halls(int c) { const int n = count(order_of(c)) - 1; return n < WALL ? n : WALL; }
static u32 hall(int c, int i) { return i >= 0 && i < halls(c) ? value(value(order_of(c), i + 1), 0) : U32(NOTHING); }
static int hall_open(int c, int i) { // a guest's are all open but in its own career
    if (c && c != on) return 1;
    return ask(f_0012d490, U32(CAMPAIGN), hall(c, i), 0) != 0;
}
static const char* hall_slot(int c, int i) { // which of the wall's places it has
    static const char* const other[][2] = {{"basement", "battle"}, {"small_club", "small1"}, {"big_club", "big"}};
    const char* name = TEXT(hall(c, i));
    if (!own_wall(c)) return i >= 0 && i < WALL ? slots[i] : "";
    const size_t n = strlen(career[c].name);
    if (c && !strncmp(name, career[c].name, n) && name[n] == '_') name += n + 1;
    for (unsigned k = 0; k < sizeof other / sizeof *other; ++k) if (!strcmp(name, other[k][0])) name = other[k][1];
    return name;
}
static int hall_now(int c) { const u32 venue = U32(U32(GAME_CONFIG) + VENUE); for (int i = 0; i < halls(c); ++i) if (hall(c, i) == venue) return i; return -1; }
static int touring(void) { return mode_is("career"); }
void n_SetCareerVenue__10GameConfig(void) { // the one it is at, if it may stay there, or the last that is open
    const u32 config = A0;
    const int c = on, here = hall_now(c);
    if (here >= 0 && hall_open(c, here) && (!touring() || ask(f_0012e248, U32(CAMPAIGN), 0, 0))) return;
    int last = 0;
    while (last + 1 < halls(c) && hall_open(c, last + 1)) ++last;
    ask(f_00126820, config, hall(c, last), 0);
}
void n_GetVenueIndex__10GameConfig(void) { // the game counts along GH2's own
    if (on) GIVE(hall_now(on)); else o_GetVenueIndex__10GameConfig();
}

u32 game_word(const char* text) { return symbol(text); }

// --- The venues of every game, in one list, for multiplayer ---
// GH2's as they are unlocked, the guests' all; one a career only borrows is there already.
static struct Spot { u8 whose, which; } spot[128];
static int spots;
enum { A_PACKS = 255 }; // whose: a pack's, by its number among theirs
static int pack_spot(int i, char token[64], const char** name, const char** of) { return i >= 0 && i < spots && spot[i].whose == A_PACKS && packs_venue(spot[i].which, token, 64, name, of); }
static u32 spot_venue(int i) {
    char token[64];
    const char *name, *of;
    if (pack_spot(i, token, &name, &of)) return symbol(token);
    return i >= 0 && i < spots ? hall(spot[i].whose, spot[i].which) : U32(NOTHING);
}
static int spot_of(u32 venue) { for (int i = 0; i < spots; ++i) if (spot_venue(i) == venue) return i; return -1; }
static void spots_found(void) {
    spots = 0;
    for (int c = 0; c < careers(); ++c)
        for (int i = 0; i < halls(c) && spots < (int)(sizeof spot / sizeof *spot); ++i)
            if (hall_open(c, i) && spot_of(hall(c, i)) < 0) spot[spots++] = (struct Spot){(u8)c, (u8)i};
    char token[64];
    const char *name, *of;
    for (int i = 0; spots < (int)(sizeof spot / sizeof *spot) && packs_venue(i, token, sizeof token, &name, &of); ++i) spot[spots++] = (struct Spot){A_PACKS, (u8)i};
}
static const char* spot_name(int i) { // as its own game calls it
    char its[64];
    const char *name, *of;
    if (pack_spot(i, its, &name, &of)) return name;
    const int c = i >= 0 && i < spots ? spot[i].whose : 0;
    const char* const token = TEXT(spot_venue(i));
    const size_t n = strlen(career[c].name);
    if (c) words_known(c);
    const char* const own = c ? said(c, !strncmp(token, career[c].name, n) && token[n] == '_' ? token + n + 1 : token) : 0;
    const u32 text = own ? 0 : word(token);
    return own ? own : text ? TEXT(text) : token;
}
static u32 spot_picture(const char* form, int i) { // "" for one without
    char name[96], file[104];
    snprintf(name, sizeof name, form, "", TEXT(spot_venue(i)));
    snprintf(file, sizeof file, form, "gen/", TEXT(spot_venue(i)));
    strcat(file, "_ps2");
    return added_size(file) > 0 ? symbol(name) : U32(NOTHING);
}

// --- Where the menus go ---
static int picked; // the career that was asked for
// The game is on its way to a screen. 0, or -1 when a script has gone elsewhere.
int career_goes(const char* from, const char* to) {
    if (!strcmp(to, "main_screen")) picked = 0;
    play(!strcmp(to, "store_screen") ? 0 : picked); // the shop is GH2's
    if (on) words_known(on);
    static u32 none[1];
    if (career_is("gh1") && on) { // it has no sponsors, and no drive to the next city
        if (!strcmp(to, "tour_start_screen")) { run_quietly("{autosave_goto career_screen}", none, 1); return -1; }
        if (!strcmp(to, "unlock_venue_screen")) { run_quietly("{goto_endgame_complete}", none, 1); return -1; }
    }
    return 0;
}
static int shown_at(int row) { return row == 0 && careers() > 1 && !strcmp(career[1].name, "gh1") ? 1 : row == 1 && careers() > 1 && !strcmp(career[1].name, "gh1") ? 0 : row; } // Guitar Hero before its successor
// {setup_panel games <what> ...}; whether it was for here
int career_answer(u32 what, u32 which, u32 message, u32* value_out, u32* type_out) {
    const int nth = whole_number(which ? 0 : message, 3);
    *type_out = INTEGER;
    if (is(what, "careers")) *value_out = (u32)careers();
    else if (is(what, "career_title")) { *value_out = nth >= 0 && nth < careers() ? symbol(career[shown_at(nth)].title) : U32(NOTHING); *type_out = SYMBOL; }
    else if (is(what, "career_last")) { *value_out = 0; for (int i = 0; i < careers(); ++i) if (!strcmp(career[shown_at(i)].name, last_played[0] ? last_played : "gh2")) *value_out = (u32)i; }
    else if (is(what, "career_is")) *value_out = which && career_is(TEXT(which));
    else if (is(what, "career_photo")) { // of who plays, in Guitar Hero's newspaper: the scene has its own for one it never met
        char name[64];
        snprintf(name, sizeof name, "ui/image/gen/gh1_status_%s.png_ps2", which ? TEXT(which) : "");
        const int there = on && has_file(on, name);
        snprintf(name, sizeof name, "ui/image/gh1_status_%s.png", which ? TEXT(which) : "");
        *value_out = there ? symbol(name) : U32(NOTHING);
        *type_out = SYMBOL;
    }
    else if (is(what, "career_pick")) { // by its row, or by name
        int c = 0;
        if (which) { for (int i = 0; i < careers(); ++i) if (is(which, career[i].name)) c = i; }
        else if (nth >= 0 && nth < careers()) c = shown_at(nth);
        picked = c;
        strcpy(last_played, career[c].name);
        play(c);
        if (c) words_known(c);
        say("careers: %s\n", career[c].title);
        *value_out = (u32)c;
    }
    else if (is(what, "halls")) *value_out = (u32)halls(on);
    else if (is(what, "hall")) { *value_out = hall(on, nth); *type_out = SYMBOL; }
    else if (is(what, "hall_open")) *value_out = (u32)hall_open(on, nth);
    else if (is(what, "hall_now")) { const int i = hall_now(on); *value_out = (u32)(i < 0 ? 0 : i); }
    else if (is(what, "hall_lent")) *value_out = !own_wall(on); // on GH2's wall, which has other names on it
    else if (is(what, "hall_button") || is(what, "hall_place")) { // of a venue, or of a place on GH2's wall
        char name[48];
        snprintf(name, sizeof name, "sv_%s.btn", is(what, "hall_place") ? nth >= 0 && nth < WALL ? slots[nth] : "" : hall_slot(on, nth));
        *value_out = symbol(name);
        *type_out = SYMBOL;
    }
    else if (is(what, "venues")) { spots_found(); *value_out = (u32)spots; }
    else if (is(what, "venue_at")) { const int i = spot_of(U32(U32(GAME_CONFIG) + VENUE)); *value_out = (u32)(i < 0 ? 0 : i); }
    else if (is(what, "venue")) { *value_out = spot_venue(nth); *type_out = SYMBOL; }
    else if (is(what, "venue_photo")) { *value_out = spot_picture("ui/image/%sghc_venue_%s.png", nth); *type_out = SYMBOL; }
    else if (is(what, "venue_spot")) { *value_out = spot_picture("ui/image/%sghc_spot_%s.png", nth); *type_out = SYMBOL; }
    else if (is(what, "venue_name")) { *value_out = symbol(spot_name(nth)); *type_out = SYMBOL; }
    else if (is(what, "venue_game")) { // whose it is
        char its[64];
        const char *name, *of = 0;
        const int packed = pack_spot(nth, its, &name, &of), c = !packed && nth >= 0 && nth < spots ? spot[nth].whose : 0;
        *value_out = symbol(packed ? of : !c ? "Guitar Hero II" : !strcmp(career[c].name, "gh1") ? "Guitar Hero" : !strcmp(career[c].name, "gh80s") ? "Rocks the 80s" : career[c].title);
        *type_out = SYMBOL;
    }
    else return 0;
    return 1;
}
