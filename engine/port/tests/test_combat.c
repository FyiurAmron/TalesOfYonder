#define _POSIX_C_SOURCE 200809L

#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "yt2/combat.h"
#include "yt2/create.h"
#include "yt2/item_detail.h"
#include "yt2/items.h"
#include "yt2/party.h"
#include "yt2/pictures.h"
#include "yt2/room.h"
#include "yt2/savefile.h"
#include "yt2/status.h"
#include "yt2/surface.h"
#include "yt2/text.h"
#include "yt2/world.h"

static int test_present_count(void *context)
{
    unsigned int *frames = (unsigned int *)context;

    if (frames != NULL) {
        (*frames)++;
    }
    return YT2_STATUS_OK;
}

/* Mock pacing: counts DelayTicks instead of sleeping. */
static void test_delay_count(unsigned int ticks, void *context)
{
    unsigned int *total = (unsigned int *)context;

    if (total != NULL) {
        *total += ticks;
    }
}

/* Live formal fixture: real data files, the spider-staging save,
   a tanked spider engaged in slot 1. Callers set HP/seed/keys. */
typedef struct test_formal {
    yt2_pictures pictures;
    yt2_world world;
    yt2_items items;
    yt2_save save;
    yt2_room room;
    yt2_surface surface;
    yt2_combat combat;
    unsigned int frames;
} test_formal;

static int test_formal_init(test_formal *fix)
{
    const char *pictures_path = getenv("YT2_PICTURES");
    const char *world_path = getenv("YT2_WORLD");
    const char *save_path = getenv("YT2_COMBAT_SAVE");
    yt2_room_object *spider;

    if (pictures_path == NULL || world_path == NULL ||
        save_path == NULL) {
        fprintf(stderr, "FAIL test_combat: missing fixture env\n");
        test_failures++;
        return 0;
    }
    CHECK(yt2_pictures_load(pictures_path, &fix->pictures) ==
          YT2_STATUS_OK);
    CHECK(yt2_world_load(world_path, &fix->world) == YT2_STATUS_OK);
    CHECK(yt2_items_load(&fix->items, &fix->world) == YT2_STATUS_OK);
    CHECK(yt2_save_load(save_path, &fix->save) == YT2_STATUS_OK);
    CHECK(yt2_surface_init(&fix->surface, 320u, 200u) == YT2_STATUS_OK);
    CHECK(yt2_room_init(&fix->room, &fix->world, &fix->pictures, &fix->save,
                        &fix->save.party, 0x1234u) == YT2_STATUS_OK);
    CHECK(yt2_combat_init(&fix->combat, &fix->room, &fix->save,
                          &fix->pictures, &fix->world, &fix->items,
                          &fix->surface) == YT2_STATUS_OK);
    fix->room.rng_seed = 11312u;
    fix->room.time_word = 0x1234u;
    fix->room.f5064 |= 0x1000u;
    spider = &fix->room.near_objects[1];
    spider->id = 10u;
    spider->hp = 2000u;
    spider->hp_max = 200u;
    spider->flags = 1u;
    spider->initiative = 54u;
    spider->defense = 9u;
    spider->power = 2u;
    spider->attack_base = 67u;
    spider->attack_mult = 5u;
    spider->sfx_hit = 32u;
    spider->sfx_miss = 32u;
    spider->fx_base = 2u;
    spider->fx_special = 0u;
    spider->group = 0xC011u;
    spider->anim_base = 30u;
    spider->pic = 32u;
    spider->target = 0u;
    fix->combat.target = 1;
    fix->frames = 0u;
    return 1;
}

static void test_formal_free(test_formal *fix)
{
    yt2_surface_free(&fix->surface);
    yt2_save_free(&fix->save);
}

#define NAME_CAP 64u

typedef struct test_name_capture {
    test_formal *fix;
    unsigned int ink[NAME_CAP];
    unsigned int count;
} test_name_capture;

/* Present hook: non-background pixels on engaged row 2 (y 123-128). */
static int test_present_name(void *context)
{
    test_name_capture *cap = (test_name_capture *)context;
    unsigned int ink = 0u;
    unsigned int x;
    unsigned int y;

    if (cap == NULL || cap->fix == NULL || cap->count >= NAME_CAP) {
        return YT2_STATUS_OK;
    }
    for (x = 241u; x < 313u; x++) {
        for (y = 123u; y < 129u; y++) {
            uint8_t p = cap->fix->surface.pixels[(size_t)y *
                        cap->fix->surface.stride + x];

            if (p != 0u && p != 4u) {
                ink++;
            }
        }
    }
    cap->ink[cap->count++] = ink;
    return YT2_STATUS_OK;
}

#define HIGHLIGHT_CAP 64u

typedef struct highlight_capture {
    test_formal *fix;
    unsigned int borders[HIGHLIGHT_CAP];
    unsigned int currents[HIGHLIGHT_CAP];
    unsigned int allborders[HIGHLIGHT_CAP][4];
    unsigned int count;
    /* Skip probe: victim attacker index + violation latch. */
    unsigned int victim;
    int handed_while_dead;
} highlight_capture;

/* Present hook: color-219 pixels on the current member's 32x32 border. */
static int test_present_highlight(void *context)
{
    highlight_capture *cap = (highlight_capture *)context;
    int x = 0;
    int y = 0;
    unsigned int b = 0u;
    unsigned int i;

    if (cap == NULL || cap->fix == NULL || cap->count >= HIGHLIGHT_CAP) {
        return YT2_STATUS_OK;
    }
    if (yt2_room_portrait_origin(cap->fix->combat.current, &x, &y) ==
        YT2_STATUS_OK) {
        for (i = 0u; i < 32u; i++) {
            if ((unsigned int)(x + i) >= cap->fix->surface.width ||
                (unsigned int)(y + i) >= cap->fix->surface.height) {
                continue;
            }
            if (cap->fix->surface.pixels[(size_t)y *
                        cap->fix->surface.stride + (x + i)] == 219u) {
                b++;
            }
            if (cap->fix->surface.pixels[(size_t)(y + 31) *
                        cap->fix->surface.stride + (x + i)] == 219u) {
                b++;
            }
            if (cap->fix->surface.pixels[(size_t)(y + i) *
                        cap->fix->surface.stride + x] == 219u) {
                b++;
            }
            if (cap->fix->surface.pixels[(size_t)(y + i) *
                        cap->fix->surface.stride + (x + 31)] == 219u) {
                b++;
            }
        }
    }
    cap->borders[cap->count] = b;
    cap->currents[cap->count] = cap->fix->combat.current;
    for (unsigned int s = 0u; s < 4u; s++) {
        int sx = 0;
        int sy = 0;
        unsigned int sb = 0u;
        unsigned int j;

        if (yt2_room_portrait_origin(s, &sx, &sy) != YT2_STATUS_OK) {
            cap->allborders[cap->count][s] = 0u;
            continue;
        }
        for (j = 0u; j < 32u; j++) {
            if ((unsigned int)(sx + j) >= cap->fix->surface.width ||
                (unsigned int)(sy + j) >= cap->fix->surface.height) {
                continue;
            }
            if (cap->fix->surface.pixels[(size_t)sy *
                        cap->fix->surface.stride + (sx + j)] == 219u) {
                sb++;
            }
            if (cap->fix->surface.pixels[(size_t)(sy + 31) *
                        cap->fix->surface.stride + (sx + j)] == 219u) {
                sb++;
            }
            if (cap->fix->surface.pixels[(size_t)(sy + j) *
                        cap->fix->surface.stride + sx] == 219u) {
                sb++;
            }
            if (cap->fix->surface.pixels[(size_t)(sy + j) *
                        cap->fix->surface.stride + (sx + 31)] == 219u) {
                sb++;
            }
        }
        cap->allborders[cap->count][s] = sb;
    }
    cap->count++;
    if (cap->fix->combat.current == cap->victim) {
        yt2_party *party = cap->fix->room.party;
        unsigned int slot = party->assigned[cap->victim];

        if (slot != 0u && slot <= YT2_ROSTER_SLOTS &&
            (party->roster[slot - 1u].status & 0x1C40u) != 0u) {
            cap->handed_while_dead = 1;
        }
    }
    return YT2_STATUS_OK;
}

int test_combat(void)
{
    /* Init rejects missing state; behavior lands with the rounds. */
    {
        yt2_combat combat;

        CHECK(yt2_combat_init(NULL, NULL, NULL, NULL, NULL, NULL, NULL) ==
              YT2_STATUS_ERROR);
        (void)combat;
    }
    /* Null combat rejects keys, clicks and repaints. */
    {
        CHECK(yt2_combat_key(NULL, 'S', NULL, NULL) == YT2_STATUS_ERROR);
        CHECK(yt2_combat_click(NULL, 0, 0, 0, NULL, NULL) ==
              YT2_STATUS_ERROR);
        CHECK(yt2_combat_repaint(NULL, NULL, NULL) == YT2_STATUS_ERROR);
        CHECK(yt2_combat_fkey(NULL, 1u, NULL, NULL) == YT2_STATUS_ERROR);
    }
    /* F1-F4 pick the chest opener like portrait clicks (B1 fn_0A834):
       F2 opens with member 2, an unfit member buzzes (sfx 3) and the
       prompt stays, an unassigned slot is consumed silently, and with
       no prompt open (or a bad number) the key is an error. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        memset(fix.combat.chest_record, 0, YT2_CHEST_RECORD_SIZE);
        fix.combat.chest_index = 0u;
        fix.save.bytes[YT2_CHEST_UNLOCK_OFFSET] |= 0x80u;
        fix.combat.chest_prompt = 1;
        CHECK(yt2_combat_fkey(&fix.combat, 2u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_open == 1);
        CHECK(fix.combat.chest_opener == fix.room.party->assigned[1]);
        CHECK(frames > 0u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 0u) == 6u);
        test_formal_free(&fix);
    }
    /* Unfit and unassigned opener picks. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        party = fix.room.party;
        memset(fix.combat.chest_record, 0, YT2_CHEST_RECORD_SIZE);
        fix.combat.chest_index = 0u;
        fix.save.bytes[YT2_CHEST_UNLOCK_OFFSET] |= 0x80u;
        fix.combat.chest_prompt = 1;
        party->roster[party->assigned[0] - 1u].status |= 0x1C40u;
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_open == 0);
        CHECK(fix.combat.chest_prompt == 1);
        CHECK(frames == 0u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 0u) == 3u);
        party->assigned[2] = 0u;
        CHECK(yt2_combat_fkey(&fix.combat, 3u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_open == 0);
        CHECK(fix.combat.chest_prompt == 1);
        CHECK(frames == 0u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        fix.combat.chest_prompt = 0;
        /* Formal F-keys open the stat sheet (B1 fn_09619), no prompt
           needed: stats plus numbers plus border, one present, the
           SFX 2 pick (pages are silent; SFX 9 is a countdown
           blip, never set by the page paints). */
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(frames == 1u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 2u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 1u) == 2u);
        CHECK(fix.combat.sheet_open == 1u);
        fix.combat.chest_prompt = 1;
        CHECK(yt2_combat_fkey(&fix.combat, 0u, test_present_count,
                              &frames) == YT2_STATUS_ERROR);
        CHECK(yt2_combat_fkey(&fix.combat, 5u, test_present_count,
                              &frames) == YT2_STATUS_ERROR);
        test_formal_free(&fix);
    }
    /* Formal rounds wait out the prompt/modal (B1's fn_073E3 loop
       replaces the formal loop): A builds no queue and presents
       nothing while either is open. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 |= 0x1000u;
        fix.combat.chest_prompt = 1;
        CHECK(yt2_combat_key(&fix.combat, 'A', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.queue_count == 0u);
        CHECK(frames == 0u);
        fix.combat.chest_prompt = 0;
        fix.combat.chest_open = 1;
        CHECK(yt2_combat_key(&fix.combat, 'A', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.queue_count == 0u);
        CHECK(frames == 0u);
        test_formal_free(&fix);
    }
    /* Portrait clicks map to the same opener slots. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        memset(fix.combat.chest_record, 0, YT2_CHEST_RECORD_SIZE);
        fix.combat.chest_index = 0u;
        fix.save.bytes[YT2_CHEST_UNLOCK_OFFSET] |= 0x80u;
        fix.combat.chest_prompt = 1;
        CHECK(yt2_combat_click(&fix.combat, 139, 163, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_open == 1);
        CHECK(fix.combat.chest_opener == fix.room.party->assigned[2]);
        test_formal_free(&fix);

    }
    /* The SFX log reads empty and clamps out of range. */
    {
        CHECK(yt2_combat_sfx_count(NULL) == 0u);
        CHECK(yt2_combat_sfx_at(NULL, 0u) == 0u);
    }
    /* Monster melee: a tanked spider (HP 2000, single-target)
       acts inside the A loop, poses (4 presents), hits its
       queued target (HP drops, SFX 32 + effect 13), and the
       round completes. Seed-pinned B2-side (formulas are
       B1-verbatim); the matrix spider dies before it can act,
       so the matrix cannot cover this. */
    {
        test_formal fix;
        yt2_room_object *spider;
        unsigned int i;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        spider = &fix.room.near_objects[1];
        for (i = 0u; i < 6u; i++) {
            unsigned int s;

            CHECK(yt2_combat_key(&fix.combat, 'A', test_present_count,
                                 &fix.frames) == YT2_STATUS_OK);
            for (s = 0u; s < yt2_combat_sfx_count(&fix.combat); s++) {
                if (yt2_combat_sfx_at(&fix.combat, s) == 32u) {
                    break;
                }
            }
            if (s < yt2_combat_sfx_count(&fix.combat)) {
                break;
            }
        }
        CHECK(i < 6u);
        /* Seed 11312, first key: member 1 hits (dagger 38, spider
           2000 -> 1998), the spider poses and single-hits its
           queued target member 4 (32 + effect 13, HP 12 -> 9).
           Twelve presents: next 1, melee 3, pose 4, apply 2,
           next 1, final 1. */
        CHECK(fix.frames == 12u);
        /* The next-hero call repaints the current-member border: the
           last two presents (next, final) both carry the full 128px
           border. Without the restore the damage applier's fresh
           portraits wipe it and only the final has it. */
        {
            test_formal probe;
            highlight_capture cap;

            if (!test_formal_init(&probe)) {
                return 0;
            }
            memset(&cap, 0, sizeof(cap));
            cap.fix = &probe;
            CHECK(yt2_combat_key(&probe.combat, 'A',
                                 test_present_highlight,
                                 &cap) == YT2_STATUS_OK);
            CHECK(cap.count >= 2u);
            CHECK(cap.borders[cap.count - 1u] == 128u);
            CHECK(cap.borders[cap.count - 2u] == 128u);
            /* Round end (formal, queue exhausted): B1 waits on the
               last next-hero frame, so the border survives; a bare
               tail repaint would wipe it. */
            for (unsigned int round = 0u; round < 8u; round++) {
                if ((probe.room.f5064 & 0x1000u) != 0u &&
                    probe.combat.queue_count == 0u) {
                    break;
                }
                CHECK(yt2_combat_key(&probe.combat, 'A',
                                     test_present_highlight,
                                     &cap) == YT2_STATUS_OK);
            }
            CHECK((probe.room.f5064 & 0x1000u) != 0u);
            CHECK(probe.combat.queue_count == 0u);
            CHECK(cap.borders[cap.count - 1u] == 128u);
            test_formal_free(&probe);
        }
        CHECK(yt2_combat_sfx_count(&fix.combat) == 3u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 0u) == 38u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 1u) == 32u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 2u) == 13u);
        CHECK(fix.combat.death_pending == 0);
        CHECK(spider->hp == 1998u);
        {
            static const unsigned int want[4] = {13u, 15u, 12u, 9u};

            for (i = 0u; i < 4u; i++) {
                unsigned int slot = fix.room.party->assigned[i];
                unsigned int hp = fix.save.party.roster[slot - 1u].current
                                      .combat.hit_points;

                CHECK(hp == want[i]);
            }
        }
        test_formal_free(&fix);
    }
    /* Dead members never take turns (sub_06493 skips them): the
       spider (initiative first) kills attacker 3, and the present
       hook latches if attacker 3 is ever current while dead. */
    {
        test_formal fix;
        highlight_capture cap;
        yt2_character *victim;
        unsigned int slot;
        unsigned int i;
        uint16_t spider_hp;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.near_objects[1].initiative = 200u;
        slot = fix.room.party->assigned[3];
        CHECK(slot != 0u && slot <= YT2_ROSTER_SLOTS);
        victim = &fix.room.party->roster[slot - 1u];
        victim->current.combat.hit_points = 1u;
        spider_hp = fix.room.near_objects[1].hp;
        memset(&cap, 0, sizeof(cap));
        cap.fix = &fix;
        cap.victim = 3u;
        for (i = 0u; i < 6u; i++) {
            CHECK(yt2_combat_key(&fix.combat, 'A',
                                 test_present_highlight,
                                 &cap) == YT2_STATUS_OK);
            if (cap.count >= HIGHLIGHT_CAP) {
                break;
            }
        }
        CHECK((victim->status & 0x1C40u) != 0u);
        CHECK(fix.room.near_objects[1].hp < spider_hp);
        CHECK(cap.handed_while_dead == 0);
        test_formal_free(&fix);
    }
    /* Wipe: with every member at 1 HP the spider kills its
       queued target per round and retargets the living; four
       rounds wipe, paint the death screen (SFX 19) and flag the
       caller for menu 0x70 + load (fn_15FBC/fn_1B382). */
    {
        test_formal fix;
        unsigned int i;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.near_objects[1].initiative = 200u;
        for (i = 0u; i < 4u; i++) {
            unsigned int slot = fix.room.party->assigned[i];

            fix.save.party.roster[slot - 1u].current.combat.hit_points = 1u;
        }
        for (i = 0u; i < 25u && fix.combat.death_pending == 0; i++) {
            CHECK(yt2_combat_key(&fix.combat, 'A', test_present_count,
                                 &fix.frames) == YT2_STATUS_OK);
        }
        CHECK(fix.combat.death_pending == 1);
        {
            unsigned int found = 0u;

            for (i = 0u; i < yt2_combat_sfx_count(&fix.combat); i++) {
                if (yt2_combat_sfx_at(&fix.combat, i) == 19u) {
                    found = 1u;
                }
            }
            CHECK(found == 1u);
        }
        test_formal_free(&fix);
    }
    /* Side panel exclusion (B1's 0x100 consume): a pending award never
       paints together with engaged names, search text, or the
       currency pane; the newest writer wins. */
    {
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        /* Award plus formal repaint: names win, award clears. */
        fix.combat.award_pending = 1;
        CHECK(yt2_combat_repaint(&fix.combat, test_present_count,
                                 &fix.frames) == YT2_STATUS_OK);
        CHECK(fix.combat.award_pending == 0);
        /* Award plus search: search text wins, award clears. */
        fix.room.f5064 &= (uint16_t)~0x1000u;
        fix.combat.award_pending = 1;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &fix.frames) == YT2_STATUS_OK);
        CHECK(fix.combat.award_pending == 0);
        test_formal_free(&fix);
    }
    /* Idle animation: a ranged spider advances one phase per
       stale render (B1's per-poll fn_10E6A); the live session
       re-renders stale on tick-dirty in explore, so spiders
       dance under the palette like B1. */
    {
        test_formal fix;
        yt2_room_object *spider;
        static uint8_t before[320u * 200u];
        unsigned int diffs = 0u;
        unsigned int i;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        memset(&fix.room.near_objects[1], 0,
               sizeof(fix.room.near_objects[1]));
        spider = &fix.room.objects[0];
        spider->id = 10u;
        spider->hp = 8u;
        spider->hp_max = 8u;
        spider->flags = 1u;
        spider->group = 0xC011u;
        spider->anim_base = 30u;
        spider->pic = 32u;
        spider->mode = 0x0Au;
        spider->x = 161u;
        spider->y = 32u;
        fix.room.view[25].flags |= YT2_ROOM_CELL_OBJECT;
        fix.room.view[25].misc = 10u;
        CHECK(yt2_room_render_stale(&fix.room, &fix.surface) ==
              YT2_STATUS_OK);
        /* Ping-pong down (no bit 3, pic above base). */
        CHECK(spider->pic == 31u);
        memcpy(before, fix.surface.pixels, sizeof(before));
        CHECK(yt2_room_render_stale(&fix.room, &fix.surface) ==
              YT2_STATUS_OK);
        CHECK(spider->pic == 30u);
        for (i = 0u; i < sizeof(before); i++) {
            if (before[i] != fix.surface.pixels[i]) {
                diffs++;
            }
        }
        CHECK(diffs > 0u);
        test_formal_free(&fix);
    }
    /* Pacing (fn_DelayTicks counts): the S flight holds 2 per
       band over the empty view (0x31 plus five checked bands)
       plus the 2-tick flash; melee holds 2 + 2 + 3. Live
       sessions sleep 55 ms per tick; batch NULL-skips. */
    {
        test_formal fix;
        unsigned int slept = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.delay = test_delay_count;
        fix.room.delay_context = &slept;
        /* Explore S over the empty view: flash 2 + six bands
           (0x31 plus the five checked). */
        fix.room.f5064 &= (uint16_t)~0x1000u;
        memset(&fix.room.near_objects[1], 0,
               sizeof(fix.room.near_objects[1]));
        CHECK(yt2_combat_key(&fix.combat, 'S', test_present_count,
                             &fix.frames) == YT2_STATUS_OK);
        CHECK(slept == 2u + 6u * 2u);
        /* Formal A (seed key 0: member 1 plus the spider): melee
           2 + 2 + 3 and pose 3 x 2. */
        slept = 0u;
        fix.room.f5064 |= 0x1000u;
        {
            yt2_room_object *spider = &fix.room.near_objects[1];

            spider->id = 10u;
            spider->hp = 2000u;
            spider->hp_max = 200u;
            spider->flags = 1u;
            spider->initiative = 54u;
            spider->defense = 9u;
            spider->power = 2u;
            spider->attack_base = 67u;
            spider->attack_mult = 5u;
            spider->sfx_hit = 32u;
            spider->sfx_miss = 32u;
            spider->fx_base = 2u;
            spider->fx_special = 0u;
            spider->group = 0xC011u;
            spider->anim_base = 30u;
            spider->pic = 32u;
        }
        fix.combat.target = 1;
        fix.room.rng_seed = 11312u;
        fix.room.time_word = 0x1234u;
        CHECK(yt2_combat_key(&fix.combat, 'A', test_present_count,
                             &fix.frames) == YT2_STATUS_OK);
        CHECK(slept == (2u + 2u + 3u) + 3u * 2u);
        test_formal_free(&fix);
    }
    /* Explore campfire click (246,75): the S round fires (29 first). */
    {
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_combat_click(&fix.combat, 246, 75, 0, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK(yt2_combat_sfx_count(&fix.combat) >= 1u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 0u) == 29u);
        test_formal_free(&fix);
    }
    /* Explore left-arrow click (253,169): turns (facing moves). */
    {
        test_formal fix;
        uint16_t f0;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        f0 = fix.save.party.facing;
        CHECK(yt2_combat_click(&fix.combat, 253, 169, 0, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK(fix.save.party.facing != f0);
        test_formal_free(&fix);
    }
    /* Explore disk click: menu requested (formal 0). Spell cast is
       deferred (silent). */
    {
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_combat_click(&fix.combat, 303, 75, 0, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.menu_requested == 1);
        CHECK(fix.combat.menu_formal == 0);
        fix.combat.menu_requested = 0;
        CHECK(yt2_combat_click(&fix.combat, 265, 75, 0, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.menu_requested == 0);
        test_formal_free(&fix);
    }
    /* Formal disk click: menu requested (formal 1). Swords act. */
    {
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        CHECK(yt2_combat_click(&fix.combat, 303, 75, 0, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.menu_requested == 1);
        CHECK(fix.combat.menu_formal == 1);
        fix.combat.menu_requested = 0;
        fix.combat.menu_formal = 0;
        CHECK(yt2_combat_click(&fix.combat, 246, 75, 0, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK(yt2_combat_sfx_count(&fix.combat) >= 1u);
        test_formal_free(&fix);
    }
    /* Nested menu open consumes the side panels (fn_06EA4): a pending
       award or message never paints under the menu. */
    {
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        yt2_combat_menu_open(NULL);
        fix.combat.award_pending = 1;
        fix.combat.chest_side_panel_lines = 3u;
        yt2_combat_menu_open(&fix.combat);
        CHECK(fix.combat.award_pending == 0);
        CHECK(fix.combat.chest_side_panel_lines == 0u);
        test_formal_free(&fix);
    }
    /* Formal consumes a stuck side panel (B1 fn_135B2/fn_06EA4): a
       search side panel left over from explore is gone after the first
       formal key, and the engaged name shows on every present of
       the turn (next and melee repaints) instead of being
       buried under it. */
    {
        test_formal fix;
        yt2_room_object *spider;
        test_name_capture cap;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        spider = &fix.room.near_objects[1];
        memcpy(spider->name, "SPIDER", 7u);
        fix.room.f5064 |= 0x1000u;
        memset(fix.combat.chest_side_panel, 0, sizeof(fix.combat.chest_side_panel));
        memcpy(fix.combat.chest_side_panel[0], "NOTHING HERE", 13u);
        fix.combat.chest_side_panel_color[0] = 0x0Fu;
        fix.combat.chest_side_panel_row[0] = 96;
        fix.combat.chest_side_panel_lines = 1u;
        fix.combat.chest_side_panel_compass = 1u;
        memset(&cap, 0, sizeof(cap));
        cap.fix = &fix;
        yt2_combat_key(&fix.combat, 'A', test_present_name, &cap);
        CHECK(fix.combat.chest_side_panel_lines == 0u);
        CHECK(cap.count > 0u);
        for (unsigned int i = 0u; i < cap.count; i++) {
            CHECK(cap.ink[i] > 20u);
        }
        test_formal_free(&fix);
    }
    /* Fresh formal contact settles at once (B1 fn_06382 entry):
       the queue builds and the first member waits without another
       key. Member-first: no presents yet (the caller repaints the
       border); the spider leading acts first instead. */
    {
        test_formal fix;
        highlight_capture cap;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 |= 0x1000u;
        CHECK(fix.combat.queue_count == 0u);
        yt2_combat_formal_entry(&fix.combat, test_present_count,
                                &frames);
        CHECK(fix.combat.queue_count > 0u);
        CHECK(frames == 0u);
        CHECK(fix.combat.current == 3u);
        memset(&cap, 0, sizeof(cap));
        cap.fix = &fix;
        cap.victim = 99u;
        CHECK(yt2_combat_repaint(&fix.combat, test_present_highlight,
                                 &cap) == YT2_STATUS_OK);
        CHECK(cap.count == 1u);
        CHECK(cap.allborders[0][3] == 128u);
        test_formal_free(&fix);
    }
    /* Spider-first entry: the monster prefix acts (presents) before
       the next-hero state. Explore and modal states stay out. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 |= 0x1000u;
        fix.room.near_objects[1].initiative = 99u;
        yt2_combat_formal_entry(&fix.combat, test_present_count,
                                &frames);
        CHECK(fix.combat.queue_count > 0u);
        CHECK(frames > 0u);
        CHECK(fix.combat.current == 3u);
        test_formal_free(&fix);
    }
    /* Entry guards: explore and modal states never build. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        yt2_combat_formal_entry(&fix.combat, test_present_count,
                                &frames);
        CHECK(fix.combat.queue_count == 0u);
        CHECK(frames == 0u);
        fix.room.f5064 |= 0x1000u;
        fix.combat.chest_prompt = 1;
        yt2_combat_formal_entry(&fix.combat, test_present_count,
                                &frames);
        CHECK(fix.combat.queue_count == 0u);
        CHECK(frames == 0u);
        test_formal_free(&fix);
    }
    /* Take receipts paint per name field (B1 fn_11F83), never joined:
       the two-field +10 splits across rows 96/102, the one-field +1
       takes row 96 with blank rows after. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.combat.chest_open = 1;
        fix.combat.chest_staging[0].id = 361u;
        fix.combat.chest_staging[0].count = 0u;
        CHECK(yt2_combat_click(&fix.combat, 249, 168, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_side_panel_lines == 3u);
        CHECK(strcmp(fix.combat.chest_side_panel[0], "FIELD PLATE") == 0);
        CHECK(fix.combat.chest_side_panel_row[0] == 96);
        CHECK(strcmp(fix.combat.chest_side_panel[1], "LEGGINGS +10") == 0);
        CHECK(fix.combat.chest_side_panel_row[1] == 102);
        CHECK(fix.combat.chest_side_panel[2][0] == '\0');
        CHECK(fix.combat.chest_side_panel_row[2] == 108);
        fix.combat.chest_cursor = 0u;
        fix.combat.chest_carried = 0u;
        fix.combat.chest_staging[0].id = 413u;
        fix.combat.chest_staging[0].count = 0u;
        CHECK(yt2_combat_click(&fix.combat, 249, 168, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(strcmp(fix.combat.chest_side_panel[0], "DAGGER +1") == 0);
        CHECK(fix.combat.chest_side_panel_row[0] == 96);
        CHECK(fix.combat.chest_side_panel[1][0] == '\0');
        test_formal_free(&fix);
    }
    /* F5 toggle (B1 path B): QUICK ACCESS<->MAP with the skill,
       QUICK ACCESS<->CHAPTER else; silent ERROR when formal. */
    {
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        fix.room.party->explore_flags = 0xA400u;
        CHECK(yt2_combat_panel_toggle(&fix.combat, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK((fix.room.party->explore_flags & 0x7000u) == 0x4000u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        CHECK(yt2_combat_sfx_at(&fix.combat, 0u) == 2u);
        CHECK(yt2_combat_panel_toggle(&fix.combat, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK((fix.room.party->explore_flags & 0x7000u) == 0x1000u);
        fix.room.party->explore_flags = 0x0400u;
        CHECK(yt2_combat_panel_toggle(&fix.combat, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK((fix.room.party->explore_flags & 0x7000u) == 0x2000u);
        CHECK(yt2_combat_panel_toggle(&fix.combat, NULL, NULL) ==
              YT2_STATUS_OK);
        CHECK((fix.room.party->explore_flags & 0x7000u) == 0x1000u);
        fix.room.f5064 |= 0x1000u;
        CHECK(yt2_combat_panel_toggle(&fix.combat, NULL, NULL) ==
              YT2_STATUS_ERROR);
        test_formal_free(&fix);
    }
    /* Minimap marker follows facing (sub_118C0: N->0, S->2, E->1,
       else 3); the gather path paints it through the callback. */
    {
        static const unsigned int pics[4] = {0u, 2u, 1u, 3u};
        static const uint16_t facings[4] = {
            YT2_ROOM_FACING_NORTH, YT2_ROOM_FACING_SOUTH,
            YT2_ROOM_FACING_EAST, YT2_ROOM_FACING_WEST
        };
        test_formal fix;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        fix.room.party->explore_flags = 0xC400u;
        fix.room.panel_paint = yt2_combat_panel_paint;
        fix.room.panel_combat = &fix.combat;
        for (unsigned int f = 0u; f < 4u; f++) {
            const uint8_t *pic;
            unsigned int same = 1u;

            fix.room.party->facing = facings[f];
            yt2_combat_panel_paint(&fix.combat, &fix.surface);
            pic = yt2_picture_data(&fix.pictures, 9u, pics[f]);
            CHECK(pic != NULL);
            for (unsigned int row = 0u; row < 8u && pic != NULL; row++) {
                for (unsigned int col = 0u; col < 8u; col++) {
                    uint8_t want = pic[row * 8u + col];

                    if (want == 0xFFu) {
                        continue;
                    }
                    if (fix.surface.pixels[(size_t)(32 + row) *
                                               fix.surface.stride +
                                           (size_t)(272 + col)] !=
                        want) {
                        same = 0u;
                    }
                }
            }
            CHECK(same);
        }
        /* Sticky clamp after panel paint (fn_117AC): minimap
           leaves shades[2], combat/chapter leave shades[6]. */
        fix.room.shades[2] = -5;
        fix.room.shades[6] = -1;
        fix.room.party->explore_flags = 0xC400u;
        yt2_combat_panel_paint(&fix.combat, &fix.surface);
        CHECK(fix.room.blit_shade == -5);
        fix.room.party->explore_flags = 0x1000u;
        yt2_combat_panel_paint(&fix.combat, &fix.surface);
        CHECK(fix.room.blit_shade == -1);
        fix.room.party->explore_flags = 0x2000u;
        yt2_combat_panel_paint(&fix.combat, &fix.surface);
        CHECK(fix.room.blit_shade == -1);
        test_formal_free(&fix);
    }
    /* fn_19E12 mode 1 shade table (sub_1AA4A): with f5060 bit 0
       latched, quick frame pixels remap by shade_src row (blow 0xF
       skips to the backdrop); with bit 0 clear — the state at every
       measured B1 panel checkpoint — the panel blits raw. */
    {
        test_formal fix;
        const yt2_picture_group *fg;
        const yt2_picture_group *bg;
        const uint8_t *frame;
        const uint8_t *back;
        unsigned int fx = 0u;
        unsigned int fy = 0u;
        uint8_t raw = 0xFFu;
        uint8_t back_px;

        if (!test_formal_init(&fix)) {
            return 0;
        }
        fg = yt2_pictures_group(&fix.pictures, 6u);
        bg = yt2_pictures_group(&fix.pictures, 0u);
        frame = yt2_picture_data(&fix.pictures, 6u, 0x14u);
        back = yt2_picture_data(&fix.pictures, 0u, 1u);
        CHECK(fg != NULL && bg != NULL && frame != NULL && back != NULL);
        /* First opaque frame pixel in a slot cell (the fixture's
           pool is empty there, so no icon covers the frame). Frame
           art exists only inside the cell plates. */
        for (unsigned int row = 0u; row < fg->height && raw == 0xFFu;
             row++) {
            for (unsigned int col = 0u; col < fg->width; col++) {
                unsigned int x = 248u + col;
                unsigned int y = 9u + row;
                int in_cell = 0;

                for (unsigned int cell = 3u; cell < 9u; cell++) {
                    unsigned int cx = 249u + (cell % 3u) * 19u;
                    unsigned int cy = 10u + (cell / 3u) * 18u;

                    if (x >= cx && x < cx + 16u && y >= cy &&
                        y < cy + 16u) {
                        in_cell = 1;
                    }
                }
                if (in_cell &&
                    frame[(size_t)row * fg->width + col] != 0xFFu) {
                    fx = x;
                    fy = y;
                    raw = frame[(size_t)row * fg->width + col];
                    break;
                }
            }
        }
        CHECK(raw != 0xFFu);
        back_px = back[(size_t)(7u + (fy - 8u)) * bg->width +
                       (239u + (fx - 240u))];
        fix.room.party->explore_flags = 0x1000u;
        fix.room.f5060 &= (uint16_t)~1u;
        yt2_surface_clear(&fix.surface, 0u);
        yt2_combat_panel_paint(&fix.combat, &fix.surface);
        CHECK(fix.surface.pixels[(size_t)fy * fix.surface.stride + fx] ==
              raw);
        memset(fix.room.shade_src, 0, sizeof(fix.room.shade_src));
        fix.room.shade_src[0] =
            (uint8_t)(((raw >> 4) << 4) | 9u);
        fix.room.f5060 |= 1u;
        yt2_surface_clear(&fix.surface, 0u);
        yt2_combat_panel_paint(&fix.combat, &fix.surface);
        CHECK(fix.surface.pixels[(size_t)fy * fix.surface.stride + fx] ==
              (uint8_t)((9u << 4) | (raw & 0x0Fu)));
        fix.room.shade_src[0] =
            (uint8_t)(((raw >> 4) << 4) | 0x0Fu);
        yt2_surface_clear(&fix.surface, 0u);
        yt2_combat_panel_paint(&fix.combat, &fix.surface);
        CHECK(fix.surface.pixels[(size_t)fy * fix.surface.stride + fx] ==
              back_px);
        test_formal_free(&fix);
    }
    /* Member inspect (fn_16044): formal keys paint stats over the
       formal side panel clear with no queue built, formal strip clicks
       page by cell, explore clicks use the explore clear. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        unsigned int x;
        unsigned int y;
        int name_ink;
        int title_ink;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        CHECK(yt2_combat_key(&fix.combat, '1', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(frames == 1u);
        CHECK(fix.combat.queue_count == 0u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 0u);
        /* The formal clear wipes x 240-312, y 86-194. */
        for (y = 86u; y < 195u; y++) {
            for (x = 240u; x < 313u; x++) {
                uint8_t p =
                    fix.surface.pixels[(size_t)y * fix.surface.stride +
                                       x];

                if (p != 4u) {
                    /* Ink rows only: name/title/values. */
                    CHECK(y < 93u || (y >= 96u && y < 144u));
                }
            }
        }
        name_ink = 0;
        title_ink = 0;
        for (x = 241u; x < 290u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)88u * fix.surface.stride + x];

            if (p == 0x8Au) {
                name_ink = 1;
            }
        }
        for (x = 241u; x < 290u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)97u * fix.surface.stride + x];

            if (p == 0x59u) {
                title_ink = 1;
            }
        }
        CHECK(name_ink);
        CHECK(title_ink);
        /* Formal strip click, member 1 cell 3: training. */
        CHECK(yt2_combat_click(&fix.combat, 53, 153, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(frames == 2u);
        title_ink = 0;
        for (x = 241u; x < 300u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)97u * fix.surface.stride + x];

            if (p == 0xAAu) {
                title_ink = 1;
            }
        }
        CHECK(title_ink);
        /* Explore clicks use the explore clear (name row + 96+). */
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_combat_click(&fix.combat, 53, 163, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(frames == 3u);
        title_ink = 0;
        for (x = 241u; x < 300u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)97u * fix.surface.stride + x];

            if (p == 0xAAu) {
                title_ink = 1;
            }
        }
        CHECK(title_ink);
        /* Protections names row carries 0x0F ink (training's row
           would be 0x8A). */
        title_ink = 0;
        for (x = 241u; x < 300u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)103u * fix.surface.stride + x];

            if (p == 0x0Fu) {
                title_ink = 1;
            }
        }
        CHECK(title_ink);
        test_formal_free(&fix);
    }
    /* Stat sheet (fn_09619): F-key opens stats plus numbers plus the
       member border, highlight boxes toggle, ESC closes leaving the
       numbers stale, portrait holds open. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        unsigned int x;
        int ink;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.sheet_open == 1u);
        CHECK(frames == 1u);
        /* Attribute numbers at x 42, skill numbers at x 116/203. */
        ink = 0;
        for (x = 42u; x < 70u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)38u * fix.surface.stride + x];

            if (p == 0x0Fu) {
                ink = 1;
            }
        }
        CHECK(ink);
        ink = 0;
        for (x = 116u; x < 140u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)44u * fix.surface.stride + x];

            if (p == 0x0Fu) {
                ink = 1;
            }
        }
        CHECK(ink);
        /* Highlight toggle (box 2): CONAN takes bartering. */
        CHECK(yt2_combat_click(&fix.combat, 180, 45, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.room.party->active[0] == 1u);
        ink = 0;
        for (x = 203u; x < 230u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)44u * fix.surface.stride + x];

            if (p == 0xCBu) {
                ink = 1;
            }
        }
        CHECK(ink);
        /* Toggle again clears. */
        CHECK(yt2_combat_click(&fix.combat, 180, 45, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.room.party->active[0] == 0u);
        /* F2 switches the sheet member. */
        CHECK(yt2_combat_fkey(&fix.combat, 2u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.sheet_open == 2u);
        /* ESC closes; the numbers stay (vanilla residue). */
        CHECK(yt2_combat_key(&fix.combat, 0x1Bu, test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.sheet_open == 0u);
        ink = 0;
        for (x = 42u; x < 70u; x++) {
            uint8_t p =
                fix.surface.pixels[(size_t)38u * fix.surface.stride + x];

            if (p == 0x0Fu) {
                ink = 1;
            }
        }
        CHECK(ink);
        /* Portrait hold reopens. */
        CHECK(yt2_combat_hold(&fix.combat, 23, 163, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.sheet_open == 1u);
        /* Non-portrait holds re-poll. */
        CHECK(yt2_combat_hold(&fix.combat, 100, 80, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.sheet_open == 1u);
        test_formal_free(&fix);
    }
    /* Pack UI (fn_08763): P opens all panes, portrait right-press
       opens one, grid edits the staged pool, pane clicks pick up,
       P closes staging back. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        CHECK(fix.combat.pack_current == 0u);
        CHECK(frames == 1u);
        /* P again closes. */
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0u);
        /* Right-press portrait 2 opens member 2. */
        CHECK(yt2_combat_click(&fix.combat, 80, 163, 1,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x2000u);
        CHECK(fix.combat.pack_current == 2u);
        /* Right-hold strip closes. */
        CHECK(yt2_combat_rhold(&fix.combat, 100, 170, test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0u);
        /* Right-hold strip reopens all. */
        CHECK(yt2_combat_rhold(&fix.combat, 100, 170, test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        /* Pane click selects the member. */
        CHECK(yt2_combat_click(&fix.combat, 140, 100, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_current == 3u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0u);
        test_formal_free(&fix);
    }
    /* Formal right-press (loc_065EF): strip portrait opens the
       single pack pane; other right-presses end at the engaged
       repaint. Pack 'M' (loc_08C5A) synthesizes the map item at
       mapping tier; pack item-hold peeks the receipt (loc_08925). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        unsigned int before;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        party = fix.room.party;
        party->roster[0].pack[0].id = 412u;
        party->roster[0].pack[0].count = 1u;
        /* Formal right-press on portrait 2 opens member 2's pane. */
        CHECK(yt2_combat_click(&fix.combat, 80, 163, 1,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x2000u);
        CHECK(fix.combat.pack_current == 2u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0u);
        /* Formal right-press on the viewport repaints engaged. */
        before = frames;
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 1,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(frames > before);
        CHECK(fix.combat.pack_open == 0u);
        /* Explore pack: 'M' re-polls below the mapping tier. */
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        CHECK(fix.combat.map_use_item == 0u);
        CHECK(yt2_combat_key(&fix.combat, 'M', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.map_use_item == 0u);
        /* At tier (mean bit 0x200) 'M' dispatches item 30. */
        party->explore_flags |= 0x0200u;
        CHECK(yt2_combat_click(&fix.combat, 140, 100, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_current == 3u);
        CHECK(yt2_combat_key(&fix.combat, 'M', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.map_use_item == 30u);
        /* Item 30's row bit 0x10 closes the pack first (loc_08A7A),
           then the use dispatch runs outside it. */
        CHECK(fix.combat.pack_open == 0u);
        fix.combat.map_use_item = 0u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        /* Item hold peeks the receipt; empty cell re-polls. */
        fix.room.f505e &= (uint16_t)~0x100u;
        before = frames;
        CHECK(yt2_combat_hold(&fix.combat, 10, 10, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(frames > before);
        CHECK((fix.room.f505e & 0x100u) != 0u);
        fix.room.f505e &= (uint16_t)~0x100u;
        before = frames;
        CHECK(yt2_combat_hold(&fix.combat, 35, 17, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(frames == before);
        CHECK((fix.room.f505e & 0x100u) == 0u);
        /* Effect cell 16 peeks the worn effect item the same way. */
        party->roster[0].effects[0] = 412u;
        before = frames;
        CHECK(yt2_combat_hold(&fix.combat, 35, 70, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(frames > before);
        CHECK((fix.room.f505e & 0x100u) != 0u);
        /* Stacked-weight bonus (sub_09157): a container def with
           count 2 peeks def.weight + store-record-2 word0. */
        {
            unsigned int bag = 0u;
            unsigned int bag_weight = 0u;
            char expect[24];
            yt2_surface want;
            char plain[24];

            for (unsigned int i = 1u; i < 600u && bag == 0u; i++) {
                const uint8_t *def = yt2_item_def(fix.combat.items, i);

                if (def != NULL &&
                    ((def[12] | ((unsigned int)def[13] << 8)) & 0x2000u) != 0u) {
                    bag = i;
                    bag_weight = def[10] | ((unsigned int)def[11] << 8);
                }
            }
            CHECK(bag != 0u);
            party->roster[0].current.skills.repair = 100u;
            party->roster[0].pack[0].id = (uint16_t)bag;
            party->roster[0].pack[0].count = 2u;
            {
                uint8_t *rec = fix.save.bytes + YT2_SAVE_STORE_OFFSET +
                               2u * YT2_SAVE_STORE_SIZE;

                rec[0] = 37u;
                rec[1] = 0u;
            }
            fix.room.f505e &= (uint16_t)~0x100u;
            before = frames;
            CHECK(yt2_combat_hold(&fix.combat, 10, 10, test_present_count,
                                  &frames) == YT2_STATUS_OK);
            CHECK(frames > before);
            yt2_item_format_decimal(expect, sizeof(expect),
                                    bag_weight + 37u, 1u);
            CHECK(yt2_surface_init(&want, 320u, 200u) == YT2_STATUS_OK);
            memset(want.pixels, 0, (size_t)want.height * want.stride);
            yt2_text_draw(&want, 240, 126, expect, 0x0Fu);
            {
                unsigned int diff = 0u;

                for (unsigned int r = 0u; r < 6u; r++) {
                    for (unsigned int c = 0u; c < 60u; c++) {
                        uint8_t got = fix.combat.surface->pixels
                            [(126u + r) * fix.combat.surface->stride +
                             240u + c];
                        uint8_t exp = want.pixels
                            [(126u + r) * want.stride + 240u + c];

                        if ((got == 0x0Fu) != (exp == 0x0Fu)) {
                            diff++;
                        }
                    }
                }
                CHECK(diff == 0u);
            }
            yt2_surface_free(&want);
            /* Count 0 rides plain weight (no bonus). The first
               peek's glyphs linger (fn_11D04 never clears); wipe
               the receipt rows so the control compares clean. */
            for (unsigned int r = 0u; r < 40u; r++) {
                memset(fix.combat.surface->pixels +
                           (size_t)(120u + r) * fix.combat.surface->stride + 240u,
                       0, 72u);
            }
            party->roster[0].pack[0].count = 0u;
            yt2_item_format_decimal(plain, sizeof(plain), bag_weight, 1u);
            fix.room.f505e &= (uint16_t)~0x100u;
            CHECK(yt2_combat_hold(&fix.combat, 10, 10, test_present_count,
                                  &frames) == YT2_STATUS_OK);
            CHECK(yt2_surface_init(&want, 320u, 200u) == YT2_STATUS_OK);
            memset(want.pixels, 0, (size_t)want.height * want.stride);
            yt2_text_draw(&want, 240, 126, plain, 0x0Fu);
            {
                unsigned int diff = 0u;

                for (unsigned int r = 0u; r < 6u; r++) {
                    for (unsigned int c = 0u; c < 60u; c++) {
                        uint8_t got = fix.combat.surface->pixels
                            [(126u + r) * fix.combat.surface->stride +
                             240u + c];
                        uint8_t exp = want.pixels
                            [(126u + r) * want.stride + 240u + c];

                        if ((got == 0x0Fu) != (exp == 0x0Fu)) {
                            diff++;
                        }
                    }
                }
                CHECK(diff == 0u);
            }
            yt2_surface_free(&want);
        }
        test_formal_free(&fix);
    }
    /* Pack item flow: pane pickup to the cursor, portrait drop to
       another member's pack, pool staging round-trips. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 412u;
        party->roster[0].pack[0].count = 1u;
        party->pool[0].id = 542u;
        party->pool[0].count = 1u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        /* Pool stages into the shared grid. */
        CHECK(fix.combat.quick_access[0].id == 542u);
        /* Pane pickup (member 1 pack slot 1) to the cursor. */
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 412u);
        CHECK(party->roster[0].pack[0].id == 0u);
        /* Portrait drop lands in member 2's pack. */
        CHECK(yt2_combat_click(&fix.combat, 80, 163, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_cursor == 0u);
        CHECK(party->roster[5].pack[0].id == 412u);
        CHECK(party->roster[5].pack[0].count == 1u);
        /* Grid pickup from the staged pool. */
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 542u);
        CHECK(fix.combat.quick_access[0].id == 0u);
        /* Close stages the pool back. */
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0u);
        CHECK(party->pool[0].id == 0u);
        test_formal_free(&fix);
    }
    /* Pack verbs (fn_1672C): drop-back, swap, weight refusal. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 21u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 18u;
        party->roster[0].pack[1].count = 3u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        /* Pickup is silent and names the side panel. */
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(party->roster[0].pack[0].id == 0u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        /* Drop into an empty cell plays SFX 6. */
        CHECK(yt2_combat_click(&fix.combat, 10, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].pack[3].id == 21u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              6u);
        /* Swap with a full cell keeps carrying (SFX 6). */
        party->roster[0].carried_weight = 100u;
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 18u);
        CHECK(yt2_combat_click(&fix.combat, 10, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(party->roster[0].pack[3].id == 18u);
        test_formal_free(&fix);
    }
    /* B1 icon-0 quirk (fn_1672C tests the cursor, not the
       carried item): taking icon-0 item 17 then clicking a
       full cell takes again and the carried item is lost. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 17u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 21u;
        party->roster[0].pack[1].count = 1u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 17u);
        CHECK(fix.combat.chest_cursor == 0u);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(party->roster[0].pack[1].id == 0u);
        test_formal_free(&fix);
    }
    /* Effect equip applies the bonus list (+24 intell). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t before;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 175u;
        party->roster[0].pack[0].count = 1u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        before = party->roster[0].current.attributes.intelligence;
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 175u);
        CHECK(yt2_combat_click(&fix.combat, 30, 70, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].effects[0] == 175u);
        CHECK(party->roster[0].current.attributes.intelligence == before + 24u);
        /* Over-capacity drops buzz (SFX 3) and keep carrying. */
        party->roster[0].pack[4].id = 21u;
        party->roster[0].pack[4].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 28, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        party->roster[0].current.combat.carry_capacity = 1u;
        CHECK(yt2_combat_click(&fix.combat, 46, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              3u);
        test_formal_free(&fix);
    }
    /* Pack examine (fn_16925), enhanced: right-press on a full
       paperdoll cell paints the item name receipt into the side panel. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 21u;
        party->roster[0].pack[0].count = 1u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(setenv("YT2_MODE", "enhanced", 1) == 0);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(unsetenv("YT2_MODE") == 0);
        CHECK(fix.combat.pack_open == 0x7800u);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].pack[0].id == 21u);
        /* The name receipt paints white ink at the side panel top. */
        CHECK(fix.combat.surface->pixels[96u *
                                              fix.combat.surface->stride +
                                              240u] == 0x0Fu ||
              fix.combat.surface->pixels[96u *
                                              fix.combat.surface->stride +
                                              241u] == 0x0Fu);
        test_formal_free(&fix);
    }
    /* Pack examine, vanilla: plain gear (item 175, no text bits)
       is silent (B1 50CC 1): no sfx, no side panel paint, no take. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t before[18][72];
        unsigned int sfx;
        unsigned int r;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 175u;
        party->roster[0].pack[0].count = 1u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(unsetenv("YT2_MODE") == 0);
        sfx = yt2_combat_sfx_count(&fix.combat);
        for (r = 0u; r < 18u; r++) {
            memcpy(before[r],
                   fix.combat.surface->pixels +
                       (96u + r) * fix.combat.surface->stride + 240u,
                   sizeof(before[r]));
        }
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].pack[0].id == 175u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == sfx);
        for (r = 0u; r < 18u; r++) {
            CHECK(memcmp(before[r],
                         fix.combat.surface->pixels +
                             (96u + r) * fix.combat.surface->stride + 240u,
                         sizeof(before[r])) == 0);
        }
        test_formal_free(&fix);
    }
    /* Pack examine, vanilla: second-row stat-leg potions paint
       the name and open the fn_1AEAE member picker. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t before[18][72];
        unsigned int sfx;
        unsigned int r;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 21u;
        party->roster[0].pack[0].count = 1u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(unsetenv("YT2_MODE") == 0);
        sfx = yt2_combat_sfx_count(&fix.combat);
        for (r = 0u; r < 18u; r++) {
            memcpy(before[r],
                   fix.combat.surface->pixels +
                       (96u + r) * fix.combat.surface->stride + 240u,
                   sizeof(before[r]));
        }
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.pack_open == 0x7800u);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].pack[0].id == 21u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == sfx);
        /* fn_1AEAE (second-row stat legs): the Red Potion paints
           its name and opens the member picker; confirming applies
           +10 strength permanently and consumes the unit. */
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(fix.combat.picker_statleg);
        {
            uint16_t str0 = party->roster[0].current.attributes.strength;

            CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                                  &frames) == YT2_STATUS_OK);
            CHECK(!fix.combat.dialogue_picker_open);
            CHECK(party->roster[0].current.attributes.strength ==
                  str0 + 10u);
            CHECK(party->roster[0].pack[0].id == 0u);
        }
        for (r = 0u; r < 18u; r++) {
            (void)before[r];
        }
        test_formal_free(&fix);
    }
    /* Stat-leg HP/MP cap (sub_1AF1C): offsets 52h/54h/92h/94h cap
       at 9999, so a 2000-HP member using item 150 (HP/MP adds)
       rises instead of clamping to 999. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 150u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].current.combat.hit_points = 2000u;
        party->roster[0].current.combat.magic_points = 2000u;
        party->roster[0].maximum.combat.hit_points = 2000u;
        party->roster[0].maximum.combat.magic_points = 2000u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(unsetenv("YT2_MODE") == 0);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.picker_statleg);
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].current.combat.hit_points >= 2000u);
        CHECK(party->roster[0].current.combat.magic_points >= 2000u);
        CHECK(party->roster[0].maximum.combat.hit_points >= 2000u);
        CHECK(party->roster[0].maximum.combat.magic_points >= 2000u);
        test_formal_free(&fix);
    }

    /* Timer equip/consume (fn_10B7E/fn_10AEE): the pack slot's id
       lights in place (8->9) with counter+bit; consuming rewrites
       it back to 8 instead of deleting the unit. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->pool[0].id = 8u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 8u;
        fix.combat.quick_access[0].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 9u);
        CHECK(party->pool[0].count == 1u);
        CHECK(party->equip_counts[0] == 1u);
        CHECK((party->transfer_flags & 0x2000u) != 0u);
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 8u);
        CHECK(party->pool[0].count == 1u);
        CHECK(party->equip_counts[0] == 0u);
        CHECK((party->transfer_flags & 0x2000u) == 0u);
        test_formal_free(&fix);
    }
    /* Non-stackable consume (fn_179C4): item 583 (row word2 = 0)
       clears the whole slot and subtracts its weight from the
       member's carried weight, even at count 2. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t carried0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->quest_flags[11] |= 0x8000u; /* quest 177 ((flag-1) encoding) */
        party->explore_flags |= 0x1000u;
        party->roster[0].pack[0].id = 583u;
        party->roster[0].pack[0].count = 2u;
        party->roster[0].carried_weight = 3000u;
        carried0 = party->roster[0].carried_weight;
        fix.combat.quick_access[0].id = 583u;
        fix.combat.quick_access[0].count = 2u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->roster[0].pack[0].id == 0u);
        CHECK(party->roster[0].pack[0].count == 0u);
        /* Def weight 2500 subtracted on the clear (fn_179C4). */
        CHECK(party->roster[0].carried_weight == carried0 - 2500u);
        test_formal_free(&fix);
    }
    /* Bagged food camp eat (fn_0CE82 container leg): BREAD in a
       member bag's store is eaten at camp rest. */
    {
        test_formal fix;
        yt2_party *party;
        uint8_t *store;
        unsigned int eaten;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 2u;
        party->roster[0].status = 0u;
        store = fix.save.bytes + YT2_SAVE_STORE_OFFSET +
                2u * YT2_SAVE_STORE_SIZE;
        store[2] = 0x37u; /* BREAD id 55 = 0x37, count 1 */
        store[3] = 0u;
        store[4] = 1u;
        store[5] = 0u;
        eaten = yt2_dialogue_camp_rest_ex(
            party, &fix.items, fix.combat.paperdoll.store_base,
            fix.combat.paperdoll.store_size);
        CHECK(eaten >= 1u);
        CHECK(store[2] == 0u && store[3] == 0u);
        test_formal_free(&fix);
    }
    /* Bagged consume (fn_179C4 store leg): non-stackable 583 in a
       bag clears its store cell (and its weight) on use. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->quest_flags[11] |= 0x8000u;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 2u;
        party->roster[0].carried_weight = 3000u;
        fix.combat.quick_access[0].id = 583u;
        fix.combat.quick_access[0].count = 2u;
        store = fix.save.bytes + YT2_SAVE_STORE_OFFSET +
                2u * YT2_SAVE_STORE_SIZE;
        store[2] = 0x47u; /* 583 = 0x247 LE */
        store[3] = 0x02u;
        store[4] = 2u;
        store[5] = 0u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(store[2] == 0u && store[3] == 0u && store[4] == 0u);
        CHECK(party->roster[0].carried_weight == 500u);
        test_formal_free(&fix);
    }
    /* Interleaved container order (sub_0CF31): a bagged copy in
       pack slot 0 is consumed before a loose copy in slot 5. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->quest_flags[11] |= 0x8000u;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 2u;
        party->roster[0].pack[5].id = 583u;
        party->roster[0].pack[5].count = 1u;
        fix.combat.quick_access[0].id = 583u;
        fix.combat.quick_access[0].count = 1u;
        store = fix.save.bytes + YT2_SAVE_STORE_OFFSET +
                2u * YT2_SAVE_STORE_SIZE;
        store[2] = 0x47u;
        store[3] = 0x02u;
        store[4] = 1u;
        store[5] = 0u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        /* Bagged copy consumed; loose slot 5 copy remains. */
        CHECK(store[2] == 0u && store[3] == 0u);
        CHECK(party->roster[0].pack[5].id == 583u);
        test_formal_free(&fix);
    }
    /* Container stage (B1 loc_16996): right-press on a pack
       bag stages it (contents load from its file store); the
       bag stays in its cell, hidden by the grid redirect. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 1u;
        store = fix.save.bytes + 0x4BC8u + 1u * 0x22u;
        store[0] = 5u;
        store[1] = 0u;
        store[2] = 21u;
        store[3] = 0u;
        store[4] = 2u;
        store[5] = 0u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].stage[2].id == 6u);
        CHECK(party->roster[0].stage[2].count == 1u);
        CHECK(party->roster[0].stage[2].weight == 5u);
        CHECK(party->roster[0].stage[2].cells[0].id == 21u);
        CHECK(party->roster[0].stage[2].cells[0].count == 2u);
        CHECK((party->roster[0].flags & 0x2000u) != 0u);
        CHECK(party->roster[0].pack[0].id == 6u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == 1u);
        /* Cell-9 close flushes the stage back to its store. */
        party->roster[0].stage[2].cells[1].id = 18u;
        party->roster[0].stage[2].cells[1].count = 1u;
        party->roster[0].stage[2].weight = 15u;
        CHECK(yt2_combat_click(&fix.combat, 46, 44, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].stage[2].id == 0u);
        CHECK((party->roster[0].flags & 0xE000u) == 0u);
        CHECK(store[0] == 15u);
        CHECK(store[2] == 21u);
        CHECK(store[6] == 18u);
        CHECK(store[8] == 1u);
        test_formal_free(&fix);
    }
    /* Cell-11 bag toggle (B1 loc_169A0/16A09): stage on first
       press (0x1000), flush-all and clear on re-press. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].equipment[1].id = 6u;
        party->roster[0].equipment[1].count = 1u;
        store = fix.save.bytes + 0x4BC8u + 1u * 0x22u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].stage[2].id == 6u);
        CHECK((party->roster[0].flags & 0x1000u) != 0u);
        CHECK(party->roster[0].equipment[1].id == 6u);
        /* Taking the open bag buzzes (B1 loc_1677E). */
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              3u);
        CHECK(party->roster[0].equipment[1].id == 6u);
        party->roster[0].stage[2].cells[0].id = 21u;
        party->roster[0].stage[2].cells[0].count = 4u;
        party->roster[0].stage[2].weight = 40u;
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].stage[2].id == 0u);
        CHECK((party->roster[0].flags & 0xF000u) == 0u);
        CHECK(store[0] == 40u);
        CHECK(store[2] == 21u);
        CHECK(store[4] == 4u);
        test_formal_free(&fix);
    }
    /* Staged take/drop (B1 sub_1705F/16BE4): the grid addresses
       the open bag; weights cascade to its accumulator. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t before;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 21u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        memset(fix.save.bytes + 0x4BC8u + 1u * 0x22u, 0, 0x22u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        /* Take first (the grid hides the pack once staged). */
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        /* Staging works with a full cursor (B1 loc_16996). */
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK((party->roster[0].flags & 0x2000u) != 0u);
        CHECK(fix.combat.chest_carried == 21u);
        before = party->roster[0].carried_weight;
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].stage[2].cells[1].id == 21u);
        CHECK(party->roster[0].stage[2].cells[1].count == 1u);
        CHECK(party->roster[0].pack[1].id == 0u);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].stage[2].weight == 10u);
        CHECK(party->roster[0].carried_weight == before + 10u);
        /* Take it back out. */
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(party->roster[0].stage[2].cells[1].id == 0u);
        CHECK(party->roster[0].stage[2].weight == 0u);
        CHECK(party->roster[0].carried_weight == before);
        test_formal_free(&fix);
    }
    /* Staged size gate (B1 sub_17132): item 730 (size 0) fits no
       bag and buzzes; the cursor keeps it. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 730u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        memset(fix.save.bytes + 0x4BC8u + 1u * 0x22u, 0, 0x22u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 730u);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 730u);
        CHECK(party->roster[0].stage[2].cells[1].id == 0u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              3u);
        test_formal_free(&fix);
    }
    /* Drop onto a closed bag (B1 loc_1683B): inserts into its
       file store (first empty cell), SFX 6, name-silent. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 21u;
        party->roster[0].pack[1].count = 3u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        store = fix.save.bytes + 0x4BC8u + 1u * 0x22u;
        memset(store, 0, 0x22u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(store[0] == 10u);
        CHECK(store[2] == 21u);
        CHECK(store[4] == 3u);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].pack[0].id == 6u);
        CHECK(party->roster[0].pack[1].id == 0u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              6u);
        test_formal_free(&fix);
    }
    /* Insert into a full bag buzzes and keeps the cursor. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;
        unsigned int i;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 21u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        store = fix.save.bytes + 0x4BC8u + 1u * 0x22u;
        for (i = 0u; i < 8u; i++) {
            store[2u + i * 4u] = 21u;
        }
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              3u);
        test_formal_free(&fix);
    }
    /* Fresh bags mint a store on drop (B1 fn_16532): boot 0/0
       mints 0 then 1 (vanilla post-load collision included),
       zeroing each store. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 0u;
        party->roster[0].pack[1].id = 6u;
        party->roster[0].pack[1].count = 0u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        store0 = fix.save.bytes + 0x4BC8u;
        memset(store0, 0xAAu, 0x22u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 6u);
        CHECK(yt2_combat_click(&fix.combat, 10, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].pack[3].id == 6u);
        CHECK(party->roster[0].pack[3].count == 0u);
        CHECK(fix.save.store_bump == 1u);
        CHECK(store0[0] == 0u && store0[2] == 0u &&
              store0[0x21u] == 0u);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].pack[0].count == 1u);
        CHECK(fix.save.store_bump == 2u);
        test_formal_free(&fix);
    }
    /* Taking a bag carries its contents weight along. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint8_t *store;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 6u;
        party->roster[0].pack[0].count = 1u;
        store = fix.save.bytes + 0x4BC8u + 1u * 0x22u;
        store[0] = 30u;
        store[1] = 0u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 6u);
        CHECK(fix.combat.chest_carried_weight == 50u);
        test_formal_free(&fix);
    }
    /* Magic containers weigh nothing to carry (B1 loc_170DB). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t before;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 17u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        before = party->roster[0].carried_weight;
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 17u);
        CHECK(fix.combat.chest_cursor == 0u);
        CHECK(party->roster[0].carried_weight == before);
        /* Icon-0 reads empty: the drop click takes instead (the
           B1 strand quirk), silently on an empty cell. */
        CHECK(yt2_combat_click(&fix.combat, 10, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 17u);
        CHECK(party->roster[0].pack[3].id == 0u);
        CHECK(party->roster[0].carried_weight == before);
        test_formal_free(&fix);
    }
    /* Cell 11 (B1 sub_16F85): full swaps anything, empty takes
       only bags. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 542u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 6u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].equipment[1].id = 0u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        party->roster[0].carried_weight = 5000u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 542u);
        CHECK(party->roster[0].equipment[1].id == 0u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              3u);
        /* Park the sword, place the bag. */
        CHECK(yt2_combat_click(&fix.combat, 10, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].equipment[1].id == 6u);
        /* Dropping onto the bag inserts (B1 loc_1683B). */
        CHECK(yt2_combat_click(&fix.combat, 10, 27, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].equipment[1].id == 6u);
        CHECK(fix.combat.chest_carried == 0u);
        /* Full-with-gear swaps anything (setup-only state: verbs
           never put gear there). */
        party->roster[0].equipment[1].id = 730u;
        party->roster[0].equipment[1].count = 1u;
        party->roster[0].pack[0].id = 542u;
        party->roster[0].pack[0].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 48, 72, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].equipment[1].id == 542u);
        CHECK(fix.combat.chest_carried == 730u);
        test_formal_free(&fix);
    }
    /* Cell 12 (B1 sub_16F85): flag 0x4000 plus row word 1 bit 0
       clear, or cell 13 empty when set. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].flags =
            (uint16_t)(party->roster[0].flags & ~0x20u);
        party->roster[0].pack[0].id = 412u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 504u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].equipment[2].id = 0u;
        party->roster[0].equipment[3].id = 730u;
        party->roster[0].equipment[3].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        party->roster[0].carried_weight = 5000u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 111, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].equipment[2].id == 412u);
        CHECK(yt2_combat_click(&fix.combat, 10, 111, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 412u);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 504u);
        CHECK(yt2_combat_click(&fix.combat, 10, 111, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 504u);
        CHECK(party->roster[0].equipment[2].id == 0u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) ==
              3u);
        party->roster[0].equipment[3].id = 0u;
        party->roster[0].equipment[3].count = 0u;
        CHECK(yt2_combat_click(&fix.combat, 10, 111, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].equipment[2].id == 504u);
        test_formal_free(&fix);
    }
    /* Dropping onto item 47 (keyring) with a non-key is silent
       (B1 loc_16832); the key consume needs v_9471 (deferred). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        unsigned int sfx;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 47u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 21u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        sfx = yt2_combat_sfx_count(&fix.combat);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 21u);
        CHECK(party->roster[0].pack[0].id == 47u);
        CHECK(yt2_combat_sfx_count(&fix.combat) == sfx);
        test_formal_free(&fix);
    }
    /* Socketing a key into item 47 accrues its bit (fn_1C09C,
       SFX 4, key consumed); plain pack placement does not. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 47u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].pack[1].id = 0x29u;
        party->roster[0].pack[1].count = 1u;
        party->roster[0].current.combat.carry_capacity = 9999u;
        CHECK(party->keyring_bits == 0u);
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        /* Pickup the key, drop it on an empty cell: placed, no bit. */
        CHECK(yt2_combat_click(&fix.combat, 28, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0x29u);
        CHECK(yt2_combat_click(&fix.combat, 46, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].pack[2].id == 0x29u);
        CHECK(party->keyring_bits == 0u);
        /* Pickup again, drop onto 47: bit accrues, key consumed. */
        CHECK(yt2_combat_click(&fix.combat, 46, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0x29u);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count,
                               &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(party->roster[0].pack[0].id == 47u);
        CHECK(party->keyring_bits != 0u);
        CHECK(yt2_combat_sfx_at(&fix.combat,
                                yt2_combat_sfx_count(&fix.combat) - 1u) == 4u);
        test_formal_free(&fix);
    }

    /* fn_1C738 monster solver families (loc_1CEB9 default, loc_1CF06
       all-monsters) driven through the cast menu with a hand-built
       list.  YENDOR (assigned 4) has casting 69 vs spider defense 9:
       margin 60 always beats the 0x37 roll, so MAGIC ATTACK (w84 9)
       lands (9*60+50)/100 = 5 and MINOR WOUNDS (w84 15) lands 9. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        unsigned int hp0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 2u; /* MAGIC ATTACK */
        fix.combat.cast_list[0].color = 0x0Fu;
        hp0 = fix.room.near_objects[1].hp;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.room.near_objects[1].hp == hp0 - 5u);
        CHECK(fix.room.near_objects[1].clip == 0u); /* consumed by draw */
        CHECK(fix.combat.cast_open == 0);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        unsigned int hp0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 5u; /* MINOR WOUNDS */
        fix.combat.cast_list[0].color = 0x0Fu;
        hp0 = fix.room.near_objects[1].hp;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.room.near_objects[1].hp == hp0 - 9u);
        CHECK(fix.room.near_objects[1].clip == 0u); /* consumed by draw */
        test_formal_free(&fix);
    }

    /* Ward cast (loc_1C8C1) through the execute branch. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        party = fix.room.party;
        party->roster[7].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 6u; /* MINER'S LIGHT I */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(party->ward_timers[2] == 15u);
        CHECK((party->transfer_flags & 0x8040u) == 0x8040u);
        test_formal_free(&fix);
    }

    /* Teleport (JUMP OVER, stepwise bay w8C=2 north) and MARK/RETURN
       (loc_1CC13) in explore. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t x0;
        uint16_t y0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        party->facing = 0x8000u;
        x0 = party->x;
        y0 = party->y;
        CHECK(!yt2_room_tile_blocked(&fix.room, x0, y0 - 1, 0));
        CHECK(!yt2_room_tile_blocked(&fix.room, x0, y0 - 2, 1));
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 15u; /* JUMP OVER */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(party->x == x0 && party->y == (uint16_t)(y0 - 2u));
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t x0;
        uint16_t y0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        x0 = party->x;
        y0 = party->y;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 29u; /* MARK OR RETURN */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.cast_confirm_open);
        CHECK(yt2_combat_click(&fix.combat, 270, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->roster[6].mark[0] == x0);
        CHECK(party->roster[6].mark[1] == y0);
        /* RETURN after wandering off. */
        party->x = (uint16_t)(x0 + 3u);
        party->y = (uint16_t)(y0 + 3u);
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 29u;
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 270, 134, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->x == x0 && party->y == y0);
        test_formal_free(&fix);
    }

    /* Explore idle pulse (loc_00083): a 0x20 latch runs one monster
       turn (melee monster steps closer) and clears the latch. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_room_object *obj;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        obj = &fix.room.objects[0];
        memset(obj, 0, sizeof(*obj));
        obj->id = 10u;
        obj->x = party->x;
        obj->y = (uint16_t)(party->y - 3u);
        obj->flags = 1u;
        obj->hp = 100u;
        obj->hp_max = 100u;
        fix.room.f5062 |= 0x20u;
        CHECK(yt2_combat_explore_pulse(&fix.combat, test_present_count,
                                       &frames) == YT2_STATUS_OK);
        CHECK(obj->y == (uint16_t)(party->y - 2u));
        CHECK((fix.room.f5062 & 0x20u) == 0u);
        test_formal_free(&fix);
    }

    /* Explore volley tail (loc_0131F): a flagged shooter lands its
       rolled damage (atk 100 vs absorption 0, dmg 10 -> 10). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_room_object *obj;
        unsigned int before[4];
        unsigned int lost = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->facing = 0x8000u;
        for (unsigned int i = 0u; i < 4u; i++) {
            unsigned int slot = party->assigned[i];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                before[i] = 0u;
                continue;
            }
            party->roster[slot - 1u].current.combat.absorption = 0u;
            before[i] =
                party->roster[slot - 1u].current.combat.hit_points;
        }
        obj = &fix.room.objects[0];
        memset(obj, 0, sizeof(*obj));
        obj->id = 10u;
        obj->x = party->x;
        obj->y = (uint16_t)(party->y - 3u);
        obj->flags = 1u;
        obj->flags2 = 0x1800u; /* shooter + north band */
        obj->hp = 100u;
        obj->hp_max = 100u;
        obj->range60 = 12u;
        obj->missile_atk = 100u;
        obj->missile_dmg = 10u;
        obj->missile_sfx = 9u;
        obj->missile_fx = 2u;
        fix.room.f5062 |= 0x10u;
        CHECK(yt2_combat_explore_volley(&fix.combat, test_present_count,
                                        &frames) == YT2_STATUS_OK);
        for (unsigned int i = 0u; i < 4u; i++) {
            unsigned int slot = party->assigned[i];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            lost += before[i] -
                    party->roster[slot - 1u].current.combat.hit_points;
        }
        CHECK(lost == 10u);
        test_formal_free(&fix);
    }

    /* Facing-door subsystem (fn_11914/fn_07727): real WORLD door
       records — (40,119) magic door words[0]=65 (safe-unlock code 8,
       lockpickable), (246,111) locked door words[0]=9 (dispel code
       7), (245,106) magic door words[0]=33 (unlock-magic code 3). */
    {
        test_formal fix;
        uint16_t words[13];
        int locked_path = -1;
        int open_bit = -1;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        CHECK(yt2_room_door_check(&fix.room, 40u, 119u, NULL) == 8u);
        CHECK(yt2_room_door_record(&fix.room, 40u, 119u, words,
                                   &locked_path, &open_bit));
        CHECK(words[0] == 65u && locked_path == 0 && open_bit == 0);
        CHECK(yt2_room_door_unlock(&fix.room, 40u, 119u));
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET] & 0x80u) != 0u);
        CHECK(yt2_room_door_check(&fix.room, 40u, 119u, NULL) == 0u);
        CHECK(yt2_room_door_check(&fix.room, 246u, 111u, NULL) == 7u);
        CHECK(yt2_room_door_check(&fix.room, 245u, 106u, NULL) == 3u);
        test_formal_free(&fix);
    }
    {
        /* Cast target pick (sub_0E662): F2 picks member 2 as the
           heal target in formal mode (no caster switch). */
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        party = fix.room.party;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 1u; /* HEAL */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.cast_target_open);
        CHECK(yt2_combat_fkey(&fix.combat, 2u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(!fix.combat.cast_target_open);
        CHECK(party->roster[6].current.combat.magic_points < 100u);
        test_formal_free(&fix);
    }
    {
        /* SAFE UNLOCK (id 22) facing north at (40,120). */
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 40u;
        party->y = 120u;
        party->facing = 0x8000u;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 22u;
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET] & 0x80u) != 0u);
        test_formal_free(&fix);
    }
    {
        /* DISPEL ILLUSION (id 17) facing north at (246,112). */
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 246u;
        party->y = 112u;
        party->facing = 0x8000u;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 17u;
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET + 0x4Cu] & 0x02u) !=
              0u);
        test_formal_free(&fix);
    }
    {
        /* UNLOCK MAGIC (id 35) facing north at (245,107). */
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 245u;
        party->y = 107u;
        party->facing = 0x8000u;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 35u;
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET + 6u] & 0x02u) !=
              0u);
        test_formal_free(&fix);
    }
    {
        /* Lockpick (item 0x20) via the item-use picker at (40,120):
           DIANA thievery 100 vs difficulty 0 always succeeds. */
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 40u;
        party->y = 120u;
        party->facing = 0x8000u;
        party->roster[6].current.skills.thievery = 100u;
        party->roster[6].level = 10u;
        fix.combat.dialogue_picker_open = 1;
        fix.combat.dialogue_picker_itemuse = 1;
        fix.combat.dialogue_picker_item = 0x20u;
        fix.combat.dialogue_picker_pack_member = 3u;
        CHECK(yt2_combat_fkey(&fix.combat, 3u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET] & 0x80u) != 0u);
        CHECK(!fix.combat.dialogue_picker_open);
        test_formal_free(&fix);
    }

    /* SAFE HAVEN (id 32): clock +0x1E0 with rollover, pool food
       eaten, party healed in explore. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->scene = 0x500u;
        party->day = 28u;
        party->month = 3u;
        party->year = 2u;
        party->pool[0].id = 54u;
        party->pool[0].count = 4u;
        party->roster[6].current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 32u; /* SAFE HAVEN */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(party->scene == 0x0140u && party->day == 29u &&
              party->month == 3u && party->year == 2u);
        CHECK(party->pool[0].count < 4u);
        test_formal_free(&fix);
    }

    /* Cursor resolution (fn_0A444): CREATE FOOD arms item 55,
       click -> dialog-4 confirm -> YES places bread in the
       caster pack; NO keeps the cursor armed.  FORGE's item 586
       has def word+12 bit 0 set, so its click buzzes (fn_15A56). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_character *diana;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        diana = &party->roster[6];
        diana->current.combat.magic_points = 100u;
        party->ore[0] = 0x10u;
        party->nuore[0] = 0x10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 3u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 7u; /* CREATE FOOD */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.cast_cursor_armed);
        CHECK(fix.combat.cast_cursor_value == 55u);
        /* Click: validity opens the confirm. */
        CHECK(yt2_combat_click(&fix.combat, 100, 60, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.cast_cursor_confirm);
        /* NO: back to armed, nothing placed. */
        CHECK(yt2_combat_click(&fix.combat, 270, 134, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.cast_cursor_confirm);
        CHECK(fix.combat.cast_cursor_armed);
        CHECK(diana->pack[0].id != 55u);
        /* Click again, then YES places one bread. */
        CHECK(yt2_combat_click(&fix.combat, 100, 60, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 270, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.cast_cursor_armed);
        CHECK(diana->pack[0].id == 55u && diana->pack[0].count == 1u);
        /* FORGE arm (586): validity buzzes, no confirm. */
        fix.combat.cast_cursor_armed = 1;
        fix.combat.cast_cursor_value = 586u;
        fix.combat.cast_cursor_word = 0u;
        fix.combat.cast_last_caster = 7u;
        CHECK(yt2_combat_click(&fix.combat, 100, 60, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.cast_cursor_confirm);
        CHECK(fix.combat.cast_cursor_armed);
        /* Right-click disarms. */
        CHECK(yt2_combat_click(&fix.combat, 100, 60, 1,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.cast_cursor_armed);
        test_formal_free(&fix);
    }

    /* Slot-targeted placement: pack cell via the pack verb,
       chest loot cell via the staging store. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        memset(party->roster[0].pack, 0, sizeof(party->roster[0].pack));
        fix.combat.pack_open = 0x7800u;
        fix.combat.cast_cursor_armed = 1;
        fix.combat.cast_cursor_value = 55u;
        fix.combat.cast_cursor_word = 0u;
        fix.combat.cast_last_caster = 7u;
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.cast_cursor_confirm);
        CHECK(fix.combat.cast_cursor_target_kind == 1);
        CHECK(yt2_combat_click(&fix.combat, 270, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.cast_cursor_armed);
        CHECK(party->roster[0].pack[0].id == 55u &&
              party->roster[0].pack[0].count == 1u);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        fix.combat.chest_open = 1;
        fix.combat.chest_staging[1].id = 0u;
        fix.combat.chest_staging[1].count = 0u;
        fix.combat.cast_cursor_armed = 1;
        fix.combat.cast_cursor_value = 55u;
        fix.combat.cast_cursor_word = 0u;
        fix.combat.cast_last_caster = 7u;
        CHECK(yt2_combat_click(&fix.combat, 267, 168, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.cast_cursor_confirm);
        CHECK(fix.combat.cast_cursor_target_kind == 2);
        CHECK(yt2_combat_click(&fix.combat, 270, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.cast_cursor_armed);
        CHECK(fix.combat.chest_staging[1].id == 55u &&
              fix.combat.chest_staging[1].count == 1u);
        test_formal_free(&fix);
    }

    /* Shop stock (fn_070EA -> sub_07B45/sub_07BC1): with f5060&20h
       the take is priced (fn_0CD82) against gold and the drop-back
       sells instead of restoring. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        fix.combat.chest_open = 1;
        fix.combat.chest_staging[0].id = 412u;
        fix.combat.chest_staging[0].count = 1u;
        fix.combat.chest_record[4] = 0x9Cu; /* 412 = 0x019C, LE */
        fix.combat.chest_record[5] = 0x01u;
        fix.room.f5060 |= 0x20u;
        party->gold[0] = 0u;
        party->gold[1] = 0u;
        party->gold[2] = 0u;
        party->gold[3] = 0u;
        /* No gold: silently refused, item stays in its slot. */
        CHECK(yt2_combat_click(&fix.combat, 249, 168, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(fix.combat.chest_staging[0].id == 412u);
        /* 9999 gold: priced take deducts and picks up. */
        party->gold[2] = 0x99u;
        party->gold[3] = 0x99u;
        CHECK(yt2_combat_click(&fix.combat, 249, 168, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 412u);
        /* A priced take never clears the stock slot (sub_07B45
           tail): the shop record is inexhaustible. */
        CHECK(fix.combat.chest_staging[0].id == 412u);
        CHECK(!(party->gold[2] == 0x99u && party->gold[3] == 0x99u));
        {
            /* fn_11D04 receipt layout for the dagger (412):
               WEIGHT:/1.1, DAMAGE:/3, VALUE: at y120..144. */
            static const struct {
                const char *text;
                unsigned int y;
                uint8_t color;
            } expect_lines[5] = {
                {"WEIGHT:", 120u, 0x8Au}, {"1.1", 126u, 0x0Fu},
                {"DAMAGE:", 132u, 0x8Au}, {"3", 138u, 0x0Fu},
                {"VALUE:", 144u, 0x8Au},
            };

            for (unsigned int li = 0u; li < 5u; li++) {
                yt2_surface want;
                unsigned int diff = 0u;

                CHECK(yt2_surface_init(&want, 320u, 200u) ==
                      YT2_STATUS_OK);
                memset(want.pixels, 0, (size_t)want.height * want.stride);
                yt2_text_draw(&want, 240, (int)expect_lines[li].y,
                              expect_lines[li].text,
                              expect_lines[li].color);
                for (unsigned int r = 0u; r < 6u; r++) {
                    for (unsigned int c = 0u; c < 60u; c++) {
                        uint8_t got = fix.combat.surface->pixels
                            [(expect_lines[li].y + r) *
                                 fix.combat.surface->stride +
                             240u + c];
                        uint8_t exp = want.pixels
                            [(expect_lines[li].y + r) * want.stride +
                             240u + c];

                        if ((got == expect_lines[li].color) !=
                            (exp == expect_lines[li].color)) {
                            diff++;
                        }
                    }
                }
                CHECK(diff == 0u);
                yt2_surface_free(&want);
            }
        }
        /* Sell-back: gold returns; the stock slot was never
           cleared by the take, so it still holds the dagger. */
        CHECK(yt2_combat_click(&fix.combat, 249, 168, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(fix.combat.chest_staging[0].id == 412u);
        CHECK(party->gold[2] == 0x99u && party->gold[3] == 0x99u);
        test_formal_free(&fix);
    }

    /* Chest bit-8 quick dismiss (loc_07627): quiet close, no
       SFX 6, quick item and staging untouched. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        unsigned int sfx0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->pool[0].id = 8u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 8u;
        fix.combat.quick_access[0].count = 1u;
        fix.combat.chest_open = 1;
        fix.combat.chest_messages = 1u;
        sfx0 = yt2_combat_sfx_count(&fix.combat);
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_open == 0);
        CHECK(yt2_combat_sfx_count(&fix.combat) == sfx0);
        CHECK(party->pool[0].id == 8u);
        CHECK(fix.combat.quick_access[0].id == 8u);
        CHECK(fix.combat.chest_messages == 0u);
        test_formal_free(&fix);
    }
    /* Volley shade staging (sub_12C93): group bit 2 shades the
       missile pic through obj+0x78 bytes; damage still lands. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_room_object *obj;
        unsigned int before[4];
        unsigned int lost = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->facing = 0x8000u;
        for (unsigned int i = 0u; i < 4u; i++) {
            unsigned int slot = party->assigned[i];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                before[i] = 0u;
                continue;
            }
            party->roster[slot - 1u].current.combat.absorption = 0u;
            before[i] =
                party->roster[slot - 1u].current.combat.hit_points;
        }
        obj = &fix.room.objects[0];
        memset(obj, 0, sizeof(*obj));
        obj->id = 10u;
        obj->x = party->x;
        obj->y = (uint16_t)(party->y - 3u);
        obj->flags = 1u;
        obj->flags2 = 0x1800u;
        obj->group = 2u; /* missile shade on */
        obj->missile_shade[0] = 0x19u;
        obj->hp = 100u;
        obj->hp_max = 100u;
        obj->range60 = 12u;
        obj->missile_atk = 100u;
        obj->missile_dmg = 10u;
        obj->missile_sfx = 9u;
        obj->missile_fx = 2u;
        fix.room.f5062 |= 0x10u;
        CHECK(yt2_combat_explore_volley(&fix.combat, test_present_count,
                                        &frames) == YT2_STATUS_OK);
        for (unsigned int i = 0u; i < 4u; i++) {
            unsigned int slot = party->assigned[i];

            if (slot == 0u || slot > YT2_ROSTER_SLOTS) {
                continue;
            }
            lost += before[i] -
                    party->roster[slot - 1u].current.combat.hit_points;
        }
        CHECK(lost == 10u);
        CHECK(frames > 0u);
        test_formal_free(&fix);
    }

    /* General camp (fn_0E7B2): eligibility gates, a full ZZZ rest
       (8 hourly turns -> +0x1E0 clock, food heal), and a monster
       interrupt on the first hour. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        unsigned int fit = 0u;
        unsigned int eaten = 0u;
        uint16_t scene0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        party->transfer_flags |= 2u;
        CHECK(!yt2_room_camp_allowed(&fix.room));
        party->transfer_flags &= (uint16_t)~2u;
        fix.room.view[46].object = 0x45u;
        CHECK(!yt2_room_camp_allowed(&fix.room));
        fix.room.view[46].object = 0u;
        CHECK(yt2_room_camp_allowed(&fix.room));
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        for (unsigned int i = 0u; i < 4u; i++) {
            unsigned int slot = party->assigned[i];

            if (slot != 0u && slot <= YT2_ROSTER_SLOTS &&
                (party->roster[slot - 1u].status & 0x1C40u) == 0u) {
                fit++;
            }
        }
        /* One pool stack of id 54 (non-stackable): a single eat clears
           the cell outright (fn_179C4), so at most one food unit. */
        eaten = fit > 0u ? 1u : 0u;
        party->pool[0].id = 54u;
        party->pool[0].count = 4u;
        party->roster[0].current.combat.hit_points = 1u;
        party->roster[0].maximum.combat.hit_points = 100u;
        scene0 = party->scene;
        CHECK(yt2_combat_key(&fix.combat, 'R', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(party->scene == (uint16_t)(scene0 + 0x1E0u) ||
              party->scene == (uint16_t)(scene0 + 0x1E0u - 0x5A0u));
        /* Campfire paint + fade presents ride along; level restored. */
        CHECK(frames > 8u);
        CHECK(fix.room.fade_level == 63);
        if (eaten == 1u) {
            unsigned int percent = 100u / fit;
            unsigned int hp = (100u * percent + 50u) / 100u + 1u;

            if (hp > 100u) {
                hp = 100u;
            }
            CHECK(party->roster[0].current.combat.hit_points == hp);
            CHECK(party->pool[0].id == 0u);
            CHECK(party->pool[0].count == 0u);
        } else {
            CHECK(party->pool[0].count == 4u);
        }
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_room_object *obj;
        uint16_t scene0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 10u;
        obj->x = party->x;
        obj->y = (uint16_t)(party->y + 2u);
        obj->flags = 1u;
        obj->hp = 100u;
        obj->hp_max = 100u;
        obj->cull = 0x001Au;
        scene0 = party->scene;
        CHECK(yt2_combat_key(&fix.combat, 'R', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK((fix.room.f5064 & 0x1000u) != 0u);
        /* One full hour passes; the second turn engages. */
        CHECK(party->scene == (uint16_t)(scene0 + 0x3Cu));
        test_formal_free(&fix);
    }

    /* Bolt flight (loc_1CF64): band hit through the solver,
       clean miss, and the 0x400 area burst.  YENDOR casting 69
       vs defense 9: margin 60 always lands; SLING SHOT (w84 8)
       deals (8*60+50)/100 = 5, SHRAPNEL (w84 35) deals 21. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 10u;
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.room.view[0x2Eu].flags |= YT2_ROOM_CELL_OBJECT;
        fix.room.view[0x2Eu].misc = 10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 3u; /* SLING SHOT */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(obj->hp == 1995u);
        CHECK(obj->clip == 0u); /* consumed by draw */
        CHECK(frames > 0u);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 99u; /* no view stamp references this id: clean miss */
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 3u;
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(obj->hp == 2000u);
        CHECK(frames > 0u);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;
        unsigned int spider_hp;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 10u;
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.room.view[0x2Eu].flags |= YT2_ROOM_CELL_OBJECT;
        fix.room.view[0x2Eu].misc = 10u;
        spider_hp = fix.room.near_objects[1].hp;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 24u; /* SHRAPNEL */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        /* Ballot strikes (loc_1D217): hit band 0x2E -> row
           {2A,2D,30}; the obj is referenced by two ballot columns
           (2D,2E), each taking solver (21) + sub_1DA62 second
           application (21) = 84 total; the off-column engaged
           spider is untouched. */
        /* Post-ballot strikes (loc_1D2B1 tail): word20 SFX 60 once,
           five strike presents (frames 10 -> 15). */
        {
            unsigned int sfx60 = 0u;

            for (unsigned int si2 = 0u;
                 si2 < yt2_combat_sfx_count(&fix.combat); si2++) {
                if (yt2_combat_sfx_at(&fix.combat, si2) == 60u) {
                    sfx60++;
                }
            }
            CHECK(sfx60 == 1u);
        }
        CHECK(frames == 15u);
        CHECK(obj->hp == 1916u);
        CHECK(fix.room.near_objects[1].hp == spider_hp);
        test_formal_free(&fix);
    }

    /* Door bump (loc_01236): pending flag paints the fn_0784D
       lock info for the facing door; no door ahead stays silent
       but still consumes the flag. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        unsigned int lines;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 167u;
        party->y = 35u;
        party->facing = YT2_ROOM_FACING_NORTH;
        fix.room.bump_door_pending = 1u;
        CHECK(yt2_combat_door_bump(&fix.combat, test_present_count,
                                   &frames) == YT2_STATUS_OK);
        CHECK(fix.room.bump_door_pending == 0u);
        CHECK(fix.combat.chest_side_panel_lines > 0u);
        CHECK((fix.room.f505e & 0x100u) != 0u);
        party->facing = YT2_ROOM_FACING_SOUTH;
        lines = fix.combat.chest_side_panel_lines;
        fix.room.bump_door_pending = 1u;
        CHECK(yt2_combat_door_bump(&fix.combat, test_present_count,
                                   &frames) == YT2_STATUS_OK);
        CHECK(fix.room.bump_door_pending == 0u);
        CHECK(fix.combat.chest_side_panel_lines == lines);
        test_formal_free(&fix);
    }

    /* Step-cell drain (fn_09F1C arms): fabricated room requests
       stage and apply through the damage pipeline exactly as the
       asm loops do. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_character *hero;
        unsigned int hp0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        hero = &party->roster[0];
        /* Default arm: effect 2 rolled HP damage on the hero. */
        hp0 = hero->current.combat.hit_points;
        fix.room.cell_kind = 3u;
        fix.room.cell_effect = 2u;
        fix.room.cell_w2 = 17u;
        fix.room.cell_w3 = 0u;
        fix.room.cell_pending = 1u;
        yt2_combat_cell_drain(&fix.combat, test_present_count, &frames);
        CHECK(fix.room.cell_pending == 0u);
        CHECK(hero->current.combat.hit_points < hp0);
        /* Deadened members skip the staging entirely. */
        hero->status |= 0x40u;
        party->roster[5].status |= 0x40u;
        hp0 = hero->current.combat.hit_points;
        fix.room.cell_kind = 3u;
        fix.room.cell_effect = 2u;
        fix.room.cell_w2 = 17u;
        fix.room.cell_w3 = 0u;
        fix.room.cell_pending = 1u;
        yt2_combat_cell_drain(&fix.combat, test_present_count, &frames);
        CHECK(hero->current.combat.hit_points == hp0);
        hero->status &= (uint16_t)~0x40u;
        party->roster[5].status &= (uint16_t)~0x40u;
        /* First-only purse arm: effect 15 drains BCD (w2,w3) once
           from the shared purse, not per member. */
        party->gold[2] = 0x01u;
        party->gold[3] = 0x00u;
        fix.room.cell_kind = 1u;
        fix.room.cell_effect = 15u;
        fix.room.cell_w2 = 0u;
        fix.room.cell_w3 = 0x50u; /* BCD 50 */
        fix.room.cell_pending = 1u;
        yt2_combat_cell_drain(&fix.combat, test_present_count, &frames);
        CHECK(party->gold[2] == 0u);
        CHECK(party->gold[3] == 0x50u);
        /* Equip arm (effect 1 strip): the amount item's def weight
           leaves the hero's carried weight. */
        hero->equipment[2].id = 418u; /* missile-class 0 (accept) */
        hero->carried_weight = 100u;
        fix.room.cell_kind = 2u;
        fix.room.cell_effect = 1u;
        fix.room.cell_w2 = 0x142u;
        fix.room.cell_w3 = 0u;
        fix.room.cell_pending = 1u;
        yt2_combat_cell_drain(&fix.combat, test_present_count, &frames);
        CHECK(fix.room.cell_pending == 0u);
        {
            const uint8_t *def418 = yt2_item_def(fix.combat.items, 418u);

            CHECK(def418 != NULL);
            CHECK(hero->carried_weight ==
                  100u - (def418[10] | ((unsigned int)def418[11] << 8)));
            /* Staging zeroes the addressed word (0x142 equipment). */
            CHECK(hero->equipment[2].id == 0u);
        }
        test_formal_free(&fix);
    }

    /* Idle effects (fn_0A14B): 40-call cadence legs stage effect 2
       (HP by status 2000h/4000h/8000h) then effect 14 (MP by
       80h/100h/200h); the transfer-bit alt leg stages effect 2
       by survival thresholds on every gated call. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_character *hero;
        unsigned int hp0;
        unsigned int mp0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        hero = &party->roster[0];
        hero->current.combat.magic_points = 50u;
        /* Gate off: nothing fires, counter untouched. */
        party->idle_counter = 0x27;
        hero->status |= 0x2000u;
        hp0 = hero->current.combat.hit_points;
        yt2_combat_idle_effects(&fix.combat, test_present_count, &frames);
        CHECK(hero->current.combat.hit_points == hp0);
        CHECK(party->idle_counter == 0x27);
        /* Cadence fires at 40: HP -12, counter resets to 1. */
        fix.room.f505e |= 0x0800u;
        yt2_combat_idle_effects(&fix.combat, test_present_count, &frames);
        CHECK(hero->current.combat.hit_points == hp0 - 12u);
        CHECK(party->idle_counter == 1);
        /* Below cadence: inc only. */
        hp0 = hero->current.combat.hit_points;
        yt2_combat_idle_effects(&fix.combat, test_present_count, &frames);
        CHECK(hero->current.combat.hit_points == hp0);
        CHECK(party->idle_counter == 2);
        /* Effect-14 leg at cadence: MP -16 for status 80h. */
        hero->status &= (uint16_t)~0x2000u;
        hero->status |= 0x80u;
        party->idle_counter = 0x27;
        mp0 = hero->current.combat.magic_points;
        yt2_combat_idle_effects(&fix.combat, test_present_count, &frames);
        CHECK(hero->current.combat.magic_points == mp0 - 16u);
        /* Alt leg: transfer bit 1, survival 20 -> HP -12 now. */
        hero->status &= (uint16_t)~0x80u;
        party->transfer_flags |= 2u;
        party->idle_alt = 0;
        party->idle_counter = 0;
        hero->current.skills.survival = 20u;
        hero->current.combat.hit_points = 50u;
        hp0 = hero->current.combat.hit_points;
        yt2_combat_idle_effects(&fix.combat, test_present_count, &frames);
        CHECK(party->idle_alt == 1);
        CHECK(hero->current.combat.hit_points == hp0 - 12u);
        test_formal_free(&fix);
    }

    /* Pay gate (sub_0C8CF): a flags&0x2000 type-1 record charges
       the header BCD cost (gold) before apply; insufficient gold
       paints the error line and applies nothing. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_dialogue *dialogue;
        size_t at;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        dialogue = &fix.combat.dialogue;
        dialogue->keyword_start = 15u;
        dialogue->keyword_count = 100u;
        dialogue->visible[0] = 2u;
        dialogue->visible_count = 1u;
        dialogue->current = 2u;
        dialogue->state = YT2_DIALOGUE_MENU;
        dialogue->challenge_cost[0] = 0u;
        dialogue->challenge_cost[1] = 0u;
        dialogue->challenge_cost[2] = 0x50u;
        dialogue->challenge_cost[3] = 0u;
        at = (size_t)YT2_WORLD_DIALOGUE_KEYWORD_OFFSET +
             (15u + 2u - 1u) * (size_t)YT2_WORLD_DIALOGUE_KEYWORD_SIZE;
        fix.world.bytes[at + 0x0Fu] |= 0x20u; /* flags | 0x2000 */
        fix.world.bytes[at + 0x10u] = 1u;    /* type 1 (gold) */
        fix.world.bytes[at + 0x11u] = 0u;
        fix.combat.dialogue_open = 1;
        party->gold[2] = 0x99u;
        party->gold[3] = 0x99u;
        CHECK(yt2_combat_key(&fix.combat, '1', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(dialogue->pay_error_text[0] == '\0');
        CHECK(party->gold[2] == 0x49u && party->gold[3] == 0x99u);
        /* Insufficient gold: error line, purse untouched. */
        dialogue->state = YT2_DIALOGUE_MENU;
        dialogue->visible[0] = 2u;
        dialogue->visible_count = 1u;
        fix.combat.dialogue_open = 1;
        party->gold[2] = 0x01u;
        party->gold[3] = 0x00u;
        CHECK(yt2_combat_key(&fix.combat, '1', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(strcmp(dialogue->pay_error_text,
                     "YOU DON'T HAVE ENOUGH GOLD.") == 0);
        CHECK(party->gold[2] == 0x01u && party->gold[3] == 0x00u);
        test_formal_free(&fix);
    }

    /* Keyring use via pack right-press (fn_19CD2): BRONZE DOOR KEY
       (0x29, row0 0x4050) matches the locked door at (167,34)
       (words0 0x4001, hi byte 0x40) through the row0&0x40 direct
       branch; the door at (173,42) (words0 0x0041, hi byte 0)
       only reports lock info. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 167u;
        party->y = 35u;
        party->facing = 0x8000u;
        party->keyring_bits = 0x0040u;
        /* B1 pack right-press diverts row&0x10 (loc_08ABE); the
           keyring fires via quick-access right-click (fn_1789B). */
        party->pool[0].id = 0x29u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x29u;
        fix.combat.quick_access[0].count = 1u;
        party->explore_flags |= 0x1000u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        /* fn_199A8 target wait: name painted, door still locked
           until the viewport click resolves it. */
        CHECK(fix.combat.password_target_open);
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET + 0x4Cu] & 0x20u) ==
              0u);
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.password_target_open);
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET + 0x4Cu] & 0x20u) !=
              0u);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->x = 173u;
        party->y = 43u;
        party->facing = 0x8000u;
        party->keyring_bits = 0u;
        /* B1 pack right-press diverts row&0x10 (loc_08ABE); the
           keyring fires via quick-access right-click (fn_1789B). */
        party->pool[0].id = 0x29u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x29u;
        fix.combat.quick_access[0].count = 1u;
        party->explore_flags |= 0x1000u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.password_target_open);
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.password_target_open);
        /* Door (173,42) bit_index 0x264: byte +0x4C mask 0x08. */
        CHECK((fix.save.bytes[YT2_SAVE_WORLD_TABLE_OFFSET + 0x4Cu] & 0x08u) ==
              0u);
        test_formal_free(&fix);
    }

    /* Specials (fn_1B3D6): scout viewpoint, potion cell gate,
       patience gate, +5000 nuore, combine.  Driven via quick-access
       right-click (fn_1789B -> fn_19B42 tail). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        /* Scout (595=0x253): viewpoint jumps, next key restores. */
        party->pool[0].id = 0x253u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x253u;
        fix.combat.quick_access[0].count = 1u;
        party->x = 161u;
        party->y = 31u;
        party->facing = 0x4000u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.scout_active);
        CHECK(party->x == 0x154u && party->y == 0x63u);
        CHECK(party->facing == 0x8000u);
        CHECK(yt2_combat_key(&fix.combat, 'x', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(!fix.combat.scout_active);
        CHECK(party->x == 161u && party->y == 31u);
        CHECK(party->facing == 0x4000u);
        /* Patience (0x246 without quest 177): item kept. */
        party->pool[0].id = 0x246u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x246u;
        fix.combat.quick_access[0].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 0x246u);
        /* With quest 177: +5000 nuore, consumed. */
        yt2_party_quest_set(party, 177u);
        party->nuore[0] = party->nuore[1] = party->nuore[2] =
            party->nuore[3] = 0u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 0u);
        CHECK(party->nuore[2] == 0x50u && party->nuore[3] == 0u);
        /* Combine (0x2C8): missing parts refuse, complete set
           consumes all and carries 0x258. */
        party->pool[0].id = 0x2C8u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x2C8u;
        fix.combat.quick_access[0].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 0x2C8u);
        party->pool[1].id = 0x254u;
        party->pool[1].count = 1u;
        party->pool[2].id = 0x255u;
        party->pool[2].count = 1u;
        party->pool[3].id = 0x256u;
        party->pool[3].count = 1u;
        party->pool[4].id = 0x257u;
        party->pool[4].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 0u && party->pool[1].id == 0u);
        CHECK(fix.combat.chest_carried == 0x258u);
        /* Potion 0x258 cell gate: wrong cell refuses, right cell
           consumes and sets quest 72. */
        fix.combat.chest_carried = 0u;
        party->pool[0].id = 0x258u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x258u;
        fix.combat.quick_access[0].count = 1u;
        party->x = 161u;
        party->y = 31u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 0x258u);
        party->x = 0x68u;
        party->y = 0x6Eu;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(party->pool[0].id == 0u);
        CHECK(yt2_party_quest_test(party, 72u));
        test_formal_free(&fix);
    }

    /* Spell items (fn_1DC94): dialog-32 pick (680 -> spell 6)
       opens USE/LEARN; learn sets the spellbook bit, use casts
       the ward spell free (no cost leg), both consume.  Driven
       via quick-access right-click (fn_1789B usable gate). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->pool[0].id = 680u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 680u;
        fix.combat.quick_access[0].count = 1u;
        party->roster[0].current.combat.magic_points = 50u;
        /* Spell 6 LEARN eligibility (sub_1DDE1): w9a&3F=0x36 status
           overlap and level >= req 3 required. */
        party->roster[0].level = 5u;
        party->roster[0].status |= 0x10u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.spell_choice_open);
        CHECK(yt2_combat_click(&fix.combat, 250, 134, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.spell_choice_open);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(yt2_combat_click(&fix.combat, 24, 163, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.dialogue_picker_open);
        CHECK((party->roster[0].spellbook[0] & 0x0400u) != 0u);
        CHECK(party->pool[0].id == 0u);
        /* USE path: ward timer slot 3 (w80=3) set to 15, MP kept. */
        party->pool[0].id = 680u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 680u;
        fix.combat.quick_access[0].count = 1u;
        party->ward_timers[2] = 0u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.spell_choice_open);
        CHECK(yt2_combat_click(&fix.combat, 250, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.spell_choice_open);
        CHECK(party->ward_timers[2] == 15u);
        CHECK(party->roster[0].current.combat.magic_points == 50u);
        CHECK(party->pool[0].id == 0u);
        test_formal_free(&fix);
    }

    /* LEARN grey-out (sub_1DDE1): a member who already knows the
       spell is marked (overlay 8000h); picking him buzzes and the
       item is kept; cancel clears the mark (sub_1DE24). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->pool[0].id = 680u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 680u;
        fix.combat.quick_access[0].count = 1u;
        party->roster[0].level = 5u;
        party->roster[0].status |= 0x10u;
        party->roster[0].spellbook[0] |= 0x0400u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.spell_choice_open);
        CHECK(yt2_combat_click(&fix.combat, 250, 134, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK((party->roster[0].overlay & 0x8000u) != 0u);
        CHECK(yt2_combat_click(&fix.combat, 24, 163, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(party->pool[0].id == 680u);
        CHECK(yt2_combat_key(&fix.combat, 0x1Bu, test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(!fix.combat.dialogue_picker_open);
        CHECK((party->roster[0].overlay & 0x8000u) == 0u);
        test_formal_free(&fix);
    }

    /* Lore (fn_1BBF0): Paundor's diary (635 -> record 1 @
       0x15211C, family 0x4000) opens at 78 lines and pages. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->pool[0].id = 635u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 635u;
        fix.combat.quick_access[0].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.lore_open);
        CHECK(fix.combat.lore_off == 0x15211Cu);
        CHECK(fix.combat.lore_lines == 78u);
        /* loc_1BC40 writes the backdrop origin unconditionally. */
        CHECK(fix.combat.lore_pic_x == 15u);
        CHECK(fix.combat.lore_pic_y == 23u);
        CHECK(yt2_combat_key(&fix.combat, 'x', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.lore_pos == 26u);
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 1,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.lore_open);
        test_formal_free(&fix);
    }

    /* Thrown potion (fn_1AFF2 &1, item 25 GOLD): target wait, then
       the sub_0DCDB gate roll stages fixed 60 damage on the formal
       target; the unit is consumed before staging. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        uint16_t hp0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->pool[0].id = 25u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 25u;
        fix.combat.quick_access[0].count = 1u;
        for (;;) {
            uint16_t seed = fix.room.rng_seed;
            uint16_t probe = seed;

            if (yt2_create_rand(&probe, fix.room.time_word, 100u) <=
                0x55u) {
                break;
            }
            fix.room.rng_seed = (uint16_t)(seed + 1u);
        }
        hp0 = fix.room.near_objects[1].hp;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.password_target_open);
        CHECK(fix.combat.password_target_kind == 2);
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.password_target_open);
        CHECK(fix.room.near_objects[1].hp == (uint16_t)(hp0 - 60u));
        CHECK(party->pool[0].id == 0u);
        test_formal_free(&fix);
    }

    /* Potion oil-on-miss (loc_0D97B): item 576 glancing off a
       terrain band splashes the clicked monster (SFX 8 + ten
       strikes, no damage); the flask is consumed. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;
        unsigned int sfx8 = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 10u;
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.room.view[20].flags |= YT2_ROOM_CELL_OBJECT;
        fix.room.view[20].misc = 10u;
        fix.room.view[0x2Eu].terrain = 14u; /* band code 1 (glance) */
        fix.room.party->pool[0].id = 0x240u;
        fix.room.party->pool[0].count = 1u;
        fix.combat.password_target_open = 1;
        fix.combat.password_target_kind = 2u;
        fix.combat.password_target_item = 0x240u;
        CHECK(yt2_combat_click(&fix.combat, 172, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.room.party->pool[0].id == 0u);
        CHECK(obj->hp == 2000u);
        for (unsigned int i = 0u; i < yt2_combat_sfx_count(&fix.combat); i++) {
            if (yt2_combat_sfx_at(&fix.combat, i) == 8u) {
                sfx8++;
            }
        }
        CHECK(sfx8 >= 1u);
        CHECK(frames >= 10u);
        test_formal_free(&fix);
    }

    /* Pack sell preview + journal undo (loc_08827/loc_08C97):
       press shows the fn_11D04 VALUE receipt with gold unchanged;
       SPACE sells (journal set, panel wiped); ESC restores. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        yt2_dialogue_keyword keyword;
        unsigned int sell_current = 0u;
        uint32_t price = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        fix.combat.dialogue.keyword_start = 0u;
        fix.combat.dialogue.keyword_count = 4000u;
        for (unsigned int idx = 1u; idx < 4000u; idx++) {
            if (yt2_dialogue_keyword_at(fix.world.bytes, fix.world.size,
                                        &fix.combat.dialogue, idx,
                                        &keyword) == YT2_STATUS_OK &&
                (keyword.type & 0x8000u) != 0u) {
                sell_current = idx;
                break;
            }
        }
        CHECK(sell_current != 0u);
        fix.combat.dialogue_pack_mode = 0x10u;
        fix.room.f5060 |= 0x10u;
        party->roster[0].pack[0].id = 412u;
        party->roster[0].pack[0].count = 1u;
        party->gold[0] = 0u;
        party->gold[1] = 0u;
        party->gold[2] = 0u;
        party->gold[3] = 0u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 412u);
        /* Gold untouched by the preview. */
        CHECK(party->gold[2] == 0u && party->gold[3] == 0u);
        fix.combat.dialogue_open = 1;
        fix.combat.dialogue.current = sell_current;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 0u);
        CHECK(fix.combat.sell_journal_valid);
        {
            yt2_character *opener = NULL;
            const uint8_t *def = NULL;

            if (party->active[0] != 0u &&
                party->active[0] <= YT2_ROSTER_SLOTS) {
                opener = &party->roster[party->active[0] - 1u];
            }
            def = yt2_item_def(&fix.items, 412u);
            CHECK(def != NULL);
            price = yt2_dialogue_sell_price(opener, def);
        }
        CHECK(price > 0u);
        CHECK(fix.combat.sell_journal_price == price);
        /* ESC undo: carried trio and gold restored. */
        CHECK(yt2_combat_key(&fix.combat, 0x1Bu, test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 412u);
        CHECK(fix.combat.chest_carried_count == 1u);
        CHECK(!fix.combat.sell_journal_valid);
        CHECK(party->gold[2] == 0u && party->gold[3] == 0u);
        test_formal_free(&fix);
    }

    /* Pack repair wear-word swap (sub_09206): press preview stages
       the COST from def(carried_count); SPACEBAR deducts it, swaps
       carried id := count word, count := 0, and restages the
       receipt for the repaired item. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        const uint8_t *base_def;
        uint32_t base_price = 0u;
        uint32_t cost;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        fix.combat.dialogue_pack_mode = 4u;
        fix.combat.dialogue.price_multiplier = 100u;
        fix.room.f5060 |= 0x04u;
        party->roster[0].pack[0].id = 529u; /* BROKEN (repairable) */
        party->roster[0].pack[0].count = 530u; /* pristine subtype (eligible) */
        party->gold[2] = 0x99u;
        party->gold[3] = 0x99u;
        base_def = yt2_item_def(&fix.items, 530u);
        CHECK(base_def != NULL);
        for (unsigned int i = 0u; i < 4u; i++) {
            base_price = base_price * 100u +
                         (uint32_t)(base_def[4u + i] >> 4) * 10u +
                         (uint32_t)(base_def[4u + i] & 15u);
        }
        cost = (base_price * 100u + 50u) / 100u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_carried == 529u);
        CHECK(fix.combat.chest_carried_count == 530u);
        /* Preview only: gold untouched. */
        CHECK(party->gold[2] == 0x99u && party->gold[3] == 0x99u);
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        /* Swap landed and the restaged receipt painted. */
        CHECK(fix.combat.chest_carried == 530u);
        CHECK(fix.combat.chest_carried_count == 0u);
        {
            /* Restaged receipt: COST label + zeroed amount. */
            char amount[16];
            struct {
                const char *text;
                unsigned int y;
                uint8_t color;
            } expect_lines[2];

            /* fn_0CD82 count-0 restage leaves the staged price
               zeroed: the receipt's COST amount reads 0 (B1). */
            snprintf(amount, sizeof(amount), "0");
            expect_lines[0].text = "COST:";
            expect_lines[0].y = 144u;
            expect_lines[0].color = 0x8Au;
            expect_lines[1].text = amount;
            expect_lines[1].y = 150u;
            expect_lines[1].color = 0x0Fu;

            for (unsigned int li = 0u; li < 2u; li++) {
                yt2_surface want;
                unsigned int diff = 0u;

                CHECK(yt2_surface_init(&want, 320u, 200u) ==
                      YT2_STATUS_OK);
                memset(want.pixels, 0, (size_t)want.height * want.stride);
                yt2_text_draw(&want, 240, (int)expect_lines[li].y,
                              expect_lines[li].text,
                              expect_lines[li].color);
                for (unsigned int r = 0u; r < 6u; r++) {
                    for (unsigned int c = 0u; c < 60u; c++) {
                        uint8_t got = fix.combat.surface->pixels
                            [(expect_lines[li].y + r) *
                                 fix.combat.surface->stride +
                             240u + c];
                        uint8_t exp = want.pixels
                            [(expect_lines[li].y + r) * want.stride +
                             240u + c];

                        if ((got == expect_lines[li].color) !=
                            (exp == expect_lines[li].color)) {
                            diff++;
                        }
                    }
                }
                CHECK(diff == 0u);
                yt2_surface_free(&want);
            }
        }
        {
            uint32_t gold_now = 0u;

            for (unsigned int i = 0u; i < 4u; i++) {
                gold_now = gold_now * 100u +
                           (uint32_t)(party->gold[i] >> 4) * 10u +
                           (uint32_t)(party->gold[i] & 15u);
            }
            CHECK(gold_now == 9999u - cost);
        }
        test_formal_free(&fix);
    }

    /* Brown Potion temple exchange (loc_1B124): member pick,
       chemistry 100 -> divisor 4; dialog-23 row y120 converts ore
       (pay min(100,50)=50, receive 12 nuore) and consumes. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].pack[0].id = 28u;
        party->roster[0].pack[0].count = 1u;
        party->roster[0].current.skills.chemistry = 100u;
        party->ore[2] = 0u;
        party->ore[3] = 0x50u;
        party->nuore[2] = 0u;
        party->nuore[3] = 0u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 10, 10, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(fix.combat.picker_temple);
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(fix.combat.temple_choice_open);
        CHECK(yt2_combat_click(&fix.combat, 260, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.temple_choice_open);
        CHECK(party->ore[3] == 0u && party->nuore[3] == 0x12u);
        CHECK(party->roster[0].pack[0].id == 0u);
        test_formal_free(&fix);
    }

    /* Weapon use (fn_1C64A): broken weapon (529) picks a member,
       tier-16 repair always lands in the repaired band. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->roster[0].current.skills.repair = 0x60u;
        party->pool[0].id = 529u;
        party->pool[0].count = 412u; /* pristine subtype word */
        fix.combat.quick_access[0].id = 529u;
        fix.combat.quick_access[0].count = 412u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(fix.combat.picker_weapon_item_id == 529u);
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(!fix.combat.dialogue_picker_open);
        CHECK(fix.combat.weapon_saved_member == 1u);
        /* Repaired (fn_179C4 8000h arm): slot becomes the pristine
           subtype in place, count cleared — not consumed. */
        CHECK(party->pool[0].id == 412u);
        CHECK(party->pool[0].count == 0u);
        test_formal_free(&fix);
    }

    /* Hourglass (fn_18709): explore receipt paints, formal buzzes. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        unsigned int sfx0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->scene = 13u * 60u + 5u;
        party->day = 17u;
        party->month = 6u;
        party->year = 519u;
        party->pool[0].id = 7u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 7u;
        fix.combat.quick_access[0].count = 1u;
        /* Quick-usable gate needs def&0x100 or weapon arms; the
           hourglass fires from the T key instead. */
        CHECK(yt2_combat_key(&fix.combat, 'T', test_present_count,
                             &frames) == YT2_STATUS_OK);
        {
            int found = 0;

            for (unsigned int r = 0u; r < 12u && !found; r++) {
                for (unsigned int c = 0u; c < 72u; c++) {
                    if (fix.combat.surface->pixels
                            [(96u + r) * fix.combat.surface->stride +
                             240u + c] == 0x0Fu) {
                        found = 1;
                        break;
                    }
                }
            }
            CHECK(found);
        }
        {
            /* Date line is MM/DD/YYYY (v_94ED then v_94EB): the
               (240,102) row must match "06/17/0519" pixel-equal. */
            yt2_surface expect;
            unsigned int diff = 0u;

            CHECK(yt2_surface_init(&expect, 320u, 200u) == YT2_STATUS_OK);
            yt2_text_draw(&expect, 240, 102, "06/17/0519", 0x0Fu);
            for (unsigned int r = 0u; r < 6u; r++) {
                for (unsigned int c = 0u; c < 60u; c++) {
                    uint8_t got = fix.combat.surface->pixels
                        [(102u + r) * fix.combat.surface->stride +
                         240u + c];
                    uint8_t want = expect.pixels
                        [(102u + r) * expect.stride + 240u + c];

                    /* Transparent text: compare glyph masks, not
                       the different panel backgrounds. */
                    if (((got == 0x0Fu) != (want == 0x0Fu))) {
                        diff++;
                    }
                }
            }
            CHECK(diff == 0u);
            yt2_surface_free(&expect);
        }
        CHECK(party->pool[0].id == 7u);
        sfx0 = yt2_combat_sfx_count(&fix.combat);
        fix.room.f5064 |= 0x1000u;
        /* Formal keyboard 'T' repolls silently (loc_06552); the
           loc_19C34 buzz is the item-use path only. */
        CHECK(yt2_combat_key(&fix.combat, 'T', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_sfx_count(&fix.combat) == sfx0);
        test_formal_free(&fix);
    }

    /* Ground drop (fn_0A444): viewport click with a carried item
       opens dialog 4; YES clears the cursor, NO keeps it. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        fix.combat.chest_cursor = 1u;
        fix.combat.chest_carried = 175u;
        fix.combat.chest_carried_count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.drop_confirm_open);
        CHECK(yt2_combat_click(&fix.combat, 250, 134, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.drop_confirm_open);
        CHECK(fix.combat.chest_carried == 175u);
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.drop_confirm_open);
        CHECK(yt2_combat_click(&fix.combat, 250, 122, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.drop_confirm_open);
        CHECK(fix.combat.chest_cursor == 0u);
        CHECK(fix.combat.chest_carried == 0u);
        test_formal_free(&fix);
    }

    /* 'V' version receipt + 'R' rest key (tbl_KeyDispatch). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;
        unsigned int scene0;
        int found = 0;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        CHECK(yt2_combat_key(&fix.combat, 'V', test_present_count,
                             &frames) == YT2_STATUS_OK);
        for (unsigned int r = 0u; r < 12u && !found; r++) {
            for (unsigned int c = 0u; c < 72u; c++) {
                if (fix.combat.surface->pixels
                        [(96u + r) * fix.combat.surface->stride +
                         240u + c] == 0x8Au) {
                    found = 1;
                    break;
                }
            }
        }
        CHECK(found);
        scene0 = party->scene;
        CHECK(yt2_combat_key(&fix.combat, 'R', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(party->scene != scene0);
        test_formal_free(&fix);
    }

    /* Password door (fn_19A3D): Blank Key (578) targeting at the
       dest-170 entry sets quest word3 bit 0x1000. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->explore_flags |= 0x1000u;
        party->x = 164u;
        party->y = 40u;
        party->facing = 0x2000u;
        party->pool[0].id = 578u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 578u;
        fix.combat.quick_access[0].count = 1u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.password_target_open);
        CHECK(fix.combat.password_target_kind == 1);
        CHECK(yt2_combat_click(&fix.combat, 100, 80, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(!fix.combat.password_target_open);
        CHECK((party->quest_flags[3] & 0x1000u) != 0u);
        test_formal_free(&fix);
    }

    /* flags3 solver tail (loc_1D527): HOLY RAIN (f3&4, w84 80 ->
       -48), TREMOR (f3&2, w84 290 -> -174) and TURBULENT
       ATMOSPHERE (f3&1, w84 450 -> -270) all land on the engaged
       spider through the shared tail. */
    {
        static const struct {
            unsigned int id;
            unsigned int damage;
        } tail_cases[] = {{31u, 48u}, {86u, 174u}, {105u, 270u}};

        for (unsigned int c = 0u; c < 3u; c++) {
            test_formal fix;
            unsigned int frames = 0u;
            unsigned int hp0;

            if (!test_formal_init(&fix)) {
                return test_failures == 0;
            }
            fix.save.party.roster[7].current.combat.magic_points = 100u;
            fix.save.party.ore[0] = 0x10u;
            fix.save.party.nuore[0] = 0x10u;
            if (tail_cases[c].id == 31u) {
                /* HOLY RAIN species gate (w74 13, flags3 0x100). */
                fix.room.near_objects[1].species = 13u;
            }
            hp0 = fix.room.near_objects[1].hp;
            fix.combat.cast_open = 1;
            fix.combat.cast_caster = 4u;
            fix.combat.cast_count = 1u;
            fix.combat.cast_selected = 0u;
            fix.combat.cast_list[0].id = tail_cases[c].id;
            fix.combat.cast_list[0].color = 0x0Fu;
            CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                                 &frames) == YT2_STATUS_OK);
            CHECK(fix.room.near_objects[1].hp == hp0 - tail_cases[c].damage);
            /* Visual pre-tail presents ride along with the hit. */
            CHECK(frames > 10u);
            test_formal_free(&fix);
        }
    }

    /* flags3&8 flight (loc_1D328): SWARM OF INSECTS (w84 110 ->
       -66) hits only on a band monster; clean miss no-ops. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 10u;
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.room.view[0x2Eu].flags |= YT2_ROOM_CELL_OBJECT;
        fix.room.view[0x2Eu].misc = 10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 43u; /* SWARM OF INSECTS */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(obj->hp == 1934u);
        /* 0x31 + hit band + hit present + 3 continuation draws. */
        CHECK(frames >= 6u);
        test_formal_free(&fix);
    }

    /* Region-4 message link (fn_19299): transports page latched,
       row click paints name + remaining uses; exhausted rides and
       the unlatched gate stay silent. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->roster[0].icon_sel = 0xC000u; /* pegasus + eagle */
        party->roster[0].transport[0] = 0u;
        party->roster[0].transport[1] = 2u; /* eagle exhausted */
        fix.room.shade_scene = 0x0200u;      /* day window */
        fix.combat.member_page = 1;
        fix.combat.member_page_member = 1u;
        fix.room.f5062 &= (uint16_t)~0x1000u;
        fix.combat.chest_side_panel_lines = 0u;
        CHECK(yt2_combat_click(&fix.combat, 270, 104, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.chest_side_panel_lines == 0u); /* gate off */
        fix.room.f5062 |= 0x1000u;
        {
            unsigned int before = frames;

            CHECK(yt2_combat_click(&fix.combat, 270, 104, 0,
                                   test_present_count, &frames) ==
                  YT2_STATUS_OK);
            CHECK(frames > before); /* pegasus info painted+presented */
            CHECK(fix.combat.transport_info_open);
            /* ESC dismisses the wait loop; reopen and travel to
               the party's own cell (largest grid, center cell). */
            CHECK(yt2_combat_key(&fix.combat, 0x1Bu, test_present_count,
                                 &frames) == YT2_STATUS_OK);
            CHECK(!fix.combat.transport_info_open);
            CHECK(yt2_combat_click(&fix.combat, 270, 104, 0,
                                   test_present_count, &frames) ==
                  YT2_STATUS_OK);
            CHECK(fix.combat.transport_info_open);
            party->mean_navigation = 0x60u;
            /* Largest tier is 27x17 @(12,8): centre cell (14,9)
               is screen (120,76). */
            CHECK(yt2_combat_click(&fix.combat, 120, 76, 0,
                                   test_present_count, &frames) ==
                  YT2_STATUS_OK);
            CHECK(!fix.combat.transport_info_open);
            CHECK(party->roster[0].transport[0] == 1u);
            CHECK(party->x == 161u && party->y == 31u);
        }
        {
            unsigned int before = frames;

            CHECK(yt2_combat_click(&fix.combat, 270, 110, 0,
                                   test_present_count, &frames) ==
                  YT2_STATUS_OK);
            CHECK(frames == before); /* eagle spent: silent */
        }
        test_formal_free(&fix);
    }

    /* Quick-access right-click use (fn_1789B): potion in quick
       slot 4 opens the drink picker; confirm heals and spends
       the pool unit. */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->pool[0].id = 0x12u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x12u;
        fix.combat.quick_access[0].count = 1u;
        party->explore_flags |= 0x1000u;
        party->roster[0].current.combat.hit_points = 10u;
        party->roster[0].maximum.combat.hit_points = 100u;
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(fix.combat.dialogue_picker_itemuse);
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].current.combat.hit_points == 35u);
        CHECK(party->pool[0].id == 0u);
        CHECK(fix.combat.quick_access[0].id == 0u);
        test_formal_free(&fix);
    }

    /* Formal viewport click repaints (fn_135B2 tail); pack-modal
       quick-grid right-click opens the same drink picker. */
    {
        test_formal fix;
        unsigned int frames = 0u;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        CHECK(yt2_combat_click(&fix.combat, 100, 60, 0,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(frames > 0u);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_party *party;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.room.f5064 &= (uint16_t)~0x1000u;
        party = fix.room.party;
        party->pool[0].id = 0x12u;
        party->pool[0].count = 1u;
        fix.combat.quick_access[0].id = 0x12u;
        fix.combat.quick_access[0].count = 1u;
        party->explore_flags |= 0x1000u;
        party->roster[0].current.combat.hit_points = 10u;
        party->roster[0].maximum.combat.hit_points = 100u;
        CHECK(yt2_combat_key(&fix.combat, 'P', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(yt2_combat_click(&fix.combat, 256, 35, 2,
                               test_present_count, &frames) ==
              YT2_STATUS_OK);
        CHECK(fix.combat.dialogue_picker_open);
        CHECK(yt2_combat_fkey(&fix.combat, 1u, test_present_count,
                              &frames) == YT2_STATUS_OK);
        CHECK(party->roster[0].current.combat.hit_points == 35u);
        test_formal_free(&fix);
    }

    /* Shaded bolt staging (POISON ARROW shade 19 59 C9): flight
       still lands its solver damage exactly (w84 35 -> -21). */
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 10u;
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.room.view[0x2Eu].flags |= YT2_ROOM_CELL_OBJECT;
        fix.room.view[0x2Eu].misc = 10u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 16u; /* POISON ARROW */
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(obj->hp == 1979u);
        CHECK(obj->clip == 0u); /* consumed by draw */
        CHECK(frames > 0u);
        test_formal_free(&fix);
    }
    {
        test_formal fix;
        unsigned int frames = 0u;
        yt2_room_object *obj;

        if (!test_formal_init(&fix)) {
            return test_failures == 0;
        }
        fix.save.party.roster[7].current.combat.magic_points = 100u;
        fix.save.party.ore[0] = 0x10u;
        fix.save.party.nuore[0] = 0x10u;
        CHECK(yt2_room_relocate(&fix.room) == YT2_STATUS_OK);
        memset(fix.room.objects, 0, sizeof(fix.room.objects));
        obj = &fix.room.objects[0];
        obj->id = 99u;
        obj->hp = 2000u;
        obj->hp_max = 2000u;
        obj->defense = 9u;
        fix.combat.cast_open = 1;
        fix.combat.cast_caster = 4u;
        fix.combat.cast_count = 1u;
        fix.combat.cast_selected = 0u;
        fix.combat.cast_list[0].id = 43u;
        fix.combat.cast_list[0].color = 0x0Fu;
        CHECK(yt2_combat_key(&fix.combat, ' ', test_present_count,
                             &frames) == YT2_STATUS_OK);
        CHECK(obj->hp == 2000u);
        test_formal_free(&fix);
    }
    return test_failures == 0;
}
