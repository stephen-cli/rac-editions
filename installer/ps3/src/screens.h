/*
 * The builder's screens: the game, the edition (the console it is for, with the edition settings over it on Square),
 * the discs (where the build starts), the build, and the image ready; and a newer builder's download (update.h).
 * Each draws itself and takes the controller's presses.
 */
#ifndef RAC_PS3_SCREENS_H
#define RAC_PS3_SCREENS_H

#include <stdbool.h>

#include "session.h"
#include "ui.h"

#define MAX_GAMES 3

typedef enum { SCREEN_GAMES, SCREEN_EDITION, SCREEN_DISCS, SCREEN_BUILD, SCREEN_DONE, SCREEN_UPDATE } ScreenId;

typedef struct {
    ScreenId screen;
    int game;                   /* the game the controller is on (words.h's GAMES) */
    bool settings_open;         /* Edition settings, over the edition screen */
    int setting;                /* the row the controller is on in them */
    bool build_pending;         /* Build was pressed: the plan, which checks the space, comes first */
    bool build_warning;         /* the plan said the build cannot start: plan_problem says why */
    unsigned cancel_asked;      /* when Circle was first pressed to cancel the build (SDL_GetTicks), or 0 */
    unsigned frame;
    bool quit;                  /* the player chose to leave */
    Picture logos[MAX_GAMES], grey_logos[MAX_GAMES], disc_labels[MAX_GAMES], discs[MAX_GAMES];
} Screens;

/* The screens, with the games' logos and disc pictures from ART_FOLDER (a missing one is left out); after ui_open. */
void screens_open(Screens *screens, const char *art_folder);

/* One frame: PRESSED holds the buttons pressed since the last frame (PAD_*). */
void screens_frame(Screens *screens, Session *session, unsigned pressed);

/* One frame while the builder closes: what it is waiting for (session_stop). */
void screens_closing(Screens *screens, const Session *session);

/* The state for the preview's scripts: "starting", "games", "edition", "edition:settings", "discs:checking",
   "discs:ready", "discs:starting", "discs:warning", "build:running", "build:done", "build:failed", "update:downloading", "update:downloaded", "update:failed",
   "update:stopped", "problem". */
const char *screens_state(const Screens *screens, const Session *session);

#endif
