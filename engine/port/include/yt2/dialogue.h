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

/* fn_0BCB3 wait dismissal: eligibility refresh (fn_0B7DD), then
   restore the arm-entry record (loc_0BCE8). */
void yt2_dialogue_challenge_dismiss(const uint8_t *bytes, size_t size,
                                    yt2_party *party, yt2_dialogue *dialogue,
                                    yt2_character *speaker, int quest_live);


uint32_t yt2_dialogue_sell_price(const yt2_character *opener,
                                 const uint8_t *def);
/* fn_0CD82's other buffer (0B2Ah): the shop-stock price at the same
   barter tier, marked up instead of discounted.  Shop take and
   sell-back (sub_07B45/sub_07BC1) and the f5060&0x20 receipt all
   price from it; the pack sell (50BCh) prices from the discount. */
uint32_t yt2_dialogue_buy_price(const yt2_character *opener,
                                const uint8_t *def);
int yt2_dialogue_enhance_eligible(const yt2_dialogue *dialogue,
                                      const uint8_t *def);
int yt2_dialogue_repair_eligible(const uint8_t *def);
void yt2_dialogue_seed_bags(yt2_party *party, const yt2_items *items,
                            uint8_t *stores, size_t stores_size,
                            yt2_dialogue *dialogue);
#endif /* YT2_DIALOGUE_H */
