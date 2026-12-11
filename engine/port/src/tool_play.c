/* yt2p-play: the B2 boundary demo.  Boots the scripted start-up sequence
 * (Webfoot logo, story cutscene, attract pictures, menu) with the port
 * engine, then runs the menu loop: character creation and the roster are
 * live slices (persisted to CURGAME); embark prints a marker
 * until its slice lands; presents everything over the folder link, and
 * answers input, ticks and the palette rotation on the engine side of
 * protocol v0.
 *
 *   yt2p-play DIR [--scene N] [--cursor X,Y] [--frames N] [--tick-ms N]
 *       [--spelltext] [--no-intro] [--pin-dos-time N]
 *
 * Native invocation is yt2p-play DIR: B1 compatibility switches
 * (/B /W /NOM /NOS /P) are accepted and scanned per fn_07010, but
 * /B is not mandatory, and with neither SOUND nor BLASTER set the
 * boot decision synthesizes the canonical sound env (see
 * yt2_boot_sound_decide). Explicit SOUND/BLASTER values and the
 * /NOM /NOS masks are honored either way.
 *
 * --spelltext reads the F3 detail EFFECT lines live from WORLD.DAT (files
 * 6+7) instead of the frozen vanilla bytes, so a spelltext-patched world
 * (tools/yt2_spelltext.py) shows its descriptions.  --no-intro skips the
 * start-up sequence and opens the scene demo directly.
 *
 * YT2_MODE=enhanced resumes past the intro when DIR holds prior state
 * (any save slot: session plus the in-game menu; lone CURGAME: a
 * fresh party at the title, CURGAME never read like vanilla);
 * unset (or anything else) boots vanilla.  The daily driver
 * (tools/play-port.sh) and port bundles export enhanced.
 *
 * DIR holds WORLD.DAT and PICTURES.VGA; OUTPUT.BIN is created there and
 * INPUT.BIN is followed there.  During the intro, ESC skips the cutscene
 * and attract to the menu; in the menu the letter keys (C/A/E/R/I) and
 * clicks select, Enter toggles the music, Q quits.  C opens character
 * creation and A the roster; E/R are unported and return to the menu.
 * --no-intro skips the menu loop and opens the scene demo instead.
 * There, keys 1-6
 * switch scenes (help, catalog, overhead map, title, menu, monsters);
 * F1-F6, arrows, PgDn/PgUp, Enter and ESC work as in the game (F3 opens
 * the spells, F4 the class list, Enter a line's spells, F5 the categories,
 * Enter a category's items, F6 the walkthrough, Enter on the monsters a
 * monster's statistics), the mouse moves the hand cursor, Q quits.  ESC
 * from a list or detail returns to the previous demo scene; the game
 * itself returns to gameplay, which the demo has no scene for yet.
 * Watch with the companion client:
 *
 *   dotnet build/client/bin/Release/net11.0/Yt2Client.dll \
 *       --follow DIR/OUTPUT.BIN --input DIR/INPUT.BIN
 */

#include "yt2/boot.h"
#include "yt2/music.h"
#include "yt2/ingamemenu.h"
#include "yt2/catalog.h"
#include "yt2/classes.h"
#include "yt2/clock.h"
#include "yt2/combat.h"
#include "yt2/cluebook.h"
#include "yt2/create.h"
#include "yt2/cursor.h"
#include "yt2/file.h"
#include "yt2/savefile.h"
#include "yt2/intro.h"
#include "yt2/items.h"
#include "yt2/lists.h"
#include "yt2/mapview.h"
#include "yt2/titlemenu.h"
#include "yt2/monster_detail.h"
#include "yt2/monsters.h"
#include "yt2/palette.h"
#include "yt2/pictures.h"
#include "yt2/present.h"
#include "yt2/protocol.h"
#include "yt2/item_detail.h"
#include "yt2/room.h"
#include "yt2/spell_detail.h"
#include "yt2/spells.h"
#include "yt2/text.h"
#include "yt2/surface.h"
#include "yt2/transport.h"
#include "yt2/walkthrough.h"
#include "yt2/world.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PLAY_WIDTH 320u
#define PLAY_HEIGHT 200u
#define PLAY_TICK_MS 55u
#define PLAY_ROTATION_TICKS 5u
#define PLAY_SCENES 15u

typedef struct play_options {
    unsigned int scene;
    int cursor_x;
    int cursor_y;
    unsigned int frames;
    unsigned int tick_ms;
    int pin_time_on;
    uint16_t pin_time;
    int spelltext;
    int no_intro;
    int no_flag_w;
    yt2_boot_switches switches; /* B1 /B /W /P /NOM /NOS tokens */
} play_options;

typedef struct play_state {
    yt2_pictures pictures;
    yt2_world world;
    yt2_monsters monsters;
    yt2_spells spells;
    yt2_classes classes;
    yt2_items items;
    yt2_walkthrough walk;
    yt2_surface surface;
    yt2_surface vbe;
    int have_vbe;
    yt2_palette palette;
    uint8_t anim_base[YT2_WORLD_ANIM_SIZE];
    unsigned int scene;
    unsigned int selected;
    unsigned int monster_selected;
    unsigned int spell_selected;
    unsigned int class_selected;
    unsigned int detail_class;
    unsigned int detail_selected;
    unsigned int spell_detail_index;
    int spell_detail_f4;
    unsigned int item_selected;
    unsigned int item_detail_cat;
    unsigned int item_detail_selected;
    unsigned int item_page_cat;
    unsigned int item_page_rank;
    unsigned int item_page_plus;
    unsigned int walk_selected;
    unsigned int detail_tick;
    /* Overhead-map legend selection (-1: none shown). */
    int legend_line;
    unsigned int legend_map;
    /* Guest ticks since start; the double-click latch below runs on it. */
    unsigned int tick;
    unsigned int last_press_tick;
    int have_last_press;
    /* Press latch (B1's 6-tick poll): a release inside 6 ticks
       clicks at the press position; past 6 ticks it holds
       there instead (a held portrait opens the stat sheet).
       Exactly one fires per press. */
    unsigned int hold_tick;
    int hold_x;
    int hold_y;
    int have_hold;
    int hold_fired;
    /* Right press latch: same exclusivity; a held strip press
       opens or closes the pack UI. */
    unsigned int hold_ticks;
    unsigned int rhold_tick;
    int rhold_x;
    int rhold_y;
    int have_rhold;
    int rhold_fired;
    /* Stale press the original re-fires on the tick after a double-click. */
    int phantom_pending;
    unsigned int phantom_tick;
    int phantom_x;
    int phantom_y;
    int press_this_tick;
    /* Type-ahead ring: the original drains one key per frame from the BIOS
       ring, so a burst of keys steps visibly instead of coalescing. */
    yt2_input_event key_queue[15];
    unsigned int key_count;
    int cursor_x;
    int cursor_y;
    yt2_surface frame; /* session present copy (cursor composites here) */
    int have_frame;
    int spelltext;
    unsigned int rotation_countdown;
    unsigned int rotation_phase;
    int hello_sent;
    /* Creation/roster/explore sessions and the in-game menu (the demo never touches these). */
    int session_mode; /* 0: demo, 1: create, 2: roster, 3: explore, 4: in-game menu */
    yt2_create create;
    yt2_roster roster;
    yt2_room room;
    yt2_combat combat;
    int have_combat;
    yt2_ingamemenu ingamemenu;
    yt2_ingamemenu_slot ingamemenu_slots[YT2_INGAMEMENU_SLOTS];
    int ingamemenu_scanned;
    int ingametitlemenu_requested; /* explore D: run the in-game menu nested */
    int ingamemenu_formal; /* formal D: mask 0x5E + combat wide clear */
    int titlemenu_requested; /* N: unwind to the title menu loop */
    int map_open; /* M/W: modal overhead map (fn_0CE82/fn_123E9) */
    int map_parchment; /* W: fn_123E9 parchment instead of fn_1217B */
    int help_open; /* F8 clue-book browser (fn_00952) over the session */
    yt2_music music; /* SBFMDRV sequencer (fn_PlayMusic/fn_MusicService) */
    yt2_boot_sound sound; /* boot env decision (fn_SoundInit) */
    yt2_boot_switches switches; /* B1 /NOM /NOS masks */
    unsigned int music_id_seen; /* party v_94A1 snapshot at last tick */
    unsigned int music_hdr54_seen; /* party v_94A3 snapshot at last tick */
    unsigned int sector_music_seen; /* last fn_1591E sector track played */
    unsigned int sector_index_seen; /* v_0C42 snapshot at last tick */
    int help_from_menu; /* opened over the D-menu: restore on close */
    int help_restore_frame; /* opened over create/roster: frame restore */
    int have_help_click;
    unsigned int help_click_tick;
    int help_click_x;
    int help_click_y;
    unsigned int help_click_scene;
    yt2_ingamemenu help_saved_menu;
    uint8_t help_saved_frame[PLAY_WIDTH * PLAY_HEIGHT];
    unsigned int map_id; /* M=30, W=31 (B1 fixed) */
    yt2_save save;
    int have_save;
    char save_path[1024];
    char game_dir[1024];
    /* No party copy: assigned[] lives in save.party (header 0x1EC)
       and party_ok is derived from its sum at embark (fn_0D36C). */
    /* Live session I/O for the explore present callback. */
    yt2_folder_out *session_out;
    yt2_presenter *session_presenter;
    unsigned int *session_presented;
    int pin_time_on;
    uint16_t pin_time;
    unsigned int create_sfx_seen;
    unsigned int roster_sfx_seen;
    unsigned int ingamemenu_sfx_seen;
    unsigned int combat_sfx_seen;
} play_state;

/* IBM set-1 scancodes of the clue-book keys. */
#define PLAY_SCAN_ESC 0x01u
#define PLAY_SCAN_ENTER 0x1Cu
#define PLAY_SCAN_BS 0x0Eu
#define PLAY_SCAN_F1 0x3Bu
#define PLAY_SCAN_F2 0x3Cu
#define PLAY_SCAN_F3 0x3Du
#define PLAY_SCAN_F4 0x3Eu
#define PLAY_SCAN_F5 0x3Fu
#define PLAY_SCAN_F6 0x40u
#define PLAY_SCAN_F8 0x42u
#define PLAY_SCAN_PGUP 0x49u
#define PLAY_SCAN_PGDN 0x51u
#define PLAY_SCAN_UP 0x48u
#define PLAY_SCAN_DOWN 0x50u
#define PLAY_SCAN_LEFT 0x4Bu
#define PLAY_SCAN_RIGHT 0x4Du

static int parse_unsigned(const char *text, unsigned int *value)
{
    char *end;
    unsigned long parsed;

    if (text == NULL || text[0] == '\0') {
        return 0;
    }
    parsed = strtoul(text, &end, 0);
    if (*end != '\0' || parsed > 0xFFFFFFFFul) {
        return 0;
    }
    *value = (unsigned int)parsed;
    return 1;
}

static int parse_options(int argc, char **argv, play_options *options)
{
    options->scene = 1u;
    options->cursor_x = 160;
    options->cursor_y = 100;
    options->frames = 0u;
    options->tick_ms = PLAY_TICK_MS;
    options->pin_time_on = 0;
    options->pin_time = 0u;
    options->spelltext = 0;
    options->no_intro = 0;
    options->no_flag_w = 0;
    memset(&options->switches, 0, sizeof(options->switches));
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc) {
            if (!parse_unsigned(argv[++i], &options->scene) ||
                options->scene >= PLAY_SCENES) {
                fprintf(stderr, "yt2p-play: bad --scene (0..14)\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--cursor") == 0 && i + 1 < argc) {
            char *comma = strchr(argv[++i], ',');

            if (comma == NULL) {
                fprintf(stderr, "yt2p-play: --cursor needs X,Y\n");
                return 0;
            }
            *comma = '\0';
            options->cursor_x = atoi(argv[i]);
            options->cursor_y = atoi(comma + 1);
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            if (!parse_unsigned(argv[++i], &options->frames) ||
                options->frames == 0u) {
                fprintf(stderr, "yt2p-play: bad --frames\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--tick-ms") == 0 && i + 1 < argc) {
            if (!parse_unsigned(argv[++i], &options->tick_ms) ||
                options->tick_ms == 0u || options->tick_ms > 0xFFFFu) {
                fprintf(stderr, "yt2p-play: bad --tick-ms\n");
                return 0;
            }
        } else if (strcmp(argv[i], "--pin-dos-time") == 0 && i + 1 < argc) {
            unsigned int pin;

            if (!parse_unsigned(argv[++i], &pin)) {
                fprintf(stderr, "yt2p-play: bad --pin-dos-time\n");
                return 0;
            }
            /* B1's --pin-dos-time answers int 21h AH=2Ch, so the
               clock-seeded RNG starts from this low word. */
            options->pin_time_on = 1;
            options->pin_time = (uint16_t)pin;
        } else if (strcmp(argv[i], "--spelltext") == 0) {
            options->spelltext = 1;
        } else if (strcmp(argv[i], "--no-intro") == 0) {
            options->no_intro = 1;
        } else if (strcmp(argv[i], "--no-flag-w") == 0) {
            options->no_flag_w = 1;
        } else if (argv[i][0] == '/') {
            /* B1 switch token (fn_07010 tail scan, per-token). */
            yt2_boot_switches_scan(argv[i], strlen(argv[i]),
                                   &options->switches);
        } else {
            fprintf(stderr, "yt2p-play: unknown argument %s\n", argv[i]);
            return 0;
        }
    }
    return 1;
}

static int render_scene(play_state *state)
{
    const yt2_palette *base;
    int ok = YT2_STATUS_ERROR;

    switch (state->scene) {
    case 0:
        ok = yt2_cluebook_render(&state->surface, &state->pictures);
        break;
    case 1:
        ok = yt2_catalog_render(&state->surface, &state->pictures,
                                &state->world,
                                yt2_catalog_map(state->selected));
        break;
    case 2: {
        unsigned int map = yt2_catalog_map(state->selected);

        ok = yt2_map_view_render(&state->surface, &state->world,
                                 &state->pictures, map);
        if (ok == YT2_STATUS_OK && state->legend_line >= 0 &&
            state->legend_map == map) {
            ok = yt2_map_view_draw_legend(&state->surface, &state->pictures,
                                          &state->world,
                                          (unsigned int)state->legend_line);
        }
        break;
    }
    case 3:
        ok = yt2_boot_render(&state->surface, &state->pictures,
                             YT2_BOOT_TITLE);
        break;
    case 4:
        ok = yt2_boot_render(&state->surface, &state->pictures,
                             YT2_BOOT_MENU);
        break;
    case 5:
        ok = yt2_monsters_render(&state->surface, &state->pictures,
                                 &state->monsters, state->monster_selected);
        break;
    case 6:
        ok = yt2_spells_render(&state->surface, &state->pictures,
                               &state->spells, state->spell_selected);
        break;
    case 7:
        ok = yt2_classes_render_list(&state->surface, &state->pictures,
                                     &state->classes, state->class_selected);
        break;
    case 8:
        ok = yt2_classes_render_detail(&state->surface, &state->pictures,
                                       &state->classes, state->detail_class,
                                       state->detail_selected);
        break;
    case 9:
        ok = yt2_items_render_list(&state->surface, &state->pictures,
                                   state->item_selected);
        break;
    case 10:
        if (state->item_detail_cat == YT2_ITEMS_ATTRIBUTE) {
            ok = yt2_items_render_attribute(&state->surface,
                                            &state->pictures);
        } else if (state->item_detail_cat == YT2_ITEMS_TRANSPORT) {
            ok = yt2_items_render_transport(&state->surface,
                                            &state->pictures);
        } else {
            ok = yt2_items_render_detail(&state->surface, &state->pictures,
                                         &state->items, state->item_detail_cat,
                                         state->item_detail_selected);
        }
        break;
    case 11:
        ok = yt2_walkthrough_render(&state->surface, &state->pictures,
                                    &state->walk, state->walk_selected);
        break;
    case 14: {
        unsigned int file;

        if (yt2_items_member_file(&state->items, state->item_page_cat,
                                  state->item_page_rank,
                                  &file) == YT2_STATUS_OK) {
            ok = yt2_item_page_render(&state->surface, &state->pictures,
                                      &state->items, file,
                                      state->item_page_cat,
                                      state->item_page_plus);
        } else {
            ok = YT2_STATUS_ERROR;
        }
        break;
    }
    case 13:
        if (state->spelltext) {
            ok = yt2_spell_detail_render_index_world(
                &state->surface, &state->pictures, &state->spells,
                state->spell_detail_index, state->spell_detail_f4);
        } else {
            ok = yt2_spell_detail_render_index(
                &state->surface, &state->pictures, &state->spells,
                state->spell_detail_index, state->spell_detail_f4);
        }
        break;
    case 12:
        ok = yt2_monster_detail_render(
            &state->surface, &state->pictures, &state->monsters,
            state->monster_selected,
            yt2_monster_detail_phase(&state->monsters,
                                     state->monster_selected,
                                     state->detail_tick));
        break;
    default:
        return YT2_STATUS_ERROR;
    }
    if (ok != YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    base = yt2_world_palette(&state->world, 0u);
    if (base == NULL) {
        return YT2_STATUS_ERROR;
    }
    state->palette = *base;
    if (yt2_palette_rotate(&state->palette, state->anim_base,
                           state->rotation_phase) != YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    if (state->help_open) {
        /* Session presents overlay the HAND cursor (fn_04FD9);
           the demo loop bakes it into the surface instead. */
        return YT2_STATUS_OK;
    }
    return yt2_cursor_draw(&state->surface, &state->pictures, YT2_CURSOR_HAND,
                           state->cursor_x, state->cursor_y);
}

static void play_key(play_state *state, const yt2_input_event *event,
                      int *dirty, int *running)
{
    unsigned int list_count;
    unsigned int *selected;
    int in_list;

    if (event->down != 1) {
        return;
    }
    if (state->scene == 5u) {
        selected = &state->monster_selected;
        list_count = YT2_MONSTERS_COUNT;
    } else if (state->scene == 6u) {
        selected = &state->spell_selected;
        list_count = YT2_SPELLS_COUNT;
    } else if (state->scene == 7u) {
        selected = &state->class_selected;
        list_count = YT2_CLASSES_COUNT;
    } else if (state->scene == 8u) {
        selected = &state->detail_selected;
        list_count =
            yt2_class_count(&state->classes, state->detail_class);
    } else if (state->scene == 9u) {
        selected = &state->item_selected;
        list_count = YT2_ITEMS_CATEGORIES;
    } else if (state->scene == 10u) {
        selected = &state->item_detail_selected;
        list_count = yt2_items_category_count(state->item_detail_cat);
    } else {
        selected = &state->selected;
        list_count = yt2_catalog_count();
    }
    in_list = state->scene == 1u || state->scene == 5u ||
              state->scene == 6u || state->scene == 7u ||
              state->scene == 8u || state->scene == 9u ||
              state->scene == 10u;
    if (event->scancode == PLAY_SCAN_DOWN && in_list &&
        *selected + 1u < list_count) {
        (*selected)++;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_UP && in_list && *selected > 0u) {
        (*selected)--;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_PGDN && state->scene == 11u &&
               state->walk_selected + 1u < YT2_WALKTHROUGH_PAGES) {
        state->walk_selected++;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_PGUP && state->scene == 11u &&
               state->walk_selected > 0u) {
        state->walk_selected--;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 1u) {
        state->legend_line = -1;
        state->scene = 2u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 6u) {
        state->spell_detail_index =
            state->spells.order[state->spell_selected];
        state->spell_detail_f4 = 0;
        state->scene = 13u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 8u) {
        state->spell_detail_index = state->classes.members
            [state->detail_class][state->detail_selected];
        state->spell_detail_f4 = 1;
        state->scene = 13u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 5u) {
        state->detail_tick = 0u;
        state->scene = 12u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 7u) {
        state->detail_class = state->class_selected;
        state->detail_selected = 0u;
        state->scene = 8u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 9u) {
        state->item_detail_cat = state->item_selected;
        state->item_detail_selected = 0u;
        state->scene = 10u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ENTER && state->scene == 10u &&
               yt2_items_category_count(state->item_detail_cat) > 0u) {
        state->item_page_cat = state->item_detail_cat;
        state->item_page_rank = state->item_detail_selected;
        state->item_page_plus = 0u;
        state->scene = 14u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_ESC) {
        if (state->scene == 2u) {
            state->scene = 1u;
            *dirty = 1;
        } else if (state->scene == 8u) {
            state->scene = 7u;
            *dirty = 1;
        } else if (state->scene == 10u) {
            state->scene = 9u;
            *dirty = 1;
        } else if (state->scene == 12u) {
            state->scene = 5u;
            *dirty = 1;
        } else if (state->scene == 13u) {
            state->scene = state->spell_detail_f4 ? 8u : 6u;
            *dirty = 1;
        } else if (state->scene == 14u) {
            state->scene = 10u;
            *dirty = 1;
        } else if (state->scene == 1u || state->scene == 5u ||
                   state->scene == 6u || state->scene == 7u ||
                   state->scene == 9u || state->scene == 11u) {
            state->scene = 0u;
            *dirty = 1;
        }
    } else if (event->scancode == PLAY_SCAN_F1) {
        state->scene = 1u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_F2) {
        state->scene = 5u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_F3) {
        state->scene = 6u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_F4) {
        state->scene = 7u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_F5) {
        state->scene = 9u;
        *dirty = 1;
    } else if (event->scancode == PLAY_SCAN_F6) {
        state->scene = 11u;
        *dirty = 1;
    } else if (event->ascii >= '1' && event->ascii <= '6') {
        unsigned int scene = (unsigned int)(event->ascii - '1');

        if (scene == 2u) {
            state->legend_line = -1;
        }
        state->scene = scene;
        *dirty = 1;
    } else if (event->ascii == 'q' || event->ascii == 'Q') {
        *running = 0;
    }
}

/* MORE paging steps (verified on the original: down one window, clamped). */
#define PLAY_MORE_STEP YT2_LIST_VISIBLE_ROWS

/* MORE hit rects (asm table 6966h, inclusive): up x39..147,
   down x171..280, y167..173. */
#define PLAY_MORE_UP_X0 39
#define PLAY_MORE_UP_X1 147
#define PLAY_MORE_DOWN_X0 171
#define PLAY_MORE_DOWN_X1 280
#define PLAY_MORE_Y0 167
#define PLAY_MORE_Y1 173

/* Double-click window in ticks (the original's 6-tick poll delay). */
#define PLAY_DOUBLE_CLICK_TICKS 6u

static unsigned int play_sel(const play_state *state);

static unsigned int play_count(play_state *state)
{
    if (state->scene == 5u) {
        return YT2_MONSTERS_COUNT;
    }
    if (state->scene == 6u) {
        return YT2_SPELLS_COUNT;
    }
    if (state->scene == 7u) {
        return YT2_CLASSES_COUNT;
    }
    if (state->scene == 8u) {
        return yt2_class_count(&state->classes, state->detail_class);
    }
    if (state->scene == 9u) {
        return YT2_ITEMS_CATEGORIES;
    }
    if (state->scene == 10u) {
        return yt2_items_category_count(state->item_detail_cat);
    }
    return yt2_catalog_count();
}

static void play_set_sel(play_state *state, unsigned int value)
{
    if (state->scene == 5u) {
        state->monster_selected = value;
    } else if (state->scene == 6u) {
        state->spell_selected = value;
    } else if (state->scene == 7u) {
        state->class_selected = value;
    } else if (state->scene == 8u) {
        state->detail_selected = value;
    } else if (state->scene == 9u) {
        state->item_selected = value;
    } else if (state->scene == 10u) {
        state->item_detail_selected = value;
    } else {
        state->selected = value;
    }
}

/* -1: MORE-up zone, +1: MORE-down zone, 0: elsewhere.  Mirrors draw_more. */
static int play_more_at(play_state *state, int x, int y)
{
    unsigned int count;
    unsigned int start;

    if (state->scene == 11u) {
        if (y < PLAY_MORE_Y0 || y > PLAY_MORE_Y1) {
            return 0;
        }
        if (x >= PLAY_MORE_UP_X0 && x <= PLAY_MORE_UP_X1 &&
            state->walk_selected > 0u) {
            return -1;
        }
        if (x >= PLAY_MORE_DOWN_X0 && x <= PLAY_MORE_DOWN_X1 &&
            state->walk_selected + 1u < YT2_WALKTHROUGH_PAGES) {
            return 1;
        }
        return 0;
    }
    if (state->scene != 1u && state->scene != 5u && state->scene != 6u &&
        state->scene != 8u && state->scene != 10u) {
        return 0;
    }
    count = play_count(state);
    if (count <= YT2_LIST_VISIBLE_ROWS) {
        return 0;
    }
    if (y < PLAY_MORE_Y0 || y > PLAY_MORE_Y1) {
        return 0;
    }
    start = play_sel(state) / YT2_LIST_VISIBLE_ROWS * YT2_LIST_VISIBLE_ROWS;
    if (x >= PLAY_MORE_UP_X0 && x <= PLAY_MORE_UP_X1 && start > 0u) {
        return -1;
    }
    if (x >= PLAY_MORE_DOWN_X0 && x <= PLAY_MORE_DOWN_X1 &&
        start + YT2_LIST_VISIBLE_ROWS < count) {
        return 1;
    }
    return 0;
}

/* Open whatever Enter would open on the row under (x, y), if anything. */
static void play_open_at(play_state *state, int x, int y, int *dirty)
{
    unsigned int current;
    unsigned int count;
    unsigned int start;
    unsigned int row;

    if (state->scene != 1u && state->scene != 5u && state->scene != 6u &&
        state->scene != 7u && state->scene != 8u && state->scene != 9u &&
        state->scene != 10u) {
        return;
    }
    if (x < YT2_LIST_X || x > 279 || y < YT2_LIST_Y ||
        (y - YT2_LIST_Y) % YT2_LIST_STEP > 5) {
        return;
    }
    current = play_sel(state);
    count = play_count(state);
    start = current / YT2_LIST_VISIBLE_ROWS * YT2_LIST_VISIBLE_ROWS;
    row = (unsigned int)(y - YT2_LIST_Y) / (unsigned int)YT2_LIST_STEP;
    if (row >= YT2_LIST_VISIBLE_ROWS || start + row >= count) {
        return;
    }
    play_set_sel(state, start + row);
    if (state->scene == 1u) {
        state->legend_line = -1;
        state->scene = 2u;
        *dirty = 1;
    } else if (state->scene == 5u) {
        state->detail_tick = 0u;
        state->scene = 12u;
        *dirty = 1;
    } else if (state->scene == 6u) {
        state->spell_detail_index =
            state->spells.order[state->spell_selected];
        state->spell_detail_f4 = 0;
        state->scene = 13u;
        *dirty = 1;
    } else if (state->scene == 8u) {
        state->spell_detail_index = state->classes.members
            [state->detail_class][state->detail_selected];
        state->spell_detail_f4 = 1;
        state->scene = 13u;
        *dirty = 1;
    } else if (state->scene == 7u) {
        state->detail_class = state->class_selected;
        state->detail_selected = 0u;
        state->scene = 8u;
        *dirty = 1;
    } else if (state->scene == 9u) {
        state->item_detail_cat = state->item_selected;
        state->item_detail_selected = 0u;
        state->scene = 10u;
        *dirty = 1;
    } else if (state->scene == 10u &&
               yt2_items_category_count(state->item_detail_cat) > 0u) {
        state->item_page_cat = state->item_detail_cat;
        state->item_page_rank = state->item_detail_selected;
        state->item_page_plus = 0u;
        state->scene = 14u;
        *dirty = 1;
    }
}

static unsigned int play_sel(const play_state *state)
{
    if (state->scene == 5u) {
        return state->monster_selected;
    }
    if (state->scene == 6u) {
        return state->spell_selected;
    }
    if (state->scene == 7u) {
        return state->class_selected;
    }
    if (state->scene == 8u) {
        return state->detail_selected;
    }
    if (state->scene == 9u) {
        return state->item_selected;
    }
    if (state->scene == 10u) {
        return state->item_detail_selected;
    }
    if (state->scene == 11u) {
        return state->walk_selected;
    }
    if (state->scene == 12u) {
        return state->monster_selected;
    }
    if (state->scene == 13u) {
        return state->spell_detail_index;
    }
    if (state->scene == 14u) {
        unsigned int file;

        if (yt2_items_member_file(&state->items, state->item_page_cat,
                                  state->item_page_rank,
                                  &file) == YT2_STATUS_OK) {
            return file;
        }
        return state->item_page_rank;
    }
    return state->selected;
}

static void clamp_cursor(play_state *state)
{
    if (state->cursor_x < 0) {
        state->cursor_x = 0;
    }
    if (state->cursor_y < 0) {
        state->cursor_y = 0;
    }
    if (state->cursor_x > (int)(PLAY_WIDTH - 1u)) {
        state->cursor_x = (int)(PLAY_WIDTH - 1u);
    }
    if (state->cursor_y > (int)(PLAY_HEIGHT - 1u)) {
        state->cursor_y = (int)(PLAY_HEIGHT - 1u);
    }
}

/* Single left press at (x, y): icons, footers, rows, MORE, legend. */
static void play_press_at(play_state *state, int x, int y, int *dirty,
                          int *running)
{
    /* Icon bar (the list pages share it): map opens the catalog, the
       person the monsters, the scroll the spells, the book the classes,
       the chest the items, the quill the walkthrough, EXIT quits. */
    if ((state->scene == 0u || state->scene == 1u || state->scene == 5u ||
         state->scene == 6u || state->scene == 7u || state->scene == 8u ||
         state->scene == 9u || state->scene == 10u || state->scene == 11u ||
         state->scene == 12u || state->scene == 13u ||
         state->scene == 14u) &&
        y >= YT2_LIST_ICON_Y &&
        y < YT2_LIST_ICON_Y + (int)YT2_LIST_ICON_SIZE) {
        int slot = (x - YT2_LIST_ICON_X) / YT2_LIST_ICON_STEP;

        if (x >= YT2_LIST_ICON_X && slot >= 0 &&
            slot < (int)YT2_LIST_ICON_COUNT &&
            (x - YT2_LIST_ICON_X) % YT2_LIST_ICON_STEP <
                (int)YT2_LIST_ICON_SIZE) {
            if (slot == 0) {
                state->scene = 1u;
                *dirty = 1;
            } else if (slot == 1) {
                state->scene = 5u;
                *dirty = 1;
            } else if (slot == 2) {
                state->scene = 6u;
                *dirty = 1;
            } else if (slot == 3) {
                state->scene = 7u;
                *dirty = 1;
            } else if (slot == 4) {
                state->scene = 9u;
                *dirty = 1;
            } else if (slot == 5) {
                state->scene = 11u;
                *dirty = 1;
            } else if (slot == (int)YT2_LIST_ICON_COUNT - 1) {
                *running = 0;
            }
        }
    }
    /* The detail footers return to their lists. */
    if (state->scene == 14u) {
        unsigned int file;
        unsigned int count;
        unsigned int box;

        /* +N boxes (sub_04573 hit zones). */
        if (yt2_items_member_file(&state->items, state->item_page_cat,
                                  state->item_page_rank,
                                  &file) == YT2_STATUS_OK) {
            count = yt2_item_plus_count(&state->items, file,
                                        state->item_page_cat);
            for (box = 0u; box < count; box++) {
                int x0 = 21 + (int)box * 26;

                if (x >= x0 && x <= x0 + 16 && y >= 141 && y <= 150 &&
                    state->item_page_plus != box) {
                    state->item_page_plus = box;
                    *dirty = 1;
                    return;
                }
            }
        }
    }
    if ((state->scene == 8u || state->scene == 10u || state->scene == 12u ||
         state->scene == 13u || state->scene == 14u) &&
        x >= 7 && x <= 55 && y >= 180 && y <= 195) {
        if (state->scene == 8u) {
            state->scene = 7u;
        } else if (state->scene == 10u) {
            state->scene = 9u;
        } else if (state->scene == 13u) {
            state->scene = state->spell_detail_f4 ? 8u : 6u;
        } else if (state->scene == 14u) {
            state->scene = 10u;
        } else {
            state->scene = 5u;
        }
        *dirty = 1;
    }
    /* List rows select by list position (x 40..279, 6-pixel bands). */
    if ((state->scene == 1u || state->scene == 5u || state->scene == 6u ||
         state->scene == 7u || state->scene == 8u || state->scene == 9u ||
         state->scene == 10u) &&
        x >= YT2_LIST_X && x <= 279 && y >= YT2_LIST_Y &&
        (y - YT2_LIST_Y) % YT2_LIST_STEP <= 5) {
        unsigned int current = play_sel(state);
        unsigned int count = play_count(state);
        unsigned int start = current / YT2_LIST_VISIBLE_ROWS *
                             YT2_LIST_VISIBLE_ROWS;
        unsigned int row = (unsigned int)(y - YT2_LIST_Y) /
                           (unsigned int)YT2_LIST_STEP;

        if (row < YT2_LIST_VISIBLE_ROWS && start + row < count) {
            play_set_sel(state, start + row);
            *dirty = 1;
        }
    }
    /* MORE arrows page the window by fourteen rows (one page on the
       walkthrough). */
    {
        int more = play_more_at(state, x, y);

        if (more != 0 && state->scene == 11u) {
            if (more < 0) {
                state->walk_selected--;
            } else {
                state->walk_selected++;
            }
            *dirty = 1;
        } else if (more < 0) {
            unsigned int sel = play_sel(state);

            play_set_sel(state,
                         sel >= PLAY_MORE_STEP ? sel - PLAY_MORE_STEP : 0u);
            *dirty = 1;
        } else if (more > 0) {
            unsigned int sel = play_sel(state);
            unsigned int count = play_count(state);

            play_set_sel(state,
                         sel + PLAY_MORE_STEP < count ? sel + PLAY_MORE_STEP
                                                     : count - 1u);
            *dirty = 1;
        }
    }
    /* Overhead-map legend markers show their text line. */
    if (state->scene == 2u) {
        unsigned int line;

        if (yt2_map_view_legend_at(&state->world,
                                   yt2_catalog_map(play_sel(state)), x, y,
                                   &line) == YT2_STATUS_OK) {
            state->legend_line = (int)line;
            state->legend_map = yt2_catalog_map(play_sel(state));
            *dirty = 1;
        }
    }
}

/* IBM set-1 scancode of Q (the menu quit key; the wire carries no Ctrl). */
#define PLAY_SCAN_Q 0x10u

/* Game key codes queued for the intro (the original's BIOS typeahead ring
   holds 15). */
#define PLAY_INTRO_KEYS 15u

typedef struct play_intro_bridge {
    play_state *state;
    yt2_folder_out *out;
    yt2_folder_in *in;
    yt2_presenter *presenter;
    yt2_intro *intro;
    unsigned int tick_ms;
    unsigned int *presented;
    unsigned int frames_cap;
    /* Full wire events: the game-code translation happens at consumption,
       and whatever the intro leaves queued carries into the demo loop. */
    yt2_input_event keys[PLAY_INTRO_KEYS];
    unsigned int key_count;
    int click_pending;
    int click_x;
    int click_y;
    int force;
    int hello_sent;
    int quit;
    int failed;
    int have_paced;
    unsigned long paced_tick;
    unsigned int audio_sent;
} play_intro_bridge;

/*
 * Pace every script tick in wall time, whoever observes it first: holds
 * and menu spins burn ticks without emitting, so emit-side pacing alone
 * lets polls race ahead of wall-clock input.  Each tick sleeps exactly
 * once; quiet stretches render as holds of the current frame.
 */
static void play_intro_pace(play_intro_bridge *bridge, unsigned long tick)
{
    if (!bridge->have_paced) {
        bridge->paced_tick = tick;
        bridge->have_paced = 1;
    } else if (tick > bridge->paced_tick) {
        yt2_sleep_ms((unsigned int)((tick - bridge->paced_tick) *
                                      bridge->tick_ms));
        bridge->paced_tick = tick;
    }
}

/*
 * Forward-sync the intro clock after a session: the stream tick jumps
 * ahead for monotonicity, but wall pacing rebases to the jump instead
 * of sleeping through the session's ticks.
 */
static void play_intro_resync(play_intro_bridge *bridge, yt2_intro *intro,
                              unsigned long tick)
{
    intro->tick = tick;
    bridge->paced_tick = tick;
    bridge->have_paced = 1;
}

static const char *play_intro_audio_name(yt2_intro_audio_op op)
{
    switch (op) {
    case YT2_INTRO_AUDIO_MUSIC:
        return "music";
    case YT2_INTRO_AUDIO_SFX:
        return "sfx";
    case YT2_INTRO_AUDIO_MUSIC_STOP:
        return "music-stop";
    case YT2_INTRO_AUDIO_MUSIC_SERVICE:
        return "music-service";
    default:
        return "unknown";
    }
}

static const char *play_intro_transition_name(yt2_intro_transition transition)
{
    switch (transition) {
    case YT2_INTRO_TRANSITION_QUIT:
        return "quit";
    case YT2_INTRO_TRANSITION_CREATE:
        return "create";
    case YT2_INTRO_TRANSITION_LOAD:
        return "load";
    case YT2_INTRO_TRANSITION_EMBARK:
        return "embark";
    case YT2_INTRO_TRANSITION_RULES:
        return "rules";
    case YT2_INTRO_TRANSITION_CLUEBOOK:
        return "cluebook";
    case YT2_INTRO_TRANSITION_NONE:
    default:
        return "none";
    }
}

static void play_intro_poll(yt2_intro_input *input, void *user)
{
    play_intro_bridge *bridge = user;
    play_state *state = bridge->state;

    play_intro_pace(bridge, bridge->intro->tick);
    for (;;) {
        const uint8_t *frame;
        uint32_t length;
        yt2_input_event event;
        int poll = yt2_folder_in_poll(bridge->in, &frame, &length);

        if (poll <= 0) {
            if (poll < 0) {
                bridge->failed = 1;
            }
            break;
        }
        if (yt2_input_decode_frame(frame, length, &event) != 1) {
            continue;
        }
        switch (event.kind) {
        case YT2_INPUT_EVENT_HELLO:
            if (event.role == YT2_ROLE_CLIENT && event.version == 0 &&
                !bridge->hello_sent) {
                if (yt2_present_hello(bridge->presenter, bridge->out) !=
                        YT2_STATUS_OK ||
                    yt2_present_pace(bridge->presenter, bridge->out,
                                     bridge->tick_ms) != YT2_STATUS_OK) {
                    bridge->failed = 1;
                }
                bridge->hello_sent = 1;
            }
            break;
        case YT2_INPUT_EVENT_KEYFRAME_REQUEST:
            bridge->force = 1;
            bridge->intro->reshow = 1;
            break;
        case YT2_INPUT_EVENT_KEY:
            if (event.down == 0) {
                break;
            }
            if (bridge->key_count < PLAY_INTRO_KEYS) {
                bridge->keys[bridge->key_count++] = event;
            }
            break;
        case YT2_INPUT_EVENT_MOUSE_MOVE:
            state->cursor_x += event.dx;
            state->cursor_y += event.dy;
            clamp_cursor(state);
            break;
        case YT2_INPUT_EVENT_MOUSE_ABS:
            state->cursor_x = (int)event.x;
            state->cursor_y = (int)event.y;
            clamp_cursor(state);
            break;
        case YT2_INPUT_EVENT_MOUSE_BUTTON:
            if (event.button == 0u && event.down == 1u) {
                bridge->click_pending = 1;
                bridge->click_x = state->cursor_x;
                bridge->click_y = state->cursor_y;
            }
            break;
        case YT2_INPUT_EVENT_QUIT:
            bridge->quit = 1;
            bridge->intro->stop = 1;
            break;
        default:
            break;
        }
    }
    /* A checkpoint poll only asks after ESC (sub_11CA1/sub_050DF):
       non-ESC keys and clicks queued so far are discarded, as the
       original's per-poll ring drain does; only the ESC reports. */
    if (bridge->intro->peek_only) {
        unsigned int found = bridge->key_count;
        unsigned int qi;

        for (qi = 0; qi < bridge->key_count; qi++) {
            if (bridge->keys[qi].scancode == PLAY_SCAN_ESC) {
                found = qi;
                break;
            }
        }
        if (found < bridge->key_count) {
            input->have_key = 1;
            input->key = 0x1Bu;
        }
        bridge->key_count = 0u;
        bridge->click_pending = 0;
        return;
    }
    /* One queued key per poll, like the original's per-frame ring drain.
       Untranslatable keys (arrows, function keys) are consumed but not
       reported: the intro has no binding for them. */
    if (bridge->key_count > 0u) {
        yt2_input_event *queued = &bridge->keys[0];
        uint8_t code = queued->ascii;

        /* The wire carries no modifiers, so plain Q is the DOS ^Q the
           menu quits on; ESC arrives with its own code. */
        if (queued->scancode == PLAY_SCAN_ESC) {
            code = 0x1Bu;
        } else if (queued->scancode == PLAY_SCAN_Q) {
            code = 0x11u;
        }
        if (getenv("YT2_PLAY_KEYTRACE") != NULL) {
            fprintf(stderr, "keytrace scan=%02X ascii=%02X code=%02X\n",
                    queued->scancode, queued->ascii, code);
        }
        if (code != 0) {
            input->have_key = 1;
            input->key = code;
        }
        bridge->key_count--;
        memmove(&bridge->keys[0], &bridge->keys[1],
                bridge->key_count * sizeof(bridge->keys[0]));
    }
    if (bridge->click_pending) {
        bridge->click_pending = 0;
        input->left_pressed = 1;
        input->mouse_x = bridge->click_x;
        input->mouse_y = bridge->click_y;
    }
}

/* fn_SpeakerBeep pair (gate on/off, 4 BIOS ticks apart); defined
   with the session SFX emitter below. */
static void play_emit_speaker_pair(yt2_presenter *presenter,
                                   yt2_folder_out *out, uint32_t pit);

static int play_intro_emit(const uint8_t *frame, const uint8_t *palette,
                           unsigned long tick, void *user)
{
    play_intro_bridge *bridge = user;
    play_state *state = bridge->state;

    /* A BIOS tick is ~55 ms: pace emissions by the stamp they carry, so
       same-tick flushes (full-speed fades) present back to back. */
    play_intro_pace(bridge, tick);
    while (bridge->audio_sent < bridge->intro->audio_count) {
        const yt2_intro_audio_event *event =
            &bridge->intro->audio[bridge->audio_sent++];

        printf("play: audio %lu %s %u\n", event->tick,
               play_intro_audio_name(event->op), event->id);
        /* Live AUDIO beside the log: SFX samples payload-identical
           to the seam's; MUSIC/STOP drive the SBFMDRV sequencer
           (ctrl records come from its flush, seam-ordered). */
        if (event->op == YT2_INTRO_AUDIO_SFX) {
            (void)yt2_present_audio_sample(
                bridge->presenter, bridge->out, event->id,
                yt2_world_sfx_offset(&state->world, event->id),
                (uint32_t)event->tick * 65535u);
            if (event->id == 3u && !bridge->intro->sfx_on) {
                play_emit_speaker_pair(bridge->presenter, bridge->out,
                                       (uint32_t)event->tick * 65535u);
            }
        } else if (event->op == YT2_INTRO_AUDIO_MUSIC) {
            yt2_music_play(&state->music, &state->world, event->id,
                           (uint32_t)event->tick * 65535u);
        } else if (event->op == YT2_INTRO_AUDIO_MUSIC_STOP) {
            yt2_music_stop(&state->music);
        } else if (event->op == YT2_INTRO_AUDIO_MUSIC_SERVICE) {
            yt2_music_set_pending(&state->music,
                                  bridge->intro->pending_music);
            yt2_music_service(&state->music, &state->world, NULL, 1);
        }
    }
    if (yt2_surface_blit(&state->surface, 0, 0, frame, PLAY_WIDTH,
                         PLAY_HEIGHT) != YT2_STATUS_OK) {
        bridge->failed = 1;
        return 1;
    }
    memcpy(state->palette.rgb, palette, YT2_PALETTE_SIZE);
    if (yt2_folder_out_take_wrapped(bridge->out)) {
        bridge->force = 1;
    }
    yt2_music_advance(&state->music, (uint32_t)tick * 65535u);
    if (yt2_present_frame(bridge->presenter, bridge->out, &state->surface,
                          &state->palette, bridge->force,
                          (uint32_t)tick) != YT2_STATUS_OK) {
        bridge->failed = 1;
        return 1;
    }
    yt2_music_flush(&state->music);
    bridge->force = 0;
    (*bridge->presented)++;
    if (bridge->quit || bridge->failed) {
        return 1;
    }
    if (bridge->frames_cap != 0u &&
        *bridge->presented >= bridge->frames_cap) {
        return 1;
    }
    return 0;
}

static int play_intro_vbe_show(const uint8_t *indices, const uint8_t *palette,
                               unsigned long tick, void *user)
{
    play_intro_bridge *bridge = user;
    play_state *state = bridge->state;

    play_intro_pace(bridge, tick);
    printf("play: intro vbe 640x480\n");
    if (yt2_surface_blit(&state->vbe, 0, 0, indices, YT2_INTRO_VBE_WIDTH,
                         YT2_INTRO_VBE_HEIGHT) != YT2_STATUS_OK) {
        bridge->failed = 1;
        return 1;
    }
    memcpy(state->palette.rgb, palette, YT2_PALETTE_SIZE);
    if (yt2_folder_out_take_wrapped(bridge->out)) {
        bridge->force = 1;
    }
    if (yt2_present_frame(bridge->presenter, bridge->out, &state->vbe,
                          &state->palette, bridge->force,
                          (uint32_t)tick) != YT2_STATUS_OK) {
        bridge->failed = 1;
        return 1;
    }
    bridge->force = 0;
    (*bridge->presented)++;
    if (bridge->quit || bridge->failed) {
        return 1;
    }
    if (bridge->frames_cap != 0u &&
        *bridge->presented >= bridge->frames_cap) {
        return 1;
    }
    return 0;
}

/* Creation/roster sessions: the menu loop behind the ported slices. */

static unsigned int session_ascii(const yt2_input_event *event)
{
    if (event->scancode == PLAY_SCAN_ESC) {
        return 0x1Bu;
    }
    if (event->scancode == PLAY_SCAN_ENTER) {
        return 0x0Du;
    }
    if (event->scancode == PLAY_SCAN_BS) {
        return 0x08u;
    }
    if (event->ascii >= 'a' && event->ascii <= 'z') {
        return (unsigned int)event->ascii - 32u;
    }
    return event->ascii;
}

static int session_present(play_state *state, yt2_folder_out *out,
                           yt2_presenter *presenter, int force)
{
    const yt2_palette *base = yt2_world_palette(&state->world, 0u);
    unsigned int cursor = YT2_CREATE_CURSOR_ARROW;
    int shown = 1;

    if (base == NULL) {
        return YT2_STATUS_ERROR;
    }
    if (state->session_mode == 1) {
        cursor = yt2_create_cursor(&state->create);
        shown = yt2_create_cursor_shown(&state->create);
    }
    if (state->session_mode == 4 &&
        yt2_ingamemenu_cursor_hidden(&state->ingamemenu)) {
        /* Overwrite prompt / name editor: vanilla hides the mouse
           (fn_HideMouse); list, confirm and base views show it. */
        shown = 0;
    }
    if (state->help_open) {
        cursor = YT2_CURSOR_HAND;
    } else if (state->session_mode == 3 && state->have_combat &&
               state->combat.password_target_open) {
        /* fn_199A8 target wait: cursor pic 0x0F. */
        cursor = 0x0Fu;
    } else if (state->session_mode == 3 && state->have_combat &&
               (state->combat.drop_confirm_open ||
                state->combat.cast_cursor_confirm)) {
        /* fn_0A444 dialog-4: cursor image cleared while asking. */
        cursor = 0u;
    } else if (state->session_mode == 3 &&
        state->have_combat && state->combat.chest_carried != 0u) {
        /* Carried item icon (fn_SetMouseCursor shows it in any
           mode-3 UI: pack, chest, sheet, explore). Iconless
           items (potions) draw pic 0, invisible like B1. */
        cursor = state->combat.chest_cursor;
    }
    if (!state->have_frame) {
        return YT2_STATUS_ERROR;
    }
    memcpy(state->frame.pixels, state->surface.pixels,
           (size_t)PLAY_WIDTH * PLAY_HEIGHT);
    if (shown && !(state->have_combat && state->combat.stairs_show) &&
        yt2_cursor_draw(&state->frame, &state->pictures, cursor,
                        state->cursor_x, state->cursor_y) != YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    if (state->session_mode == 3 && !state->map_open && !state->help_open) {
        /* Explore owns rotation phase and the E0-FF sky window. */
        if (yt2_room_palette(&state->room, &state->palette) !=
            YT2_STATUS_OK) {
            return YT2_STATUS_ERROR;
        }
    } else {
        state->palette = *base;
        if (yt2_palette_rotate(&state->palette, state->anim_base,
                               state->rotation_phase) != YT2_STATUS_OK) {
            return YT2_STATUS_ERROR;
        }
    }
    if (state->have_combat && state->combat.palette_override_on) {
        state->palette = state->combat.palette_override;
    }
    {
        int result = yt2_present_frame(presenter, out, &state->frame,
                                       &state->palette, force,
                                       state->tick);

        /* Seam order: OPL batches + ctrl flush after the frame. */
        yt2_music_flush(&state->music);
        return result;
    }
}

/* yt2_room_present_fn: the room presents every frame it composes. */
static int explore_present(void *context)
{
    play_state *state = context;

    if (session_present(state, state->session_out, state->session_presenter,
                        0) != YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    (*state->session_presented)++;
    return YT2_STATUS_OK;
}

/* Live animation pacing: BIOS ticks at 55 ms (B1's DelayTicks),
   independent of the presenter tick. The presenter holds the
   last frame across the sleep. */
static void explore_delay(unsigned int ticks, void *context)
{
    if (context == NULL || ticks == 0u) {
        return;
    }
    yt2_sleep_ms(ticks * PLAY_TICK_MS);
}

/* Live AUDIO sample emission beside the printf log (seam
   fn_SeamPlaySFX shape): payload byte-identical to B1 for the same
   logical effect; PIT synthesized from the logical tick. */
/* fn_SpeakerBeep pair: gate on at the game divisor (1193182/1800 =
   662), gate off 4 BIOS ticks later. Struck when effect 3 is
   requested with the SFX bank off (v_SoundState bit 3 clear); the
   sample record still rides first (the seam stub is
   unconditional) and the client drops the pair when it holds the
   VOC block. */
static void play_emit_speaker_pair(yt2_presenter *presenter,
                                   yt2_folder_out *out, uint32_t pit)
{
    (void)yt2_present_audio_speaker(presenter, out, 1u, 662u, pit);
    (void)yt2_present_audio_speaker(presenter, out, 0u, 0u,
                                    pit + 4u * 65535u);
}

static void play_emit_sfx(play_state *state, unsigned int id,
                          uint32_t tick)
{
    if (state->session_out != NULL && state->session_presenter != NULL) {
        (void)yt2_present_audio_sample(
            state->session_presenter, state->session_out, id,
            yt2_world_sfx_offset(&state->world, id), tick * 65535u);
        if (id == 3u &&
            (state->save.party.sound_state & 0x08u) == 0u) {
            play_emit_speaker_pair(state->session_presenter,
                                   state->session_out, tick * 65535u);
        }
    }
}

static void session_drain_sfx(play_state *state)
{
    if (state->session_mode == 1) {
        unsigned int count = yt2_create_sfx_count(&state->create);

        while (state->create_sfx_seen < count) {
            unsigned int id =
                yt2_create_sfx(&state->create, state->create_sfx_seen);

            printf("play: audio %u sfx %u\n", state->tick, id);
            play_emit_sfx(state, id, state->tick);
            state->create_sfx_seen++;
        }
    } else if (state->session_mode == 2) {
        unsigned int count = yt2_roster_sfx_count(&state->roster);

        while (state->roster_sfx_seen < count) {
            unsigned int id =
                yt2_roster_sfx(&state->roster, state->roster_sfx_seen);

            printf("play: audio %u sfx %u\n", state->tick, id);
            play_emit_sfx(state, id, state->tick);
            state->roster_sfx_seen++;
        }
    } else if (state->session_mode == 4) {
        unsigned int count = yt2_ingamemenu_sfx_count(&state->ingamemenu);

        while (state->ingamemenu_sfx_seen < count) {
            unsigned int id = yt2_ingamemenu_sfx(
                &state->ingamemenu, state->ingamemenu_sfx_seen);

            printf("play: audio %u sfx %u\n", state->tick, id);
            play_emit_sfx(state, id, state->tick);
            state->ingamemenu_sfx_seen++;
        }
    } else if (state->session_mode == 3 && state->have_combat) {
        unsigned int count = yt2_combat_sfx_count(&state->combat);

        while (state->combat_sfx_seen < count) {
            unsigned int id =
                yt2_combat_sfx_at(&state->combat, state->combat_sfx_seen);

            printf("play: audio %u sfx %u\n", state->tick, id);
            play_emit_sfx(state, id, state->tick);
            state->combat_sfx_seen++;
        }
    }
}

/* Roster delete flush (vanilla writes the block at confirm time). */
static void roster_flush_save(void *context)
{
    play_state *state = context;

    yt2_save_write(&state->save, state->save_path);
}

/* Explore flush (vanilla persists visited bits per newly seen cell). Raw
   image write: the party block on disk keeps its boot bytes until a save
   refreshes it, like vanilla's row-sized fn_11FCC writes. */
static void explore_flush_save(play_state *state)
{
    if (yt2_room_take_save_dirty(&state->room)) {
        /* The free-list head word (party +0x1B0) flushes with
           the raw image like B1's live DGROUP word. */
        state->save.bytes[0x1B0u] =
            (uint8_t)(state->save.store_free & 0xFFu);
        state->save.bytes[0x1B1u] =
            (uint8_t)(state->save.store_free >> 8);
        yt2_file_save(state->save_path, state->save.bytes,
                      state->save.size);
    }
}

/* Overhead map modal (M: fn_1217B, W: fn_123E9, both WaitKey).
   M renders the party's current region map (fn_1217B's
   (y/24)*20 + x/40 index) plus the selected legend line; W blits
   the pic-6 parchment with the party marker (sub_1255F). Any key
   closes back to explore; marker clicks select legend lines
   (sub_03F6B) and stay open. Palette is the world base. */
static int play_map_render(play_state *state)
{
    memset(state->surface.pixels, 0,
           (size_t)state->surface.width * state->surface.height);
    if (state->map_parchment) {
        const yt2_picture_group *group =
            yt2_pictures_group(&state->pictures, 0u);
        const uint8_t *pic =
            yt2_picture_data(&state->pictures, 0u, 6u);
        yt2_party *party = state->room.party;

        if (group == NULL || pic == NULL ||
            yt2_surface_blit(&state->surface, 0, 0, pic, group->width,
                             group->height) != YT2_STATUS_OK) {
            return YT2_STATUS_ERROR;
        }
        if (party != NULL && party->x >= 160u && party->x <= 639u &&
            party->y >= 48u && party->y <= 239u) {
            const yt2_picture_group *mark_group =
                yt2_pictures_group(&state->pictures, 8u);
            const uint8_t *marker =
                yt2_picture_data(&state->pictures, 8u, 0x11u);

            if (mark_group == NULL || marker == NULL ||
                yt2_surface_blit_transparent(
                    &state->surface,
                    28 + (int)((party->x - 160u) / 40u) * 24,
                    23 + (int)((party->y - 48u) / 24u) * 20,
                    marker, mark_group->width, mark_group->height,
                    0xFFu) != YT2_STATUS_OK) {
                return YT2_STATUS_ERROR;
            }
        }
        return YT2_STATUS_OK;
    }
    if (yt2_map_view_render_modal(&state->surface, &state->world,
                                  &state->pictures, state->map_id) !=
        YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    if (state->legend_line >= 0 &&
        state->legend_map == state->map_id &&
        yt2_map_view_draw_legend(&state->surface, &state->pictures,
                                 &state->world,
                                 (unsigned int)state->legend_line) !=
            YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    /* fn_1217B (M modal) masks to save-visited tiles (fn_1244A row
       painter) with no help text, plus the facing party marker. The
       F1 help view (fn_02F86) shows the file bitmap instead. */
    {
        yt2_party *party = state->room.party;
        const uint8_t *void_icon =
            yt2_picture_data(&state->pictures, YT2_MAPVIEW_PICTURE_GROUP,
                             YT2_MAPVIEW_VOID_ICON);
        unsigned int map_x = state->map_id % YT2_WORLD_MAPS_X;
        unsigned int map_y = state->map_id / YT2_WORLD_MAPS_X;
        unsigned int tx;
        unsigned int ty;

        if (void_icon == NULL) {
            return YT2_STATUS_ERROR;
        }
        for (ty = 0; ty < YT2_WORLD_MAP_TILES_Y; ty++) {
            for (tx = 0; tx < YT2_WORLD_MAP_TILES_X; tx++) {
                unsigned int gx =
                    map_x * YT2_WORLD_MAP_TILES_X + tx;
                unsigned int gy =
                    map_y * YT2_WORLD_MAP_TILES_Y + ty;

                if (!yt2_room_visited_at(&state->room, gx, gy) &&
                    yt2_surface_blit(&state->surface,
                                      (int)tx * (int)YT2_MAPVIEW_ICON_SIZE,
                                      (int)YT2_MAPVIEW_MAP_Y +
                                          (int)ty *
                                              (int)YT2_MAPVIEW_ICON_SIZE,
                                      void_icon, YT2_MAPVIEW_ICON_SIZE,
                                      YT2_MAPVIEW_ICON_SIZE) !=
                        YT2_STATUS_OK) {
                    return YT2_STATUS_ERROR;
                }
            }
        }
        if (party != NULL) {
            unsigned int pic = (party->facing & 0x8000u) != 0u ? 0u :
                               (party->facing & 0x4000u) != 0u ? 2u :
                               (party->facing & 0x1000u) != 0u ? 1u : 3u;
            const uint8_t *marker = yt2_picture_data(
                &state->pictures, YT2_MAPVIEW_PICTURE_GROUP, pic);
            unsigned int mx = party->x % YT2_WORLD_MAP_TILES_X;
            unsigned int my = party->y % YT2_WORLD_MAP_TILES_Y;

            /* sub_124AA door adjust: on a code-6/7 illusion-door
               cell (f5064&4 gate), one marker axis comes from the
               door record word instead of the party tile. */
            if ((state->room.f5064 & 4u) != 0u) {
                uint16_t words[13];
                int locked_path = 0;
                int open_bit = 0;
                uint16_t stamp = 0u;
                unsigned int code = yt2_room_door_check(
                    &state->room, party->x, party->y, &stamp);

                if ((code == 6u || code == 7u) &&
                    yt2_room_door_record(&state->room, party->x, party->y,
                                         words, &locked_path,
                                         &open_bit)) {
                    if (code == 6u) {
                        my = words[1] % YT2_WORLD_MAP_TILES_Y;
                    } else {
                        mx = words[1] % YT2_WORLD_MAP_TILES_X;
                    }
                }
            }

            if (marker == NULL ||
                yt2_surface_blit_transparent(
                    &state->surface,
                    (int)mx * (int)YT2_MAPVIEW_ICON_SIZE,
                    (int)YT2_MAPVIEW_MAP_Y +
                        (int)my * (int)YT2_MAPVIEW_ICON_SIZE,
                    marker, YT2_MAPVIEW_ICON_SIZE,
                    YT2_MAPVIEW_ICON_SIZE, 0xFFu) != YT2_STATUS_OK) {
                return YT2_STATUS_ERROR;
            }
            /* loc_12341: POSITION x - y (946F bit 800h). */
            if ((party->explore_flags & 0x0800u) != 0u) {
                char coords[24];

                snprintf(coords, sizeof(coords), "POSITION %u - %u",
                         party->x % YT2_WORLD_MAP_TILES_X,
                         party->y % YT2_WORLD_MAP_TILES_Y);
                yt2_text_draw(&state->surface, 220, 0, coords, 0x0Fu);
            }
        }
    }
    return YT2_STATUS_OK;
}

static void play_map_open(play_state *state, unsigned int item)
{
    unsigned int saved_id = state->map_id;
    int saved_line = state->legend_line;
    unsigned int saved_map = state->legend_map;
    int saved_parchment = state->map_parchment;
    unsigned int map = item;

    /* B1 shows nothing when the map lookup fails (v_5110 == 0);
       render first and open only on success. Item 30 (fn_1217B)
       shows the party's current region map; item 31 (fn_123E9)
       shows the parchment. */
    state->map_parchment = item == 31u;
    if (item == 30u && state->room.party != NULL) {
        yt2_party *party = state->room.party;

        map = (party->y / YT2_WORLD_MAP_TILES_Y) * YT2_WORLD_MAPS_X +
              party->x / YT2_WORLD_MAP_TILES_X;
    }
    state->map_id = map;
    state->legend_line = -1;
    state->legend_map = map;
    if (play_map_render(state) != YT2_STATUS_OK) {
        state->map_id = saved_id;
        state->legend_line = saved_line;
        state->legend_map = saved_map;
        state->map_parchment = saved_parchment;
        if (state->have_combat) {
            yt2_combat_repaint_keep_portraits(&state->combat,
                                              explore_present, state);
        }
        return;
    }
    state->map_open = 1;
    explore_present(state);
    printf("play: map %u\n", map);
}

static void play_map_close(play_state *state)
{
    state->map_open = 0;
    state->map_parchment = 0;
    state->legend_line = -1;
    if (state->have_combat) {
        yt2_combat_repaint_keep_portraits(&state->combat,
                                          explore_present, state);
    }
    printf("play: map done\n");
}

/* F8 clue-book browser (fn_00952): the viewer suite nested over the
   live session. fn_04B70's result codes map onto the scene jumps the
   viewer key handler already implements (F1 maps, F2 monsters, F3
   spells, F4 classes, F5 items, F6 walkthrough; ESC result 8 exits;
   TAB repaints the main screen via fn_04A1F). */
static void play_help_close(play_state *state, int *dirty)
{
    state->help_open = 0;
    state->scene = 0u;
    if (state->help_from_menu) {
        /* fn_04E04/fn_04C9A state save/restore, D-menu edition: the
           menu resumes exactly as left (fn_PollInput nesting). */
        state->help_from_menu = 0;
        state->ingamemenu = state->help_saved_menu;
        memcpy(state->surface.pixels, state->help_saved_frame,
               (size_t)PLAY_WIDTH * PLAY_HEIGHT);
        *dirty = 1;
        return;
    }
    if (state->help_restore_frame) {
        /* Create/roster entry: help never mutated their state;
           the saved frame resumes pixel-exact. */
        state->help_restore_frame = 0;
        memcpy(state->surface.pixels, state->help_saved_frame,
               (size_t)PLAY_WIDTH * PLAY_HEIGHT);
        *dirty = 1;
        return;
    }
    if (state->map_open) {
        /* F8 over the M/W modal: fn_04C9A restores its pixels. */
        if (play_map_render(state) == YT2_STATUS_OK) {
            explore_present(state);
        }
        return;
    }
    if (state->have_combat) {
        yt2_combat_repaint_keep_portraits(&state->combat, explore_present,
                                          state);
    }
}

static void play_help_open(play_state *state, int *dirty)
{
    if (state->session_mode == 4) {
        state->help_from_menu = 1;
        state->help_saved_menu = state->ingamemenu;
        memcpy(state->help_saved_frame, state->surface.pixels,
               (size_t)PLAY_WIDTH * PLAY_HEIGHT);
    } else if (state->session_mode == 1 || state->session_mode == 2) {
        /* fn_PollInput intercepts F8 in create/roster too; the
           frame snapshot restores them on close. */
        state->help_restore_frame = 1;
        memcpy(state->help_saved_frame, state->surface.pixels,
               (size_t)PLAY_WIDTH * PLAY_HEIGHT);
    } else if (state->session_mode == 3) {
        /* fn_04C9A pixel save/restore over explore too: input is
           frozen under the browser, so the saved frame resumes
           exact on close.  (The repaint-keep-portraits gather
           snapshots its portrait band from the live surface,
           which holds clue-book pixels by close time.) */
        state->help_restore_frame = 1;
        memcpy(state->help_saved_frame, state->surface.pixels,
               (size_t)PLAY_WIDTH * PLAY_HEIGHT);
    }
    state->help_open = 1;
    state->have_help_click = 0;
    state->scene = 0u;
    render_scene(state);
    *dirty = 1;
}

/* Fresh F-key/icon entry zeroes the target list's selection
   (fn_00952 dispatch zeroes v_0B84; monster/spell detail returns
   keep it, class/item returns re-zero it -- see play_help_key). */
static void play_reset_scene_selection(play_state *state, unsigned int scene)
{
    if (scene == 1u) {
        state->selected = 0u;
    } else if (scene == 5u) {
        state->monster_selected = 0u;
    } else if (scene == 6u) {
        state->spell_selected = 0u;
    } else if (scene == 7u) {
        state->class_selected = 0u;
    } else if (scene == 9u) {
        state->item_selected = 0u;
    } else if (scene == 11u) {
        state->walk_selected = 0u;
    }
}

static void play_help_key(play_state *state, const yt2_input_event *event,
                          int *dirty)
{
    yt2_input_event ev = *event;
    int running = 1;

    /* fn_04B70: TAB returns -1 to the main screen (never from the
       map view fn_02F86, which does not poll fn_04B70). */
    if (event->ascii == 9u) {
        if (state->scene != 2u) {
            state->scene = 0u;
            *dirty = 1;
        }
    } else if (event->scancode == PLAY_SCAN_ESC) {
        /* fn_04B70 ESC (result 8) exits the whole browser, except
           the map view whose ESC returns to the map list. */
        if (state->scene == 2u) {
            play_key(state, event, dirty, &running);
        } else {
            play_help_close(state, dirty);
            return;
        }
    } else if (event->scancode == PLAY_SCAN_LEFT &&
               (state->scene == 8u || state->scene == 10u ||
                state->scene == 12u || state->scene == 13u ||
                state->scene == 14u)) {
        /* bit40 scenes: Left is result 1, back one level.  The
           class and item viewers re-enter fresh (selection 0,
           B1-verified); the monster and spell viewers keep it. */
        if (state->scene == 8u) {
            state->scene = 7u;
            state->class_selected = 0u;
        } else if (state->scene == 10u) {
            state->scene = 9u;
            state->item_selected = 0u;
        } else if (state->scene == 12u) {
            state->scene = 5u;
        } else if (state->scene == 13u) {
            state->scene = state->spell_detail_f4 ? 8u : 6u;
        } else {
            state->scene = 10u;
        }
        *dirty = 1;
    } else if (event->ascii >= '1' && event->ascii <= '6') {
        return; /* viewer-mode digit shortcuts stay out of live help */
    } else if (event->ascii == 'q' || event->ascii == 'Q') {
        return;
    } else if (event->ascii == 0u && event->scancode == PLAY_SCAN_F8) {
        return; /* fn_00952 bit 8: already in the menu */
    } else if (event->ascii == 0u &&
               event->scancode >= PLAY_SCAN_F1 &&
               event->scancode <= PLAY_SCAN_F6) {
        unsigned int target = 0u;

        if (state->scene == 2u) {
            return; /* the map view ignores F-keys */
        }
        if ((event->scancode == PLAY_SCAN_F4 && state->scene == 8u) ||
            (event->scancode == PLAY_SCAN_F5 &&
             (state->scene == 10u || state->scene == 14u))) {
            return; /* already in this section (loc_04C11 bit) */
        }
        if (event->scancode == PLAY_SCAN_F1) {
            target = 1u;
        } else if (event->scancode == PLAY_SCAN_F2) {
            target = 5u;
        } else if (event->scancode == PLAY_SCAN_F3) {
            target = 6u;
        } else if (event->scancode == PLAY_SCAN_F4) {
            target = 7u;
        } else if (event->scancode == PLAY_SCAN_F5) {
            target = 9u;
        } else {
            target = 11u;
        }
        play_reset_scene_selection(state, target);
        play_key(state, event, dirty, &running);
    } else if (event->ascii == ' ') {
        ev.scancode = PLAY_SCAN_ENTER; /* Space activates (fn_02892) */
        play_key(state, &ev, dirty, &running);
    } else if ((event->scancode == PLAY_SCAN_PGUP ||
                event->scancode == PLAY_SCAN_PGDN) &&
               (state->scene == 1u || state->scene == 5u ||
                state->scene == 6u || state->scene == 7u ||
                state->scene == 8u || state->scene == 9u ||
                state->scene == 10u)) {
        /* Keyboard paging (sub_02AE6): gated on the MORE flags. */
        unsigned int count = play_count(state);
        unsigned int sel = play_sel(state);
        unsigned int start = sel / PLAY_MORE_STEP * PLAY_MORE_STEP;

        if (count > PLAY_MORE_STEP) {
            if (event->scancode == PLAY_SCAN_PGDN &&
                start + PLAY_MORE_STEP < count) {
                unsigned int end = start + 2u * PLAY_MORE_STEP;

                if (end > count) {
                    end = count;
                }
                sel += PLAY_MORE_STEP;
                if (sel >= end) {
                    sel = end - 1u;
                }
                play_set_sel(state, sel);
                *dirty = 1;
            } else if (event->scancode == PLAY_SCAN_PGUP &&
                       sel >= PLAY_MORE_STEP) {
                play_set_sel(state, sel - PLAY_MORE_STEP);
                *dirty = 1;
            }
        }
    } else {
        play_key(state, event, dirty, &running);
    }
    if (*dirty) {
        render_scene(state);
    }
}

static void play_help_click(play_state *state, int x, int y, int right,
                            int *dirty)
{
    int running = 1;

    if (right) {
        return;
    }
    /* The EXIT icon closes the browser (result 8), never quits. */
    if ((state->scene == 0u || state->scene == 1u || state->scene == 5u ||
         state->scene == 6u || state->scene == 7u || state->scene == 8u ||
         state->scene == 9u || state->scene == 10u ||
         state->scene == 11u || state->scene == 12u ||
         state->scene == 13u || state->scene == 14u) &&
        y >= YT2_LIST_ICON_Y &&
        y < YT2_LIST_ICON_Y + (int)YT2_LIST_ICON_SIZE &&
        x >= YT2_LIST_ICON_X) {
        int slot = (x - YT2_LIST_ICON_X) / YT2_LIST_ICON_STEP;

        if (slot == (int)YT2_LIST_ICON_COUNT - 1 &&
            (x - YT2_LIST_ICON_X) % YT2_LIST_ICON_STEP <
                (int)YT2_LIST_ICON_SIZE) {
            play_help_close(state, dirty);
            return;
        }
        /* Fresh icon entry resets the target selection. */
        if (slot >= 0 && slot <= 5 &&
            (x - YT2_LIST_ICON_X) % YT2_LIST_ICON_STEP <
                (int)YT2_LIST_ICON_SIZE) {
            static const unsigned int icon_scenes[6] = {1u, 5u, 6u,
                                                        7u, 9u, 11u};

            play_reset_scene_selection(state, icon_scenes[slot]);
        }
    }
    /* Double-click opens the row (the demo press model). */
    if (state->have_help_click &&
        state->help_click_scene == state->scene &&
        state->tick - state->help_click_tick < PLAY_DOUBLE_CLICK_TICKS) {
        state->have_help_click = 0;
        play_open_at(state, x, y, dirty);
        if (*dirty) {
            render_scene(state);
        }
        return;
    }
    state->have_help_click = 1;
    state->help_click_tick = state->tick;
    state->help_click_x = x;
    state->help_click_y = y;
    state->help_click_scene = state->scene;
    {
        unsigned int before = state->scene;

        play_press_at(state, x, y, dirty, &running);
        /* Footer returns follow the Left rule: the class and item
           viewers re-enter fresh (selection 0, B1-verified). */
        if (state->help_open && before == 8u && state->scene == 7u) {
            state->class_selected = 0u;
        } else if (state->help_open && before == 10u &&
                   state->scene == 9u) {
            state->item_selected = 0u;
        }
    }
    if (*dirty) {
        render_scene(state);
    }
}

static void session_key(play_state *state, const yt2_input_event *event,
                        int *dirty)
{
    unsigned int ascii;

    if (event->down != 1) {
        return;
    }
    if (state->help_open) {
        play_help_key(state, event, dirty);
        return;
    }
    if (event->ascii == 0u && event->scancode == PLAY_SCAN_F8) {
        /* fn_PollInput intercepts F8 (0x42) anywhere in the live
           session, D-menu included; fn_00952 sets bit 8 against
           re-entry. Mode 4 snapshots the menu (fn_04E04/FN_04C9A). */
        play_help_open(state, dirty);
        return;
    }
    if (state->session_mode == 4) {
        ascii = session_ascii(event);
        if (ascii == 0u) {
            if (yt2_ingamemenu_fkey(&state->ingamemenu, event->scancode) ==
                YT2_STATUS_OK) {
                *dirty = 1;
            }
            session_drain_sfx(state);
            return;
        }
        if (yt2_ingamemenu_key(&state->ingamemenu, ascii) == YT2_STATUS_OK) {
            *dirty = 1;
        }
        session_drain_sfx(state);
        return;
    }
    if (state->session_mode == 3) {
        /* The fn_WaitKey inside fn_1BBF0 / sub_1B869 owns input:
           any key turns the lore page or restores the scout
           viewpoint, whatever the pack loop or the main dispatch
           would otherwise swallow (ESC included). */
        if (state->have_combat &&
            (state->combat.lore_open || state->combat.scout_active)) {
            if (yt2_combat_key(&state->combat, session_ascii(event),
                               explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        /* Main-loop dispatch (tbl_KeyDispatch/tbl_ScanDispatch): arrows
           move, D opens the in-game menu, R rests (camp via combat),
           everything else is silent (loc_00817 ignores ESC/Q/junk). */
        if (state->have_combat && state->combat.password_target_open) {
            /* fn_199A8 target wait owns keys: ESC cancels, the rest
               re-poll (combat_password_target_key). */
            if (yt2_combat_key(&state->combat, session_ascii(event),
                               explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if (state->have_combat && (state->combat.sheet_open != 0u ||
                                   state->combat.pack_open != 0u)) {
            /* The sheet/pack UI owns input (B1 loc_096C0/fn_08763):
               ESC/C/P/SPACE and F-keys route through (SPACE is the
               pack verb, fn_1672C); arrows, other verbs and the
               menu re-poll. Clicks route through session_click. */
            if (state->map_open) {
                play_map_close(state);
                session_drain_sfx(state);
                return;
            }
            ascii = session_ascii(event);
            if ((ascii == 0x1Bu || ascii == 'C' || ascii == 'P' ||
                 ascii == ' ') &&
                event->down == 1) {
                if (yt2_combat_key(&state->combat, ascii,
                                   explore_present,
                                   state) == YT2_STATUS_OK) {
                    explore_flush_save(state);
                }
                session_drain_sfx(state);
                return;
            }
            if (event->ascii == 0u && event->scancode >= PLAY_SCAN_F1 &&
                event->scancode <= PLAY_SCAN_F4 && event->down == 1) {
                if (yt2_combat_fkey(&state->combat,
                                    event->scancode - PLAY_SCAN_F1 + 1u,
                                    explore_present,
                                    state) == YT2_STATUS_OK) {
                    explore_flush_save(state);
                }
                session_drain_sfx(state);
                return;
            }
            session_drain_sfx(state);
            return;
        }
        if (state->map_open) {
            /* fn_123E9 WaitKey: any key closes the map (consumed). */
            play_map_close(state);
            session_drain_sfx(state);
            return;
        }
        if (state->have_combat && state->combat.dialogue_open &&
            !state->combat.dialogue_object) {
            /* The dialogue modal owns input (fn_07C4A loop: digits
               1-9, ESC, editor keys ENTER/backspace/printables);
               explore verbs (D menu, walk arrows, item keys)
               re-poll silently underneath it.  F1-F4 (ascii 0)
               fall through to the member-key branch below. */
            if (event->scancode == PLAY_SCAN_UP ||
                event->scancode == PLAY_SCAN_DOWN ||
                event->scancode == PLAY_SCAN_LEFT ||
                event->scancode == PLAY_SCAN_RIGHT) {
                session_drain_sfx(state);
                return;
            }
            ascii = session_ascii(event);
            if (ascii != 0u) {
                if (yt2_combat_key(&state->combat, ascii,
                                   explore_present,
                                   state) == YT2_STATUS_OK) {
                    explore_flush_save(state);
                }
                session_drain_sfx(state);
                return;
            }
        }
        if (state->have_combat && state->combat.dialogue_picker_open &&
            session_ascii(event) == 0x1Bu) {
            /* Picker ESC cancels (fn_0A834 dialog 10) in every
               context; other picker keys keep their routes. */
            if (yt2_combat_key(&state->combat, 0x1Bu,
                               explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if (event->scancode == PLAY_SCAN_UP ||
            event->scancode == PLAY_SCAN_DOWN ||
            event->scancode == PLAY_SCAN_LEFT ||
            event->scancode == PLAY_SCAN_RIGHT) {
            if (state->have_combat && state->combat.cast_open) {
                /* Cast navigation: Up/Down = prev/next spell. */
                if (yt2_combat_cast_page_key(&state->combat,
                                             event->scancode,
                                             explore_present, state) ==
                    YT2_STATUS_OK) {
                    explore_flush_save(state);
                    session_drain_sfx(state);
                }
                return;
            }
            if (state->have_combat && state->combat.transfer_open) {
                return;
            }
            if (state->have_combat && state->combat.transport_info_open) {
                /* fn_19299 wait loop: arrows re-poll, never step. */
                return;
            }
            if (state->have_combat && state->combat.chest_prompt &&
                !state->combat.chest_open) {
                /* Prompt repolls (B1 fn_0A834 ignores arrows):
                   consumed, silent. */
                return;
            }
            if (state->have_combat && state->combat.chest_open) {
                /* Modal anim-tick (B1 fn_10E6A on extended keys):
                   stale render with the modal UI, portraits
                   retained; no move, no monsters. */
                yt2_combat_repaint_keep_portraits(
                    &state->combat, explore_present, state);
                session_drain_sfx(state);
                return;
            }
            /* Formal re-polls arrows (B1 sub_06493: F-keys select,
               the rest is not movement). */
            if (state->have_combat &&
                (state->room.f5064 & 0x1000u) != 0u) {
                return;
            }
            /* Presents happen inside (flash, step); no trailing dup. */
            state->room.last_sfx = 0u;
            if (yt2_room_key(&state->room, &state->surface, event->scancode,
                             explore_present, state) == YT2_STATUS_OK &&
                state->room.last_sfx != 0u) {
                printf("play: audio %u sfx %u\n", state->tick,
                       state->room.last_sfx);
                play_emit_sfx(state, state->room.last_sfx, state->tick);
            }
            /* Step-cell damage arms (fn_09F1C) drain here, ahead
               of the formal entry; their SFX ride the drain. */
            if (state->have_combat && state->room.cell_pending) {
                yt2_combat_cell_drain(&state->combat, explore_present,
                                      state);
                session_drain_sfx(state);
            }
            if (state->have_combat && state->room.idle_pending) {
                yt2_combat_idle_effects(&state->combat, explore_present,
                                        state);
                session_drain_sfx(state);
            }
            /* Door bump: the room flagged loc_01236; paint the
               fn_0784D lock info through the combat layer. */
            if (state->have_combat && state->room.bump_door_pending) {
                (void)yt2_combat_door_bump(&state->combat, explore_present,
                                           state);
            }
            /* Steps wipe VRAM ink (mirrors the F/B/L/R key path
               and click steps). */
            if (state->have_combat) {
                state->combat.award_pending = 0;
                state->combat.chest_side_panel_lines = 0u;
            }
            if (state->have_combat &&
                (state->room.f5064 & 0x1000u) != 0u &&
                !state->combat.death_pending) {
                /* Fresh contact settles in fn_06382 at once. */
                yt2_combat_formal_entry(&state->combat, explore_present,
                                        state);
                yt2_combat_repaint(&state->combat, explore_present,
                                   state);
            }
            explore_flush_save(state);
            return;
        }
        ascii = session_ascii(event);
        if (state->have_combat &&
            (state->combat.transfer_open || state->combat.cast_open ||
             state->combat.transport_info_open)) {
            /* Modal editors own every key (password typing must not
               step the party or open the D menu; the fn_19299 wait
               loop takes ESC itself). */
            if (yt2_combat_key(&state->combat, ascii, explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if (ascii == 'D') {
            /* The modal owns input (B1's fn_073E3 loop has no menu
               path); silently consumed.  fn_0EBD6 likewise exits
               at once while an item rides the cursor
               (v_MouseCursor != 0): no menu opens. */
            if (state->have_combat &&
                (state->combat.chest_open ||
                 state->combat.chest_prompt ||
                 state->combat.chest_cursor != 0u)) {
                return;
            }
            /* B1's formal D (loc_06885) nests the menu with mask
               0x5E; explore uses 0xFE. */
            state->ingametitlemenu_requested = 1;
            state->ingamemenu_formal =
                (state->have_combat &&
                 (state->room.f5064 & 0x1000u) != 0u);
            return;
        }
        if ((ascii == 'S' || ascii == 'A' || ascii == 'P' || ascii == 'Z' ||
             ascii == 'R' || ascii == 'V' ||
             (ascii >= '1' && ascii <= '4')) &&
            state->have_combat) {
            if (yt2_combat_key(&state->combat, ascii, explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if (event->ascii == 0u && state->have_combat &&
            state->combat.cast_open &&
            (event->scancode == 0x49u || event->scancode == 0x51u ||
             event->scancode == 0x48u || event->scancode == 0x50u)) {
            /* Cast paging keys (PgUp/PgDn/Home/End). */
            if (yt2_combat_cast_page_key(&state->combat, event->scancode,
                                         explore_present, state) ==
                YT2_STATUS_OK) {
                explore_flush_save(state);
                session_drain_sfx(state);
            }
            return;
        }
        if (ascii == ' ' && state->have_combat) {
            /* SPACE search/prompt/close (fn_0795E/fn_073E3). */
            if (yt2_combat_key(&state->combat, ascii, explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if (ascii == 'C' && state->have_combat) {
            /* Cast UI (loc_00758): combat owns the gate/buzz paths. */
            if (yt2_combat_key(&state->combat, ascii, explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if ((ascii == 0x1Bu || ascii == 'N') && state->have_combat &&
            (state->combat.chest_prompt || state->combat.cast_open)) {
            /* Prompt cancel (fn_0795E ax 0); silent elsewhere. */
            if (yt2_combat_key(&state->combat, ascii, explore_present,
                               state) == YT2_STATUS_OK) {
                explore_flush_save(state);
            }
            session_drain_sfx(state);
            return;
        }
        if ((ascii == 'M' || ascii == 'W' || ascii == 'K' ||
             ascii == 'T') &&
            state->have_combat && state->room.party != NULL &&
            !state->combat.chest_open && !state->combat.chest_prompt) {
            /* B1's main-loop use-item keys (tbl_KeyDispatch,
               ASCII-0x20): M=map 30, W=map 31, K=keyring 47,
               T=hourglass 7 (README: M/K/T use those items).
               No formal gate (no handler tests 0x1000); L/U are
               dead there (00817-ignore/0), so they fall through
               silent below. M/W need mapping tiers (fn_0ABEC
               bits, read stale like B1); all four need the
               fn_0CE82 held-item lookup, which fails silently
               (v_5110==0), as does the skill-fail path
               (sub_125C7 draws offscreen and restores
               unpresented). M/W open the WaitKey modal; K/T run
               their item UIs through combat_key. */
            unsigned int map = ascii == 'M' ? 30u : ascii == 'W' ? 31u :
                               ascii == 'K' ? 47u : 7u;
            unsigned int flags = state->room.party->explore_flags;

            if (yt2_party_find_map(state->room.party, map) == 0u) {
                uint16_t *cell_id = NULL;
                uint16_t *cell_count = NULL;
                unsigned int member_slot = 0u;

                /* fn_0CE82 container leg: bagged maps/keys count. */
                if (!yt2_party_bag_find(
                        state->room.party, &state->items,
                        state->combat.paperdoll.store_base,
                        state->combat.paperdoll.store_size, map,
                        &cell_id, &cell_count, &member_slot)) {
                    return;
                }
            }
            if ((ascii == 'M' && (flags & 0x0200u) == 0u) ||
                (ascii == 'W' && (flags & 0x0100u) == 0u)) {
                /* fn_1217B/fn_123E9 tier gate: sub_125C7 paints the
                   refusal instead of opening the overhead map. */
                yt2_combat_skill_fail_text(&state->combat, explore_present,
                                           state);
                session_drain_sfx(state);
                return;
            }
            if (ascii == 'K' || ascii == 'T') {
                /* Keyring/hourglass item UIs (fn_19B42 entries). */
                if (yt2_combat_key(&state->combat, ascii, explore_present,
                                   state) == YT2_STATUS_OK) {
                    explore_flush_save(state);
                }
                session_drain_sfx(state);
                return;
            }
            play_map_open(state, map);
            session_drain_sfx(state);
            return;
        }
        if (ascii == 'R' ||
            ascii == 'S' ||
            ascii == 'A' || ascii == 'V' ||
            ascii == ' ') {
            fprintf(stderr, "play: explore key %02X unported\n", ascii);
            return;
        }
        if (event->ascii == 0u && event->scancode >= PLAY_SCAN_F1 &&
            event->scancode <= PLAY_SCAN_F4 && state->have_combat) {
            /* F1-F4 member pick (B1 fn_0A834/fn_09619): the chest
               opener prompt answers, everywhere else opens the
               stat sheet. */
            if (yt2_combat_fkey(&state->combat,
                                event->scancode - PLAY_SCAN_F1 + 1u,
                                explore_present, state) ==
                YT2_STATUS_OK) {
                explore_flush_save(state);
                session_drain_sfx(state);
                return;
            }
        }
        if (event->ascii == 0u && event->scancode == PLAY_SCAN_F5 &&
            state->have_combat) {
            /* F5 panel toggle (B1 path B); silent when formal. */
            if (yt2_combat_panel_toggle(&state->combat, explore_present,
                                        state) == YT2_STATUS_OK) {
                explore_flush_save(state);
                session_drain_sfx(state);
            }
            return;
        }
        if (event->ascii == 0u &&
            event->scancode == PLAY_SCAN_F1 + 6u) {
            fprintf(stderr, "play: explore key scan %02X unported\n",
                    event->scancode);
        }
        return;
    }
    if (state->session_mode == 2 && event->scancode >= PLAY_SCAN_F1 &&
        event->scancode <= PLAY_SCAN_F1 + 8u) {
        if (yt2_roster_fkey(&state->roster,
                            event->scancode - PLAY_SCAN_F1 + 1u) ==
            YT2_STATUS_OK) {
            *dirty = 1;
        }
        return;
    }
    ascii = session_ascii(event);
    if (state->session_mode == 1) {
        if (yt2_create_key(&state->create, ascii) == YT2_STATUS_OK) {
            *dirty = 1;
        }
    } else if (yt2_roster_key(&state->roster, ascii) == YT2_STATUS_OK) {
        *dirty = 1;
    }
    session_drain_sfx(state);
}

static void session_click(play_state *state, int x, int y, int right,
                          int *dirty)
{
    if (state->help_open) {
        play_help_click(state, x, y, right, dirty);
        return;
    }
    if (state->session_mode == 3) {
        /* Modal/prompt clicks (loot, pack, portraits, opener pick)
           and explore clicks (arrows step, portraits inspect,
           viewport searches) route to the combat layer below. */
        if (state->map_open && !right) {
            unsigned int line;

            /* Marker legend (sub_03F6B); misses change nothing. The
               W parchment (fn_123E9) has no legend markers. */
            if (!state->map_parchment &&
                yt2_map_view_legend_at(&state->world, state->map_id, x,
                                       y, &line) == YT2_STATUS_OK) {
                state->legend_line = (int)line;
                state->legend_map = state->map_id;
                if (play_map_render(state) == YT2_STATUS_OK) {
                    explore_present(state);
                }
                *dirty = 1;
            }
            session_drain_sfx(state);
            return;
        }
        if (state->have_combat) {
            /* Presents happen inside (arrows flash/step); the room
               SFX logs like the key path. */
            state->room.last_sfx = 0u;
            if (yt2_combat_click(&state->combat, x, y, right,
                                 explore_present, state) !=
                YT2_STATUS_OK) {
                session_drain_sfx(state);
                return;
            }
            if (state->room.last_sfx != 0u) {
                printf("play: audio %u sfx %u\n", state->tick,
                       state->room.last_sfx);
                play_emit_sfx(state, state->room.last_sfx, state->tick);
            }
            if (state->combat.menu_requested) {
                /* Disk verb: nest the menu like D (no repaint). */
                state->combat.menu_requested = 0;
                state->ingametitlemenu_requested = 1;
                state->ingamemenu_formal = state->combat.menu_formal;
                state->combat.menu_formal = 0;
                session_drain_sfx(state);
                return;
            }
            /* Member packs change under portrait drops; sync the
               block like the key path before the file flush. */
            yt2_party_write(state->save.bytes + YT2_SAVE_PARTY_OFFSET,
                            YT2_SAVE_PARTY_SIZE, state->room.party);
            if (state->combat.member_page ||
                state->combat.password_target_open) {
                /* Inspect pages and the fn_199A8 target wait present
                   themselves; a repaint would wipe the page/name
                   (B1 paints through). */
                state->combat.member_page = 0;
                explore_flush_save(state);
                *dirty = 1;
                session_drain_sfx(state);
                return;
            }
            /* B1 repaints nothing on a repoll: under the sheet
               or pack every acting click presents internally
               (member_page rides above) while repolls must leave
               the surface alone (a gather here would wipe the
               sheet/pack off the screen). */
            if (state->combat.sheet_open == 0u &&
                state->combat.pack_open == 0u) {
                if (yt2_combat_repaint(&state->combat, explore_present,
                                       state) == YT2_STATUS_OK) {
                    explore_flush_save(state);
                }
            } else {
                explore_flush_save(state);
            }
            *dirty = 1;
        }
        session_drain_sfx(state);
        return;
    }
    if (state->session_mode == 4) {
        if (yt2_ingamemenu_click(&state->ingamemenu, x, y, right) == YT2_STATUS_OK) {
            *dirty = 1;
        }
        session_drain_sfx(state);
        return;
    }
    if (state->session_mode == 1) {
        /* fn_MouseMoveBy hotspot: carried icons click 8 pixels in. */
        if (right) {
            if (yt2_create_right_click(&state->create, x, y) ==
                YT2_STATUS_OK) {
                *dirty = 1;
            }
            session_drain_sfx(state);
            return;
        }
        if (yt2_create_cursor(&state->create) !=
            YT2_CREATE_CURSOR_ARROW) {
            x += 8;
            y += 8;
        }
        if (yt2_create_click(&state->create, x, y) == YT2_STATUS_OK) {
            *dirty = 1;
        }
        session_drain_sfx(state);
        return;
    }
    if (!right &&
        yt2_roster_click(&state->roster, x, y) == YT2_STATUS_OK) {
        *dirty = 1;
    }
    session_drain_sfx(state);
}

static int session_done(const play_state *state)
{
    if (state->session_mode == 1) {
        return yt2_create_done(&state->create);
    }
    if (state->session_mode == 3) {
        return state->titlemenu_requested;
    }
    if (state->session_mode == 4) {
        return yt2_ingamemenu_done(&state->ingamemenu);
    }
    return yt2_roster_done(&state->roster);
}

static const char *session_stage_name(const play_state *state)
{
    if (state->session_mode == 3) {
        return "explore";
    }
    if (state->session_mode == 4) {
        return "ingamemenu";
    }
    if (state->session_mode == 1) {
        switch (state->create.stage) {
        case YT2_CREATE_STAGE_CLASS:
            return "class";
        case YT2_CREATE_STAGE_PORTRAIT:
            return "portrait";
        case YT2_CREATE_STAGE_SHEET:
            return "sheet";
        case YT2_CREATE_STAGE_ITEMS:
            return "items";
        case YT2_CREATE_STAGE_NAME:
            return "name";
        case YT2_CREATE_STAGE_PREVIEW:
            return "preview";
        case YT2_CREATE_STAGE_KEEP:
            return "keep";
        case YT2_CREATE_STAGE_QUIT:
            return "quit";
        default:
            return "?";
        }
    }
    switch (state->roster.view) {
    case YT2_ROSTER_VIEW_GRID:
        return "grid";
    case YT2_ROSTER_VIEW_SHEET:
        return "sheet";
    case YT2_ROSTER_VIEW_CONFIRM:
        return "confirm";
    case YT2_ROSTER_VIEW_DONE:
        return "done";
    default:
        return "?";
    }
}

/* Forward: the explore/formal D key nests the in-game menu mid-session. */
static int run_ingamemenu(play_state *state, yt2_folder_out *out,
                    yt2_folder_in *in, yt2_presenter *presenter,
                    play_options *options, unsigned int *presented,
                    int *running, uint16_t mask, int combat, int explore);

/* B1's title-entry reset (fn_0D36C/fn_1B9D0) on NEWGAME: reload the
   WORLD roster template (created characters wiped, SQUIRE/DIANA/YENDOR
   restored), clear the assignment, and rewrite CURGAME fresh. B1 runs it
   only when v_5060/v_505E guards are clear (NEWGAME-confirm clears them;
   create/roster quit-to-title keeps the roster); B2's call sites encode
   that: menu EXIT_MENU (NEWGAME-confirmed) resets, session ends don't. */
/*
 * Boot sound state onto a fresh or loaded party (fn_SoundInit +
 * fn_1B9D0 live-state preservation). Fresh: env decision writes
 * sound_state present bits (0003 canonical, 0040 driver-refused,
 * 0000 gate-failed) and the 0x82/0x84 words (1 with sound else 3).
 * Loaded: /NOM /NOS masks clear the present bits so the menu
 * toggles stay inert like B1. Bit 3 (SFX on) is unreachable with
 * the shipped driver in both cases.
 */
static void play_apply_boot_sound(play_state *state, int fresh)
{
    yt2_party *party = &state->save.party;

    if (fresh) {
        uint16_t low = 0u;

        if (state->sound.enabled) {
            low = 0x03u;
        } else if (state->sound.gate_ok) {
            low = 0x40u;
        }
        party->sound_state =
            (uint16_t)((party->sound_state & 0xFF00u) | low);
        if (state->save.bytes != NULL) {
            uint8_t *b = state->save.bytes + YT2_SAVE_PARTY_OFFSET;
            uint8_t v = state->sound.gate_ok ? 1u : 3u;

            b[0x82u] = v;
            b[0x84u] = v;
            b[0x86u] = (uint8_t)low;
            b[0x87u] = (uint8_t)(party->sound_state >> 8);
        }
    } else {
        if (state->switches.no_music) {
            party->sound_state &= (uint16_t)~0x03u;
        }
        if (state->switches.no_sfx) {
            party->sound_state &= (uint16_t)~0x0Cu;
        }
    }
}

static int play_title_reset(play_state *state)
{
    if (state == NULL || !state->have_save) {
        return YT2_STATUS_ERROR;
    }
    yt2_save_free(&state->save);
    if (yt2_save_start(&state->world, &state->save) != YT2_STATUS_OK) {
        state->have_save = 0;
        return YT2_STATUS_ERROR;
    }
    play_apply_boot_sound(state, 1);
    if (yt2_save_write(&state->save, state->save_path) != YT2_STATUS_OK) {
        state->have_save = 0;
        return YT2_STATUS_ERROR;
    }
    printf("play: new party\n");
    if (state->have_combat) {
        yt2_combat_new_party(&state->combat);
    }
    return YT2_STATUS_OK;
}

/* Enhanced LOAD: first loadable source wins (CURGAME, the working
   state, then slots lowest-first). Save loads are retry-safe. */
static int play_boot_resume(play_state *state, const yt2_boot_plan *plan)
{
    char path[1088];
    unsigned int i;

    if (plan->curgame &&
        yt2_save_load(state->save_path, &state->save) == YT2_STATUS_OK) {
        play_apply_boot_sound(state, 0);
        return 1;
    }
    for (i = 0u; i < YT2_INGAMEMENU_SLOTS; i++) {
        if ((plan->slots & (1u << i)) == 0u) {
            continue;
        }
        snprintf(path, sizeof(path), "%s/SAVGAME%u", state->game_dir,
                 i + 1u);
        if (yt2_save_load(path, &state->save) == YT2_STATUS_OK) {
            play_apply_boot_sound(state, 0);
            return 1;
        }
    }
    return 0;
}

/* Clock seed for creation/room init: the pinned DOS time when
   --pin-dos-time was given (paired B1 gates), else the wall PIT. */
static uint16_t play_seed(const play_state *state)
{
    return state->pin_time_on ? state->pin_time
                              : (uint16_t)yt2_pit_now();
}

/*
 * One modal session: poll the link, apply every input with its own
 * present (the original presents once per input poll), and return when
 * the session ends, quits, or hits the frame cap.
 */
static int run_session(play_state *state, yt2_folder_out *out,
                       yt2_folder_in *in, yt2_presenter *presenter,
                       play_options *options, unsigned int *presented,
                       int *running)
{
    state->session_out = out;
    state->session_presenter = presenter;
    state->session_presented = presented;
    /* B1's poll classifies past 6 BIOS ticks (~330 ms wall);
       scale the latch window to this session's tick. */
    state->hold_ticks = (330u + options->tick_ms - 1u) / options->tick_ms;
    if (state->hold_ticks == 0u) {
        state->hold_ticks = 1u;
    }
    if (session_present(state, out, presenter, 1) != YT2_STATUS_OK) {
        fprintf(stderr, "yt2p-play: cannot present the session\n");
        return YT2_STATUS_ERROR;
    }
    (*presented)++;
    while (*running && !session_done(state) &&
           (options->frames == 0u || *presented < options->frames)) {
        const uint8_t *frame;
        uint32_t length;
        int moved = 0;
        int poll;

        yt2_sleep_ms(options->tick_ms);
        state->tick++;
        /* Menu music toggle edge (sub_0FB19): sync the sequencer
           gate from party sound_state bit 1, stopping on off. */
        if (state->music.enabled !=
            ((state->save.party.sound_state & 2u) != 0u)) {
            int on = (state->save.party.sound_state & 2u) != 0u;

            yt2_music_set_enabled(&state->music, on);
            if (!on) {
                yt2_music_stop(&state->music);
            }
        }
        /* Map-change music (fn_10BF6 head + fn_1591E tail, polled):
           a relocate/embark/transfer/mark-return during the previous
           input pass changed the sector track or a party music word.
           B1 stops the live track when its id matches the words in
           force at the relocate (the old words for a transfer,
           which stores its words after fn_10BF6; the new words for
           an embark load or mark return, which store first), then
           plays the new sector track directly. The new party words
           are left to the music service like B1 (fn_MusicService):
           when the sector track ends, the service picks v_94A1
           inside scene 1A4h..474h, else v_94A3. The stop/sector
           handling runs before the advance so no further notes of
           the stopped track are emitted. */
        if (state->room.sector_music != state->sector_music_seen ||
            state->room.sector_cache != state->sector_index_seen ||
            state->save.party.music_id != state->music_id_seen ||
            state->save.party.hdr54 != state->music_hdr54_seen) {
            unsigned int live = state->music.music_id;

            if (live != 0u &&
                (live == state->music_id_seen ||
                 live == state->music_hdr54_seen ||
                 live == state->save.party.music_id ||
                 live == state->save.party.hdr54)) {
                yt2_music_stop(&state->music);
            }
            /* fn_1591E keys on the sector index (v_0C42), so a
               crossing into an adjacent sector with the same track
               id still replays it. */
            if (state->room.sector_music != state->sector_music_seen ||
                state->room.sector_cache != state->sector_index_seen) {
                state->sector_music_seen = state->room.sector_music;
                state->sector_index_seen = state->room.sector_cache;
                yt2_music_play(&state->music, &state->world,
                               state->room.sector_music,
                               state->tick * 65535u);
            }
            state->music_id_seen = state->save.party.music_id;
            state->music_hdr54_seen = state->save.party.hdr54;
        }
        /* SBFMDRV sequencer + MusicService per BIOS tick. */
        yt2_music_advance(&state->music, state->tick * 65535u);
        yt2_music_service(&state->music, &state->world, &state->save.party,
                          1);
        if (yt2_folder_in_take_wrapped(in)) {
            state->hello_sent = 0;
        }
        for (;;) {
            yt2_input_event event;

            poll = yt2_folder_in_poll(in, &frame, &length);
            if (poll <= 0) {
                break;
            }
            if (yt2_input_decode_frame(frame, length, &event) != 1) {
                continue;
            }
            switch (event.kind) {
            case YT2_INPUT_EVENT_HELLO:
                if (event.role == YT2_ROLE_CLIENT && event.version == 0 &&
                    !state->hello_sent) {
                    if (yt2_present_hello(presenter, out) != YT2_STATUS_OK ||
                        yt2_present_pace(presenter, out, options->tick_ms) !=
                            YT2_STATUS_OK) {
                        *running = 0;
                    }
                    state->hello_sent = 1;
                }
                break;
            case YT2_INPUT_EVENT_KEYFRAME_REQUEST:
                if (session_present(state, out, presenter, 1) ==
                    YT2_STATUS_OK) {
                    (*presented)++;
                }
                break;
            case YT2_INPUT_EVENT_KEY:
                if (event.down == 1) {
                    const char *before = session_stage_name(state);
                    int dirty = 0;

                    session_key(state, &event, &dirty);
                    if (dirty &&
                        session_present(state, out, presenter, 0) ==
                            YT2_STATUS_OK) {
                        (*presented)++;
                    }
                    if (session_stage_name(state) != before) {
                        printf("play: %s %s\n",
                               state->session_mode == 1 ? "create" :
                               state->session_mode == 4 ? "ingamemenu" : "roster",
                               session_stage_name(state));
                    }
                }
                break;
            case YT2_INPUT_EVENT_MOUSE_MOVE:
                state->cursor_x += event.dx;
                state->cursor_y += event.dy;
                clamp_cursor(state);
                /* Coalesced below: a burst of moves presents once. */
                moved = 1;
                break;
            case YT2_INPUT_EVENT_MOUSE_ABS:
                state->cursor_x = (int)event.x;
                state->cursor_y = (int)event.y;
                clamp_cursor(state);
                moved = 1;
                break;
            case YT2_INPUT_EVENT_MOUSE_BUTTON:
                /* B1's poll reports each press exactly once (50CC
                   3/7 XOR 6/0xA): a release inside 6 ticks clicks,
                   a press held past 6 ticks holds and the release
                   is silent. Both resolve at the press position
                   (B1 latches v_MouseLeft/RightX, never the live
                   cursor). Quick clicks resolve on release (B1's
                   330 ms poll stall is not replicated). */
                if (event.down == 0u &&
                    (event.button == 0u || event.button == 2u)) {
                    int held =
                        event.button == 0u ? state->hold_fired :
                                             state->rhold_fired;
                    int armed =
                        event.button == 0u ? state->have_hold :
                                             state->have_rhold;
                    int px = event.button == 0u ? state->hold_x :
                                                       state->rhold_x;
                    int py = event.button == 0u ? state->hold_y :
                                                       state->rhold_y;

                    if (event.button == 0u) {
                        state->have_hold = 0;
                        state->hold_fired = 0;
                    } else {
                        state->have_rhold = 0;
                        state->rhold_fired = 0;
                    }
                    if (armed && !held) {
                        const char *before = session_stage_name(state);
                        int dirty = 0;

                        session_click(state, px, py, event.button == 2u,
                                      &dirty);
                        if (dirty &&
                            session_present(state, out, presenter, 0) ==
                                YT2_STATUS_OK) {
                            (*presented)++;
                        }
                        if (session_stage_name(state) != before) {
                            printf(
                                "play: %s %s\n",
                                state->session_mode == 1 ? "create" :
                                state->session_mode == 4 ? "ingamemenu" :
                                                           "roster",
                                session_stage_name(state));
                        }
                    }
                    break;
                }
                if (event.down == 1u &&
                    (event.button == 0u || event.button == 2u)) {
                    if (event.button == 0u) {
                        state->have_hold = 1;
                        state->hold_fired = 0;
                        state->hold_tick = state->tick;
                        state->hold_x = state->cursor_x;
                        state->hold_y = state->cursor_y;
                    } else {
                        state->have_rhold = 1;
                        state->rhold_fired = 0;
                        state->rhold_tick = state->tick;
                        state->rhold_x = state->cursor_x;
                        state->rhold_y = state->cursor_y;
                    }
                }
                break;
            case YT2_INPUT_EVENT_QUIT:
                *running = 0;
                break;
            default:
                break;
            }
            if (session_done(state)) {
                break;
            }
        }
        if (poll < 0) {
            fprintf(stderr, "yt2p-play: input failure\n");
            return YT2_STATUS_ERROR;
        }
        /* A press held 6+ ticks resolves as a hold at the
           press position (B1 latches v_MouseLeft/RightX);
           other modes swallow it like B1's re-poll. The release
           then stays silent. */
        if (state->have_hold && !state->hold_fired &&
            state->tick - state->hold_tick >= state->hold_ticks) {
            state->hold_fired = 1;
            if (state->have_combat && state->session_mode == 3 &&
                !state->map_open && !state->help_open &&
                yt2_combat_hold(&state->combat, state->hold_x,
                                state->hold_y, explore_present,
                                state) == YT2_STATUS_OK) {
                explore_flush_save(state);
                session_drain_sfx(state);
            }
        }
        if (state->have_rhold && !state->rhold_fired &&
            state->tick - state->rhold_tick >= state->hold_ticks) {
            state->rhold_fired = 1;
            if (state->have_combat && state->session_mode == 3 &&
                !state->map_open && !state->help_open &&
                yt2_combat_rhold(&state->combat, state->rhold_x,
                                 state->rhold_y, explore_present,
                                 state) == YT2_STATUS_OK) {
                explore_flush_save(state);
                session_drain_sfx(state);
            }
        }
        if (moved && session_present(state, out, presenter, 0) ==
            YT2_STATUS_OK) {
            (*presented)++;
        }
        if (state->ingametitlemenu_requested && state->session_mode == 3) {
            int mode = state->session_mode;
            yt2_ingamemenu_exit exit;
            uint16_t mask = state->ingamemenu_formal ? 0x5Eu : 0xFEu;
            int formal = state->ingamemenu_formal;

            state->ingametitlemenu_requested = 0;
            state->ingamemenu_formal = 0;
            if (run_ingamemenu(state, out, in, presenter, options, presented,
                         running, mask, formal, 1) != YT2_STATUS_OK) {
                return YT2_STATUS_ERROR;
            }
            state->session_mode = mode;
            exit = yt2_ingamemenu_result(&state->ingamemenu);
            if (exit == YT2_INGAMEMENU_EXIT_QUIT) {
                *running = 0;
            } else if (exit == YT2_INGAMEMENU_EXIT_MENU) {
                state->titlemenu_requested = 1;
            } else if (state->have_combat) {
                /* A load from explore re-embarks like vanilla
                   (fn_0F2C0): the room and combat re-init from the
                   loaded save instead of running on stale state. */
                if (yt2_ingamemenu_did_load(&state->ingamemenu)) {
                    uint16_t seed = play_seed(state);

                    /* B1's menu load stops the music before reading
                       the save (loc_0EFAF fn_MusicStop ahead of the
                       party-block load); the embark sector play and
                       the music service pick the new track after. */
                    yt2_music_stop(&state->music);
                    printf("play: explore start\n");
                    if (yt2_room_init(&state->room, &state->world,
                                      &state->pictures, &state->save,
                                      &state->save.party,
                                      seed) != YT2_STATUS_OK) {
                        fprintf(stderr, "yt2p-play: cannot embark\n");
                        return YT2_STATUS_ERROR;
                    }
                    /* Register the panel painter before embark: the
                       embark gather paints the side panel through it
                       (B1 fn_0F2C0 -> fn_10E42/fn_117AC), and idle
                       explore renders stale over that first paint. */
                    if (yt2_combat_init(&state->combat, &state->room,
                                        &state->save, &state->pictures,
                                        &state->world, &state->items,
                                        &state->surface) ==
                        YT2_STATUS_OK) {
                        state->combat_sfx_seen = 0u;
                        state->room.panel_paint = yt2_combat_panel_paint;
                        state->room.panel_combat = &state->combat;
                    }
                    if (yt2_room_embark(&state->room, &state->surface,
                                        explore_present,
                                        state) != YT2_STATUS_OK) {
                        fprintf(stderr, "yt2p-play: cannot embark\n");
                        return YT2_STATUS_ERROR;
                    }
                    explore_flush_save(state);
                    state->room.delay = explore_delay;
                    state->room.delay_context = state;
                    /* Embark latch: the next menu-continue gather
                       repaints the compass label (fn_0F2C0's tail
                       paints it here and the latch survives until
                       a camp tail or a modal close consumes it). */
                    state->combat.compass_latch = 1u;
                }
                /* CONTINUE: B1 re-renders on menu close (loc_00614
                   path); without it the menu base keeps group-8 pic
                   10 over the disk cell and stale ticks never
                   restore the icon row. Portraits stay retained
                   (B1's gather never repaints them). The compass
                   label repaints only on a gather that carries the
                   embark latch (compass_latch, set at embark
                   and consumed by the camp tail): a menu opened
                   after camp leaves the wiped strip blank, one
                   opened straight from embark restores the word. */
                /* A load pass re-embarked above: its repaint must
                   keep the embark compass word (fresh), and the
                   latch it just armed stays for the next menu. */
                if (yt2_ingamemenu_did_load(&state->ingamemenu)) {
                    state->combat.chest_compass_fresh = 1u;
                } else {
                    if (state->combat.compass_latch != 0u) {
                        state->combat.chest_compass_fresh = 1u;
                    }
                    state->combat.compass_latch = 0u;
                }
                yt2_combat_repaint_keep_portraits(&state->combat,
                                                  explore_present,
                                                  state);
            }
        }
        if (state->have_combat && state->combat.map_use_item != 0u) {
            /* Pack map-item use (fn_19B42 maps): open the modal. */
            unsigned int map = state->combat.map_use_item;

            state->combat.map_use_item = 0u;
            play_map_open(state, map);
        }
        if (state->have_combat && state->combat.exit_pending) {
            /* Stairs interlude done (fn_01488 tail): save + exit. */
            state->combat.exit_pending = 0;
            printf("play: stairs exit\n");
            explore_flush_save(state);
            *running = 0;
        }
        if (state->have_combat && state->combat.death_pending &&
            state->session_mode == 3) {
            /* Wipe (fn_15FBC): the death screen is painted; the
               menu (0x70: load/newgame/quit) runs, quit ends the
               game, menu unwinds to title, anything else
               re-embarks explore from the (possibly loaded) save
               like fn_0F2C0. */
            yt2_ingamemenu_exit exit;

            state->combat.death_pending = 0;
            printf("play: wipe\n");
            if (run_ingamemenu(state, out, in, presenter, options, presented,
                         running, 0x70u, 0, 1) != YT2_STATUS_OK) {
                return YT2_STATUS_ERROR;
            }
            state->session_mode = 3;
            exit = yt2_ingamemenu_result(&state->ingamemenu);
            if (exit == YT2_INGAMEMENU_EXIT_QUIT) {
                *running = 0;
            } else if (exit == YT2_INGAMEMENU_EXIT_MENU) {
                state->titlemenu_requested = 1;
            } else {
                uint16_t seed = play_seed(state);

                if (yt2_ingamemenu_did_load(&state->ingamemenu)) {
                    yt2_music_stop(&state->music);
                }
                if (yt2_room_init(&state->room, &state->world,
                                  &state->pictures, &state->save,
                                  &state->save.party,
                                  seed) != YT2_STATUS_OK) {
                    fprintf(stderr, "yt2p-play: cannot re-embark\n");
                    return YT2_STATUS_ERROR;
                }
                /* Panel painter registered before embark (see the
                   load-from-explore site): the embark gather paints
                   the side panel through it. */
                if (yt2_combat_init(&state->combat, &state->room,
                                    &state->save, &state->pictures,
                                    &state->world, &state->items,
                                    &state->surface) == YT2_STATUS_OK) {
                    state->have_combat = 1;
                    state->combat_sfx_seen = 0u;
                    state->room.panel_paint = yt2_combat_panel_paint;
                    state->room.panel_combat = &state->combat;
                }
                if (yt2_room_embark(&state->room, &state->surface,
                                    explore_present,
                                    state) != YT2_STATUS_OK) {
                    fprintf(stderr, "yt2p-play: cannot re-embark\n");
                    return YT2_STATUS_ERROR;
                }
                explore_flush_save(state);
                state->room.delay = explore_delay;
                state->room.delay_context = state;
                state->combat.compass_latch = 1u;
                printf("play: explore start\n");
            }
        }
        if (state->session_mode == 3) {
            int idle_explore;
            int idle_formal;
            int modal_frozen;

            /* B1's INT 1Ch tick (fn_TickISR) advances the
               clock/sky/rotation countdowns asynchronously, under
               the map/chest/sheet/pack loops too (the palette
               border animates over open modals); only repaints
               freeze (modals never gather). Tick always; render
               only when settled. Input still polls above; the
               chest modal anim-tick runs on arrow input. */
            if (yt2_room_tick(&state->room) != YT2_STATUS_OK) {
                fprintf(stderr, "yt2p-play: room tick failed\n");
                return YT2_STATUS_ERROR;
            }
            modal_frozen =
                state->help_open || state->map_open ||
                (state->have_combat &&
                 (state->combat.chest_open ||
                  state->combat.chest_prompt ||
                  state->combat.sheet_open != 0u ||
                  state->combat.pack_open != 0u ||
                  state->combat.dialogue_open ||
                  state->combat.dialogue_picker_open ||
                  state->combat.cast_open ||
                  state->combat.transport_info_open ||
                  state->combat.password_target_open ||
                  state->combat.transfer_open ||
                  state->combat.lore_open ||
                  state->combat.scout_active ||
                  state->combat.stairs_show));
            /* The room ticks its own clock/sky/rotation countdowns.
               Idle explore re-renders stale (B1's per-poll fn_10E6A:
               sprites advance under the palette); formal and modal
               idle present the palette over the settled frame. */
            idle_explore = !modal_frozen &&
                           (state->room.f5064 & 0x1000u) == 0u;
            /* Explore idle pulse (loc_00083): the v_5062 0x20 latch
               (cast/victory aftermath) runs the monster turn plus
               volley once; a lone 0x10 (post-move turn) fires the
               volley tail.  Never under an open combat modal. */
            if (state->have_combat && !modal_frozen && idle_explore &&
                (state->room.f5062 & 0x30u) != 0u &&
                !state->combat.cast_open &&
                !state->combat.dialogue_open &&
                !state->combat.transfer_open &&
                !state->combat.stairs_show) {
                if ((state->room.f5062 & 0x20u) != 0u) {
                    (void)yt2_combat_explore_pulse(&state->combat,
                                                   explore_present, state);
                } else {
                    (void)yt2_combat_explore_volley(&state->combat,
                                                    explore_present, state);
                }
                explore_flush_save(state);
            }
            /* Idle-approach contact (fn_06382 main-loop test):
               an engagement begun by the monster turn enters
               formal on this pass, input or not. */
            if (state->have_combat && !modal_frozen && idle_explore &&
                (state->room.f5064 & 0x1000u) != 0u &&
                !state->combat.death_pending) {
                yt2_combat_formal_entry(&state->combat, explore_present,
                                        state);
                yt2_combat_repaint(&state->combat, explore_present,
                                   state);
            }
            idle_formal = !modal_frozen && state->have_combat &&
                          (state->room.f5064 & 0x1000u) != 0u &&
                          state->room.rotation_phase % 3u == 0u;
            /* Ticks advance every modal's clock (B1's ISR), but
               the prompt, map, and bare chest modal hold their
               frame (the modal animates on arrow input); the
               sheet/pack borders animate, even over the chest. */
            {
                int modal_hold =
                    state->map_open || state->help_open ||
                    (state->have_combat &&
                     (state->combat.chest_prompt ||
                      (state->combat.chest_open &&
                       state->combat.sheet_open == 0u &&
                       state->combat.pack_open == 0u)));

                /* The monster detail portrait animates on ticks
                   under live help (sub_04022 tick phases). */
                if (state->help_open && state->scene == 12u) {
                    state->detail_tick++;
                    render_scene(state);
                    if (session_present(state, out, presenter, 0) ==
                        YT2_STATUS_OK) {
                        (*presented)++;
                    }
                }
                if (!yt2_room_tick_dirty(&state->room) || modal_hold) {
                    continue;
                }
            }
            {
                /* B1 animates ranged ~5 ticks, engaged ~15 (idle
                   observation); the /3 divider matches formal. */
                if (idle_explore || idle_formal) {
                    int no_compass = state->room.no_compass;

                    /* Idle keeps panel and side panel (no plaque repaint,
                       no compass over the names/pages); portraits
                       stay retained too (B1's fn_10E6A never paints
                       them), so the member border and any open
                       inspect page survive ticks. */
                    state->room.no_compass = 1;
                    if (idle_formal) {
                        yt2_room_render_stale_keep_portraits(
                            &state->room, &state->surface);
                    } else {
                        yt2_room_render_stale(&state->room,
                                              &state->surface);
                    }
                    state->room.no_compass = no_compass;
                    if (state->have_combat) {
                        yt2_combat_sheet_retain(&state->combat);
                    }
                }
                if (session_present(state, out, presenter, 0) ==
                    YT2_STATUS_OK) {
                    (*presented)++;
                }
            }
            continue;
        }
        if (state->rotation_countdown > 0u) {
            state->rotation_countdown--;
        }
        if (state->rotation_countdown == 0u) {
            state->rotation_countdown = PLAY_ROTATION_TICKS;
            state->rotation_phase =
                (state->rotation_phase + 1u) % YT2_PALETTE_ANIM_PHASES;
            if (session_present(state, out, presenter, 0) == YT2_STATUS_OK) {
                (*presented)++;
            }
        }
    }
    return YT2_STATUS_OK;
}

/* One in-game menu to an exit (boot mask, explore 0xFE, formal 0x5E). */
static int run_ingamemenu(play_state *state, yt2_folder_out *out,
                    yt2_folder_in *in, yt2_presenter *presenter,
                    play_options *options, unsigned int *presented,
                    int *running, uint16_t mask, int combat, int explore)
{
    int result;

    printf("play: ingamemenu start\n");
    if (yt2_ingamemenu_begin(&state->ingamemenu, &state->save.party, &state->save,
                       state->ingamemenu_slots, &state->pictures, &state->surface,
                       state->game_dir, mask, combat, explore,
                       0u) != YT2_STATUS_OK) {
        fprintf(stderr, "yt2p-play: cannot open the in-game menu\n");
        return YT2_STATUS_ERROR;
    }
    if (explore && state->have_combat) {
        /* fn_0EBD6 opens with fn_06EA4: the side panels wipe, so a pending
           award or message never paints under the menu. Title menus
           (fn_0D36C) do not wipe. */
        yt2_combat_menu_open(&state->combat);
        yt2_ingamemenu_wipe_side_panels(&state->ingamemenu);
    }
    state->session_mode = 4;
    state->ingamemenu_sfx_seen = 0u;
    result = run_session(state, out, in, presenter, options, presented,
                         running);
    state->session_mode = 0;
    if (result == YT2_STATUS_OK) {
        static const char *const names[] = {
            "none", "continue", "quit", "menu",
        };
        yt2_ingamemenu_exit exit = yt2_ingamemenu_result(&state->ingamemenu);

        printf("play: ingamemenu done %s\n",
               exit <= YT2_INGAMEMENU_EXIT_MENU ? names[exit] : "?");
    }
    return result;
}

/* Title TAB clue book (fn_01BE8 -> fn_04B70 result 9 -> fn_00952):
   the help browser over the title session; ESC/EXIT returns to the
   title menu. Reuses the live-help key semantics on the demo state. */
static void play_title_cluebook(play_state *state, yt2_folder_in *in,
                                yt2_folder_out *out,
                                yt2_presenter *presenter,
                                const play_options *options,
                                unsigned int *presented, int *running)
{
    int dirty = 1;

    state->help_open = 1;
    state->help_from_menu = 0;
    state->help_restore_frame = 0;
    state->have_help_click = 0;
    state->scene = 0u;
    while (state->help_open && *running &&
           (options->frames == 0u || *presented < options->frames)) {
        const uint8_t *frame;
        uint32_t length;
        int poll;

        yt2_sleep_ms(options->tick_ms);
        state->tick++;
        if (yt2_folder_in_take_wrapped(in)) {
            state->hello_sent = 0;
        }
        poll = yt2_folder_in_poll(in, &frame, &length);
        if (poll < 0) {
            fprintf(stderr, "yt2p-play: input failure\n");
            *running = 0;
            break;
        }
        if (poll > 0) {
            yt2_input_event event;

            if (yt2_input_decode_frame(frame, length, &event) != 1) {
                event.kind = YT2_INPUT_EVENT_NONE;
            }
            switch (event.kind) {
            case YT2_INPUT_EVENT_KEY:
                if (event.down == 1) {
                    play_help_key(state, &event, &dirty);
                }
                break;
            case YT2_INPUT_EVENT_MOUSE_MOVE:
                state->cursor_x += event.dx;
                state->cursor_y += event.dy;
                clamp_cursor(state);
                dirty = 1;
                break;
            case YT2_INPUT_EVENT_MOUSE_ABS:
                state->cursor_x = (int)event.x;
                state->cursor_y = (int)event.y;
                clamp_cursor(state);
                dirty = 1;
                break;
            case YT2_INPUT_EVENT_MOUSE_BUTTON:
                if (event.button == 0u && event.down == 1u) {
                    play_help_click(state, state->cursor_x,
                                    state->cursor_y, 0, &dirty);
                }
                break;
            case YT2_INPUT_EVENT_QUIT:
                *running = 0;
                state->help_open = 0;
                break;
            default:
                break;
            }
        }
        state->detail_tick++;
        yt2_music_advance(&state->music, state->tick * 65535u);
        if (state->rotation_countdown > 0u) {
            state->rotation_countdown--;
        }
        if (state->rotation_countdown == 0u) {
            state->rotation_countdown = PLAY_ROTATION_TICKS;
            state->rotation_phase =
                (state->rotation_phase + 1u) % YT2_PALETTE_ANIM_PHASES;
            dirty = 1;
        }
        if (dirty && state->help_open) {
            if (yt2_folder_out_take_wrapped(out)) {
                dirty = 1;
            }
            if (render_scene(state) != YT2_STATUS_OK) {
                *running = 0;
                break;
            }
            /* render_scene skips the HAND bake under live help;
               the title loop presents it directly. */
            yt2_cursor_draw(&state->surface, &state->pictures,
                            YT2_CURSOR_HAND, state->cursor_x,
                            state->cursor_y);
            if (yt2_present_frame(presenter, out, &state->surface,
                                  &state->palette, 0,
                                  state->tick) != YT2_STATUS_OK) {
                *running = 0;
                break;
            }
            yt2_music_flush(&state->music);
            (*presented)++;
            dirty = 0;
        }
    }
    state->help_open = 0;
}

int main(int argc, char **argv)
{
    play_options options;
    play_state state;
    yt2_folder_out out;
    yt2_folder_in in;
    yt2_presenter presenter;
    char path[1024];
    unsigned int presented = 0u;
    int running = 1;
    int result = 1;

    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    if (argc < 2 || !parse_options(argc, argv, &options)) {
        fprintf(stderr,
                "usage: %s DIR [--scene N] [--cursor X,Y] [--frames N] "
                "[--tick-ms N] [--pin-dos-time N] [--spelltext] [--no-intro] "
                "[/B] [/W] [/NOM] [/NOS]\n",
                argv[0]);
        return 2;
    }
    memset(&state, 0, sizeof(state));
    state.legend_line = -1;
    state.scene = options.scene;
    state.cursor_x = options.cursor_x;
    state.cursor_y = options.cursor_y;
    state.spelltext = options.spelltext;
    state.pin_time_on = options.pin_time_on;
    state.pin_time = options.pin_time;
    state.switches = options.switches;
    yt2_boot_sound_env(&state.sound);
    if (state.switches.no_music) {
        state.sound.enabled = 0;
    }
    state.rotation_countdown = PLAY_ROTATION_TICKS;
    state.rotation_phase = 0u;
    clamp_cursor(&state);

    snprintf(path, sizeof(path), "%s/PICTURES.VGA", argv[1]);
    if (yt2_pictures_load(path, &state.pictures) != YT2_STATUS_OK) {
        yt2_error_abort(2);
        return 1;
    }
    snprintf(path, sizeof(path), "%s/WORLD.DAT", argv[1]);
    if (yt2_world_load(path, &state.world) != YT2_STATUS_OK) {
        yt2_error_abort(9);
        yt2_pictures_free(&state.pictures);
        return 1;
    }
    if (yt2_surface_init(&state.surface, PLAY_WIDTH, PLAY_HEIGHT) !=
            YT2_STATUS_OK) {
        fprintf(stderr, "yt2p-play: cannot start the session\n");
        goto done;
    }
    /* A short VBE surface only loses the publisher logo (black beat). */
    state.have_vbe =
        yt2_surface_init(&state.vbe, YT2_INTRO_VBE_WIDTH,
                         YT2_INTRO_VBE_HEIGHT) == YT2_STATUS_OK;
    state.have_frame =
        yt2_surface_init(&state.frame, PLAY_WIDTH, PLAY_HEIGHT) ==
        YT2_STATUS_OK;
    if (yt2_world_anim_base(&state.world, state.anim_base) != YT2_STATUS_OK ||
        yt2_monsters_load(&state.monsters, &state.world) != YT2_STATUS_OK ||
        yt2_spells_load(&state.spells, &state.world) != YT2_STATUS_OK ||
        yt2_classes_load(&state.classes, &state.spells) != YT2_STATUS_OK ||
        yt2_items_load(&state.items, &state.world) != YT2_STATUS_OK ||
        yt2_walkthrough_load(&state.walk, &state.world) != YT2_STATUS_OK ||
        yt2_folder_out_open(&out, argv[1]) != YT2_STATUS_OK ||
        yt2_folder_in_open(&in, argv[1]) != YT2_STATUS_OK ||
        yt2_presenter_init(&presenter) != YT2_STATUS_OK) {
        fprintf(stderr, "yt2p-play: cannot start the session\n");
        goto done;
    }
    if (yt2_music_init(&state.music) != YT2_STATUS_OK) {
        fprintf(stderr, "yt2p-play: cannot start the session\n");
        goto done;
    }
    yt2_music_set_fm_port(&state.music, state.sound.fm_port);
    yt2_music_set_enabled(&state.music, state.sound.enabled);
    yt2_music_attach(&state.music, &presenter, &out);
    if (!options.no_intro) {
        play_intro_bridge bridge;
        yt2_intro intro;
        yt2_titlemenu titlemenu;
        yt2_intro_transition transition;
        yt2_boot_plan boot_plan;
        int do_load = 0;
        int boot_to_title = 0;

        memset(&bridge, 0, sizeof(bridge));
        bridge.state = &state;
        bridge.out = &out;
        bridge.in = &in;
        bridge.presenter = &presenter;
        bridge.tick_ms = options.tick_ms;
        bridge.presented = &presented;
        bridge.frames_cap = options.frames;
        bridge.force = 1;
        snprintf(state.save_path, sizeof(state.save_path), "%s/CURGAME",
                 argv[1]);
        snprintf(state.game_dir, sizeof(state.game_dir), "%s", argv[1]);
        /* Enhanced boot (YT2_MODE=enhanced): LOAD (any slot)
           resumes into the session with the in-game menu; TITLE
           (lone CURGAME) is a vanilla fresh boot that only skips
           the intro cutscene (CURGAME is never read, so the
           roster never inherits a previous session). Anything
           unloadable with prior files around falls back to TITLE;
           only a clean directory boots FULL vanilla. */
        if (yt2_boot_enhanced() &&
            yt2_boot_decide(argv[1], &boot_plan) == YT2_STATUS_OK) {
            if (boot_plan.kind == YT2_BOOT_PLAN_LOAD) {
                if (play_boot_resume(&state, &boot_plan)) {
                    do_load = 1;
                } else {
                    boot_to_title = 1;
                }
            } else if (boot_plan.kind == YT2_BOOT_PLAN_TITLE) {
                boot_to_title = 1;
            }
        }
        if (do_load) {
            state.have_save = 1;
            state.ingamemenu_scanned =
                yt2_ingamemenu_scan_slots(state.ingamemenu_slots, argv[1]);
            if (state.ingamemenu_scanned < 0) {
                yt2_error_abort(11);
            }
            printf("play: resumed party\n");
            printf("play: intro skipped\n");
        } else {
            /* Vanilla boot (fn_1B9D0): fresh party from the template,
               written straight back before anything shows; CURGAME
               is never read. */
            if (yt2_save_start(&state.world, &state.save) !=
                YT2_STATUS_OK) {
                fprintf(stderr, "yt2p-play: cannot start the party\n");
                goto done;
            }
            play_apply_boot_sound(&state, 1);
            /* fn_1B9D0 creates CURGAME (truncating it) before the
               slot scan (sub_01D84), so a short slot file aborts
               with code 11 leaving CURGAME empty, like vanilla. */
            if (yt2_file_save(state.save_path, state.save.bytes, 0u) !=
                    YT2_STATUS_OK) {
                fprintf(stderr, "yt2p-play: cannot start the party\n");
                goto done;
            }
            state.have_save = 1;
            state.ingamemenu_scanned =
                yt2_ingamemenu_scan_slots(state.ingamemenu_slots, argv[1]);
            if (state.ingamemenu_scanned < 0) {
                yt2_error_abort(11);
            }
            if (yt2_save_write(&state.save, state.save_path) !=
                    YT2_STATUS_OK) {
                fprintf(stderr, "yt2p-play: cannot start the party\n");
                goto done;
            }
            printf("play: new party\n");
            if (state.have_combat) {
                yt2_combat_new_party(&state.combat);
            }
            if (boot_to_title) {
                printf("play: intro skipped\n");
            } else {
                printf("play: intro start\n");
            }
        }
        if (yt2_present_hello(&presenter, &out) != YT2_STATUS_OK ||
            yt2_present_pace(&presenter, &out, options.tick_ms) !=
                YT2_STATUS_OK ||
            yt2_intro_init(&intro, &state.pictures, &state.world,
                           play_intro_emit, play_intro_poll,
                           &bridge) != YT2_STATUS_OK) {
            fprintf(stderr, "yt2p-play: cannot start the intro\n");
            goto done;
        }
        bridge.intro = &intro;
        /* /W is the canonical default (CH2.BAT); --no-flag-w reaches
           the bare-/B variant. /P is parsed but inert, exactly as
           shipped (start clears the bit before any consumer). */
        if (options.no_flag_w) {
            intro.flag_w = 0;
        }
        /* Live play lets the client draw the pointer. */
        intro.engine_cursor = 0;
        if (state.have_vbe) {
            intro.vbe_show = play_intro_vbe_show;
        }
        if (yt2_titlemenu_init(&titlemenu, &intro, options.tick_ms) != YT2_STATUS_OK) {
            fprintf(stderr, "yt2p-play: cannot start the menu\n");
            yt2_intro_free(&intro);
            goto done;
        }
        if (do_load) {
            transition = YT2_INTRO_TRANSITION_EMBARK;
        } else if (boot_to_title) {
            transition = yt2_titlemenu_run(&titlemenu);
        } else {
            transition = yt2_titlemenu_boot(&titlemenu);
        }
        printf("play: intro transition %s frames %u\n",
               play_intro_transition_name(transition), presented);
        state.tick = (unsigned int)intro.tick;
        if (bridge.failed) {
            fprintf(stderr, "yt2p-play: intro failure\n");
            yt2_intro_free(&intro);
            goto done;
        }
        if (bridge.quit ||
            transition == YT2_INTRO_TRANSITION_QUIT ||
            (options.frames != 0u && presented >= options.frames)) {
            printf("play: %u frames\n", presented);
            result = 0;
            yt2_intro_free(&intro);
            goto done;
        }
        while (running && (transition == YT2_INTRO_TRANSITION_CREATE ||
                            transition == YT2_INTRO_TRANSITION_LOAD ||
                            transition == YT2_INTRO_TRANSITION_EMBARK ||
                            transition == YT2_INTRO_TRANSITION_CLUEBOOK) &&
               (options.frames == 0u || presented < options.frames)) {
            if (transition == YT2_INTRO_TRANSITION_CREATE) {
                uint16_t seed = play_seed(&state);
                /* B1's roll seed (v_F7AC) is one global: fn_1797C
                   reseeds from the DOS time only while it is zero
                   and creation entry never resets it, so a second
                   creation in the same run continues the stream
                   instead of replaying the first roll. yt2_create
                   begin zeroes its session, so restore the seed
                   the previous creation session left behind. */
                uint16_t rng_seed = state.create.rng_seed;

                printf("play: create start\n");
                if (yt2_create_begin(&state.create, &state.save,
                                     &state.items, &state.pictures,
                                     &state.surface,
                                     seed) != YT2_STATUS_OK) {
                    printf("play: roster full\n");
                } else {
                    unsigned int bi;

                    state.create.rng_seed = rng_seed;
                    yt2_create_open_class(&state.create);
                    state.session_mode = 1;
                    state.create_sfx_seen = 0u;
                    /* The BIOS ring survives the menu: drain leftovers. */
                    for (bi = 0; bi < bridge.key_count; bi++) {
                        int dirty = 0;

                        session_key(&state, &bridge.keys[bi], &dirty);
                    }
                    bridge.key_count = 0;
                    if (run_session(&state, &out, &in, &presenter, &options,
                                    &presented, &running) != YT2_STATUS_OK) {
                        break;
                    }
                    state.session_mode = 0;
                    if (state.create.dirty &&
                        yt2_save_write(&state.save, state.save_path) ==
                            YT2_STATUS_OK) {
                        printf("play: save written\n");
                    }
                    printf("play: create done\n");
                }
            } else if (transition == YT2_INTRO_TRANSITION_LOAD) {
                printf("play: roster start\n");
                if (yt2_roster_begin(&state.roster, &state.save.party,
                                     &state.items, &state.pictures,
                                     &state.surface) != YT2_STATUS_OK) {
                    fprintf(stderr, "yt2p-play: cannot open roster\n");
                    break;
                }
                /* Deletions flush at confirm time; toggles/DONE stay in
                   memory like vanilla. */
                state.roster.flush = roster_flush_save;
                state.roster.flush_context = &state;
                state.session_mode = 2;
                state.roster_sfx_seen = 0u;
                /* The BIOS ring survives the menu: drain leftovers
                   (keys pressed during the intro/title transitions
                   fire in the roster, like vanilla). */
                {
                    unsigned int bi;

                    for (bi = 0; bi < bridge.key_count; bi++) {
                        int dirty = 0;

                        session_key(&state, &bridge.keys[bi], &dirty);
                    }
                    bridge.key_count = 0;
                }
                if (run_session(&state, &out, &in, &presenter, &options,
                                &presented, &running) != YT2_STATUS_OK) {
                    break;
                }
                state.session_mode = 0;
                printf("play: roster done party %u %u %u %u\n",
                       state.save.party.assigned[0],
                       state.save.party.assigned[1],
                       state.save.party.assigned[2],
                       state.save.party.assigned[3]);
            } else if (transition == YT2_INTRO_TRANSITION_EMBARK) {
                unsigned int assigned =
                    (unsigned int)state.save.party.assigned[0] +
                    (unsigned int)state.save.party.assigned[1] +
                    (unsigned int)state.save.party.assigned[2] +
                    (unsigned int)state.save.party.assigned[3];
                yt2_ingamemenu_exit ingamemenu_exit;

                /* fn_0D36C derives v_505E bit 0x200 from this sum on
                   the menu path; an empty party buzzes instead of
                   embarking. */
                if (assigned == 0u) {
                    printf("play: audio %u sfx 3\n", state.tick);
                    (void)yt2_present_audio_sample(
                        &presenter, &out, 3u,
                        yt2_world_sfx_offset(&state.world, 3u),
                        state.tick * 65535u);
                    if ((state.save.party.sound_state & 0x08u) == 0u) {
                        play_emit_speaker_pair(&presenter, &out,
                                               state.tick * 65535u);
                    }
                } else {
                    uint16_t seed = play_seed(&state);

                    /* fn_0D36C's fresh-embark leg runs fn_0ABEC;
                       the LOAD leg does not (means/flags ride the
                       save block into explore). */
                    if (!do_load) {
                        yt2_room_update_skill_flags(&state.save.party);
                    }
                    /* Enhanced LOAD skips the pre-game menu (its
                       masks have no Continue over a resumed save);
                       the session below opens the in-game menu.
                       Enhanced embark skips it too (intentional
                       deviation): a fresh party starts in the 3D
                       view, and loads move to the D menu (which
                       re-embarks below). Vanilla keeps the menu. */
                    if (!do_load && !yt2_boot_enhanced()) {
                        if (run_ingamemenu(&state, &out, &in, &presenter,
                                           &options, &presented, &running,
                                           state.ingamemenu_scanned ? 0x71u
                                                                    : 0x9Du,
                                           0, 0) != YT2_STATUS_OK) {
                            break;
                        }
                        ingamemenu_exit =
                            yt2_ingamemenu_result(&state.ingamemenu);
                        if (ingamemenu_exit == YT2_INGAMEMENU_EXIT_QUIT) {
                            running = 0;
                            break;
                        }
                        if (ingamemenu_exit !=
                            YT2_INGAMEMENU_EXIT_CONTINUE) {
                            /* NEWGAME-confirmed: B1's title-entry
                               reset (fn_0D36C) before the title
                               shows. */
                            if (play_title_reset(&state) !=
                                YT2_STATUS_OK) {
                                fprintf(stderr,
                                        "yt2p-play: cannot reset the "
                                        "party\n");
                                break;
                            }
                            /* The stream tick jumps ahead (never
                               backwards), pacing rebases, and the
                               fade-out darkens the in-game menu, not
                               a stale intro frame. */
                            play_intro_resync(&bridge, &intro, state.tick);
                            yt2_intro_adopt_screen(
                                &intro, state.surface.pixels,
                                state.palette.rgb);
                            transition = yt2_titlemenu_run(&titlemenu);
                            printf("play: intro transition %s frames %u\n",
                                   play_intro_transition_name(transition),
                                   presented);
                            if (bridge.failed) {
                                fprintf(stderr,
                                        "yt2p-play: intro failure\n");
                                break;
                            }
                            state.tick = (unsigned int)intro.tick;
                            continue;
                        }
                    }
                    printf("play: explore start\n");
                    state.session_out = &out;
                    state.session_presenter = &presenter;
                    state.session_presented = &presented;
                    if (yt2_room_init(&state.room, &state.world,
                                      &state.pictures, &state.save,
                                      &state.save.party,
                                      seed) != YT2_STATUS_OK) {
                        fprintf(stderr, "yt2p-play: cannot embark\n");
                        break;
                    }
                    /* Panel painter registered before embark (see the
                       load-from-explore site): the embark gather paints
                       the side panel through it. */
                    if (yt2_combat_init(&state.combat, &state.room,
                                        &state.save, &state.pictures,
                                        &state.world, &state.items,
                                        &state.surface) == YT2_STATUS_OK) {
                        state.have_combat = 1;
                        state.combat_sfx_seen = 0u;
                        state.room.panel_paint = yt2_combat_panel_paint;
                        state.room.panel_combat = &state.combat;
                    }
                    if (yt2_room_embark(&state.room, &state.surface,
                                        explore_present,
                                        &state) != YT2_STATUS_OK) {
                        fprintf(stderr, "yt2p-play: cannot embark\n");
                        break;
                    }
                    explore_flush_save(&state);
                    state.room.delay = explore_delay;
                    state.room.delay_context = &state;
                    if (state.have_combat) {
                        state.combat.compass_latch = 1u;
                    }
                    state.session_mode = 3;
                    state.titlemenu_requested = 0;
                    if (!do_load) {
                        /* BIOS ring leftovers reach explore (the
                           enhanced-load menu path keeps its own
                           first poll, like vanilla fn_0F2C0). */
                        unsigned int bi;

                        for (bi = 0; bi < bridge.key_count; bi++) {
                            int dirty = 0;

                            session_key(&state, &bridge.keys[bi],
                                        &dirty);
                        }
                        bridge.key_count = 0;
                    }
                    /* Enhanced LOAD lands on the in-game menu (the
                       run_session loop opens it on entry). */
                    if (do_load) {
                        state.ingametitlemenu_requested = 1;
                        do_load = 0;
                    }
                    if (run_session(&state, &out, &in, &presenter, &options,
                                    &presented, &running) != YT2_STATUS_OK) {
                        break;
                    }
                    state.session_mode = 0;
                    printf("play: explore done\n");
                }
            } else if (transition == YT2_INTRO_TRANSITION_CLUEBOOK) {
                play_title_cluebook(&state, &in, &out, &presenter,
                                    &options, &presented, &running);
                printf("play: cluebook done\n");
            }
            if (!running ||
                (options.frames != 0u && presented >= options.frames)) {
                break;
            }
            if (state.titlemenu_requested) {
                /* Explore/wipe-menu NEWGAME (fn_0D36C): reset the
                   party before the title shows, then clear. */
                state.titlemenu_requested = 0;
                if (play_title_reset(&state) != YT2_STATUS_OK) {
                    fprintf(stderr,
                            "yt2p-play: cannot reset the party\n");
                    break;
                }
            }
            play_intro_resync(&bridge, &intro, state.tick);
            yt2_intro_adopt_screen(&intro, state.surface.pixels,
                                   state.palette.rgb);
            transition = yt2_titlemenu_run(&titlemenu);
            printf("play: intro transition %s frames %u\n",
                   play_intro_transition_name(transition), presented);
            if (bridge.failed) {
                fprintf(stderr, "yt2p-play: intro failure\n");
                break;
            }
            state.tick = (unsigned int)intro.tick;
        }
        yt2_intro_free(&intro);
        if (state.have_save) {
            yt2_save_free(&state.save);
            state.have_save = 0;
        }
        printf("play: %u frames\n", presented);
        result = 0;
        goto done;
    }
    if (render_scene(&state) != YT2_STATUS_OK ||
        yt2_present_hello(&presenter, &out) != YT2_STATUS_OK ||
        yt2_present_pace(&presenter, &out, options.tick_ms) !=
            YT2_STATUS_OK ||
        yt2_present_frame(&presenter, &out, &state.surface, &state.palette,
                          1, state.tick) != YT2_STATUS_OK) {
        fprintf(stderr, "yt2p-play: cannot present the first frame\n");
        goto done;
    }
    presented = 1u;
    printf("play: present 1 scene %u sel %u", state.scene,
           play_sel(&state));
    if (state.scene == 2u) {
        printf(" leg %d", state.legend_line);
    }
    printf("\n");

    while (running && (options.frames == 0u || presented < options.frames)) {
        const uint8_t *frame;
        uint32_t length;
        int dirty = 0;
        int force = 0;
        int keys = 0;
        int poll;

        yt2_sleep_ms(options.tick_ms);
        state.tick++;
        state.press_this_tick = 0;
        if (yt2_folder_in_take_wrapped(&in)) {
            state.hello_sent = 0;
        }
        if (state.key_count > 0u) {
            play_key(&state, &state.key_queue[0], &dirty, &running);
            state.key_count--;
            memmove(&state.key_queue[0], &state.key_queue[1],
                    state.key_count * sizeof(state.key_queue[0]));
            keys = 1;
        }
        for (;;) {
            yt2_input_event event;

            poll = yt2_folder_in_poll(&in, &frame, &length);
            if (poll <= 0) {
                break;
            }
            if (yt2_input_decode_frame(frame, length, &event) != 1) {
                continue;
            }
            if (event.kind == YT2_INPUT_EVENT_KEY) {
                /* One key per tick, like the original's per-frame BIOS
                   ring drain; extras queue in arrival order.  Mouse and
                   control always flow, so a click's abs+button pair lands
                   on the position it names. */
                if (keys > 0) {
                    if (state.key_count <
                        sizeof(state.key_queue) /
                            sizeof(state.key_queue[0])) {
                        state.key_queue[state.key_count++] = event;
                    }
                    continue;
                }
                keys = 1;
            }
            switch (event.kind) {
            case YT2_INPUT_EVENT_HELLO:
                if (event.role == YT2_ROLE_CLIENT && event.version == 0 &&
                    !state.hello_sent) {
                    if (yt2_present_hello(&presenter, &out) !=
                            YT2_STATUS_OK ||
                        yt2_present_pace(&presenter, &out, options.tick_ms) !=
                            YT2_STATUS_OK) {
                        running = 0;
                    }
                    state.hello_sent = 1;
                }
                break;
            case YT2_INPUT_EVENT_KEYFRAME_REQUEST:
                dirty = 1;
                force = 1;
                break;
            case YT2_INPUT_EVENT_KEY:
                play_key(&state, &event, &dirty, &running);
                break;
            case YT2_INPUT_EVENT_MOUSE_MOVE:
                state.cursor_x += event.dx;
                state.cursor_y += event.dy;
                clamp_cursor(&state);
                dirty = 1;
                break;
            case YT2_INPUT_EVENT_MOUSE_ABS:
                state.cursor_x = (int)event.x;
                state.cursor_y = (int)event.y;
                clamp_cursor(&state);
                dirty = 1;
                break;
            case YT2_INPUT_EVENT_MOUSE_BUTTON:
                if (event.button == 0u && event.down == 1u) {
                    /* Single press selects; a second press inside the
                       window opens (the original's kind-6 event).  A press
                       landing on the phantom tick consumes it as a single,
                       the way the game merges it into the stale latch. */
                    if (state.phantom_pending) {
                        state.phantom_pending = 0;
                        play_press_at(&state, state.cursor_x, state.cursor_y,
                                      &dirty, &running);
                    } else if (state.have_last_press &&
                               state.tick - state.last_press_tick <
                                   PLAY_DOUBLE_CLICK_TICKS) {
                        play_open_at(&state, state.cursor_x, state.cursor_y,
                                     &dirty);
                        state.phantom_pending = 1;
                        state.phantom_tick = state.tick + 1u;
                        state.phantom_x = state.cursor_x;
                        state.phantom_y = state.cursor_y;
                        state.have_last_press = 0;
                    } else {
                        play_press_at(&state, state.cursor_x, state.cursor_y,
                                      &dirty, &running);
                    }
                    state.have_last_press = 1;
                    state.last_press_tick = state.tick;
                    state.press_this_tick = 1;
                }
                break;
            case YT2_INPUT_EVENT_QUIT:
                running = 0;
                break;
            default:
                break;
            }
        }
        if (poll < 0) {
            fprintf(stderr, "yt2p-play: input failure\n");
            break;
        }
        if (state.phantom_pending && !state.press_this_tick &&
            state.tick >= state.phantom_tick) {
            state.phantom_pending = 0;
            play_press_at(&state, state.phantom_x, state.phantom_y, &dirty,
                          &running);
            state.have_last_press = 1;
            state.last_press_tick = state.tick;
        }
        state.detail_tick++;
        yt2_music_advance(&state.music, state.tick * 65535u);
        if (state.rotation_countdown > 0u) {
            state.rotation_countdown--;
        }
        if (state.rotation_countdown == 0u) {
            state.rotation_countdown = PLAY_ROTATION_TICKS;
            state.rotation_phase =
                (state.rotation_phase + 1u) % YT2_PALETTE_ANIM_PHASES;
            dirty = 1;
        }
        if (dirty && running) {
            if (yt2_folder_out_take_wrapped(&out)) {
                force = 1;
            }
            if (render_scene(&state) != YT2_STATUS_OK ||
                yt2_present_frame(&presenter, &out, &state.surface,
                                  &state.palette, force,
                                  state.tick) != YT2_STATUS_OK) {
                fprintf(stderr, "yt2p-play: cannot present\n");
                break;
            }
            yt2_music_flush(&state.music);
            presented++;
            printf("play: present %u scene %u sel %u", presented, state.scene,
                   play_sel(&state));
            if (state.scene == 2u) {
                printf(" leg %d", state.legend_line);
            }
            printf("\n");
        }
    }
    printf("play: %u frames\n", presented);
    result = 0;

done:
    yt2_presenter_done(&presenter);
    yt2_folder_in_close(&in);
    yt2_folder_out_close(&out);
    if (state.have_save) {
        yt2_save_free(&state.save);
    }
    if (state.have_frame) {
        yt2_surface_free(&state.frame);
    }
    yt2_surface_free(&state.vbe);
    yt2_surface_free(&state.surface);
    yt2_world_free(&state.world);
    yt2_pictures_free(&state.pictures);
    return result;
}
