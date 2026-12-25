// The robot player: plays the whole career by itself for a long test. Only in builds made with ROBOT defined.
// robot.c decides; remote.c shows it the game and presses what it asks for; robot_check.c is a pretend game that tries it out.
#pragma once
#include <stdint.h>
struct Sight {
    const char *screen, *button; // the names of the screen that is up and of the item lit on it; 0: none
    int moving;                  // the game is on its way from one screen to another
    uint32_t ms;                 // since the start
    float song;                  // where the song is, in ms
    uint32_t stars;              // how often star power has gone on
};
enum { ROBOT_REHEARSES = 1, ROBOT_PLAYS = 2, ROBOT_HURRIES = 3, ROBOT_DUETS = 4 }; // two songs; all of them; the beginning of all of them; Free Bird for two (and 1: in 16:9, 2: in 480i, 3: both)
uint32_t robot(const struct Sight* see, int how); // the buttons to hold down now
// Provided for it:
int robot_ask(const char* line, char* answer, int size); // the game's own script; 0: the game did not understand
void robot_note(int save);                               // write down how much memory is free; save: make sure the log is on the disk
int robot_songs(void);                                   // how many the career has
void robot_leave(void);                                  // the end: give the console back
void say(const char* format, ...);
