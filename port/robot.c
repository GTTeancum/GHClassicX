#include "robot.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { GREEN = 2, RED = 0x20, BLUE = 0x40, SELECT = 0x100, START = 0x800, UP = 0x1000, DOWN = 0x4000 };
enum { KEPT = 44, NAME = 32 }; // a few more than there are, should the end not show
#define SONGS robot_songs()
enum { PRESS = 120, SETTLE = 900, AGAIN = 1300, SECOND = 1000, MINUTE = 60000 };
enum { TRIES = 12, WILD = 30, ROADS = 12 }; // presses of the right button, then of any, then roads out, before the next is tried
enum { VISITS = 50, PAUSES = 4 }; // screens passed without a song, and pauses to wake one, before the same

// --- The map: every screen of the career, from the game's own menu scripts ---
enum Kind { CHOOSE, WAIT, WRITE_NAME, PLAY };
static const struct Place {
    const char *screen, *button; // the item that has to be lit before green is pressed; 0: the one the game lights is right
    enum Kind kind;
    int patience; // WAIT: seconds the game may take to go on by itself. CHOOSE: ms between two presses, 0 for the usual
} map[] = {
    {"main_screen", "main_career.btn"},
    {"chooseprof_screen"},
    {"nameprof_screen", 0, WRITE_NAME},
    {"sel_difficulty_screen", "sd_diff4.btn"}, // Expert
    {"sel_character_new_screen"}, {"sel_character_edit_screen"},
    {"sel_guitar_new_screen"}, {"sel_guitar_edit_screen"},
    {"tour_start_screen"},
    {"career_screen", "cm_letsrock.btn"},
    {"sel_venue_screen"}, {"sel_song_screen"}, // the game lights the newest hall, and the first song not yet passed there
    {"loading_screen", 0, WAIT, 120},
    {"game_screen", 0, PLAY},
    {"post_show_screen", 0, WAIT, 40},
    {"endgame_encore_screen", "yes"}, // yes.btn, and three more for Free Bird
    {"endgame_encore_unload_screen", 0, WAIT, 40},
    {"win_game_screen", 0, CHOOSE, 4000}, // hears nothing for 6 seconds, then takes a second to go
    {"unlock_pfo_screen"},
    {"endgame_screen", "me_continue.btn"}, {"endgame_stats_screen"},
    {"status_screen"}, {"cashaward_screen"}, {"unlock_guitar_screen"},
    {"unlock_venue_screen", 0, WAIT, 30},
    {"complete_screen", "comp_selsong.btn"},
    {"meta_loading_screen", 0, WAIT, 120},
    {"lose_screen", "lose_restart_career.btn"},
    {"pause_screen", "resume.btn"}, {"pause_controller_screen"},
    {"highscore_screen"}, {"splash_screen"}, {"guitar_help_screen"},
    {"error_no_profile_screen"}, {"error_duplicate_profile_screen"},
    // No memory card: "yes, go on without" is the way on; the item lit at first asks again for ever.
    {"save_nocard", "dl_button1.btn"}, {"bootup_nocard", "dl_button1.btn"}, {"bootup_save_nocard", "dl_button1.btn"},
    {"autosave_disable_check", "dl_button1.btn"},
};
static const char no_saving[] = "{set $autosave FALSE}", play_itself[] = "{{game get_player_config 0} set autoplay TRUE}";

// Two players' Free Bird at Stonehenge, by the values the two-player menus would leave behind.
static const char* const duet[] = {
    "{gamecfg set mode multi_coop}", "{game set_venue stone}", "{game set_song freebird}", "{gamecfg set_track 0 0}", "{gamecfg set_track 1 1}",
    "{{game get_player_config 0} set_difficulty kDifficultyExpert}", "{{game get_player_config 1} set_difficulty kDifficultyExpert}",
    play_itself, "{{game get_player_config 1} set autoplay TRUE}", "{ui goto_screen loading_screen}"};

static struct {
    int how, begun, over, in_career, won;
    uint32_t start, ended;
    char screen[NAME * 2];
    const struct Place* at;
    uint32_t entered, moving_since, next, release, held; // held: the buttons now down, until `release`
    int tries, presses, roads, visits, pauses, offered;
    // the song
    int songs, lost, unfinished, pushed, checked, no_autoplay, no_stars, no_way;
    char song[NAME], done[KEPT][NAME];
    uint32_t moved_at, song_began, stars_before, loading_from;
    float last_place;
} bot;

static const char* ask(const char* line) {
    static char answers[4][NAME * 2];
    static int n;
    char* a = answers[++n % 4];
    if (!robot_ask(line, a, NAME * 2)) strcpy(a, "?");
    return a;
}
static int same(const char* a, const char* b) { return a && b && !strcmp(a, b); }
static int is(const char* screen) { return same(bot.screen, screen); }
static uint32_t press(uint32_t now, uint32_t buttons, uint32_t pause) {
    bot.held = buttons;
    bot.release = now + PRESS;
    bot.next = now + (pause ? pause : AGAIN);
    ++bot.tries; ++bot.presses;
    return buttons;
}
static int played(const char* song) {
    for (int i = 0; i < bot.songs && i < KEPT; ++i) if (same(bot.done[i], song)) return 1;
    return 0;
}
static void finish(uint32_t now, const char* why) {
    if (bot.over) return;
    bot.over = 1;
    bot.ended = now;
    say("robot: THE END, %s: %d songs in %u minutes; lost %d, not finished %d, passed by hand %d, autoplay had to be set again %d, without star power %d, surprises %d\n", why,
        bot.songs, (now - bot.start) / MINUTE, bot.lost, bot.unfinished, bot.pushed, bot.no_autoplay, bot.no_stars, bot.no_way);
    robot_note(1);
}

// --- Ways out ---
// The right button did nothing. Whatever is up, something here moves it on; the
// roads are the ones the game's own pause menu and scripts take.
static uint32_t way_out(uint32_t now) {
    static const uint32_t any[] = {DOWN, GREEN, START, GREEN, UP, GREEN, BLUE, GREEN, RED, GREEN};
    const int n = bot.tries - TRIES;
    if (!n) { ++bot.no_way; say("robot: SURPRISE: %s does not go on; trying every button\n", bot.screen); robot_note(1); }
    if (n < WILD) return press(now, any[(unsigned)n % (sizeof any / sizeof *any)], 0);
    static const char* const roads[] = {"{meta_loading_goto career_screen}", "{ui goto_screen career_screen}", "{ui goto_screen main_screen}"};
    const char* road = roads[bot.in_career ? bot.roads % 3 : 2];
    if (++bot.roads > ROADS) { finish(now, "no way on was found"); return 0; }
    say("robot: SURPRISE: no button helps on %s; taking the road %s\n", bot.screen, road);
    ask(no_saving);
    ask(road);
    bot.tries = 0;
    bot.next = now + 10 * SECOND;
    return 0;
}

// --- The song ---
static void song_begins(const struct Sight* see) {
    snprintf(bot.song, sizeof bot.song, "%s", ask("{gamecfg get_song}"));
    bot.song_began = bot.moved_at = see->ms;
    bot.last_place = see->song;
    bot.checked = bot.pauses = 0;
    bot.stars_before = see->stars;
    say("robot: song %d begins: %s at %s, difficulty %s, %u s after it was chosen\n", bot.songs + 1, bot.song, ask("{game get_venue}"), ask("{game get_difficulty 0}"),
        (see->ms - bot.loading_from) / SECOND);
}
static void song_ends(const struct Sight* see);
static uint32_t play(const struct Sight* see) {
    const uint32_t now = see->ms, in = now - bot.song_began;
    if (see->song != bot.last_place) { bot.last_place = see->song; bot.moved_at = now; }
    // The notes must play themselves. Every song begins without that, whatever its settings say: seen to
    // at once, long before the first note, and looked at again as the song goes on.
    static const uint32_t look[] = {0, SECOND, 2 * SECOND, 15 * SECOND, 45 * SECOND, 100 * SECOND};
    enum { LOOKS = sizeof look / sizeof *look };
    if (in >= (bot.checked < LOOKS ? look[bot.checked] : look[LOOKS - 1] + (bot.checked - LOOKS + 1) * MINUTE)) {
        if (atoi(ask("{if_else {exists player_matcher0} {player_matcher0 auto_play} 0}")) != 1) {
            if (bot.checked) { ++bot.no_autoplay; say("robot: autoplay was off in %s; setting it\n", bot.song); }
            ask("{if {exists player_matcher0} {player_matcher0 set_auto_play TRUE}}");
        }
        if (bot.how == ROBOT_DUETS && atoi(ask("{if_else {exists player_matcher1} {player_matcher1 auto_play} 0}")) != 1) {
            if (bot.checked) { ++bot.no_autoplay; say("robot: autoplay was off for the second player; setting it\n"); }
            ask("{if {exists player_matcher1} {player_matcher1 set_auto_play TRUE}}");
        }
        if (++bot.checked == LOOKS) say("robot: %s so far: score %s, %s percent hit\n", bot.song, ask("{player0 score}"), ask("{player0 percent_hit}"));
    }
    if (bot.how == ROBOT_REHEARSES && bot.songs >= 2 && in > 25 * SECOND && !bot.roads) { // the way out of a song, tried once
        ++bot.roads;
        say("robot: rehearsing the way out of a song\n");
        ask("{meta_loading_goto career_screen}");
        bot.next = now + 10 * SECOND;
        return 0;
    }
    if (bot.how == ROBOT_HURRIES && in > 10 * SECOND && now >= bot.next) { // on to the next one
        if (bot.song[0]) {
            char line[96];
            snprintf(line, sizeof line, "{campaign cheat_beat_song %s 1}", bot.song);
            ask(line);
            song_ends(see);
        }
        ask("{meta_loading_goto career_screen}");
        bot.next = now + 10 * SECOND;
        return 0;
    }
    if (now - bot.moved_at > 90 * SECOND || in > 16 * MINUTE) { // it stands still: pause and go on, then leave it
        if (now < bot.next) return 0;
        if (bot.pauses < PAUSES) {
            if (!bot.pauses++) { ++bot.no_way; say("robot: SURPRISE: %s stands still at %d ms\n", bot.song, (int)see->song); robot_note(1); }
            bot.moved_at = now - 80 * SECOND; // ten seconds to come round
            return press(now, START, 3 * SECOND);
        }
        bot.pauses = 0;
        bot.tries = TRIES + WILD;
        return way_out(now);
    }
    return in % 500 < 70 ? SELECT : 0; // star power as soon as there is any
}
static void song_ends(const struct Sight* see) {
    if (!bot.song[0]) return;
    if (bot.how == ROBOT_DUETS) say("robot: the second player: %s percent, longest streak %s; the band: score %s\n", ask("{player1 percent_hit}"), ask("{player1 longest_streak}"), ask("{band score}"));
    const uint32_t stars = see->stars - bot.stars_before;
    if (!stars) ++bot.no_stars;
    if (bot.songs < KEPT) strcpy(bot.done[bot.songs], bot.song);
    ++bot.songs;
    say("robot: SONG %d OF %d DONE: %s at %s; %s stars, %s percent, score %s, star power %u times, %u s; %u minutes since the start\n", bot.songs, bot.how == ROBOT_REHEARSES ? 2 : bot.how == ROBOT_DUETS ? 1 : SONGS, bot.song,
        ask("{game get_venue}"), ask("{player0 num_stars}"), ask("{player0 percent_hit}"), ask("{player0 score}"), stars, (see->ms - bot.song_began) / SECOND, (see->ms - bot.start) / MINUTE);
    bot.song[0] = 0;
    bot.roads = bot.visits = 0;
    robot_note(1);
}
// The game must have counted the song just played, or it would offer it again
// for ever. If it did not, its own test shortcut passes it, and the hall is
// chosen again as the red button would, for it may have been the hall's last.
static void song_chosen(void) {
    char song[NAME], line[96];
    snprintf(song, sizeof song, "%s", ask("{gamecfg get_song}"));
    if (!played(song)) { bot.offered = 0; return; }
    if (++bot.offered > 4) return; // then it is played again rather than nothing
    ++bot.pushed;
    say("robot: SURPRISE: the game did not count %s; passing it with the game's own shortcut\n", song);
    snprintf(line, sizeof line, "{campaign cheat_beat_song %s 1}", song);
    ask(line);
    ask("{ui goto_screen sel_venue_screen}");
}

// --- A new screen ---
static void arrive(const struct Sight* see) {
    if (bot.screen[0]) say("robot: %s took %u ms and %d presses\n", bot.screen, see->ms - bot.entered, bot.presses);
    const int from_song = bot.at && bot.at->kind == PLAY;
    snprintf(bot.screen, sizeof bot.screen, "%s", see->screen);
    bot.at = 0;
    for (unsigned i = 0; i < sizeof map / sizeof *map; ++i) if (is(map[i].screen)) bot.at = &map[i];
    if (!bot.at) {
        static const struct Place unknown = {"?"};
        bot.at = &unknown;
        say("robot: %s is not on the map (lit: %s)\n", bot.screen, see->button ? see->button : "nothing");
    }
    bot.entered = see->ms;
    ++bot.visits;
    bot.next = see->ms + SETTLE;
    bot.tries = bot.presses = 0;
    bot.held = 0;
    if (from_song) {
        if (is("lose_screen")) { ++bot.lost; say("robot: LOST %s\n", bot.song); bot.song[0] = 0; }
        else if (is("post_show_screen") || !strncmp(bot.screen, "multi_compete", 13)) song_ends(see);
        else if (bot.song[0] && !is("pause_screen") && !is("pause_controller_screen")) { ++bot.unfinished; say("robot: %s was left before its end\n", bot.song); bot.song[0] = 0; }
    }
    if (is("win_game_screen")) bot.won = 1;
    if (is("career_screen")) {
        ask(no_saving);
        if (!bot.in_career && bot.how == ROBOT_REHEARSES) { // two songs from the next hall
            ask("{campaign cheat_beat_song shoutatthedevil 1}");
            ask("{campaign cheat_beat_song mother 1}");
            ask("{campaign cheat_beat_song surrender 1}");
        }
        bot.in_career = 1;
        say("robot: in the career: %s as %s, difficulty %s, $%s\n", ask("{campaign profile_name {campaign profile_slot}}"), ask("{game get_character_outfit}"), ask("{game get_difficulty 0}"), ask("{campaign cash}"));
    }
    if (bot.how == ROBOT_HURRIES && is("sel_song_screen") && bot.songs >= SONGS && (bot.songs >= KEPT || played(ask("{gamecfg get_song}")))) { // it only offers one again when all are passed
        finish(see->ms, "every song has been up");
        return;
    }
    if (is("sel_song_screen") && !bot.won) song_chosen();
    if (is("sel_song_screen") || is("endgame_encore_screen") || is("loading_screen") || is("game_screen")) ask(play_itself);
    if (is("loading_screen")) bot.loading_from = see->ms;
    if (is("game_screen") && !bot.song[0]) song_begins(see);
    if (bot.how == ROBOT_DUETS && bot.songs && !is("post_show_screen")) finish(see->ms, "the duet is over");
    if (is("career_screen") || is("sel_song_screen") || is("main_screen")) { // nothing is under way here: a place to end
        if (bot.how == ROBOT_REHEARSES) { if (bot.songs >= 3 || (bot.songs == 2 && bot.unfinished)) finish(see->ms, "the rehearsal is over"); }
        else if (bot.how == ROBOT_HURRIES || bot.how == ROBOT_DUETS) ;
        else if (bot.won || bot.songs >= KEPT) finish(see->ms, bot.won ? "the career is won" : "enough songs");
    }
    robot_note(is("career_screen"));
}

uint32_t robot(const struct Sight* see, int how) {
    const uint32_t now = see->ms;
    const int shape = how > ROBOT_DUETS ? how - ROBOT_DUETS : 0; // of the television's picture
    how -= shape;
    if (!how || !see->screen) return 0;
    if (!bot.start) {
        memset(&bot, 0, sizeof bot);
        bot.how = how;
        bot.start = bot.next = now ? now : 1;
        say("robot: here, to %s\n", how == ROBOT_REHEARSES ? "rehearse" : how == ROBOT_HURRIES ? "look into every song" : how == ROBOT_DUETS ? "play Free Bird for two" : "play the whole career");
    }
    if (bot.over) {
        if (bot.over == 1 && now - bot.ended > 8 * SECOND) { bot.over = 2; robot_leave(); }
        return 0;
    }
    if (!bot.begun) { // the start-up asks after a memory card; the main menu is one step from anywhere
        if (now - bot.start < 8 * SECOND || see->moving) return 0;
        bot.begun = 1;
        ask(no_saving);
        if (how == ROBOT_DUETS) {
            ask(shape & 1 ? "{options set_widescreen TRUE}" : "{options set_widescreen FALSE}");
            ask(shape & 2 ? "{options set_pscan FALSE}" : "{options set_pscan TRUE}");
            say("robot: the picture is to be 480%c, %s\n", shape & 2 ? 'i' : 'p', shape & 1 ? "16:9" : "4:3");
        }
        ask("{ui goto_screen main_screen}");
        return 0;
    }
    if (!same(see->screen, bot.screen)) arrive(see);
    if (bot.over) return 0;
    if (now - bot.start > (how == ROBOT_PLAYS ? 300u : how == ROBOT_HURRIES ? 45u : 25u) * MINUTE) { finish(now, "out of time"); return 0; }
    if (bot.held) {
        if (now < bot.release) return bot.held;
        bot.held = 0;
    }
    if (see->moving) { // nothing is heard on the way; it is never this long
        if (!bot.moving_since) bot.moving_since = now;
        if (now - bot.moving_since < 3 * MINUTE) return 0;
        say("robot: SURPRISE: on the way from %s for 3 minutes\n", bot.screen);
        bot.moving_since = now;
        bot.tries = TRIES + WILD;
        return way_out(now);
    }
    if (bot.moving_since) { bot.moving_since = 0; if (bot.next < now + SETTLE / 2) bot.next = now + SETTLE / 2; }
    if (bot.at->kind == PLAY) return play(see);
    if (now < bot.next) return 0;
    if (how == ROBOT_DUETS && is("main_screen")) {
        if (++bot.offered > 6) { finish(now, "the duet does not begin"); return 0; }
        for (unsigned i = 0; i < sizeof duet / sizeof *duet; ++i) ask(duet[i]);
        bot.next = now + 10 * SECOND;
        return 0;
    }
    if (bot.at->kind == WAIT) {
        if (now - bot.entered < (uint32_t)bot.at->patience * SECOND) return 0;
        if (bot.tries < TRIES) bot.tries = TRIES;
        return way_out(now);
    }
    if (bot.visits > VISITS) { // round and round
        say("robot: SURPRISE: %d screens and no song\n", bot.visits);
        bot.visits = VISITS / 2;
        ++bot.no_way;
        bot.tries = TRIES + WILD;
    }
    if (bot.tries >= TRIES) return way_out(now);
    if (bot.at->kind == WRITE_NAME) return press(now, bot.tries % 4 < 3 ? GREEN : START, 0); // three letters, then done
    const char* want = bot.at->button;
    if (want && see->button && strncmp(see->button, want, strlen(want))) return press(now, bot.tries / 6 % 2 ? UP : DOWN, 500);
    return press(now, GREEN, bot.at->patience);
}
