#include "yt2/party.h"

#include <string.h>

#include "yt2/endian.h"
#include "yt2/item_detail.h"
#include "yt2/savefile.h"

/* Party block offsets (docs/structures.md). */
#define PARTY_HEADER_GAME_SPEED 0x88u
#define PARTY_HEADER_FACING 0x96u
#define PARTY_HEADER_X 0x98u
#define PARTY_HEADER_Y 0x9Au
#define PARTY_HEADER_DAY 0x9Cu
#define PARTY_HEADER_MONTH 0x9Eu
#define PARTY_HEADER_YEAR 0xA0u
#define PARTY_HEADER_SCENE 0xA2u
#define PARTY_HEADER_ACTIVE 0xA4u
#define PARTY_HEADER_POOL 0x11Au
#define PARTY_HEADER_QUEST_FLAGS 0xD2u
#define PARTY_HEADER_TRANSFER_FLAGS 0x1Au
#define PARTY_HEADER_ASSIGNED 0x1ECu
#define PARTY_HEADER_EXPLORE_FLAGS 0x20u
#define PARTY_HEADER_MUSIC_ID 0x52u
#define PARTY_HEADER_SOUND_STATE 0x86u
#define PARTY_HEADER_MEAN_MAPPING 0x46u
#define PARTY_HEADER_MEAN_NAVIGATION 0x48u
#define PARTY_HEADER_MEAN_SURVIVAL 0x4Au
#define PARTY_SLOT_BASE 0x1F4u
#define PARTY_SLOT_SIZE 0x1F4u

/* Character slot offsets. */
#define CHARACTER_CLASS 0x0Eu
#define CHARACTER_SEX 0x10u
#define CHARACTER_PORTRAIT_PIC 0x12u
#define CHARACTER_PORTRAIT_INDEX 0x14u
#define CHARACTER_LEVEL 0x16u
#define CHARACTER_EXPERIENCE 0x18u
#define CHARACTER_STATUS 0x1Cu
#define CHARACTER_READY 0x1Eu
#define CHARACTER_BUFFS 0x20u
#define CHARACTER_ICON_SEL 0xB4u
#define CHARACTER_TRANSPORT 0xB6u
#define CHARACTER_OVERLAY 0x15Eu
#define CHARACTER_SPELLBOOK 0xCAu
#define CHARACTER_CURRENT 0x3Cu
#define CHARACTER_MAXIMUM 0x7Cu
#define CHARACTER_BASE_OFFS_0 0x32u
#define CHARACTER_BASE_OFFS_1 0x36u
#define CHARACTER_BASE_OFFS_2 0x34u
#define CHARACTER_BASE_OFFS_3 0x38u
#define CHARACTER_BASE_OFFS_4 0x3Au
#define CHARACTER_MAX_BASE_OFFS_0 0x72u
#define CHARACTER_MAX_BASE_OFFS_1 0x76u
#define CHARACTER_MAX_BASE_OFFS_2 0x74u
#define CHARACTER_MAX_BASE_OFFS_3 0x78u
#define CHARACTER_MAX_BASE_OFFS_4 0x7Au
#define CHARACTER_CARRIED_WEIGHT 0x118u
#define CHARACTER_PACK 0x11Au
#define CHARACTER_EQUIPMENT 0x13Au
#define CHARACTER_EFFECTS 0x152u
#define CHARACTER_FLAGS 0x15Cu
#define CHARACTER_STAGE_0 0x17Cu
#define CHARACTER_STAGE_1 0x1A2u
#define CHARACTER_STAGE_2 0x1C8u
#define CHARACTER_WEAR 0xBEu
#define CHARACTER_SKILL_FLAGS 0x10Cu
#define CHARACTER_LAST_SPELL 0xC8u

/* Stat block offsets. */
#define STAT_STRENGTH 0x00u
#define STAT_DEXTERITY 0x02u
#define STAT_STAMINA 0x04u
#define STAT_INTELLIGENCE 0x06u
#define STAT_WISDOM 0x08u
#define STAT_CHARISMA 0x0Au
#define STAT_PROJECTILE_ACCURACY 0x0Cu
#define STAT_PROJECTILE_DAMAGE 0x0Eu
#define STAT_BATTLE_ACCURACY 0x10u
#define STAT_BATTLE_DAMAGE 0x12u
#define STAT_ABSORPTION 0x14u
#define STAT_HIT_POINTS 0x16u
#define STAT_MAGIC_POINTS 0x18u
#define STAT_CARRY_CAPACITY 0x1Au
#define STAT_SURVIVAL 0x1Cu
#define STAT_PROJECTILE 0x1Eu
#define STAT_SLASHING 0x20u
#define STAT_BASHING 0x22u
#define STAT_POLEARM 0x24u
#define STAT_CASTING 0x26u
#define STAT_MAPPING 0x28u
#define STAT_NAVIGATION 0x2Au
#define STAT_BARTERING 0x2Cu
#define STAT_REPAIR 0x2Eu
#define STAT_THIEVERY 0x30u
#define STAT_LINGUISTICS 0x32u
#define STAT_CHEMISTRY 0x34u

static const char *const class_names[] = {
    "none",
    "fighter",
    "merchant",
    "rogue",
    "monk",
    "alchemist",
    "paladin",
    "mage",
    "druid",
    "marksman"
};

const char *yt2_class_name(yt2_class class_id)
{
    unsigned int value = (unsigned int)class_id;

    if (value >= sizeof(class_names) / sizeof(class_names[0])) {
        return "?";
    }
    return class_names[value];
}

const char *yt2_sex_name(yt2_sex sex)
{
    switch (sex) {
    case YT2_SEX_MALE:
        return "male";
    case YT2_SEX_FEMALE:
        return "female";
    case YT2_SEX_NONE:
        return "none";
    }
    return "?";
}

static void parse_stats(const uint8_t *bytes, yt2_stats *stats)
{
    stats->attributes.strength = yt2_read_u16(bytes + STAT_STRENGTH);
    stats->attributes.dexterity = yt2_read_u16(bytes + STAT_DEXTERITY);
    stats->attributes.stamina = yt2_read_u16(bytes + STAT_STAMINA);
    stats->attributes.intelligence = yt2_read_u16(bytes + STAT_INTELLIGENCE);
    stats->attributes.wisdom = yt2_read_u16(bytes + STAT_WISDOM);
    stats->attributes.charisma = yt2_read_u16(bytes + STAT_CHARISMA);

    stats->combat.projectile_accuracy =
        yt2_read_u16(bytes + STAT_PROJECTILE_ACCURACY);
    stats->combat.projectile_damage =
        yt2_read_u16(bytes + STAT_PROJECTILE_DAMAGE);
    stats->combat.battle_accuracy = yt2_read_u16(bytes + STAT_BATTLE_ACCURACY);
    stats->combat.battle_damage = yt2_read_u16(bytes + STAT_BATTLE_DAMAGE);
    stats->combat.absorption = yt2_read_u16(bytes + STAT_ABSORPTION);
    stats->combat.hit_points = yt2_read_u16(bytes + STAT_HIT_POINTS);
    stats->combat.magic_points = yt2_read_u16(bytes + STAT_MAGIC_POINTS);
    stats->combat.carry_capacity = yt2_read_u16(bytes + STAT_CARRY_CAPACITY);

    stats->skills.survival = yt2_read_u16(bytes + STAT_SURVIVAL);
    stats->skills.projectile = yt2_read_u16(bytes + STAT_PROJECTILE);
    stats->skills.slashing = yt2_read_u16(bytes + STAT_SLASHING);
    stats->skills.bashing = yt2_read_u16(bytes + STAT_BASHING);
    stats->skills.polearm = yt2_read_u16(bytes + STAT_POLEARM);
    stats->skills.casting = yt2_read_u16(bytes + STAT_CASTING);
    stats->skills.mapping = yt2_read_u16(bytes + STAT_MAPPING);
    stats->skills.navigation = yt2_read_u16(bytes + STAT_NAVIGATION);
    stats->skills.bartering = yt2_read_u16(bytes + STAT_BARTERING);
    stats->skills.repair = yt2_read_u16(bytes + STAT_REPAIR);
    stats->skills.thievery = yt2_read_u16(bytes + STAT_THIEVERY);
    stats->skills.linguistics = yt2_read_u16(bytes + STAT_LINGUISTICS);
    stats->skills.chemistry = yt2_read_u16(bytes + STAT_CHEMISTRY);
}

static void parse_character(const uint8_t *slot, yt2_character *character);

void yt2_party_parse_character(const uint8_t *slot, yt2_character *character)
{
    if (slot == NULL || character == NULL) {
        return;
    }
    parse_character(slot, character);
}

static void parse_character(const uint8_t *slot, yt2_character *character)
{
    memcpy(character->name, slot, YT2_CHARACTER_NAME_LENGTH);
    character->name[YT2_CHARACTER_NAME_LENGTH] = '\0';
    character->class_id = (yt2_class)yt2_read_u16(slot + CHARACTER_CLASS);
    character->sex = (yt2_sex)yt2_read_u16(slot + CHARACTER_SEX);
    character->portrait_pic = yt2_read_u16(slot + CHARACTER_PORTRAIT_PIC);
    character->portrait_index = yt2_read_u16(slot + CHARACTER_PORTRAIT_INDEX);
    character->level = yt2_read_u16(slot + CHARACTER_LEVEL);
    character->experience = yt2_read_u32(slot + CHARACTER_EXPERIENCE);
    character->status = yt2_read_u16(slot + CHARACTER_STATUS);
    character->ready = yt2_read_u16(slot + CHARACTER_READY);
    character->last_spell = yt2_read_u16(slot + CHARACTER_LAST_SPELL);
    for (unsigned int buff = 0; buff < YT2_BUFF_SLOTS; buff++) {
        character->buffs[buff] =
            yt2_read_u16(slot + CHARACTER_BUFFS + buff * 2u);
    }
    for (unsigned int leg = 0; leg < YT2_SPELLBOOK_WORDS; leg++) {
        character->spellbook[leg] =
            yt2_read_u16(slot + CHARACTER_SPELLBOOK + leg * 2u);
    }
    parse_stats(slot + CHARACTER_CURRENT, &character->current);
    parse_stats(slot + CHARACTER_MAXIMUM, &character->maximum);
    {
        static const unsigned int offs[5] = {
            CHARACTER_BASE_OFFS_0, CHARACTER_BASE_OFFS_1,
            CHARACTER_BASE_OFFS_2, CHARACTER_BASE_OFFS_3,
            CHARACTER_BASE_OFFS_4,
        };
        static const unsigned int max_offs[5] = {
            CHARACTER_MAX_BASE_OFFS_0, CHARACTER_MAX_BASE_OFFS_1,
            CHARACTER_MAX_BASE_OFFS_2, CHARACTER_MAX_BASE_OFFS_3,
            CHARACTER_MAX_BASE_OFFS_4,
        };

        for (unsigned int i = 0u; i < 5u; i++) {
            character->base[i] = yt2_read_u16(slot + offs[i]);
            character->max_base[i] = yt2_read_u16(slot + max_offs[i]);
        }
    }
    character->icon_sel = yt2_read_u16(slot + CHARACTER_ICON_SEL);
    for (unsigned int ride = 0; ride < YT2_TRANSPORT_SLOTS; ride++) {
        character->transport[ride] =
            yt2_read_u16(slot + CHARACTER_TRANSPORT + ride * 2u);
    }
    character->carried_weight = yt2_read_u16(slot + CHARACTER_CARRIED_WEIGHT);

    for (unsigned int index = 0; index < YT2_PACK_SLOTS; index++) {
        const uint8_t *item = slot + CHARACTER_PACK + index * 4u;

        character->pack[index].id = yt2_read_u16(item);
        character->pack[index].count = yt2_read_u16(item + 2u);
    }
    for (unsigned int index = 0; index < YT2_EQUIPMENT_SLOTS; index++) {
        const uint8_t *item = slot + CHARACTER_EQUIPMENT + index * 4u;

        character->equipment[index].id = yt2_read_u16(item);
        character->equipment[index].count = yt2_read_u16(item + 2u);
    }
    for (unsigned int index = 0; index < YT2_EFFECT_SLOTS; index++) {
        character->effects[index] =
            yt2_read_u16(slot + CHARACTER_EFFECTS + index * 2u);
    }
    character->flags = yt2_read_u16(slot + CHARACTER_FLAGS);
    {
        static const unsigned int offs[YT2_CONTAINER_SLOTS] = {
            CHARACTER_STAGE_0, CHARACTER_STAGE_1, CHARACTER_STAGE_2,
        };

        for (unsigned int s = 0u; s < YT2_CONTAINER_SLOTS; s++) {
            const uint8_t *stage = slot + offs[s];

            character->stage[s].id = yt2_read_u16(stage);
            character->stage[s].count = yt2_read_u16(stage + 2u);
            character->stage[s].weight = yt2_read_u16(stage + 4u);
            for (unsigned int c = 0u; c < YT2_CONTAINER_CELLS; c++) {
                character->stage[s].cells[c].id =
                    yt2_read_u16(stage + 6u + c * 4u);
                character->stage[s].cells[c].count =
                    yt2_read_u16(stage + 8u + c * 4u);
            }
        }
    }
    character->overlay = yt2_read_u16(slot + CHARACTER_OVERLAY);
    for (unsigned int i = 0u; i < 6u; i++) {
        character->skill_flags[i] =
            yt2_read_u16(slot + CHARACTER_SKILL_FLAGS + i * 2u);
    }
    for (unsigned int wear = 0; wear < 3u; wear++) {
        character->wear[wear] =
            yt2_read_u16(slot + CHARACTER_WEAR + wear * 2u);
    }
    for (unsigned int m = 0u; m < 7u; m++) {
        character->mark[m] = yt2_read_u16(slot + 0xF0u + m * 2u);
    }
}

int yt2_party_parse(const uint8_t *block, size_t size, yt2_party *party)
{
    /* No signature check, like vanilla's loader: a typed save name
       overwrites the header bytes via strcpy, and the game loads such
       saves blindly. */
    if (block == NULL || party == NULL || size < YT2_PARTY_BLOCK_SIZE) {
        return YT2_STATUS_ERROR;
    }

    memset(party, 0, sizeof(*party));
    party->game_speed = yt2_read_u16(block + PARTY_HEADER_GAME_SPEED);
    party->facing = yt2_read_u16(block + PARTY_HEADER_FACING);
    party->x = yt2_read_u16(block + PARTY_HEADER_X);
    party->y = yt2_read_u16(block + PARTY_HEADER_Y);
    party->day = yt2_read_u16(block + PARTY_HEADER_DAY);
    party->month = yt2_read_u16(block + PARTY_HEADER_MONTH);
    party->year = yt2_read_u16(block + PARTY_HEADER_YEAR);
    party->scene = yt2_read_u16(block + PARTY_HEADER_SCENE);
    party->explore_flags = yt2_read_u16(block + PARTY_HEADER_EXPLORE_FLAGS);
    party->transfer_flags = yt2_read_u16(block + PARTY_HEADER_TRANSFER_FLAGS);
    {
        static const unsigned int equip_offsets[3] = {0x26u, 0x2Au, 0x2Cu};
        static const unsigned int reserved_offsets[3] = {0x24u, 0x28u, 0x2Eu};

        for (unsigned int i = 0u; i < 3u; i++) {
            party->equip_counts[i] =
                yt2_read_u16(block + equip_offsets[i]);
            party->timer_reserved[i] =
                yt2_read_u16(block + reserved_offsets[i]);
        }
    }
    party->keyring_bits = yt2_read_u16(block + 0x22u);
    memcpy(party->gold, block + 0xB4u, 4u);
    memcpy(party->ore, block + 0xB8u, 4u);
    memcpy(party->nuore, block + 0xBCu, 4u);
    party->hdr50 = yt2_read_u16(block + 0x50u);
    party->hdr54 = yt2_read_u16(block + 0x54u);
    for (unsigned int i = 0u; i < 6u; i++) {
        party->ward_timers[i] = yt2_read_u16(block + 0x34u + i * 2u);
    }
    party->idle_counter = (int16_t)yt2_read_u16(block + 0x5Eu);
    party->idle_alt = (int16_t)yt2_read_u16(block + 0x60u);
    party->music_id = yt2_read_u16(block + PARTY_HEADER_MUSIC_ID);
    party->sound_state = yt2_read_u16(block + PARTY_HEADER_SOUND_STATE);
    party->mean_mapping = yt2_read_u16(block + PARTY_HEADER_MEAN_MAPPING);
    party->mean_navigation =
        yt2_read_u16(block + PARTY_HEADER_MEAN_NAVIGATION);
    party->mean_survival = yt2_read_u16(block + PARTY_HEADER_MEAN_SURVIVAL);
    for (unsigned int index = 0; index < YT2_PARTY_ACTIVE_MAX; index++) {
        party->active[index] =
            yt2_read_u16(block + PARTY_HEADER_ACTIVE + index * 2u);
    }
    for (unsigned int index = 0; index < YT2_QUEST_FLAG_WORDS; index++) {
        party->quest_flags[index] =
            yt2_read_u16(block + PARTY_HEADER_QUEST_FLAGS + index * 2u);
    }
    for (unsigned int index = 0; index < YT2_POOL_SLOTS; index++) {
        const uint8_t *item = block + PARTY_HEADER_POOL + index * 4u;

        party->pool[index].id = yt2_read_u16(item);
        party->pool[index].count = yt2_read_u16(item + 2u);
    }
    for (unsigned int index = 0; index < YT2_PARTY_ASSIGNED_MAX; index++) {
        party->assigned[index] =
            yt2_read_u16(block + PARTY_HEADER_ASSIGNED + index * 2u);
    }

    for (unsigned int index = 0; index < YT2_ROSTER_SLOTS; index++) {
        const uint8_t *slot = block + PARTY_SLOT_BASE + index * PARTY_SLOT_SIZE;

        parse_character(slot, &party->roster[index]);
        if (party->roster[index].name[0] != '\0') {
            party->roster_count++;
        }
    }
    return YT2_STATUS_OK;
}

static void write_name(uint8_t *slot, const char *name)
{
    size_t length = 0;

    while (length < YT2_CHARACTER_NAME_LENGTH && name[length] != '\0') {
        length++;
    }
    memset(slot, 0, YT2_CHARACTER_NAME_LENGTH);
    memcpy(slot, name, length);
}

static void write_stats(uint8_t *bytes, const yt2_stats *stats)
{
    yt2_write_u16(bytes + STAT_STRENGTH, stats->attributes.strength);
    yt2_write_u16(bytes + STAT_DEXTERITY, stats->attributes.dexterity);
    yt2_write_u16(bytes + STAT_STAMINA, stats->attributes.stamina);
    yt2_write_u16(bytes + STAT_INTELLIGENCE, stats->attributes.intelligence);
    yt2_write_u16(bytes + STAT_WISDOM, stats->attributes.wisdom);
    yt2_write_u16(bytes + STAT_CHARISMA, stats->attributes.charisma);

    yt2_write_u16(bytes + STAT_PROJECTILE_ACCURACY,
                  stats->combat.projectile_accuracy);
    yt2_write_u16(bytes + STAT_PROJECTILE_DAMAGE,
                  stats->combat.projectile_damage);
    yt2_write_u16(bytes + STAT_BATTLE_ACCURACY, stats->combat.battle_accuracy);
    yt2_write_u16(bytes + STAT_BATTLE_DAMAGE, stats->combat.battle_damage);
    yt2_write_u16(bytes + STAT_ABSORPTION, stats->combat.absorption);
    yt2_write_u16(bytes + STAT_HIT_POINTS, stats->combat.hit_points);
    yt2_write_u16(bytes + STAT_MAGIC_POINTS, stats->combat.magic_points);
    yt2_write_u16(bytes + STAT_CARRY_CAPACITY, stats->combat.carry_capacity);

    yt2_write_u16(bytes + STAT_SURVIVAL, stats->skills.survival);
    yt2_write_u16(bytes + STAT_PROJECTILE, stats->skills.projectile);
    yt2_write_u16(bytes + STAT_SLASHING, stats->skills.slashing);
    yt2_write_u16(bytes + STAT_BASHING, stats->skills.bashing);
    yt2_write_u16(bytes + STAT_POLEARM, stats->skills.polearm);
    yt2_write_u16(bytes + STAT_CASTING, stats->skills.casting);
    yt2_write_u16(bytes + STAT_MAPPING, stats->skills.mapping);
    yt2_write_u16(bytes + STAT_NAVIGATION, stats->skills.navigation);
    yt2_write_u16(bytes + STAT_BARTERING, stats->skills.bartering);
    yt2_write_u16(bytes + STAT_REPAIR, stats->skills.repair);
    yt2_write_u16(bytes + STAT_THIEVERY, stats->skills.thievery);
    yt2_write_u16(bytes + STAT_LINGUISTICS, stats->skills.linguistics);
    yt2_write_u16(bytes + STAT_CHEMISTRY, stats->skills.chemistry);
}

static void write_character(uint8_t *slot, const yt2_character *character)
{
    write_name(slot, character->name);
    yt2_write_u16(slot + CHARACTER_CLASS, (uint16_t)character->class_id);
    yt2_write_u16(slot + CHARACTER_SEX, (uint16_t)character->sex);
    yt2_write_u16(slot + CHARACTER_PORTRAIT_PIC, character->portrait_pic);
    yt2_write_u16(slot + CHARACTER_PORTRAIT_INDEX, character->portrait_index);
    yt2_write_u16(slot + CHARACTER_LEVEL, character->level);
    yt2_write_u32(slot + CHARACTER_EXPERIENCE, character->experience);
    yt2_write_u16(slot + CHARACTER_STATUS, character->status);
    yt2_write_u16(slot + CHARACTER_READY, character->ready);
    yt2_write_u16(slot + CHARACTER_LAST_SPELL, character->last_spell);
    for (unsigned int buff = 0; buff < YT2_BUFF_SLOTS; buff++) {
        yt2_write_u16(slot + CHARACTER_BUFFS + buff * 2u,
                      character->buffs[buff]);
    }
    for (unsigned int leg = 0; leg < YT2_SPELLBOOK_WORDS; leg++) {
        yt2_write_u16(slot + CHARACTER_SPELLBOOK + leg * 2u,
                      character->spellbook[leg]);
    }
    write_stats(slot + CHARACTER_CURRENT, &character->current);
    write_stats(slot + CHARACTER_MAXIMUM, &character->maximum);
    {
        static const unsigned int offs[5] = {
            CHARACTER_BASE_OFFS_0, CHARACTER_BASE_OFFS_1,
            CHARACTER_BASE_OFFS_2, CHARACTER_BASE_OFFS_3,
            CHARACTER_BASE_OFFS_4,
        };
        static const unsigned int max_offs[5] = {
            CHARACTER_MAX_BASE_OFFS_0, CHARACTER_MAX_BASE_OFFS_1,
            CHARACTER_MAX_BASE_OFFS_2, CHARACTER_MAX_BASE_OFFS_3,
            CHARACTER_MAX_BASE_OFFS_4,
        };

        for (unsigned int i = 0u; i < 5u; i++) {
            yt2_write_u16(slot + offs[i], character->base[i]);
            yt2_write_u16(slot + max_offs[i], character->max_base[i]);
        }
    }
    yt2_write_u16(slot + CHARACTER_ICON_SEL, character->icon_sel);
    for (unsigned int ride = 0; ride < YT2_TRANSPORT_SLOTS; ride++) {
        yt2_write_u16(slot + CHARACTER_TRANSPORT + ride * 2u,
                      character->transport[ride]);
    }
    yt2_write_u16(slot + CHARACTER_CARRIED_WEIGHT, character->carried_weight);

    for (unsigned int index = 0; index < YT2_PACK_SLOTS; index++) {
        uint8_t *item = slot + CHARACTER_PACK + index * 4u;

        yt2_write_u16(item, character->pack[index].id);
        yt2_write_u16(item + 2u, character->pack[index].count);
    }
    for (unsigned int index = 0; index < YT2_EQUIPMENT_SLOTS; index++) {
        uint8_t *item = slot + CHARACTER_EQUIPMENT + index * 4u;

        yt2_write_u16(item, character->equipment[index].id);
        yt2_write_u16(item + 2u, character->equipment[index].count);
    }
    for (unsigned int index = 0; index < YT2_EFFECT_SLOTS; index++) {
        yt2_write_u16(slot + CHARACTER_EFFECTS + index * 2u,
                      character->effects[index]);
    }
    yt2_write_u16(slot + CHARACTER_FLAGS, character->flags);
    {
        static const unsigned int offs[YT2_CONTAINER_SLOTS] = {
            CHARACTER_STAGE_0, CHARACTER_STAGE_1, CHARACTER_STAGE_2,
        };

        for (unsigned int s = 0u; s < YT2_CONTAINER_SLOTS; s++) {
            uint8_t *stage = slot + offs[s];

            yt2_write_u16(stage, character->stage[s].id);
            yt2_write_u16(stage + 2u, character->stage[s].count);
            yt2_write_u16(stage + 4u, character->stage[s].weight);
            for (unsigned int c = 0u; c < YT2_CONTAINER_CELLS; c++) {
                yt2_write_u16(stage + 6u + c * 4u,
                              character->stage[s].cells[c].id);
                yt2_write_u16(stage + 8u + c * 4u,
                              character->stage[s].cells[c].count);
            }
        }
    }
    yt2_write_u16(slot + CHARACTER_OVERLAY, character->overlay);
    /* Skill word 6 aliases carried_weight at +0x118 in the file
       layout (sub_17F7E bank); carried_weight, written above, is
       canonical here so the stale mirrored word cannot clobber it. */
    for (unsigned int i = 0u; i < 6u; i++) {
        yt2_write_u16(slot + CHARACTER_SKILL_FLAGS + i * 2u,
                      character->skill_flags[i]);
    }
    for (unsigned int wear = 0; wear < 3u; wear++) {
        yt2_write_u16(slot + CHARACTER_WEAR + wear * 2u,
                      character->wear[wear]);
    }
    for (unsigned int m = 0u; m < 7u; m++) {
        yt2_write_u16(slot + 0xF0u + m * 2u, character->mark[m]);
    }
}

int yt2_party_write(uint8_t *block, size_t size, const yt2_party *party)
{
    if (block == NULL || party == NULL || size < YT2_PARTY_BLOCK_SIZE) {
        return YT2_STATUS_ERROR;
    }

    yt2_write_u16(block + PARTY_HEADER_GAME_SPEED, party->game_speed);
    yt2_write_u16(block + PARTY_HEADER_FACING, party->facing);
    yt2_write_u16(block + PARTY_HEADER_X, party->x);
    yt2_write_u16(block + PARTY_HEADER_Y, party->y);
    yt2_write_u16(block + PARTY_HEADER_DAY, party->day);
    yt2_write_u16(block + PARTY_HEADER_MONTH, party->month);
    yt2_write_u16(block + PARTY_HEADER_YEAR, party->year);
    yt2_write_u16(block + PARTY_HEADER_SCENE, party->scene);
    yt2_write_u16(block + PARTY_HEADER_EXPLORE_FLAGS, party->explore_flags);
    yt2_write_u16(block + PARTY_HEADER_TRANSFER_FLAGS, party->transfer_flags);
    {
        static const unsigned int equip_offsets[3] = {0x26u, 0x2Au, 0x2Cu};
        static const unsigned int reserved_offsets[3] = {0x24u, 0x28u, 0x2Eu};

        for (unsigned int i = 0u; i < 3u; i++) {
            yt2_write_u16(block + equip_offsets[i], party->equip_counts[i]);
            yt2_write_u16(block + reserved_offsets[i],
                          party->timer_reserved[i]);
        }
    }
    yt2_write_u16(block + 0x22u, party->keyring_bits);
    memcpy(block + 0xB4u, party->gold, 4u);
    memcpy(block + 0xB8u, party->ore, 4u);
    memcpy(block + 0xBCu, party->nuore, 4u);
    yt2_write_u16(block + 0x50u, party->hdr50);
    yt2_write_u16(block + 0x54u, party->hdr54);
    for (unsigned int i = 0u; i < 6u; i++) {
        yt2_write_u16(block + 0x34u + i * 2u, party->ward_timers[i]);
    }
    yt2_write_u16(block + 0x5Eu, (uint16_t)party->idle_counter);
    yt2_write_u16(block + 0x60u, (uint16_t)party->idle_alt);
    yt2_write_u16(block + PARTY_HEADER_MUSIC_ID, party->music_id);
    yt2_write_u16(block + PARTY_HEADER_SOUND_STATE, party->sound_state);
    yt2_write_u16(block + PARTY_HEADER_MEAN_MAPPING, party->mean_mapping);
    yt2_write_u16(block + PARTY_HEADER_MEAN_NAVIGATION,
                  party->mean_navigation);
    yt2_write_u16(block + PARTY_HEADER_MEAN_SURVIVAL, party->mean_survival);
    for (unsigned int index = 0; index < YT2_PARTY_ACTIVE_MAX; index++) {
        yt2_write_u16(block + PARTY_HEADER_ACTIVE + index * 2u,
                      party->active[index]);
    }
    for (unsigned int index = 0; index < YT2_QUEST_FLAG_WORDS; index++) {
        yt2_write_u16(block + PARTY_HEADER_QUEST_FLAGS + index * 2u,
                      party->quest_flags[index]);
    }
    for (unsigned int index = 0; index < YT2_POOL_SLOTS; index++) {
        uint8_t *item = block + PARTY_HEADER_POOL + index * 4u;

        yt2_write_u16(item, party->pool[index].id);
        yt2_write_u16(item + 2u, party->pool[index].count);
    }
    for (unsigned int index = 0; index < YT2_PARTY_ASSIGNED_MAX; index++) {
        yt2_write_u16(block + PARTY_HEADER_ASSIGNED + index * 2u,
                      party->assigned[index]);
    }

    for (unsigned int index = 0; index < YT2_ROSTER_SLOTS; index++) {
        write_character(block + PARTY_SLOT_BASE + index * PARTY_SLOT_SIZE,
                        &party->roster[index]);
    }
    return YT2_STATUS_OK;
}

void yt2_party_transport_reset(yt2_party *party)
{
    unsigned int member;

    if (party == NULL) {
        return;
    }
    for (member = 0u; member < YT2_PARTY_ASSIGNED_MAX; member++) {
        unsigned int slot = party->assigned[member];
        unsigned int ride;

        /* fn_19593 stops the whole loop at the first empty slot. */
        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            break;
        }
        for (ride = 0u; ride < YT2_TRANSPORT_SLOTS; ride++) {
            party->roster[slot - 1u].transport[ride] = 0u;
        }
    }
}

unsigned int yt2_party_find_map(const yt2_party *party, unsigned int id)
{
    unsigned int index;
    unsigned int member;

    if (party == NULL || id == 0u) {
        return 0u;
    }
    for (index = 0u; index < YT2_POOL_SLOTS; index++) {
        if (party->pool[index].id == id) {
            return id;
        }
    }
    for (member = 0u; member < YT2_PARTY_ASSIGNED_MAX; member++) {
        const yt2_character *character;
        unsigned int slot = party->assigned[member];

        if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
            continue;
        }
        character = &party->roster[slot - 1u];
        for (index = 0u; index < YT2_PACK_SLOTS; index++) {
            if (character->pack[index].id == id) {
                return id;
            }
        }
    }
    return 0u;
}

/* fn_0CE82 container recursion (sub_0CF91 -> sub_0D016 ->
   sub_0D08E): scan one store's 8 cells, skipping empty cells,
   descending into container cells while depth < 3. */
static int party_bag_scan(const yt2_party *party, const yt2_items *items,
                          uint8_t *stores, size_t stores_size,
                          unsigned int store_index, unsigned int depth,
                          unsigned int id, uint16_t **cell_id,
                          uint16_t **cell_count, unsigned int *member_slot,
                          unsigned int roster_slot)
{
    size_t base = (size_t)store_index * YT2_SAVE_STORE_SIZE;
    uint8_t *store;

    if (stores == NULL || base + YT2_SAVE_STORE_SIZE > stores_size) {
        return 0;
    }
    store = stores + base;
    for (unsigned int i = 0u; i < YT2_CONTAINER_CELLS; i++) {
        uint16_t cid = yt2_read_u16(store + 2u + i * 4u);
        const uint8_t *def;

        if (cid == 0u) {
            continue; /* B1 scans past holes (sub_0D016) */
        }
        if (cid == id) {
            *cell_id = (uint16_t *)(store + 2u + i * 4u);
            *cell_count = (uint16_t *)(store + 4u + i * 4u);
            *member_slot = roster_slot;
            (void)party;
            return 1;
        }
        if (depth >= 3u) {
            continue;
        }
        def = yt2_item_def(items, cid);
        if (def != NULL && (yt2_read_u16(def + 12u) & 0x2000u) != 0u &&
            party_bag_scan(party, items, stores, stores_size,
                           yt2_read_u16(store + 4u + i * 4u), depth + 1u,
                           id, cell_id, cell_count, member_slot,
                           roster_slot)) {
            return 1;
        }
    }
    return 0;
}

int yt2_party_bag_find_store(yt2_party *party, const yt2_items *items,
                             uint8_t *stores, size_t stores_size,
                             unsigned int store_index, unsigned int id,
                             uint16_t **cell_id, uint16_t **cell_count,
                             unsigned int *member_slot,
                             unsigned int roster_slot)
{
    if (party == NULL || items == NULL || stores == NULL ||
        cell_id == NULL || cell_count == NULL || member_slot == NULL) {
        return 0;
    }
    return party_bag_scan(party, items, stores, stores_size, store_index,
                          1u, id, cell_id, cell_count, member_slot,
                          roster_slot);
}

int yt2_party_bag_find(yt2_party *party, const yt2_items *items,
                       uint8_t *stores, size_t stores_size,
                       unsigned int id, uint16_t **cell_id,
                       uint16_t **cell_count, unsigned int *member_slot)
{
    if (party == NULL || items == NULL || stores == NULL ||
        cell_id == NULL || cell_count == NULL || member_slot == NULL) {
        return 0;
    }
    for (unsigned int m = 0u; m < YT2_PARTY_ASSIGNED_MAX; m++) {
        unsigned int roster = party->assigned[m];
        const yt2_character *member;
        const yt2_item *bags[YT2_PACK_SLOTS + YT2_EQUIPMENT_SLOTS];
        unsigned int nbags = 0u;

        if (roster == 0u || roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[roster - 1u];
        for (unsigned int i = 0u; i < YT2_PACK_SLOTS; i++) {
            bags[nbags++] = &member->pack[i];
        }
        for (unsigned int i = 0u; i < YT2_EQUIPMENT_SLOTS; i++) {
            bags[nbags++] = &member->equipment[i];
        }
        for (unsigned int b = 0u; b < nbags; b++) {
            const uint8_t *def;

            if (bags[b]->id == 0u) {
                continue;
            }
            def = yt2_item_def(items, bags[b]->id);
            if (def == NULL ||
                (yt2_read_u16(def + 12u) & 0x2000u) == 0u) {
                continue;
            }
            if (party_bag_scan(party, items, stores, stores_size,
                               bags[b]->count, 1u, id, cell_id,
                               cell_count, member_slot, roster)) {
                return 1;
            }
        }
    }
    return 0;
}

static unsigned int party_bag_count_scan(const yt2_items *items,
                                         const uint8_t *stores,
                                         size_t stores_size,
                                         unsigned int store_index,
                                         unsigned int depth,
                                         unsigned int id)
{
    size_t base = (size_t)store_index * YT2_SAVE_STORE_SIZE;
    const uint8_t *store;
    unsigned int total = 0u;

    if (stores == NULL || base + YT2_SAVE_STORE_SIZE > stores_size) {
        return 0u;
    }
    store = stores + base;
    for (unsigned int i = 0u; i < YT2_CONTAINER_CELLS; i++) {
        uint16_t cid = yt2_read_u16(store + 2u + i * 4u);
        const uint8_t *def;

        if (cid == 0u) {
            break;
        }
        if (cid == id) {
            total += yt2_read_u16(store + 4u + i * 4u);
        }
        if (depth >= 3u) {
            continue;
        }
        def = yt2_item_def(items, cid);
        if (def != NULL && (yt2_read_u16(def + 12u) & 0x2000u) != 0u) {
            total += party_bag_count_scan(
                items, stores, stores_size,
                yt2_read_u16(store + 4u + i * 4u), depth + 1u, id);
        }
    }
    return total;
}

unsigned int yt2_party_bag_count(const yt2_party *party,
                                 const yt2_items *items,
                                 const uint8_t *stores,
                                 size_t stores_size, unsigned int id)
{
    unsigned int total = 0u;

    if (party == NULL || items == NULL || stores == NULL) {
        return 0u;
    }
    for (unsigned int m = 0u; m < YT2_PARTY_ASSIGNED_MAX; m++) {
        unsigned int roster = party->assigned[m];
        const yt2_character *member;

        if (roster == 0u || roster > YT2_ROSTER_SLOTS) {
            continue;
        }
        member = &party->roster[roster - 1u];
        for (unsigned int i = 0u; i < YT2_PACK_SLOTS + YT2_EQUIPMENT_SLOTS;
             i++) {
            const yt2_item *bag = i < YT2_PACK_SLOTS
                                      ? &member->pack[i]
                                      : &member->equipment[i - YT2_PACK_SLOTS];
            const uint8_t *def;

            if (bag->id == 0u) {
                continue;
            }
            def = yt2_item_def(items, bag->id);
            if (def == NULL ||
                (yt2_read_u16(def + 12u) & 0x2000u) == 0u) {
                continue;
            }
            total += party_bag_count_scan(items, stores, stores_size,
                                          bag->count, 1u, id);
        }
    }
    return total;
}

/* fn_0B4EE level thresholds (DGROUP:0x92C7, 25 BCD dwords, little-endian
   byte order as stored). */
static const uint8_t party_xp_table[25][4] = {
    {0x00u, 0x00u, 0x06u, 0x80u}, {0x00u, 0x00u, 0x18u, 0x50u},
    {0x00u, 0x00u, 0x26u, 0x00u}, {0x00u, 0x00u, 0x55u, 0x00u},
    {0x00u, 0x01u, 0x00u, 0x00u}, {0x00u, 0x01u, 0x70u, 0x00u},
    {0x00u, 0x02u, 0x60u, 0x00u}, {0x00u, 0x04u, 0x95u, 0x00u},
    {0x00u, 0x07u, 0x97u, 0x00u}, {0x00u, 0x12u, 0x50u, 0x00u},
    {0x00u, 0x21u, 0x90u, 0x00u}, {0x00u, 0x34u, 0x00u, 0x00u},
    {0x00u, 0x46u, 0x00u, 0x00u}, {0x00u, 0x66u, 0x00u, 0x00u},
    {0x00u, 0x80u, 0x00u, 0x00u}, {0x00u, 0x92u, 0x00u, 0x00u},
    {0x01u, 0x10u, 0x00u, 0x00u}, {0x01u, 0x21u, 0x00u, 0x00u},
    {0x01u, 0x35u, 0x00u, 0x00u}, {0x01u, 0x64u, 0x00u, 0x00u},
    {0x01u, 0x82u, 0x00u, 0x00u}, {0x01u, 0x96u, 0x00u, 0x00u},
    {0x02u, 0x09u, 0x00u, 0x00u}, {0x02u, 0x35u, 0x00u, 0x00u},
    {0x02u, 0x62u, 0x00u, 0x00u},
};

static int party_bcd_compare(const uint8_t *left, const uint8_t *right)
{
    /* fn_09B1C order: byte 0 (most significant BCD pair) first. */
    for (int index = 0; index < 4; index++) {
        if (left[index] != right[index]) {
            return left[index] > right[index] ? 1 : -1;
        }
    }
    return 0;
}

void yt2_party_level_ready(yt2_character *member)
{
    uint8_t xp[4];
    unsigned int level;

    if (member == NULL) {
        return;
    }
    member->ready = 0u;
    if ((member->status & 0x1C40u) != 0u) {
        return;
    }
    xp[0] = (uint8_t)(member->experience & 0xFFu);
    xp[1] = (uint8_t)((member->experience >> 8) & 0xFFu);
    xp[2] = (uint8_t)((member->experience >> 16) & 0xFFu);
    xp[3] = (uint8_t)((member->experience >> 24) & 0xFFu);
    level = member->level;
    if (level == 0u || level > 25u) {
        return;
    }
    /* fn_0B4EE: below the current level's threshold is not ready;
       otherwise ready is the first level above current whose
       threshold is >= XP (strictly-greater loop, table-end cap
       at level 26). */
    if (party_bcd_compare(xp, party_xp_table[level - 1u]) < 0) {
        return;
    }
    for (;;) {
        level++;
        if (level >= 26u) {
            break;
        }
        if (party_bcd_compare(xp, party_xp_table[level - 1u]) <= 0) {
            break;
        }
    }
    if (level > member->level) {
        member->ready = (uint16_t)level;
    }
}

/* fn_0AB61: rederive capacity and base combat bonuses. */
void yt2_party_rederive(yt2_character *member)
{
    unsigned int str = member->current.attributes.strength;
    unsigned int dex = member->current.attributes.dexterity;
    unsigned int max_str = member->maximum.attributes.strength;
    unsigned int max_dex = member->maximum.attributes.dexterity;

    member->current.combat.carry_capacity = (uint16_t)(str * 10u);
    member->maximum.combat.carry_capacity = (uint16_t)(max_str * 10u);
    member->base[3] = 0u;
    member->base[4] = 0u;
    member->max_base[3] = 0u;
    member->max_base[4] = 0u;
    if (str > 0x48u) {
        member->base[3] = (uint16_t)(((str - 0x48u) * 20u + 50u) / 100u);
    }
    if (dex > 0x48u) {
        member->base[4] = (uint16_t)(((dex - 0x48u) * 20u + 50u) / 100u);
    }
    if (max_str > 0x48u) {
        member->max_base[3] =
            (uint16_t)(((max_str - 0x48u) * 20u + 50u) / 100u);
    }
    if (max_dex > 0x48u) {
        member->max_base[4] =
            (uint16_t)(((max_dex - 0x48u) * 20u + 50u) / 100u);
    }
}
