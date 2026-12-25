// A pretend game to try the robot player (robot.c) out on, thousands of careers in a minute: the menus of the career as the
// game's own scripts have them, with everything going wrong now and then that can.
// The last word may be r, h, d, n or a (below).
//   clang -O2 -Iport port/robot_check.c -o build/port/robot_check.exe && build/port/robot_check.exe [careers] [seed] [trouble 0..] [say 0 or 1] [r|h|d|n|a]
#include "robot.c"
#include <stdarg.h>

static const char* const halls[8] = {"battle", "small1", "small2", "big", "theatre", "fest", "arena", "stone"};
static const char* const songs[8][5] = {
    {"shoutatthedevil", "mother", "surrender", "woman", "tonightimgonna"}, {"strutter", "heartshapedbox", "messageinabottle", "youreallygotme", "carryonwayward"},
    {"monkeywrench", "thembones", "searchanddestroy", "tattooedloveboys", "warpigs"}, {"cherrypie", "whowasinmyroom", "girlfriend", "cantyouhearme", "sweetchild"},
    {"killinginthenameof", "johnthefisherman", "freya", "badreputation", "lastchild"}, {"crazyonyou", "trippinonahole", "rockthistown", "jessica", "stop"},
    {"madhouse", "carrymehome", "laidtorest", "psychobilly", "yyz"}, {"beastandtheharlot", "institutionalized", "misirlou", "hangar18", "freebird"}};
static const int seconds[8][5] = {{207, 211, 260, 168, 157}, {198, 303, 303, 158, 319}, {234, 162, 219, 181, 456}, {197, 197, 225, 267, 355}, {316, 218, 293, 194, 262}, {291, 180, 205, 358, 239}, {249, 193, 231, 162, 263}, {343, 231, 160, 313, 563}};

static struct {
    char at[NAME * 2], to[NAME * 2], back[NAME * 2]; // the screen that is up, the one on its way, and the one under a surprise
    const char* const* items; int count, lit; // what can be lit on it
    char item[NAME];
    uint32_t arrives, came, ms, song_ends, song_stands, wait;
    float song;
    int autosave, letters, difficulty, hall, one, passed[8][5], open, encore, bird, won, new_hall, guitars, autoplay, autoplay_now, autoplay_second, played, unplayed, no_stars, stars, star_pressed;
    int cash, left, held, surprise, dead_until_road, stuck, last_song_hall, continue_career, talk, counted;
    float trouble;
} g;
static char way; // r: the rehearsal; h: only the beginning of every song; d: Free Bird for two; n: the game never counts a song; a: autoplay is never on when a song begins
static uint32_t seed;
static uint32_t any(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed % n; }
static int trouble(float in_a_thousand) { return any(100000) < in_a_thousand * g.trouble * 100; }
void say(const char* format, ...) {
    if (!g.talk) return;
    va_list v; va_start(v, format); printf("%7.1f ", g.ms / 1000.); vprintf(format, v); va_end(v);
}
void robot_note(int save) { (void)save; }
void robot_leave(void) { g.left = 1; }
int robot_songs(void) { return 40; }

static const char* const main_items[] = {"main_career.btn", "main_quickspin.btn", "main_multiplayer.btn", "main_tutorial.btn", "main_options.btn"};
static const char* const difficulties[] = {"sd_diff1.btn", "sd_diff2.btn", "sd_diff3.btn", "sd_diff4.btn"};
static const char* const career_items[] = {"cm_letsrock.btn", "cm_hero.btn", "cm_guitar.btn", "cm_store.btn"};
static const char* const end_items[] = {"me_continue.btn", "me_morestats.btn"};
static const char* const encore_items[] = {"yes.btn", "no.btn"};
static const char* const bird_items[] = {"yes_freebird1.btn", "yes_freebird2.btn", "yes_freebird3.btn"};
static const char* const complete_items[] = {"comp_selsong.btn", "comp_restart.btn", "comp_quit.btn"};
static const char* const lose_items[] = {"lose_restart_career.btn", "lose_practice_career.btn", "lose_selsong_career.btn", "lose_quit_career.btn"};
static const char* const pause_items[] = {"resume.btn", "restart.btn", "audio_options.btn", "video_options.btn", "quit.btn"};
static const char* const yes_no[] = {"dl_button1.btn", "dl_button2.btn"};
static void light(const char* const* items, int count, int lit) { g.items = items; g.count = count; g.lit = lit; }
#define LIGHT(items, lit) light(items, sizeof items / sizeof *items, lit)
static int up(const char* s) { return !strcmp(g.at, s); }
static void go(const char* to) { snprintf(g.to, sizeof g.to, "%s", to); g.arrives = g.ms + 200 + any(1800); }
static void autosave_go(const char* to) { if (g.autosave) { snprintf(g.back, sizeof g.back, "%s", to); go("save_nocard"); } else go(to); }
static void meta_go(const char* to) { snprintf(g.back, sizeof g.back, "%s", to); go("meta_loading_screen"); }
static int passed(int hall) { int n = 0; for (int i = 0; i < 5; ++i) n += g.passed[hall][i]; return n; }
static void career_song(void) { // SetCareerSong: the first one open and not passed, or else the last one open
    g.one = passed(g.hall) >= 4 ? 4 : 3;
    for (int i = 0; i < (passed(g.hall) >= 4 ? 5 : 4); ++i) if (!g.passed[g.hall][i]) { g.one = i; break; }
}
static void counts(int hall, int one) { // CampaignState: a song passed; the last of a hall opens the next
    g.passed[hall][one] = 1;
    if (one == 4 && passed(hall) == 5) { if (hall == 7) g.won = 1; else if (g.open < hall + 1) { g.open = hall + 1; g.new_hall = 1; } }
}
static void enter(void) {
    static const char* const odd[] = {"dialog_disk_screen", "some_message_screen", "autosave_warning_screen"};
    light(0, 0, 0);
    if (!g.surprise && trouble(4) && strcmp(g.at, "game_screen") && strcmp(g.at, "loading_screen")) { // something nobody expected
        g.surprise = 1 + any(5);
        snprintf(g.back, sizeof g.back, "%s", g.at);
        strcpy(g.at, odd[any(3)]);
        LIGHT(yes_no, any(2));
        return;
    }
    if (up("main_screen")) { LIGHT(main_items, 1); if (any(2)) g.lit = 3; g.difficulty = 1; }
    else if (up("sel_difficulty_screen")) LIGHT(difficulties, g.difficulty);
    else if (up("career_screen")) LIGHT(career_items, 0);
    else if (up("sel_venue_screen")) g.hall = g.open;
    else if (up("sel_song_screen")) career_song();
    else if (up("loading_screen")) { g.arrives = g.ms + 12000 + any(20000); strcpy(g.to, "game_screen"); g.autoplay_now = g.autoplay && way != 'a'; g.autoplay_second = 0; }
    else if (up("game_screen")) {
        if (!g.song_ends) {
            g.song_ends = g.ms + 10000 + seconds[g.hall][g.one] * 1000 / (g.talk ? 1 : 1);
            g.song = 0; g.star_pressed = 0;
            if (trouble(3)) g.autoplay_now = 0;
            g.stuck = trouble(2) ? 1 + any(3) : 0;
        } else if (g.stuck > 1) --g.stuck; // the pause woke it, or will the next time
        else g.stuck = 0;
    }
    else if (up("post_show_screen")) {
        ++g.played;
        if (!g.autoplay_now || (way == 'd' && !g.autoplay_second)) ++g.unplayed;
        if (!g.star_pressed) ++g.no_stars;
        g.last_song_hall = g.hall;
        g.new_hall = 0;
        const int before = passed(g.hall);
        if (trouble(5) || way == 'n') ++g.counted; else counts(g.hall, g.one);
        g.guitars = any(3); g.cash = any(2); g.bird = 0;
        g.encore = before == 3 && passed(g.hall) == 4;
        if (g.new_hall) g.continue_career = 1;
        g.song_ends = 0;
        go(way == 'd' ? "multi_compete_coop_screen" : g.won ? "win_game_screen" : g.encore ? "endgame_encore_screen" : "endgame_screen");
    }
    else if (up("endgame_encore_screen")) LIGHT(encore_items, 0);
    else if (up("endgame_encore_unload_screen")) go("loading_screen");
    else if (up("endgame_screen")) LIGHT(end_items, 0);
    else if (up("complete_screen")) LIGHT(complete_items, 0);
    else if (up("unlock_venue_screen")) { strcpy(g.to, "complete_screen"); g.wait = g.ms + 3000; }
    else if (up("meta_loading_screen")) { char to[NAME * 2]; strcpy(to, g.back); autosave_go(to); }
    else if (up("lose_screen")) { LIGHT(lose_items, 0); g.song_ends = 0; }
    else if (up("pause_screen")) LIGHT(pause_items, 0);
    else if (up("save_nocard") || up("bootup_nocard")) LIGHT(yes_no, 1);
    else if (up("autosave_disable_check")) LIGHT(yes_no, 0);
    else if (up("nameprof_screen")) g.letters = 0;
    if (g.count > 1 && trouble(5) && !up("win_game_screen")) g.lit = any(g.count);
}
static void end_complete(void) { go(g.cash ? (g.cash = 0, "cashaward_screen") : g.guitars ? "unlock_guitar_screen" : "complete_screen"); }
static void down(uint32_t b) { // a button goes down
    const char* lit = g.count ? g.items[g.lit] : "";
    if (trouble(20)) return; // not heard
    if (g.surprise) {
        if (strcmp(g.at, g.back) && g.surprise < 5) { // green; start; the other item and green; blue
            if (b == (uint32_t)(const int[]){0, GREEN, START, GREEN, BLUE}[g.surprise] && (g.surprise != 3 || g.lit == 0)) { char to[NAME * 2]; strcpy(to, g.back); go(to); g.surprise = 0; }
        }
        if (g.surprise && b & (UP | DOWN)) g.lit ^= 1;
        return; // 5: only a road leads out
    }
    if (b & (UP | DOWN) && g.count) { g.lit = (g.lit + (b == DOWN ? 1 : g.count - 1)) % g.count; return; }
    if (up("game_screen")) { if (b == START) go("pause_screen"); if (b == SELECT) ++g.star_pressed, ++g.stars; return; }
    if (up("nameprof_screen")) { if (b == GREEN) ++g.letters; if (b == START) { if (g.letters) autosave_go("sel_difficulty_screen"); else { strcpy(g.back, "nameprof_screen"); go("error_no_profile_screen"); } } return; }
    if (up("pause_screen") && b == START) { go("game_screen"); return; }
    if (b == RED) { if (up("career_screen")) go("sel_difficulty_screen"); if (up("sel_song_screen")) go("sel_venue_screen"); if (up("sel_venue_screen")) go("career_screen"); return; }
    if (b != GREEN) return;
    if (up("main_screen")) go(!strcmp(lit, "main_career.btn") ? passed(0) || g.open ? "chooseprof_screen" : "nameprof_screen" : "options_screen");
    else if (up("options_screen")) go("main_screen");
    else if (up("chooseprof_screen")) go("sel_difficulty_screen");
    else if (up("error_no_profile_screen")) go("nameprof_screen");
    else if (up("sel_difficulty_screen")) { g.difficulty = g.lit; go(passed(0) || g.open ? "career_screen" : "sel_character_new_screen"); }
    else if (up("sel_character_new_screen")) { if (any(2)) go("sel_guitar_new_screen"); } // the outfit first, perhaps
    else if (up("sel_guitar_new_screen")) { if (any(2)) go("tour_start_screen"); }
    else if (up("tour_start_screen")) autosave_go("career_screen");
    else if (up("career_screen")) { if (g.lit == 0) autosave_go("sel_venue_screen"); else go(g.lit == 1 ? "sel_character_edit_screen" : g.lit == 2 ? "sel_guitar_edit_screen" : "store_screen"); }
    else if (up("sel_character_edit_screen") || up("sel_guitar_edit_screen")) go("career_screen");
    else if (up("sel_venue_screen")) go("sel_song_screen");
    else if (up("sel_song_screen")) go("loading_screen");
    else if (up("endgame_encore_screen")) {
        if (!strncmp(lit, "no", 2)) go("endgame_screen");
        else if (g.hall == 7 && g.bird < 3) { static const char* one[1]; one[0] = bird_items[g.bird++]; light(one, 1, 0); }
        else { g.one = 4; go("endgame_encore_unload_screen"); }
    }
    else if (up("win_game_screen")) { if (g.ms - g.came > 6000) go("endgame_screen"); }
    else if (up("endgame_screen")) { if (g.lit) go("endgame_stats_screen"); else if (g.new_hall || !any(3)) go("status_screen"); else end_complete(); }
    else if (up("endgame_stats_screen")) end_complete();
    else if (up("status_screen")) { if (g.new_hall) { g.new_hall = 0; go("unlock_venue_screen"); } else end_complete(); }
    else if (up("cashaward_screen")) end_complete();
    else if (up("unlock_guitar_screen")) { if (--g.guitars <= 0) meta_go("career_screen"); }
    else if (up("complete_screen")) {
        if (g.lit == 0) { meta_go(g.continue_career ? "career_screen" : "sel_song_screen"); g.continue_career = 0; }
        else if (g.lit == 1) go("game_screen"); else meta_go("main_screen");
    }
    else if (up("lose_screen")) { if (g.lit == 0) go("game_screen"); else if (g.lit == 3) meta_go("main_screen"); else meta_go("sel_song_screen"); }
    else if (up("pause_screen")) { if (g.lit == 0) go("game_screen"); else if (g.lit == 1) { g.song_ends = 0; go("game_screen"); } else if (g.lit == 4) { g.song_ends = 0; meta_go("sel_song_screen"); } }
    else if (up("save_nocard") || up("bootup_nocard")) { if (g.lit == 0) { char to[NAME * 2]; strcpy(to, g.back); go(to); } else go(g.at); }
    else go("main_screen"); // the store and whatever else
}
int robot_ask(const char* line, char* answer, int size) {
    char word[NAME];
    int n;
    #define SAYS(text) (!strcmp(line, text))
    snprintf(answer, size, "0");
    if (trouble(3)) return 0;
    if (SAYS(no_saving)) g.autosave = 0;
    else if (SAYS(play_itself)) g.autoplay = 1;
    else if (SAYS("{gamecfg get_song}")) snprintf(answer, size, "%s", songs[g.hall][g.one]);
    else if (SAYS("{game get_venue}")) snprintf(answer, size, "%s", halls[g.hall]);
    else if (SAYS("{game get_difficulty 0}")) snprintf(answer, size, "%d", g.difficulty);
    else if (strstr(line, "player_matcher1 auto_play")) snprintf(answer, size, "%d", g.autoplay_second);
    else if (strstr(line, "player_matcher1 set_auto_play TRUE")) g.autoplay_second = 1;
    else if (SAYS("{game set_song freebird}")) { g.hall = 7; g.one = 4; }
    else if (strstr(line, "player_matcher0 auto_play")) snprintf(answer, size, "%d", g.autoplay_now);
    else if (strstr(line, "set_auto_play TRUE")) g.autoplay_now = 1;
    else if (sscanf(line, "{campaign cheat_beat_song %31s 1}", word) == 1) { for (n = 0; n < 40; ++n) if (!strcmp(word, songs[n / 5][n % 5])) counts(n / 5, n % 5); }
    else if (!strncmp(line, "{ui goto_screen ", 16) || !strncmp(line, "{meta_loading_goto ", 19)) {
        sscanf(strchr(line + 4, ' ') + 1, "%31[a-z_]", word);
        g.surprise = 0; g.song_ends = 0; g.stuck = 0;
        if (line[1] == 'u') go(word); else meta_go(word);
    }
    return 1;
}

int main(int argc, char** argv) {
    const int careers = argc > 1 ? atoi(argv[1]) : 1000, first = argc > 2 ? atoi(argv[2]) : 1, how = argc > 5 && *argv[5] == 'r' ? ROBOT_REHEARSES : argc > 5 && *argv[5] == 'h' ? ROBOT_HURRIES : argc > 5 && *argv[5] == 'd' ? ROBOT_DUETS : ROBOT_PLAYS;
    way = argc > 5 ? *argv[5] : 0;
    const float level = argc > 3 ? atof(argv[3]) : 1;
    int bad = 0, surprises = 0, pushes = 0, worst = 0, total = 0;
    for (int c = 0; c < careers; ++c) {
        memset(&g, 0, sizeof g); memset(&bot, 0, sizeof bot);
        seed = (first + c) * 2654435761u | 1;
        g.trouble = level; g.talk = argc > 4 && atoi(argv[4]); g.autosave = 1; g.ms = 1000;
        strcpy(g.at, "bootup_nocard"); strcpy(g.back, "autosave_disable_check"); LIGHT(yes_no, 1); g.came = g.ms;
        uint32_t was = 0;
        while (!g.left && g.ms < 6 * 60 * MINUTE) {
            // Long stretches of a song without anything happening go by in bigger steps.
            g.ms += up("game_screen") && !g.arrives && g.song_ends > g.ms + 5000 && !g.stuck && g.ms - g.came > 110000 && !g.talk ? 100 : 16;
            if (g.wait && g.ms > g.wait) { g.wait = 0; g.arrives = g.ms; }
            if (g.arrives && g.ms >= g.arrives && !g.wait) {
                g.arrives = 0;
                strcpy(g.at, g.to);
                g.came = g.ms;
                enter();
            }
            if (up("game_screen") && !g.arrives) {
                if (g.stuck && g.song > 30000) g.song_ends += 16; else g.song += 16;
                if (g.ms >= g.song_ends && g.song_ends) go(trouble(5) ? "lose_screen" : "post_show_screen");
            }
            snprintf(g.item, sizeof g.item, "%s", g.count ? g.items[g.lit] : "");
            struct Sight see = {.screen = g.at, .button = g.item[0] ? g.item : 0, .moving = g.arrives && !g.wait, .ms = g.ms, .song = g.song, .stars = g.stars};
            const uint32_t held = robot(&see, how == ROBOT_DUETS ? how + c % 4 : how);
            if (held & ~was && !g.arrives) down(held & ~was);
            was = held;
        }
        int songs_passed = 0;
        for (int h = 0; h < 8; ++h) songs_passed += passed(h);
        const int minutes = g.ms / MINUTE, good = g.left && !g.unplayed && (!g.no_stars || how == ROBOT_HURRIES) && (how == ROBOT_REHEARSES ? bot.songs >= 2 : how == ROBOT_DUETS ? bot.songs == 1 && !strcmp(bot.done[0], "freebird") : g.won && songs_passed == 40);
        if (!good) { ++bad; if (bad <= 5) printf("BAD: career %d: %s, %d passed, %d played, %d not by itself, %d without star power, on %s, %d minutes\n", first + c, g.left ? "left" : "never left", songs_passed, g.played, g.unplayed, g.no_stars, g.at, minutes); }
        surprises += bot.no_way; pushes += bot.pushed; total += minutes;
        if (minutes > worst) worst = minutes;
    }
    printf("%d careers, %d bad; surprises %d, songs passed by hand %d; %d minutes each, longest %d\n", careers, bad, surprises, pushes, total / careers, worst);
    return bad != 0;
}
