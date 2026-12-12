#ifndef YT2_COMBAT_H
#define YT2_COMBAT_H

#include <stddef.h>
#include <stdint.h>

#include "yt2/dialogue.h"
#include "yt2/paperdoll.h"
#include "yt2/items.h"
#include "yt2/party.h"
#include "yt2/pictures.h"
#include "yt2/room.h"
#include "yt2/savefile.h"
#include "yt2/status.h"
#include "yt2/surface.h"
#include "yt2/world.h"

/*
 * Explore combat (S rounds, formal combat, victory award) and the
 * chest UI (SPACE search/open/loot/close).
 *
 * Decoded dispatch (main loop in S0000/start, table-driven):
 * S (explore) sets v_5062 bit 0x100 and runs fn_0D620's main path:
 * every assigned member with a missile weapon (equipment[0],
 * status-checked, wear-counted) fires down the center columns
 * (0x31/0x2B/0x28/0x24/0x19): wall stop, glance, or monster hit,
 * then fn_15D89 damage with resistance halving, portrait-column
 * erase per shot, and the monster turn in the tail. A in explore
 * is a pure skip; in formal combat (v_5064 bit 0x1000) the main
 * loop runs fn_06382 instead, whose member turns take A as a melee
 * strike (equipment[2], raw HP subtract, per-weapon hit SFX).
 * Contact (step-onto or move-into) moves the record to the engaged
 * row and raises 0x1000; the death scan (sub_06BEF) zeroes kills,
 * accumulates the loot BCDs, and on victory clears 0x1000, credits
 * XP per survivor, credits the DGROUP purse (gold/ore/nuore),
 * and prints the award side panel. The purse never reaches the save
 * (DGROUP-only, parse zeroes it), but the quick access grid and the
 * currency pane read it live.
 * Rolls use the room's live v_F7AC seed; matrix runs set it
 * explicitly. SFX append to the session log (no driver here, so
 * the SoundWaitIdle gate always passes and nothing is dropped).
 * Paint is incremental like vanilla VRAM: engaged names, the
 * attacker highlight and the award side panel go straight onto the
 * borrowed surface; the next room render wipes them.
 *
 * In: monster melee damage/SFX/death (records 0x90AB via the
 * fn_08172 applier), monster missiles and the volley, the
 * second engager, S-round missile flight sprites, the fn_1C738
 * spell families, wall-column semantics and the 0xE54B table.
 * Poses, DoT, button flashes, injury levels, blood, target
 * select and the formal panel are in.
 *
 * SPACE searches the party cell then the faced cell (fn_11A11 over
 * the WORLD.DAT interactable table at 0x1A11C2) and dispatches on the
 * hit's flag word: 0x8000 chests open here, 0x2000/0x1000/0x400
 * (transfers, talk, stairs) dispatch in chest_search_action. A chest prompts for
 * the opener ("WHO WILL OPEN?", prompt 5; "WHO WILL SEARCH?", 6 when
 * the record has bit 0x2); the portrait click runs the trap roll
 * (difficulty record/100 vs 5*(level-diff)+thievery, d101 over the
 * threshold fires effect record%100) and sets the CURGAME unlock bit
 * (0xF7E8+idx/8), then the modal shows the 4x2 loot grid at the
 * bottom right with the 3x3 currency/quick access pane above it. Currency
 * takes (def flag 0x80/0x40/0x20) credit at once with SFX 7; plain
 * items go to the cursor and drop into the quick access pane (def flag
 * 0x2000 rejected with the SFX 3 buzz), onto portraits (equip slots
 * with the weight check, pack insert fallback), back into the loot
 * (own items only, taken bit cleared) or onto the ground (prompt 4
 * confirm). SPACE closes: the taken byte flushes to CURGAME
 * (0xFA6C+idx) and explore re-renders. The modal holds the clock
 * (v_50F6 bit 0x6000 clear) like combat; rotation continues.
 *
 * Vanilla bug kept as an exception (see porting notes): quick-access-pane
 * drops land in DGROUP staging (0x9569) that nothing ever writes
 * back to the roster, so they vanish on close; only portrait drops
 * persist. B2 replicates the staging exactly.
 */

#define YT2_COMBAT_SFX_LOG 64u
#define YT2_COMBAT_ATTACKERS_MAX 4u
#define YT2_COMBAT_QUEUE_MAX 7u
#define YT2_COMBAT_ENGAGED_MAX 3u

#define YT2_CHEST_SLOTS 8u
#define YT2_QUICK_ACCESS_SLOTS 6u

/* Stat-sheet panel art (sub_09A1D blit at (15,23)), 8-bit indices. */
#define YT2_SHEET_ART_X 15
#define YT2_SHEET_ART_Y 23
#define YT2_SHEET_ART_W 210u
#define YT2_SHEET_ART_H 105u
extern const uint8_t
    yt2_sheet_art[YT2_SHEET_ART_H][YT2_SHEET_ART_W];
#define YT2_CHEST_RECORD_SIZE 26u

/* WORLD.DAT offsets behind the EMS work pages (boot sub_02001/02064). */
#define YT2_CHEST_RECORDS_OFFSET 0x7E5BAu
#define YT2_CHEST_OBJECTS_OFFSET 0x822AAu
#define YT2_CHEST_SEARCH_OFFSET 0x1A11C2u

/* CURGAME bit files (fn_18330/fn_1834F): taken bytes per chest, unlock
   bits packed 8 per byte. */
#define YT2_CHEST_TAKEN_OFFSET 0x0FA6Cu
#define YT2_CHEST_UNLOCK_OFFSET 0x0F7E8u

/* One sub_07A66 staging entry: loot id and count/charges. */
typedef struct yt2_chest_slot {
    uint16_t id;
    uint16_t count;
} yt2_chest_slot;

/* One fn_08172 damage slot (DGROUP 0x0C4A, stride 0x14, per member
   index): the staged effect id, target member, status bits and
   damage/amount. Positions (+0/+2/+4/+6) are static portrait
   origins, derived at paint time instead of stored. */
typedef struct yt2_combat_damage {
    unsigned int effect;  /* +8: v_50DA effect id */
    int member;           /* +0x0C: assigned index 0-3, -1 = empty */
    uint16_t status;      /* +0x0E: v_0C34 status bits */
    uint16_t amount;      /* +0x10: v_0C36 damage (or item id) */
    uint16_t aux;         /* +0x12: second word (offsets/die) */
    int staged;           /* +0x0A nonzero: slot has an effect */
} yt2_combat_damage;

#define YT2_COMBAT_DAMAGE_SLOTS 4u

/* One sub_06AC5 queue entry: a member (assigned index) or a monster
   (engaged-row index), ordered by initiative descending. */
typedef struct yt2_combat_entry {
    int monster;          /* 0: member, 1: monster */
    unsigned int index;   /* assigned 0..3 or engaged 0..2 */
    uint16_t initiative;  /* roster dexterity or record +0x56 */
    uint16_t flags;       /* +6: 0x8000 monster, 0x4000 resolved */
} yt2_combat_entry;

typedef struct yt2_combat {
    yt2_room *room;             /* borrowed: objects, flags, rng, tick */
    yt2_save *save;             /* borrowed: persistence */
    const yt2_pictures *pictures; /* borrowed */
    const yt2_world *world;     /* borrowed: monster/item defs */
    const yt2_items *items;     /* borrowed: equipment checks */
    yt2_surface *surface;       /* borrowed: paint target */
    unsigned int sfx[YT2_COMBAT_SFX_LOG];
    unsigned int sfx_count;
    /* Round scratch (v_5074 words, v_0CDE, v_0C34/36/38). */
    uint16_t damage[YT2_COMBAT_ATTACKERS_MAX];
    unsigned int members_left;
    uint16_t status_bits;
    uint16_t damage_roll;
    uint16_t resist_bits;
    /* Formal-combat state (v_5390 queue, v_50C0 member, v_5070
       attacker roster slot, v_51BA engaged target). */
    yt2_combat_entry queue[YT2_COMBAT_QUEUE_MAX];
    unsigned int queue_count;
    unsigned int queue_pos;
    unsigned int current;   /* assigned index serving its turn */
    unsigned int attacker;  /* 1-based roster slot, 0 = none */
    int target;             /* engaged index, -1 = none */
    /* Kill award BCDs (v_51B6 gold, v_5392 nuore, v_5396 ore,
       v_51B2 XP): four big-endian BCD bytes each, low word used.
       Slots are [0] gold, [1] nuore, [2] ore, [3] XP, matching the
       fn_12EA0 accumulation order (loot +0/+4/+8/+12). */
    uint8_t award[4][4];
    /* Last award snapshot for repaint (the side panel zeroes live). */
    uint8_t last_award[4][4];
    int award_pending;
    /* Chest UI (v_5558 index, v_556A record, v_5568 taken mask,
       v_512C opener, v_40E2/40E4/40E6 carried, v_5060 bit 0x200). */
    int chest_open;
    int chest_prompt;
    uint16_t chest_index;
    uint8_t chest_record[YT2_CHEST_RECORD_SIZE];
    uint8_t chest_taken;
    unsigned int chest_opener;
    yt2_chest_slot chest_staging[YT2_CHEST_SLOTS];
    yt2_chest_slot quick_access[YT2_QUICK_ACCESS_SLOTS];
    uint16_t chest_cursor;
    uint16_t chest_carried;
    uint16_t chest_carried_weight;
    uint16_t chest_carried_count;
    /* Side panel message for repaint (prompt, take credit, trap/lock,
       currency trio). Rows are explicit: takes/prompt pack from
       row 96, the currency pairs skip a row each (fn_1765A). */
    char chest_side_panel[6][24];
    uint8_t chest_side_panel_color[6];
    uint8_t chest_side_panel_num_color[6]; /* first-char overpaint (rest receipt) */
    int chest_side_panel_row[6];
    unsigned int chest_side_panel_lines;
    /* The repaint clears the compass row when set (prompt, instant
       take, pack/portrait drop); cursor takes keep the stale label.
       Consumed by repaint. */
    unsigned int chest_side_panel_compass;
    /* v_505E bit 8 mirror: takes, pickups, swaps, drop-backs and
       the currency pane set it; gated clears consume it. Persists
       across close/cancel like the original. */
    unsigned int chest_side_panel_sticky;
    /* The repaint keeps the surface (no gather) when set: the
       currency pane overpaints the stale frame (loc_0023B).
       Consumed by repaint. */
    unsigned int chest_paint_stale;
    /* The repaint paints the compass fresh when set (explore
       returns: close, prompt cancel); combat rounds keep the
       stale row. Consumed by repaint. */
    unsigned int chest_compass_fresh;
    /* Embark latch for the menu-continue gather: set when explore
       is entered by embark (fresh/load), consumed by the camp
       tail gather or by the next menu-continue gather.  Unlike
       chest_compass_fresh it survives intervening explore
       repaints (B1 paints the label at embark and again at the
       first menu close, but not after a camp). */
    unsigned int compass_latch;
    /* Message-queue counter ([v_5560]+2, 0x6ED6/0x6EEE select). */
    uint16_t chest_messages;
    /* Saved panel bits (explore_flags & 0x7000) across the modal
       and the formal fight (B1 pushes them on the stack); each
       side restores its own on close/victory. */
    uint16_t panel_saved_modal;
    int panel_saved_modal_valid;
    uint16_t panel_saved_formal;
    int panel_saved_formal_valid;
    /* Counter base (v_5560): 0x6ED6, or 0x6EEE when the search hit
       the party cell (v_50CC == 1). The word aliases view column
       46/49's object id, so the open/close ++/-- flips the chest
       picture while the modal is up. */
    uint16_t chest_v5560;
    /* Pressed verb button (WorkSeg persistence): 0, or the pressed
       icon pic (4 swords, 6 sun) the A/C verbs flash while they
       resolve. The panel painter reads it; verbs set/clear it. */
    unsigned int button_pressed;
    /* Damage slots (fn_08120 clears, sub_06C82 stages, fn_08172
       applies). The chest trap uses the same DGROUP words at a
       different time; the lifecycles never overlap. */
    yt2_combat_damage damage_slots[YT2_COMBAT_DAMAGE_SLOTS];
    /* Wipe pending (fn_15FBC found no live member): the death
       screen is painted, and the caller runs menu 0x70 + load.
       Cleared when the caller takes it. */
    int death_pending;
    /* Menu requested by a verb click (sun/disk, explore/formal):
       the caller nests the in-game menu (mask 0xFE explore,
       0x5E formal per menu_formal). Cleared when taken. */
    int menu_requested;
    int menu_formal;
    /* Member page painted (fn_16044): the caller skips its trailing
       repaint (which would wipe the page). Cleared when taken. */
    int member_page;
    unsigned int member_page_member; /* assigned index on the page */
    int transport_info_open;         /* fn_19299 info modal live */
    unsigned int transport_info_index; /* ride index while open */
    /* Stat sheet open (fn_09619) for assigned member 1..4, 0 when
       closed. The sheet owns input like the chest modal. */
    unsigned int sheet_open;
    /* Pack UI open (fn_08763): picked-member bits (B1 v_5060
       0x4000/0x2000/0x1000/0x800), 0 when closed. The current
       member (B1 v_50C0) is 1..4 while open. */
    unsigned int pack_open;
    unsigned int pack_current;
    /* Dialogue pack modes stage (not carry) the picked pack item:
       the member (1..4) and pack slot it came from, so SPACEBAR
       transforms and close restore write the slot back. */
    unsigned int pack_carried_member;
    unsigned int pack_carried_slot;
    int pack_carried_valid;
    /* Dialogue modal (fn_07C4A): nonzero while a talk session runs;
       the session state lives in dialogue. */
    int dialogue_open;
    yt2_dialogue dialogue;
    /* Pack-over-dialogue mode (v_5060 bits): 0 none, 4 repair,
       8 enhance (fn_0B25A/fn_0B195). */
    unsigned int dialogue_pack_mode;
    int sell_journal_valid; /* fn_0B30B sell undo journal (5100/5104/5106) */
    unsigned int sell_journal_id;
    unsigned int sell_journal_count;
    unsigned int sell_journal_weight;
    uint32_t sell_journal_price;
    /* Buy arm (fn_0B00F): quantity entry over the dialogue. */
    int dialogue_buy_open;
    int dialogue_buy_error;
    unsigned int dialogue_buy_type;
    char dialogue_buy_text[36];
    unsigned int dialogue_buy_len;
    /* Riddle editor (fn_0A6BC) shares the buy text buffer (sized for
       its 34-char line; the buy editor caps at 11). */
    int dialogue_object; /* chest modal opened by a dialogue record */
    int dialogue_picker_open; /* fn_0B383 member picker (dialog 10) */
    int dialogue_bonus_open; /* fn_09484 bonus-spend screen */
    /* Transfer password editor (fn_0A834 mode 0x2000) + stairs cards. */
    int transfer_open;
    unsigned int transfer_pending_id;
    unsigned int transfer_dialog;
    char transfer_text[13];
    unsigned int transfer_len;
    int stairs_show;
    yt2_palette palette_override; /* stairs-show DAC override */
    int palette_override_on;
    unsigned int stairs_card;
    unsigned int stairs_card_lit;
    int exit_pending; /* stairs interlude done: quit to DOS */
    /* Cast menu (fn_0DE48): the spell list for cast_caster. */
    int cast_open;
    int cast_target_open;
    int cast_confirm_open;
    unsigned int cast_caster; /* assigned index 1..4 */
    unsigned int cast_page;
    unsigned int cast_selected; /* index into cast_list */
    unsigned int cast_count;
    unsigned int cast_last_caster; /* roster slot (v_94BD, runtime) */
    int spell_item_cast; /* v_5064&80h: solver damage is fixed w84 */
    uint16_t spell_last_damage; /* v_0C36 after the last solve */
    /* Cursor-spell arm (loc_1C933, fn_0A444 click resolution). */
    int cast_cursor_armed;
    int cast_cursor_confirm; /* dialog-4 drop confirm pending */
    /* Placement target picked at the confirm click: 0 = caster
       pack fallback, 1 = pack cell, 2 = chest loot cell. */
    int cast_cursor_target_kind;
    unsigned int cast_cursor_target_member;
    unsigned int cast_cursor_target_cell;
    int cast_cursor_x;
    int cast_cursor_y;
    uint16_t cast_cursor_value; /* v_40E2 */
    uint16_t cast_cursor_hp;    /* v_40E4 */
    uint16_t cast_cursor_word;  /* v_40E6 */
    yt2_cast_entry cast_list[YT2_CAST_MAX_SPELLS];
    int dialogue_picker_translate; /* picker is the translator (dialog 11) */
    int dialogue_picker_itemuse; /* picker is a potion/scroll target */
    unsigned int dialogue_picker_item;
    unsigned int dialogue_picker_pack_member;
    int password_target_open; /* fn_199A8 target wait (keyring/password) */
    unsigned int password_target_item;
    int password_target_kind; /* 0 keyring (fn_19CD2), 1 password (fn_19A3D),
                                 2 potion attack (fn_1AFF2 &1 arm) */
    int spell_choice_open;    /* dialog 32 USE ITEM?/LEARN SPELL? */
    unsigned int spell_choice_item_id;
    unsigned int spell_choice_spell_id;
    unsigned int spell_choice_pack_member;
    unsigned int picker_spell_id;
    unsigned int picker_spell_item_id;
    unsigned int picker_spell_caster;
    unsigned int picker_learn_spell_id;
    unsigned int picker_learn_item_id;
    unsigned int picker_weapon_item_id;
    unsigned int picker_weapon_ax_base;
    unsigned int weapon_saved_member; /* fn_1C64A cached picker member */
    int picker_statleg; /* picker is an fn_1AEAE stat-leg use */
    int picker_temple; /* picker is the Brown Potion temple exchange */
    int temple_choice_open; /* dialog 23 ore/nuore choice */
    unsigned int temple_member; /* roster slot for the exchange */
    unsigned int picker_lore_record_id;
    uint16_t picker_lore_row_word2;
    int drop_confirm_open; /* fn_0A444 dialog-4 ground-drop confirm */
    int lore_open; /* fn_1BBF0 pager live */
    uint32_t lore_off;
    unsigned int lore_avail;
    unsigned int lore_lines;
    unsigned int lore_pos;
    int lore_shadow;
    unsigned int lore_per_col;
    unsigned int lore_per_page;
    unsigned int lore_zeros;
    unsigned int lore_bank;
    unsigned int lore_pic;
    unsigned int lore_pic_x;
    unsigned int lore_pic_y;
    uint16_t lore_cols[2][3]; /* x, y, color per column */
    unsigned int lore_col_count;
    int scout_active;         /* sub_1B869 viewpoint held until a key */
    uint16_t scout_x;
    uint16_t scout_y;
    uint16_t scout_facing;
    uint16_t scout_tf_flags;
    unsigned int map_use_item; /* 30/31 pending map modal (tool_play) */
    unsigned int dialogue_pending_npc; /* speaker!=0 open awaiting pick */
    int dialogue_riddle_open;
    int dialogue_riddle_wait; /* 0 none, 1 wrong-answer wait, 2 right */
    /* Pack-open panel stash (B1 pushes 946F&0x7000 around fn_08763). */
    uint16_t panel_saved_pack;
    int panel_saved_pack_valid;
    /* Shared paperdoll-verb context (fn_1672C/16925/0B3D2/16532): bound
       to the save's store region and allocator at init. */
    yt2_paperdoll_ctx paperdoll;
    /* Pack-entry viewport snapshot (B1 sub_092F2's EMS stash,
       x8-231/y8-143): restored on pane toggle-off (sub_091AF)
       and nested sheet close (sub_092C2). Valid once a pack
       opens from zero. */
    uint8_t pack_backdrop[136][224];
    int pack_backdrop_valid;
    /* Save power (v_555C): monster +0x52, spell id, or event
       param feeding fn_17D2C as the difficulty. */
    uint16_t save_power;
    /* Rolled effect id (v_50DA): picked by the effect roll,
       staged into every slot this turn. */
    unsigned int effect_id;
    /* Status mask words (v_5AA2/v_5A7E, camp-owned, zero until
       camp lands): gate the sub_08386 status clear. */
    uint16_t status_mask_any;
    uint16_t status_mask;
    /* Trap staging damage words (0x0C4A slots +0x10, never cleared). */
    uint16_t chest_effect_damage[4];
    /* Instance mint (fn_16532): bump counter (v_95FD) and the last
       save index (v_9053, set by every taken/unlock access). */
    uint16_t chest_instance_next;
    uint16_t chest_save_index;
} yt2_combat;

int yt2_combat_init(yt2_combat *combat, yt2_room *room, yt2_save *save,
                    const yt2_pictures *pictures, const yt2_world *world,
                    const yt2_items *items, yt2_surface *surface);

/*
 * One explore key (S/A/SPACE/...). Runs the action to quiescence,
 * re-renders explore, paints the combat overlays (engaged names,
 * attacker highlight, award side panel) and presents. Returns OK when
 * handled (an explore A is a handled skip).
 */
int yt2_combat_key(yt2_combat *combat, unsigned int ascii,
                   yt2_room_present_fn present, void *context);

/* F-key member pick (B1 fn_0A834/fn_09619): the chest opener prompt
   answers F1-F4 with the opener, everywhere else F1-F4 open the
   stat sheet (or switch it). Number is 1-based. Consumed-but-silent
   picks (an unassigned slot, B1's repoll) still return OK. */
int yt2_combat_fkey(yt2_combat *combat, unsigned int number,
                    yt2_room_present_fn present, void *context);
/* Cast paging keys (PgUp/PgDn/Home/End scancodes). */
int yt2_combat_cast_page_key(yt2_combat *combat, unsigned int scancode,
                             yt2_room_present_fn present, void *context);

/* B1's fn_06382 entry on fresh formal contact (no queue yet): build
   the queue, run pending leading monster turns, and set the first
   member current (the caller repaints the border). Silent unless
   formal with an empty queue; never runs under the chest
   prompt/modal (B1's fn_073E3 owns input there). */
void yt2_combat_formal_entry(yt2_combat *combat,
                             yt2_room_present_fn present, void *context);

/*
 * Explore idle pulse (main-loop loc_00083): with the v_5062 0x20
 * latch set in explore, run the monster turn (fn_13056, which
 * clears the latch and flags shooters) then the missile volley
 * (fn_12A96).  yt2_combat_explore_volley is the volley alone (the
 * loc_0131F tail after the post-move monster turn).  Both no-op in
 * formal combat.
 */
int yt2_combat_explore_pulse(yt2_combat *combat,
                             yt2_room_present_fn present, void *context);
/*
 * Step-cell drain (fn_09F1C damage arms): consume the room
 * cell_pending request, stage damage slots per arm (first-only
 * purse, equip via fn_0AD46 staging, default amount), apply.
 */
void yt2_combat_cell_drain(yt2_combat *combat,
                           yt2_room_present_fn present, void *context);

int yt2_combat_explore_volley(yt2_combat *combat,
                              yt2_room_present_fn present, void *context);

/* Re-render explore with the current overlays (repaint after a tick). */
int yt2_combat_repaint(yt2_combat *combat, yt2_room_present_fn present,
                       void *context);

/* Mapping-skill refusal text (sub_125C7) for the M/W tier gates. */
int yt2_combat_skill_fail_text(yt2_combat *combat,
                               yt2_room_present_fn present, void *context);

/* New parties reset the container store allocator (B1 v_95FD 2,
   v_95FF 0); call once when the roster finishes a fresh party. */
void yt2_combat_new_party(yt2_combat *combat);

/* Modal-close restore: same, but portraits (and the border) stay
   retained like B1's gather. */
int yt2_combat_repaint_keep_portraits(yt2_combat *combat,
                                      yt2_room_present_fn present,
                                      void *context);

/* Explore/formal click (arrows, verbs, targets, viewport, chest UI).
   Formal verbs present through the callback like keys do. */
int yt2_combat_click(yt2_combat *combat, int x, int y, int right,
                     yt2_room_present_fn present, void *context);

/*
 * Repaint open sheet numbers/panes over a fresh idle render (B1's
 * fn_10E6A never repaints the scene bitmap, so they persist; B2's
 * idle render would wipe them). No-op unless a sheet or the pack
 * UI is open; never presents.
 */
void yt2_combat_sheet_retain(yt2_combat *combat);

/*
 * Door bump (loc_01236/fn_0784D): paint the facing door's lock
 * info for the saved opener (active[0], else assigned[0]) and
 * latch the side-panel sticky bit. Consumes the room pending
 * flag; no-op without one or without a door record.
 */
int yt2_combat_door_bump(yt2_combat *combat,
                         yt2_room_present_fn present, void *context);

/*
 * Idle effects (fn_0A14B): gated on f505e&0x1800. Alt survival
 * leg (transfer bit 1) fires per call; the 40-call cadence legs
 * stage effect 2 (HP) then effect 14 (MP) by status bits.
 */
void yt2_combat_idle_effects(yt2_combat *combat,
                             yt2_room_present_fn present, void *context);

/*
 * Left-hold (B1's 50CC 6 press): a held portrait opens the stat
 * sheet; pack-open item cells peek the fn_11D04 receipt
 * (loc_08925, formal nested pack included).
 */
int yt2_combat_hold(yt2_combat *combat, int x, int y,
                    yt2_room_present_fn present, void *context);

/*
 * Right-hold (B1's 50CC 0x0A press): a held bottom strip toggles
 * the pack UI (loc_0052C opens, loc_08BC9 closes). Only in
 * explore/formal outside the chest modal and the sheet.
 */
int yt2_combat_rhold(yt2_combat *combat, int x, int y,
                     yt2_room_present_fn present, void *context);

/* SFX log drain for the gate. */
unsigned int yt2_combat_sfx_count(const yt2_combat *combat);
unsigned int yt2_combat_sfx_at(const yt2_combat *combat, unsigned int index);

/* fn_0EBD6 opens the nested menu with fn_06EA4: consume the side panels so a
   pending award or message never paints under the menu. */
void yt2_combat_menu_open(yt2_combat *combat);

/* fn_117AC + fn_11836 fill: the explore top-right panel by state
   (0x2000 chapter, 0x1000 pack, else the 9x7 minimap). The room
   calls it on gathers; callers present (stale, never gather). */
void yt2_combat_panel_paint(yt2_combat *combat, yt2_surface *dst);

/* F5 (B1 path B): QUICK ACCESS<->MAP with the skill, QUICK ACCESS<->CHAPTER else;
   paints, blips, presents stale. Silent ERROR when formal. */
int yt2_combat_panel_toggle(yt2_combat *combat,
                            yt2_room_present_fn present, void *context);

#endif /* YT2_COMBAT_H */
