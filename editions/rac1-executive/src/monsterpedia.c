/* The Monsterpedia: Going Commando's enemy encyclopedia, as a page of the pause menu's Help.
 *
 * What the player gets. Help, which every game has from its start, lists "Monsterpedia" first, above Help Log,
 * with no condition. The page shows one enemy at a time in
 * six boxes: the title, the enemy's three bars (Health, Armor, Toughness), size, home planet and the number
 * killed; its picture; its name; its description, which scrolls when it is longer than its box; and the
 * buttons, Circle and Cross for the previous and next enemy, Triangle to leave. Only enemies killed at least
 * once are listed, in the order of text/monsterpedia.tsv, as Going Commando skips an entry whose count is
 * zero (its g_bestiaryEntryTable walk).
 *
 * Counting. Every enemy's death passes through SetDeathBits(moby, flags, path), which records a placed moby as
 * killed and drops its bolts. Its first act is a debug print of the moby's class, save id and bolt value through
 * STUB_printf, a stub in a retail build: that call comes here instead (ee_monsterpedia_kill, feature
 * monsterpedia of tools/overlay_patch.py), before SetDeathBits returns early for a moby the level did not place
 * (save id below 0: a Sandshark out of a nest), so those count too. A class listed in an entry
 * (ee_monsterpedia_classes, from the table) adds one to the entry's count, a u16 that stops at 9999 as Going
 * Commando's does. Kills count in every playthrough, the first included.
 *
 * The counts are saved in the save's twentieth level page (EE_KILLS_PAGE, src/modseg.h), which goes to the
 * card with the game's next autosave, like the bolt multiplier's death counts. A new game starts them at zero
 * with the rest of the page, and so does Challenge Mode, whose carry-over resets the level pages: each
 * playthrough fills the page again, as in Going Commando. Going back in time after Drek keeps them (see
 * ee_monsterpedia_time_warp).
 *
 * The data. The entries' text, bars and pictures are a file of the edition's own on the disc, made by
 * tools/gen_monsterpedia.py: an index (a header, a 16-byte record per entry, the strings), then a picture per
 * entry, each from a sector boundary. A picture is a texture file as load_texture_file reads the streamed menu
 * images: a 0x20-byte header with the width and height at +8 and +0xC, 256 colours, then 8-bit pixels. The
 * installer puts the file after the boot executable and writes its first sector into ee_monsterpedia_sector;
 * the index's and a picture's sector counts are the build's (the same generator writes them here). Without the
 * file (sector 0) the row is not added.
 *
 * The row. The Help page (D_001CFC18 in the executable's data, relinked into every level) is a title, a
 * description label, a streamed picture of the selected row, a text list and the button box. The list's rows
 * (D_001CFD60: Help Log, Controls, Moves, Weapons, Gadgets) are a table with no room for another row, and the
 * label takes its text from a table of ids beside it (D_001CFDA8), indexed by the selected row. When the pause
 * menu opens, the list and the label are pointed at copies here that hold one more row, first, and then the
 * game's. The picture box streams the picture numbered like the selected row from a table of {sector, sectors}
 * (the disc's help_ss entries), so it is pointed at a copy of that table with the Monsterpedia's picture first:
 * the file's last picture, made by the generator from art/monsterpedia/help_row.png. The game's pictures are
 * compressed and this one is not, which the box's update is told a read at a time (image_update).
 *
 * The page. A page is 14 panels, each a moby of class 0x472 playing the page's sequence for it, and a box
 * (MenuScreen) per panel in use, drawn into the panel's own render target in the panel's coordinates
 * (draw_pause_menu_pages). The six boxes' sequences are built from the Help page's own, each morphing from
 * where the Help page leaves that panel to its place here (ee_pause_panel, src/goodies.c), in sequence ids no
 * page of the game plays. The title is a copy of the Goodies page's title label with the Monsterpedia's text;
 * the others are drawn here with the menus' own routines: the fonts, the Sound page's rectangles for the bars,
 * and for the picture the textured quad the streamed images use.
 *
 * Reading the disc. The page's enter takes two of the menu's stream buffers (the Help page's picture gives
 * its two back as it leaves), one for the index and one for the picture shown, and its leave gives them back.
 * The reads are start_audio_stream_read's, as the streamed pictures do them: one at a time, started when the
 * drive is idle (cd_read_active). The streamed pictures also mark a buffer while its read runs, which makes
 * its release stop the item previews' animation stream if one is pending; no such stream runs on this page,
 * and a read still running as the page leaves ends in a buffer whose next owner starts its own read only
 * once the drive is idle, over it. */
#include "modseg.h"

const char *ee_msg_string_edition(s32 id);          /* src/text.c */
extern const int ee_text_first;

/* tools/gen_monsterpedia.py: the classes that count, {class, entry slot} ended by a class of 0xFFFF; the index's
 * and a picture's length in sectors. */
extern const u16 ee_monsterpedia_classes[][2];
extern const s32 ee_monsterpedia_index_sectors;
extern const s32 ee_monsterpedia_picture_sectors;
extern const s32 ee_monsterpedia_row_picture;   /* the Help row's picture: its first sector, from the file's */
/* The file's first sector on the disc, written by the installer; 0 in a build without the file. */
volatile u32 ee_monsterpedia_sector = 0;

DECLARE_LVL(SetupGifPaging);          /* SetupGifPaging(0): before a box's own drawing */
DECLARE_LVL(DoGifPaging);
DECLARE_LVL(msg_string);              /* msg_string(id) */
DECLARE_LVL(FontPrintLarge);          /* FontPrintLarge(x, y, colour, text, limit): the normal font, despite its name */
DECLARE_LVL(FontPrintCenter);         /* the normal font, centred on x */
DECLARE_LVL(FontPrintCenterLarge);    /* the large font, centred on x */
DECLARE_LVL(FontPrintSmall);          /* the small font */
DECLARE_LVL(font_print_right_small);  /* the small font, its right edge at x */
DECLARE_LVL(measure_text_width);      /* measure_text_width(text, limit, font): the width in a font's glyph table */
DECLARE_LVL_DATA(small_font_metrics); /* the small font's glyph table */
DECLARE_LVL(font_print_window_regular);   /* font_print_window_regular(region, colour, text, limit): wrapped and clipped */
DECLARE_LVL(append_screen_rect_packet);   /* a filled rectangle (x0, y0, x1, y1, colour, 0) */
DECLARE_LVL(DrawTexturedQuad);        /* DrawTexturedQuad(x, y, w, h, u, v, uw, vh, colour, tex0) */
DECLARE_LVL(load_texture_file);       /* load_texture_file(file): queues its upload, returns its TEX0 */
DECLARE_LVL(start_audio_stream_read); /* start_audio_stream_read(to, sector, sectors): 0 if it did not start */
DECLARE_LVL(acquire_menu_stream_buffer);  /* acquire_menu_stream_buffer(large): a stream buffer, 0 if none is free */
DECLARE_LVL(release_menu_stream_buffer);
DECLARE_LVL(Moby_PlaySound);          /* menu sound(kind, id, moby) */
DECLARE_LVL_DATA(menu_state);

typedef void (*GifFn)(s32);
typedef void (*VoidFn)(void);
typedef const char *(*MsgFn)(s32);
typedef s32 (*PrintFn)(s32, s32, u64, const char *, s32);
typedef s32 (*MeasureFn)(const char *, s32, const void *);
typedef void (*RectFn)(s32, s32, s32, s32, u64, s32);
typedef void (*QuadFn)(s32, s32, s32, s32, s32, s32, s32, s32, u64, u64);
typedef u64 (*TextureFn)(const u8 *);
typedef s32 (*ReadFn)(u8 *, s32, s32);
typedef u8 *(*AcquireFn)(s32);
typedef s32 (*BufferFn)(u8 *);
typedef void (*SoundFn)(s32, s32, s32);
typedef s32 (*ScreenFn)(MenuScreen *);

/* A text window as FontPrintWindow takes it (OpenRAC has no shared layout for it yet): the clip rectangle, where
 * the text starts, and what the print reports back. */
typedef struct {
    s16 top, bottom, left, right;
    s16 anchor_x, anchor_y;
    s16 measured_width, rendered_height;    /* out */
    s16 line_advance;
    u16 flags;                              /* 4: measure only */
    s16 sub_x, sub_y;
} TextWindow;
typedef void (*WindowFn)(TextWindow *, u64, const char *, s32);
#define WINDOW_MEASURE  4

/* The Help page's records in the executable's data (ee_exe_data gives a level's copy). */
#define HELP_PAGE       0x001CFC18
#define HELP_IMAGE      0x001CFCA0  /* the streamed picture of the selected row (its entries: the disc's help_ss) */
#define STREAM_PACKED   0x20        /* a streamed picture's flag: its entries are compressed on the disc */
#define HELP_ITEMS      0x001CFD60  /* the list's rows: Help Log, Controls, Moves, Weapons, Gadgets */
#define HELP_TEXTS      0x001CFDA8  /* a description text id per row */
#define HELP_LABEL      0x001CFDC0  /* the description label, which reads that table */
#define HELP_LIST       0x001CFE18  /* the list */
#define HELP_ROWS       5
#define OWN_ROW         0           /* the Monsterpedia's row: first, above Help Log */
#define TITLE_LABEL     0x001D2B28  /* a page's title label (the Goodies page's) */
#define LABEL_WORDS     (0x58 / 4)  /* a label box's record */
#define ACTION_OPEN     3           /* a row's action: open the page in its param */
#define PAGE_STATE      0x24        /* the Skill Points page's menu state: a page with stream buffers */
#define PANEL_SHAPE     0x8E        /* the Goodies page's title box: the depth and corner order of a box */
#define TEXT_EXIT       0x4EE0      /* "\x12 Exit", the prompt boxes' row */

#define BTN_TRIANGLE    0x10u
#define BTN_CIRCLE      0x20u
#define BTN_CROSS       0x40u
#define BTN_CLOSE       0xD00u      /* Start, Select and R3, as the menus test them */

#define COLOUR_TEXT     0x80FFA888u /* the menus' pale blue */
#define COLOUR_VALUE    0x80FFFFFFu
#define COLOUR_GOLD     0x8020FFFFu /* the menus' selected row */
#define COLOUR_TRACK    0x80696969u /* the Sound page's slider: its frame and its bed */
#define COLOUR_BED      0x80383838u
#define KILLS_MOST      9999

/* The file's index: a header, then a record per entry in the order shown, then the strings; offsets from the
 * index's start. */
#define INDEX_MAGIC     0x3144504Du /* "MPD1" */
struct Index {
    u32 magic;
    u16 count;
    u16 picture_size;               /* a picture's width and height in pixels */
};
struct Entry {
    u8 slot;                        /* its kill count's slot */
    u8 bars[3];                     /* Health, Armor, Toughness, 0-100 */
    u16 name, size, planet, text;   /* strings */
    u16 picture;                    /* its picture's first sector, from the file's */
    u16 unused;
};

/* The page's boxes, by panel, and the sequence each panel plays: ids no page of the game plays (the title
 * screen's Goodies pages use the same ones in its own programs, src/goodies.c). */
enum { BOX_TITLE, BOX_STATS, BOX_PICTURE, BOX_NAME, BOX_TEXT, BOX_KEYS, BOXES };
static const u8 box_sequences[BOXES] = { 139, 140, 141, 183, 184, 174 };
/* Where each box rests: its centre across and up and its half width and half height, in the panel sequences'
 * units. The menu's screen is 512 by 448 pixels with the sequences' origin at its centre; a unit across (growing
 * to the left) is 1/49.7 of a pixel and a unit up 1/42.7, measured on the Goodies page's boxes (its title: centre
 * 6903 across and 7600 up, half sizes 4775 and 909, drawn 192 by 42 pixels at 21, 25). BOX_PLACE gives a box's
 * place from its left, top, width and height in pixels. */
#define UNITS_ACROSS(pixels)    ((pixels) * 497 / 10)
#define UNITS_UP(pixels)        ((pixels) * 427 / 10)
#define SCREEN_CENTRE_X 256
#define SCREEN_CENTRE_Y 224
#define BOX_PLACE(left, top, width, height) \
    { UNITS_ACROSS(SCREEN_CENTRE_X - (left) - (width) / 2), UNITS_UP(SCREEN_CENTRE_Y - (top) - (height) / 2), \
      UNITS_ACROSS((width) / 2), UNITS_UP((height) / 2) }
static const s16 box_places[BOXES][4] = {
    BOX_PLACE(17, 21, 201, 51),     /* the title */
    BOX_PLACE(17, 89, 201, 227),    /* the bars */
    BOX_PLACE(237, 21, 258, 237),   /* the picture */
    BOX_PLACE(237, 271, 258, 44),   /* the name */
    BOX_PLACE(17, 329, 259, 99),    /* the description */
    BOX_PLACE(312, 331, 183, 97),   /* the buttons */
};

static MenuPage page;
static MenuScreen boxes[BOXES];
static struct MenuTextItem rows[HELP_ROWS + 2];
static s32 row_texts[HELP_ROWS + 2];    /* ended by 0, as the game's */
static MenuStreamEntry row_pictures[HELP_ROWS + 1];
static ScreenFn retail_image_update;    /* the Help picture's update, this program's */
static s32 pause_level;             /* the level program whose pause menu is open */
static s32 row_due;                 /* the pause menu opened and the row is not in its list yet */

enum { LOAD_IDLE, LOAD_INDEX, LOAD_INDEX_WAIT, LOAD_PICTURE, LOAD_PICTURE_WAIT, LOAD_DONE, LOAD_FAILED };
static s32 load_state;
static u8 *index_buffer;
static u8 *picture_buffer;
static s32 picture_held;            /* the entry whose picture the buffer holds, -1 none */
static s32 picture_read;            /* the entry whose picture is being read */
static u8 listed[EE_KILLS_SLOTS];   /* the entries killed at least once, as indexes into the index's records */
static s32 listed_count;
static s32 shown;                   /* the one shown, an index into listed */
static s32 text_frames;             /* frames the description has been shown: its scroll's clock */

#define KILLS   ((volatile u16 *)EE_KILLS_PAGE)

/* --- counting ---------------------------------------------------------------------------------------------- */

static s32 report_only;             /* SetDeathBits is running for a report that is not the player's kill */

/* SetDeathBits's debug print of a dying moby: its class counts towards its entry. */
void ee_monsterpedia_kill(const char *format, s32 oclass)
{
    const u16 *row;
    (void)format;
    if (report_only) {
        return;
    }
    for (row = ee_monsterpedia_classes[0]; row[0] != 0xFFFF; row += 2) {
        if (row[0] == (u16)oclass) {
            if (KILLS[row[1]] < KILLS_MOST) {
                KILLS[row[1]]++;
                ee_page19_changed_with_next_save();
            }
            return;
        }
    }
}

/* Some of the game's calls of SetDeathBits are not a kill by the player, or report a kill a second time. Each
 * of those calls (tools/overlay_patch.py, feature monsterpedia) comes to its level's function below, which
 * passes it on to that level's SetDeathBits, bolts and all, with the count held off:
 *
 * - The Machinegun Turret (Umbris, class 1126). No hit destroys it: two hits' worth of damage stun it, it sinks
 *   and rises again, and its update reports the stun as a death would be. The Morph-o-Ray's own report, when
 *   it turns the turret into a chicken, is the turret's only count.
 * - The Seeker (Gaspar and Kalebo III, class 52). Three seconds into its chase it detonates by itself, and its
 *   update reports that as its hit handling reports a kill: only a Seeker the player destroys counts.
 * - The Psy-tcopus (Pokitaru, class 1231) and the Plasmabot (Oltanis and Quartu, classes 28 and 211). The hit
 *   handling reports the fatal hit and knocks the enemy back, and the update reports it again when the
 *   knockback ends and it bursts: the second report is the same kill. */
#define UMBRIS              7
#define GASPAR              9
#define POKITARU            11
#define OLTANIS             14
#define QUARTU              15
#define KALEBO_III          16
DECLARE_LVL(SetDeathBits);
typedef void (*DeathFn)(void *, s32, s32);

static void report_without_count(s32 level, void *moby, s32 flags, s32 path)
{
    report_only = 1;
    LVL(level, SetDeathBits, DeathFn)(moby, flags, path);
    report_only = 0;
}

/* One function a level, because a call site cannot say which level it is in: the level's number in memory
 * changes during a load while the old level still runs. */
#define REPORT_ONLY(planet, level)                                                  \
    void ee_monsterpedia_report_only_##planet(void *moby, s32 flags, s32 path)      \
    {                                                                               \
        report_without_count(level, moby, flags, path);                             \
    }
REPORT_ONLY(umbris, UMBRIS)
REPORT_ONLY(gaspar, GASPAR)
REPORT_ONLY(pokitaru, POKITARU)
REPORT_ONLY(oltanis, OLTANIS)
REPORT_ONLY(quartu, QUARTU)
REPORT_ONLY(kalebo_iii, KALEBO_III)

/* Drek's fight (Veldin's last level). Neither Drek's mech nor the gadgebots it launches die through
 * SetDeathBits, so each is counted where its own update decides the death.
 *
 * The mech (drek_final_boss_robot_update): its state 0x1B starts the cutscene of its fall with start_scene(3),
 * once per win, and hands the arena back for the slam on the Deplanetizer's lock. The count is taken there, so
 * the entry is on the page while the player still stands in the arena.
 *
 * A gadgebot (update_gadgebot_damage_target_and_glow): a hit that takes its health to zero picks one of its
 * two deaths with random_integer_below(2), in states no later hit reaches. */
#define VELDIN_2            18
#define CLASS_DREK_MECH     1422    /* MOBY_CLASS_DREK_FINAL_BOSS_ROBOT */
#define CLASS_GADGEBOT      1906    /* MOBY_CLASS_GADGEBOT_1906 */
DECLARE_LVL(start_scene);
DECLARE_LVL(random_integer_below);
DECLARE_LVL(memcard_RestoreGame);
typedef void (*CutsceneFn)(s32);
typedef s32 (*RandomFn)(s32);
typedef void (*RestoreFn)(s32);

void ee_monsterpedia_drek_fallen(s32 cutscene)
{
    ee_monsterpedia_kill(0, CLASS_DREK_MECH);
    LVL(VELDIN_2, start_scene, CutsceneFn)(cutscene);
}

s32 ee_monsterpedia_gadgebot_death(s32 choices)
{
    ee_monsterpedia_kill(0, CLASS_GADGEBOT);
    return LVL(VELDIN_2, random_integer_below, RandomFn)(choices);
}

/* Pokitaru's Blarg Saucer (class 1319), in the jet fight and over the resort. It does not die through
 * SetDeathBits: its hit handling (update_moby_hit_stats_and_state) starts its fall at the first hit and blends
 * in the fall's animation over scale_ticks(10), once per Saucer. The count is taken there. */
#define CLASS_POKITARU_SAUCER 1319  /* MOBY_CLASS_BLARG_SHIP_1319 */
DECLARE_LVL(scale_ticks);
typedef s32 (*TicksFn)(s32);

s32 ee_monsterpedia_saucer_downed(s32 ticks)
{
    ee_monsterpedia_kill(0, CLASS_POKITARU_SAUCER);
    return LVL(POKITARU, scale_ticks, TicksFn)(ticks);
}

/* Going back in time after the win (process_global_state_flags) restores the whole game state from the menu
 * system's snapshot, made before the fight, and saves it: every level page with it, so the counts would return
 * to what they were then. The kills of the fight are kept across the restore: the mech's and the gadgebots'
 * count only there. */
void ee_monsterpedia_time_warp(s32 snapshot)
{
    u16 kills[EE_KILLS_SLOTS];
    s32 i;
    for (i = 0; i < EE_KILLS_SLOTS; i++) {
        kills[i] = KILLS[i];
    }
    LVL(VELDIN_2, memcard_RestoreGame, RestoreFn)(snapshot);
    for (i = 0; i < EE_KILLS_SLOTS; i++) {
        KILLS[i] = kills[i];
    }
    ee_page19_changed_with_next_save();
}

/* --- the disc ---------------------------------------------------------------------------------------------- */

static const struct Entry *entry_at(s32 index)
{
    return (const struct Entry *)(index_buffer + sizeof(struct Index)) + index;
}

/* The entry shown, or 0 while there is none to show. */
static const struct Entry *shown_entry(void)
{
    if (load_state < LOAD_PICTURE || load_state == LOAD_FAILED || listed_count == 0) {
        return 0;
    }
    return entry_at(listed[shown]);
}

static const char *entry_string(s32 offset)
{
    return (const char *)index_buffer + offset;
}

static void list_entries(void)
{
    const struct Index *index = (const struct Index *)index_buffer;
    s32 i;
    listed_count = 0;
    for (i = 0; i < index->count && i < EE_KILLS_SLOTS; i++) {
        const struct Entry *entry = entry_at(i);
        if (entry->slot < EE_KILLS_SLOTS && KILLS[entry->slot] != 0) {
            listed[listed_count++] = (u8)i;
        }
    }
    if (shown >= listed_count) {
        shown = 0;
    }
}

static s32 start_read(s32 L, u8 *buffer, s32 sector, s32 sectors)
{
    return LVL(L, start_audio_stream_read, ReadFn)(buffer, sector, sectors) != 0;
}

/* One step of the page's reads: the index first, then the picture of whichever entry is shown. */
static void load_step(s32 L)
{
    s32 idle = cd_read_active[0] == 0;
    switch (load_state) {
        case LOAD_INDEX:
            if (idle) {
                load_state = start_read(L, index_buffer, ee_monsterpedia_sector, ee_monsterpedia_index_sectors)
                                 ? LOAD_INDEX_WAIT : LOAD_FAILED;
            }
            break;
        case LOAD_INDEX_WAIT:
            if (idle) {
                if (((const struct Index *)index_buffer)->magic == INDEX_MAGIC) {
                    list_entries();
                    load_state = LOAD_PICTURE;
                } else {
                    load_state = LOAD_FAILED;
                }
            }
            break;
        case LOAD_PICTURE:
            if (listed_count == 0) {
                break;
            }
            if (picture_held == listed[shown]) {
                load_state = LOAD_DONE;
            } else if (idle) {
                picture_read = listed[shown];
                picture_held = -1;
                load_state = start_read(L, picture_buffer, ee_monsterpedia_sector + entry_at(picture_read)->picture,
                                        ee_monsterpedia_picture_sectors)
                                 ? LOAD_PICTURE_WAIT : LOAD_FAILED;
            }
            break;
        case LOAD_PICTURE_WAIT:
            if (idle) {
                picture_held = picture_read;
                load_state = LOAD_PICTURE;
            }
            break;
        case LOAD_DONE:
            if (picture_held != listed[shown]) {
                load_state = LOAD_PICTURE;
            }
            break;
        default:
            break;
    }
}

/* The page opening (ARG 0) takes its two buffers, small ones or, failing that, large; its leaving gives them
 * back. A focus change (ARG 1) is not the page's. */
static void page_enter(MenuScreen *box, s32 arg)
{
    s32 L = pause_level;
    AcquireFn acquire = LVL(L, acquire_menu_stream_buffer, AcquireFn);
    (void)box;
    if (arg != 0) {
        return;
    }
    index_buffer = acquire(0);
    if (index_buffer == 0) {
        index_buffer = acquire(1);
    }
    picture_buffer = acquire(0);
    if (picture_buffer == 0) {
        picture_buffer = acquire(1);
    }
    picture_held = -1;
    listed_count = 0;
    text_frames = 0;
    load_state = index_buffer != 0 && picture_buffer != 0 ? LOAD_INDEX : LOAD_FAILED;
}

static void page_leave(MenuScreen *box, s32 arg)
{
    s32 L = pause_level;
    (void)box;
    if (arg != 0) {
        return;
    }
    LVL(L, release_menu_stream_buffer, BufferFn)(index_buffer);
    LVL(L, release_menu_stream_buffer, BufferFn)(picture_buffer);
    index_buffer = 0;
    picture_buffer = 0;
    load_state = LOAD_IDLE;
}

/* --- the boxes --------------------------------------------------------------------------------------------- */

static const char *text(s32 L, s32 id)
{
    return id >= ee_text_first ? ee_msg_string_edition(id) : LVL(L, msg_string, MsgFn)(id);
}

/* The page's input, as a text list takes it: 1 closes the menu. */
static s32 page_update(MenuScreen *box)
{
    s32 L = pause_level;
    MenuSystem *menu = LVL_DATA(L, menu_state, MenuSystem *);
    u32 pressed = g_controller_state.pressed_unmasked;
    s32 before = shown;

    load_step(L);
    text_frames++;
    if ((pressed & BTN_CLOSE) && menu->close_locked == 0) {
        return 1;
    }
    if (pressed & BTN_TRIANGLE) {
        menu->next = page.back;
        return 0;
    }
    if (listed_count > 1) {
        if (pressed & BTN_CIRCLE) {
            shown = (shown + listed_count - 1) % listed_count;
        }
        if (pressed & BTN_CROSS) {
            shown = (shown + 1) % listed_count;
        }
    }
    if (shown != before) {
        text_frames = 0;
        LVL(L, Moby_PlaySound, SoundFn)(1, 0x11, box->moby);
    }
    return 0;
}

/* A bar filled to VALUE of 100, as the Sound page frames its sliders. */
static void draw_bar(s32 L, s32 left, s32 top, s32 right, s32 bottom, s32 value)
{
    RectFn rect = LVL(L, append_screen_rect_packet, RectFn);
    rect(left, top, right, bottom, COLOUR_TRACK, 0);
    rect(left + 2, top + 2, right - 2, bottom - 2, COLOUR_BED, 0);
    if (value > 0) {
        rect(left + 2, top + 2, left + 2 + (right - left - 4) * value / 100, bottom - 2, COLOUR_TEXT, 0);
    }
}

#define STATS_MARGIN    12
#define STATS_ROW       42          /* from one bar's label to the next */
#define BAR_TOP         20          /* a bar under its label, clear of the label's descenders */
#define BAR_HEIGHT      11
#define FACT_ROW        18
#define FACT_GAP        6           /* the least room between a label and its value */

/* LABEL at the left margin and VALUE in white at the right one, in the small font. A value the label leaves no
 * room for ("Homeworld:" beside "Nebula G34") goes on a line of its own under it. Returns the lines taken. */
static s32 draw_fact(s32 L, s32 left, s32 right, s32 y, const char *label, const char *value)
{
    MeasureFn measure = LVL(L, measure_text_width, MeasureFn);
    const void *font = LVL_DATA(L, small_font_metrics, const void *);
    s32 lines = measure(label, -1, font) + FACT_GAP + measure(value, -1, font) > right - left ? 2 : 1;
    LVL(L, FontPrintSmall, PrintFn)(left, y, COLOUR_TEXT, label, -1);
    LVL(L, font_print_right_small, PrintFn)(right, y + (lines - 1) * FACT_ROW, COLOUR_VALUE, value, -1);
    return lines;
}

/* "37 enemies killed" into OUT. */
static void kills_line(s32 L, s32 kills, char *out)
{
    const char *words = text(L, kills == 1 ? EE_TEXT_MP_KILLED_ONE : EE_TEXT_MP_KILLED);
    char digits[8];
    s32 count = 0;
    do {
        digits[count++] = (char)('0' + kills % 10);
        kills /= 10;
    } while (kills != 0);
    while (count > 0) {
        *out++ = digits[--count];
    }
    *out++ = ' ';
    while (*words) {
        *out++ = *words++;
    }
    *out = 0;
}

static s32 stats_draw(MenuScreen *box)
{
    s32 L = pause_level;
    const struct Entry *entry = shown_entry();
    s32 width = box->width;
    s32 height = box->height;
    s32 y = STATS_MARGIN;
    char line[48];
    s32 i;

    LVL(L, SetupGifPaging, GifFn)(0);
    if (entry != 0) {
        for (i = 0; i < 3; i++) {
            LVL(L, FontPrintLarge, PrintFn)(STATS_MARGIN, y, COLOUR_TEXT, text(L, EE_TEXT_MP_HEALTH + i), -1);
            draw_bar(L, STATS_MARGIN, y + BAR_TOP, width - STATS_MARGIN, y + BAR_TOP + BAR_HEIGHT, entry->bars[i]);
            y += STATS_ROW;
        }
        y += FACT_ROW * draw_fact(L, STATS_MARGIN, width - STATS_MARGIN, y, text(L, EE_TEXT_MP_SIZE),
                                  entry_string(entry->size));
        draw_fact(L, STATS_MARGIN, width - STATS_MARGIN, y, text(L, EE_TEXT_MP_PLANET), entry_string(entry->planet));
        kills_line(L, KILLS[entry->slot], line);
        LVL(L, FontPrintCenter, PrintFn)(width / 2, height - STATS_MARGIN - 14, COLOUR_GOLD, line, -1);
    }
    LVL(L, DoGifPaging, VoidFn)();
    return 2;
}

/* Kept clear inside the box on each side. The picture's file holds it already fitted to what is left (see
 * PICTURE_ASPECT in tools/gen_monsterpedia.py), stretched over its square texture. */
#define PICTURE_MARGIN  14

static s32 picture_draw(MenuScreen *box)
{
    s32 L = pause_level;
    s32 width = box->width;
    s32 height = box->height;
    s32 pixels;
    u64 tex;

    if (load_state != LOAD_DONE || shown_entry() == 0) {
        return 1;
    }
    pixels = ((const struct Index *)index_buffer)->picture_size;
    LVL(L, SetupGifPaging, GifFn)(0);
    tex = LVL(L, load_texture_file, TextureFn)(picture_buffer);
    LVL(L, DrawTexturedQuad, QuadFn)(PICTURE_MARGIN, PICTURE_MARGIN, width - 2 * PICTURE_MARGIN,
                                     height - 2 * PICTURE_MARGIN, 0, 0, pixels, pixels, 0x80808080u, tex);
    LVL(L, DoGifPaging, VoidFn)();
    return 2;
}

static s32 name_draw(MenuScreen *box)
{
    s32 L = pause_level;
    const struct Entry *entry = shown_entry();
    LVL(L, SetupGifPaging, GifFn)(0);
    if (entry != 0) {
        LVL(L, FontPrintCenterLarge, PrintFn)(box->width / 2, box->height / 2 - 8, COLOUR_TEXT, entry_string(entry->name), -1);
    }
    LVL(L, DoGifPaging, VoidFn)();
    return 2;
}

#define TEXT_MARGIN     6
#define TEXT_LINE       16
#define SCROLL_STEP     3           /* sixteenths of a pixel a frame, the menu labels' speed */
#define SCROLL_GAP      3           /* empty lines between the text's end and its next round */

/* The description, wrapped to the box. A text taller than the box scrolls as the menus' own labels do (the
 * Help pages' descriptions, draw_menu_label): upwards without a rest, the text following itself after a gap, at
 * their speed. Like theirs it first shows half the box down, which gives the eye a start on it. */
static s32 text_draw(MenuScreen *box)
{
    s32 L = pause_level;
    const struct Entry *entry = shown_entry();
    WindowFn print = LVL(L, font_print_window_regular, WindowFn);
    const char *words = 0;
    TextWindow window;
    s32 room = box->height - 2 * TEXT_MARGIN;
    s32 scroll, span;

    if (entry != 0) {
        words = entry_string(entry->text);
    } else if (load_state == LOAD_PICTURE && listed_count == 0) {
        words = text(L, EE_TEXT_MP_NONE);
    }
    LVL(L, SetupGifPaging, GifFn)(0);
    if (words != 0) {
        window.top = TEXT_MARGIN;
        window.bottom = (s16)(box->height - TEXT_MARGIN);
        window.left = TEXT_MARGIN;
        window.right = (s16)(box->width - TEXT_MARGIN);
        window.anchor_x = TEXT_MARGIN;
        window.anchor_y = TEXT_MARGIN;
        window.measured_width = 0;
        window.rendered_height = 0;
        window.line_advance = TEXT_LINE;
        window.flags = WINDOW_MEASURE;
        window.sub_x = 0;
        window.sub_y = 0;
        print(&window, COLOUR_TEXT, words, -1);
        window.flags = 0;
        if (window.rendered_height <= room) {
            print(&window, COLOUR_TEXT, words, -1);
        } else {
            span = (window.rendered_height + SCROLL_GAP * TEXT_LINE) * 16;
            scroll = text_frames * SCROLL_STEP - box->height * 8;
            if (scroll >= span) {
                scroll %= span;
            }
            window.anchor_y = (s16)(TEXT_MARGIN - (scroll >> 4));
            window.sub_y = (s16)-(scroll & 0xF);
            print(&window, COLOUR_TEXT, words, -1);
            window.anchor_y = (s16)(window.anchor_y + span / 16);
            print(&window, COLOUR_TEXT, words, -1);
        }
    }
    LVL(L, DoGifPaging, VoidFn)();
    return 2;
}

static s32 keys_draw(MenuScreen *box)
{
    s32 L = pause_level;
    PrintFn print = LVL(L, FontPrintLarge, PrintFn);
    s32 x = box->width * 22 / 100;
    s32 row = box->height / 4;

    LVL(L, SetupGifPaging, GifFn)(0);
    if (listed_count > 1) {
        print(x, row - 10, COLOUR_TEXT, text(L, EE_TEXT_MP_PREVIOUS), -1);
        print(x, 2 * row - 10, COLOUR_TEXT, text(L, EE_TEXT_MP_NEXT), -1);
    }
    print(x, 3 * row - 10, COLOUR_TEXT, text(L, TEXT_EXIT), -1);
    LVL(L, DoGifPaging, VoidFn)();
    return 2;
}

/* The Help page's picture box streams the selected row's picture (update_menu_resource_stream): a step of its
 * update starts a read of that row's entry into one of its two buffers, or ends the read it waits for. Its
 * packed flag makes a read land at the buffer's end and be decompressed to its start when it ends, which is
 * right for the game's pictures and not for the Monsterpedia's, stored as it is drawn. So each step runs with
 * the flag as the picture it concerns needs it: the one whose read it waits for (states 1 and 5 read into the
 * first buffer, 3 into the second), otherwise the selected row's, the one a read would start for. */
static s32 image_update(MenuScreen *image)
{
    struct MenuStreamData *stream = &image->data.stream;
    const MenuScreen *list = (const MenuScreen *)ee_exe_data(pause_level, HELP_LIST);
    s32 picture = list->data.list.selected;
    if (stream->state == 1 || stream->state == 5) {
        picture = stream->loaded_entry[0];
    } else if (stream->state == 3) {
        picture = stream->loaded_entry[1];
    }
    if (picture == OWN_ROW) {
        stream->flags &= ~STREAM_PACKED;
    } else {
        stream->flags |= STREAM_PACKED;
    }
    return retail_image_update(image);
}

/* --- the page and its row ---------------------------------------------------------------------------------- */

static void copy_words(void *to, const void *from, s32 count)
{
    s32 k;
    for (k = 0; k < count; k++) {
        ((u32 *)to)[k] = ((const u32 *)from)[k];
    }
}

static void build_page(s32 L)
{
    static const ScreenFn draws[BOXES] = { 0, stats_draw, picture_draw, name_draw, text_draw, keys_draw };
    s32 k;
    copy_words(&page, (const void *)ee_exe_data(L, HELP_PAGE), sizeof(MenuPage) / 4);
    for (k = 0; k < BOXES; k++) {
        page.moby_anims[k] = box_sequences[k];
        page.screens[k] = &boxes[k];
        if (draws[k] != 0) {
            boxes[k].update = 0;
            boxes[k].draw = draws[k];
            boxes[k].enter = 0;
            boxes[k].leave = 0;
            boxes[k].flags = 0;
        }
    }
    for (k = BOXES; k < 14; k++) {
        page.moby_anims[k] = k;                 /* parked, as on the Skill Points page */
        page.screens[k] = 0;
    }
    copy_words(&boxes[BOX_TITLE], (const void *)ee_exe_data(L, TITLE_LABEL), LABEL_WORDS);
    boxes[BOX_TITLE].data.label.text_id = EE_TEXT_MONSTERPEDIA;
    boxes[BOX_TEXT].update = page_update;
    boxes[BOX_PICTURE].enter = page_enter;
    boxes[BOX_PICTURE].leave = page_leave;
    page.back = (MenuPage *)ee_exe_data(L, HELP_PAGE);
    page.state = PAGE_STATE;
    page.focus = &boxes[BOX_TEXT];
    page.pending_focus = 0;
    page.confirmed = 0;
}

/* The pause menu opening in level L: the panels are not made yet. */
void ee_monsterpedia_pause_open(s32 L)
{
    pause_level = L;
    row_due = L < FE_BOOT && ee_monsterpedia_sector != 0;
}

/* Each frame the pause menu's front page shows in level L (the draw of its first row, src/goodies.c), which is
 * before the Help page can open and once the panels exist: after the menu opened, the six boxes' sequences,
 * the page, and the Help list, label and picture on the copies with the Monsterpedia's row. */
void ee_monsterpedia_pause_frame(s32 L)
{
    const MenuPage *help;
    MenuScreen *list, *label, *image;
    const struct MenuTextItem *items;
    const MenuStreamEntry *pictures = (const MenuStreamEntry *)EE_HELP_SS;
    const s32 *texts;
    s32 k, count, from;

    if (!row_due || L != pause_level) {
        return;
    }
    help = (const MenuPage *)ee_exe_data(L, HELP_PAGE);
    for (k = 0; k < BOXES; k++) {
        if (!ee_pause_panel(L, k, box_sequences[k], help->moby_anims[k], PANEL_SHAPE, box_places[k])) {
            return;
        }
    }
    build_page(L);

    list = (MenuScreen *)ee_exe_data(L, HELP_LIST);
    label = (MenuScreen *)ee_exe_data(L, HELP_LABEL);
    image = (MenuScreen *)ee_exe_data(L, HELP_IMAGE);
    items = (const struct MenuTextItem *)ee_exe_data(L, HELP_ITEMS);
    texts = (const s32 *)ee_exe_data(L, HELP_TEXTS);
    for (count = 0; count < HELP_ROWS && items[count].text != 0; count++) {
    }
    for (from = 0; from < count; from++) {
        k = from < OWN_ROW ? from : from + 1;
        rows[k] = items[from];
        row_texts[k] = texts[from];
        row_pictures[k] = pictures[from];
    }
    rows[OWN_ROW].text = EE_TEXT_MONSTERPEDIA;
    rows[OWN_ROW].action = ACTION_OPEN;
    rows[OWN_ROW].param.value = (s32)&page;
    rows[OWN_ROW].subtext = 0;
    rows[OWN_ROW].fade_timer = 0;
    row_texts[OWN_ROW] = EE_TEXT_MONSTERPEDIA_INFO;
    row_pictures[OWN_ROW].sector = (s32)ee_monsterpedia_sector + ee_monsterpedia_row_picture;
    row_pictures[OWN_ROW].sector_count = ee_monsterpedia_picture_sectors;
    rows[count + 1].text = 0;
    row_texts[count + 1] = 0;
    list->data.list.items = rows;
    label->data.label.text_id = (s32)row_texts;
    image->data.stream.entries = row_pictures;
    if (image->update != image_update) {
        retail_image_update = image->update;
        image->update = image_update;
    }
    row_due = 0;
}
