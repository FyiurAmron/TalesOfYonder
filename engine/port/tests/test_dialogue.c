#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "yt2/dialogue.h"
#include "yt2/spells.h"
#include "yt2/text.h"
#include "yt2/endian.h"

/* Governor (NPC 1) keyword records, transcribed from WORLD.DAT file 15
   (header: pic 185, 15 keywords at block 1, 90 text lines at block 1,
   portrait quest word 13).  Field order matches yt2_dialogue_keyword. */
static const yt2_dialogue_keyword governor_keywords[15] = {
    {"HELLO       ", 0x0000, 0x0000, 0, 8, 0x0000, 0x0000, 0x88C0, 0x0000,
     0x0000, 0x0000, {-13, 0, 0, 0, 0, 0}, {13, 0, 0, 0, 0, 0}},
    {"HELLO-2     ", 0x0000, 0x0000, 272, 2, 0x0000, 0x0000, 0x88E7, 0x0000,
     0x0000, 0x0000, {13, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"BLACKWING   ", 0x0000, 0x0000, 340, 8, 0x8000, 0x0000, 0x6000, 0x0000,
     0x8000, 0x0000, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"NUORE       ", 0x0000, 0x0000, 612, 8, 0x4000, 0x0000, 0x0000, 0x0000,
     0x4000, 0x0000, {-147, 0, 0, 0, 0, 0}, {94, 0, 0, 0, 0, 0}},
    {"BATS        ", 0x0000, 0x0000, 884, 7, 0x2000, 0x0000, 0x0000, 0x0000,
     0x2000, 0x0000, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"PORT HOPE   ", 0x0000, 0x0000, 1122, 6, 0x0800, 0x0000, 0x0400, 0x0000,
     0x0800, 0x0000, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"NEED HELP   ", 0x0000, 0x0000, 1326, 8, 0x0400, 0x0000, 0x0000, 0x0000,
     0x0400, 0x0000, {-147, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"KEY         ", 0x1020, 0x014D, 1598, 3, 0x0040, 0x0000, 0x0100, 0x0000,
     0xFFFF, 0x0000, {24, -15, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"DONE        ", 0x0016, 0x0000, 1700, 2, 0x0100, 0x0000, 0x0040, 0x0000,
     0x0100, 0x0000, {0, 0, 0, 0, 0, 0}, {15, 0, 0, 0, 0, 0}},
    {"ISLAND      ", 0x0000, 0x0000, 1768, 7, 0x0020, 0x0000, 0x0010, 0x0000,
     0x0020, 0x0000, {69, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"EXPLORE     ", 0x0000, 0x0000, 2006, 7, 0x0010, 0x0000, 0x0000, 0x0000,
     0x0010, 0x0000, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"GNOMES      ", 0x0000, 0x0000, 2244, 9, 0x0004, 0x0000, 0x0000, 0x0000,
     0x0004, 0x0000, {41, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"ELVES       ", 0x0000, 0x0000, 2550, 8, 0x0002, 0x0000, 0x0000, 0x0000,
     0x0002, 0x0000, {72, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"HALFLINGS   ", 0x0000, 0x0000, 2822, 5, 0x0001, 0x0000, 0x0000, 0x0000,
     0x0001, 0x0000, {83, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
    {"BYE         ", 0x0001, 0x0000, 2992, 2, 0x0080, 0x0000, 0x0000, 0x0000,
     0xFFFF, 0xFFFF, {0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0}},
};

static void plant_keyword(uint8_t *bytes, unsigned int index,
                          const yt2_dialogue_keyword *keyword)
{
    uint8_t *record = bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                      (1u + index) * YT2_WORLD_DIALOGUE_KEYWORD_SIZE;
    uint16_t words[22];

    memcpy(record, keyword->name, YT2_DIALOGUE_NAME_LENGTH);
    words[0] = keyword->flags;
    words[1] = keyword->type;
    words[2] = keyword->text_start;
    words[3] = keyword->text_count;
    words[4] = keyword->require_a;
    words[5] = keyword->require_b;
    words[6] = keyword->set_a;
    words[7] = keyword->set_b;
    words[8] = keyword->clear_a;
    words[9] = keyword->clear_b;
    for (unsigned int i = 0u; i < 6u; i++) {
        words[10u + i] = (uint16_t)keyword->require_flags[i];
        words[16u + i] = (uint16_t)keyword->effects[i];
    }
    for (unsigned int i = 0u; i < 22u; i++) {
        yt2_write_u16(record + 14u + i * 2u, words[i]);
    }
}


static void plant_header(uint8_t *bytes, unsigned int npc, uint16_t pic,
                         uint16_t kw_count, uint16_t kw_start,
                         uint16_t grant_flag, uint16_t grant_offset,
                         uint16_t grant_amount, uint16_t skill_word)
{
    uint8_t *header = bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                      npc * YT2_WORLD_DIALOGUE_HEADER_SIZE;

    yt2_write_u16(header + 0x00u, pic);
    yt2_write_u16(header + 0x04u, kw_count);
    yt2_write_u16(header + 0x08u, kw_start);
    yt2_write_u16(header + 0x0Au, 1u);
    yt2_write_u16(header + 0x12u, grant_flag);
    yt2_write_u16(header + 0x14u, grant_offset);
    yt2_write_u16(header + 0x16u, grant_amount);
    yt2_write_u16(header + 0x1Au, skill_word);
}

static void plant_record(uint8_t *bytes, unsigned int start,
                         unsigned int index, const char *name,
                         uint16_t flags, uint16_t type,
                         uint16_t require_a)
{
    uint8_t *record = bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                      (start + index) * YT2_WORLD_DIALOGUE_KEYWORD_SIZE;
    yt2_dialogue_keyword keyword;

    memset(&keyword, 0, sizeof(keyword));
    memcpy(keyword.name, name, strlen(name));
    keyword.flags = flags;
    keyword.type = type;
    keyword.text_start = (uint16_t)(index * 34u);
    keyword.text_count = 1u;
    /* B1 sub_0B8DE: zero-require records never list; fixtures seed
       flags_a 0x8000 from the opening record and topics default
       to requiring it (explicit require_a still wins). */
    keyword.require_a =
        require_a != 0u ? require_a : (index > 1u ? 0x8000u : 0u);
    plant_keyword(bytes, start + index - 2u, &keyword);
    (void)record;
}

static uint8_t *plant_world(size_t *size_out)
{
    size_t size = 0x180000u;
    uint8_t *bytes = calloc(1, size);
    uint8_t *header;
    static const char *const lines[2] = {
        "AS YOU APPROACH, YOU CAN SEE THAT",
        "THE GOVERNOR IS VERY CONCERNED",
    };

    if (bytes == NULL) {
        return NULL;
    }
    header = bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET + 40u;
    yt2_write_u16(header + 0x00u, 185u);
    yt2_write_u16(header + 0x02u, 0u);
    yt2_write_u16(header + 0x04u, 15u);
    yt2_write_u16(header + 0x06u, 90u);
    yt2_write_u16(header + 0x08u, 1u);
    yt2_write_u16(header + 0x0Au, 1u);
    yt2_write_u16(header + 0x0Cu, 13u);
    for (unsigned int i = 0u; i < 15u; i++) {
        plant_keyword(bytes, i, &governor_keywords[i]);
    }
    for (unsigned int i = 0u; i < 2u; i++) {
        uint8_t *line = bytes + YT2_WORLD_DIALOGUE_TEXT_OFFSET +
                        (1u + i) * YT2_WORLD_DIALOGUE_TEXT_SIZE;

        memcpy(line, lines[i], strlen(lines[i]));
    }
    /* HELLO-2's opening line (byte offset 272 = line 8). */
    memcpy(bytes + YT2_WORLD_DIALOGUE_TEXT_OFFSET +
               (1u + 8u) * YT2_WORLD_DIALOGUE_TEXT_SIZE,
           lines[0], strlen(lines[0]));
    *size_out = size;
    return bytes;
}

static int rect_has_color(const yt2_surface *surface, int x, int y,
                          unsigned int width, unsigned int height,
                          uint8_t color)
{
    for (unsigned int row = 0u; row < height; row++) {
        for (unsigned int col = 0u; col < width; col++) {
            if (surface->pixels[(size_t)(y + (int)row) * surface->stride +
                                (size_t)(x + (int)col)] == color) {
                return 1;
            }
        }
    }
    return 0;
}

int test_dialogue(void)
{
    size_t size = 0u;
    uint8_t *bytes = plant_world(&size);
    yt2_party party;
    yt2_dialogue dialogue;
    yt2_dialogue_keyword keyword;
    char lines[2][35];

    CHECK(bytes != NULL);
    if (bytes == NULL) {
        return 0;
    }
    memset(&party, 0, sizeof(party));

    /* Quest bank words and bits. */
    CHECK(!yt2_party_quest_test(&party, 13u));
    yt2_party_quest_set(&party, 13u);
    yt2_party_quest_set(&party, 183u);
    CHECK(yt2_party_quest_test(&party, 13u));
    CHECK(yt2_party_quest_test(&party, 183u));
    CHECK(!yt2_party_quest_test(&party, 12u));
    yt2_party_quest_clear(&party, 13u);
    CHECK(!yt2_party_quest_test(&party, 13u));
    yt2_party_quest_clear(&party, 183u);

    /* Open: record 1 applies (BA6 0x88C0, quest 13), menu as B1. */
    CHECK(yt2_dialogue_open(bytes, size, &party, 1u, &dialogue) ==
          YT2_STATUS_OK);
    CHECK(dialogue.current == 1u);
    CHECK(dialogue.state == YT2_DIALOGUE_OPENING);
    CHECK(dialogue.portrait == 185u);
    CHECK(dialogue.flags_a == 0x88C0u);
    CHECK(yt2_party_quest_test(&party, 13u));
    /* B1 sub_0B8DE: HELLO/HELLO-2 (zero require) never list. */
    CHECK(dialogue.visible_count == 3u);
    CHECK(dialogue.visible[0] == 3u);
    CHECK(dialogue.visible[1] == 6u);
    CHECK(dialogue.visible[2] == 15u);

    /* Keyword and text reads. */
    CHECK(yt2_dialogue_keyword_at(bytes, size, &dialogue, 8u, &keyword) ==
          YT2_STATUS_OK);
    CHECK(keyword.flags == 0x1020u);
    CHECK(keyword.type == 0x014Du);
    CHECK(keyword.require_flags[0] == 24);
    CHECK(keyword.require_flags[1] == -15);
    CHECK(yt2_dialogue_keyword_at(bytes, size, &dialogue, 16u, &keyword) ==
          YT2_STATUS_ERROR);
    CHECK(yt2_dialogue_text_lines(bytes, size, &dialogue, 0u, 2u, lines) ==
          2u);
    CHECK(strcmp(lines[0], "AS YOU APPROACH, YOU CAN SEE THAT") == 0);
    CHECK(strcmp(lines[1], "THE GOVERNOR IS VERY CONCERNED") == 0);

    /* BLACKWING (visible 1): BA6 0x68C0, NUORE/BATS appear. */
    yt2_dialogue_advance(&dialogue);
    CHECK(dialogue.state == YT2_DIALOGUE_MENU);
    CHECK(yt2_dialogue_select(bytes, size, &party, &dialogue, 1u, 1, NULL) ==
          YT2_STATUS_OK);
    CHECK(dialogue.current == 3u);
    CHECK(dialogue.flags_a == 0x68C0u);
    CHECK(dialogue.visible_count == 4u);
    CHECK(dialogue.visible[0] == 4u);
    CHECK(dialogue.visible[1] == 5u);

    /* NUORE (visible 1): quest 94 set, BA6 0x28C0. */
    CHECK(yt2_dialogue_select(bytes, size, &party, &dialogue, 1u, 1, NULL) ==
          YT2_STATUS_OK);
    CHECK(dialogue.current == 4u);
    CHECK(dialogue.flags_a == 0x28C0u);
    CHECK(yt2_party_quest_test(&party, 94u));
    CHECK(dialogue.visible_count == 3u);

    /* BYE (visible 3): flag 1 waits for close; BA6 cleared. */
    CHECK(yt2_dialogue_select(bytes, size, &party, &dialogue, 3u, 1, NULL) ==
          YT2_STATUS_OK);
    CHECK(dialogue.current == 15u);
    CHECK(dialogue.state == YT2_DIALOGUE_WAIT_CLOSE);
    CHECK(dialogue.flags_a == 0u);

    /* Out-of-range picks fail without state damage. */
    CHECK(yt2_dialogue_select(bytes, size, &party, &dialogue, 9u, 1, NULL) ==
          YT2_STATUS_ERROR);
    CHECK(dialogue.current == 15u);

    /* Reopen with quest 13 set: opening record is HELLO-2. */
    CHECK(yt2_dialogue_open(bytes, size, &party, 1u, &dialogue) ==
          YT2_STATUS_OK);
    CHECK(dialogue.current == 2u);
    CHECK(dialogue.flags_a == 0x88E7u);

    /* Paint: frame, portrait, text; keywords hidden until advance. */
    {
        yt2_pictures pictures;
        yt2_surface surface;
        uint8_t *image = calloc(1, 300000u);

        CHECK(image != NULL);
        memset(&pictures, 0, sizeof(pictures));
        pictures.bytes = image;
        pictures.size = 300000u;
        pictures.groups[1].width = 210u;
        pictures.groups[1].height = 105u;
        pictures.groups[1].count = 4u;
        pictures.groups[7].width = 32u;
        pictures.groups[7].height = 32u;
        pictures.groups[7].count = 270u;
        pictures.groups[7].offset = 100000u;
        memset(image + pictures.groups[1].offset + 3u * 210u * 105u, 0x11,
               210u * 105u);
        memset(image + pictures.groups[7].offset + 185u * 32u * 32u, 0x22,
               32u * 32u);
        CHECK(yt2_surface_init(&surface, 320u, 200u) == YT2_STATUS_OK);
        yt2_surface_clear(&surface, 0xAAu);
        yt2_dialogue_paint(bytes, size, &pictures, &surface, &party,
                           &dialogue);
        CHECK(surface.pixels[23u * surface.stride + 15u] == 0x11u);
        CHECK(surface.pixels[31u * surface.stride + 21u] == 0x22u);
        CHECK(rect_has_color(&surface, 22, 67, 200, 12, 0x0Du));
        CHECK(!rect_has_color(&surface, 58, 32, 84, 6, 0x8Au));
        yt2_dialogue_advance(&dialogue);
        yt2_dialogue_paint(bytes, size, &pictures, &surface, &party,
                           &dialogue);
        CHECK(rect_has_color(&surface, 58, 32, 84, 6, 0x8Au));
        free(surface.pixels);
        free(image);
    }


    /* Synthetic NPCs for the arm/tail tests. */
    plant_header(bytes, 2u, 186u, 5u, 100u, 50u, 0x3Cu, 5u, 3u);
    plant_record(bytes, 100u, 1u, "TRAIN", 0x0800u, 0x8000u, 0x1000u);
    plant_record(bytes, 100u, 2u, "HEALED", 0u, 0u, 0x8000u);
    plant_record(bytes, 100u, 3u, "WEAK", 0u, 1u, 0x0200u);
    plant_record(bytes, 100u, 4u, "STAT", 0x0200u, 0u, 0u);
    plant_record(bytes, 100u, 5u, "XP", 0x0400u, 0u, 0u);
    plant_header(bytes, 3u, 187u, 2u, 300u, 60u, 0x1000u, 0u, 3u);
    plant_record(bytes, 300u, 1u, "SKILL", 0x0800u, 0x0400u, 0x1000u);
    plant_record(bytes, 300u, 2u, "AFTER", 0u, 0u, 0x8000u);

    /* --- fn_0CB2A train arm (type 0x8000) + tail grants + recompute --- */
    {
        yt2_party party2;
        yt2_dialogue_keyword kw;

        memset(&party2, 0, sizeof(party2));
        party2.assigned[0] = 1u;
        party2.roster[0].status = 0x8000u;
        party2.roster[0].current.combat.hit_points = 10u;
        party2.roster[0].maximum.combat.hit_points = 20u;
        party2.roster[0].current.attributes.strength = 50u;
        party2.roster[0].maximum.attributes.strength = 50u;
        party2.roster[0].level = 1u;

        CHECK(yt2_dialogue_open(bytes, size, &party2, 2u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.current == 1u);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        CHECK(dialogue.type_word == 0x8001u);
        yt2_dialogue_finish_arm(bytes, size, &party2, &dialogue,
                                &party2.roster[0]);
        CHECK(dialogue.state == YT2_DIALOGUE_MENU);
        CHECK(dialogue.flags_a == 0xD000u);
        CHECK(dialogue.visible_count == 4u);
        CHECK(dialogue.visible[0] == 1u);
        CHECK(dialogue.visible[1] == 2u);
        CHECK(dialogue.visible[2] == 4u);
        CHECK(dialogue.visible[3] == 5u);

        /* fn_195DA: only the type&1 record (WEAK) contributes. */
        yt2_dialogue_recompute_flags(bytes, size, &dialogue,
                                     &party2.roster[0]);
        CHECK(dialogue.flags_a == 0x0200u);
        CHECK(dialogue.flags_b == 0u);

        /* Stat grant (pick STAT=visible 3 after restoring train flags). */
        dialogue.flags_a = 0xD000u;
        CHECK(yt2_dialogue_select(bytes, size, &party2, &dialogue, 3u, 1, NULL) ==
              YT2_STATUS_OK);
        CHECK(dialogue.current == 4u);
        CHECK(yt2_dialogue_keyword_at(bytes, size, &dialogue, 4u, &kw) ==
              YT2_STATUS_OK);
        CHECK(yt2_dialogue_tail_grants(&party2, &dialogue, &kw) != 0);
        CHECK(party2.roster[0].current.attributes.strength == 55u);
        CHECK(party2.roster[0].maximum.attributes.strength == 55u);
        CHECK(party2.roster[0].current.combat.carry_capacity == 550u);
        CHECK(yt2_party_quest_test(&party2, 50u));
        CHECK(dialogue.receipt_visible);
        CHECK(strcmp(dialogue.receipt_title, "STRENGTH") == 0);
        CHECK(strcmp(dialogue.receipt_line, "+5") == 0);
        /* Once only. */
        CHECK(yt2_dialogue_tail_grants(&party2, &dialogue, &kw) == 0);
        CHECK(party2.roster[0].current.attributes.strength == 55u);

        /* XP grant on NPC 3 (BCD amount 1000 at header +0x14). */
        CHECK(yt2_dialogue_open(bytes, size, &party2, 3u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        yt2_dialogue_finish_arm(bytes, size, &party2, &dialogue,
                                &party2.roster[0]);
        /* Skill bit 3 clear: train topic unlocked (0x9000). */
        CHECK(dialogue.flags_a == 0x9000u);
        CHECK(dialogue.visible_count == 2u);
        CHECK(dialogue.visible[0] == 1u);
        CHECK(dialogue.visible[1] == 2u);
        CHECK(yt2_dialogue_select(bytes, size, &party2, &dialogue, 2u, 1, NULL) ==
              YT2_STATUS_OK);
        CHECK(dialogue.current == 2u);
        /* Grant XP manually via the XP record path: select AFTER has
           no tail flags; drive the tail with a synthetic flag word. */
        kw.flags = 0x0400u;
        CHECK(yt2_dialogue_tail_grants(&party2, &dialogue, &kw) == 0);
        CHECK(party2.roster[0].experience == 0x1000u);
        CHECK(strcmp(dialogue.receipt_title, "EXPERIENCE:") == 0);
        CHECK(strcmp(dialogue.receipt_line, "+1,000") == 0);
        /* fn_0B4EE (byte0-first BCD compare): XP bytes 00 10 00 00
           (=100,000) pass thresholds through level 9 (79,700) and
           stop at level 10's 125,000, so ready is 10. */
        CHECK(party2.roster[0].ready == 10u);

        /* Skill known: topic stays locked. */
        party2.roster[0].skill_flags[0] = 0x2000u; /* skill 3, B1 (f-1) encoding */
        CHECK(yt2_dialogue_open(bytes, size, &party2, 3u, &dialogue) ==
              YT2_STATUS_OK);
        yt2_dialogue_finish_arm(bytes, size, &party2, &dialogue,
                                &party2.roster[0]);
        CHECK(dialogue.flags_a == 0x1000u);
        CHECK(dialogue.visible_count == 1u);
        CHECK(dialogue.visible[0] == 1u);
    }

    /* Pack-arm mode mapping (fn_0B195 0x100 -> 8, fn_0B25A 0x40 -> 4). */
    {
        yt2_dialogue_keyword probe;

        memset(&probe, 0, sizeof(probe));
        CHECK(yt2_dialogue_pack_mode(&probe) == 0u);
        probe.flags = 0x0100u;
        CHECK(yt2_dialogue_pack_mode(&probe) == 8u);
        probe.flags = 0x0040u;
        CHECK(yt2_dialogue_pack_mode(&probe) == 4u);
        probe.flags = 0x0140u;
        CHECK(yt2_dialogue_pack_mode(&probe) == 8u);
        CHECK(yt2_dialogue_pack_mode(NULL) == 0u);
    }

    /* Buy conversion/purchase (fn_09CAC + fn_0B00F legs). */
    {
        yt2_party purse;
        uint8_t qty[4];

        CHECK(yt2_dialogue_buy_convert("12a3", 4u, qty));
        CHECK(qty[0] == 0u && qty[1] == 0u && qty[2] == 0x01u &&
              qty[3] == 0x23u);
        CHECK(yt2_dialogue_buy_convert("7", 1u, qty));
        CHECK(qty[3] == 0x07u && qty[2] == 0u);
        CHECK(yt2_dialogue_buy_convert("123456789", 9u, qty));
        CHECK(qty[0] == 0x23u && qty[3] == 0x89u);
        CHECK(!yt2_dialogue_buy_convert("abc", 3u, qty));
        CHECK(!yt2_dialogue_buy_convert("", 0u, qty));

        memset(&purse, 0, sizeof(purse));
        /* gold 250 BCD, ore 5 */
        purse.gold[2] = 0x02u;
        purse.gold[3] = 0x50u;
        purse.ore[3] = 0x05u;
        CHECK(yt2_dialogue_buy_convert("25", 2u, qty));
        CHECK(yt2_dialogue_buy_purchase(&purse, 2u, qty));
        CHECK(purse.ore[3] == 0x30u); /* 5 + 25 */
        CHECK(purse.gold[2] == 0u && purse.gold[3] == 0u); /* 250 - 250 */
        /* 1 more unaffordable at 0 gold; nuore path needs gold too. */
        CHECK(yt2_dialogue_buy_convert("1", 1u, qty));
        CHECK(!yt2_dialogue_buy_purchase(&purse, 1u, qty));
        CHECK(purse.nuore[3] == 0u);
    }

    /* Riddle dispatch (fn_0A6BC): flag-0x80 non-BUY records enter the
       answer editor; answers come from the BF98h table. */
    {
        yt2_party party3;

        plant_header(bytes, 4u, 188u, 2u, 400u, 0u, 0u, 0u, 0u);
        plant_record(bytes, 400u, 1u, "GIVE ANSWER ", 0x0082u, 1u, 0u);
        plant_record(bytes, 400u, 2u, "DONE", 0x0001u, 0u, 0u);
        memset(&party3, 0, sizeof(party3));
        CHECK(yt2_dialogue_open(bytes, size, &party3, 4u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.current == 1u);
        CHECK(dialogue.state == YT2_DIALOGUE_RIDDLE);
        CHECK(strcmp(yt2_dialogue_riddle_answer(1u), "PENTAGON") == 0);
        CHECK(strcmp(yt2_dialogue_riddle_answer(6u), "GAIN") == 0);
        CHECK(strcmp(yt2_dialogue_riddle_answer(3u), "WHITE POTION") == 0);
        CHECK(yt2_dialogue_riddle_answer(0u) == NULL);
        CHECK(yt2_dialogue_riddle_answer(7u) == NULL);
    }

    /* Temple arm (fn_0C05A): price record then purchase legs. */
    {
        yt2_party party4;

        plant_header(bytes, 5u, 190u, 4u, 500u, 0u, 0u, 0u, 0u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                          5u * YT2_WORLD_DIALOGUE_HEADER_SIZE + 0x18u,
                      2u);
        plant_record(bytes, 500u, 1u, "TEMPLE", 0x0800u, 0x8000u, 0x4000u);
        plant_record(bytes, 500u, 2u, "HEALTH", 0u, 0x8000u, 0x4000u);
        plant_record(bytes, 500u, 3u, "BUY HEAL", 0u, 0x0002u, 0x4000u);
        plant_record(bytes, 500u, 4u, "DONE", 0x0001u, 0x0001u, 0x4000u);
        memset(&party4, 0, sizeof(party4));
        party4.assigned[0] = 1u;
        party4.roster[0].status = 0x8000u;
        party4.roster[0].current.combat.hit_points = 10u;
        party4.roster[0].maximum.combat.hit_points = 20u;
        party4.roster[0].level = 3u;
        party4.gold[2] = 0x10u; /* 1000 BCD */
        CHECK(yt2_dialogue_open(bytes, size, &party4, 5u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        yt2_dialogue_finish_arm(bytes, size, &party4, &dialogue,
                                &party4.roster[0]);
        CHECK(dialogue.flags_a == 0xD000u);
        CHECK(yt2_dialogue_select(bytes, size, &party4, &dialogue, 2u, 1,
                                  &party4.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.price_visible);
        CHECK(dialogue.price_type == 0x8000u);
        CHECK(dialogue.cost_bcd[2] == 0x01u &&
              dialogue.cost_bcd[3] == 0x20u); /* 20*2*3 = 120 */
        CHECK(strcmp(dialogue.price_line,
                     "TO REPLENISH YOUR HEALTH POINTS.") == 0);
        CHECK(yt2_dialogue_select(bytes, size, &party4, &dialogue, 3u, 1,
                                  &party4.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.price_healed);
        CHECK(party4.roster[0].current.combat.hit_points == 20u);
        CHECK(party4.gold[2] == 0x08u && party4.gold[3] == 0x80u);
        CHECK(yt2_dialogue_select(bytes, size, &party4, &dialogue, 4u, 1,
                                  &party4.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_WAIT_CLOSE);
    }

    /* Transport price/purchase (fn_0C64F) and skill learn (fn_0BF67). */
    {
        yt2_party party5;

        CHECK(strcmp(yt2_dialogue_transport_name(0x8000u), "PEGASUS") == 0);
        CHECK(strcmp(yt2_dialogue_transport_name(0x1000u),
                     "MAGIC DRAGON") == 0);
        CHECK(yt2_dialogue_transport_name(0x0800u) == NULL);
        {
            uint8_t cost[4];

            CHECK(yt2_dialogue_transport_cost(0x4000u, cost));
            CHECK(cost[0] == 0u && cost[1] == 1u && cost[2] == 0x50u &&
                  cost[3] == 0u);
            CHECK(!yt2_dialogue_transport_cost(0x0800u, cost));
        }

        plant_header(bytes, 6u, 191u, 5u, 600u, 0u, 0u, 0u, 7u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                          6u * YT2_WORLD_DIALOGUE_HEADER_SIZE + 0x18u,
                      2u);
        plant_record(bytes, 600u, 1u, "BUY SKILL", 0x0800u, 0x0400u, 0x1000u);
        plant_record(bytes, 600u, 2u, "LEARN", 0u, 0x0200u, 0u);
        plant_record(bytes, 600u, 3u, "TAKE", 0u, 0x0002u, 0u);
        plant_record(bytes, 600u, 4u, "PEGASUS", 0u, 0x8000u, 0u);
        plant_record(bytes, 600u, 5u, "RIDE", 0u, 0x0002u, 0u);
        memset(&party5, 0, sizeof(party5));
        party5.assigned[0] = 1u;
        party5.roster[0].level = 2u;
        party5.gold[2] = 0x99u;
        party5.gold[3] = 0x99u; /* 9999 BCD */
        /* text_start of RIDE (record 5) carries the transport bits. */
        {
            yt2_dialogue_keyword ride;

            memset(&ride, 0, sizeof(ride));
            ride.text_start = 0x8000u;
            plant_keyword(bytes, 604u, &ride);
        }
        CHECK(yt2_dialogue_open(bytes, size, &party5, 6u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        /* any key: finish arm (type&400 eligibility: skill 7 unknown) */
        yt2_dialogue_finish_arm(bytes, size, &party5, &dialogue,
                                &party5.roster[0]);
        CHECK(dialogue.state == YT2_DIALOGUE_MENU);
        /* LEARN price record (type&0x200 of the skill arm): select it */
        CHECK(yt2_dialogue_select(bytes, size, &party5, &dialogue, 2u, 1,
                                  &party5.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.price_visible);
        CHECK(strcmp(dialogue.price_line,
                     "TO PURCHASE 2 BONUS POINTS.") == 0);
        /* cost = 1000*2*level2 = 4000 */
        CHECK(dialogue.cost_bcd[2] == 0x40u && dialogue.cost_bcd[3] == 0u);
        /* TAKE purchase: gold paid now; the skill bit lands at
           bonus-screen close (fn_17F4E after sub_0CD36). */
        CHECK(yt2_dialogue_select(bytes, size, &party5, &dialogue, 3u, 1,
                                  &party5.roster[0]) == YT2_STATUS_OK);
        CHECK(party5.roster[0].skill_flags[0] == 0u);
        /* loc_0C010: the pool is the header multiplier (2), not a
           charisma percentage (the train arm's leg). */
        CHECK(dialogue.bonus_points == 2u);
        CHECK(dialogue.bonus_skill_pending);
        yt2_dialogue_bonus_copy_back(&dialogue, &party5.roster[0]);
        CHECK(party5.roster[0].skill_flags[0] == 0x0200u); /* skill 7, B1 encoding */
        CHECK(party5.gold[2] == 0x59u && party5.gold[3] == 0x99u);
    }

    /* Train arm (fn_0C1E9): price record, level purchase growth. */
    {
        yt2_party party6;

        plant_header(bytes, 7u, 192u, 4u, 700u, 0u, 0u, 10u, 0u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                          7u * YT2_WORLD_DIALOGUE_HEADER_SIZE + 0x18u,
                      2u);
        plant_record(bytes, 700u, 1u, "TRAIN", 0x0800u, 0x4000u, 0x1000u);
        plant_record(bytes, 700u, 2u, "PRICE", 0u, 0x0800u, 0x1000u);
        plant_record(bytes, 700u, 3u, "BUY", 0u, 0x0002u, 0x1000u);
        plant_record(bytes, 700u, 4u, "DONE", 0x0001u, 0x0001u, 0x1000u);
        memset(&party6, 0, sizeof(party6));
        party6.assigned[0] = 1u;
        party6.roster[0].class_id = YT2_CLASS_FIGHTER;
        party6.roster[0].level = 2u;
        party6.roster[0].current.combat.hit_points = 5u;
        party6.roster[0].maximum.combat.hit_points = 20u;
        party6.roster[0].maximum.attributes.stamina = 40u;
        party6.roster[0].maximum.attributes.intelligence = 20u;
        party6.roster[0].maximum.attributes.charisma = 100u;
        party6.roster[0].maximum.skills.survival = 10u;
        party6.gold[2] = 0x99u;
        party6.gold[3] = 0x99u;
        CHECK(yt2_dialogue_open(bytes, size, &party6, 7u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        yt2_dialogue_finish_arm(bytes, size, &party6, &dialogue,
                                &party6.roster[0]);
        CHECK(dialogue.flags_a == 0x1000u);
        CHECK(yt2_dialogue_select(bytes, size, &party6, &dialogue, 2u, 1,
                                  &party6.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.price_visible);
        CHECK(strcmp(dialogue.price_line, "TO TRAIN TO LEVEL 3.") == 0);
        CHECK(dialogue.cost_bcd[2] == 0x04u && dialogue.cost_bcd[3] == 0u);
        CHECK(yt2_dialogue_select(bytes, size, &party6, &dialogue, 3u, 1,
                                  &party6.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_TRAIN_WAIT);
        CHECK(dialogue.train_receipt_visible);
        CHECK(party6.roster[0].level == 3u);
        CHECK(party6.roster[0].maximum.combat.hit_points == 32u);
        CHECK(party6.roster[0].current.combat.hit_points == 32u);
        CHECK(party6.roster[0].maximum.attributes.stamina == 42u);
        CHECK(party6.roster[0].maximum.skills.survival == 12u);
        CHECK(party6.gold[2] == 0x95u && party6.gold[3] == 0x99u);
        CHECK(dialogue.train_level == 3u);
        CHECK(dialogue.train_max_hp == 32u);
        CHECK(!dialogue.train_spells_visible);
        CHECK(dialogue.bonus_points == 13u); /* 13% of CHA 100, cap 15 */
    }

    /* Challenge arm (fn_0BCB3): price record, success and fail legs. */
    {
        yt2_party party7;

        plant_header(bytes, 8u, 193u, 5u, 800u, 0u, 136u, 70u, 1u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                          8u * YT2_WORLD_DIALOGUE_HEADER_SIZE + 0x18u,
                      3u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                          8u * YT2_WORLD_DIALOGUE_HEADER_SIZE + 0x1Eu,
                      0x10u); /* cost BCD 1000 */
        plant_record(bytes, 800u, 1u, "HELLO", 0x0800u, 0x0800u, 0x1000u);
        plant_record(bytes, 800u, 2u, "TRY CHALLENGE", 0u, 0x0400u, 0u);
        plant_record(bytes, 800u, 3u, "ACCEPT OFFER", 0u, 0x0002u, 0u);
        plant_record(bytes, 800u, 4u, "DECLINE OFFER", 0u, 0x0004u, 0u);
        plant_record(bytes, 800u, 5u, "FINISHED", 0x0001u, 0u, 0u);

        memset(&party7, 0, sizeof(party7));
        party7.assigned[0] = 1u;
        party7.roster[0].level = 5u;
        party7.roster[0].maximum.combat.projectile_accuracy = 80u;
        party7.gold[2] = 0x50u; /* 5000 BCD */
        CHECK(yt2_dialogue_open(bytes, size, &party7, 8u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        yt2_dialogue_finish_arm(bytes, size, &party7, &dialogue,
                                &party7.roster[0]);
        CHECK(dialogue.flags_a == 0x9000u);
        CHECK(yt2_dialogue_select(bytes, size, &party7, &dialogue, 2u, 1,
                                  &party7.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.challenge_price_visible);
        CHECK(strcmp(dialogue.price_line,
                     "CHALLENGE OF PROJECTILE ACCURACY") == 0);
        CHECK(yt2_dialogue_select(bytes, size, &party7, &dialogue, 3u, 1,
                                  &party7.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_CHALLENGE_WAIT);
        CHECK(dialogue.challenge_result == 1);
        CHECK(dialogue.challenge_sfx == 7u);
        CHECK(dialogue.challenge_reward == 3000u);
        CHECK(party7.roster[0].skill_flags[0] == 0x8000u); /* skill 1, B1 encoding */
        CHECK(party7.gold[2] == 0x70u && party7.gold[3] == 0u); /* 7000 */
        yt2_dialogue_challenge_dismiss(bytes, size, &party7, &dialogue,
                                       &party7.roster[0], 1);
        CHECK(dialogue.current == 1u);
        CHECK(dialogue.state == YT2_DIALOGUE_MENU);
        CHECK(dialogue.flags_a == 0x1000u);

        /* Fail leg: stat below threshold still pays the entry cost. */
        party7.roster[0].maximum.combat.projectile_accuracy = 60u;
        party7.roster[0].skill_flags[0] = 0u;
        party7.gold[2] = 0x50u;
        party7.gold[3] = 0u;
        CHECK(yt2_dialogue_open(bytes, size, &party7, 8u, &dialogue) ==
              YT2_STATUS_OK);
        yt2_dialogue_finish_arm(bytes, size, &party7, &dialogue,
                                &party7.roster[0]);
        CHECK(yt2_dialogue_select(bytes, size, &party7, &dialogue, 2u, 1,
                                  &party7.roster[0]) == YT2_STATUS_OK);
        CHECK(yt2_dialogue_select(bytes, size, &party7, &dialogue, 3u, 1,
                                  &party7.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.challenge_result == 2);
        CHECK(dialogue.challenge_sfx == 3u);
        CHECK(party7.roster[0].skill_flags[0] == 0u);
        CHECK(party7.gold[2] == 0x40u && party7.gold[3] == 0u); /* 4000 */
    }

    /* Saved opener (fn_0B383): fit reuse, dead clears + buzz code. */
    {
        yt2_party party8;

        memset(&party8, 0, sizeof(party8));
        CHECK(yt2_dialogue_opener_saved(&party8) == 0);
        party8.active[0] = 2u;
        party8.roster[1].status = 0u;
        CHECK(yt2_dialogue_opener_saved(&party8) == 2);
        party8.roster[1].status = 0x1C40u;
        CHECK(yt2_dialogue_opener_saved(&party8) == -1);
        CHECK(party8.active[0] == 0u);
        party8.active[0] = 99u;
        CHECK(yt2_dialogue_opener_saved(&party8) == 0);
        CHECK(yt2_dialogue_opener_saved(NULL) == 0);
    }

    /* Shop buy topic (fn_0AFBE object modal entry): BUY ARMOR-style
       record (flags 0x8020) arms through fn_0CB2A, then menus with
       the 0x8000 object flag for the combat-side stock modal. */
    {
        yt2_party party9;
        yt2_dialogue_keyword kw;

        plant_header(bytes, 9u, 194u, 3u, 900u, 0u, 0u, 0u, 0u);
        plant_record(bytes, 900u, 1u, "HELLO", 0u, 0u, 0u);
        plant_record(bytes, 900u, 2u, "BUY ARMOR", 0x8020u, 0x013Fu, 0u);
        plant_record(bytes, 900u, 3u, "DONE", 0x0001u, 0u, 0u);
        /* B1 sub_0B8DE: zero-require records never list; the opening
           record seeds flags_a 0x8000 and the topics require it. */
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                          900u * YT2_WORLD_DIALOGUE_KEYWORD_SIZE + 0x1Au,
                      0x8000u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                          901u * YT2_WORLD_DIALOGUE_KEYWORD_SIZE + 0x16u,
                      0x8000u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                          902u * YT2_WORLD_DIALOGUE_KEYWORD_SIZE + 0x16u,
                      0x8000u);
        memset(&party9, 0, sizeof(party9));
        party9.assigned[0] = 1u;
        CHECK(yt2_dialogue_open(bytes, size, &party9, 9u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_OPENING);
        yt2_dialogue_advance(&dialogue);
        CHECK(yt2_dialogue_select(bytes, size, &party9, &dialogue, 1u, 1,
                                  &party9.roster[0]) == YT2_STATUS_OK);
        /* flags 0x8020: no fn_0CB2A arm (0x0800 clear) — picker and
           object modal are combat-side post-select arms. */
        CHECK(dialogue.state == YT2_DIALOGUE_MENU);
        CHECK(yt2_dialogue_keyword_at(bytes, size, &dialogue,
                                      dialogue.current, &kw) ==
              YT2_STATUS_OK);
        CHECK((kw.flags & 0x8000u) != 0u); /* object-arm predicate */
        CHECK(kw.type == 0x013Fu);         /* shop stock record 319 */
    }

    /* F-key eligibility refresh + saved restore (loc_07EF3/loc_07F43)
       and the type&3000&1000 transport-info entry. */
    {
        yt2_party party10;

        plant_header(bytes, 10u, 195u, 3u, 1000u, 0u, 0u, 0u, 0u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_HEADER_OFFSET +
                          10u * YT2_WORLD_DIALOGUE_HEADER_SIZE + 0x18u,
                      2u);
        plant_record(bytes, 1000u, 1u, "HELLO", 0x0800u, 0x8000u, 0u);
        plant_record(bytes, 1000u, 2u, "HEALTH", 0u, 0x8000u, 0u);
        plant_record(bytes, 1000u, 3u, "DONE", 0x0001u, 0x0001u, 0u);
        /* Topics require a flags_a bit the eligibility arm seeds
           (0x8000 in the finishing flags 0xD000 below). */
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                          1001u * YT2_WORLD_DIALOGUE_KEYWORD_SIZE + 0x16u,
                      0x8000u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                          1002u * YT2_WORLD_DIALOGUE_KEYWORD_SIZE + 0x16u,
                      0x8000u);
        memset(&party10, 0, sizeof(party10));
        party10.assigned[0] = 1u;
        party10.assigned[1] = 2u;
        party10.roster[0].status = 0x8000u;
        party10.roster[0].current.combat.hit_points = 10u;
        party10.roster[0].maximum.combat.hit_points = 20u;
        party10.roster[0].level = 2u;
        CHECK(yt2_dialogue_open(bytes, size, &party10, 10u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.state == YT2_DIALOGUE_ARM_WAIT);
        yt2_dialogue_finish_arm(bytes, size, &party10, &dialogue,
                                &party10.roster[0]);
        CHECK(dialogue.flags_a == 0xD000u);
        CHECK(yt2_dialogue_select(bytes, size, &party10, &dialogue, 1u, 1,
                                  &party10.roster[0]) == YT2_STATUS_OK);
        CHECK(dialogue.current == 2u);
        /* Refresh for the healthy second member: train eligibility
           recomputes BA6 clean (hits==0 -> 0x0200), then restore
           returns the paint to the saved record without re-apply. */
        yt2_dialogue_refresh_eligibility(&dialogue, &party10.roster[1]);
        CHECK(dialogue.flags_a == 0x0200u);
        yt2_dialogue_restore_saved(bytes, size, &party10, &dialogue);
        CHECK(dialogue.current == 1u);
        CHECK(dialogue.state == YT2_DIALOGUE_MENU);
        CHECK(dialogue.flags_a == 0x0200u);
        /* Transport buy entry at open (type&3000&1000). */
        plant_header(bytes, 11u, 196u, 2u, 1100u, 0u, 0u, 0u, 0u);
        plant_record(bytes, 1100u, 1u, "BUY PEGASUS", 0x0800u, 0x1000u, 0u);
        plant_record(bytes, 1100u, 2u, "DONE", 0x0001u, 0u, 0u);
        yt2_write_u16(bytes + YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
                          1100u * YT2_WORLD_DIALOGUE_KEYWORD_SIZE + 0x12u,
                      0x8000u);
        CHECK(yt2_dialogue_open(bytes, size, &party10, 11u, &dialogue) ==
              YT2_STATUS_OK);
        CHECK(dialogue.transport_info_visible);
        CHECK(dialogue.member_page_pending);
        CHECK(dialogue.type_word == 0x1001u);

    }

    /* Speaker tiers (fn_0CBFD) + translator saved + bank faces. */
    {
        yt2_party party11;
        yt2_dialogue probe;
        unsigned int bank = 9u;
        unsigned int zeros = 9u;

        memset(&party11, 0, sizeof(party11));
        memset(&probe, 0, sizeof(probe));
        probe.translator_slot = 1u;
        probe.speaker = 2u;
        party11.roster[0].current.skills.linguistics = 60u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 1u && zeros == 0u);
        party11.roster[0].current.skills.linguistics = 65u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 1u && zeros == 1u);
        party11.roster[0].current.skills.linguistics = 72u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 1u && zeros == 2u);
        party11.roster[0].current.skills.linguistics = 77u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 1u && zeros == 4u);
        party11.roster[0].current.skills.linguistics = 80u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 0u && zeros == 5u);
        probe.speaker = 6u;
        party11.roster[0].current.skills.linguistics = 76u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 3u && zeros == 1u);
        probe.speaker = 4u;
        party11.roster[0].current.skills.linguistics = 106u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 0u && zeros == 5u);
        probe.speaker = 0u;
        yt2_dialogue_tier(&party11, &probe, &bank, &zeros);
        CHECK(bank == 0u && zeros == 5u);

        /* Saved translator (active[3]) fit/dead. */
        CHECK(yt2_dialogue_translator_saved(&party11) == 0);
        party11.active[3] = 1u;
        CHECK(yt2_dialogue_translator_saved(&party11) == 1);
        party11.roster[0].status = 0x1C40u;
        CHECK(yt2_dialogue_translator_saved(&party11) == -1);
        CHECK(party11.active[3] == 0u);

        /* Bank faces: 'A' row 0 differs (bank0 0x20, bank1 blank,
           bank3 0x70). */
        {
            yt2_surface surface;

            CHECK(yt2_surface_init(&surface, 320u, 200u) == YT2_STATUS_OK);
            yt2_surface_clear(&surface, 0xAAu);
            yt2_text_draw_bank(&surface, 0, 0, "A", 0x55u, 0u);
            CHECK(surface.pixels[2] == 0x55u);
            yt2_surface_clear(&surface, 0xAAu);
            yt2_text_draw_bank(&surface, 0, 0, "A", 0x55u, 1u);
            CHECK(surface.pixels[2] == 0xAAu);
            yt2_surface_clear(&surface, 0xAAu);
            yt2_text_draw_bank(&surface, 0, 0, "A", 0x55u, 3u);
            CHECK(surface.pixels[1] == 0x55u);
            free(surface.pixels);
        }
    }

    /* Bonus spend rules (fn_09484 loc_09598). */
    {
        yt2_party party12;
        yt2_dialogue dlg;

        memset(&party12, 0, sizeof(party12));
        memset(&dlg, 0, sizeof(dlg));
        party12.roster[0].current.attributes.strength = 50u;
        party12.roster[0].maximum.attributes.strength = 60u;
        party12.roster[0].current.skills.survival = 10u;
        party12.roster[0].maximum.skills.survival = 20u;
        dlg.bonus_points = 5u;
        CHECK(yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 4u, 1));
        CHECK(party12.roster[0].current.attributes.strength == 51u);
        CHECK(dlg.bonus_points == 4u);
        CHECK(yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 4u, -1));
        CHECK(party12.roster[0].current.attributes.strength == 50u);
        CHECK(dlg.bonus_points == 5u);
        /* Refund blocked at max. */
        party12.roster[0].current.attributes.strength = 60u;
        CHECK(!yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 4u, -1));
        /* Spend blocked at cap 999 and at empty pool. */
        party12.roster[0].current.skills.survival = 999u;
        CHECK(!yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 10u, 1));
        dlg.bonus_points = 0u;
        party12.roster[0].current.attributes.strength = 50u;
        CHECK(!yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 4u, 1));
        /* Out-of-range ids fail. */
        dlg.bonus_points = 3u;
        CHECK(!yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 3u, 1));
        CHECK(!yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 23u, 1));
        CHECK(!yt2_dialogue_bonus_spend(&dlg, &party12.roster[0], 0u, -1));
    }

    /* Cast spell list/record (sub_0E30F/sub_0E3ED/fn_0D25E fields). */
    {
        size_t big = 0x1B0000u;
        uint8_t *world2 = calloc(1, big);
        yt2_party party13;
        yt2_cast_spell record;
        yt2_cast_entry entries[8];
        unsigned int count;

        CHECK(world2 != NULL);
        memset(&party13, 0, sizeof(party13));
        party13.assigned[0] = 1u;
        party13.roster[0].spellbook[0] = 0xE000u; /* spells 1,2,3, B1 encoding */
        party13.roster[0].current.combat.magic_points = 10u;
        party13.nuore[2] = 0x05u; /* 500 BCD */
        /* spell 1: HEAL-like (mp3 nuore2 fx18 status10 amt82 flags 9000/8000) */
        {
            uint8_t *r = world2 + YT2_SPELLS_OFFSET;
            memcpy(r, "HEAL", 4u);
            yt2_write_u16(r + 0x18u, 3u);
            yt2_write_u16(r + 0x1Au, 2u);
            yt2_write_u16(r + 0x20u, 18u);
            yt2_write_u16(r + 0x22u, 10u);
            yt2_write_u16(r + 0x24u, 82u);
            yt2_write_u16(r + 0x46u, 0x9000u);
            yt2_write_u16(r + 0x48u, 0x8000u);
        }
        /* spell 2: mp too dear. spell 3: explore-dim flags2, formal-dim flags1. */
        {
            uint8_t *r = world2 + YT2_SPELLS_OFFSET + 80u;
            memcpy(r, "BIG", 3u);
            yt2_write_u16(r + 0x18u, 20u);
        }
        {
            uint8_t *r = world2 + YT2_SPELLS_OFFSET + 160u;
            memcpy(r, "ODD", 3u);
            yt2_write_u16(r + 0x18u, 1u);
            yt2_write_u16(r + 0x46u, 0x0400u);
            yt2_write_u16(r + 0x48u, 0x2000u);
        }
        CHECK(yt2_dialogue_spell_record(world2, big, 1u, &record) ==
              YT2_STATUS_OK);
        CHECK(strcmp(record.name, "HEAL") == 0);
        CHECK(record.mp_cost == 3u && record.nuore_cost == 2u &&
              record.ore_cost == 0u);
        CHECK(record.fx == 18u && record.status == 10u &&
              record.amount == 82u);
        CHECK(record.flags1 == 0x9000u && record.flags2 == 0x8000u);
        CHECK(yt2_dialogue_spell_record(world2, big, 0u, &record) ==
              YT2_STATUS_ERROR);
        CHECK(yt2_dialogue_spell_record(world2, big, 106u, &record) ==
              YT2_STATUS_ERROR);

        count = yt2_dialogue_spell_list(world2, big, &party13,
                                        &party13.roster[0], 0, entries, 8u);
        CHECK(count == 3u);
        CHECK(entries[0].id == 1u && entries[0].color == 0x0Fu);
        CHECK(entries[1].id == 2u && entries[1].color == 6u);
        CHECK(entries[2].id == 3u && entries[2].color == 6u);
        count = yt2_dialogue_spell_list(world2, big, &party13,
                                        &party13.roster[0], 1, entries, 8u);
        CHECK(count == 3u);
        CHECK(entries[0].color == 0x0Fu);
        CHECK(entries[2].color == 6u);
        /* Dead caster: everything dim. */
        party13.roster[0].status = 0x40u;
        count = yt2_dialogue_spell_list(world2, big, &party13,
                                        &party13.roster[0], 0, entries, 8u);
        CHECK(count == 3u && entries[0].color == 6u);
        /* Worn rings never enter the cast list: sub_0E30F builds it
           from spellbook bits only (fn_17F76 -> sub_17FD1, +0xCA),
           with no equipment scan. A worn Copper Ring (168) changes
           nothing even though its param row carries +4 = spell 76. */
        party13.roster[0].status = 0u;
        party13.roster[0].equipment[0].id = 168u;
        party13.roster[0].equipment[0].count = 1u;
        count = yt2_dialogue_spell_list(world2, big, &party13,
                                        &party13.roster[0], 0, entries, 8u);
        CHECK(count == 3u);
        CHECK(entries[0].id == 1u && entries[1].id == 2u &&
              entries[2].id == 3u);
        free(world2);
    }

    /* fn_1C738 solver helpers + ward/teleport tables (sub_1DAF0). */
    {
        yt2_cast_spell rec;
        yt2_party party14;
        int dx = 9;
        int dy = 9;
        unsigned int dist = 99u;

        memset(&rec, 0, sizeof(rec));
        /* fn_15D89 with an explicit roll. */
        CHECK(yt2_dialogue_spell_roll_damage(100u, 40u, 10u, 0u) == 6u);
        CHECK(yt2_dialogue_spell_roll_damage(100u, 40u, 10u, 61u) == 0u);
        CHECK(yt2_dialogue_spell_roll_damage(30u, 40u, 10u, 0u) == 0u);
        CHECK(yt2_dialogue_spell_roll_damage(100u, 40u, 0u, 0u) == 0u);
        CHECK(yt2_dialogue_spell_roll_damage(41u, 40u, 10u, 1u) == 1u);
        /* Status bits skip bits the monster is immune to (+0x96). */
        rec.flagsA0 = 0x8400u;
        CHECK(yt2_dialogue_spell_status_bits(&rec, 0x8000u) == 0x0400u);
        CHECK(yt2_dialogue_spell_status_bits(&rec, 0u) == 0x8400u);
        /* Immunity zero gates (low words + 0x10). */
        rec.flagsA0 = 0x0008u;
        CHECK(yt2_dialogue_spell_zeroed(&rec, 0x0008u));
        CHECK(!yt2_dialogue_spell_zeroed(&rec, 0u));
        rec.flagsA0 = 0x0010u;
        CHECK(yt2_dialogue_spell_zeroed(&rec, 0x0010u) == 1);
        /* Resistance halving gate (+0x98 vs flags3). */
        rec.flags3 = 0x2000u;
        CHECK(yt2_dialogue_spell_resisted(&rec, 0x2000u) == 1);
        CHECK(yt2_dialogue_spell_resisted(&rec, 0x4000u) == 0);
        /* Stat drain priority: hp, attack base, initiative, defense,
           attack multiplier. */
        rec.flagsA0 = 0x0020u;
        CHECK(yt2_dialogue_spell_drain_stat(&rec) == 5u);
        rec.flagsA0 = 0x0220u;
        CHECK(yt2_dialogue_spell_drain_stat(&rec) == 1u);
        rec.flagsA0 = 0u;
        CHECK(yt2_dialogue_spell_drain_stat(&rec) == 0u);
        /* Ward cast (loc_1C8C1): slot/duration/9469 bits. */
        memset(&party14, 0, sizeof(party14));
        memset(&rec, 0, sizeof(rec));
        rec.w80 = 3u;
        rec.w82 = 15u;
        CHECK(yt2_dialogue_ward_cast(&party14, &rec));
        CHECK(party14.ward_timers[2] == 15u);
        CHECK((party14.transfer_flags & 0x8040u) == 0x8040u);
        rec.w80 = 7u;
        CHECK(!yt2_dialogue_ward_cast(&party14, &rec));
        /* Teleport bays (loc_1C97E direction tables). */
        memset(&rec, 0, sizeof(rec));
        rec.w8c = 2u;
        yt2_dialogue_teleport_step(&rec, 0x8000u, &dx, &dy, &dist);
        CHECK(dx == 0 && dy == -1 && dist == 2u);
        yt2_dialogue_teleport_step(&rec, 0x1000u, &dx, &dy, &dist);
        CHECK(dx == 1 && dy == 0);
        memset(&rec, 0, sizeof(rec));
        rec.w8e = 3u;
        yt2_dialogue_teleport_step(&rec, 0x8000u, &dx, &dy, &dist);
        CHECK(dx == 0 && dy == 1 && dist == 3u);
        memset(&rec, 0, sizeof(rec));
        rec.w94 = 2u;
        yt2_dialogue_teleport_step(&rec, 0x8000u, &dx, &dy, &dist);
        CHECK(dist == 0u);
    }


    /* Cursor placement helpers (fn_15A56 validity, pack add). */
    {
        yt2_character member;
        uint8_t def[26];

        memset(&member, 0, sizeof(member));
        memset(def, 0, sizeof(def));
        CHECK(yt2_dialogue_cursor_valid(def));
        yt2_write_u16(def + 12, 1u);
        CHECK(!yt2_dialogue_cursor_valid(def));
        CHECK(!yt2_dialogue_cursor_valid(NULL));
        /* Quick-use eligibility (fn_1789B/fn_1DC1A). */
        memset(def, 0, sizeof(def));
        yt2_write_u16(def + 12, 0x0100u);
        CHECK(yt2_dialogue_quick_usable(def, NULL));
        yt2_write_u16(def + 12, 0xC000u);
        CHECK(!yt2_dialogue_quick_usable(def, NULL));
        {
            uint8_t row[12];

            memset(row, 0, sizeof(row));
            yt2_write_u16(row + 2, 0x0100u);
            CHECK(yt2_dialogue_quick_usable(def, row));
            yt2_write_u16(row + 2, 0x0040u);
            CHECK(!yt2_dialogue_quick_usable(def, row));
            yt2_write_u16(def + 12, 0x0800u);
            CHECK(yt2_dialogue_quick_usable(def, row));
            yt2_write_u16(row + 2, 0x0100u);
            CHECK(!yt2_dialogue_quick_usable(def, row));
        }
        yt2_write_u16(def + 12, 0u);
        CHECK(!yt2_dialogue_quick_usable(def, NULL));
        CHECK(!yt2_dialogue_quick_usable(NULL, NULL));
        /* Rings (def 0x0400, row word1 0x0400) fail the fn_1789B/
           fn_16925 usable gate in B1 and B2 alike, so fn_19B42's
           spell-item arm (row+2 & 0x600) is unreachable for them. */
        {
            uint8_t ring_row[12];

            memset(ring_row, 0, sizeof(ring_row));
            yt2_write_u16(ring_row + 2, 0x0400u);
            yt2_write_u16(ring_row + 4, 76u);
            yt2_write_u16(def + 12, 0x0400u);
            CHECK(!yt2_dialogue_quick_usable(def, ring_row));
        }
        CHECK(yt2_dialogue_pack_add(&member, 55u, 1u));
        CHECK(member.pack[0].id == 55u && member.pack[0].count == 1u);
        CHECK(yt2_dialogue_pack_add(&member, 55u, 2u));
        CHECK(member.pack[0].count == 3u);
        CHECK(yt2_dialogue_pack_add(&member, 9u, 0u));
        CHECK(member.pack[1].id == 9u && member.pack[1].count == 1u);
        for (unsigned int i = 2u; i < YT2_PACK_SLOTS; i++) {
            member.pack[i].id = (uint16_t)(100u + i);
            member.pack[i].count = 1u;
        }
        CHECK(!yt2_dialogue_pack_add(&member, 77u, 1u));
    }

    /* Keyring accumulation and match (fn_1C09C/fn_19CD2). */

    /* Missile shade table (sub_1AA4A): POISON ARROW's table
       19 59 C9 maps rows 1/5/12 to row 9. */
    {
        static const uint8_t src[6] = {0x19u, 0x59u, 0xC9u, 0u, 0u, 0u};
        static const uint8_t clear_src[6] = {0u, 0u, 0u, 0u, 0u, 0u};
        static const uint8_t hole_src[6] = {0x1Fu, 0u, 0u, 0u, 0u, 0u};
        uint16_t map[16];

        yt2_dialogue_shade_map(src, map);
        CHECK(map[0] == 0x0109u && map[1] == 0x0509u && map[2] == 0x0C09u);
        CHECK(yt2_dialogue_shade_pixel(0x19u, map) == 0x99u);
        CHECK(yt2_dialogue_shade_pixel(0x59u, map) == 0x99u);
        CHECK(yt2_dialogue_shade_pixel(0xC9u, map) == 0x99u);
        CHECK(yt2_dialogue_shade_pixel(0x29u, map) == 0x29u);
        CHECK(yt2_dialogue_shade_pixel(0x05u, map) == 0x05u);
        yt2_dialogue_shade_map(clear_src, map);
        CHECK(yt2_dialogue_shade_pixel(0x19u, map) == 0x19u);
        yt2_dialogue_shade_map(hole_src, map);
        CHECK(yt2_dialogue_shade_pixel(0x12u, map) == 0xFFu);
        CHECK(yt2_dialogue_shade_pixel(0x25u, map) == 0x25u);
    }

    /* Transport side-panel rows (fn_19299): nth set icon bit,
       uses + day/night scene gates. */
    {
        unsigned int index = 99u;

        CHECK(yt2_dialogue_transport_row(0xD000u, 2u, &index) == 0 &&
              index == 0u);
        CHECK(yt2_dialogue_transport_row(0xD000u, 3u, &index) == 1 &&
              index == 1u);
        CHECK(yt2_dialogue_transport_row(0xD000u, 4u, &index) == 3 &&
              index == 3u);
        CHECK(yt2_dialogue_transport_row(0xD000u, 5u, &index) == -1);
        CHECK(yt2_dialogue_transport_row(0xD000u, 1u, &index) == -1);
        CHECK(yt2_dialogue_transport_row(0xD000u, 6u, &index) == -1);
        /* Pegasus uses 1, fly bits 1+2 (any time). */
        CHECK(yt2_dialogue_transport_remaining(0u, 0u, 0x0100u) == 1);
        CHECK(yt2_dialogue_transport_remaining(0u, 0u, 0x0200u) == 1);
        CHECK(yt2_dialogue_transport_remaining(0u, 1u, 0x0200u) == -1);
        /* Flying rug day-only; dragon night-only. */
        CHECK(yt2_dialogue_transport_remaining(2u, 0u, 0x0200u) == 4);
        CHECK(yt2_dialogue_transport_remaining(2u, 0u, 0x0100u) == -1);
        CHECK(yt2_dialogue_transport_remaining(3u, 0u, 0x0100u) == 4);
        CHECK(yt2_dialogue_transport_remaining(3u, 0u, 0x0200u) == -1);
        CHECK(strcmp(yt2_dialogue_transport_at(3u), "MAGIC DRAGON") == 0);
        CHECK(yt2_dialogue_transport_at(4u) == NULL);
        /* Grid pic tables (DGROUP E5B3h/E1D7h spot values). */
        CHECK(yt2_dialogue_grid_terrain_pic(0u) == 22u);
        CHECK(yt2_dialogue_grid_terrain_pic(18u) == 39u);
        CHECK(yt2_dialogue_grid_terrain_pic(57u) == 16u);
        CHECK(yt2_dialogue_grid_terrain_pic(58u) == 0u);
        CHECK(yt2_dialogue_grid_object_pic(0u) == 0u);
        CHECK(yt2_dialogue_grid_object_pic(1u) == 49u);
        CHECK(yt2_dialogue_grid_object_pic(17u) == 81u);
        CHECK(yt2_dialogue_grid_object_pic(160u) == 0u);
        /* Map index + draw gates (sub_1922E/sub_1924B). */
        CHECK(yt2_dialogue_grid_map_index(0u, 0u) == 0u);
        CHECK(yt2_dialogue_grid_map_index(39u, 23u) == 0u);
        CHECK(yt2_dialogue_grid_map_index(40u, 0u) == 1u);
        CHECK(yt2_dialogue_grid_map_index(0u, 24u) == 20u);
        CHECK(yt2_dialogue_grid_map_index(799u, 143u) == 119u);
        /* Same map always draws; cross-map needs party mode 1 and
           cell map mode != 2 (sub_1973D). */
        CHECK(yt2_dialogue_grid_draws(10u, 10u, 0u, 39u, 23u, 0u));
        CHECK(!yt2_dialogue_grid_draws(10u, 10u, 0u, 40u, 10u, 2u));
        CHECK(!yt2_dialogue_grid_draws(10u, 10u, 2u, 40u, 10u, 1u));
        CHECK(!yt2_dialogue_grid_draws(10u, 10u, 1u, 40u, 10u, 2u));
        CHECK(yt2_dialogue_grid_draws(10u, 10u, 1u, 40u, 10u, 1u));
        CHECK(yt2_dialogue_grid_draws(10u, 10u, 1u, 40u, 10u, 0u));
        CHECK(yt2_dialogue_grid_terrain_pic(60u) == 0u);
        CHECK(yt2_dialogue_grid_terrain_pic(57u) == 16u);
    }

    /* Transfer/password/stair-card tables (D46Dh/E01Dh/C34Bh). */

    /* Item-use legs (fn_19B42 branches): potions, scrolls, prices. */

    /* Camp rest core (fn_0E7B2): clock rollover, food search and
       the percent heal. */
    {
        yt2_party party15;

        memset(&party15, 0, sizeof(party15));
        party15.scene = 0x500u;
        party15.day = 30u;
        party15.month = 12u;
        party15.year = 5u;
        yt2_dialogue_camp_advance(&party15, 0x1E0u);
        /* Camp wrap (loc_0E8AE): month 13 increments the year but is
           not reset to 1 (unlike the step clock fn_10073). */
        CHECK(party15.scene == 0x0140u && party15.day == 1u &&
              party15.month == 13u && party15.year == 6u);
        party15.scene = 100u;
        party15.day = 7u;
        yt2_dialogue_camp_advance(&party15, 0x1E0u);
        CHECK(party15.scene == 580u && party15.day == 7u);

        /* fn_19593 on the wrap: assigned transport counters zero,
           stopping at the first empty assigned slot. */
        party15.assigned[0] = 1u;
        party15.assigned[1] = 0u;
        party15.assigned[2] = 3u;
        party15.roster[0].transport[0] = 3u;
        party15.roster[0].transport[3] = 2u;
        party15.roster[2].transport[1] = 5u;
        party15.scene = 0x500u;
        yt2_dialogue_camp_advance(&party15, 0x1E0u);
        CHECK(party15.roster[0].transport[0] == 0u &&
              party15.roster[0].transport[3] == 0u);
        CHECK(party15.roster[2].transport[1] == 5u);

        party15.assigned[2] = 0u;
        party15.assigned[0] = 1u;
        party15.assigned[1] = 2u;
        party15.roster[0].current.combat.hit_points = 10u;
        party15.roster[0].maximum.combat.hit_points = 100u;
        party15.roster[0].current.combat.magic_points = 0u;
        party15.roster[0].maximum.combat.magic_points = 50u;
        party15.roster[0].current.attributes.strength = 5u;
        party15.roster[0].maximum.attributes.strength = 20u;
        party15.roster[0].status = 0x8000u;
        party15.roster[1].current.combat.hit_points = 10u;
        party15.roster[1].maximum.combat.hit_points = 100u;
        party15.roster[1].pack[0].id = 60u;
        party15.roster[1].pack[0].count = 1u;
        party15.pool[0].id = 54u;
        party15.pool[0].count = 2u;
        CHECK(yt2_dialogue_camp_rest(&party15) == 2u);
        CHECK(party15.pool[0].id == 0u); /* pool eaten first */
        CHECK(party15.roster[1].pack[0].id == 60u);
        /* Sick arm (status 0x8000): the heal copy skips HP/MP, so the
           preserved current values stand (no percent heal, no drain
           bits set here); other stats still restore from maximum. */
        CHECK(party15.roster[0].current.combat.hit_points == 10u);
        CHECK(party15.roster[0].current.combat.magic_points == 0u);
        CHECK(party15.roster[0].current.attributes.strength == 20u);
        CHECK((party15.roster[0].status & 0x8000u) == 0u);
        CHECK(party15.roster[1].current.combat.hit_points == 100u);

        /* Out-of-range ids are not food: no heal percent. */
        party15.roster[1].pack[0].id = 0u;
        party15.roster[1].pack[0].count = 0u;
        party15.pool[0].id = 53u;
        party15.pool[0].count = 1u;
        party15.roster[0].current.combat.hit_points = 10u;
        party15.roster[0].current.attributes.strength = 5u;
        CHECK(yt2_dialogue_camp_rest(&party15) == 0u);
        CHECK(party15.roster[0].current.combat.hit_points == 10u);
        CHECK(party15.roster[0].current.attributes.strength == 20u);
    }

    /* Transfer/password/stair-card tables (D46Dh/E01Dh/C34Bh). */
    {
        yt2_transfer transfer;
        unsigned int bank_word = 0u;
        unsigned int dialog = 0u;
        int message_only = 0;
        const char *answer = NULL;
        const char *const *lines = NULL;
        unsigned int card_lines = 0u;

        CHECK(yt2_dialogue_transfer(2u, &transfer) == YT2_STATUS_OK);
        CHECK(transfer.x == 678u && transfer.y == 30u);
        CHECK(transfer.facing == 0x8000u);
        CHECK(transfer.flags == 0xA000u);
        CHECK(yt2_dialogue_transfer(0u, &transfer) == YT2_STATUS_ERROR);
        CHECK(yt2_dialogue_transfer(188u, &transfer) == YT2_STATUS_ERROR);
        CHECK(yt2_dialogue_transfer_password(2u, &bank_word,
                                             &(uint16_t){0}, &dialog,
                                             &message_only, &answer));
        CHECK(bank_word == 7u && dialog == 36u && !message_only);
        CHECK(strcmp(answer, "ALEXANDER   ") == 0);
        CHECK(yt2_dialogue_transfer_password(170u, &bank_word,
                                             &(uint16_t){0}, &dialog,
                                             &message_only, &answer));
        CHECK(message_only);
        CHECK(!yt2_dialogue_transfer_password(999u, &bank_word,
                                              &(uint16_t){0}, &dialog,
                                              &message_only, &answer));
        CHECK(yt2_dialogue_stair_card(0u, &lines, &card_lines));
        CHECK(card_lines == 16u);
        CHECK(strstr(lines[0], "D E S I G N E R S") != NULL);
        CHECK(yt2_dialogue_stair_card(3u, &lines, &card_lines));
        CHECK(card_lines == 17u);
        CHECK(!yt2_dialogue_stair_card(7u, &lines, &card_lines));
    }

    /* Item-use legs (fn_19B42 branches): potions, scrolls, prices. */
    {
        yt2_character member;
        yt2_dialogue dlg;
        uint8_t def[26];
        uint8_t row[16];

        memset(&member, 0, sizeof(member));
        memset(&dlg, 0, sizeof(dlg));
        member.current.combat.hit_points = 10u;
        member.maximum.combat.hit_points = 20u;
        member.current.combat.magic_points = 2u;
        member.maximum.combat.magic_points = 20u;
        CHECK(yt2_dialogue_potion_apply(&member, 0x12u));
        CHECK(member.current.combat.hit_points == 15u);
        member.current.combat.hit_points = 20u;
        CHECK(!yt2_dialogue_potion_apply(&member, 0x14u));
        CHECK(yt2_dialogue_potion_apply(&member, 0x1Du));
        CHECK(member.current.combat.magic_points == 12u);
        member.status = 0x8000u;
        CHECK(yt2_dialogue_potion_apply(&member, 0x18u));
        CHECK((member.status & 0xE000u) == 0u);
        CHECK(!yt2_dialogue_potion_apply(&member, 0x18u));

        memset(def, 0, sizeof(def));
        yt2_write_u16(def + 4, 50u);
        CHECK(yt2_dialogue_scroll_apply(&member, def));
        CHECK(member.current.combat.hit_points == 20u);
        yt2_write_u16(def + 2, 0x8000u);
        member.class_id = YT2_CLASS_FIGHTER;
        CHECK(yt2_dialogue_scroll_apply(&member, def));
        CHECK((member.status & 0x8000u) != 0u);

        /* Sell price: def BCD 1000 at +4, barter discount tiers. */
        memset(def, 0, sizeof(def));
        def[6] = 0x10u; /* BCD 1000 big-endian pairs at +4..+7 */
        member.current.skills.bartering = 0u;
        CHECK(yt2_dialogue_sell_price(&member, def) == 450u);
        member.current.skills.bartering = 200u;
        CHECK(yt2_dialogue_sell_price(&member, def) == 980u);
        /* Buy price (fn_0CD82 0B2Ah): marked up, not discounted. */
        member.current.skills.bartering = 0u;
        CHECK(yt2_dialogue_buy_price(&member, def) == 1550u);
        member.current.skills.bartering = 200u;
        CHECK(yt2_dialogue_buy_price(&member, def) == 1020u);

        /* Enhance/repair eligibility shapes (row gate/value words). */
        memset(def, 0, sizeof(def));
        memset(row, 0, sizeof(row));
        dlg.grant_offset = 90u;
        dlg.grant_amount = 110u;
        yt2_write_u16(def + 12, 0x0A00u);
        yt2_write_u16(row + 2, 0x0100u);
        yt2_write_u16(row + 6, 100u);
        CHECK(yt2_dialogue_enhance_eligible(&dlg, def, row));
        yt2_write_u16(row + 6, 150u);
        CHECK(!yt2_dialogue_enhance_eligible(&dlg, def, row));
        yt2_write_u16(def + 12, 0xC000u);
        yt2_write_u16(row + 2, 0x0100u);
        CHECK(yt2_dialogue_repair_eligible(def, row));
        yt2_write_u16(def + 12, 0x0800u);
        yt2_write_u16(row + 2, 0x0040u);
        CHECK(yt2_dialogue_repair_eligible(def, row));
        memset(def, 0, sizeof(def));
        CHECK(!yt2_dialogue_repair_eligible(def, row));
    }

    /* Bad NPC ids fail cleanly. */
    CHECK(yt2_dialogue_open(bytes, size, &party, 4000u, &dialogue) ==
          YT2_STATUS_ERROR);

    free(bytes);
    return 0;
}
