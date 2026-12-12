#include "yt2/dialogue.h"

#include <stdio.h>
#include <string.h>

#include "yt2/endian.h"
#include "yt2/item_detail.h"
#include "yt2/savefile.h"
#include "yt2/spells.h"
#include "yt2/text.h"

/* Header word offsets (fn_0C956 reads DS:0BC8). */
#define DIALOGUE_HEADER_PORTRAIT 0x00u
#define DIALOGUE_HEADER_SPEAKER 0x02u
#define DIALOGUE_HEADER_KEYWORD_COUNT 0x04u
#define DIALOGUE_HEADER_TEXT_COUNT 0x06u
#define DIALOGUE_HEADER_KEYWORD_START 0x08u
#define DIALOGUE_HEADER_TEXT_START 0x0Au
#define DIALOGUE_HEADER_PORTRAIT_WORD 0x0Cu /* +0Eh/+10h follow */
#define DIALOGUE_HEADER_GRANT_FLAG 0x12u
#define DIALOGUE_HEADER_GRANT_OFFSET 0x14u
#define DIALOGUE_HEADER_GRANT_AMOUNT 0x16u
#define DIALOGUE_HEADER_SKILL_WORD 0x1Au
#define DIALOGUE_HEADER_PRICE_MULT 0x18u
#define DIALOGUE_HEADER_ITEM 0x20u

/* Keyword record word offsets (name is 14 bytes at +0). */
#define KEYWORD_FLAGS 0x0Eu
#define KEYWORD_TYPE 0x10u
#define KEYWORD_TEXT_START 0x12u
#define KEYWORD_TEXT_COUNT 0x14u
#define KEYWORD_REQUIRE_A 0x16u
#define KEYWORD_REQUIRE_B 0x18u
#define KEYWORD_SET_A 0x1Au
#define KEYWORD_SET_B 0x1Cu
#define KEYWORD_CLEAR_A 0x1Eu
#define KEYWORD_CLEAR_B 0x20u
#define KEYWORD_REQUIRE_FLAGS 0x22u
#define KEYWORD_EFFECTS 0x2Eu
#define KEYWORD_FLAG_WORDS 6u

/* Modal paint geometry (fn_0B971/sub_0BB5C/fn_0B9B4). */
#define DIALOGUE_FRAME_GROUP 1u
#define DIALOGUE_FRAME_PIC 3u
#define DIALOGUE_FRAME_X 15
#define DIALOGUE_FRAME_Y 23
#define DIALOGUE_PORTRAIT_GROUP 7u
#define DIALOGUE_PORTRAIT_X 21
#define DIALOGUE_PORTRAIT_Y 31
#define DIALOGUE_TEXT_X 22
#define DIALOGUE_TEXT_Y 67
#define DIALOGUE_TEXT_COLOR 0x0Du
#define DIALOGUE_KEYWORD_X0 58
#define DIALOGUE_KEYWORD_X1 142
#define DIALOGUE_KEYWORD_Y 32
#define DIALOGUE_KEYWORD_COLOR 0x8Au
#define DIALOGUE_TRANSPARENT 0xFFu

int yt2_party_quest_test(const yt2_party *party, unsigned int flag)
{
    /* sub_17FA8: (flag-1) encoding; flag 0 reads before the bank. */
    unsigned int word;
    unsigned int bit;

    if (party == NULL || flag == 0u) {
        return 0;
    }
    word = (flag - 1u) / 16u;
    bit = (flag - 1u) % 16u;
    if (word >= YT2_QUEST_FLAG_WORDS) {
        return 0;
    }
    return (party->quest_flags[word] & (0x8000u >> bit)) != 0u;
}

void yt2_party_quest_set(yt2_party *party, unsigned int flag)
{
    unsigned int word;
    unsigned int bit;

    if (party == NULL || flag == 0u) {
        return;
    }
    word = (flag - 1u) / 16u;
    bit = (flag - 1u) % 16u;
    if (word >= YT2_QUEST_FLAG_WORDS) {
        return;
    }
    party->quest_flags[word] |= (uint16_t)(0x8000u >> bit);
}

void yt2_party_quest_clear(yt2_party *party, unsigned int flag)
{
    unsigned int word;
    unsigned int bit;

    if (party == NULL || flag == 0u) {
        return;
    }
    word = (flag - 1u) / 16u;
    bit = (flag - 1u) % 16u;
    if (word >= YT2_QUEST_FLAG_WORDS) {
        return;
    }
    party->quest_flags[word] &= (uint16_t)~(0x8000u >> bit);
}

static const uint8_t *dialogue_header(const uint8_t *bytes, size_t size,
                                      unsigned int npc, uint16_t *word)
{
    size_t at = (size_t)YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                (size_t)npc * YT2_WORLD_DIALOGUE_HEADER_SIZE;

    if (bytes == NULL || at + YT2_WORLD_DIALOGUE_HEADER_SIZE > size) {
        return NULL;
    }
    *word = yt2_read_u16(bytes + at + DIALOGUE_HEADER_KEYWORD_COUNT);
    return bytes + at;
}

int yt2_dialogue_keyword_at(const uint8_t *bytes, size_t size,
                         const yt2_dialogue *dialogue, unsigned int index,
                         yt2_dialogue_keyword *keyword)
{
    size_t at;

    if (bytes == NULL || dialogue == NULL || keyword == NULL || index == 0u ||
        index > dialogue->keyword_count) {
        return YT2_STATUS_ERROR;
    }
    at = (size_t)YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
         (size_t)(dialogue->keyword_start + index - 1u) *
             YT2_WORLD_DIALOGUE_KEYWORD_SIZE;
    if (at + YT2_WORLD_DIALOGUE_KEYWORD_SIZE > size) {
        return YT2_STATUS_ERROR;
    }
    memset(keyword, 0, sizeof(*keyword));
    memcpy(keyword->name, bytes + at, YT2_DIALOGUE_NAME_LENGTH);
    keyword->name[YT2_DIALOGUE_NAME_LENGTH] = '\0';
    keyword->flags = yt2_read_u16(bytes + at + KEYWORD_FLAGS);
    keyword->type = yt2_read_u16(bytes + at + KEYWORD_TYPE);
    keyword->text_start = yt2_read_u16(bytes + at + KEYWORD_TEXT_START);
    keyword->text_count = yt2_read_u16(bytes + at + KEYWORD_TEXT_COUNT);
    keyword->require_a = yt2_read_u16(bytes + at + KEYWORD_REQUIRE_A);
    keyword->require_b = yt2_read_u16(bytes + at + KEYWORD_REQUIRE_B);
    keyword->set_a = yt2_read_u16(bytes + at + KEYWORD_SET_A);
    keyword->set_b = yt2_read_u16(bytes + at + KEYWORD_SET_B);
    keyword->clear_a = yt2_read_u16(bytes + at + KEYWORD_CLEAR_A);
    keyword->clear_b = yt2_read_u16(bytes + at + KEYWORD_CLEAR_B);
    for (unsigned int i = 0u; i < KEYWORD_FLAG_WORDS; i++) {
        uint16_t word = yt2_read_u16(bytes + at + KEYWORD_REQUIRE_FLAGS +
                                     i * 2u);
        uint16_t effect = yt2_read_u16(bytes + at + KEYWORD_EFFECTS + i * 2u);

        keyword->require_flags[i] = (int16_t)word;
        keyword->effects[i] = (int16_t)effect;
    }
    return YT2_STATUS_OK;
}

unsigned int yt2_dialogue_text_lines(const uint8_t *bytes, size_t size,
                                     const yt2_dialogue *dialogue,
                                     unsigned int byte_offset,
                                     unsigned int count, char out[][35])
{
    size_t base = (size_t)YT2_WORLD_DIALOGUE_TEXT_OFFSET +
                  (size_t)dialogue->text_start *
                      YT2_WORLD_DIALOGUE_TEXT_SIZE +
                  byte_offset;
    unsigned int copied = 0u;

    if (bytes == NULL || dialogue == NULL || out == NULL) {
        return 0u;
    }
    while (copied < count) {
        size_t at = base + (size_t)copied * YT2_WORLD_DIALOGUE_TEXT_SIZE;
        unsigned int length = 0u;

        if (at + YT2_WORLD_DIALOGUE_TEXT_SIZE > size) {
            break;
        }
        while (length < YT2_WORLD_DIALOGUE_TEXT_SIZE &&
               bytes[at + length] != 0u) {
            out[copied][length] = (char)bytes[at + length];
            length++;
        }
        out[copied][length] = '\0';
        copied++;
    }
    return copied;
}

int yt2_dialogue_keyword_visible(const yt2_party *party,
                                 const yt2_dialogue *dialogue,
                                 const yt2_dialogue_keyword *keyword)
{
    if (party == NULL || dialogue == NULL || keyword == NULL) {
        return 0;
    }
    /* sub_0B8DE: require_a+require_b == 0 is never listed (the
       HELLO/HELLO-2 chain records are entry points, not topics). */
    if (keyword->require_a == 0u && keyword->require_b == 0u) {
        return 0;
    }
    if (keyword->require_a != 0u &&
        (dialogue->flags_a & keyword->require_a) == 0u) {
        return 0;
    }
    if (keyword->require_b != 0u &&
        (dialogue->flags_b & keyword->require_b) == 0u) {
        return 0;
    }
    for (unsigned int i = 0u; i < KEYWORD_FLAG_WORDS; i++) {
        int16_t flag = keyword->require_flags[i];

        if (flag > 0) {
            if (!yt2_party_quest_test(party, (unsigned int)flag)) {
                return 0;
            }
        } else if (flag < 0) {
            if (yt2_party_quest_test(party, (unsigned int)-flag)) {
                return 0;
            }
        }
    }
    return 1;
}

void yt2_dialogue_apply(yt2_party *party, yt2_dialogue *dialogue,
                        const yt2_dialogue_keyword *keyword, int quest_live)
{
    if (party == NULL || dialogue == NULL || keyword == NULL) {
        return;
    }
    if ((keyword->flags & 0x20u) != 0u) {
        dialogue->saved_a =
            (uint16_t)(dialogue->flags_a & (uint16_t)~keyword->require_a);
        dialogue->saved_b =
            (uint16_t)(dialogue->flags_b & (uint16_t)~keyword->require_b);
    } else if ((keyword->flags & 0x10u) != 0u) {
        dialogue->flags_a = dialogue->saved_a;
        dialogue->flags_b = dialogue->saved_b;
    }
    dialogue->flags_a = (uint16_t)(dialogue->flags_a &
                                   (uint16_t)~keyword->clear_a);
    dialogue->flags_b = (uint16_t)(dialogue->flags_b &
                                   (uint16_t)~keyword->clear_b);
    dialogue->flags_a |= keyword->set_a;
    dialogue->flags_b |= keyword->set_b;
    /* fn_0BC0E: flag 2 records apply their quest effects only under
       v_5060&0x40; every other record applies unconditionally. */
    if ((keyword->flags & 0x02u) == 0u || quest_live) {
        for (unsigned int i = 0u; i < KEYWORD_FLAG_WORDS; i++) {
            int16_t flag = keyword->effects[i];

            if (flag > 0) {
                yt2_party_quest_set(party, (unsigned int)flag);
            } else if (flag < 0) {
                yt2_party_quest_clear(party, (unsigned int)-flag);
            }
        }
    }
}

unsigned int yt2_dialogue_build_menu(const uint8_t *bytes, size_t size,
                                     const yt2_party *party,
                                     yt2_dialogue *dialogue)
{
    unsigned int count = 0u;

    if (bytes == NULL || party == NULL || dialogue == NULL) {
        return 0u;
    }
    for (unsigned int index = 1u; index <= dialogue->keyword_count; index++) {
        yt2_dialogue_keyword keyword;

        if (yt2_dialogue_keyword_at(bytes, size, dialogue, index, &keyword) !=
                YT2_STATUS_OK ||
            !yt2_dialogue_keyword_visible(party, dialogue, &keyword)) {
            continue;
        }
        if (count < YT2_DIALOGUE_MAX_KEYWORDS) {
            dialogue->visible[count] = (uint16_t)index;
            count++;
        }
    }
    dialogue->visible_count = count;
    return count;
}

static void dialogue_transport_buy_cost(unsigned int bits,
                                        uint8_t cost_bcd[4]);

int yt2_dialogue_open(const uint8_t *bytes, size_t size, yt2_party *party,
                      unsigned int npc, yt2_dialogue *dialogue)
{
    const uint8_t *header;
    uint16_t keyword_count = 0u;
    unsigned int current = 1u;
    yt2_dialogue_keyword keyword;

    if (party == NULL || dialogue == NULL) {
        return YT2_STATUS_ERROR;
    }
    header = dialogue_header(bytes, size, npc, &keyword_count);
    if (header == NULL || keyword_count == 0u ||
        keyword_count > YT2_DIALOGUE_MAX_KEYWORDS) {
        return YT2_STATUS_ERROR;
    }
    memset(dialogue, 0, sizeof(*dialogue));
    dialogue->npc = npc;
    dialogue->portrait = yt2_read_u16(header + DIALOGUE_HEADER_PORTRAIT);
    dialogue->speaker = yt2_read_u16(header + DIALOGUE_HEADER_SPEAKER);
    dialogue->keyword_count = keyword_count;
    dialogue->text_count =
        yt2_read_u16(header + DIALOGUE_HEADER_TEXT_COUNT);
    dialogue->keyword_start =
        yt2_read_u16(header + DIALOGUE_HEADER_KEYWORD_START);
    dialogue->text_start = yt2_read_u16(header + DIALOGUE_HEADER_TEXT_START);
    for (unsigned int i = 0u; i < 3u; i++) {
        dialogue->portrait_flags[i] =
            yt2_read_u16(header + DIALOGUE_HEADER_PORTRAIT_WORD + i * 2u);
    }
    dialogue->grant_flag = yt2_read_u16(header + DIALOGUE_HEADER_GRANT_FLAG);
    dialogue->grant_offset =
        yt2_read_u16(header + DIALOGUE_HEADER_GRANT_OFFSET);
    dialogue->grant_amount =
        yt2_read_u16(header + DIALOGUE_HEADER_GRANT_AMOUNT);
    dialogue->grant_bcd = (uint32_t)dialogue->grant_offset |
                          ((uint32_t)dialogue->grant_amount << 16);
    dialogue->skill_word = yt2_read_u16(header + DIALOGUE_HEADER_SKILL_WORD);
    dialogue->challenge_cost[0] =
        (uint8_t)(yt2_read_u16(header + 0x1Cu) & 0xFFu);
    dialogue->challenge_cost[1] =
        (uint8_t)(yt2_read_u16(header + 0x1Cu) >> 8);
    dialogue->challenge_cost[2] =
        (uint8_t)(yt2_read_u16(header + 0x1Eu) & 0xFFu);
    dialogue->challenge_cost[3] =
        (uint8_t)(yt2_read_u16(header + 0x1Eu) >> 8);
    dialogue->price_multiplier =
        yt2_read_u16(header + DIALOGUE_HEADER_PRICE_MULT);
    /* Opening record: the first portrait word whose quest flag is set
       picks records 2/3/4; none set picks record 1 (fn_0C956). */
    for (unsigned int i = 0u; i < 3u; i++) {
        uint16_t word = dialogue->portrait_flags[i];

        if (word != 0u && yt2_party_quest_test(party, word)) {
            current = i + 2u;
            break;
        }
        current = 1u;
    }
    if (current > dialogue->keyword_count) {
        current = 1u;
    }
    dialogue->current = current;
    dialogue->flags_a = 0u;
    dialogue->flags_b = 0u;
    /* Header item (+0x20): held anywhere in the party seeds flags_b. */
    dialogue->header_item = yt2_read_u16(header + DIALOGUE_HEADER_ITEM);
    if (dialogue->header_item != 0u &&
        yt2_party_find_map(party, dialogue->header_item) != 0u) {
        dialogue->flags_b |= 1u;
    }
    if (yt2_dialogue_keyword_at(bytes, size, dialogue, current, &keyword) !=
        YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    yt2_dialogue_apply(party, dialogue, &keyword, 1);
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue->state = YT2_DIALOGUE_OPENING;
    if ((keyword.flags & 0x0080u) != 0u &&
        (keyword.flags & 0x0800u) == 0u &&
        strncmp(keyword.name, "BUY ", 4u) != 0) {
        dialogue->state = YT2_DIALOGUE_RIDDLE;
    } else if ((keyword.flags & 0x0800u) != 0u &&
        (keyword.type & 0x3000u) == 0u) {
        /* fn_07C4A dispatches the opening record through fn_0CB2A too:
           its WaitKey replaces the plain opening wait. */
        dialogue->saved_current = current;
        dialogue->type_word = (uint16_t)(keyword.type | 1u);
        dialogue->state = YT2_DIALOGUE_ARM_WAIT;
    } else if ((keyword.flags & 0x0800u) != 0u) {
        /* loc_0CBB9 entry at open: info paint + recompute owed. */
        dialogue->saved_current = current;
        dialogue->type_word = (uint16_t)(keyword.type | 1u);
        dialogue->recompute_pending =
            (keyword.type & 0x1000u) == 0u;
        if ((keyword.type & 0x1000u) != 0u) {
            dialogue_transport_buy_cost(keyword.text_start,
                                        dialogue->cost_bcd);
            dialogue->transport_info_visible = 1;
            dialogue->member_page_pending = 1;
        }
    }
    return YT2_STATUS_OK;
}

static uint32_t dialogue_bcd_to_u32(const uint8_t bcd[4]);
static void dialogue_u32_to_bcd(uint32_t value, uint8_t bcd[4]);

static int dialogue_skill_test(const yt2_character *speaker,
                               unsigned int flag);
static uint16_t *dialogue_stat_at(yt2_character *member, unsigned int offset);
static void dialogue_train_eligibility(yt2_dialogue *dialogue,
                                       const yt2_character *speaker);
static void dialogue_level_eligibility(yt2_dialogue *dialogue,
                                       yt2_character *speaker);
static void dialogue_skill_eligibility(yt2_dialogue *dialogue,
                                       const yt2_character *speaker);


/* Transport table (DGROUP 77CCh): name 13 bytes, BCD cost at +18. */
static const struct {
    const char *name;
    uint8_t cost[4];    /* +18h BCD (price/sell-back) */
    uint8_t buy_cost[4]; /* +0Eh BCD (fn_19636 COST line) */
    unsigned int uses;   /* +16h word */
    unsigned int fly;    /* +18h word flags */
    unsigned int bit;
} dialogue_transports[4] = {
    {"PEGASUS", {0x00u, 0x00u, 0x50u, 0x00u}, {0x00u, 0x01u, 0x00u, 0x00u},
     1u, 0x8003u, 0x8000u},
    {"GIANT EAGLE", {0x00u, 0x01u, 0x50u, 0x00u}, {0x00u, 0x03u, 0x00u, 0x00u},
     2u, 0x4003u, 0x4000u},
    {"FLYING RUG", {0x00u, 0x02u, 0x50u, 0x00u}, {0x00u, 0x05u, 0x00u, 0x00u},
     4u, 0x2002u, 0x2000u},
    {"MAGIC DRAGON", {0x00u, 0x03u, 0x50u, 0x00u}, {0x00u, 0x07u, 0x00u, 0x00u},
     4u, 0x1001u, 0x1000u},
};

static const void *dialogue_transport_entry(unsigned int bits, int *index)
{
    /* fn_0C82A: first set bit from 0x8000 down picks the entry. */
    for (int i = 0; i < 4; i++) {
        if ((bits & dialogue_transports[i].bit) != 0u) {
            *index = i;
            return dialogue_transports + i;
        }
    }
    return NULL;
}

const char *yt2_dialogue_transport_name(unsigned int bits)
{
    int index = 0;
    const void *entry = dialogue_transport_entry(bits, &index);

    return entry != NULL ? dialogue_transports[index].name : NULL;
}

int yt2_dialogue_transport_row(unsigned int icon_sel, unsigned int click_id,
                               unsigned int *index_out)
{
    unsigned int wanted;
    unsigned int seen = 0u;

    if (index_out == NULL || click_id < 2u || click_id > 5u) {
        return -1;
    }
    wanted = click_id - 1u;
    for (unsigned int i = 0u; i < 4u; i++) {
        if (((icon_sel >> (15u - i)) & 1u) == 0u) {
            continue;
        }
        seen++;
        if (seen == wanted) {
            *index_out = i;
            return (int)i;
        }
    }
    return -1;
}

int yt2_dialogue_transport_remaining(unsigned int index,
                                     unsigned int counter,
                                     unsigned int scene)
{
    unsigned int uses;
    unsigned int fly;

    if (index >= 4u) {
        return -1;
    }
    uses = dialogue_transports[index].uses;
    fly = dialogue_transports[index].fly;
    if (uses <= counter) {
        return -1;
    }
    if (scene < 0x1A4u || scene > 0x474u) {
        if ((fly & 1u) == 0u) {
            return -1;
        }
    } else if ((fly & 2u) == 0u) {
        return -1;
    }
    return (int)(uses - counter);
}

const char *yt2_dialogue_transport_at(unsigned int index)
{
    return index < 4u ? dialogue_transports[index].name : NULL;
}


/* Transport grid pics (DGROUP E5B3h/E1D7h tables, fn_19299):
   terrain pic at entry+10 (12-byte entries), object pic at
   entry+8 (10-byte entries), group 9 (8x8, 576 pics). */
static const uint16_t dialogue_grid_terrain_pic[62] = {
    22u, 23u, 24u, 27u, 30u, 32u, 34u, 24u, 34u, 27u,
    80u, 34u, 24u, 27u, 30u, 32u, 37u, 38u, 39u, 40u,
    41u, 41u, 42u, 42u, 44u, 45u, 37u, 38u, 42u, 42u,
    41u, 41u, 44u, 45u, 42u, 42u, 41u, 41u, 71u, 71u,
    71u, 71u, 71u, 71u, 37u, 38u, 42u, 42u, 44u, 45u,
    37u, 38u, 36u, 36u, 15u, 16u, 15u, 16u, 0u, 0u, 0u, 0u,
};

static const uint16_t dialogue_grid_object_pic[160] = {
    0u, 49u, 64u, 64u, 64u, 64u, 65u, 65u, 65u, 65u,
    66u, 66u, 57u, 58u, 59u, 60u, 61u, 81u, 82u, 83u,
    84u, 33u, 33u, 25u, 26u, 34u, 43u, 28u, 29u, 43u,
    31u, 35u, 43u, 85u, 52u, 55u, 46u, 47u, 48u, 50u,
    51u, 53u, 54u, 56u, 62u, 63u, 63u, 67u, 68u, 69u,
    70u, 86u, 86u, 86u, 86u, 87u, 86u, 86u, 87u, 86u,
    86u, 86u, 88u, 84u, 82u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u,
    0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u, 22u,
    0u, 0u, 78u, 0u, 0u, 106u, 0u, 0u, 0u, 22u,
    0u, 22u, 19u, 0u, 0u, 32u, 0u, 22u, 59u, 0u,
    0u, 80u, 42u, 22u, 0u, 0u, 0u, 32u, 0u, 0u,
    0u, 0u, 2u, 41u, 0u, 0u, 0u, 0u, 11u, 45u,
    0u, 0u, 0u, 5u, 2u, 41u, 0u, 0u, 0u, 2u,
    13u, 42u, 0u, 0u, 0u, 0u, 8u, 71u, 0u, 0u,
    0u, 8u, 5u, 38u, 0u, 0u, 0u, 9u, 4u, 37u,
};

unsigned int yt2_dialogue_grid_terrain_pic(unsigned int terrain)
{
    return terrain < 62u ? dialogue_grid_terrain_pic[terrain] : 0u;
}

unsigned int yt2_dialogue_grid_map_index(unsigned int x, unsigned int y)
{
    return (y / 24u) * 20u + (x / 40u);
}

/* sub_1973D gate: same map always draws; cross-map draws only when
   the party map's mode byte (sub_1924B, v_509A) is 1 and the cell
   map's mode byte is not 2. */
int yt2_dialogue_grid_draws(unsigned int party_x, unsigned int party_y,
                            unsigned int party_mode, unsigned int x,
                            unsigned int y, unsigned int cell_mode)
{
    if (yt2_dialogue_grid_map_index(x, y) ==
        yt2_dialogue_grid_map_index(party_x, party_y)) {
        return 1;
    }
    return party_mode == 1u && cell_mode != 2u;
}

unsigned int yt2_dialogue_grid_object_pic(unsigned int object)
{
    return object < 160u ? dialogue_grid_object_pic[object] : 0u;
}

int yt2_dialogue_transport_cost(unsigned int bits, uint8_t cost_bcd[4])
{
    int index = 0;
    const void *entry = dialogue_transport_entry(bits, &index);

    if (entry == NULL || cost_bcd == NULL) {
        return 0;
    }
    memcpy(cost_bcd, dialogue_transports[index].cost, 4u);
    return 1;
}

/* fn_19636 copies the table +0x0E buy cost into the shared cost
   word at the transport-info entry paint; the buy arm then charges
   exactly that word (loc_0C6D1 vs [5126]). */
static void dialogue_transport_buy_cost(unsigned int bits,
                                        uint8_t cost_bcd[4])
{
    int index = 0;
    const void *entry = dialogue_transport_entry(bits, &index);

    if (entry == NULL || cost_bcd == NULL) {
        return;
    }
    memcpy(cost_bcd, dialogue_transports[index].buy_cost, 4u);
}

static void dialogue_copy_max_cur(yt2_character *speaker);
static unsigned int dialogue_pct(unsigned int value, unsigned int percent);

static void dialogue_skill_set(yt2_character *speaker, unsigned int flag)
{
    unsigned int word;
    unsigned int bit;

    if (speaker == NULL || flag == 0u) {
        return;
    }
    word = (flag - 1u) / 16u;
    bit = (flag - 1u) % 16u;
    if (word >= sizeof(speaker->skill_flags) /
                    sizeof(speaker->skill_flags[0])) {
        return;
    }
    /* Word 6 is the +0x118 word: carried_weight in the record. */
    if (word == 6u) {
        speaker->carried_weight |= (uint16_t)(0x8000u >> bit);
        return;
    }
    speaker->skill_flags[word] |= (uint16_t)(0x8000u >> bit);
}

static void dialogue_skill_eligibility(yt2_dialogue *dialogue,
                                       const yt2_character *speaker)
{
    /* fn_0B86B: BA6 bit 0x8000 when the skill is not known. */
    dialogue->flags_a = (uint16_t)((dialogue->flags_a & 0x1FFFu) | 0x1000u);
    if (!dialogue_skill_test(speaker, dialogue->skill_word)) {
        dialogue->flags_a |= 0x8000u;
    }
}


static void dialogue_arm_state(yt2_dialogue *dialogue,
                               const yt2_dialogue_keyword *keyword)
{
    dialogue->state = (keyword->flags & 0x01u) != 0u
                          ? YT2_DIALOGUE_WAIT_CLOSE
                          : YT2_DIALOGUE_MENU;
}

/* fn_0BF67 skill-learn arm (type_word 0x0400): price record (&0x200)
   sells a skill bit for 1000*mult*level gold; purchase (&2) sets it. */
static int dialogue_skill_arm(const uint8_t *bytes, size_t size,
                              yt2_party *party, yt2_dialogue *dialogue,
                              const yt2_dialogue_keyword *keyword,
                              int quest_live, yt2_character *speaker)
{
    if ((dialogue->type_word & 0x0400u) == 0u || speaker == NULL) {
        return 0;
    }
    if ((keyword->type & 0x0002u) != 0u) {
        uint32_t gold = dialogue_bcd_to_u32(party->gold);
        uint32_t cost = dialogue_bcd_to_u32(dialogue->cost_bcd);

        if (gold < cost) {
            dialogue->price_error = 1;
            dialogue->price_visible = 1;
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        dialogue_u32_to_bcd(gold - cost, party->gold);
        /* sub_0CD5E copy, then the fn_09484 screen; the skill bit
           lands at close (fn_17F4E after sub_0CD36). */
        dialogue_copy_max_cur(speaker);
        /* fn_09484's pool (v_0B28) still holds the price leg's
           header multiplier (loc_0C010): the purchase sells that
           many bonus points, unlike the train arm's CHA leg. */
        dialogue->bonus_skill_pending = 1;
        dialogue_skill_eligibility(dialogue, speaker);
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0001u) != 0u) {
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0004u) != 0u) {
        dialogue_skill_eligibility(dialogue, speaker);
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0200u) != 0u) {
        char number[16];

        yt2_item_format_commas(number, sizeof(number),
                               dialogue->price_multiplier);
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        dialogue->price_type = keyword->type;
        dialogue_u32_to_bcd(1000u * dialogue->price_multiplier *
                                speaker->level,
                            dialogue->cost_bcd);
        {
            char *cursor = dialogue->price_line;
            size_t room = sizeof(dialogue->price_line) - 1u;
            const char *parts[3] = {"TO PURCHASE ", number,
                                    " BONUS POINTS."};

            for (unsigned int i = 0u; i < 3u && room > 0u; i++) {
                size_t length = strlen(parts[i]);

                if (length > room) {
                    length = room;
                }
                memcpy(cursor, parts[i], length);
                cursor += length;
                room -= length;
            }
            *cursor = '\0';
        }
        dialogue->price_visible = 1;
        /* loc_0C010: v_0B28 (the fn_09484 pool) := header +0x18. */
        dialogue->bonus_points = dialogue->price_multiplier;
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    yt2_dialogue_apply(party, dialogue, keyword, quest_live);
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue_arm_state(dialogue, keyword);
    return 1;
}

/* fn_0C64F transport arm (type_word 0x3000): buy (0x1000 branch),
   price/sell-back/restore (plain branch). */
static int dialogue_transport_arm(const uint8_t *bytes, size_t size,
                                  yt2_party *party, yt2_dialogue *dialogue,
                                  const yt2_dialogue_keyword *keyword,
                                  int quest_live, yt2_character *speaker)
{
    if ((dialogue->type_word & 0x3000u) == 0u || speaker == NULL) {
        return 0;
    }
    if ((dialogue->type_word & 0x1000u) != 0u) {
        if ((keyword->type & 0x0004u) != 0u) {
            dialogue->type_word &= (uint16_t)~0x0001u;
            yt2_dialogue_apply(party, dialogue, keyword, quest_live);
            yt2_dialogue_build_menu(bytes, size, party, dialogue);
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        if ((keyword->type & 0x0002u) != 0u) {
            unsigned int bits = keyword->text_start;
            uint32_t gold = dialogue_bcd_to_u32(party->gold);
            uint32_t cost = dialogue_bcd_to_u32(dialogue->cost_bcd);

            if ((speaker->icon_sel & bits) != 0u) {
                dialogue->transport_error = 1;
                dialogue->transport_info_visible = 1;
                dialogue_arm_state(dialogue, keyword);
                return 1;
            }
            if (gold < cost) {
                dialogue->price_error = 1;
                dialogue->transport_info_visible = 1;
                dialogue_arm_state(dialogue, keyword);
                return 1;
            }
            dialogue_u32_to_bcd(gold - cost, party->gold);
            speaker->icon_sel |= (uint16_t)bits;
            if ((bits & 0x8000u) != 0u) {
                speaker->transport[0] = 0u;
            } else if ((bits & 0x4000u) != 0u) {
                speaker->transport[1] = 0u;
            } else if ((bits & 0x2000u) != 0u) {
                speaker->transport[2] = 0u;
            } else if ((bits & 0x1000u) != 0u) {
                speaker->transport[3] = 0u;
            }
            dialogue->transport_bought = 1;
            /* loc_0C759's fn_171AE repaint retains the detail page
               (fn_19636 lines stay, gold updated). */
            dialogue->transport_info_visible = 1;
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        /* Plain fallthrough (e.g. DONE, type 0): fn_0C64F returns
           and the fn_0CB2A loop applies + rebuilds the menu. */
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->flags & 0x0008u) != 0u) {
        /* loc_0C7F5 price display (sets the cost for buy/sell). */
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        dialogue->price_type = keyword->text_start;
        if (!yt2_dialogue_transport_cost(keyword->text_start,
                                         dialogue->cost_bcd)) {
            memset(dialogue->cost_bcd, 0, sizeof(dialogue->cost_bcd));
        }
        dialogue->transport_price_visible = 1;
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0001u) != 0u) {
        dialogue->type_word &= (uint16_t)~0x2001u;
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0004u) != 0u ||
        (keyword->type & 0x0002u) != 0u) {
        yt2_dialogue_keyword saved;
        unsigned int index = dialogue->saved_current;

        if ((keyword->type & 0x0002u) != 0u) {
            /* Sell back (loc_0C89F): clear the bits, refund the
               cost, PlaySFX 7. */
            speaker->icon_sel &= (uint16_t)~dialogue->price_type;
            dialogue_u32_to_bcd(dialogue_bcd_to_u32(party->gold) +
                                    dialogue_bcd_to_u32(dialogue->cost_bcd),
                                party->gold);
            dialogue->arm_sfx = 7u;
        }
        /* loc_0C7CD: recompute flags, restore the arm-entry record. */
        yt2_dialogue_recompute_flags(bytes, size, dialogue, speaker);
        if (index == 0u || index > dialogue->keyword_count ||
            yt2_dialogue_keyword_at(bytes, size, dialogue, index, &saved) !=
                YT2_STATUS_OK) {
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        dialogue->current = index;
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, &saved);
        return 1;
    }
    /* Plain fallthrough (e.g. DONE, type 0): fn_0C64F returns and
       the fn_0CB2A loop applies the record + rebuilds the menu,
       clearing flags_a so no topics remain. */
    yt2_dialogue_apply(party, dialogue, keyword, quest_live);
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue_arm_state(dialogue, keyword);
    return 1;
}


/* Train spell-grant table (DGROUP D28Dh, read blind by fn_0C1E9 at
   class_index*80 + (level/2-1)*4). */
static const uint8_t dialogue_spell_table[1024] = {
    0x05u, 0x00u, 0x00u, 0x00u, 0x07u, 0x00u, 0x0Bu, 0x00u, 0x0Eu, 0x00u, 0x10u, 0x00u, 0x16u, 0x00u, 0x17u, 0x00u,
    0x1Bu, 0x00u, 0x1Du, 0x00u, 0x22u, 0x00u, 0x23u, 0x00u, 0x26u, 0x00u, 0x27u, 0x00u, 0x2Du, 0x00u, 0x2Eu, 0x00u,
    0x34u, 0x00u, 0x37u, 0x00u, 0x3Du, 0x00u, 0x3Fu, 0x00u, 0x44u, 0x00u, 0x45u, 0x00u, 0x49u, 0x00u, 0x4Bu, 0x00u,
    0x4Du, 0x00u, 0x4Fu, 0x00u, 0x51u, 0x00u, 0x52u, 0x00u, 0x55u, 0x00u, 0x00u, 0x00u, 0x59u, 0x00u, 0x5Au, 0x00u,
    0x60u, 0x00u, 0x61u, 0x00u, 0x63u, 0x00u, 0x65u, 0x00u, 0x68u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x05u, 0x00u, 0x00u, 0x00u, 0x07u, 0x00u, 0x0Bu, 0x00u, 0x0Au, 0x00u, 0x0Eu, 0x00u, 0x10u, 0x00u, 0x15u, 0x00u,
    0x0Fu, 0x00u, 0x17u, 0x00u, 0x18u, 0x00u, 0x22u, 0x00u, 0x1Du, 0x00u, 0x27u, 0x00u, 0x21u, 0x00u, 0x2Eu, 0x00u,
    0x35u, 0x00u, 0x37u, 0x00u, 0x2Fu, 0x00u, 0x3Du, 0x00u, 0x44u, 0x00u, 0x34u, 0x00u, 0x49u, 0x00u, 0x4Au, 0x00u,
    0x3Fu, 0x00u, 0x4Fu, 0x00u, 0x51u, 0x00u, 0x52u, 0x00u, 0x54u, 0x00u, 0x00u, 0x00u, 0x5Cu, 0x00u, 0x00u, 0x00u,
    0x5Fu, 0x00u, 0x00u, 0x00u, 0x5Du, 0x00u, 0x00u, 0x00u, 0x65u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x03u, 0x00u, 0x00u, 0x00u, 0x02u, 0x00u, 0x06u, 0x00u, 0x05u, 0x00u, 0x0Bu, 0x00u, 0x0Eu, 0x00u, 0x16u, 0x00u,
    0x10u, 0x00u, 0x14u, 0x00u, 0x17u, 0x00u, 0x1Bu, 0x00u, 0x1Eu, 0x00u, 0x24u, 0x00u, 0x19u, 0x00u, 0x30u, 0x00u,
    0x26u, 0x00u, 0x2Au, 0x00u, 0x31u, 0x00u, 0x00u, 0x00u, 0x37u, 0x00u, 0x00u, 0x00u, 0x3Fu, 0x00u, 0x00u, 0x00u,
    0x45u, 0x00u, 0x00u, 0x00u, 0x52u, 0x00u, 0x00u, 0x00u, 0x4Du, 0x00u, 0x00u, 0x00u, 0x49u, 0x00u, 0x00u, 0x00u,
    0x51u, 0x00u, 0x00u, 0x00u, 0x55u, 0x00u, 0x00u, 0x00u, 0x5Au, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x04u, 0x00u, 0x00u, 0x00u, 0x09u, 0x00u, 0x0Au, 0x00u, 0x0Du, 0x00u, 0x0Fu, 0x00u, 0x16u, 0x00u, 0x18u, 0x00u,
    0x1Cu, 0x00u, 0x1Du, 0x00u, 0x21u, 0x00u, 0x23u, 0x00u, 0x28u, 0x00u, 0x29u, 0x00u, 0x2Cu, 0x00u, 0x2Fu, 0x00u,
    0x33u, 0x00u, 0x36u, 0x00u, 0x3Cu, 0x00u, 0x3Eu, 0x00u, 0x46u, 0x00u, 0x47u, 0x00u, 0x48u, 0x00u, 0x00u, 0x00u,
    0x4Cu, 0x00u, 0x4Eu, 0x00u, 0x53u, 0x00u, 0x00u, 0x00u, 0x56u, 0x00u, 0x00u, 0x00u, 0x57u, 0x00u, 0x5Bu, 0x00u,
    0x5Du, 0x00u, 0x5Eu, 0x00u, 0x62u, 0x00u, 0x66u, 0x00u, 0x67u, 0x00u, 0x69u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x04u, 0x00u, 0x00u, 0x00u, 0x07u, 0x00u, 0x0Au, 0x00u, 0x0Cu, 0x00u, 0x0Fu, 0x00u, 0x0Eu, 0x00u, 0x15u, 0x00u,
    0x18u, 0x00u, 0x1Cu, 0x00u, 0x17u, 0x00u, 0x1Du, 0x00u, 0x21u, 0x00u, 0x29u, 0x00u, 0x19u, 0x00u, 0x2Fu, 0x00u,
    0x35u, 0x00u, 0x36u, 0x00u, 0x2Au, 0x00u, 0x3Cu, 0x00u, 0x33u, 0x00u, 0x47u, 0x00u, 0x48u, 0x00u, 0x4Au, 0x00u,
    0x46u, 0x00u, 0x4Cu, 0x00u, 0x53u, 0x00u, 0x00u, 0x00u, 0x54u, 0x00u, 0x00u, 0x00u, 0x58u, 0x00u, 0x49u, 0x00u,
    0x56u, 0x00u, 0x5Fu, 0x00u, 0x5Du, 0x00u, 0x64u, 0x00u, 0x69u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x03u, 0x00u, 0x00u, 0x00u, 0x04u, 0x00u, 0x06u, 0x00u, 0x0Au, 0x00u, 0x00u, 0x00u, 0x09u, 0x00u, 0x16u, 0x00u,
    0x0Du, 0x00u, 0x1Cu, 0x00u, 0x23u, 0x00u, 0x00u, 0x00u, 0x18u, 0x00u, 0x21u, 0x00u, 0x2Fu, 0x00u, 0x00u, 0x00u,
    0x2Bu, 0x00u, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x36u, 0x00u, 0x00u, 0x00u, 0x33u, 0x00u, 0x41u, 0x00u,
    0x3Cu, 0x00u, 0x00u, 0x00u, 0x46u, 0x00u, 0x00u, 0x00u, 0x4Cu, 0x00u, 0x00u, 0x00u, 0x48u, 0x00u, 0x00u, 0x00u,
    0x53u, 0x00u, 0x00u, 0x00u, 0x4Eu, 0x00u, 0x00u, 0x00u, 0x56u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u,
    0x93u, 0x02u, 0x2Eu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xA6u, 0x02u, 0x1Eu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xA0u,
    0x91u, 0x01u, 0x23u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x44u, 0x02u, 0x19u, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0xA4u, 0x01u, 0x2Eu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xA4u, 0x00u, 0x44u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xABu, 0x00u, 0x33u, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xC3u, 0x00u, 0x44u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xF1u, 0x00u, 0x44u, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x20u,
    0x3Eu, 0x01u, 0x23u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x30u,
    0xA1u, 0x00u, 0x19u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0xC0u, 0x00u, 0x2Eu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0xBFu, 0x00u, 0x3Eu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x8Cu, 0x01u, 0x3Bu, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0xA0u,
    0xA4u, 0x01u, 0x33u, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x70u, 0x01u, 0x36u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x6Au, 0x00u, 0x38u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x20u,
    0x43u, 0x00u, 0x6Bu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0x06u, 0x02u, 0x3Bu, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x20u,
    0x34u, 0x02u, 0x33u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x4Bu, 0x00u, 0x5Bu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0xD6u, 0x00u, 0x44u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xD7u, 0x00u, 0x39u, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x2Bu, 0x01u, 0x5Eu, 0x00u, 0x00u, 0x80u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0xDFu, 0x00u, 0x43u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xE7u, 0x00u, 0x33u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x6Bu, 0x00u, 0x57u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0x04u, 0x01u, 0x4Bu, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x6Cu, 0x00u, 0x3Au, 0x00u, 0x00u, 0x40u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x20u,
    0x07u, 0x01u, 0x4Bu, 0x00u, 0x00u, 0x10u, 0x0Au, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0x58u, 0x00u, 0x67u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x0Cu, 0x00u, 0x13u, 0x00u, 0x00u, 0x00u,
    0xEBu, 0x00u, 0x19u, 0x00u, 0x00u, 0x20u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xF4u, 0x00u, 0x19u, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,
    0xF4u, 0x00u, 0x2Eu, 0x00u, 0x00u, 0x10u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x00u, 0x80u,};

static const char *const dialogue_class_tier1[9] = {
    "FIGHTER", "MERCHANT", "ROGUE", "MONK", "ALCHEMIST", "PALADIN",
    "MAGE", "DRUID", "MARKSMAN",
};
static const char *const dialogue_class_tier2[9] = {
    "WARRIOR", "TINKERER", "THIEF", "CLERIC", "TRANSMUTER", "CAVALIER",
    "WIZARD", "ENCHANTER", "RANGER",
};
static const char *const dialogue_class_tier3[9] = {
    "CHAMPION", "BLACKSMITH", "ASSASSIN", "PRIEST", "HEALER", "HERO",
    "SORCERER", "SAGE", "KNIGHT",
};

/* fn_15D7C percentage: (value * percent + 50) / 100. */
static unsigned int dialogue_pct(unsigned int value, unsigned int percent)
{
    return (value * percent + 50u) / 100u;
}

/* fn_0AB19: add to a stat by slot offset, capped, skipped at zero. */
static void dialogue_stat_add_cap(yt2_character *speaker, unsigned int offset,
                                  unsigned int amount)
{
    uint16_t *stat = dialogue_stat_at(speaker, offset);
    unsigned int cap = offset == 0x52u || offset == 0x92u ||
                               offset == 0x54u || offset == 0x94u
                           ? 9999u
                           : 999u;

    if (stat == NULL || *stat == 0u) {
        return;
    }
    *stat = (uint16_t)(((unsigned int)*stat + amount) > cap
                           ? cap
                           : (unsigned int)*stat + amount);
}

static void dialogue_level_eligibility(yt2_dialogue *dialogue,
                                       yt2_character *speaker)
{
    /* fn_0B8A3 (also at loc_0C231): ready-for-level gates the topic. */
    dialogue->flags_a =
        (uint16_t)((dialogue->flags_a & 0x1FFFu) | 0x1000u);
    yt2_party_level_ready(speaker);
    /* fn_0B8A3: ready paints the fn_16171 side-panel training info. */
    dialogue->train_info_visible = speaker->ready != 0u;
    if (speaker->ready != 0u) {
        dialogue->flags_a |= 0x8000u;
    }
}

/* fn_0C1E9 train arm (type_word 0x4000).  The fn_09484 bonus-spend
   screen after purchase is combat-side (combat.c bonus paint and
   spend keys, entered from the train dismiss). */
static int dialogue_train_arm(const uint8_t *bytes, size_t size,
                              yt2_party *party, yt2_dialogue *dialogue,
                              const yt2_dialogue_keyword *keyword,
                              int quest_live, yt2_character *speaker)
{
    if ((dialogue->type_word & 0x4000u) == 0u || speaker == NULL) {
        return 0;
    }
    if ((keyword->type & 0x0001u) != 0u) {
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0004u) != 0u) {
        dialogue_level_eligibility(dialogue, speaker);
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0002u) != 0u) {
        uint32_t gold = dialogue_bcd_to_u32(party->gold);
        uint32_t cost = dialogue_bcd_to_u32(dialogue->cost_bcd);
        unsigned int klass;
        unsigned int spell_index;
        unsigned int mp_gain;

        if (gold < cost) {
            dialogue->price_error = 1;
            dialogue->price_visible = 1;
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        dialogue_u32_to_bcd(gold - cost, party->gold);
        if (speaker->level < 90u) {
            speaker->level++;
        }
        dialogue_stat_add_cap(
            speaker, 0x92u,
            dialogue_pct(speaker->maximum.attributes.stamina, 30u));
        speaker->current.combat.hit_points =
            speaker->maximum.combat.hit_points;
        klass = (unsigned int)speaker->class_id;
        if (klass > 9u) klass -= 10u;
        if (klass > 9u) klass -= 10u;
        switch (klass) {
        case 8u:
            mp_gain = dialogue_pct(
                dialogue_pct(speaker->maximum.attributes.intelligence, 75u) +
                    dialogue_pct(
                        speaker->maximum.attributes.wisdom, 25u),
                30u);
            break;
        case 5u:
            mp_gain = dialogue_pct(
                dialogue_pct(speaker->maximum.attributes.wisdom,
                             75u) +
                    dialogue_pct(speaker->maximum.attributes.intelligence,
                                 25u),
                30u);
            break;
        case 6u:
            mp_gain = dialogue_pct(
                dialogue_pct(speaker->maximum.attributes.wisdom, 50u),
                30u);
            break;
        case 9u:
            mp_gain = dialogue_pct(
                dialogue_pct(speaker->maximum.attributes.intelligence, 50u),
                30u);
            break;
        case 4u:
            mp_gain = dialogue_pct(speaker->maximum.attributes.wisdom,
                                   30u);
            break;
        default:
            mp_gain = dialogue_pct(speaker->maximum.attributes.intelligence,
                                   30u);
            break;
        }
        dialogue->bonus_points =
            dialogue_pct(speaker->maximum.attributes.charisma, 13u);
        if (dialogue->bonus_points > 15u) {
            dialogue->bonus_points = 15u;
        }
        dialogue_stat_add_cap(speaker, 0x94u, mp_gain);
        speaker->current.combat.magic_points =
            speaker->maximum.combat.magic_points;
        for (unsigned int offset = 0x7Cu; offset <= 0x86u; offset += 2u) {
            dialogue_stat_add_cap(speaker, offset, 2u);
        }
        for (unsigned int offset = 0x98u; offset <= 0xBCu; offset += 2u) {
            dialogue_stat_add_cap(speaker, offset, 2u);
        }
        dialogue->train_spells_visible = 0;
        /* B1 nests the spell grant under the MPmax!=0 receipt leg. */
        if ((speaker->level % 2u) == 0u && speaker->level >= 2u &&
            speaker->maximum.combat.magic_points != 0u) {
            unsigned int raw = (unsigned int)speaker->class_id;
            unsigned int at;

            if (raw >= 24u) {
                spell_index = raw - 24u;
            } else if (raw >= 14u) {
                spell_index = raw - 14u;
            } else {
                spell_index = raw >= 4u ? raw - 4u : 0u;
            }
            at = spell_index * 80u + (speaker->level / 2u - 1u) * 4u;
            for (unsigned int j = 0u; j < 2u; j++) {
                unsigned int spell =
                    (unsigned int)dialogue_spell_table[at + j * 2u] |
                    ((unsigned int)dialogue_spell_table[at + j * 2u + 1u]
                     << 8);

                if (spell != 0u && (spell - 1u) / 16u < YT2_SPELLBOOK_WORDS) {
                    speaker->spellbook[(spell - 1u) / 16u] |=
                        (uint16_t)(0x8000u >> ((spell - 1u) % 16u));
                    dialogue->train_spells_visible = 1;
                }
            }
        }
        dialogue->train_congrats_visible = 0;
    dialogue->bonus_started = 0;
        if (speaker->level == 10u || speaker->level == 30u) {
            unsigned int promoted = (unsigned int)speaker->class_id + 10u;
            const char *const *tier = dialogue_class_tier1;
            unsigned int tier_class = promoted;
            unsigned int index;

            speaker->class_id = (yt2_class)promoted;
            if (promoted > 19u) {
                tier = dialogue_class_tier3;
                tier_class = promoted - 20u;
            } else if (promoted > 9u) {
                tier = dialogue_class_tier2;
                tier_class = promoted - 10u;
            }
            index = tier_class >= 1u ? tier_class - 1u : 0u;
            if (index > 8u) {
                index = 8u;
            }
            memset(dialogue->train_class_line, 0,
                   sizeof(dialogue->train_class_line));
            memcpy(dialogue->train_class_line, tier[index],
                   strlen(tier[index]));
            dialogue->train_congrats_visible = 1;
        }
        /* sub_0CD5E + fn_0AB61 before the receipt wait; B1 then
           reruns fn_0B8A3 eligibility (ready + side-panel info). */
        dialogue_copy_max_cur(speaker);
        yt2_party_rederive(speaker);
        dialogue_level_eligibility(dialogue, speaker);
        dialogue->train_receipt_visible = 1;
        dialogue->train_level = speaker->level;
        dialogue->train_max_hp = speaker->maximum.combat.hit_points;
        dialogue->train_max_mp = speaker->maximum.combat.magic_points;
        dialogue->state = YT2_DIALOGUE_TRAIN_WAIT;
        return 1;
    }
    if ((keyword->type & 0x0800u) != 0u) {
        if (speaker->level + 1u > dialogue->grant_amount) {
            dialogue->train_cap_visible = 1;
            yt2_dialogue_build_menu(bytes, size, party, dialogue);
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        dialogue->price_type = keyword->type;
        dialogue_u32_to_bcd(100u * dialogue->price_multiplier *
                                speaker->level,
                            dialogue->cost_bcd);
        snprintf(dialogue->price_line, sizeof(dialogue->price_line),
                 "TO TRAIN TO LEVEL %u.", speaker->level + 1u);
        dialogue->price_visible = 1;
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    yt2_dialogue_apply(party, dialogue, keyword, quest_live);
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue_arm_state(dialogue, keyword);
    return 1;
}


/* Skill names by stat slot offset (DGROUP 540Ch table). */
static const struct {
    unsigned int offset;
    const char *name;
} dialogue_skill_names[] = {
    {124u, "STRENGTH"}, {126u, "DEXTERITY"}, {128u, "STAMINA"},
    {130u, "INTELLIGENCE"}, {132u, "WISDOM"}, {136u, "PROJECTILE ACCURACY"},
    {138u, "PROJECTILE DAMAGE"}, {140u, "BATTLE ACCURACY"},
    {142u, "BATTLE DAMAGE"}, {144u, "ABSORPTION"}, {146u, "HIT POINTS"},
    {148u, "MAGIC POINTS"}, {170u, "REPAIR"}, {152u, "SURVIVAL"},
    {174u, "LINGUISTICS"}, {172u, "THIEVRY"}, {134u, "CHARISMA"},
    {176u, "CHEMISTRY"}, {166u, "NAVIGATION"}, {162u, "CASTING"},
    {164u, "MAPPING"}, {168u, "BARTERING"},
};

static const char *dialogue_challenge_skill_name(unsigned int offset)
{
    for (unsigned int i = 0u;
         i < sizeof(dialogue_skill_names) / sizeof(dialogue_skill_names[0]);
         i++) {
        if (dialogue_skill_names[i].offset == offset) {
            return dialogue_skill_names[i].name;
        }
    }
    return "";
}

/* loc_0BCE8 tail: restore the arm-entry record (apply + paint). */
static void dialogue_challenge_restore(const uint8_t *bytes, size_t size,
                                       yt2_party *party,
                                       yt2_dialogue *dialogue, int quest_live)
{
    yt2_dialogue_keyword saved;
    unsigned int index = dialogue->saved_current;

    dialogue->type_word |= 1u;
    if (index == 0u || index > dialogue->keyword_count ||
        yt2_dialogue_keyword_at(bytes, size, dialogue, index, &saved) !=
            YT2_STATUS_OK) {
        dialogue->state = YT2_DIALOGUE_MENU;
        return;
    }
    dialogue->current = index;
    dialogue->receipt_visible = 0;
    yt2_dialogue_apply(party, dialogue, &saved, quest_live);
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue_arm_state(dialogue, &saved);
}

/* fn_0BCB3 skill-challenge arm (type_word 0x0800). */
static int dialogue_challenge_arm(const uint8_t *bytes, size_t size,
                                  yt2_party *party, yt2_dialogue *dialogue,
                                  const yt2_dialogue_keyword *keyword,
                                  int quest_live, yt2_character *speaker)
{
    if ((dialogue->type_word & 0x0800u) == 0u || speaker == NULL) {
        return 0;
    }
    if ((keyword->type & 0x0001u) != 0u) {
        dialogue_challenge_restore(bytes, size, party, dialogue, quest_live);
        return 1;
    }
    if ((keyword->type & 0x0004u) != 0u) {
        dialogue_skill_eligibility(dialogue, speaker);
        dialogue_challenge_restore(bytes, size, party, dialogue, quest_live);
        return 1;
    }
    if ((keyword->type & 0x0002u) != 0u) {
        uint32_t gold = dialogue_bcd_to_u32(party->gold);
        uint32_t cost = dialogue_bcd_to_u32(dialogue->challenge_cost);
        uint16_t *stat = dialogue_stat_at(speaker, dialogue->grant_offset);

        if (gold < cost) {
            dialogue->price_error = 1;
            dialogue->challenge_price_visible = 1;
            dialogue_arm_state(dialogue, keyword);
            return 1;
        }
        dialogue_u32_to_bcd(gold - cost, party->gold);
        if (stat != NULL &&
            (int16_t)dialogue->grant_amount <= (int16_t)*stat) {
            uint32_t reward = cost * dialogue->price_multiplier;

            dialogue_u32_to_bcd(gold - cost + reward, party->gold);
            dialogue->challenge_reward = reward;
            dialogue_skill_set(speaker, dialogue->skill_word);
            dialogue->challenge_result = 1;
            dialogue->challenge_sfx = 7u;
        } else {
            dialogue->challenge_result = 2;
            dialogue->challenge_sfx = 3u;
        }
        dialogue->state = YT2_DIALOGUE_CHALLENGE_WAIT;
        return 1;
    }
    if ((keyword->type & 0x0400u) != 0u) {
        char line[48];

        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        dialogue->price_type = keyword->type;
        memcpy(dialogue->cost_bcd, dialogue->challenge_cost, 4u);
        snprintf(line, sizeof(line), "CHALLENGE OF %s",
                 dialogue_challenge_skill_name(dialogue->grant_offset));
        memset(dialogue->price_line, 0, sizeof(dialogue->price_line));
        memcpy(dialogue->price_line, line, strlen(line));
        dialogue->challenge_price_visible = 1;
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_arm_state(dialogue, keyword);
        return 1;
    }
    yt2_dialogue_apply(party, dialogue, keyword, quest_live);
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue_arm_state(dialogue, keyword);
    return 1;
}

/* Container leg of the header-item seed (fn_0CE82 at fn_07C4A
   entry): a header item held only inside a member bag also seeds
   flags_b bit 0. The caller flushes staged stores first. */
void yt2_dialogue_seed_bags(yt2_party *party, const yt2_items *items,
                            uint8_t *stores, size_t stores_size,
                            yt2_dialogue *dialogue)
{
    uint16_t *cell_id = NULL;
    uint16_t *cell_count = NULL;
    unsigned int member_slot = 0u;

    if (party == NULL || items == NULL || stores == NULL ||
        dialogue == NULL || dialogue->header_item == 0u) {
        return;
    }
    if (yt2_party_bag_find(party, items, stores, stores_size,
                           dialogue->header_item, &cell_id, &cell_count,
                           &member_slot)) {
        dialogue->flags_b |= 1u;
    }
}

int yt2_dialogue_opener_saved(yt2_party *party)
{
    unsigned int slot;

    if (party == NULL) {
        return 0;
    }
    slot = party->active[0];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return 0;
    }
    if ((party->roster[slot - 1u].status & 0x1C40u) != 0u) {
        party->active[0] = 0u;
        return -1;
    }
    return (int)slot;
}

void yt2_dialogue_refresh_eligibility(yt2_dialogue *dialogue,
                                      yt2_character *speaker)
{
    if (dialogue == NULL || speaker == NULL) {
        return;
    }
    if ((dialogue->type_word & 0x8000u) != 0u) {
        dialogue_train_eligibility(dialogue, speaker);
    } else if ((dialogue->type_word & 0x4000u) != 0u) {
        dialogue_level_eligibility(dialogue, speaker);
    } else if ((dialogue->type_word & 0x0C00u) != 0u) {
        dialogue_skill_eligibility(dialogue, speaker);
    }
}

void yt2_dialogue_restore_saved(const uint8_t *bytes, size_t size,
                                yt2_party *party, yt2_dialogue *dialogue)
{
    unsigned int index;

    if (bytes == NULL || party == NULL || dialogue == NULL) {
        return;
    }
    index = dialogue->saved_current;
    if (index == 0u || index > dialogue->keyword_count ||
        yt2_dialogue_keyword_at(bytes, size, dialogue, index,
                                &(yt2_dialogue_keyword){0}) !=
            YT2_STATUS_OK) {
        return;
    }
    dialogue->current = index;
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue->state = YT2_DIALOGUE_MENU;
}

int yt2_dialogue_translator_saved(yt2_party *party)
{
    unsigned int slot;

    if (party == NULL) {
        return 0;
    }
    slot = party->active[3];
    if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
        return 0;
    }
    if ((party->roster[slot - 1u].status & 0x1C40u) != 0u) {
        party->active[3] = 0u;
        return -1;
    }
    return (int)slot;
}

int yt2_dialogue_speaker_word(const uint8_t *bytes, size_t size,
                              unsigned int npc)
{
    size_t at = (size_t)YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                (size_t)npc * YT2_WORLD_DIALOGUE_HEADER_SIZE;

    if (bytes == NULL || at + YT2_WORLD_DIALOGUE_HEADER_SIZE > size) {
        return -1;
    }
    return (int)yt2_read_u16(bytes + at + DIALOGUE_HEADER_SPEAKER);
}

void yt2_dialogue_tier(const yt2_party *party, const yt2_dialogue *dialogue,
                       unsigned int *bank, unsigned int *zeros)
{
    static const struct {
        unsigned int speaker;
        unsigned int bank;
        unsigned int lo, mid, hi, top;
    } tiers[3] = {
        {2u, 1u, 65u, 70u, 75u, 80u},
        {6u, 3u, 75u, 80u, 85u, 90u},
        {4u, 2u, 85u, 90u, 95u, 105u},
    };
    unsigned int linguistics;

    *bank = 0u;
    *zeros = 5u;
    if (party == NULL || dialogue == NULL || dialogue->speaker == 0u ||
        dialogue->translator_slot == 0u ||
        dialogue->translator_slot > YT2_ROSTER_SLOTS) {
        return;
    }
    linguistics = party->roster[dialogue->translator_slot - 1u]
                      .current.skills.linguistics;
    for (unsigned int i = 0u; i < 3u; i++) {
        if (dialogue->speaker != tiers[i].speaker) {
            continue;
        }
        if (linguistics >= tiers[i].top) {
            return;
        }
        *bank = tiers[i].bank;
        if (linguistics >= tiers[i].hi) {
            *zeros = 4u;
        } else if (linguistics >= tiers[i].mid) {
            *zeros = 2u;
        } else if (linguistics >= tiers[i].lo) {
            *zeros = 1u;
        } else {
            *zeros = 0u;
        }
        return;
    }
}

/* sub_0CD5E/sub_0CD36: bonus-screen maximum<->current copies. */
static void dialogue_copy_max_cur(yt2_character *speaker)
{
    if (speaker != NULL) {
        speaker->current = speaker->maximum;
    }
}

int yt2_dialogue_bonus_spend(yt2_dialogue *dialogue, yt2_character *speaker,
                             unsigned int id, int delta)
{
    uint16_t *current;
    uint16_t *maximum;
    unsigned int offset;

    if (dialogue == NULL || speaker == NULL) {
        return 0;
    }
    if (id >= 4u && id <= 9u) {
        offset = 0x3Cu + (id - 4u) * 2u;
    } else if (id >= 10u && id <= 22u) {
        offset = 0x58u + (id - 10u) * 2u;
    } else {
        return 0;
    }
    current = dialogue_stat_at(speaker, offset);
    maximum = dialogue_stat_at(speaker, offset + 0x40u);
    if (current == NULL || maximum == NULL) {
        return 0;
    }
    if (delta > 0) {
        if (dialogue->bonus_points == 0u || *current >= 999u) {
            return 0;
        }
        (*current)++;
        dialogue->bonus_points--;
        return 1;
    }
    if (*current == *maximum) {
        return 0;
    }
    (*current)--;
    dialogue->bonus_points++;
    return 1;
}


/* Bonus-screen close copies (sub_0CD36 + fn_17F4E for skill buys). */
void yt2_dialogue_bonus_copy_back(yt2_dialogue *dialogue,
                                  yt2_character *speaker)
{
    if (dialogue == NULL || speaker == NULL) {
        return;
    }
    speaker->maximum = speaker->current;
    if (dialogue->bonus_skill_pending) {
        dialogue->bonus_skill_pending = 0;
        dialogue_skill_set(speaker, dialogue->skill_word);
        dialogue_skill_eligibility(dialogue, speaker);
    }
}

int yt2_dialogue_spell_record(const uint8_t *bytes, size_t size,
                              unsigned int id, yt2_cast_spell *record)
{
    size_t at;

    if (bytes == NULL || record == NULL || id == 0u || id > 105u) {
        return YT2_STATUS_ERROR;
    }
    at = (size_t)YT2_SPELLS_OFFSET + (size_t)(id - 1u) * 80u;
    if (at + 80u > size) {
        return YT2_STATUS_ERROR;
    }
    memset(record, 0, sizeof(*record));
    memcpy(record->name, bytes + at, 21u);
    record->name[21] = '\0';
    record->mp_cost = yt2_read_u16(bytes + at + 0x18u);
    record->nuore_cost = yt2_read_u16(bytes + at + 0x1Au);
    record->ore_cost = yt2_read_u16(bytes + at + 0x1Cu);
    record->fx = yt2_read_u16(bytes + at + 0x20u);
    record->status = yt2_read_u16(bytes + at + 0x22u);
    record->amount = yt2_read_u16(bytes + 0x24u + at);
    record->aux = yt2_read_u16(bytes + at + 0x26u);
    record->word20 = yt2_read_u16(bytes + at + 0x28u);
    record->w74 = yt2_read_u16(bytes + at + 0x1Eu);
    record->req_level = yt2_read_u16(bytes + at + 0x16u);
    record->w80 = yt2_read_u16(bytes + at + 0x2Au);
    record->w82 = yt2_read_u16(bytes + at + 0x2Cu);
    record->w84 = yt2_read_u16(bytes + at + 0x2Eu);
    record->w86 = yt2_read_u16(bytes + at + 0x30u);
    record->w88 = yt2_read_u16(bytes + at + 0x32u);
    record->w8a = yt2_read_u16(bytes + at + 0x34u);
    record->w8c = yt2_read_u16(bytes + at + 0x36u);
    record->w8e = yt2_read_u16(bytes + at + 0x38u);
    record->w90 = yt2_read_u16(bytes + at + 0x3Au);
    record->w92 = yt2_read_u16(bytes + at + 0x3Cu);
    record->w94 = yt2_read_u16(bytes + at + 0x3Eu);
    record->w96 = yt2_read_u16(bytes + at + 0x40u);
    record->w98 = yt2_read_u16(bytes + at + 0x42u);
    record->w9a = yt2_read_u16(bytes + at + 0x44u);
    record->flags1 = yt2_read_u16(bytes + at + 0x46u);
    record->flags2 = yt2_read_u16(bytes + at + 0x48u);
    record->flagsA0 = yt2_read_u16(bytes + at + 0x4Au);
    record->flags3 = yt2_read_u16(bytes + at + 0x4Cu);
    memcpy(record->shade, bytes + at + 0x36u, 6u);
    memcpy(record->shade_burst, bytes + at + 0x3Cu, 6u);
    return YT2_STATUS_OK;
}

void yt2_dialogue_shade_map(const uint8_t src[6], uint16_t map[16])
{
    for (unsigned int i = 0u; i < 16u; i++) {
        map[i] = 0u;
    }
    if (src == NULL) {
        return;
    }
    for (unsigned int i = 0u; i < 6u; i++) {
        uint8_t b = src[i];

        map[i] = (uint16_t)(((uint16_t)(b >> 4) << 8) | (b & 0x0Fu));
    }
}

uint8_t yt2_dialogue_shade_pixel(uint8_t pixel, const uint16_t map[16])
{
    unsigned int row = pixel >> 4;

    if (map == NULL) {
        return pixel;
    }
    for (unsigned int i = 0u; i < 16u; i++) {
        unsigned int entry = map[i];
        unsigned int brow = (entry >> 8) & 0xFFu;
        unsigned int blow = entry & 0xFFu;

        if (entry == 0u || row < brow) {
            break;
        }
        if (row != brow) {
            continue;
        }
        if (blow == 0x0Fu) {
            return 0xFFu;
        }
        return (uint8_t)((blow << 4) | (pixel & 0x0Fu));
    }
    return pixel;
}

uint16_t yt2_dialogue_spell_roll_damage(uint16_t base, uint16_t defense,
                                        uint16_t mult, uint16_t roll)
{
    uint16_t margin;
    uint16_t scaled;

    if (mult == 0u || base < defense) {
        return 0u;
    }
    margin = (uint16_t)(base - defense);
    if (margin < roll) {
        return 0u;
    }
    scaled = (uint16_t)(((uint32_t)mult * margin + 50u) / 100u);
    return scaled == 0u ? 1u : scaled;
}

uint16_t yt2_dialogue_spell_status_bits(const yt2_cast_spell *record,
                                        uint16_t vuln_status)
{
    static const uint16_t bits[6] = {0x8000u, 0x4000u, 0x2000u,
                                     0x1000u, 0x0800u, 0x0400u};
    uint16_t out = 0u;

    if (record == NULL) {
        return 0u;
    }
    for (unsigned int i = 0u; i < 6u; i++) {
        if ((record->flagsA0 & bits[i]) != 0u &&
            (vuln_status & bits[i]) == 0u) {
            out = (uint16_t)(out | bits[i]);
        }
    }
    return out;
}

int yt2_dialogue_spell_zeroed(const yt2_cast_spell *record,
                              uint16_t vuln_status)
{
    static const uint16_t bits[4] = {0x0008u, 0x0004u, 0x0002u, 0x0001u};

    if (record == NULL) {
        return 0;
    }
    for (unsigned int i = 0u; i < 4u; i++) {
        if ((record->flagsA0 & bits[i]) != 0u &&
            (vuln_status & bits[i]) != 0u) {
            return 1;
        }
    }
    return (record->flagsA0 & 0x0010u) != 0u &&
           (vuln_status & 0x0010u) != 0u;
}

int yt2_dialogue_spell_resisted(const yt2_cast_spell *record,
                                uint16_t vuln_resist)
{
    static const uint16_t bits[7] = {0x8000u, 0x4000u, 0x2000u, 0x1000u,
                                     0x0800u, 0x0400u, 0x0200u};

    if (record == NULL) {
        return 0;
    }
    for (unsigned int i = 0u; i < 7u; i++) {
        if ((record->flags3 & bits[i]) != 0u &&
            (vuln_resist & bits[i]) != 0u) {
            return 1;
        }
    }
    return 0;
}

unsigned int yt2_dialogue_spell_drain_stat(const yt2_cast_spell *record)
{
    if (record == NULL) {
        return 0u;
    }
    if ((record->flagsA0 & 0x0200u) != 0u) {
        return 1u;
    }
    if ((record->flagsA0 & 0x0100u) != 0u) {
        return 2u;
    }
    if ((record->flagsA0 & 0x0080u) != 0u) {
        return 3u;
    }
    if ((record->flagsA0 & 0x0040u) != 0u) {
        return 4u;
    }
    if ((record->flagsA0 & 0x0020u) != 0u) {
        return 5u;
    }
    return 0u;
}

int yt2_dialogue_ward_cast(yt2_party *party, const yt2_cast_spell *record)
{
    static const uint16_t bits[6] = {0x8100u, 0x8080u, 0x8040u,
                                     0x8020u, 0x8010u, 0x8008u};

    if (party == NULL || record == NULL || record->w80 == 0u ||
        record->w80 > 6u) {
        return 0;
    }
    party->ward_timers[record->w80 - 1u] = record->w82;
    party->transfer_flags |= bits[record->w80 - 1u];
    return 1;
}

void yt2_dialogue_teleport_step(const yt2_cast_spell *record,
                                uint16_t facing, int *dx, int *dy,
                                unsigned int *distance)
{
    /* Bay direction tables (loc_1C97E): each bay rotates the facing
       bit -> step mapping; steps: N(0,-1) S(0,1) E(1,0) W(-1,0). */
    static const int steps[4][4][2] = {
        /* w8C: 8000 N, 1000 E, 4000 S, else W */
        {{0, -1}, {1, 0}, {0, 1}, {-1, 0}},
        /* w8E: 8000 S, 1000 W, 4000 N, else E */
        {{0, 1}, {-1, 0}, {0, -1}, {1, 0}},
        /* w90: 8000 W, 1000 N, 4000 E, else S */
        {{-1, 0}, {0, -1}, {1, 0}, {0, 1}},
        /* w92: 8000 E, 1000 S, 4000 W, else N */
        {{1, 0}, {0, 1}, {-1, 0}, {0, -1}},
    };
    unsigned int bay;
    unsigned int pick;

    if (dx != NULL) {
        *dx = 0;
    }
    if (dy != NULL) {
        *dy = 0;
    }
    if (distance != NULL) {
        *distance = 0u;
    }
    if (record == NULL) {
        return;
    }
    if (record->w8c != 0u) {
        bay = 0u;
    } else if (record->w8e != 0u) {
        bay = 1u;
    } else if (record->w90 != 0u) {
        bay = 2u;
    } else if (record->w92 != 0u) {
        bay = 3u;
    } else {
        return;
    }
    if ((facing & 0x8000u) != 0u) {
        pick = 0u;
    } else if ((facing & 0x1000u) != 0u) {
        pick = 1u;
    } else if ((facing & 0x4000u) != 0u) {
        pick = 2u;
    } else {
        pick = 3u;
    }
    if (dx != NULL) {
        *dx = steps[bay][pick][0];
    }
    if (dy != NULL) {
        *dy = steps[bay][pick][1];
    }
    if (distance != NULL) {
        *distance = bay == 0u ? record->w8c
                    : bay == 1u ? record->w8e
                    : bay == 2u ? record->w90
                                : record->w92;
    }
}

void yt2_dialogue_camp_advance(yt2_party *party, unsigned int units)
{
    if (party == NULL) {
        return;
    }
    party->scene = (uint16_t)(party->scene + units);
    if (party->scene >= 0x59Fu) {
        yt2_party_transport_reset(party);
        party->scene = (uint16_t)(party->scene - 0x5A0u);
        if (party->scene == 0u) {
            party->scene = 1u;
        }
        party->day++;
        if (party->day == 31u) {
            party->day = 1u;
            party->month++;
            /* loc_0E8AE (camp wrap only, unlike fn_10073): the year
               increments at month 13 but the month word is NOT reset. */
            if (party->month == 13u) {
                party->year++;
            }
        }
    }
}

/* fn_179C4 consume shape for one cell: stackable rows (param-row
   word1 &1) decrement and clear only at zero; other rows clear the
   cell outright (all food ids are non-stackable).  Without an items
   table (the plain camp_rest unit path) the decrement shape is kept. */
static int dialogue_camp_stackable(const yt2_items *items, unsigned int id)
{
    const uint8_t *def;
    const uint8_t *row;

    if (items == NULL) {
        return 1;
    }
    def = yt2_item_def(items, id);
    if (def == NULL) {
        return 1;
    }
    row = yt2_item_param_row(items, def);
    return row != NULL && (yt2_read_u16(row + 2u) & 1u) != 0u;
}

/* Container-leg store walk (sub_0CF91 -> sub_0D016 -> sub_0D08E):
   scan one store's 8 cells in order, skipping holes; the first
   food-range cell hits, and a container cell descends (depth < 3)
   before the next cell is considered.  chain[0..depth-1] already
   holds the store indices outermost..innermost on entry; on a
   hit the cell pointers address the innermost store cell. */
static int dialogue_camp_store_scan(const yt2_items *items,
                                    uint8_t *stores, size_t stores_size,
                                    uint8_t *store,
                                    unsigned int depth,
                                    unsigned int *chain,
                                    uint16_t **cell_id,
                                    uint16_t **cell_count,
                                    unsigned int *found_id,
                                    unsigned int *found_depth)
{
    for (unsigned int i = 0u; i < YT2_CONTAINER_CELLS; i++) {
        uint16_t cid = yt2_read_u16(store + 2u + i * 4u);
        const uint8_t *def;

        if (cid == 0u) {
            continue;
        }
        if (cid >= 0x36u && cid <= 0x40u) {
            *cell_id = (uint16_t *)(store + 2u + i * 4u);
            *cell_count = (uint16_t *)(store + 4u + i * 4u);
            *found_id = cid;
            *found_depth = depth;
            return 1;
        }
        if (depth >= 3u) {
            continue;
        }
        def = yt2_item_def(items, cid);
        if (def != NULL && (yt2_read_u16(def + 12u) & 0x2000u) != 0u) {
            unsigned int child = yt2_read_u16(store + 4u + i * 4u);
            size_t base = (size_t)child * YT2_SAVE_STORE_SIZE;

            if (base + YT2_SAVE_STORE_SIZE > stores_size) {
                continue;
            }
            chain[depth] = child;
            if (dialogue_camp_store_scan(items, stores, stores_size,
                                         stores + base, depth + 1u,
                                         chain, cell_id, cell_count,
                                         found_id, found_depth)) {
                return 1;
            }
        }
    }
    return 0;
}

static int dialogue_camp_bag_search(const yt2_items *items,
                                    uint8_t *stores, size_t stores_size,
                                    unsigned int store_index,
                                    unsigned int *chain,
                                    uint16_t **cell_id,
                                    uint16_t **cell_count,
                                    unsigned int *found_id,
                                    unsigned int *found_depth)
{
    size_t base = (size_t)store_index * YT2_SAVE_STORE_SIZE;

    if (stores == NULL || base + YT2_SAVE_STORE_SIZE > stores_size) {
        return 0;
    }
    chain[0] = store_index;
    return dialogue_camp_store_scan(items, stores, stores_size,
                                    stores + base, 1u, chain, cell_id,
                                    cell_count, found_id, found_depth);
}

/* fn_179C4 store leg (sub_17C9D): a stackable row decrements the
   cell and drops no weight while it survives; a clear subtracts
   the def weight once from the owner's carried weight and from
   every ancestor store's header word (5108/510E/510A chain). */
static void dialogue_camp_consume_store(uint16_t *cell_id,
                                        uint16_t *cell_count,
                                        unsigned int id,
                                        const yt2_items *items,
                                        uint8_t *stores,
                                        size_t stores_size,
                                        const unsigned int *chain,
                                        unsigned int chain_len,
                                        yt2_character *member)
{
    const uint8_t *def = yt2_item_def(items, id);
    uint16_t weight = def != NULL ? yt2_read_u16(def + 10u) : 0u;

    if (dialogue_camp_stackable(items, id) && *cell_count > 1u) {
        (*cell_count)--;
        return;
    }
    *cell_id = 0u;
    *cell_count = 0u;
    if (member != NULL) {
        member->carried_weight =
            (uint16_t)(member->carried_weight - weight);
    }
    for (unsigned int i = 0u; i < chain_len; i++) {
        size_t base = (size_t)chain[i] * YT2_SAVE_STORE_SIZE;

        if (base + YT2_SAVE_STORE_SIZE <= stores_size) {
            yt2_write_u16(stores + base,
                          (uint16_t)(yt2_read_u16(stores + base) - weight));
        }
    }
    /* fn_179C4 always makes all three sub_17C9D calls (5108, then
       510E, then 510A); slots past the found depth still hold the
       zero-initialized store index 0, so a depth-1 clear subtracts
       the weight from store 0's header twice more (depth 2: once)
       on top of the ancestry chain above. */
    for (unsigned int i = chain_len; i < 3u; i++) {
        if (YT2_SAVE_STORE_SIZE <= stores_size) {
            yt2_write_u16(stores,
                          (uint16_t)(yt2_read_u16(stores) - weight));
        }
    }
}

static int dialogue_camp_is_container(const yt2_items *items,
                                      unsigned int id)
{
    const uint8_t *def = yt2_item_def(items, id);

    return def != NULL && (yt2_read_u16(def + 12u) & 0x2000u) != 0u;
}

/* One food unit (fn_0CE82 + fn_179C4): pool first, then assigned
   packs; ids 0x36..0x40 inclusive.  fn_179C4 pool/pack consume:
   param-row word1 bit0 set decrements the stack, otherwise the
   whole cell is consumed (pack leg also drops its weight).  All
   shipped foods have bit0 clear, so one stack feeds once. */
static void dialogue_camp_consume(yt2_item *slot, const yt2_items *items,
                                  yt2_character *member)
{
    unsigned int id = slot->id;
    const uint8_t *def = items != NULL ? yt2_item_def(items, id) : NULL;
    const uint8_t *row = def != NULL ? yt2_item_param_row(items, def)
                                     : NULL;

    if ((row == NULL || (yt2_read_u16(row + 2u) & 1u) != 0u) &&
        slot->count > 1u) {
        slot->count--;
        return;
    }
    slot->id = 0u;
    slot->count = 0u;
    if (member != NULL && def != NULL) {
        member->carried_weight =
            (uint16_t)(member->carried_weight - yt2_read_u16(def + 10u));
    }
}

static int dialogue_camp_eat_one_ex(yt2_party *party,
                                    const yt2_items *items,
                                    uint8_t *stores, size_t stores_size)
{
    for (unsigned int i = 0u; i < YT2_POOL_SLOTS; i++) {
        yt2_item *slot = &party->pool[i];

        if (slot->id >= 0x36u && slot->id <= 0x40u) {
            dialogue_camp_consume(slot, items, NULL);
            return 1;
        }
    }
    /* fn_0CE82 member walk (sub_0CF31): assigned members in order
       (the walk stops at the first empty assigned slot); pack
       cells with container descent interleaved per cell, then the
       equipment[1] bag only (member+13Eh). */
    for (unsigned int m = 0u; m < YT2_PARTY_ASSIGNED_MAX; m++) {
        unsigned int roster = party->assigned[m];
        yt2_character *member;
        yt2_item *equip;

        if (roster == 0u) {
            break;
        }
        if (roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[roster - 1u];
        for (unsigned int i = 0u; i < YT2_PACK_SLOTS; i++) {
            yt2_item *slot = &member->pack[i];
            unsigned int chain[3];
            uint16_t *cell_id = NULL;
            uint16_t *cell_count = NULL;
            unsigned int found_id = 0u;
            unsigned int found_depth = 0u;

            if (slot->id == 0u) {
                continue;
            }
            if (slot->id >= 0x36u && slot->id <= 0x40u) {
                dialogue_camp_consume(slot, items, member);
                return 1;
            }
            if (items == NULL || stores == NULL ||
                !dialogue_camp_is_container(items, slot->id)) {
                continue;
            }
            if (!dialogue_camp_bag_search(items, stores, stores_size,
                                          slot->count, chain, &cell_id,
                                          &cell_count, &found_id,
                                          &found_depth)) {
                continue;
            }
            dialogue_camp_consume_store(cell_id, cell_count, found_id,
                                        items, stores, stores_size,
                                        chain, found_depth, member);
            return 1;
        }
        equip = &member->equipment[1];
        if (items != NULL && stores != NULL && equip->id != 0u &&
            dialogue_camp_is_container(items, equip->id)) {
            unsigned int chain[3];
            uint16_t *cell_id = NULL;
            uint16_t *cell_count = NULL;
            unsigned int found_id = 0u;
            unsigned int found_depth = 0u;

            if (dialogue_camp_bag_search(items, stores, stores_size,
                                         equip->count, chain, &cell_id,
                                         &cell_count, &found_id,
                                         &found_depth)) {
                dialogue_camp_consume_store(cell_id, cell_count,
                                            found_id, items, stores,
                                            stores_size, chain,
                                            found_depth, member);
                return 1;
            }
        }
    }
    return 0;
}

unsigned int yt2_dialogue_camp_rest_ex(yt2_party *party,
                                       const yt2_items *items,
                                       uint8_t *stores, size_t stores_size)
{
    unsigned int fit = 0u;
    unsigned int eaten = 0u;
    unsigned int percent;

    if (party == NULL) {
        return 0u;
    }
    for (unsigned int m = 0u; m < YT2_PARTY_ASSIGNED_MAX; m++) {
        unsigned int roster = party->assigned[m];

        if (roster == 0u || roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        if ((party->roster[roster - 1u].status & 0x1C40u) == 0u) {
            fit++;
        }
    }
    for (unsigned int i = 0u; i < fit; i++) {
        if (!dialogue_camp_eat_one_ex(party, items, stores, stores_size)) {
            break;
        }
        eaten++;
    }
    percent = fit != 0u ? (100u / fit) * eaten : 0u;
    for (unsigned int m = 0u; m < YT2_PARTY_ASSIGNED_MAX; m++) {
        unsigned int roster = party->assigned[m];
        yt2_character *member;
        uint16_t hp;
        uint16_t mp;
        uint32_t value;

        if (roster == 0u || roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[roster - 1u];
        if ((member->status & 0x1C40u) != 0u) {
            continue;
        }
        hp = member->current.combat.hit_points;
        mp = member->current.combat.magic_points;
        member->current = member->maximum;
        if ((member->status & 0xE380u) != 0u) {
            /* Sick arm (loc_0EB1x): clear 8000/0200, drain HP by
               0x24 if bit 2000h (zeroing sets 40h and skips the
               MP drain), then MP by 0x30 if bit 80h. No percent
               heal in this arm.  The sub_0EAAB copy skips the HP/MP
               words, so the drains run off the preserved current
               values, not the maximums copied above. */
            member->status &= (uint16_t)~(0x8000u | 0x0200u);
            member->current.combat.hit_points = hp;
            member->current.combat.magic_points = mp;
            if ((member->status & 0x2000u) != 0u) {
                int32_t left =
                    (int32_t)member->current.combat.hit_points - 0x24;

                if (left <= 0) {
                    member->status |= 0x40u;
                    member->current.combat.hit_points = 0u;
                    continue;
                }
                member->current.combat.hit_points = (uint16_t)left;
            }
            if ((member->status & 0x80u) != 0u) {
                int32_t left =
                    (int32_t)member->current.combat.magic_points - 0x30;

                member->current.combat.magic_points =
                    (uint16_t)(left < 0 ? 0 : left);
            }
            continue;
        }
        value = ((uint32_t)member->maximum.combat.hit_points * percent +
                 50u) /
                    100u +
                hp;
        if (value > member->maximum.combat.hit_points) {
            value = member->maximum.combat.hit_points;
        }
        member->current.combat.hit_points = (uint16_t)value;
        if (member->maximum.combat.magic_points == 0u) {
            /* loc_0EB53: a zero maximum skips the MP write entirely,
               leaving the preserved current MP in place. */
            member->current.combat.magic_points = mp;
            continue;
        }
        value = ((uint32_t)member->maximum.combat.magic_points * percent +
                 50u) /
                    100u +
                mp;
        if (value > member->maximum.combat.magic_points) {
            value = member->maximum.combat.magic_points;
        }
        member->current.combat.magic_points = (uint16_t)value;
    }
    return eaten;
}

unsigned int yt2_dialogue_camp_rest(yt2_party *party)
{
    return yt2_dialogue_camp_rest_ex(party, NULL, NULL, 0u);
}

int yt2_dialogue_quick_usable(const uint8_t *def, const uint8_t *row)
{
    uint16_t flags;

    if (def == NULL) {
        return 0;
    }
    flags = yt2_read_u16(def + 12u);
    if ((flags & 0x0100u) != 0u) {
        return 1;
    }
    if (row == NULL) {
        return 0;
    }
    if ((flags & 0xC000u) != 0u) {
        return (yt2_read_u16(row + 2u) & 0x0100u) != 0u;
    }
    if ((flags & 0x0800u) != 0u) {
        return (yt2_read_u16(row + 2u) & 0x0040u) != 0u;
    }
    return 0;
}

int yt2_dialogue_cursor_valid(const uint8_t *def)
{
    return def != NULL && (yt2_read_u16(def + 12u) & 1u) == 0u;
}

uint16_t yt2_dialogue_keyring_add(uint16_t bits, uint16_t row0)
{
    if ((row0 & 0x0080u) != 0u) {
        return (uint16_t)(bits | (row0 & 0xFF00u));
    }
    return (uint16_t)(bits | (row0 >> 8));
}

int yt2_dialogue_keyring_match(uint16_t row0, uint16_t keyring_bits,
                               int locked_path, uint16_t door_words0)
{
    unsigned int keybyte;

    if (locked_path) {
        if ((row0 & 0x0020u) != 0u) {
            keybyte = keyring_bits & 0xFFu;
        } else if ((row0 & 0x0040u) != 0u) {
            keybyte = row0 >> 8;
        } else {
            return 0;
        }
    } else {
        if ((row0 & 0x0020u) != 0u) {
            keybyte = keyring_bits >> 8;
        } else if ((row0 & 0x0080u) != 0u) {
            keybyte = row0 >> 8;
        } else {
            return 0;
        }
    }
    return (keybyte & (door_words0 >> 8)) != 0u;
}

int yt2_dialogue_pack_add(yt2_character *member, unsigned int id,
                          unsigned int count)
{
    yt2_item *empty = NULL;

    if (member == NULL || id == 0u) {
        return 0;
    }
    if (count == 0u) {
        count = 1u;
    }
    for (unsigned int i = 0u; i < YT2_PACK_SLOTS; i++) {
        if (member->pack[i].id == id) {
            member->pack[i].count =
                (uint16_t)(member->pack[i].count + count);
            return 1;
        }
        if (empty == NULL && member->pack[i].id == 0u) {
            empty = &member->pack[i];
        }
    }
    if (empty == NULL) {
        return 0;
    }
    empty->id = (uint16_t)id;
    empty->count = (uint16_t)count;
    return 1;
}



/* One food unit (fn_0CE82 + fn_179C4): pool first, then assigned
   packs; ids 0x36..0x40 inclusive. */




/* Cast list (sub_0E30F): spell ids 1..125 whose spellbook bit is set
   (fn_17F76 -> sub_17FD1, member +0xCA). Equipment is never scanned,
   so item spells from worn rings cannot appear here — in B1 or B2. */
unsigned int yt2_dialogue_spell_list(const uint8_t *bytes, size_t size,
                                     const yt2_party *party,
                                     const yt2_character *member, int formal,
                                     yt2_cast_entry *out, unsigned int max)
{
    unsigned int count = 0u;
    int fit;

    if (bytes == NULL || party == NULL || member == NULL || out == NULL) {
        return 0u;
    }
    fit = (member->status & 0x1C40u) == 0u;
    for (unsigned int id = 1u; id <= 105u && count < max; id++) {
        unsigned int word = (id - 1u) / 16u;
        yt2_cast_spell record;
        yt2_cast_entry *entry;

        if (word >= YT2_SPELLBOOK_WORDS ||
            (member->spellbook[word] & (0x8000u >> ((id - 1u) % 16u))) == 0u) {
            continue;
        }
        if (yt2_dialogue_spell_record(bytes, size, id, &record) !=
            YT2_STATUS_OK) {
            continue;
        }
        entry = &out[count++];
        entry->id = id;
        entry->color = 6u;
        entry->mp_cost = record.mp_cost;
        entry->nuore_cost = record.nuore_cost;
        entry->ore_cost = record.ore_cost;
        if (!fit) {
            continue;
        }
        if (formal) {
            if ((record.flags1 & 0x0400u) != 0u) {
                continue;
            }
        } else if ((record.flags2 & 0x3000u) != 0u) {
            continue;
        }
        if (dialogue_bcd_to_u32(party->nuore) <
            (uint32_t)record.nuore_cost) {
            continue;
        }
        if (dialogue_bcd_to_u32(party->ore) < (uint32_t)record.ore_cost) {
            continue;
        }
        if ((int16_t)record.mp_cost >
            (int16_t)member->current.combat.magic_points) {
            continue;
        }
        entry->color = 0x0Fu;
    }
    return count;
}


/* Transfer destination table (DGROUP D46Dh, 16-byte records). */
static const struct { uint16_t x, y, facing, sfx, music, unk0c, flags; } dialogue_transfers[] = {
    {659u, 46u, 32768u, 0u, 0u, 0u, 32768u},
    {678u, 30u, 32768u, 0u, 0u, 0u, 40960u},
    {401u, 35u, 4096u, 0u, 0u, 0u, 32768u},
    {580u, 25u, 16384u, 0u, 12u, 19u, 0u},
    {420u, 46u, 32768u, 0u, 0u, 0u, 32768u},
    {164u, 68u, 4096u, 0u, 0u, 0u, 32768u},
    {171u, 51u, 16384u, 0u, 0u, 0u, 32768u},
    {195u, 68u, 8192u, 0u, 0u, 0u, 32768u},
    {241u, 68u, 32768u, 0u, 12u, 19u, 8192u},
    {318u, 35u, 8192u, 0u, 0u, 0u, 12288u},
    {161u, 25u, 4096u, 0u, 12u, 19u, 0u},
    {192u, 46u, 32768u, 0u, 12u, 19u, 0u},
    {191u, 62u, 32768u, 0u, 0u, 0u, 32768u},
    {396u, 59u, 8192u, 0u, 0u, 0u, 40960u},
    {420u, 51u, 16384u, 0u, 0u, 0u, 32768u},
    {368u, 54u, 4096u, 0u, 0u, 0u, 32768u},
    {106u, 56u, 8192u, 0u, 12u, 19u, 8192u},
    {67u, 107u, 32768u, 0u, 12u, 19u, 0u},
    {518u, 59u, 8192u, 0u, 12u, 19u, 8192u},
    {564u, 51u, 4096u, 0u, 0u, 0u, 32768u},
    {75u, 91u, 32768u, 0u, 12u, 19u, 0u},
    {214u, 68u, 8192u, 0u, 0u, 0u, 32768u},
    {215u, 57u, 16384u, 0u, 0u, 0u, 32768u},
    {299u, 94u, 32768u, 0u, 12u, 19u, 0u},
    {223u, 67u, 8192u, 0u, 0u, 0u, 32768u},
    {231u, 51u, 4096u, 0u, 0u, 0u, 32768u},
    {107u, 87u, 8192u, 0u, 12u, 19u, 0u},
    {260u, 75u, 16384u, 0u, 0u, 0u, 32768u},
    {108u, 58u, 16384u, 0u, 12u, 19u, 8192u},
    {263u, 75u, 4096u, 10u, 0u, 0u, 32768u},
    {88u, 103u, 4096u, 0u, 12u, 19u, 0u},
    {235u, 25u, 8192u, 0u, 0u, 0u, 32768u},
    {244u, 25u, 4096u, 0u, 0u, 0u, 32768u},
    {244u, 46u, 4096u, 0u, 0u, 0u, 32768u},
    {175u, 56u, 32768u, 0u, 0u, 0u, 32768u},
    {174u, 68u, 8192u, 0u, 0u, 0u, 32768u},
    {260u, 35u, 16384u, 0u, 0u, 0u, 32768u},
    {183u, 67u, 4096u, 0u, 0u, 0u, 32768u},
    {191u, 51u, 16384u, 0u, 0u, 0u, 32768u},
    {275u, 46u, 8192u, 0u, 0u, 0u, 32768u},
    {198u, 25u, 8192u, 0u, 12u, 19u, 0u},
    {99u, 108u, 16384u, 0u, 12u, 19u, 0u},
    {204u, 25u, 16384u, 0u, 0u, 0u, 32768u},
    {204u, 46u, 32768u, 0u, 0u, 0u, 32768u},
    {307u, 113u, 32768u, 10u, 0u, 0u, 4096u},
    {295u, 53u, 16384u, 0u, 0u, 0u, 32768u},
    {220u, 35u, 32768u, 0u, 0u, 0u, 32768u},
    {191u, 116u, 32768u, 0u, 12u, 19u, 0u},
    {299u, 83u, 16384u, 10u, 12u, 19u, 8192u},
    {235u, 45u, 32768u, 0u, 0u, 0u, 32768u},
    {324u, 29u, 32768u, 0u, 0u, 0u, 4096u},
    {324u, 42u, 16384u, 0u, 0u, 0u, 4096u},
    {325u, 93u, 4096u, 0u, 0u, 0u, 32768u},
    {300u, 105u, 16384u, 10u, 0u, 0u, 4096u},
    {335u, 36u, 4096u, 0u, 0u, 0u, 4096u},
    {255u, 51u, 16384u, 0u, 12u, 19u, 0u},
    {339u, 65u, 32768u, 0u, 0u, 0u, 32768u},
    {180u, 87u, 16384u, 0u, 12u, 19u, 0u},
    {321u, 108u, 16384u, 10u, 0u, 0u, 4096u},
    {355u, 29u, 32768u, 0u, 0u, 0u, 4096u},
    {355u, 42u, 16384u, 0u, 0u, 0u, 4096u},
    {103u, 42u, 4096u, 0u, 12u, 19u, 0u},
    {336u, 27u, 8192u, 10u, 0u, 0u, 4096u},
    {281u, 28u, 32768u, 0u, 0u, 0u, 4096u},
    {364u, 37u, 16384u, 0u, 0u, 0u, 4096u},
    {281u, 43u, 16384u, 0u, 0u, 0u, 4096u},
    {354u, 52u, 16384u, 10u, 0u, 0u, 40960u},
    {283u, 92u, 8192u, 0u, 12u, 19u, 0u},
    {368u, 34u, 32768u, 0u, 0u, 0u, 4096u},
    {336u, 44u, 8192u, 10u, 0u, 0u, 4096u},
    {294u, 36u, 8192u, 0u, 0u, 0u, 4096u},
    {324u, 33u, 4096u, 10u, 0u, 0u, 12288u},
    {328u, 38u, 8192u, 10u, 0u, 0u, 12288u},
    {299u, 68u, 32768u, 0u, 0u, 0u, 32768u},
    {355u, 33u, 8192u, 10u, 0u, 0u, 12288u},
    {355u, 37u, 16384u, 10u, 0u, 0u, 12288u},
    {382u, 35u, 8192u, 0u, 0u, 0u, 4096u},
    {343u, 44u, 4096u, 10u, 0u, 0u, 4096u},
    {391u, 34u, 32768u, 0u, 0u, 0u, 4096u},
    {325u, 67u, 4096u, 10u, 0u, 0u, 40960u},
    {318u, 28u, 32768u, 0u, 0u, 0u, 4096u},
    {343u, 44u, 4096u, 10u, 0u, 0u, 4096u},
    {318u, 43u, 16384u, 0u, 0u, 0u, 4096u},
    {343u, 27u, 4096u, 10u, 0u, 0u, 4096u},
    {324u, 37u, 16384u, 0u, 0u, 0u, 4096u},
    {140u, 81u, 16384u, 0u, 12u, 19u, 0u},
    {328u, 34u, 32768u, 0u, 0u, 0u, 4096u},
    {717u, 93u, 32768u, 0u, 12u, 19u, 0u},
    {419u, 91u, 8192u, 0u, 0u, 0u, 32768u},
    {421u, 91u, 4096u, 0u, 0u, 0u, 32768u},
    {702u, 106u, 16384u, 0u, 0u, 0u, 0u},
    {725u, 98u, 16384u, 0u, 12u, 19u, 0u},
    {351u, 34u, 32768u, 0u, 0u, 0u, 4096u},
    {355u, 37u, 16384u, 0u, 0u, 0u, 4096u},
    {581u, 34u, 4096u, 10u, 12u, 19u, 0u},
    {111u, 108u, 8192u, 0u, 12u, 19u, 0u},
    {61u, 31u, 8192u, 0u, 12u, 19u, 0u},
    {445u, 67u, 32768u, 0u, 0u, 0u, 32768u},
    {378u, 92u, 8192u, 0u, 0u, 0u, 32768u},
    {65u, 37u, 16384u, 0u, 12u, 19u, 0u},
    {114u, 115u, 8192u, 0u, 12u, 19u, 0u},
    {382u, 92u, 4096u, 0u, 0u, 0u, 32768u},
    {475u, 27u, 16384u, 0u, 0u, 0u, 32768u},
    {404u, 68u, 32768u, 0u, 0u, 0u, 32768u},
    {489u, 92u, 32768u, 0u, 0u, 0u, 32768u},
    {492u, 28u, 8192u, 0u, 0u, 0u, 32768u},
    {753u, 111u, 16384u, 0u, 12u, 19u, 0u},
    {437u, 25u, 16384u, 0u, 0u, 0u, 32768u},
    {524u, 64u, 4096u, 0u, 0u, 0u, 32768u},
    {492u, 85u, 16384u, 10u, 12u, 19u, 0u},
    {489u, 87u, 16384u, 10u, 0u, 0u, 32768u},
    {509u, 88u, 8192u, 10u, 0u, 0u, 32768u},
    {505u, 82u, 8192u, 10u, 0u, 0u, 32768u},
    {528u, 29u, 4096u, 0u, 0u, 0u, 32768u},
    {487u, 86u, 8192u, 10u, 0u, 0u, 0u},
    {753u, 111u, 16384u, 0u, 12u, 19u, 0u},
    {452u, 28u, 8192u, 0u, 0u, 0u, 32768u},
    {507u, 75u, 16384u, 10u, 0u, 0u, 32768u},
    {492u, 91u, 16384u, 0u, 0u, 0u, 32768u},
    {505u, 82u, 8192u, 10u, 0u, 0u, 32768u},
    {505u, 87u, 16384u, 10u, 0u, 0u, 32768u},
    {489u, 92u, 32768u, 10u, 0u, 0u, 32768u},
    {487u, 82u, 32768u, 10u, 0u, 0u, 32768u},
    {545u, 40u, 16384u, 10u, 0u, 0u, 32768u},
    {59u, 79u, 16384u, 10u, 12u, 19u, 0u},
    {745u, 103u, 32768u, 0u, 0u, 0u, 0u},
    {491u, 89u, 8192u, 10u, 0u, 0u, 32768u},
    {166u, 114u, 4096u, 0u, 12u, 19u, 0u},
    {723u, 94u, 8192u, 0u, 12u, 19u, 0u},
    {481u, 64u, 4096u, 0u, 12u, 19u, 0u},
    {723u, 79u, 8192u, 0u, 12u, 19u, 0u},
    {512u, 40u, 16384u, 10u, 0u, 0u, 32768u},
    {738u, 88u, 8192u, 0u, 12u, 19u, 0u},
    {540u, 87u, 32768u, 10u, 12u, 19u, 0u},
    {512u, 40u, 16384u, 0u, 0u, 0u, 32768u},
    {515u, 75u, 16384u, 0u, 0u, 0u, 32768u},
    {752u, 78u, 4096u, 0u, 12u, 19u, 0u},
    {604u, 34u, 4096u, 0u, 0u, 0u, 4096u},
    {168u, 99u, 8192u, 0u, 12u, 19u, 0u},
    {604u, 75u, 4096u, 10u, 0u, 0u, 4096u},
    {63u, 81u, 32768u, 0u, 12u, 19u, 0u},
    {365u, 100u, 4096u, 10u, 12u, 19u, 8192u},
    {620u, 60u, 16384u, 0u, 0u, 0u, 32768u},
    {635u, 34u, 8192u, 0u, 0u, 0u, 4096u},
    {635u, 42u, 32768u, 0u, 0u, 0u, 4096u},
    {561u, 34u, 4096u, 0u, 12u, 19u, 0u},
    {260u, 108u, 8192u, 10u, 0u, 0u, 4096u},
    {580u, 59u, 32768u, 0u, 0u, 0u, 32768u},
    {598u, 34u, 8192u, 0u, 12u, 19u, 0u},
    {106u, 56u, 4096u, 10u, 12u, 19u, 0u},
    {41u, 118u, 16384u, 10u, 12u, 19u, 0u},
    {598u, 46u, 32768u, 0u, 12u, 19u, 0u},
    {48u, 85u, 16384u, 0u, 12u, 19u, 0u},
    {715u, 27u, 8192u, 0u, 0u, 0u, 32768u},
    {71u, 118u, 16384u, 10u, 12u, 19u, 0u},
    {51u, 77u, 16384u, 0u, 12u, 19u, 0u},
    {726u, 43u, 4096u, 0u, 0u, 0u, 32768u},
    {676u, 27u, 32768u, 0u, 0u, 0u, 32768u},
    {370u, 75u, 16384u, 0u, 0u, 0u, 32768u},
    {524u, 75u, 16384u, 0u, 0u, 0u, 32768u},
    {524u, 92u, 4096u, 0u, 0u, 0u, 32768u},
    {755u, 38u, 32768u, 10u, 0u, 0u, 32768u},
    {390u, 92u, 32768u, 0u, 0u, 0u, 32768u},
    {684u, 44u, 4096u, 0u, 0u, 0u, 32768u},
    {725u, 33u, 16384u, 10u, 0u, 0u, 32768u},
    {594u, 90u, 8192u, 10u, 0u, 0u, 4096u},
    {515u, 75u, 16384u, 0u, 0u, 0u, 32768u},
    {489u, 92u, 32768u, 0u, 0u, 0u, 32768u},
    {740u, 33u, 16384u, 10u, 0u, 0u, 32768u},
    {419u, 114u, 32768u, 10u, 0u, 0u, 12288u},
    {164u, 40u, 4096u, 10u, 0u, 0u, 0u},
    {460u, 107u, 4096u, 10u, 0u, 0u, 8192u},
    {598u, 30u, 8192u, 10u, 12u, 19u, 0u},
    {516u, 98u, 8192u, 10u, 0u, 0u, 12288u},
    {278u, 51u, 8192u, 10u, 12u, 19u, 0u},
    {524u, 98u, 4096u, 10u, 12u, 19u, 8192u},
    {499u, 112u, 32768u, 10u, 0u, 0u, 4096u},
    {491u, 106u, 4096u, 10u, 0u, 0u, 4096u},
    {419u, 114u, 32768u, 10u, 0u, 0u, 4096u},
    {460u, 107u, 32768u, 10u, 0u, 0u, 0u},
    {516u, 98u, 8192u, 10u, 0u, 0u, 4096u},
    {499u, 114u, 16384u, 10u, 0u, 0u, 4096u},
    {503u, 109u, 4096u, 10u, 0u, 0u, 4096u},
    {516u, 107u, 8192u, 10u, 0u, 0u, 4096u},
    {481u, 49u, 4096u, 10u, 12u, 19u, 0u},
    {561u, 38u, 4096u, 0u, 12u, 19u, 0u},
    {61u, 83u, 8192u, 0u, 12u, 19u, 0u},
};

int yt2_dialogue_transfer(unsigned int id, yt2_transfer *out)
{
    if (out == NULL || id == 0u ||
        id > sizeof(dialogue_transfers) / sizeof(dialogue_transfers[0])) {
        return YT2_STATUS_ERROR;
    }
    out->x = dialogue_transfers[id - 1u].x;
    out->y = dialogue_transfers[id - 1u].y;
    out->facing = dialogue_transfers[id - 1u].facing;
    out->sfx = dialogue_transfers[id - 1u].sfx;
    out->music = dialogue_transfers[id - 1u].music;
    out->unk0c = dialogue_transfers[id - 1u].unk0c;
    out->flags = dialogue_transfers[id - 1u].flags;
    return YT2_STATUS_OK;
}

static const struct { unsigned int id; unsigned int bank_word; uint16_t mask; unsigned int dialog; int message_only; const char *answer; } dialogue_passwords[] = {
    {2u, 7u, 2u, 36u, 0, "ALEXANDER   "},
    {9u, 10u, 2u, 37u, 0, "DOMAIN      "},
    {10u, 0u, 16384u, 28u, 0, "OPPOSITION  "},
    {14u, 1u, 8192u, 26u, 0, "HORSEMAN    "},
    {17u, 0u, 32768u, 27u, 0, "ANATOLAY    "},
    {19u, 11u, 8192u, 38u, 0, "IMPRISONED  "},
    {29u, 0u, 32768u, 27u, 0, "ANATOLAY    "},
    {49u, 0u, 32u, 30u, 0, "WHITE POTION"},
    {67u, 0u, 128u, 26u, 0, "TREES       "},
    {72u, 0u, 8192u, 26u, 0, "NORTH       "},
    {73u, 0u, 2048u, 26u, 0, "EAST        "},
    {75u, 0u, 4096u, 26u, 0, "SOUTH       "},
    {76u, 0u, 1024u, 26u, 0, "WEST        "},
    {80u, 0u, 64u, 26u, 0, "MYSELF      "},
    {125u, 0u, 512u, 29u, 0, "392-7323    "},
    {142u, 0u, 256u, 26u, 0, "SAFARI      "},
    {170u, 3u, 4096u, 0u, 1, "            "},
    {172u, 7u, 8u, 0u, 1, "            "},
    {174u, 10u, 4096u, 0u, 1, "            "},
    {176u, 10u, 8u, 0u, 1, "            "},
};

int yt2_dialogue_transfer_password(unsigned int id, unsigned int *bank_word,
                                   uint16_t *mask, unsigned int *dialog,
                                   int *message_only, const char **answer)
{
    for (unsigned int i = 0u;
         i < sizeof(dialogue_passwords) / sizeof(dialogue_passwords[0]); i++) {
        if (dialogue_passwords[i].id == id) {
            *bank_word = dialogue_passwords[i].bank_word;
            *mask = dialogue_passwords[i].mask;
            *dialog = dialogue_passwords[i].dialog;
            *message_only = dialogue_passwords[i].message_only;
            *answer = dialogue_passwords[i].answer;
            return 1;
        }
    }
    return 0;
}

int yt2_dialogue_password_prompt(unsigned int dialog, char lines[2][24])
{
    static const struct {
        unsigned int dialog;
        const char *line1;
        const char *line2;
    } prompts[] = {
        {26u, "WHAT IS THE", "PASSWORD?"},
        {27u, "PORT HOPE", "PASSWORD?"},
        {28u, "THIEF'S DEN", "PASSWORD?"},
        {29u, "REGISTRATION", "PASSWORD?"},
        {30u, "ANCIENT RUIN", "PASSWORD?"},
        {36u, "TORCHLIGHT", "PASSWORD?"},
        {37u, "NUMAGIK", "PASSWORD?"},
        {38u, "STONY PEAK", "PASSWORD?"},
    };

    if (lines == NULL) {
        return 0;
    }
    for (unsigned int i = 0u; i < sizeof(prompts) / sizeof(prompts[0]); i++) {
        if (prompts[i].dialog == dialog) {
            memset(lines[0], 0, 24u);
            memset(lines[1], 0, 24u);
            memcpy(lines[0], prompts[i].line1, strlen(prompts[i].line1));
            memcpy(lines[1], prompts[i].line2, strlen(prompts[i].line2));
            return 1;
        }
    }
    return 0;
}

static const char *const dialogue_stair_cards[][20] = {
    {"          - D E S I G N E R S -", " ", "             RODNEY R. SMITH", "                 PROGRAMS", " ", "                TIM SMITH", "            ART, MUSIC & SOUND", " ", "               ROD SMITH II", "          DATA & CREATIVE INPUT", " ", " ", " ", "             SPECIAL THANKS TO", "               HELIO ROSENTAL", "               D CHRIS YOUNG"},
    {"             - V O I C E S - ", " ", " ", " ", "             EUGENE GONZALEZ", " ", " ", "                TIM SMITH", " ", " ", "              DANNY DELOACH"},
    {"          - P O R T R A I T S -", " ", " ", "       ROD SMITH II   KIM SCHAFFNER", " ", "          TIM SMITH   SANDRA GUY", " ", "   KRISTI QUICKSALL   JUDY JENNINGS", " ", " ALEXANDRA YESELSON   JOHN SHUTE", " ", "         GREG RUFUS   DON TITTLE", " ", "         LYN HARRIS   MARSHA CLARK", " ", "  PATRICIA FRANKLIN   BRUCE DAVIS"},
    {" ", " ", "        VICKIE PACE   SHARI WHARTON", " ", "    MARK T. JOHNSON   LANDIS TAYLOR", " ", "          LIZ RILEY   RODNEY R. SMITH", " ", "      ROGER BLEVINS   PAUL SMITH", " ", "     DONNA KARPENKO   NEIL FETT", " ", "      SHARON LEHMAN   T.J. FETT", " ", "          PAT THOMA   SHELLEY SMITH", " ", "     KRISTINE SMITH   JUANITA SMITH"},
    {" ", " ", "       NADINE SMITH   BRYAN HURLEY", " ", "        RALPH SMITH   BRANDON HURLEY", " ", "       JUDY VANOVER   DEBBIE HURLEY", " ", "       DIANE ELPERS   MIKE HURLEY", " ", "       KATHEY SMITH   HUNTER NOLEN", " ", "        DICK ELPERS   LAWRENCE SAYLOR", " ", "       DEREK ELPERS   DANNY DELOACH", " ", "       CHUCK MABREY   STANLEY HOLT"},
    {" ", " ", " ", " ", " ", "               STEVE SMITH", " ", " ", "             EUGENE GONZALEZ", " ", " ", "              CRAIG SHIRLEY", " ", " ", " ", " ", " "},
    {"              - A C T O R S -", " ", " ", " ", "          TIM SMITH   CHUCK MABREY ", " ", "        MIKE HURLEY   LAWRENCE SAYLOR", " ", "       ROD SMITH II   DANNY DELOACH", " ", "       HUNTER NOLEN   EUGENE GONZALEZ", " "},
};
int yt2_dialogue_stair_card(unsigned int index, const char *const **lines,
                            unsigned int *count)
{
    unsigned int n = 0u;

    if (lines == NULL || count == NULL || index > 6u) {
        return 0;
    }
    while (n < sizeof(dialogue_stair_cards[index]) / sizeof(dialogue_stair_cards[index][0]) &&
           dialogue_stair_cards[index][n] != NULL) {
        n++;
    }
    if (n == 0u) {
        return 0;
    }
    *lines = dialogue_stair_cards[index];
    *count = n;
    return 1;
}


static uint16_t dialogue_def16(const uint8_t *def, unsigned int offset)
{
    return yt2_read_u16(def + offset);
}

int yt2_dialogue_potion_apply(yt2_character *member, unsigned int id)
{
    uint16_t *current;
    uint16_t maximum;

    if (member == NULL) {
        return 0;
    }
    switch (id) {
    case 0x12u: /* HP +25% of max */
        maximum = member->maximum.combat.hit_points;
        if (maximum <= member->current.combat.hit_points) {
            return 0;
        }
        current = &member->current.combat.hit_points;
        *current = (uint16_t)(maximum / 4u + *current);
        if (*current > maximum) {
            *current = maximum;
        }
        return 1;
    case 0x13u: /* HP +50% of max */
        maximum = member->maximum.combat.hit_points;
        if (maximum <= member->current.combat.hit_points) {
            return 0;
        }
        current = &member->current.combat.hit_points;
        *current = (uint16_t)(maximum / 2u + *current);
        if (*current > maximum) {
            *current = maximum;
        }
        return 1;
    case 0x14u: /* HP full */
        maximum = member->maximum.combat.hit_points;
        if (maximum <= member->current.combat.hit_points) {
            return 0;
        }
        member->current.combat.hit_points = maximum;
        return 1;
    case 0x1Du: /* MP +50% of max */
        maximum = member->maximum.combat.magic_points;
        if (maximum == 0u ||
            maximum <= member->current.combat.magic_points) {
            return 0;
        }
        current = &member->current.combat.magic_points;
        *current = (uint16_t)(maximum / 2u + *current);
        if (*current > maximum) {
            *current = maximum;
        }
        return 1;
    case 0x17u: /* MP full */
        maximum = member->maximum.combat.magic_points;
        if (maximum == 0u ||
            maximum <= member->current.combat.magic_points) {
            return 0;
        }
        member->current.combat.magic_points = maximum;
        return 1;
    case 0x18u: /* cure afflictions (status bits 0xE000) */
        if ((member->status & 0xE000u) == 0u) {
            return 0;
        }
        member->status &= (uint16_t)~0xE000u;
        return 1;
    default:
        return 0;
    }
}

int yt2_dialogue_scroll_apply(yt2_character *member, const uint8_t *row)
{
    unsigned int percent;

    if (member == NULL || row == NULL) {
        return 0;
    }
    percent = dialogue_def16(row, 4u);
    if ((dialogue_def16(row, 2u) & 0x8000u) != 0u) {
        unsigned int klass = (unsigned int)member->class_id;
        uint32_t value;

        if (klass > 9u) klass -= 10u;
        if (klass > 9u) klass -= 10u;
        if (klass < 4u) {
            member->status |= 0x8000u;
            return 1;
        }
        value = ((uint32_t)member->maximum.combat.magic_points * percent +
                 50u) /
                100u +
                member->current.combat.magic_points;
        if (value > member->maximum.combat.magic_points) {
            value = member->maximum.combat.magic_points;
        }
        member->current.combat.magic_points = (uint16_t)value;
        return 1;
    }
    {
        uint32_t value = ((uint32_t)member->maximum.combat.hit_points *
                          percent +
                          50u) /
                         100u +
                         member->current.combat.hit_points;

        if (value > member->maximum.combat.hit_points) {
            value = member->maximum.combat.hit_points;
        }
        member->current.combat.hit_points = (uint16_t)value;
        return 1;
    }
}

static uint32_t dialogue_price(const yt2_character *opener,
                               const uint8_t *def, int markup)
{
    static const uint16_t thresholds[6] = {0x36u, 0x40u, 0x4Fu,
                                           0x64u, 0x7Cu, 0x95u};
    static const unsigned int discounts[7] = {55u, 45u, 35u, 25u,
                                              15u, 8u, 2u};
    uint8_t bcd[4];
    unsigned int discount = discounts[0];
    uint32_t price;

    if (def == NULL) {
        return 0u;
    }
    memcpy(bcd, def + 4u, 4u);
    price = dialogue_bcd_to_u32(bcd);
    if (opener != NULL) {
        unsigned int skill = opener->current.skills.bartering;

        for (unsigned int i = 0u; i < 6u; i++) {
            if (skill > thresholds[i]) {
                discount = discounts[i + 1u];
            }
        }
    }
    price = (price * (markup != 0 ? 100u + discount : 100u - discount) +
             50u) /
            100u;
    return price;
}

uint32_t yt2_dialogue_sell_price(const yt2_character *opener,
                                 const uint8_t *def)
{
    return dialogue_price(opener, def, 0);
}

uint32_t yt2_dialogue_buy_price(const yt2_character *opener,
                                const uint8_t *def)
{
    return dialogue_price(opener, def, 1);
}

int yt2_dialogue_enhance_eligible(const yt2_dialogue *dialogue,
                                  const uint8_t *def, const uint8_t *row)
{
    uint16_t flags;
    unsigned int value;

    if (dialogue == NULL || def == NULL || row == NULL) {
        return 0;
    }
    flags = dialogue_def16(def, 12u);
    if ((flags & 0x0A00u) != 0u) {
        if ((dialogue_def16(row, 2u) & 0x0100u) == 0u) {
            return 0;
        }
        value = dialogue_def16(row, 6u);
    } else if ((flags & 0xC000u) != 0u) {
        if ((dialogue_def16(row, 2u) & 0x0800u) == 0u) {
            return 0;
        }
        value = dialogue_def16(row, 8u);
    } else {
        return 0;
    }
    return value >= dialogue->grant_offset &&
           value <= dialogue->grant_amount;
}

/* fn_0B2D2: weapon arms on the param row gate word. */
int yt2_dialogue_repair_eligible(const uint8_t *def, const uint8_t *row)
{
    uint16_t flags;

    if (def == NULL || row == NULL) {
        return 0;
    }
    flags = dialogue_def16(def, 12u);
    if ((flags & 0xC000u) != 0u) {
        return (dialogue_def16(row, 2u) & 0x0100u) != 0u;
    }
    return (flags & 0x0800u) != 0u &&
           (dialogue_def16(row, 2u) & 0x0040u) != 0u;
}

void yt2_dialogue_challenge_dismiss(const uint8_t *bytes, size_t size,
                                    yt2_party *party, yt2_dialogue *dialogue,
                                    yt2_character *speaker, int quest_live)
{
    if (speaker != NULL) {
        dialogue_skill_eligibility(dialogue, speaker);
    }
    dialogue->challenge_result = 0;
    dialogue->challenge_price_visible = 0;
    dialogue_challenge_restore(bytes, size, party, dialogue, quest_live);
}

/* fn_0B810: train eligibility flags from speaker status and HP. */
static void dialogue_train_eligibility(yt2_dialogue *dialogue,
                                       const yt2_character *speaker)
{
    unsigned int hits = 0u;

    dialogue->flags_a &= 0x03FFu;
    if ((speaker->status & 0x0040u) != 0u) {
        dialogue->flags_a |= 0x2000u;
    }
    if ((speaker->status & 0xFF80u) != 0u) {
        dialogue->flags_a |= 0x4000u;
        hits++;
    }
    if (speaker->current.combat.hit_points <
        speaker->maximum.combat.hit_points) {
        dialogue->flags_a |= 0x8000u;
        hits++;
    }
    if (hits == 0u) {
        dialogue->flags_a |= 0x0200u;
    } else if (hits >= 2u) {
        dialogue->flags_a |= 0x1000u;
    }
}

/* sub_0BAFB: affliction price score from speaker status bits. */
static unsigned int dialogue_affliction_score(const yt2_character *speaker)
{
    unsigned int score = 0u;

    if ((speaker->status & 0x8000u) != 0u) score += 5u;
    if ((speaker->status & 0x4000u) != 0u) score += 10u;
    if ((speaker->status & 0x2000u) != 0u) score += 20u;
    if ((speaker->status & 0x1000u) != 0u) score += 40u;
    if ((speaker->status & 0x0800u) != 0u) score += 50u;
    if ((speaker->status & 0x0400u) != 0u) score += 60u;
    if ((speaker->status & 0x0200u) != 0u) score += 20u;
    if ((speaker->status & 0x0100u) != 0u) score += 30u;
    if ((speaker->status & 0x0080u) != 0u) score += 40u;
    return score;
}

static void dialogue_temple_state(yt2_dialogue *dialogue,
                                  const yt2_dialogue_keyword *keyword)
{
    dialogue->state = (keyword->flags & 0x01u) != 0u
                          ? YT2_DIALOGUE_WAIT_CLOSE
                          : YT2_DIALOGUE_MENU;
}

/* fn_0C05A temple dispatch for the just-selected record.  Returns 1
   when the temple arm handled it (type_word bit 0x8000 set). */
static int dialogue_temple_arm(const uint8_t *bytes, size_t size,
                               yt2_party *party, yt2_dialogue *dialogue,
                               const yt2_dialogue_keyword *keyword,
                               int quest_live, yt2_character *speaker)
{
    unsigned int units = 0u;
    const char *line = NULL;
    int price = 0;

    if ((dialogue->type_word & 0x8000u) == 0u || speaker == NULL) {
        return 0;
    }
    if ((keyword->type & 0x0002u) != 0u) {
        uint32_t gold = dialogue_bcd_to_u32(party->gold);
        uint32_t cost = dialogue_bcd_to_u32(dialogue->cost_bcd);

        if (gold < cost) {
            dialogue->price_error = 1;
            dialogue->price_visible = 1;
            dialogue_temple_state(dialogue, keyword);
            return 1;
        }
        dialogue_u32_to_bcd(gold - cost, party->gold);
        if ((dialogue->price_type & 0x2000u) != 0u) {
            speaker->status = (uint16_t)(speaker->status & (uint16_t)~0x40u);
            speaker->current.combat.hit_points = 2u;
        }
        if ((dialogue->price_type & 0x4000u) != 0u) {
            speaker->status = (uint16_t)(speaker->status & 0x007Fu);
        }
        if ((dialogue->price_type & 0x8000u) != 0u) {
            speaker->current.combat.hit_points =
                speaker->maximum.combat.hit_points;
        }
        if ((dialogue->price_type & 0x1000u) != 0u) {
            speaker->current.combat.hit_points =
                speaker->maximum.combat.hit_points;
            speaker->status = (uint16_t)(speaker->status & 0x003Fu);
        }
        dialogue->price_healed = 1;
        dialogue_train_eligibility(dialogue, speaker);
        yt2_party_level_ready(speaker);
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_temple_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0001u) != 0u) {
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_temple_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x0004u) != 0u) {
        dialogue_train_eligibility(dialogue, speaker);
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_temple_state(dialogue, keyword);
        return 1;
    }
    if ((keyword->type & 0x1000u) != 0u) {
        units = dialogue_affliction_score(speaker);
        if ((dialogue->flags_a & 0x8000u) != 0u) units += 20u;
        if ((dialogue->flags_a & 0x2000u) != 0u) units += 100u;
        /* B1 checks BA6&0x4000 first for the score leg; the score only
           counts when that bit is present (loc_0C19D). */
        if ((dialogue->flags_a & 0x4000u) == 0u) {
            units = ((dialogue->flags_a & 0x8000u) != 0u ? 20u : 0u) +
                    ((dialogue->flags_a & 0x2000u) != 0u ? 100u : 0u);
        }
        line = "TO COMPLETELY RESTORE YOU.";
        price = 1;
    } else if ((keyword->type & 0x2000u) != 0u) {
        units = 100u;
        line = "TO RETURN YOU TO LIFE.";
        price = 1;
    } else if ((keyword->type & 0x4000u) != 0u) {
        units = dialogue_affliction_score(speaker);
        line = "TO REMOVE YOUR CONDITIONS.";
        price = 1;
    } else if ((keyword->type & 0x8000u) != 0u) {
        units = 20u;
        line = "TO REPLENISH YOUR HEALTH POINTS.";
        price = 1;
    }
    if (!price) {
        yt2_dialogue_apply(party, dialogue, keyword, quest_live);
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue_temple_state(dialogue, keyword);
        return 1;
    }
    /* sub_0BA35: apply, price = units * multiplier * level. */
    yt2_dialogue_apply(party, dialogue, keyword, quest_live);
    dialogue->price_type = keyword->type;
    dialogue_u32_to_bcd(units * dialogue->price_multiplier *
                            speaker->level,
                        dialogue->cost_bcd);
    memset(dialogue->price_line, 0, sizeof(dialogue->price_line));
    memcpy(dialogue->price_line, line, strlen(line));
    dialogue->price_visible = 1;
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue_temple_state(dialogue, keyword);
    return 1;
}

int yt2_dialogue_dispatch_record(const uint8_t *bytes, size_t size,
                                 yt2_party *party, yt2_dialogue *dialogue,
                                 unsigned int index, int quest_live,
                                 yt2_character *speaker)
{
    yt2_dialogue_keyword keyword;

    if (party == NULL || dialogue == NULL || index == 0u ||
        index > dialogue->keyword_count) {
        return YT2_STATUS_ERROR;
    }
    dialogue->current = index;
    if (yt2_dialogue_keyword_at(bytes, size, dialogue, dialogue->current,
                             &keyword) != YT2_STATUS_OK) {
        return YT2_STATUS_ERROR;
    }
    dialogue->receipt_visible = 0;
    dialogue->train_info_visible = 0;
    dialogue->side_stats_visible = 0;
    dialogue->suppress_text = 0;
    dialogue->price_visible = 0;
    dialogue->price_error = 0;
    dialogue->pay_error_text[0] = '\0';
    if (dialogue_temple_arm(bytes, size, party, dialogue, &keyword,
                            quest_live, speaker)) {
        return YT2_STATUS_OK;
    }
    dialogue->train_receipt_visible = 0;
    dialogue->train_cap_visible = 0;
    dialogue->train_spells_visible = 0;
    dialogue->train_congrats_visible = 0;
    if (dialogue_train_arm(bytes, size, party, dialogue, &keyword,
                           quest_live, speaker)) {
        return YT2_STATUS_OK;
    }
    dialogue->transport_price_visible = 0;
    dialogue->transport_error = 0;
    dialogue->transport_info_visible = 0;
    dialogue->member_page_pending = 0;
    if (dialogue_transport_arm(bytes, size, party, dialogue, &keyword,
                               quest_live, speaker)) {
        return YT2_STATUS_OK;
    }
    if (dialogue_skill_arm(bytes, size, party, dialogue, &keyword,
                           quest_live, speaker)) {
        return YT2_STATUS_OK;
    }
    dialogue->challenge_price_visible = 0;
    dialogue->challenge_result = 0;
    if (dialogue_challenge_arm(bytes, size, party, dialogue, &keyword,
                               quest_live, speaker)) {
        return YT2_STATUS_OK;
    }
    yt2_dialogue_apply(party, dialogue, &keyword, quest_live);
    if ((keyword.flags & 0x0800u) != 0u) {
        /* fn_0CB2A: remember the record and its type word.  The
           type&0x3000 path paints the full modal now (menu rebuilt
           with the pre-arm flags) and owes the fn_195DA recompute
           after that present; other types wait for a key first. */
        dialogue->saved_current = dialogue->current;
        dialogue->type_word = (uint16_t)(keyword.type | 1u);
        if ((keyword.type & 0x3000u) != 0u) {
            yt2_dialogue_build_menu(bytes, size, party, dialogue);
            dialogue->recompute_pending =
                (keyword.type & 0x1000u) == 0u;
            if ((keyword.type & 0x1000u) != 0u) {
                /* loc_0CBDB: fn_1620A page + fn_19636 info paint
                   (the paint copies the buy cost into cost_bcd). */
                dialogue_transport_buy_cost(keyword.text_start,
                                            dialogue->cost_bcd);
                dialogue->transport_info_visible = 1;
                dialogue->member_page_pending = 1;
            }
            dialogue->state =
                (keyword.flags & 0x01u) != 0u ? YT2_DIALOGUE_WAIT_CLOSE
                                              : YT2_DIALOGUE_MENU;
        } else {
            dialogue->state = YT2_DIALOGUE_ARM_WAIT;
        }
        return YT2_STATUS_OK;
    }
    if ((keyword.flags & 0x0080u) != 0u &&
        strncmp(keyword.name, "BUY ", 4u) != 0) {
        /* fn_0A6BC riddle dispatch (loc_07CD8): the answer editor
           pre-empts the tail and the keyword loop. */
        yt2_dialogue_build_menu(bytes, size, party, dialogue);
        dialogue->state = YT2_DIALOGUE_RIDDLE;
        return YT2_STATUS_OK;
    }
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue->state = (keyword.flags & 0x01u) != 0u ? YT2_DIALOGUE_WAIT_CLOSE
                                                   : YT2_DIALOGUE_MENU;
    return YT2_STATUS_OK;
}

static const char *const dialogue_answers[6] = {
    "PENTAGON", "LINGUISTIC", "WHITE POTION", "THAINE", "SHIRLEY", "GAIN",
};

const char *yt2_dialogue_riddle_answer(unsigned int type)
{
    if (type == 0u || type > 6u) {
        return NULL;
    }
    return dialogue_answers[type - 1u];
}

int yt2_dialogue_select(const uint8_t *bytes, size_t size, yt2_party *party,
                        yt2_dialogue *dialogue, unsigned int pick,
                        int quest_live, yt2_character *speaker)
{
    if (party == NULL || dialogue == NULL || pick == 0u ||
        pick > dialogue->visible_count) {
        return YT2_STATUS_ERROR;
    }
    return yt2_dialogue_dispatch_record(bytes, size, party, dialogue,
                                        dialogue->visible[pick - 1u],
                                        quest_live, speaker);
}

static uint32_t dialogue_bcd_to_u32(const uint8_t bcd[4])
{
    uint32_t value = 0u;

    for (unsigned int i = 0u; i < 4u; i++) {
        value = value * 100u + (uint32_t)(bcd[i] >> 4) * 10u +
                (uint32_t)(bcd[i] & 15u);
    }
    return value;
}

static void dialogue_u32_to_bcd(uint32_t value, uint8_t bcd[4])
{
    value %= 100000000u;
    for (int i = 3; i >= 0; i--) {
        unsigned int pair = value % 100u;

        bcd[i] = (uint8_t)(((pair / 10u) << 4) | (pair % 10u));
        value /= 100u;
    }
}

int yt2_dialogue_buy_convert(const char *text, unsigned int length,
                             uint8_t bcd[4])
{
    unsigned int digits[8];
    unsigned int count = 0u;
    int found = 0;

    if (bcd == NULL) {
        return 0;
    }
    memset(bcd, 0, 4u);
    if (text == NULL) {
        return 0;
    }
    /* fn_09CAC: scan from the end, skipping non-digits, at most the
       last eight digits, packing pairs from the right. */
    for (int i = (int)length - 1; i >= 0 && count < 8u; i--) {
        unsigned char c = (unsigned char)text[i];

        if (c < '0' || c > '9') {
            continue;
        }
        digits[count++] = (unsigned int)(c - '0');
        found = 1;
    }
    for (unsigned int i = 0u; i + 1u < count; i += 2u) {
        unsigned int byte_index = 3u - i / 2u;

        bcd[byte_index] =
            (uint8_t)((digits[i + 1u] << 4) | digits[i]);
    }
    if (count % 2u != 0u) {
        unsigned int byte_index = 3u - count / 2u;

        bcd[byte_index] = (uint8_t)digits[count - 1u];
    }
    return found;
}

int yt2_dialogue_buy_purchase(yt2_party *party, unsigned int type,
                              const uint8_t qty_bcd[4])
{
    uint32_t gold;
    uint32_t quantity;
    uint32_t cost;
    uint8_t *purse;

    if (party == NULL || qty_bcd == NULL) {
        return 0;
    }
    quantity = dialogue_bcd_to_u32(qty_bcd);
    gold = dialogue_bcd_to_u32(party->gold);
    if (quantity > gold / 10u) {
        return 0;
    }
    purse = type == 2u ? party->ore : party->nuore;
    dialogue_u32_to_bcd(dialogue_bcd_to_u32(purse) + quantity, purse);
    cost = quantity * 10u;
    dialogue_u32_to_bcd(gold - cost, party->gold);
    return 1;
}

static int dialogue_skill_test(const yt2_character *speaker,
                               unsigned int flag)
{
    unsigned int word;
    unsigned int bit;

    if (speaker == NULL || flag == 0u) {
        return 0;
    }
    word = (flag - 1u) / 16u;
    bit = (flag - 1u) % 16u;
    if (word >= sizeof(speaker->skill_flags) /
                    sizeof(speaker->skill_flags[0])) {
        return 0;
    }
    if (word == 6u) {
        return (speaker->carried_weight & (0x8000u >> bit)) != 0u;
    }
    return (speaker->skill_flags[word] & (0x8000u >> bit)) != 0u;
}

void yt2_dialogue_recompute_flags(const uint8_t *bytes, size_t size,
                                  yt2_dialogue *dialogue,
                                  const yt2_character *speaker)
{
    if (bytes == NULL || dialogue == NULL) {
        return;
    }
    dialogue->flags_a = 0u;
    dialogue->flags_b = 0u;
    for (unsigned int index = 1u; index <= dialogue->keyword_count; index++) {
        yt2_dialogue_keyword keyword;
        int include;

        if (yt2_dialogue_keyword_at(bytes, size, dialogue, index, &keyword) !=
            YT2_STATUS_OK) {
            continue;
        }
        include = (keyword.type & 1u) != 0u ||
                  ((keyword.flags & 0x08u) != 0u && speaker != NULL &&
                   (keyword.text_start & speaker->icon_sel) != 0u);
        if (include) {
            dialogue->flags_a |= keyword.require_a;
            dialogue->flags_b |= keyword.require_b;
        }
    }
}

void yt2_dialogue_finish_arm(const uint8_t *bytes, size_t size,
                             yt2_party *party, yt2_dialogue *dialogue,
                             yt2_character *speaker)
{
    yt2_dialogue_keyword keyword;

    if (bytes == NULL || party == NULL || dialogue == NULL ||
        dialogue->state != YT2_DIALOGUE_ARM_WAIT ||
        yt2_dialogue_keyword_at(bytes, size, dialogue, dialogue->current,
                                &keyword) != YT2_STATUS_OK) {
        return;
    }
    if (speaker != NULL) {
        if ((dialogue->type_word & 0x8000u) != 0u) {
            dialogue_train_eligibility(dialogue, speaker);
        } else if ((dialogue->type_word & 0x4000u) != 0u) {
            dialogue_level_eligibility(dialogue, speaker);
        } else if ((dialogue->type_word & 0x0C00u) != 0u) {
            /* fn_0B86B (0x0400) / fn_0B7DD (0x0800): known-skill gate. */
            dialogue->flags_a =
                (uint16_t)((dialogue->flags_a & 0x1FFFu) | 0x1000u);
            if (!dialogue_skill_test(speaker, dialogue->skill_word)) {
                dialogue->flags_a |= 0x8000u;
            }
        }
    }
    yt2_dialogue_build_menu(bytes, size, party, dialogue);
    dialogue->state = (keyword.flags & 0x01u) != 0u ? YT2_DIALOGUE_WAIT_CLOSE
                                                   : YT2_DIALOGUE_MENU;
}

unsigned int yt2_dialogue_pack_mode(const yt2_dialogue_keyword *keyword)
{
    if (keyword == NULL) {
        return 0u;
    }
    if ((keyword->flags & 0x0100u) != 0u) {
        return 8u;
    }
    if ((keyword->flags & 0x0040u) != 0u) {
        return 4u;
    }
    return 0u;
}

void yt2_dialogue_advance(yt2_dialogue *dialogue)
{
    if (dialogue != NULL && dialogue->state == YT2_DIALOGUE_OPENING) {
        dialogue->state = YT2_DIALOGUE_MENU;
    }
}

void yt2_dialogue_paint(const uint8_t *bytes, size_t size,
                        const yt2_pictures *pictures, yt2_surface *surface,
                        const yt2_party *party, const yt2_dialogue *dialogue)
{
    yt2_dialogue_keyword keyword;
    const yt2_picture_group *frame_group;
    const yt2_picture_group *portrait_group;
    const uint8_t *frame;
    const uint8_t *portrait;

    (void)party;
    if (bytes == NULL || pictures == NULL || surface == NULL ||
        dialogue == NULL) {
        return;
    }
    frame_group = yt2_pictures_group(pictures, DIALOGUE_FRAME_GROUP);
    portrait_group = yt2_pictures_group(pictures, DIALOGUE_PORTRAIT_GROUP);
    frame = yt2_picture_data(pictures, DIALOGUE_FRAME_GROUP,
                             DIALOGUE_FRAME_PIC);
    portrait = yt2_picture_data(pictures, DIALOGUE_PORTRAIT_GROUP,
                                dialogue->portrait);
    if (frame_group != NULL && frame != NULL) {
        yt2_surface_blit_transparent(surface, DIALOGUE_FRAME_X,
                                     DIALOGUE_FRAME_Y, frame,
                                     frame_group->width, frame_group->height,
                                     DIALOGUE_TRANSPARENT);
    }
    if (portrait_group != NULL && portrait != NULL) {
        yt2_surface_blit_transparent(surface, DIALOGUE_PORTRAIT_X,
                                     DIALOGUE_PORTRAIT_Y, portrait,
                                     portrait_group->width,
                                     portrait_group->height,
                                     DIALOGUE_TRANSPARENT);
    }
    if (yt2_dialogue_keyword_at(bytes, size, dialogue, dialogue->current,
                             &keyword) != YT2_STATUS_OK) {
        return;
    }
    if (dialogue->challenge_result == 1) {
        char text[64];
        char number[16];

        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y,
                      "         CONGRATULATIONS!", 0x0Fu);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 12,
                      "YOU HAVE SUCCESSFULLY MASTERED", 0x0Fu);
        snprintf(text, sizeof(text), "THE %s CHALLENGE",
                 dialogue_challenge_skill_name(dialogue->grant_offset));
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 18, text,
                      0x0Fu);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 24,
                      "AND HAVE EARNED A REWARD OF", 0x0Fu);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue->challenge_reward);
        snprintf(text, sizeof(text), "%s GOLD COINS!", number);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 30, text,
                      0x0Fu);
        yt2_text_draw(surface, 22, 115, "GOLD COINS:", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue_bcd_to_u32(party->gold));
        yt2_text_draw(surface, 94, 115, number, 0x8Au);
    } else if (dialogue->challenge_result == 2) {
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 6,
                      "UNFORTUNATELY YOU HAVE FAILED", 0x0Fu);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 12,
                      "TO MASTER THIS CHALLENGE.  MAYBE", 0x0Fu);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 18,
                      "YOU WILL HAVE BETTER LUCK WITH", 0x0Fu);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 24,
                      "YOUR NEXT ATTEMPT.", 0x0Fu);
        yt2_text_draw(surface, 22, 115, "GOLD COINS:", DIALOGUE_TEXT_COLOR);
        {
            char number[16];

            yt2_item_format_commas(number, sizeof(number),
                                   dialogue_bcd_to_u32(party->gold));
            yt2_text_draw(surface, 94, 115, number, 0x8Au);
        }
    } else if (dialogue->challenge_price_visible) {
        char number[16];
        char text[48];

        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y,
                      dialogue->price_line, DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue_bcd_to_u32(dialogue->challenge_cost));
        snprintf(text, sizeof(text), "IT WILL COST %s GOLD", number);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 12, text,
                      DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 24,
                      "IS THAT PRICE AGREEABLE?", DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, 22, 115, "GOLD COINS:", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue_bcd_to_u32(party->gold));
        yt2_text_draw(surface, 94, 115, number, 0x8Au);
    }
    if (dialogue->train_cap_visible) {
        char number[16];

        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y,
                      "UNFORTUNATELY, I CAN ONLY TRAIN",
                      DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 6,
                      "YOU THROUGH LEVEL", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue->grant_amount);
        yt2_text_draw(surface, 130, DIALOGUE_TEXT_Y + 6, number, 0x8Au);
    } else if (dialogue->train_receipt_visible) {
        char number[16];

        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y,
                      "YOU ARE NOW LEVEL  - ", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue->train_level);
        yt2_text_draw(surface, 148, DIALOGUE_TEXT_Y, number, 0x8Au);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 6,
                      "WITH HEALTH POINTS - ", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue->train_max_hp);
        yt2_text_draw(surface, 148, DIALOGUE_TEXT_Y + 6, number, 0x8Au);
        if (dialogue->train_max_mp != 0u) {
            yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 12,
                          "      MAGIC POINTS - ", DIALOGUE_TEXT_COLOR);
            yt2_item_format_commas(number, sizeof(number),
                                   dialogue->train_max_mp);
            yt2_text_draw(surface, 148, DIALOGUE_TEXT_Y + 12, number,
                          0x8Au);
        }
        if (dialogue->train_spells_visible) {
            yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 18,
                          "YOU HAVE LEARNED SOME SPELLS", 0xAAu);
        }
        if (dialogue->train_congrats_visible) {
            yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 24,
                          "CONGRATULATIONS!!", 0x0Fu);
            yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 30,
                          "YOU ARE NOW A", 0x0Fu);
            yt2_text_draw(surface, DIALOGUE_TEXT_X + 84,
                          DIALOGUE_TEXT_Y + 30, dialogue->train_class_line,
                          0x8Au);
        }
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 42,
                      "NOW YOU CAN SPEND YOUR BONUS", DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 48,
                      "POINTS...", DIALOGUE_TEXT_COLOR);
    }
    if (dialogue->transport_price_visible) {
        char number[16];
        const char *name =
            yt2_dialogue_transport_name(dialogue->price_type);

        /* loc_0C7F5 sets the text color to 0x0F for its lines. */
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y,
                      "I WILL BUY YOUR", 0x0Fu);
        if (name != NULL) {
            yt2_text_draw(surface, 118, DIALOGUE_TEXT_Y, name, 0x0Fu);
        }
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 6, "FOR",
                      0x0Fu);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue_bcd_to_u32(dialogue->cost_bcd));
        yt2_text_draw(surface, 46, DIALOGUE_TEXT_Y + 6, number, 0x0Fu);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 18,
                      "DO YOU WANT TO SELL IT NOW?", 0x0Fu);
        yt2_text_draw(surface, 22, 115, "GOLD COINS:", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue_bcd_to_u32(party->gold));
        yt2_text_draw(surface, 94, 115, number, 0x8Au);
    } else if (dialogue->price_visible) {
        /* sub_0BA35 price lines at the text position. */
        char price[48];
        char number[16];
        unsigned int cost = dialogue_bcd_to_u32(dialogue->cost_bcd);
        unsigned int gold = dialogue_bcd_to_u32(party->gold);

        yt2_item_format_commas(number, sizeof(number), cost);
        snprintf(price, sizeof(price), "IT WILL COST %s GOLD", number);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y, price,
                      DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 6,
                      dialogue->price_line, DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 18,
                      "IS THAT PRICE AGREEABLE?", DIALOGUE_TEXT_COLOR);
        yt2_text_draw(surface, 22, 115, "GOLD COINS:", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number), gold);
        yt2_text_draw(surface, 94, 115, number, 0x8Au);
    }
    if (dialogue->transport_info_visible) {
        int index = 0;
        const char *name = NULL;
        char number[16];

        if (yt2_dialogue_transport_name(keyword.text_start) != NULL) {
            int at = 0;
            unsigned int bits = keyword.text_start;

            while (at < 4 && (bits & dialogue_transports[at].bit) == 0u) {
                at++;
            }
            if (at < 4) {
                index = at;
                name = dialogue_transports[at].name;
            }
        }
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y, "NAME:",
                      DIALOGUE_TEXT_COLOR);
        if (name != NULL) {
            yt2_text_draw(surface, 64, DIALOGUE_TEXT_Y, name, 0x0Fu);
            yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y + 6,
                          "COST:", DIALOGUE_TEXT_COLOR);
            yt2_item_format_commas(
                number, sizeof(number),
                dialogue_bcd_to_u32(dialogue_transports[index].buy_cost));
            yt2_text_draw(surface, 64, DIALOGUE_TEXT_Y + 6, number, 0x8Au);
            if ((dialogue_transports[index].fly & 1u) != 0u) {
                yt2_text_draw(surface, DIALOGUE_TEXT_X,
                              DIALOGUE_TEXT_Y + 18,
                              "CAN FLY ANYTIME DAY OR NIGHT", 0x0Fu);
            } else {
                yt2_text_draw(surface, DIALOGUE_TEXT_X,
                              DIALOGUE_TEXT_Y + 18,
                              "CAN ONLY FLY BETWEEN", 0x0Fu);
                yt2_text_draw(
                    surface, 148, DIALOGUE_TEXT_Y + 18,
                    (dialogue_transports[index].fly & 2u) != 0u
                        ? "12AM AND 6PM"
                        : "6PM AND 12AM",
                    0x0Fu);
            }
            if (dialogue_transports[index].uses == 1u) {
                yt2_text_draw(surface, DIALOGUE_TEXT_X,
                              DIALOGUE_TEXT_Y + 24,
                              "MAY BE USED ONCE PER DAY", 0x0Fu);
            } else {
                char line[40];

                snprintf(line, sizeof(line), "MAY BE USED %u TIMES PER DAY",
                         dialogue_transports[index].uses);
                yt2_text_draw(surface, DIALOGUE_TEXT_X,
                              DIALOGUE_TEXT_Y + 24, line, 0x0Fu);
            }
        }
        yt2_text_draw(surface, 22, 115, "GOLD COINS:", DIALOGUE_TEXT_COLOR);
        yt2_item_format_commas(number, sizeof(number),
                               dialogue_bcd_to_u32(party->gold));
        yt2_text_draw(surface, 94, 115, number, 0x8Au);
    }
    if (dialogue->pay_error_text[0] != '\0') {
        /* sub_0C8CF failure: the error line replaces the record
           text block (fn_0CBFD paint at the text origin); the
           keyword menu still paints below. */
        yt2_text_draw(surface, DIALOGUE_TEXT_X, DIALOGUE_TEXT_Y,
                      dialogue->pay_error_text, DIALOGUE_TEXT_COLOR);
    }
    /* Text block (sub_0BB5C/fn_19010): pre-wrapped lines through
       the speaker tier.  fn_19010 pages faces per WORD (sub_1912E
       draws one word per call): the first `zeros` words of each
       5-word group paint in the plain bank, the rest alien. */
    {
        unsigned int tier_bank = 0u;
        unsigned int tier_zeros = 5u;
        unsigned int word_index = 0u;

        yt2_dialogue_tier(party, dialogue, &tier_bank, &tier_zeros);
        for (unsigned int line = 0u;
             line < keyword.text_count &&
                 dialogue->pay_error_text[0] == '\0' &&
                 !dialogue->suppress_text &&
                 !dialogue->price_visible &&
                 !dialogue->transport_price_visible &&
                 !dialogue->train_receipt_visible &&
                 !dialogue->train_cap_visible &&
                 !dialogue->challenge_price_visible &&
                 dialogue->challenge_result == 0 &&
                 !dialogue->transport_info_visible; line++) {
            char text[1][35];
            int x = DIALOGUE_TEXT_X;
            int y = DIALOGUE_TEXT_Y +
                    (int)line * (int)YT2_TEXT_GLYPH_HEIGHT;
            const char *cursor;

            if (yt2_dialogue_text_lines(bytes, size, dialogue,
                                        keyword.text_start + line *
                                        YT2_WORLD_DIALOGUE_TEXT_SIZE,
                                        1u, text) == 0u) {
                break;
            }
            cursor = text[0];
            {
                unsigned int line_words = 0u;

                while (*cursor != '\0') {
                    char word[36];
                    unsigned int len = 0u;
                    unsigned int bank;

                    if (*cursor == ' ') {
                        x += (int)YT2_TEXT_GLYPH_WIDTH;
                        cursor++;
                        continue;
                    }
                    while (cursor[len] != '\0' && cursor[len] != ' ' &&
                           len < sizeof(word) - 1u) {
                        word[len] = cursor[len];
                        len++;
                    }
                    word[len] = '\0';
                    bank = (word_index % 5u) < tier_zeros ? 0u : tier_bank;
                    yt2_text_draw_bank(surface, x, y, word,
                                       DIALOGUE_TEXT_COLOR, bank);
                    x += (int)yt2_text_width(word);
                    word_index++;
                    line_words++;
                    cursor += len;
                }
                /* fn_19010/sub_1912E: a blank text line still
                   consumes one word-pattern slot. */
                if (line_words == 0u) {
                    word_index++;
                }
            }
        }
    }
    if (dialogue->receipt_visible) {
        yt2_text_draw(surface, 240, 96, dialogue->receipt_title, 0xAAu);
        yt2_text_draw(surface, 240, 102, dialogue->receipt_line, 0x0Fu);
    }
    if (dialogue->train_info_visible && party != NULL &&
        party->assigned[0] != 0u &&
        party->assigned[0] <= YT2_ROSTER_SLOTS) {
        /* fn_16171 side-panel training info (fn_0B8A3). */
        const yt2_character *speaker =
            &party->roster[party->assigned[0] - 1u];
        char number[16];

        yt2_text_draw(surface, 241, 87, speaker->name, 0x8Au);
        yt2_text_draw(surface, 241, 96, "TRAINING:", 0xAAu);
        yt2_text_draw(surface, 241, 102, "CURRENTLY", 0x8Au);
        yt2_text_draw(surface, 241, 108, "LEVEL", 0x8Au);
        yt2_item_format_commas(number, sizeof(number), speaker->level);
        yt2_text_draw(surface, 283, 108, number, 0x8Au);
        if (speaker->ready != 0u) {
            yt2_text_draw(surface, 241, 114, "READY FOR", 0x0Fu);
            yt2_text_draw(surface, 241, 120, "LEVEL", 0x0Fu);
            yt2_item_format_commas(number, sizeof(number), speaker->ready);
            yt2_text_draw(surface, 283, 120, number, 0x0Fu);
        }
    }
    if (dialogue->transport_error) {
        yt2_text_draw(surface, 22, 103,
                      "YOU ALREADY HAVE ONE OF THOSE!", 0x7Bu);
    }
    if (dialogue->price_error) {
        yt2_text_draw(surface, 22, 103, "YOU DON'T HAVE ENOUGH GOLD.",
                      0x7Bu);
    }
    if (dialogue->state == YT2_DIALOGUE_OPENING ||
        dialogue->state == YT2_DIALOGUE_ARM_WAIT ||
        dialogue->state == YT2_DIALOGUE_TRAIN_WAIT ||
        dialogue->state == YT2_DIALOGUE_CHALLENGE_WAIT ||
        dialogue->state == YT2_DIALOGUE_RIDDLE) {
        return;
    }
    for (unsigned int index = 0u; index < dialogue->visible_count; index++) {
        yt2_dialogue_keyword visible;
        int x = index < 5u ? DIALOGUE_KEYWORD_X0 : DIALOGUE_KEYWORD_X1;
        int y = DIALOGUE_KEYWORD_Y + (int)(index % 5u) * 6;

        if (yt2_dialogue_keyword_at(bytes, size, dialogue,
                                 dialogue->visible[index], &visible) ==
            YT2_STATUS_OK) {
            yt2_text_draw(surface, x, y, visible.name,
                          DIALOGUE_KEYWORD_COLOR);
        }
    }
}

/* fn_09ADC: 4-byte BCD add with carry from the low byte. */
static void dialogue_bcd_add(uint8_t *dst, const uint8_t *src)
{
    unsigned int carry = 0u;

    for (int i = 3; i >= 0; i--) {
        unsigned int sum = (unsigned int)(dst[i] >> 4) * 10u +
                           (unsigned int)(dst[i] & 15u) +
                           (unsigned int)(src[i] >> 4) * 10u +
                           (unsigned int)(src[i] & 15u) + carry;

        carry = sum > 99u ? 1u : 0u;
        sum %= 100u;
        dst[i] = (uint8_t)(((sum / 10u) << 4) | (sum % 10u));
    }
}

/* Stat pointer by save-slot offset (current block 0x3C, maximum 0x7C,
   27 u16 stats in slot order; fn_0B588 addresses members this way). */
static uint16_t *dialogue_stat_at(yt2_character *member, unsigned int offset)
{
    yt2_stats *stats;
    unsigned int index;
    uint16_t *fields[27];

    if (offset >= 0x3Cu && offset < 0x3Cu + 54u) {
        stats = &member->current;
        index = (offset - 0x3Cu) / 2u;
    } else if (offset >= 0x7Cu && offset < 0x7Cu + 54u) {
        stats = &member->maximum;
        index = (offset - 0x7Cu) / 2u;
    } else {
        return NULL;
    }
    fields[0] = &stats->attributes.strength;
    fields[1] = &stats->attributes.dexterity;
    fields[2] = &stats->attributes.stamina;
    fields[3] = &stats->attributes.intelligence;
    fields[4] = &stats->attributes.wisdom;
    fields[5] = &stats->attributes.charisma;
    fields[6] = &stats->combat.projectile_accuracy;
    fields[7] = &stats->combat.battle_accuracy;
    fields[8] = &stats->combat.battle_damage;
    fields[9] = &stats->combat.projectile_damage;
    fields[10] = &stats->combat.absorption;
    fields[11] = &stats->combat.hit_points;
    fields[12] = &stats->combat.magic_points;
    fields[13] = &stats->combat.carry_capacity;
    fields[14] = &stats->skills.survival;
    fields[15] = &stats->skills.projectile;
    fields[16] = &stats->skills.slashing;
    fields[17] = &stats->skills.bashing;
    fields[18] = &stats->skills.polearm;
    fields[19] = &stats->skills.casting;
    fields[20] = &stats->skills.mapping;
    fields[21] = &stats->skills.navigation;
    fields[22] = &stats->skills.bartering;
    fields[23] = &stats->skills.repair;
    fields[24] = &stats->skills.thievery;
    fields[25] = &stats->skills.linguistics;
    fields[26] = &stats->skills.chemistry;
    return fields[index];
}

static unsigned int dialogue_grant_cap(unsigned int offset)
{
    return offset == 0x52u || offset == 0x54u ? 9999u : 999u;
}

/* Tail grants (fn_0B588 stat on record flag 0x200, fn_0B6C3 XP on
   0x400): once per grant flag, receipt into the dialogue session.
   Returns nonzero when the stat arm ran (the caller then refreshes
   the party skill means, B1's fn_0ABEC). */
int yt2_dialogue_tail_grants(yt2_party *party, yt2_dialogue *dialogue,
                             const yt2_dialogue_keyword *keyword)
{
    int stat_granted = 0;
    static const char *const stat_names[27] = {
        "STRENGTH", "DEXTERITY", "STAMINA", "INTELLIGENCE", "WISDOM",
        "CHARISMA", "", "", "", "", "", "HIT POINTS", "MAGIC POINTS", "",
        "SURVIVAL", "PROJECTILE", "SLASHING", "BASHING", "POLEARM",
        "CASTING", "MAPPING", "NAVIGATION", "BARTERING", "REPAIR",
        "THIEVERY", "LINGUISTICS", "CHEMISTRY",
    };

    if (party == NULL || dialogue == NULL || keyword == NULL) {
        return 0;
    }
    if ((keyword->flags & 0x0200u) != 0u &&
        !yt2_party_quest_test(party, dialogue->grant_flag)) {
        unsigned int amount = dialogue->grant_amount;
        unsigned int cap = dialogue_grant_cap(dialogue->grant_offset);
        unsigned int stat_index = dialogue->grant_offset >= 0x3Cu
                                      ? (dialogue->grant_offset - 0x3Cu) / 2u
                                      : 27u;
        char number[16];

        if (stat_index < 27u) {
            strncpy(dialogue->receipt_title, stat_names[stat_index],
                    sizeof(dialogue->receipt_title) - 1u);
        } else {
            dialogue->receipt_title[0] = '\0';
        }
        yt2_item_format_commas(number, sizeof(number), amount);
        {
            size_t length = strlen(number);

            if (length > sizeof(dialogue->receipt_line) - 2u) {
                length = sizeof(dialogue->receipt_line) - 2u;
            }
            dialogue->receipt_line[0] = '+';
            memcpy(dialogue->receipt_line + 1, number, length);
            dialogue->receipt_line[1u + length] = '\0';
        }
        dialogue->receipt_visible = 1;
        yt2_party_quest_set(party, dialogue->grant_flag);
        stat_granted = 1;
        for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
            unsigned int slot = party->assigned[i];
            yt2_character *member;
            uint16_t *current;
            uint16_t *maximum;

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[slot - 1u];
            if ((member->status & 0x40u) != 0u) {
                continue;
            }
            current = dialogue_stat_at(member, dialogue->grant_offset);
            maximum =
                dialogue_stat_at(member, dialogue->grant_offset + 0x40u);
            if (current == NULL || maximum == NULL ||
                (int16_t)*current <= 0) {
                continue;
            }
            *current =
                (uint16_t)(((unsigned int)*current + amount) > cap
                               ? cap
                               : (unsigned int)*current + amount);
            *maximum =
                (uint16_t)(((unsigned int)*maximum + amount) > cap
                               ? cap
                               : (unsigned int)*maximum + amount);
            yt2_party_rederive(member);
        }
    }
    if ((keyword->flags & 0x0400u) != 0u &&
        !yt2_party_quest_test(party, dialogue->grant_flag)) {
        uint8_t amount[4];
        uint8_t reversed[4];
        char number[16];

        amount[0] = (uint8_t)(dialogue->grant_bcd & 0xFFu);
        amount[1] = (uint8_t)((dialogue->grant_bcd >> 8) & 0xFFu);
        amount[2] = (uint8_t)((dialogue->grant_bcd >> 16) & 0xFFu);
        amount[3] = (uint8_t)((dialogue->grant_bcd >> 24) & 0xFFu);
        for (unsigned int i = 0u; i < 4u; i++) {
            reversed[i] = amount[3u - i];
        }
        {
            unsigned int value = 0u;

            for (unsigned int i = 0u; i < 4u; i++) {
                value = value * 100u +
                        (unsigned int)(amount[3u - i] >> 4) * 10u +
                        (unsigned int)(amount[3u - i] & 15u);
            }
            (void)reversed;
            yt2_item_format_commas(number, sizeof(number), value);
        }
        strncpy(dialogue->receipt_title, "EXPERIENCE:",
                sizeof(dialogue->receipt_title) - 1u);
        dialogue->receipt_title[sizeof(dialogue->receipt_title) - 1u] = '\0';
        {
            size_t length = strlen(number);

            if (length > sizeof(dialogue->receipt_line) - 2u) {
                length = sizeof(dialogue->receipt_line) - 2u;
            }
            dialogue->receipt_line[0] = '+';
            memcpy(dialogue->receipt_line + 1, number, length);
            dialogue->receipt_line[1u + length] = '\0';
        }
        dialogue->receipt_visible = 1;
        yt2_party_quest_set(party, dialogue->grant_flag);
        for (unsigned int i = 0u; i < YT2_PARTY_ASSIGNED_MAX; i++) {
            unsigned int slot = party->assigned[i];
            yt2_character *member;
            uint8_t experience[4];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            member = &party->roster[slot - 1u];
            if ((member->status & 0x40u) != 0u) {
                continue;
            }
            experience[0] = (uint8_t)(member->experience & 0xFFu);
            experience[1] = (uint8_t)((member->experience >> 8) & 0xFFu);
            experience[2] = (uint8_t)((member->experience >> 16) & 0xFFu);
            experience[3] = (uint8_t)((member->experience >> 24) & 0xFFu);
            dialogue_bcd_add(experience, amount);
            member->experience =
                (uint32_t)experience[0] | ((uint32_t)experience[1] << 8) |
                ((uint32_t)experience[2] << 16) |
                ((uint32_t)experience[3] << 24);
            yt2_party_level_ready(member);
        }
    }
    return stat_granted;
}
