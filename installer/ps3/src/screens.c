#include "screens.h"

#include <stdio.h>
#include <string.h>

#include "files.h"
#include "ui.h"
#include "update.h"
#include "words.h"

#define MARGIN 72
#define CONTENT_W (SCREEN_W - 2 * MARGIN)
#define FOOTER_Y 652
/* how long a first Circle stays ready to cancel the build: 3 seconds, by the clock, as frames come at any rate */
#define CANCEL_WINDOW 3000
/* a disc's size on the screens, and the logo on its label */
#define DISC_R 78
#define CARD_LOGO_W 300
#define CARD_LOGO_H 180

static const char *const STEP_NAMES[] = {"Game", "Edition", "Discs", "Build"};
static const Colour CLEAR = {0, 0, 0, 0};
static const Colour WHITE = {255, 255, 255, 255};

void screens_open(Screens *screens, const char *art_folder)
{
    memset(screens, 0, sizeof *screens);
    for (size_t i = 0; i < GAME_COUNT && i < MAX_GAMES; i++) {
        /* each game's logo: large for its card, in grey for one not yet made; small for a drawn disc's label */
        char path[600];
        snprintf(path, sizeof path, "%s/%s-logo.png", art_folder, GAMES[i].key);
        ui_picture_load(&screens->logos[i], path, CARD_LOGO_W, CARD_LOGO_H, false);
        ui_picture_load(&screens->grey_logos[i], path, CARD_LOGO_W, CARD_LOGO_H, true);
        ui_picture_load(&screens->disc_labels[i], path, DISC_R * 13 / 10, DISC_R * 6 / 10, false);
        /* its PS2 disc, the label side as printed, for the games that have one */
        snprintf(path, sizeof path, "%s/%s-disc.png", art_folder, GAMES[i].key);
        FileInfo info;
        if (file_info(path, &info)) {
            ui_picture_load(&screens->discs[i], path, 2 * DISC_R, 2 * DISC_R, false);
        }
    }
}

static int accept_glyph(void)
{
    return platform_accept_is_cross() ? GLYPH_CROSS : GLYPH_CIRCLE;
}

static int back_glyph(void)
{
    return platform_accept_is_cross() ? GLYPH_CIRCLE : GLYPH_CROSS;
}

/* The bar across the top: the builder's name, its version at the right, and the steps, the current one gold. A
   release's version is its tag ("v0.2.0"); between releases it is a commit, shortened. */
static void header(const Session *session, int step)
{
    ui_text(FONT_LABEL, MARGIN, 34, COLOUR_HOLO, "EDITIONS BUILDER");
    /* the builder's release (the payload it carries says which) at the right, on its own: it is not the edition's */
    if (session->version[0] != 0) {
        char version[64];
        bool commit = strlen(session->version) == 40 && strspn(session->version, "0123456789abcdef") == 40;
        snprintf(version, sizeof version, "%.*s", commit ? 7 : 40, session->version);
        ui_text(FONT_SMALL, SCREEN_W - MARGIN - ui_text_width(FONT_SMALL, version), 32, COLOUR_INK_FAINT, version);
    }
    int x = MARGIN;
    for (int i = 0; i < 4; i++) {
        char label[32];
        snprintf(label, sizeof label, "%d  %s", i + 1, STEP_NAMES[i]);
        Colour colour = i == step ? COLOUR_BOLT : i < step ? COLOUR_INK_DIM : COLOUR_INK_FAINT;
        x += ui_text(FONT_LABEL, x, 66, colour, label) + 40;
    }
    ui_panel(MARGIN, 96, CONTENT_W, 1, 0, COLOUR_EDGE_SOFT, CLEAR);
}

static void title(const char *text, Colour colour)
{
    ui_text(FONT_TITLE, MARGIN, 112, colour, text);
}

/* The prompts along the bottom, right to left from the right margin: GLYPHS[i] with LABELS[i]. */
static void footer(const int *glyphs, const char *const *labels, int count)
{
    int x = SCREEN_W - MARGIN;
    for (int i = count - 1; i >= 0; i--) {
        int width = 30 + 10 + ui_text_width(FONT_BODY, labels[i]);
        x -= width;
        ui_prompt(x, FOOTER_Y, glyphs[i], labels[i]);
        x -= 36;
    }
}

/* TEXT centred on X. */
static void centred(int font, int x, int y, Colour colour, const char *text)
{
    ui_text(font, x - ui_text_width(font, text) / 2, y, colour, text);
}

/* A card: the one the controller is on lit, one that cannot be chosen faded. */
static void card(int x, int y, int w, int h, bool on, bool available)
{
    if (on) {
        ui_panel(x, y, w, h, 16, COLOUR_HOLO_GLASS, COLOUR_HOLO);
        ui_panel(x + 16, y + h - 4, w - 32, 4, 0, COLOUR_BOLT, CLEAR);
    } else {
        ui_panel(x, y, w, h, 16, available ? COLOUR_PLATE : COLOUR_RAIL, available ? COLOUR_EDGE : COLOUR_EDGE_SOFT);
    }
}

/* The game whose disc the payload's edition is built from: the only one with an edition yet. */
static bool game_available(const Session *session, size_t game)
{
    return session->have_edition && session->disc_count > 0 && strcmp(GAMES[game].key, session->discs[0].key) == 0;
}

/* The game with disc KEY, or -1. */
static int game_of(const char *key)
{
    for (size_t i = 0; i < GAME_COUNT && i < MAX_GAMES; i++) {
        if (strcmp(GAMES[i].key, key) == 0) {
            return (int)i;
        }
    }
    return -1;
}

/* Disc KEY's PS2 disc, centred on X, Y and faded by ALPHA: its picture, or one drawn with the logo on its label. */
static void ps2_disc(const Screens *screens, const char *key, int x, int y, float alpha)
{
    int game = game_of(key);
    const Picture *picture = game >= 0 ? &screens->discs[game] : NULL;
    if (picture != NULL && picture->loaded) {
        ui_picture(picture, x - picture->w / 2, y - picture->h / 2,
                   (Colour){255, 255, 255, (Uint8)(alpha * 255 + 0.5f)});
    } else {
        ui_disc(x, y, DISC_R, DISC_PS2, game >= 0 ? &screens->disc_labels[game] : NULL, alpha);
    }
}

/* ---- Game ---- */

static void games_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 0);
    title("Choose a game", COLOUR_INK);

    /* the controller stays on a game that has an edition; there is one so far */
    if (!game_available(session, (size_t)screens->game)) {
        for (size_t i = 0; i < GAME_COUNT; i++) {
            if (game_available(session, i)) {
                screens->game = (int)i;
                break;
            }
        }
    }
    int count = (int)(GAME_COUNT < MAX_GAMES ? GAME_COUNT : MAX_GAMES);
    int gap = 24, w = (CONTENT_W - gap * (count - 1)) / count, h = 330, y = 196;
    for (int i = 0; i < count; i++) {
        int x = MARGIN + i * (w + gap);
        bool available = game_available(session, (size_t)i);
        card(x, y, w, h, available && i == screens->game, available);
        const Picture *logo = available ? &screens->logos[i] : &screens->grey_logos[i];
        ui_picture(logo, x + (w - logo->w) / 2, y + 34 + (CARD_LOGO_H - logo->h) / 2,
                   available ? WHITE : (Colour){255, 255, 255, 120});
        const char *tag = available ? "EXECUTIVE EDITION" : "COMING LATER";
        int tag_w = ui_text_width(FONT_LABEL, tag) + 20;
        ui_tag(x + (w - tag_w) / 2, y + 258, available ? COLOUR_BOLT : COLOUR_INK_FAINT, tag);
    }

    /* a newer builder, once the update check has found one: Triangle downloads it */
    Update update;
    update_get(&update);
    char get[64];
    snprintf(get, sizeof get, "%s %s",
             update.state == UPDATE_DOWNLOADING ? "Downloading" : update.state == UPDATE_DOWNLOADED ? "Install" : "Get",
             update.latest);
    bool chosen = game_available(session, (size_t)screens->game);
    const int glyphs[] = {GLYPH_TRIANGLE, back_glyph(), accept_glyph()};
    const char *const labels[] = {get, "Quit", "Choose"};
    bool newer = update.state != UPDATE_NONE;
    int first = newer ? 0 : 1;
    footer(glyphs + first, labels + first, (chosen ? 3 : 2) - first);

    int step = pressed & PAD_LEFT ? -1 : pressed & PAD_RIGHT ? 1 : 0;
    for (int at = screens->game + step; step != 0 && at >= 0 && at < count; at += step) {
        if (game_available(session, (size_t)at)) {
            screens->game = at;
            break;
        }
    }
    if (pressed & PAD_ACCEPT && chosen) {
        screens->screen = SCREEN_EDITION;
    } else if (pressed & PAD_BACK) {
        screens->quit = true;
    } else if (pressed & PAD_TRIANGLE && newer) {
        update_download();
        screens->screen = SCREEN_UPDATE;
    }
}

/* ---- Edition: the console it is for, and which edition ---- */

/* A choice on a platform's card: lit when chosen, faint when it cannot be; returns its width. */
static int pill(int x, int y, const char *text, bool chosen, bool available)
{
    int w = ui_text_width(FONT_BODY_BOLD, text) + 36;
    ui_panel(x, y, w, 42, 8, chosen ? COLOUR_BOLT : CLEAR, chosen ? COLOUR_BOLT : available ? COLOUR_EDGE : COLOUR_EDGE_SOFT);
    ui_text(FONT_BODY_BOLD, x + 18, y + 8, chosen ? COLOUR_BOLT_INK : available ? COLOUR_INK : COLOUR_INK_FAINT, text);
    return w;
}

/* Whether the settings differ from the edition's own. */
static bool settings_changed(const Session *session)
{
    for (int i = 0; i < session->switch_count; i++) {
        if (!session->switches[i].on) {
            return true;
        }
    }
    return session->economy != 0;
}

/* A platform's card: its disc with the game's logo, its name and its editions. The PS3's are to come. */
static void platform_card(const Screens *screens, const Session *session, int x, int y, int w, int h, bool ps3)
{
    card(x, y, w, h, !ps3, !ps3);
    if (ps3) {
        ui_disc(x + w / 2, y + 28 + DISC_R, DISC_R, DISC_PS3, &screens->disc_labels[screens->game], 0.45f);
    } else {
        ps2_disc(screens, GAMES[screens->game].key, x + w / 2, y + 28 + DISC_R, 1.0f);
    }
    centred(FONT_HEADING, x + w / 2, y + 206, ps3 ? COLOUR_INK_FAINT : COLOUR_INK, ps3 ? "PlayStation 3" : "PlayStation 2");
    if (ps3) {
        int a = ui_text_width(FONT_BODY_BOLD, "Executive Edition") + 36, b = ui_text_width(FONT_BODY_BOLD, "Retail") + 36;
        int px = x + (w - a - 12 - b) / 2;
        px += pill(px, y + 252, "Executive Edition", false, false) + 12;
        pill(px, y + 252, "Retail", false, false);
        int tag_w = ui_text_width(FONT_LABEL, "COMING SOON") + 20;
        ui_tag(x + w - 20 - tag_w, y + 18, COLOUR_INK_FAINT, "COMING SOON");
    } else {
        int a = ui_text_width(FONT_BODY_BOLD, "Executive Edition") + 36;
        pill(x + (w - a) / 2, y + 252, "Executive Edition", true, true);
        if (settings_changed(session)) {
            int tag_w = ui_text_width(FONT_LABEL, "CUSTOM SETTINGS") + 20;
            ui_tag(x + w - 20 - tag_w, y + 18, COLOUR_BOLT, "CUSTOM SETTINGS");
        }
    }
}

/* Edition settings, over the edition screen: Challenge Mode's economy (when there is a choice), then each feature
   the player may leave out. The chosen row's line is under them. */
static int settings_rows(const Session *session)
{
    return (session->economy_count > 1 ? 1 : 0) + session->switch_count;
}

/* Whether switch I can be changed: the disc it needs is there, or the discs are still being looked for. */
static bool switch_open(const Session *session, int i)
{
    return session_switch_available(session, i) || !session_discs_settled(session);
}

static void settings_modal(Screens *screens, Session *session, unsigned pressed)
{
    int rows = settings_rows(session);
    if (screens->setting >= rows) {
        screens->setting = rows > 0 ? rows - 1 : 0;
    }
    /* the rows, then a line, then two lines' room for the chosen row's words */
    ui_panel(0, 0, SCREEN_W, SCREEN_H, 0, (Colour){7, 11, 19, 215}, CLEAR);
    int w = 780, h = 116 + rows * 54 + 112, x = (SCREEN_W - w) / 2, y = 112;
    ui_panel(x, y, w, h, 18, (Colour){20, 28, 42, 250}, COLOUR_HOLO_LINE);
    ui_text(FONT_HEADING, x + 32, y + 26, COLOUR_INK, "Executive Edition settings");
    ui_text(FONT_SMALL, x + 32, y + 66, COLOUR_INK_FAINT, DESIGNED_NOTE);

    int row_y = y + 116, row = 0;
    const char *detail = "";
    int value_x = x + w - 32;
    if (session->economy_count > 1) {
        bool on_row = screens->setting == row;
        if (on_row) {
            ui_panel(x + 16, row_y - 8, w - 32, 48, 8, COLOUR_HOLO_GLASS, COLOUR_HOLO_LINE);
        }
        ui_text(FONT_BODY_BOLD, x + 32, row_y, COLOUR_INK, "Challenge Mode bolts");
        const Economy *economy = economy_named(session->economies[session->economy]);
        char value[64];
        snprintf(value, sizeof value, "\xE2\x80\xB9  %s  \xE2\x80\xBA",
                 economy != NULL ? economy->label : session->economies[session->economy]);
        ui_text(FONT_BODY_BOLD, value_x - ui_text_width(FONT_BODY_BOLD, value), row_y, on_row ? COLOUR_HOLO : COLOUR_INK,
                value);
        if (on_row && economy != NULL) {
            detail = economy->text;
        }
        row_y += 54;
        row++;
    }
    for (int i = 0; i < session->switch_count; i++, row++) {
        const Switch *entry = &session->switches[i];
        const Feature *feature = feature_for_switch(entry->id);
        bool open = switch_open(session, i);
        bool on_row = screens->setting == row;
        if (on_row) {
            ui_panel(x + 16, row_y - 8, w - 32, 48, 8, COLOUR_HOLO_GLASS, COLOUR_HOLO_LINE);
            detail = feature != NULL ? feature->detail : "";
        }
        ui_text(FONT_BODY_BOLD, x + 32, row_y, open ? COLOUR_INK : COLOUR_INK_FAINT, feature != NULL ? feature->name : entry->id);
        const char *state = !open ? "Needs Going Commando (USA)" : entry->on ? "On" : "Off";
        Colour colour = !open ? COLOUR_INK_FAINT : entry->on ? COLOUR_CLANK : COLOUR_HAZARD;
        ui_text(FONT_BODY_BOLD, value_x - ui_text_width(FONT_BODY_BOLD, state), row_y, colour, state);
        row_y += 54;
    }
    ui_panel(x + 32, row_y + 2, w - 64, 1, 0, COLOUR_EDGE_SOFT, CLEAR);
    ui_wrap(FONT_SMALL, x + 32, row_y + 18, w - 64, COLOUR_INK_DIM, detail);

    const int glyphs[] = {back_glyph(), accept_glyph()};
    const char *const labels[] = {"Close", "Change"};
    footer(glyphs, labels, 2);

    if (pressed & PAD_UP && screens->setting > 0) {
        screens->setting--;
    } else if (pressed & PAD_DOWN && screens->setting < rows - 1) {
        screens->setting++;
    } else if (pressed & (PAD_BACK | PAD_SQUARE)) {
        screens->settings_open = false;
    } else if (pressed & (PAD_ACCEPT | PAD_LEFT | PAD_RIGHT) && rows > 0) {
        int at = screens->setting;
        if (session->economy_count > 1 && at == 0) {
            int step = pressed & PAD_LEFT ? session->economy_count - 1 : 1;
            session->economy = (session->economy + step) % session->economy_count;
        } else {
            int i = at - (session->economy_count > 1 ? 1 : 0);
            if (switch_open(session, i)) {
                session->switches[i].on = !session->switches[i].on;
            }
        }
    }
}

static void edition_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 1);
    title(GAMES[screens->game].name, COLOUR_INK);
    int gap = 24, w = (CONTENT_W - gap) / 2, h = 330, y = 196;
    platform_card(screens, session, MARGIN, y, w, h, true);
    platform_card(screens, session, MARGIN + w + gap, y, w, h, false);

    if (screens->settings_open) {
        settings_modal(screens, session, pressed);
        return;
    }
    const int glyphs[] = {GLYPH_SQUARE, back_glyph(), accept_glyph()};
    const char *const labels[] = {"Edition settings", "Back", "Next: discs"};
    footer(glyphs, labels, 3);
    if (pressed & PAD_ACCEPT) {
        screens->screen = SCREEN_DISCS;
    } else if (pressed & PAD_BACK) {
        screens->screen = SCREEN_GAMES;
    } else if (pressed & PAD_SQUARE) {
        screens->settings_open = true;
        screens->setting = 0;
    }
}

/* ---- Discs ---- */

static void disc_slot(const Screens *screens, const Session *session, int d, int x, int y, int w, int h)
{
    const EditionDisc *disc = &session->discs[d];
    bool found = disc->image >= 0;
    bool settled = session_discs_settled(session);
    Colour edge = found ? COLOUR_CLANK : disc->required ? COLOUR_EDGE : COLOUR_EDGE_SOFT;
    ui_panel(x, y, w, h, 14, COLOUR_PLATE, edge);
    ps2_disc(screens, disc->key, x + 24 + DISC_R, y + h / 2, found ? 1.0f : 0.4f);
    int tx = x + 24 + 2 * DISC_R + 28, tw = x + w - 24 - tx;
    char label[96];
    session_disc_label(session, d, label, sizeof label);
    int ty = y + 24;
    ty += ui_wrap(FONT_HEADING, tx, ty, tw, COLOUR_INK, label);
    ty += ui_wrap(FONT_SMALL, tx, ty + 2, tw, COLOUR_INK_DIM, disc_purpose(disc->key));
    int line_y = ty + 12;
    if (found) {
        ui_text(FONT_BODY_BOLD, tx, line_y, COLOUR_CLANK, "Found");
        ui_wrap(FONT_SMALL, tx, line_y + 28, tw, COLOUR_INK, session->images[disc->image].name);
    } else if (!settled) {
        ui_text(FONT_BODY, tx, line_y, COLOUR_INK_DIM, "Looking...");
    } else if (disc->required) {
        ui_wrap(FONT_BODY, tx, line_y, tw, COLOUR_HAZARD, "Not found. Copy its disc image into PS2ISO.");
    } else {
        ui_wrap(FONT_BODY, tx, line_y, tw, COLOUR_INK_FAINT, "Not found. The edition is built without it.");
    }
}

/* Before a build: a warning, over the discs, that it cannot start (the drive has too little space). */
static void build_warning(Screens *screens, Session *session, unsigned pressed)
{
    ui_panel(0, 0, SCREEN_W, SCREEN_H, 0, (Colour){7, 11, 19, 215}, CLEAR);
    int w = 720, h = 230, x = (SCREEN_W - w) / 2, y = 200;
    ui_panel(x, y, w, h, 18, (Colour){20, 28, 42, 250}, COLOUR_HAZARD);
    ui_text(FONT_HEADING, x + 32, y + 26, COLOUR_HAZARD, "The build can't start");
    ui_wrap(FONT_BODY, x + 32, y + 76, w - 64, COLOUR_INK, session->plan_problem);
    const int glyphs[] = {accept_glyph()};
    const char *const labels[] = {"OK"};
    footer(glyphs, labels, 1);
    if (pressed & (PAD_ACCEPT | PAD_BACK)) {
        screens->build_warning = false;
    }
}

static void discs_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 2);
    title("Your discs", COLOUR_INK);
    char where[600];
    snprintf(where, sizeof where, "The disc images in %s.", session->places.discs);
    ui_text(FONT_BODY, MARGIN, 172, COLOUR_INK_DIM, where);

    /* the discs the settings want: an optional disc whose features are all off is left out */
    int wanted[2], shown = 0;
    for (int d = 0; d < session->disc_count && d < 2; d++) {
        if (session_disc_wanted(session, d)) {
            wanted[shown++] = d;
        }
    }
    int slot_w = shown > 1 ? (CONTENT_W - 24) / 2 : CONTENT_W;
    for (int i = 0; i < shown; i++) {
        disc_slot(screens, session, wanted[i], MARGIN + i * (slot_w + 24), 220, slot_w, 210);
    }

    /* what else is there: the image being checked, images refused and why, and how many others */
    int y = 454;
    int others = 0;
    for (int i = 0; i < session->image_count && y < 600; i++) {
        const Image *image = &session->images[i];
        if (image->state == IMAGE_CHECKING) {
            ui_text(FONT_BODY, MARGIN, y, COLOUR_INK, image->name);
            ui_bar(MARGIN, y + 32, CONTENT_W, 10, image->progress, COLOUR_HOLO);
            char percent[32];
            snprintf(percent, sizeof percent, "Checking %d%%", (int)(image->progress * 100));
            ui_text(FONT_SMALL, SCREEN_W - MARGIN - ui_text_width(FONT_SMALL, percent), y, COLOUR_HOLO, percent);
            y += 58;
        } else if (image->state == IMAGE_REFUSED) {
            ui_text(FONT_BODY, MARGIN, y, COLOUR_INK, image->name);
            y += ui_line_height(FONT_BODY);
            y += ui_wrap(FONT_SMALL, MARGIN, y, CONTENT_W, COLOUR_HAZARD, image->message) + 10;
        } else if (image->state == IMAGE_OTHER) {
            others++;
        }
    }
    if (others > 0 && y < 620) {
        char line[96];
        snprintf(line, sizeof line, others == 1 ? "%d other image in PS2ISO isn't used by this edition."
                                                : "%d other images in PS2ISO aren't used by this edition.", others);
        ui_text(FONT_SMALL, MARGIN, y, COLOUR_INK_FAINT, line);
    }
    if (session->scanned && session->image_count == 0) {
        ui_text(FONT_BODY, MARGIN, y, COLOUR_INK_DIM, "There are no disc images in PS2ISO yet.");
    }

    if (screens->build_warning) {
        build_warning(screens, session, pressed);
        return;
    }
    /* Build asks for the plan first, which checks the drive's space; the build starts once it is fine */
    if (screens->build_pending && session->planned) {
        screens->build_pending = false;
        if (session->plan_problem[0] != 0) {
            screens->build_warning = true;
        } else {
            session_build(session);
            screens->screen = SCREEN_BUILD;
            screens->cancel_asked = 0;
        }
        return;
    }
    bool ready = session_discs_settled(session) && session->disc_count > 0 && session->discs[0].image >= 0;
    const int glyphs[] = {GLYPH_TRIANGLE, back_glyph(), accept_glyph()};
    const char *const labels[] = {"Look again", "Back", screens->build_pending ? "Starting..." : "Build"};
    footer(glyphs, labels, ready ? 3 : 2);

    if (pressed & PAD_ACCEPT && ready && !screens->build_pending) {
        session_plan(session);
        screens->build_pending = true;
    } else if (pressed & PAD_BACK && !screens->build_pending) {
        screens->screen = SCREEN_EDITION;
    } else if (pressed & PAD_TRIANGLE && !screens->build_pending) {
        session_rescan(session);
    }
}

/* ---- Build ---- */

static void build_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 3);
    if (session->build == BUILD_FAILED || session->build == BUILD_CANCELLED) {
        title(session->build == BUILD_CANCELLED ? "The build was cancelled" : "The build stopped", COLOUR_HAZARD);
        int y = 184;
        if (session->build == BUILD_CANCELLED) {
            ui_text(FONT_BODY, MARGIN, y, COLOUR_INK, "The unfinished image was deleted.");
        } else {
            y += ui_wrap(FONT_BODY, MARGIN, y, CONTENT_W, COLOUR_INK, session->failure) + 16;
            if (session->last_log[0] != 0) {
                ui_wrap(FONT_SMALL, MARGIN, y, CONTENT_W, COLOUR_INK_FAINT, session->last_log);
            }
        }
        const int glyphs[] = {accept_glyph()};
        const char *const labels[] = {"Back to the discs"};
        footer(glyphs, labels, 1);
        if (pressed & PAD_ACCEPT) {
            session->build = BUILD_IDLE;
            screens->screen = SCREEN_DISCS;
        }
        return;
    }
    char heading[96];
    snprintf(heading, sizeof heading, "Building the %s", session->edition_name);
    title(heading, COLOUR_INK);
    ui_text(FONT_BODY, MARGIN, 172, COLOUR_INK_DIM, "Keep the PS3 on until it's done. It takes a while.");

    ui_panel(MARGIN, 220, CONTENT_W, 360, 14, COLOUR_PLATE, COLOUR_EDGE);
    int y = 244;
    for (int i = 0; i < session->row_count; i++) {
        const BuildRow *row = &session->rows[i];
        bool finished = i < session->row_count - 1 || session->build == BUILD_DONE;
        double fraction = finished ? 1 : row->total > 0 ? (double)row->done / (double)row->total : 0;
        ui_text(FONT_BODY_BOLD, MARGIN + 28, y, finished ? COLOUR_INK_DIM : COLOUR_INK, row->label);
        char percent[16];
        snprintf(percent, sizeof percent, finished ? "Done" : "%d%%", (int)(fraction * 100));
        ui_text(FONT_SMALL, SCREEN_W - MARGIN - 28 - ui_text_width(FONT_SMALL, percent), y + 2,
                finished ? COLOUR_CLANK : COLOUR_HOLO, percent);
        ui_bar(MARGIN + 28, y + 32, CONTENT_W - 56, 8, fraction, finished ? COLOUR_CLANK : COLOUR_HOLO);
        y += 60;
    }
    ui_wrap(FONT_SMALL, MARGIN + 28, 520, CONTENT_W - 56, COLOUR_INK_FAINT, session->last_log);
    double overall = session_build_fraction(session);
    ui_bar(MARGIN, 598, CONTENT_W, 14, overall, COLOUR_BOLT);

    bool asking = screens->cancel_asked != 0 && SDL_GetTicks() - screens->cancel_asked < CANCEL_WINDOW;
    const int glyphs[] = {back_glyph()};
    const char *const labels[] = {session->cancel_sent ? "Cancelling..." : asking ? "Press again to cancel" : "Cancel"};
    footer(glyphs, labels, 1);
    if (pressed & PAD_BACK && !session->cancel_sent) {
        if (asking) {
            session_cancel(session);
        } else {
            screens->cancel_asked = SDL_GetTicks();
        }
    }
    if (session->build == BUILD_DONE) {
        screens->screen = SCREEN_DONE;
    }
}

/* ---- Done ---- */

static void done_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 3);
    char heading[96];
    snprintf(heading, sizeof heading, "%s is ready", session->edition_name);
    title(heading, COLOUR_CLANK);
    ui_text(FONT_BODY_BOLD, MARGIN, 180, COLOUR_INK, session->output);
    char hash[128];
    snprintf(hash, sizeof hash, "SHA-256 %s%s", session->sha256,
             session->cover_copied ? "  ·  the first disc's cover was copied beside it" : "");
    ui_text(FONT_SMALL, MARGIN, 214, COLOUR_INK_FAINT, hash);

    /* the game's name in the PS2 games list: the new image's file name */
    const char *file = strrchr(session->output, '/');
    file = file != NULL ? file + 1 : session->output;
    char play[400];
    snprintf(play, sizeof play, "Quit the builder, then start %.*s from your PS2 games in webMAN MOD.",
             (int)(strlen(file) > 4 ? strlen(file) - 4 : strlen(file)), file);
    ui_panel(MARGIN, 262, CONTENT_W, 136, 14, COLOUR_PLATE, COLOUR_EDGE);
    ui_text(FONT_LABEL, MARGIN + 28, 280, COLOUR_HOLO, "PLAY IT");
    int y = 312;
    y += ui_wrap(FONT_BODY, MARGIN + 28, y, CONTENT_W - 56, COLOUR_INK, play) + 10;
    ui_wrap(FONT_SMALL, MARGIN + 28, y, CONTENT_W - 56, COLOUR_INK_DIM,
            "If it isn't listed yet, refresh webMAN MOD's games list.");

    const int glyphs[] = {back_glyph(), accept_glyph()};
    const char *const labels[] = {"Quit", "Back to the start"};
    footer(glyphs, labels, 2);
    if (pressed & PAD_ACCEPT) {
        session->build = BUILD_IDLE;
        screens->screen = SCREEN_GAMES;
    } else if (pressed & PAD_BACK) {
        screens->quit = true;
    }
}

/* ---- A newer builder ---- */

static void update_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 0);
    Update update;
    update_get(&update);
    char heading[96];
    snprintf(heading, sizeof heading, "Editions Builder %s", update.latest);
    title(heading, update.state == UPDATE_DOWNLOADED ? COLOUR_CLANK : COLOUR_INK);
    int y = 184;
    if (update.state == UPDATE_DOWNLOADING) {
        ui_text(FONT_BODY, MARGIN, y, COLOUR_INK_DIM, "Downloading the new builder's package from GitHub.");
        ui_bar(MARGIN, y + 52, CONTENT_W, 10, update.fraction, COLOUR_BOLT);
        char percent[16];
        snprintf(percent, sizeof percent, "%d%%", (int)(update.fraction * 100.0 + 0.5));
        ui_text(FONT_SMALL, SCREEN_W - MARGIN - ui_text_width(FONT_SMALL, percent), y + 72, COLOUR_HOLO, percent);
        const int glyphs[] = {back_glyph()};
        const char *const labels[] = {"Stop"};
        footer(glyphs, labels, 1);
        if (pressed & PAD_BACK) {
            update_cancel();
        }
        return;
    }
    if (update.state == UPDATE_DOWNLOADED) {
        char saved[700];
        snprintf(saved, sizeof saved, "Saved as %s.", update.saved);
        ui_text(FONT_BODY, MARGIN, y, COLOUR_INK, saved);
        ui_panel(MARGIN, 236, CONTENT_W, 150, 14, COLOUR_PLATE, COLOUR_EDGE);
        ui_text(FONT_LABEL, MARGIN + 28, 254, COLOUR_HOLO, "INSTALL IT");
        int line = 286;
        line += ui_wrap(FONT_BODY, MARGIN + 28, line, CONTENT_W - 56, COLOUR_INK,
                        "Quit the builder, then install the package from Package Manager \xE2\x80\xBA Install "
                        "Package Files \xE2\x80\xBA Standard.") + 10;
        ui_wrap(FONT_SMALL, MARGIN + 28, line, CONTENT_W - 56, COLOUR_INK_DIM,
                "It replaces this version. The images you've built stay where they are.");
        const int glyphs[] = {back_glyph(), accept_glyph()};
        const char *const labels[] = {"Back", "Quit"};
        footer(glyphs, labels, 2);
        if (pressed & PAD_ACCEPT) {
            screens->quit = true;
        } else if (pressed & PAD_BACK) {
            screens->screen = SCREEN_GAMES;
        }
        return;
    }
    /* failed, or stopped */
    if (update.state == UPDATE_FAILED) {
        char failed[400];
        snprintf(failed, sizeof failed, "The download failed: %s.", update.failure);
        ui_wrap(FONT_BODY, MARGIN, y, CONTENT_W, COLOUR_HAZARD, failed);
    } else {
        ui_text(FONT_BODY, MARGIN, y, COLOUR_INK_DIM, "The download was stopped.");
    }
    const int glyphs[] = {back_glyph(), accept_glyph()};
    const char *const labels[] = {"Back", update.state == UPDATE_FAILED ? "Try again" : "Download"};
    footer(glyphs, labels, 2);
    if (pressed & PAD_ACCEPT) {
        update_download();
    } else if (pressed & PAD_BACK) {
        screens->screen = SCREEN_GAMES;
    }
}

void screens_closing(Screens *screens, const Session *session)
{
    screens->frame++;
    ui_background(0.0);
    header(session, 0);
    title("Closing", COLOUR_INK);
    const char *what = session->build == BUILD_RUNNING ? "Stopping the build and deleting the unfinished image."
                       : session->checking >= 0      ? "Stopping the disc check. It runs again next time."
                                                     : "Closing the builder.";
    ui_wrap(FONT_BODY, MARGIN, 184, CONTENT_W, COLOUR_INK_DIM, what);
}

static void problem_screen(Screens *screens, Session *session, unsigned pressed)
{
    header(session, 0);
    title("The builder can't start", COLOUR_HAZARD);
    ui_wrap(FONT_BODY, MARGIN, 184, CONTENT_W, COLOUR_INK, session->problem);
    const int glyphs[] = {back_glyph()};
    const char *const labels[] = {"Quit"};
    footer(glyphs, labels, 1);
    if (pressed & PAD_BACK) {
        screens->quit = true;
    }
}

void screens_frame(Screens *screens, Session *session, unsigned pressed)
{
    screens->frame++;
    ui_background(session->build == BUILD_RUNNING ? 1.0 : 0.0);
    if (session->problem[0] != 0) {
        problem_screen(screens, session, pressed);
        return;
    }
    switch (screens->screen) {
    case SCREEN_GAMES:
        games_screen(screens, session, pressed);
        break;
    case SCREEN_EDITION:
        edition_screen(screens, session, pressed);
        break;
    case SCREEN_DISCS:
        discs_screen(screens, session, pressed);
        break;
    case SCREEN_BUILD:
        build_screen(screens, session, pressed);
        break;
    case SCREEN_DONE:
        done_screen(screens, session, pressed);
        break;
    case SCREEN_UPDATE:
        update_screen(screens, session, pressed);
        break;
    }
}

const char *screens_state(const Screens *screens, const Session *session)
{
    if (session->problem[0] != 0) {
        return "problem";
    }
    switch (screens->screen) {
    case SCREEN_GAMES:
        return session->have_edition ? "games" : "starting";
    case SCREEN_EDITION:
        return screens->settings_open ? "edition:settings" : "edition";
    case SCREEN_DISCS:
        return screens->build_warning   ? "discs:warning"
               : screens->build_pending ? "discs:starting"
               : session_discs_settled(session) ? "discs:ready"
                                                : "discs:checking";
    case SCREEN_BUILD:
        return session->build == BUILD_RUNNING   ? "build:running"
               : session->build == BUILD_FAILED  ? "build:failed"
               : session->build == BUILD_CANCELLED ? "build:cancelled"
                                                   : "build:done";
    case SCREEN_DONE:
        return "build:done";
    case SCREEN_UPDATE: {
        Update update;
        update_get(&update);
        return update.state == UPDATE_DOWNLOADING   ? "update:downloading"
               : update.state == UPDATE_DOWNLOADED ? "update:downloaded"
               : update.state == UPDATE_FAILED     ? "update:failed"
                                                   : "update:stopped";
    }
    }
    return "";
}
