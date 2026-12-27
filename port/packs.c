// What players add: every zip in the DLC folder beside the game is a pack. Its files are stored, not packed down, and
// its first is pack.json, which says what is in it (docs/packs.md). Nothing is copied: a pack's files are played from
// the zip, and its songs, guitars and characters join GH2's own lists as the game reads those (files made here, in
// memory of the machine's own, given back once read). A pack that is not right is left out and the log says why.
#include "runtime.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PACKS = 32, SECTOR = 2048, WORD = 32, DEPTH = 16 };
static struct Pack { int file; u32 size; char id[24]; char* text; struct Json* tree; int nodes; } pack[PACKS];
static int packs;
static struct Held { u64 hash; u32 pack, at, size; } *held; // the packs' files, by the names the game has for them
static u32 helds, held_room;

static u64 hashed(const char* name) {
    u64 hash = 0xcbf29ce484222325ull;
    for (; *name; ++name) hash = (hash ^ (u8)*name) * 0x100000001b3ull;
    return hash;
}
static u32 le32(const u8* p) { return p[0] | p[1] << 8 | p[2] << 16 | (u32)p[3] << 24; }
static u32 le16(const u8* p) { return p[0] | p[1] << 8; }

// --- JSON, kept as a list of its values in the order they are written ---
enum Kind { NOTHING, NUMBER, TEXT_, LIST, OBJECT };
struct Json { enum Kind kind; const char *key, *text; double number; int next; }; // next: the first value after it and all in it
static struct { char* at; char* end; struct Json* out; int n, room; const char* wrong; } in;
static void space(void) { while (in.at < in.end && (*in.at == ' ' || *in.at == '\n' || *in.at == '\r' || *in.at == '\t')) ++in.at; }
static char* quoted(void) { // in place
    char *to = ++in.at, *const from = to;
    while (in.at < in.end && *in.at != '"') {
        char c = *in.at++;
        if (c == '\\' && in.at < in.end) {
            c = *in.at++;
            if (c == 'n') c = '\n';
            else if (c == 't') c = ' ';
            else if (c != '"' && c != '\\' && c != '/') { in.wrong = "a letter that cannot be written that way"; return from; }
        }
        *to++ = c;
    }
    if (in.at >= in.end) { in.wrong = "a text with no end"; return from; }
    ++in.at;
    *to = 0;
    return from;
}
static double decimal_of(const char* s) { // a number as it is written
    double v = 0, part = 1;
    const int less = *s == '-';
    for (s += less; *s >= '0' && *s <= '9'; ++s) v = v * 10 + (*s - '0');
    if (*s == '.') for (++s; *s >= '0' && *s <= '9'; ++s) v += (*s - '0') * (part /= 10);
    if (*s) in.wrong = "a number that is not understood";
    return less ? -v : v;
}
static void json(const char* key, int depth) {
    space();
    if (in.wrong) return;
    if (in.at >= in.end || in.n >= in.room || depth > DEPTH) { in.wrong = in.at >= in.end ? "it ends too soon" : "too much in it"; return; }
    const int own = in.n++;
    struct Json* const j = &in.out[own];
    j->key = key;
    j->text = "";
    const char c = *in.at;
    if (c == '{' || c == '[') {
        const char close = c == '{' ? '}' : ']';
        j->kind = c == '{' ? OBJECT : LIST;
        ++in.at;
        space();
        if (in.at < in.end && *in.at == close) { ++in.at; j->next = in.n; return; }
        for (;;) {
            const char* name = 0;
            space();
            if (c == '{') {
                if (in.at >= in.end || *in.at != '"') { in.wrong = "a name was expected"; return; }
                name = quoted();
                space();
                if (in.wrong) return;
                if (in.at >= in.end || *in.at++ != ':') { in.wrong = "a : was expected"; return; }
            }
            json(name, depth + 1);
            if (in.wrong) return;
            space();
            const char after = in.at < in.end ? *in.at++ : 0;
            if (after == close) break;
            if (after != ',') { in.wrong = "a , was expected"; return; }
        }
    } else if (c == '"') { j->kind = TEXT_; j->text = quoted(); }
    else { // a number, true, false or null: as it is written, ended by what follows once that has been read
        char* const from = in.at;
        while (in.at < in.end && !strchr(",]} \n\r\t", *in.at)) ++in.at;
        char word[32];
        const int n = (int)(in.at - from);
        if (n < 1 || n >= (int)sizeof word) { in.wrong = "a value that is not understood"; return; }
        memcpy(word, from, n);
        word[n] = 0;
        j->kind = NUMBER;
        if (!strcmp(word, "true")) j->number = 1;
        else if (!strcmp(word, "null")) j->kind = NOTHING;
        else if ((*word >= '0' && *word <= '9') || *word == '-') j->number = decimal_of(word);
        else if (strcmp(word, "false")) in.wrong = "a value that is not understood";
    }
    j->next = in.n;
}
static const struct Json* first(const struct Pack* p, const struct Json* of) { return of && of->kind >= LIST && of->next > of - p->tree + 1 ? of + 1 : 0; }
static const struct Json* after(const struct Pack* p, const struct Json* of, const struct Json* one) { return one->next < of->next ? &p->tree[one->next] : 0; }
#define EACH(one, of) (const struct Json* one = first(p, of); one; one = after(p, of, one))
static const struct Json* get(const struct Pack* p, const struct Json* of, const char* key) {
    if (of && of->kind == OBJECT) for EACH(one, of) if (one->key && !strcmp(one->key, key)) return one;
    return 0;
}
static const char* text(const struct Pack* p, const struct Json* of, const char* key, const char* otherwise) {
    const struct Json* const j = get(p, of, key);
    return j && j->kind == TEXT_ ? j->text : otherwise;
}
static int length(const struct Pack* p, const struct Json* of) { int n = 0; if (of) for EACH(one, of) ++n; return n; }

static int word_ok(const char* s) { // what may be part of a name in the game
    size_t n = 0;
    for (; s[n]; ++n) if (!((s[n] >= 'a' && s[n] <= 'z') || (s[n] >= '0' && s[n] <= '9') || s[n] == '_')) return 0;
    return n > 0 && n <= 24;
}
// A name in a pack: the pack's own thing of that name (<pack>_<name>), or else GH2's.
static const char* own(const struct Pack* p, const char* id) {
    static char made[4][64];
    static int k;
    char* const to = made[k++ & 3];
    snprintf(to, sizeof made[0], "%s_%s", p->id, id);
    return to;
}
static int has(const struct Pack* p, const char* kind, const char* inside, const char* id) { // is it one of the pack's
    const struct Json* const all = get(p, p->tree, kind);
    if (all) for EACH(one, all) {
        if (!inside) { if (!strcmp(text(p, one, "id", ""), id)) return 1; continue; }
        const struct Json* const of = get(p, one, inside);
        if (of) for EACH(each, of) if (!strcmp(text(p, each, "id", ""), id)) return 1;
    }
    return 0;
}
static const char* named(const struct Pack* p, const char* kind, const char* inside, const char* id) { return has(p, kind, inside, id) ? own(p, id) : id; }

// --- The zip ---
static struct Entry { char name[96]; u32 at, size; } *entry;
static int entries;
static const struct Entry* entry_of(const char* name) {
    for (int i = 0; i < entries; ++i) if (!strcmp(entry[i].name, name)) return &entry[i];
    return 0;
}
static int hold(int which, const char* from, const char* format, ...) { // the pack's file, as the game's
    char name[160];
    va_list more;
    va_start(more, format);
    vsnprintf(name, sizeof name, format, more);
    va_end(more);
    const struct Entry* const e = entry_of(from);
    if (!e || helds >= held_room) return 0;
    held[helds++] = (struct Held){hashed(name), (u32)which, e->at, e->size};
    return 1;
}
enum { ENTRIES = 512, TREE = 6000, JSON_MOST = 128 << 10 };
static const char* zip_opened(struct Pack* p, u64 whole) { // what is wrong, or nothing
    static u8 tail[4096], head[30];
    if (whole < 22 || whole > 0xfffff000u) return "it is empty or over 4 GB";
    p->size = (u32)whole;
    const u32 n = p->size < sizeof tail ? p->size : sizeof tail;
    if (machine_read(p->file, p->size - n, tail, n) != (int)n) return "it cannot be read";
    int end = (int)n - 22;
    while (end >= 0 && le32(tail + end) != 0x06054b50) --end;
    if (end < 0) return "it is not a whole zip";
    const u32 many = le16(tail + end + 10), bytes = le32(tail + end + 12), from = le32(tail + end + 16);
    if (!many || many > ENTRIES || bytes > 256 << 10 || from > p->size || bytes > p->size - from) return "its list of files is not right";
    u8* const list = machine_keep(bytes);
    if (!list) return "there is no memory for its list of files";
    const char* wrong = machine_read(p->file, from, list, bytes) == (int)bytes ? 0 : "its list of files cannot be read";
    entries = 0;
    for (u32 i = 0, at = 0; i < many && !wrong; ++i) {
        if (at + 46 > bytes || le32(list + at) != 0x02014b50) { wrong = "its list of files is damaged"; break; }
        const u32 way = le16(list + at + 10), packed = le32(list + at + 20), size = le32(list + at + 24), letters = le16(list + at + 28), local = le32(list + at + 42);
        const u32 next = at + 46 + letters + le16(list + at + 30) + le16(list + at + 32);
        if (next > bytes || next < at) { wrong = "its list of files is damaged"; break; }
        struct Entry* const e = &entry[entries];
        if (letters && list[at + 46 + letters - 1] != '/') {
            if (way || packed != size) wrong = "its files are packed down; they must be stored as they are";
            else if (letters >= sizeof e->name) wrong = "a file in it has too long a name";
            else if (local > p->size - 30 || machine_read(p->file, local, head, 30) != 30 || le32(head) != 0x04034b50) wrong = "a file in it is damaged";
            else {
                const u64 start = (u64)local + 30 + le16(head + 26) + le16(head + 28);
                if (start + size > from) wrong = "a file in it runs past its end";
                else { memcpy(e->name, list + at + 46, letters); e->name[letters] = 0; e->at = (u32)start; e->size = size; ++entries; }
            }
        }
        at = next;
    }
    machine_drop(list);
    return wrong;
}
static const char* pack_read(struct Pack* p) {
    const struct Entry* const e = entry_of("pack.json");
    if (!e || !e->size || e->size > JSON_MOST) return "it has no pack.json";
    p->text = machine_keep(e->size + 1);
    static struct Json* room;
    if (!room && !(room = machine_keep(TREE * sizeof *room))) return "there is no memory for pack.json";
    if (!p->text) return "there is no memory for pack.json";
    if (machine_read(p->file, e->at, p->text, e->size) != (int)e->size) return "its pack.json cannot be read";
    in.at = p->text; in.end = p->text + e->size; in.out = room; in.n = 0; in.room = TREE; in.wrong = 0;
    if (e->size > 3 && !memcmp(p->text, "\xef\xbb\xbf", 3)) in.at += 3;
    json(0, 0);
    if (in.wrong) { say("packs: pack.json, letter %d: ", (int)(in.at - p->text)); return in.wrong; }
    if (!(p->tree = machine_keep(in.n * sizeof *room))) return "there is no memory for pack.json";
    memcpy(p->tree, room, in.n * sizeof *room);
    p->nodes = in.n;
    if (p->tree->kind != OBJECT || !get(p, p->tree, "format") || get(p, p->tree, "format")->number != 1) return "it is not of format 1";
    const char* const id = text(p, p->tree, "id", "");
    if (!word_ok(id) || strlen(id) >= sizeof p->id) return "its id must be of small letters, digits and _, 23 at most";
    for (int i = 0; i < packs; ++i) if (!strcmp(pack[i].id, id)) return "another pack has the same id";
    strcpy(p->id, id);
    return 0;
}
// Which of the pack's files are what to the game. A song, an outfit and a guitar each say where theirs are.
static const char* pack_files(const struct Pack* p, int which) {
    char from[160];
    static const char* const lists[] = {"songs", "characters", "guitars"};
    for (int i = 0; i < 3; ++i) {
        const struct Json* const all = get(p, p->tree, lists[i]);
        if (all) for EACH(one, all) if (!word_ok(text(p, one, "id", ""))) return "something in it has an id that cannot be used";
    }
    const struct Json* const songs = get(p, p->tree, "songs");
    if (songs) for EACH(song, songs) {
        const char *const at = text(p, song, "files", ""), *const id = own(p, text(p, song, "id", ""));
        static const char* const parts[][3] = {{"notes.mid", ".mid", "1"}, {"song.vgs", ".vgs", "1"}, {"voice.voc", ".voc", 0},
            {"song_p85.vgs", "_p85.vgs", 0}, {"song_p65.vgs", "_p65.vgs", 0}, {"song_p50.vgs", "_p50.vgs", 0}};
        for (int i = 0; i < 6; ++i) {
            snprintf(from, sizeof from, "%s/%s", at, parts[i][0]);
            if (!hold(which, from, "songs/%s/%s%s", id, id, parts[i][1]) && parts[i][2]) { say("packs: %s: ", from); return "a song's file is not there"; }
        }
    }
    const struct Json* const people = get(p, p->tree, "characters");
    if (people) for EACH(person, people) {
        const struct Json* const outfits = get(p, person, "outfits");
        if (!length(p, outfits)) return "a character has no outfits";
        const char* const portrait = text(p, person, "portrait", ""); // the card in the menus' column: 64 by 128, 16 inks
        if (*portrait && !hold(which, portrait, "ui/image/og/gen/char_%s_gw.bmp_ps2", own(p, text(p, person, "id", "")))) return "a character's portrait is not there";
        for EACH(outfit, outfits) {
            if (!word_ok(text(p, outfit, "id", ""))) return "an outfit has an id that cannot be used";
            const char *const at = text(p, outfit, "files", ""), *const id = own(p, text(p, outfit, "id", ""));
            static const char* const parts[][2] = {{"model.milo", "char/%s/og/gen/%s.milo_ps2"}, {"menu.milo", "char/%s/og/gen/%s_ui.milo_ps2"},
                {"moves.milo", "char/%s/anims/gen/%s_main.milo_ps2"}, {"moves_menu.milo", "char/%s/anims/gen/%s_ui.milo_ps2"},
                {"moves_fret.milo", "char/%s/anims/gen/%s_fret.milo_ps2"}, {"moves_strum.milo", "char/%s/anims/gen/%s_strum.milo_ps2"}};
            for (int i = 0; i < 6; ++i) {
                snprintf(from, sizeof from, "%s/%s", at, parts[i][0]);
                if (!hold(which, from, parts[i][1], id, id)) { say("packs: %s: ", from); return "an outfit's file is not there"; }
            }
            snprintf(from, sizeof from, "%s/highway.bmp", at);
            if (!hold(which, from, "track/surfaces/gen/%s_keep.bmp_ps2", id)) return "an outfit has no highway";
            for (int i = 0; i < 4; ++i) {
                snprintf(from, sizeof from, "%s/photo%d.bmp", at, i);
                if (!hold(which, from, "ui/image/og/gen/photo_%s%d_keep.bmp_ps2", id, i)) return "an outfit has not its four photos";
            }
        }
    }
    const struct Json* const guitars = get(p, p->tree, "guitars");
    if (guitars) for EACH(guitar, guitars) {
        const struct Json* const finishes = get(p, guitar, "finishes");
        if (!length(p, finishes)) return "a guitar has no finishes";
        for EACH(finish, finishes) {
            if (!word_ok(text(p, finish, "id", ""))) return "a finish has an id that cannot be used";
            if (!hold(which, text(p, finish, "model", ""), "char/og/guitars/gen/%s.milo_ps2", own(p, text(p, finish, "id", "")))) return "a guitar's model is not there";
        }
    }
    return 0;
}
void packs_open(void) {
    static int tried;
    if (tried) return;
    tried = 1;
    enum { HELD = 1024 };
    char name[64], path[80];
    for (int i = 0; machine_list("DLC\\*.zip", i, name, sizeof name); ++i) {
        if (packs == PACKS) { say("packs: only %d can be used\n", PACKS); break; }
        if (!entry && (!(entry = machine_keep(ENTRIES * sizeof *entry)) || !(held = machine_keep(HELD * sizeof *held)))) { say("packs: no memory\n"); return; }
        held_room = HELD;
        struct Pack* const p = &pack[packs];
        const u32 before = helds;
        u64 size = 0;
        memset(p, 0, sizeof *p);
        snprintf(path, sizeof path, "DLC\\%s", name);
        p->file = machine_open(path, &size);
        if (p->file < 0) { say("packs: %s cannot be opened\n", name); continue; }
        const char* wrong = zip_opened(p, size);
        if (!wrong) wrong = pack_read(p);
        if (!wrong) wrong = pack_files(p, packs);
        if (wrong) {
            say("packs: %s left out: %s\n", name, wrong);
            helds = before;
            machine_close(p->file);
            if (p->text) machine_drop(p->text);
            if (p->tree) machine_drop(p->tree);
            continue;
        }
        say("packs: %s, \"%s\": %d songs, %d characters, %d guitars\n", name, text(p, p->tree, "name", p->id), length(p, get(p, p->tree, "songs")),
            length(p, get(p, p->tree, "characters")), length(p, get(p, p->tree, "guitars")));
        ++packs;
    }
    if (entry) { machine_drop(entry); entry = 0; }
    say("packs: %d in use\n", packs);
}

// --- Built scripts (.dtb): the lists the packs' things join ---
// A cipher's seed, a 1, then the file's array: how many, 4 bytes, and each value's kind and self.
enum { INTEGER = 0, FLOAT = 1, SYMBOL = 5, UNHANDLED = 6, ELSE = 8, ENDIF = 9, ARRAY = 16, COMMAND = 17, STRING = 18, PROPERTY = 19, DEFINE = 32 };
static struct { u8* p; u32 at, rest, room; int full; } made; // bytes [0, at) and [rest, room) are the file's, those between are free
static void bytes(const void* from, u32 n) {
    if (made.full || n > made.rest - made.at) { made.full = 1; return; }
    memcpy(made.p + made.at, from, n);
    made.at += n;
}
static void word32(u32 v) { bytes(&v, 4); }
static u32 opened[DEPTH], counts[DEPTH];
static int open_;
static void one_more(void) { if (open_) ++counts[open_ - 1]; }
static void begin_as(int kind) {
    one_more();
    word32((u32)kind);
    if (open_ >= DEPTH) { made.full = 1; return; }
    opened[open_] = made.at;
    counts[open_++] = 0;
    bytes("\0\0\0\0\0\0", 6);
}
static void begin(void) { begin_as(ARRAY); }
static void finish(void) {
    if (!open_) return;
    --open_;
    if (!made.full) { made.p[opened[open_]] = (u8)counts[open_]; made.p[opened[open_] + 1] = (u8)(counts[open_] >> 8); }
}
static void lettered(int kind, const char* s) { one_more(); word32((u32)kind); word32((u32)strlen(s)); bytes(s, (u32)strlen(s)); }
static void sym(const char* s) { lettered(SYMBOL, s); }
static void str(const char* s) { lettered(STRING, s); }
static void whole_number(int v) { one_more(); word32(INTEGER); word32((u32)v); }
static void decimal(float v) { one_more(); word32(FLOAT); bytes(&v, 4); }
static void pair(const char* key, const char* value) { begin(); sym(key); sym(value); finish(); }
static void value(const struct Pack* p, const struct Json* j, int kind) { // of numbers and lists; kind: how a number goes
    if (j->kind >= LIST) { begin(); for EACH(one, j) value(p, one, kind); finish(); }
    else if (j->kind == TEXT_) sym(j->text);
    else if (kind == FLOAT) decimal((float)j->number);
    else whole_number((int)j->number);
}

static u32 get32(u32 at) { u32 v; memcpy(&v, made.p + at, 4); return v; }
static u32 skip(u32 at, u32 end, int depth) { // past the value there, or 0
    if (end - at < 8 || at > end || depth > 64) return 0;
    const u32 kind = get32(at);
    at += 4;
    if (kind == ARRAY || kind == COMMAND || kind == PROPERTY) {
        if (end - at < 6) return 0;
        u32 n = le16(made.p + at);
        for (at += 6; n--;) if (!(at = skip(at, end, depth + 1))) return 0;
        return at;
    }
    if (kind == INTEGER || kind == FLOAT || kind == UNHANDLED || kind == ELSE || kind == ENDIF) return at + 4;
    const u32 n = get32(at);
    return n <= end - at - 4 ? at + 4 + n : 0;
}
static int spelt(u32 at, const char* s) { return get32(at + 4) == strlen(s) && !memcmp(made.p + at + 8, s, strlen(s)); }
// Where an array of the file is: its count. Found from the one that holds it, by its first word, or after a #define.
static u32 in_array(u32 of, u32 end, const char* key) {
    u32 n = le16(made.p + of), at = of + 6;
    for (int defined = 0; n--; ) {
        const u32 next = skip(at, end, 0), kind = get32(at);
        if (!next) return 0;
        if (defined && kind == ARRAY) return at + 4;
        if (kind == DEFINE && spelt(at, key)) defined = 1;
        if (kind == ARRAY && le16(made.p + at + 4) && get32(at + 10) == SYMBOL && spelt(at + 10, key)) return at + 4;
        at = next;
    }
    return 0;
}
static u32 inside(u32 of) { return le16(made.p + of) && get32(of + 6) == ARRAY ? of + 10 : of; } // a macro's own array
static int add_from(u32 of, u32 end) { // what is written next goes at the end of that array
    u32 at = of + 6;
    for (u32 n = le16(made.p + of); n--;) if (!(at = skip(at, end, 0))) return 0;
    const u32 tail = end - at;
    memmove(made.p + made.room - tail, made.p + at, tail);
    made.at = at;
    made.rest = made.room - tail;
    opened[0] = of;
    counts[0] = le16(made.p + of);
    open_ = 1;
    return 1;
}
static u32 add_done(void) { // the file's new end
    if (made.full) return 0;
    finish();
    const u32 tail = made.room - made.rest;
    memmove(made.p + made.at, made.p + made.rest, tail);
    return made.at + tail;
}
#define ALL_PACKS (const struct Pack* p = pack; p < pack + packs; ++p)
#define EVERY(one, of) for (const struct Json *all_##one = (of), *one = first(p, all_##one); one; one = after(p, all_##one, one))

static void audio(const struct Pack* p, const struct Json* a, const char* key, const char* id, const char* ending) {
    char name[160];
    begin();
    sym(key);
    snprintf(name, sizeof name, "songs/%s/%s%s", id, id, ending);
    pair("name", name);
    begin(); sym("tracks"); begin();
    const struct Json* const tracks = get(p, a, "tracks");
    EVERY(t, tracks) { begin(); sym(t->key ? t->key : "guitar"); value(p, t, INTEGER); finish(); }
    finish(); finish();
    static const char* const lists[] = {"pans", "vols", "cores"};
    for (int i = 0; i < 3; ++i) {
        const struct Json* const j = get(p, a, lists[i]);
        if (!j) continue;
        begin(); sym(lists[i]); value(p, j, i < 2 ? FLOAT : INTEGER); finish();
    }
    snprintf(name, sizeof name, "songs/%s/%s.mid", id, id);
    pair("midi_file", name);
    finish();
}
static void songs_added(void) {
    for ALL_PACKS EVERY(song, get(p, p->tree, "songs")) {
        const char* const id = own(p, text(p, song, "id", ""));
        begin();
        sym(id);
        begin(); sym("name"); str(text(p, song, "name", id)); finish();
        begin(); sym("artist"); str(text(p, song, "artist", "")); finish();
        audio(p, get(p, song, "audio"), "song", id, "");
        const char* const pace = text(p, song, "anim_tempo", "medium");
        pair("anim_tempo", !strcmp(pace, "slow") ? "kTempoSlow" : !strcmp(pace, "fast") ? "kTempoFast" : "kTempoMedium");
        const struct Json* const preview = get(p, song, "preview");
        begin(); sym("preview"); EVERY(t, preview) value(p, t, INTEGER); finish();
        const struct Json* const band = get(p, song, "band"), *const quick = get(p, song, "quickplay");
        begin(); sym("quickplay");
        pair("character_outfit", named(p, "characters", "outfits", text(p, quick, "outfit", "alterna1")));
        pair("guitar", named(p, "guitars", 0, text(p, quick, "guitar", "lespaul")));
        pair("venue", text(p, quick, "venue", "theatre"));
        finish();
        if (band && length(p, band)) {
            begin(); sym("band");
            EVERY(member, band) if (member->kind == TEXT_ && strcmp(member->key, "guitarist")) sym(member->text);
            finish();
        }
        begin(); sym("practice_speeds"); begin(); whole_number(100); whole_number(85); whole_number(65); whole_number(50); finish(); finish();
        static const char* const slow[] = {"_p85", "_p65", "_p50"};
        const struct Json* const practice = get(p, song, "practice_audio");
        for (int i = 0; i < 3; ++i) {
            char key[24];
            snprintf(key, sizeof key, "song_practice_%d", i + 1);
            audio(p, practice ? practice : get(p, song, "audio"), key, id, practice ? slow[i] : "");
        }
        finish();
    }
}
static void guitars_added(void) {
    for ALL_PACKS EVERY(guitar, get(p, p->tree, "guitars")) {
        begin();
        sym(own(p, text(p, guitar, "id", "")));
        pair("type", !strcmp(text(p, guitar, "type", "guitar"), "bass") ? "bass" : "guitar");
        begin(); sym("skins"); 
        EVERY(finish_, get(p, guitar, "finishes")) {
            const char* const id = own(p, text(p, finish_, "id", ""));
            begin(); sym(id); pair("outfit", id); pair("mat", text(p, finish_, "material", "guitar.mat")); finish();
        }
        finish();
        finish();
    }
}
static void guitar_scenes(void) {
    for ALL_PACKS EVERY(guitar, get(p, p->tree, "guitars")) EVERY(one, get(p, guitar, "finishes")) {
        begin(); sym(own(p, text(p, one, "id", ""))); finish();
    }
}
static void is_said(const char* token, const char* more, const char* words) {
    char name[96];
    snprintf(name, sizeof name, "%s%s", token, more);
    begin(); sym(name); str(words); finish();
}
static void words_added(void) {
    for ALL_PACKS {
        const struct Json* const lists = get(p, p->tree, "setlists");
        if (!length(p, lists)) is_said(own(p, "set"), "", text(p, p->tree, "name", p->id));
        EVERY(line, get(p, p->tree, "text")) if (line->kind == TEXT_ && line->key && !strncmp(line->key, p->id, strlen(p->id))) is_said(line->key, "", line->text); // its own words only
        EVERY(set, lists) is_said(own(p, text(p, set, "id", "set")), "", text(p, set, "name", p->id));
        EVERY(guitar, get(p, p->tree, "guitars")) {
            const char *const id = own(p, text(p, guitar, "id", "")), *const about = text(p, guitar, "description", "");
            is_said(id, "", text(p, guitar, "name", id));
            is_said(id, "_desc", about);
            is_said(id, "_shop_desc", about);
            EVERY(one, get(p, guitar, "finishes")) {
                const char* const skin = own(p, text(p, one, "id", ""));
                is_said(skin, "", text(p, one, "name", skin));
                is_said(skin, "_desc", text(p, one, "description", about));
                is_said(skin, "_shop_desc", text(p, one, "description", about));
            }
        }
        EVERY(person, get(p, p->tree, "characters")) {
            const char *const id = own(p, text(p, person, "id", "")), *const about = text(p, person, "description", "");
            is_said(id, "", text(p, person, "name", id));
            is_said(id, "_desc", about);
            is_said(id, "_shop_desc", about);
            is_said(id, "_blurb", about);
            is_said(id, "_outfit_blurb", about);
            EVERY(one, get(p, person, "outfits")) is_said(own(p, text(p, one, "id", "")), "_outfit", text(p, one, "name", ""));
        }
    }
}
static int joins(const struct Pack* p, const struct Json* person) { return !!strcmp(text(p, person, "show_as", "outfit"), "character"); }
static void an_outfit(const struct Pack* p, const struct Json* one) {
    begin(); sym(own(p, text(p, one, "id", "")));
    begin(); sym("name"); str(text(p, one, "name", "")); finish();
    finish();
}
static void people_added(void) {
    for ALL_PACKS EVERY(person, get(p, p->tree, "characters")) {
        if (joins(p, person)) continue;
        begin(); sym(own(p, text(p, person, "id", "")));
        EVERY(one, get(p, person, "outfits")) an_outfit(p, one);
        finish();
    }
}
static const struct Pack* joining_pack;
static const struct Json* joining;
static void joined_person(void) { const struct Pack* const p = joining_pack; EVERY(one, get(p, joining, "outfits")) an_outfit(p, one); }
static void order_added(void) { for ALL_PACKS EVERY(person, get(p, p->tree, "characters")) EVERY(one, get(p, person, "outfits")) sym(own(p, text(p, one, "id", ""))); }
static void sets_added(void) { // (dlc (<set> <song> ...) ...)
    int any = 0;
    for ALL_PACKS any += length(p, get(p, p->tree, "songs"));
    if (!any) return;
    begin(); sym("dlc");
    for ALL_PACKS {
        const struct Json* const lists = get(p, p->tree, "setlists");
        if (!length(p, get(p, p->tree, "songs"))) continue;
        if (length(p, lists)) EVERY(set, lists) { begin(); sym(own(p, text(p, set, "id", "set"))); EVERY(song, get(p, set, "songs")) sym(own(p, song->text)); finish(); }
        else { begin(); sym(own(p, "set")); EVERY(song, get(p, p->tree, "songs")) sym(own(p, text(p, song, "id", ""))); finish(); }
    }
    finish();
}
// Text cues of a song's own show, on the track CAMERA: each note a kind of shot (camera.c).
static void parsers_added(void) {
    begin(); sym("ghc_camera_parser");
    pair("type", "midi");
    begin(); sym("eval"); whole_number(1); finish();
    pair("track_name", "CAMERA");
    begin(); sym("zero_length"); whole_number(1); finish();
    begin(); sym("mappings"); begin(); sym("default"); begin(); sym("events");
    for (int note = 36; note < 36 + CAMERA_KINDS; ++note) {
        begin(); whole_number(note); begin(); begin_as(COMMAND); sym("setup_panel"); sym("games"); sym("shot"); whole_number(note - 36); finish(); finish(); finish();
    }
    finish(); finish(); finish(); finish();
}

enum { PEOPLE = 3, MENUS, WORDS, SCENES };
static struct { const char *name, *in[3]; void (*add)(void), (*also)(void); const char* also_in[3]; u8* bytes; u32 size; } list[] = {
    {"config/gen/songs.dtb", {0}, songs_added},
    {"config/gen/guitars.dtb", {0}, guitars_added},
    {"config/gen/midi_parsers.dtb", {0}, parsers_added},
    {"config/gen/gh2.dtb", {"characters"}, people_added, sets_added, {"ghc", "songs"}},
    {"ui/gen/ui.dtb", {"LOAD_CHARACTERS"}, order_added},
    {"ui/eng/gen/locale.dtb", {0}, words_added},
    {"char/gen/char_objects.dtb", {"OutfitLoader", "types", "guitar"}, guitar_scenes},
};
enum { LISTS = sizeof list / sizeof *list };
static void ciphered(u8* b, u32 n, u32 seed) { // PS2's, its own inverse
    static u32 table[256];
    for (int i = 0; i < 256; ++i) {
        const u32 a = seed * 0x41c64e6du + 0x3039u;
        seed = a * 0x41c64e6du + 0x3039u;
        table[i] = a >> 16 | (seed & 0x7fff0000u);
    }
    for (u32 o = 0, i = 0, j = 0x67; o < n; ++o) {
        table[i] ^= table[j];
        b[o] ^= (u8)table[i];
        i = i + 1 < 0xf9 ? i + 1 : 0;
        j = j + 1 < 0xf9 ? j + 1 : 0;
    }
}
static u32 joined(u32 end, const char* const* in_, int l, void (*add)(void)) {
    u32 of = 1;
    for (int i = 0; i < 3 && in_[i]; ++i) if (!(of = in_array(of, end, in_[i]))) { say("packs: %s has no %s\n", list[l].name, in_[i]); return end; }
    if (l == SCENES && !((of = in_array(of, end, "category")) && (of = in_array(of, end, "guitars")))) { say("packs: no list of guitar scenes\n"); return end; }
    if (l == MENUS) of = inside(of);
    if (!add_from(of, end)) return end;
    add();
    return add_done();
}
static int make(int l, int (*read)(const char* name, u32 at, void* to, u32 size), u32 size) {
    for (u32 more = 64 << 10; more <= 1 << 20; more *= 2) {
        made.full = 0;
        made.room = (size + more + SECTOR) & ~(SECTOR - 1u);
        if (!(made.p = machine_keep(made.room))) { say("packs: no memory for %s\n", list[l].name); return 0; }
        if (size < 16 || read(list[l].name, 0, made.p, size) != (int)size) { machine_drop(made.p); say("packs: %s cannot be read\n", list[l].name); return 0; }
        const u32 seed = le32(made.p);
        memmove(made.p, made.p + 4, size - 4);
        ciphered(made.p, size - 4, seed);
        u32 end = made.p[0] == 1 ? joined(size - 4, list[l].in, l, list[l].add) : 0;
        if (end && list[l].also) end = joined(end, list[l].also_in, l, list[l].also);
        if (l == PEOPLE) for ALL_PACKS EVERY(person, get(p, p->tree, "characters")) if (end && joins(p, person)) { // more for a character there is
            joining_pack = p;
            joining = person;
            const char* const in_[3] = {"characters", text(p, person, "outfit_of", "")};
            end = joined(end, in_, l, joined_person);
        }
        if (end && end + 4 <= made.room) {
            memmove(made.p + 4, made.p, end);
            made.p[0] = 1; made.p[1] = made.p[2] = made.p[3] = 0;
            ciphered(made.p + 4, end, 1);
            list[l].bytes = made.p;
            list[l].size = end + 4;
            return 1;
        }
        machine_drop(made.p);
        if (!made.full) break;
    }
    say("packs: %s is not understood\n", list[l].name);
    return 0;
}

// --- For the file table (kernel.c): packs are parts 0 to PACKS - 1, the lists after them ---
int packs_find(const char* name, int (*size_of)(const char* name), int (*read)(const char* name, u32 at, void* to, u32 size), u32* part, u32* at, u32* size) {
    packs_open();
    if (!packs) return 0;
    for (int l = 0; l < LISTS; ++l) if (!strcmp(name, list[l].name)) {
        const int own_size = list[l].bytes ? 0 : size_of(name);
        if (!list[l].bytes && (own_size < 0 || !make(l, read, (u32)own_size))) return 0;
        *part = PACKS + l; *at = 0; *size = list[l].size;
        return 1;
    }
    const u64 hash = hashed(name);
    for (u32 i = 0; i < helds; ++i) if (held[i].hash == hash) { *part = held[i].pack; *at = held[i].at; *size = held[i].size; return 1; }
    return 0;
}
int packs_size(const char* name) {
    const u64 hash = hashed(name);
    packs_open();
    for (u32 i = 0; i < helds; ++i) if (held[i].hash == hash) return (int)held[i].size;
    return -1;
}
u32 packs_part_size(u32 part) { return part < (u32)packs ? pack[part].size : part >= PACKS && part < PACKS + LISTS && list[part - PACKS].bytes ? list[part - PACKS].size : 0; }
int packs_read(u32 part, u64 at, void* to, u32 size) { // begins it; past the end is nothing
    if (part < (u32)packs) { machine_read_later(pack[part].file, at, to, size); return 1; }
    const u32 there = packs_part_size(part);
    if (!there) return 0;
    const u32 n = at >= there ? 0 : size < there - (u32)at ? size : there - (u32)at;
    machine_reading(1);
    memcpy(to, list[part - PACKS].bytes + (n ? at : 0), n);
    memset((u8*)to + n, 0, size - n);
    return 1;
}
void packs_settled(void) { // the game has read its lists
    u32 freed = 0;
    for (int l = 0; l < LISTS; ++l) if (list[l].bytes) { freed += list[l].size; machine_drop(list[l].bytes); list[l].bytes = 0; }
    if (freed) say("packs: %u KB of lists given back\n", (unsigned)(freed >> 10));
}
int packs_song_for_two(const char* song) { // has a pack's song a part for co-op's second player
    for ALL_PACKS EVERY(one, get(p, p->tree, "songs"))
        if (!strcmp(own(p, text(p, one, "id", "")), song)) {
            const struct Json* const tracks = get(p, get(p, one, "audio"), "tracks");
            return get(p, tracks, "bass") || get(p, tracks, "rhythm");
        }
    return 0;
}
int packs_song_venue(const char* song, char* to, unsigned room) { // where a pack's song is played
    for ALL_PACKS EVERY(one, get(p, p->tree, "songs"))
        if (!strcmp(own(p, text(p, one, "id", "")), song)) { snprintf(to, room, "%s", text(p, get(p, one, "quickplay"), "venue", "theatre")); return 1; }
    return 0;
}
