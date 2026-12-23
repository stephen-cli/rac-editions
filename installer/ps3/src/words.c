#include "words.h"

#include <string.h>

const char *error_words(const char *code)
{
    static const struct {
        const char *code;
        const char *words;
    } WORDS[] = {
        {"unknown_disc", "This isn't a disc this edition uses."},
        {"wrong_version", "This is a different version of the game."},
        {"image_incomplete", "The disc image is incomplete (it ends early). Make the image again from the disc."},
        {"missing_disc", "The edition needs its base disc."},
        {"no_space", "There isn't enough free space on the hard drive for the new image."},
        {"not_writable", "The builder can't write the new image in PS2ISO."},
        {"cancelled", "The build was cancelled."},
    };
    for (size_t i = 0; code != NULL && i < sizeof WORDS / sizeof WORDS[0]; i++) {
        if (strcmp(WORDS[i].code, code) == 0) {
            return WORDS[i].words;
        }
    }
    return "Something went wrong in the installer.";
}

const char *region_name(const char *region)
{
    if (region == NULL) {
        return "";
    }
    if (strcmp(region, "PAL") == 0) {
        return "PAL (European)";
    }
    if (strcmp(region, "USA") == 0 || strcmp(region, "NTSC") == 0) {
        return "US";
    }
    if (strcmp(region, "JPN") == 0) {
        return "Japanese";
    }
    return region;
}

const Game GAMES[] = {
    {"rac1", "Ratchet & Clank"},
    {"rac2", "Ratchet & Clank: Going Commando"},
    {"rac3", "Ratchet & Clank: Up Your Arsenal"},
};
const size_t GAME_COUNT = sizeof GAMES / sizeof GAMES[0];

const Feature *feature_for_switch(const char *id)
{
    static const Feature FEATURES[] = {
        {"charge_boots", "Charge Boots", "Going Commando's equippable gadget, unlocked by a cheat in Challenge Mode."},
        {"strafing", "Strafing",
         "Ratchet moves facing the camera while strafing, for easier aim with ranged weapons. Off by default: turn it "
         "on in the game's settings."},
        {"quick_select_pages", "Quick Select pages", "Three Quick Select rings. Off keeps retail's single ring."},
    };
    for (size_t i = 0; id != NULL && i < sizeof FEATURES / sizeof FEATURES[0]; i++) {
        if (strcmp(FEATURES[i].switch_id, id) == 0) {
            return &FEATURES[i];
        }
    }
    return NULL;
}

const Economy *economy_named(const char *id)
{
    static const Economy ECONOMIES[] = {
        {"skill", "Skill", "A bolt multiplier that rises with enemies killed and resets when you're hit."},
        {"classic", "Classic", "All bolt drops are doubled."},
    };
    for (size_t i = 0; id != NULL && i < sizeof ECONOMIES / sizeof ECONOMIES[0]; i++) {
        if (strcmp(ECONOMIES[i].id, id) == 0) {
            return &ECONOMIES[i];
        }
    }
    return NULL;
}

const char *disc_purpose(const char *key)
{
    if (key != NULL && strcmp(key, "rac1") == 0) {
        return "Required";
    }
    if (key != NULL && strcmp(key, "rac2") == 0) {
        return "Optional: adds the Charge Boots and strafing";
    }
    return "";
}

const char *const DESIGNED_NOTE = "Designed to be played as it comes. Change these only for a different game.";
