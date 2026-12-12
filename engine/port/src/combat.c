#include "yt2/combat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "yt2/boot.h"
#include "yt2/classes.h"
#include "yt2/create.h"
#include "yt2/cursor.h"
#include "yt2/item_detail.h"
#include "yt2/lore_tables.h"
#include "yt2/weapon_table.h"
#include "yt2/mapview.h"
#include "yt2/text.h"

/* Init-block constants (sub_02064 neighborhood): SFX ids, panel
   colors, and the missile-id window for the portrait tint. */
#define COMBAT_SFX_ROUND 29u
#define COMBAT_SFX_HIT 13u
#define COMBAT_SFX_MISS 30u
#define COMBAT_SFX_GLANCE 6u
#define COMBAT_SFX_VICTORY 7u
#define COMBAT_MISSILE_LO 542u
#define COMBAT_MISSILE_HI 547u

/* Staging occupied flags (+0x15C): 0x1000 cell-11 bag, 0x2000 /
   0x4000 / 0x8000 pack bags (slots 1C8 / 1A2 / 17C). */
#define COMBAT_STAGE_CELL11 0x1000u
#define COMBAT_STAGE_PACK \
    ((unsigned int)(0x2000u | 0x4000u | 0x8000u))

/* fn_0AD9D weapon kinds (equipment slot, wear counter, wear cap). */
#define COMBAT_WEAR_MISSILE 0u
#define COMBAT_WEAR_MELEE 1u
#define COMBAT_WEAR_SPELL 2u
#define COMBAT_WEAR_CAP_MISSILE 0x78u
#define COMBAT_WEAR_CAP_MELEE 0x50u
#define COMBAT_WEAR_CAP_SPELL 0x14u

/*
 * fn_0D620 range bands: the missile is drawn at 0x31 first, then the
 * 0x2E/0x2B/0x28/0x24/0x19 columns are drawn and checked far to near.
 */
static const unsigned int combat_bands[] = {0x2Eu, 0x2Bu, 0x28u, 0x24u,
                                            0x19u};



/* Damage/effect records (DGROUP 0x90AB, 50 x 12 bytes, static init
   data, identical boot to post-game): +0 SFX, +2 portrait pic,
   +4/+6 damage range, +8/+0x0A dispatch flags. Event ids
   (v_555E - 50) address the whole table; monsters and missiles
   use 2/15/24/25/44/26/27. Bytes 45-49 read as-is like B1. */
static const uint8_t combat_effects[50][12] = {
    {0x28u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x04u},
    {0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x02u},
    {0x0Du, 0x00u, 0x02u, 0x00u, 0x01u, 0x00u, 0x0Au, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Eu, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u},
    {0x09u, 0x00u, 0x03u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x09u, 0x00u, 0x03u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x40u, 0x00u, 0x10u},
    {0x09u, 0x00u, 0x04u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x09u, 0x00u, 0x04u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x20u, 0x00u, 0x10u},
    {0x0Au, 0x00u, 0x07u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Au, 0x00u, 0x07u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x08u, 0x00u, 0x10u},
    {0x0Bu, 0x00u, 0x08u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Bu, 0x00u, 0x08u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x88u, 0x00u, 0x00u, 0x10u},
    {0x08u, 0x00u, 0x05u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Cu, 0x00u, 0x06u, 0x00u, 0x01u, 0x00u, 0x05u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x3Au, 0x00u, 0xE6u, 0x00u, 0x01u, 0x00u, 0x0Fu, 0x00u, 0x08u, 0x00u, 0x00u, 0x00u},
    {0x07u, 0x00u, 0x09u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u},
    {0x00u, 0x00u, 0x09u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x04u, 0x00u, 0x00u, 0x00u},
    {0x00u, 0x00u, 0x09u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u},
    {0x0Eu, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x41u},
    {0x0Eu, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u, 0x40u},
    {0x0Du, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u, 0x40u},
    {0x0Du, 0x00u, 0xE1u, 0x00u, 0x01u, 0x00u, 0x09u, 0x00u, 0x10u, 0x40u, 0x00u, 0x10u},
    {0x28u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x04u},
    {0x3Au, 0x00u, 0xE6u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x08u, 0x00u, 0x00u, 0x00u},
    {0x0Du, 0x00u, 0xE1u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x80u, 0x00u, 0x10u},
    {0x0Du, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x20u, 0x02u, 0x00u, 0x10u},
    {0x3Eu, 0x00u, 0xE5u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x3Du, 0x00u, 0xE3u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x3Au, 0x00u, 0xE6u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Du, 0x00u, 0xE2u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x20u, 0x00u, 0x10u},
    {0x0Du, 0x00u, 0xE2u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0xE0u, 0x00u, 0x10u},
    {0x0Du, 0x00u, 0xE1u, 0x00u, 0x01u, 0x00u, 0x04u, 0x00u, 0x10u, 0x80u, 0x00u, 0x10u},
    {0x0Cu, 0x00u, 0x06u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x3Fu, 0x00u, 0xE4u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Au, 0x00u, 0x07u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Bu, 0x00u, 0x08u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x3Au, 0x00u, 0xE6u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x10u, 0x00u, 0x10u},
    {0x3Du, 0x00u, 0xE3u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x20u, 0x01u, 0x00u, 0x10u},
    {0x08u, 0x00u, 0x05u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u},
    {0x0Du, 0x00u, 0x02u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x04u, 0x00u, 0x10u},
    {0x3Fu, 0x00u, 0xE4u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x08u, 0x00u, 0x10u},
    {0x0Bu, 0x00u, 0x08u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x88u, 0x00u, 0x00u, 0x10u},
    {0x3Eu, 0x00u, 0xE5u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u},
    {0x12u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x04u},
    {0x0Du, 0x00u, 0xE1u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x10u, 0x40u, 0x00u, 0x10u},
    {0x00u, 0x00u, 0x06u, 0x80u, 0x00u, 0x00u, 0x18u, 0x50u, 0x00u, 0x00u, 0x26u, 0x00u},
    {0x00u, 0x00u, 0x55u, 0x00u, 0x00u, 0x01u, 0x00u, 0x00u, 0x00u, 0x01u, 0x70u, 0x00u},
    {0x00u, 0x02u, 0x60u, 0x00u, 0x00u, 0x04u, 0x95u, 0x00u, 0x00u, 0x07u, 0x97u, 0x00u},
    {0x00u, 0x12u, 0x50u, 0x00u, 0x00u, 0x21u, 0x90u, 0x00u, 0x00u, 0x34u, 0x00u, 0x00u},
    {0x00u, 0x46u, 0x00u, 0x00u, 0x00u, 0x66u, 0x00u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u},
};

/* Award side panel texts (DGROUP strings at fn_1345B's call sites). */
#define COMBAT_TEXT_GOLD "GOLD COINS:"
#define COMBAT_TEXT_ORE "MAGIC ORE: "
#define COMBAT_TEXT_NUORE "NUORE: "
#define COMBAT_TEXT_XP "EXPERIENCE:"

static void combat_dot_death(void *context, yt2_room_object *obj);
static void combat_monster_turn(yt2_combat *combat, unsigned int engaged,
                                yt2_room_present_fn present, void *context);
static void combat_build_queue(yt2_combat *combat);
static void combat_paint_highlight(yt2_combat *combat);
static void combat_transport_grid_paint(yt2_combat *combat);
static uint32_t combat_cast_bcd_value(const uint8_t bcd[4]);
static void combat_cast_bcd_set(uint8_t bcd[4], uint32_t value);
static int combat_transfer_consume(yt2_combat *combat, unsigned int id);
static int combat_pack_staged_price(yt2_combat *combat, unsigned int id,
                                    const uint8_t *def, uint8_t out[4]);
static void combat_flush_staged(yt2_combat *combat);
static int combat_timer_transform(yt2_combat *combat, unsigned int from,
                                 unsigned int to);
static int combat_timer_off(yt2_combat *combat, unsigned int t);
static uint8_t *combat_bolt_stage(yt2_combat *combat, unsigned int target,
                                  unsigned int picid,
                                  const uint8_t *shade_src);
static int combat_transfer_attempt(yt2_combat *combat, unsigned int id,
                                   int *paint);
static void combat_dialogue_save_party(yt2_combat *combat);
static void combat_facing_neighbor(const yt2_party *party, int *x, int *y);
static void chest_set_side_panel(yt2_combat *combat, const char *l0,
                                 uint8_t c0, const char *l1, uint8_t c1,
                                 const char *l2, uint8_t c2);
static int combat_loot_peek(yt2_combat *combat, int x, int y,
                            yt2_room_present_fn present, void *context);
static void combat_lock_info(yt2_combat *combat, yt2_character *member,
                             uint16_t flags, uint16_t word);
static void chest_close(yt2_combat *combat);
static void chest_close_ex(yt2_combat *combat, int quiet);
static int combat_quick_right(yt2_combat *combat, int x, int y, int in_chest,
                              yt2_room_present_fn present, void *context);
static void combat_paint_sheet(yt2_combat *combat,
                               const yt2_character *member, unsigned int slot);
static void combat_paint_sheet_panel(yt2_combat *combat,
                                     const yt2_character *member);
static void member_stats(yt2_combat *combat, const yt2_character *member);
static yt2_character *combat_dialogue_speaker(yt2_combat *combat);
static yt2_character *combat_dialogue_opener(yt2_combat *combat);
static void combat_facing_neighbor(const yt2_party *party, int *x, int *y);
static void combat_delay(yt2_combat *combat, unsigned int ticks);
static void combat_rederive(yt2_combat *combat, yt2_character *member);
static void combat_recompute(yt2_combat *combat, yt2_character *member);
static void combat_write16(uint8_t *bytes, uint16_t value);
static int combat_cast_execute_record(yt2_combat *combat,
                                      const yt2_cast_spell *record_in,
                                      unsigned int spell_id,
                                      unsigned int caster_assigned,
                                      yt2_character *caster, int target,
                                      yt2_room_present_fn present,
                                      void *context, int deduct);
static void combat_lore_paint(yt2_combat *combat);
static void combat_slots_clear(yt2_combat *combat);
static void combat_item_name_side_panel(yt2_combat *combat, unsigned int id);
static void combat_item_bonus_apply(yt2_combat *combat, unsigned int slot,
                                    unsigned int id, int plus, int statleg);
static void combat_apply_damage(yt2_combat *combat,
                                yt2_room_present_fn present, void *context);
static void combat_check_wipe(yt2_combat *combat,
                              yt2_room_present_fn present, void *context);
static unsigned int combat_item_die(yt2_combat *combat, unsigned int id,
                                    unsigned int *cls);
static void chest_bcd_sub(uint8_t *dst, const uint8_t *src);
static unsigned int chest_skill_roll(yt2_combat *combat, unsigned int level,
                                     unsigned int difficulty,
                                     unsigned int skill);
static void chest_fill(yt2_combat *combat, int x, int y, int w, int h);
static void chest_paint_loot(yt2_combat *combat);
static void quick_access_paint(yt2_combat *combat);
static void combat_paint_icon(yt2_combat *combat, unsigned int id);
static void combat_paint_swords(yt2_combat *combat);
static void chest_side_panel_clear(yt2_combat *combat, int compass);
static void combat_panel_save_modal(yt2_combat *combat);
static void combat_panel_restore_modal(yt2_combat *combat);
static void combat_panel_save_formal(yt2_combat *combat);
static void combat_panel_restore_formal(yt2_combat *combat);
static void chest_side_panel_paint(yt2_combat *combat);
static void quick_access_click(yt2_combat *combat, unsigned int cell);
static void chest_portrait_drop(yt2_combat *combat, unsigned int position);
static void pack_paint_member(yt2_combat *combat, unsigned int member);
static void combat_paperdoll_bonus(void *bonus_ctx, unsigned int slot,
                              unsigned int id, int plus);
static void pack_backdrop_snap(yt2_combat *combat);
static void pack_backdrop_blit(yt2_combat *combat, int x0, int y0,
                               unsigned int w, unsigned int h);

int yt2_combat_init(yt2_combat *combat, yt2_room *room, yt2_save *save,
                    const yt2_pictures *pictures, const yt2_world *world,
                    const yt2_items *items, yt2_surface *surface)
{
    unsigned int i;
    unsigned int award;

    if (combat == NULL || room == NULL || save == NULL ||
        pictures == NULL || world == NULL || items == NULL ||
        surface == NULL) {
        return YT2_STATUS_ERROR;
    }
    combat->room = room;
    combat->save = save;
    combat->pictures = pictures;
    combat->world = world;
    combat->items = items;
    combat->surface = surface;
    combat->sfx_count = 0u;
    for (i = 0u; i < YT2_COMBAT_SFX_LOG; i++) {
        combat->sfx[i] = 0u;
    }
    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        combat->damage[i] = 0u;
    }
    combat->members_left = 0u;
    combat->status_bits = 0u;
    combat->damage_roll = 0u;
    combat->resist_bits = 0u;
    for (i = 0u; i < YT2_COMBAT_QUEUE_MAX; i++) {
        combat->queue[i].monster = 0;
        combat->queue[i].index = 0u;
        combat->queue[i].initiative = 0u;
        combat->queue[i].flags = 0u;
    }
    combat->queue_count = 0u;
    combat->queue_pos = 0u;
    combat->current = 0u;
    combat->attacker = 0u;
    combat->target = -1;
    combat->panel_saved_modal = 0u;
    combat->panel_saved_modal_valid = 0;
    combat->panel_saved_formal = 0u;
    combat->panel_saved_formal_valid = 0;
    for (award = 0u; award < 4u; award++) {
        combat->award[award][0] = 0u;
        combat->award[award][1] = 0u;
        combat->award[award][2] = 0u;
        combat->award[award][3] = 0u;
        combat->last_award[award][0] = 0u;
        combat->last_award[award][1] = 0u;
        combat->last_award[award][2] = 0u;
        combat->last_award[award][3] = 0u;
    }
    combat->award_pending = 0;
    combat->menu_requested = 0;
    combat->member_page = 0;
    combat->member_page_member = 0u;
    combat->transport_info_open = 0;
    combat->transport_info_index = 0u;
    combat->sheet_open = 0u;
    combat->dialogue_open = 0;
    combat->dialogue_pack_mode = 0u;
    combat->sell_journal_valid = 0;
    combat->dialogue_object = 0;
    combat->dialogue_picker_open = 0;
    combat->dialogue_bonus_open = 0;
    combat->transfer_open = 0;
    combat->transfer_pending_id = 0u;
    combat->transfer_dialog = 0u;
    combat->transfer_len = 0u;
    combat->stairs_show = 0;
    combat->stairs_card = 0u;
    combat->stairs_card_lit = 0u;
    combat->exit_pending = 0;
    combat->cast_open = 0;
    combat->cast_target_open = 0;
    combat->cast_confirm_open = 0;
    combat->cast_caster = 0u;
    combat->cast_page = 1u;
    combat->cast_selected = 0u;
    combat->cast_count = 0u;
    combat->cast_last_caster = 0u;
    combat->spell_item_cast = 0;
    combat->cast_cursor_armed = 0;
    combat->cast_cursor_confirm = 0;
    combat->cast_cursor_target_kind = 0;
    combat->cast_cursor_target_member = 0u;
    combat->cast_cursor_target_cell = 0u;
    combat->cast_cursor_x = 0;
    combat->cast_cursor_y = 0;
    combat->cast_cursor_value = 0u;
    combat->cast_cursor_hp = 0u;
    combat->cast_cursor_word = 0u;
    combat->dialogue_picker_translate = 0;
    combat->dialogue_picker_itemuse = 0;
    combat->dialogue_picker_item = 0u;
    combat->password_target_open = 0;
    combat->password_target_item = 0u;
    combat->password_target_kind = 0;
    combat->spell_choice_open = 0;
    combat->spell_choice_item_id = 0u;
    combat->spell_choice_spell_id = 0u;
    combat->spell_choice_pack_member = 0u;
    combat->picker_spell_id = 0u;
    combat->picker_spell_item_id = 0u;
    combat->picker_spell_caster = 0u;
    combat->picker_learn_spell_id = 0u;
    combat->picker_learn_item_id = 0u;
    combat->picker_weapon_item_id = 0u;
    combat->picker_weapon_ax_base = 0u;
    combat->weapon_saved_member = 0u;
    combat->picker_statleg = 0;
    combat->picker_temple = 0;
    combat->temple_choice_open = 0;
    combat->temple_member = 0u;
    combat->drop_confirm_open = 0;
    combat->picker_lore_record_id = 0u;
    combat->picker_lore_row_word2 = 0u;
    combat->lore_open = 0;
    combat->lore_off = 0u;
    combat->lore_avail = 0u;
    combat->lore_lines = 0u;
    combat->lore_pos = 0u;
    combat->lore_shadow = 0;
    combat->lore_per_col = 13u;
    combat->lore_per_page = 26u;
    combat->lore_zeros = 5u;
    combat->lore_bank = 1u;
    combat->lore_pic = 7u;
    combat->lore_col_count = 0u;
    combat->scout_active = 0;
    combat->scout_x = 0u;
    combat->scout_y = 0u;
    combat->scout_facing = 0u;
    combat->scout_tf_flags = 0u;
    combat->dialogue_picker_pack_member = 0u;
    combat->map_use_item = 0u;
    combat->dialogue_pending_npc = 0u;
    combat->dialogue_riddle_open = 0;
    combat->dialogue_riddle_wait = 0;
    combat->dialogue_buy_open = 0;
    combat->dialogue_buy_error = 0;
    combat->pack_open = 0u;
    combat->pack_current = 0u;
    combat->pack_carried_member = 0u;
    combat->pack_carried_slot = 0u;
    combat->pack_carried_valid = 0;
    combat->panel_saved_pack = 0u;
    combat->panel_saved_pack_valid = 0;
    combat->pack_backdrop_valid = 0;
    {
        uint8_t *store_base = NULL;
        size_t store_size = 0u;

        if (save->bytes != NULL && save->size > YT2_SAVE_STORE_OFFSET) {
            store_base = save->bytes + YT2_SAVE_STORE_OFFSET;
            store_size = save->size - YT2_SAVE_STORE_OFFSET;
        }
        yt2_paperdoll_init(&combat->paperdoll, combat->items, store_base,
                      store_size, &save->store_bump, &save->store_free,
                      combat->sfx, &combat->sfx_count,
                      YT2_COMBAT_SFX_LOG, combat_paperdoll_bonus, combat);
    }
    combat->menu_formal = 0;
    combat->chest_open = 0;
    combat->chest_prompt = 0;
    combat->chest_index = 0u;
    for (i = 0u; i < YT2_CHEST_RECORD_SIZE; i++) {
        combat->chest_record[i] = 0u;
    }
    combat->chest_taken = 0u;
    combat->chest_opener = 0u;
    for (i = 0u; i < YT2_CHEST_SLOTS; i++) {
        combat->chest_staging[i].id = 0u;
        combat->chest_staging[i].count = 0u;
    }
    for (i = 0u; i < YT2_QUICK_ACCESS_SLOTS; i++) {
        /* B1 reads the quick panel straight from the pool (9569h):
           stage it at entry so pack-closed quick use works. */
        combat->quick_access[i].id =
            room->party != NULL ? room->party->pool[i].id : 0u;
        combat->quick_access[i].count =
            room->party != NULL ? room->party->pool[i].count : 0u;
    }
    combat->chest_cursor = 0u;
    combat->chest_carried = 0u;
    combat->chest_carried_weight = 0u;
    combat->chest_carried_count = 0u;
    combat->chest_side_panel_lines = 0u;
    combat->chest_side_panel_compass = 0u;
    combat->chest_compass_fresh = 0u;
    combat->compass_latch = 0u;
    combat->chest_side_panel_sticky = 0u;
    combat->chest_paint_stale = 0u;
    combat->chest_messages = 0u;
    combat->chest_v5560 = 0u;
    combat->button_pressed = 0u;
    for (i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
        combat->damage_slots[i].effect = 0u;
        combat->damage_slots[i].member = -1;
        combat->damage_slots[i].status = 0u;
        combat->damage_slots[i].amount = 0u;
        combat->damage_slots[i].aux = 0u;
        combat->damage_slots[i].staged = 0;
    }
    combat->death_pending = 0;
    combat->save_power = 0u;
    combat->effect_id = 0u;
    combat->status_mask_any = 0u;
    combat->status_mask = 0u;
    for (i = 0u; i < 4u; i++) {
        combat->chest_effect_damage[i] = 0u;
    }
    combat->chest_instance_next = 0u;
    combat->chest_save_index = 0u;
    room->death_cb = combat_dot_death;
    room->death_ctx = combat;
    return YT2_STATUS_OK;
}

/* sub_0DBAA: the gated SFX player. No driver runs here, so the
   SoundWaitIdle gate always passes and every id is logged. */
static void combat_sfx(yt2_combat *combat, unsigned int id)
{
    if (combat == NULL || id == 0u ||
        combat->sfx_count >= YT2_COMBAT_SFX_LOG) {
        return;
    }
    combat->sfx[combat->sfx_count++] = id;
}

/* sub_0DBAA busy arm: a back-to-back SFX finds the driver busy,
   idles 6 ticks and drops (never plays). The S member loop
   resolves with no time passing, and cross-band gaps (~2 ticks)
   stay under the busy window vanilla's held pose proves (>6
   ticks), so one flag per round models it. */
static void combat_sfx_busy(yt2_combat *combat, unsigned int id,
                            int *played)
{
    if (*played) {
        combat_delay(combat, 6u);
        return;
    }
    combat_sfx(combat, id);
    *played = 1;
}

/* fn_09ADC: 4-byte BCD add with DAA per byte (si += di). */
static void combat_bcd_add(uint8_t *dst, const uint8_t *src)
{
    unsigned int carry = 0u;
    int i;

    for (i = 3; i >= 0; i--) {
        unsigned int left = (unsigned int)(dst[i] >> 4) * 10u +
                            (unsigned int)(dst[i] & 15u);
        unsigned int right = (unsigned int)(src[i] >> 4) * 10u +
                             (unsigned int)(src[i] & 15u);
        unsigned int sum = left + right + carry;

        carry = sum > 99u ? 1u : 0u;
        sum %= 100u;
        dst[i] = (uint8_t)(((sum / 10u) << 4) | (sum % 10u));
    }
    (void)carry;
}

/* fn_09B42 == 0 / fn_09B1C order: nibble-wise BCD compare of 4 bytes.
   Returns -1/0/1 (vanilla's flags: je/ja/jb). */
static int combat_bcd_compare(const uint8_t *a, const uint8_t *b)
{
    int i;

    for (i = 0; i < 4; i++) {
        unsigned int ah = (unsigned int)(a[i] >> 4);
        unsigned int bh = (unsigned int)(b[i] >> 4);
        unsigned int al = (unsigned int)(a[i] & 15u);
        unsigned int bl = (unsigned int)(b[i] & 15u);

        if (ah != bh) {
            return ah < bh ? -1 : 1;
        }
        if (al != bl) {
            return al < bl ? -1 : 1;
        }
    }
    return 0;
}

/* fn_09C46 on the small domain: BCD bytes to decimal with thousands
   commas, leading groups suppressed (yt2_item_format_commas matches
   vanilla here; the strip-spaces tail only matters past 9999). */
static void combat_bcd_format(const uint8_t *bcd, char *buffer, size_t size)
{
    unsigned int value = 0u;
    int i;

    for (i = 0; i < 4; i++) {
        value = value * 100u + (unsigned int)(bcd[i] >> 4) * 10u +
                (unsigned int)(bcd[i] & 15u);
    }
    yt2_item_format_commas(buffer, size, value);
}

static uint16_t combat_read16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static void combat_write16(uint8_t *bytes, uint16_t value)
{
    bytes[0] = (uint8_t)(value & 0xFFu);
    bytes[1] = (uint8_t)((value >> 8) & 0xFFu);
}

/* fn_16024: 1-based roster slot to character (sets v_5070/72). */
static yt2_character *combat_roster(yt2_combat *combat, unsigned int slot)
{
    yt2_party *party;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL || slot == 0u ||
        slot > YT2_ROSTER_SLOTS) {
        return NULL;
    }
    party = combat->room->party;
    combat->attacker = slot;
    return &party->roster[slot - 1u];
}

/* fn_02262 through the items module: definition record (0xB4A) plus
   the parameter row (0xB2E, NULL without a flag-selected table). */
static int combat_item(yt2_combat *combat, unsigned int id,
                       const uint8_t **def, const uint8_t **row)
{
    const uint8_t *record;

    if (def != NULL) {
        *def = NULL;
    }
    if (row != NULL) {
        *row = NULL;
    }
    if (combat == NULL || id == 0u) {
        return YT2_STATUS_ERROR;
    }
    record = yt2_item_def(combat->items, id);
    if (record == NULL) {
        return YT2_STATUS_ERROR;
    }
    if (def != NULL) {
        *def = record;
    }
    if (row != NULL) {
        *row = yt2_item_param_row(combat->items, record);
    }
    return YT2_STATUS_OK;
}

/* sub_0AF63: missile class of an item id (v_50CC 1/2/3, 0 = none). */
static unsigned int combat_missile_class(yt2_combat *combat, unsigned int id)
{
    const uint8_t *def;
    const uint8_t *row;
    uint16_t flags;
    uint16_t kind;

    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK ||
        row == NULL) {
        return 0u;
    }
    flags = combat_read16(def + 12);
    kind = combat_read16(row + 2);
    if ((flags & 0xC000u) != 0u) {
        if ((kind & 0x100u) != 0u) {
            return 2u;
        }
        /* 0x200 set falls through with v_50CC still 0. */
        return (kind & 0x200u) != 0u ? 0u : 1u;
    }
    if ((flags & 0x800u) == 0u) {
        return 3u;
    }
    if ((kind & 0x40u) != 0u) {
        return 2u;
    }
    return (kind & 0x80u) != 0u ? 0u : 1u;
}

/* fn_15D89: margin roll plus percentile damage into v_0C36. */
static void combat_scale(yt2_combat *combat, uint16_t defense,
                         uint16_t base, uint16_t mult)
{
    yt2_room *room = combat->room;
    uint16_t margin;
    uint16_t roll;
    uint16_t scaled;

    combat->damage_roll = 0u;
    if (mult == 0u || base < defense) {
        return;
    }
    margin = (uint16_t)(base - defense);
    roll = yt2_create_rand(&room->rng_seed, room->time_word, 0x37u);
    if (margin < roll) {
        return;
    }
    scaled = (uint16_t)(((uint32_t)mult * margin + 50u) / 100u);
    combat->damage_roll = scaled == 0u ? 1u : scaled;
}

/*
 * fn_0AD9D: attacker weapon build. Returns the item id and sets
 * `fires`: nonzero equipment, missile-class check, wear++ under the
 * cap, else the rand-1000 breakage roll (break: counter reset, the
 * attack fumbles with v_50CC 0).
 */
/* sub_0AF12: the breakage fumble. Stages effect 0 over the
   member's damage slot (kind offset as status, item id, die)
   and applies it, then rederives. */
static void combat_fumble(yt2_combat *combat, yt2_character *member,
                          int assigned, unsigned int kind, unsigned int id,
                          yt2_room_present_fn present, void *context)
{
    static const unsigned int kinds[] = {0x13Au, 0x142u, 0x146u};
    yt2_combat_damage *slot;

    if (assigned < 0 || assigned >= (int)YT2_COMBAT_DAMAGE_SLOTS ||
        kind > COMBAT_WEAR_SPELL) {
        return;
    }
    slot = &combat->damage_slots[assigned];
    slot->effect = 0u;
    slot->member = assigned;
    slot->status = (uint16_t)kinds[kind];
    slot->amount = (uint16_t)id;
    slot->aux = (uint16_t)combat_item_die(combat, id, NULL);
    slot->staged = 1;
    combat_apply_damage(combat, present, context);
    combat_rederive(combat, member);
}

/*
 * fn_0AD9D: attacker weapon build. Returns B1's v_50CC code and
 * the item id: 4 when the slot is empty (melee still swings
 * fists; S rounds skip), the missile class (1/2/3, no wear)
 * for classed items, 1 on a fresh weapon, 0 on a fumble or
 * break (the break stages the sub_0AF12 fumble effect and
 * resets the counter). Kinds address +0x13A/+0x142/+0x146:
 * equipment slots 0/2/3; callers needing presents (breakage)
 * pass the callback through, others pass NULL for a dry build.
 */
static unsigned int combat_weapon_cc(yt2_combat *combat,
                                     yt2_character *member, unsigned int kind,
                                     int assigned, unsigned int *id,
                                     yt2_room_present_fn present,
                                     void *context)
{
    /* fn_0AD9D kinds address +0x13A/+0x142/+0x146: slots 0/2/3. */
    static const unsigned int slots[] = {0u, 2u, 3u};
    static const unsigned int caps[] = {COMBAT_WEAR_CAP_MISSILE,
                                        COMBAT_WEAR_CAP_MELEE,
                                        COMBAT_WEAR_CAP_SPELL};
    yt2_room *room = combat->room;
    unsigned int item;
    unsigned int cls;
    const uint8_t *def;
    const uint8_t *row;
    uint16_t threshold;
    uint16_t limit;
    uint16_t roll;

    if (id != NULL) {
        *id = 0u;
    }
    if (member == NULL || kind > COMBAT_WEAR_SPELL) {
        return 4u;
    }
    item = member->equipment[slots[kind]].id;
    if (id != NULL) {
        *id = item;
    }
    if (item == 0u) {
        return 4u;
    }
    cls = combat_missile_class(combat, item);
    if (cls != 0u) {
        return cls;
    }
    member->wear[kind]++;
    if (member->wear[kind] <= caps[kind]) {
        return 1u;
    }
    if (combat_item(combat, item, &def, &row) != YT2_STATUS_OK ||
        row == NULL) {
        return 0u;
    }
    if ((combat_read16(def + 12) & 0xC000u) != 0u) {
        limit = combat_read16(def + 6);
        threshold = combat_read16(row + 6);
    } else {
        limit = combat_read16(def + 10);
        threshold = combat_read16(row + 10);
    }
    if (limit == 0u) {
        return 1u;
    }
    roll = yt2_create_rand(&room->rng_seed, room->time_word, 1000u);
    if ((int16_t)roll > (int16_t)threshold) {
        return 1u;
    }
    /* Break: the fumble effect stages, the counter resets. */
    member->wear[kind] = 0u;
    combat_fumble(combat, member, assigned, kind, item, present, context);
    return 0u;
}

/* sub_0DB4D: apply v_0C36 to the target (status, halving, HP, 0x200). */
static void combat_apply(yt2_combat *combat, yt2_room_object *target)
{
    yt2_room *room = combat->room;
    uint16_t resist;
    uint16_t damage;
    unsigned int bit;

    if (combat->damage_roll == 0u || target == NULL) {
        return;
    }
    target->flags |= (uint16_t)(~target->vuln_status & combat->status_bits);
    resist = (uint16_t)(target->vuln_resist & combat->resist_bits);
    damage = combat->damage_roll;
    for (bit = 0u; bit < 16u; bit++) {
        unsigned int carry = (resist & 0x8000u) != 0u;

        resist = (uint16_t)(resist << 1);
        if (carry) {
            damage = (uint16_t)(damage >> 1);
        }
    }
    if (damage >= target->hp) {
        target->hp = 0u;
    } else {
        target->hp = (uint16_t)(target->hp - damage);
    }
    target->flags |= 3u;
    room->f5062 |= 0x200u;
}

/*
 * sub_0DBC8 member path: the first nonzero damage word resolves
 * against the fn_00F42 target. Returns the assigned index, or -1
 * when no word is set.
 */
static int combat_resolve_member(yt2_combat *combat,
                                 yt2_room_object *target)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int i;

    room->f5062 &= (uint16_t)~0x200u;
    combat->status_bits = 0u;
    combat->damage_roll = 0u;
    combat->resist_bits = 0u;
    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        yt2_character *member;
        const uint8_t *row;
        unsigned int slot;

        if (combat->damage[i] == 0u) {
            continue;
        }
        slot = party->assigned[i];
        member = combat_roster(combat, slot);
        if (member == NULL) {
            continue;
        }
        if (combat_item(combat, combat->damage[i], NULL, &row) ==
                YT2_STATUS_OK &&
            row != NULL) {
            if ((combat_read16(row + 2) & 0x400u) != 0u) {
                combat->resist_bits |= 0x1000u;
            }
            if (combat_read16(row + 8) != 0u) {
                combat->resist_bits |= 0x800u;
            }
        }
        combat->resist_bits |= 0x8000u;
        combat_scale(combat, target == NULL ? 0u : target->defense,
                     member->current.combat.projectile_accuracy,
                     member->current.combat.projectile_damage);
        if (target != NULL) {
            combat_apply(combat, target);
        }
        return (int)i;
    }
    return -1;
}

/* sub_0DE2E: consume the first nonzero damage word. */
static void combat_consume(yt2_combat *combat)
{
    unsigned int i;

    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        if (combat->damage[i] != 0u) {
            combat->damage[i] = 0u;
            return;
        }
    }
}

/* fn_12EA0: accumulate the kill loot BCDs into the award buffers. */
static void combat_credit(yt2_combat *combat, const yt2_room_object *target)
{
    if (target == NULL) {
        return;
    }
    combat_bcd_add(combat->award[0], target->loot + 0);
    combat_bcd_add(combat->award[1], target->loot + 4);
    combat_bcd_add(combat->award[2], target->loot + 8);
    combat_bcd_add(combat->award[3], target->loot + 12);
}

/* fn_13420: clear the map cell and zero the record. */
static void combat_clear_cell(yt2_combat *combat, yt2_room_object *target)
{
    yt2_room *room = combat->room;

    if (target == NULL) {
        return;
    }
    if (room != NULL) {
        int wx = (int)target->x - room->origin_x;
        int wy = (int)target->y - room->origin_y;

        if (wx >= 0 && wy >= 0 && wx < (int)YT2_ROOM_WINDOW_SIDE &&
            wy < (int)YT2_ROOM_WINDOW_SIDE) {
            yt2_room_cell *cell = &room->window[wy][wx];

            cell->flags &= (uint16_t)~YT2_ROOM_CELL_OBJECT;
            cell->misc = 0u;
        }
    }
    memset(target, 0, sizeof(*target));
}

/* fn_13447: zero the record. */
static void combat_zero(yt2_room_object *target)
{
    if (target != NULL) {
        memset(target, 0, sizeof(*target));
    }
}

/* fn_13056 damage-over-time death through the room callback. */
static void combat_dot_death(void *context, yt2_room_object *obj)
{
    yt2_combat *combat = (yt2_combat *)context;

    if (combat == NULL) {
        return;
    }
    combat_credit(combat, obj);
    combat_clear_cell(combat, obj);
}

/* fn_0B4EE: ready the next level when XP crosses its threshold
   (shared with the dialogue arms; the full 25-entry table lives in
   party.c). */
static void combat_level_up(yt2_combat *combat, yt2_character *member)
{
    (void)combat;
    yt2_party_level_ready(member);
}

/* Missile staging (fn_1C211 + fn_1C10F x4 + fn_1C154): a
   210x105 transparent canvas; firing member i contributes the
   53x105 slice at 0/0x36/0x69/0x9D from its missile pic
   (group 1: 81 inside ids 542-547, else 80; v_5062 bit 8
   takes the id raw for monster missiles). Silent members
   leave transparent slots. Caller frees (NULL when group 1
   is missing, and the flight is skipped). */
static uint8_t *combat_missiles_stage(yt2_combat *combat)
{
    static const unsigned int xs[4] = {0u, 0x36u, 0x69u, 0x9Du};
    yt2_room *room = combat->room;
    const yt2_picture_group *group;
    uint8_t *canvas;
    unsigned int i;

    group = yt2_pictures_group(combat->pictures, 1u);
    if (group == NULL || group->width < 210u || group->height < 105u) {
        return NULL;
    }
    canvas = (uint8_t *)malloc((size_t)210u * 105u);
    if (canvas == NULL) {
        return NULL;
    }
    memset(canvas, 0xFFu, (size_t)210u * 105u);
    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        unsigned int id = combat->damage[i];
        const uint8_t *pic;
        unsigned int picid;
        unsigned int row;

        if (id == 0u) {
            continue;
        }
        if ((room->f5062 & 8u) != 0u) {
            picid = id;
        } else if (id >= COMBAT_MISSILE_LO && id <= COMBAT_MISSILE_HI) {
            picid = 81u;
        } else {
            picid = 80u;
        }
        pic = yt2_picture_data(combat->pictures, 1u, picid);
        if (pic == NULL) {
            continue;
        }
        for (row = 0u; row < 105u; row++) {
            memcpy(canvas + (size_t)row * 210u + xs[i],
                   pic + (size_t)row * group->width + xs[i], 53u);
        }
    }
    return canvas;
}

/* Missile background (fn_1C1D1/fn_1C250): stash and restore the
   viewport rect (8,8,224x136) around every band present so
   stones never smear. 224x136 bytes; caller frees. */
static uint8_t *combat_viewport_stash(yt2_combat *combat)
{
    yt2_surface *surface = combat->surface;
    uint8_t *stash;
    unsigned int row;

    stash = (uint8_t *)malloc((size_t)224u * 136u);
    if (stash == NULL) {
        return NULL;
    }
    for (row = 0u; row < 136u; row++) {
        memcpy(stash + (size_t)row * 224u,
               surface->pixels + (size_t)(8u + row) * surface->stride + 8u,
               224u);
    }
    return stash;
}

static void combat_viewport_restore(yt2_combat *combat, const uint8_t *stash)
{
    yt2_surface *surface = combat->surface;
    unsigned int row;

    if (stash == NULL) {
        return;
    }
    for (row = 0u; row < 136u; row++) {
        memcpy(surface->pixels + (size_t)(8u + row) * surface->stride + 8u,
               stash + (size_t)row * 224u, 224u);
    }
}

/*
 * fn_0D620 main path: the explore S round. Every assigned member
 * with a missile weapon fires; each shot flies the bands until a
 * wall stop (done), a glance (SFX, done), or a monster hit
 * (damage, SFX, death, next member continues at the next band).
 * Stones fly the staged canvas per band (drawn, presented,
 * erased); the hit band presents the erased frame too. The
 * first hit gathers and presents the hit pose (bit 1, one
 * shot) before clearing it; back-to-back member SFX find the
 * driver busy, idle 6 ticks each and drop, which holds the
 * pose (a kill re-gathers the cleared scene instead). The
 * tail runs the monster turn.
 */

/* fn_12A96 monster missile volley (formal inter-round, loc_06403):
   shooters flagged by the monster turn (flags2 0x1000) target a random
   fit member, roll damage vs absorption, stage their missile pictures
   at canvas (0,0), fly the bands, then apply through fn_08172. */
static void combat_monster_volley(yt2_combat *combat,
                                  yt2_room_present_fn present, void *context)
{
    typedef struct {
        uint16_t damage;
        uint16_t pic;
        uint16_t dist;
        uint16_t sfx;
        uint16_t fx;
        int staged;
        int shaded;                  /* group bit 2: missile shade on */
        const uint8_t *shade_src;    /* obj+0x78 shade bytes */
    } volley_slot;
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    volley_slot slots[4];
    unsigned int i;
    int any_staged = 0;
    int any_damage = 0;

    if ((room->f5062 & 0x10u) == 0u) {
        return;
    }
    memset(slots, 0, sizeof(slots));
    room->f5062 &= (uint16_t)~0x18u;
    for (i = 0u; i < YT2_ROOM_OBJECT_SLOTS; i++) {
        yt2_room_object *obj = &room->objects[i];
        yt2_character *member;
        unsigned int target = 0u;
        unsigned int slot;
        int damage = 0;
        int dist;
        int dir_ok;
        int eff;

        if (obj->id == 0u || (obj->flags2 & 0x1000u) == 0u) {
            continue;
        }
        /* sub_12D3F: random fit member among assigned 0..2. */
        for (;;) {
            target = yt2_create_rand(&room->rng_seed, room->time_word, 3u);
            slot = party->assigned[target];
            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[slot - 1u];
            if ((member->status & 0x1C40u) != 0u) {
                continue;
            }
            break;
        }
        /* sub_12AFF: damage roll vs absorption. */
        eff = (int)obj->missile_atk -
              (int)member->current.combat.absorption;
        if (eff >= 0) {
            unsigned int roll =
                yt2_create_rand(&room->rng_seed, room->time_word, 100u);

            if ((unsigned int)eff >= roll) {
                damage = (int)(((unsigned int)obj->missile_dmg *
                                (unsigned int)eff + 50u) /
                               100u);
            }
        }
        if ((party->facing & 0x8000u) != 0u) {
            dist = (int)party->y - (int)obj->y;
            dir_ok = (obj->flags2 & 0x0800u) != 0u;
        } else if ((party->facing & 0x4000u) != 0u) {
            dist = (int)obj->y - (int)party->y;
            dir_ok = (obj->flags2 & 0x0400u) != 0u;
        } else if ((party->facing & 0x1000u) != 0u) {
            dist = (int)obj->x - (int)party->x;
            dir_ok = (obj->flags2 & 0x0200u) != 0u;
        } else {
            dist = (int)party->x - (int)obj->x;
            dir_ok = (obj->flags2 & 0x0100u) != 0u;
        }
        slots[target].damage = (uint16_t)damage;
        slots[target].fx = obj->missile_fx;
        slots[target].sfx = obj->missile_sfx;
        if (damage != 0) {
            any_damage = 1;
            room->f5062 |= 0x10u;
        }
        if (dir_ok) {
            slots[target].pic = obj->range60;
            slots[target].dist = (uint16_t)dist;
            slots[target].staged = 1;
            slots[target].shaded = (obj->group & 2u) != 0u;
            slots[target].shade_src = obj->missile_shade;
            any_staged = 1;
            room->f5062 |= 0x08u;
        }
        obj->flags2 &= (uint16_t)~0x1F00u;
    }
    /* First staged SFX (sub_12B29). */
    for (i = 0u; i < 4u; i++) {
        if (slots[i].sfx != 0u) {
            combat_sfx(combat, slots[i].sfx);
            break;
        }
    }
    if (any_staged && present != NULL) {
        static const unsigned int bands[6] = {0x19u, 0x24u, 0x28u,
                                              0x2Bu, 0x2Eu, 0x31u};
        const yt2_picture_group *group =
            yt2_pictures_group(combat->pictures, 1u);
        uint8_t *canvas = (uint8_t *)malloc((size_t)210u * 105u);
        uint8_t *bg;

        yt2_room_render(room, combat->surface);
        yt2_combat_panel_paint(combat, combat->surface);
        bg = combat_viewport_stash(combat);
        if (canvas != NULL && group != NULL) {
            yt2_surface canvas_surface;

            memset(canvas, 0xFFu, (size_t)210u * 105u);
            canvas_surface.pixels = canvas;
            canvas_surface.stride = 210u;
            canvas_surface.width = 210u;
            canvas_surface.height = 105u;
            for (i = 0u; i < 4u; i++) {
                const uint8_t *pic;
                uint8_t *shaded_copy = NULL;

                if (!slots[i].staged) {
                    continue;
                }
                pic = yt2_picture_data(combat->pictures, 1u, slots[i].pic);
                if (pic != NULL && slots[i].shaded &&
                    slots[i].shade_src != NULL) {
                    /* sub_12C93 shade src (obj+0x78), group bit 2. */
                    uint16_t shade_map[16];
                    size_t size = (size_t)group->width * group->height;

                    yt2_dialogue_shade_map(slots[i].shade_src, shade_map);
                    if (shade_map[0] != 0u) {
                        shaded_copy = (uint8_t *)malloc(size);
                        if (shaded_copy != NULL) {
                            for (size_t px = 0u; px < size; px++) {
                                shaded_copy[px] =
                                    pic[px] == 0xFFu
                                        ? 0xFFu
                                        : yt2_dialogue_shade_pixel(
                                              pic[px], shade_map);
                            }
                            pic = shaded_copy;
                        }
                    }
                }
                if (pic != NULL) {
                    yt2_surface_blit_transparent(&canvas_surface, 0, 0, pic,
                                                 group->width,
                                                 group->height, 0xFFu);
                }
                free(shaded_copy);
            }
            {
                unsigned int maxdist = 0u;
                unsigned int start = 4u;

                for (i = 0u; i < 4u; i++) {
                    if (slots[i].staged && slots[i].dist > maxdist) {
                        maxdist = slots[i].dist;
                    }
                }
                if (maxdist >= 5u) {
                    start = 0u;
                } else if (maxdist == 4u) {
                    start = 1u;
                } else if (maxdist == 3u) {
                    start = 2u;
                } else if (maxdist == 2u) {
                    start = 3u;
                }
                for (i = start; i < 6u; i++) {
                    yt2_room_draw_missiles(room, combat->surface, canvas,
                                           bands[i]);
                    present(context);
                    if (bg != NULL) {
                        combat_viewport_restore(combat, bg);
                    }
                    combat_delay(combat, 2u);
                }
            }
        }
        free(canvas);
        free(bg);
    }
    if (any_damage) {
        for (i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
            combat->damage_slots[i].effect = 0u;
            combat->damage_slots[i].member = -1;
            combat->damage_slots[i].status = 0u;
            combat->damage_slots[i].amount = 0u;
            combat->damage_slots[i].aux = 0u;
            combat->damage_slots[i].staged = 0;
        }
        for (i = 0u; i < 4u; i++) {
            yt2_combat_damage *slot = &combat->damage_slots[i];

            if (slots[i].damage == 0u) {
                continue;
            }
            slot->effect = slots[i].fx;
            slot->member = (int)i;
            slot->amount = slots[i].damage;
            slot->staged = 1;
        }
        combat_apply_damage(combat, present, context);
    }
}

/* Explore volley tail (loc_0131F after the post-move fn_13056):
   shooters flagged by the turn fire through fn_12A96. */
int yt2_combat_explore_volley(yt2_combat *combat,
                              yt2_room_present_fn present, void *context)
{
    if (combat == NULL || combat->room == NULL ||
        (combat->room->f5064 & 0x1000u) != 0u) {
        return YT2_STATUS_OK;
    }
    combat_monster_volley(combat, present, context);
    return YT2_STATUS_OK;
}

/* Explore idle pulse (loc_00083): the v_5062 0x20 latch runs one
   monster turn (fn_13056 clears the latch, flags shooters) and
   then the volley.  Called from the tool_play idle poll. */
int yt2_combat_explore_pulse(yt2_combat *combat,
                             yt2_room_present_fn present, void *context)
{
    if (combat == NULL || combat->room == NULL ||
        (combat->room->f5064 & 0x1000u) != 0u) {
        return YT2_STATUS_OK;
    }
    yt2_room_monster_turn(combat->room);
    combat_monster_volley(combat, present, context);
    return YT2_STATUS_OK;
}

static void combat_shoot_round(yt2_combat *combat, yt2_room_present_fn present,
                               void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int i;

    combat->members_left = 0u;
    room->f5062 &= (uint16_t)~0x400u;
    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        combat->damage[i] = 0u;
    }
    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;
        unsigned int id = 0u;
        unsigned int cc;

        if (slot == 0u) {
            continue;
        }
        member = combat_roster(combat, slot);
        if (member == NULL || (member->status & 0x1C40u) != 0u) {
            continue;
        }
        combat->current = i;
        cc = combat_weapon_cc(combat, member, COMBAT_WEAR_MISSILE,
                              (int)i, &id, present, context);
        /* S fires on v_50CC exactly 1 (fresh or class-1 item). */
        if (cc != 1u) {
            combat->damage[i] = 0u;
            continue;
        }
        combat->damage[i] = (uint16_t)id;
        combat->members_left++;
    }
    if (combat->members_left == 0u) {
        return;
    }
    room->f5062 |= 0x20u;
    /* Pressed bow (pic 2) + present, then the icon restore
       (pic 1) + present. B1 gathers here (fn_10E42), but a B2
       gather would advance sprite animation a second time and
       break quiescence; the icon overpaint reproduces B1's
       observable icon states (pressed for one frame, normal
       through the flight) with B2's proven render count. No
       firers, no flash. */
    combat_paint_icon(combat, 2u);
    if (present != NULL) {
        present(context);
    }
    combat_delay(combat, 2u);
    combat_paint_icon(combat, 1u);
    if (present != NULL) {
        present(context);
    }
    combat_sfx(combat, COMBAT_SFX_ROUND);
    {
        unsigned int band = 0u;
        int sfx_played = 0;
        uint8_t *canvas = combat_missiles_stage(combat);
        uint8_t *bg = combat_viewport_stash(combat);

        /* Band 0x31 draws first, unchecked; then each band
           draws, presents, erases, and checks (fn_1C0DA +
           fn_00F42). The hit band presents the erased frame
           too (loc_0D7D4). B1's 2-tick band delays are pacing. */
        if (canvas != NULL && bg != NULL && present != NULL) {
            yt2_room_draw_missiles(room, combat->surface, canvas, 0x31u);
            present(context);
            combat_viewport_restore(combat, bg);
            combat_delay(combat, 2u);
        }
        while (band < sizeof(combat_bands) / sizeof(combat_bands[0])) {
            yt2_room_object *hit = NULL;
            unsigned int code;

            if (canvas != NULL && bg != NULL && present != NULL) {
                yt2_room_draw_missiles(room, combat->surface, canvas,
                                       combat_bands[band]);
                present(context);
                combat_viewport_restore(combat, bg);
                combat_delay(combat, 2u);
            }
            code = yt2_room_column_hit(room, combat_bands[band], &hit);
            if (code == 0u) {
                band++;
                continue;
            }
            if (present != NULL) {
                present(context);
            }
            if (code == 3u) {
                break;
            }
            if (code != 4u) {
                combat_sfx_busy(combat, COMBAT_SFX_GLANCE, &sfx_played);
                break;
            }
            for (;;) {
                int resolved;

                if (combat->members_left == 0u) {
                    break;
                }
                combat->members_left--;
                resolved = combat_resolve_member(combat, hit);
                if (resolved < 0) {
                    break;
                }
                if ((room->f5062 & 0x200u) == 0u) {
                    combat_sfx_busy(combat, COMBAT_SFX_MISS, &sfx_played);
                    combat_consume(combat);
                    if (combat->members_left == 0u) {
                        break;
                    }
                    continue;
                }
                if ((room->f5062 & 0x400u) == 0u) {
                    room->f5062 |= 0x400u;
                    /* loc_0D814: gather + present with bit 1 set
                       (the hit pose) before the clear below. The
                       gather never paints portraits, so a full
                       repaint here would wipe the formal border
                       with no follow-up to restore it. */
                    yt2_combat_repaint_keep_portraits(combat, present,
                                                      context);
                }
                hit->flags &= (uint16_t)~2u;
                combat_sfx_busy(combat, COMBAT_SFX_HIT, &sfx_played);
                combat_consume(combat);
                if ((int16_t)hit->hp > 0) {
                    if (combat->members_left == 0u) {
                        break;
                    }
                    continue;
                }
                combat_credit(combat, hit);
                combat_clear_cell(combat, hit);
                room->f5062 &= (uint16_t)~0x400u;
                /* loc_0D852: gather + present the cleared scene;
                   later member delays hold it, not the pose.
                   Portraits stay retained (no follow-up). */
                yt2_combat_repaint_keep_portraits(combat, present,
                                                  context);
                /* fn_1C1D1: re-stash the cleared viewport so
                   later bands erase to it (else the kill
                   blinks the stale pre-round spider back). */
                free(bg);
                bg = combat_viewport_stash(combat);
                hit = NULL;
                break;
            }
            if (hit == NULL || combat->members_left == 0u) {
                /*
                 * A kill hands the remaining members to the next
                 * band (loc_0D891: by v_50C8); anything else ends
                 * the round once the words run out.
                 */
                if (hit == NULL && combat->members_left > 0u) {
                    band++;
                    continue;
                }
                break;
            }
            band++;
        }
        free(canvas);
        free(bg);
    }
    yt2_room_monster_turn(room);
    /* loc_0D8C4: the same inter-round volley after the S round. */
    combat_monster_volley(combat, present, context);
    /* Fresh contact settles in fn_06382 at once (queue build, leading
       monsters, first member waiting) instead of back in explore. */
    yt2_combat_formal_entry(combat, present, context);
}

void yt2_combat_formal_entry(yt2_combat *combat,
                             yt2_room_present_fn present, void *context)
{
    yt2_room *room;

    if (combat == NULL || combat->room == NULL) {
        return;
    }
    room = combat->room;
    if ((room->f5064 & 0x1000u) == 0u || combat->queue_count != 0u) {
        return;
    }
    if (combat->chest_open || combat->chest_prompt) {
        return;
    }
    /* fn_06382 entry: force the idle gate, preset the 40-counter
       so the cadence legs fire now, then clear the vertical bit. */
    room->f505e |= 0x1800u;
    if (room->party != NULL) {
        room->party->idle_counter = 0x28;
    }
    yt2_combat_idle_effects(combat, present, context);
    room->f505e &= (uint16_t)~0x0800u;
    if (combat->death_pending) {
        return;
    }
    combat_build_queue(combat);
    /* Leading monsters act first (B1's 0690D path); the caller
       repaints the waiting member's border. */
    while (combat->queue_pos < combat->queue_count &&
           combat->queue[combat->queue_pos].monster) {
        combat_monster_turn(combat,
                            combat->queue[combat->queue_pos].index,
                            present, context);
        combat->queue_pos++;
    }
    if ((room->f5064 & 0x1000u) == 0u ||
        combat->queue_pos >= combat->queue_count ||
        combat->queue[combat->queue_pos].monster) {
        return;
    }
    combat->current = combat->queue[combat->queue_pos].index;
}

/* fn_1345B: the award side panel (SFX, texts, numbers, XP, re-init). */
static void combat_award_side_panel(yt2_combat *combat)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int i;

    combat_sfx(combat, COMBAT_SFX_VICTORY);
    /* fn_1345B credits the DGROUP purse (0x9503/0x9507/0x950B) from
       the award legs before the XP leg runs: gold += [0], ore +=
       [2] (0x5396), nuore += [1] (0x5392). The purse never reaches
       the save (DGROUP-only, parse zeroes it), but the quick access grid
       and the currency pane read it live. */
    combat_bcd_add(party->gold, combat->award[0]);
    combat_bcd_add(party->ore, combat->award[2]);
    combat_bcd_add(party->nuore, combat->award[1]);
    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        if ((member->status & 0x1C40u) != 0u) {
            continue;
        }
        combat->attacker = slot;
        {
            uint8_t xp[4];

            xp[0] = (uint8_t)(member->experience & 0xFFu);
            xp[1] = (uint8_t)((member->experience >> 8) & 0xFFu);
            xp[2] = (uint8_t)((member->experience >> 16) & 0xFFu);
            xp[3] = (uint8_t)((member->experience >> 24) & 0xFFu);
            combat_bcd_add(xp, combat->award[3]);
            member->experience = (uint32_t)xp[0] |
                                 ((uint32_t)xp[1] << 8) |
                                 ((uint32_t)xp[2] << 16) |
                                 ((uint32_t)xp[3] << 24);
        }
        combat_level_up(combat, member);
    }
    room->save_dirty = 1;
    for (i = 0u; i < 4u; i++) {
        combat->award[i][0] = 0u;
        combat->award[i][1] = 0u;
        combat->award[i][2] = 0u;
        combat->award[i][3] = 0u;
    }
}

/*
 * Snapshot the award buffers for paint, run the side panel when the XP
 * leg is nonzero, and report whether paint has anything to show.
 */
static int combat_finish_award(yt2_combat *combat)
{
    static const uint8_t zero[4] = {0u, 0u, 0u, 0u};
    unsigned int a;

    combat->award_pending = 0;
    for (a = 0u; a < 4u; a++) {
        combat->last_award[a][0] = combat->award[a][0];
        combat->last_award[a][1] = combat->award[a][1];
        combat->last_award[a][2] = combat->award[a][2];
        combat->last_award[a][3] = combat->award[a][3];
    }
    if (combat_bcd_compare(combat->award[3], zero) == 0) {
        return 0;
    }
    /* fn_1345B's fn_06EA4 wipes stale side panel lines (currency pane
       from the fight just ended) before the loot paints. */
    combat->chest_side_panel_lines = 0u;
    combat_award_side_panel(combat);
    combat->award_pending = 1;
    return 1;
}

/* fn_1345B paint half: labels at x=240, numbers 6px below (fn_09C46). */
static void combat_paint_award(yt2_combat *combat, uint8_t award[4][4])
{
    static const uint8_t zero[4] = {0u, 0u, 0u, 0u};
    yt2_surface *surface = combat->surface;
    char number[16];
    int y = 0x60;

    yt2_text_draw(surface, 0xF0, y, COMBAT_TEXT_GOLD, 0x8Au);
    y += 6;
    combat_bcd_format(award[0], number, sizeof(number));
    yt2_text_draw(surface, 0xF0, y, number, 0x0Fu);
    y += 0x0C;
    if (combat_bcd_compare(award[2], zero) != 0) {
        yt2_text_draw(surface, 0xF0, y, COMBAT_TEXT_ORE, 0x8Au);
        y += 6;
        combat_bcd_format(award[2], number, sizeof(number));
        yt2_text_draw(surface, 0xF0, y, number, 0x0Fu);
        y += 6;
    }
    if (combat_bcd_compare(award[1], zero) != 0) {
        yt2_text_draw(surface, 0xF0, y, COMBAT_TEXT_NUORE, 0x8Au);
        y += 6;
        combat_bcd_format(award[1], number, sizeof(number));
        yt2_text_draw(surface, 0xF0, y, number, 0x0Fu);
    }
    y = 0x90;
    yt2_text_draw(surface, 0xF0, y, COMBAT_TEXT_XP, 0x7Bu);
    y += 6;
    combat_bcd_format(award[3], number, sizeof(number));
    yt2_text_draw(surface, 0xF0, y, number, 0x0Fu);
}

/*
 * sub_137E9: one engaged name block at the panel rows
 * (0x57/0x7B/0x9F): two definition lines, then by party mean
 * survival (v_9499): HP bar at 0x37+ (sub_1374C), status icons
 * at 0x4B+, status texts at 0x50+. Displayed status bits clear
 * after painting (flags &= 0xFC1F).
 */
static void combat_paint_engaged(yt2_combat *combat)
{
    static const int rows[YT2_COMBAT_ENGAGED_MAX] = {0x57, 0x7B, 0x9F};
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int avg = party->mean_survival;
    unsigned int i;

    for (i = 0u; i < YT2_COMBAT_ENGAGED_MAX; i++) {
        yt2_room_object *obj = &room->near_objects[i];
        uint8_t color;
        int y = rows[i];

        if (obj->id == 0u) {
            continue;
        }
        room->f505e |= 0x100u;
        color = 0xAAu;
        if ((obj->flags & 0x20u) == 0u) {
            color = 9u;
            if (combat->target == (int)i) {
                color = 0x8Au;
            }
        }
        yt2_text_draw(combat->surface, 0xF1, y, obj->name, color);
        y += 6;
        yt2_text_draw(combat->surface, 0xF1, y, obj->name2, color);
        y += 6;
        if (avg >= 0x37u) {
            /* sub_1374C bar: 45 wide, 8 rows, 0x59 (0x5B when
               overhealed), empty cells colour 6. */
            unsigned int hp = obj->hp;
            unsigned int maxhp = obj->hp_max;
            uint8_t bar_color = 0x59u;
            unsigned int filled = 1u;

            if (hp == 0u) {
                hp = 1u;
            }
            if (hp > maxhp) {
                hp = maxhp;
                bar_color = (uint8_t)(bar_color + 2u);
            }
            if (hp != 0u) {
                unsigned int q = (100u * maxhp) / hp;

                filled = q != 0u ? 4500u / q : 45u;
                if (filled == 0u) {
                    filled = 1u;
                }
                if (filled > 45u) {
                    filled = 45u;
                }
            }
            for (unsigned int r = 0u; r < 8u; r++) {
                for (unsigned int c = 0u; c < 45u; c++) {
                    combat->surface->pixels
                        [(size_t)(y + (int)r) *
                             combat->surface->stride +
                         (size_t)(0xF1 + (int)c)] =
                        c < filled ? bar_color : 6u;
                }
            }
        }
        if (avg >= 0x4Bu) {
            static const unsigned int icon1_bits[2] = {0x4000u, 0x8000u};
            static const unsigned int icon2_bits[2] = {0x1000u, 0x2000u};
            static const unsigned int icon3_bits[2] = {0x0400u, 0x0800u};
            unsigned int pics[3];
            int x = 0xF1 + 0x2E;

            pics[0] = (obj->flags & icon1_bits[0]) != 0u ? 7u
                      : (obj->flags & icon1_bits[1]) != 0u ? 6u : 4u;
            pics[1] = (obj->flags & icon2_bits[0]) != 0u ? 9u
                      : (obj->flags & icon2_bits[1]) != 0u ? 8u : 4u;
            pics[2] = (obj->flags & icon3_bits[0]) != 0u ? 13u
                      : (obj->flags & icon3_bits[1]) != 0u ? 12u : 4u;
            for (unsigned int k = 0u; k < 3u; k++) {
                const yt2_picture_group *group =
                    yt2_pictures_group(combat->pictures, 9u);
                const uint8_t *pic =
                    yt2_picture_data(combat->pictures, 9u, pics[k]);

                if (group != NULL && pic != NULL) {
                    yt2_surface_blit_transparent(
                        combat->surface, x, y, pic, group->width,
                        group->height, 0xFFu);
                }
                x += 9;
            }
        }
        if (avg >= 0x50u) {
            int sy = y + 9;

            if ((obj->flags & 0x200u) != 0u) {
                if ((obj->flags & 0x8000u) != 0u) {
                    yt2_text_draw(combat->surface, 0xF1, sy, "POISONED",
                                  color);
                    sy += 6;
                }
                if ((obj->flags & 0x4000u) != 0u) {
                    yt2_text_draw(combat->surface, 0xF1, sy, "DISEASED",
                                  color);
                }
            } else if ((obj->flags & 0x100u) != 0u) {
                if ((obj->flags & 0x2000u) != 0u) {
                    yt2_text_draw(combat->surface, 0xF1, sy, "PARALYZED",
                                  color);
                    sy += 6;
                }
                if ((obj->flags & 0x1000u) != 0u) {
                    yt2_text_draw(combat->surface, 0xF1, sy, "FROZEN",
                                  color);
                }
            } else if ((obj->flags & 0x80u) != 0u) {
                if ((obj->flags & 0x800u) != 0u) {
                    yt2_text_draw(combat->surface, 0xF1, sy, "HEXED",
                                  color);
                    sy += 6;
                }
                if ((obj->flags & 0x400u) != 0u) {
                    yt2_text_draw(combat->surface, 0xF1, sy, "CURSED",
                                  color);
                }
            } else if ((obj->flags & 0x40u) != 0u) {
                char line[32];

                snprintf(line, sizeof(line), "HEALTH:%u/%u", obj->hp,
                         obj->hp_max);
                yt2_text_draw(combat->surface, 0xF1, sy, line, color);
            }
        }
        obj->flags &= 0xFC1Fu;
    }
    /* The formal panel blanks the compass side panel (flat 4). */
    for (int y = 93; y <= 95; y++) {
        for (int x = 240; x <= 312; x++) {
            combat->surface->pixels[(size_t)y * combat->surface->stride +
                                     (size_t)x] = 4u;
        }
    }
}

/* Attacker fitness (sub_06493 gate): assigned and live. */
static int combat_attacker_fit(yt2_combat *combat, unsigned int index)
{
    yt2_party *party = combat->room->party;
    unsigned int slot;

    if (index >= YT2_COMBAT_ATTACKERS_MAX) {
        return 0;
    }
    slot = party->assigned[index];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return 0;
    }
    return (party->roster[slot - 1u].status & 0x1C40u) == 0u;
}

/* sub_06493 next hero: set context, repaint portraits fresh with
   the border on the new current hero, clear the side panel and paint the
   engaged names (B1's fn_135B2 each time), present. Unfit
   heroes are skipped silently (returns 0); callers step past
   them. */
static int combat_next_hero(yt2_combat *combat, unsigned int index,
                                 yt2_room_present_fn present, void *context)
{
    if (!combat_attacker_fit(combat, index)) {
        return 0;
    }
    combat->current = index;
    yt2_room_paint_portraits(combat->room->party, combat->pictures,
                             combat->surface);
    combat_paint_highlight(combat);
    chest_fill(combat, 240, 86, 73, 109);
    combat->room->f5062 &= (uint16_t)~0x1000u;
    combat_paint_engaged(combat);
    combat->chest_side_panel_lines = 0u;
    if (present != NULL) {
        present(context);
    }
    return 1;
}

/* fn_171AE current-member bit: 1px color-219 border on the 32x32 pic. */
static void combat_paint_highlight_at(yt2_combat *combat, unsigned int slot)
{
    yt2_surface *surface = combat->surface;
    const yt2_picture_group *group;
    const uint8_t *pic;
    int x;
    int y;

    if (yt2_room_portrait_origin(slot, &x, &y) != YT2_STATUS_OK) {
        return;
    }
    /* fn_171AE: group-7 pic 0 (the frame) over the portrait. */
    group = yt2_pictures_group(combat->pictures, 7u);
    pic = yt2_picture_data(combat->pictures, 7u, 0u);
    if (group != NULL && pic != NULL) {
        yt2_surface_blit_transparent(surface, x, y, pic, group->width,
                                     group->height, 0xFFu);
    }
}

static void combat_paint_highlight(yt2_combat *combat)
{
    combat_paint_highlight_at(combat, combat->current);
}

/* sub_06AC5: build the combat queue, pick monster targets, sort. */
static void combat_build_queue(yt2_combat *combat)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int count = 0u;
    unsigned int i;

    /* First build of the fight saves the quick side panel bits
       (rebuilds at queue end keep the original save), then the
       formal entry forces quick access exclusive like fn_1755C. */
    if (!combat->panel_saved_formal_valid) {
        combat_panel_save_formal(combat);
        combat->room->party->explore_flags = (uint16_t)(
            (combat->room->party->explore_flags & 0x9FFFu) | 0x1000u);
    }

    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        if ((member->status & 0x1C40u) != 0u) {
            continue;
        }
        combat->queue[count].monster = 0;
        combat->queue[count].index = i;
        combat->queue[count].initiative = member->current.attributes.dexterity;
        combat->queue[count].flags = 0u;
        count++;
    }
    for (i = 0u; i < YT2_COMBAT_ENGAGED_MAX; i++) {
        yt2_room_object *obj = &room->near_objects[i];

        if (obj->id == 0u) {
            continue;
        }
        combat->queue[count].monster = 1;
        combat->queue[count].index = i;
        combat->queue[count].initiative = obj->initiative;
        combat->queue[count].flags = 0x8000u;
        if ((obj->flags & 0x3010u) != 0u) {
            combat->queue[count].flags |= 0x2000u;
        }
        obj->target = 0u;
        if ((combat->queue[count].flags & 0x2000u) == 0u) {
            /* Rejection-sample a live member (B1's rand-per-try
               consumption kept exact); the bound only triggers on
               a TPK, where B1's game-over owns the outcome and
               the target stays 0. */
            unsigned int tries = 0u;

            for (;;) {
                unsigned int pick = yt2_create_rand(
                    &room->rng_seed, room->time_word, 3u);
                unsigned int slot;
                yt2_character *member;

                if (++tries > 64u) {
                    break;
                }
                if (pick >= YT2_COMBAT_ATTACKERS_MAX) {
                    continue;
                }
                slot = party->assigned[pick];
                if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                    continue;
                }
                member = &party->roster[slot - 1u];
                if ((member->status & 0x1C40u) != 0u) {
                    continue;
                }
                obj->target = (uint16_t)slot;
                break;
            }
        }
        count++;
    }
    /* Bubble sort by initiative descending (stable for ties). */
    for (;;) {
        int swapped = 0;

        for (i = 0u; i + 1u < count; i++) {
            if (combat->queue[i + 1u].initiative >
                combat->queue[i].initiative) {
                yt2_combat_entry tmp = combat->queue[i + 1u];

                combat->queue[i + 1u] = combat->queue[i];
                combat->queue[i] = tmp;
                swapped = 1;
            }
        }
        if (!swapped) {
            break;
        }
    }
    combat->queue_count = count;
    combat->queue_pos = 0u;
    if (combat->target < 0) {
        for (i = 0u; i < count; i++) {
            if (combat->queue[i].monster &&
                (combat->queue[i].flags & 0x4000u) == 0u) {
                combat->target = (int)combat->queue[i].index;
                break;
            }
        }
    }
}

/* sub_06E0B: default target, first live monster in queue order. */
static void combat_pick_target(yt2_combat *combat)
{
    unsigned int i;

    combat->target = -1;
    for (i = 0u; i < combat->queue_count; i++) {
        if (combat->queue[i].monster &&
            (combat->queue[i].flags & 0x4000u) == 0u) {
            combat->target = (int)combat->queue[i].index;
            break;
        }
    }
}

/*
 * sub_06BEF: scan the engaged row for fresh kills (credit, clear
 * v_51BA on match, fn_12EA0/fn_13447). Returns 0 when no monster
 * is left standing, else 2 with the queue advanced past the
 * resolved entries.
 */
static unsigned int combat_scan(yt2_combat *combat)
{
    yt2_room *room = combat->room;
    unsigned int code = 0u;
    unsigned int i;

    for (i = 0u; i < YT2_COMBAT_ENGAGED_MAX; i++) {
        yt2_room_object *obj = &room->near_objects[i];
        unsigned int q;

        if (obj->id == 0u) {
            continue;
        }
        if ((int16_t)obj->hp > 0) {
            code = 2u;
            continue;
        }
        for (q = 0u; q < combat->queue_count; q++) {
            if (!combat->queue[q].monster ||
                combat->queue[q].index != i) {
                continue;
            }
            combat->queue[q].flags |= 0x4000u;
        }
        if (combat->target == (int)i) {
            combat->target = -1;
        }
        combat_credit(combat, obj);
        combat_zero(obj);
    }
    if (code != 2u) {
        return 0u;
    }
    if (combat->target < 0) {
        combat_pick_target(combat);
    }
    while (combat->queue_pos < combat->queue_count &&
           (combat->queue[combat->queue_pos].flags & 0x4000u) != 0u) {
        combat->queue_pos++;
    }
    return combat->queue_pos < combat->queue_count ? 2u : 1u;
}

/*
 * loc_06799: the member melee strike (v_5070 vs v_51BA). Raw HP
 * subtract, per-weapon hit SFX from the parameter row; the
 * pressed-swords hit flash presents and the v_50F2 spin delays
 * 3 ticks, verbatim.
 */
/* fn_18C1C: stage the injury flags from the damage share.
   Minor (<= 10% of max HP) sets flags2 0x8000, medium (<= 30%)
   0x4000, major 0x2000; flags 0x0A always (hit pose + overlay,
   both one-shot in the renderer). 16-bit wrap like the mul. */
static void combat_injure(yt2_room_object *target, uint16_t damage)
{
    uint16_t tenth;
    uint16_t third;

    tenth = (uint16_t)((uint16_t)(10u * target->hp_max) + 50u);
    tenth = (uint16_t)(tenth / 100u);
    target->flags2 |= 0x8000u;
    if (damage > tenth) {
        third = (uint16_t)((uint16_t)(30u * target->hp_max) + 50u);
        third = (uint16_t)(third / 100u);
        target->flags2 &= (uint16_t)~0x8000u;
        target->flags2 |= 0x4000u;
        if (damage > third) {
            target->flags2 &= (uint16_t)~0x4000u;
            target->flags2 |= 0x2000u;
        }
    }
    target->flags |= 0x0Au;
}

/*
 * loc_06799: one formal A (melee strike). Flashes the pressed
 * swords (pic 4) and presents, builds the weapon, rolls damage,
 * and on a hit stages the injury, presents the blood frame,
 * plays the weapon SFX and subtracts HP; on a miss or fumble it
 * plays the miss SFX (fumbles stay silent) and skips the blood.
 * The restore overpaints the swords (pic 3) onto the retained
 * frame without re-rendering (B1's blood lingers past it) and
 * presents. The trailing v_50F2 wait runs verbatim (3).
 */
static void combat_melee_restore(yt2_combat *combat,
                                 yt2_room_present_fn present, void *context)
{
    combat->button_pressed = 0u;
    combat_paint_swords(combat);
    if (present != NULL) {
        present(context);
    }
    /* Trailing v_50F2 wait, verbatim 3. */
    combat_delay(combat, 3u);
}

static void combat_melee(yt2_combat *combat, yt2_room_present_fn present,
                         void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int slot = party->assigned[combat->current];
    yt2_character *member;
    yt2_room_object *target;
    const uint8_t *row;

    if (slot == 0u || slot > YT2_ROSTER_SLOTS || combat->target < 0) {
        return;
    }
    member = combat_roster(combat, slot);
    target = &room->near_objects[combat->target];
    if (member == NULL || target->id == 0u) {
        return;
    }
    combat->button_pressed = 4u;
    yt2_combat_repaint(combat, present, context);
    /* B1 holds the flash across its render (emu-observed ~13
       ticks); the principled beat is 2. */
    combat_delay(combat, 2u);
    /* Melee swings unless the build fumbles (v_50CC 0); an empty
       slot (4) swings fists, silently (row read misses). */
    if (combat_weapon_cc(combat, member, COMBAT_WEAR_MELEE,
                         combat->current, NULL, present,
                         context) == 0u) {
        combat_melee_restore(combat, present, context);
        return;
    }
    combat_scale(combat, target->defense,
                 member->current.combat.battle_accuracy,
                 member->current.combat.battle_damage);
    if (combat->damage_roll == 0u) {
        combat_sfx(combat, COMBAT_SFX_MISS);
        combat_melee_restore(combat, present, context);
        return;
    }
    combat_injure(target, combat->damage_roll);
    yt2_combat_repaint(combat, present, context);
    combat_delay(combat, 2u);
    if (combat_item(combat, member->equipment[2].id, NULL, &row) ==
            YT2_STATUS_OK &&
        row != NULL && combat_read16(row + 10) != 0u) {
        combat_sfx(combat, combat_read16(row + 10));
    }
    target->hp = (uint16_t)(target->hp - combat->damage_roll);
    combat_melee_restore(combat, present, context);
}

/* Raw member-record u16 access (sub_08386/fn_0AACC address
   fields by offset). Covers the live-decoded words; anything
   else is unreachable in shipped content (all staged offsets
   are 0, all item legs read NULL) and reads 0 / writes nothing.
   Offset 0 is the name's first two bytes (vanilla quirk kept:
   a failed save vs effects 19/20 decrements them). The overlay
   assumes the stat structs pack tightly (verified below). */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(sizeof(yt2_attributes) == 12u, "attr pack");
_Static_assert(sizeof(yt2_combat_stats) == 16u, "combat pack");
_Static_assert(sizeof(yt2_skills) == 26u, "skills pack");
_Static_assert(sizeof(yt2_stats) == 54u, "stats pack");
#endif

static uint16_t combat_member_at(const yt2_character *member,
                                 unsigned int offset)
{
    const uint16_t *stats;
    unsigned int rel;

    if (member == NULL) {
        return 0u;
    }
    if (offset == 0u) {
        return (uint16_t)((uint8_t)member->name[0] |
                          ((uint16_t)(uint8_t)member->name[1] << 8));
    }
    if (offset == 0x16u) {
        return member->level;
    }
    if (offset == 0x1Cu) {
        return member->status;
    }
    if (offset == 0x118u) {
        return member->carried_weight;
    }
    if (offset >= 0x32u && offset <= 0x3Au && (offset & 1u) == 0u) {
        return member->base[(offset - 0x32u) / 2u];
    }
    if (offset >= 0x72u && offset <= 0x7Au && (offset & 1u) == 0u) {
        return member->max_base[(offset - 0x72u) / 2u];
    }
    if (offset >= 0x11Au && offset < 0x11Au + 8u * 4u &&
        (offset & 1u) == 0u) {
        const yt2_item *cell =
            &member->pack[(offset - 0x11Au) / 4u];

        return (offset - 0x11Au) % 4u == 0u ? cell->id : cell->count;
    }
    if (offset >= 0x13Au && offset < 0x13Au + 6u * 4u &&
        (offset & 1u) == 0u) {
        const yt2_item *cell =
            &member->equipment[(offset - 0x13Au) / 4u];

        return (offset - 0x13Au) % 4u == 0u ? cell->id : cell->count;
    }
    stats = NULL;
    if (offset >= 0x3Cu && offset < 0x3Cu + 0x36u &&
        (offset & 1u) == 0u) {
        stats = (const uint16_t *)&member->current;
        rel = offset - 0x3Cu;
    } else if (offset >= 0x7Cu && offset < 0x7Cu + 0x36u &&
               (offset & 1u) == 0u) {
        stats = (const uint16_t *)&member->maximum;
        rel = offset - 0x7Cu;
    }
    if (stats != NULL) {
        return stats[rel / 2u];
    }
    return 0u;
}

static void combat_member_set(yt2_character *member, unsigned int offset,
                              uint16_t value)
{
    uint16_t *stats;
    unsigned int rel;

    if (member == NULL) {
        return;
    }
    if (offset == 0u) {
        member->name[0] = (char)(value & 0xFFu);
        member->name[1] = (char)((value >> 8) & 0xFFu);
        return;
    }
    if (offset == 0x16u) {
        member->level = value;
        return;
    }
    if (offset == 0x1Cu) {
        member->status = value;
        return;
    }
    if (offset == 0x118u) {
        member->carried_weight = value;
        return;
    }
    if (offset >= 0x32u && offset <= 0x3Au && (offset & 1u) == 0u) {
        member->base[(offset - 0x32u) / 2u] = value;
        return;
    }
    if (offset >= 0x72u && offset <= 0x7Au && (offset & 1u) == 0u) {
        member->max_base[(offset - 0x72u) / 2u] = value;
        return;
    }
    if (offset >= 0x11Au && offset < 0x11Au + 8u * 4u &&
        (offset & 1u) == 0u) {
        yt2_item *cell = &member->pack[(offset - 0x11Au) / 4u];

        if ((offset - 0x11Au) % 4u == 0u) {
            cell->id = value;
        } else {
            cell->count = value;
        }
        return;
    }
    if (offset >= 0x13Au && offset < 0x13Au + 6u * 4u &&
        (offset & 1u) == 0u) {
        yt2_item *cell = &member->equipment[(offset - 0x13Au) / 4u];

        if ((offset - 0x13Au) % 4u == 0u) {
            cell->id = value;
        } else {
            cell->count = value;
        }
        return;
    }
    stats = NULL;
    if (offset >= 0x3Cu && offset < 0x3Cu + 0x36u &&
        (offset & 1u) == 0u) {
        stats = (uint16_t *)&member->current;
        rel = offset - 0x3Cu;
    } else if (offset >= 0x7Cu && offset < 0x7Cu + 0x36u &&
               (offset & 1u) == 0u) {
        stats = (uint16_t *)&member->maximum;
        rel = offset - 0x7Cu;
    }
    if (stats != NULL) {
        stats[rel / 2u] = value;
    }
}

/* sub_0814D: drop a roster slot (1-based) from the highlight row. */
static void combat_unhighlight(yt2_party *party, unsigned int slot)
{
    unsigned int i;

    if (party == NULL || slot == 0u) {
        return;
    }
    for (i = 0u; i < YT2_PARTY_ACTIVE_MAX; i++) {
        if (party->active[i] == slot) {
            party->active[i] = 0u;
        }
    }
}

/* sub_082E2: HP damage (floor 0 + status 0x40 on death). The
   caller passes the member's 1-based roster slot for the
   highlight clear. */
static void combat_hit_points(yt2_combat *combat, yt2_character *member,
                              unsigned int slot, uint16_t damage)
{
    /* Signed 16-bit wrap (sub + jg): only a positive remainder
       survives, anything else kills. */
    uint16_t raw =
        (uint16_t)(member->current.combat.hit_points - damage);

    if ((int16_t)raw <= 0) {
        member->current.combat.hit_points = 0u;
        member->status |= 0x40u;
        combat_unhighlight(combat->room->party, slot);
        yt2_room_update_skill_flags(combat->room->party);
        return;
    }
    member->current.combat.hit_points = raw;
}

/* sub_08300: SP damage (signed floor 0, same wrap). */
static void combat_spell_points(yt2_character *member, uint16_t damage)
{
    uint16_t raw =
        (uint16_t)(member->current.combat.magic_points - damage);

    member->current.combat.magic_points = (int16_t)raw < 0 ? 0u : raw;
}

/* sub_082BD: purse drain (the take side of a currency hit).
   Drains the leg at (ax) by the slot BCD; an overdraft zeroes
   the leg and repaints the grid (fn_1755C). ax selects the leg
   (gold/ore/nuore); the amount sits in the slot's BCD words. */
static void combat_purse_drain(yt2_combat *combat, unsigned int leg,
                               const uint8_t *amount)
{
    yt2_party *party = combat->room->party;
    uint8_t *purse = party->gold;

    if (leg == 1u) {
        purse = party->ore;
    } else if (leg == 2u) {
        purse = party->nuore;
    }
    if (combat_bcd_compare(purse, amount) > 0) {
        chest_bcd_sub(purse, amount);
        return;
    }
    purse[0] = 0u;
    purse[1] = 0u;
    purse[2] = 0u;
    purse[3] = 0u;
    quick_access_paint(combat);
}

/* sub_0849C: randomize an unstaged damage leg. Staged melee
   damage (nonzero amount, no purse legs) passes through
   untouched; otherwise the amount is the record floor (flat
   under 0x4000, range-rolled unless 0x2000) times member level
   (skipped under 0x4000 with the multiply). */
static void combat_randomize(yt2_combat *combat, yt2_combat_damage *slot,
                             yt2_character *member, const uint8_t *effect)
{
    yt2_room *room = combat->room;
    uint16_t flags = combat_read16(effect + 8);
    uint16_t lo;
    uint16_t span;
    uint16_t roll;

    if ((flags & 7u) != 0u || slot->amount != 0u) {
        return;
    }
    lo = combat_read16(effect + 4);
    if ((combat_read16(effect + 10) & 0x4000u) != 0u) {
        slot->amount = lo;
        return;
    }
    if ((combat_read16(effect + 10) & 0x2000u) == 0u) {
        span = (uint16_t)(combat_read16(effect + 6) - lo);
        roll = yt2_create_rand(&room->rng_seed, room->time_word, span);
        lo = (uint16_t)(lo + roll);
    }
    slot->amount = (uint16_t)(lo * member->level);
}

/* sub_083FA: the status save (buffs resist the effect's status
   legs, fn_17D2C over v_555C). A passed save clears the staged
   status; a failed one (or prestaged status) keeps it. */
static void combat_status_save(yt2_combat *combat, yt2_combat_damage *slot,
                               yt2_character *member, const uint8_t *effect)
{
    uint16_t legs;
    uint16_t save = 0u;
    unsigned int roll;

    if (slot->status != 0u) {
        return;
    }
    legs = (uint16_t)(combat_read16(effect + 8) & 0xFF80u);
    if (legs == 0u) {
        slot->status = 0u;
        return;
    }
    if ((combat_read16(effect + 10) & 0x1000u) == 0u) {
        /* loc_08498 with ax=legs: status kept, no save rolled. */
        slot->status = legs;
        return;
    }
    if ((combat_read16(effect + 8) & 0x8000u) != 0u) {
        save = (uint16_t)(save + member->buffs[2]);
    }
    if ((combat_read16(effect + 8) & 0x4000u) != 0u) {
        save = (uint16_t)(save + member->buffs[1]);
    }
    if ((combat_read16(effect + 8) & 0x2000u) != 0u) {
        save = (uint16_t)(save + member->buffs[0]);
    }
    if ((combat_read16(effect + 8) & 0x1000u) != 0u) {
        save = (uint16_t)(save + member->buffs[5]);
    }
    if ((combat_read16(effect + 8) & 0x0800u) != 0u) {
        save = (uint16_t)(save + member->buffs[4]);
    }
    if ((combat_read16(effect + 8) & 0x0400u) != 0u) {
        save = (uint16_t)(save + member->buffs[3]);
    }
    if ((combat_read16(effect + 8) & 0x0200u) != 0u) {
        save = (uint16_t)(save + member->buffs[8]);
    }
    if ((combat_read16(effect + 8) & 0x0100u) != 0u) {
        save = (uint16_t)(save + member->buffs[7]);
    }
    if ((combat_read16(effect + 8) & 0x0080u) != 0u) {
        save = (uint16_t)(save + member->buffs[6]);
    }
    /* fn_17D2C over (member level, v_555C, save): d101 over the
       threshold resists. v_555C is the staged power (monster
       +0x52, spell id, or event param). */
    roll = chest_skill_roll(combat, member->level, combat->save_power,
                            save);
    if (roll == 0u) {
        slot->status = 0u;
        return;
    }
    slot->status = legs;
}

/* sub_08386: the 0x180 stat arm (effects 18/19/20, events only;
   monster effects take plain). Under 0x100 the member word at
   the staged offset rises by the staged status (capped at the
   staged cap word), else under 0x80 it falls (floor 0);
   exclusive, 0x100 wins. Then the v_5AA2/v_5A7E-gated status
   mask plus the rederive/skill/level chain. Shipped staging
   leaves both offsets 0. */
static void combat_stat_effect(yt2_combat *combat, yt2_combat_damage *slot,
                               yt2_character *member, const uint8_t *effect)
{
    uint16_t flags = combat_read16(effect + 10);
    uint16_t value;

    if ((flags & 0x180u) == 0u) {
        return;
    }
    if ((flags & 0x100u) != 0u) {
        value = (uint16_t)(combat_member_at(member, slot->amount) +
                           slot->status);
        if (value > combat_member_at(member, slot->aux)) {
            value = combat_member_at(member, slot->aux);
        }
        combat_member_set(member, slot->amount, value);
    } else if ((flags & 0x80u) != 0u) {
        /* Signed floor (sub + jge) like the HP/SP arms. */
        value = (uint16_t)(combat_member_at(member, slot->amount) -
                           slot->status);
        combat_member_set(member, slot->amount,
                          (int16_t)value < 0 ? 0u : value);
    }
    if ((combat->status_mask_any & 0xC0u) == 0u) {
        member->status &= (uint16_t)(combat->status_mask & 0xFFC0u);
    }
    combat_rederive(combat, member);
    yt2_room_update_skill_flags(combat->room->party);
    combat_level_up(combat, member);
}

/* sub_0830F: route HP/SP/purse legs plus the staged status.
   The purse amount is the slot's overlapped BCD (amount high,
   aux low, big-endian bytes); the status OR may kill via
   0x1C40 (highlight clear plus skill flags like a death). */
static void combat_plain_effect(yt2_combat *combat, yt2_combat_damage *slot,
                                yt2_character *member, unsigned int roster,
                                const uint8_t *effect)
{
    uint16_t flags = combat_read16(effect + 8);
    uint8_t bcd[4];

    if ((flags & 0x10u) != 0u) {
        combat_hit_points(combat, member, roster, slot->amount);
    } else if ((flags & 0x08u) != 0u) {
        combat_spell_points(member, slot->amount);
    } else if ((flags & 0x20u) != 0u) {
        combat_hit_points(combat, member, roster, slot->amount);
        combat_spell_points(member, slot->amount);
    } else {
        bcd[0] = (uint8_t)(slot->amount >> 8);
        bcd[1] = (uint8_t)(slot->amount & 0xFFu);
        bcd[2] = (uint8_t)(slot->aux >> 8);
        bcd[3] = (uint8_t)(slot->aux & 0xFFu);
        if ((flags & 0x01u) != 0u) {
            combat_purse_drain(combat, 0u, bcd);
        } else if ((flags & 0x04u) != 0u) {
            combat_purse_drain(combat, 1u, bcd);
        } else if ((flags & 0x02u) != 0u) {
            combat_purse_drain(combat, 2u, bcd);
        }
    }
    if (slot->status == 0u) {
        return;
    }
    member->status |= slot->status;
    if ((member->status & 0x1C40u) == 0u) {
        return;
    }
    combat_unhighlight(combat->room->party, roster);
    yt2_room_update_skill_flags(combat->room->party);
}

/* fn_0ACF5 (remove legs) / fn_0AACC (add legs) for the 0x600
   equipment arm: the amount item's legs come off, then the aux
   item's legs go on (sub_08253 order). Legs ride the shared
   mapper (yt2_item_adds); the roster slot derives from the
   member pointer. A legless item rederives only. */
static void combat_bonus_apply(yt2_combat *combat, yt2_character *member,
                               unsigned int id, int plus)
{
    yt2_party *party = combat->room->party;
    unsigned int slot;

    if (member >= party->roster &&
        member < party->roster + YT2_ROSTER_SLOTS) {
        slot = (unsigned int)(member - party->roster) + 1u;
        combat_item_bonus_apply(combat, slot, id, plus, 0);
    }
    combat_rederive(combat, member);
    yt2_room_update_skill_flags(party);
}

/* sub_08253: the 0x600 equipment arm (effects 0/1/22/43,
   events only). Applies the slot amount as an item id through
   the bonus legs (fn_0ACF5), then writes the amount/aux pair
   over the member words at the staged status offset (+2/+0;
   shipped staging leaves status 0, i.e. the name head absurdly
   but verbatim) or, under the record's 0x200 bit, zeroes the
   addressed word and drains +0x118 by the item's row +0x0A.
   Reuses the caller's icon read (def+8) for the portrait blit
   through the out param. */
static void combat_equip_effect(yt2_combat *combat, yt2_combat_damage *slot,
                                yt2_character *member, const uint8_t *effect,
                                uint16_t *icon)
{
    const uint8_t *def;
    const uint8_t *row;
    unsigned int at;

    combat_bonus_apply(combat, member, slot->amount, 0); /* fn_0ACF5 */
    at = slot->status;
    if ((combat_read16(effect + 10) & 0x200u) == 0u) {
        /* Equip staging: the amount/aux pair lands over the
           member words at the status offset (+2/+0); the icon
           comes from the aux item's def+8 (0 when unresolvable,
           like B1's zeroed def). */
        combat_member_set(member, at + 2u, slot->amount);
        combat_member_set(member, at, slot->aux);
        *icon = 0u;
        if (combat_item(combat, slot->aux, &def, &row) ==
            YT2_STATUS_OK) {
            *icon = combat_read16(def + 8);
        }
        combat_bonus_apply(combat, member, slot->aux, 1); /* fn_0AACC */
    } else {
        /* Strip staging: the addressed word zeroes and +0x118
           (carried weight) falls by the amount item's def+0x0A;
           the icon is the amount item's def+8. */
        uint16_t have;

        combat_member_set(member, at, 0u);
        *icon = 0u;
        if (combat_item(combat, slot->amount, &def, &row) ==
            YT2_STATUS_OK) {
            *icon = combat_read16(def + 8);
            have = combat_member_at(member, 0x118u);
            /* Plain sub, wraps (no floor in B1). */
            combat_member_set(member, 0x118u,
                              (uint16_t)(have - combat_read16(def + 10)));
        }
    }
    combat_rederive(combat, member);
    yt2_room_update_skill_flags(combat->room->party);
}

/* fn_08172: apply the staged damage slots. Each staged slot
   plays the record SFX once (v_5062 bit 4 guard), routes by
   the record's +0x0A (0x600 equipment, 0x180 stat, else the
   plain randomize/save/route chain), and blits the record's +2
   pic (group 7, transparent) over the member portrait (plain
   origin, or origin+(8,8) for the 0x600 arm). The tail presents,
   idles 12 ticks when no SFX played (verbatim), repaints
   the portraits, and checks for a wipe. */
static void combat_apply_damage(yt2_combat *combat,
                                yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int i;

    room->f5062 &= (uint16_t)~0x04u;
    {
        int any = 0;

        for (i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
            if (combat->damage_slots[i].staged) {
                any = 1;
                break;
            }
        }
        /* Silent apply idles 12 (verbatim); staged slots play. */
        if (!any) {
            combat_delay(combat, 12u);
        }
    }
    for (i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
        yt2_combat_damage *slot = &combat->damage_slots[i];
        const uint8_t *effect;
        yt2_character *member;
        unsigned int roster;
        const yt2_picture_group *group;
        const uint8_t *pic;
        int x;
        int y;

        if (!slot->staged || slot->member < 0 ||
            slot->member >= (int)YT2_COMBAT_ATTACKERS_MAX) {
            continue;
        }
        if (slot->effect >= 50u) {
            continue;
        }
        effect = combat_effects[slot->effect];
        roster = party->assigned[slot->member];
        if (roster == 0u || roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[roster - 1u];
        if ((room->f5062 & 0x04u) == 0u) {
            unsigned int id = combat_read16(effect + 0);

            room->f5062 |= 0x04u;
            if (id != 0u) {
                combat_sfx(combat, id);
            }
        }
        if ((combat_read16(effect + 10) & 0x600u) != 0u) {
            uint16_t icon = 0u;

            combat_equip_effect(combat, slot, member, effect, &icon);
            if (yt2_room_portrait_origin((unsigned int)slot->member, &x,
                                         &y) != YT2_STATUS_OK) {
                continue;
            }
            group = yt2_pictures_group(combat->pictures, 7u);
            pic = yt2_picture_data(combat->pictures, 7u, icon);
            if (group != NULL && pic != NULL) {
                yt2_surface_blit_transparent(combat->surface, x + 8, y + 8,
                                             pic, group->width,
                                             group->height, 0xFFu);
            }
            continue;
        }
        if ((combat_read16(effect + 10) & 0x180u) != 0u) {
            combat_stat_effect(combat, slot, member, effect);
        } else {
            combat_randomize(combat, slot, member, effect);
            combat_status_save(combat, slot, member, effect);
            combat_plain_effect(combat, slot, member, roster, effect);
        }
        if (yt2_room_portrait_origin((unsigned int)slot->member, &x,
                                     &y) != YT2_STATUS_OK) {
            continue;
        }
        group = yt2_pictures_group(combat->pictures, 7u);
        pic = yt2_picture_data(combat->pictures, 7u,
                               combat_read16(effect + 2));
        if (group != NULL && pic != NULL) {
            yt2_surface_blit_transparent(combat->surface, x, y, pic,
                                         group->width, group->height,
                                         0xFFu);
        }
    }
    if (present != NULL) {
        present(context);
    }
    /* fn_12602: fresh portraits over the retained frame, then
       the wipe check lands in this turn. */
    yt2_room_paint_portraits(combat->room->party, combat->pictures,
                             combat->surface);
    if (present != NULL) {
        present(context);
    }
    combat_check_wipe(combat, present, context);
}

/* Member item word at a raw record offset (fn_0AD46 source):
   pack cells at +0x11A, equipment at +0x13A, stride 4. */
static unsigned int combat_member_item_word(const yt2_character *member,
                                            unsigned int offset)
{
    if (offset >= 0x11Au && offset < 0x11Au + 8u * 4u &&
        (offset - 0x11Au) % 4u == 0u) {
        return member->pack[(offset - 0x11Au) / 4u].id;
    }
    if (offset >= 0x13Au && offset < 0x13Au + 6u * 4u &&
        (offset - 0x13Au) % 4u == 0u) {
        return member->equipment[(offset - 0x13Au) / 4u].id;
    }
    return 0u;
}

/*
 * fn_09F1C damage arms (drained from the room step request):
 * kind 1 stages effects 15/16/17 with the amount/aux purse pair
 * on the first eligible member only; kind 2 stages equip
 * effects 43/1 per fn_0AD46 (accept-gated member items); kind 3
 * stages the default effect with amount on every eligible
 * member. Loop breaks at the first empty assigned slot; dead
 * members (status & 0x1C40) skip.
 */
void yt2_combat_cell_drain(yt2_combat *combat,
                           yt2_room_present_fn present, void *context)
{
    yt2_room *room;
    yt2_party *party;
    unsigned int kind;
    unsigned int effect;
    unsigned int w2;
    unsigned int w3;
    unsigned int i;
    int first = 1;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL ||
        combat->room->cell_pending == 0u) {
        return;
    }
    room = combat->room;
    party = room->party;
    kind = room->cell_kind;
    effect = room->cell_effect;
    w2 = room->cell_w2;
    w3 = room->cell_w3;
    room->cell_pending = 0u;
    room->cell_kind = 0u;
    for (i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
        combat->damage_slots[i].effect = 0u;
        combat->damage_slots[i].member = -1;
        combat->damage_slots[i].status = 0u;
        combat->damage_slots[i].amount = 0u;
        combat->damage_slots[i].aux = 0u;
        combat->damage_slots[i].staged = 0;
    }
    if (kind == 1u || kind == 3u) {
        combat->save_power = 0x5Au; /* v_555C */
    }
    for (i = 0u; i < 4u; i++) {
        unsigned int roster = party->assigned[i];
        yt2_character *member;
        yt2_combat_damage *slot;

        if (roster == 0u) {
            break;
        }
        if (roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[roster - 1u];
        if ((member->status & 0x1C40u) != 0u) {
            continue;
        }
        slot = &combat->damage_slots[i];
        slot->member = (int)i;
        slot->staged = 1;
        slot->effect = effect;
        if (kind == 1u) {
            if (first) {
                slot->amount = (uint16_t)w2;
                slot->aux = (uint16_t)w3;
                first = 0;
            }
        } else if (kind == 3u) {
            slot->amount = (uint16_t)w3;
        } else if (kind == 2u) {
            unsigned int item_id = combat_member_item_word(member, w2);
            const uint8_t *def = NULL;
            const uint8_t *row = NULL;

            if (item_id == 0u ||
                combat_missile_class(combat, item_id) != 0u) {
                slot->staged = 0;
                slot->member = -1;
                continue;
            }
            if (combat_item(combat, item_id, &def, &row) !=
                    YT2_STATUS_OK ||
                def == NULL) {
                slot->staged = 0;
                slot->member = -1;
                continue;
            }
            slot->status = (uint16_t)w2;
            slot->amount = (uint16_t)item_id;
            slot->aux = (uint16_t)(((combat_read16(def + 12u) & 0xC000u) != 0u &&
                                    row != NULL)
                                       ? combat_read16(row + 4u)
                                       : (row != NULL
                                              ? combat_read16(row + 8u)
                                              : 0u));
        } else {
            slot->staged = 0;
            slot->member = -1;
        }
    }
    combat_apply_damage(combat, present, context);
}

/* fn_15FBC: the wipe check. Returns at the first live member;
   with none alive, paints the death screen (fn_1B382: SFX 19,
   plain chrome, present) and flags the caller for menu 0x70 +
   load. */
static void combat_check_wipe(yt2_combat *combat,
                              yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int i;

    for (i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            break;
        }
        member = &party->roster[slot - 1u];
        if ((member->status & 0x1C40u) == 0u) {
            return;
        }
    }
    /* sub_1B3B4: flag masks plus the cleared queue; combat
       state otherwise persists under the menu like B1's DGROUP. */
    room->f505e &= 0xDAFFu;
    room->f5062 &= 0x0803u;
    room->f5064 &= 0x0FFFu;
    combat->queue_count = 0u;
    combat->queue_pos = 0u;
    combat->target = -1;
    combat->award_pending = 0;
    /* The abandoned fight never victorious-restores; drop its save. */
    combat->panel_saved_formal_valid = 0;
    combat->chest_side_panel_lines = 0u;
    combat_sfx(combat, 19u);
    yt2_combat_repaint(combat, present, context);
    combat->death_pending = 1;
}

/* fn_DelayTicks: hold the current present (live sessions sleep
   ticks*55ms, batch tools NULL-skip so gates stay instant). */
static void combat_delay(yt2_combat *combat, unsigned int ticks)
{
    if (combat != NULL && combat->room != NULL &&
        combat->room->delay != NULL) {
        combat->room->delay(ticks, combat->room->delay_context);
    }
}

/* fn_12FF7: the formal damage-over-time tick. Returns 0 to
   attack, 1 when the tick killed (HP pinned at 0, the scan
   credits), 2 on the double-tick (flags 0x3010, still alive).
   +0x1C is the damage per turn, +0x1E the turns left; expiry
   clears the effect bits and restores the base picture. */
static unsigned int combat_dot_tick(yt2_room_object *obj)
{
    if ((obj->flags & 0xFC10u) == 0u) {
        return 0u;
    }
    obj->hp = (uint16_t)(obj->hp - obj->step);
    if ((int16_t)obj->hp > 0) {
        if ((obj->flags & 0x3010u) == 0u) {
            obj->cooldown = (uint16_t)(obj->cooldown - 1u);
            if ((int16_t)obj->cooldown > 0) {
                return 0u;
            }
            obj->flags &= 0x03EDu;
            obj->pic2 = 0u;
            obj->step = 0u;
            obj->cooldown = 0u;
            obj->pic = obj->anim_base;
            return 0u;
        }
        obj->hp = (uint16_t)(obj->hp - obj->step);
        if ((int16_t)obj->hp > 0) {
            return 2u;
        }
    }
    obj->hp = 0u;
    return 1u;
}

/* sub_06DD9: resolve a target member record to its assigned
   index (v_50C0 slot scan). Returns -1 when the record is not
   assigned (dead/left). */
static int combat_member_resolve(yt2_combat *combat, yt2_character *member)
{
    yt2_party *party = combat->room->party;

    for (unsigned int i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
        unsigned int slot = party->assigned[i];

        if (slot != 0u && slot <= YT2_ROSTER_SLOTS &&
            &party->roster[slot - 1u] == member) {
            return (int)i;
        }
    }
    return -1;
}

/* sub_06E36: the effect roll. Clears v_5064 0x200, picks the
   base effect (+0x6C) or, when +0x6E is set and unwarded
   (+0x0C 0x400 clear) and d100 lands under 25, the special
   (+0x6E, raising 0x200). Returns the rolled id; fn_08120's
   slot clear is the caller's damage_slots reset. */
static unsigned int combat_effect_roll(yt2_combat *combat,
                                       yt2_room_object *monster)
{
    yt2_room *room = combat->room;
    unsigned int roll;

    room->f5064 &= (uint16_t)~0x0200u;
    if ((monster->flags & 0x0400u) != 0u || monster->fx_special == 0u) {
        return monster->fx_base;
    }
    roll = yt2_create_rand(&room->rng_seed, room->time_word, 100u);
    if (roll >= 0x19u) {
        return monster->fx_base;
    }
    room->f5064 |= 0x0200u;
    return monster->fx_special;
}

/* fn_0AEE9: the item damage die (ax = item id). Classed items
   (missile class nonzero) return 0 with the class kept; the
   rest read the param row (+8, or +4 under def 0xC000). */
static unsigned int combat_item_die(yt2_combat *combat, unsigned int id,
                                    unsigned int *cls)
{
    const uint8_t *def;
    const uint8_t *row;
    unsigned int kind;

    if (cls != NULL) {
        *cls = 0u;
    }
    kind = combat_missile_class(combat, id);
    if (kind != 0u) {
        if (cls != NULL) {
            *cls = kind;
        }
        return 0u;
    }
    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK ||
        row == NULL) {
        return 0u;
    }
    if ((combat_read16(def + 12) & 0xC000u) != 0u) {
        return combat_read16(row + 4);
    }
    return combat_read16(row + 8);
}

/* sub_06C82: stage one monster-vs-member damage slot (v_50A2).
   The 0xE00 arm (monster +0x92 effect flag) saves vs half the
   member's +0x58 and stages the +0x92-selected fumble kind with
   the fn_0AEE9 die; the 0x200 arm (special rolled) saves vs the
   full +0x58 and stages the +0x8E/+0x90 offset pair; the plain
   arm rolls fn_15D89 (member absorption vs monster +0x54/+0x5A)
   and stages damage. Unstaged (miss/save-made) leaves v_0C36 0.
   v_0C34 (status) stages 0; the save in sub_083FA fills it. */
static void combat_monster_calc(yt2_combat *combat, yt2_room_object *monster,
                                yt2_character *member, int assigned)
{
    yt2_room *room = combat->room;
    yt2_combat_damage *slot;
    unsigned int save;

    if (assigned < 0 || assigned >= (int)YT2_COMBAT_DAMAGE_SLOTS) {
        return;
    }
    slot = &combat->damage_slots[assigned];
    slot->effect = 0u;
    slot->member = -1;
    slot->status = 0u;
    slot->amount = 0u;
    slot->aux = 0u;
    slot->staged = 0;
    if ((room->f5064 & 0x0200u) == 0u ||
        ((monster->group & 0x0E00u) == 0u && monster->fx_off == 0u &&
         monster->fx_cap == 0u)) {
        /* Plain arm (loc_06CB0): margin roll plus percentile.
           The special arm's zero-pair gate (loc_06C9D) also
           falls back here when +0x8E/+0x90 are both zero. */
        combat_scale(combat, member->current.combat.absorption,
                     monster->attack_base, monster->attack_mult);
        if (combat->damage_roll == 0u) {
            return;
        }
        slot->effect = combat->effect_id;
        slot->member = assigned;
        slot->amount = combat->damage_roll;
        slot->staged = 1;
        return;
    }
    if ((monster->group & 0x0E00u) == 0u) {
        /* Special arm (loc_06CEC): save vs survival, then the
           +0x8E/+0x90 offset pair stages (0 shipped). */
        combat->save_power = monster->power;
        save = chest_skill_roll(combat, member->level, monster->power,
                                member->current.skills.survival);
        if (save == 0u) {
            return;
        }
        slot->effect = combat->effect_id;
        slot->member = assigned;
        slot->amount = monster->fx_off;
        slot->aux = monster->fx_cap;
        slot->staged = 1;
        combat->damage_roll = 1u;
        return;
    }
    /* Item-fumble arm (loc_06D4D): save vs halved survival, then
       the member's item at the +0x92-selected slot (0x13A/0x142/
       0x146) feeds the fn_0AEE9 die; a zero die misses (status
       cleared), else the kind/item/die stage. */
    combat->save_power = monster->power;
    save = chest_skill_roll(combat, member->level, monster->power,
                            (uint16_t)(member->current.skills.survival >> 1));
    if (save == 0u) {
        return;
    }
    {
        unsigned int kind;
        unsigned int id;
        unsigned int die;

        if ((monster->group & 0x0800u) != 0u) {
            kind = 0x13Au;
            id = member->equipment[0].id;
        } else if ((monster->group & 0x0400u) != 0u) {
            kind = 0x142u;
            id = member->equipment[2].id;
        } else {
            kind = 0x146u;
            id = member->equipment[3].id;
        }
        die = combat_item_die(combat, id, NULL);
        if (die == 0u) {
            slot->status = 0u;
            return;
        }
        slot->effect = combat->effect_id;
        slot->member = assigned;
        slot->status = (uint16_t)kind;
        slot->amount = (uint16_t)id;
        slot->aux = (uint16_t)die;
        slot->staged = 1;
        combat->damage_roll = 1u;
    }
}

/*
 * fn_0A14B periodic idle effects. Gate f505e&0x1800 (move axis
 * bits, force-set at combat entry). The survival alt leg
 * (transfer bit 1) runs on every gated call after its signed
 * counter wraps positive; the normal legs fire on the 40-call
 * cadence: effect 2 HP by status 2000/4000/8000 (+12/+6/+3),
 * then effect 14 MP by status 80/100/200 (+16/+8/+4, MP>0
 * required). Slots re-clear between legs (fn_08120).
 */
void yt2_combat_idle_effects(yt2_combat *combat,
                             yt2_room_present_fn present, void *context)
{
    yt2_room *room;
    yt2_party *party;
    unsigned int i;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return;
    }
    room = combat->room;
    party = room->party;
    if ((room->f505e & 0x1800u) == 0u && room->idle_pending == 0u) {
        return;
    }
    /* Drain sites run after room_post_move cleared the axis bits;
       idle_pending (set while they were live) is the gate B1 saw
       inside fn_09F1C before loc_013D4 cleared them. */
    room->idle_pending = 0u;
    room->f5064 &= (uint16_t)~0x0100u;
    /* Alt leg (sub_0A2F9): signed counter, survival thresholds. */
    if ((party->transfer_flags & 2u) != 0u) {
        party->idle_alt++;
        if (party->idle_alt >= 0) {
            int any = 0;

            party->idle_alt = 1;
            combat_slots_clear(combat);
            for (i = 0u; i < 4u; i++) {
                unsigned int roster = party->assigned[i];
                yt2_character *member;
                yt2_combat_damage *slot;
                int surv;
                unsigned int amount;

                if (roster == 0u) {
                    break;
                }
                if (roster > YT2_ROSTER_SLOTS) {
                    continue;
                }
                member = &party->roster[roster - 1u];
                if ((member->status & 0x40u) != 0u) {
                    continue;
                }
                surv = (int)member->current.skills.survival;
                if (surv > 0x96) {
                    continue;
                }
                amount = surv <= 0x37 ? 12u : surv <= 0x4B ? 9u
                         : surv <= 0x50 ? 6u : surv <= 0x64 ? 3u : 0u;
                if (amount == 0u) {
                    continue;
                }
                slot = &combat->damage_slots[i];
                slot->effect = 2u;
                slot->member = (int)i;
                slot->amount = (uint16_t)amount;
                slot->staged = 1;
                any = 1;
            }
            if (any) {
                combat_apply_damage(combat, present, context);
            }
        }
    }
    party->idle_counter++;
    if (party->idle_counter < 0x28) {
        return;
    }
    party->idle_counter = 1;
    /* Effect-2 leg (sub_0A213). */
    {
        int any = 0;

        combat_slots_clear(combat);
        for (i = 0u; i < 4u; i++) {
            unsigned int roster = party->assigned[i];
            yt2_character *member;
            yt2_combat_damage *slot;
            unsigned int amount = 0u;

            if (roster == 0u) {
                break;
            }
            if (roster > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[roster - 1u];
            if ((member->status & 0x1C40u) != 0u) {
                continue;
            }
            if ((member->status & 0x2000u) != 0u) {
                amount += 12u;
            }
            if ((member->status & 0x4000u) != 0u) {
                amount += 6u;
            }
            if ((member->status & 0x8000u) != 0u) {
                amount += 3u;
            }
            if (amount == 0u) {
                continue;
            }
            slot = &combat->damage_slots[i];
            slot->effect = 2u;
            slot->member = (int)i;
            slot->amount = (uint16_t)amount;
            slot->staged = 1;
            any = 1;
        }
        if (any) {
            combat_apply_damage(combat, present, context);
        }
    }
    /* Effect-14 leg (sub_0A25B). */
    {
        int any = 0;

        combat_slots_clear(combat);
        for (i = 0u; i < 4u; i++) {
            unsigned int roster = party->assigned[i];
            yt2_character *member;
            yt2_combat_damage *slot;
            unsigned int amount = 0u;

            if (roster == 0u) {
                break;
            }
            if (roster > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[roster - 1u];
            if ((member->status & 0x1C40u) != 0u ||
                member->current.combat.magic_points == 0u) {
                continue;
            }
            if ((member->status & 0x80u) != 0u) {
                amount += 16u;
            }
            if ((member->status & 0x100u) != 0u) {
                amount += 8u;
            }
            if ((member->status & 0x200u) != 0u) {
                amount += 4u;
            }
            if (amount == 0u) {
                continue;
            }
            slot = &combat->damage_slots[i];
            slot->effect = 14u;
            slot->member = (int)i;
            slot->amount = (uint16_t)amount;
            slot->staged = 1;
            any = 1;
        }
        if (any) {
            combat_apply_damage(combat, present, context);
        }
    }
}

/* Clear the four damage slots (fn_08120's zeroing). */
static void combat_slots_clear(yt2_combat *combat)
{
    for (unsigned int i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
        combat->damage_slots[i].effect = 0u;
        combat->damage_slots[i].member = -1;
        combat->damage_slots[i].status = 0u;
        combat->damage_slots[i].amount = 0u;
        combat->damage_slots[i].aux = 0u;
        combat->damage_slots[i].staged = 0;
    }
}

/*
 * sub_0690D: the formal monster turn. Ticks damage-over-time
 * (a kill aborts into the scan), acks tagged statuses, poses
 * the attack stance over three presents, then resolves: the
 * 0x1000 multi arm swings at every live member, the single arm
 * at the queued target (skipping status-0x1C40 members), each
 * through the effect roll, the damage calc and the shared
 * applier, with the +0x5C hit / +0x5E miss SFX. A miss idles
 * (B1's 12-tick delay is pacing, skipped). The single-arm tail
 * wears the member's spell slot (fn_0AD9D 0x146, result
 * ignored) unless a special rolled. B1's mid-turn key abort
 * stays out (B2 takes input between turns, never mid-turn).
 */
/* The miss leg (loc_069F2): the +0x5E SFX when nonzero and the
   driver idle (always here); silence idles 12 ticks in B1. */
static void combat_monster_miss(yt2_combat *combat, yt2_room_object *obj)
{
    if (obj->sfx_miss != 0u) {
        combat_sfx(combat, obj->sfx_miss);
    }
}

static void combat_monster_turn(yt2_combat *combat, unsigned int engaged,
                                yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    yt2_room_object *obj = &room->near_objects[engaged];

    if (obj->id == 0u) {
        return;
    }
    if (combat_dot_tick(obj) != 0u) {
        return;
    }
    if ((obj->flags & 0xF010u) != 0u) {
        obj->flags |= 0x20u;
        yt2_combat_repaint(combat, present, context);
        combat_delay(combat, 10u);
    }
    obj->flags |= 0x04u;
    for (unsigned int i = 0u; i < 3u; i++) {
        yt2_combat_repaint(combat, present, context);
        /* B1 paces poses by render time alone; the principled
           beat is 2 per frame (one attack phrase). */
        combat_delay(combat, 2u);
    }
    combat->effect_id = combat_effect_roll(combat, obj);
    combat_slots_clear(combat);
    combat->damage_roll = 0u;
    if ((obj->group & 0x1000u) != 0u) {
        /* Multi arm (loc_06A18): every live member, one SFX. */
        int any = 0;

        for (unsigned int i = 0u; i < YT2_COMBAT_ATTACKERS_MAX; i++) {
            unsigned int slot = party->assigned[i];
            yt2_character *member;

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[slot - 1u];
            if ((member->status & 0x1C40u) != 0u) {
                continue;
            }
            combat_monster_calc(combat, obj, member, (int)i);
            if (combat->damage_roll == 0u) {
                continue;
            }
            if (!any) {
                any = 1;
                if (obj->sfx_hit != 0u) {
                    combat_sfx(combat, obj->sfx_hit);
                }
            }
        }
        if (!any) {
            combat_monster_miss(combat, obj);
        } else {
            combat->save_power = obj->power;
            combat_apply_damage(combat, present, context);
        }
    } else {
        /* Single arm (loc_06982): the queued target (sub_06DD9
           resolve by roster slot, v_5070 context via the roster
           helper). */
        yt2_character *member = NULL;
        int assigned = -1;

        if (obj->target != 0u) {
            member = combat_roster(combat, obj->target);
            assigned = combat_member_resolve(combat, member);
        }
        if (member == NULL || assigned < 0 ||
            (member->status & 0x1C40u) != 0u) {
            combat_monster_miss(combat, obj);
        } else {
            combat_monster_calc(combat, obj, member, assigned);
            if (combat->damage_roll == 0u) {
                combat_monster_miss(combat, obj);
            } else {
                if (obj->sfx_hit != 0u) {
                    combat_sfx(combat, obj->sfx_hit);
                }
                combat->save_power = obj->power;
                combat_apply_damage(combat, present, context);
                if ((room->f5064 & 0x0200u) == 0u) {
                    /* Spell-slot wear (result ignored). */
                    (void)combat_weapon_cc(combat, member,
                                           COMBAT_WEAR_SPELL, assigned, NULL,
                                           present, context);
                }
            }
        }
    }
    obj->flags &= (uint16_t)~0x04u;
    obj->pic = obj->anim_base;
    yt2_combat_repaint(combat, present, context);
}

/*
 * fn_06382 for one member key: run the round (build the queue on
 * entry), serve the current member turn with the key, scan, and
 * either advance, wait for the next member, or finish victorious.
 * Monster melee damage runs through combat_monster_turn; C/P are
 * intercepted by the caller (cast UI / sheet), the matrix verbs A.
 */
static void combat_formal_key(yt2_combat *combat, unsigned int ascii,
                             yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;

    if ((room->f5064 & 0x1000u) == 0u) {
        return;
    }
    if (combat->queue_count == 0u) {
        /* First formal key builds the queue (consumes the pick
           roll) even when the key itself is not a verb. */
        combat_build_queue(combat);
    }
    if (ascii != 'A' && ascii != 'C' && (ascii < '1' || ascii > '4')) {
        /* Non-verbs re-poll (P opens the sheet in the caller; D nests the
           menu in the caller and never reaches here).  'C' resumes
           after a cast execution (the caster already acted). */
        return;
    }
    if (ascii >= '1' && ascii <= '4') {
        /* Member stats paints in the caller (fn_16044); a direct
           call re-polls. */
        return;
    }
    for (;;) {
        yt2_combat_entry *entry;
        unsigned int code;
        unsigned int i;
        int have_member;

        while (combat->queue_pos < combat->queue_count &&
               (combat->queue[combat->queue_pos].flags & 0x4000u) != 0u) {
            combat->queue_pos++;
        }
        if (combat->queue_pos >= combat->queue_count) {
            combat->queue_count = 0u;
            combat_build_queue(combat);
            /* A memberless rebuild (TPK: B1's game-over owns it)
               waits instead of spinning the queue forever. */
            have_member = 0;
            for (i = 0u; i < combat->queue_count; i++) {
                if (!combat->queue[i].monster) {
                    have_member = 1;
                    break;
                }
            }
            if (!have_member) {
                return;
            }
            continue;
        }
        entry = &combat->queue[combat->queue_pos];
        if (entry->monster) {
            /* Monsters never poll: act, then rejoin the member
               wait below (a DoT kill still scans). */
            combat_monster_turn(combat, entry->index, present, context);
            combat->queue_pos++;
            code = combat_scan(combat);
            if (code == 0u) {
                room->f5064 &= 0x0FFFu;
                combat_panel_restore_formal(combat);
                yt2_combat_panel_paint(combat, combat->surface);
                combat_finish_award(combat);
                room->f5062 |= 0x20u;
                combat->queue_count = 0u;
                combat->queue_pos = 0u;
                combat->target = -1;
                yt2_room_monster_turn(room);
                return;
            }
            if (code == 1u) {
                combat->queue_count = 0u;
                combat->queue_pos = 0u;
                return;
            }
            while (combat->queue_pos < combat->queue_count &&
                   (combat->queue[combat->queue_pos].flags & 0x4000u) !=
                       0u) {
                combat->queue_pos++;
            }
            if (combat->queue_pos < combat->queue_count &&
                !combat->queue[combat->queue_pos].monster) {
                if (combat_next_hero(combat,
                        combat->queue[combat->queue_pos].index,
                        present, context)) {
                    return;
                }
                combat->queue_pos++;
            }
            continue;
        }
        if (ascii == 'C') {
            /* Cast executed for this member: advance past it. */
            ascii = 0u;
            combat->queue_pos++;
            goto formal_after_action;
        }
        if (!combat_next_hero(combat, entry->index, present,
                                   context)) {
            combat->queue_pos++;
            continue;
        }
        combat_melee(combat, present, context);
        combat->queue_pos++;
    formal_after_action:
        code = combat_scan(combat);
        if (code == 0u) {
            room->f5064 &= 0x0FFFu;
            combat_panel_restore_formal(combat);
            yt2_combat_panel_paint(combat, combat->surface);
            combat_finish_award(combat);
            room->f5062 |= 0x20u;
            combat->queue_count = 0u;
            combat->queue_pos = 0u;
            combat->target = -1;
            /* Main-loop 0x20 branch settles before quiescence. */
            yt2_room_monster_turn(room);
            return;
        }
        /*
         * code 1 ends the round (rebuild next key; B1 also runs
         * the explore monster turn and monster missiles between
         * formal rounds — the volley below); code
         * 2 with a member next waits for its key, with a monster
         * next the loop advances at once above.
         */
        if (code == 1u) {
            /* loc_06403: monster turn + missile volley between rounds. */
            yt2_room_monster_turn(room);
            combat_monster_volley(combat, present, context);
            combat->queue_count = 0u;
            combat->queue_pos = 0u;
            return;
        }
        if (combat->queue_pos < combat->queue_count &&
            !combat->queue[combat->queue_pos].monster) {
            if (combat_next_hero(combat,
                    combat->queue[combat->queue_pos].index,
                    present, context)) {
                return;
            }
            combat->queue_pos++;
            continue;
        }
    }
}

void yt2_combat_menu_open(yt2_combat *combat)
{
    if (combat == NULL) {
        return;
    }
    combat->award_pending = 0;
    combat->chest_side_panel_lines = 0u;
}

static int combat_repaint_impl(yt2_combat *combat,
                               yt2_room_present_fn present, void *context,
                               int portraits)
{
    yt2_room *room;

    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    /* Combat rounds keep the stale row (B1 paints sprites
       incrementally); explore returns repaint it fresh. Under
       the open chest the stale row is the entry compass, which
       the fresh paint reproduces (no moves under the modal). */
    room->no_compass = (room->f5064 & 0x1000u) != 0u ||
                       combat->chest_prompt ||
                       combat->award_pending ||
                       (!combat->chest_open && combat->pack_open == 0u &&
                        !combat->chest_compass_fresh &&
                        !(combat->dialogue_picker_open &&
                          combat->dialogue_picker_itemuse));
    if (combat->chest_open || combat->chest_prompt ||
        combat->chest_paint_stale || combat->dialogue_open ||
        combat->cast_open || combat->transfer_open ||
        combat->stairs_show) {
        /* fn_10E6A: modal repaints reuse the retained view line
           (the open-modal ++ above survives until close). */
        yt2_room_render_stale(room, combat->surface);
    } else if (portraits) {
        yt2_room_render(room, combat->surface);
    } else {
        yt2_room_render_keep_portraits(room, combat->surface);
    }
    room->no_compass = 0;
    if ((room->f5064 & 0x1000u) != 0u) {
        /* fn_135B2's fn_06EA4 consumes the pending side panel (loot
           from a victory that re-engaged in its own tail) before
           the names paint: never loot plus names together. */
        combat->award_pending = 0;
        /* fn_1755C + fn_1261F + the fn_06EA4 formal arm: the pack
           grid, the swords icon, and the extended side panel clear
           (x 240-312, y 86-194, which wipes the arrows). The
           engaged names paint over the clear. */
        quick_access_paint(combat);
        combat_paint_swords(combat);
        chest_fill(combat, 240, 86, 73, 109);
        room->f5062 &= (uint16_t)~0x1000u;
        combat_paint_engaged(combat);
        if (portraits && combat->queue_count > 0u) {
            combat_paint_highlight(combat);
        }
    }
    if (combat->award_pending) {
        combat_paint_award(combat, combat->last_award);
    }
    if (combat->chest_open) {
        /* Rows 96+ wipe every modal paint (B1's side panel clear); the
           compass row wipes only when the action flagged it
           (prompt, instant take, drop). Cursor takes keep it. */
        chest_side_panel_clear(combat, combat->chest_side_panel_compass);
        chest_paint_loot(combat);
        quick_access_paint(combat);
        if (combat->pack_open != 0u) {
            /* Pack pane nests over the chest (fn_085CA): repaint it
               after the chest paint or the gather tears it. */
            for (unsigned int i = 1u; i <= 4u; i++) {
                if ((combat->pack_open & (0x4000u >> (i - 1u))) != 0u) {
                    pack_paint_member(combat, i);
                }
            }
        }
    }
    if (combat->stairs_show) {
        /* fn_01488 interlude card over the retained frame. */
        const yt2_picture_group *group =
            yt2_pictures_group(combat->pictures, 0u);
        const uint8_t *pic = yt2_picture_data(combat->pictures, 0u, 5u);
        const char *const *lines = NULL;
        unsigned int count = 0u;

        if (group != NULL && pic != NULL) {
            yt2_surface_blit(combat->surface, 1, 1, pic, group->width,
                             group->height);
        }
        /* sub_0162A clears the text strip before drawing each card. */
        for (unsigned int y = 84u; y < 194u && y < combat->surface->height; y++) {
            memset(combat->surface->pixels + (size_t)y * combat->surface->stride,
                   0, combat->surface->width);
        }
        if (yt2_dialogue_stair_card(combat->stairs_card, &lines, &count)) {
            for (unsigned int i = 0u; i < count; i++) {
                yt2_text_draw(combat->surface, 40, 87 + (int)i * 6,
                              lines[i], 0xE0u);
            }
            for (unsigned int i = 0u; i < count; i++) {
                yt2_text_draw(combat->surface, 39, 86 + (int)i * 6,
                              lines[i], 0xEBu);
            }
        }
    }
    if (combat->transfer_open && combat->world != NULL &&
        combat->room->party != NULL) {
        /* Password prompt (fn_0A834 mode 0x2000) + input echo. */
        char prompt[2][24];
        char echo[16];

        chest_side_panel_clear(combat, 1u);
        if (combat->transfer_dialog != 0u &&
            yt2_dialogue_password_prompt(combat->transfer_dialog, prompt)) {
            yt2_text_draw(combat->surface, 240, 96, prompt[0], 0x8Au);
            yt2_text_draw(combat->surface, 240, 102, prompt[1], 0x8Au);
        }
        memcpy(echo, combat->transfer_text, combat->transfer_len);
        echo[combat->transfer_len] = '-';
        echo[combat->transfer_len + 1u] = '\0';
        yt2_text_draw_opaque(combat->surface, 240, 114, echo, 0x0Fu, 0x04u);
    }
    if (combat->cast_open && combat->world != NULL &&
        combat->room->party != NULL) {
        /* fn_0DE48 menu paint: frame, sun icon, spell rows, arrows,
           side panel (sub_0E68A/sub_0E612/sub_0E517/sub_0E4BE/sub_0E6AE). */
        yt2_party *party = combat->room->party;
        yt2_character *caster = NULL;
        const yt2_picture_group *frame_group =
            yt2_pictures_group(combat->pictures, 1u);
        const yt2_picture_group *icon_group =
            yt2_pictures_group(combat->pictures, 8u);
        const uint8_t *frame = yt2_picture_data(combat->pictures, 1u, 4u);
        const uint8_t *icon = yt2_picture_data(combat->pictures, 8u, 6u);

        if (combat->cast_caster >= 1u && combat->cast_caster <= 4u &&
            party->assigned[combat->cast_caster - 1u] != 0u) {
            caster = &party->roster[party->assigned[combat->cast_caster - 1u] - 1u];
        }
        chest_side_panel_clear(combat, 1u);
        if (frame_group != NULL && frame != NULL) {
            yt2_surface_blit_transparent(combat->surface, 15, 23, frame,
                                         frame_group->width,
                                         frame_group->height, 0xFFu);
        }
        if (caster != NULL) {
            /* fn_171AE: the caster's portrait frame. */
            combat_paint_highlight_at(combat, combat->cast_caster - 1u);
        }
        if (icon_group != NULL && icon != NULL) {
            yt2_surface_blit(combat->surface, 258, 67, icon,
                             icon_group->width, icon_group->height);
        }
        {
            unsigned int start = (combat->cast_page - 1u) * 13u;

            for (unsigned int row = 0u; row < 13u; row++) {
                unsigned int index = start + row;
                yt2_cast_entry *entry;
                yt2_cast_spell record;
                char number[16];
                unsigned int color;
                int y;

                if (index >= combat->cast_count) {
                    break;
                }
                entry = &combat->cast_list[index];
                color = entry->color;
                if (index == combat->cast_selected) {
                    color = entry->color == 0x0Fu ? 0x8Au : 0x85u;
                }
                y = 37 + (int)row * 6;
                if (yt2_dialogue_spell_record(combat->world->bytes,
                                              combat->world->size, entry->id,
                                              &record) == YT2_STATUS_OK) {
                    yt2_text_draw(combat->surface, 21, y, record.name, (uint8_t)color);
                }
                /* sub_0E4A8 strips commas (fn_15A22): plain decimal. */
                snprintf(number, sizeof(number), "%u", entry->mp_cost);
                yt2_text_draw(combat->surface, 150, y, number, (uint8_t)color);
                if (entry->nuore_cost != 0u) {
                    snprintf(number, sizeof(number), "%u",
                             entry->nuore_cost);
                    yt2_text_draw(combat->surface, 179, y, number, (uint8_t)color);
                }
                if (entry->ore_cost != 0u) {
                    snprintf(number, sizeof(number), "%u", entry->ore_cost);
                    yt2_text_draw(combat->surface, 202, y, number, (uint8_t)color);
                }
            }
            if (combat->cast_page > 1u) {
                yt2_text_draw(combat->surface, 165, 119, "a", 0x0Fu);
            }
            if (combat->cast_page * 13u < combat->cast_count) {
                yt2_text_draw(combat->surface, 176, 119, "b", 0x0Fu);
            }
        }
        if (caster != NULL) {
            char number[32];

            yt2_text_draw_opaque(combat->surface, 241, 87, caster->name, 0x8Au, 0x04u);
            yt2_text_draw_opaque(
                combat->surface, 240, 96, "MAGIC:",
                caster->current.combat.magic_points >
                        caster->maximum.combat.magic_points
                    ? 0xCCu
                    : 0xCAu,
                0x04u);
            snprintf(number, sizeof(number), "%u/%u",
                     caster->current.combat.magic_points,
                     caster->maximum.combat.magic_points);
            yt2_text_draw_opaque(combat->surface, 240, 102, number, 0x0Fu, 0x04u);
            yt2_text_draw_opaque(combat->surface, 240, 114, "MAGIC ORE: ", 0x8Au, 0x04u);
            combat_bcd_format(party->ore, number, sizeof(number));
            yt2_text_draw_opaque(combat->surface, 240, 120, number, 0x0Fu, 0x04u);
            yt2_text_draw_opaque(combat->surface, 240, 132, "NUORE: ", 0x8Au, 0x04u);
            combat_bcd_format(party->nuore, number, sizeof(number));
            yt2_text_draw_opaque(combat->surface, 240, 138, number, 0x0Fu, 0x04u);
        }
        if (combat->cast_confirm_open) {
            /* Dialog 34 (MARK/RETURN confirm) over the side panel. */
            yt2_text_draw(combat->surface, 240, 96, "DO YOU WANT", 0x0Fu);
            yt2_text_draw(combat->surface, 240, 102, "TO MARK OR", 0x0Fu);
            yt2_text_draw(combat->surface, 240, 108, "RETURN?", 0x0Fu);
            yt2_text_draw(combat->surface, 240, 120, "MARK", 0x8Au);
            yt2_text_draw(combat->surface, 240, 132, "RETURN", 0x8Au);
        }
    }
    if (combat->spell_choice_open) {
        /* Dialog 32 (fn_1DC94 row&0x200): USE ITEM? / LEARN SPELL? */
        yt2_text_draw(combat->surface, 240, 120, "USE ITEM?", 0x8Au);
        yt2_text_draw(combat->surface, 240, 132, "LEARN SPELL?", 0x8Au);
    }
    if (combat->temple_choice_open) {
        /* Dialog 23 (Brown Potion exchange): YES at y126, NO y138. */
        yt2_text_draw(combat->surface, 240, 96, "DO YOU WANT", 0x8Au);
        yt2_text_draw(combat->surface, 240, 126, "    YES", 0xAAu);
        yt2_text_draw(combat->surface, 240, 138, "    NO", 0x5Bu);
    }
    if (combat->cast_cursor_confirm || combat->drop_confirm_open) {
        /* Dialog 4 (cursor drop confirm) over the side panel. */
        yt2_text_draw(combat->surface, 240, 96, "DO YOU WANT", 0x8Au);
        yt2_text_draw(combat->surface, 240, 102, "TO DROP THAT", 0x8Au);
        yt2_text_draw(combat->surface, 240, 108, "RIGHT NOW?", 0x8Au);
        yt2_text_draw(combat->surface, 240, 120, "    YES", 0xAAu);
        yt2_text_draw(combat->surface, 240, 132, "    NO", 0x5Bu);
    }
    if (combat->dialogue_open &&
        combat->world != NULL && combat->room->party != NULL) {
        /* fn_06EA4 wipes the side panel, then the modal paints.
           Object modals (fn_0CCB9/fn_0AFBE) keep the dialogue over
           the room and own the side panel (chest paint + receipts
           repaint after this), so they skip the wipe. */
        if (!combat->dialogue_object) {
            chest_side_panel_clear(combat, 1u);
        }
        if (combat->dialogue_bonus_open) {
            /* fn_09484: sheet panel + stat rows + bonus title/pool/close. */
            yt2_character *speaker = combat_dialogue_speaker(combat);

            if (speaker != NULL) {
                char number[16];

                combat_paint_sheet_panel(combat, speaker);
                combat_paint_sheet(combat, speaker,
                                   combat->room->party->assigned[0]);
                member_stats(combat, speaker);
                yt2_text_draw(combat->surface, 144, 93, "BONUS POINTS",
                              0x0Fu);
                yt2_item_format_commas(number, sizeof(number),
                                       combat->dialogue.bonus_points);
                yt2_text_draw(combat->surface, 171, 103, number, 0x0Fu);
                yt2_text_draw(combat->surface, 165, 113, "C",
                              combat->dialogue.bonus_points != 0u ? 0x36u
                                                                  : 0x7Bu);
                yt2_text_draw(combat->surface, 171, 113, "LOSE",
                              combat->dialogue.bonus_points != 0u ? 0x36u
                                                                  : 0x0Fu);
            }
        } else {
            yt2_dialogue_paint(combat->world->bytes, combat->world->size,
                               combat->pictures, combat->surface,
                               combat->room->party, &combat->dialogue);
            if (combat->dialogue.side_stats_visible) {
                yt2_character *speaker = combat_dialogue_speaker(combat);

                if (speaker != NULL) {
                    member_stats(combat, speaker);
                }
            }
        }
        if (combat->dialogue_picker_open &&
            combat->dialogue_picker_translate) {
            /* fn_0A834 dialog 11 paints WHO WILL TRANSLATE? even
               when the confirm routes through the item-use picker
               (lore rows, fn_1BBF0). */
            yt2_text_draw(combat->surface, 240, 96, "WHO WILL", 0x8Au);
            yt2_text_draw(combat->surface, 240, 102, "TRANSLATE?", 0x8Au);
        } else if (combat->dialogue_picker_open &&
                   combat->dialogue_picker_itemuse) {
            /* fn_11F83: item text (3 lines at def+19) opaque. */
            const uint8_t *def = NULL;
            const uint8_t *row = NULL;

            if (combat_item(combat, combat->dialogue_picker_item, &def,
                            &row) == YT2_STATUS_OK && def != NULL) {
                const char *cursor = (const char *)def + 19;
                char line[32];

                for (unsigned int i = 0u; i < 3u; i++) {
                    unsigned int j = 0u;

                    while (cursor[j] != '\0' && j < sizeof(line) - 1u) {
                        line[j] = cursor[j];
                        j++;
                    }
                    line[j] = '\0';
                    yt2_text_draw_opaque(combat->surface, 240,
                                         96 + (int)i * 6, line, 0x0Fu, 0x04u);
                    if (cursor[j] == '\0') {
                        cursor += j + 1u;
                    } else {
                        break;
                    }
                }
            }
        } else if (combat->dialogue_picker_open) {
            /* fn_0A834 dialogs 10/11: WHO WILL BARTER?/TRANSLATE? */
            yt2_text_draw(combat->surface, 240, 96, "WHO WILL", 0x8Au);
            yt2_text_draw(combat->surface, 240, 102,
                          combat->dialogue_picker_translate ? "TRANSLATE?"
                                                            : "BARTER?",
                          0x8Au);
        }
        if (combat->dialogue_buy_open) {
            /* fn_0B00F prompt paint over the dialogue frame. */
            yt2_party *party = combat->room->party;
            unsigned int gold_value = 0u;
            char number[16];
            char echo[16];

            for (unsigned int i = 0u; i < 4u; i++) {
                gold_value = gold_value * 100u +
                             (unsigned int)(party->gold[i] >> 4) * 10u +
                             (unsigned int)(party->gold[i] & 15u);
            }
            yt2_text_draw(combat->surface, 76, 44,
                          "PRESS ESCAPE TO EXIT", 0x9Bu);
            yt2_text_draw(combat->surface, 22, 67,
                          "ORE COSTS 10 GOLD PER UNIT.", 0x0Du);
            yt2_text_draw(combat->surface, 22, 79,
                          "YOU CAN AFFORD UP TO", 0x0Du);
            yt2_item_format_commas(number, sizeof(number), gold_value / 10u);
            yt2_text_draw(combat->surface, 148, 79, number, 0x0Du);
            yt2_text_draw(combat->surface, 22, 91,
                          "ENTER QUANTITY TO BUY", 0x0Fu);
            /* Editor exit erases the echo (error WaitKey frame). */
            if (!combat->dialogue_buy_error) {
                memcpy(echo, combat->dialogue_buy_text,
                       combat->dialogue_buy_len);
                echo[combat->dialogue_buy_len] = '-';
                echo[combat->dialogue_buy_len + 1u] = '\0';
                yt2_text_draw_opaque(combat->surface, 22, 97, echo, 0x0Fu,
                                     0x44u);
            }
            yt2_text_draw(combat->surface, 22, 115, "GOLD COINS:", 0x0Fu);
            yt2_item_format_commas(number, sizeof(number), gold_value);
            yt2_text_draw(combat->surface, 94, 115, number, 0x8Au);
            if (combat->dialogue_buy_error) {
                yt2_text_draw(combat->surface, 22, 103,
                              "YOU DON'T HAVE ENOUGH GOLD.", 0x7Bu);
            }
        }
        if (combat->dialogue.state == YT2_DIALOGUE_RIDDLE &&
            combat->dialogue_riddle_open) {
            /* fn_0A6BC prompt paint (portraits/text already painted). */
            char echo[40];
            unsigned int length = combat->dialogue_buy_len;

            if (length > 34u) {
                length = 34u;
            }
            yt2_text_draw(combat->surface, 76, 44,
                          "PRESS ESCAPE TO EXIT", 0x9Bu);
            /* Editor exit erases the echo line before verdicts. */
            if (combat->dialogue_riddle_wait == 0) {
                memcpy(echo, combat->dialogue_buy_text, length);
                echo[length] = '-';
                echo[length + 1u] = '\0';
                yt2_text_draw_opaque(combat->surface, 22, 109, echo, 0x0Fu,
                                     0x44u);
            }
            if (combat->dialogue_riddle_wait == 1) {
                yt2_text_draw(combat->surface, 22, 115,
                              "THAT IS INCORRECT.", 0x7Bu);
            } else if (combat->dialogue_riddle_wait == 2) {
                yt2_text_draw(combat->surface, 22, 115,
                              "THAT SOUNDS GOOD TO ME.", 0x8Au);
            }
        }
    }
    if (combat->dialogue_picker_open && !combat->dialogue_open &&
        combat->world != NULL && combat->room->party != NULL) {
        if (combat->dialogue_picker_translate) {
            /* Dialog 11 (fn_1BBF0 lore rows route the confirm
               through the item-use picker; the prompt is still
               WHO WILL TRANSLATE?, fn_06F86 wipe first). */
            chest_side_panel_clear(combat, 1u);
            yt2_text_draw(combat->surface, 240, 96, "WHO WILL", 0x8Au);
            yt2_text_draw(combat->surface, 240, 102, "TRANSLATE?", 0x8Au);
        } else if (combat->dialogue_picker_itemuse) {
            /* Dialog 18 (sub_1B32E): no prompt text; fn_11F83's
               body fill + name paint (compass row retained) is
               the prompt. */
            const uint8_t *def = NULL;
            const uint8_t *row = NULL;

            chest_fill(combat, 240, 96, 72, 60);
            if (combat_item(combat, combat->dialogue_picker_item, &def,
                            &row) == YT2_STATUS_OK && def != NULL) {
                const char *cursor = (const char *)def + 19;
                char line[32];

                for (unsigned int i = 0u; i < 3u; i++) {
                    unsigned int j = 0u;

                    while (cursor[j] != '\0' && j < sizeof(line) - 1u) {
                        line[j] = cursor[j];
                        j++;
                    }
                    line[j] = '\0';
                    yt2_text_draw_opaque(combat->surface, 240,
                                         96 + (int)i * 6, line, 0x0Fu,
                                         0x04u);
                    if (cursor[j] == '\0') {
                        cursor += j + 1u;
                    } else {
                        break;
                    }
                }
            }
        } else {
            yt2_text_draw(combat->surface, 240, 96, "WHO WILL", 0x8Au);
            yt2_text_draw(combat->surface, 240, 102,
                          combat->dialogue_picker_translate ? "TRANSLATE?"
                                                            : "BARTER?",
                          0x8Au);
        }
    }
    if (combat->transport_info_open) {
        combat_transport_grid_paint(combat);
    }
    if (combat->transport_info_open &&
        combat->member_page_member >= 1u &&
        combat->member_page_member <= 4u) {
        /* fn_19299 info paint: name at (241,87) 0x8A, remaining
           count at (241,96), "USES TODAY." at (241,102). */
        unsigned int slot =
            combat->room->party->assigned[combat->member_page_member - 1u];

        if (slot != 0u && slot <= YT2_ROSTER_SLOTS) {
            yt2_character *member = &combat->room->party->roster[slot - 1u];
            int remaining = yt2_dialogue_transport_remaining(
                combat->transport_info_index,
                member->transport[combat->transport_info_index],
                combat->room->shade_scene);
            char line[24];

            yt2_text_draw(combat->surface, 241, 87,
                          yt2_dialogue_transport_at(
                              combat->transport_info_index),
                          0x8Au);
            snprintf(line, sizeof(line), "%d REMAINING",
                     remaining > 0 ? remaining : 0);
            yt2_text_draw(combat->surface, 241, 96, line, 0x0Fu);
            yt2_text_draw(combat->surface, 241, 102, "USES TODAY.", 0x0Fu);
        }
    }
    if (combat->chest_side_panel_lines > 0u) {
        chest_side_panel_paint(combat);
    }
    if (!combat->chest_open && !combat->chest_prompt &&
        !combat->chest_paint_stale) {
        /* B1 keeps no side panel text across gathers (fn_135B2's
           fn_06EA4 wipes it for the names): a gather consumes
           the pending lines instead of resurrecting them over
           the next repaint. Stale/modal repaints retain them. */
        combat->chest_side_panel_lines = 0u;
    }
    combat->chest_side_panel_compass = 0u;
    combat->chest_compass_fresh = 0u;
    combat->chest_paint_stale = 0u;
    if (combat->sheet_open != 0u || combat->pack_open != 0u) {
        /* Gather repaints tear the held sheet/pack panes (the room
           render + panel paints run over them); retain repaints
           them whole like the idle stale path does. */
        yt2_combat_sheet_retain(combat);
    }
    if (combat->lore_open) {
        /* Lore backdrop/text paint last, over any held panes. */
        combat_lore_paint(combat);
    }
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

int yt2_combat_repaint(yt2_combat *combat, yt2_room_present_fn present,
                       void *context)
{
    return combat_repaint_impl(combat, present, context, 1);
}

int yt2_combat_repaint_keep_portraits(yt2_combat *combat,
                                      yt2_room_present_fn present,
                                      void *context)
{
    return combat_repaint_impl(combat, present, context, 0);
}

/*
 * Chest UI (SPACE search/open/loot/close). Decoded against the C/D
 * matrix prefixes; table coordinates below are the B1 DGROUP tables
 * (0x5ABC regions, 0x63CE loot cells, 0x6372 quick access cells, 0x61C8
 * portraits), read-only in the binary.
 */

/* fn_0D1DE box: x0 <= x <= x1, y0 <= y <= y1 (inclusive). */
typedef struct combat_box {
    int x0;
    int x1;
    int y0;
    int y1;
    unsigned int id;
} combat_box;

/* Modal regions (0x5ABC): 1 viewport, 2 quick access pane, 3 icon row,
   4 compass/message, 5 loot grid, 6 bottom strip. */
static const combat_box chest_regions[] = {
    {8, 231, 8, 143, 1},
    {240, 311, 8, 63, 2},
    {239, 311, 67, 82, 3},
    {240, 312, 96, 156, 4},
    {240, 312, 160, 194, 5},
    {0, 232, 144, 199, 6},
};

/* Side-panel message rows (0x5D64): transport rows 1..5. */
static const combat_box chest_message_rows[] = {
    {240, 311, 96, 101, 1}, {240, 311, 102, 107, 2},
    {240, 311, 108, 113, 3}, {240, 311, 114, 119, 4},
    {240, 311, 120, 125, 5},
};

/* Loot cells (0x63CE): 4x2, ids 1..8. */
static const combat_box chest_loot_cells[] = {
    {241, 257, 160, 176, 1},
    {259, 275, 160, 176, 2},
    {277, 293, 160, 176, 3},
    {295, 311, 160, 176, 4},
    {241, 257, 179, 195, 5},
    {259, 275, 179, 195, 6},
    {277, 293, 179, 195, 7},
    {295, 311, 179, 195, 8},
};

/* Arrow buttons (0x6420): turn/step/turn, strafe/back/strafe. */
static const combat_box chest_arrows[] = {
    {246, 261, 161, 177, 1},
    {268, 284, 161, 177, 2},
    {291, 307, 161, 177, 3},
    {246, 261, 178, 194, 4},
    {268, 284, 178, 194, 5},
    {291, 307, 178, 194, 6},
};

/* Formal left-click regions (0x669E): viewport, quick access grid, icon
   row, extended side panel, dead arrows box (region 4 contains it and
   fn_0D1DE takes the first match), bottom strip. */
static const combat_box formal_regions[] = {
    {8, 231, 8, 143, 1},
    {240, 311, 8, 63, 2},
    {239, 311, 67, 82, 3},
    {240, 313, 86, 195, 4},
    {240, 312, 160, 194, 5},
    {0, 232, 144, 199, 6},
};

/* Verb buttons (0x5B2E boxes, shared row): explore bow S, spell
   cast, ZZZ rest, disk menu; formal swords A, spell, ZZZ, disk. */
static const combat_box formal_verbs[] = {
    {239, 254, 67, 82, 1},
    {258, 273, 67, 82, 2},
    {277, 292, 67, 82, 3},
    {296, 311, 67, 82, 4},
};

/* Engaged target rows (0x6606): name cell + four status cells per
   record (ids 1-5, 6-10, 11-15). */
static const combat_box formal_side_panel[] = {
    {240, 313, 86, 98, 1},
    {240, 286, 99, 107, 2},
    {287, 295, 99, 107, 3},
    {296, 304, 99, 107, 4},
    {305, 313, 99, 107, 5},
    {240, 313, 122, 134, 6},
    {240, 286, 135, 143, 7},
    {287, 295, 135, 143, 8},
    {296, 304, 135, 143, 9},
    {305, 313, 135, 143, 10},
    {240, 313, 158, 170, 11},
    {240, 286, 171, 179, 12},
    {287, 295, 171, 179, 13},
    {296, 304, 171, 179, 14},
    {305, 313, 171, 179, 15},
};

/* Quick access cells (0x6372): 3x3, ids 1..9 (row 0 currencies). */
static const combat_box quick_access_cells[] = {
    {249, 264, 10, 26, 1},
    {268, 283, 10, 26, 2},
    {287, 302, 10, 26, 3},
    {249, 264, 28, 43, 4},
    {268, 283, 28, 43, 5},
    {287, 302, 28, 43, 6},
    {249, 264, 46, 61, 7},
    {268, 283, 46, 61, 8},
    {287, 302, 46, 61, 9},
};

/* Portraits (0x61C8): ids 1/11/21/31 pick members 1..4. */
static const combat_box chest_portraits[] = {
    {8, 39, 148, 179, 1},
    {66, 96, 148, 179, 11},
    {124, 154, 148, 179, 21},
    {182, 212, 148, 179, 31},
};

/* Chest texts (DGROUP 0x7Bxx string table). */
#define CHEST_TEXT_NOTHING "NOTHING HERE"
#define CHEST_TEXT_OPEN0 "WHO WILL"
#define CHEST_TEXT_OPEN1 "OPEN?"
#define CHEST_TEXT_SEARCH1 "SEARCH?"
#define CHEST_TEXT_TRAP "TRAP "
#define CHEST_TEXT_DEFEATED "DEFEATED"
#define CHEST_TEXT_LOCKED "LOCKED"
#define CHEST_TEXT_NOT_LOCKED "NOT LOCKED"
#define CHEST_TEXT_BUT_TRAPPED "BUT TRAPPED"
#define CHEST_TEXT_LOCKED_AND "LOCKED AND"
#define CHEST_TEXT_TRAPPED "TRAPPED"
#define CHEST_TEXT_MAGICALLY "MAGICALLY"
#define CHEST_TEXT_REQUIRES "REQUIRES"
#define CHEST_TEXT_SPECIAL_KEY "SPECIAL KEY"

/* Side panel paint position and colors (v_50E6/v_50FE/v_0CC6). */
#define CHEST_SIDE_PANEL_X 240
#define CHEST_SIDE_PANEL_Y 96
#define CHEST_SIDE_PANEL_COLOR 0x8Au
#define CHEST_SIDE_PANEL_VALUE_COLOR 0x0Fu

static unsigned int chest_hit(const combat_box *boxes, unsigned int count,
                              int x, int y)
{
    for (unsigned int i = 0u; i < count; i++) {
        if (x >= boxes[i].x0 && x <= boxes[i].x1 &&
            y >= boxes[i].y0 && y <= boxes[i].y1) {
            return boxes[i].id;
        }
    }
    return 0u;
}

static uint16_t chest_read16(const uint8_t *bytes)
{
    return (uint16_t)((uint16_t)bytes[0] | ((uint16_t)bytes[1] << 8));
}

static uint16_t chest_def_flag(const uint8_t *def)
{
    return chest_read16(def + 12);
}

static uint16_t chest_def_icon(const uint8_t *def)
{
    return chest_read16(def + 8);
}

static uint16_t chest_def_weight(const uint8_t *def)
{
    return chest_read16(def + 10);
}

/* sub_11A93: interactable triple at (x, y), or id 0 for miss. */
static int chest_triple_at(yt2_combat *combat, unsigned int x, unsigned int y,
                           uint16_t *w1, uint16_t *w2)
{
    const uint8_t *bytes;
    size_t size;
    size_t ptr;
    size_t at;

    if (x < 0x28u || x > 0x2F7u || y < 0x18u || y > 0x77u) {
        return 0;
    }
    bytes = combat->world->bytes;
    size = combat->world->size;
    if (bytes == NULL ||
        size < YT2_CHEST_SEARCH_OFFSET + (size_t)(x - 0x28u) * 2u + 2u) {
        return 0;
    }
    ptr = (size_t)chest_read16(bytes + YT2_CHEST_SEARCH_OFFSET +
                               (size_t)(x - 0x28u) * 2u);
    at = YT2_CHEST_SEARCH_OFFSET + ptr;
    for (;;) {
        uint16_t ey;
        uint16_t ew1;
        uint16_t ew2;

        if (at + 6u > size) {
            return 0;
        }
        ey = chest_read16(bytes + at);
        ew1 = chest_read16(bytes + at + 2u);
        ew2 = chest_read16(bytes + at + 4u);
        if (ey == 0xFFFFu || y < ey) {
            return 0;
        }
        if (y == ey) {
            *w1 = ew1;
            *w2 = ew2;
            return 1;
        }
        at += 6u;
    }
}

/* fn_11A11: search the party cell, then the faced cell. Returns
   1/2 for a hit (v_50CC), 0 for miss. */
static unsigned int chest_search(yt2_combat *combat, uint16_t *w1,
                                 uint16_t *w2)
{
    yt2_party *party = combat->room->party;
    unsigned int x = party->x;
    unsigned int y = party->y;

    if (chest_triple_at(combat, x, y, w1, w2)) {
        return 1u;
    }
    if ((party->facing & 0x8000u) != 0u) {
        y--;
    } else if ((party->facing & 0x4000u) != 0u) {
        y++;
    } else if ((party->facing & 0x2000u) != 0u) {
        x--;
    } else {
        x++;
    }
    if (chest_triple_at(combat, x, y, w1, w2)) {
        return 2u;
    }
    return 0u;
}

/* fn_07727: load chest record w2 (1-based) and its taken mask. */
static int chest_load(yt2_combat *combat, uint16_t id)
{
    const uint8_t *bytes;
    size_t size;
    size_t at;
    uint16_t index;

    if (id == 0u) {
        return YT2_STATUS_ERROR;
    }
    index = (uint16_t)(id - 1u);
    bytes = combat->world->bytes;
    size = combat->world->size;
    at = YT2_CHEST_RECORDS_OFFSET + (size_t)index * YT2_CHEST_RECORD_SIZE;
    if (bytes == NULL || at + YT2_CHEST_RECORD_SIZE > size) {
        return YT2_STATUS_ERROR;
    }
    memcpy(combat->chest_record, bytes + at, YT2_CHEST_RECORD_SIZE);
    combat->chest_index = index;
    /* Taken read (index) then unlock read (index/8): last wins. */
    combat->chest_save_index = (uint16_t)(index / 8u);
    combat->chest_taken = 0u;
    if (combat->save != NULL && combat->save->bytes != NULL &&
        YT2_CHEST_TAKEN_OFFSET + (size_t)index < combat->save->size) {
        combat->chest_taken =
            combat->save->bytes[YT2_CHEST_TAKEN_OFFSET + (size_t)index];
    }
    return YT2_STATUS_OK;
}

/* sub_07A66: stage the 8 loot slots (taken-gated, MSB first). */
static void chest_stage(yt2_combat *combat)
{
    uint16_t bits = combat->chest_taken;
    unsigned int slot;

    for (slot = 0u; slot < YT2_CHEST_SLOTS; slot++) {
        uint16_t id;
        const uint8_t *def;
        const uint8_t *row;

        combat->chest_staging[slot].id = 0u;
        combat->chest_staging[slot].count = 0u;
        bits <<= 1;
        if ((bits & 0x100u) != 0u) {
            continue;
        }
        id = chest_read16(combat->chest_record + 4u + slot * 2u);
        if (id == 0u) {
            continue;
        }
        combat->chest_staging[slot].id = id;
        if (id == 1u) {
            combat->chest_staging[slot].count =
                chest_read16(combat->chest_record + 0x14u);
        } else if (id == 2u) {
            combat->chest_staging[slot].count =
                chest_read16(combat->chest_record + 0x16u);
        } else if (id == 3u) {
            combat->chest_staging[slot].count =
                chest_read16(combat->chest_record + 0x18u);
        } else if (combat_item(combat, id, &def, &row) == YT2_STATUS_OK &&
                   row != NULL && (chest_def_flag(def) & 0x100u) != 0u) {
            uint16_t sub = chest_read16(row + 2u);

            /* fn_02262's 0x100-selected row: [bx+2]&1 keeps [bx+4]. */
            if ((sub & 1u) != 0u) {
                combat->chest_staging[slot].count =
                    chest_read16(row + 4u);
            }
        }
    }
}

/* Fill a surface rect (fn_06EA4/sub_07342 0x0404 clears). */
static void chest_fill(yt2_combat *combat, int x, int y, int w, int h)
{
    yt2_surface *surface = combat->surface;

    for (int row = 0u; row < h; row++) {
        for (int col = 0u; col < w; col++) {
            int px = x + col;
            int py = y + row;

            if (px >= 0 && py >= 0 && (unsigned int)px < surface->width &&
                (unsigned int)py < surface->height) {
                surface->pixels[(size_t)py * surface->stride + (size_t)px] =
                    4u;
            }
        }
    }
}

/* Side panel clear (rows 96+) with the optional compass row. B1 splits
   this across fn_06EA4 (v_505E bit 0x100 gate) and fn_06F86 (VGA
   direct); B2's single surface takes the per-action flag. */
static void chest_side_panel_clear(yt2_combat *combat, int compass)
{
    if (compass) {
        chest_fill(combat, 241, 87, 72, 6);
    }
    chest_fill(combat, 240, 96, 72, 60);
    combat->room->f5062 &= (uint16_t)~0x1000u;
}

/* Paint the staged side panel lines (prompt/take/trap/currency). */
static void chest_side_panel_paint(yt2_combat *combat)
{
    yt2_surface *surface = combat->surface;

    chest_side_panel_clear(combat, combat->chest_side_panel_compass);
    for (unsigned int i = 0u; i < combat->chest_side_panel_lines; i++) {
        yt2_text_draw(surface, CHEST_SIDE_PANEL_X, combat->chest_side_panel_row[i],
                      combat->chest_side_panel[i], combat->chest_side_panel_color[i]);
        if (combat->chest_side_panel_num_color[i] != 0u &&
            combat->chest_side_panel[i][0] != 0) {
            char first[2] = {combat->chest_side_panel[i][0], 0};
            yt2_text_draw(surface, CHEST_SIDE_PANEL_X,
                          combat->chest_side_panel_row[i], first,
                          combat->chest_side_panel_num_color[i]);
        }
    }
}

/*
 * Member inspect pages (fn_16044 over the bottom strip, keys 1-4,
 * formal F-keys via sub_09A1D). Strip cells 0-2 open afflictions,
 * 3 training, 4 protections, 5 transports, 6 stats; keys always
 * open stats. Pages are painted pixels only: the next repaint wipes
 * them, exactly like vanilla (no page state anywhere).
 */
#define MEMBER_PAGE_X 241
#define MEMBER_PAGE_NAME_Y 87
#define MEMBER_PAGE_TITLE_Y 96
#define MEMBER_PAGE_ROW_Y 102
#define MEMBER_PAGE_TRAIN_VALUE_X 283
#define MEMBER_PAGE_PROT_VALUE_X 295

/* fn_08070 + fn_15A06: thousands comma, then spaces stripped. */
static void member_commas(uint16_t value, char *out)
{
    unsigned int digits[5];
    unsigned int pos = 0u;
    unsigned int i;

    digits[0] = value / 10000u;
    digits[1] = (value / 1000u) % 10u;
    digits[2] = (value / 100u) % 10u;
    digits[3] = (value / 10u) % 10u;
    digits[4] = value % 10u;
    /* Leading-zero suppression with one thousands comma. */
    for (i = 0u; i < 5u; i++) {
        unsigned int place = 1u;

        if (i == 0u) {
            place = 10000u;
        } else if (i == 1u) {
            place = 1000u;
        } else if (i == 2u) {
            place = 100u;
        } else if (i == 3u) {
            place = 10u;
        }
        if (i == 2u && value >= 1000u) {
            out[pos++] = ',';
        }
        if (value >= place || i == 4u) {
            out[pos++] = (char)('0' + digits[i]);
        }
    }
    out[pos] = '\0';
}

/* fn_08070 + fn_15A22: plain digits, no comma. */
static void member_plain(uint16_t value, char *out)
{
    unsigned int divisor = 10000u;
    unsigned int pos = 0u;
    int started = 0;

    while (divisor > 0u) {
        unsigned int digit = (value / divisor) % 10u;

        if (digit != 0u || started || divisor == 1u) {
            out[pos++] = (char)('0' + digit);
            started = 1;
        }
        divisor /= 10u;
    }
    out[pos] = '\0';
}

/* fn_062EE with v_0C46 = 1: decimal point before the last digit
   (tenths; small values keep vanilla's leading dot: ".5"). */
static void member_tenths(uint16_t value, char *out)
{
    char plain[8];
    unsigned int len = 0u;

    member_plain(value, plain);
    while (plain[len] != '\0') {
        len++;
    }
    for (unsigned int i = 0u; i < len; i++) {
        out[i + 1u] = plain[i];
    }
    out[len + 1u] = '\0';
    out[0] = '.';
    /* Shift the dot left past all but the last digit. */
    for (unsigned int i = 0u; i < len - 1u; i++) {
        out[i] = out[i + 1u];
    }
    out[len - 1u] = '.';
}

/* sub_1636E: cur/max pair joined with "/". */
static void member_pair(uint16_t cur, uint16_t max, int decimal, char *out)
{
    char first[8];
    char second[8];
    unsigned int pos = 0u;

    if (decimal) {
        member_tenths(cur, first);
        member_tenths(max, second);
    } else {
        member_commas(cur, first);
        member_commas(max, second);
    }
    for (unsigned int i = 0u; first[i] != '\0'; i++) {
        out[pos++] = first[i];
    }
    out[pos++] = '/';
    for (unsigned int i = 0u; second[i] != '\0'; i++) {
        out[pos++] = second[i];
    }
    out[pos] = '\0';
}

/* sub_163E1: the member name at (241,87). Vanilla also prints a
   12-space blank first; the side panel pre-clear makes it a no-op. */
static void member_header(yt2_combat *combat, const yt2_character *member)
{
    yt2_text_draw(combat->surface, MEMBER_PAGE_X, MEMBER_PAGE_NAME_Y,
                  member->name, 0x8Au);
}

/* sub_16292: status-bit afflictions, display order. */
static void member_afflictions(yt2_combat *combat,
                               const yt2_character *member)
{
    static const struct {
        uint16_t bit;
        const char *label;
    } rows[] = {
        {0x2000u, "DISEASED"}, {0x4000u, "POISONED"}, {0x8000u, "SICK"},
        {0x0400u, "STONED"}, {0x0800u, "FROZEN"}, {0x1000u, "PARALYZED"},
        {0x0080u, "CURSED"}, {0x0100u, "HEXED"}, {0x0200u, "JINXED"},
    };
    yt2_surface *surface = combat->surface;
    int y = MEMBER_PAGE_ROW_Y;

    member_header(combat, member);
    yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_TITLE_Y, "AFFLICTIONS:",
                  0xAAu);
    if ((member->status & 0xFF80u) == 0u) {
        yt2_text_draw(surface, MEMBER_PAGE_X, y, "NONE", 0x0Fu);
        return;
    }
    for (unsigned int i = 0u;
         i < sizeof(rows) / sizeof(rows[0]); i++) {
        if ((member->status & rows[i].bit) != 0u) {
            yt2_text_draw(surface, MEMBER_PAGE_X, y, rows[i].label, 0x0Fu);
            y += 6;
        }
    }
}

/* fn_16171: current and ready-for levels. */
static void member_training(yt2_combat *combat, const yt2_character *member)
{
    yt2_surface *surface = combat->surface;
    char number[8];

    member_header(combat, member);
    yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_TITLE_Y, "TRAINING:",
                  0xAAu);
    yt2_text_draw(surface, MEMBER_PAGE_X, 102, "CURRENTLY", 0x8Au);
    yt2_text_draw(surface, MEMBER_PAGE_X, 108, "LEVEL", 0x8Au);
    member_plain(member->level, number);
    yt2_text_draw(surface, MEMBER_PAGE_TRAIN_VALUE_X, 108, number, 0x8Au);
    if (member->ready != 0u) {
        yt2_text_draw(surface, MEMBER_PAGE_X, 114, "READY FOR", 0x0Fu);
        yt2_text_draw(surface, MEMBER_PAGE_X, 120, "LEVEL", 0x0Fu);
        member_plain(member->ready, number);
        yt2_text_draw(surface, MEMBER_PAGE_TRAIN_VALUE_X, 120, number,
                      0x0Fu);
    }
}

/* sub_164DD: nine buff counters beside their names. */
static void member_protections(yt2_combat *combat,
                               const yt2_character *member)
{
    static const char *names[9] = {
        "DISEASE", "POISON", "SICKNESS", "STONING", "FROZEN", "PARALYZE",
        "CURSING", "HEXING", "JINXING",
    };
    yt2_surface *surface = combat->surface;

    member_header(combat, member);
    yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_TITLE_Y, "PROTECTIONS:",
                  0xAAu);
    for (unsigned int i = 0u; i < 9u; i++) {
        char number[8];

        yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_ROW_Y + (int)i * 6,
                      names[i], 0x0Fu);
        member_plain(member->buffs[i], number);
        yt2_text_draw(surface, MEMBER_PAGE_PROT_VALUE_X,
                      MEMBER_PAGE_ROW_Y + (int)i * 6, number, 0x0Fu);
    }
}

/*
 * fn_1620A: owned rides from the +0xB4 mask (bits 15..12 gate rows
 * 1..4). The 0x77CC table holds the names, uses (+0x16) and time
 * flags (+0x18 bit 0 anytime-at-night, bit 1 anytime-by-day);
 * v_94F1 0x1A4..0x474 is day. An exhausted counter greys the row.
 * Vanilla also sets f5062 bit 0x1000 here (the quick-access-open flag).
 */
static void member_transports(yt2_combat *combat, const yt2_character *member)
{
    static const struct {
        const char *name;
        uint16_t uses;
        uint16_t flags;
    } rides[4] = {
        {"PEGASUS", 1u, 3u},
        {"GIANT EAGLE", 2u, 3u},
        /* DGROUP 77CC spells it "@FLYING RUG"; B1's text painter
           consumes the leading '@' with no advance (verified
           against executable B1's transports page). */
        {"FLYING RUG", 4u, 2u},
        {"MAGIC DRAGON", 4u, 1u},
    };
    yt2_surface *surface = combat->surface;
    yt2_room *room = combat->room;
    uint16_t mask = member->icon_sel;
    int y = MEMBER_PAGE_ROW_Y;

    if (mask == 0u) {
        /* B1 returns before the header on an empty mask: the
           cleared side panel stays fully blank. */
        return;
    }
    member_header(combat, member);
    yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_TITLE_Y, "TRANSPORTS:",
                  0xAAu);
    for (unsigned int i = 0u; i < 4u; i++) {
        uint8_t color = 0x0Fu;

        if (((mask >> (15u - i)) & 1u) == 0u) {
            continue;
        }
        if (member->transport[i] >= rides[i].uses) {
            color = 7u;
        } else if (room->shade_scene < 0x1A4u ||
                   room->shade_scene > 0x474u) {
            if ((rides[i].flags & 1u) == 0u) {
                color = 7u;
            }
        } else if ((rides[i].flags & 2u) == 0u) {
            color = 7u;
        }
        yt2_text_draw(surface, MEMBER_PAGE_X, y, rides[i].name, color);
        y += 6;
    }
    room->f5062 |= 0x1000u;
}

/* sub_16420: health/magic/weight labels with their cur/max pairs
   in the same side panel column (B1 never moves x off 241; 0x0F is the
   ink, not the column). */
static void member_stats(yt2_combat *combat, const yt2_character *member)
{
    yt2_surface *surface = combat->surface;
    char pair[24];

    member_header(combat, member);
    yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_TITLE_Y, "HEALTH:",
                  member->current.combat.hit_points >
                          member->maximum.combat.hit_points
                      ? 0x5Bu
                      : 0x59u);
    yt2_text_draw(surface, MEMBER_PAGE_X, 114, "MAGIC:",
                  member->current.combat.magic_points >
                          member->maximum.combat.magic_points
                      ? 0xCCu
                      : 0xCAu);
    yt2_text_draw(surface, MEMBER_PAGE_X, 132, "WEIGHT:",
                  member->current.combat.carry_capacity >
                          member->maximum.combat.carry_capacity
                      ? 0x88u
                      : 0x86u);
    if ((member->status & 0x40u) != 0u) {
        yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_ROW_Y, "DEAD",
                      0x0Fu);
    } else {
        member_pair(member->current.combat.hit_points,
                    member->maximum.combat.hit_points, 0, pair);
        yt2_text_draw(surface, MEMBER_PAGE_X, MEMBER_PAGE_ROW_Y, pair,
                      0x0Fu);
    }
    member_pair(member->current.combat.magic_points,
                member->maximum.combat.magic_points, 0, pair);
    yt2_text_draw(surface, MEMBER_PAGE_X, 120, pair, 0x0Fu);
    member_pair(member->carried_weight,
                member->current.combat.carry_capacity, 1, pair);
    yt2_text_draw(surface, MEMBER_PAGE_X, 138, pair, 0x0Fu);
}

/*
 * fn_16044 page dispatch (0 afflictions, 1 training, 2
 * protections, 3 transports, 4 stats) for assigned member 1..4.
 * Unassigned members are a silent no-op; anything else paints and
 * presents with no repaint (the next repaint wipes the page).
 */
static int combat_member_page(yt2_combat *combat, unsigned int member,
                              unsigned int page,
                              yt2_room_present_fn present, void *context,
                              int key)
{
    yt2_room *room;
    yt2_character *character;
    unsigned int slot;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    if (member == 0u || member > 4u || page > 4u) {
        return YT2_STATUS_OK;
    }
    slot = room->party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    character = &room->party->roster[slot - 1u];
    /* fn_06EA4 side panel prep. The key path pre-sets v_505E bit
       0x100, so it always wipes; the mouse path consumes the
       bit first and skips the wipe when clear (painting over
       the stale row like B1). Either way the bit ends set.
       The explore arm clears the name row and rows 96+, the
       formal arm clears x 240-312, y 86-194. */
    if (key || (room->f505e & 0x100u) != 0u) {
        if ((room->f5064 & 0x1000u) != 0u) {
            chest_fill(combat, 240, 86, 73, 109);
            room->f5062 &= (uint16_t)~0x1000u;
        } else {
            chest_side_panel_clear(combat, 1);
        }
        room->f505e &= (uint16_t)~0x100u;
    }
    room->f505e |= 0x100u;
    if (page == 0u) {
        member_afflictions(combat, character);
    } else if (page == 1u) {
        member_training(combat, character);
    } else if (page == 2u) {
        member_protections(combat, character);
    } else if (page == 3u) {
        member_transports(combat, character);
    } else {
        member_stats(combat, character);
    }
    /* Pages are silent (B1's SFX 9 is a countdown blip gated
       on v_5064 bit 0x40, never set by the page paints). */
    combat->member_page = 1;
    combat->member_page_member = member;
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

/* sub_09855: current value, tan when buffed past max. */
static void sheet_pair(yt2_combat *combat, int x, int y, uint16_t cur,
                       uint16_t max, uint8_t plain, uint8_t buffed)
{
    char number[8];

    member_plain(cur, number);
    yt2_text_draw(combat->surface, x, y, number,
                  cur > max ? buffed : plain);
}

/*
 * sub_0987F: the stat sheet, bare current values over the scene (no
 * labels, no backdrop): 6 attributes, battle acc/dam/absorption,
 * 8+5 skills in three columns. Rows past max print tan; the last
 * five skill rows print the highlight pair when this member holds
 * the party highlight slot.
 */
static void combat_paint_sheet(yt2_combat *combat,
                               const yt2_character *member,
                               unsigned int slot)
{
    static const unsigned int skill_x[2] = {116, 203};
    const uint16_t *cur = (const uint16_t *)&member->current;
    const uint16_t *max = (const uint16_t *)&member->maximum;
    yt2_party *party = combat->room->party;
    unsigned int i;

    /* Attributes: strength..charisma are the first six words. */
    for (i = 0u; i < 6u; i++) {
        sheet_pair(combat, 42, 37 + (int)i * 10, cur[i], max[i], 0x0Fu,
                   0x8Au);
    }
    /* Battle accuracy/damage/absorption (+0x4C words 8..10). */
    for (i = 0u; i < 3u; i++) {
        sheet_pair(combat, 42, 99 + (int)i * 10, cur[8u + i],
                   max[8u + i], 0x0Fu, 0x8Au);
    }
    /* Skills 0..7 at x 116, 8..12 at x 203 (+0x58/+0x68 words). */
    for (i = 0u; i < 13u; i++) {
        unsigned int col = i < 8u ? 0u : 1u;
        int y = 43 + (int)(i < 8u ? i : i - 8u) * 10;
        uint8_t plain = 0x0Fu;
        uint8_t buffed = 0x8Au;

        if (col == 1u && party->active[i - 8u] == (uint16_t)slot) {
            plain = 0xCBu;
            buffed = 0x9Bu;
        }
        sheet_pair(combat, (int)skill_x[col], y, cur[14u + i],
                   max[14u + i], plain, buffed);
    }
}

/*
 * sub_09A1D panel: the opaque working-set picture at (15,23)
 * plus the title row (class name, level, experience, all
 * 0x0F). Labels (LEVEL/DM/CLOSE/stats) ride in the art.
 */
static void combat_paint_sheet_panel(yt2_combat *combat,
                                     const yt2_character *member)
{
    uint8_t xp[4];
    char number[24];

    yt2_surface_blit(combat->surface, YT2_SHEET_ART_X, YT2_SHEET_ART_Y,
                     &yt2_sheet_art[0][0], YT2_SHEET_ART_W,
                     YT2_SHEET_ART_H);
    yt2_text_draw(combat->surface, 20, 27,
                  yt2_class_sheet_name((unsigned int)member->class_id),
                  0x0Fu);
    sheet_pair(combat, 122, 27, member->level, member->level, 0x0Fu, 0x8Au);
    /* fn_09C46 reads the BCD bytes in file order (most
       significant first). */
    xp[0] = (uint8_t)(member->experience & 0xFFu);
    xp[1] = (uint8_t)((member->experience >> 8) & 0xFFu);
    xp[2] = (uint8_t)((member->experience >> 16) & 0xFFu);
    xp[3] = (uint8_t)((member->experience >> 24) & 0xFFu);
    combat_bcd_format(xp, number, sizeof(number));
    yt2_text_draw(combat->surface, 160, 27, number, 0x0Fu);
}

/*
 * fn_09619 open/switch (loc_0969F): side panel stats plus the sheet
 * numbers plus the member border. Unassigned members are silent.
 */
static int combat_sheet_open(yt2_combat *combat, unsigned int member,
                             yt2_room_present_fn present, void *context)
{
    yt2_room *room;
    unsigned int slot;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    if (member == 0u || member > 4u) {
        return YT2_STATUS_OK;
    }
    slot = room->party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    combat_sfx(combat, 2u);
    if (combat_member_page(combat, member, 4u, NULL, NULL, 1) !=
        YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    combat_paint_sheet_panel(combat, &room->party->roster[slot - 1u]);
    combat_paint_sheet(combat, &room->party->roster[slot - 1u], slot);
    /* fn_171AE repaints the portraits (erasing the old border)
       before the new one. */
    yt2_room_paint_portraits(room->party, combat->pictures,
                             combat->surface);
    combat_paint_highlight_at(combat, member - 1u);
    combat->sheet_open = member;
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

/* fn_076AC: "$" plus the gold purse at (241,87), gated on f5060 bit
   0x80 (the dialogue-open bit fn_0C956 sets); sets v_505E&0x100. */
static void combat_gold_paint(yt2_combat *combat)
{
    char purse[24];

    if (combat->room == NULL || combat->room->party == NULL ||
        (combat->room->f5060 & 0x80u) == 0u) {
        return;
    }
    combat->room->f505e |= 0x100u;
    combat_bcd_format(combat->room->party->gold, purse, sizeof(purse));
    /* fn_076AC draws opaque (v_0B26 = 0) over a wiped line: erase
       the full purse row first so a shorter amount (982 over
       1,000) leaves no trailing glyph pixels. */
    chest_fill(combat, 241, 87, 72, 6);
    yt2_text_draw_opaque(combat->surface, 241, 87, "$", 0x8Au, 0x04u);
    yt2_text_draw_opaque(combat->surface, 247, 87, purse, 0x8Au, 0x04u);
}

/* loc_097D8: close the sheet (numbers stay stale, like vanilla). */
static int combat_sheet_close(yt2_combat *combat,
                              yt2_room_present_fn present, void *context)
{
    yt2_room *room;

    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    combat_sfx(combat, 2u);
    yt2_room_paint_portraits(room->party, combat->pictures,
                             combat->surface);
    combat_gold_paint(combat);
    combat->sheet_open = 0u;
    if (combat->pack_open != 0u) {
        unsigned int i;

        /* Nested sheet: restore the stashed viewport (B1
           sub_092C2), then repaint the held panes. */
        pack_backdrop_blit(combat, 8, 8, 224u, 136u);
        for (i = 1u; i <= 4u; i++) {
            if ((combat->pack_open & (0x4000u >> (i - 1u))) != 0u) {
                pack_paint_member(combat, i);
            }
        }
    } else {
        /* The caller erases the panel with a stale viewport
           repaint (B1's fn_10E6A tail); the side panel keeps the
           stale page, the compass row stays untouched. */
        int no_compass = room->no_compass;

        room->no_compass = 1;
        yt2_room_render_stale(room, combat->surface);
        room->no_compass = no_compass;
    }
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

/* loc_097FA: toggle a party highlight for this member, if fit. */
static int combat_sheet_toggle(yt2_combat *combat, unsigned int hl,
                               yt2_room_present_fn present, void *context)
{
    yt2_room *room;
    yt2_character *member;
    unsigned int slot;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    if (combat->sheet_open == 0u || combat->sheet_open > 4u || hl > 4u) {
        return YT2_STATUS_OK;
    }
    slot = room->party->assigned[combat->sheet_open - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    member = &room->party->roster[slot - 1u];
    if ((member->status & 0x1C40u) != 0u) {
        /* fn_0A692 buzz (the cursor flash is presentation). */
        combat_sfx(combat, 3u);
        return YT2_STATUS_OK;
    }
    room->party->active[hl] =
        room->party->active[hl] == (uint16_t)slot ? 0u : (uint16_t)slot;
    combat_paint_sheet(combat, member, slot);
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

/* Sheet click boxes (DGROUP:0x6334): 1 close, 2..6 highlights. */
static const combat_box sheet_boxes[] = {
    {164, 197, 112, 121, 1},
    {138, 220, 42, 48, 2},
    {138, 220, 52, 58, 3},
    {138, 220, 62, 68, 4},
    {138, 220, 72, 78, 5},
    {138, 220, 82, 88, 6},
};

static int combat_sheet_click(yt2_combat *combat, int x, int y, int right,
                              yt2_room_present_fn present, void *context)
{
    unsigned int hit;
    unsigned int member;
    unsigned int cell;

    if (right) {
        return combat_sheet_close(combat, present, context);
    }
    hit = chest_hit(sheet_boxes, 6u, x, y);
    if (hit == 1u) {
        return combat_sheet_close(combat, present, context);
    }
    if (hit >= 2u && hit <= 6u) {
        return combat_sheet_toggle(combat, hit - 2u, present, context);
    }
    /* Portrait clicks switch the sheet member (cells re-poll). */
    {
        static const combat_box portraits[] = {
            {8, 39, 148, 179, 1},
            {66, 96, 148, 179, 2},
            {124, 154, 148, 179, 3},
            {182, 212, 148, 179, 4},
        };

        (void)cell;
        member = chest_hit(portraits, 4u, x, y);
    }
    if (member >= 1u && member <= 4u) {
        return combat_sheet_open(combat, member, present, context);
    }
    return YT2_STATUS_OK;
}

/* Pack member panes (DGROUP:0x630A, viewport quarters). */
static const combat_box pack_panes[] = {
    {8, 63, 8, 143, 1},
    {64, 119, 8, 143, 2},
    {120, 175, 8, 143, 3},
    {176, 231, 8, 143, 4},
};

/* Pack icon cells (DGROUP:0x60F4, pane-relative): 1-8 pack, 9 dead,
   10-15 equipment, 16-21 effects. */
/* Pane origins (v_5056/505A per picked member). */
static const int pack_origins[4][2] = {
    {8, 8}, {64, 8}, {120, 8}, {176, 8}
};

/* One group-8 item icon (sub_16CB7, transparent 0xFF). */
static void pack_icon(yt2_combat *combat, int x, int y, unsigned int pic)
{
    const yt2_picture_group *group;
    const uint8_t *data;

    group = yt2_pictures_group(combat->pictures, 8u);
    data = yt2_picture_data(combat->pictures, 8u, pic);
    if (group == NULL || data == NULL) {
        return;
    }
    yt2_surface_blit_transparent(combat->surface, x, y, data,
                                 group->width, group->height, 0xFFu);
}

/* One group-N icon for effects/portraits. */
static void pack_pic(yt2_combat *combat, int x, int y, unsigned int group_id,
                     unsigned int pic, int transparent)
{
    const yt2_picture_group *group;
    const uint8_t *data;

    group = yt2_pictures_group(combat->pictures, group_id);
    data = yt2_picture_data(combat->pictures, group_id, pic);
    if (group == NULL || data == NULL) {
        return;
    }
    if (transparent) {
        yt2_surface_blit_transparent(combat->surface, x, y, data,
                                     group->width, group->height, 0xFFu);
    } else {
        yt2_surface_blit(combat->surface, x, y, data, group->width,
                         group->height);
    }
}

/*
 * fn_1658F: one member pane (portrait, worn equipment, pack, effect
 * icons) at the pane origin. Container branches (0x17C/0x1A2/0x1C8)
 * paint staged store cells; equipment
 * 4-5 paint unconditionally (B1 gates them on the container bit,
 * same pixels when empty).
 */
static void combat_paint_pane(yt2_combat *combat,
                              const yt2_character *member, int ox, int oy)
{
    static const unsigned int equip_xy[6][2] = {
        {0, 64}, {40, 64}, {0, 103}, {40, 103}, {4, 95}, {44, 95}
    };
    static const unsigned int effect_xy[5][2] = {
        {12, 49}, {12, 72}, {12, 93}, {10, 104}, {12, 86}
    };
    const uint8_t *def;
    const uint8_t *row;
    unsigned int i;

    /* Portrait (group 6, index pic, opaque). */
    pack_pic(combat, ox, oy, 6u, member->portrait_index, 0);
    /* Worn equipment (group 8). A staged cell-11 bag paints its
       open variant (icon+1) over cell 11 instead (B1 sub_16D00);
       the bag itself stays hidden by the grid redirect. */
    for (i = 0u; i < YT2_EQUIPMENT_SLOTS; i++) {
        uint16_t icon;

        if (i == 1u && (member->flags & COMBAT_STAGE_CELL11) != 0u) {
            if (member->stage[2].id == 0u ||
                combat_item(combat, member->stage[2].id, &def,
                            &row) != YT2_STATUS_OK) {
                continue;
            }
            pack_icon(combat, ox + (int)equip_xy[i][0],
                      oy + (int)equip_xy[i][1],
                      (unsigned int)(chest_def_icon(def) + 1u));
            continue;
        }
        if (member->equipment[i].id == 0u) {
            continue;
        }
        if (combat_item(combat, member->equipment[i].id, &def, &row) !=
            YT2_STATUS_OK) {
            continue;
        }
        /* Cells 14/15 paint with v_5060 bit 0x8000 set, so flag
           0x400 selects the def+4 variant icon (B1 sub_16CB7). */
        icon = chest_def_icon(def);
        if (i >= 4u && (chest_def_flag(def) & 0x400u) != 0u) {
            icon = combat_read16(def + 4);
        }
        pack_icon(combat, ox + (int)equip_xy[i][0],
                  oy + (int)equip_xy[i][1], icon);
    }
    /* Sex icon over slot 3 when flagged. */
    if ((member->flags & 0x20u) != 0u) {
        pack_icon(combat, ox + 40, oy + 103,
                  member->sex == YT2_SEX_MALE ? 0x0Cu : 0x0Du);
    }
    /* Grid (group 8): staged container cells when a bag is open
       (17C > 1A2 > 1C8 by nonzero id), else the pack. Cell 9
       shows the open pack bag's variant icon (B1 sub_16D2B). */
    {
        const yt2_item *grid = member->pack;
        unsigned int s;

        for (s = 0u; s < YT2_CONTAINER_SLOTS; s++) {
            if (member->stage[s].id == 0u) {
                continue;
            }
            grid = member->stage[s].cells;
            /* Cell-11 bags indicate at cell 11, not cell 9. */
            if (s == 2u &&
                (member->flags & COMBAT_STAGE_CELL11) != 0u) {
                break;
            }
            if (combat_item(combat, member->stage[s].id, &def,
                            &row) == YT2_STATUS_OK) {
                pack_icon(combat, ox + 38, oy + 36,
                          (unsigned int)(chest_def_icon(def) + 1u));
            }
            break;
        }
        for (i = 0u; i < YT2_PACK_SLOTS; i++) {
            if (grid[i].id == 0u) {
                continue;
            }
            if (combat_item(combat, grid[i].id, &def, &row) !=
                YT2_STATUS_OK) {
                continue;
            }
            pack_icon(combat, ox + yt2_paperdoll_cells[i].x0,
                      oy + yt2_paperdoll_cells[i].y0,
                      chest_def_icon(def));
        }
    }
    /* Effects (group 7): B1 resolves through fn_02262's row gate
       (flags 0xE00/0xC000/0x100 pick the row, anything else paints
       nothing); the pic is row+4, +1 unless male. */
    for (i = 0u; i < YT2_EFFECT_SLOTS; i++) {
        const yt2_picture_group *group;
        const uint8_t *data;
        unsigned int pic;

        if (member->effects[i] == 0u) {
            continue;
        }
        if (combat_item(combat, member->effects[i], &def, &row) !=
            YT2_STATUS_OK) {
            continue;
        }
        if (row == NULL || (chest_def_flag(def) & 0xE700u) == 0u) {
            continue;
        }
        pic = chest_read16(row + 4u);
        if (member->sex != YT2_SEX_MALE) {
            pic++;
        }
        group = yt2_pictures_group(combat->pictures, 7u);
        data = yt2_picture_data(combat->pictures, 7u, pic);
        if (group == NULL || data == NULL) {
            continue;
        }
        yt2_surface_blit_transparent(combat->surface,
                                     ox + (int)effect_xy[i][0],
                                     oy + (int)effect_xy[i][1], data,
                                     group->width, group->height, 0xFFu);
    }
}

/* sub_091F9: paint one picked member's pane. */
static void pack_paint_member(yt2_combat *combat, unsigned int member)
{
    yt2_party *party = combat->room->party;
    unsigned int slot;

    if (member == 0u || member > 4u) {
        return;
    }
    slot = party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return;
    }
    combat_paint_pane(combat, &party->roster[slot - 1u],
                      pack_origins[member - 1u][0],
                      pack_origins[member - 1u][1]);
}

/* sub_092F2: stash the pack-entry viewport (x8-231/y8-143). */
static void pack_backdrop_snap(yt2_combat *combat)
{
    unsigned int y;

    for (y = 0u; y < 136u; y++) {
        memcpy(combat->pack_backdrop[y],
               combat->surface->pixels + (8u + y) * combat->surface->stride +
                   8u,
               224u);
    }
    combat->pack_backdrop_valid = 1;
}

/* sub_091AF/sub_092C2: restore a viewport rect from the stash. */
static void pack_backdrop_blit(yt2_combat *combat, int x0, int y0,
                               unsigned int w, unsigned int h)
{
    unsigned int y;

    if (!combat->pack_backdrop_valid) {
        return;
    }
    for (y = 0u; y < h; y++) {
        memcpy(combat->surface->pixels +
                   (unsigned int)(y0 + (int)y) * combat->surface->stride +
                   (unsigned int)x0,
               combat->pack_backdrop[y0 - 8 + (int)y] + (x0 - 8), w);
    }
}

/*
 * Pack UI open (fn_08668/fn_085CA + fn_08763 entry): the pool stages
 * into the shared grid, panes paint per picked member, the pack
 * pane paints. Single-member opens (right-press) paint just them.
 */
static int combat_pack_open(yt2_combat *combat, unsigned int member,
                            yt2_room_present_fn present, void *context)
{
    yt2_room *room;
    unsigned int i;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    if (combat->pack_open != 0u) {
        return YT2_STATUS_OK;
    }
    combat->pack_carried_valid = 0;
    if (member != 0u) {
        unsigned int slot;

        if (member > 4u) {
            return YT2_STATUS_OK;
        }
        slot = room->party->assigned[member - 1u];
        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            return YT2_STATUS_OK;
        }
        combat_sfx(combat, 1u);
        combat->pack_open = 0x4000u >> (member - 1u);
        combat->pack_current = member;
    } else {
        combat->pack_open = 0u;
        combat->pack_current = 0u;
        for (i = 1u; i <= 4u; i++) {
            unsigned int slot = room->party->assigned[i - 1u];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            combat->pack_open |= 0x4000u >> (i - 1u);
        }
        if (combat->pack_open == 0u) {
            return YT2_STATUS_OK;
        }
        /* fn_08668 plays SFX 1 for the all-panes open. */
        combat_sfx(combat, 1u);
    }
    for (i = 0u; i < YT2_POOL_SLOTS; i++) {
        combat->quick_access[i].id = room->party->pool[i].id;
        combat->quick_access[i].count = room->party->pool[i].count;
    }
    /* fn_1755C forces quick access exclusive (stash the panel bits). */
    combat->panel_saved_pack =
        (uint16_t)(room->party->explore_flags & 0x7000u);
    combat->panel_saved_pack_valid = 1;
    room->party->explore_flags =
        (uint16_t)((room->party->explore_flags & 0x9FFFu) | 0x1000u);
    /* fn_06EA4 side panel prep, gated on v_505E bit 0x100 like B1
       (explore P wipes like B1 s11, formal P like loc_068C3);
       the chest P (B1 loc_07475) never wipes, loot stays. */
    if (!combat->chest_open && !combat->chest_prompt &&
        (room->f505e & 0x100u) != 0u) {
        if ((room->f5064 & 0x1000u) != 0u) {
            chest_fill(combat, 240, 86, 73, 109);
            room->f5062 &= (uint16_t)~0x1000u;
        } else {
            chest_side_panel_clear(combat, 1);
        }
        room->f505e &= (uint16_t)~0x100u;
    }
    quick_access_paint(combat);
    /* First pane from zero stashes the viewport (B1 sub_092F2);
       toggle-off and nested sheet close restore from it. */
    pack_backdrop_snap(combat);
    for (i = 1u; i <= 4u; i++) {
        if ((combat->pack_open & (0x4000u >> (i - 1u))) != 0u) {
            pack_paint_member(combat, i);
        }
    }
    /* Dialogue pack modes (fn_08668): the purse line paints at
       open, and the bottom instruction strip is wiped to
       background 4 (x240-312, y160-194) under its opaque lines. */
    if (combat->dialogue_pack_mode != 0u) {
        combat_gold_paint(combat);
        chest_fill(combat, 240, 160, 72, 35);
    }
    if (combat->dialogue_pack_mode == 8u) {
        yt2_text_draw_opaque(combat->surface, 241, 167, "SPACEBAR TO",
                             0x7Bu, 0x04u);
        yt2_text_draw_opaque(combat->surface, 241, 173, "ENHANCE ITEM",
                             0x7Bu, 0x04u);
    } else if (combat->dialogue_pack_mode == 4u) {
        yt2_text_draw_opaque(combat->surface, 241, 167, "SPACEBAR TO",
                             0x7Bu, 0x04u);
        yt2_text_draw_opaque(combat->surface, 241, 173, "REPAIR ITEM",
                             0x7Bu, 0x04u);
    } else if (combat->dialogue_pack_mode == 0x10u) {
        yt2_text_draw_opaque(combat->surface, 241, 173, "SPACEBAR TO ",
                             0x7Bu, 0x04u);
        yt2_text_draw_opaque(combat->surface, 241, 179, "SELL ITEM OR",
                             0x7Bu, 0x04u);
        yt2_text_draw_opaque(combat->surface, 241, 185, "ESC TO UNDO ",
                             0x7Bu, 0x04u);
    }
    /* B1's pack never paints the member border (v_50C0 is the
       sheet's); s11's borderless strip proves it. */
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

/* loc_08BE2: close the pack UI (pool stages back, full repaint). */
static void pack_flush_member(yt2_combat *combat, unsigned int member)
{
    yt2_party *party = combat->room->party;
    unsigned int assigned = party->assigned[member - 1u];
    yt2_character *staged;

    if (assigned == 0u || assigned > YT2_ROSTER_SLOTS) {
        return;
    }
    staged = &party->roster[assigned - 1u];
    for (unsigned int s = 0u; s < YT2_CONTAINER_SLOTS; s++) {
        yt2_paperdoll_store_flush(&combat->paperdoll, &staged->stage[s]);
    }
    staged->flags = (uint16_t)(staged->flags & ~0xF000u);
}

/* Dialogue pack modes stage in place (fn_08763): write the staged
   item back into its pack slot when the slot still stands empty. */
static int combat_pack_slot_write(yt2_combat *combat, uint16_t id,
                                  uint16_t count)
{
    yt2_party *party;
    unsigned int slot;
    yt2_character *character;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL || !combat->pack_carried_valid ||
        combat->pack_carried_member < 1u ||
        combat->pack_carried_member > 4u ||
        combat->pack_carried_slot >= YT2_CONTAINER_CELLS) {
        return 0;
    }
    party = combat->room->party;
    slot = party->assigned[combat->pack_carried_member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return 0;
    }
    character = &party->roster[slot - 1u];
    if (character->pack[combat->pack_carried_slot].id != 0u) {
        return 0;
    }
    character->pack[combat->pack_carried_slot].id = id;
    character->pack[combat->pack_carried_slot].count = count;
    return 1;
}

static int combat_pack_close(yt2_combat *combat, unsigned int member,
                             yt2_room_present_fn present, void *context)
{
    unsigned int i;
    int was_dialogue_mode;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    if (combat->pack_open == 0u) {
        return YT2_STATUS_OK;
    }
    was_dialogue_mode = combat->dialogue_open &&
                        combat->dialogue_pack_mode != 0u;
    combat_sfx(combat, 1u);
    for (i = 0u; i < YT2_POOL_SLOTS; i++) {
        combat->room->party->pool[i].id = combat->quick_access[i].id;
        combat->room->party->pool[i].count = combat->quick_access[i].count;
    }
    /* The carried item stays carried (B1 never drops the cursor
       here); explore drops land with the ground-spawn slice. */
    combat->pack_open = 0u;
    combat->pack_current = 0u;
    combat->dialogue_pack_mode = 0u;
    combat->room->f5060 &= (uint16_t)~0x1Cu;
    combat->sell_journal_valid = 0;
    combat->chest_side_panel_lines = 0u;
    /* P/rhold close flushes every member (B1 sub_09032);
       last-pane toggle flushes just it (B1 sub_091AF). */
    if (member == 0u) {
        for (i = 1u; i <= 4u; i++) {
            pack_flush_member(combat, i);
        }
    } else {
        pack_flush_member(combat, member);
    }
    if (combat->panel_saved_pack_valid) {
        combat->room->party->explore_flags = (uint16_t)(
            (combat->room->party->explore_flags & 0x8FFFu) |
            combat->panel_saved_pack);
        combat->panel_saved_pack_valid = 0;
    }
    if (was_dialogue_mode) {
        /* fn_08763 close (loc_08BE2): the staged item returns to
           its slot, the entry record redisplays (its body buffer
           survived the textless pack record), and fn_076AC
           repaints the room side panel over the pack remnants. */
        if (combat->chest_carried != 0u) {
            (void)combat_pack_slot_write(combat, combat->chest_carried,
                                         combat->chest_carried_count);
            combat->chest_carried = 0u;
            combat->chest_carried_count = 0u;
            combat->chest_carried_weight = 0u;
            combat->chest_cursor = 0u;
            combat->paperdoll.carried = 0u;
            combat->paperdoll.carried_count = 0u;
            combat->paperdoll.carried_weight = 0u;
            combat->paperdoll.cursor = 0u;
        }
        combat->pack_carried_valid = 0;
        if (combat->world != NULL) {
            yt2_dialogue_dispatch_record(combat->world->bytes,
                                         combat->world->size,
                                         combat->room->party,
                                         &combat->dialogue, 1u,
                                         (combat->room->f5060 & 0x40u) != 0u,
                                         combat_dialogue_speaker(combat));
        }
        yt2_room_render(combat->room, combat->surface);
    }
    /* sub_09032's fn_06EA4 consumes the pending side panel, then the
       explore tail repaints with the compass (WEST over the
       blank row, like B1 s12). */
    chest_side_panel_clear(combat, 1);
    combat->room->f505e &= (uint16_t)~0x100u;
    combat->chest_compass_fresh = 1u;
    /* The close presents itself; a trailing repaint would wipe
       the compass row (its fresh bit is spent). */
    combat->member_page = 1;
    return yt2_combat_repaint(combat, present, context);
}

/* sub_093D4: member pane hit (sets the current member). */
static int pack_pane_hit(yt2_combat *combat, int x, int y)
{
    unsigned int hit = chest_hit(pack_panes, 4u, x, y);

    if (hit == 0u) {
        return 0;
    }
    if ((combat->pack_open & (0x4000u >> (hit - 1u))) == 0u) {
        return 0;
    }
    if (combat->room->party->assigned[hit - 1u] == 0u) {
        return 0;
    }
    combat->pack_current = hit;
    return 1;
}

/*
 * fn_0AACC/fn_0ACF5: apply or remove an item's bonus list (four
 * stat-offset/value pairs at the def+2 list, 0-terminated; adds
 * cap at 999, removes floor at 0), then rederive capacity/bases
 * and recompute the party means. Writes raw save bytes like B1
 * (flushed first) and reparses the slot.
 */
static void combat_item_bonus_apply(yt2_combat *combat, unsigned int slot,
                                    unsigned int id, int plus, int statleg)
{
    yt2_party *party = combat->room->party;
    const uint8_t *def;
    const uint8_t *row;
    const uint8_t *adds;
    uint8_t *block;
    uint8_t *slot_bytes;
    unsigned int i;

    if (slot == 0u || slot > YT2_ROSTER_SLOTS ||
        combat_item(combat, id, &def, &row) != YT2_STATUS_OK) {
        return;
    }
    adds = yt2_item_adds(combat->items, def);

    if (adds == NULL) {
        return;
    }
    if (combat->save == NULL || combat->save->bytes == NULL) {
        return;
    }
    block = combat->save->bytes + YT2_SAVE_PARTY_OFFSET;
    if (yt2_party_write(block, YT2_SAVE_PARTY_SIZE, party) !=
        YT2_STATUS_OK) {
        return;
    }
    slot_bytes = block + 0x1F4u + (slot - 1u) * 0x1F4u;
    for (i = 0u; i < 4u; i++) {
        uint16_t off = combat_read16(adds + i * 4u);
        uint16_t value = combat_read16(adds + i * 4u + 2u);
        uint16_t cur;

        if (off == 0u) {
            break;
        }
        if (off + 1u >= 0x1F4u) {
            continue;
        }
        cur = combat_read16(slot_bytes + off);
        if (plus) {
            /* fn_1AEAE skips zero fields at every offset and caps
               via sub_1AF1C (9999 for 52h/54h/92h/94h, else 999). */
            if (statleg ? cur == 0u : (off >= 0x32u && cur == 0u)) {
                continue;
            }
            cur = (uint16_t)(cur + value);
            if (statleg &&
                (off == 0x52u || off == 0x54u || off == 0x92u ||
                 off == 0x94u)) {
                if (cur > 9999u) {
                    cur = 9999u;
                }
            } else if (cur > 999u) {
                cur = 999u;
            }
        } else if (cur > value) {
            cur = (uint16_t)(cur - value);
        } else {
            cur = 0u;
        }
        combat_write16(slot_bytes + off, cur);
    }
    yt2_party_parse_character(slot_bytes, &party->roster[slot - 1u]);
    combat_rederive(combat, &party->roster[slot - 1u]);
    /* fn_0ABEC: party means plus the map/quick access panel flip. */
    yt2_room_update_skill_flags(party);
    if ((party->explore_flags & 0x4000u) != 0u &&
        (party->explore_flags & 0x8000u) == 0u) {
        party->explore_flags &= (uint16_t)~0x8000u;
        party->explore_flags |= 0x1000u;
        combat->room->f505e |= 0x0400u;
    }
}

/* Paperdoll bonus hook: the shared verbs apply roster-slot bonuses here. */
static void combat_paperdoll_bonus(void *bonus_ctx, unsigned int slot,
                              unsigned int id, int plus)
{
    combat_item_bonus_apply((yt2_combat *)bonus_ctx, slot, id, plus, 0);
}

/* fn_11F83: the carried/taken item name paints 3 white fields. */
static void combat_item_name_side_panel(yt2_combat *combat, unsigned int id)
{
    char fields[3][14];
    unsigned int i;

    /* Gated wipe first, then the bit stays set like B1. */
    if ((combat->room->f505e & 0x100u) != 0u) {
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
    }
    combat->room->f505e |= 0x100u;
    if (id != 0u) {
        for (i = 0u; i < 3u; i++) {
            if (yt2_item_name_field(combat->items, id - 1u, i, fields[i],
                                    sizeof(fields[i])) != YT2_STATUS_OK) {
                return;
            }
            yt2_text_draw(combat->surface, 240, 96 + (int)i * 6, fields[i],
                          0x0Fu);
        }
    }
    /* fn_11F83's tail: fn_076AC's purse on f5060 bit 0x80. */
    combat_gold_paint(combat);
}

/* fn_11D04 receipt: name header, weight line (repair >= 65 gate),
   DAMAGE/ABSORPTION line (repair >= 80), value line at y144/150
   (shop/price contexts by f5060 bits, else repair >= 95 with an
   opener). Item 47 lists its keyring entries instead. The dialog-7
   member pick (f5060&3C clear) is the caller's member here. */
static const char combat_keyring_names[8][13] = {
    "BRASS   (  )", "BRONZE  (  )", "COPPER  (  )", "IRON    (  )",
    "STEEL   (  )", "SILVER  (  )", "GOLD    (  )", "        (  )",
};

static void combat_item_receipt(yt2_combat *combat, unsigned int id,
                                unsigned int weight_bonus,
                                yt2_character *member,
                                const uint8_t *staged_price_bcd)
{
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    uint16_t ctx_bits = (uint16_t)(combat->room->f5060 & 0x3Cu);
    unsigned int repair =
        member != NULL ? member->current.skills.repair : 0u;
    unsigned int y;
    char number[24];

    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK ||
        def == NULL) {
        return;
    }
    combat_item_name_side_panel(combat, id);
    y = id == 47u ? 102u : 120u;
    if (ctx_bits == 0u && member != NULL && repair < 0x41u) {
        return;
    }
    yt2_text_draw(combat->surface, 240, (int)y, "WEIGHT:", 0x8Au);
    y += 6u;
    yt2_item_format_decimal(number, sizeof(number),
                            (unsigned int)combat_read16(def + 10u) +
                                weight_bonus,
                            1u);
    yt2_text_draw(combat->surface, 240, (int)y, number, 0x0Fu);
    y += 6u;
    if (id == 47u) {
        unsigned int word = combat->room->party->keyring_bits;

        y = 114u;
        for (unsigned int i = 0u; i < 8u; i++) {
            char line[14];

            if (((word >> (15u - i)) & 1u) == 0u &&
                ((word >> (7u - i)) & 1u) == 0u) {
                continue;
            }
            memcpy(line, combat_keyring_names[i], 13u);
            line[13] = '\0';
            if (((word >> (15u - i)) & 1u) != 0u) {
                line[9] = 'C';
            }
            if (((word >> (7u - i)) & 1u) != 0u) {
                line[10] = 'D';
            }
            yt2_text_draw(combat->surface, 240, (int)y, line, 0x0Fu);
            y += 6u;
        }
        return;
    }
    if (ctx_bits == 0u && member != NULL && repair < 0x50u) {
        return;
    }
    if ((combat_read16(def + 12u) & 0xC000u) != 0u) {
        yt2_text_draw(combat->surface, 240, (int)y, "DAMAGE:", 0x8Au);
        y += 6u;
        yt2_item_format_commas(number, sizeof(number),
                               row != NULL ? combat_read16(row) : 0u);
        yt2_text_draw(combat->surface, 240, (int)y, number, 0x0Fu);
        y += 6u;
    } else if ((combat_read16(def + 12u) & 0x0E00u) != 0u) {
        yt2_text_draw(combat->surface, 240, (int)y, "ABSORPTION:", 0x8Au);
        y += 6u;
        yt2_item_format_commas(number, sizeof(number),
                               row != NULL ? combat_read16(row) : 0u);
        yt2_text_draw(combat->surface, 240, (int)y, number, 0x0Fu);
        y += 6u;
    }
    {
        uint8_t price_bcd[4];
        const uint8_t *price = staged_price_bcd;
        const char *label = "VALUE:";
        uint16_t f5060 = combat->room->f5060;

        if ((f5060 & 0x20u) != 0u || (f5060 & 0x10u) != 0u) {
            if (price == NULL) {
                return;
            }
        } else if ((f5060 & 0x08u) != 0u) {
            if (price == NULL ||
                !yt2_dialogue_enhance_eligible(&combat->dialogue, def, row)) {
                return;
            }
            label = "COST:";
        } else if ((f5060 & 0x04u) != 0u) {
            if (price == NULL || !yt2_dialogue_repair_eligible(def, row)) {
                return;
            }
            label = "COST:";
        } else {
            yt2_character *opener = combat_dialogue_speaker(combat);

            if (member == NULL || repair < 0x5Fu || opener == NULL) {
                return;
            }
            combat_cast_bcd_set(price_bcd,
                                yt2_dialogue_sell_price(opener, def));
            price = price_bcd;
        }
        yt2_text_draw(combat->surface, 240, 144, label, 0x8Au);
        yt2_item_format_commas(number, sizeof(number),
                               combat_cast_bcd_value(price));
        yt2_text_draw(combat->surface, 240, 150, number, 0x0Fu);
    }
}

/* New parties reset the allocator (B1 v_95FD 2 / v_95FF 0). */
void yt2_combat_new_party(yt2_combat *combat)
{
    if (combat == NULL) {
        return;
    }
    yt2_paperdoll_new_party(&combat->paperdoll);
}


/* Side-panel message for the pack SPACEBAR legs (sub_09175/sub_09206
   cant shape: fn_06EA4 wipe + v_505E|100h, then fn_13E8C opaque
   lines at (240,96) color 0F on bg 4). */
static void combat_pack_message(yt2_combat *combat,
                                const char *const *lines, unsigned int count,
                                yt2_room_present_fn present, void *context)
{
    chest_side_panel_clear(combat, 1);
    combat->room->f505e |= 0x100u;
    for (unsigned int i = 0u; i < count; i++) {
        yt2_text_draw_opaque(combat->surface, 240, 96 + (int)i * 6, lines[i],
                             0x0Fu, 0x04u);
    }
    if (present != NULL) {
        present(context);
    }
}

/* fn_19CD2 keyring use: facing-door record (party cell first per
   fn_11A11, then the neighbor), keyring match, unlock + restamp.
   Formal attempts buzz. */
/* fn_199A8 target wait (shared by fn_19CD2 keyring use and the
   fn_19A3D password doors): paint the item name, then wait for a
   viewport left-click or ESC.  Resolution is per kind. */
static int combat_password_target_begin(yt2_combat *combat, int kind,
                                        unsigned int id,
                                        yt2_room_present_fn present,
                                        void *context)
{
    combat_item_name_side_panel(combat, id);
    /* Latch like the resolve: the name paint presents itself and
       must survive the session layer's post-click repaint. */
    combat->member_page = 1;
    combat->password_target_open = 1;
    combat->password_target_item = id;
    combat->password_target_kind = kind;
    if (present != NULL) {
        present(context);
    }
    return 1;
}

static int combat_password_target_key(yt2_combat *combat,
                                      unsigned int ascii,
                                      yt2_room_present_fn present,
                                      void *context)
{
    if (ascii == 0x1Bu) {
        combat->password_target_open = 0;
        /* fn_19CD2 ESC tail: fn_06EA4 wipes the name panel. */
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        combat->chest_side_panel_lines = 0u;
        return yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

static void combat_keyring_resolve(yt2_combat *combat,
                                   yt2_room_present_fn present,
                                   void *context)
{
    yt2_party *party = combat->room->party;
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    uint16_t words[13];
    int locked_path = 0;
    int open_bit = 0;
    unsigned int lx = 0u;
    unsigned int ly = 0u;
    int found = 0;
    int nx;
    int ny;

    (void)combat_item(combat, combat->password_target_item, &def, &row);
    if (yt2_room_door_record(combat->room, party->x, party->y, words,
                             &locked_path, &open_bit)) {
        found = 1;
        lx = party->x;
        ly = party->y;
    } else {
        combat_facing_neighbor(party, &nx, &ny);
        if (nx >= 0 && ny >= 0 &&
            yt2_room_door_record(combat->room, (unsigned int)nx,
                                 (unsigned int)ny, words, &locked_path,
                                 &open_bit)) {
            found = 1;
            lx = (unsigned int)nx;
            ly = (unsigned int)ny;
        }
    }
    if (!found) {
        combat_sfx(combat, 3u);
        (void)yt2_combat_repaint(combat, present, context);
        return;
    }
    if (open_bit) {
        chest_set_side_panel(combat, CHEST_TEXT_NOT_LOCKED,
                             CHEST_SIDE_PANEL_COLOR, NULL, 0u, NULL, 0u);
    } else if (yt2_dialogue_keyring_match(row != NULL ? combat_read16(row)
                                                      : 0u,
                                          party->keyring_bits, locked_path,
                                          words[0])) {
        combat_sfx(combat, 0x2Au);
        chest_set_side_panel(combat, "UNLOCKED", CHEST_SIDE_PANEL_COLOR,
                             NULL, 0u, NULL, 0u);
        (void)yt2_room_door_unlock(combat->room, lx, ly);
        yt2_room_relocate(combat->room);
        combat_dialogue_save_party(combat);
    } else {
        yt2_character *member = NULL;

        for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
            unsigned int slot = party->assigned[i];

            if (slot != 0u && slot <= YT2_ROSTER_SLOTS &&
                (party->roster[slot - 1u].status & 0x1C40u) == 0u) {
                member = &party->roster[slot - 1u];
                break;
            }
        }
        if (member != NULL) {
            combat_lock_info(combat, member, words[0], words[1]);
        }
    }
    (void)yt2_combat_repaint(combat, present, context);
}

static void combat_keyring_use(yt2_combat *combat, unsigned int id,
                               const uint8_t *row,
                               yt2_room_present_fn present, void *context)
{
    (void)row;
    if ((combat->room->f5064 & 0x1000u) != 0u) {
        combat_sfx(combat, 3u);
        if (present != NULL) {
            present(context);
        }
        return;
    }
    (void)combat_password_target_begin(combat, 0, id, present, context);
}

/* fn_19A3D resolution (after fn_199A8): party-cell else facing
   entry, E01D password gate on 0x2000 entries. */
static void combat_password_resolve(yt2_combat *combat,
                                    yt2_room_present_fn present,
                                    void *context)
{
    yt2_party *party = combat->room->party;
    uint16_t flags = 0u;
    uint16_t dest = 0u;
    uint16_t stamp = 0u;
    unsigned int bank_word = 0u;
    uint16_t mask = 0u;
    unsigned int dialog = 0u;
    int message_only = 0;
    const char *answer = NULL;
    int found;
    int unlocked;
    static const uint16_t need_items[4] = {578u, 579u, 580u, 581u};
    static const uint16_t need_dests[4] = {170u, 172u, 174u, 176u};
    unsigned int need_item = 0u;

    found = yt2_room_door_entry_at(combat->room, party->x, party->y,
                                    &flags, &dest);
    if (!found) {
        int nx;
        int ny;

        combat_facing_neighbor(party, &nx, &ny);
        if (nx >= 0 && ny >= 0) {
            found = yt2_room_door_entry_at(combat->room,
                                           (unsigned int)nx,
                                           (unsigned int)ny, &flags,
                                           &dest);
        }
    }
    if (!found || (flags & 0x2000u) == 0u ||
        !yt2_dialogue_transfer_password(dest, &bank_word, &mask, &dialog,
                                        &message_only, &answer)) {
        (void)yt2_combat_repaint(combat, present, context);
        return;
    }
    for (unsigned int i = 0u; i < 4u; i++) {
        if (dest == need_dests[i]) {
            need_item = need_items[i];
        }
    }
    unlocked = bank_word < YT2_QUEST_FLAG_WORDS &&
               (party->quest_flags[bank_word] & mask) != 0u;
    if (!unlocked && need_item != 0u &&
        need_item == combat->password_target_item &&
        bank_word < YT2_QUEST_FLAG_WORDS) {
        party->quest_flags[bank_word] =
            (uint16_t)(party->quest_flags[bank_word] | mask);
        combat_dialogue_save_party(combat);
        unlocked = 1;
    }
    chest_set_side_panel(combat, unlocked ? "UNLOCKED" : "LOCKED",
                         CHEST_SIDE_PANEL_COLOR, NULL, 0u, NULL, 0u);
    (void)stamp;
    (void)yt2_combat_repaint(combat, present, context);
}

/* fn_1AFF2 &1 arm -> fn_0D620 single-target path -> sub_0DCDB
   staging: gate roll rand(100) <= 55h, then fixed damage per item
   (25 GOLD 60; 26 SILVER 35 + poison; 27 BLUE 50 vs species 0Dh;
   576 FLAMING OIL 40, explore volley of up to 3x3). The item is
   consumed before staging (fn_179C4), even on a gate fail. */
static void combat_potion_attack_resolve(yt2_combat *combat,
                                         yt2_room_object *clicked,
                                         yt2_room_present_fn present,
                                         void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int id = combat->password_target_item;
    int formal = (room->f5064 & 0x1000u) != 0u;
    yt2_room_object *target = NULL;
    unsigned int hit_band = 0u;
    unsigned int hit_code = 0u;
    unsigned int damage = 0u;
    uint16_t status = 0u;

    if (formal) {
        if (combat->target >= 0 &&
            combat->target < (int)YT2_COMBAT_ENGAGED_MAX) {
            target = &room->near_objects[combat->target];
            if (target->id == 0u) {
                target = NULL;
            }
        }
    } else {
        for (unsigned int b = 0u;
             b < sizeof(combat_bands) / sizeof(combat_bands[0]); b++) {
            unsigned int code;

            hit_band = combat_bands[b];
            code = yt2_room_column_hit(room, hit_band, &target);
            hit_code = code;
            if (code == 4u) {
                break;
            }
            target = NULL;
            if (code != 0u) {
                break;
            }
        }
    }
    if (target != NULL || clicked != NULL) {
        /* sub_0DA9F staging: missile pic 82 at the item's x slot
           (27->0, 25->0x36, 576->0x69, else 0x9D), flight bands
           to the hit band (formal: 0x31 only), then SFX 30. */
        unsigned int slot = id == 0x1Bu   ? 0u
                            : id == 0x19u ? 1u
                            : id == 0x240u ? 2u
                                           : 3u;
        uint8_t *bg = combat_viewport_stash(combat);
        uint8_t *canvas = combat_bolt_stage(combat, slot, 82u, NULL);

        if (canvas != NULL && bg != NULL && present != NULL) {
            if (formal) {
                yt2_room_draw_missiles(room, combat->surface, canvas,
                                       0x31u);
                present(context);
                combat_viewport_restore(combat, bg);
                combat_delay(combat, 2u);
            } else {
                /* Unchecked 0x31 draw, then checked bands. */
                yt2_room_draw_missiles(room, combat->surface, canvas,
                                       0x31u);
                present(context);
                combat_viewport_restore(combat, bg);
                combat_delay(combat, 2u);
                for (unsigned int b = 0u;
                     b < sizeof(combat_bands) /
                             sizeof(combat_bands[0]);
                     b++) {
                    if (combat_bands[b] == hit_band) {
                        yt2_room_draw_missiles(room, combat->surface,
                                               canvas, combat_bands[b]);
                        present(context);
                        combat_viewport_restore(combat, bg);
                        combat_delay(combat, 2u);
                        break;
                    }
                }
            }
        }
        free(canvas);
        combat_sfx(combat, 30u);
        free(bg);
    }
    (void)combat_transfer_consume(combat, id);
    for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
        combat->quick_access[i].id = party->pool[i].id;
        combat->quick_access[i].count = party->pool[i].count;
    }
    combat_dialogue_save_party(combat);
    if (target != NULL &&
        yt2_create_rand(&room->rng_seed, room->time_word, 100u) <= 0x55u) {
        switch (id) {
        case 25u:
            damage = 60u;
            break;
        case 26u:
            damage = 35u;
            if ((target->vuln_status & 0x8000u) == 0u) {
                status = 0x8000u;
                target->step = 6u;
                target->cooldown = 5u;
                if (yt2_create_rand(&room->rng_seed, room->time_word,
                                    100u) > 0x46u) {
                    status = 0u;
                }
            }
            break;
        case 27u:
            if (target->species == 0x0Du &&
                (target->vuln_resist & 0x0200u) == 0u) {
                damage = 50u;
            }
            break;
        case 0x240u:
            damage = 40u;
            break;
        default:
            break;
        }
        combat->damage_roll = (uint16_t)damage;
        combat->status_bits = status;
        combat->resist_bits = 0x8000u;
        combat_apply(combat, target);
        if (id == 0x240u && !formal && damage != 0u) {
            /* loc_0DC59 volley: three ballot columns by hit band,
               staged 40 reapplied per hit. */
            static const unsigned int ballots[4][3] = {
                {0x18u, 0x23u, 0x27u},
                {0x23u, 0x27u, 0x2Au},
                {0x27u, 0x2Au, 0x2Du},
                {0x2Au, 0x2Du, 0x30u},
            };
            unsigned int row = hit_band == 0x24u   ? 0u
                               : hit_band == 0x28u ? 1u
                               : hit_band == 0x2Bu ? 2u
                                                   : 3u;

            for (unsigned int b = 0u; b < 3u; b++) {
                yt2_room_object *hit = NULL;

                if (yt2_room_column_hit(room, ballots[row][b], &hit) ==
                        4u &&
                    hit != NULL) {
                    combat->damage_roll = (uint16_t)damage;
                    combat->status_bits = status;
                    combat->resist_bits = 0x8000u;
                    combat_apply(combat, hit);
                }
            }
        }
    }
    if (target != NULL) {
        if (id == 0x240u && !formal) {
            /* Oil arm (loc_0D9E7): SFX 8, ten strikes (pics
               120+) at the hit band with the monster shade, then
               the death sweep. */
            uint8_t *bg = combat_viewport_stash(combat);
            const yt2_picture_group *group =
                yt2_pictures_group(combat->pictures, 3u);

            combat_sfx(combat, 8u);
            if (group != NULL && bg != NULL && present != NULL) {
                for (unsigned int i = 0u; i < 10u; i++) {
                    const uint8_t *pic = yt2_picture_data(
                        combat->pictures, 3u, 120u + i);

                    if (pic != NULL) {
                        yt2_room_draw_burst_pic(room, combat->surface,
                                                pic, group->width,
                                                group->height, hit_band,
                                                target->shade);
                        present(context);
                        combat_viewport_restore(combat, bg);
                        combat_delay(combat, 1u);
                    }
                }
            }
            free(bg);
            for (unsigned int oi = 0u; oi < YT2_ROOM_OBJECT_SLOTS; oi++) {
                yt2_room_object *obj = &room->objects[oi];

                if (obj->id != 0u && (int16_t)obj->hp <= 0) {
                    combat_credit(combat, obj);
                    combat_clear_cell(combat, obj);
                }
            }
        } else {
            /* sub_0DBAA SFX 31 + target kill credit (loc_0D9DA). */
            combat_sfx(combat, 31u);
            if ((int16_t)target->hp <= 0) {
                combat_credit(combat, target);
                combat_clear_cell(combat, target);
            }
        }
    }
    if (!formal && target == NULL && clicked != NULL &&
        (hit_code == 1u || hit_code == 2u)) {
        if (id == 0x240u) {
            /* Oil arm on a glancing hit (loc_0D97B): SFX 8, ten
               strikes on the staged monster, death sweep. */
            uint8_t *bg = combat_viewport_stash(combat);
            const yt2_picture_group *group =
                yt2_pictures_group(combat->pictures, 3u);

            combat_sfx(combat, 8u);
            if (group != NULL && bg != NULL && present != NULL) {
                for (unsigned int i = 0u; i < 10u; i++) {
                    const uint8_t *pic = yt2_picture_data(
                        combat->pictures, 3u, 120u + i);

                    if (pic != NULL) {
                        yt2_room_draw_burst_pic(room, combat->surface,
                                                pic, group->width,
                                                group->height, hit_band,
                                                clicked->shade);
                        present(context);
                        combat_viewport_restore(combat, bg);
                        combat_delay(combat, 1u);
                    }
                }
            }
            free(bg);
            for (unsigned int oi = 0u; oi < YT2_ROOM_OBJECT_SLOTS; oi++) {
                yt2_room_object *obj = &room->objects[oi];

                if (obj->id != 0u && (int16_t)obj->hp <= 0) {
                    combat_credit(combat, obj);
                    combat_clear_cell(combat, obj);
                }
            }
        } else {
            combat_sfx(combat, 31u); /* sub_0DBAA([514E]) */
        }
    }
    combat->damage_roll = 0u;
    combat->status_bits = 0u;
    combat->resist_bits = 0u;
    (void)yt2_combat_repaint(combat, present, context);
}


static int combat_password_target_click(yt2_combat *combat, int x, int y,
                                        int right,
                                        yt2_room_present_fn present,
                                        void *context)
{
    /* fn_199A8: only a left press inside the viewport proceeds. */
    if (right || x < 8 || x > 231 || y < 8 || y > 143) {
        return YT2_STATUS_OK;
    }
    combat->password_target_open = 0;
    /* The resolve presents its side-panel receipt itself
       (UNLOCKED/LOCKED); latch member_page so the session layer's
       post-click repaint does not wipe it (B1 fn_199A8 returns to
       the poll with no gather). */
    combat->member_page = 1;
    if (combat->password_target_kind == 0) {
        combat_keyring_resolve(combat, present, context);
    } else if (combat->password_target_kind == 2) {
        yt2_room_object *clicked = NULL;
        unsigned int col = (unsigned int)((x - 8) / 8);

        (void)yt2_room_column_hit(combat->room, col, &clicked);
        combat_potion_attack_resolve(combat, clicked, present, context);
    } else {
        combat_password_resolve(combat, present, context);
    }
    return YT2_STATUS_OK;
}

/* fn_1C09C pickup: key items 0x21..0x2E accrue keyring bits when
   placed in a pack. */
static void combat_keyring_add(yt2_combat *combat, unsigned int id,
                               const uint8_t *def)
{
    const uint8_t *row;

    if (id < 0x21u || id > 0x2Eu || def == NULL) {
        return;
    }
    row = yt2_item_param_row(combat->items, def);
    if (row == NULL) {
        return;
    }
    combat->room->party->keyring_bits = yt2_dialogue_keyring_add(
        combat->room->party->keyring_bits, combat_read16(row));
}

/* fn_19B42 item use (called from the pack right-press examine path
   for plain items: def word2 bits 8/0x10 clear, loc_08A7A). */
/* sub_1B869 scout tail: restore the viewpoint saved at entry. */
static void combat_scout_restore(yt2_combat *combat,
                                 yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;

    party->x = combat->scout_x;
    party->y = combat->scout_y;
    party->facing = combat->scout_facing;
    party->transfer_flags = combat->scout_tf_flags;
    combat->scout_active = 0;
    combat->chest_compass_fresh = 1u;
    yt2_room_relocate(combat->room);
    (void)yt2_combat_repaint(combat, present, context);
}

static unsigned int combat_count_item(yt2_combat *combat, unsigned int id)
{
    yt2_party *party = combat->room->party;
    unsigned int count = 0u;

    for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
        if (party->pool[i].id == id) {
            count += party->pool[i].count;
        }
    }
    for (unsigned int a = 0u; a < YT2_PARTY_ASSIGNED_MAX; a++) {
        unsigned int slot = party->assigned[a];
        yt2_character *member;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        for (unsigned int i = 0u; i < YT2_PACK_SLOTS; i++) {
            if (member->pack[i].id == id) {
                count += member->pack[i].count;
            }
        }
        for (unsigned int i = 0u; i < YT2_EQUIPMENT_SLOTS; i++) {
            if (member->equipment[i].id == id) {
                count += member->equipment[i].count;
            }
        }
    }
    combat_flush_staged(combat);
    count += yt2_party_bag_count(party, combat->items,
                                 combat->paperdoll.store_base,
                                 combat->paperdoll.store_size, id);
    return count;
}

static void combat_special_text_repaint(yt2_combat *combat,
                                        const char *line0, const char *line1,
                                        const char *line2,
                                        yt2_room_present_fn present,
                                        void *context)
{
    chest_set_side_panel(combat, line0, 0x0Fu, line1, 0x0Fu, line2, 0x0Fu);
    (void)yt2_combat_repaint(combat, present, context);
}

/* sub_125C7: the mapping-skill refusal (fn_1217B/fn_123E9 tier
   gates paint it instead of opening the overhead map). */
int yt2_combat_skill_fail_text(yt2_combat *combat,
                               yt2_room_present_fn present, void *context)
{
    chest_set_side_panel(combat, "YOUR SKILL", 0x8Au,
                         "NOT HIGH", 0x8Au, "ENOUGH", 0x8Au);
    return yt2_combat_repaint(combat, present, context);
}

/* fn_1B3D6 specials (per-id subs; dispatch from fn_19B42 tail). */
static void combat_specials_use(yt2_combat *combat, unsigned int id,
                                yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;

    if (id == 0x253u) {
        /* sub_1B869: scout viewpoint, restored on the next key. B1
           reaches it after the pack loop exits (loc_08A7A), so the
           pack pane is already closed over the scout vista. */
        if (combat->pack_open != 0u) {
            (void)combat_pack_close(combat, 0u, present, context);
        }
        combat->scout_x = party->x;
        combat->scout_y = party->y;
        combat->scout_facing = party->facing;
        combat->scout_tf_flags = party->transfer_flags;
        party->transfer_flags =
            (uint16_t)((party->transfer_flags & ~7u) | 1u);
        party->x = 0x154u;
        party->y = 0x63u;
        party->facing = 0x8000u;
        combat->chest_compass_fresh = 1u;
        yt2_room_relocate(combat->room);
        combat->scout_active = 1;
        (void)yt2_combat_repaint(combat, present, context);
        return;
    }
    if (id == 0x258u) {
        /* sub_1B4C8: the potion works only at the marked cell. */
        if (party->x == 0x68u && party->y == 0x6Eu) {
            combat_sfx(combat, 14u);
            (void)combat_transfer_consume(combat, id);
            yt2_party_quest_set(party, 72u);
            combat_dialogue_save_party(combat);
            combat_special_text_repaint(combat, "THE POTION", "WORKED",
                                        "SUCCESSFULLY", present, context);
        } else {
            combat_special_text_repaint(combat, "YOU CAN NOT", "USE THAT",
                                        "HERE!", present, context);
        }
        return;
    }
    if (id == 0x2C8u) {
        /* sub_1B719 combine: 0x254..0x257 consumed, carried = 0x258. */
        static const uint16_t needs[4] = {0x254u, 0x255u, 0x256u, 0x257u};

        for (unsigned int i = 0u; i < 4u; i++) {
            if (combat_count_item(combat, needs[i]) == 0u) {
                combat_special_text_repaint(combat, "YOU DON'T",
                                            "HAVE ALL OF", "THE ITEMS!",
                                            present, context);
                return;
            }
        }
        combat_sfx(combat, 7u);
        for (int i = 3; i >= 0; i--) {
            (void)combat_transfer_consume(combat, needs[i]);
        }
        (void)combat_transfer_consume(combat, id);
        combat->chest_carried = 0x258u;
        combat_dialogue_save_party(combat);
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id >= 0x242u && id <= 0x245u) {
        (void)combat_password_target_begin(combat, 1, id, present, context);
        return;
    }
    if (id == 0x26Du) {
        party->music_id = 8u;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id >= 0x246u && id <= 0x249u) {
        if (!yt2_party_quest_test(party, 177u)) {
            combat_special_text_repaint(combat, "PATIENCE IS", "A VIRTUE.",
                                        NULL, present, context);
            return;
        }
        if (id == 0x246u) {
            combat_sfx(combat, 7u);
            (void)combat_transfer_consume(combat, id);
            combat_cast_bcd_set(party->nuore,
                                combat_cast_bcd_value(party->nuore) + 5000u);
            combat_dialogue_save_party(combat);
            combat_special_text_repaint(combat, "+5,000", "NUORE", NULL,
                                        present, context);
            return;
        }
        if (id == 0x247u) {
            combat_sfx(combat, 7u);
            (void)combat_transfer_consume(combat, id);
            combat_cast_bcd_set(party->ore,
                                combat_cast_bcd_value(party->ore) + 5000u);
            combat_dialogue_save_party(combat);
            combat_special_text_repaint(combat, "+5,000", "MAGIC ORE", NULL,
                                        present, context);
            return;
        }
        if (id == 0x248u) {
            /* sub_1B634 double: hp/mp doubled, staged roll damage. */
            unsigned int roll;

            combat_special_text_repaint(combat, "2 X HEALTH", "2 X MAGIC",
                                        NULL, present, context);
            (void)combat_transfer_consume(combat, id);
            for (unsigned int i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
                combat->damage_slots[i].effect = 0u;
                combat->damage_slots[i].member = -1;
                combat->damage_slots[i].status = 0u;
                combat->damage_slots[i].amount = 0u;
                combat->damage_slots[i].aux = 0u;
                combat->damage_slots[i].staged = 0;
            }
            roll = yt2_create_rand(&combat->room->rng_seed,
                                   combat->room->time_word, 3u);
            for (unsigned int i = 0u; i < 4u; i++) {
                unsigned int slot = party->assigned[i];
                yt2_character *member;
                yt2_combat_damage *dmg;

                if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                    continue;
                }
                member = &party->roster[slot - 1u];
                member->status =
                    (uint16_t)(member->status & 0x3Fu);
                member->current.combat.hit_points =
                    (uint16_t)(member->maximum.combat.hit_points * 2u);
                member->current.combat.magic_points =
                    (uint16_t)(member->maximum.combat.magic_points * 2u);
                dmg = &combat->damage_slots[i];
                dmg->effect = 3u;
                dmg->member = (int)i;
                dmg->amount = (uint16_t)roll;
                dmg->staged = 1;
                combat_rederive(combat, member);
            }
            yt2_room_update_skill_flags(party);
            combat_apply_damage(combat, present, context);
            combat_dialogue_save_party(combat);
            return;
        }
        /* 0x249 formal kill (sub_1B6E9): quest-gated, formal only. */
        if ((combat->room->f5064 & 0x1000u) == 0u) {
            combat_special_text_repaint(combat, "PATIENCE IS", "A VIRTUE.",
                                        NULL, present, context);
            return;
        }
        (void)combat_transfer_consume(combat, id);
        if (combat->target >= 0 && combat->target < 3) {
            combat->room->near_objects[combat->target].hp = 0u;
        }
        quick_access_paint(combat);
        if (present != NULL) {
            present(context);
        }
    }
}

/* fn_1DC94 tail: explore/formal gates, target pick for target
   spells (flags1&0x8000), else cast without the cost leg. */
static void combat_spell_cast_tail(yt2_combat *combat,
                                   unsigned int pack_member,
                                   unsigned int id,
                                   const yt2_cast_spell *record,
                                   unsigned int spell_id,
                                   yt2_room_present_fn present,
                                   void *context)
{
    yt2_party *party = combat->room->party;
    int formal = (combat->room->f5064 & 0x1000u) != 0u;
    unsigned int slot;
    yt2_character *caster;

    if (formal ? (record->flags1 & 0x0400u) != 0u
               : (record->flags2 & 0x3000u) != 0u) {
        combat_sfx(combat, 3u);
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (pack_member == 0u || pack_member > YT2_PARTY_ASSIGNED_MAX) {
        return;
    }
    slot = party->assigned[pack_member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return;
    }
    caster = &party->roster[slot - 1u];
    if ((record->flags1 & 0x8000u) != 0u) {
        combat->dialogue_picker_open = 1;
        combat->dialogue_picker_itemuse = 1;
        combat->dialogue_picker_item = id;
        combat->dialogue_picker_pack_member = pack_member;
        combat->picker_spell_id = spell_id;
        combat->picker_spell_item_id = id;
        combat->picker_spell_caster = pack_member;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    (void)combat_cast_execute_record(combat, record, spell_id, pack_member,
                                     caster, (int)pack_member - 1, present,
                                     context, 0);
    (void)combat_transfer_consume(combat, id);
    for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
        combat->quick_access[i].id = party->pool[i].id;
        combat->quick_access[i].count = party->pool[i].count;
    }
    combat_dialogue_save_party(combat);
}

/* ---- lore pager (fn_1BBF0 familes) ---- */

static uint16_t lore_region_u16(unsigned int va)
{
    unsigned int at = va - 0xD135u;

    if (at + 1u >= yt2_lore_region_size) {
        return 0u;
    }
    return (uint16_t)(yt2_lore_region[at] |
                      ((uint16_t)yt2_lore_region[at + 1u] << 8));
}

static uint32_t lore_region_u32(unsigned int va)
{
    return (uint32_t)lore_region_u16(va) |
           ((uint32_t)lore_region_u16(va + 2u) << 16);
}

static void lore_seek(unsigned int family, unsigned int record_id,
                      uint32_t *off, uint16_t *size)
{
    unsigned int off_base;
    unsigned int size_base;

    *off = 0u;
    *size = 0u;
    if (record_id == 0u) {
        return;
    }
    switch (family) {
    case 0u:
        off_base = 0xD135u;
        size_base = 0xD14Du;
        break;
    case 1u:
        off_base = 0xD15Fu;
        size_base = 0xD1C7u;
        break;
    case 2u:
        off_base = 0xD159u;
        size_base = 0xD15Du;
        break;
    default:
        off_base = 0xD1FBu;
        size_base = 0xD1FFu;
        break;
    }
    *off = lore_region_u32(off_base + (record_id - 1u) * 4u);
    *size = lore_region_u16(size_base + (record_id - 1u) * 2u);
}

/* sub_1BF6E tier thresholds by row bits 8/4/2 (faces 1/3/2). */
static void combat_lore_tier(yt2_combat *combat, uint16_t row_word2,
                             const yt2_character *translator)
{
    unsigned int t1;
    unsigned int t2;
    unsigned int t3;
    unsigned int t4;
    unsigned int ling;

    if ((row_word2 & 8u) != 0u) {
        combat->lore_bank = 1u;
        t1 = 0x41u;
        t2 = 0x46u;
        t3 = 0x4Bu;
        t4 = 0x50u;
    } else if ((row_word2 & 4u) != 0u) {
        combat->lore_bank = 3u;
        t1 = 0x4Bu;
        t2 = 0x50u;
        t3 = 0x55u;
        t4 = 0x5Au;
    } else if ((row_word2 & 2u) != 0u) {
        combat->lore_bank = 2u;
        t1 = 0x55u;
        t2 = 0x5Au;
        t3 = 0x5Fu;
        t4 = 0x69u;
    } else {
        combat->lore_bank = 0u;
        combat->lore_zeros = 5u;
        return;
    }
    ling = translator != NULL ? translator->current.skills.linguistics : 0u;
    combat->lore_zeros = ling < t1 ? 0u
                         : ling < t2 ? 1u
                         : ling < t3 ? 2u
                         : ling < t4 ? 4u
                                     : 5u;
}

static int combat_lore_open(yt2_combat *combat, unsigned int record_id,
                            uint16_t row_word2,
                            const yt2_character *translator)
{
    unsigned int family;
    unsigned int stride_div;
    unsigned int per_col;
    uint32_t off;
    uint16_t size;
    unsigned int avail;
    unsigned int count = 0u;

    combat->lore_shadow = 0;
    if ((row_word2 & 0x4000u) != 0u) {
        family = 0u;
        stride_div = 16u;
        combat->lore_cols[0][0] = 26u;
        combat->lore_cols[0][1] = 33u;
        combat->lore_cols[0][2] = 0x39u;
        combat->lore_cols[1][0] = 124u;
        combat->lore_cols[1][1] = 33u;
        combat->lore_cols[1][2] = 0x39u;
        combat->lore_col_count = 2u;
        per_col = 13u;
        combat->lore_pic = 7u;
        /* B1 writes the backdrop origin unconditionally at
           loc_1BC40 ([v_0B22]=0Fh, [v_0B24]=17h): (15,23) on every
           entry path and family, not the text origin (26,33). */
        combat->lore_pic_x = 15u;
        combat->lore_pic_y = 23u;
    } else if ((row_word2 & 0x2000u) != 0u) {
        family = 1u;
        stride_div = 22u;
        combat->lore_cols[0][0] = 57u;
        combat->lore_cols[0][1] = 43u;
        combat->lore_cols[0][2] = 0x46u;
        combat->lore_col_count = 1u;
        per_col = 11u;
        combat->lore_pic = 8u;
        combat->lore_pic_x = 15u;
        combat->lore_pic_y = 23u;
    } else if ((row_word2 & 0x1000u) != 0u) {
        family = 2u;
        stride_div = 23u;
        combat->lore_cols[0][0] = 54u;
        combat->lore_cols[0][1] = 28u;
        combat->lore_cols[0][2] = 6u;
        combat->lore_col_count = 1u;
        per_col = 16u;
        combat->lore_pic = 9u;
        combat->lore_pic_x = 15u;
        combat->lore_pic_y = 23u;
    } else if ((row_word2 & 0x0800u) != 0u) {
        family = 3u;
        stride_div = 23u;
        combat->lore_cols[0][0] = 54u;
        combat->lore_cols[0][1] = 28u;
        combat->lore_cols[0][2] = 4u;
        combat->lore_cols[1][0] = 55u;
        combat->lore_cols[1][1] = 29u;
        combat->lore_cols[1][2] = 0x0Bu;
        combat->lore_col_count = 2u;
        per_col = 16u;
        combat->lore_shadow = 1;
        combat->lore_pic = 10u;
        combat->lore_pic_x = 15u;
        combat->lore_pic_y = 23u;
    } else {
        return 0;
    }
    lore_seek(family, record_id, &off, &size);
    avail = 0u;
    if (off < combat->world->size) {
        avail = combat->world->size - off;
        if (avail > size) {
            avail = size;
        }
    }
    for (unsigned int at = 0u; at < avail;) {
        unsigned int len = 0u;

        while (at + len < avail &&
               combat->world->bytes[off + at + len] != 0u) {
            len++;
        }
        count++;
        at += len + 1u;
    }
    combat->lore_off = off;
    combat->lore_avail = avail;
    combat->lore_lines = size / stride_div;
    if (combat->lore_lines > count) {
        combat->lore_lines = count;
    }
    if (combat->lore_lines == 0u) {
        combat->lore_lines = count;
    }
    combat->lore_pos = 0u;
    combat->lore_per_col = per_col;
    combat->lore_per_page = per_col * (combat->lore_shadow ? 1u
                                                           : combat->lore_col_count);
    combat_lore_tier(combat, row_word2, translator);
    combat->lore_open = 1;
    return 1;
}

static void combat_lore_use(yt2_combat *combat, unsigned int pack_member,
                            unsigned int id, const uint8_t *row,
                            yt2_room_present_fn present, void *context)
{
    uint16_t row_word2 = combat_read16(row + 2);
    unsigned int record_id = combat_read16(row + 4);

    /* B1 calls fn_19B42 from inside the pack loop (loc_08A7A) with
       the pack still open: fn_1BBF0 paints the spread over the pack
       panes, and the loop resumes under them on close (the pack
       frame is restored). The backdrop origin is the constant
       (15,23) written at loc_1BC40. Rows whose word0 bit 8/0x10 is
       set already closed the pack in pack_use_dispatch, like B1's
       loc_08ACE/loc_08ABE branches. */
    if ((row_word2 & 0x0Eu) != 0u) {
        int saved = yt2_dialogue_translator_saved(combat->room->party);

        if (saved < 0) {
            combat_sfx(combat, 3u);
        }
        if (saved <= 0) {
            combat->dialogue_picker_open = 1;
            combat->dialogue_picker_translate = 1;
            combat->dialogue_picker_itemuse = 1;
            combat->dialogue_picker_item = id;
            combat->dialogue_picker_pack_member = pack_member;
            combat->picker_lore_record_id = record_id;
            combat->picker_lore_row_word2 = row_word2;
            /* fn_0A834 paints the dialog-11 prompt over the
               current frame (fn_06F86 wipe first) before polling;
               a bare present would leave the pack frame up, and a
               full repaint would repaint the chapter logo. */
            chest_side_panel_clear(combat, 1u);
            yt2_text_draw(combat->surface, 240, 96, "WHO WILL", 0x8Au);
            yt2_text_draw(combat->surface, 240, 102, "TRANSLATE?",
                          0x8Au);
            if (present != NULL) {
                present(context);
            }
            return;
        }
        if (combat_lore_open(combat, record_id, row_word2,
                             &combat->room->party->roster[saved - 1])) {
            (void)yt2_combat_repaint(combat, present, context);
        }
        return;
    }
    {
        int saved = yt2_dialogue_translator_saved(combat->room->party);
        const yt2_character *translator =
            saved > 0 ? &combat->room->party->roster[saved - 1] : NULL;

        if (combat_lore_open(combat, record_id, row_word2, translator)) {
            (void)yt2_combat_repaint(combat, present, context);
        }
    }
}

static void combat_lore_paint(yt2_combat *combat)
{
    const yt2_picture_group *group;
    const uint8_t *pic;

    if (!combat->lore_open) {
        return;
    }
    group = yt2_pictures_group(combat->pictures, 1u);
    pic = yt2_picture_data(combat->pictures, 1u, combat->lore_pic);
    if (group != NULL && pic != NULL) {
        yt2_surface_blit_transparent(combat->surface,
                                     (int)combat->lore_pic_x,
                                     (int)combat->lore_pic_y, pic,
                                     group->width, group->height, 0xFFu);
    }
    for (unsigned int pass = 0u;
         pass < (combat->lore_shadow ? 2u : combat->lore_col_count);
         pass++) {
        unsigned int col = combat->lore_shadow ? (pass == 0u ? 0u : 1u) : pass;

        if (!combat->lore_shadow && pass >= combat->lore_col_count) {
            break;
        }
        {
            uint16_t x0 = combat->lore_cols[col][0];
            uint16_t y0 = combat->lore_cols[col][1];
            uint8_t color = (uint8_t)combat->lore_cols[col][2];
            unsigned int first = combat->lore_pos +
                                 (combat->lore_shadow
                                      ? 0u
                                      : col * combat->lore_per_col);
            unsigned int count = 0u;
            unsigned int at = 0u;
            unsigned int word_index = 0u;

            if (first >= combat->lore_lines) {
                continue;
            }
            count = combat->lore_per_col;
            if (count > combat->lore_lines - first) {
                count = combat->lore_lines - first;
            }
            /* Skip to the first line of this column. */
            for (unsigned int skip = 0u; skip < first && at < combat->lore_avail;
                 skip++) {
                while (at < combat->lore_avail &&
                       combat->world->bytes[combat->lore_off + at] != 0u) {
                    at++;
                }
                at++;
            }
            for (unsigned int line = 0u; line < count; line++) {
                unsigned int len = 0u;
                unsigned int pos = 0u;
                unsigned int line_words = 0u;
                int x = (int)x0;
                int y = (int)y0 + (int)line * (int)YT2_TEXT_GLYPH_HEIGHT;

                while (at + len < combat->lore_avail &&
                       combat->world->bytes[combat->lore_off + at + len] != 0u) {
                    len++;
                }
                while (pos < len) {
                    char word[64];
                    unsigned int wlen = 0u;
                    unsigned int bank;

                    if (combat->world->bytes[combat->lore_off + at + pos] ==
                        ' ') {
                        x += (int)YT2_TEXT_GLYPH_WIDTH;
                        pos++;
                        continue;
                    }
                    while (pos + wlen < len &&
                           combat->world->bytes[combat->lore_off + at + pos +
                                                wlen] != ' ' &&
                           wlen < sizeof(word) - 1u) {
                        word[wlen] =
                            (char)combat->world->bytes[combat->lore_off + at +
                                                      pos + wlen];
                        wlen++;
                    }
                    word[wlen] = '\0';
                    bank = (word_index % 5u) < combat->lore_zeros
                               ? 0u
                               : combat->lore_bank;
                    yt2_text_draw_bank(combat->surface, x, y, word, color,
                                       bank);
                    x += (int)yt2_text_width(word);
                    word_index++;
                    line_words++;
                    pos += wlen;
                    while (pos < len &&
                           combat->world->bytes[combat->lore_off + at + pos] ==
                               ' ' &&
                           wlen == 0u) {
                        break;
                    }
                }
                /* fn_19010/sub_1912E: a blank line (empty or all
                   spaces) still consumes one word-pattern slot. */
                if (line_words == 0u) {
                    word_index++;
                }
                at += len + 1u;
            }
        }
    }
}

static int combat_lore_advance(yt2_combat *combat, int esc,
                               yt2_room_present_fn present, void *context)
{
    if (esc || combat->lore_pos + combat->lore_per_page >=
                   combat->lore_lines) {
        combat->lore_open = 0;
        if (combat->pack_open != 0u) {
            for (unsigned int i = 1u; i <= 4u; i++) {
                if ((combat->pack_open & (0x4000u >> (i - 1u))) != 0u) {
                    pack_paint_member(combat, i);
                }
            }
        }
        return yt2_combat_repaint(combat, present, context);
    }
    combat->lore_pos += combat->lore_per_page;
    return yt2_combat_repaint(combat, present, context);
}

/* fn_199FB dialog text block: wipe the side panel, paint the
   lines at (240,96) in 0x8A, present. */
static void combat_dialog_text(yt2_combat *combat,
                               const char *const *lines, unsigned int count,
                               yt2_room_present_fn present, void *context)
{
    chest_side_panel_clear(combat, 1);
    for (unsigned int i = 0u; i < count; i++) {
        yt2_text_draw(combat->surface, 240, 96 + (int)i * 6, lines[i],
                      0x8Au);
    }
    if (present != NULL) {
        present(context);
    }
}

/* fn_179C4 8000h arm (repaired weapon): the found slot's id
   becomes its count word (the pristine subtype) in place and
   the count clears; an equipment slot also clears its wear
   counter (BE/C0/C2 by slot).  No weight falls. */
static void combat_weapon_repaired_transform(yt2_combat *combat,
                                             unsigned int id)
{
    yt2_party *party = combat->room->party;
    unsigned int i;

    combat_flush_staged(combat);
    for (i = 0u; i < YT2_POOL_SLOTS; i++) {
        if (party->pool[i].id == id) {
            party->pool[i].id = party->pool[i].count;
            party->pool[i].count = 0u;
            return;
        }
    }
    for (i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;
        unsigned int j;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        for (j = 0u; j < YT2_PACK_SLOTS; j++) {
            if (member->pack[j].id == id) {
                member->pack[j].id = member->pack[j].count;
                member->pack[j].count = 0u;
                return;
            }
        }
        for (j = 0u; j < YT2_EQUIPMENT_SLOTS; j++) {
            if (member->equipment[j].id == id) {
                member->equipment[j].id = member->equipment[j].count;
                member->equipment[j].count = 0u;
                if (j == 0u) {
                    member->wear[0] = 0u;
                } else if (j == 2u) {
                    member->wear[1] = 0u;
                } else if (j == 3u) {
                    member->wear[2] = 0u;
                }
                return;
            }
        }
    }
}

/* fn_1C64A resolve: repair-tier roll against the 6B84h table. */
static void combat_resolve_weapon_use(yt2_combat *combat, unsigned int slot,
                                    unsigned int id, unsigned int ax_base,
                                    yt2_room_present_fn present,
                                    void *context)
{
    static const char *const fail_plain[4] = {
        "YOUR ATTEMPT", "TO REPAIR", "THE ITEM HAS", "FAILED."};
    static const char *const fail_destroyed[6] = {
        "YOUR ATTEMPT", "TO REPAIR", "THE ITEM HAS", "FAILED!  THE",
        "ITEM WAS", "DESTROYED."};
    static const char *const repaired[2] = {"THE ITEM IS", "REPAIRED."};
    yt2_character *member = &combat->room->party->roster[slot - 1u];
    int repair = (int)member->current.skills.repair;
    int tier_off = repair < 0x32 ? 0
                   : repair < 0x41 ? 4
                   : repair < 0x50 ? 8
                   : repair < 0x5F ? 12
                                   : 16;
    uint16_t lo = yt2_weapon_table_at((int)ax_base, tier_off, 0);
    uint16_t hi = yt2_weapon_table_at((int)ax_base, tier_off, 1);
    unsigned int roll = yt2_create_rand(&combat->room->rng_seed,
                                        combat->room->time_word, 100u);

    if (roll < lo) {
        combat_sfx(combat, 0x28u);
        combat_dialog_text(combat, fail_destroyed, 6u, present, context);
        (void)combat_transfer_consume(combat, id);
    } else if (roll <= hi) {
        combat_sfx(combat, 7u);
        combat_dialog_text(combat, repaired, 2u, present, context);
        combat_weapon_repaired_transform(combat, id);
    } else {
        combat_dialog_text(combat, fail_plain, 4u, present, context);
    }
    combat_dialogue_save_party(combat);
}

/* fn_1C64A entry: cached fit member resolves directly, else the
   dialog-9 member picker opens. */
static void combat_weapon_use(yt2_combat *combat, unsigned int id,
                              unsigned int ax_base,
                              yt2_room_present_fn present, void *context)
{
    /* fn_1C64A entry flushes staged stores (fn_19AC4). */
    combat_flush_staged(combat);
    if (combat->weapon_saved_member != 0u &&
        combat->weapon_saved_member <= YT2_ROSTER_SLOTS &&
        (combat->room->party->roster[combat->weapon_saved_member - 1u]
             .status &
         0x1C40u) == 0u) {
        combat_resolve_weapon_use(combat, combat->weapon_saved_member, id,
                                  ax_base, present, context);
        return;
    }
    combat->weapon_saved_member = 0u;
    combat->dialogue_picker_open = 1;
    combat->dialogue_picker_translate = 0;
    combat->dialogue_picker_itemuse = 0;
    combat->picker_weapon_item_id = id;
    combat->picker_weapon_ax_base = ax_base;
    if (present != NULL) {
        present(context);
    }
}

/* fn_18709 hourglass receipt (sub_186B6 clock split): time and
   date lines over the wiped side panel. */
static void combat_hourglass(yt2_combat *combat,
                             yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int scene = party->scene;
    unsigned int hour;
    unsigned int minute;
    const char *ampm = scene > 0x2CFu ? "PM" : "AM";
    char line[32];

    chest_side_panel_clear(combat, 1);
    combat->room->f505e |= 0x100u;
    if (scene <= 59u) {
        hour = 12u;
        minute = scene;
    } else if (scene <= 0x30Bu) {
        hour = scene / 60u;
        minute = scene % 60u;
    } else {
        hour = scene / 60u - 12u;
        minute = scene % 60u;
    }
    snprintf(line, sizeof(line), "%02u:%02u %s", hour, minute, ampm);
    yt2_text_draw(combat->surface, 240, 96, line, 0x0Fu);
    /* fn_18709 prints v_94ED (month) then v_94EB (day): MM/DD. */
    snprintf(line, sizeof(line), "%02u/%02u/%04u", party->month,
             party->day, party->year);
    yt2_text_draw(combat->surface, 240, 102, line, 0x0Fu);
    if (present != NULL) {
        present(context);
    }
}

/* fn_1DC94 spell item entry: name paint, record load, dialog-32
   USE/LEARN choice on row&0x200. */
static void combat_spell_item_use(yt2_combat *combat,
                                  unsigned int pack_member,
                                  unsigned int id, const uint8_t *row,
                                  yt2_room_present_fn present,
                                  void *context)
{
    yt2_cast_spell record;
    unsigned int spell_id;

    combat_item_name_side_panel(combat, id);
    spell_id = combat_read16(row + 4);
    if (yt2_dialogue_spell_record(combat->world->bytes, combat->world->size,
                                  spell_id, &record) != YT2_STATUS_OK) {
        return;
    }
    if ((combat_read16(row + 2) & 0x200u) != 0u) {
        combat->spell_choice_open = 1;
        combat->spell_choice_item_id = id;
        combat->spell_choice_spell_id = spell_id;
        combat->spell_choice_pack_member = pack_member;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    combat_spell_cast_tail(combat, pack_member, id, &record, spell_id,
                           present, context);
}

/* sub_1DDE1/sub_1DE24: grey out (overlay 8000h) assigned members
   who already know the spell, lack the w9a status bits, or are
   under the record's level requirement; stop at the first empty
   assigned slot. Cleared when the picker closes. */
static void combat_learn_mark(yt2_combat *combat, unsigned int spell_id)
{
    yt2_party *party = combat->room->party;
    yt2_cast_spell record;

    if (yt2_dialogue_spell_record(combat->world->bytes,
                                  combat->world->size, spell_id,
                                  &record) != YT2_STATUS_OK) {
        return;
    }
    for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;
        unsigned int word;
        int known = 0;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            break;
        }
        member = &party->roster[slot - 1u];
        word = (spell_id - 1u) / 16u;
        if (word < YT2_SPELLBOOK_WORDS) {
            known = (member->spellbook[word] &
                     (uint16_t)(0x8000u >> ((spell_id - 1u) % 16u))) != 0u;
        }
        if (known ||
            (member->status & (record.w9a & 0x3Fu)) == 0u ||
            member->level < record.req_level) {
            member->overlay |= 0x8000u;
        }
    }
}

static void combat_learn_clear(yt2_combat *combat)
{
    yt2_party *party = combat->room->party;

    if (party == NULL) {
        return;
    }
    for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
        unsigned int slot = party->assigned[i];

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            break;
        }
        party->roster[slot - 1u].overlay &= 0x7FFFu;
    }
}

static int combat_spell_choice_key(yt2_combat *combat, unsigned int ascii,
                                   yt2_room_present_fn present,
                                   void *context)
{
    if (ascii == 0x1Bu) {
        combat->spell_choice_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

static int combat_spell_choice_click(yt2_combat *combat, int x, int y,
                                     int right,
                                     yt2_room_present_fn present,
                                     void *context)
{
    if (right) {
        combat->spell_choice_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    if (x >= 240 && x <= 311 && y >= 120 && y <= 125) {
        yt2_cast_spell record;

        combat->spell_choice_open = 0;
        if (yt2_dialogue_spell_record(combat->world->bytes,
                                      combat->world->size,
                                      combat->spell_choice_spell_id,
                                      &record) == YT2_STATUS_OK) {
            combat_spell_cast_tail(combat,
                                   combat->spell_choice_pack_member,
                                   combat->spell_choice_item_id, &record,
                                   combat->spell_choice_spell_id, present,
                                   context);
        }
        return YT2_STATUS_OK;
    }
    if (x >= 240 && x <= 311 && y >= 132 && y <= 137) {
        combat->spell_choice_open = 0;
        combat->dialogue_picker_open = 1;
        combat->dialogue_picker_itemuse = 1;
        combat->dialogue_picker_item = combat->spell_choice_item_id;
        combat->dialogue_picker_pack_member =
            combat->spell_choice_pack_member;
        combat->picker_learn_spell_id = combat->spell_choice_spell_id;
        combat->picker_learn_item_id = combat->spell_choice_item_id;
        combat_learn_mark(combat, combat->spell_choice_spell_id);
        if (present != NULL) {
            present(context);
        }
        return YT2_STATUS_OK;
    }
    /* Outside the id 5..7 rows fn_0A834 (0x1000-mode) repolls. */
    return YT2_STATUS_OK;
}

/* Brown Potion exchange (loc_1B1C5/loc_1B195 + sub_1B2CC): pay
   min(100, purse) of the primary currency, receive pay/divisor
   (chemistry tiers) of the secondary; the potion is consumed. */
static void combat_temple_convert(yt2_combat *combat, int ore_primary,
                                  yt2_room_present_fn present,
                                  void *context)
{
    yt2_party *party = combat->room->party;
    yt2_character *member = &party->roster[combat->temple_member - 1u];
    uint8_t *primary = ore_primary ? party->ore : party->nuore;
    uint8_t *secondary = ore_primary ? party->nuore : party->ore;
    uint32_t purse = combat_cast_bcd_value(primary);
    uint32_t pay;
    uint32_t amount;
    unsigned int divisor;
    char number[16];

    combat->temple_choice_open = 0;
    if (purse < 10u) {
        static const char *const lines[4] = {"YOU MUST    ",
                                             "HAVE AT     ",
                                             "LEAST 10    ",
                                             "UNITS.      "};

        combat_dialog_text(combat, lines, 4u, present, context);
        return;
    }
    pay = purse < 100u ? purse : 100u;
    if (member->current.skills.chemistry >= 110u) {
        divisor = 2u;
    } else if (member->current.skills.chemistry >= 95u) {
        divisor = 4u;
    } else if (member->current.skills.chemistry >= 80u) {
        divisor = 5u;
    } else {
        divisor = 10u;
    }
    amount = pay / divisor;
    combat_cast_bcd_set(primary, purse - pay);
    combat_cast_bcd_set(secondary,
                        combat_cast_bcd_value(secondary) + amount);
    chest_side_panel_clear(combat, 1);
    yt2_text_draw(combat->surface, 240, 96,
                  ore_primary ? "    NUORE" : "    MAGIC", 0x8Au);
    yt2_text_draw(combat->surface, 240, 102,
                  ore_primary ? "CREATED" : "ORE CREATED.", 0x8Au);
    snprintf(number, sizeof(number), "%u", (unsigned int)amount);
    yt2_text_draw(combat->surface, 240, 108, number, 0x0Fu);
    combat_sfx(combat, 7u);
    (void)combat_transfer_consume(combat, 0x1Cu);
    for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
        combat->quick_access[i].id = party->pool[i].id;
        combat->quick_access[i].count = party->pool[i].count;
    }
    combat_dialogue_save_party(combat);
    (void)yt2_combat_repaint(combat, present, context);
}

/* Dialog 23 (0x8000-mode): click rows return table ids over
   y120..143; the caller matches 5 (y120 row, ore primary) and 7
   (y132 row, nuore primary) — the printed YES/NO rows return 6/8
   and abort, as do Y/Enter (6) and N/ESC (8). Bug-compatible. */
static int combat_temple_choice_click(yt2_combat *combat, int x, int y,
                                      int right,
                                      yt2_room_present_fn present,
                                      void *context)
{
    if (right || x < 240 || x > 311) {
        return YT2_STATUS_OK;
    }
    if (y >= 120 && y <= 125) {
        combat_temple_convert(combat, 1, present, context);
    } else if (y >= 132 && y <= 137) {
        combat_temple_convert(combat, 0, present, context);
    } else if (y >= 126 && y <= 143) {
        combat->temple_choice_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

static int combat_temple_choice_key(yt2_combat *combat, unsigned int ascii,
                                    yt2_room_present_fn present,
                                    void *context)
{
    if (ascii == 'Y' || ascii == 'y' || ascii == 0x1Bu || ascii == 'N' ||
        ascii == 'n' || ascii == '\r' || ascii == '\n') {
        combat->temple_choice_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

/* fn_0A444 ground drop: validity gate (fn_15A56), then the
   dialog-4 confirm.  YES flushes container contents and clears
   the cursor (no ground spawn exists on the asm path). */
/* fn_15A56: locked when the carried item's def flag 1 is set, or
   any item nested in its container stores (depth <= 3) has it. */
static int combat_bag_locked_scan(yt2_combat *combat,
                                  unsigned int store_index,
                                  unsigned int depth)
{
    size_t base = (size_t)store_index * YT2_SAVE_STORE_SIZE;
    const uint8_t *store;

    if (combat->paperdoll.store_base == NULL ||
        base + YT2_SAVE_STORE_SIZE > combat->paperdoll.store_size) {
        return 0;
    }
    store = combat->paperdoll.store_base + base;
    for (unsigned int i = 0u; i < YT2_CONTAINER_CELLS; i++) {
        uint16_t cid = combat_read16(store + 2u + i * 4u);
        const uint8_t *cdef = NULL;
        uint16_t flags;

        if (cid == 0u) {
            continue; /* B1 scans past holes (sub_15AD5) */
        }
        if (combat_item(combat, cid, &cdef, NULL) != YT2_STATUS_OK ||
            cdef == NULL) {
            continue;
        }
        flags = combat_read16(cdef + 12u);
        if ((flags & 1u) != 0u) {
            return 1;
        }
        if (depth < 3u && (flags & 0x2000u) != 0u &&
            combat_bag_locked_scan(
                combat, combat_read16(store + 4u + i * 4u), depth + 1u)) {
            return 1;
        }
    }
    return 0;
}

/* fn_0A35A ground-drop container flush (sub_0A412/sub_0A3E6):
   every store in the dropped bag's chain (the bag's own store,
   each nested container's store, each store nested in those,
   depth <= 3) is overwritten with a zeroed record whose head
   word links it onto the free-store list (B1 v_95FF), in flush
   order innermost-first: grandchild stores in cell order, then
   the child store, then the bag's own store last, which becomes
   the new free-list head.  Contents are not spawned anywhere
   (no ground-spawn leg on this path); the freed stores are what
   later allocations reuse (fn_16532). */
static uint8_t *combat_bag_store_at(yt2_combat *combat,
                                    unsigned int store_index)
{
    size_t base = (size_t)store_index * YT2_SAVE_STORE_SIZE;

    if (combat->paperdoll.store_base == NULL ||
        base + YT2_SAVE_STORE_SIZE > combat->paperdoll.store_size) {
        return NULL;
    }
    return combat->paperdoll.store_base + base;
}

static void combat_bag_store_release(yt2_combat *combat,
                                     unsigned int store_index)
{
    uint8_t *store = combat_bag_store_at(combat, store_index);
    uint16_t head = 0u;

    if (store == NULL) {
        return;
    }
    if (combat->paperdoll.store_free != NULL) {
        head = *combat->paperdoll.store_free;
    }
    memset(store, 0, YT2_SAVE_STORE_SIZE);
    combat_write16(store, head);
    if (combat->paperdoll.store_free != NULL) {
        *combat->paperdoll.store_free = (uint16_t)store_index;
    }
}

static void combat_bag_drop_flush(yt2_combat *combat,
                                  unsigned int store_index)
{
    uint8_t level1[YT2_SAVE_STORE_SIZE];
    uint8_t level2[YT2_SAVE_STORE_SIZE];
    const uint8_t *store = combat_bag_store_at(combat, store_index);

    memset(level1, 0, sizeof(level1));
    if (store != NULL) {
        memcpy(level1, store, sizeof(level1));
    }
    for (unsigned int i = 0u; i < YT2_CONTAINER_CELLS; i++) {
        uint16_t cid = combat_read16(level1 + 2u + i * 4u);
        const uint8_t *cdef = NULL;
        unsigned int nested;
        const uint8_t *nstore;

        if (cid == 0u ||
            combat_item(combat, cid, &cdef, NULL) != YT2_STATUS_OK ||
            cdef == NULL ||
            (combat_read16(cdef + 12u) & 0x2000u) == 0u) {
            continue;
        }
        nested = combat_read16(level1 + 4u + i * 4u);
        memset(level2, 0, sizeof(level2));
        nstore = combat_bag_store_at(combat, nested);
        if (nstore != NULL) {
            memcpy(level2, nstore, sizeof(level2));
        }
        for (unsigned int j = 0u; j < YT2_CONTAINER_CELLS; j++) {
            uint16_t cid2 = combat_read16(level2 + 2u + j * 4u);
            const uint8_t *cdef2 = NULL;

            if (cid2 == 0u ||
                combat_item(combat, cid2, &cdef2, NULL) !=
                    YT2_STATUS_OK ||
                cdef2 == NULL ||
                (combat_read16(cdef2 + 12u) & 0x2000u) == 0u) {
                continue;
            }
            combat_bag_store_release(
                combat, combat_read16(level2 + 4u + j * 4u));
        }
        combat_bag_store_release(combat, nested);
    }
    combat_bag_store_release(combat, store_index);
}

static int combat_carried_locked(yt2_combat *combat)
{
    const uint8_t *def = NULL;
    uint16_t flags;

    if (combat_item(combat, combat->chest_carried, &def, NULL) !=
            YT2_STATUS_OK ||
        def == NULL) {
        return 1;
    }
    flags = combat_read16(def + 12u);
    if ((flags & 1u) != 0u) {
        return 1;
    }
    if ((flags & 0x2000u) == 0u) {
        return 0;
    }
    /* Flush staged edits first (fn_19AC4), then scan the carried
       bag's store chain. */
    combat_flush_staged(combat);
    return combat_bag_locked_scan(combat, combat->chest_carried_count, 1u);
}

static int combat_try_drop_confirm(yt2_combat *combat,
                                   yt2_room_present_fn present,
                                   void *context)
{
    const uint8_t *def = NULL;

    if (combat->chest_cursor == 0u || combat->chest_carried == 0u) {
        return 0;
    }
    if (combat_item(combat, combat->chest_carried, &def, NULL) !=
            YT2_STATUS_OK ||
        def == NULL || combat_carried_locked(combat)) {
        /* fn_0A444 head: fn_06EA4 wipes the name panel first. */
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        combat->chest_side_panel_lines = 0u;
        combat_sfx(combat, 3u);
        (void)yt2_combat_repaint(combat, present, context);
        return 1;
    }
    combat->drop_confirm_open = 1;
    (void)yt2_combat_repaint(combat, present, context);
    return 1;
}

static int combat_drop_confirm_click(yt2_combat *combat, int x, int y,
                                     int right,
                                     yt2_room_present_fn present,
                                     void *context)
{
    unsigned int hit = 0u;

    if (right) {
        combat->drop_confirm_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    if (x >= 240 && x <= 311 && y >= 120 && y <= 125) {
        hit = 5u;
    } else if (x >= 240 && x <= 311 && y >= 132 && y <= 137) {
        hit = 7u;
    }
    if (hit == 5u) {
        const uint8_t *def = NULL;

        if (combat_item(combat, combat->chest_carried, &def, NULL) ==
                YT2_STATUS_OK &&
            def != NULL && (combat_read16(def + 12) & 0x2000u) != 0u) {
            unsigned int member = combat->pack_current != 0u
                                      ? combat->pack_current
                                      : 1u;

            pack_flush_member(combat, member);
            /* fn_0A444 YES tail: fn_0A35A frees the dropped
               bag's whole store chain onto the free list.  The
               member flush above lands first so no staged slot
               can resurrect a freed store on pack close. */
            combat_bag_drop_flush(combat, combat->chest_carried_count);
        }
        combat->chest_cursor = 0u;
        combat->chest_carried = 0u;
        combat->chest_carried_weight = 0u;
        combat->chest_carried_count = 0u;
        combat->drop_confirm_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    if (hit == 7u) {
        combat->drop_confirm_open = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

static void combat_item_use(yt2_combat *combat, unsigned int pack_member,
                            unsigned int id, yt2_room_present_fn present,
                            void *context)
{
    yt2_party *party = combat->room->party;
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    unsigned int t;

    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK || def == NULL) {
        return;
    }
    if (yt2_item_param_row2(combat->items, def) != NULL) {
        /* fn_1AEAE (v_0CE4 second row): name paint, member pick,
           stat-leg pairs applied permanently (fn_0AB61/fn_0ABEC). */
        combat_item_name_side_panel(combat, id);
        combat->dialogue_picker_open = 1;
        combat->dialogue_picker_itemuse = 1;
        combat->dialogue_picker_item = id;
        combat->dialogue_picker_pack_member = pack_member;
        combat->picker_statleg = 1;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id == 8u || id == 14u || id == 11u) {
        /* Equip timer equipment (fn_10B7E): 9469 bit + counter, and
           the found slot's id lights in place (8->9, 14->15,
           11->12). The 50F6 timer-tick arm rides the S0FBA slice. */
        static const uint16_t bits[3] = {0x2000u, 0x0800u, 0x0400u};

        if ((party->transfer_flags & 2u) != 0u) {
            combat_sfx(combat, 3u);
            return;
        }
        t = id == 8u ? 0u : id == 14u ? 1u : 2u;
        party->transfer_flags |= bits[t];
        party->equip_counts[t]++;
        (void)combat_timer_transform(combat, id, id + 1u);
        pack_paint_member(combat, pack_member);
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id == 9u || id == 15u || id == 12u) {
        /* Consume timer equipment (fn_10AEE): lit slot rewrites to
           its unlit id; the unit is not deleted. */
        t = id == 9u ? 0u : id == 15u ? 1u : 2u;
        (void)combat_timer_off(combat, t);
        pack_paint_member(combat, pack_member);
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id == 0x1Eu || id == 0x1Fu) {
        /* Map items: tool_play opens the overhead map modal. */
        combat->map_use_item = id;
        return;
    }
    if (id == 0x20u) {
        /* Lockpick (fn_1AD22): member pick, then the facing-door
           attempt in the picker confirm. */
        combat->dialogue_picker_open = 1;
        combat->dialogue_picker_itemuse = 1;
        combat->dialogue_picker_item = id;
        combat->dialogue_picker_pack_member = pack_member;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id >= 0x21u && id <= 0x2Fu) {
        /* Key items (fn_19CD2 keyring match). */
        combat_keyring_use(combat, id, row, present, context);
        return;
    }
    if ((id >= 0x12u && id <= 0x1Du) || id == 0x240u) {
        /* Potions (fn_1AFF2): word0&2 drinks via the member picker;
           word0&1 (25/26/27/576) is a thrown attack via the
           fn_199A8 target wait; v_5162 (576) joins the range. */
        if (row != NULL && (combat_read16(row) & 2u) != 0u) {
            combat->dialogue_picker_open = 1;
            combat->dialogue_picker_itemuse = 1;
            combat->dialogue_picker_item = id;
            combat->dialogue_picker_pack_member = pack_member;
            if (present != NULL) {
                present(context);
            }
        } else if (row != NULL && (combat_read16(row) & 1u) != 0u) {
            if ((combat->room->f5064 & 0x1000u) != 0u && id == 0x240u) {
                /* Formal flask: buzz abort, not consumed. */
                combat_sfx(combat, 3u);
                if (present != NULL) {
                    present(context);
                }
            } else {
                (void)combat_password_target_begin(combat, 2, id,
                                                    present, context);
            }
        } else if (id == 0x1Cu) {
            /* Brown Potion (word0 = 0): temple currency exchange
               (loc_1B124): member pick, then dialog 23. */
            combat->dialogue_picker_open = 1;
            combat->dialogue_picker_itemuse = 1;
            combat->picker_temple = 1;
            combat->dialogue_picker_item = id;
            combat->dialogue_picker_pack_member = pack_member;
            if (present != NULL) {
                present(context);
            }
        }
        return;
    }
    if (id >= 0x36u && id <= 0x46u) {
        /* Scrolls (fn_1AF47). */
        combat->dialogue_picker_open = 1;
        combat->dialogue_picker_itemuse = 1;
        combat->dialogue_picker_item = id;
        combat->dialogue_picker_pack_member = pack_member;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (id == 7u) {
        /* Hourglass (fn_18709): formal buzzes, explore shows the
           clock receipt (loc_19C1A). */
        if ((combat->room->f5064 & 0x1000u) != 0u) {
            combat_sfx(combat, 3u);
            if (present != NULL) {
                present(context);
            }
            return;
        }
        combat_hourglass(combat, present, context);
        return;
    }
    if (row != NULL &&
        (((combat_read16(def + 12) & 0xC000u) != 0u &&
          (combat_read16(row + 2) & 0x100u) != 0u) ||
         ((combat_read16(def + 12) & 0x800u) != 0u &&
          (combat_read16(row + 2) & 0x40u) != 0u))) {
        /* loc_19C7F: axBase is row word 4 (C000 arm) / word 3
           (800 arm) of the held item's row. */
        unsigned int ax_base =
            (combat_read16(def + 12) & 0xC000u) != 0u
                ? combat_read16(row + 8)
                : combat_read16(row + 6);

        combat_weapon_use(combat, id, ax_base, present, context);
        return;
    }
    if (row != NULL && (combat_read16(row + 2) & 0x600u) != 0u) {
        combat_spell_item_use(combat, pack_member, id, row, present,
                              context);
        return;
    }
    if (row != NULL && (combat_read16(row + 2) & 0x7800u) != 0u) {
        combat_lore_use(combat, pack_member, id, row, present, context);
        return;
    }
    if (row != NULL && (combat_read16(row) & 4u) != 0u) {
        /* Transfer items (fn_1DC44): the door-transfer attempt
           (param-row word0 bit 2, loc_19CAC). */
        int paint = 0;

        if ((combat->room->f5064 & 0x1000u) != 0u) {
            combat_sfx(combat, 3u);
            return;
        }
        (void)combat_transfer_attempt(combat, combat_read16(def + 4),
                                      &paint);
        if (present != NULL) {
            present(context);
        }
        return;
    }
    /* Specials (fn_1B3D6): per-id subs, the dispatch tail. */
    combat_specials_use(combat, id, present, context);
}

/* Pack SPACEBAR modes (loc_08C97): sell 0x10 / enhance 8 / repair 4. */
static int combat_pack_spacebar(yt2_combat *combat,
                                yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    unsigned int id = combat->chest_carried;
    unsigned int mode = combat->dialogue_pack_mode;
    uint32_t gold;

    if (id == 0u ||
        combat_item(combat, id, &def, &row) != YT2_STATUS_OK || def == NULL) {
        return YT2_STATUS_OK;
    }
    gold = combat_cast_bcd_value(party->gold);
    if (mode == 0x10u) {
        yt2_dialogue_keyword keyword;
        uint16_t shop_type = 0u;
        uint32_t price;
        yt2_character *opener = NULL;
        static const char *const refuse[4] = {"\"I HAVE NO  ", "NEED FOR    ",
                                              "THAT TYPE OF", "ITEM.\"      "};

        if (combat->dialogue_open &&
            yt2_dialogue_keyword_at(combat->world->bytes,
                                    combat->world->size, &combat->dialogue,
                                    combat->dialogue.current,
                                    &keyword) == YT2_STATUS_OK) {
            shop_type = keyword.type;
        }
        if ((combat_read16(def + 16u) & shop_type) == 0u) {
            combat_pack_message(combat, refuse, 4u, present, context);
            return YT2_STATUS_OK;
        }
        if (party->active[0] != 0u && party->active[0] <= YT2_ROSTER_SLOTS) {
            opener = &party->roster[party->active[0] - 1u];
        }
        price = yt2_dialogue_sell_price(opener, def);
        /* Sell journal (5100/5104/5106) for the ESC undo. */
        combat->sell_journal_valid = 1;
        combat->sell_journal_id = id;
        combat->sell_journal_count = combat->chest_carried_count;
        combat->sell_journal_weight = combat->chest_carried_weight;
        combat->sell_journal_price = price;
        combat_cast_bcd_set(party->gold, gold + price);
        combat->chest_cursor = 0u;
        combat->chest_carried = 0u;
        combat->chest_carried_count = 0u;
        combat->chest_carried_weight = 0u;
        combat->paperdoll.cursor = 0u;
        combat->paperdoll.carried = 0u;
        combat->paperdoll.carried_count = 0u;
        combat->paperdoll.carried_weight = 0u;
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        combat_gold_paint(combat);
        combat_dialogue_save_party(combat);
        if (present != NULL) {
            present(context);
        }
        return YT2_STATUS_OK;
    }
    if (mode == 8u) {
        static const char *const cant[2] = {"I CAN NOT", "ENHANCE THAT"};
        static const char *const poor[3] = {"YOU DON'T   ", "HAVE ENOUGH ",
                                            "GOLD!       "};
        const uint8_t *next = NULL;
        uint32_t cost;

        if (!combat->dialogue_open ||
            !yt2_dialogue_enhance_eligible(&combat->dialogue, def, row)) {
            combat_pack_message(combat, cant, 2u, present, context);
            return YT2_STATUS_OK;
        }
        if (combat_item(combat, id + 1u, &next, &row) != YT2_STATUS_OK ||
            next == NULL) {
            combat_pack_message(combat, cant, 2u, present, context);
            return YT2_STATUS_OK;
        }
        cost = (combat_cast_bcd_value(next + 4u) *
                    combat->dialogue.price_multiplier +
                50u) /
               100u;
        if (gold < cost) {
            combat_pack_message(combat, poor, 3u, present, context);
            return YT2_STATUS_OK;
        }
        combat_cast_bcd_set(party->gold, gold - cost);
        combat->chest_carried = (uint16_t)(id + 1u);
        /* The staged slot transforms in place (loc_08C97). */
        (void)combat_pack_slot_write(combat, combat->chest_carried,
                                     combat->chest_carried_count);
        combat->paperdoll.carried = combat->chest_carried;
        combat->chest_cursor = chest_def_icon(next);
        combat->paperdoll.cursor = combat->chest_cursor;
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        {
            /* Restage (fn_0CD82) + receipt for the enhanced item. */
            yt2_character *member = NULL;
            uint8_t staged[4];
            const uint8_t *price = NULL;
            unsigned int asi = combat->pack_current;

            if (asi >= 1u && asi <= YT2_PARTY_ASSIGNED_MAX &&
                party->assigned[asi - 1u] != 0u) {
                member = &party->roster[party->assigned[asi - 1u] - 1u];
            }
            if (combat_pack_staged_price(combat, combat->chest_carried,
                                         next, staged)) {
                price = staged;
            }
            combat_item_receipt(combat, combat->chest_carried, 0u,
                                member, price);
        }
        combat_dialogue_save_party(combat);
        if (present != NULL) {
            present(context);
        }
        return YT2_STATUS_OK;
    }
    if (mode == 4u) {
        static const char *const cant[2] = {"I CAN NOT", "REPAIR THAT"};
        static const char *const poor[3] = {"YOU DON'T   ", "HAVE ENOUGH ",
                                            "GOLD!       "};
        uint8_t staged[4];
        uint32_t cost;

        if (!yt2_dialogue_repair_eligible(def, row) ||
            !combat_pack_staged_price(combat, id, def, staged)) {
            combat_pack_message(combat, cant, 2u, present, context);
            return YT2_STATUS_OK;
        }
        cost = combat_cast_bcd_value(staged);
        if (gold < cost) {
            combat_pack_message(combat, poor, 3u, present, context);
            return YT2_STATUS_OK;
        }
        combat_cast_bcd_set(party->gold, gold - cost);
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        /* Wear-word swap (sub_09206): carried id := carried count
           word (the pristine subtype), count := 0. */
        combat->chest_carried = (uint16_t)combat->chest_carried_count;
        combat->chest_carried_count = 0u;
        /* The staged slot swaps in place (sub_09206). */
        (void)combat_pack_slot_write(combat, combat->chest_carried, 0u);
        combat->paperdoll.carried = combat->chest_carried;
        combat->paperdoll.carried_count = 0u;
        {
            /* Restage + receipt for the repaired item (sub_09206
               tail): fn_0CD82 with count 0 copies nothing
               (fn_02262(0)), leaving the staged price zeroed, so
               the receipt's COST line reads 0. */
            const uint8_t *new_def = NULL;
            yt2_character *member = NULL;
            unsigned int asi = combat->pack_current;
            uint8_t staged2[4] = {0u, 0u, 0u, 0u};
            const uint8_t *price2 = NULL;

            if (asi >= 1u && asi <= YT2_PARTY_ASSIGNED_MAX &&
                party->assigned[asi - 1u] != 0u) {
                member = &party->roster[party->assigned[asi - 1u] - 1u];
            }
            if (combat_item(combat, combat->chest_carried, &new_def,
                            NULL) == YT2_STATUS_OK &&
                new_def != NULL) {
                price2 = staged2;
                combat->chest_cursor = chest_def_icon(new_def);
                combat->paperdoll.cursor = combat->chest_cursor;
            }
            combat_item_receipt(combat, combat->chest_carried, 0u,
                                member, price2);
        }
        combat_dialogue_save_party(combat);
        if (present != NULL) {
            present(context);
        }
        return YT2_STATUS_OK;
    }
    return YT2_STATUS_OK;
}

/*
 * fn_16925: right-press on a member paperdoll. The shared verb stages
 * containers and reports examined hits; vanilla stays silent on
 * those (not even a name), enhanced paints the name+stats receipt.
 */
/*
 * loc_08A7A divert (shared by the pack right-press examine and the
 * pack 'M' key): row word0 bit 8 closes the pack (sub_09032) and
 * bit 0x10 buzzes (f5060&0x80) or closes with SFX 1; either way the
 * pack loop then exits with v_50CC=2 and the caller runs fn_19B42
 * outside the pack (loc_00465 / loc_068DE), so the use dispatch
 * follows the close here. Plain rows dispatch in-pack.
 */
static void combat_pack_use_dispatch(yt2_combat *combat, unsigned int member,
                                     unsigned int id,
                                     yt2_room_present_fn present,
                                     void *context)
{
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    unsigned int i;

    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK ||
        def == NULL) {
        return;
    }
    if (row != NULL && (combat_read16(row) & 8u) != 0u) {
        if ((combat->room->f5060 & 0x80u) != 0u) {
            combat_sfx(combat, 3u);
            if (present != NULL) {
                present(context);
            }
            return;
        }
        for (i = 1u; i <= 4u; i++) {
            pack_flush_member(combat, i);
        }
        combat->pack_open = 0u;
        combat->pack_current = 0u;
        combat->chest_side_panel_lines = 0u;
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        combat->chest_compass_fresh = 1u;
        combat->member_page = 1u;
        (void)yt2_combat_repaint(combat, present, context);
    } else if (row != NULL && (combat_read16(row) & 0x10u) != 0u) {
        if ((combat->room->f5060 & 0x80u) != 0u) {
            combat_sfx(combat, 3u);
            if (present != NULL) {
                present(context);
            }
            return;
        }
        combat_sfx(combat, 1u);
        for (i = 1u; i <= 4u; i++) {
            pack_flush_member(combat, i);
        }
        combat->pack_open = 0u;
        combat->pack_current = 0u;
        combat->chest_side_panel_lines = 0u;
        chest_side_panel_clear(combat, 1);
        combat->room->f505e &= (uint16_t)~0x100u;
        combat->chest_compass_fresh = 1u;
        combat->member_page = 1u;
        (void)yt2_combat_repaint(combat, present, context);
    }
    combat_item_use(combat, member, id, present, context);
}

static void pack_examine(yt2_combat *combat, unsigned int member, int x,
                         int y, yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int slot;
    yt2_character *character;
    unsigned int id;
    unsigned int examined = 0u;
    const uint8_t *def;
    const uint8_t *row;
    int outcome;

    if (member == 0u || member > 4u) {
        return;
    }
    slot = party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return;
    }
    character = &party->roster[slot - 1u];
    id = yt2_paperdoll_hit(pack_origins[member - 1u][0],
                      pack_origins[member - 1u][1], x, y);
    combat->paperdoll.cursor = combat->chest_cursor;
    combat->paperdoll.carried = combat->chest_carried;
    combat->paperdoll.carried_count = combat->chest_carried_count;
    combat->paperdoll.carried_weight = combat->chest_carried_weight;
    outcome = yt2_paperdoll_right(&combat->paperdoll, character, slot, id,
                             &examined);
    combat->chest_cursor = combat->paperdoll.cursor;
    combat->chest_carried = combat->paperdoll.carried;
    combat->chest_carried_count = combat->paperdoll.carried_count;
    combat->chest_carried_weight = combat->paperdoll.carried_weight;
    if (outcome == YT2_PAPERDOLL_CHANGED) {
        pack_paint_member(combat, member);
        combat->member_page = 1;
        if (present != NULL) {
            present(context);
        }
        return;
    }
    if (outcome != YT2_PAPERDOLL_EXAMINED || examined == 0u) {
        return;
    }
    /* fn_16925 gate (def&0x100 or fn_1DC1A), then the loc_08A7A
       divert on row word0: bit 8 closes the pack (sub_09032),
       bit 0x10 buzzes (f5060&0x80) or closes with SFX 1; else
       fn_19B42. Enhanced keeps the receipt path below. */
    if (!yt2_boot_enhanced()) {
        if (combat_item(combat, examined, &def, &row) != YT2_STATUS_OK ||
            def == NULL || !yt2_dialogue_quick_usable(def, row)) {
            return;
        }
        combat_pack_use_dispatch(combat, member, examined, present, context);
        return;
    }
    /* Enhanced receipt: the fn_11D04 body (pack member gates). */
    if (combat_item(combat, examined, &def, &row) != YT2_STATUS_OK) {
        return;
    }
    combat_item_receipt(combat, examined, 0u, character, NULL);
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
}

/*
 * fn_1672C: left-press on a member paperdoll. The shared verb moves the
 * item; the pane repaints (B1 fn_1658F) and the side panel takes the
 * carried name (B1 fn_11F83 tail). Returns 1 on success (B1
 * v_50CC 0), 0 on a miss (v_50CC 1).
 */
/* Press-preview staged price (fn_0CD82 buffers), mirroring the
   SPACEBAR execution numbers: sell price, enhance next-tier cost,
   repair cost on the carried def. */
static int combat_pack_staged_price(yt2_combat *combat, unsigned int id,
                                    const uint8_t *def, uint8_t out[4])
{
    yt2_party *party = combat->room->party;
    unsigned int mode = combat->dialogue_pack_mode;

    if (mode == 0x10u) {
        yt2_character *opener = NULL;

        if (party->active[0] != 0u &&
            party->active[0] <= YT2_ROSTER_SLOTS) {
            opener = &party->roster[party->active[0] - 1u];
        }
        combat_cast_bcd_set(out, yt2_dialogue_sell_price(opener, def));
        return 1;
    }
    if (mode == 8u) {
        const uint8_t *next = NULL;
        uint32_t cost;

        if (combat_item(combat, id + 1u, &next, NULL) != YT2_STATUS_OK ||
            next == NULL) {
            return 0;
        }
        cost = (combat_cast_bcd_value(next + 4u) *
                    combat->dialogue.price_multiplier +
                50u) /
               100u;
        combat_cast_bcd_set(out, cost);
        return 1;
    }
    if (mode == 4u) {
        /* Repair fork (loc_0CE7D): cost base is def([40E6]) — the
           carried count word read as the pristine item id. */
        const uint8_t *base_def = yt2_item_def(
            combat->items, combat->chest_carried_count);
        uint32_t cost;

        if (base_def == NULL) {
            return 0;
        }
        cost = (combat_cast_bcd_value(base_def + 4u) *
                    combat->dialogue.price_multiplier +
                50u) /
               100u;
        combat_cast_bcd_set(out, cost);
        return 1;
    }
    return 0;
}

static int pack_pane_click(yt2_combat *combat, unsigned int member, int x,
                           int y)
{
    yt2_party *party = combat->room->party;
    unsigned int slot;
    yt2_character *character;
    unsigned int id;
    int outcome;

    if (member == 0u || member > 4u) {
        return 0;
    }
    slot = party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return 0;
    }
    character = &party->roster[slot - 1u];
    id = yt2_paperdoll_hit(pack_origins[member - 1u][0],
                      pack_origins[member - 1u][1], x, y);
    if (id == 0u || id == 9u) {
        return 0;
    }
    if (combat->chest_carried >= 0x21u && combat->chest_carried <= 0x2Eu &&
        combat->chest_cursor != 0u) {
        /* Drop onto item 47 (keyring socket, loc_1681C): fn_1C09C
           accrues the key bit (SFX 4) and consumes the key; the
           paperdoll verb itself stays silent here (it sees no
           party keyring word). Non-keys fall through silently. */
        unsigned int target = 0u;

        if (id >= 1u && id <= 8u) {
            unsigned int s;

            target = character->pack[id - 1u].id;
            for (s = 0u; s < YT2_CONTAINER_SLOTS; s++) {
                if (character->stage[s].id != 0u) {
                    target = character->stage[s].cells[id - 1u].id;
                    break;
                }
            }
        } else if (id >= 10u && id <= 15u) {
            target = character->equipment[id - 10u].id;
        } else {
            target = character->effects[id > 20u ? 4u : id - 16u];
        }
        if (target == 0x2Fu) {
            const uint8_t *def = NULL;

            combat_sfx(combat, 4u);
            if (combat_item(combat, combat->chest_carried, &def, NULL) ==
                    YT2_STATUS_OK &&
                def != NULL) {
                combat_keyring_add(combat, combat->chest_carried, def);
            }
            combat->chest_carried = 0u;
            combat->chest_carried_count = 0u;
            combat->chest_carried_weight = 0u;
            combat->chest_cursor = 0u;
            pack_paint_member(combat, member);
            combat->member_page = 1;
            return 1;
        }
    }
    combat->paperdoll.cursor = combat->chest_cursor;
    combat->paperdoll.carried = combat->chest_carried;
    combat->paperdoll.carried_count = combat->chest_carried_count;
    combat->paperdoll.carried_weight = combat->chest_carried_weight;
    outcome = yt2_paperdoll_left(&combat->paperdoll, character, slot, id);
    combat->chest_cursor = combat->paperdoll.cursor;
    combat->chest_carried = combat->paperdoll.carried;
    combat->chest_carried_count = combat->paperdoll.carried_count;
    combat->chest_carried_weight = combat->paperdoll.carried_weight;
    if (outcome != YT2_PAPERDOLL_CHANGED) {
        return 0;
    }
    /* Every placement repaints the pane (B1 fn_1658F runs inside
       sub_16D74/16D8B/16DB0 and the loc_168B9 insert arm); the
       strip and the carried name follow. */
    pack_paint_member(combat, member);
    if (combat->dialogue_pack_mode != 0u && combat->chest_carried != 0u) {
        /* Verb-mode press preview (loc_08827): staged price +
           fn_11D04 receipt; execution waits for SPACEBAR. */
        const uint8_t *def = NULL;
        uint8_t staged[4];
        const uint8_t *price = NULL;

        if (combat_item(combat, combat->chest_carried, &def, NULL) ==
                YT2_STATUS_OK &&
            def != NULL &&
            combat_pack_staged_price(combat, combat->chest_carried, def,
                                     staged)) {
            price = staged;
        }
        combat_item_receipt(combat, combat->chest_carried, 0u, character,
                            price);
    } else {
        combat_item_name_side_panel(combat, combat->chest_carried);
    }
    return 1;
}

static int combat_pack_click(yt2_combat *combat, int x, int y, int right,
                             yt2_room_present_fn present, void *context)
{
    unsigned int hit;

    if (right) {
        /* loc_08AED: a right-press on a strip portrait toggles
           that member's pane (SFX 1); unpicking the last pane
           closes. Paperdolls examine (below); chapter examines ride
           with fn_1789B. */
        unsigned int member;
        unsigned int bit;

        hit = chest_hit(chest_regions, 6u, x, y);
        if (hit == 1u) {
            /* fn_16925: plain gear silent; readables dispatch
               fn_19B42 in vanilla (pack_examine), enhanced shows
               the name+stats receipt instead. */
            if (pack_pane_hit(combat, x, y)) {
                pack_examine(combat, combat->pack_current, x, y,
                             present, context);
            }
            return YT2_STATUS_OK;
        }
        if (hit == 2u) {
            /* Quick-grid right-click use (loc_08915 fn_1760E
               family; B2 routes through the fn_1789B handler). */
            return combat_quick_right(combat, x, y, 0, present, context);
        }
        if (hit != 6u ||
            !yt2_room_portrait_hit(x, y, &member)) {
            return YT2_STATUS_OK;
        }
        if (combat->room->party->assigned[member - 1u] == 0u) {
            return YT2_STATUS_OK;
        }
        bit = 0x4000u >> (member - 1u);
        if ((combat->pack_open & bit) == 0u) {
            combat->pack_open |= bit;
            combat_sfx(combat, 1u);
            pack_paint_member(combat, member);
            combat->member_page = 1;
            if (present != NULL) {
                present(context);
            }
            return YT2_STATUS_OK;
        }
        if ((combat->pack_open & (unsigned int)~bit) == 0u) {
            /* Unpicking the last pane closes (pack_close
               clears the bits itself). */
            return combat_pack_close(combat, member, present,
                                     context);
        }
        combat->pack_open &= (unsigned int)~bit;
        combat_sfx(combat, 1u);
        /* Toggle-off flushes that member's staging, then the
           pane restores from the stash (B1 sub_091AF). */
        pack_flush_member(combat, member);
        pack_backdrop_blit(combat, pack_origins[member - 1u][0],
                           pack_origins[member - 1u][1], 56u, 136u);
        combat->member_page = 1;
        if (present != NULL) {
            present(context);
        }
        return YT2_STATUS_OK;
    }
    hit = chest_hit(chest_regions, 6u, x, y);
    if (hit == 2u) {
        unsigned int cell = chest_hit(quick_access_cells, 9u, x, y);

        /* Quick access grid (fn_176EC over the staged pool). */
        if (cell != 0u) {
            quick_access_click(combat, cell);
            quick_access_paint(combat);
            combat->member_page = 1;
            if (present != NULL) {
                present(context);
            }
        }
        return YT2_STATUS_OK;
    }
    if (hit == 6u) {
        unsigned int member;
        unsigned int cell;

        /* Carried clicks run fn_08D3F (portrait drops, cells buzz). */
        if (combat->chest_cursor != 0u) {
            if (yt2_room_portrait_hit(x, y, &member)) {
                chest_portrait_drop(combat, member);
                pack_paint_member(combat, member);
                combat->member_page = 1;
                if (present != NULL) {
                    present(context);
                }
            } else if (yt2_room_strip_hit(x, y, &member, &cell)) {
                combat_sfx(combat, 3u);
            }
            return YT2_STATUS_OK;
        }
        /* Status cells inspect (fn_16044). */
        if (yt2_room_strip_hit(x, y, &member, &cell)) {
            return combat_member_page(combat, member,
                                      cell <= 2u ? 0u : cell - 2u,
                                      present, context, 0);
        }
        return YT2_STATUS_OK;
    }
    if (hit == 1u) {
        /* Member pane: pickup/drop/swap/equip, then the strip
           repaint and the item name (B1 loc_087F3 tail).  A pane
           miss (sub_093D4 code 1) routes to fn_0A444: a carried
           item opens the dialog-4 ground-drop confirm. */
        if (!pack_pane_hit(combat, x, y)) {
            (void)combat_try_drop_confirm(combat, present, context);
            return YT2_STATUS_OK;
        }
        {
            /* Dialogue pack modes stage the picked pack item in
               place (fn_08763): remember its slot so SPACEBAR
               transforms and close write it back. */
            unsigned int hit_id = 0u;
            unsigned int was_carried = combat->chest_carried;

            if (combat->dialogue_pack_mode != 0u &&
                combat->pack_current >= 1u && combat->pack_current <= 4u) {
                hit_id = yt2_paperdoll_hit(
                    pack_origins[combat->pack_current - 1u][0],
                    pack_origins[combat->pack_current - 1u][1], x, y);
            }
            if (pack_pane_click(combat, combat->pack_current, x, y)) {
                if (combat->dialogue_pack_mode != 0u) {
                    if (combat->chest_carried == 0u) {
                        combat->pack_carried_valid = 0;
                    } else if (was_carried == 0u && hit_id >= 1u &&
                               hit_id <= 8u) {
                        combat->pack_carried_member =
                            combat->pack_current;
                        combat->pack_carried_slot = hit_id - 1u;
                        combat->pack_carried_valid = 1;
                    }
                }
            yt2_room_paint_portraits(combat->room->party,
                                     combat->pictures, combat->surface);
            combat->member_page = 1;
            if (present != NULL) {
                present(context);
            }
            }
        }
        return YT2_STATUS_OK;
    }
    return YT2_STATUS_OK;
}

/* fn_19E12 mode 1: transparent (0xFF) blit through the v_5060
   shade table (sub_1AAD6/sub_1AA4A). The table is built from the
   room's shade bytes only while f5060 bit 0 is latched (sprite
   draws latch it per sprite and clear it after; panel paints
   normally run with it clear and blit raw), and a pixel the map
   sends to 0xFF skips like a transparent one. */
static void panel_blit_mode1(yt2_combat *combat, yt2_surface *dst, int x,
                             int y, const uint8_t *pic, unsigned int width,
                             unsigned int height)
{
    uint16_t shade_map[16];
    int use_map;
    int x0;
    int y0;
    unsigned int w = width;
    unsigned int h = height;
    unsigned int i;

    if (dst == NULL || pic == NULL) {
        return;
    }
    use_map = 0;
    if (combat != NULL && combat->room != NULL &&
        (combat->room->f5060 & 1u) != 0u) {
        yt2_dialogue_shade_map(combat->room->shade_src, shade_map);
        use_map = shade_map[0] != 0u;
    }
    if (!use_map) {
        (void)yt2_surface_blit_transparent(dst, x, y, pic, width, height,
                                           0xFFu);
        return;
    }
    x0 = x < 0 ? -x : 0;
    y0 = y < 0 ? -y : 0;
    if ((unsigned int)x0 >= w || (unsigned int)y0 >= h) {
        return;
    }
    w -= (unsigned int)x0;
    h -= (unsigned int)y0;
    if (x + x0 >= (int)dst->width || y + y0 >= (int)dst->height) {
        return;
    }
    if ((int)w > (int)dst->width - x - x0) {
        w = (unsigned int)((int)dst->width - x - x0);
    }
    if ((int)h > (int)dst->height - y - y0) {
        h = (unsigned int)((int)dst->height - y - y0);
    }
    for (i = 0u; i < h; i++) {
        const uint8_t *srcrow = pic +
            (size_t)((unsigned int)y0 + i) * width + (size_t)x0;
        uint8_t *dstrow = dst->pixels +
            (size_t)(y + y0 + (int)i) * dst->stride + (size_t)(x + x0);
        unsigned int col;

        for (col = 0u; col < w; col++) {
            uint8_t px = srcrow[col];
            uint8_t mapped;

            if (px == 0xFFu) {
                continue;
            }
            mapped = yt2_dialogue_shade_pixel(px, shade_map);
            if (mapped != 0xFFu) {
                dstrow[col] = mapped;
            }
        }
    }
}

/* One item icon (fn_19E12 class 0x80, transparent 0xFF). */
static void chest_icon(yt2_combat *combat, int x, int y, unsigned int id)
{
    const uint8_t *def;
    const uint8_t *row;
    const uint8_t *pic;
    const yt2_picture_group *group;

    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK) {
        return;
    }
    group = yt2_pictures_group(combat->pictures, 8u);
    if (group == NULL) {
        return;
    }
    pic = yt2_picture_data(combat->pictures, 8u, chest_def_icon(def));
    if (pic == NULL) {
        return;
    }
    panel_blit_mode1(combat, combat->surface, x, y, pic, group->width,
                     group->height);
}

/* fn_0B540 + sub_07342: clear the loot grid (union x240-312,
   35 rows, not 36) and blit icons. */
static void chest_paint_loot(yt2_combat *combat)
{
    unsigned int any = 0u;

    combat->room->f5060 &= (uint16_t)~0x40u;
    chest_fill(combat, 240, 160, 73, 35);
    for (unsigned int i = 0u; i < YT2_CHEST_SLOTS; i++) {
        if (combat->chest_staging[i].id != 0u) {
            chest_icon(combat, chest_loot_cells[i].x0,
                       chest_loot_cells[i].y0,
                       combat->chest_staging[i].id);
            any = 1u;
        }
    }
    if (!any) {
        /* sub_07342 tail: EMPTY at (259,179), latch f5060&40. */
        combat->room->f5060 |= 0x40u;
        yt2_text_draw(combat->surface, 259, 179, "EMPTY", 0x0Fu);
    }
}

/* The (240,8) 74x58 backdrop rect both quick access and chapter restore. */
static void chest_panel_backdrop(yt2_combat *combat, yt2_surface *surface)
{
    const yt2_picture_group *back;
    const uint8_t *back_pic;

    back = yt2_pictures_group(combat->pictures, 0u);
    back_pic = yt2_picture_data(combat->pictures, 0u, 1u);
    if (back == NULL || back_pic == NULL) {
        return;
    }
    /* The backdrop blits at (1,1): file (239,7) lands on (240,8). */
    for (int row = 0u; row < 58; row++) {
        for (int col = 0u; col < 74; col++) {
            size_t src = (size_t)(7 + row) * back->width + (239u + col);
            size_t dst =
                (size_t)(8 + row) * surface->stride + (240u + col);

            surface->pixels[dst] = back_pic[src];
        }
    }
}

/* fn_1755C: restore the panel backdrop, blit the grid frame
   (group 6 pic 0x14 at (248,9), transparent), then the 9 icons
   (sub_17951). The restore wipes explore's 0x15 plaque. The
   currency row shows an icon only when that purse leg is nonzero
   (fn_09B42 over 0x9503/0x9507/0x950B); the six item cells read
   the shared 0x9569 staging (chest drops land there, and formal
   combat shows the same residue). The chest modal and the formal
   panel call this same painter. */
static void quick_access_paint(yt2_combat *combat)
{
    static const unsigned int currencies[3] = {1u, 2u, 3u};
    static const uint8_t zero[4] = {0u, 0u, 0u, 0u};
    const yt2_picture_group *over;
    const uint8_t *quick_access_frame;
    const uint8_t *purses[3];
    yt2_surface *surface = combat->surface;

    chest_panel_backdrop(combat, surface);
    over = yt2_pictures_group(combat->pictures, 6u);
    quick_access_frame = yt2_picture_data(combat->pictures, 6u, 0x14u);
    if (over != NULL && quick_access_frame != NULL) {
        /* fn_1755C: v_0CCC 0x60, mode 1 (shade-table blit). */
        panel_blit_mode1(combat, surface, 248, 9, quick_access_frame,
                         over->width, over->height);
    }
    purses[0] = combat->room->party->gold;
    purses[1] = combat->room->party->ore;
    purses[2] = combat->room->party->nuore;
    for (unsigned int i = 0u; i < 3u; i++) {
        if (combat_bcd_compare(purses[i], zero) != 0) {
            chest_icon(combat, quick_access_cells[i].x0,
                       quick_access_cells[i].y0, currencies[i]);
        }
    }
    for (unsigned int i = 0u; i < YT2_QUICK_ACCESS_SLOTS; i++) {
        if (combat->quick_access[i].id != 0u) {
            chest_icon(combat, quick_access_cells[3u + i].x0,
                       quick_access_cells[3u + i].y0, combat->quick_access[i].id);
        }
    }
}

/* fn_117AC + fn_11836 fill (the compass stays in the room):
   the explore top-right panel by state. Unvisited and
   out-of-window cells read the void icon; the facing chain
   (sub_118C0: N->0, S->2, E->1, else 3) picks the marker. */
void yt2_combat_panel_paint(yt2_combat *combat, yt2_surface *dst)
{
    yt2_room *room;
    uint16_t flags;

    if (combat == NULL || combat->room == NULL || dst == NULL ||
        combat->pictures == NULL) {
        return;
    }
    room = combat->room;
    /* The item-use picker loop (fn_0A834) owns the side panel:
       fn_06EA4 clears it and only the compass repaints. */
    if (combat->dialogue_picker_open && combat->dialogue_picker_itemuse) {
        return;
    }
    flags = room->party->explore_flags;
    if ((flags & 0x2000u) != 0u) {
        /* fn_1270C: backdrop rect restore plus the chapter logo
           (the restore is a no-op on fresh gathers and required
           on stale toggles). */
        const yt2_picture_group *group =
            yt2_pictures_group(combat->pictures, 6u);
        const uint8_t *pic =
            yt2_picture_data(combat->pictures, 6u, 0x15u);

        chest_panel_backdrop(combat, dst);
        if (group != NULL && pic != NULL) {
            /* fn_1270C/sub_128FB: v_0CCC 0x60 pic 0x15, mode 1. */
            panel_blit_mode1(combat, dst, 248, 9, pic, group->width,
                             group->height);
        }
        /* Chapter branch: sticky clamp stays shades[6] (fn_117AC
           combat/chapter exits preserve the gather value). */
        room->blit_shade = room->shades[6];
        return;
    }
    if ((flags & 0x1000u) != 0u) {
        quick_access_paint(combat);
        room->blit_shade = room->shades[6];
        return;
    }
    for (unsigned int row = 0u; row < 7u; row++) {
        for (unsigned int col = 0u; col < 9u; col++) {
            yt2_room_cell *cell = yt2_room_window_cell(
                room, (int)room->party->x - 4 + (int)col,
                (int)room->party->y - 3 + (int)row);
            unsigned int base = YT2_MAPVIEW_VOID_ICON;
            unsigned int over = 0u;
            const uint8_t *pic;

            if (cell != NULL &&
                (cell->flags & YT2_ROOM_CELL_VISITED) != 0u) {
                base = yt2_mapview_terrain_icon(cell->terrain);
                over = yt2_mapview_object_icon(cell->object);
            }
            pic = yt2_picture_data(combat->pictures,
                                   YT2_MAPVIEW_PICTURE_GROUP, base);
            if (pic != NULL) {
                /* fn_117AC mode 3: per-cell clamp at the table
                   shade (opaque, 0xFF written clamped). */
                yt2_room_blit_icon_clamped(
                    dst, pic, YT2_MAPVIEW_ICON_SIZE,
                    YT2_MAPVIEW_ICON_SIZE, 240 + (int)col * 8,
                    8 + (int)row * 8,
                    yt2_room_minimap_shade(room, row * 9u + col), 0);
            }
            if (over != 0u) {
                pic = yt2_picture_data(combat->pictures,
                                       YT2_MAPVIEW_PICTURE_GROUP, over);
                if (pic != NULL) {
                    /* fn_117AC mode 2: transparent + same clamp. */
                    yt2_room_blit_icon_clamped(
                        dst, pic, YT2_MAPVIEW_ICON_SIZE,
                        YT2_MAPVIEW_ICON_SIZE, 240 + (int)col * 8,
                        8 + (int)row * 8,
                        yt2_room_minimap_shade(room, row * 9u + col), 1);
                }
            }
        }
    }
    {
        unsigned int facing = room->party->facing;
        unsigned int id = 3u;
        const uint8_t *pic;

        if ((facing & YT2_ROOM_FACING_NORTH) != 0u) {
            id = 0u;
        } else if ((facing & YT2_ROOM_FACING_SOUTH) != 0u) {
            id = 2u;
        } else if ((facing & YT2_ROOM_FACING_EAST) != 0u) {
            id = 1u;
        }
        pic = yt2_picture_data(combat->pictures, YT2_MAPVIEW_PICTURE_GROUP,
                               id);
        if (pic != NULL) {
            /* sub_118C0: v_0CCC 0x90 facing marker, mode 1. */
            panel_blit_mode1(combat, dst, 272, 32, pic,
                             YT2_MAPVIEW_ICON_SIZE,
                             YT2_MAPVIEW_ICON_SIZE);
        }
    }
    /* Minimap branch leaves v_50C2 = shades[2] (fn_117AC table
       word 62, never overridden). */
    room->blit_shade = room->shades[2];
}

/* One icon cell (fn_19E12 mode 0): group-8 pic, opaque 16x16,
   over the first icon cell at (239,67). */
static void combat_paint_icon(yt2_combat *combat, unsigned int id)
{
    const yt2_picture_group *group =
        yt2_pictures_group(combat->pictures, 8u);
    const uint8_t *pic = yt2_picture_data(combat->pictures, 8u, id);

    if (group == NULL || pic == NULL) {
        return;
    }
    yt2_surface_blit(combat->surface, 239, 67, pic, group->width,
                     group->height);
}

/* fn_1261F in formal combat: the crossed-swords icon (pic 3)
   over the first icon cell. Explore keeps the bow from the
   chrome (pic 1, same blit). While a verb resolves, the pressed
   pic shows instead (4 swords). */
static void combat_paint_swords(yt2_combat *combat)
{
    combat_paint_icon(combat, combat->button_pressed != 0u ?
                      combat->button_pressed : 3u);
}

/* fn_17D2C: d101 over the threshold succeeds. Returns 1/0. */
static unsigned int chest_skill_roll(yt2_combat *combat, unsigned int level,
                                     unsigned int difficulty,
                                     unsigned int skill)
{
    yt2_room *room = combat->room;
    int threshold;
    unsigned int roll;

    threshold = 5 * ((int)level - (int)difficulty) + (int)skill;
    if (threshold < 5) {
        threshold = 5;
    }
    roll = yt2_create_rand(&room->rng_seed, room->time_word, 100u);
    return roll > (unsigned int)threshold ? 1u : 0u;
}

/* fn_09D41: 4-byte BCD subtract with DAS per byte (si -= di). */
static void chest_bcd_sub(uint8_t *dst, const uint8_t *src)
{
    unsigned int borrow = 0u;

    for (int i = 3; i >= 0; i--) {
        unsigned int d = (unsigned int)dst[i];
        unsigned int s = (unsigned int)src[i] + borrow;
        unsigned int lo = (d & 15u) - (s & 15u);
        unsigned int hi = (d >> 4) - (s >> 4);

        borrow = 0u;
        if ((lo & 16u) != 0u) {
            lo = (lo - 6u) & 15u;
            hi--;
        }
        if ((hi & 16u) != 0u) {
            hi = (hi - 6u) & 15u;
            borrow = 1u;
        }
        dst[i] = (uint8_t)((hi << 4) | lo);
    }
}

/* Trap effect defs (DGROUP 0x90AB, 12 bytes each, B1-verified;
   v_5138 boot patch already applied to [0] and [0x108]).
   Only ids below 64 are real defs; the rest is static binary data
   vanilla reads as defs (replicated for fidelity). */
static const uint8_t chest_effects[100][12] = {
    {0x28,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x02},
    {0x0D,0x00,0x02,0x00,0x01,0x00,0x0A,0x00,0x10,0x00,0x00,0x00},
    {0x0E,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x09,0x00,0x03,0x00,0x01,0x00,0x05,0x00,0x10,0x00,0x00,0x00},
    {0x09,0x00,0x03,0x00,0x01,0x00,0x05,0x00,0x10,0x40,0x00,0x10},
    {0x09,0x00,0x04,0x00,0x01,0x00,0x05,0x00,0x10,0x00,0x00,0x00},
    {0x09,0x00,0x04,0x00,0x01,0x00,0x05,0x00,0x10,0x20,0x00,0x10},
    {0x0A,0x00,0x07,0x00,0x01,0x00,0x05,0x00,0x10,0x00,0x00,0x00},
    {0x0A,0x00,0x07,0x00,0x01,0x00,0x05,0x00,0x10,0x08,0x00,0x10},
    {0x0B,0x00,0x08,0x00,0x01,0x00,0x05,0x00,0x10,0x00,0x00,0x00},
    {0x0B,0x00,0x08,0x00,0x01,0x00,0x05,0x00,0x88,0x00,0x00,0x10},
    {0x08,0x00,0x05,0x00,0x01,0x00,0x05,0x00,0x10,0x00,0x00,0x00},
    {0x0C,0x00,0x06,0x00,0x01,0x00,0x05,0x00,0x10,0x00,0x00,0x00},
    {0x3A,0x00,0xE6,0x00,0x01,0x00,0x0F,0x00,0x08,0x00,0x00,0x00},
    {0x07,0x00,0x09,0x00,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00},
    {0x00,0x00,0x09,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x00,0x00},
    {0x00,0x00,0x09,0x00,0x00,0x00,0x00,0x00,0x02,0x00,0x00,0x00},
    {0x0E,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x41},
    {0x0E,0x00,0x01,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x40},
    {0x0D,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x80,0x40},
    {0x0D,0x00,0xE1,0x00,0x01,0x00,0x09,0x00,0x10,0x40,0x00,0x10},
    {0x28,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04},
    {0x3A,0x00,0xE6,0x00,0x00,0x00,0x00,0x00,0x08,0x00,0x00,0x00},
    {0x0D,0x00,0xE1,0x00,0x00,0x00,0x00,0x00,0x10,0x80,0x00,0x10},
    {0x0D,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x20,0x02,0x00,0x10},
    {0x3E,0x00,0xE5,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x3D,0x00,0xE3,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x3A,0x00,0xE6,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x0D,0x00,0xE2,0x00,0x00,0x00,0x00,0x00,0x10,0x20,0x00,0x10},
    {0x0D,0x00,0xE2,0x00,0x00,0x00,0x00,0x00,0x10,0xE0,0x00,0x10},
    {0x0D,0x00,0xE1,0x00,0x01,0x00,0x04,0x00,0x10,0x80,0x00,0x10},
    {0x0C,0x00,0x06,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x3F,0x00,0xE4,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x0A,0x00,0x07,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x0B,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x3A,0x00,0xE6,0x00,0x00,0x00,0x00,0x00,0x10,0x10,0x00,0x10},
    {0x3D,0x00,0xE3,0x00,0x00,0x00,0x00,0x00,0x20,0x01,0x00,0x10},
    {0x08,0x00,0x05,0x00,0x00,0x00,0x00,0x00,0x10,0x00,0x00,0x00},
    {0x0D,0x00,0x02,0x00,0x00,0x00,0x00,0x00,0x10,0x04,0x00,0x10},
    {0x3F,0x00,0xE4,0x00,0x00,0x00,0x00,0x00,0x10,0x08,0x00,0x10},
    {0x0B,0x00,0x08,0x00,0x00,0x00,0x00,0x00,0x88,0x00,0x00,0x10},
    {0x3E,0x00,0xE5,0x00,0x00,0x00,0x00,0x00,0x20,0x00,0x00,0x00},
    {0x12,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x04},
    {0x0D,0x00,0xE1,0x00,0x00,0x00,0x00,0x00,0x10,0x40,0x00,0x10},
    {0x00,0x00,0x06,0x80,0x00,0x00,0x18,0x50,0x00,0x00,0x26,0x00},
    {0x00,0x00,0x55,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x70,0x00},
    {0x00,0x02,0x60,0x00,0x00,0x04,0x95,0x00,0x00,0x07,0x97,0x00},
    {0x00,0x12,0x50,0x00,0x00,0x21,0x90,0x00,0x00,0x34,0x00,0x00},
    {0x00,0x46,0x00,0x00,0x00,0x66,0x00,0x00,0x00,0x80,0x00,0x00},
    {0x00,0x92,0x00,0x00,0x01,0x10,0x00,0x00,0x01,0x21,0x00,0x00},
    {0x01,0x35,0x00,0x00,0x01,0x64,0x00,0x00,0x01,0x82,0x00,0x00},
    {0x01,0x96,0x00,0x00,0x02,0x09,0x00,0x00,0x02,0x35,0x00,0x00},
    {0x02,0x62,0x00,0x00,0x03,0x05,0x00,0x00,0x03,0x42,0x00,0x00},
    {0x03,0x67,0x00,0x00,0x03,0x85,0x00,0x00,0x04,0x27,0x00,0x00},
    {0x04,0x49,0x00,0x00,0x04,0x75,0x00,0x00,0x05,0x17,0x00,0x00},
    {0x05,0x60,0x00,0x00,0x05,0x92,0x00,0x00,0x06,0x24,0x00,0x00},
    {0x06,0x52,0x00,0x00,0x07,0x64,0x00,0x00,0x37,0x55,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00},
    {0x90,0x00,0x00,0x00,0x90,0x00,0x00,0x00,0x53,0x4D,0x49,0x54},
    {0x48,0x57,0x41,0x52,0x45,0x20,0x50,0x41,0x52,0x54,0x59,0x00},
    {0x57,0x41,0x52,0x45,0x00,0x20,0x20,0x20,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x94,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x37,0x00,0x34,0x00,0x36,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x0C,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x04,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x03,0x00,0x03,0x00,0x00,0x80},
    {0x05,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x40,0xA1,0x00,0x22,0x00,0x04,0x00,0x0B,0x00},
    {0x22,0x02,0xD3,0x01,0x00,0x00,0x00,0x00,0x01,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x35},
    {0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x01,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
    {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00},
};

/* sub_082E2/sub_08300: HP/MP subtract with the death rule. */
static void chest_hurt_member(yt2_combat *combat, yt2_character *member,
                              unsigned int slot, unsigned int amount, int mana)
{
    uint16_t *pool;
    uint16_t have;

    if (mana) {
        pool = &member->current.combat.magic_points;
    } else {
        pool = &member->current.combat.hit_points;
    }
    have = *pool;
    if (amount >= have) {
        *pool = 0u;
    } else {
        *pool = (uint16_t)(have - amount);
    }
    if (!mana && *pool == 0u) {
        /* Dead: status bit, drop from v_94F3 active, skill means. */
        member->status |= 0x40u;
        if (combat->room->party != NULL) {
            yt2_party *party = combat->room->party;

            for (unsigned int i = 0u; i < YT2_PARTY_ACTIVE_MAX; i++) {
                if (party->active[i] == slot) {
                    party->active[i] = 0u;
                }
            }
        }
        yt2_room_update_skill_flags(combat->room->party);
    }
}

/* fn_08172 for one staged trap effect (fn_1916C's 0x0C4A slot). */
static void chest_apply_effect(yt2_combat *combat, yt2_character *member,
                               unsigned int slot, unsigned int staging,
                               const uint8_t *def, unsigned int difficulty)
{
    uint16_t flags;
    uint16_t mode;
    unsigned int damage;
    unsigned int resist = 0u;

    flags = chest_read16(def + 8);
    mode = chest_read16(def + 10);
    damage = combat->chest_effect_damage[staging];
    if ((flags & 7u) == 0u && damage == 0u) {
        if ((mode & 0x6000u) == 0u) {
            unsigned int lo = chest_read16(def + 4);
            unsigned int hi = chest_read16(def + 6);

            damage = yt2_create_rand(&combat->room->rng_seed,
                                     combat->room->time_word,
                                     (uint16_t)(hi - lo)) +
                     lo;
        } else {
            damage = chest_read16(def + 4);
        }
        damage *= member->level;
        combat->chest_effect_damage[staging] = (uint16_t)damage;
    }
    /* Status gate (sub_083FA): the roll keeps the 0xFF80 status bits. */
    if ((flags & 0xFF80u) != 0u && (mode & 0x1000u) != 0u) {
        static const uint16_t bits[9] = {0x8000u, 0x4000u, 0x2000u,
                                         0x1000u, 0x800u,  0x400u,
                                         0x200u,  0x100u,  0x80u};
        static const unsigned int buffs[9] = {2u, 1u, 0u, 5u, 4u,
                                              3u, 8u, 7u, 6u};

        for (unsigned int i = 0u; i < 9u; i++) {
            if ((flags & bits[i]) != 0u) {
                resist += member->buffs[buffs[i]];
            }
        }
        if (chest_skill_roll(combat, member->level, difficulty, resist) !=
            0u) {
            member->status |= (uint16_t)(flags & 0xFF80u);
            if ((member->status & 0x1C40u) != 0u &&
                combat->room->party != NULL) {
                yt2_party *party = combat->room->party;

                for (unsigned int i = 0u; i < YT2_PARTY_ACTIVE_MAX; i++) {
                    if (party->active[i] == slot) {
                        party->active[i] = 0u;
                    }
                }
                yt2_room_update_skill_flags(party);
            }
        }
    }
    if ((flags & 0x10u) != 0u) {
        chest_hurt_member(combat, member, slot, damage, 0);
    } else if ((flags & 0x8u) != 0u) {
        chest_hurt_member(combat, member, slot, damage, 1);
    } else if ((flags & 0x20u) != 0u) {
        chest_hurt_member(combat, member, slot, damage, 0);
        chest_hurt_member(combat, member, slot, damage, 1);
    } else if ((flags & 7u) != 0u) {
        /* Currency drain (sub_082BD): clamped BCD subtract of the
           binary damage word plus two always-zero staging bytes. */
        uint8_t *purse = combat->room->party->gold;
        uint8_t blob[4];

        if ((flags & 1u) == 0u) {
            if ((flags & 4u) != 0u) {
                purse = combat->room->party->ore;
            } else if ((flags & 2u) != 0u) {
                purse = combat->room->party->nuore;
            } else {
                return;
            }
        }
        blob[0] = (uint8_t)(damage & 0xFFu);
        blob[1] = (uint8_t)(damage >> 8);
        blob[2] = 0u;
        blob[3] = 0u;
        if (combat_bcd_compare(purse, blob) > 0) {
            chest_bcd_sub(purse, blob);
        } else {
            purse[0] = 0u;
            purse[1] = 0u;
            purse[2] = 0u;
            purse[3] = 0u;
        }
    }
}

/* fn_1916C: trap roll for the opener. 1 = fired, 0 = defeated. */
static unsigned int chest_trap_roll(yt2_combat *combat, unsigned int slot)
{
    yt2_party *party = combat->room->party;
    yt2_character *member = &party->roster[slot - 1u];
    uint16_t word = chest_read16(combat->chest_record + 2);
    unsigned int difficulty = word / 100u;
    unsigned int effect = word % 100u;

    if (word == 0u) {
        return 0u;
    }
    if (chest_skill_roll(combat, member->level, difficulty,
                         member->current.skills.thievery) == 0u) {
        return 0u;
    }
    combat_sfx(combat, chest_read16(chest_effects[effect] + 0));
    combat->room->f5062 |= 4u;
    if (effect < 50u) {
        unsigned int staging = 0u;

        for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
            if (party->assigned[i] == slot) {
                staging = i;
                break;
            }
        }
        chest_apply_effect(combat, member, slot, staging,
                           chest_effects[effect], difficulty);
    } else {
        for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
            yt2_character *victim;

            if (party->assigned[i] == 0u) {
                break;
            }
            victim = &party->roster[party->assigned[i] - 1u];
            if ((victim->status & 0x1C40u) == 0u) {
                chest_apply_effect(combat, victim, party->assigned[i], i,
                                   chest_effects[effect], difficulty);
            }
        }
    }
    /* fn_08172 tail (fn_15FBC menu sync): flip explore mode bits. */
    party->explore_flags =
        (uint16_t)((party->explore_flags & ~0x2000u) | 0x1000u);
    return 1u;
}

/* Stage one side panel line. */
static void chest_side_panel_line(yt2_combat *combat, unsigned int index,
                            const char *text, uint8_t color, int row)
{
    size_t n;

    for (n = 0u; n < sizeof(combat->chest_side_panel[index]) - 1u &&
                  text[n] != 0;
         n++) {
        combat->chest_side_panel[index][n] = text[n];
    }
    combat->chest_side_panel[index][n] = 0;
    combat->chest_side_panel_color[index] = color;
    combat->chest_side_panel_num_color[index] = 0u;
    combat->chest_side_panel_row[index] = row;
}

/* Copy a side panel message (prompt/take/trap), packed from row 96. */
static void chest_set_side_panel(yt2_combat *combat, const char *l0, uint8_t c0,
                           const char *l1, uint8_t c1, const char *l2,
                           uint8_t c2)
{
    const char *lines[3] = {l0, l1, l2};
    uint8_t colors[3] = {c0, c1, c2};

    combat->chest_side_panel_lines = 0u;
    for (unsigned int i = 0u; i < 3u; i++) {
        if (lines[i] == NULL) {
            break;
        }
        chest_side_panel_line(combat, i, lines[i], colors[i],
                        CHEST_SIDE_PANEL_Y + (int)i * 6);
        combat->chest_side_panel_lines++;
    }
}

/* fn_11F83: the take name paints per field (rows 96/102/108),
   never joined; empty fields stage blank rows like B1. */
static void chest_stage_name(yt2_combat *combat, unsigned int id)
{
    char fields[3][14];

    if (combat->items == NULL || id == 0u) {
        return;
    }
    for (unsigned int i = 0u; i < 3u; i++) {
        if (yt2_item_name_field(combat->items, id - 1u, i, fields[i],
                                sizeof(fields[i])) != YT2_STATUS_OK) {
            return;
        }
    }
    if (combat->chest_side_panel_sticky) {
        combat->chest_side_panel_compass = 1u;
    }
    combat->chest_side_panel_sticky = 1u;
    chest_set_side_panel(combat, fields[0], CHEST_SIDE_PANEL_VALUE_COLOR, fields[1],
                   CHEST_SIDE_PANEL_VALUE_COLOR, fields[2],
                   CHEST_SIDE_PANEL_VALUE_COLOR);
}

/* fn_0795E head: prompt for the opener (prompt 5/6). */
static void chest_prompt_opener(yt2_combat *combat)
{
    uint16_t flags = chest_read16(combat->chest_record + 0);
    const char *second = CHEST_TEXT_OPEN1;

    if ((flags & 2u) != 0u) {
        second = CHEST_TEXT_SEARCH1;
    }
    combat->chest_prompt = 1;
    /* fn_06F86: the prompt wipes the side panel and the compass (VGA). */
    combat->chest_side_panel_compass = 1u;
    chest_set_side_panel(combat, CHEST_TEXT_OPEN0, CHEST_SIDE_PANEL_COLOR, second,
                   CHEST_SIDE_PANEL_COLOR, NULL, 0u);
}

/* fn_0784D body over record words (556A flags, 556C word): shared
   by the chest prompt and the lockpick door leg. */
static void combat_lock_info(yt2_combat *combat, yt2_character *member,
                             uint16_t flags, uint16_t word)
{
    uint16_t thievery = member->current.skills.thievery;

    /* Prompt-phase text (fn_06F86 already wiped VGA). */
    combat->chest_side_panel_compass = 1u;
    if ((flags & 0x20u) != 0u) {
        chest_set_side_panel(combat, CHEST_TEXT_MAGICALLY, CHEST_SIDE_PANEL_COLOR,
                       CHEST_TEXT_LOCKED, CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        return;
    }
    if ((flags & 0x80u) != 0u) {
        if (thievery < 0x37u || word == 0u) {
            chest_set_side_panel(combat, CHEST_TEXT_NOT_LOCKED, CHEST_SIDE_PANEL_COLOR,
                           NULL, 0u, NULL, 0u);
        } else {
            chest_set_side_panel(combat, CHEST_TEXT_NOT_LOCKED, CHEST_SIDE_PANEL_COLOR,
                           CHEST_TEXT_BUT_TRAPPED, CHEST_SIDE_PANEL_COLOR, NULL,
                           0u);
        }
        return;
    }
    if (thievery < 0x37u) {
        chest_set_side_panel(combat, CHEST_TEXT_LOCKED, CHEST_SIDE_PANEL_COLOR, NULL,
                       0u, NULL, 0u);
        return;
    }
    if (word != 0u && thievery < 0x41u) {
        chest_set_side_panel(combat, CHEST_TEXT_LOCKED_AND, CHEST_SIDE_PANEL_COLOR,
                       CHEST_TEXT_TRAPPED, CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        return;
    }
    if ((flags & 0xFE00u) == 0u) {
        if (word != 0u) {
            chest_set_side_panel(combat, CHEST_TEXT_LOCKED_AND,
                           CHEST_SIDE_PANEL_COLOR, CHEST_TEXT_TRAPPED,
                           CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        } else {
            chest_set_side_panel(combat, CHEST_TEXT_LOCKED,
                           CHEST_SIDE_PANEL_COLOR, NULL, 0u, NULL, 0u);
        }
        return;
    }
    if (thievery < 0x50u) {
        chest_set_side_panel(combat, CHEST_TEXT_REQUIRES, CHEST_SIDE_PANEL_COLOR,
                       CHEST_TEXT_SPECIAL_KEY, CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        return;
    }
    /* Key identification by flag bits (8000 BRASS .. 0200 GOLD). */
    {
        static const char *const key_names[7] = {
            "BRASS KEY", "BRONZE KEY", "COPPER KEY", "IRON KEY",
            "STEEL KEY", "SILVER KEY", "GOLD KEY"
        };
        static const uint16_t key_bits[7] = {0x8000u, 0x4000u, 0x2000u,
                                             0x1000u, 0x0800u, 0x0400u,
                                             0x0200u};
        const char *key_name = CHEST_TEXT_SPECIAL_KEY;
        unsigned int k;

        for (k = 0u; k < 7u; k++) {
            if ((flags & key_bits[k]) != 0u) {
                key_name = key_names[k];
                break;
            }
        }
        chest_set_side_panel(combat, CHEST_TEXT_REQUIRES, CHEST_SIDE_PANEL_COLOR,
                       key_name, CHEST_SIDE_PANEL_COLOR, NULL, 0u);
    }
}

/* loc_01236 door bump: fn_16024 opener member, fn_11914 door
   record at the facing cell, fn_0784D lock info. */
int yt2_combat_door_bump(yt2_combat *combat,
                         yt2_room_present_fn present, void *context)
{
    yt2_party *party;
    unsigned int slot;
    int nx;
    int ny;
    uint16_t words[13];
    int locked_path = 0;
    int open_bit = 0;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    if (combat->room->bump_door_pending == 0u) {
        return YT2_STATUS_OK;
    }
    combat->room->bump_door_pending = 0u;
    party = combat->room->party;
    slot = party->active[0] != 0u ? party->active[0] : party->assigned[0];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    combat_facing_neighbor(party, &nx, &ny);
    if (nx < 0 || ny < 0 ||
        !yt2_room_door_record(combat->room, (unsigned int)nx,
                              (unsigned int)ny, words, &locked_path,
                              &open_bit)) {
        return YT2_STATUS_OK;
    }
    combat_lock_info(combat, &party->roster[slot - 1u], words[0], words[1]);
    combat->room->f505e |= 0x100u;
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

/* fn_0784D: locked-chest info (never opens; live-ungrounded). */
static void chest_lock_info(yt2_combat *combat, yt2_character *member)
{
    combat_lock_info(combat, member, chest_read16(combat->chest_record + 0),
                     chest_read16(combat->chest_record + 2));
}

/* fn_073E3 head: enter the modal (stage + paint). */
/* [v_5560]+2 aliases view column 46/49's object word (0x6ED6/0x6EEE
   base + 2): the message counter ++/-- flips the pictured object
   (chest 4 -> 5) while the modal is up. */
static void chest_bump_view(yt2_combat *combat, int down)
{
    yt2_room *room = combat->room;
    unsigned int col = (combat->chest_v5560 == 0x6EEEu) ? 49u : 46u;

    if (col >= YT2_ROOM_VIEW_COLUMNS) {
        return;
    }
    if (down) {
        room->view[col].object--;
    } else {
        room->view[col].object++;
    }
}

static void chest_enter_modal(yt2_combat *combat)
{
    yt2_room *room = combat->room;

    combat_panel_save_modal(combat);
    /* fn_1755C head: the modal forces quick access exclusive. */
    combat->room->party->explore_flags = (uint16_t)(
        (combat->room->party->explore_flags & 0x9FFFu) | 0x1000u);
    chest_stage(combat);
    combat->chest_open = 1;
    combat->chest_prompt = 0;
    /* Entry never touches carried state (D5/D9: close keeps it). */
    room->f5060 |= 0x200u;
    /* sub_07B1D: view-counter inc only when record bit 0x2 clear. */
    if ((chest_read16(combat->chest_record + 0) & 2u) == 0u) {
        combat->chest_messages++;
        chest_bump_view(combat, 0);
    }
    /* fn_06EA4 entry wipe runs only under the f505e&0x100 gate
       (fn_0795E clears it after painting TRAP DEFEATED). */
    if ((room->f505e & 0x100u) != 0u) {
        combat->chest_side_panel_lines = 0u;
        room->f505e &= (uint16_t)~0x100u;
    }
    /* fn_073E3 head: the entry clear consumes the sticky. */
    if (combat->chest_side_panel_sticky) {
        combat->chest_side_panel_compass = 1u;
    }
    combat->chest_side_panel_sticky = 0u;
}

/* fn_0795E past the pick: unlock test, trap roll, modal entry. */
static void chest_open_modal(yt2_combat *combat)
{
    yt2_party *party = combat->room->party;
    yt2_character *member = &party->roster[combat->chest_opener - 1u];
    uint16_t flags = chest_read16(combat->chest_record + 0);
    size_t at =
        YT2_CHEST_UNLOCK_OFFSET + (size_t)combat->chest_index / 8u;
    uint8_t mask = (uint8_t)(0x80u >> (combat->chest_index % 8u));

    if (combat->save != NULL && combat->save->bytes != NULL &&
        at < combat->save->size &&
        (combat->save->bytes[at] & mask) != 0u) {
        /* sub_07B1D runs on both paths (SFX + message count). */
        if ((flags & 2u) == 0u) {
            combat_sfx(combat, 6u);
        }
        chest_enter_modal(combat);
        return;
    }
    if ((flags & 0x80u) == 0u) {
        chest_lock_info(combat, member);
        combat->chest_prompt = 0;
        return;
    }
    /* fn_0795E: unlock bit set+written first, then the trap roll
       (a key abort there would keep the bit); TRAP DEFEATED
       clears the f505e&0x100 wipe gate so it survives entry. */
    if (combat->save != NULL && combat->save->bytes != NULL &&
        at < combat->save->size) {
        combat->save->bytes[at] |= mask;
        combat->chest_save_index = (uint16_t)(combat->chest_index / 8u);
        combat->room->save_dirty = 1;
    }
    if (chest_trap_roll(combat, combat->chest_opener) == 0u) {
        combat->chest_side_panel_compass = 1u;
        chest_set_side_panel(combat, CHEST_TEXT_TRAP, CHEST_SIDE_PANEL_COLOR,
                       CHEST_TEXT_DEFEATED, CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        combat->room->f505e &= (uint16_t)~0x100u;
    }
    /* sub_07B1D: SFX unless record bit 0x2. */
    if ((flags & 2u) == 0u) {
        combat_sfx(combat, 6u);
    }
    chest_enter_modal(combat);
}

/* The portrait click answers the opener prompt. */
static void chest_pick_opener(yt2_combat *combat, unsigned int slot)
{
    yt2_party *party = combat->room->party;
    yt2_character *member;

    if (slot == 0u || slot > YT2_PARTY_ASSIGNED_MAX) {
        return;
    }
    if (party->assigned[slot - 1u] == 0u) {
        return;
    }
    member = &party->roster[party->assigned[slot - 1u] - 1u];
    if ((member->status & 0x1C40u) != 0u) {
        combat_sfx(combat, 3u);
        return;
    }
    combat->chest_opener = party->assigned[slot - 1u];
    chest_open_modal(combat);
}

/* SPACE on a chest: stale opener skips the prompt (v_94F7). */
static void chest_search_hit(yt2_combat *combat)
{
    yt2_party *party = combat->room->party;

    if (combat->chest_opener != 0u &&
        combat->chest_opener <= YT2_ROSTER_SLOTS) {
        yt2_character *member = &party->roster[combat->chest_opener - 1u];

        if ((member->status & 0x1C40u) == 0u) {
            chest_open_modal(combat);
            return;
        }
        combat_sfx(combat, 3u);
        combat->chest_opener = 0u;
    }
    chest_prompt_opener(combat);
}

/* fn_070EA on a loot cell: instant currency or cursor pickup. */
static void chest_take(yt2_combat *combat, unsigned int cell)
{
    yt2_chest_slot *slot;
    const uint8_t *def;
    const uint8_t *row;
    uint16_t flags;

    if (cell == 0u || cell > YT2_CHEST_SLOTS) {
        return;
    }
    slot = &combat->chest_staging[cell - 1u];
    if (slot->id == 0u) {
        return;
    }
    if (combat_item(combat, slot->id, &def, &row) != YT2_STATUS_OK) {
        return;
    }
    flags = chest_def_flag(def);
    if ((combat->room->f5060 & 0x20u) != 0u) {
        /* Shop stock (fn_070EA -> sub_07B45): receipt first, then
           the fn_0CD82 markup price (bartering of the saved opener,
           v_94F3) against the gold purse; insufficient gold cancels
           silently with the item still in its slot.  A priced take
           never clears the stock slot or sets its taken bit (the
           shop record is inexhaustible; sub_07B45 tail), and the
           purse line repaints after the deduction. */
        yt2_party *party = combat->room->party;
        yt2_character *opener = combat_dialogue_opener(combat);
        uint32_t price;
        uint32_t gold;

        /* The receipt presents as painted (fn_11F83's present);
           the modal loop never repaints after a loot click, so
           the session must not repaint over it. */
        combat->member_page = 1;
        price = yt2_dialogue_buy_price(opener, def);
        {
            uint8_t price_bcd[4];

            combat_cast_bcd_set(price_bcd, price);
            combat_item_receipt(combat, slot->id, 0u, opener, price_bcd);
        }
        gold = combat_cast_bcd_value(party->gold);
        if (gold < price) {
            return;
        }
        combat_cast_bcd_set(party->gold, gold - price);
        combat->chest_cursor = chest_def_icon(def);
        combat->chest_carried = slot->id;
        combat->chest_carried_weight = chest_def_weight(def);
        combat->chest_carried_count = slot->count;
        combat_gold_paint(combat);
        return;
    }
    if ((flags & 0x80u) != 0u || (flags & 0x40u) != 0u ||
        (flags & 0x20u) != 0u) {
        /* Instant credit (SFX 7) with the side panel receipt. */
        uint8_t *purse = combat->room->party->gold;
        const char *label = COMBAT_TEXT_GOLD;
        uint8_t amount[4];
        char number[16];
        unsigned int value = slot->count;

        /* B1 credits in 80h (gold), 40h (ore), 20h (nuore) order. */
        if ((flags & 0x80u) == 0u && (flags & 0x40u) != 0u) {
            purse = combat->room->party->ore;
            label = COMBAT_TEXT_ORE;
        } else if ((flags & 0x80u) == 0u && (flags & 0x20u) != 0u) {
            purse = combat->room->party->nuore;
            label = COMBAT_TEXT_NUORE;
        }
        combat_sfx(combat, 7u);
        combat->chest_carried = slot->id;
        amount[0] = 0u;
        amount[1] = (uint8_t)((value / 10000u) % 10u);
        amount[2] =
            (uint8_t)(((value / 1000u) % 10u) << 4 | ((value / 100u) % 10u));
        amount[3] =
            (uint8_t)(((value / 10u) % 10u) << 4 | (value % 10u));
        combat_bcd_add(purse, amount);
        combat_bcd_format(amount, number, sizeof(number));
        /* fn_070EA currency arm: present, VGA clear, receipt. */
        combat->chest_side_panel_compass = 1u;
        chest_set_side_panel(combat, label, CHEST_SIDE_PANEL_COLOR, number,
                       CHEST_SIDE_PANEL_VALUE_COLOR, NULL, 0u);
        slot->id = 0u;
        slot->count = 0u;
        combat->chest_taken |= (uint8_t)(0x80u >> (cell - 1u));
        return;
    }
    /* Plain pickup to the cursor with the name paint. */
    combat->chest_cursor = chest_def_icon(def);
    combat->chest_carried = slot->id;
    combat->chest_carried_weight = chest_def_weight(def);
    combat->chest_carried_count = slot->count;
    slot->id = 0u;
    slot->count = 0u;
    combat->chest_taken |= (uint8_t)(0x80u >> (cell - 1u));
    chest_stage_name(combat, combat->chest_carried);
}

/* fn_070EA drop-back: the cursor's item returns to its record slot. */
static void chest_drop_back(yt2_combat *combat)
{
    unsigned int id = combat->chest_carried;

    if (combat->chest_cursor == 0u || id == 0u) {
        return;
    }
    for (unsigned int i = 0u; i < YT2_CHEST_SLOTS; i++) {
        if (chest_read16(combat->chest_record + 4u + i * 2u) == id) {
            const uint8_t *def;
            const uint8_t *row;

            if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK) {
                return;
            }
            if ((chest_def_flag(def) & 0x2000u) != 0u &&
                chest_def_weight(def) != combat->chest_carried_weight) {
                combat_sfx(combat, 3u);
                return;
            }
            if ((chest_def_flag(def) & 0x100u) != 0u && row != NULL) {
                uint16_t sub = chest_read16(row + 2u);

                if ((sub & 1u) != 0u &&
                    chest_read16(row + 4u) != combat->chest_carried_count) {
                    combat_sfx(combat, 3u);
                    return;
                }
            }
            if ((combat->room->f5060 & 0x20u) != 0u) {
                /* Shop sell-back (loc_07324 -> sub_07BC1): credit
                   the fn_0CD82 markup price, clear the cursor, wipe
                   the side panel and repaint the purse.  The stock
                   slot itself is untouched (a take never cleared
                   it). */
                yt2_party *party = combat->room->party;
                yt2_character *opener = combat_dialogue_opener(combat);
                uint32_t price;

                combat->member_page = 1;
                price = yt2_dialogue_buy_price(opener, def);
                combat_cast_bcd_set(
                    party->gold,
                    combat_cast_bcd_value(party->gold) + price);
                combat->chest_cursor = 0u;
                combat->chest_carried = 0u;
                combat->chest_carried_weight = 0u;
                combat->chest_carried_count = 0u;
                chest_side_panel_clear(combat, 1);
                combat->room->f505e &= (uint16_t)~0x100u;
                combat_gold_paint(combat);
                return;
            }
            combat->chest_staging[i].id = (uint16_t)id;
            combat->chest_staging[i].count = combat->chest_carried_count;
            combat->chest_taken &= (uint8_t)~(0x80u >> i);
            combat->chest_cursor = 0u;
            combat->chest_carried = 0u;
            combat->chest_carried_weight = 0u;
            combat->chest_carried_count = 0u;
            /* loc_072E7 tail: the loot repaint plus the name. */
            chest_stage_name(combat, id);
            return;
        }
    }
    combat_sfx(combat, 3u);
}

/* Currency pane (fn_1765A): three labeled pairs at rows
   96/102/114/120/132/138, then the sticky set. Shared by the
   modal cells and the explore quick access pane (loc_0023B). */
/* fn_1765A proper (silent; the toggle tail owns SFX 2). */
static void chest_currency_stage(yt2_combat *combat)
{
    static const int rows[6] = {96, 102, 114, 120, 132, 138};
    char numbers[3][16];
    const char *labels[3] = {COMBAT_TEXT_GOLD, COMBAT_TEXT_ORE,
                             COMBAT_TEXT_NUORE};
    const uint8_t *purses[3];
    unsigned int i;

    /* fn_1765A's fn_06EA4 consumes a pending award first. */
    combat->award_pending = 0;
    purses[0] = combat->room->party->gold;
    purses[1] = combat->room->party->ore;
    purses[2] = combat->room->party->nuore;
    /* Gated clear first (usually a no-op), then the set. */
    if (combat->chest_side_panel_sticky) {
        combat->chest_side_panel_compass = 1u;
    }
    combat->chest_side_panel_sticky = 1u;
    combat->chest_paint_stale = 1u;
    combat->chest_side_panel_lines = 0u;
    for (i = 0u; i < 3u; i++) {
        combat_bcd_format(purses[i], numbers[i], sizeof(numbers[i]));
        chest_side_panel_line(combat, 2u * i, labels[i], CHEST_SIDE_PANEL_COLOR,
                        rows[2u * i]);
        chest_side_panel_line(combat, 2u * i + 1u, numbers[i],
                        CHEST_SIDE_PANEL_VALUE_COLOR, rows[2u * i + 1u]);
    }
    combat->chest_side_panel_lines = 6u;
}

static void chest_currency_pane(yt2_combat *combat)
{
    /* Modal/cell entry: the click itself blips (stale frame). */
    chest_currency_stage(combat);
    combat_sfx(combat, 2u);
}

/* fn_176EC on a quick access cell: drop, swap, pickup, or the currency pane. */
/*
 * Quick-access right-click use (fn_1789B -> fn_19B42): pane-open
 * gate, carried-cursor block, fn_1DC1A eligibility.  In the chest
 * modal the row-word specials apply (loc_07627/66A): bit 8 closes
 * quietly through the shared close (taken-byte write included,
 * SFX 6 suppressed), bit 0x10 buzzes.
 */
static int combat_quick_right(yt2_combat *combat, int x, int y, int in_chest,
                              yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int cell;
    yt2_chest_slot *slot;
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    unsigned int id;
    unsigned int member;

    if ((party->explore_flags & 0x1000u) == 0u) {
        return YT2_STATUS_OK;
    }
    cell = chest_hit(quick_access_cells, 9u, x, y);
    if (cell < 4u || cell > 9u) {
        return YT2_STATUS_OK;
    }
    slot = &combat->quick_access[cell - 4u];
    if (slot->id == 0u || combat->chest_cursor != 0u) {
        return YT2_STATUS_OK;
    }
    id = slot->id;
    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK ||
        !yt2_dialogue_quick_usable(def, row)) {
        return YT2_STATUS_OK;
    }
    if (in_chest && row != NULL) {
        uint16_t row0 = combat_read16(row);

        /* loc_0760F tail: bit 8 quiet-dismisses (loc_07627, no
           SFX 6), bit 10h takes the normal sub_07AD9 close. */
        if ((row0 & 8u) != 0u) {
            if ((combat->room->f5060 & 0x80u) != 0u) {
                combat_sfx(combat, 3u);
                if (present != NULL) {
                    present(context);
                }
                return YT2_STATUS_OK;
            }
            chest_close_ex(combat, 1);
            return yt2_combat_repaint(combat, present, context);
        }
        if ((row0 & 0x10u) != 0u) {
            if ((combat->room->f5060 & 0x80u) != 0u) {
                combat_sfx(combat, 3u);
                if (present != NULL) {
                    present(context);
                }
                return YT2_STATUS_OK;
            }
            chest_close(combat);
            return yt2_combat_repaint(combat, present, context);
        }
    }
    member = combat->pack_current != 0u ? combat->pack_current : 1u;
    combat_item_use(combat, member, id, present, context);
    for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
        combat->quick_access[i].id = party->pool[i].id;
        combat->quick_access[i].count = party->pool[i].count;
    }
    return YT2_STATUS_OK;
}

static void quick_access_click(yt2_combat *combat, unsigned int cell)
{
    if (cell >= 1u && cell <= 3u) {
        chest_currency_pane(combat);
        return;
    }
    if (cell < 4u || cell > 9u) {
        return;
    }
    {
        yt2_chest_slot *slot = &combat->quick_access[cell - 4u];

        if (combat->chest_cursor == 0u) {
            const uint8_t *def;
            const uint8_t *row;

            if (slot->id == 0u) {
                return;
            }
            if (combat_item(combat, slot->id, &def, &row) !=
                YT2_STATUS_OK) {
                return;
            }
            combat->chest_carried = slot->id;
            combat->chest_carried_count = slot->count;
            slot->id = 0u;
            slot->count = 0u;
            /* B1 sub_1782C takes the item's own icon and weight. */
            combat->chest_cursor = chest_def_icon(def);
            combat->chest_carried_weight = chest_def_weight(def);
            /* loc_17858 stages the name WorkSeg-side (quiescently
               invisible: the next action clears or overwrites it),
               but the sticky set is observable at the next clear. */
            combat->chest_side_panel_sticky = 1u;
            return;
        }
        if (slot->id == 0x2Fu && combat->chest_carried >= 0x21u &&
            combat->chest_carried <= 0x2Eu) {
            /* Gem socket (fn_1C09C): SFX 4, accrue the key bit,
               consume the carried key. */
            {
                const uint8_t *def = NULL;

                combat_sfx(combat, 4u);
                if (combat_item(combat, combat->chest_carried, &def,
                                NULL) == YT2_STATUS_OK && def != NULL) {
                    combat_keyring_add(combat, combat->chest_carried, def);
                }
            }
            combat->chest_cursor = 0u;
            combat->chest_carried = 0u;
            combat->chest_carried_weight = 0u;
            combat->chest_carried_count = 0u;
            return;
        }
        {
            const uint8_t *def;
            const uint8_t *row;

            if (combat_item(combat, combat->chest_carried, &def,
                            &row) != YT2_STATUS_OK ||
                (chest_def_flag(def) & 0x2000u) != 0u) {
                combat_sfx(combat, 3u);
                return;
            }
        }
        if (slot->id == 0u) {
            combat_sfx(combat, 6u);
            slot->id = combat->chest_carried;
            slot->count = combat->chest_carried_count;
            combat->chest_cursor = 0u;
            combat->chest_carried = 0u;
            combat->chest_carried_weight = 0u;
            combat->chest_carried_count = 0u;
            /* fn_176EC drop: gated clear (the take set the
               sticky), silent paint. */
            if (combat->chest_side_panel_sticky) {
                combat->chest_side_panel_compass = 1u;
            }
            combat->chest_side_panel_sticky = 0u;
            chest_set_side_panel(combat, NULL, 0u, NULL, 0u, NULL, 0u);
            return;
        }
        {
            /* Swap carried and staged. */
            uint16_t id = slot->id;
            uint16_t count = slot->count;
            const uint8_t *def;
            const uint8_t *row;

            combat_sfx(combat, 6u);
            slot->id = combat->chest_carried;
            slot->count = combat->chest_carried_count;
            combat->chest_carried = id;
            combat->chest_carried_count = count;
            combat->chest_carried_weight = 0u;
            if (combat_item(combat, id, &def, &row) == YT2_STATUS_OK) {
                combat->chest_cursor = chest_def_icon(def);
                combat->chest_carried_weight = chest_def_weight(def);
            }
            /* Same WorkSeg staging as pickup (see above). */
            combat->chest_side_panel_sticky = 1u;
        }
    }
}

/* sub_0908B: fresh 0x2000 items mint an instance count. */
static uint16_t chest_mint(yt2_combat *combat, const uint8_t *def,
                           uint16_t count)
{
    if ((chest_def_flag(def) & 0x2000u) == 0u || count != 0u) {
        return count;
    }
    combat->chest_instance_next++;
    return combat->chest_save_index;
}

/* fn_0AACC: apply an equipped item's sub-row bonuses (static-only).
   Offsets below 0x32 apply directly; the rest skip zero cells.
   Out-of-roster offsets read as zero (vanilla reads stale DGROUP;
   machine/state-dependent, treated as absent). */
static void chest_equip_bonuses(yt2_combat *combat, yt2_character *member,
                                unsigned int slot, unsigned int id)
{
    const uint8_t *def;
    const uint8_t *row;
    const uint8_t *sub;
    unsigned int subid;
    uint8_t *base;
    unsigned int touched = 0u;

    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK) {
        return;
    }
    (void)row;
    subid = chest_read16(def + 2);
    if (subid == 0u || combat->world->bytes == NULL ||
        combat->save == NULL || combat->save->bytes == NULL) {
        return;
    }
    if ((size_t)YT2_ITEM_STRUCT_OFFSET + (size_t)subid + 16u >
        combat->world->size) {
        return;
    }
    base = combat->save->bytes + YT2_SAVE_PARTY_OFFSET + 0x1F4u +
           (size_t)(slot - 1u) * 0x1F4u;
    sub = combat->world->bytes + YT2_ITEM_STRUCT_OFFSET + subid;
    for (unsigned int i = 0u; i < 4u; i++) {
        unsigned int off = chest_read16(sub + i * 4u);
        unsigned int value = chest_read16(sub + i * 4u + 2u);
        unsigned int have;

        if (off == 0u) {
            break;
        }
        if (off >= 0x1F4u) {
            continue;
        }
        have = chest_read16(base + off);
        if (off >= 0x32u && have == 0u) {
            continue;
        }
        have += value;
        if (have > 999u) {
            have = 999u;
        }
        base[off] = (uint8_t)(have & 0xFFu);
        base[off + 1u] = (uint8_t)(have >> 8);
        touched = 1u;
    }
    if (touched) {
        yt2_party_parse_character(base, member);
    }
}

/* fn_0AB61: rederive capacity and base combat bonuses, then
   fn_0B3D2 recompute (current/max combat stats reset from
   bases+equipment).  The recompute tail is load-bearing: an
   equip/stat hit wipes potion-raised combat stats back to
   their derived values in B1. */
static void combat_rederive(yt2_combat *combat, yt2_character *member)
{
    yt2_party_rederive(member);
    combat_recompute(combat, member);
}

/* fn_0B3D2: recompute current/max combat stats from bases+equipment. */
static void combat_recompute(yt2_combat *combat, yt2_character *member)
{
    yt2_paperdoll_recompute(&combat->paperdoll, member);
}

/* fn_08D3F: portrait drop (equip slots, weight check, pack insert). */
static void chest_portrait_drop(yt2_combat *combat, unsigned int position)
{
    yt2_party *party = combat->room->party;
    yt2_character *member;
    const uint8_t *def;
    const uint8_t *row;
    uint16_t flags;
    unsigned int id;
    unsigned int equipped = 0u;
    int skip_bonuses = 0;

    if (combat->chest_cursor == 0u || position == 0u ||
        position > YT2_PARTY_ASSIGNED_MAX ||
        party->assigned[position - 1u] == 0u) {
        return;
    }
    id = combat->chest_carried;
    member = &party->roster[party->assigned[position - 1u] - 1u];
    if (id != 0x11u &&
        member->carried_weight + combat->chest_carried_weight >
            member->current.combat.carry_capacity) {
        combat_sfx(combat, 3u);
        return;
    }
    if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK) {
        combat_sfx(combat, 3u);
        return;
    }
    flags = chest_def_flag(def);
    /* Each affinity tries its slot, then falls through to pack. */
    if ((flags & 0x8000u) != 0u) {
        if (member->equipment[0].id == 0u) {
            member->equipment[0].id = (uint16_t)id;
            member->equipment[0].count = combat->chest_carried_count;
            member->wear[0] = 0u;
            equipped = 1u;
        }
    } else if ((flags & 0x2000u) != 0u) {
        if (member->equipment[1].id == 0u) {
            member->equipment[1].id = (uint16_t)id;
            member->equipment[1].count =
                chest_mint(combat, def, combat->chest_carried_count);
            equipped = 1u;
            skip_bonuses = 1; /* loc_08FEC tail skips fn_0AACC */
        }
    } else if ((flags & 0x4000u) != 0u) {
        /* loc_08E61: the stackable gate is also the param row's
           word1 bit 0 (bx = v_0CE2 after the re-lookup). */
        if (member->equipment[2].id == 0u &&
            ((row == NULL || (chest_read16(row + 2) & 1u) == 0u) ||
             member->equipment[3].id == 0u)) {
            member->equipment[2].id = (uint16_t)id;
            member->equipment[2].count = combat->chest_carried_count;
            member->wear[1] = 0u;
            equipped = 1u;
        }
    } else if ((flags & 0x800u) != 0u) {
        if (member->equipment[3].id == 0u &&
            (member->flags & 0x20u) == 0u) {
            member->equipment[3].id = (uint16_t)id;
            member->equipment[3].count = combat->chest_carried_count;
            member->wear[2] = 0u;
            equipped = 1u;
        }
    } else if ((flags & 0x400u) != 0u) {
        if (member->equipment[4].id == 0u) {
            member->equipment[4].id = (uint16_t)id;
            member->equipment[4].count = combat->chest_carried_count;
            equipped = 1u;
        } else if (member->equipment[5].id == 0u) {
            member->equipment[5].id = (uint16_t)id;
            member->equipment[5].count = combat->chest_carried_count;
            equipped = 1u;
        }
    } else if ((flags & 0x200u) != 0u) {
        /* loc_08ED5: the worn-slot pick reads the parameter row's
           gate word ([bx+2] with bx = v_0CE2), not the def's adds
           offset at +2. */
        static const uint16_t bits[5] = {0x8000u, 0x4000u, 0x2000u, 0x1000u,
                                         0x800u};

        if (row != NULL) {
            uint16_t sub = chest_read16(row + 2);

            for (unsigned int i = 0u; i < YT2_EFFECT_SLOTS; i++) {
                if ((sub & bits[i]) != 0u) {
                    if (member->effects[i] == 0u) {
                        member->effects[i] = (uint16_t)id;
                        equipped = 1u;
                    }
                    break;
                }
            }
        }
    }
    if (equipped) {
        if (!skip_bonuses) {
            chest_equip_bonuses(combat, member,
                                party->assigned[position - 1u], id);
        }
        combat_rederive(combat, member);
    } else {
        unsigned int placed = 0u;

        for (unsigned int i = 0u; i < YT2_PACK_SLOTS && !placed; i++) {
            if (member->pack[i].id == 0u) {
                member->pack[i].id = (uint16_t)id;
                member->pack[i].count =
                    chest_mint(combat, def, combat->chest_carried_count);
                placed = 1u;
            }
        }
        if (!placed) {
            combat_sfx(combat, 3u);
            return;
        }
        /* B1 accrues keyring bits only on socketing into item 47
           (fn_1C09C's two sites); plain placement does not. */
    }
    if (id != 0x11u) {
        member->carried_weight += combat->chest_carried_weight;
    }
    combat_recompute(combat, member);
    yt2_room_update_skill_flags(party);
    /* fn_08D3F's tail is silent: no SFX on the portrait drop. */
    combat->chest_cursor = 0u;
    combat->chest_carried = 0u;
    combat->chest_carried_weight = 0u;
    combat->chest_carried_count = 0u;
    /* loc_07569: gated clear (the take set the sticky),
       silent paint. */
    if (combat->chest_side_panel_sticky) {
        combat->chest_side_panel_compass = 1u;
    }
    combat->chest_side_panel_sticky = 0u;
    chest_set_side_panel(combat, NULL, 0u, NULL, 0u, NULL, 0u);
}

/* loc_075B8: SPACE closes (taken flush + explore render). */
static void combat_dialogue_object_closed(yt2_combat *combat);

/* B1 has two close shapes: sub_07AD9 (SFX 6 + message dec) and the
   loc_07627 bit-8 quick-dismiss (same dec + taken write, silent). */
static void chest_close_ex(yt2_combat *combat, int quiet)
{
    size_t at =
        YT2_CHEST_TAKEN_OFFSET + (size_t)combat->chest_index;
    uint16_t flags = chest_read16(combat->chest_record + 0);

    /* sub_07AD9: dialogue-shop close (f5060&80+&20) returns
       without the taken-byte flush. */
    if ((combat->room->f5060 & 0xA0u) != 0xA0u &&
        combat->save != NULL && combat->save->bytes != NULL &&
        at < combat->save->size) {
        combat->save->bytes[at] = combat->chest_taken;
        combat->chest_save_index = combat->chest_index;
        /* sub_07AD9 writes through (service 0x0A). */
        combat->room->save_dirty = 1;
    }
    if ((combat->room->f5060 & 0x80u) == 0u && (flags & 2u) == 0u) {
        if (!quiet) {
            combat_sfx(combat, 6u);
        }
        if (combat->chest_messages > 0u) {
            combat->chest_messages--;
            chest_bump_view(combat, 1);
        }
    }
    combat->chest_open = 0;
    combat->chest_prompt = 0;
    combat->chest_side_panel_lines = 0u;
    /* Back to explore: the compass repaints fresh. */
    combat->chest_compass_fresh = 1u;
    combat->room->f5060 &= (uint16_t)~0x200u;
    combat_panel_restore_modal(combat);
    /* The close presents stale: repaint the restored panel now
       (B1's fn_11836 + fn_117AC at loc_00465). */
    yt2_combat_panel_paint(combat, combat->surface);
    if (combat->dialogue_object) {
        combat_dialogue_object_closed(combat);
    }
}

static void chest_close(yt2_combat *combat)
{
    chest_close_ex(combat, 0);
}

/* Dialogue keyword click rects (B1 table at 645Eh): two columns of
   five, ids 1..10. */
static const combat_box dialogue_keyword_boxes[] = {
    {58, 135, 32, 37, 1},  {58, 135, 38, 43, 2},  {58, 135, 44, 49, 3},
    {58, 135, 50, 55, 4},  {58, 135, 56, 61, 5},  {142, 220, 32, 37, 6},
    {142, 220, 38, 43, 7}, {142, 220, 44, 49, 8}, {142, 220, 50, 55, 9},
    {142, 220, 56, 61, 10},
};

static void combat_dialogue_save_party(yt2_combat *combat)
{
    if (combat->save != NULL && combat->save->bytes != NULL &&
        combat->room != NULL && combat->room->party != NULL) {
        yt2_party_write(combat->save->bytes + YT2_SAVE_PARTY_OFFSET,
                        YT2_SAVE_PARTY_SIZE, combat->room->party);
    }
}

/* First assigned member (B1's [v_50C0] = 963Bh for the dialogue arms). */
static yt2_character *combat_dialogue_speaker(yt2_combat *combat)
{
    yt2_party *party;
    unsigned int slot;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return NULL;
    }
    party = combat->room->party;
    slot = party->assigned[0];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return NULL;
    }
    return &party->roster[slot - 1u];
}

/* fn_0CD82's pricing member: v_94F3 (active[0], the member the
   dialogue picker saved), falling back to the first assigned member
   when no opener is saved. */
static yt2_character *combat_dialogue_opener(yt2_combat *combat)
{
    yt2_party *party;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return NULL;
    }
    party = combat->room->party;
    if (party->active[0] != 0u && party->active[0] <= YT2_ROSTER_SLOTS) {
        return &party->roster[party->active[0] - 1u];
    }
    return combat_dialogue_speaker(combat);
}

/* Tail grants (dialogue.c) plus the fn_0ABEC means refresh. */
static void combat_dialogue_tail(yt2_combat *combat)
{
    yt2_dialogue_keyword keyword;

    if (combat->world == NULL || combat->room->party == NULL ||
        yt2_dialogue_keyword_at(combat->world->bytes, combat->world->size,
                                &combat->dialogue,
                                combat->dialogue.current,
                                &keyword) != YT2_STATUS_OK) {
        return;
    }
    if (yt2_dialogue_tail_grants(combat->room->party, &combat->dialogue,
                                 &keyword)) {
        yt2_party *party = combat->room->party;

        /* fn_0B588's fn_0AB61 per granted member ends in fn_0B3D2. */
        for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
            unsigned int slot = party->assigned[i];
            yt2_character *member;

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[slot - 1u];
            if ((member->status & 0x40u) != 0u) {
                continue;
            }
            combat_recompute(combat, member);
        }
        yt2_room_update_skill_flags(combat->room->party);
    }
}

/* After a select present: run the owed fn_195DA recompute and the
   tail grants in B1's order (fn_0CB2A, then loc_07D54). */
static void combat_dialogue_after_present(yt2_combat *combat)
{
    yt2_dialogue *dialogue = &combat->dialogue;

    if (dialogue->challenge_sfx != 0u) {
        combat_sfx(combat, dialogue->challenge_sfx);
        dialogue->challenge_sfx = 0u;
    }
    if (dialogue->arm_sfx != 0u) {
        combat_sfx(combat, dialogue->arm_sfx);
        dialogue->arm_sfx = 0u;
    }
    if (dialogue->bonus_skill_pending && !combat->dialogue_bonus_open) {
        /* Skill purchase (loc_0BFE2): pay, copy max->cur (done in
           the arm), then the fn_09484 screen before the skill bit. */
        dialogue->bonus_started = 1;
        combat->dialogue_bonus_open = 1;
    }
    if (dialogue->state == YT2_DIALOGUE_TRAIN_WAIT) {
        /* fn_0AB61 tail (loc_0C55F): recompute combat stats from
           bases+equipment after the purchase gains. */
        yt2_character *speaker = combat_dialogue_speaker(combat);

        if (speaker != NULL) {
            combat_recompute(combat, speaker);
        }
    }
    if (dialogue->recompute_pending) {
        dialogue->recompute_pending = 0;
        if (combat->world != NULL) {
            yt2_dialogue_recompute_flags(combat->world->bytes,
                                         combat->world->size, dialogue,
                                         combat_dialogue_speaker(combat));
            /* B1 loc_0CBA0: fn_0B9B4 rebuilds the topic menu right
               after the fn_195DA recompute, before the next pick. */
            yt2_dialogue_build_menu(combat->world->bytes,
                                    combat->world->size,
                                    combat->room->party, dialogue);
        }
    }
    combat_dialogue_tail(combat);
}

/* Picker confirm (fn_0A834 dialog 10 result into fn_0B383): a fit
   member saves as the opener (active[0], B1's v_94F3) and the armed
   post-select arms rerun (buy editor, sell pack, or object modal);
   a dead/out pick buzzes and stays (fn_0A692). */
/*
 * sub_0C8CF pay gate (flags&0x2000 records): type 1/2/3 pay the
 * header BCD cost from gold/ore/nuore, other types consume one
 * item via fn_0CE82+fn_179C4 (combat_transfer_consume). Success
 * latches f5060&0x40 and proceeds to dispatch; failure paints
 * the error line in place of the record text and skips apply.
 * Returns 1 when handled (dispatch must be skipped).
 */
static int combat_dialogue_pay_gate(yt2_combat *combat,
                                    unsigned int index)
{
    yt2_dialogue *dialogue = &combat->dialogue;
    yt2_party *party = combat->room->party;
    yt2_dialogue_keyword keyword;
    uint8_t *purse = NULL;
    const char *error = NULL;

    if (combat->world == NULL || party == NULL ||
        yt2_dialogue_keyword_at(combat->world->bytes,
                                combat->world->size, dialogue, index,
                                &keyword) != YT2_STATUS_OK ||
        (keyword.flags & 0x2000u) == 0u) {
        return 0;
    }
    /* sub_0C8CF clears the quest-live latch on entry. */
    combat->room->f5060 &= (uint16_t)~0x40u;
    dialogue->pay_error_text[0] = '\0';
    if (keyword.type == 1u) {
        purse = party->gold;
        error = "YOU DON'T HAVE ENOUGH GOLD.";
    } else if (keyword.type == 2u) {
        purse = party->ore;
        error = "YOU DON'T HAVE ENOUGH RIGHT NOW. ";
    } else if (keyword.type == 3u) {
        purse = party->nuore;
        error = "YOU DON'T HAVE ENOUGH RIGHT NOW. ";
    }
    if (purse != NULL) {
        uint32_t have = combat_cast_bcd_value(purse);
        uint32_t cost = combat_cast_bcd_value(dialogue->challenge_cost);

        if (have < cost) {
            snprintf(dialogue->pay_error_text,
                     sizeof(dialogue->pay_error_text), "%s", error);
        } else {
            combat_cast_bcd_set(purse, have - cost);
            combat->room->f5060 |= 0x40u;
            return 0;
        }
    } else if (combat_transfer_consume(combat, keyword.type)) {
        combat->room->f5060 |= 0x40u;
        return 0;
    } else {
        snprintf(dialogue->pay_error_text,
                 sizeof(dialogue->pay_error_text),
                 "YOU DON'T SEEM TO HAVE THAT ITEM.");
    }
    /* B1 still applies the record on gate failure (loc_07CB7
       fn_0BC0E; quest effects gated off by the cleared latch),
       then rebuilds the menu from the applied flags. */
    yt2_dialogue_apply(party, dialogue, &keyword, 0);
    yt2_dialogue_build_menu(combat->world->bytes, combat->world->size,
                            party, dialogue);
    dialogue->state = (keyword.flags & 0x01u) != 0u
                          ? YT2_DIALOGUE_WAIT_CLOSE
                          : YT2_DIALOGUE_MENU;
    return 1;
}

static int combat_dialogue_picker_confirm(yt2_combat *combat,
                                          unsigned int slot,
                                          yt2_room_present_fn present,
                                          void *context);

static int combat_dialogue_picker_cancel(yt2_combat *combat,
                                         yt2_room_present_fn present,
                                         void *context)
{
    combat->dialogue_picker_open = 0;
    combat->dialogue_picker_translate = 0;
    combat->dialogue_pending_npc = 0u;
    combat->dialogue_picker_itemuse = 0;
    combat->picker_spell_id = 0u;
    combat->picker_spell_item_id = 0u;
    combat->picker_spell_caster = 0u;
    combat->picker_learn_spell_id = 0u;
    combat->picker_learn_item_id = 0u;
    combat->picker_lore_record_id = 0u;
    combat->picker_lore_row_word2 = 0u;
    combat->picker_statleg = 0;
    combat->picker_temple = 0;
    combat_learn_clear(combat);
    combat->picker_weapon_item_id = 0u;
    combat->picker_weapon_ax_base = 0u;
    return yt2_combat_repaint(combat, present, context);
}

/* Object arm (fn_0CCB9/fn_0AFBE): record flags 0x1000/0x8000 open
   the chest modal for door record `type` (fn_07727 + fn_073E3, the
   existing chest machinery).  Repaints here (the chest branch paints
   the modal); returns 1 when handled. */
static int combat_dialogue_object_arm(yt2_combat *combat,
                                      yt2_room_present_fn present,
                                      void *context)
{
    yt2_dialogue_keyword keyword;

    if (combat->world == NULL || combat->room->party == NULL ||
        combat->dialogue.state != YT2_DIALOGUE_MENU ||
        yt2_dialogue_keyword_at(combat->world->bytes, combat->world->size,
                                &combat->dialogue,
                                combat->dialogue.current,
                                &keyword) != YT2_STATUS_OK ||
        (keyword.flags & 0x9000u) == 0u) {
        return 0;
    }
    if (chest_load(combat, keyword.type) != YT2_STATUS_OK) {
        return 0;
    }
    if ((keyword.flags & 0x8000u) != 0u) {
        combat->room->f5060 |= 0x20u;
    }
    chest_enter_modal(combat);
    combat->dialogue_object = 1;
    yt2_combat_repaint(combat, present, context);
    return 1;
}

static void combat_dialogue_riddle_arm(yt2_combat *combat);

/* Chest close back into the dialogue (fn_0CCB9/fn_0AFBE tail):
   redispatch the first visible keyword. */
static void combat_dialogue_object_closed(yt2_combat *combat)
{
    yt2_dialogue *dialogue = &combat->dialogue;

    combat->dialogue_object = 0;
    combat->room->f5060 &= (uint16_t)~0x20u;
    if (combat->world == NULL || combat->room->party == NULL ||
        dialogue->visible_count == 0u) {
        return;
    }
    if (combat_dialogue_pay_gate(combat, dialogue->visible[0])) {
        combat_dialogue_save_party(combat);
        return;
    }
    yt2_dialogue_dispatch_record(combat->world->bytes, combat->world->size,
                                 combat->room->party, dialogue,
                                 dialogue->visible[0],
                                 (combat->room->f5060 & 0x40u) != 0u,
                                 combat_dialogue_speaker(combat));
    if (dialogue->state == YT2_DIALOGUE_RIDDLE) {
        combat_dialogue_riddle_arm(combat);
    } else {
        combat_dialogue_tail(combat);
    }
    combat_dialogue_save_party(combat);
}

/* Post-select arms in B1 dispatch order: object modal (0x1000/0x8000),
   pack (0x100/0x40), buy (0x80).  Returns 1 when a sub-modal already
   presented (pack panes or the chest modal). */
static int combat_dialogue_post_arms(yt2_combat *combat,
                                    yt2_room_present_fn present,
                                    void *context)
{
    yt2_dialogue_keyword keyword;
    unsigned int mode;

    if (combat->world == NULL || combat->pack_open != 0u ||
        yt2_dialogue_keyword_at(combat->world->bytes, combat->world->size,
                                &combat->dialogue,
                                combat->dialogue.current,
                                &keyword) != YT2_STATUS_OK) {
        return 0;
    }
    /* Member picker gate (fn_0B383, loc_07D13): BUY-named records and
       C000 records pick a fit opener first (saved in active[0]);
       &0x4000 then opens the sell pack (fn_0B30B). */
    if (combat->dialogue.state == YT2_DIALOGUE_MENU &&
        (((keyword.flags & 0x0080u) != 0u &&
          strncmp(keyword.name, "BUY ", 4u) == 0) ||
         (keyword.flags & 0xC000u) != 0u)) {
        int saved = yt2_dialogue_opener_saved(combat->room->party);

        if (saved < 0) {
            combat_sfx(combat, 3u);
        }
        if (saved <= 0) {
            combat->dialogue_picker_open = 1;
            return 0;
        }
        if ((keyword.flags & 0x4000u) != 0u) {
            combat->dialogue_pack_mode = 0x10u;
            combat->room->f5060 |= 0x10u;
            combat->sell_journal_valid = 0;
            if (combat_pack_open(combat, 0u, present, context) ==
                YT2_STATUS_OK) {
                return 1;
            }
            combat->dialogue_pack_mode = 0u;
            combat->room->f5060 &= (uint16_t)~0x10u;
            return 0;
        }
        /* BUY with a saved opener falls through to the buy trigger. */
    }
    if (combat_dialogue_object_arm(combat, present, context)) {
        return 1;
    }
    mode = yt2_dialogue_pack_mode(&keyword);
    if (mode == 0u) {
        /* Buy arm (fn_0B00F, record flag 0x80): the fn_0B383
           member picker already ran above (fit/dead opener cases);
           pure flag-0x80 riddle records dispatch to fn_0A6BC in
           the arm step and never arrive bare here. */
        if ((keyword.flags & 0x0080u) != 0u &&
            combat->dialogue.state == YT2_DIALOGUE_MENU &&
            (strncmp(keyword.name, "BUY ", 4u) == 0 ||
             (keyword.flags & 0x0800u) != 0u)) {
            combat->dialogue_buy_open = 1;
            combat->dialogue_buy_error = 0;
            combat->dialogue_buy_type = keyword.type;
            combat->dialogue_buy_len = 0u;
            combat->dialogue_buy_text[0] = '\0';
        }
        return 0;
    }
    combat->dialogue_pack_mode = mode;
    combat->room->f5060 |= (uint16_t)mode;
    if (combat_pack_open(combat, 0u, present, context) != YT2_STATUS_OK) {
        combat->dialogue_pack_mode = 0u;
        combat->room->f5060 &= (uint16_t)~mode;
        return 0;
    }
    return 1;
}

static void combat_dialogue_riddle_arm(yt2_combat *combat);

static int combat_dialogue_picker_confirm(yt2_combat *combat,
                                          unsigned int slot,
                                          yt2_room_present_fn present,
                                          void *context)
{
    yt2_party *party = combat->room->party;

    if (party == NULL || slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    if (combat->picker_weapon_item_id != 0u) {
        unsigned int weapon_id;
        unsigned int weapon_ax;

        if ((party->roster[slot - 1u].status & 0x1C40u) != 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        weapon_id = combat->picker_weapon_item_id;
        weapon_ax = combat->picker_weapon_ax_base;
        combat->picker_weapon_item_id = 0u;
        combat->dialogue_picker_open = 0;
        combat->weapon_saved_member = slot;
        combat_resolve_weapon_use(combat, slot, weapon_id, weapon_ax,
                                  present, context);
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_picker_itemuse) {
        /* Potion/scroll target (sub_1B32E): any assigned member, no
           fit gate; blocked legs buzz and stay in the picker. */
        yt2_character *target = &party->roster[slot - 1u];
        const uint8_t *def = NULL;
        const uint8_t *row = NULL;
        unsigned int id = combat->dialogue_picker_item;
        int applied;

        if (combat_item(combat, id, &def, &row) != YT2_STATUS_OK ||
            def == NULL) {
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_itemuse = 0;
            return YT2_STATUS_OK;
        }
        if (combat->picker_statleg) {
            unsigned int source_member =
                combat->dialogue_picker_pack_member;
            yt2_character *source;

            if ((target->status & 0x1C40u) != 0u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            combat->picker_statleg = 0;
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_itemuse = 0;
            combat_item_bonus_apply(combat, slot, id, 1, 1);
            /* fn_179C4 consume: one unit from the source pack;
               stackable rows decrement, a clearing slot falls by
               the def weight (loc_17B26).  Items staged from the
               pool quick panel fall through to the shared search. */
            {
                int found = 0;

                if (source_member >= 1u &&
                    source_member <= YT2_PARTY_ASSIGNED_MAX) {
                    unsigned int source_slot =
                        party->assigned[source_member - 1u];

                    if (source_slot != 0u &&
                        source_slot <= YT2_ROSTER_SLOTS) {
                        source = &party->roster[source_slot - 1u];
                        for (unsigned int i = 0u; i < YT2_PACK_SLOTS; i++) {
                            if (source->pack[i].id == id) {
                                int stackable = row != NULL &&
                                    (combat_read16(row + 2u) & 1u) != 0u;

                                found = 1;
                                if (stackable &&
                                    source->pack[i].count > 1u) {
                                    source->pack[i].count--;
                                } else {
                                    source->pack[i].id = 0u;
                                    source->pack[i].count = 0u;
                                    source->carried_weight =
                                        (uint16_t)(source->carried_weight -
                                                   chest_def_weight(def));
                                }
                                break;
                            }
                        }
                    }
                }
                if (!found) {
                    (void)combat_transfer_consume(combat, id);
                }
            }
            combat_dialogue_save_party(combat);
            return yt2_combat_repaint(combat, present, context);
        }
        if (combat->picker_lore_record_id != 0u) {
            unsigned int record_id;
            uint16_t lore_row;

            if ((target->status & 0x1C40u) != 0u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            record_id = combat->picker_lore_record_id;
            lore_row = combat->picker_lore_row_word2;
            combat->picker_lore_record_id = 0u;
            party->active[3] = (uint16_t)slot;
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_translate = 0;
            combat->dialogue_picker_itemuse = 0;
            combat->dialogue_pending_npc = 0u;
            if (combat_lore_open(combat, record_id, lore_row, target)) {
                (void)yt2_combat_repaint(combat, present, context);
            }
            return YT2_STATUS_OK;
        }
        if (combat->picker_temple) {
            /* Brown Potion (loc_1B146): fit member, chemistry >= 65,
               then the dialog-23 exchange choice. */
            static const char *const low[3] = {"YOUR SKILL  ",
                                               "IS NOT HIGH ",
                                               "ENOUGH!     "};

            if ((target->status & 0x1C40u) != 0u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            combat->picker_temple = 0;
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_itemuse = 0;
            if (target->current.skills.chemistry < 0x41u) {
                combat_dialog_text(combat, low, 3u, present, context);
                return YT2_STATUS_OK;
            }
            combat->temple_member = slot;
            combat->temple_choice_open = 1;
            chest_side_panel_clear(combat, 1);
            return yt2_combat_repaint(combat, present, context);
        }
        if (id == 0x20u) {
            /* fn_1AD22 lockpick: fit member only (unfit repicks),
               facing-door record, thievery roll (fn_17D2C). */
            uint16_t words[13];
            int locked_path = 0;
            int open_bit = 0;
            int nx;
            int ny;

            if ((target->status & 0x1C40u) != 0u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_itemuse = 0;
            /* fn_11A11: party cell first, then the facing door. */
            nx = (int)party->x;
            ny = (int)party->y;
            if (!yt2_room_door_record(combat->room, party->x, party->y,
                                     words, &locked_path, &open_bit)) {
                combat_facing_neighbor(party, &nx, &ny);
                if (nx < 0 || ny < 0 ||
                    !yt2_room_door_record(combat->room, (unsigned int)nx,
                                          (unsigned int)ny, words,
                                          &locked_path, &open_bit)) {
                    combat_sfx(combat, 3u);
                    if (present != NULL) {
                        present(context);
                    }
                    return YT2_STATUS_OK;
                }
            }
            (void)locked_path;
            if (open_bit) {
                chest_set_side_panel(combat, CHEST_TEXT_NOT_LOCKED,
                                     CHEST_SIDE_PANEL_COLOR, NULL, 0u, NULL,
                                     0u);
            } else if ((words[0] & 0x0040u) == 0u) {
                combat_lock_info(combat, target, words[0], words[1]);
            } else {
                int difficulty = (int)(words[1] / 100u);
                int chance = (int)(5 * ((int)target->level - difficulty)) +
                             (int)target->current.skills.thievery;
                unsigned int roll;

                if (chance < 5) {
                    chance = 5;
                }
                roll = yt2_create_rand(&combat->room->rng_seed,
                                       combat->room->time_word, 100u);
                if ((int)roll > chance) {
                    /* Break: SFX 4, THE LOCKPICK BROKE, unit spent. */
                    static const char *const broke[2] = {
                        "THE LOCKPICK", "BROKE"};

                    combat_sfx(combat, 4u);
                    chest_set_side_panel(combat, broke[0],
                                         CHEST_SIDE_PANEL_COLOR, broke[1],
                                         CHEST_SIDE_PANEL_COLOR, NULL, 0u);
                    for (unsigned int i = 0u; i < YT2_PACK_SLOTS; i++) {
                        if (target->pack[i].id == id) {
                            if (target->pack[i].count > 1u) {
                                target->pack[i].count--;
                            } else {
                                target->pack[i].id = 0u;
                                target->pack[i].count = 0u;
                            }
                            break;
                        }
                    }
                } else {
                    combat_sfx(combat, 0x2Au);
                    if ((words[0] & 0x0080u) != 0u) {
                        chest_set_side_panel(combat, CHEST_TEXT_TRAP,
                                             CHEST_SIDE_PANEL_COLOR,
                                             CHEST_TEXT_DEFEATED,
                                             CHEST_SIDE_PANEL_COLOR, NULL,
                                             0u);
                    } else {
                        chest_set_side_panel(combat, "UNLOCKED",
                                             CHEST_SIDE_PANEL_COLOR, NULL,
                                             0u, NULL, 0u);
                    }
                    (void)yt2_room_door_unlock(combat->room,
                                               (unsigned int)nx,
                                               (unsigned int)ny);
                    yt2_room_relocate(combat->room);
                }
            }
            combat_dialogue_save_party(combat);
            if (present != NULL) {
                present(context);
            }
            return YT2_STATUS_OK;
        }
        if (combat->picker_learn_spell_id != 0u) {
            /* Dialog-32 LEARN: overlay-gated spellbook bit, staged
               feedback slot, item consumed. */
            unsigned int spell_id;
            unsigned int item_id;
            int assigned_index = -1;

            if ((target->overlay & 0x8000u) != 0u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            spell_id = combat->picker_learn_spell_id;
            item_id = combat->picker_learn_item_id;
            combat->picker_learn_spell_id = 0u;
            combat->picker_learn_item_id = 0u;
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_itemuse = 0;
            {
                unsigned int word = (spell_id - 1u) / 16u;

                if (word < YT2_SPELLBOOK_WORDS) {
                    target->spellbook[word] =
                        (uint16_t)(target->spellbook[word] |
                                   (0x8000u >> ((spell_id - 1u) % 16u)));
                }
            }
            for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
                if (party->assigned[i] == slot) {
                    assigned_index = (int)i;
                    break;
                }
            }
            if (assigned_index >= 0) {
                yt2_combat_damage *dmg;

                for (unsigned int i = 0u;
                     i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
                    combat->damage_slots[i].effect = 0u;
                    combat->damage_slots[i].member = -1;
                    combat->damage_slots[i].status = 0u;
                    combat->damage_slots[i].amount = 0u;
                    combat->damage_slots[i].aux = 0u;
                    combat->damage_slots[i].staged = 0;
                }
                dmg = &combat->damage_slots[assigned_index];
                dmg->effect = 3u;
                dmg->member = assigned_index;
                dmg->amount = 0u;
                dmg->staged = 1;
                combat_apply_damage(combat, present, context);
            }
            (void)combat_transfer_consume(combat, item_id);
            combat_learn_clear(combat);
            combat_dialogue_save_party(combat);
            /* fn_1DC94 shared tail (loc_1DDC4): the side panel
               wipes (fn_06EA4) and the explore gather repaints,
               so the item name painted at entry does not linger. */
            chest_side_panel_clear(combat, 1);
            combat->room->f505e &= (uint16_t)~0x100u;
            combat->chest_side_panel_lines = 0u;
            combat->chest_compass_fresh = 1u;
            return yt2_combat_repaint(combat, present, context);
        }
        if (combat->picker_spell_id != 0u) {
            /* Spell-item target pick: cast without cost, consume. */
            unsigned int spell_id = combat->picker_spell_id;
            unsigned int item_id = combat->picker_spell_item_id;
            unsigned int caster_assigned = combat->picker_spell_caster;
            int target_index = -1;
            yt2_cast_spell record;
            unsigned int caster_slot;

            combat->picker_spell_id = 0u;
            combat->picker_spell_item_id = 0u;
            combat->dialogue_picker_open = 0;
            combat->dialogue_picker_itemuse = 0;
            for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
                if (party->assigned[i] == slot) {
                    target_index = (int)i;
                    break;
                }
            }
            if (target_index < 0 || caster_assigned == 0u ||
                caster_assigned > YT2_PARTY_ASSIGNED_MAX ||
                yt2_dialogue_spell_record(combat->world->bytes,
                                          combat->world->size, spell_id,
                                          &record) != YT2_STATUS_OK) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            caster_slot = party->assigned[caster_assigned - 1u];
            if (caster_slot == 0u || caster_slot > YT2_ROSTER_SLOTS) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            (void)combat_cast_execute_record(
                combat, &record, spell_id, caster_assigned,
                &party->roster[caster_slot - 1u], target_index, present,
                context, 0);
            (void)combat_transfer_consume(combat, item_id);
            for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
                combat->quick_access[i].id = party->pool[i].id;
                combat->quick_access[i].count = party->pool[i].count;
            }
            combat_dialogue_save_party(combat);
            return YT2_STATUS_OK;
        }
        applied = id >= 0x36u && id <= 0x46u
                      ? yt2_dialogue_scroll_apply(target, row)
                      : yt2_dialogue_potion_apply(target, id);
        if (!applied) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        (void)combat_transfer_consume(combat, id);
        for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
            combat->quick_access[i].id = party->pool[i].id;
            combat->quick_access[i].count = party->pool[i].count;
        }
        combat->dialogue_picker_open = 0;
        combat->dialogue_picker_itemuse = 0;
        combat_dialogue_save_party(combat);
        yt2_room_paint_portraits(party, combat->pictures, combat->surface);
        pack_paint_member(combat, combat->dialogue_picker_pack_member);
        if (present != NULL) {
            present(context);
        }
        return YT2_STATUS_OK;
    }
    if ((party->roster[slot - 1u].status & 0x1C40u) != 0u) {
        combat_sfx(combat, 3u);
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_picker_translate) {
        unsigned int npc = combat->dialogue_pending_npc;

        party->active[3] = (uint16_t)slot;
        combat->dialogue_picker_open = 0;
        combat->dialogue_picker_translate = 0;
        combat->dialogue_pending_npc = 0u;
        if (combat->world != NULL &&
            yt2_dialogue_open(combat->world->bytes, combat->world->size,
                              party, npc, &combat->dialogue) ==
                YT2_STATUS_OK) {
            combat_flush_staged(combat);
            yt2_dialogue_seed_bags(party, combat->items,
                                   combat->paperdoll.store_base,
                                   combat->paperdoll.store_size,
                                   &combat->dialogue);
            combat->dialogue.translator_slot = slot;
            combat->dialogue_open = 1;
            combat->room->f5060 |= 0x80u;
            combat->chest_side_panel_lines = 0u;
        }
        combat_dialogue_save_party(combat);
        return yt2_combat_repaint(combat, present, context);
    }
    party->active[0] = (uint16_t)slot;
    combat->dialogue_picker_open = 0;
    if (combat_dialogue_post_arms(combat, present, context)) {
        return YT2_STATUS_OK;
    }
    return yt2_combat_repaint(combat, present, context);
}

/* Buy redispatch (fn_0B00F exit: record 1 through loc_07C5C). */
static int combat_dialogue_buy_redispatch(yt2_combat *combat,
                                          yt2_room_present_fn present,
                                          void *context)
{
    yt2_dialogue *dialogue = &combat->dialogue;

    combat->dialogue_buy_open = 0;
    combat->dialogue_buy_error = 0;
    combat->dialogue_buy_len = 0u;
    combat->dialogue_buy_text[0] = '\0';
    if (combat_dialogue_pay_gate(combat, 1u)) {
        return yt2_combat_repaint(combat, present, context);
    }
    if (combat->world == NULL || combat->room->party == NULL ||
        yt2_dialogue_dispatch_record(combat->world->bytes,
                                     combat->world->size,
                                     combat->room->party, dialogue, 1u,
                                     (combat->room->f5060 & 0x40u) != 0u,
                                     combat_dialogue_speaker(combat)) !=
            YT2_STATUS_OK) {
        dialogue->state = YT2_DIALOGUE_MENU;
        return yt2_combat_repaint(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_RIDDLE) {
        combat_dialogue_riddle_arm(combat);
        return yt2_combat_repaint(combat, present, context);
    }
    combat_dialogue_after_present(combat);
    combat_dialogue_save_party(combat);
    if (combat_dialogue_post_arms(combat, present, context)) {
        return YT2_STATUS_OK;
    }
    {
        int healed = dialogue->price_healed;
        int status;

        dialogue->price_healed = 0;
        status = yt2_combat_repaint(combat, present, context);
        if (healed && status == YT2_STATUS_OK && present != NULL) {
            /* fn_171AE portrait refresh after the cure legs. */
            yt2_room_paint_portraits(combat->room->party, combat->pictures,
                                     combat->surface);
            present(context);
        }
        if (dialogue->transport_bought && status == YT2_STATUS_OK) {
            /* fn_1620A transports page after a transport purchase. */
            dialogue->transport_bought = 0;
            return combat_member_page(combat, 1u, 3u, present, context, 1);
        }
        if (dialogue->member_page_pending && status == YT2_STATUS_OK) {
            dialogue->member_page_pending = 0;
            /* fn_1620A returns at once with no transport bits set:
               the detail page's side panel stays blank pre-buy. */
            if (combat_dialogue_speaker(combat) != NULL &&
                combat_dialogue_speaker(combat)->icon_sel != 0u) {
                return combat_member_page(combat, 1u, 3u, present,
                                           context, 1);
            }
        }
        return status;
    }
}

/* Buy quantity editor (fn_0B00F + fn_09CAC/fn_0D29A): digits and
   printables append (conversion skips non-digits), backspace pops,
   ENTER confirms, ESC cancels; both exits redispatch record 1. */
static int combat_dialogue_buy_key(yt2_combat *combat, unsigned int ascii,
                                   yt2_room_present_fn present,
                                   void *context)
{
    if (combat->dialogue_buy_error) {
        combat->dialogue_buy_error = 0;
        combat->dialogue_buy_len = 0u;
        combat->dialogue_buy_text[0] = '\0';
        return yt2_combat_repaint(combat, present, context);
    }
    if (ascii == 0x1Bu) {
        return combat_dialogue_buy_redispatch(combat, present, context);
    }
    if (ascii == 0x0Du) {
        uint8_t qty[4];

        if (!yt2_dialogue_buy_convert(combat->dialogue_buy_text,
                                      combat->dialogue_buy_len, qty) ||
            (qty[0] | qty[1] | qty[2] | qty[3]) == 0 ||
            combat->room->party == NULL ||
            !yt2_dialogue_buy_purchase(combat->room->party,
                                       combat->dialogue_buy_type, qty)) {
            if (combat->room->party != NULL &&
                yt2_dialogue_buy_convert(combat->dialogue_buy_text,
                                         combat->dialogue_buy_len, qty) &&
                (qty[0] | qty[1] | qty[2] | qty[3]) != 0) {
                combat->dialogue_buy_error = 1;
                return yt2_combat_repaint(combat, present, context);
            }
            return combat_dialogue_buy_redispatch(combat, present, context);
        }
        combat_sfx(combat, 7u);
        return combat_dialogue_buy_redispatch(combat, present, context);
    }
    if (ascii == 0x08u) {
        if (combat->dialogue_buy_len == 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        combat->dialogue_buy_len--;
        combat->dialogue_buy_text[combat->dialogue_buy_len] = '\0';
        return yt2_combat_repaint(combat, present, context);
    }
    if (ascii >= 0x20u && ascii <= 0x7Fu) {
        if (combat->dialogue_buy_len >= 11u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        combat->dialogue_buy_text[combat->dialogue_buy_len++] =
            (char)ascii;
        combat->dialogue_buy_text[combat->dialogue_buy_len] = '\0';
        return yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

/* Riddle arm (fn_0A6BC entry): clear the quest-live bit, reset input. */
static void combat_dialogue_riddle_arm(yt2_combat *combat)
{
    if (!combat->dialogue_riddle_open) {
        combat->dialogue_riddle_open = 1;
        combat->dialogue_riddle_wait = 0;
        combat->dialogue_buy_len = 0u;
        combat->dialogue_buy_text[0] = '\0';
        combat->room->f5060 &= (uint16_t)~0x40u;
    }
}

/* Riddle exit (fn_0A6BC ret into loc_07CEB): re-apply the record,
   rebuild the menu, back to the keyword loop (no tail). */
static int combat_dialogue_riddle_done(yt2_combat *combat, int right,
                                       yt2_room_present_fn present,
                                       void *context)
{
    yt2_dialogue *dialogue = &combat->dialogue;
    yt2_dialogue_keyword keyword;

    combat->dialogue_riddle_open = 0;
    combat->dialogue_riddle_wait = 0;
    combat->dialogue_buy_len = 0u;
    combat->dialogue_buy_text[0] = '\0';
    if (right) {
        combat->room->f5060 |= 0x40u;
    }
    if (combat->world != NULL && combat->room->party != NULL &&
        yt2_dialogue_keyword_at(combat->world->bytes, combat->world->size,
                                dialogue, dialogue->current,
                                &keyword) == YT2_STATUS_OK) {
        yt2_dialogue_apply(combat->room->party, dialogue, &keyword,
                           (combat->room->f5060 & 0x40u) != 0u);
        yt2_dialogue_build_menu(combat->world->bytes, combat->world->size,
                                combat->room->party, dialogue);
    }
    /* loc_07CEB: fn_0B971 frame-only paint after the riddle, so
       the menu frame shows keywords over blank text. */
    dialogue->suppress_text = 1;
    dialogue->state = YT2_DIALOGUE_MENU;
    combat_dialogue_save_party(combat);
    return yt2_combat_repaint(combat, present, context);
}

/* Any-key/click after a verdict (fn_0A6BC WaitKey). */
static int combat_dialogue_riddle_wait_key(yt2_combat *combat,
                                           yt2_room_present_fn present,
                                           void *context)
{
    if (combat->dialogue_riddle_wait == 2) {
        return combat_dialogue_riddle_done(combat, 1, present, context);
    }
    combat->dialogue_riddle_wait = 0;
    combat->dialogue_buy_len = 0u;
    combat->dialogue_buy_text[0] = '\0';
    return yt2_combat_repaint(combat, present, context);
}

/* Riddle editor keys (fn_0D29A at (22,109), max 34 chars). */
static int combat_dialogue_riddle_key(yt2_combat *combat,
                                      unsigned int ascii,
                                      yt2_room_present_fn present,
                                      void *context)
{
    yt2_dialogue *dialogue = &combat->dialogue;

    combat_dialogue_riddle_arm(combat);
    if (dialogue->state != YT2_DIALOGUE_RIDDLE) {
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_riddle_wait != 0) {
        return combat_dialogue_riddle_wait_key(combat, present, context);
    }
    if (ascii == 0x1Bu) {
        return combat_dialogue_riddle_done(combat, 0, present, context);
    }
    if (ascii == 0x0Du) {
        yt2_dialogue_keyword keyword;
        const char *answer;
        unsigned int length = combat->dialogue_buy_len;
        int match = 0;

        if (combat->world != NULL && combat->room->party != NULL &&
            yt2_dialogue_keyword_at(combat->world->bytes,
                                    combat->world->size, dialogue,
                                    dialogue->current,
                                    &keyword) == YT2_STATUS_OK &&
            (answer = yt2_dialogue_riddle_answer(keyword.type)) != NULL &&
            strlen(answer) == length) {
            match = 1;
            for (unsigned int i = 0u; i < length; i++) {
                char c = combat->dialogue_buy_text[i];

                if (c >= 'a' && c <= 'z') {
                    c = (char)(c - 'a' + 'A');
                }
                if (c != answer[i]) {
                    match = 0;
                    break;
                }
            }
        }
        combat->dialogue_riddle_wait = match ? 2 : 1;
        return yt2_combat_repaint(combat, present, context);
    }
    if (ascii == 0x08u) {
        if (combat->dialogue_buy_len == 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        combat->dialogue_buy_len--;
        combat->dialogue_buy_text[combat->dialogue_buy_len] = '\0';
        return yt2_combat_repaint(combat, present, context);
    }
    if (ascii >= 0x20u && ascii <= 0x7Fu &&
        combat->dialogue_buy_len < 34u &&
        combat->dialogue_buy_len < sizeof(combat->dialogue_buy_text) - 1u) {
        combat->dialogue_buy_text[combat->dialogue_buy_len++] = (char)ascii;
        combat->dialogue_buy_text[combat->dialogue_buy_len] = '\0';
        return yt2_combat_repaint(combat, present, context);
    }
    if (ascii >= 0x20u && ascii <= 0x7Fu) {
        combat_sfx(combat, 3u);
    }
    return YT2_STATUS_OK;
}

/* Bonus click boxes (B1 table at 6528h): 1 title, 2 pool, 3 close,
   4..9 attributes, 10..17 skills 0..7, 18..22 skills 8..12. */
static const combat_box dialogue_bonus_boxes[] = {
    {144, 215, 93, 99, 1},   {171, 188, 103, 109, 2}, {164, 197, 112, 121, 3},
    {18, 60, 35, 43, 4},     {18, 60, 45, 53, 5},     {18, 60, 55, 63, 6},
    {18, 60, 65, 73, 7},     {18, 60, 75, 83, 8},     {18, 60, 85, 93, 9},
    {63, 133, 43, 49, 10},   {63, 133, 53, 59, 11},   {63, 133, 63, 69, 12},
    {63, 133, 73, 79, 13},   {63, 133, 83, 89, 14},   {63, 133, 93, 99, 15},
    {63, 133, 103, 109, 16}, {63, 133, 113, 119, 17}, {138, 220, 43, 49, 18},
    {138, 220, 53, 59, 19},  {138, 220, 63, 69, 20},  {138, 220, 73, 79, 21},
    {138, 220, 83, 89, 22},
};

/* Bonus close (pool spent): fall through to the plain train dismiss. */
static int combat_dialogue_bonus_close(yt2_combat *combat,
                                       yt2_room_present_fn present,
                                       void *context);

/* Train receipt dismissed (fn_0C1E9 WaitKey into the plain path,
   then the fn_09484 bonus-spend screen while points remain). */
static int combat_dialogue_train_dismiss(yt2_combat *combat,
                                         yt2_room_present_fn present,
                                         void *context, int side_rows)
{
    yt2_dialogue *dialogue = &combat->dialogue;
    yt2_dialogue_keyword keyword;

    if (!dialogue->bonus_started) {
        /* WaitKey into the fn_09484 bonus-spend screen. */
        dialogue->bonus_started = 1;
        combat->dialogue_bonus_open = 1;
        return yt2_combat_repaint(combat, present, context);
    }
    dialogue->train_receipt_visible = 0;
    dialogue->train_cap_visible = 0;
    dialogue->train_spells_visible = 0;
    dialogue->train_congrats_visible = 0;
    /* loc_0C21E (train): the bonus screen's side rows survive the
       dismiss (no fn_06EA4 wipe until the next dispatch); the
       training block painted at purchase is overwritten by them.
       The skill arm's close rebuilds the menu instead (loc_0BF9C
       via fn_0B7A4), leaving the side panel blank. */
    dialogue->train_info_visible = 0;
    dialogue->side_stats_visible = side_rows;
    if (combat->world != NULL && combat->room->party != NULL &&
        yt2_dialogue_keyword_at(combat->world->bytes, combat->world->size,
                                dialogue, dialogue->current,
                                &keyword) == YT2_STATUS_OK) {
        yt2_dialogue_apply(combat->room->party, dialogue, &keyword,
                           (combat->room->f5060 & 0x40u) != 0u);
        yt2_dialogue_build_menu(combat->world->bytes, combat->world->size,
                                combat->room->party, dialogue);
        dialogue->state = (keyword.flags & 0x01u) != 0u
                              ? YT2_DIALOGUE_WAIT_CLOSE
                              : YT2_DIALOGUE_MENU;
    } else {
        dialogue->state = YT2_DIALOGUE_MENU;
    }
    combat_dialogue_save_party(combat);
    return yt2_combat_repaint(combat, present, context);
}

static int combat_dialogue_bonus_close(yt2_combat *combat,
                                       yt2_room_present_fn present,
                                       void *context)
{
    combat->dialogue_bonus_open = 0;
    /* sub_0CD36 copy-back (+ fn_17F4E skill set when pending). */
    {
        int skill = combat->dialogue.bonus_skill_pending;

        yt2_dialogue_bonus_copy_back(&combat->dialogue,
                                     combat_dialogue_speaker(combat));
        return combat_dialogue_train_dismiss(combat, present, context,
                                             !skill);
    }
}

/* Bonus spend/refund click (fn_09484 loc_09598). */
static int combat_dialogue_bonus_click(yt2_combat *combat, int id, int right,
                                       yt2_room_present_fn present,
                                       void *context)
{
    yt2_character *speaker = combat_dialogue_speaker(combat);
    yt2_dialogue *dialogue = &combat->dialogue;

    if (speaker == NULL) {
        return YT2_STATUS_OK;
    }
    if (right) {
        if (!yt2_dialogue_bonus_spend(dialogue, speaker, id, -1)) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
    } else {
        if (dialogue->bonus_points == 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        if (!yt2_dialogue_bonus_spend(dialogue, speaker, id, 1)) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
    }
    yt2_party_rederive(speaker);
    combat_recompute(combat, speaker);
    yt2_room_update_skill_flags(combat->room->party);
    combat_dialogue_save_party(combat);
    return yt2_combat_repaint(combat, present, context);
}

/* Challenge result dismissed (fn_0BCB3 WaitKey into loc_0BCE8). */
static int combat_dialogue_challenge_dismiss(yt2_combat *combat,
                                             yt2_room_present_fn present,
                                             void *context)
{
    yt2_dialogue *dialogue = &combat->dialogue;

    if (combat->world != NULL && combat->room->party != NULL) {
        yt2_dialogue_challenge_dismiss(combat->world->bytes,
                                       combat->world->size,
                                       combat->room->party, dialogue,
                                       combat_dialogue_speaker(combat),
                                       (combat->room->f5060 & 0x40u) != 0u);
    } else {
        dialogue->state = YT2_DIALOGUE_MENU;
    }
    combat_dialogue_save_party(combat);
    return yt2_combat_repaint(combat, present, context);
}

/* loc_07EF3: F-key/portrait member over the dialogue — refresh the
   eligibility arm for that member, restore the saved record paint,
   and refresh the portrait strip with its border. */
static int combat_dialogue_member_key(yt2_combat *combat, unsigned int member,
                                      yt2_room_present_fn present,
                                      void *context)
{
    yt2_party *party;
    unsigned int slot;
    int status;

    if (combat->room == NULL || combat->room->party == NULL ||
        combat->world == NULL || member == 0u || member > 4u) {
        return YT2_STATUS_OK;
    }
    party = combat->room->party;
    slot = party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    yt2_dialogue_refresh_eligibility(&combat->dialogue,
                                     &party->roster[slot - 1u]);
    yt2_dialogue_restore_saved(combat->world->bytes, combat->world->size,
                               party, &combat->dialogue);
    status = yt2_combat_repaint(combat, present, context);
    if (status == YT2_STATUS_OK && present != NULL) {
        yt2_room_paint_portraits(party, combat->pictures, combat->surface);
        combat_paint_highlight_at(combat, member - 1u);
        present(context);
    }
    if (combat->save != NULL && combat->save->bytes != NULL) {
        yt2_party_write(combat->save->bytes + YT2_SAVE_PARTY_OFFSET,
                        YT2_SAVE_PARTY_SIZE, party);
    }
    return status;
}


/* Cast click boxes (B1 table at 67B2h): spell rows 1..13, close 14,
   page prev/next 15/16. */
static const combat_box cast_boxes[] = {
    {20, 220, 37, 42, 1},  {20, 220, 43, 48, 2},  {20, 220, 49, 54, 3},
    {20, 220, 55, 60, 4},  {20, 220, 61, 66, 5},  {20, 220, 67, 72, 6},
    {20, 220, 73, 78, 7},  {20, 220, 79, 84, 8},  {20, 220, 85, 90, 9},
    {20, 220, 91, 96, 10}, {20, 220, 97, 102, 11}, {20, 220, 103, 108, 12},
    {20, 220, 109, 114, 13}, {57, 89, 117, 125, 14},
    {163, 170, 118, 125, 15}, {174, 181, 118, 125, 16},
};

/* Dialog 34 confirm boxes (5D64h ids 5..7). */
static const combat_box cast_confirm_boxes[] = {
    {240, 311, 120, 125, 5},
    {240, 311, 126, 131, 6},
    {240, 311, 132, 137, 7},
};

static uint32_t combat_cast_bcd_value(const uint8_t bcd[4])
{
    uint32_t value = 0u;

    for (unsigned int i = 0u; i < 4u; i++) {
        value = value * 100u + (uint32_t)(bcd[i] >> 4) * 10u +
                (uint32_t)(bcd[i] & 15u);
    }
    return value;
}

static void combat_cast_bcd_set(uint8_t bcd[4], uint32_t value)
{
    value %= 100000000u;
    for (int i = 3; i >= 0; i--) {
        unsigned int pair = value % 100u;

        bcd[i] = (uint8_t)(((pair / 10u) << 4) | (pair % 10u));
        value /= 100u;
    }
}

/* Rebuild the cast list for cast_caster and restore selection/page
   from the member's last spell (sub_0E30F).  Returns count>0. */
static int combat_cast_build_list(yt2_combat *combat)
{
    yt2_party *party = combat->room->party;
    yt2_character *caster;
    int formal = (combat->room->f5064 & 0x1000u) != 0u;

    if (combat->cast_caster == 0u || combat->cast_caster > 4u ||
        party->assigned[combat->cast_caster - 1u] == 0u) {
        return 0;
    }
    caster = &party->roster[party->assigned[combat->cast_caster - 1u] - 1u];
    combat->cast_count = yt2_dialogue_spell_list(
        combat->world->bytes, combat->world->size, party, caster, formal,
        combat->cast_list, YT2_CAST_MAX_SPELLS);
    combat->cast_selected = 0u;
    combat->cast_page = 1u;
    for (unsigned int i = 0u; i < combat->cast_count; i++) {
        if (combat->cast_list[i].id == caster->last_spell) {
            combat->cast_selected = i;
            combat->cast_page = i / 13u + 1u;
            break;
        }
    }
    return combat->cast_count > 0u;
}

/* fn_0DE48 open: formal uses the queue member, explore picks the
   saved/first MP-capable caster (sub_0E5DB/sub_0E5AF). */
static int combat_cast_open(yt2_combat *combat, yt2_room_present_fn present,
                            void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int caster = 0u;

    if (combat->cast_open) {
        return YT2_STATUS_OK;
    }
    if ((room->f5064 & 0x1000u) != 0u) {
        unsigned int slot = party->assigned[combat->current];

        if (slot == 0u ||
            party->roster[slot - 1u].maximum.combat.magic_points == 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        caster = combat->current + 1u;
    } else {
        unsigned int last = combat->cast_last_caster;

        if (last != 0u && last <= YT2_ROSTER_SLOTS) {
            for (unsigned int i = 0u; i < 4u; i++) {
                if (party->assigned[i] == last &&
                    party->roster[last - 1u].maximum.combat.magic_points !=
                        0u) {
                    caster = i + 1u;
                    break;
                }
            }
        }
        if (caster == 0u) {
            /* sub_0E5AF stops at the first empty assigned slot. */
            for (unsigned int i = 0u; i < 4u; i++) {
                unsigned int slot = party->assigned[i];

                if (slot == 0u) {
                    break;
                }
                if (slot <= YT2_ROSTER_SLOTS &&
                    party->roster[slot - 1u].maximum.combat.magic_points !=
                        0u) {
                    caster = i + 1u;
                    break;
                }
            }
        }
        if (caster == 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
    }
    combat->cast_caster = caster;
    if (!combat_cast_build_list(combat)) {
        combat_sfx(combat, 3u);
        return YT2_STATUS_OK;
    }
    combat->cast_open = 1;
    combat->cast_target_open = 0;
    combat->cast_confirm_open = 0;
    combat_sfx(combat, 1u);
    return yt2_combat_repaint(combat, present, context);
}

/* Cast close (loc_0E07D): SFX 1, back to the caller loop. */
static int combat_cast_close(yt2_combat *combat, yt2_room_present_fn present,
                             void *context)
{
    combat_sfx(combat, 1u);
    /* sub_0E63E exit repaint: sun icon pic 5 at (258,67) under
       the panel/stale repaint that follows (loc_0E07D). */
    {
        const yt2_picture_group *group =
            yt2_pictures_group(combat->pictures, 8u);
        const uint8_t *icon =
            yt2_picture_data(combat->pictures, 8u, 5u);

        if (group != NULL && icon != NULL) {
            yt2_surface_blit_transparent(combat->surface, 258, 67, icon,
                                         group->width, group->height,
                                         0xFFu);
        }
    }
    combat->cast_open = 0;
    combat->cast_target_open = 0;
    combat->cast_confirm_open = 0;
    return yt2_combat_repaint(combat, present, context);
}

/* Caster switch (loc_0E0B7, explore F-keys/portraits). */
static int combat_cast_switch(yt2_combat *combat, unsigned int member,
                              yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int slot;

    if (member == 0u || member > 4u) {
        return YT2_STATUS_OK;
    }
    slot = party->assigned[member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS ||
        party->roster[slot - 1u].maximum.combat.magic_points == 0u) {
        combat_sfx(combat, 3u);
        return YT2_STATUS_OK;
    }
    combat->cast_caster = member;
    if (!combat_cast_build_list(combat)) {
        combat_sfx(combat, 3u);
        return YT2_STATUS_OK;
    }
    return yt2_combat_repaint(combat, present, context);
}

static void combat_cast_stage_slot(yt2_combat *combat, unsigned int index,
                                   const yt2_cast_spell *record,
                                   int target, int aux)
{
    yt2_combat_damage *slot = &combat->damage_slots[index];
    yt2_party *party = combat->room->party;
    unsigned int roster = party->assigned[target];
    yt2_character *member = &party->roster[roster - 1u];

    slot->effect = record->fx;
    slot->member = target;
    slot->status = record->status;
    slot->amount = record->amount;
    slot->aux = aux ? record->aux : 0u;
    /* sub_1DB81: dead targets under word20&0x40 spells fizzle. */
    if ((record->word20 & 0x40u) != 0u &&
        (member->status & 0x40u) != 0u) {
        slot->status = 0u;
        slot->amount = 0u;
        slot->aux = 0u;
    }
    slot->staged = 1;
}

/* Facing neighbor cell (loc_1CCAE/loc_1CD93 direction tables). */
static void combat_facing_neighbor(const yt2_party *party, int *x, int *y)
{
    *x = party->x;
    *y = party->y;
    if ((party->facing & 0x8000u) != 0u) {
        *y -= 1;
    } else if ((party->facing & 0x4000u) != 0u) {
        *y += 1;
    } else if ((party->facing & 0x2000u) != 0u) {
        *x -= 1;
    } else {
        *x += 1;
    }
}

/*
 * Facing-door target for the unlock spells: the party cell first
 * when `party_first` (B1 fn_11A11's object-at-party leg, here the
 * door check at the party cell), else the facing neighbor.  On a
 * code match, fills words[] and the cell coordinates.
 */
static int combat_door_find(yt2_combat *combat, const unsigned int *codes,
                            unsigned int count, int party_first,
                            unsigned int *code_out, uint16_t words[13],
                            unsigned int *lx, unsigned int *ly)
{
    yt2_party *party = combat->room->party;
    int nx;
    int ny;
    unsigned int cells[2][2];

    combat_facing_neighbor(party, &nx, &ny);
    cells[0][0] = party_first ? party->x : 0u;
    cells[0][1] = party_first ? party->y : 0u;
    cells[1][0] = nx >= 0 ? (unsigned int)nx : 0u;
    cells[1][1] = ny >= 0 ? (unsigned int)ny : 0u;
    for (unsigned int c = 0u; c < 2u; c++) {
        unsigned int code;
        unsigned int i;

        if (c == 0u && !party_first) {
            continue;
        }
        if (c == 1u && (nx < 0 || ny < 0)) {
            continue;
        }
        code = yt2_room_door_check(combat->room, cells[c][0], cells[c][1],
                                   NULL);
        for (i = 0u; i < count; i++) {
            if (code == codes[i] &&
                yt2_room_door_record(combat->room, cells[c][0], cells[c][1],
                                     words, NULL, NULL)) {
                *code_out = code;
                *lx = cells[c][0];
                *ly = cells[c][1];
                return 1;
            }
        }
    }
    return 0;
}

/*
 * Camp staging visuals (fn_187B0 campfire paint + fn_FadeOut at
 * loc_0E863): the group-8 campfire pic at (277,67) with SFX 1.
 * Fades run through the presenter palette (room fade_level).
 */
static void combat_campfire_paint(yt2_combat *combat,
                                  yt2_room_present_fn present,
                                  void *context)
{
    const yt2_picture_group *group =
        yt2_pictures_group(combat->pictures, 8u);
    const uint8_t *pic =
        group != NULL ? yt2_picture_data(combat->pictures, 8u, 8u) : NULL;

    /* fn_06F86 (loc_0E816, after the fn_187B0 backdrop restore whose
       text-rect columns fn_06F86 overwrites anyway): the side panel
       and the compass strip clear to color 4 before the campfire
       blit, so the first faded present shows them blank. */
    chest_fill(combat, 240, 96, 72, 60);
    chest_fill(combat, 241, 87, 72, 6);
    if (pic != NULL) {
        (void)yt2_surface_blit_transparent(combat->surface, 277, 67, pic,
                                           group->width, group->height,
                                           0xFFu);
    }
    combat_sfx(combat, 1u);
    if (present != NULL) {
        present(context);
        combat_delay(combat, 2u);
    }
}

/* DAC fade (fn_FadeOut mode 0 / fn_FadeIn mode 1): exact 63
   passes stepping the room fade level through the presenter
   palette, presents back-to-back like B1's DAC writes (no
   per-pass delay; fn_PaletteFade has none).  Surface pixels
   never change. */
static void combat_camp_fade(yt2_combat *combat, int fade_in,
                             yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;

    if (present == NULL) {
        room->fade_level = 63;
        return;
    }
    if (!fade_in) {
        for (int level = 62; level >= 0; level--) {
            room->fade_level = level;
            present(context);
        }
        room->fade_level = 0;
    } else {
        for (int level = 1; level <= 63; level++) {
            room->fade_level = level;
            present(context);
        }
        room->fade_level = 63;
    }
}

/*
 * Rest receipts (loc_0E8FE / loc_0E9EA tails): the hour/eaten
 * numbers overpaint the first character in 0x0F over the 0x8A
 * words; the interrupted lines sit at rows 108/114 in 0x0F.
 */
static void combat_rest_receipt(yt2_combat *combat, unsigned int hours,
                                unsigned int eaten, int interrupted)
{
    char line0[24];
    char line1[24];

    snprintf(line0, sizeof(line0), "%u HOURS PASS", hours);
    if (interrupted) {
        combat->chest_side_panel_lines = 0u;
        chest_side_panel_line(combat, 0u, line0,
                              CHEST_SIDE_PANEL_COLOR, 96);
        combat->chest_side_panel_num_color[0] = 0x0Fu;
        chest_side_panel_line(combat, 1u, "YOUR REST IS", 0x0Fu, 108);
        chest_side_panel_line(combat, 2u, "INTERRUPTED", 0x0Fu, 114);
        combat->chest_side_panel_lines = 3u;
        return;
    }
    snprintf(line1, sizeof(line1), "%u FOOD EATEN", eaten);
    chest_set_side_panel(combat, line0, CHEST_SIDE_PANEL_COLOR, line1,
                         CHEST_SIDE_PANEL_COLOR, NULL, 0u);
    combat->chest_side_panel_num_color[0] = 0x0Fu;
    combat->chest_side_panel_num_color[1] = 0x0Fu;
}

/*
 * Rest finish shared by the general camp and SAFE HAVEN tails
 * (loc_0E8FE / loc_0E994): save the party, repaint at black (the
 * fade level is still 0), then overpaint the hour/eaten digits in
 * 0x0F opaque over the template X cells and present at black
 * before the fade-in.  Interrupted rests paint the YOUR REST IS /
 * INTERRUPTED lines at y 108/114 and leave row 102 blank.
 */
static void combat_rest_finish(yt2_combat *combat,
                               yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    char digit[2];

    combat_dialogue_save_party(combat);
    /* The camp tail gathers then calls fn_11836 (compass) explicitly
       (loc_0EA13); paint the label on this gather and consume the
       embark latch so a later menu-continue gather does not. */
    combat->chest_compass_fresh = 1u;
    (void)yt2_combat_repaint(combat, present, context);
    combat->chest_compass_fresh = 0u;
    combat->compass_latch = 0u;
    digit[1] = '\0';
    digit[0] = combat->chest_side_panel[0][0];
    yt2_text_draw_opaque(combat->surface, 240, 96, digit, 0x0Fu, 0x04u);
    if ((room->f5064 & 0x1000u) == 0u) {
        digit[0] = combat->chest_side_panel[1][0];
        yt2_text_draw_opaque(combat->surface, 240, 102, digit, 0x0Fu,
                             0x04u);
    } else {
        chest_fill(combat, 240, 102, 72, 18);
        yt2_text_draw_opaque(combat->surface, 240, 108,
                             combat->chest_side_panel[1], 0x0Fu, 0x04u);
        yt2_text_draw_opaque(combat->surface, 240, 114,
                             combat->chest_side_panel[2], 0x0Fu, 0x04u);
    }
    if (present != NULL) {
        present(context);
    }
}

/*
 * General camp (fn_0E7B2 without the 505E 2 safe bit): eligibility,
 * campfire paint + fade, then up to 8 hourly monster turns;
 * formal contact interrupts (loc_0E8FE receipt, no heal),
 * otherwise the food heal runs.
 */
static int combat_camp_rest(yt2_combat *combat,
                            yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    yt2_party *party = room->party;
    unsigned int hours = 0u;

    if (combat->cast_cursor_armed) {
        return YT2_STATUS_OK; /* fn_0E7B2 head: cursor armed, no-op */
    }
    if (!yt2_room_camp_allowed(room)) {
        chest_set_side_panel(combat, "YOU CAN NOT",
                             CHEST_SIDE_PANEL_COLOR, "REST HERE",
                             CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        combat_sfx(combat, 3u);
        return yt2_combat_repaint(combat, present, context);
    }
    /* fn_0E7B2 entry: timer flush (fn_0FE63) before the hours pass. */
    yt2_room_timer_flush(combat->room);
    combat_campfire_paint(combat, present, context);
    combat_camp_fade(combat, 0, present, context);
    for (unsigned int i = 0u; i < 8u; i++) {
        yt2_room_monster_turn(room);
        if ((room->f5064 & 0x1000u) != 0u) {
            break;
        }
        yt2_dialogue_camp_advance(party, 0x3Cu);
        combat->room->shade_scene = party->scene;
        yt2_room_sky_select(combat->room);
        yt2_room_sector_music(combat->room);
        hours++;
    }
    if ((room->f5064 & 0x1000u) != 0u) {
        combat_rest_receipt(combat, hours + 1u, 0u, 1);
    } else {
        combat_flush_staged(combat);
        unsigned int eaten = yt2_dialogue_camp_rest_ex(
            party, combat->items, combat->paperdoll.store_base,
            combat->paperdoll.store_size);
        /* fn_0E7B2 tail (swreg.asm:20202): fn_0ABEC recomputes the
           skill means/flags after the heal (the interrupt branch
           at loc_0E8FE never reaches it).  Verified against
           executable B1 save bytes. */
        yt2_room_update_skill_flags(party);

        combat_rest_receipt(combat, hours, eaten, 0);
    }
    combat_rest_finish(combat, present, context);
    combat_camp_fade(combat, 1, present, context);
    if ((room->f5064 & 0x1000u) != 0u && !combat->death_pending) {
        /* Rest tail (swreg.asm:20149): formal loop takes over. */
        yt2_combat_formal_entry(combat, present, context);
        (void)yt2_combat_repaint(combat, present, context);
    }
    return YT2_STATUS_OK;
}

static int combat_spell_hit(yt2_combat *combat, const yt2_character *caster,
                            const yt2_cast_spell *record,
                            yt2_room_object *monster);

/*
 * Bolt flight staging (fn_1C10F): one 53x105 pic slice on a
 * transparent 210x105 canvas at the target member's x slot
 * (0/0x36/0x69/0x9D), pic id = spell aux word raw (5062 bit 8).
 * The spell shade table (record +0x36, sub_1AA4A) remaps pixels
 * when given.  Caller frees (NULL = skip draws).
 */
static uint8_t *combat_bolt_stage(yt2_combat *combat, unsigned int target,
                                  unsigned int picid,
                                  const uint8_t *shade_src)
{
    static const unsigned int xs[4] = {0u, 0x36u, 0x69u, 0x9Du};
    const yt2_picture_group *group;
    const uint8_t *pic;
    uint8_t *canvas;
    unsigned int x;
    uint16_t shade_map[16];
    int shaded = 0;

    group = yt2_pictures_group(combat->pictures, 1u);
    if (group == NULL || group->width < 210u || group->height < 105u ||
        picid == 0u) {
        return NULL;
    }
    pic = yt2_picture_data(combat->pictures, 1u, picid);
    if (pic == NULL) {
        return NULL;
    }
    canvas = (uint8_t *)malloc((size_t)210u * 105u);
    if (canvas == NULL) {
        return NULL;
    }
    memset(canvas, 0xFFu, (size_t)210u * 105u);
    x = target < 4u ? xs[target] : 0u;
    if (shade_src != NULL) {
        yt2_dialogue_shade_map(shade_src, shade_map);
        shaded = shade_map[0] != 0u;
    }
    for (unsigned int row = 0u; row < 105u; row++) {
        uint8_t *dst = canvas + (size_t)row * 210u + x;
        const uint8_t *src = pic + (size_t)row * group->width + x;

        if (!shaded) {
            memcpy(dst, src, 53u);
        } else {
            for (unsigned int col = 0u; col < 53u; col++) {
                dst[col] = src[col] == 0xFFu
                               ? 0xFFu
                               : yt2_dialogue_shade_pixel(src[col],
                                                          shade_map);
            }
        }
    }
    return canvas;
}

/*
 * Bolt flight (loc_1CF64): SFX, stage, bands 0x31 then
 * combat_bands with fn_00F42 checks.  Code 4 hits resolve through
 * the monster solver (loc_1D0E5); flags2 0x800 survivors continue
 * the flight undrawn (505E 0x40); flags2 0x400 bursts as ballot
 * pic strikes with a second sub_1DA62 application (loc_1D217).
 */
static void combat_bolt_flight(yt2_combat *combat,
                               const yt2_character *caster,
                               const yt2_cast_spell *record, int target,
                               yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    uint8_t *canvas;
    uint8_t *bg;
    int suppress = 0;
    int area = (record->flags2 & 0x0400u) != 0u;

    combat_sfx(combat, record->fx);
    canvas = combat_bolt_stage(
        combat, target >= 0 ? (unsigned int)target : 0u, record->aux,
        record->shade);
    bg = combat_viewport_stash(combat);
    if (canvas != NULL && bg != NULL && present != NULL) {
        yt2_room_draw_missiles(room, combat->surface, canvas, 0x31u);
        present(context);
        combat_viewport_restore(combat, bg);
        combat_delay(combat, 2u);
    }
    for (unsigned int band = 0u;
         band < sizeof(combat_bands) / sizeof(combat_bands[0]); band++) {
        yt2_room_object *hit = NULL;
        yt2_room_object *monster;
        unsigned int code;

        if (canvas != NULL && bg != NULL && present != NULL && !suppress) {
            yt2_room_draw_missiles(room, combat->surface, canvas,
                                   combat_bands[band]);
            present(context);
            combat_viewport_restore(combat, bg);
            combat_delay(combat, 2u);
        }
        code = yt2_room_column_hit(room, combat_bands[band], &hit);
        if (code == 0u) {
            if (combat_bands[band] == 0x24u && area) {
                break;
            }
            continue;
        }
        if (present != NULL) {
            present(context);
        }
        if (code == 3u) {
            break;
        }
        if (area) {
            /* loc_1D217/sub_1DAAA burst: three ballot starts by hit
               band, three consecutive pic columns each; every hit
               takes the solver plus the sub_1DA62 second application
               (flags3-resist halving, clamped). */
            static const unsigned int ballots[4][3] = {
                {0x18u, 0x23u, 0x27u},
                {0x23u, 0x27u, 0x2Au},
                {0x27u, 0x2Au, 0x2Du},
                {0x2Au, 0x2Du, 0x30u},
            };
            unsigned int hit_band_col = combat_bands[band];
            unsigned int row = hit_band_col == 0x24u   ? 0u
                               : hit_band_col == 0x28u ? 1u
                               : hit_band_col == 0x2Bu ? 2u
                                                       : 3u;

            for (unsigned int s = 0u; s < 3u; s++) {
                for (unsigned int k = 0u; k < 3u; k++) {
                    yt2_room_object *strike = NULL;

                    if (yt2_room_column_hit(room, ballots[row][s] + k,
                                            &strike) != 4u ||
                        strike == NULL || (int16_t)strike->hp <= 0) {
                        continue;
                    }
                    if (combat_spell_hit(combat, caster, record, strike)) {
                        uint16_t resist_bits = record->flags3 & 0xFE00u &
                                               strike->vuln_resist;
                        uint16_t dmg2 = combat->spell_last_damage;
                        int32_t nhp;

                        for (unsigned int bit = 0u; bit < 16u; bit++) {
                            if ((resist_bits & 0x8000u) != 0u) {
                                dmg2 = (uint16_t)(dmg2 >> 1);
                            }
                            resist_bits =
                                (uint16_t)(resist_bits << 1);
                        }
                        strike->flags |= yt2_dialogue_spell_status_bits(
                            record, strike->vuln_status);
                        nhp = (int32_t)(int16_t)strike->hp - dmg2;
                        strike->hp = nhp < 0 ? 0u : (uint16_t)nhp;
                        strike->flags |= 3u;
                    }
                    if ((int16_t)strike->hp <= 0) {
                        combat_credit(combat, strike);
                        combat_clear_cell(combat, strike);
                    }
                }
            }
            /* Post-ballot pic strikes (loc_1D2B1 tail): word20 SFX,
               group-3 pics w80..+w82 at the hit band with the
               +0x3C shade table, viewport stashed once, each
               strike presented, restored, and delayed 1 tick. */
            {
                uint8_t *bg2 = combat_viewport_stash(combat);
                const yt2_picture_group *group =
                    yt2_pictures_group(combat->pictures, 3u);

                combat_sfx(combat, record->word20);
                if (group != NULL) {
                    for (unsigned int i = 0u; i < record->w82; i++) {
                        const uint8_t *pic = yt2_picture_data(
                            combat->pictures, 3u, record->w80 + i);

                        if (pic != NULL && present != NULL) {
                            yt2_room_draw_burst_pic(
                                room, combat->surface, pic, group->width,
                                group->height, hit_band_col,
                                record->shade_burst);
                            present(context);
                            if (bg2 != NULL) {
                                combat_viewport_restore(combat, bg2);
                            }
                            combat_delay(combat, 1u);
                        }
                    }
                }
                free(bg2);
            }
            break;
        }
        if (code != 4u) {
            break;
        }
        monster = hit;
        if (monster == NULL && combat->target >= 0 && combat->target < 3) {
            monster = &room->near_objects[combat->target];
            if (monster->id == 0u) {
                monster = NULL;
            }
        }
        if (monster == NULL) {
            break;
        }
        if (combat_spell_hit(combat, caster, record, monster)) {
            if ((record->flagsA0 & 0x0010u) != 0u) {
                monster->pic2 = monster->mode == 0x0Au ? record->w86
                                                       : record->w88;
                monster->flags |= 0x0010u;
                if ((record->flags1 & 0x0200u) != 0u) {
                    monster->vuln_status |= 0x0010u;
                }
            }
            if ((int16_t)monster->hp <= 0) {
                combat_credit(combat, monster);
                combat_clear_cell(combat, monster);
                break;
            }
            if ((record->flags2 & 0x0800u) != 0u) {
                suppress = 1;
                continue;
            }
        }
        break;
    }
    free(canvas);
    free(bg);
}

/*
 * flags3 visual pre-tails (loc_1D771/49C/687): present-loop
 * dressing ahead of the shared solver tail.  Viewport rect is
 * the flight stash rect (8,8,224x136).
 */
/* loc_1D771: 0x40 darken passes (fn_1C290 subtracts 2 per byte). */
static void combat_spell_darken(yt2_combat *combat,
                                yt2_room_present_fn present, void *context)
{
    yt2_surface *surface = combat->surface;

    if (present == NULL) {
        return;
    }
    for (unsigned int i = 0u; i < 0x40u; i++) {
        for (unsigned int row = 0u; row < 136u; row++) {
            uint8_t *line = surface->pixels +
                            (size_t)(8u + row) * surface->stride + 8u;

            for (unsigned int col = 0u; col < 224u; col++) {
                line[col] = (uint8_t)(line[col] - 2);
            }
        }
        present(context);
        combat_delay(combat, 1u);
    }
}

/* loc_1D49C: quadrant shake (fn_1C2AC x4 per iteration, offsets
   by the aux word); B2 shifts the stashed viewport per call. */
static void combat_spell_shake(yt2_combat *combat, unsigned int steps,
                               unsigned int amount,
                               yt2_room_present_fn present, void *context)
{
    static const int dirs[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    yt2_surface *surface = combat->surface;
    uint8_t *bg;

    if (present == NULL || steps == 0u || amount == 0u) {
        return;
    }
    bg = combat_viewport_stash(combat);
    if (bg == NULL) {
        return;
    }
    for (unsigned int i = 0u; i < steps; i++) {
        for (unsigned int d = 0u; d < 4u; d++) {
            int dx = dirs[d][0] * (int)amount;
            int dy = dirs[d][1] * (int)amount;

            combat_viewport_restore(combat, bg);
            for (unsigned int row = 0u; row < 136u; row++) {
                int src_row = (int)row - dy;

                if (src_row < 0 || src_row >= 136) {
                    continue;
                }
                memcpy(surface->pixels +
                           (size_t)(8u + row) * surface->stride + 8u +
                           (dx > 0 ? (size_t)dx : 0u),
                       bg + (size_t)src_row * 224u +
                           (dx < 0 ? (size_t)(-dx) : 0u),
                       224u - (dx >= 0 ? (size_t)dx : (size_t)(-dx)));
            }
            present(context);
            combat_delay(combat, 1u);
        }
    }
    combat_viewport_restore(combat, bg);
    free(bg);
}

/* Rain pic blit with the spell shade table (fn_19E12 sub_1AA4A):
   shaded pixels go through a scratch copy when the map is live. */
static void combat_rain_blit(yt2_combat *combat,
                             const yt2_picture_group *group,
                             unsigned int picid, const uint16_t *shade_map,
                             int shaded, int x)
{
    const uint8_t *pic = yt2_picture_data(combat->pictures, 1u, picid);
    uint8_t *copy = NULL;
    size_t size;

    if (pic == NULL) {
        return;
    }
    if (shaded) {
        size = (size_t)group->width * group->height;
        copy = (uint8_t *)malloc(size);
        if (copy == NULL) {
            return;
        }
        for (size_t i = 0u; i < size; i++) {
            copy[i] = pic[i] == 0xFFu
                          ? 0xFFu
                          : yt2_dialogue_shade_pixel(pic[i], shade_map);
        }
        pic = copy;
    }
    (void)yt2_surface_blit_transparent(combat->surface, x, 8, pic,
                                       group->width, group->height, 0xFFu);
    free(copy);
}

/* loc_1D687: rain pics (fn_19E12 at x 8/0x40/0x78/0xB0, y 8;
   advancing pic ids wrap in [w88, w88+w8a)). */
static void combat_spell_rain(yt2_combat *combat,
                              const yt2_cast_spell *record,
                              yt2_room_present_fn present, void *context)
{
    static const unsigned int xs[4] = {8u, 0x40u, 0x78u, 0xB0u};
    const yt2_picture_group *group;
    uint8_t *bg;
    unsigned int pics[4];
    uint16_t shade_map[16];
    int shaded;

    if (present == NULL) {
        return;
    }
    group = yt2_pictures_group(combat->pictures, 1u);
    bg = combat_viewport_stash(combat);
    if (group == NULL || bg == NULL) {
        free(bg);
        return;
    }
    yt2_dialogue_shade_map(record->shade, shade_map);
    shaded = shade_map[0] != 0u;
    for (unsigned int i = 0u; i < 4u; i++) {
        combat_rain_blit(combat, group, record->w86, shade_map, shaded,
                         (int)xs[i]);
    }
    present(context);
    combat_viewport_restore(combat, bg);
    pics[0] = record->w88;
    pics[1] = record->w88 + 2u;
    pics[2] = record->w88 + 4u;
    pics[3] = record->w88 + 1u;
    for (unsigned int i = 0u; i < record->word20; i++) {
        for (unsigned int s = 0u; s < 4u; s++) {
            combat_rain_blit(combat, group, pics[s], shade_map, shaded,
                             (int)xs[s]);
            pics[s]++;
            if (record->w8a != 0u &&
                pics[s] >= record->w88 + record->w8a) {
                pics[s] = record->w88;
            }
        }
        present(context);
        combat_viewport_restore(combat, bg);
        combat_delay(combat, 2u);
    }
    free(bg);
}

/* sub_1D9AA packaged solver hit: solver + kill credit/clear. */
static void combat_spell_packaged_hit(yt2_combat *combat,
                                      const yt2_character *caster,
                                      const yt2_cast_spell *record,
                                      yt2_room_object *monster)
{
    if (monster == NULL || (int16_t)monster->hp <= 0) {
        return;
    }
    if (combat_spell_hit(combat, caster, record, monster) &&
        (int16_t)monster->hp <= 0) {
        combat_credit(combat, monster);
        combat_clear_cell(combat, monster);
    }
}

/*
 * Shared solver tail (loc_1D527): in formal, every standing engaged
 * monster takes the packaged hit; then the fn_136DA pic sweep
 * (0x32, 0x30, 0x2F down) hits view monsters.  Repeated pointers
 * are skipped (B1 may double-hit through its separate records;
 * B2 dedupes by identity).
 */
static void combat_spell_tail(yt2_combat *combat,
                              const yt2_character *caster,
                              const yt2_cast_spell *record)
{
    yt2_room_object *seen[56];
    unsigned int seen_count = 0u;

    if ((combat->room->f5064 & 0x1000u) != 0u) {
        for (unsigned int i = 0u; i < 3u; i++) {
            yt2_room_object *monster = &combat->room->near_objects[i];

            if (monster->id == 0u || (int16_t)monster->hp <= 0) {
                continue;
            }
            combat_spell_packaged_hit(combat, caster, record, monster);
            if (seen_count < 56u) {
                seen[seen_count++] = monster;
            }
        }
    }
    for (int pic = 0x32; pic >= 0; pic--) {
        yt2_room_object *hit = NULL;
        unsigned int matched = 0u;

        if (pic == 0x31) {
            continue;
        }
        if (yt2_room_column_hit(combat->room, (unsigned int)pic, &hit) !=
                4u ||
            hit == NULL) {
            continue;
        }
        for (unsigned int i = 0u; i < seen_count; i++) {
            if (seen[i] == hit) {
                matched = 1u;
                break;
            }
        }
        if (matched) {
            continue;
        }
        if (seen_count < 56u) {
            seen[seen_count++] = hit;
        }
        combat_spell_packaged_hit(combat, caster, record, hit);
        if ((int16_t)hit->hp <= 0) {
            combat_clear_cell(combat, hit);
        }
    }
}

/*
 * flags3&8 flight (loc_1D328): bands 0x31/2E/2B/28/24/19 checked
 * in order, each drawn with pic aux+{0,1,2,0,1,2} (sub_1DA16,
 * delay 5).  A code-4 hit takes the solver; code 1/2/4 then run
 * the loc_1D426 continuation (three more draws at the hit band
 * with pics word20..+2, status SFX once).  Code 3 or a clean
 * pass ends with no solver.  Draws are group-3 band strikes
 * (fn_1A0A9 mode 0x0A) shaded by the +0x36 table.
 */
static void combat_spell_flight8(yt2_combat *combat,
                                 const yt2_character *caster,
                                 const yt2_cast_spell *record, int target,
                                 yt2_room_present_fn present,
                                 void *context)
{
    static const unsigned int pic_off[5] = {1u, 2u, 0u, 1u, 2u};
    static const unsigned int band_cols[6] = {0x31u, 0x2Eu, 0x2Bu,
                                              0x28u, 0x24u, 0x19u};
    yt2_room *room = combat->room;
    uint8_t *bg;
    unsigned int hit_band = 0u;
    unsigned int code = 0u;
    int landed = 0;

    (void)target; /* band strikes take no party x-slot (fn_1A0A9) */
    combat_sfx(combat, record->fx);
    bg = combat_viewport_stash(combat);
    for (unsigned int band = 0u; band < 6u; band++) {
        yt2_room_object *hit = NULL;
        const yt2_picture_group *group =
            yt2_pictures_group(combat->pictures, 3u);
        unsigned int off = band == 0u ? 0u : pic_off[band - 1u];
        const uint8_t *pic = group != NULL ? yt2_picture_data(
            combat->pictures, 3u, record->aux + off) : NULL;

        if (pic != NULL && bg != NULL && present != NULL) {
            yt2_room_draw_burst_pic(room, combat->surface, pic,
                                    group->width, group->height,
                                    band_cols[band], record->shade);
            present(context);
            combat_viewport_restore(combat, bg);
            combat_delay(combat, 5u);
        }
        if (band == 0u) {
            continue; /* 0x31 draws unchecked */
        }
        code = yt2_room_column_hit(room, band_cols[band], &hit);
        if (code == 0u) {
            continue;
        }
        if (present != NULL) {
            present(context);
        }
        hit_band = band;
        if (code == 4u && hit != NULL) {
            landed = combat_spell_hit(combat, caster, record, hit);
            if (landed && (int16_t)hit->hp <= 0) {
                combat_credit(combat, hit);
                combat_clear_cell(combat, hit);
            }
        }
        break;
    }
    if (code != 0u && code != 3u) {
        /* loc_1D426 continuation: status SFX (unless the solver
           hit already played it), three draws at the hit band. */
        if (!landed && record->status != 0u) {
            combat_sfx(combat, record->status);
        }
        for (unsigned int i = 0u; i < 3u; i++) {
            const yt2_picture_group *group =
                yt2_pictures_group(combat->pictures, 3u);
            const uint8_t *pic = group != NULL ? yt2_picture_data(
                combat->pictures, 3u, record->word20 + i) : NULL;

            if (pic != NULL && bg != NULL && present != NULL) {
                yt2_room_draw_burst_pic(room, combat->surface, pic,
                                        group->width, group->height,
                                        band_cols[hit_band], record->shade);
                present(context);
                combat_viewport_restore(combat, bg);
                combat_delay(combat, 5u);
            }
        }
    }
    free(bg);
}


/* loc_1CA3A: cast fizzle (SFX 3, side-panel receipt). */
static void combat_cast_fail(yt2_combat *combat)
{
    combat_sfx(combat, 3u);
    chest_set_side_panel(combat, "YOUR SPELL", CHEST_SIDE_PANEL_COLOR,
                         "HAS FAILED.", CHEST_SIDE_PANEL_COLOR, NULL, 0u);
    combat->room->f505e |= 0x0100u;
}

/* sub_1DAF0 solver vs one monster record (the +0x96/+0x98 words are
   vuln_status/vuln_resist).  Returns nonzero when damage or status
   landed.  The stat drain inside sub_1D7FC applies even when the
   caller then sees no damage/status (the B1 quirk is kept). */
static int combat_spell_solve(yt2_combat *combat,
                              const yt2_character *caster,
                              const yt2_cast_spell *record,
                              yt2_room_object *monster)
{
    uint16_t damage;
    uint16_t status;
    unsigned int drain;

    if (monster == NULL) {
        return 0;
    }
    if ((record->flags3 & 0x0100u) != 0u &&
        monster->species != record->w74) {
        return 0;
    }
    /* sub_1DAF0: item casts (v_5064&80h) deal fixed w84 with no
       roll; menu casts roll and a zero roll returns before any
       status or drain applies. */
    if (combat->spell_item_cast) {
        damage = record->w84;
    } else {
        combat_scale(combat, monster->defense,
                     caster->current.skills.casting, record->w84);
        damage = combat->damage_roll;
        if (damage == 0u) {
            return 0;
        }
    }
    status = yt2_dialogue_spell_status_bits(record, monster->vuln_status);
    if (yt2_dialogue_spell_zeroed(record, monster->vuln_status)) {
        damage = 0u;
    } else if (yt2_dialogue_spell_resisted(record, monster->vuln_resist)) {
        damage = (uint16_t)(damage >> 1);
    } else {
        drain = yt2_dialogue_spell_drain_stat(record);
        switch (drain) {
        case 1u:
            monster->hp = monster->hp > record->aux
                              ? (uint16_t)(monster->hp - record->aux)
                              : 0u;
            break;
        case 2u:
            monster->attack_base = monster->attack_base > record->aux
                                       ? (uint16_t)(monster->attack_base -
                                                    record->aux)
                                       : 0u;
            break;
        case 3u:
            monster->initiative = monster->initiative > record->aux
                                      ? (uint16_t)(monster->initiative -
                                                    record->aux)
                                      : 0u;
            break;
        case 4u:
            monster->defense = monster->defense > record->aux
                                   ? (uint16_t)(monster->defense -
                                                record->aux)
                                   : 0u;
            break;
        case 5u:
            monster->attack_mult = monster->attack_mult > record->aux
                                       ? (uint16_t)(monster->attack_mult -
                                                    record->aux)
                                       : 0u;
            break;
        default:
            break;
        }
    }
    if (damage == 0u && status == 0u) {
        return 0;
    }
    if ((record->flags3 & 0x0010u) != 0u) {
        damage = (uint16_t)(monster->attack_mult >> 1);
    }
    combat->spell_last_damage = damage;
    monster->flags |= 3u;
    monster->hp = (uint16_t)(monster->hp - damage);
    if (status != 0u) {
        monster->flags |= status;
        if ((record->flags1 & 0x0200u) != 0u) {
            monster->vuln_status |= status;
        }
        monster->step = record->w8a;
        monster->cooldown = record->w98;
    }
    if ((record->flags3 & 0x0020u) != 0u) {
        monster->flags &= (uint16_t)~1u;
    }
    return 1;
}

/* sub_1D9AA/loc_1CECC hit tail: solver, then SFX 5A78 + clip. */
static int combat_spell_hit(yt2_combat *combat, const yt2_character *caster,
                            const yt2_cast_spell *record,
                            yt2_room_object *monster)
{
    if (!combat_spell_solve(combat, caster, record, monster)) {
        return 0;
    }
    combat_sfx(combat, record->status);
    monster->clip = record->amount;
    monster->flags |= 2u;
    return 1;
}

/* Clear the damage-slot array (loc_1C809/loc_1C86B prologues). */
static void combat_cast_clear_slots(yt2_combat *combat)
{
    for (unsigned int i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
        combat->damage_slots[i].effect = 0u;
        combat->damage_slots[i].member = -1;
        combat->damage_slots[i].status = 0u;
        combat->damage_slots[i].amount = 0u;
        combat->damage_slots[i].aux = 0u;
        combat->damage_slots[i].staged = 0;
    }
}

/* Cast execution (loc_0E115 tail): deduct (sub_0E783), apply the
   fn_1C738 branches, close the menu. */
/* Shared fn_1C738 tail (cast menu deducts costs; spell items do
   not — fn_1DC94 has no sub_0E783 cost leg). */
static int combat_cast_execute_record(yt2_combat *combat,
                                      const yt2_cast_spell *record_in,
                                      unsigned int spell_id,
                                      unsigned int caster_assigned,
                                      yt2_character *caster, int target,
                                      yt2_room_present_fn present,
                                      void *context, int deduct)
{
    yt2_party *party = combat->room->party;
    yt2_cast_spell record = *record_in;
    int formal = (combat->room->f5064 & 0x1000u) != 0u;

    (void)formal;
    if (deduct) {
        caster->current.combat.magic_points =
            (uint16_t)(caster->current.combat.magic_points - record.mp_cost);
        combat_cast_bcd_set(party->nuore,
                            combat_cast_bcd_value(party->nuore) -
                                record.nuore_cost);
        combat_cast_bcd_set(party->ore,
                            combat_cast_bcd_value(party->ore) -
                                record.ore_cost);
    }
    /* fn_1DC94 item casts write neither last-spell nor the saved
       caster (only the fn_0DE48 menu path does). */
    combat->spell_item_cast = !deduct;
    if (deduct) {
        caster->last_spell = (uint16_t)spell_id;
        combat->cast_last_caster = party->assigned[caster_assigned - 1u];
    }
    combat->room->f5062 |= 0x0020u; /* fn_1C738 entry (v_5062 0x20) */
    if ((record.flags2 & 0x8000u) != 0u) {
        /* loc_1C809: single-target staged slot at the caster index. */
        unsigned int index = caster_assigned - 1u;
        yt2_combat_damage *slot;

        for (unsigned int i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
            combat->damage_slots[i].effect = 0u;
            combat->damage_slots[i].member = -1;
            combat->damage_slots[i].status = 0u;
            combat->damage_slots[i].amount = 0u;
            combat->damage_slots[i].aux = 0u;
            combat->damage_slots[i].staged = 0;
        }
        combat_cast_stage_slot(combat, index, &record, target,
                               (record.flags1 & 0x1000u) != 0u);
        slot = &combat->damage_slots[index];
        (void)slot;
        if ((record.flags1 & 0x1800u) != 0u) {
            combat_apply_damage(combat, present, context);
        }
    } else if ((record.flags2 & 0x4000u) != 0u) {
        /* loc_1C86B: party-wide staged slots, always applied. */
        for (unsigned int i = 0u; i < YT2_COMBAT_DAMAGE_SLOTS; i++) {
            combat->damage_slots[i].effect = 0u;
            combat->damage_slots[i].member = -1;
            combat->damage_slots[i].status = 0u;
            combat->damage_slots[i].amount = 0u;
            combat->damage_slots[i].aux = 0u;
            combat->damage_slots[i].staged = 0;
        }
        for (unsigned int i = 0u; i < 4u; i++) {
            if (party->assigned[i] == 0u) {
                break;
            }
            if ((record.flags1 & 0x1800u) != 0u) {
                combat_cast_stage_slot(combat, i, &record, (int)i,
                                       (record.flags1 & 0x1000u) != 0u);
            }
        }
        combat_apply_damage(combat, present, context);
    } else if ((record.flags2 & 0x0080u) != 0u) {
        /* loc_1C8C1: ward/light timer by slot w80. */
        combat_sfx(combat, 10u);
        (void)yt2_dialogue_ward_cast(party, &record);
    } else if ((record.flags2 & 0x0010u) != 0u) {
        /* loc_1C933: cursor spell arm (fn_0A444 click resolution
           in yt2_combat_click). */
        if (combat->cast_cursor_armed) {
            combat_cast_fail(combat);
        } else {
            combat_sfx(combat, 0x33u);
            if (record.w84 != 0u) {
                combat->cast_cursor_value = record.w84;
            } else if (record.w8a > record.w88) {
                unsigned int span = record.w8a - record.w88;

                combat->cast_cursor_value = (uint16_t)(
                    record.w88 +
                    yt2_create_rand(&combat->room->rng_seed,
                                    combat->room->time_word, span));
            }
            combat->cast_cursor_hp =
                caster->current.combat.hit_points;
            combat->cast_cursor_word = record.w86;
            combat->cast_cursor_armed = 1;
        }
    } else if ((record.flags2 & 0x0004u) != 0u) {
        /* loc_1C97E/loc_1CB92: teleport (stepwise bays w8C..w92,
           straight bay w94); arrival on a monster engages formal
           combat (loc_1CB3C). */
        int dx = 0;
        int dy = 0;
        unsigned int distance = 0u;
        int nx = party->x;
        int ny = party->y;
        int ok = 1;

        yt2_dialogue_teleport_step(&record, party->facing, &dx, &dy,
                                   &distance);
        if (distance != 0u) {
            for (unsigned int step = 1u; step <= distance; step++) {
                nx += dx;
                ny += dy;
                if (yt2_room_tile_blocked(combat->room, nx, ny,
                                          step == distance)) {
                    ok = 0;
                    break;
                }
            }
            if (ok) {
                combat_sfx(combat, 0x31u);
            }
        } else if (record.w94 != 0u) {
            if ((party->facing & 0x8000u) != 0u) {
                ny -= record.w94;
            } else if ((party->facing & 0x1000u) != 0u) {
                nx += record.w94;
            } else if ((party->facing & 0x4000u) != 0u) {
                ny += record.w94;
            } else if ((party->facing & 0x2000u) != 0u) {
                nx -= record.w94;
            } else {
                ok = 0;
            }
            if (ok && yt2_room_tile_blocked(combat->room, nx, ny, 1)) {
                ok = 0;
            }
            if (ok) {
                combat_sfx(combat, 0x3Au);
            }
        } else {
            ok = 0;
        }
        if (ok) {
            party->x = (uint16_t)nx;
            party->y = (uint16_t)ny;
            /* loc_1CB0B: fn_1203A marks the arrival neighbours
               before the engage search. */
            yt2_room_mark_visited(combat->room);
            /* loc_1CB3C: arriving on a monster engages formal
               combat with it (record moves to the engaged row). */
            if ((combat->room->f5064 & 0x1000u) == 0u) {
                for (unsigned int oi = 0u;
                     oi < YT2_ROOM_OBJECT_SLOTS; oi++) {
                    yt2_room_object *obj = &combat->room->objects[oi];

                    if (obj->id != 0u && (int)obj->x == nx &&
                        (int)obj->y == ny && (int16_t)obj->hp > 0) {
                        combat->room->f5064 |= 0x1000u;
                        combat->room->near_objects[1] = *obj;
                        memset(obj, 0, sizeof(*obj));
                        combat->room->f5064 |=
                            (uint16_t)(combat->room->near_objects[1].group &
                                       0xE000u);
                        break;
                    }
                }
            }
            yt2_room_relocate(combat->room);
        } else {
            combat_cast_fail(combat);
        }
    } else if ((record.flags2 & 0x0020u) != 0u) {
        /* loc_1CC13: MARK (505E 0x80 from the dialog-34 MARK pick)
           stores the party words at caster+w96; RETURN restores
           them.  MARK OR RETURN is the only flags2&0x20 spell in
           the shipped table (w96=0xF0, the mark[] block). */
        if (record.w96 == 0xF0u) {
            if ((combat->room->f505e & 0x0080u) != 0u) {
                caster->mark[0] = party->x;
                caster->mark[1] = party->y;
                caster->mark[2] = party->facing;
                caster->mark[3] = party->hdr50;
                caster->mark[4] = party->music_id;
                caster->mark[5] = party->hdr54;
                caster->mark[6] = (uint16_t)(party->transfer_flags & 7u);
            } else if (caster->mark[0] == 0u) {
                combat_cast_fail(combat);
            } else {
                party->x = caster->mark[0];
                party->y = caster->mark[1];
                party->facing = caster->mark[2];
                party->hdr50 = caster->mark[3];
                party->music_id = caster->mark[4];
                party->hdr54 = caster->mark[5];
                party->transfer_flags =
                    (uint16_t)((party->transfer_flags & ~7u) |
                               (caster->mark[6] & 7u));
                yt2_room_relocate(combat->room);
            }
        }
        combat->room->f505e &= (uint16_t)~0x0080u;
    } else if ((record.flags2 & 0x0008u) != 0u) {
        /* loc_1CCAE DISPEL ILLUSION: facing illusion door (6/7). */
        static const unsigned int codes[2] = {6u, 7u};
        uint16_t words[13];
        unsigned int code = 0u;
        unsigned int lx = 0u;
        unsigned int ly = 0u;

        if (combat_door_find(combat, codes, 2u, 0, &code, words, &lx, &ly)) {
            combat_sfx(combat, 0x3Bu);
            (void)yt2_room_door_unlock(combat->room, lx, ly);
            yt2_room_relocate(combat->room);
        } else {
            combat_cast_fail(combat);
        }
    } else if ((record.flags2 & 0x0002u) != 0u) {
        /* loc_1CD3D SAFE HAVEN: fn_0E7B2 with 505E 2 set (safe-rest
           path: clock +0x1E0, food heal, no monster loop).  A
           cursor-armed cast returns instantly in B1.  Formal casts
           advance the clock and interrupt (no heal). */
        if (!combat->cast_cursor_armed) {
            /* loc_0E863 with 505E 2 set: FadeOut first, then the
               fn_0FE63 timer flush, then the single +0x1E0 jump.
               No campfire paint on this path (B1 jumps straight
               from the cast branch to loc_0E863).  The cast panel
               is closed and the explore frame repainted before
               the fade (B1 fades the explore frame, not the
               panel), so repaint lit first. */
            combat->cast_open = 0;
            (void)yt2_combat_repaint(combat, present, context);
            combat_camp_fade(combat, 0, present, context);
            yt2_room_timer_flush(combat->room);
            yt2_dialogue_camp_advance(party, 0x1E0u);
            combat->room->shade_scene = party->scene;
            yt2_room_sky_select(combat->room);
            yt2_room_sector_music(combat->room);
            if (formal) {
                combat_rest_receipt(combat, 8u, 0u, 1);
            } else {
                unsigned int eaten;

                combat_flush_staged(combat);
                eaten = yt2_dialogue_camp_rest_ex(
                    party, combat->items, combat->paperdoll.store_base,
                    combat->paperdoll.store_size);
                /* Same fn_0ABEC camp tail as combat_camp_rest. */
                yt2_room_update_skill_flags(party);
                combat_rest_receipt(combat, 8u, eaten, 0);
            }
            combat_rest_finish(combat, present, context);
            combat_camp_fade(combat, 1, present, context);
        }
    } else if ((record.flags2 & 0x0001u) != 0u) {
        /* loc_1CD57 UNLOCK MAGIC: magic-locked door (codes 2/3). */
        static const unsigned int codes[2] = {2u, 3u};
        uint16_t words[13];
        unsigned int code = 0u;
        unsigned int lx = 0u;
        unsigned int ly = 0u;

        if (combat_door_find(combat, codes, 2u, 1, &code, words, &lx, &ly)) {
            combat_sfx(combat, 0x2Au);
            (void)words;
            (void)yt2_room_door_unlock(combat->room, lx, ly);
            yt2_room_relocate(combat->room);
        } else {
            combat_cast_fail(combat);
        }
    } else if ((record.flags2 & 0x0040u) != 0u) {
        /* loc_1CDF7 SAFE UNLOCK: codes 8/9/10 with the trap receipt. */
        static const unsigned int codes[3] = {10u, 8u, 9u};
        uint16_t words[13];
        unsigned int code = 0u;
        unsigned int lx = 0u;
        unsigned int ly = 0u;

        if (combat_door_find(combat, codes, 3u, 1, &code, words, &lx, &ly)) {
            combat_sfx(combat, 0x2Au);
            if ((words[0] & 0x0080u) != 0u) {
                chest_set_side_panel(combat, CHEST_TEXT_TRAP,
                                     CHEST_SIDE_PANEL_COLOR,
                                     CHEST_TEXT_DEFEATED,
                                     CHEST_SIDE_PANEL_COLOR, NULL, 0u);
            } else {
                chest_set_side_panel(combat, "UNLOCKED",
                                     CHEST_SIDE_PANEL_COLOR, NULL, 0u, NULL,
                                     0u);
            }
            (void)yt2_room_door_unlock(combat->room, lx, ly);
            yt2_room_relocate(combat->room);
        } else {
            combat_cast_fail(combat);
        }
    } else if ((record.flags2 & 0x2000u) != 0u) {
        /* loc_1CEB9: monster solver vs the engaged target (v_51BA).
           flags3 0xC0 takes the life-force variant loc_1D58B. */
        yt2_room_object *monster =
            combat->target >= 0 && combat->target < 3
                ? &combat->room->near_objects[combat->target]
                : NULL;

        if (monster != NULL && monster->id != 0u) {
            if ((record.flags3 & 0x00C0u) != 0u) {
                uint16_t damage;
                int healed = 0;

                /* sub_1D7CF: no species gate on the life-force arm. */
                combat_scale(combat, monster->defense,
                             caster->current.skills.casting, record.w84);
                damage = combat->damage_roll;
                if (damage == 0u) {
                    healed = 1;
                    damage = record.w84;
                }
                if (healed) {
                    monster->hp = (uint16_t)(monster->hp + damage);
                } else {
                    monster->hp = (uint16_t)(monster->hp - damage);
                    monster->clip = record.amount;
                    monster->flags |= 2u;
                }
                combat_cast_clear_slots(combat);
                if ((record.flags3 & 0x0040u) != 0u) {
                    /* Single slot at the picked member. */
                    yt2_combat_damage *slot =
                        &combat->damage_slots[target];

                    slot->effect = healed ? record.w82 : record.w80;
                    slot->member = target;
                    slot->amount = damage;
                    slot->aux = record.word20;
                    slot->staged = 1;
                } else {
                    for (unsigned int i = 0u; i < 4u; i++) {
                        unsigned int slot_no = party->assigned[i];
                        yt2_combat_damage *slot;

                        if (slot_no == 0u || slot_no > YT2_ROSTER_SLOTS) {
                            break;
                        }
                        if ((party->roster[slot_no - 1u].status &
                             0x40u) != 0u) {
                            continue;
                        }
                        slot = &combat->damage_slots[i];
                        slot->effect = healed ? record.w82 : record.w80;
                        slot->member = (int)i;
                        slot->amount = damage;
                        slot->aux = record.word20;
                        slot->staged = 1;
                    }
                }
                combat_apply_damage(combat, present, context);
            } else {
                (void)combat_spell_hit(combat, caster, &record, monster);
            }
        }
    } else if ((record.flags2 & 0x1000u) != 0u) {
        /* loc_1CF06: solver vs every standing engaged monster. */
        for (unsigned int i = 0u; i < 3u; i++) {
            yt2_room_object *monster = &combat->room->near_objects[i];

            if (monster->id == 0u || (int16_t)monster->hp <= 0) {
                continue;
            }
            (void)combat_spell_hit(combat, caster, &record, monster);
        }
    } else if ((record.flags2 & 0x0100u) != 0u) {
        /* loc_1CF64: bolt flight with band hit resolution. */
        combat_bolt_flight(combat, caster, &record, target, present,
                           context);
    } else if ((record.flags2 & 0x0200u) != 0u) {
        /* loc_1D521: shared solver tail entry. */
        combat_sfx(combat, record.fx);
        combat_spell_tail(combat, caster, &record);
    } else if ((record.flags3 & 0x0008u) != 0u) {
        /* loc_1D328: flight-check rain spells (visual bands only
           on the path to the first hit). */
        combat_spell_flight8(combat, caster, &record, target, present,
                             context);
    } else if ((record.flags3 & 0x0002u) != 0u) {
        /* loc_1D49C quadrant shake, then the shared tail. */
        combat_sfx(combat, record.fx);
        combat_spell_shake(combat, record.word20, record.aux, present,
                           context);
        combat_spell_tail(combat, caster, &record);
    } else if ((record.flags3 & 0x0004u) != 0u) {
        /* loc_1D687 rain pics, then the shared tail. */
        combat_sfx(combat, record.fx);
        combat_spell_rain(combat, &record, present, context);
        combat_spell_tail(combat, caster, &record);
    } else if ((record.flags3 & 0x0001u) != 0u) {
        /* loc_1D771 darken passes, then the shared tail. */
        combat_sfx(combat, record.fx);
        combat_spell_darken(combat, present, context);
        combat_spell_tail(combat, caster, &record);
    }
    /* fn_1C738 shade sources: flight/continuation from the +0x36
       table (loc_1D328/loc_1D426), burst strikes from +0x3C
       (loc_1D2B1 tail). */
    combat->cast_open = 0;
    combat->cast_target_open = 0;
    combat->cast_confirm_open = 0;
    combat_dialogue_save_party(combat);
    if (formal) {
        /* loc_064BE: the formal loop advances past the caster. */
        combat_formal_key(combat, 'C', present, context);
        combat_dialogue_save_party(combat);
        return YT2_STATUS_OK;
    }
    if ((combat->room->f5064 & 0x1000u) != 0u && !combat->death_pending) {
        /* Teleport arrival engaged formal combat (loc_1CB3C): the
           main loop enters fn_06382 at once, like the rest tail. */
        yt2_combat_formal_entry(combat, present, context);
        return yt2_combat_repaint(combat, present, context);
    }
    return yt2_combat_repaint(combat, present, context);
}

static int combat_cast_execute(yt2_combat *combat, int target,
                               yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    yt2_cast_entry *entry = &combat->cast_list[combat->cast_selected];
    yt2_cast_spell record;
    yt2_character *caster;

    if (yt2_dialogue_spell_record(combat->world->bytes, combat->world->size,
                                  entry->id, &record) != YT2_STATUS_OK) {
        return YT2_STATUS_OK;
    }
    caster = &party->roster[party->assigned[combat->cast_caster - 1u] - 1u];
    return combat_cast_execute_record(combat, &record, entry->id,
                                      combat->cast_caster, caster, target,
                                      present, context, 1);
}

/* SPELL/ENTER on the selection (loc_0E115 gates). */
static int combat_cast_try(yt2_combat *combat, yt2_room_present_fn present,
                           void *context)
{
    yt2_cast_entry *entry = &combat->cast_list[combat->cast_selected];
    yt2_cast_spell record;

    if (entry->color != 0x0Fu ||
        yt2_dialogue_spell_record(combat->world->bytes, combat->world->size,
                                  entry->id, &record) != YT2_STATUS_OK) {
        return YT2_STATUS_OK;
    }
    if ((record.flags1 & 0x8000u) != 0u) {
        combat->cast_target_open = 1;
        return yt2_combat_repaint(combat, present, context);
    }
    if ((record.flags2 & 0x0020u) != 0u) {
        combat->cast_confirm_open = 1;
        return yt2_combat_repaint(combat, present, context);
    }
    return combat_cast_execute(combat, (int)combat->cast_caster - 1,
                               present, context);
}

/* Cast paging keys (loc_0E277/292/2CB/2DE scancodes). */
int yt2_combat_cast_page_key(yt2_combat *combat, unsigned int scancode,
                             yt2_room_present_fn present, void *context)
{
    unsigned int pages = (combat->cast_count + 12u) / 13u;

    if (!combat->cast_open || combat->cast_target_open ||
        combat->cast_confirm_open) {
        return YT2_STATUS_OK;
    }
    if (scancode == 0x49u) { /* PgUp */
        if (combat->cast_page <= 1u) {
            combat->cast_selected = 0u;
        } else {
            combat->cast_page--;
            combat->cast_selected = (combat->cast_page - 1u) * 13u;
        }
    } else if (scancode == 0x51u) { /* PgDn */
        if (combat->cast_page >= pages) {
            combat->cast_selected =
                combat->cast_count > 0u ? combat->cast_count - 1u : 0u;
        } else {
            combat->cast_page++;
            combat->cast_selected = (combat->cast_page - 1u) * 13u;
            if (combat->cast_selected >= combat->cast_count &&
                combat->cast_count > 0u) {
                combat->cast_selected = combat->cast_count - 1u;
            }
        }
    } else if (scancode == 0x48u) { /* Home */
        if (combat->cast_selected == 0u) {
            return YT2_STATUS_OK;
        }
        combat->cast_selected--;
        combat->cast_page = combat->cast_selected / 13u + 1u;
    } else if (scancode == 0x50u) { /* End */
        unsigned int last =
            combat->cast_count > 0u ? combat->cast_count - 1u : 0u;

        if (combat->cast_selected >= last) {
            return YT2_STATUS_OK;
        }
        combat->cast_selected++;
        combat->cast_page = combat->cast_selected / 13u + 1u;
    } else {
        return YT2_STATUS_OK;
    }
    return yt2_combat_repaint(combat, present, context);
}

static int combat_cast_key(yt2_combat *combat, unsigned int ascii,
                           yt2_room_present_fn present, void *context)
{
    if (combat->cast_confirm_open) {
        if (ascii == 0x1Bu) {
            combat->cast_confirm_open = 0;
            return yt2_combat_repaint(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->cast_target_open) {
        if (ascii == 0x1Bu) {
            combat->cast_target_open = 0;
            return yt2_combat_repaint(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (ascii == 0x1Bu || ascii == 'C') {
        return combat_cast_close(combat, present, context);
    }
    if (ascii == ' ' || ascii == 0x0Du) {
        return combat_cast_try(combat, present, context);
    }
    return YT2_STATUS_OK;
}

static int combat_cast_click(yt2_combat *combat, int x, int y, int right,
                             yt2_room_present_fn present, void *context)
{
    unsigned int hit;
    unsigned int pages;

    if (combat->cast_confirm_open) {
        if (right) {
            combat->cast_confirm_open = 0;
            return yt2_combat_repaint(combat, present, context);
        }
        hit = chest_hit(cast_confirm_boxes, 3u, x, y);
        if (hit == 5u) {
            combat_sfx(combat, 34u);
            combat->room->f505e |= 0x0080u; /* MARK pick (loc_0E1CF) */
            combat->cast_confirm_open = 0;
            return combat_cast_execute(combat,
                                       (int)combat->cast_caster - 1, present,
                                       context);
        }
        if (hit == 7u) {
            combat_sfx(combat, 11u);
            combat->cast_confirm_open = 0;
            return combat_cast_execute(combat,
                                       (int)combat->cast_caster - 1, present,
                                       context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->cast_target_open) {
        unsigned int slot;

        if (right) {
            combat->cast_target_open = 0;
            return yt2_combat_repaint(combat, present, context);
        }
        hit = chest_hit(chest_portraits, 4u, x, y);
        if (hit == 0u) {
            return YT2_STATUS_OK;
        }
        slot = combat->room->party->assigned[(hit - 1u) / 10u];
        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            return YT2_STATUS_OK;
        }
        combat->cast_target_open = 0;
        return combat_cast_execute(combat, (int)((hit - 1u) / 10u), present,
                                   context);
    }
    if (right) {
        return combat_cast_close(combat, present, context);
    }
    hit = chest_hit(cast_boxes, 16u, x, y);
    pages = (combat->cast_count + 12u) / 13u;
    if (hit == 14u) {
        return combat_cast_close(combat, present, context);
    }
    if (hit == 15u) {
        if (combat->cast_page <= 1u) {
            combat->cast_selected = 0u;
        } else {
            combat->cast_page--;
            combat->cast_selected = (combat->cast_page - 1u) * 13u;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (hit == 16u) {
        if (combat->cast_page >= pages) {
            combat->cast_selected =
                combat->cast_count > 0u ? combat->cast_count - 1u : 0u;
        } else {
            combat->cast_page++;
            combat->cast_selected = (combat->cast_page - 1u) * 13u;
            if (combat->cast_selected >= combat->cast_count &&
                combat->cast_count > 0u) {
                combat->cast_selected = combat->cast_count - 1u;
            }
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (hit >= 1u && hit <= 13u) {
        unsigned int index = (combat->cast_page - 1u) * 13u + (hit - 1u);
        unsigned int last_count =
            combat->cast_count - (pages - 1u) * 13u;

        if (combat->cast_page < pages || hit <= last_count) {
            if (index < combat->cast_count) {
                combat->cast_selected = index;
                return yt2_combat_repaint(combat, present, context);
            }
        }
        /* Beyond the list on the last page: member page (fn_16044). */
        return combat_member_page(combat, combat->cast_caster, 4u, present,
                                  context, 1);
    }
    /* Portrait strip: switch caster (explore only, loc_0DFC3). */
    if ((combat->room->f5064 & 0x1000u) == 0u) {
        hit = chest_hit(chest_portraits, 4u, x, y);
        if (hit != 0u) {
            return combat_cast_switch(combat, (hit - 1u) / 10u + 1u, present,
                                      context);
        }
    }
    return YT2_STATUS_OK;
}

/* Dialogue input (fn_07C4A's loc_07E35 loop): digits select, ESC and
   right-click select the last visible entry, any key advances the
   opening wait and closes a flag-1 record afterwards. */
static int combat_dialogue_key(yt2_combat *combat, unsigned int ascii,
                               yt2_room_present_fn present, void *context)
{
    yt2_dialogue *dialogue = &combat->dialogue;
    unsigned int pick;

    if (combat->dialogue_picker_open) {
        if (ascii == 0x1Bu) {
            return combat_dialogue_picker_cancel(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_bonus_open) {
        /* fn_09484 closes on ESC/C only with the pool spent. */
        if ((ascii == 0x1Bu || ascii == 'C') &&
            dialogue->bonus_points == 0u) {
            return combat_dialogue_bonus_close(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_buy_open) {
        return combat_dialogue_buy_key(combat, ascii, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_RIDDLE) {
        return combat_dialogue_riddle_key(combat, ascii, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_TRAIN_WAIT) {
        return combat_dialogue_train_dismiss(combat, present, context, 1);
    }
    if (dialogue->state == YT2_DIALOGUE_CHALLENGE_WAIT) {
        return combat_dialogue_challenge_dismiss(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_OPENING) {
        yt2_dialogue_advance(dialogue);
        combat_dialogue_after_present(combat);
        combat_dialogue_save_party(combat);
        if (combat_dialogue_post_arms(combat, present, context)) {
            return YT2_STATUS_OK;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_ARM_WAIT && combat->world != NULL &&
        combat->room->party != NULL) {
        yt2_dialogue_finish_arm(combat->world->bytes, combat->world->size,
                                combat->room->party, dialogue,
                                combat_dialogue_speaker(combat));
        combat_dialogue_tail(combat);
        combat_dialogue_save_party(combat);
        if (combat_dialogue_post_arms(combat, present, context)) {
            return YT2_STATUS_OK;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_WAIT_CLOSE) {
        combat->dialogue_open = 0;
        combat->room->f5060 &= (uint16_t)~0x80u;
        return yt2_combat_repaint(combat, present, context);
    }
    if (ascii == 0x1Bu) {
        pick = dialogue->visible_count;
    } else if (ascii >= '1' && ascii <= '9') {
        pick = ascii - '1' + 1u;
    } else {
        return YT2_STATUS_OK;
    }
    if (pick >= 1u && pick <= dialogue->visible_count &&
        combat_dialogue_pay_gate(combat, dialogue->visible[pick - 1u])) {
        return yt2_combat_repaint(combat, present, context);
    }
    if (combat->world == NULL || combat->room->party == NULL ||
        yt2_dialogue_select(combat->world->bytes, combat->world->size,
                            combat->room->party, dialogue, pick,
                            (combat->room->f5060 & 0x40u) != 0u,
                            combat_dialogue_speaker(combat)) !=
            YT2_STATUS_OK) {
        return YT2_STATUS_OK;
    }
    if (dialogue->state == YT2_DIALOGUE_RIDDLE) {
        combat_dialogue_riddle_arm(combat);
        return yt2_combat_repaint(combat, present, context);
    }
    combat_dialogue_after_present(combat);
    combat_dialogue_save_party(combat);
    if (combat_dialogue_post_arms(combat, present, context)) {
        return YT2_STATUS_OK;
    }
    {
        int healed = dialogue->price_healed;
        int status;

        dialogue->price_healed = 0;
        status = yt2_combat_repaint(combat, present, context);
        if (healed && status == YT2_STATUS_OK && present != NULL) {
            /* fn_171AE portrait refresh after the cure legs. */
            yt2_room_paint_portraits(combat->room->party, combat->pictures,
                                     combat->surface);
            present(context);
        }
        if (dialogue->transport_bought && status == YT2_STATUS_OK) {
            /* fn_1620A transports page after a transport purchase. */
            dialogue->transport_bought = 0;
            return combat_member_page(combat, 1u, 3u, present, context, 1);
        }
        if (dialogue->member_page_pending && status == YT2_STATUS_OK) {
            dialogue->member_page_pending = 0;
            /* fn_1620A returns at once with no transport bits set:
               the detail page's side panel stays blank pre-buy. */
            if (combat_dialogue_speaker(combat) != NULL &&
                combat_dialogue_speaker(combat)->icon_sel != 0u) {
                return combat_member_page(combat, 1u, 3u, present,
                                           context, 1);
            }
        }
        return status;
    }
}

static int combat_dialogue_click(yt2_combat *combat, int x, int y, int right,
                                 yt2_room_present_fn present, void *context)
{
    yt2_dialogue *dialogue = &combat->dialogue;
    unsigned int pick;

    if (combat->dialogue_picker_open) {
        unsigned int hit;

        if (right) {
            return combat_dialogue_picker_cancel(combat, present, context);
        }
        hit = chest_hit(chest_portraits, 4u, x, y);
        if (hit == 0u) {
            return YT2_STATUS_OK;
        }
        {
            unsigned int member = (hit - 1u) / 10u + 1u;
            unsigned int slot = combat->room->party->assigned[member - 1u];

            if (slot == 0u) {
                return YT2_STATUS_OK;
            }
            return combat_dialogue_picker_confirm(combat, slot, present,
                                                  context);
        }
    }
    if (combat->dialogue_bonus_open) {
        unsigned int hit = chest_hit(dialogue_bonus_boxes, 22u, x, y);

        if (hit == 3u) {
            if (dialogue->bonus_points == 0u) {
                return combat_dialogue_bonus_close(combat, present,
                                                   context);
            }
            return YT2_STATUS_OK;
        }
        if (hit >= 4u) {
            return combat_dialogue_bonus_click(combat, (int)hit, right,
                                               present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_buy_open) {
        /* The editor polls keys only; WaitKey (error) takes clicks. */
        if (combat->dialogue_buy_error) {
            combat->dialogue_buy_error = 0;
            combat->dialogue_buy_len = 0u;
            combat->dialogue_buy_text[0] = '\0';
            return yt2_combat_repaint(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (dialogue->state == YT2_DIALOGUE_RIDDLE) {
        combat_dialogue_riddle_arm(combat);
        if (combat->dialogue_riddle_wait != 0) {
            return combat_dialogue_riddle_wait_key(combat, present,
                                                   context);
        }
        return YT2_STATUS_OK;
    }
    if (dialogue->state == YT2_DIALOGUE_TRAIN_WAIT) {
        return combat_dialogue_train_dismiss(combat, present, context, 1);
    }
    if (dialogue->state == YT2_DIALOGUE_CHALLENGE_WAIT) {
        return combat_dialogue_challenge_dismiss(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_OPENING) {
        yt2_dialogue_advance(dialogue);
        combat_dialogue_after_present(combat);
        combat_dialogue_save_party(combat);
        if (combat_dialogue_post_arms(combat, present, context)) {
            return YT2_STATUS_OK;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_ARM_WAIT && combat->world != NULL &&
        combat->room->party != NULL) {
        yt2_dialogue_finish_arm(combat->world->bytes, combat->world->size,
                                combat->room->party, dialogue,
                                combat_dialogue_speaker(combat));
        combat_dialogue_tail(combat);
        combat_dialogue_save_party(combat);
        if (combat_dialogue_post_arms(combat, present, context)) {
            return YT2_STATUS_OK;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (dialogue->state == YT2_DIALOGUE_WAIT_CLOSE) {
        combat->dialogue_open = 0;
        combat->room->f5060 &= (uint16_t)~0x80u;
        return yt2_combat_repaint(combat, present, context);
    }
    if (right) {
        /* B1 event 7 (right press) takes the ESC path. */
        pick = dialogue->visible_count;
    } else {
        pick = chest_hit(dialogue_keyword_boxes, 10u, x, y);
        if (pick == 0u) {
            /* loc_07EAE: portrait strip clicks (BAA&1 gate). */
            if ((dialogue->type_word & 1u) != 0u) {
                unsigned int hit = chest_hit(chest_portraits, 4u, x, y);

                if (hit != 0u) {
                    return combat_dialogue_member_key(
                        combat, (hit - 1u) / 10u + 1u, present, context);
                }
            }
            return YT2_STATUS_OK;
        }
    }
    if (pick >= 1u && pick <= dialogue->visible_count &&
        combat_dialogue_pay_gate(combat, dialogue->visible[pick - 1u])) {
        return yt2_combat_repaint(combat, present, context);
    }
    if (combat->world == NULL || combat->room->party == NULL ||
        yt2_dialogue_select(combat->world->bytes, combat->world->size,
                            combat->room->party, dialogue, pick,
                            (combat->room->f5060 & 0x40u) != 0u,
                            combat_dialogue_speaker(combat)) !=
            YT2_STATUS_OK) {
        return YT2_STATUS_OK;
    }
    if (dialogue->state == YT2_DIALOGUE_RIDDLE) {
        combat_dialogue_riddle_arm(combat);
        return yt2_combat_repaint(combat, present, context);
    }
    combat_dialogue_after_present(combat);
    combat_dialogue_save_party(combat);
    if (combat_dialogue_post_arms(combat, present, context)) {
        return YT2_STATUS_OK;
    }
    {
        int healed = dialogue->price_healed;
        int status;

        dialogue->price_healed = 0;
        status = yt2_combat_repaint(combat, present, context);
        if (healed && status == YT2_STATUS_OK && present != NULL) {
            /* fn_171AE portrait refresh after the cure legs. */
            yt2_room_paint_portraits(combat->room->party, combat->pictures,
                                     combat->surface);
            present(context);
        }
        if (dialogue->transport_bought && status == YT2_STATUS_OK) {
            /* fn_1620A transports page after a transport purchase. */
            dialogue->transport_bought = 0;
            return combat_member_page(combat, 1u, 3u, present, context, 1);
        }
        if (dialogue->member_page_pending && status == YT2_STATUS_OK) {
            dialogue->member_page_pending = 0;
            /* fn_1620A returns at once with no transport bits set:
               the detail page's side panel stays blank pre-buy. */
            if (combat_dialogue_speaker(combat) != NULL &&
                combat_dialogue_speaker(combat)->icon_sel != 0u) {
                return combat_member_page(combat, 1u, 3u, present,
                                           context, 1);
            }
        }
        return status;
    }
}

/* Talk-cell open (loc_004C5): speaker!=0 headers first run the
   translator pick (fn_0C956 prompt, dialog 11) unless a fit saved
   translator exists in active[3].  Returns 1 when handled. */
static int combat_dialogue_try_open(yt2_combat *combat, unsigned int npc,
                                    int *paint)
{
    int speaker = yt2_dialogue_speaker_word(combat->world->bytes,
                                            combat->world->size, npc);

    if (speaker < 0) {
        return 0;
    }
    if (speaker != 0) {
        int saved = yt2_dialogue_translator_saved(combat->room->party);

        if (saved < 0) {
            combat_sfx(combat, 3u);
        }
        if (saved <= 0) {
            combat->dialogue_pending_npc = npc;
            combat->dialogue_picker_open = 1;
            combat->dialogue_picker_translate = 1;
            combat->chest_side_panel_lines = 0u;
            *paint = 1;
            return 1;
        }
        if (yt2_dialogue_open(combat->world->bytes, combat->world->size,
                              combat->room->party, npc,
                              &combat->dialogue) != YT2_STATUS_OK) {
            return 0;
        }
        combat_flush_staged(combat);
        yt2_dialogue_seed_bags(combat->room->party, combat->items,
                               combat->paperdoll.store_base,
                               combat->paperdoll.store_size,
                               &combat->dialogue);
        combat->dialogue.translator_slot = (unsigned int)saved;
        combat->dialogue_open = 1;
        combat->room->f5060 |= 0x80u;
        combat->chest_side_panel_lines = 0u;
        *paint = 1;
        return 1;
    }
    if (yt2_dialogue_open(combat->world->bytes, combat->world->size,
                          combat->room->party, npc,
                          &combat->dialogue) != YT2_STATUS_OK) {
        return 0;
    }
    combat_flush_staged(combat);
    yt2_dialogue_seed_bags(combat->room->party, combat->items,
                           combat->paperdoll.store_base,
                           combat->paperdoll.store_size,
                           &combat->dialogue);
    combat->dialogue_open = 1;
    combat->room->f5060 |= 0x80u;
    combat->chest_side_panel_lines = 0u;
    *paint = 1;
    return 1;
}


/* Timer consume (sub_0A648/fn_10AEE): remove one unit of item `id` from
   the pool, any assigned pack, then equipment (fn_0CE82 order).
   Returns the remaining equipped-side count source for bit clearing
   via the caller-side recount, or -1 when not held. */
/* fn_179C4 consume at the fn_0CE82-resolved slot (pool, then pack,
   then equipment): stackable rows (param word2 &1) decrement and
   only clear at zero; other rows clear outright. Clearing a pack
   or equipment slot subtracts the def weight from the member's
   carried weight (member+118h). */
/* fn_19AC4: write every staged container's cells to its store
   (non-clearing) before a held-item search or weapon use. */
static void combat_flush_staged(yt2_combat *combat)
{
    yt2_party *party = combat->room->party;

    for (unsigned int m = 0u; m < YT2_PARTY_ASSIGNED_MAX; m++) {
        unsigned int slot = party->assigned[m];
        yt2_character *member;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        for (unsigned int sidx = 0u; sidx < YT2_CONTAINER_SLOTS; sidx++) {
            if (member->stage[sidx].id != 0u) {
                yt2_paperdoll_store_write(&combat->paperdoll,
                                          &member->stage[sidx]);
            }
        }
    }
}

/* fn_179C4 consume at the fn_0CE82-resolved slot (pool, then the
   per-member walk with container descent interleaved; no direct
   equipment leg — B1 resolves equipment slots through the gate
   words 5116/5118 instead): stackable rows (param word2 &1)
   decrement and only clear at zero; other rows clear outright.
   Clearing a pack, store or equipment slot subtracts the def
   weight from the member's carried weight (member+118h). */
static int combat_transfer_consume(yt2_combat *combat, unsigned int id)
{
    yt2_party *party = combat->room->party;
    const uint8_t *def = NULL;
    const uint8_t *row = NULL;
    int stackable = 0;
    uint16_t weight = 0u;
    unsigned int i;

    combat_flush_staged(combat);
    if (combat_item(combat, id, &def, &row) == YT2_STATUS_OK) {
        if (row != NULL && (combat_read16(row + 2u) & 1u) != 0u) {
            stackable = 1;
        }
        if (def != NULL) {
            weight = chest_def_weight(def);
        }
    }
    for (i = 0u; i < YT2_POOL_SLOTS; i++) {
        if (party->pool[i].id == id) {
            if (stackable && party->pool[i].count > 1u) {
                party->pool[i].count--;
            } else {
                party->pool[i].id = 0u;
                party->pool[i].count = 0u;
            }
            return 1;
        }
    }
    /* Per-member walk (sub_0CF31): pack slots with container
       descent interleaved, then the equipment container leg. */
    for (i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;
        unsigned int j;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        for (j = 0u; j < YT2_PACK_SLOTS; j++) {
            if (member->pack[j].id == id) {
                if (stackable && member->pack[j].count > 1u) {
                    member->pack[j].count--;
                } else {
                    member->pack[j].id = 0u;
                    member->pack[j].count = 0u;
                    member->carried_weight =
                        (uint16_t)(member->carried_weight - weight);
                }
                return 1;
            }
            if (member->pack[j].id != 0u) {
                const uint8_t *cdef =
                    yt2_item_def(combat->items, member->pack[j].id);

                if (cdef != NULL &&
                    (combat_read16(cdef + 12u) & 0x2000u) != 0u) {
                    uint16_t *cell_id = NULL;
                    uint16_t *cell_count = NULL;
                    unsigned int mslot = 0u;

                    if (yt2_party_bag_find_store(
                            party, combat->items,
                            combat->paperdoll.store_base,
                            combat->paperdoll.store_size,
                            member->pack[j].count, id, &cell_id,
                            &cell_count, &mslot, slot)) {
                        if (stackable && *cell_count > 1u) {
                            (*cell_count)--;
                        } else {
                            *cell_id = 0u;
                            *cell_count = 0u;
                            member->carried_weight = (uint16_t)(
                                member->carried_weight - weight);
                        }
                        return 1;
                    }
                }
            }
        }
        for (j = 0u; j < YT2_EQUIPMENT_SLOTS; j++) {
            const uint8_t *cdef;

            if (member->equipment[j].id == 0u) {
                continue;
            }
            cdef = yt2_item_def(combat->items, member->equipment[j].id);
            if (cdef == NULL ||
                (combat_read16(cdef + 12u) & 0x2000u) == 0u) {
                continue;
            }
            {
                uint16_t *cell_id = NULL;
                uint16_t *cell_count = NULL;
                unsigned int mslot = 0u;

                if (yt2_party_bag_find_store(
                        party, combat->items,
                        combat->paperdoll.store_base,
                        combat->paperdoll.store_size,
                        member->equipment[j].count, id, &cell_id,
                        &cell_count, &mslot, slot)) {
                    if (stackable && *cell_count > 1u) {
                        (*cell_count)--;
                    } else {
                        *cell_id = 0u;
                        *cell_count = 0u;
                        member->carried_weight = (uint16_t)(
                            member->carried_weight - weight);
                    }
                    return 1;
                }
            }
        }
    }
    return 0;
}

/* sub_10BE4 slot resolution (fn_0CE82 order): rewrite the found
   slot's id word in place (timer lighting 8->9 etc.), count kept. */
static int combat_timer_transform(yt2_combat *combat, unsigned int from,
                                 unsigned int to)
{
    yt2_party *party = combat->room->party;
    unsigned int i;

    for (i = 0u; i < YT2_POOL_SLOTS; i++) {
        if (party->pool[i].id == from) {
            party->pool[i].id = (uint16_t)to;
            return 1;
        }
    }
    for (i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
        unsigned int slot = party->assigned[i];
        yt2_character *member;
        unsigned int j;

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[slot - 1u];
        for (j = 0u; j < YT2_PACK_SLOTS; j++) {
            if (member->pack[j].id == from) {
                member->pack[j].id = (uint16_t)to;
                return 1;
            }
        }
        for (j = 0u; j < YT2_EQUIPMENT_SLOTS; j++) {
            if (member->equipment[j].id == from) {
                member->equipment[j].id = (uint16_t)to;
                return 1;
            }
        }
    }
    return 0;
}

/* fn_10AEE: counter-- (clearing the 9469 bit at zero) and the lit
   slot rewrites to its unlit id; SFX 9. */
static int combat_timer_off(yt2_combat *combat, unsigned int t)
{
    static const unsigned int lit[3] = {9u, 15u, 12u};
    static const unsigned int unlit[3] = {8u, 14u, 11u};
    static const uint16_t bits[3] = {0x2000u, 0x0800u, 0x0400u};
    yt2_party *party = combat->room->party;

    if (!combat_timer_transform(combat, lit[t], unlit[t])) {
        return 0;
    }
    if (party->equip_counts[t] > 0u) {
        party->equip_counts[t]--;
    }
    if (party->equip_counts[t] == 0u) {
        party->transfer_flags &= (uint16_t)~bits[t];
    }
    combat_sfx(combat, 9u);
    return 1;
}


/* Apply a transfer destination (fn_0A4B6 tail). */
static void combat_transfer_apply(yt2_combat *combat,
                                  const yt2_transfer *entry)
{
    yt2_party *party = combat->room->party;
    unsigned int x = entry->x;
    unsigned int y = entry->y;

    if (entry->sfx != 0u) {
        combat_sfx(combat, entry->sfx);
    }
    party->transfer_flags &= (uint16_t)~0x0007u;
    if ((entry->flags & 0x8000u) != 0u) {
        party->transfer_flags |= 4u;
    } else if ((entry->flags & 0x4000u) != 0u) {
        /* Timer transfer (sub_0A648): consume one lit timer per
           equip count (fn_0CE82 find + fn_10AEE lit->unlit),
           aborting that type's loop at the first miss. */
        unsigned int t;

        combat->room->f505e &= (uint16_t)~0x40u;
        for (t = 0u; t < 3u; t++) {
            unsigned int n = party->equip_counts[t];
            unsigned int k;

            for (k = 0u; k < n; k++) {
                if (!combat_timer_off(combat, t)) {
                    break;
                }
            }
        }
        party->transfer_flags |= 2u;
    } else if ((entry->flags & 0x1000u) != 0u) {
        party->transfer_flags |= 1u;
    }
    if ((entry->flags & 0x0800u) != 0u && x == 0x62u && y == 0x53u &&
        !(party->scene > 0x1A4u && party->scene < 0x474u)) {
        x = 0x17Au;
        y = 0x0E3u;
    }
    party->x = (uint16_t)x;
    party->y = (uint16_t)y;
    party->facing = entry->facing;
    yt2_room_relocate(combat->room);
    /* fn_0A4B6 tail order: fn_10BF6 relocate, fn_1203A probe, then
       the music words ([si+0Ah] -> v_94A1, [si+0Ch] -> v_94A3) are
       stored, so neither sector music nor the probe overwrites the
       destination music outside B1's sequence. */
    yt2_room_probe_neighbours(combat->room);
    party->music_id = entry->music;
    party->hdr54 = entry->unk0c;
    combat_dialogue_save_party(combat);
}

/* Transfer attempt (loc_0049A): password gate then apply. */
static int combat_transfer_attempt(yt2_combat *combat, unsigned int id,
                                   int *paint)
{
    yt2_transfer entry;

    if (yt2_dialogue_transfer(id, &entry) != YT2_STATUS_OK) {
        return YT2_STATUS_OK;
    }
    if ((entry.flags & 0x2000u) != 0u) {
        unsigned int bank_word = 0u;
        unsigned int dialog = 0u;
        int message_only = 0;
        const char *answer = NULL;
        uint16_t mask = 0u;

        if (!yt2_dialogue_transfer_password(id, &bank_word, &mask, &dialog,
                                            &message_only, &answer) ||
            bank_word >= YT2_QUEST_FLAG_WORDS) {
            return YT2_STATUS_OK; /* unknown gate: blocked silent */
        }
        if ((combat->room->party->quest_flags[bank_word] & mask) == 0u) {
            if (message_only) {
                chest_set_side_panel(combat, "LOCKED",
                                     CHEST_SIDE_PANEL_COLOR, NULL, 0u, NULL,
                                     0u);
                *paint = 1;
                return YT2_STATUS_OK;
            }
            combat->transfer_pending_id = id;
            combat->transfer_dialog = dialog;
            combat->transfer_open = 1;
            combat->transfer_len = 0u;
            combat->transfer_text[0] = '\0';
            *paint = 1;
            return YT2_STATUS_OK;
        }
    }
    combat_transfer_apply(combat, &entry);
    *paint = 1;
    return YT2_STATUS_OK;
}

/* Password submit (sub_0A5F9 compare): folded prefix match against
   the space-terminated answer. */
static int combat_transfer_submit(yt2_combat *combat,
                                  yt2_room_present_fn present, void *context)
{
    unsigned int bank_word = 0u;
    unsigned int dialog = 0u;
    unsigned int id = combat->transfer_pending_id;
    int message_only = 0;
    const char *answer = NULL;
    uint16_t mask = 0u;
    yt2_transfer entry;
    int match = 1;

    combat->transfer_open = 0;
    combat->transfer_pending_id = 0u;
    combat->transfer_dialog = 0u;
    if (!yt2_dialogue_transfer_password(id, &bank_word, &mask, &dialog,
                                        &message_only, &answer) ||
        answer == NULL) {
        combat->transfer_len = 0u;
        combat->transfer_text[0] = '\0';
        return yt2_combat_repaint(combat, present, context);
    }
    for (unsigned int i = 0u; i < 12u; i++) {
        char want = answer[i];
        char got = i < combat->transfer_len ? combat->transfer_text[i] : 0;

        if (want == ' ' || want == '\0') {
            break;
        }
        if (got >= 'a' && got <= 'z') {
            got = (char)(got - 'a' + 'A');
        }
        if (got != want) {
            match = 0;
            break;
        }
    }
    combat->transfer_len = 0u;
    combat->transfer_text[0] = '\0';
    if (match && bank_word < YT2_QUEST_FLAG_WORDS) {
        combat->room->party->quest_flags[bank_word] |= mask;
        combat_dialogue_save_party(combat);
    }
    if (match &&
        yt2_dialogue_transfer(id, &entry) == YT2_STATUS_OK) {
        combat_transfer_apply(combat, &entry);
    }
    return yt2_combat_repaint(combat, present, context);
}

/* Stairs (loc_00554): quest-gated message or the credits interlude. */
/* Transport grid dimensions by party mean navigation (loc_19304
   thresholds on v_9497). */
static void combat_transport_grid_dims(const yt2_party *party,
                                       unsigned int *dim_x,
                                       unsigned int *dim_y, int *origin_x,
                                       int *origin_y)
{
    if (party->mean_navigation < 0x41u) {
        *dim_x = 11u; *dim_y = 7u; *origin_x = 0x4C; *origin_y = 0x30;
    } else if (party->mean_navigation < 0x50u) {
        *dim_x = 17u; *dim_y = 9u; *origin_x = 0x34; *origin_y = 0x28;
    } else if (party->mean_navigation < 0x5Fu) {
        *dim_x = 23u; *dim_y = 13u; *origin_x = 0x1C; *origin_y = 0x18;
    } else {
        /* fn_19299's last tier: v_5096=1Bh, v_509C=11h (27x17). */
        *dim_x = 27u; *dim_y = 17u; *origin_x = 0x0C; *origin_y = 8;
    }
}

/*
 * Transport grid overlay (fn_19299 paint): pic19 tile field over
 * the viewport, visited cells redrawn with terrain/object pics
 * (sub_1973D) under the sub_1922E/sub_1924B gates (same-map, or
 * party mode 1 with cell mode 2).  The mode byte (sub_1924B) is
 * read from the save tile chunk at AFFD (byte 5 of the 6-byte
 * tile read); B2's save never stamps tile flags, and the file
 * flags byte is zero throughout, so the gate reduces to
 * same-map in practice — B2 reads the file flags byte directly.
 * Facing arrow at (116,72) (sub_1995A).
 */
static void combat_transport_grid_paint(yt2_combat *combat)
{
    yt2_party *party = combat->room->party;
    const yt2_picture_group *group =
        yt2_pictures_group(combat->pictures, 9u);
    yt2_surface *surface = combat->surface;
    const uint8_t *tile;
    unsigned int dim_x;
    unsigned int dim_y;
    int origin_x;
    int origin_y;
    int base_x;
    int base_y;
    unsigned int party_mode;
    unsigned int arrow;

    if (group == NULL || combat->world == NULL ||
        combat->world->tiles == NULL) {
        return;
    }
    tile = yt2_picture_data(combat->pictures, 9u, 19u);
    if (tile != NULL) {
        for (unsigned int row = 0u; row < 17u; row++) {
            for (unsigned int col = 0u; col < 28u; col++) {
                (void)yt2_surface_blit_transparent(
                    surface, 8 + (int)col * 8, 8 + (int)row * 8, tile,
                    group->width, group->height, 0xFFu);
            }
        }
    }
    combat_transport_grid_dims(party, &dim_x, &dim_y, &origin_x, &origin_y);
    base_x = (int)party->x - (int)((dim_x - 1u) >> 1);
    base_y = (int)party->y - (int)((dim_y - 1u) >> 1);
    /* sub_1924B mode byte = map descriptor type (+5h). */
    party_mode = 0u;
    if (party->x < YT2_WORLD_TILES_X && party->y < YT2_WORLD_TILES_Y) {
        party_mode = combat->world->maps[yt2_dialogue_grid_map_index(
                                            party->x, party->y)]
                         .type;
    }
    for (unsigned int cy = 0u; cy < dim_y; cy++) {
        for (unsigned int cx = 0u; cx < dim_x; cx++) {
            int wx = base_x + (int)cx;
            int wy = base_y + (int)cy;
            const yt2_tile *cell;
            unsigned int picid;
            const uint8_t *pic;

            if (wx < 0 || wy < 0 || wx >= (int)YT2_WORLD_TILES_X ||
                wy >= (int)YT2_WORLD_TILES_Y ||
                !yt2_room_visited_at(combat->room, (unsigned int)wx,
                                     (unsigned int)wy)) {
                continue;
            }
            cell = &combat->world->tiles[wy * (int)YT2_WORLD_TILES_X + wx];
            if (!yt2_dialogue_grid_draws(
                    party->x, party->y, party_mode, (unsigned int)wx,
                    (unsigned int)wy,
                    combat->world->maps[yt2_dialogue_grid_map_index(
                                             (unsigned int)wx,
                                             (unsigned int)wy)]
                        .type)) {
                continue;
            }
            picid = yt2_dialogue_grid_terrain_pic(cell->terrain);
            pic = picid != 0u
                      ? yt2_picture_data(combat->pictures, 9u, picid)
                      : NULL;
            if (pic != NULL) {
                (void)yt2_surface_blit(surface, origin_x + (int)cx * 8,
                                       origin_y + (int)cy * 8, pic,
                                       group->width, group->height);
            }
            picid = yt2_dialogue_grid_object_pic(cell->object);
            pic = picid != 0u
                      ? yt2_picture_data(combat->pictures, 9u, picid)
                      : NULL;
            if (pic != NULL) {
                (void)yt2_surface_blit_transparent(
                    surface, origin_x + (int)cx * 8,
                    origin_y + (int)cy * 8, pic, group->width,
                    group->height, 0xFFu);
            }
        }
    }
    arrow = (party->facing & 0x8000u) != 0u
                ? 0u
                : (party->facing & 0x4000u) != 0u
                      ? 2u
                      : (party->facing & 0x1000u) != 0u
                            ? 1u
                            : 3u;
    tile = yt2_picture_data(combat->pictures, 9u, arrow);
    if (tile != NULL) {
        (void)yt2_surface_blit_transparent(surface, 116, 72, tile,
                                           group->width, group->height,
                                           0xFFu);
    }
}

/*
 * Transport-info modal (fn_19299 wait loop + sub_19831 dest pick):
 * ESC closes; a left click picks a destination cell on the
 * linguistics-sized map grid (dims by party mean navigation).
 * Visited/enemy/door cells buzz (door 6/7 also paint the illusion
 * receipt); a legal cell travels (counter++, relocate).
 */
static int combat_transport_info_click(yt2_combat *combat, int x, int y,
                                       int right,
                                       yt2_room_present_fn present,
                                       void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int dim_x;
    unsigned int dim_y;
    int origin_x;
    int origin_y;
    int cell_x;
    int cell_y;
    int dest_x;
    int dest_y;
    yt2_character *member;
    unsigned int slot;

    if (right || combat->member_page_member == 0u ||
        combat->member_page_member > 4u) {
        return YT2_STATUS_OK;
    }
    slot = party->assigned[combat->member_page_member - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return YT2_STATUS_OK;
    }
    member = &party->roster[slot - 1u];
    combat_transport_grid_dims(party, &dim_x, &dim_y, &origin_x, &origin_y);
    if (x < origin_x || y < origin_y) {
        return YT2_STATUS_OK;
    }
    cell_x = ((x - origin_x) >> 3) + 1;
    cell_y = ((y - origin_y) >> 3) + 1;
    if (cell_x < 1 || cell_y < 1 || (unsigned int)cell_x > dim_x ||
        (unsigned int)cell_y > dim_y) {
        return YT2_STATUS_OK;
    }
    dest_x = (int)party->x - (int)((dim_x - 1u) >> 1) + (cell_x - 1);
    dest_y = (int)party->y - (int)((dim_y - 1u) >> 1) + (cell_y - 1);
    if (dest_x < 0 || dest_y < 0 ||
        !yt2_room_visited_at(combat->room, (unsigned int)dest_x,
                             (unsigned int)dest_y)) {
        combat_sfx(combat, 3u);
        return yt2_combat_repaint(combat, present, context);
    }
    {
        unsigned int door_code = yt2_room_door_check(
            combat->room, (unsigned int)dest_x, (unsigned int)dest_y, NULL);

        if (door_code == 6u || door_code == 7u) {
            chest_set_side_panel(combat, "THAT IS AN",
                                 CHEST_SIDE_PANEL_COLOR, "ILLUSION.",
                                 CHEST_SIDE_PANEL_COLOR, NULL, 0u);
            combat_sfx(combat, 3u);
            return yt2_combat_repaint(combat, present, context);
        }
    }
    if (yt2_room_tile_blocked(combat->room, dest_x, dest_y, 1)) {
        combat_sfx(combat, 3u);
        return yt2_combat_repaint(combat, present, context);
    }
    party->x = (uint16_t)dest_x;
    party->y = (uint16_t)dest_y;
    member->transport[combat->transport_info_index]++;
    combat->transport_info_open = 0;
    yt2_room_relocate(combat->room);
    /* loc_19544 modal tail: fn_10BF6 relocate pairs fn_1203A. */
    yt2_room_probe_neighbours(combat->room);
    combat_dialogue_save_party(combat);
    return yt2_combat_repaint(combat, present, context);
}

static int combat_transport_info_close(yt2_combat *combat,
                                       yt2_room_present_fn present,
                                       void *context)
{
    combat->transport_info_open = 0;
    return yt2_combat_repaint(combat, present, context);
}

/* fn_0171C stairs-completion show (runs only with quest
   flags 105, 106 and 107 all set; see the trigger in
   combat_stairs_attempt): scripted pic/text sequence before
   the fn_01488 cards. Music 20 fails to load in B1 too, so
   the show is silent until credits. */
static void combat_stairs_blit(yt2_combat *combat, unsigned int groupno,
                               unsigned int picid, int x, int y,
                               int transparent)
{
    const yt2_picture_group *group =
        yt2_pictures_group(combat->pictures, groupno);
    const uint8_t *pic =
        yt2_picture_data(combat->pictures, groupno, picid);

    if (group == NULL || pic == NULL) {
        return;
    }
    if (transparent) {
        yt2_surface_blit_transparent(combat->surface, x, y, pic,
                                     group->width, group->height, 0xFFu);
    } else {
        yt2_surface_blit(combat->surface, x, y, pic, group->width,
                         group->height);
    }
}

static void combat_stairs_text(yt2_combat *combat,
                               const char *const *lines,
                               unsigned int count, int x, int y,
                               uint8_t body, uint8_t shadow)
{
    for (unsigned int i = 0u; i < count; i++) {
        yt2_text_draw(combat->surface, x, y, lines[i], shadow);
        yt2_text_draw(combat->surface, x - 1, y - 1, lines[i], body);
        y += 6;
    }
}

/* fn_PaletteFade DAC writes for the stairs show: copies one
   entry range into the presenter palette override and presents. */
static void stairs_dac_write(yt2_combat *combat,
                             yt2_room_present_fn present, void *context,
                             unsigned int first, unsigned int count,
                             const uint8_t *src)
{
    memcpy(combat->palette_override.rgb + (size_t)first * 3u,
           src + (size_t)first * 3u, (size_t)count * 3u);
    if (present != NULL) {
        present(context);
    }
}

/* Mode 0/3: decrement the shadow range toward black per pass. */
static void stairs_fade_down(yt2_combat *combat,
                             yt2_room_present_fn present, void *context,
                             uint8_t *shadow, unsigned int first,
                             unsigned int count, unsigned int passes,
                             int show_first)
{
    if (show_first) {
        stairs_dac_write(combat, present, context, first, count, shadow);
    }
    for (unsigned int pass = 0u; pass < passes; pass++) {
        int changed = 0;

        for (unsigned int i = first * 3u; i < (first + count) * 3u; i++) {
            if (shadow[i] > 0u) {
                shadow[i]--;
                changed = 1;
            }
        }
        if (!changed) {
            break; /* B1 exits without a DAC write */
        }
        stairs_dac_write(combat, present, context, first, count, shadow);
    }
}

/* Mode 1: fade in to the target table from (target-0x3F), one
   step per pass; wrapped (negative-delta) bytes stay at DAC 0,
   a B1 quirk kept verbatim. */
static void stairs_fade_mode1(yt2_combat *combat,
                              yt2_room_present_fn present, void *context,
                              const uint8_t *target, uint8_t *grey,
                              uint8_t *out, unsigned int first,
                              unsigned int count, unsigned int passes)
{
    memset(out, 0, 768u);
    for (unsigned int i = first * 3u; i < (first + count) * 3u; i++) {
        grey[i] = (uint8_t)(target[i] - 0x3Fu);
    }
    for (unsigned int pass = 0u; pass < passes; pass++) {
        for (unsigned int i = first * 3u; i < (first + count) * 3u; i++) {
            if ((grey[i] & 0x80u) != 0u || grey[i] != target[i]) {
                grey[i]++;
                if ((grey[i] & 0x80u) == 0u) {
                    out[i] = grey[i];
                }
            }
        }
        stairs_dac_write(combat, present, context, first, count, out);
    }
}

/* Mode 5: step the grey work buffer toward the target table. */
static void stairs_fade_mode5(yt2_combat *combat,
                              yt2_room_present_fn present, void *context,
                              const uint8_t *target, uint8_t *grey,
                              unsigned int first, unsigned int count,
                              unsigned int passes)
{
    for (unsigned int pass = 0u; pass < passes; pass++) {
        for (unsigned int i = first * 3u; i < (first + count) * 3u; i++) {
            if (grey[i] != target[i]) {
                grey[i]--;
            }
        }
        stairs_dac_write(combat, present, context, first, count, grey);
    }
}

/* Stairs-show delay (fn_DelayTicks under the INT 1Ch tick
   handler): tick the room per tick so rotation (5 ticks) and
   sky (91 ticks) animations fire during the wait, gated by
   room->gates exactly as in explore, then refresh the DAC
   override (both segments) and the target's sky segment
   (the only segment sub_10208/fn_0FE77 write into 4424h).
   The 4124h shadow is never refreshed (the ISR never writes
   it). No presents per tick: the next scheduled present
   carries the refreshed segments. */
static void stairs_delay(yt2_combat *combat, unsigned int ticks,
                         uint8_t *target4424)
{
    yt2_room *room = combat->room;

    for (unsigned int t = 0u; t < ticks; t++) {
        yt2_room_tick(room);
    }
    combat_delay(combat, ticks);
    if (yt2_room_apply_anim_segments(room, &combat->palette_override) ==
        YT2_STATUS_OK && target4424 != NULL) {
        yt2_palette tmp;

        memcpy(tmp.rgb, target4424, sizeof(tmp.rgb));
        if (yt2_room_apply_anim_segments(room, &tmp) == YT2_STATUS_OK) {
            memcpy(target4424 + 0xE0u * 3u, tmp.rgb + 0xE0u * 3u, 96u);
        }
    }
}

static void combat_stairs_show(yt2_combat *combat,
                               yt2_room_present_fn present, void *context)
{
    static const char *const text1[2] = {
        "UPON SEARCHING THE QUARTZ CHAMBER, YOU FIND A",
        "TATTERED PIECE OF PARCHMENT LYING INSIDE."
    };
    static const char *const text2[12] = {
        "PALTIVAR-", "", "AFTER READING THIS MAGICAL",
        "PARCHMENT, YOU WILL BE ", "TELEPORTED TO YENDOR, WHERE",
        "WE CAN PLAN YOUR VENGEANCE", "AGAINST ZAMORA AND THE SOCIETY.",
        "", "YOUR FAITHFUL FOLLOWERS", "            -SIMECH",
        "            -CYRIL", "            -IRUDON"
    };
    static const char *const text3[10] = {
        "AFTER DROPPING THE PARCHMENT", "TO THE FLOOR OF THE QUARTZ",
        "CHAMBER, YOU ARE IMMEDIATELY", "TELEPORTED TO YENDOR.  JUDGING",
        "BY YOUR SURROUNDINGS, YOU REALIZE",
        "     THAT YOU HAVE ARRIVED JUST",
        "        OUTSIDE OF THE ATHANEUM.",
        "        YOU GATHER YOUR WITS, AND",
        "        QUICKLY HEAD INSIDE TO", "        SPEAK WITH ZAMORA."
    };
    static const char *const text4[6] = {
        "ONCE INSIDE, YOU EXPLAIN TO ZAMORA HOW YOU ATTEMPTED",
        "TO STOP THE EVIL MAGIC USERS FROM SUMMONING PALTIVAR.",
        "BUT IT WAS ALREADY TOO LATE.  AT SOME POINT IN THE",
        "FUTURE, A VOLCANO WILL ERUPT, AND FILL THE QUARTZ",
        "FORTRESS, THUS ACTIVATING THE CHAMBER.  WHEN THIS",
        "HAPPENS, PALTIVAR WILL BE FREE."
    };
    static const char *const text5[3] = {
        "\"THE NEWS YOU BRING IS QUITE DISTURBING. AND",
        "ALTHOUGH THE APPEARANCE OF PALTIVAR IS IMMINENT,",
        "THERE IS A MORE URGENT MATTER AT HAND...IN THAINE.\""
    };
    yt2_room *room = combat->room;
    uint8_t shadow[768];
    uint8_t target4424[768];
    uint8_t grey[768];
    uint8_t outbuf[768];

    /* DAC shadow (4124h) = current room palette at full level;
       the override routes every show present through it. */
    {
        unsigned int saved_fade = room->fade_level;

        room->fade_level = 63u;
        if (yt2_room_palette(room, &combat->palette_override) !=
            YT2_STATUS_OK) {
            room->fade_level = saved_fade;
            return;
        }
        room->fade_level = saved_fade;
    }
    memcpy(shadow, combat->palette_override.rgb, sizeof(shadow));
    /* 4424h target = raw palette record 0 as FileRead left it;
       the rotation/sky derivation lives only in the 4124h
       shadow (fn_0171C reads the target register directly). */
    {
        const yt2_palette *rec0 =
            yt2_world_palette(combat->world, 0u);

        if (rec0 != NULL) {
            memcpy(target4424, rec0->rgb, sizeof(target4424));
        } else {
            memcpy(target4424, shadow, sizeof(target4424));
        }
    }
    combat->palette_override_on = 1;
    room->f5062 |= 0x0800u;
    room->gates |= YT2_ROOM_GATE_A;
    stairs_delay(combat, 10u, target4424);
    combat_stairs_blit(combat, 0u, 7u, 1, 1, 0);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 40u, target4424);
    combat_stairs_text(combat, text1, 2u, 24, 13, 0x89u, 0x83u);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 100u, target4424);
    /* sub_01A72 wipe: pic 7 redrawn each step, then pic 8 in
       mode 4 (fn_19E12 loc_19F0A): transparent (0FFh skipped),
       source rows 1.., cols 1..318, 1+3i rows to dest rows
       198-3i..198 (bottom row fixed), 65 steps. */
    {
        const yt2_picture_group *group8 =
            yt2_pictures_group(combat->pictures, 0u);
        const uint8_t *pic8 =
            yt2_picture_data(combat->pictures, 0u, 8u);

        for (unsigned int i = 0u; i < 65u; i++) {
            combat_stairs_blit(combat, 0u, 7u, 1, 1, 0);
            if (group8 != NULL && pic8 != NULL) {
                unsigned int rows = 1u + 3u * i;
                int top = 198 - (int)i * 3;

                for (unsigned int r = 0u; r < rows; r++) {
                    const uint8_t *src = pic8 +
                        (size_t)(1u + r) * group8->width + 1u;
                    uint8_t *dst = combat->surface->pixels +
                        (size_t)(top + (int)r) *
                            combat->surface->stride + 1u;

                    for (unsigned int c = 0u; c < 318u; c++) {
                        if (src[c] != 0xFFu) {
                            dst[c] = src[c];
                        }
                    }
                }
            }
            if (present != NULL) {
                present(context);
            }
            stairs_delay(combat, 3u, target4424);
        }
    }
    /* PaletteFade mode 0: entries 0-112 down 20 passes (dim). */
    stairs_fade_down(combat, present, context, shadow, 0u, 113u, 20u, 1);
    combat_stairs_text(combat, text2, 12u, 62, 46, 0x89u, 0x83u);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 300u, target4424);
    combat_sfx(combat, 10u);
    room->gates &= (uint16_t)~YT2_ROOM_GATE_ROTATION;
    /* sub_01BCA grey flash: DAC all entries to 0x3F (255). */
    memset(grey, 0x3Fu, sizeof(grey));
    stairs_dac_write(combat, present, context, 0u, 255u, grey);
    room->party->scene = 0x1E0u;
    yt2_room_sky_select(room);
    /* fn_0FE77 installs the static sky window into the target
       segment without a DAC write (zero-tick refresh). */
    stairs_delay(combat, 0u, target4424);
    combat_stairs_blit(combat, 0u, 9u, 1, 1, 0);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 20u, target4424);
    /* PaletteFade mode 5: grey work buffer down to target. */
    stairs_fade_mode5(combat, present, context, target4424, grey,
                      0u, 255u, 63u);
    stairs_delay(combat, 40u, target4424);
    combat_stairs_text(combat, text3, 10u, 112, 8, 0x89u, 0x83u);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 350u, target4424);
    room->f5062 &= (uint16_t)~0x0800u;
    stairs_fade_down(combat, present, context, shadow, 0u, 256u, 63u, 1);
    combat_stairs_blit(combat, 0u, 0x0Au, 1, 1, 0);
    combat_stairs_blit(combat, 6u, 0x21u, 124, 42, 1);
    if (present != NULL) {
        present(context);
    }
    stairs_fade_mode1(combat, present, context, target4424, grey, outbuf,
                      0u, 256u, 63u);
    room->gates |= YT2_ROOM_GATE_ROTATION;
    stairs_delay(combat, 40u, target4424);
    room->f5062 |= 0x0800u;
    /* text4 is drawn straight to the VGA segment: visible for
       the 350-tick delay, then erased by the WorkSeg flush
       (2182) before text5. Snapshot the text rows so the flush
       can restore the pic10+pic21 base exactly. */
    {
        uint8_t saved[38u * 320u];
        unsigned int stride = combat->surface->stride;

        for (unsigned int r = 0u; r < 38u; r++) {
            memcpy(saved + (size_t)r * stride,
                   combat->surface->pixels +
                       (size_t)(7u + r) * stride,
                   stride);
        }
        combat_stairs_text(combat, text4, 6u, 6, 8, 0x89u, 0x83u);
        if (present != NULL) {
            present(context);
        }
        stairs_delay(combat, 350u, target4424);
        for (unsigned int r = 0u; r < 38u; r++) {
            memcpy(combat->surface->pixels +
                       (size_t)(7u + r) * stride,
                   saved + (size_t)r * stride, stride);
        }
        if (present != NULL) {
            present(context);
        }
    }
    combat_stairs_text(combat, text5, 3u, 8, 181, 0x79u, 0x73u);
    stairs_delay(combat, 20u, target4424); /* sub_01BBA sound-idle wait (approx) */
    /* sub_01AEE: 14 frames of pics 0x22+ at (124,42). */
    for (unsigned int i = 0u; i < 14u; i++) {
        combat_stairs_blit(combat, 6u, 0x22u + i, 124, 42, 1);
        if (present != NULL) {
            present(context);
        }
        stairs_delay(combat, 2u, target4424);
    }
    /* sub_01B28: sound waits around SFX 71/72. */
    stairs_delay(combat, 10u, target4424);
    combat_sfx(combat, 71u);
    stairs_delay(combat, 10u, target4424);
    combat_sfx(combat, 72u);
    stairs_delay(combat, 100u, target4424);
    stairs_fade_down(combat, present, context, shadow, 0u, 256u, 63u, 1);
    memset(combat->surface->pixels, 0,
           (size_t)combat->surface->height * combat->surface->stride);
    combat_stairs_blit(combat, 1u, 0x64u, 57, 49, 0);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 30u, target4424);
    stairs_fade_mode1(combat, present, context, target4424, grey, outbuf,
                      0u, 256u, 63u);
    room->gates |= YT2_ROOM_GATE_ROTATION;
    stairs_delay(combat, 50u, target4424);
    stairs_fade_down(combat, present, context, shadow, 0u, 256u, 63u, 1);
    /* Palette record 4 into the 4424h target buffer (fn_1821A). */
    {
        const yt2_palette *rec4 =
            yt2_world_palette(combat->world, 4u);

        if (rec4 != NULL) {
            memcpy(target4424, rec4->rgb, sizeof(target4424));
        }
    }
    stairs_fade_down(combat, present, context, shadow, 0u, 256u, 63u, 1);
    combat_stairs_blit(combat, 0u, 0x0Bu, 1, 1, 0);
    if (present != NULL) {
        present(context);
    }
    stairs_delay(combat, 10u, target4424);
    /* Chunk fades to record 4: entries 0-63, 64-111, 111-254. */
    stairs_fade_mode1(combat, present, context, target4424, grey, outbuf,
                      0u, 64u, 63u);
    stairs_delay(combat, 30u, target4424);
    stairs_fade_mode1(combat, present, context, target4424, grey, outbuf,
                      64u, 48u, 63u);
    stairs_delay(combat, 30u, target4424);
    stairs_fade_mode1(combat, present, context, target4424, grey, outbuf,
                      111u, 144u, 63u);
    stairs_delay(combat, 100u, target4424);
    stairs_fade_down(combat, present, context, shadow, 0u, 256u, 63u, 1);
    combat->palette_override_on = 0;
}

static int combat_stairs_attempt(yt2_combat *combat, unsigned int found,
                                 int *paint,
                                 yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;

    combat->chest_v5560 = found == 2u ? 0x6ED6u : 0x6EEEu;
    /* loc_00585/loc_00593: the show runs only when quest flags
       105, 106 AND 107 are all set; any clear turns the party
       away with the NOT YET READY lines. */
    if (!(yt2_party_quest_test(party, 105u) &&
          yt2_party_quest_test(party, 106u) &&
          yt2_party_quest_test(party, 107u))) {
        chest_set_side_panel(combat, "YOU ARE NOT", CHEST_SIDE_PANEL_COLOR,
                             "YET READY!", CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        *paint = 1;
        return YT2_STATUS_OK;
    }
    chest_bump_view(combat, 0);
    /* loc_00593 head: MusicStop + SFX 5, then the fn_0171C show
       before the fn_01488 cards (cursor hidden via stairs_show). */
    combat_sfx(combat, 5u);
    party->sound_state &= (uint16_t)~0x02u;
    combat->stairs_show = 1;
    combat_stairs_show(combat, present, context);
    /* fn_01488 head: pic 5 over black, palette record 3 into
       the target, then entries 64-127 fade in 63 interleaved
       single passes (16 @64, 48 @80) off a target-63 work
       buffer. The wait-key gates around the fade are dropped
       (no frames either way); the override then stays at the
       faded record-3 palette for every card. */
    {
        const yt2_palette *rec3 =
            yt2_world_palette(combat->world, 3u);
        uint8_t grey[768];
        uint8_t out[768];

        memset(combat->palette_override.rgb, 0,
               sizeof(combat->palette_override.rgb));
        combat->palette_override_on = 1;
        combat_stairs_blit(combat, 0u, 5u, 1, 1, 0);
        if (present != NULL) {
            present(context);
        }
        if (rec3 != NULL) {
            static const unsigned int chunk_first[2] = {64u, 80u};
            static const unsigned int chunk_count[2] = {16u, 48u};

            memset(out, 0, sizeof(out));
            for (unsigned int i = 0u; i < 768u; i++) {
                grey[i] = (uint8_t)(rec3->rgb[i] - 0x3Fu);
            }
            for (unsigned int iter = 0u; iter < 63u; iter++) {
                for (unsigned int c = 0u; c < 2u; c++) {
                    unsigned int first = chunk_first[c];
                    unsigned int count = chunk_count[c];

                    for (unsigned int i = first * 3u;
                         i < (first + count) * 3u; i++) {
                        if ((grey[i] & 0x80u) != 0u ||
                            grey[i] != rec3->rgb[i]) {
                            grey[i]++;
                            if ((grey[i] & 0x80u) == 0u) {
                                out[i] = grey[i];
                            }
                        }
                    }
                    stairs_dac_write(combat, present, context,
                                     first, count, out);
                }
            }
        }
    }
    /* fn_01488 credits music 1 under the cards. */
    party->sound_state |= 0x03u;
    party->music_id = 1u;
    combat->stairs_card = 0u;
    *paint = 1;
    return YT2_STATUS_OK;
}

/* SPACE search without the present (shared by the key and the
   viewport right-click, which share loc_003F3). Sets *paint when
   the screen changed. */
static int chest_search_action(yt2_combat *combat, int *paint,
                               yt2_room_present_fn present, void *context)
{
    uint16_t w1 = 0u;
    uint16_t w2 = 0u;
    unsigned int found = chest_search(combat, &w1, &w2);

    /* Every search paints the side panel, consuming a pending award
       (B1's 0x100 clear inside the search/chest paints). */
    combat->award_pending = 0;
    *paint = 0;
    if (found == 0u) {
        combat->chest_side_panel_compass = 1u;
        chest_set_side_panel(combat, CHEST_TEXT_NOTHING, CHEST_SIDE_PANEL_COLOR,
                       NULL, 0u, NULL, 0u);
        *paint = 1;
        return YT2_STATUS_OK;
    }
    if ((w1 & 0x8000u) == 0u) {
        if ((w1 & 0x2000u) != 0u && combat->world != NULL &&
            combat->room->party != NULL) {
            /* loc_0049A: transfer (fn_0A4B6). */
            return combat_transfer_attempt(combat, w2, paint);
        }
        if ((w1 & 0x1000u) != 0u && combat->world != NULL &&
            combat->room->party != NULL &&
            combat_dialogue_try_open(combat, w2, paint)) {
            return YT2_STATUS_OK;
        }
        if ((w1 & 0x0400u) != 0u && w2 == 1u && combat->room->party != NULL) {
            /* loc_0054B: stairs to the credits interlude. */
            return combat_stairs_attempt(combat, found, paint, present,
                                         context);
        }
        return YT2_STATUS_OK;
    }
    if (chest_load(combat, w2) != YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    /* fn_0795E entry: v_5560 follows v_50CC (search hit
       cell: 1 = party, 2 = faced). */
    combat->chest_v5560 = (found == 1u) ? 0x6EEEu : 0x6ED6u;
    chest_search_hit(combat);
    *paint = 1;
    return YT2_STATUS_OK;
}

int yt2_combat_key(yt2_combat *combat, unsigned int ascii,
                   yt2_room_present_fn present, void *context)
{
    yt2_room *room;
    unsigned int a;
    int status;

    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    room = combat->room;
    combat->member_page = 0;
    if (combat->scout_active) {
        /* sub_1B869 WaitKey tail: any key restores the viewpoint. */
        combat_scout_restore(combat, present, context);
        return YT2_STATUS_OK;
    }
    if (combat->password_target_open) {
        return combat_password_target_key(combat, ascii, present, context);
    }
    if (combat->temple_choice_open) {
        return combat_temple_choice_key(combat, ascii, present, context);
    }
    if (combat->spell_choice_open) {
        return combat_spell_choice_key(combat, ascii, present, context);
    }
    if (combat->lore_open) {
        return combat_lore_advance(combat, ascii == 0x1Bu, present,
                                   context);
    }
    if (combat->sheet_open != 0u) {
        /* The sheet owns input (B1's loc_096C0 loop); ESC and C
           close, everything else re-polls. */
        if (ascii == 0x1Bu || ascii == 'C') {
            return combat_sheet_close(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->stairs_show) {
        /* Credits interlude (fn_01488): the first key fades the
           card text colours (entries 224-239) up to record 3
           (mode 4, sub_0170F); the next key fades them down
           (mode 3, sub_01702) and advances. ESC exits to DOS
           (tool_play drains exit_pending). */
        const char *const *lines = NULL;
        unsigned int count = 0u;
        const yt2_palette *rec3 =
            yt2_world_palette(combat->world, 3u);

        if (ascii == 0x1Bu) {
            combat->stairs_show = 0;
            combat->exit_pending = 1;
            combat_dialogue_save_party(combat);
            return yt2_combat_repaint(combat, present, context);
        }
        if (!combat->stairs_card_lit) {
            if (rec3 != NULL) {
                for (unsigned int pass = 0u; pass < 63u; pass++) {
                    int changed = 0;

                    for (unsigned int i = 224u * 3u; i < 240u * 3u; i++) {
                        if (combat->palette_override.rgb[i] <
                            rec3->rgb[i]) {
                            combat->palette_override.rgb[i]++;
                            changed = 1;
                        }
                    }
                    if (!changed) {
                        break;
                    }
                    stairs_dac_write(combat, present, context, 224u, 16u,
                                     combat->palette_override.rgb);
                }
            }
            combat->stairs_card_lit = 1u;
            return yt2_combat_repaint(combat, present, context);
        }
        for (unsigned int pass = 0u; pass < 63u; pass++) {
            int changed = 0;

            for (unsigned int i = 224u * 3u; i < 240u * 3u; i++) {
                if (combat->palette_override.rgb[i] > 0u) {
                    combat->palette_override.rgb[i]--;
                    changed = 1;
                }
            }
            if (!changed) {
                break;
            }
            stairs_dac_write(combat, present, context, 224u, 16u,
                             combat->palette_override.rgb);
        }
        combat->stairs_card++;
        combat->stairs_card_lit = 0u;
        if (!yt2_dialogue_stair_card(combat->stairs_card, &lines, &count)) {
            combat->stairs_show = 0;
            combat->exit_pending = 1;
            combat_dialogue_save_party(combat);
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (combat->transfer_open) {
        /* Password editor (fn_0A834 mode 0x2000 input leg). */
        if (ascii == 0x1Bu) {
            combat->transfer_open = 0;
            combat->transfer_pending_id = 0u;
            combat->transfer_dialog = 0u;
            combat->transfer_len = 0u;
            combat->transfer_text[0] = '\0';
            return yt2_combat_repaint(combat, present, context);
        }
        if (ascii == 0x0Du) {
            return combat_transfer_submit(combat, present, context);
        }
        if (ascii == 0x08u) {
            if (combat->transfer_len == 0u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            combat->transfer_len--;
            combat->transfer_text[combat->transfer_len] = '\0';
            return yt2_combat_repaint(combat, present, context);
        }
        if (ascii >= 0x20u && ascii <= 0x7Fu) {
            if (combat->transfer_len >= 12u) {
                combat_sfx(combat, 3u);
                return YT2_STATUS_OK;
            }
            combat->transfer_text[combat->transfer_len++] = (char)ascii;
            combat->transfer_text[combat->transfer_len] = '\0';
            return yt2_combat_repaint(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->transport_info_open) {
        /* fn_19299 wait loop: ESC dismisses, other keys ignored. */
        if (ascii == 0x1Bu) {
            return combat_transport_info_close(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->dialogue_picker_open && ascii == 0x1Bu) {
        /* fn_0A834 picker ESC cancels in every context. */
        return combat_dialogue_picker_cancel(combat, present, context);
    }
    if (combat->cast_open) {
        /* The cast menu owns input (fn_0DE48 loop). */
        return combat_cast_key(combat, ascii, present, context);
    }
    if (combat->dialogue_open && combat->pack_open == 0u &&
        !combat->dialogue_object) {
        /* The dialogue modal owns input (fn_07C4A loop); a pack or
           chest-object modal opened over it owns input instead. */
        return combat_dialogue_key(combat, ascii, present, context);
    }
    if (combat->pack_open != 0u) {
        /* The pack UI owns input (B1 fn_08763): P closes, 1-4 member
           pages, M maps at tier, SPACE runs modes, ESC buzzes a
           carried cursor or undoes a sell; other keys re-poll. */
        if (ascii == 'P') {
            return combat_pack_close(combat, 0u, present, context);
        }
        if (ascii >= '1' && ascii <= '4') {
            /* Member stats over the pack (B1 loc_08C81). */
            return combat_member_page(combat,
                                      (unsigned int)(ascii - '1') + 1u, 4u,
                                      present, context, 1);
        }
        if (ascii == 0x1Bu && combat->sell_journal_valid &&
            combat->chest_cursor == 0u) {
            /* Sell undo (loc_0E1CF-family at 12047): restore the
               carried trio, debit the gold, restage the receipt. */
            const uint8_t *def = NULL;
            uint8_t staged[4];
            unsigned int asi = combat->pack_current;
            yt2_character *member = NULL;

            combat->sell_journal_valid = 0;
            combat_cast_bcd_set(
                combat->room->party->gold,
                combat_cast_bcd_value(combat->room->party->gold) -
                    combat->sell_journal_price);
            combat->chest_carried =
                (uint16_t)combat->sell_journal_id;
            combat->chest_carried_count =
                (uint16_t)combat->sell_journal_count;
            combat->chest_carried_weight =
                (uint16_t)combat->sell_journal_weight;
            combat->paperdoll.carried = combat->chest_carried;
            combat->paperdoll.carried_count = combat->chest_carried_count;
            combat->paperdoll.carried_weight =
                combat->chest_carried_weight;
            if (combat_item(combat, combat->chest_carried, &def, NULL) ==
                    YT2_STATUS_OK &&
                def != NULL) {
                combat->chest_cursor = chest_def_icon(def);
                combat->paperdoll.cursor = combat->chest_cursor;
                /* The undo restages the def weight (loc_08CE5:
                   [bx+0Ah] into v_40E4), not the journal's weight. */
                combat->chest_carried_weight = chest_def_weight(def);
                combat->paperdoll.carried_weight =
                    combat->chest_carried_weight;
            }
            if (asi >= 1u && asi <= YT2_PARTY_ASSIGNED_MAX &&
                combat->room->party->assigned[asi - 1u] != 0u) {
                member = &combat->room->party
                              ->roster[combat->room->party
                                           ->assigned[asi - 1u] -
                                       1u];
            }
            combat_cast_bcd_set(staged, combat->sell_journal_price);
            combat_item_receipt(combat, combat->chest_carried, 0u, member,
                                staged);
            combat_dialogue_save_party(combat);
            if (present != NULL) {
                present(context);
            }
            return YT2_STATUS_OK;
        }
        if (ascii == 0x1Bu && combat->chest_cursor != 0u) {
            combat_sfx(combat, 3u);
            return YT2_STATUS_OK;
        }
        if (ascii == ' ' && combat->dialogue_pack_mode != 0u &&
            combat->chest_carried != 0u) {
            /* SPACEBAR sell/enhance/repair (loc_08C97 modes). */
            return combat_pack_spacebar(combat, present, context);
        }
        if (ascii == 'M' &&
            (room->party->explore_flags & 0x0200u) != 0u) {
            /* loc_08C5A: mapping tier >= 0x3C (mean bit 0x200)
               synthesizes item 30 (the map) through the loc_08A7A
               divert; below the tier the key re-polls. */
            combat_pack_use_dispatch(combat, combat->pack_current, 30u,
                                     present, context);
            return YT2_STATUS_OK;
        }
        return YT2_STATUS_OK;
    }
    if ((room->f5064 & 0x1000u) != 0u) {
        /* The modal owns input (B1's fn_073E3 loop replaces the
           formal loop); rounds wait. Packs and stats paint
           through (B1 loc_07475/loc_07489). */
        if (combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        if (combat->chest_open) {
            if (ascii == 'P') {
                return combat_pack_open(combat, 0u, present, context);
            }
            if (ascii >= '1' && ascii <= '4') {
                return combat_member_page(
                    combat, (unsigned int)(ascii - '1') + 1u, 4u,
                    present, context, 1);
            }
            return YT2_STATUS_OK;
        }
        if (ascii >= '1' && ascii <= '4') {
            /* Member stats (fn_16044 key path): pure inspect, the
               queue and its pick roll are untouched, no repaint. */
            return combat_member_page(combat,
                                      (unsigned int)(ascii - '1') + 1u, 4u,
                                      present, context, 1);
        }
        if (ascii == 'P') {
            /* Pack UI (loc_068C3). */
            return combat_pack_open(combat, 0u, present, context);
        }
        if (ascii == 'C') {
            /* Cast UI (loc_0687D). */
            return combat_cast_open(combat, present, context);
        }
        /* 'T' in formal is a non-verb: loc_06552 repolls silently
           (the loc_19C34 buzz belongs to the fn_19B42 item-use
           path, not the keyboard dispatch).  It falls through to
           combat_formal_key like other non-verbs. */
        combat_formal_key(combat, ascii, present, context);
        if (combat->queue_count == 0u &&
            (room->f5064 & 0x1000u) != 0u) {
            /* Round end: wait on the last next-hero frame (B1 does
               not repaint here); a bare-portrait repaint would
               wipe the current-member border. Victory disengaged
               above and still repaints below. */
            status = YT2_STATUS_OK;
        } else {
            status = yt2_combat_repaint(combat, present, context);
        }
    } else if (ascii == 'S') {
        /* The modal owns input (B1's fn_073E3 loop); rounds wait. */
        if (combat->chest_open || combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        for (a = 0u; a < 4u; a++) {
            combat->award[a][0] = 0u;
            combat->award[a][1] = 0u;
            combat->award[a][2] = 0u;
            combat->award[a][3] = 0u;
        }
        room->f5062 |= 0x100u;
        combat_shoot_round(combat, present, context);
        room->f5062 &= (uint16_t)~0x100u;
        combat_finish_award(combat);
        status = yt2_combat_repaint(combat, present, context);
    } else if (ascii == 'A') {
        return YT2_STATUS_OK;
    } else if (ascii == 'T') {
        /* Hourglass key (tbl dispatch): formal buzz, else receipt. */
        if (combat->chest_open || combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        combat_item_use(combat, 1u, 7u, present, context);
        return YT2_STATUS_OK;
    } else if (ascii == 'K') {
        /* Keyring key (tbl dispatch): item 47 through fn_19B42. */
        if (combat->chest_open || combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        combat_item_use(combat, 1u, 0x2Fu, present, context);
        return YT2_STATUS_OK;
    } else if (ascii == 'C') {
        if (combat->chest_open || combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        /* Cast UI (loc_00758). */
        return combat_cast_open(combat, present, context);
    } else if (ascii == 'V') {
        /* Version receipt (loc_00809 fn_13E2F): two side-panel
           lines, held like other receipts until the next gather. */
        if (combat->chest_open || combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        chest_set_side_panel(combat, "REGISTERED",
                             CHEST_SIDE_PANEL_COLOR, "VER 2.10",
                             CHEST_SIDE_PANEL_COLOR, NULL, 0u);
        return yt2_combat_repaint(combat, present, context);
    } else if (ascii == 'R') {
        if (combat->chest_open || combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        /* R rest (loc_006FD fn_0E7B2).  The Z key itself is ignored
           (tbl entry loc_00817); ZZZ rests only as the mouse icon. */
        return combat_camp_rest(combat, present, context);
    } else if (ascii == 'F' || ascii == 'B' || ascii == 'L' ||
               ascii == 'R') {
        unsigned int scancode = YT2_ROOM_SCAN_UP;

        if (combat->chest_open || combat->chest_prompt) {
            /* Vanilla repaints explore here (wiping the modal UI
               while the modal stays open); B2 keeps the modal
               painted instead. Unpinned either way. */
            return YT2_STATUS_OK;
        }
        if (ascii == 'B') {
            scancode = YT2_ROOM_SCAN_DOWN;
        } else if (ascii == 'L') {
            scancode = YT2_ROOM_SCAN_LEFT;
        } else if (ascii == 'R') {
            scancode = YT2_ROOM_SCAN_RIGHT;
        }
        status = yt2_room_key(room, combat->surface, scancode, present,
                              context);
        /* fn_09F1C damage arms drain before the formal loop. */
        yt2_combat_cell_drain(combat, present, context);
        if (room->idle_pending) {
            yt2_combat_idle_effects(combat, present, context);
        }
        /* Steps wipe VRAM ink (award/prompt side panels do not repaint). */
        combat->award_pending = 0;
        combat->chest_side_panel_lines = 0u;
        if ((room->f5064 & 0x1000u) != 0u && !combat->death_pending) {
            /* Fresh contact settles in fn_06382 at once (B1 enters
               the formal loop on the engaging step, not the next
               key). */
            yt2_combat_formal_entry(combat, present, context);
            status = yt2_combat_repaint(combat, present, context);
        }
    } else if (ascii == ' ') {
        if (combat->chest_open) {
            chest_close(combat);
            status = yt2_combat_repaint(combat, present, context);
        } else if (!combat->chest_prompt) {
            int paint = 0;

            status = chest_search_action(combat, &paint, present, context);
            if (status == YT2_STATUS_OK && paint) {
                status = yt2_combat_repaint(combat, present, context);
            }
        } else {
            return YT2_STATUS_OK;
        }
    } else if (ascii == 0x1Bu || ascii == 'N') {
        if (combat->chest_prompt) {
            /* fn_0795E cancel (ax 0): VGA wipe, back to explore. */
            combat->chest_prompt = 0;
            combat->chest_side_panel_lines = 0u;
            combat->chest_compass_fresh = 1u;
            status = yt2_combat_repaint(combat, present, context);
        } else {
            return YT2_STATUS_OK;
        }
    } else if (ascii >= '1' && ascii <= '4') {
        /* Member stats (fn_16044 key path, B1 loc_07489 over
           the open chest; the prompt ignores them). */
        if (combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        status = combat_member_page(combat,
                                    (unsigned int)(ascii - '1') + 1u, 4u,
                                    present, context, 1);
    } else if (ascii == 'P') {
        /* Pack UI (loc_0061C, B1 loc_07475 over the open
           chest; the prompt ignores it). */
        if (combat->chest_prompt) {
            return YT2_STATUS_OK;
        }
        status = combat_pack_open(combat, 0u, present, context);
    } else {
        return YT2_STATUS_ERROR;
    }
    if (status == YT2_STATUS_OK && combat->save != NULL &&
        combat->save->bytes != NULL) {
        yt2_party_write(combat->save->bytes + YT2_SAVE_PARTY_OFFSET,
                        YT2_SAVE_PARTY_SIZE, room->party);
    }
    return status;
}

int yt2_combat_fkey(yt2_combat *combat, unsigned int number,
                    yt2_room_present_fn present, void *context)
{
    int was_open;
    int was_prompt;

    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    combat->member_page = 0;
    if (number == 0u || number > 4u) {
        return YT2_STATUS_ERROR;
    }
    if (combat->dialogue_picker_open) {
        unsigned int slot = combat->room->party != NULL
                                ? combat->room->party->assigned[number - 1u]
                                : 0u;

        if (slot == 0u) {
            return YT2_STATUS_OK;
        }
        return combat_dialogue_picker_confirm(combat, slot, present,
                                              context);
    }
    if (combat->dialogue_bonus_open) {
        return YT2_STATUS_OK;
    }
    if (combat->cast_open) {
        /* Target pick (sub_0E662 via fn_0A834): F1-F4 pick the
           assigned member as the cast target in either mode. */
        if (combat->cast_target_open) {
            unsigned int slot = combat->room->party != NULL
                                    ? combat->room->party
                                          ->assigned[number - 1u]
                                    : 0u;

            if (slot == 0u) {
                return YT2_STATUS_OK;
            }
            combat->cast_target_open = 0;
            return combat_cast_execute(combat, (int)number - 1, present,
                                       context);
        }
        /* Explore switches caster (loc_0DF4D); formal repolls. */
        if ((combat->room->f5064 & 0x1000u) != 0u) {
            return YT2_STATUS_OK;
        }
        return combat_cast_switch(combat, number, present, context);
    }
    if (combat->dialogue_open && !combat->dialogue_object &&
        combat->pack_open == 0u &&
        (combat->dialogue.type_word & 1u) != 0u &&
        combat->dialogue.state == YT2_DIALOGUE_MENU) {
        /* loc_07FE5: F1-F4 over the dialogue keyword loop. */
        return combat_dialogue_member_key(combat, number, present, context);
    }
    if (combat->sheet_open != 0u) {
        /* The sheet switches members (B1 loc_0978D); empty slots
           re-poll inside the open. */
        return combat_sheet_open(combat, number, present, context);
    }
    if (!combat->chest_prompt || combat->chest_open) {
        /* Stat sheet (fn_09619): explore, formal and the open
           modal; the prompt answers F-keys itself below. */
        return combat_sheet_open(combat, number, present, context);
    }
    was_open = combat->chest_open;
    was_prompt = combat->chest_prompt;
    chest_pick_opener(combat, number);
    if (combat->chest_open == was_open &&
        combat->chest_prompt == was_prompt) {
        /* Unassigned (B1 repolls silently) or unfit (the buzz
           drains at the caller): consumed, nothing painted. */
        return YT2_STATUS_OK;
    }
    if (combat->save != NULL && combat->save->bytes != NULL) {
        yt2_party_write(combat->save->bytes + YT2_SAVE_PARTY_OFFSET,
                        YT2_SAVE_PARTY_SIZE, combat->room->party);
    }
    return yt2_combat_repaint(combat, present, context);
}

/* loc_06706: formal side panel click (target select + status tags).
   The first non-empty engaged record whose id range contains the
   hit wins (1-5 record 1, 6-10 record 2 with -5, 11-15 record 3
   with -10); sub 1 selects the target (v_51BA), subs 2-5 set
   flags 0x40/0x200/0x100/0x80 (the monster turn reads 0x100 and
   0x200 via its 0xF010 test). The v_50FE writes have no reader
   on this path and stay out. The caller repaints. */
static void combat_side_panel_click(yt2_combat *combat, int x, int y)
{
    yt2_room *room = combat->room;
    unsigned int id = chest_hit(formal_side_panel, 15u, x, y);
    int rec = -1;
    unsigned int sub = 0u;

    if (id == 0u) {
        return;
    }
    if (room->near_objects[0].id != 0u && id <= 5u) {
        rec = 0;
        sub = id;
    } else if (room->near_objects[1].id != 0u && id <= 10u) {
        rec = 1;
        sub = id - 5u;
    } else if (room->near_objects[2].id != 0u && id <= 15u) {
        rec = 2;
        sub = id - 10u;
    } else {
        return;
    }
    if (sub == 1u) {
        combat->target = rec;
    } else if (sub == 2u) {
        room->near_objects[rec].flags |= 0x40u;
    } else if (sub == 3u) {
        room->near_objects[rec].flags |= 0x200u;
    } else if (sub == 4u) {
        room->near_objects[rec].flags |= 0x100u;
    } else if (sub == 5u) {
        room->near_objects[rec].flags |= 0x80u;
    }
}

/* Formal clicks (sub_06493 regions, 0x669E). Viewport clicks are
   silent with the cursor empty (fn_0A444 returns at once); the
   quick access grid runs the quick access handler; the icon row verbs A (swords)
   and D (disk, nested menu 0x5E), C (spell cast UI) and ZZZ rest;
   the side panel selects targets; the
   bottom strip opens the member inspect pages (fn_16044). Right
   clicks open the strip member's pack pane or run quick use, and
   otherwise end at the engaged repaint (loc_065EF/fn_135B2).
   Verbs present through the caller. */
static int combat_formal_click(yt2_combat *combat, int x, int y, int right,
                               yt2_room_present_fn present, void *context)
{
    unsigned int hit;

    if (right) {
        unsigned int region = chest_hit(formal_regions, 6u, x, y);

        /* loc_065EF: strip portraits open that member's single pack
           pane (fn_085CA); a valid quick cell runs fn_1789B use.
           Every other formal right-press (invalid quick included)
           ends at the engaged-monster repaint (fn_135B2); the sheet
           and inspect pages are F-key / left-press arms in B1. */
        if (region == 6u) {
            unsigned int member;

            if (yt2_room_portrait_hit(x, y, &member)) {
                return combat_pack_open(combat, member, present, context);
            }
        } else if (region == 2u) {
            yt2_party *party = combat->room->party;
            unsigned int cell = chest_hit(quick_access_cells, 9u, x, y);

            if ((party->explore_flags & 0x1000u) != 0u &&
                cell >= 4u && cell <= 9u &&
                combat->quick_access[cell - 4u].id != 0u &&
                combat->chest_cursor == 0u) {
                const uint8_t *def = NULL;
                const uint8_t *row = NULL;
                unsigned int id = combat->quick_access[cell - 4u].id;

                if (combat_item(combat, id, &def, &row) == YT2_STATUS_OK &&
                    yt2_dialogue_quick_usable(def, row)) {
                    return combat_quick_right(combat, x, y, 0, present,
                                              context);
                }
            }
        }
        return yt2_combat_repaint(combat, present, context);
    }
    hit = chest_hit(formal_regions, 6u, x, y);
    if (hit == 1u) {
        /* Viewport: fn_0A444 (no-cursor ret, dialog-4 confirm or
           locked buzz when held) + fn_135B2 engaged repaint. */
        if (combat->chest_cursor != 0u) {
            (void)combat_try_drop_confirm(combat, present, context);
            return YT2_STATUS_OK;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    if (hit == 2u) {
        unsigned int cell = chest_hit(quick_access_cells, 9u, x, y);

        if (cell == 0u) {
            return YT2_STATUS_OK;
        }
        quick_access_click(combat, cell);
        return YT2_STATUS_OK;
    }
    if (hit == 3u) {
        unsigned int verb = chest_hit(formal_verbs, 4u, x, y);

        if (verb == 1u) {
            combat_formal_key(combat, 'A', present, context);
        } else if (verb == 2u) {
            /* Sun cast (loc_0687D via the spell icon). */
            return combat_cast_open(combat, present, context);
        } else if (verb == 4u) {
            /* Disk: the in-game menu (mask 0x5E formal). Spell/ZZZ
               match B1's formal verbs (unread, kept silent). */
            combat->menu_requested = 1;
            combat->menu_formal = 1;
        }
        return YT2_STATUS_OK;
    }
    if (hit == 4u) {
        combat_side_panel_click(combat, x, y);
        return YT2_STATUS_OK;
    }
    if (hit == 6u) {
        unsigned int member;
        unsigned int cell;

        /* Bottom-strip inspect (fn_16044 via sub_06493). */
        if (yt2_room_strip_hit(x, y, &member, &cell)) {
            combat_member_page(combat, member,
                               cell <= 2u ? 0u : cell - 2u,
                               present, context, 0);
        }
        return YT2_STATUS_OK;
    }
    return YT2_STATUS_OK;
}

/* Explore clicks (main-loop regions, loc_0016B/loc_00368). Arrows
   move (same KeyCode injection as keys, flash included), viewport
   right-click searches, the quick access pane repaints the currency, bow
   fires S, spell cast and ZZZ rest verbs, the message link, strip
   inspect and right-portrait pack all dispatch; the rest is vanilla
   silence (viewport left, empty cursor). Formal combat routes
   through the 0x669E table above. */
/* Quick access open (fn_1755C + fn_1765A): exclusive flags, grid paint,
   silent currency stage; the caller presents stale. */
static void combat_panel_open_quick_access(yt2_combat *combat)
{
    combat->room->party->explore_flags = (uint16_t)(
        (combat->room->party->explore_flags & 0x8FFFu) | 0x1000u);
    quick_access_paint(combat);
    chest_currency_stage(combat);
}

/* Panel bits across the modal / the formal fight (B1 pushes
   explore_flags & 0x7000 on the stack at open/entry and restores
   with and-0xEFFF/or-saved on close/victory). */
static void combat_panel_save_modal(yt2_combat *combat)
{
    combat->panel_saved_modal =
        (uint16_t)(combat->room->party->explore_flags & 0x7000u);
    combat->panel_saved_modal_valid = 1;
}

static void combat_panel_restore_modal(yt2_combat *combat)
{
    if (!combat->panel_saved_modal_valid) {
        return;
    }
    combat->room->party->explore_flags = (uint16_t)(
        (combat->room->party->explore_flags & 0xEFFFu) |
        combat->panel_saved_modal);
    combat->panel_saved_modal_valid = 0;
}

static void combat_panel_save_formal(yt2_combat *combat)
{
    combat->panel_saved_formal =
        (uint16_t)(combat->room->party->explore_flags & 0x7000u);
    combat->panel_saved_formal_valid = 1;
}

static void combat_panel_restore_formal(yt2_combat *combat)
{
    if (!combat->panel_saved_formal_valid) {
        return;
    }
    combat->room->party->explore_flags = (uint16_t)(
        (combat->room->party->explore_flags & 0xEFFFu) |
        combat->panel_saved_formal);
    combat->panel_saved_formal_valid = 0;
}

/* Quick access close (v_50CC=1): map when available, else chapter. */
static void combat_panel_close_quick_access(yt2_combat *combat)
{
    uint16_t flags = (uint16_t)(combat->room->party->explore_flags &
                                0xEFFFu);

    if ((flags & 0x8000u) != 0u) {
        flags |= 0x4000u;
    } else {
        flags |= 0x2000u;
    }
    combat->room->party->explore_flags = flags;
    yt2_combat_panel_paint(combat, combat->surface);
}

/* F5 (B1 path B): QUICK ACCESS<->MAP with the skill, QUICK ACCESS<->CHAPTER else.
   Stale present, never gather. */
int yt2_combat_panel_toggle(yt2_combat *combat,
                            yt2_room_present_fn present, void *context)
{
    uint16_t flags;

    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    if ((combat->room->f5064 & 0x1000u) != 0u) {
        return YT2_STATUS_ERROR;
    }
    flags = combat->room->party->explore_flags;
    if ((flags & 0x8000u) != 0u) {
        if ((flags & 0x4000u) != 0u) {
            combat_panel_open_quick_access(combat);
            chest_side_panel_paint(combat);
        } else {
            combat->room->party->explore_flags =
                (uint16_t)((flags & 0x8FFFu) | 0x4000u);
            yt2_combat_panel_paint(combat, combat->surface);
        }
    } else if ((flags & 0x2000u) != 0u) {
        combat_panel_open_quick_access(combat);
        chest_side_panel_paint(combat);
    } else {
        combat->room->party->explore_flags =
            (uint16_t)((flags & 0x8FFFu) | 0x2000u);
        yt2_combat_panel_paint(combat, combat->surface);
    }
    combat->chest_paint_stale = 1u;
    combat_sfx(combat, 2u);
    if (present != NULL) {
        present(context);
    }
    return YT2_STATUS_OK;
}

static int chest_explore_click(yt2_combat *combat, int x, int y, int right,
                               yt2_room_present_fn present, void *context)
{
    yt2_room *room = combat->room;
    unsigned int hit = chest_hit(chest_regions, 6u, x, y);

    if (right) {
        int paint = 0;
        unsigned int member;

        /* Right-press portrait opens that member's pack (fn_085CA). */
        if (hit == 6u && yt2_room_portrait_hit(x, y, &member)) {
            return combat_pack_open(combat, member, present, context);
        }
        if (hit == 2u) {
            /* Quick-access right-click use (fn_1789B). */
            return combat_quick_right(combat, x, y, 0, present, context);
        }
        if (hit != 1u) {
            return YT2_STATUS_ERROR;
        }
        if (chest_search_action(combat, &paint, present, context) !=
                YT2_STATUS_OK ||
            !paint) {
            return YT2_STATUS_ERROR;
        }
        return YT2_STATUS_OK;
    }
    if (hit == 5u) {
        static const unsigned int scans[6] = {
            YT2_ROOM_SCAN_LEFT, YT2_ROOM_SCAN_UP, YT2_ROOM_SCAN_RIGHT,
            YT2_ROOM_SCAN_STRAFE_LEFT, YT2_ROOM_SCAN_DOWN,
            YT2_ROOM_SCAN_STRAFE_RIGHT
        };
        unsigned int cell = chest_hit(chest_arrows, 6u, x, y);

        if (cell == 0u) {
            return YT2_STATUS_ERROR;
        }
        /* B1 injects the arrow KeyCode (shared flash+step path). */
        if (yt2_room_key(room, combat->surface, scans[cell - 1u],
                         present, context) != YT2_STATUS_OK) {
            return YT2_STATUS_ERROR;
        }
        yt2_combat_cell_drain(combat, present, context);
        if (room->idle_pending) {
            yt2_combat_idle_effects(combat, present, context);
        }
        /* Steps wipe VRAM ink (mirrors the key path). */
        combat->award_pending = 0;
        combat->chest_side_panel_lines = 0u;
        if ((room->f5064 & 0x1000u) != 0u && !combat->death_pending) {
            /* Fresh contact settles in fn_06382 at once. */
            yt2_combat_formal_entry(combat, present, context);
            return yt2_combat_repaint(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (hit == 3u) {
        unsigned int verb = chest_hit(formal_verbs, 4u, x, y);
        unsigned int a;

        if (verb == 1u) {
            /* Bow (loc_0073C): the S round, shared flash. */
            for (a = 0u; a < 4u; a++) {
                combat->award[a][0] = 0u;
                combat->award[a][1] = 0u;
                combat->award[a][2] = 0u;
                combat->award[a][3] = 0u;
            }
            room->f5062 |= 0x100u;
            combat_shoot_round(combat, present, context);
            room->f5062 &= (uint16_t)~0x100u;
            combat_finish_award(combat);
            return YT2_STATUS_OK;
        }
        if (verb == 4u) {
            /* Disk: the in-game menu (loc_005E4, mask 0xFE). */
            combat->menu_requested = 1;
            combat->menu_formal = 0;
            return YT2_STATUS_OK;
        }
        if (verb == 2u) {
            /* Sun cast (loc_00758 via the spell icon). */
            return combat_cast_open(combat, present, context);
        }
        if (verb == 3u) {
            /* ZZZ rest icon (fn_0E7B2). */
            return combat_camp_rest(combat, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (hit == 2u) {
        /* B1 loc_0021F: side-panel-clear head, then quick access open/select/close.
           Everything presents stale (loc_00272 never gathers). */
        uint16_t flags = room->party->explore_flags;
        unsigned int cell;

        chest_fill(combat, 240, 96, 72, 60);
        combat->chest_side_panel_lines = 0u;
        combat->chest_paint_stale = 1u;
        if ((flags & 0x1000u) == 0u) {
            combat_panel_open_quick_access(combat);
            combat_sfx(combat, 2u);
            return YT2_STATUS_OK;
        }
        cell = chest_hit(quick_access_cells, 9u, x, y);
        if (cell >= 1u && cell <= 3u) {
            chest_currency_stage(combat);
            return YT2_STATUS_OK;
        }
        if (cell >= 4u && cell <= 9u &&
            (combat->chest_cursor != 0u ||
             combat->quick_access[cell - 4u].id != 0u)) {
            quick_access_click(combat, cell);
            return YT2_STATUS_OK;
        }
        combat_panel_close_quick_access(combat);
        combat_sfx(combat, 2u);
        return YT2_STATUS_OK;
    }
    if (hit == 6u) {
        unsigned int member;
        unsigned int cell;

        /* Bottom-strip inspect (fn_16044 mouse path). */
        if (!yt2_room_strip_hit(x, y, &member, &cell)) {
            return YT2_STATUS_ERROR;
        }
        return combat_member_page(combat, member,
                                  cell <= 2u ? 0u : cell - 2u,
                                  present, context, 0);
    }
    if (hit == 4u) {
        /* Compass/message link (loc_004FB -> fn_19299): only live
           while the transports page latched f5062 0x1000. */
        unsigned int row;
        unsigned int index = 0u;
        int remaining;
        yt2_character *member;

        /* fn_19299's silent exits (gate off, no such row, spent or
           scene-gated ride) retf with no repaint: the transports
           page stays latched on screen.  The click entry cleared
           member_page; restore it on these exits so the session
           layer's post-click repaint does not wipe the page. */
        if ((room->f5062 & 0x1000u) == 0u) {
            combat->member_page = 1;
            return YT2_STATUS_OK;
        }
        row = chest_hit(chest_message_rows, 5u, x, y);
        if (row < 2u || row > 5u || combat->member_page_member == 0u ||
            combat->member_page_member > 4u) {
            combat->member_page = 1;
            return YT2_STATUS_OK;
        }
        {
            unsigned int slot =
                room->party->assigned[combat->member_page_member - 1u];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                combat->member_page = 1;
                return YT2_STATUS_OK;
            }
            member = &room->party->roster[slot - 1u];
        }
        if (yt2_dialogue_transport_row(member->icon_sel, row, &index) < 0) {
            combat->member_page = 1;
            return YT2_STATUS_OK;
        }
        remaining = yt2_dialogue_transport_remaining(
            index, member->transport[index], room->shade_scene);
        if (remaining < 0) {
            combat->member_page = 1;
            return YT2_STATUS_OK;
        }
        (void)remaining;
        combat->transport_info_open = 1;
        combat->transport_info_index = index;
        return yt2_combat_repaint(combat, present, context);
    }
    if (hit == 1u && combat->chest_cursor != 0u) {
        /* Viewport drop (fn_0A444): dialog-4 confirm. */
        (void)combat_try_drop_confirm(combat, present, context);
        return YT2_STATUS_OK;
    }
    return YT2_STATUS_ERROR;
}

/*
 * Cursor-spell click resolution (fn_0A444): a left click checks
 * drop validity (fn_15A56) and opens the dialog-4 confirm; YES
 * places the created item into the clicked pack cell (fn_1672C
 * verb), chest loot cell (loc_07270 store), or — off-slot — the
 * caster's pack stack-or-first-empty.  NO keeps the cursor
 * armed.  Right-click disarms (B2 deviation; B1 has no dedicated
 * cancel on this path).
 */
static int combat_cursor_click(yt2_combat *combat, int x, int y, int right,
                               yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;

    if (right) {
        combat->cast_cursor_armed = 0;
        combat->cast_cursor_confirm = 0;
        return yt2_combat_repaint(combat, present, context);
    }
    if (combat->cast_cursor_confirm) {
        unsigned int hit = chest_hit(cast_confirm_boxes, 3u, x, y);

        if (hit == 5u) {
            yt2_character *caster = NULL;
            int placed = 0;

            if (combat->cast_last_caster >= 1u &&
                combat->cast_last_caster <= YT2_ROSTER_SLOTS) {
                caster = &party->roster[combat->cast_last_caster - 1u];
            }
            if (combat->cast_cursor_target_kind == 1) {
                /* Pack cell: stage as carried, run the pack verb. */
                const uint8_t *def = NULL;
                const uint8_t *row = NULL;
                unsigned int count = combat->cast_cursor_word != 0u
                                         ? combat->cast_cursor_word
                                         : 1u;

                if (combat_item(combat, combat->cast_cursor_value, &def,
                                &row) == YT2_STATUS_OK && def != NULL) {
                    combat->chest_carried = combat->cast_cursor_value;
                    combat->chest_carried_count = count;
                    combat->chest_cursor = chest_def_icon(def);
                    combat->chest_carried_weight = chest_def_weight(def);
                    placed = pack_pane_click(
                        combat, combat->cast_cursor_target_member,
                        combat->cast_cursor_x, combat->cast_cursor_y);
                    if (!placed) {
                        combat->chest_carried = 0u;
                        combat->chest_carried_count = 0u;
                        combat->chest_cursor = 0u;
                        combat->chest_carried_weight = 0u;
                    }
                }
            } else if (combat->cast_cursor_target_kind == 2) {
                /* Chest loot cell: store into the staging slot. */
                yt2_chest_slot *slot =
                    &combat->chest_staging[combat->cast_cursor_target_cell -
                                           1u];
                unsigned int count = combat->cast_cursor_word != 0u
                                         ? combat->cast_cursor_word
                                         : 1u;

                if (slot->id == 0u) {
                    slot->id = combat->cast_cursor_value;
                    slot->count = count;
                    placed = 1;
                } else if (slot->id == combat->cast_cursor_value) {
                    slot->count = (uint16_t)(slot->count + count);
                    placed = 1;
                }
            } else if (caster != NULL) {
                placed = yt2_dialogue_pack_add(
                    caster, combat->cast_cursor_value,
                    combat->cast_cursor_word != 0u
                        ? combat->cast_cursor_word
                        : 1u);
            }
            if (placed) {
                /* No keyring accrual on placement (B1 accrues only
                   on socketing into item 47, fn_1C09C). */
                combat->cast_cursor_armed = 0;
                combat->cast_cursor_confirm = 0;
                combat->cast_cursor_value = 0u;
                combat->cast_cursor_word = 0u;
                combat_dialogue_save_party(combat);
            } else {
                combat_sfx(combat, 3u);
                combat->cast_cursor_confirm = 0;
            }
        } else if (hit == 7u) {
            combat->cast_cursor_confirm = 0;
        }
        return yt2_combat_repaint(combat, present, context);
    }
    {
        const uint8_t *def = NULL;
        const uint8_t *row = NULL;

        if (combat_item(combat, combat->cast_cursor_value, &def, &row) !=
                YT2_STATUS_OK ||
            !yt2_dialogue_cursor_valid(def)) {
            combat_sfx(combat, 3u);
            return yt2_combat_repaint(combat, present, context);
        }
    }
    /* Placement target from the click (B1 fn_1672C pack verb /
       chest slot store at loc_07270; viewport falls back to the
       caster pack). */
    combat->cast_cursor_target_kind = 0;
    combat->cast_cursor_target_member = 0u;
    combat->cast_cursor_target_cell = 0u;
    combat->cast_cursor_x = x;
    combat->cast_cursor_y = y;
    if (combat->pack_open != 0u) {
        unsigned int pane = chest_hit(pack_panes, 4u, x, y);

        if (pane >= 1u && pane <= 4u &&
            (combat->pack_open & (0x4000u >> (pane - 1u))) != 0u &&
            party->assigned[pane - 1u] != 0u) {
            unsigned int cell = yt2_paperdoll_hit(
                pack_origins[pane - 1u][0], pack_origins[pane - 1u][1], x, y);

            if (cell != 0u && cell != 9u) {
                combat->cast_cursor_target_kind = 1;
                combat->cast_cursor_target_member = pane;
            }
        }
    } else if (combat->chest_open) {
        unsigned int cell = chest_hit(chest_loot_cells, 8u, x, y);

        if (cell != 0u) {
            combat->cast_cursor_target_kind = 2;
            combat->cast_cursor_target_cell = cell;
        }
    }
    combat->cast_cursor_confirm = 1;
    return yt2_combat_repaint(combat, present, context);
}

int yt2_combat_click(yt2_combat *combat, int x, int y, int right,
                     yt2_room_present_fn present, void *context)
{
    unsigned int hit;

    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    combat->member_page = 0;
    if (combat->scout_active) {
        combat_scout_restore(combat, present, context);
        return YT2_STATUS_OK;
    }
    if (combat->password_target_open) {
        return combat_password_target_click(combat, x, y, right, present,
                                            context);
    }
    if (combat->temple_choice_open) {
        return combat_temple_choice_click(combat, x, y, right, present,
                                          context);
    }
    if (combat->spell_choice_open) {
        return combat_spell_choice_click(combat, x, y, right, present,
                                         context);
    }
    if (combat->lore_open) {
        return combat_lore_advance(combat, right, present, context);
    }
    if (combat->drop_confirm_open) {
        return combat_drop_confirm_click(combat, x, y, right, present,
                                         context);
    }
    if (combat->dialogue_picker_open) {
        unsigned int hit = chest_hit(chest_portraits, 4u, x, y);

        if (right) {
            return combat_dialogue_picker_cancel(combat, present, context);
        }
        if (hit == 0u) {
            return YT2_STATUS_OK;
        }
        {
            unsigned int member = (hit - 1u) / 10u + 1u;
            unsigned int slot =
                combat->room->party->assigned[member - 1u];

            if (slot == 0u) {
                return YT2_STATUS_OK;
            }
            return combat_dialogue_picker_confirm(combat, slot, present,
                                                  context);
        }
    }
    if (combat->sheet_open != 0u) {
        return combat_sheet_click(combat, x, y, right, present, context);
    }
    if (combat->stairs_show || combat->transfer_open) {
        /* Interlude/password poll keys only (fn_0D29A/sub_0160C). */
        return YT2_STATUS_OK;
    }
    if (combat->transport_info_open) {
        return combat_transport_info_click(combat, x, y, right, present,
                                           context);
    }
    if (combat->cast_cursor_armed && !combat->cast_open) {
        return combat_cursor_click(combat, x, y, right, present, context);
    }
    if (combat->cast_open) {
        return combat_cast_click(combat, x, y, right, present, context);
    }
    if (combat->dialogue_open && combat->pack_open == 0u &&
        !combat->dialogue_object) {
        return combat_dialogue_click(combat, x, y, right, present, context);
    }
    if (combat->pack_open != 0u &&
        !(combat->chest_open && !right &&
          chest_hit(chest_regions, 6u, x, y) == 5u &&
          chest_hit(chest_loot_cells, 8u, x, y) != 0u)) {
        /* B1 nests the pack loop (fn_08763) inside the chest loop
           (fn_073E3): chest loot cells stay clickable with the
           pack open; everything else belongs to the pack. */
        return combat_pack_click(combat, x, y, right, present, context);
    }
    if ((combat->room->f5064 & 0x1000u) != 0u && !combat->chest_open &&
        !combat->chest_prompt) {
        return combat_formal_click(combat, x, y, right, present, context);
    }
    if (combat->chest_prompt && !combat->chest_open) {
        static const unsigned int ids[4] = {1u, 11u, 21u, 31u};

        /* The prompt answers left clicks and Y/N/ESC only. */
        if (right) {
            return YT2_STATUS_ERROR;
        }
        hit = chest_hit(chest_portraits, 4u, x, y);
        for (unsigned int i = 0u; i < 4u; i++) {
            if (hit == ids[i]) {
                chest_pick_opener(combat, i + 1u);
                return YT2_STATUS_OK;
            }
        }
        return YT2_STATUS_OK;
    }
    if (!combat->chest_open) {
        return chest_explore_click(combat, x, y, right, present,
                                   context);
    }
    hit = chest_hit(chest_regions, 6u, x, y);
    if (right) {
        /* B1 loc_07586: viewport closes like SPACE, strip
           portraits pick single pack panes (fn_085CA), quick cells
           use (loc_0760F). Loot-grid right-clicks re-poll in B1
           too; chapter/lore examines arrive downstream of
           fn_19B42 use (row2&0x7800 -> fn_1BBF0), via the quick
           slot or the nested pack. */
        unsigned int member;

        if (hit == 1u) {
            chest_close(combat);
            return yt2_combat_repaint(combat, present, context);
        }
        if (hit == 6u && yt2_room_portrait_hit(x, y, &member)) {
            return combat_pack_open(combat, member, present, context);
        }
        if (hit == 2u) {
            /* Quick-access right-click use (loc_0760F). */
            return combat_quick_right(combat, x, y, 1, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (hit == 5u) {
        unsigned int cell = chest_hit(chest_loot_cells, 8u, x, y);

        if (cell == 0u) {
            return YT2_STATUS_OK;
        }
        if (combat->chest_cursor != 0u) {
            chest_drop_back(combat);
        } else {
            chest_take(combat, cell);
        }
        return YT2_STATUS_OK;
    }
    if (hit == 2u) {
        unsigned int cell = chest_hit(quick_access_cells, 9u, x, y);

        if (cell != 0u) {
            quick_access_click(combat, cell);
        }
        return YT2_STATUS_OK;
    }
    if (hit == 6u) {
        static const unsigned int ids[4] = {1u, 11u, 21u, 31u};

        hit = chest_hit(chest_portraits, 4u, x, y);
        for (unsigned int i = 0u; i < 4u; i++) {
            if (hit == ids[i]) {
                if (combat->chest_cursor != 0u) {
                    chest_portrait_drop(combat, i + 1u);
                }
                /* Empty-cursor portrait presses are vanilla
                   silence (fn_16044 ignores the rect); holds open
                   the sheet via yt2_combat_hold. */
                return YT2_STATUS_OK;
            }
        }
        if (combat->chest_cursor == 0u) {
            unsigned int member;
            unsigned int cell;

            /* Status-cell inspect (fn_16044 via fn_073E3). */
            if (yt2_room_strip_hit(x, y, &member, &cell)) {
                return combat_member_page(combat, member,
                                          cell <= 2u ? 0u : cell - 2u,
                                          present, context, 0);
            }
        }
        return YT2_STATUS_OK;
    }
    /* Region 1 viewport: a carried item drops via dialog 4
       (fn_0A444); other regions ignore clicks. */
    if (hit == 1u && combat->chest_cursor != 0u) {
        (void)combat_try_drop_confirm(combat, present, context);
    }
    return YT2_STATUS_OK;
}

void yt2_combat_sheet_retain(yt2_combat *combat)
{
    yt2_room *room;
    unsigned int slot;
    unsigned int i;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return;
    }
    room = combat->room;
    if (combat->sheet_open != 0u && combat->sheet_open <= 4u) {
        slot = room->party->assigned[combat->sheet_open - 1u];
        if (slot != 0u && slot <= YT2_ROSTER_SLOTS) {
            combat_paint_sheet(combat, &room->party->roster[slot - 1u],
                               slot);
            combat_paint_highlight_at(combat, combat->sheet_open - 1u);
        }
    }
    if (combat->pack_open != 0u) {
        for (i = 1u; i <= 4u; i++) {
            if ((combat->pack_open & (0x4000u >> (i - 1u))) != 0u) {
                pack_paint_member(combat, i);
            }
        }
    }
}

/*
 * Pack-open left-hold on an item cell (B1 loc_08925): the fn_11D04
 * receipt peeks with the f5060 mode bits cleared (&FFC3h). Pane
 * hit required; cell 0/9 and empty cells re-poll. The stacked
 * weight bonus rides via sub_09157 (loc_08925 gates).
 * Returns 1 when the peek handled the hold.
 */
static int combat_pack_hold_peek(yt2_combat *combat, int x, int y,
                                 yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int pane;
    unsigned int cell;
    unsigned int slot;
    yt2_character *member;
    unsigned int id;
    uint16_t saved;

    if (combat_loot_peek(combat, x, y, present, context)) {
        return 1; /* pack-over-chest loot load (fn_07328 @11726) */
    }
    if (!pack_pane_hit(combat, x, y)) {
        return 0;
    }
    pane = combat->pack_current;
    cell = yt2_paperdoll_hit(pack_origins[pane - 1u][0],
                             pack_origins[pane - 1u][1], x, y);
    if (cell == 0u || cell == 9u) {
        return 0;
    }
    slot = party->assigned[pane - 1u];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return 0;
    }
    member = &party->roster[slot - 1u];
    {
        unsigned int count_word = 0u;
        unsigned int bonus = 0u;

        if (cell >= 1u && cell <= 8u) {
            /* Staged redirect (sub_16E64): an open bag's cells shadow
               the pack cells. */
            unsigned int s;

            id = member->pack[cell - 1u].id;
            count_word = member->pack[cell - 1u].count;
            for (s = 0u; s < YT2_CONTAINER_SLOTS; s++) {
                if (member->stage[s].id != 0u) {
                    id = member->stage[s].cells[cell - 1u].id;
                    count_word = member->stage[s].cells[cell - 1u].count;
                    break;
                }
            }
        } else if (cell >= 10u && cell <= 15u) {
            id = member->equipment[cell - 10u].id;
            count_word = member->equipment[cell - 10u].count;
        } else if (cell >= 16u && cell <= 21u) {
            /* Effect cells map onto the worn effect slots
               (loc_08925 tail; cell 21 folds to slot 4). The count
               word is the next record word (flags past slot 4). */
            unsigned int e = cell > 20u ? 4u : cell - 16u;

            id = member->effects[e];
            count_word = e < 4u ? member->effects[e + 1u] : member->flags;
        } else {
            return 0;
        }
        if (id == 0u) {
            return 0;
        }
        /* loc_08925 bonus: word0 of the CURGAME store record at the
           count-word index, only for stackable/container defs
           (def+0x0C & 0x2000) with a nonzero count (sub_09157).
           Out-of-range indexes ride 0 (B1 leaves stale AFF8). */
        {
            const uint8_t *def = NULL;

            if (count_word != 0u &&
                combat_item(combat, id, &def, NULL) == YT2_STATUS_OK &&
                def != NULL &&
                (chest_def_flag(def) & 0x2000u) != 0u &&
                combat->paperdoll.store_base != NULL) {
                size_t base = (size_t)count_word * YT2_SAVE_STORE_SIZE;

                if (base + YT2_SAVE_STORE_SIZE <=
                    combat->paperdoll.store_size) {
                    bonus = combat_read16(
                        combat->paperdoll.store_base + base);
                }
            }
        }
        saved = combat->room->f5060;
        combat->room->f5060 &= (uint16_t)~0x3Cu;
        combat_item_receipt(combat, id, bonus, member, NULL);
    }
    combat->room->f5060 = saved;
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
    return 1;
}

/*
 * Loot-cell press peek (fn_07328): staged loot under the cursor
 * shows its fn_11D04 receipt (bx=0) for the chest opener.
 * Returns 1 when handled.
 */
static int combat_loot_peek(yt2_combat *combat, int x, int y,
                            yt2_room_present_fn present, void *context)
{
    yt2_party *party = combat->room->party;
    unsigned int cell;
    unsigned int slot;
    yt2_character *member = NULL;

    if (!combat->chest_open) {
        return 0;
    }
    cell = chest_hit(chest_loot_cells, YT2_CHEST_SLOTS, x, y);
    if (cell == 0u || combat->chest_staging[cell - 1u].id == 0u) {
        return 0;
    }
    slot = combat->chest_opener != 0u
               ? party->assigned[combat->chest_opener - 1u]
               : party->assigned[0];
    if (slot >= 1u && slot <= YT2_ROSTER_SLOTS) {
        member = &party->roster[slot - 1u];
    }
    combat_item_receipt(combat, combat->chest_staging[cell - 1u].id, 0u,
                        member, NULL);
    combat->member_page = 1;
    if (present != NULL) {
        present(context);
    }
    return 1;
}

int yt2_combat_hold(yt2_combat *combat, int x, int y,
                    yt2_room_present_fn present, void *context)
{
    unsigned int member;

    if (combat == NULL || combat->room == NULL ||
        combat->room->party == NULL) {
        return YT2_STATUS_ERROR;
    }
    combat->member_page = 0;
    if (combat->sheet_open != 0u) {
        /* Holds re-poll under the sheet. */
        return YT2_STATUS_OK;
    }
    if (combat->chest_open) {
        /* Loot-cell press peeks its receipt (fn_07328); portrait
           holds open the stat sheet (fn_09619 via fn_073E3). */
        if (combat_loot_peek(combat, x, y, present, context)) {
            return YT2_STATUS_OK;
        }
        if (combat->chest_cursor == 0u &&
            yt2_room_portrait_hit(x, y, &member)) {
            return combat_sheet_open(combat, member, present, context);
        }
        return YT2_STATUS_OK;
    }
    if (combat->chest_prompt ||
        (combat->room->f5064 & 0x1000u) != 0u) {
        /* Prompt holds re-poll; formal holds re-poll except the
           nested pack's item-cell peek (loc_08925). */
        if (!combat->chest_prompt && combat->pack_open != 0u &&
            combat_pack_hold_peek(combat, x, y, present, context)) {
            return YT2_STATUS_OK;
        }
        return YT2_STATUS_OK;
    }
    if ((combat->room->party->explore_flags & 0x1000u) != 0u) {
        /* Pack-open holds: portraits open the sheet (B1 loc_0889D
           via fn_09619); item cells peek the fn_11D04 receipt
           (loc_08925). */
        if (yt2_room_portrait_hit(x, y, &member)) {
            return combat_sheet_open(combat, member, present, context);
        }
        (void)combat_pack_hold_peek(combat, x, y, present, context);
        return YT2_STATUS_OK;
    }
    /* Stat sheet (fn_09619 via loc_0033F). */
    if (yt2_room_portrait_hit(x, y, &member)) {
        return combat_sheet_open(combat, member, present, context);
    }
    return YT2_STATUS_OK;
}

int yt2_combat_rhold(yt2_combat *combat, int x, int y,
                     yt2_room_present_fn present, void *context)
{
    if (combat == NULL || combat->room == NULL) {
        return YT2_STATUS_ERROR;
    }
    combat->member_page = 0;
    if (x < 0 || x > 232 || y < 144 || y > 199) {
        return YT2_STATUS_OK;
    }
    if (combat->sheet_open != 0u || combat->chest_prompt) {
        /* The sheet and the opener prompt re-poll holds. */
        return YT2_STATUS_OK;
    }
    if (combat->pack_open != 0u) {
        return combat_pack_close(combat, 0u, present, context);
    }
    /* Strip holds open all panes (B1 loc_0061C in explore,
       loc_07682 over the chest). */
    return combat_pack_open(combat, 0u, present, context);
}

unsigned int yt2_combat_sfx_count(const yt2_combat *combat)
{
    return combat == NULL ? 0u : combat->sfx_count;
}

unsigned int yt2_combat_sfx_at(const yt2_combat *combat, unsigned int index)
{
    if (combat == NULL || index >= combat->sfx_count) {
        return 0u;
    }
    return combat->sfx[index];
}
