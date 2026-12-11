#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "yt2/mapview.h"
#include "yt2/palette.h"
#include "yt2/party.h"
#include "yt2/pictures.h"
#include "yt2/room.h"
#include "yt2/savefile.h"
#include "yt2/status.h"
#include "yt2/surface.h"
#include "yt2/world.h"

/* M5 room checkpoint (B1 frame 1743, tick 4165): the oracle frame carries
   the mouse cursor at (115,162); the pinned hash zeroes that 9x16 box
   first, because the cursor is client-side in B2. */
#define ROOM_CURSOR_X 115u
#define ROOM_CURSOR_Y 162u
#define ROOM_CURSOR_W 9u
#define ROOM_CURSOR_H 16u
#define ROOM_FRAME_FNV UINT64_C(0x166202CD198B9900)
#define ROOM_PALETTE_FNV UINT64_C(0xEA991CB49988BA23)

static uint64_t checksum(const uint8_t *bytes, size_t size)
{
    uint64_t value = UINT64_C(0xCBF29CE484222325);

    for (size_t index = 0; index < size; index++) {
        value ^= bytes[index];
        value *= UINT64_C(0x100000001B3);
    }
    return value;
}

static int present_noop(void *context)
{
    (void)context;
    return YT2_STATUS_OK;
}

/* A synthetic 800x144 world with room floor around the M5 start. */
static void synthetic_world(yt2_world *world, uint8_t *bytes)
{
    unsigned int x;
    unsigned int y;

    memset(bytes, 0, YT2_WORLD_TILES_COUNT * YT2_WORLD_TILE_SIZE);
    /* Indoor floor (terrain 37) with a wall band north and a doorway. */
    for (y = 28u; y < 42u; y++) {
        for (x = 158u; x < 172u; x++) {
            size_t at = ((size_t)y * YT2_WORLD_TILES_X + x) *
                        YT2_WORLD_TILE_SIZE;

            bytes[at] = 37u;
        }
    }
    for (x = 158u; x < 172u; x++) {
        bytes[((size_t)30u * YT2_WORLD_TILES_X + x) *
              YT2_WORLD_TILE_SIZE] = 2u;
    }
    bytes[((size_t)31u * YT2_WORLD_TILES_X + 162u) *
          YT2_WORLD_TILE_SIZE] = 7u;
    memset(world, 0, sizeof(*world));
    world->bytes = bytes;
    world->size = YT2_WORLD_TILES_COUNT * YT2_WORLD_TILE_SIZE;
    world->tiles = calloc(YT2_WORLD_TILES_COUNT, sizeof(yt2_tile));
    for (y = 0u; y < YT2_WORLD_TILES_Y; y++) {
        for (x = 0u; x < YT2_WORLD_TILES_X; x++) {
            size_t at = ((size_t)y * YT2_WORLD_TILES_X + x) *
                        YT2_WORLD_TILE_SIZE;
            yt2_tile *tile =
                &world->tiles[(size_t)y * YT2_WORLD_TILES_X + x];

            tile->terrain = bytes[at];
            tile->flags = bytes[at + 1u];
            tile->object = bytes[at + 2u];
            tile->reserved = bytes[at + 3u];
        }
    }
}

static void synthetic_save(yt2_save *save, uint8_t *bytes)
{
    memset(bytes, 0, YT2_SAVE_SIZE);
    memcpy(bytes + 1, "MITHWARE PARTY", 14);
    memset(save, 0, sizeof(*save));
    save->bytes = bytes;
    save->size = YT2_SAVE_SIZE;
    CHECK(yt2_party_parse(bytes, YT2_SAVE_SIZE, &save->party) ==
          YT2_STATUS_OK);
    /* Boot state (fn_1B9D0): embark keeps it, like vanilla. */
    save->party.x = 0xA6u;
    save->party.y = 0x24u;
    save->party.facing = YT2_ROOM_FACING_WEST;
    save->party.day = 4u;
    save->party.month = 11u;
    save->party.year = 0x222u;
    save->party.scene = YT2_ROOM_EMBARK_SCENE;
    save->party.explore_flags = 0x2000u;
}

static void test_movement(void)
{
    static uint8_t world_bytes[YT2_WORLD_TILES_COUNT * YT2_WORLD_TILE_SIZE];
    static uint8_t save_bytes[YT2_SAVE_SIZE];
    yt2_world world;
    yt2_pictures pictures;
    yt2_save save;
    yt2_surface surface;
    yt2_room room;

    synthetic_world(&world, world_bytes);
    synthetic_save(&save, save_bytes);
    save.party.assigned[0] = 1u;
    memset(&pictures, 0, sizeof(pictures));
    CHECK(yt2_surface_init(&surface, 320u, 200u) == YT2_STATUS_OK);
    CHECK(yt2_room_init(&room, &world, &pictures, &save, &save.party,
                        0u) == YT2_STATUS_OK);
    CHECK(yt2_room_embark(&room, &surface, present_noop, NULL) ==
          YT2_STATUS_OK);
    CHECK(save.party.x == 166u && save.party.y == 36u);
    CHECK(save.party.facing == YT2_ROOM_FACING_WEST);
    CHECK(room.origin_x == 127 && room.origin_y == 9);

    /* Three steps west. */
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_UP, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_UP, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_UP, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(save.party.x == 163u && save.party.y == 36u);
    /* Terrain-37 direct steps are silent (loc_012A4); only the
       anim-range step (sub_013FF) plays SFX 5. */
    CHECK(room.last_sfx == 0u);

    /* Turns cycle back after four. */
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_LEFT, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(save.party.facing == YT2_ROOM_FACING_SOUTH);
    CHECK(save.party.x == 163u && save.party.y == 36u);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_LEFT, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_LEFT, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_LEFT, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(save.party.facing == YT2_ROOM_FACING_WEST);

    /* Bump north into the wall band (silent for void, SFX for walls). */
    save.party.facing = YT2_ROOM_FACING_NORTH;
    save.party.x = 163u;
    save.party.y = 31u;
    CHECK(yt2_room_relocate(&room) == YT2_STATUS_OK);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_UP, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(save.party.x == 163u && save.party.y == 31u);
    CHECK(room.last_sfx == 6u);

    /* The terrain-7 doorway double-steps to (161,31). */
    save.party.facing = YT2_ROOM_FACING_WEST;
    save.party.x = 163u;
    save.party.y = 31u;
    CHECK(yt2_room_relocate(&room) == YT2_STATUS_OK);
    CHECK(yt2_room_key(&room, &surface, YT2_ROOM_SCAN_UP, present_noop,
                       NULL) == YT2_STATUS_OK);
    CHECK(save.party.x == 161u && save.party.y == 31u);

    free(world.tiles);
    yt2_surface_free(&surface);
}

static void test_time(void)
{
    yt2_world world;
    yt2_pictures pictures;
    yt2_save save;
    yt2_party party;
    yt2_room room;
    unsigned int i;

    memset(&world, 0, sizeof(world));
    memset(&pictures, 0, sizeof(pictures));
    memset(&save, 0, sizeof(save));
    memset(&party, 0, sizeof(party));
    party.scene = YT2_ROOM_EMBARK_SCENE;
    party.day = 4u;
    party.month = 11u;
    party.year = 0x222u;
    CHECK(yt2_room_init(&room, &world, &pictures, &save, &party,
                        0u) == YT2_STATUS_OK);
    room.gates =
        YT2_ROOM_GATE_CLOCK | YT2_ROOM_GATE_SKY | YT2_ROOM_GATE_ROTATION;
    /* fn_0FE77 select for scene 0x1A4: animating forward from
       (0x1A4-0x168)*3 = 180 with 0x71-0x3C = 53 steps left. */
    room.sky = 180u;
    room.sky_step = 3;
    room.sky_left = 53u;
    room.cd_clock = YT2_ROOM_CLOCK_RELOAD;
    room.cd_sky = YT2_ROOM_CLOCK_RELOAD;
    room.cd_rotation = YT2_ROOM_ROTATION_RELOAD;

    /* 91 ticks: scene and sky step once, rotation 18 times + 1 left. */
    for (i = 0u; i < 91u; i++) {
        CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    }
    CHECK(party.scene == YT2_ROOM_EMBARK_SCENE + 1u);
    CHECK(room.sky == 183u);
    CHECK(room.sky_left == 52u);
    CHECK(room.rotation_phase == 18u);
    CHECK(room.cd_rotation == 4u);

    /* Pausing the clock gate freezes the scene but not the sky. */
    room.gates &= (uint16_t)~YT2_ROOM_GATE_CLOCK;
    for (i = 0u; i < 91u; i++) {
        CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    }
    CHECK(party.scene == YT2_ROOM_EMBARK_SCENE + 1u);
    CHECK(room.sky == 186u);

    /* Date rollover at the 0x5A1 wrap. */
    party.scene = YT2_ROOM_SCENE_WRAP - 1u;
    party.day = 30u;
    party.month = 12u;
    room.gates |= YT2_ROOM_GATE_CLOCK;
    room.cd_clock = 1u;
    CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    CHECK(party.scene == 1u);
    CHECK(party.day == 1u && party.month == 1u && party.year == 0x223u);
}

/* Timer cadence (fn_10073 tail + sub_0FF48): armed by outstanding
   counters, dx=1 every fifth clock tick after the arming tick;
   expiry un-lights the slot, spends the counter, clears the 9469
   bit and latches v_505E 0x400. Wards ride the same processor. */
static void test_timer_cadence(void)
{
    yt2_world world;
    yt2_pictures pictures;
    yt2_save save;
    yt2_party party;
    yt2_room room;
    unsigned int i;

    memset(&world, 0, sizeof(world));
    memset(&pictures, 0, sizeof(pictures));
    memset(&save, 0, sizeof(save));
    memset(&party, 0, sizeof(party));
    party.scene = YT2_ROOM_EMBARK_SCENE;
    party.pool[0].id = 9u; /* lit candle */
    party.pool[0].count = 1u;
    party.equip_counts[0] = 1u;
    party.transfer_flags = 0x2000u | 0x8000u;
    party.ward_timers[0] = 2u;
    party.game_speed = 3u;
    CHECK(yt2_room_init(&room, &world, &pictures, &save, &party,
                        0u) == YT2_STATUS_OK);
    room.gates = YT2_ROOM_GATE_CLOCK | YT2_ROOM_GATE_A;
    room.cd_clock = YT2_ROOM_CLOCK_RELOAD;
    room.speed_left = 0u;

    /* Countdown A expired at embark speed 0: reloads untouched
       while speed_left stays 0 (guard), then ticks down. */
    room.speed_left = 2u;
    CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    CHECK((room.f505e & 0x0400u) != 0u);
    CHECK(room.speed_left == 3u);
    room.f505e &= (uint16_t)~0x0400u;

    /* Six clock ticks (91 room ticks each): arm, +5th expires. */
    for (i = 0u; i < 91u * 5u; i++) {
        CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    }
    CHECK(party.pool[0].id == 9u);
    for (i = 0u; i < 91u; i++) {
        CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    }
    CHECK(party.pool[0].id == 10u); /* sub_0FFD5 increments */
    CHECK(party.pool[0].count == 0u);
    CHECK((room.f5064 & 0x40u) != 0u); /* dx==1 expiry leg */
    room.f5064 &= (uint16_t)~0x40u;
    CHECK(party.equip_counts[0] == 0u);
    CHECK((party.transfer_flags & 0x2000u) == 0u);
    CHECK(party.ward_timers[0] == 1u);
    /* Fifth further clock tick expires the ward. */
    for (i = 0u; i < 91u * 5u; i++) {
        CHECK(yt2_room_tick(&room) == YT2_STATUS_OK);
    }
    CHECK(party.ward_timers[0] == 0u);
    CHECK((party.transfer_flags & 0x8000u) == 0u);
    CHECK((room.f505e & 0x0400u) != 0u);
}

static void test_room_gate(void)
{
    const char *pictures_path = getenv("YT2_PICTURES");
    const char *world_path = getenv("YT2_WORLD");
    const char *save_path = getenv("YT2_ROOM_SAVE");
    yt2_pictures pictures;
    yt2_world world;
    yt2_save save;
    yt2_surface surface;
    yt2_palette palette;
    yt2_room room;
    unsigned int x;
    unsigned int y;

    if (pictures_path == NULL || pictures_path[0] == '\0' ||
        world_path == NULL || world_path[0] == '\0' ||
        save_path == NULL || save_path[0] == '\0') {
        return;
    }
    memset(&pictures, 0, sizeof(pictures));
    memset(&world, 0, sizeof(world));
    memset(&save, 0, sizeof(save));
    CHECK(yt2_pictures_load(pictures_path, &pictures) == YT2_STATUS_OK);
    CHECK(yt2_world_load(world_path, &world) == YT2_STATUS_OK);
    CHECK(yt2_save_load(save_path, &save) == YT2_STATUS_OK);
    CHECK(yt2_surface_init(&surface, 320u, 200u) == YT2_STATUS_OK);
    /* The embark-fresh CURGAME carries a zero tail (like the
       original's); the M5 checkpoint's live DGROUP assignment is
       1/6/7/8, so restore it before rendering. */
    save.party.assigned[0] = 1u;
    save.party.assigned[1] = 6u;
    save.party.assigned[2] = 7u;
    save.party.assigned[3] = 8u;
    CHECK(yt2_room_init(&room, &world, &pictures, &save, &save.party,
                        0u) == YT2_STATUS_OK);
    CHECK(yt2_room_embark(&room, &surface, present_noop, NULL) ==
          YT2_STATUS_OK);
    /* Fresh-embark checkpoint: fn_0D36C's leg runs fn_0ABEC. */
    yt2_room_update_skill_flags(&save.party);

    /* B1 state at the room checkpoint (frame 1743, tick 4165). */
    save.party.scene = 0x1A6u;
    room.shade_scene = 0x1A6u;
    room.sky = 0xF0u;
    room.rotation_phase = 3u;
    CHECK(yt2_room_relocate(&room) == YT2_STATUS_OK);
    CHECK(yt2_room_render(&room, &surface) == YT2_STATUS_OK);
    CHECK(yt2_room_palette(&room, &palette) == YT2_STATUS_OK);
    CHECK(checksum(palette.rgb, YT2_PALETTE_SIZE) == ROOM_PALETTE_FNV);
    /* fn_17D5A reads the scene word (shade_scene mirror, synced by
       the clock tick): row for 0x1A6 at index 9. */
    CHECK(room.shades[0] == -6 && room.shades[6] == 0);
    /* Scene 0x1B2 selects the next row on the next gather. */
    room.shade_scene = 0x1B2u;
    CHECK(yt2_room_render(&room, &surface) == YT2_STATUS_OK);
    CHECK(room.shades[0] == -5 && room.shades[5] == 0);
    /* Brightening variant 4 (9469&2000h, col +3) also applies to
       scene-selected shades, negatives only, clamped at 0. */
    save.party.transfer_flags = 0x2000u;
    CHECK(yt2_room_render(&room, &surface) == YT2_STATUS_OK);
    CHECK(room.shades[0] == -2 && room.shades[4] == 0);
    save.party.transfer_flags = 0u;
    room.shade_scene = 0x1A6u;
    CHECK(yt2_room_render(&room, &surface) == YT2_STATUS_OK);
    /* Minimap shade table (fn_17D5A): base shades[2] with fixed
       override indices; clamped icon blit (fn_19E12 modes 3/2). */
    {
        static const int16_t want_shades[7] = {-10, -9, -8, -7, -6, -5, -4};
        int16_t saved_shades[7];
        const uint8_t *icon;

        memcpy(saved_shades, room.shades, sizeof(saved_shades));
        for (unsigned int i = 0u; i < 7u; i++) {
            room.shades[i] = want_shades[i];
        }
        CHECK(yt2_room_minimap_shade(&room, 0u) == -8);
        CHECK(yt2_room_minimap_shade(&room, 4u) == -7);
        CHECK(yt2_room_minimap_shade(&room, 13u) == -6);
        CHECK(yt2_room_minimap_shade(&room, 22u) == -5);
        CHECK(yt2_room_minimap_shade(&room, 31u) == -4);
        CHECK(yt2_room_minimap_shade(&room, 62u) == -8);
        icon = yt2_picture_data(&pictures, YT2_MAPVIEW_PICTURE_GROUP,
                                YT2_MAPVIEW_VOID_ICON);
        CHECK(icon != NULL);
        if (icon != NULL) {
            /* sub_1ABED clamp at -8, hand-computed from icon[0]
               (computed before the blit so the check is live). */
            uint8_t src_px = icon[0];
            unsigned int want = 0xEEu;

            if (src_px != 0xFFu) {
                if (src_px >= 0xD0u) {
                    want = src_px;
                } else {
                    unsigned int lo = src_px & 0xF0u;
                    unsigned int hi = lo | 0x0Fu;
                    unsigned int t =
                        (unsigned int)(uint8_t)(src_px - 8u);

                    want = t < lo ? lo : t <= hi ? t
                           : (src_px & 0x80u) != 0u ? hi
                           : (t & 0x80u) == 0u ? hi : lo;
                }
            }
            {
                yt2_surface scratch;

                CHECK(yt2_surface_init(&scratch, 16u, 16u) ==
                      YT2_STATUS_OK);
                memset(scratch.pixels, 0xEEu,
                       (size_t)scratch.height * scratch.stride);
                yt2_room_blit_icon_clamped(&scratch, icon, 8u, 8u, 0, 0,
                                           -8, 1);
                CHECK(scratch.pixels[0] == (uint8_t)want);
                yt2_surface_free(&scratch);
            }
        }
        memcpy(room.shades, saved_shades, sizeof(saved_shades));
    }
    /* DAC fade: level 32 decrements every 6-bit component by 31. */
    {
        yt2_palette faded;
        unsigned int cut = 31u;
        int ok = 1;

        room.fade_level = 32;
        CHECK(yt2_room_palette(&room, &faded) == YT2_STATUS_OK);
        for (unsigned int i = 0u; i < YT2_PALETTE_SIZE; i++) {
            unsigned int v6 = palette.rgb[i] >> 2;
            unsigned int fv = v6 > cut ? v6 - cut : 0u;
            uint8_t want = (uint8_t)((fv << 2) | (fv >> 4));

            if (faded.rgb[i] != want) {
                ok = 0;
                break;
            }
        }
        CHECK(ok);
        room.fade_level = 0;
        CHECK(yt2_room_palette(&room, &faded) == YT2_STATUS_OK);
        for (unsigned int i = 0u; i < YT2_PALETTE_SIZE; i++) {
            if (faded.rgb[i] != 0u) {
                ok = 0;
                break;
            }
        }
        CHECK(ok);
        room.fade_level = 63;
    }

    /* Sector music (fn_1591E): crossing into sector 21 (x 40..79,
       y 24..47) plays its table id (live room word, fn_PlayMusic's
       v_MusicId) on relocate, once; the v_94A1 save word is never
       touched by the sector leg. */
    save.party.x = 40u;
    save.party.y = 24u;
    save.party.music_id = 9u;
    CHECK(yt2_room_relocate(&room) == YT2_STATUS_OK);
    CHECK(room.sector_music == 4u);
    CHECK(save.party.music_id == 9u);
    room.sector_music = 7u;
    CHECK(yt2_room_relocate(&room) == YT2_STATUS_OK);
    CHECK(room.sector_music == 7u);
    CHECK(save.party.music_id == 9u);

    /* Cursor-free by design: mask B1's pointer before hashing pixels. */
    for (y = 0u; y < ROOM_CURSOR_H; y++) {
        for (x = 0u; x < ROOM_CURSOR_W; x++) {
            surface.pixels[(size_t)(ROOM_CURSOR_Y + y) * surface.stride +
                           ROOM_CURSOR_X + x] = 0u;
        }
    }
    CHECK(checksum(surface.pixels, (size_t)320u * 200u) == ROOM_FRAME_FNV);

    yt2_surface_free(&surface);
    yt2_save_free(&save);
    yt2_pictures_free(&pictures);
    yt2_world_free(&world);
}

/* Idle-formal tick (fn_10E6A): stale keeps portraits retained (so the
   current-member border survives), plain stale repaints them. */
static void test_stale_keep_portraits(void)
{
    const char *pictures_path = getenv("YT2_PICTURES");
    const char *world_path = getenv("YT2_WORLD");
    const char *save_path = getenv("YT2_ROOM_SAVE");
    yt2_pictures pictures;
    yt2_world world;
    yt2_save save;
    yt2_surface surface;
    yt2_room room;
    uint8_t want[4][32][32];
    unsigned int slot;

    if (pictures_path == NULL || pictures_path[0] == '\0' ||
        world_path == NULL || world_path[0] == '\0' ||
        save_path == NULL || save_path[0] == '\0') {
        return;
    }
    memset(&pictures, 0, sizeof(pictures));
    memset(&world, 0, sizeof(world));
    memset(&save, 0, sizeof(save));
    CHECK(yt2_pictures_load(pictures_path, &pictures) == YT2_STATUS_OK);
    CHECK(yt2_world_load(world_path, &world) == YT2_STATUS_OK);
    CHECK(yt2_save_load(save_path, &save) == YT2_STATUS_OK);
    CHECK(yt2_surface_init(&surface, 320u, 200u) == YT2_STATUS_OK);
    save.party.assigned[0] = 1u;
    save.party.assigned[1] = 6u;
    save.party.assigned[2] = 7u;
    save.party.assigned[3] = 8u;
    CHECK(yt2_room_init(&room, &world, &pictures, &save, &save.party,
                        0u) == YT2_STATUS_OK);
    room.no_compass = 1;
    CHECK(yt2_room_render(&room, &surface) == YT2_STATUS_OK);
    for (slot = 0u; slot < 4u; slot++) {
        int x = 0;
        int y = 0;
        unsigned int row;

        CHECK(yt2_room_portrait_origin(slot, &x, &y) == YT2_STATUS_OK);
        for (row = 0u; row < 32u; row++) {
            memcpy(want[slot][row],
                   &surface.pixels[(size_t)(y + row) * surface.stride +
                                   x],
                   32u);
        }
    }
    /* A corruption stand-in for the member border. */
    surface.pixels[(size_t)148u * surface.stride + 8u] = 219u;
    surface.pixels[(size_t)179u * surface.stride + 213u] = 219u;
    CHECK(yt2_room_render_stale_keep_portraits(&room, &surface) ==
          YT2_STATUS_OK);
    CHECK(surface.pixels[(size_t)148u * surface.stride + 8u] == 219u);
    CHECK(surface.pixels[(size_t)179u * surface.stride + 213u] == 219u);
    CHECK(yt2_room_render_stale(&room, &surface) == YT2_STATUS_OK);
    for (slot = 0u; slot < 4u; slot++) {
        int x = 0;
        int y = 0;
        unsigned int row;

        CHECK(yt2_room_portrait_origin(slot, &x, &y) == YT2_STATUS_OK);
        for (row = 0u; row < 32u; row++) {
            CHECK(memcmp(&surface.pixels[(size_t)(y + row) *
                         surface.stride + x],
                         want[slot][row], 32u) == 0);
        }
    }

    yt2_surface_free(&surface);
    yt2_save_free(&save);
    yt2_pictures_free(&pictures);
    yt2_world_free(&world);
}

/* Bottom-strip status cells (fn_16044): member 1..4, cell 0..6. */
static void test_strip_hit(void)
{
    unsigned int member = 0u;
    unsigned int cell = 0u;

    /* Member 1 left column, right column, name cell. */
    CHECK(yt2_room_strip_hit(43, 153, &member, &cell) == 1);
    CHECK(member == 1u && cell == 0u);
    CHECK(yt2_room_strip_hit(43, 163, &member, &cell) == 1);
    CHECK(member == 1u && cell == 1u);
    CHECK(yt2_room_strip_hit(43, 173, &member, &cell) == 1);
    CHECK(member == 1u && cell == 2u);
    CHECK(yt2_room_strip_hit(53, 153, &member, &cell) == 1);
    CHECK(member == 1u && cell == 3u);
    CHECK(yt2_room_strip_hit(53, 163, &member, &cell) == 1);
    CHECK(member == 1u && cell == 4u);
    CHECK(yt2_room_strip_hit(53, 173, &member, &cell) == 1);
    CHECK(member == 1u && cell == 5u);
    CHECK(yt2_room_strip_hit(28, 188, &member, &cell) == 1);
    CHECK(member == 1u && cell == 6u);
    /* Member 4 right column and name cell. */
    CHECK(yt2_room_strip_hit(227, 153, &member, &cell) == 1);
    CHECK(member == 4u && cell == 3u);
    CHECK(yt2_room_strip_hit(202, 188, &member, &cell) == 1);
    CHECK(member == 4u && cell == 6u);
    /* The portrait rects are misses, like vanilla. */
    CHECK(yt2_room_strip_hit(23, 163, &member, &cell) == 0);
    CHECK(yt2_room_strip_hit(197, 163, &member, &cell) == 0);
    /* Outside the strip. */
    CHECK(yt2_room_strip_hit(160, 100, &member, &cell) == 0);
    CHECK(yt2_room_strip_hit(43, 153, NULL, &cell) == 0);
    CHECK(yt2_room_strip_hit(43, 153, &member, NULL) == 0);
}

int test_room(void)
{
    test_movement();
    test_time();
    test_timer_cadence();
    test_room_gate();
    test_stale_keep_portraits();
    test_strip_hit();
    return 0;
}
