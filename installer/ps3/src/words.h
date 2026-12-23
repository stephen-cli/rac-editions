/*
 * What the builder says, as the desktop builder says it (rac-editions-web apps/builder/src/editions/copy.ts and
 * stores/session.ts): the installer's errors in the player's words, the regions, and the Executive Edition's
 * features and settings. The installer says which features exist; what they are called is the builder's to say.
 */
#ifndef RAC_PS3_WORDS_H
#define RAC_PS3_WORDS_H

#include <stddef.h>

/* A feature the player may leave out, by the installer's switch for it. */
typedef struct {
    const char *switch_id;
    const char *name;
    const char *detail;         /* the line under the settings while its row is chosen */
} Feature;

/* A game on the first screen: its disc key (the logo's file is KEY.png) and its name. */
typedef struct {
    const char *key;
    const char *name;
} Game;

typedef struct {
    const char *id;
    const char *label;
    const char *text;
} Economy;

/* The installer's error CODE in words; NULL or an unknown code is "Something went wrong". */
const char *error_words(const char *code);

/* A region as players say it: "PAL (European)", "US". */
const char *region_name(const char *region);

/* The games, in the first screen's order; the builder makes editions of those its payload has one for. */
extern const Game GAMES[];
extern const size_t GAME_COUNT;

/* The feature for switch ID, or NULL. */
const Feature *feature_for_switch(const char *id);

/* Challenge Mode's economy ID ("skill", "classic"), or NULL. */
const Economy *economy_named(const char *id);

/* What disc KEY is for: "Required" */
const char *disc_purpose(const char *key);

/* The note under Edition settings' title. */
extern const char *const DESIGNED_NOTE;

#endif
