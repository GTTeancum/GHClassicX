// The films of the shop and the packs: GH2's player (MetaPanel::OnPlayMovie, PlayMovie) in this machine's terms.
// A film is a .PSS, Sony's: packs of 16 KB with MPEG-2 pictures (film.c) and sound as it is, 48 kHz. The game stands
// still while one is shown. Its pictures keep time to its sound, which keeps time to the speakers.
#include <stdio.h>
#include <xboxkrnl/xboxkrnl.h>
#define MODE GAME_S_MODE // the system has one too
#include "data.h"
#include "film.h"
#include "gpu.h"
#include "sound.h"

enum { PACK = 16 << 10, PIECE = 8 * PACK, SOUND = 1 << 17, SHEETS = 4, AT_MOST = 12, AT_LEAST = 5, TICKS_MS = 294912 }; // SOUND: in frames, 2.7 s
enum { SKIPS = 2 | 0x20 | 0x40 | 0x800 }; // green, red, a gamepad's A and B, and Start
static struct {
    int file, opened; // opened: it is a file of its own, to be closed
    u64 from, size, asked, taken;
    u8* piece[2];
    u32 holds[2], used[2];
    int next, coming; // the piece to be used next; the one being read, or -1
    struct Film* film;
    s16* sound;
    u32 sounds, half; // frames; and bytes of the block of both sides that is not whole yet
    u8 both[1024];
    int heading, no_sound;
    s64 first_sound, first_picture; // 90 kHz; -1 not known
    const char* trouble;
} m;
static u32 be32(const u8* p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u32 le32(const u8* p) { u32 v; memcpy(&v, p, 4); return v; }
static s64 stamp(const u8* body) { // of a packet, or -1
    return body[1] & 0x80 ? (s64)(body[3] & 14) << 29 | (s64)body[4] << 22 | (s64)(body[5] & 254) << 14 | (s64)body[6] << 7 | body[7] >> 1 : -1;
}
static void hear(const u8* d, u32 n) { // after 4 bytes, and a heading in the first: 512 bytes of the left, 512 of the right
    if (n < 4) return;
    d += 4; n -= 4;
    if (!m.heading) {
        m.heading = 1;
        if (n < 40 || le32(d) != 0x64685353 || le32(d + 4) != 24 || le32(d + 8) != 1 || le32(d + 12) != 48000 || le32(d + 16) != 2 || le32(d + 20) != 512) { m.no_sound = 1; m.trouble = "its sound is not 48 kHz as the PS2's films have it"; }
        d += 40; n -= 40;
    }
    if (m.no_sound) return;
    while (n) {
        const u32 some = n < sizeof m.both - m.half ? n : sizeof m.both - m.half;
        (__builtin_memcpy)(m.both + m.half, d, some);
        m.half += some; d += some; n -= some;
        if (m.half < sizeof m.both) break;
        m.half = 0;
        const s16* const side = (const s16*)m.both;
        for (int i = 0; i < 256; ++i) { s16* const to = m.sound + (m.sounds++ & (SOUND - 1)) * 2; to[0] = side[i]; to[1] = side[i + 256]; }
    }
}
static void unpack(const u8* p) { // one pack
    if (be32(p) != 0x1ba) return;
    for (u32 at = 14 + (p[13] & 7); at + 9 <= PACK && be32(p + at) >> 8 == 1;) {
        const u32 what = p[at + 3], n = (u32)p[at + 4] << 8 | p[at + 5], body = at + 6, head = 3u + p[body + 2];
        at = body + n;
        if (at > PACK || what == 0xb9) break;
        if (n < head || (what != 0xe0 && what != 0xbd)) continue;
        const s64 when = head >= 8 ? stamp(p + body) : -1;
        s64* const first = what == 0xe0 ? &m.first_picture : &m.first_sound;
        if (*first < 0) *first = when;
        if (what == 0xe0) film_give(m.film, p + body + head, n - head); else hear(p + body + head, n - head);
    }
}
static int all_read(void) { return m.taken >= m.size; }
static void feed(u64 heard) { // what has come goes where there is room, and more is asked for
    if (m.coming >= 0 && !machine_reading(0)) m.coming = -1;
    while (m.coming != m.next && m.holds[m.next]) {
        const int k = m.next;
        if (film_room(m.film) < PACK || m.sounds + PACK / 4 > heard + SOUND) break;
        if (m.holds[k] - m.used[k] >= PACK) unpack(m.piece[k] + m.used[k]);
        m.used[k] += PACK;
        m.taken += PACK;
        if (m.used[k] >= m.holds[k]) { m.holds[k] = 0; m.next ^= 1; }
        if (all_read()) film_ends(m.film);
    }
    for (int i = 0; i < 2 && m.coming < 0 && m.asked < m.size; ++i) {
        const int k = m.next ^ i;
        if (m.holds[k]) continue;
        const u64 left = m.size - m.asked;
        m.holds[k] = left < PIECE ? (u32)left : PIECE;
        m.used[k] = 0;
        machine_read_later(m.file, m.from + m.asked, m.piece[k], m.holds[k]);
        m.asked += m.holds[k];
        m.coming = k;
    }
}
static void present(const struct Image* sheet, int broad) { // broad: the film is 16:9, or else 4:3, and is so on any television
    static const float black[4] = {0, 0, 0, 1};
    gpu_begin(black);
    if (sheet) {
        const float wide = machine_wide() && !broad ? 480 : 640, tall = broad && !machine_wide() ? 360 : 480;
        gpu_show(sheet, (640 - wide) / 2, (480 - tall) / 2, wide, tall);
    }
    gpu_end();
}
static int wants_out(int* let_go) { // pressed since it began: what chose the film is still held then
    const u32 now = pads_now() & SKIPS;
    if (!now) *let_go = 1;
    return *let_go && now;
}
static u64 spent[3]; // on making pictures, telling them apart, painting
static u32 since(u64 then) { return (u32)((machine_ticks() - then) / TICKS_MS); }
static void show(struct Image* sheets, u32* last_used) {
    struct FilmFrame* now = 0;
    u32 begins = 0, fields = 0, late = 0, left_out = 0, shown = 0, worst = 0, painted = ~0u; // in half pictures, the sheet's among them
    int let_go = 0, on = -1, combed = 0, started = 0, slow = 0;
    memset(spent, 0, sizeof spent);
    u32 paints = 0;
    s64 at = -1;
    u32 up = 0, down = 0;
    u64 began = machine_ticks();
    for (;;) {
        const u64 from = machine_ticks();
        s64 due = 0;
        if (!started) { // some of it beforehand
            const int ready = film_waiting(m.film) >= AT_LEAST - 2 && (m.sounds >= 24000 || m.no_sound);
            if (ready || (all_read() && film_waiting(m.film)) || since(began) > 4000) {
                if (!film_waiting(m.film)) { if (!m.trouble) m.trouble = "nothing came of it"; return; }
                if (film_wide(m.film) != 640 || film_tall(m.film) != 448) { m.trouble = "it is not 640 x 448"; return; }
                film_rate(m.film, &up, &down);
                sound_film(m.sound, SOUND, &m.sounds);
                started = 1;
            }
        }
        if (started) {
            // What is drawn now is seen some refreshes on. Of a film with no stamps both begin at once.
            const s64 apart = m.first_sound >= 0 && m.first_picture >= 0 ? (m.first_sound - m.first_picture) * 48 / 90 : 0;
            const s64 heard = sound_film_heard() + (s64)(gpu_picture() + 1 - gpu_finished()) * 801 + apart;
            due = heard * 2 * up / (48000 * (s64)down);
            if (due < 0) due = 0;
            s64 want = at + 1;
            if (due > want + 1 || due < want - 1) want = due < at ? at : due; // near enough is the next, or the clocks' difference shows
            while (!now || want >= begins + fields) {
                struct FilmFrame* const next = film_next(m.film);
                if (!next) break;
                if (now) { begins += fields; film_put_back(now); }
                now = next;
                fields = now->fields;
                const u64 t = machine_ticks();
                combed = film_combed(m.film, now);
                spent[1] += machine_ticks() - t;
                ++shown;
            }
            if (now && want >= begins + fields) {
                if (film_over(m.film)) break;
                want = begins + fields - 1; // the next is not made yet
                ++late;
                slow = 1;
            }
            if (film_waiting(m.film) >= AT_LEAST - 3) slow = 0;
            film_hurry(m.film, slow);
            at = want;
            const int field = combed ? (int)(at - begins) & 1 : -1;
            const u32 wanted = begins * 2 + (field > 0);
            if (now && painted != wanted) {
                const u32 seen = gpu_finished();
                int k = on;
                for (int i = 0; i < SHEETS; ++i) if (i != on && (s32)(last_used[i] - seen) <= 0 && (k == on || (s32)(last_used[i] - last_used[k]) < 0)) k = i;
                if (k != on) {
                    const u64 t = machine_ticks();
                    film_paint(m.film, now, field < 0 ? -1 : field ^ now->bottom_first, gpu_memory(sheets[k].block), sheets[k].width);
                    __asm__ volatile("sfence");
                    on = k;
                    spent[2] += machine_ticks() - t; ++paints;
                    painted = wanted;
                }
            }
        }
        const u32 made = since(from);
        if (made > worst) worst = made;
        int how = FILM_BUSY;
        u64 t = machine_ticks();
        for (feed(started ? (u64)(sound_film_heard() > 0 ? sound_film_heard() : 0) : 0); since(from) < 15 && how == FILM_BUSY;) how = film_step(m.film);
        spent[0] += machine_ticks() - t;
        if (how == FILM_BROKEN) { m.trouble = film_trouble(m.film); break; }
        present(on < 0 ? 0 : &sheets[on], film_broad(m.film));
        if (on >= 0) last_used[on] = gpu_picture();
        if (wants_out(&let_go)) { left_out = 1; break; }
        if (!started && since(began) > 8000) { m.trouble = "it does not come"; say("movie: %u KB read, %u of sound, %d pictures, room %u, %d\n", (u32)(m.taken >> 10), m.sounds, film_waiting(m.film), film_room(m.film), how); break; }
    }
    say("movie: %u us for a picture made, %u to tell, %u to paint, %u painted, %u us in all\n", (u32)(spent[0] * 1000 / TICKS_MS / (shown + 1)), (u32)(spent[1] * 1000 / TICKS_MS / (shown + 1)), (u32)(spent[2] * 1000 / TICKS_MS / (paints + 1)), paints, since(began) * 1000);
    say("movie: %u pictures, %u times the next was late, %u left out to catch up, painting took %u ms at most%s\n", shown, late, film_left_out(m.film), worst, left_out ? ", ended by the player" : "");
}
static int find_film(const char* name) {
    if (packs_film(name, &m.file, &m.from, &m.size)) return 1;
    char path[64] = "VIDEOS\\";
    unsigned n = 7;
    for (; *name && n < sizeof path - 1; ++name) {
        const char c = *name;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) return 0;
        path[n++] = c >= 'a' && c <= 'z' ? c - 32 : c;
    }
    path[n] = 0;
    m.file = machine_open(path, &m.size);
    m.opened = m.file >= 0;
    return m.opened;
}
void n_OnPlayMovie__9MetaPanelG6Symbol(void) { // the film's name
    const char* const name = TEXT((u32)R.r[4]);
    if (!strncmp(name, "intro", 5)) return; // the user's wish: the game's own opening is never shown
    memset(&m, 0, sizeof m);
    m.coming = -1;
    m.first_sound = m.first_picture = -1;
    if (!find_film(name)) { say("movie %s: it is not there\n", name); return; }
    machine_reading(1); // what the game asked for before
    // All of it comes from the graphics memory, which is as good as empty here, and is lent the processor's cache.
    enum { PAGE = 4096 };
    const u32 rest = (film_size() + PAGE & ~(PAGE - 1)) + SOUND * 4 + 2 * PIECE, sheet = 640 * 448 * 4;
    struct Image sheets[SHEETS] = {0};
    u32 last_used[SHEETS], bytes = 0;
    int good = 1;
    for (int i = 0; i < SHEETS; ++i) {
        sheets[i] = (struct Image){.block = gpu_allocate(sheet), .width = 640, .height = 448, .format = IMAGE_SCREEN, .levels = 1, .linear = 1, .solid = 1};
        sheets[i].at = gpu_place(sheets[i].block);
        last_used[i] = gpu_picture() - 1;
        good &= sheets[i].block != 0;
    }
    struct Block* room = 0;
    for (int frames = AT_MOST; good && !room && frames >= AT_LEAST; --frames) room = gpu_allocate(bytes = (rest + (u32)frames * film_frame_size(640, 448) + PAGE - 1 & ~(PAGE - 1)) + PAGE);
    if (room) {
        u8* const all = (u8*)((u32)gpu_memory(room) + PAGE - 1 & ~(PAGE - 1));
        bytes -= PAGE;
        present(0, 0);
        __asm__ volatile("wbinvd");
        MmSetAddressProtect(all, bytes, PAGE_READWRITE);
        m.piece[0] = all;
        m.piece[1] = all + PIECE;
        m.sound = (s16*)(all + 2 * PIECE);
        m.film = (struct Film*)(all + 2 * PIECE + SOUND * 4);
        memset(m.sound, 0, SOUND * 4);
        film_begin(m.film, all + rest, bytes - rest);
        say("movie %s: %u KB, %u KB of memory\n", name, (u32)(m.size >> 10), (bytes + SHEETS * sheet) >> 10);
        show(sheets, last_used);
        sound_film(0, 0, 0);
        machine_reading(1);
        __asm__ volatile("wbinvd");
        MmSetAddressProtect(all, bytes, PAGE_READWRITE | PAGE_WRITECOMBINE);
        present(0, 0);
        for (const u64 from = machine_ticks(); pads_now() & SKIPS && since(from) < 1500;) present(0, 0); // or it would choose again
        present(0, 0);
    } else m.trouble = "there is no memory for it";
    if (m.trouble) say("movie %s: %s\n", name, m.trouble);
    for (int i = 0; i < SHEETS; ++i) gpu_free(sheets[i].block);
    gpu_free(room);
    if (m.opened) machine_close(m.file);
}

// --- The list of them: the shop's in its order, then the packs', which cost nothing ---
static u32 sold(void) { return find(setting("store"), "video"); }
static int shop_has(void) { const int n = count(sold()); return n ? n - 1 : 0; }
int movie_answer(u32 what, u32 message, u32* value_out, u32* type_out) { // {setup_panel games movie... <which>}
    const int nth = whole_number(message, 3), ours = nth - shop_has();
    char id[64];
    if (is(what, "movies")) { int n = 0; while (packs_movie(n, id, sizeof id)) ++n; *value_out = (u32)(shop_has() + n); return 1; }
    if (is(what, "movie_free")) { *value_out = ours >= 0; return 1; }
    const int whole = is(what, "movie_file");
    if (!whole && !is(what, "movie")) return 0;
    *type_out = SYMBOL;
    if (ours < 0) { const u32 one = value(sold(), nth + 1); *value_out = whole ? value(find(one, "file"), 1) : value(one, 0); }
    else if (packs_movie(ours, id, sizeof id - 4)) { if (whole) strcat(id, ".pss"); *value_out = symbol(id); }
    else *value_out = U32(NOTHING);
    return 1;
}
