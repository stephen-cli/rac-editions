/* rz3/rz4: what the Randomizer says. The banner that names what a check gave,
 * and the givers' prompts with the name of the item they no longer give
 * hidden (src/randomizer_play.h for the other files).
 *
 * The banners. The game's banner texts belong to the level they are shown on
 * (an item's "You got the ..." is in its own level's text block only, a
 * planet's "Infobot for Planet ... acquired" likewise), and a text missing
 * from the level's block shows as "Paradox: This message does not exist".
 * So the Randomizer's banner is its own string, EE_TEXT_RZ_BANNER (served
 * by src/text.c), built here in the game's language from the edition's
 * templates ("You found the @!", "You got the @!", "You won a @!",
 * text/strings.tsv) and the game's own words, which tools/gen_randomizer.py
 * takes from the disc's text table with their colour codes: the item names
 * in the game's orange, each planet's infobot banner, "Gold Bolt".
 *
 * The prompts. A character offering a check names the item retail has
 * there ("Buy the Swingshot for 1,000 bolts"), which is not what the check
 * gives. Every string msg_string hands out passes through ee_rz_redact_c
 * (src/text_hook.s), which replaces the name of each uncollected check's
 * item on the current planet with "???" ("Buy ??? for 150,000 bolts" from
 * Rilgar's RYNO salesman). While the vendor's menu is up only the vendor
 * checks' names are replaced, those of every planet, as a vendor sells the
 * stock of every planet visited, and only while the cursor is on a purchase
 * entry: an ammo entry is for a weapon owned and names it. The pause menu
 * names the items owned and is left alone, but for its Missions page and
 * the map's labels (redact_mission_text); the edition's own strings (its
 * banners name the reward) are left alone too. A HelpDesk line on that
 * planet naming the item reads "???" too. */
#include "randomizer_play.h"

#define LANGUAGES       8               /* the game's language ids, g_game_language */
#define TEMPLATE_MARK   '@'             /* where the item's name goes in EE_TEXT_RZ_FOUND, _GOT and _WON */
#define BANNER_MAX      160
#define NAME_MAX        80
#define BANNER_TICKS    300             /* as long as GiveItem's own banner: scale_ticks(0x12C) */
#define REDACTED        "???"
#define REDACT_BUFFERS  4               /* strings handed out at once: a prompt's callers draw several together */
#define REDACT_MAX      384             /* the longest mission text is 318 bytes (0x532B in German) */
#define COLOUR_ON       '\x0C'          /* the game's colour codes around a name: orange, then back */
#define COLOUR_OFF      '\x08'
#define MODE_PAUSE      3
#define LEVELS          19

DECLARE_LVL_DATA(game_mode);   /* D_0015F6E8: 0 play, 2 cinematic, 3 pause */

/* The game's words (tools/gen_randomizer.py, build/modseg/gen_rz.c), by language: offsets into ee_rz_words,
 * which holds them NUL-ended and comes from the player's disc, NO_WORD where a language lacks one. */
#define NO_WORD         0xFFFF
extern const char ee_rz_words[];
extern const u16 ee_rz_item_names[ITEMS][LANGUAGES];        /* each item's name, in orange */
extern const u16 ee_rz_infobot_banners[18][LANGUAGES];      /* "Infobot for Planet Aridia acquired" */
extern const u16 ee_rz_special_names[5][LANGUAGES];         /* in SPECIAL_ITEMS' order */
extern const u16 ee_rz_word_gold_bolt[LANGUAGES];           /* "Gold Bolt" */
extern const u16 ee_rz_word_infobot[LANGUAGES];             /* "Infobot" */
extern const int ee_text_first, ee_text_count;                      /* the edition's string ids (gen_text.c) */

/* The items the game keeps as flags rather than in the inventory, in ee_rz_special_names' order. */
static const s32 SPECIAL_ITEMS[5] = {
    RZ_ZOOMERATOR, RZ_RARITANIUM, RZ_CODEBOT, RZ_PREMIUM_NANOTECH, RZ_ULTRA_NANOTECH,
};

/* For the PINE test scripts: mission texts redacted; the last one's id. */
volatile u32 ee_debug_rz_redact[2];

/* src/text_hook.s keeps msg_string's caller here while ee_rz_redact_c runs: its return address, the id, the
 * program. */
volatile u32 ee_redact_saved[3];

static char banner_text[BANNER_MAX];
static char redacted[REDACT_BUFFERS][REDACT_MAX];
static s32 next_redacted;

/* --- strings ------------------------------------------------------------------------------------------------- */

/* WORDS in the game's language, English if it has none. */
static const char *word(const u16 words[LANGUAGES])
{
    s32 language = g_game_language;
    u16 at = language >= 0 && language < LANGUAGES ? words[language] : NO_WORD;
    if (at != NO_WORD) {
        return ee_rz_words + at;
    }
    return words[0] != NO_WORD ? ee_rz_words + words[0] : "";
}

/* TEXT appended to OUT (CAPACITY bytes) at AT; returns the new end. */
static s32 append(char *out, s32 capacity, s32 at, const char *text)
{
    while (*text && at < capacity - 1) {
        out[at++] = *text++;
    }
    out[at] = 0;
    return at;
}

static s32 append_number(char *out, s32 capacity, s32 at, s32 number)
{
    char digits[12];
    s32 count = 0;
    do {
        digits[count++] = (char)('0' + number % 10);
        number /= 10;
    } while (number > 0);
    while (count > 0 && at < capacity - 1) {
        out[at++] = digits[--count];
    }
    out[at] = 0;
    return at;
}

static s32 text_length(const char *text)
{
    s32 length = 0;
    while (text[length]) {
        length++;
    }
    return length;
}

/* The game's name for ITEM in the player's language; 0 for one it has no name for (an infobot, a Gold Bolt). */
static const char *display_name(s32 item)
{
    s32 i;
    if (item == RZ_CHARGE_BOOTS) {
        return ee_msg_string_edition(EE_HAS(EE_FEATURE_CHARGE_BOOTS) ? TEXT_CHARGE_BOOTS : TEXT_BOLT_CACHE);
    }
    for (i = 0; i < 5; i++) {
        if (SPECIAL_ITEMS[i] == item) {
            return word(ee_rz_special_names[i]);
        }
    }
    if (rz_item_game_id(item) >= 0) {
        return word(ee_rz_item_names[rz_item_game_id(item)]);
    }
    return 0;
}

/* --- the banner ---------------------------------------------------------------------------------------------- */

const char *ee_rz_banner_text(void)
{
    return banner_text;
}

/* TEMPLATE into banner_text, with NAME at its mark. */
static void fill_template(const char *template, const char *name)
{
    s32 at = 0;
    while (*template && at < BANNER_MAX - 1) {
        if (*template == TEMPLATE_MARK) {
            at = append(banner_text, BANNER_MAX, at, name);
        } else {
            banner_text[at++] = *template;
        }
        template++;
    }
    banner_text[at] = 0;
}

/* How CHECK's reward is come by: found in the world, got from a character or a vendor, won in a race. */
static s32 how_of(s32 check)
{
    const struct RzCheck *row = rz_check(check);
    return row != 0 ? row->how : RZ_HOW_GOT;    /* the bonus vendor entry has no table row */
}

/* The banner for ITEM received at CHECK: the check's words around the item's name ("You found the Trespasser!"),
 * a Gold Bolt with the count ("Gold Bolt (12/40)"); an infobot shows retail's own banner for its planet. */
void rz_show_item_banner(s32 check, s32 item, s32 L)
{
    char name[NAME_MAX];
    s32 how = how_of(check);
    s32 template = how == RZ_HOW_WON ? EE_TEXT_RZ_WON : how == RZ_HOW_GOT ? EE_TEXT_RZ_GOT : EE_TEXT_RZ_FOUND;
    if (item >= RZ_INFOBOT_NOVALIS && item <= RZ_INFOBOT_VELDIN) {
        append(banner_text, BANNER_MAX, 0, word(ee_rz_infobot_banners[item - RZ_INFOBOT_NOVALIS]));
        LVL(L, queue_dialogue_message, BannerFn)(EE_TEXT_RZ_BANNER, BANNER_TICKS);
        return;
    }
    name[0] = 0;
    if (item == RZ_GOLD_BOLT) {
        s32 at = append(name, NAME_MAX, 0, word(ee_rz_word_gold_bolt));
        at = append(name, NAME_MAX, at, " (");
        at = append_number(name, NAME_MAX, at, ee_rz_gold_received());
        at = append(name, NAME_MAX, at, "/");
        at = append_number(name, NAME_MAX, at, RZ_GOLD_BOLTS);
        append(name, NAME_MAX, at, ")");
    } else if (display_name(item) != 0) {
        append(name, NAME_MAX, 0, display_name(item));
    }
    fill_template(ee_msg_string_edition(template), name);
    LVL(L, queue_dialogue_message, BannerFn)(EE_TEXT_RZ_BANNER, BANNER_TICKS);
}

/* --- the prompts --------------------------------------------------------------------------------------------- */

/* Whether TEXT begins with NAME (LENGTH bytes). */
static s32 starts_with(const char *text, const char *name, s32 length)
{
    s32 i;
    for (i = 0; i < length; i++) {
        if (text[i] != name[i]) {
            return 0;
        }
    }
    return 1;
}

/* TEXT with every NAME replaced by REDACTED, in the next buffer; 0 when NAME is not in TEXT. */
static const char *redact_name(const char *text, const char *name)
{
    s32 length = text_length(name);
    s32 i, at = 0;
    char *out;
    if (length == 0) {
        return 0;
    }
    for (i = 0; text[i] && !starts_with(text + i, name, length); i++) {
    }
    if (!text[i]) {
        return 0;
    }
    out = redacted[next_redacted];
    next_redacted = (next_redacted + 1) % REDACT_BUFFERS;
    for (i = 0; text[i] && at < REDACT_MAX - 1;) {
        if (starts_with(text + i, name, length)) {
            at = append(out, REDACT_MAX, at, REDACTED);
            i += length;
        } else {
            out[at++] = text[i++];
        }
    }
    out[at] = 0;
    return out;
}

/* TEXT is retail's banner for an infobot ("Infobot for Planet Aridia acquired"), which a check giving its own
 * infobot shows: it names what was just got, and the word "Infobot", an infobot check's name, stays. */
static s32 infobot_banner(const char *text)
{
    s32 planet;
    for (planet = 0; planet < 18; planet++) {
        const char *banner = word(ee_rz_infobot_banners[planet]);
        s32 length = banner != 0 ? text_length(banner) : 0;
        if (length > 0 && starts_with(text, banner, length) && text[length] == 0) {
            return 1;
        }
    }
    return 0;
}

/* The name CHECK's giver uses for its item, in the game's language; 0 for a Gold Bolt spot. */
static const char *check_name(s32 check)
{
    const struct RzCheck *row = rz_check(check);
    if (row == 0) {                                 /* the bonus vendor entry: item 36, the Charge Boots, or */
        if (!EE_HAS(EE_FEATURE_CHARGE_BOOTS)) {     /* without them retail's record, a Devastator copy */
            return word(ee_rz_item_names[CHARGE_BOOTS_ID]);
        }
        return display_name(RZ_CHARGE_BOOTS);
    }
    if (row->kind == RZ_KIND_INFOBOT) {
        return word(ee_rz_word_infobot);
    }
    return display_name(row->vanilla);
}

/* --- the Missions page and the map's labels ------------------------------------------------------------------ */

static s32 word_char(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (u8)c >= 0x80;
}

static s32 ignored(char c)
{
    return c == '-' || c == ' ' || c == COLOUR_ON || c == COLOUR_OFF;
}

static char folded(char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

/* The length of TEXT's match of NAME at its start, ignoring case, hyphens, spaces and colour codes, ending where a
 * word ends; 0 for none. */
static s32 loose_match(const char *text, const char *name)
{
    s32 t = 0, n = 0;
    for (;;) {
        while (name[n] && ignored(name[n])) {
            n++;
        }
        if (!name[n]) {
            break;
        }
        while (t > 0 && ignored(text[t])) {
            t++;
        }
        if (!text[t] || folded(text[t]) != folded(name[n])) {
            return 0;
        }
        t++;
        n++;
    }
    return t > 0 && !word_char(text[t]) ? t : 0;
}

/* TEXT with every whole-word NAME (loose_match) replaced by REDACTED, its colour codes with it, in the next
 * buffer; 0 when NAME is not in TEXT. */
static const char *redact_loose(const char *text, const char *name)
{
    s32 i, at = 0, found = 0;
    char *out = redacted[next_redacted];
    for (i = 0; text[i] && at < REDACT_MAX - 1;) {
        s32 length = (i == 0 || !word_char(text[i - 1])) && word_char(text[i]) ? loose_match(text + i, name) : 0;
        if (length > 0) {
            if (at > 0 && out[at - 1] == COLOUR_ON) {
                at--;
            }
            at = append(out, REDACT_MAX, at, REDACTED);
            i += length;
            if (text[i] == COLOUR_OFF) {
                i++;
            }
            found = 1;
        } else {
            out[at++] = text[i++];
        }
    }
    out[at] = 0;
    if (!found) {
        return 0;
    }
    next_redacted = (next_redacted + 1) % REDACT_BUFFERS;
    return out;
}

static const struct RzMissionText *mission_text(s32 id)
{
    s32 i;
    for (i = 0; i < ee_rz_mission_text_count; i++) {
        if (ee_rz_mission_texts[i].text == id) {
            return &ee_rz_mission_texts[i];
        }
    }
    return 0;
}

/* A Missions page text or a map label (ID) names the rewards of a planet's missions ("Buy Heli-Pack from Al"):
 * each of its mission's rewards that is an uncollected check of its planet has its name replaced; another
 * planet's reward is a prerequisite and stays ("Trade Raritanium for Persuader" on Pokitaru hides the Persuader
 * only). A text names its reward the way the check's giver does, but two Pokitaru texts spell theirs their own
 * way ("Buy Thrusterpack from Bob", "Help owner for O2 mask"), so the match ignores case, hyphens, spaces and the
 * colour codes. */
static const char *redact_mission_text(const char *text, s32 id)
{
    const struct RzMissionText *entry = mission_text(id);
    s32 i;
    if (entry == 0) {
        return text;
    }
    for (i = 0; i < entry->count; i++) {
        s32 check = rz_play_hidden_check(&entry->sources[i], entry->planet);
        const char *name = check >= 0 ? check_name(check) : 0;
        const char *redacted_text = name != 0 ? redact_loose(text, name) : 0;
        if (redacted_text != 0) {
            text = redacted_text;
            ee_debug_rz_redact[0]++;
            ee_debug_rz_redact[1] = (u32)id;
        }
    }
    return text;
}

static s32 edition_string(s32 id)
{
    return id >= ee_text_first && id < ee_text_first + ee_text_count;
}

/* Whether msg_string was called from the banner's queue in program L: queue_dialogue_message (0x70 bytes) or
 * queue_formatted_dialogue_message, which follows it. The queue copies the text into the banner's buffer there
 * and then (libc_strcpy(buffer, msg_string(id))), so a giver's "You got the Persuader!" queued before its check
 * counts as collected would keep "???" for its whole showing. */
#define BANNER_QUEUES_SIZE 0xF0
static s32 called_from_banner_queue(s32 L)
{
    u32 queue = (u32)LVL(L, queue_dialogue_message, BannerFn);
    return ee_redact_saved[0] - queue < BANNER_QUEUES_SIZE;
}

/* msg_string's result for ID in program L (src/text_hook.s): TEXT, or a copy of it with names hidden. A check's
 * name stays hidden until the check is collected, but for retail's banner of a check holding its own item: the
 * banner is the item being received, and names it. */
const char *ee_rz_redact_c(const char *text, s32 id, s32 L)
{
    s32 check, checks, banner;
    if (text == 0 || !rz_play_active() || L < 0 || L >= LEVELS || edition_string(id) || infobot_banner(text)) {
        return text;
    }
    if (*(volatile s32 *)LVL_DATA(L, game_mode, u8 *) == MODE_PAUSE) {
        return redact_mission_text(text, id);
    }
    checks = ee_rz_bonus_planet() != 0 ? RZ_CHECKS_MAX : RZ_CHECKS_BASE;
    banner = called_from_banner_queue(L);
    for (check = 0; check < checks; check++) {
        const struct RzCheck *row = rz_check(check);
        s32 sold_by_vendor = row == 0 || row->kind == RZ_KIND_VENDOR;
        s32 relevant = rz_vendor_menu_open() ? sold_by_vendor && rz_vendor_purchase_selected(L)
                                             : !sold_by_vendor && row->planet == L;
        const char *name, *redacted_text;
        s32 receiving = banner && row != 0 && ee_rz_layout_item(check) == row->vanilla;
        if (ee_rz_check_collected(check) || !relevant || receiving) {
            continue;
        }
        name = check_name(check);
        if (name != 0) {
            redacted_text = redact_name(text, name);
            if (redacted_text != 0) {
                text = redacted_text;
            }
        }
    }
    return text;
}
