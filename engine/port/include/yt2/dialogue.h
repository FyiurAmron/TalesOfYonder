#ifndef YT2_DIALOGUE_H
#define YT2_DIALOGUE_H

#include <stddef.h>
#include <stdint.h>

#include "yt2/party.h"
#include "yt2/pictures.h"
#include "yt2/status.h"
#include "yt2/surface.h"
#include "yt2/world.h"

/*
 * Dialogue / NPC talk modal (fn_07C4A over WORLD file 15).
 *
 * SPACE on a talk cell (object flags 0x1000) loads the NPC header chosen
 * by the cell's object id (w2), applies the opening keyword record, and
 * paints the portrait + text block + keyword menu (fn_0B971/sub_0BB5C/
 * fn_0B9B4 over fn_0B7A4).  Digits 1-9, keyword clicks, ESC/right-click
 * (selects the last visible entry, usually BYE) drive it.
 *
 * Scope: plain talk records plus the fn_0CB2A arm (records with flag
 * 0x800: WaitKey, then the eligibility arms fn_0B810/fn_0B8A3/fn_0B86B/
 * fn_0B7DD by type word, or fn_195DA recompute on the type&0x3000 path)
 * and the tail grants (fn_0B588 stat / fn_0B6C3 XP on record flags
 * 0x200/0x400, receipts painted in the side panel).  The type arms
 * dispatch to their UIs: temple (fn_0C05A), train (fn_0C1E9),
 * transport (fn_0C64F), skill (fn_0BF67), challenge (fn_0BCB3),
 * riddle editor (fn_0A6BC), member picker (fn_0B383), object modal
 * (fn_073E3, flags 0x1000/0x8000), pack arms and buy arm (fn_0B00F).
 * Speaker-tier font banks paint per fn_0CBFD/fn_19010 word paging.
 * F1-F4 over dialogue refreshes eligibility (loc_07EF3, combat.c).
 */

#define YT2_DIALOGUE_MAX_KEYWORDS 32u
#define YT2_DIALOGUE_NAME_LENGTH 14u
#define YT2_DIALOGUE_TEXT_LINE_SIZE YT2_WORLD_DIALOGUE_TEXT_SIZE

typedef enum yt2_dialogue_state {
    YT2_DIALOGUE_OPENING = 0, /* text shown, keywords hidden (<= fn_0B7A4 wait) */
    YT2_DIALOGUE_MENU,        /* keyword menu live */
    YT2_DIALOGUE_WAIT_CLOSE,  /* record flag 1: any key/click closes */
    YT2_DIALOGUE_ARM_WAIT,    /* fn_0CB2A text shown: any key/click arms */
    YT2_DIALOGUE_RIDDLE,      /* fn_0A6BC text-answer editor live */
    YT2_DIALOGUE_TRAIN_WAIT,  /* train receipt shown: any key dismisses */
    YT2_DIALOGUE_CHALLENGE_WAIT /* challenge result: any key dismisses */
} yt2_dialogue_state;

/* One 58-byte keyword record (file 15), fields named from fn_0BC0E. */
typedef struct yt2_dialogue_keyword {
    char name[YT2_DIALOGUE_NAME_LENGTH + 1u]; /* always NUL-terminated */
    uint16_t flags;      /* +0x0E */
    uint16_t type;       /* +0x10 (loaded as v_0BAA by fn_0CB2A) */
    uint16_t text_start; /* +0x12: byte offset into the text block */
    uint16_t text_count; /* +0x14: lines to paint */
    uint16_t require_a;  /* +0x16: v_0BA6 mask */
    uint16_t require_b;  /* +0x18: v_0BA8 mask */
    uint16_t set_a;      /* +0x1A: OR into v_0BA6 on apply */
    uint16_t set_b;      /* +0x1C: OR into v_0BA8 on apply */
    uint16_t clear_a;    /* +0x1E: AND-NOT mask on v_0BA6 */
    uint16_t clear_b;    /* +0x20: AND-NOT mask on v_0BA8 */
    int16_t require_flags[6]; /* +0x22: quest flags, +set / -clear */
    int16_t effects[6];       /* +0x2E: quest flags set/cleared */
} yt2_dialogue_keyword;

typedef struct yt2_dialogue {
    unsigned int npc;     /* header block index (the talk cell's w2) */
    uint16_t portrait;    /* header +0: group-7 picture */
    uint16_t speaker;     /* header +2 (0 = none) */
    uint16_t keyword_count;
    uint16_t text_count;
    uint16_t keyword_start;
    uint16_t text_start;
    uint16_t portrait_flags[3]; /* header +0x0C/+0x0E/+0x10 quest words */
    uint16_t grant_flag;     /* header +0x12: once-only tail grant flag */
    uint16_t grant_offset;   /* header +0x14: stat slot offset / XP BCD */
    uint16_t grant_amount;   /* header +0x16: stat amount (word) */
    uint32_t grant_bcd;      /* header +0x14..17: 4-byte BCD (XP arm) */
    uint16_t skill_word;     /* header +0x1A: eligibility skill bit */
    uint16_t price_multiplier; /* header +0x18: temple/train price unit */
    /* Temple price display (sub_0BA35) and purchase state. */
    int price_visible;
    int price_error;
    int price_healed;
    int transport_error; /* "YOU ALREADY HAVE ONE OF THOSE!" line */
    int transport_price_visible;
    int train_receipt_visible;
    int train_info_visible; /* fn_16171 side-panel training info */
    int side_stats_visible; /* bonus-screen side rows retained */
    int suppress_text; /* post-riddle menu: fn_0B971 frame-only paint */
    int train_cap_visible;
    int train_spells_visible;
    int train_congrats_visible;
    char train_class_line[12];
    uint16_t train_level;
    uint16_t train_max_hp;
    uint16_t train_max_mp;
    unsigned int bonus_points; /* v_0B28 pool from the train purchase */
    int bonus_started;
    int bonus_skill_pending; /* skill purchase awaits bonus screen */
    char pay_error_text[40]; /* sub_0C8CF failure line (replaces record text) */
    /* Challenge arm (fn_0BCB3): price/result paint and SFX drain. */
    uint8_t challenge_cost[4]; /* header +0x1C BCD */
    int challenge_price_visible;
    int challenge_result; /* 0 none, 1 success, 2 fail */
    uint32_t challenge_reward;
    unsigned int challenge_sfx;
    unsigned int arm_sfx; /* transport sell-back SFX 7 drain (combat) */
    int transport_bought; /* portrait/page refresh owed (combat) */
    int transport_info_visible; /* fn_19636 NAME/COST paint */
    int member_page_pending; /* fn_1620A transports page owed (combat) */
    uint16_t price_type; /* price record's type (v_512A at purchase) */
    uint8_t cost_bcd[4];
    char price_line[40]; /* the "TO ..." line of the price record */
    unsigned int current; /* 1-based keyword index (v_0CEA) */
    uint16_t flags_a;     /* v_0BA6 */
    uint16_t flags_b;     /* v_0BA8 */
    uint16_t header_item; /* header +0x20 held-item seed word */
    uint16_t saved_a;     /* v_5092 (flag 0x20 stash) */
    uint16_t saved_b;     /* v_5094 */
    uint16_t type_word;   /* v_0BAA (fn_0CB2A type word) */
    yt2_dialogue_state state;
    uint16_t visible[YT2_DIALOGUE_MAX_KEYWORDS]; /* fn_0B9B4 table (1-based) */
    unsigned int visible_count;                  /* v_0BB0 */
    unsigned int saved_current; /* v_509E (fn_0CB2A entry record) */
    unsigned int translator_slot; /* roster slot 1..9 (v_4118), 0 none */
    int recompute_pending;      /* fn_195DA owed after this present */
    /* Tail-grant receipt (fn_0B588/fn_0B6C3 side-panel paint). */
    int receipt_visible;
    char receipt_title[16];
    char receipt_line[16];
} yt2_dialogue;

/* Quest-flag bank helpers (fn_17F6E test / fn_17F56 set / fn_17F3A clear). */
int yt2_party_quest_test(const yt2_party *party, unsigned int flag);
void yt2_party_quest_set(yt2_party *party, unsigned int flag);
void yt2_party_quest_clear(yt2_party *party, unsigned int flag);

/*
 * Load NPC `npc` (fn_0C956): pick the opening record (portrait words are
 * quest flags: the first set one picks records 2/3/4, else record 1),
 * seed flags_b bit 0 from the header item (+0x20) held check, apply the
 * opening record, and land in YT2_DIALOGUE_OPENING.  ERROR when the
 * header or its records fall outside the image.
 */
int yt2_dialogue_open(const uint8_t *bytes, size_t size, yt2_party *party,
                      unsigned int npc, yt2_dialogue *dialogue);

/* Keyword `index` (1-based) or YT2_STATUS_ERROR. */
int yt2_dialogue_keyword_at(const uint8_t *bytes, size_t size,
                         const yt2_dialogue *dialogue, unsigned int index,
                         yt2_dialogue_keyword *keyword);

/*
 * Copy `count` text lines of the current record starting at byte offset
 * `byte_offset` into out[35] each (NUL-terminated, stops at the line's
 * embedded NUL).  Returns the lines copied.
 */
unsigned int yt2_dialogue_text_lines(const uint8_t *bytes, size_t size,
                                     const yt2_dialogue *dialogue,
                                     unsigned int byte_offset,
                                     unsigned int count, char out[][35]);

/* sub_0B8DE visibility against flags_a/flags_b and the quest bank. */
int yt2_dialogue_keyword_visible(const yt2_party *party,
                                 const yt2_dialogue *dialogue,
                                 const yt2_dialogue_keyword *keyword);

/* fn_0BC0E apply.  `quest_live` is B1's v_5060&0x40 gate on the effect
   words for flag-2 records (plain records always apply). */
void yt2_dialogue_apply(yt2_party *party, yt2_dialogue *dialogue,
                        const yt2_dialogue_keyword *keyword, int quest_live);

/* fn_0B9B4: rebuild the visible table; returns dialogue->visible_count. */
unsigned int yt2_dialogue_build_menu(const uint8_t *bytes, size_t size,
                                     const yt2_party *party,
                                     yt2_dialogue *dialogue);

/*
 * Select visible entry `pick` (1-based): apply it, rebuild the menu, and
 * move to MENU or WAIT_CLOSE (record flag 1).  ERROR when out of range.
 * `speaker` (first assigned member) drives the temple arm when the
 * previous fn_0CB2A record set type 0x8000 (fn_0C05A dispatch).
 */
int yt2_dialogue_select(const uint8_t *bytes, size_t size, yt2_party *party,
                        yt2_dialogue *dialogue, unsigned int pick,
                        int quest_live, yt2_character *speaker);

/* OPENING -> MENU (the fn_0B7A4 wait). */
void yt2_dialogue_advance(yt2_dialogue *dialogue);

/* Pack-arm mode for a record (fn_0B195/fn_0B25A): 8 enhance, 4 repair,
   0 none.  The caller opens the pack UI with the mode recorded. */
unsigned int yt2_dialogue_pack_mode(const yt2_dialogue_keyword *keyword);

/*
 * ARM_WAIT -> MENU (fn_0CB2A): run the eligibility arm for the current
 * record's type word against `speaker` (the first assigned member, B1's
 * [v_50C0] at 963Bh), rebuild the menu, and land in MENU/WAIT_CLOSE.
 * The caller runs the tail grants next (B1's loc_07D54 tail).
 */
void yt2_dialogue_finish_arm(const uint8_t *bytes, size_t size,
                             yt2_party *party, yt2_dialogue *dialogue,
                             yt2_character *speaker);

/*
 * Dispatch one record (fn_07C4A's loc_07C5C body after apply): arm
 * handling for flag-0x800 records, menu rebuild, state.  Used by
 * select and by the buy arm's return to record 1.
 */
int yt2_dialogue_dispatch_record(const uint8_t *bytes, size_t size,
                                 yt2_party *party, yt2_dialogue *dialogue,
                                 unsigned int index, int quest_live,
                                 yt2_character *speaker);

/* fn_09CAC conversion: collect digits from the end of the typed text
   (skipping non-digits) into a right-aligned 4-byte BCD.  Returns
   nonzero when any digit was found. */
int yt2_dialogue_buy_convert(const char *text, unsigned int length,
                             uint8_t bcd[4]);

/*
 * fn_0B00F purchase legs: affordable is gold/10 (BCD); when the
 * quantity fits, ore (type 2) or nuore (otherwise) gains it and gold
 * loses qty*10.  Returns nonzero on purchase.
 */
int yt2_dialogue_buy_purchase(yt2_party *party, unsigned int type,
                              const uint8_t qty_bcd[4]);

/* fn_0A6BC answer table (DGROUP BF98h, count v_5154 = 6): the answer
   for record type 1..6, or NULL outside. */
const char *yt2_dialogue_riddle_answer(unsigned int type);

/*
 * Tail grants for the current record (fn_0B588/fn_0B6C3): once per
 * grant flag, grant the stat (flags &0x200) or XP (flags &0x400) to
 * every fit assigned member and leave the receipt in the session.
 * Returns nonzero when the stat arm ran.
 */
int yt2_dialogue_tail_grants(yt2_party *party, yt2_dialogue *dialogue,
                             const yt2_dialogue_keyword *keyword);

/* fn_195DA: recompute flags_a/flags_b from type&1 records (plus flag-8
   records whose text_start shares a bit with the speaker's icon_sel). */
void yt2_dialogue_recompute_flags(const uint8_t *bytes, size_t size,
                                  yt2_dialogue *dialogue,
                                  const yt2_character *speaker);

/*
 * Paint the modal (fn_0B971 + sub_0BB5C + fn_0B9B4): group-1 pic 3 frame
 * at (15,23), group-7 portrait at (21,31), text at (22,67) in 0x0D,
 * keywords in 0x8A at x58/x142, y32+6*n (skipped while OPENING).
 */
void yt2_dialogue_paint(const uint8_t *bytes, size_t size,
                        const yt2_pictures *pictures, yt2_surface *surface,
                        const yt2_party *party, const yt2_dialogue *dialogue);

/* fn_0B383 saved opener (v_94F3 == party active[0]): returns the
   slot when a fit saved opener exists, 0 when the picker must run,
   -1 when the saved opener is dead/out (cleared; caller buzzes). */
int yt2_dialogue_opener_saved(yt2_party *party);

/* loc_07EF3 eligibility refresh for the F-key member: the arm for
   the session type_word (8000 train, 4000 level, 0400/0800 skill). */
void yt2_dialogue_refresh_eligibility(yt2_dialogue *dialogue,
                                      yt2_character *speaker);

/* loc_07F43: restore the arm-entry record paint (no re-apply). */
void yt2_dialogue_restore_saved(const uint8_t *bytes, size_t size,
                                yt2_party *party, yt2_dialogue *dialogue);

/* fn_0C956 saved translator (v_94F9 == party active[3]): fit slot,
   0 = prompt needed, -1 = saved dead/out (cleared; caller buzzes). */
int yt2_dialogue_translator_saved(yt2_party *party);

/* Header speaker word (+2) for NPC `npc`, or -1 on bad input. */
int yt2_dialogue_speaker_word(const uint8_t *bytes, size_t size,
                              unsigned int npc);

/*
 * Speaker tier (fn_0CBFD): *bank is the alien face (1..3) and *zeros
 * the normal-face lines per 5-line group (0 = all alien, 5 = all
 * normal).  Un-speakered dialogues are plain bank 0.
 */
void yt2_dialogue_tier(const yt2_party *party, const yt2_dialogue *dialogue,
                       unsigned int *bank, unsigned int *zeros);

/* Bonus spend (fn_09484 loc_09598): bump stat `id` (4..9 attributes,
   10..22 skills) by delta (+1/-1) against the pool.  Returns 1 when
   the stat changed. */
/* Bonus-screen close: current->maximum copy (sub_0CD36) plus the
   deferred skill-bit set for skill purchases (fn_17F4E). */
void yt2_dialogue_bonus_copy_back(yt2_dialogue *dialogue,
                                  yt2_character *speaker);

int yt2_dialogue_bonus_spend(yt2_dialogue *dialogue, yt2_character *speaker,
                             unsigned int id, int delta);

/*
 * Cast spell records (fn_0D25E loads WORLD spells at 0x1AA65E, 80-byte
 * records): name, costs (MP/nuore/ore words 12/13/14), effect words
 * 16..19 and flag words 35/36/38.
 */
typedef struct yt2_cast_spell {
    char name[22];
    uint16_t mp_cost;
    uint16_t nuore_cost;
    uint16_t ore_cost;
    uint16_t fx;     /* +0x20 (v_5A76) */
    uint16_t status; /* +0x22 (v_5A78) */
    uint16_t amount; /* +0x24 (v_5A7A) */
    uint16_t aux;    /* +0x26 (v_5A7C) */
    uint16_t word20; /* +0x28 (v_5A7E) */
    uint16_t w74;    /* +0x1E (v_5A74): species gate word */
    uint16_t req_level; /* +0x16 (v_5A6C): LEARN level requirement */
    uint16_t w80;    /* +0x2A (v_5A80): ward slot / SFX id */
    uint16_t w82;    /* +0x2C (v_5A82): ward duration / SFX id */
    uint16_t w84;    /* +0x2E (v_5A84): solver multiplier / fixed roll */
    uint16_t w86;    /* +0x30 (v_5A86): cursor-spell value word */
    uint16_t w88;    /* +0x32 (v_5A88): cursor random range low */
    uint16_t w8a;    /* +0x34 (v_5A8A): status step/cooldown word */
    uint16_t w8c;    /* +0x36 (v_5A8C): teleport distance bay A */
    uint16_t w8e;    /* +0x38 (v_5A8E): teleport distance bay B */
    uint16_t w90;    /* +0x3A (v_5A90): teleport distance bay C */
    uint16_t w92;    /* +0x3C (v_5A92): teleport distance bay D */
    uint16_t w94;    /* +0x3E (v_5A94): teleport straight distance */
    uint16_t w96;    /* +0x40 (v_5A96): mark/return member offset */
    uint16_t w98;    /* +0x42 (v_5A98): status cooldown word */
    uint16_t w9a;    /* +0x44 (v_5A9A) */
    uint16_t flags1; /* +0x46 (v_5A9C) */
    uint16_t flags2; /* +0x48 (v_5A9E): fn_1C738 family dispatch */
    uint16_t flagsA0; /* +0x4A (v_5AA0): solver status/drain word */
    uint16_t flags3; /* +0x4C (v_5AA2) */
    uint8_t shade[6]; /* +0x36: missile shade table bytes (0C28h) */
    uint8_t shade_burst[6]; /* +0x3C: burst-strike shade (5A92h) */
} yt2_cast_spell;

/* Missile shade mapping (sub_1AA4A via fn_19E12): six source
   bytes build a 16-entry row map; a pixel remaps when its high
   nibble equals an entry's brow (blow 0xF = transparent). */
void yt2_dialogue_shade_map(const uint8_t src[6], uint16_t map[16]);
uint8_t yt2_dialogue_shade_pixel(uint8_t pixel, const uint16_t map[16]);

/*
 * Monster-spell solver pieces (sub_1DAF0/sub_1D7FC, deterministic
 * parts; the margin roll itself is combat's RNG):
 * roll damage from caster base vs monster defense at margin `roll`
 * (fn_15D89 with an explicit roll), the status bits a spell applies
 * against the monster's +0x96 immunity word, the immunity zero gate,
 * the resistance halving gate (+0x98), and the stat-drain selector
 * (0 none, 1 hp, 2 attack base, 3 initiative, 4 defense, 5 attack
 * multiplier).
 */
uint16_t yt2_dialogue_spell_roll_damage(uint16_t base, uint16_t defense,
                                        uint16_t mult, uint16_t roll);
uint16_t yt2_dialogue_spell_status_bits(const yt2_cast_spell *record,
                                        uint16_t vuln_status);
int yt2_dialogue_spell_zeroed(const yt2_cast_spell *record,
                              uint16_t vuln_status);
int yt2_dialogue_spell_resisted(const yt2_cast_spell *record,
                                uint16_t vuln_resist);
unsigned int yt2_dialogue_spell_drain_stat(const yt2_cast_spell *record);

/*
 * Ward cast (loc_1C8C1, flags2 0x80): slot w80 (1..6) stores duration
 * w82 into the party header ward timers (+0x34) and sets the overall
 * 0x8000 bit plus the slot bit in transfer_flags (v_9469).  Returns
 * nonzero when the slot was valid.  yt2_party_ward_tick (room clock)
 * expires timers one unit per clock tick.
 */
int yt2_dialogue_ward_cast(yt2_party *party, const yt2_cast_spell *record);

/* Teleport direction (loc_1C97E bays): step vector for the first
   nonzero distance bay, by facing word (0x8000/0x4000/0x1000/0x2000);
   {0,0} when no bay applies (straight bay handled by the caller). */
void yt2_dialogue_teleport_step(const yt2_cast_spell *record,
                                uint16_t facing, int *dx, int *dy,
                                unsigned int *distance);

int yt2_dialogue_spell_record(const uint8_t *bytes, size_t size,
                              unsigned int id, yt2_cast_spell *record);

/* One cast-list entry (sub_0E30F): spell id, eligibility color
   (6 = dim, 0x0F = castable), MP/nuore/ore costs. */
typedef struct yt2_cast_entry {
    unsigned int id;
    unsigned int color;
    uint16_t mp_cost;
    uint16_t nuore_cost;
    uint16_t ore_cost;
} yt2_cast_entry;

#define YT2_CAST_MAX_SPELLS 105u

/* Build the cast list for `member` (sub_0E30F + sub_0E3ED). */
unsigned int yt2_dialogue_spell_list(const uint8_t *bytes, size_t size,
                                     const yt2_party *party,
                                     const yt2_character *member, int formal,
                                     yt2_cast_entry *out, unsigned int max);

/*
 * Transfers (fn_0A4B6 over the D46Dh table): destination record by
 * search id, and the E01Dh password gate behind flag-0x2000 entries.
 */
typedef struct yt2_transfer {
    uint16_t x;
    uint16_t y;
    uint16_t facing;
    uint16_t sfx;
    uint16_t music;
    uint16_t unk0c; /* [si+0Ch] -> v_94A3 (party header +0x54) */
    uint16_t flags;
} yt2_transfer;

int yt2_dialogue_transfer(unsigned int id, yt2_transfer *out);

/* Password entry for a transfer id: bank word index + mask into the
   quest bank, prompt dialog id, message-only flag, expected answer. */
int yt2_dialogue_transfer_password(unsigned int id, unsigned int *bank_word,
                                   uint16_t *mask, unsigned int *dialog,
                                   int *message_only, const char **answer);

/* Password prompt lines (dialogs 26..30, 36..38): two lines. */
int yt2_dialogue_password_prompt(unsigned int dialog, char lines[2][24]);

/* Stairs interlude cards (C34Bh): lines for card `index`. */
int yt2_dialogue_stair_card(unsigned int index, const char *const **lines,
                            unsigned int *count);

/* Item-use legs (fn_19B42 branches): potion drink by item id, scroll
   effect by param row (fn_1AF47 muls row+4 percent, tests row+2
   8000h), sell price with barter discount,
   enhance/repair eligibility (fn_0B20D/fn_0B2D2 shapes).  Potion and
   scroll apply return 1 when the effect landed, 0 when blocked. */
int yt2_dialogue_potion_apply(yt2_character *member, unsigned int id);
int yt2_dialogue_scroll_apply(yt2_character *member, const uint8_t *row);
uint32_t yt2_dialogue_sell_price(const yt2_character *opener,
                                 const uint8_t *def);
/* fn_0CD82's other buffer (0B2Ah): the shop-stock price at the same
   barter tier, marked up instead of discounted.  Shop take and
   sell-back (sub_07B45/sub_07BC1) and the f5060&0x20 receipt all
   price from it; the pack sell (50BCh) prices from the discount. */
uint32_t yt2_dialogue_buy_price(const yt2_character *opener,
                                const uint8_t *def);
int yt2_dialogue_enhance_eligible(const yt2_dialogue *dialogue,
                                  const uint8_t *def, const uint8_t *row);
int yt2_dialogue_repair_eligible(const uint8_t *def, const uint8_t *row);

/*
 * Camp rest core (fn_0E7B2 loc_0E863/loc_0E994, shared by SAFE
 * HAVEN and the explore camp): clock advance with date
 * rollover, food consumption (pool slot first, then assigned
 * packs; item ids 0x36..0x40, fn_0CE82 range), and the percent
 * heal (sub_0EAAB: stats restored from maximum except HP/MP,
 * which gain (100/fit)*eaten percent of max).  Returns the food
 * eaten count from the rest; the advance helper returns the
 * (possibly rolled) date state via the party fields.
 */
/* Cursor-spell placement (fn_0A444/fn_15A56): drop validity is
   the staged def word at +12 bit 0 clear; placement stacks the
   created unit onto the caster's pack (existing stack else first
   empty slot).  Returns nonzero when placed/valid. */
int yt2_dialogue_cursor_valid(const uint8_t *def);

/* Quick-access right-click eligibility (fn_1789B + fn_1DC1A):
   def flags&0x100, or param-row gates by def class. */
int yt2_dialogue_quick_usable(const uint8_t *def, const uint8_t *row);
int yt2_dialogue_pack_add(yt2_character *member, unsigned int id,
                          unsigned int count);

/* Keyring (fn_1C09C accumulation, fn_19CD2 match): row0 is the key
   item's param-row word 0, door_words0 the door record flags.
   Accumulation: row0 bit 0x80 set keeps the hi byte hi, else the
   hi byte folds into the low byte.  Match: locked path prefers
   9471 lo then row0 hi via 0x40; special path 9471 hi then row0
   hi via 0x80; tested against the door hi byte. */
uint16_t yt2_dialogue_keyring_add(uint16_t bits, uint16_t row0);
int yt2_dialogue_keyring_match(uint16_t row0, uint16_t keyring_bits,
                               int locked_path, uint16_t door_words0);

void yt2_dialogue_camp_advance(yt2_party *party, unsigned int units);
unsigned int yt2_dialogue_camp_rest(yt2_party *party);

/* camp_rest with the fn_0CE82 container leg: food inside member
   bags' stores (depth <= 3) is eaten too. */
unsigned int yt2_dialogue_camp_rest_ex(yt2_party *party,
                                       const yt2_items *items,
                                       uint8_t *stores,
                                       size_t stores_size);

/* Container leg of the header-item flags_b seed (fn_07C4A entry). */
void yt2_dialogue_seed_bags(yt2_party *party, const yt2_items *items,
                            uint8_t *stores, size_t stores_size,
                            yt2_dialogue *dialogue);

/* fn_0BCB3 wait dismissal: eligibility refresh (fn_0B7DD), then
   restore the arm-entry record (loc_0BCE8). */
void yt2_dialogue_challenge_dismiss(const uint8_t *bytes, size_t size,
                                    yt2_party *party, yt2_dialogue *dialogue,
                                    yt2_character *speaker, int quest_live);

/* Transport table (DGROUP 77CCh, 4 entries x 26): name and BCD cost
   for the icon_sel bit (0x8000/0x4000/0x2000/0x1000), else NULL. */
const char *yt2_dialogue_transport_name(unsigned int bits);
int yt2_dialogue_transport_cost(unsigned int bits, uint8_t cost_bcd[4]);

/*
 * Side-panel transport rows (fn_19299): click ids 2..5 pick the
 * (id-1)th owned transport by icon_sel bits 15..12.  Remaining
 * uses gate on the ride's uses (+0x16) and the scene window
 * (0x1A4..0x474 = day; night needs fly bit 1, day bit 2).
 * Returns the transport index / remaining count, or -1.
 */
int yt2_dialogue_transport_row(unsigned int icon_sel, unsigned int click_id,
                               unsigned int *index_out);
int yt2_dialogue_transport_remaining(unsigned int index,
                                     unsigned int counter,
                                     unsigned int scene);
const char *yt2_dialogue_transport_at(unsigned int index);

/* Transport grid pics (fn_19299 overlay): group-9 pic ids by
   terrain / object id (DGROUP E5B3h/E1D7h tables). */
unsigned int yt2_dialogue_grid_terrain_pic(unsigned int terrain);

/* Transport grid draw gate (sub_1922E/sub_1924B): map index over
   40x24-tile maps (20 across); a cell draws when it shares the
   party's map, or the party mode byte is 1 and the cell's is 2. */
unsigned int yt2_dialogue_grid_map_index(unsigned int x, unsigned int y);
int yt2_dialogue_grid_draws(unsigned int party_x, unsigned int party_y,
                            unsigned int party_mode, unsigned int x,
                            unsigned int y, unsigned int cell_mode);
unsigned int yt2_dialogue_grid_object_pic(unsigned int object);

#endif /* YT2_DIALOGUE_H */
