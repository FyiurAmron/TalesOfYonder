#include "test.h"

#include <stdlib.h>
#include <string.h>

#include "yt2/music.h"
#include "yt2/present.h"
#include "yt2/world.h"

/*
 * SBFMDRV sequencer against the shipped track 3 stream (the
 * boot/logo segment): play, advance BIOS ticks (65535 PIT counts
 * each), expect the song to run to its FF 2F stop (1119 tempo
 * ticks at divisor 12428 => ~212 BIOS ticks) with ~161 key-ons
 * logged, then idle.
 * The full register-sequence comparison vs music-walk.dro lives in
 * tests/c/audio.py over the YT2_MUSIC_LOG dump this test writes.
 */
static void count_log_lines(FILE *log, unsigned int *writes,
                            unsigned int *keyons)
{
    char line[64];
    unsigned int reg;
    unsigned int val;
    uint32_t pit;

    *writes = 0u;
    *keyons = 0u;
    rewind(log);
    while (fgets(line, sizeof(line), log) != NULL) {
        if (sscanf(line, "W %08X %02X %02X", &pit, &reg, &val) == 3) {
            (*writes)++;
            if (reg >= 0xB0u && reg <= 0xB8u && (val & 0x20u) != 0u) {
                (*keyons)++;
            }
        }
    }
}

int test_music(void)
{
    const char *world_path = getenv("YT2_WORLD");
    const char *tmp = getenv("YT2_PORT_TMP");
    yt2_world world;
    yt2_music music;
    yt2_presenter presenter;
    yt2_folder_out out;
    FILE *log = NULL;
    unsigned int writes = 0u;
    unsigned int keyons = 0u;
    char log_path[2048];

    if (world_path == NULL || world_path[0] == '\0') {
        return 0;
    }
    memset(&world, 0, sizeof(world));
    CHECK(yt2_world_load(world_path, &world) == YT2_STATUS_OK);
    /* SFX offset table pins (seam DS:0CF51h equivalents). */
    CHECK(yt2_world_sfx_offset(&world, 1u) == 653451u);
    CHECK(yt2_world_sfx_offset(&world, 3u) == 0x09FFE6u);
    CHECK(yt2_world_sfx_offset(&world, 5u) == 0x0A076Au);
    CHECK(yt2_world_sfx_offset(&world, 81u) == 0u);

    memset(&music, 0, sizeof(music));
    if (tmp != NULL && tmp[0] != '\0') {
        snprintf(log_path, sizeof(log_path), "%s/music.log", tmp);
        log = fopen(log_path, "w+");
        if (log != NULL) {
            yt2_music_set_log(&music, log);
        }
    }
    CHECK(yt2_music_init(&music) == YT2_STATUS_OK);
    CHECK(yt2_presenter_init(&presenter) == YT2_STATUS_OK);
    if (tmp != NULL && tmp[0] != '\0') {
        CHECK(yt2_folder_out_open(&out, tmp) == YT2_STATUS_OK);
        yt2_music_attach(&music, &presenter, &out);
    }
    /* First flush lands the installer snapshot writes ahead of
       every song write, like the first present in the game. */
    yt2_music_flush(&music);
    CHECK(!yt2_music_playing(&music));
    /* Disabled gate (fn_SoundInit env fail / /NOM): play is a no-op. */
    yt2_music_set_enabled(&music, 0);
    yt2_music_play(&music, &world, 3u, 0u);
    CHECK(!yt2_music_playing(&music));
    yt2_music_set_enabled(&music, 1);
    /* FM port override rides into flushed batches. */
    yt2_music_set_fm_port(&music, 0x248u);
    CHECK(music.fm_port == 0x248u);
    /* Track 3 is the boot/logo segment the port-music gate compares
       against B1's first segment (true record-directory id 3). */
    yt2_music_play(&music, &world, 3u, 0u);
    CHECK(yt2_music_playing(&music));
    CHECK(music.pit_divisor == 12428u);
    for (unsigned int tick = 1u; tick <= 400u; tick++) {
        yt2_music_advance(&music, tick * 65535u);
        if (tick == 100u) {
            yt2_music_flush(&music);
        }
    }
    /* Song ended on its stop marker and the driver went idle. */
    CHECK(!yt2_music_playing(&music));
    CHECK(music.state == 0u);
    yt2_music_flush(&music);
    CHECK(music.pending_count == 0u);
    /* Post-stop reset tail (cmd 8 reload) like the DRO harness. */
    yt2_music_reset(&music);
    yt2_music_advance(&music, 401u * 65535u);
    yt2_music_flush(&music);
    if (log != NULL) {
        fflush(log);
        count_log_lines(log, &writes, &keyons);
        fclose(log);
        /* music-walk.dro reference: 740 effective writes (post-dedup
           t>0), 161 key-ons; raw log counts run higher (pre-dedup). */
        CHECK(writes > 700u);
        CHECK(keyons == 161u);
    }
    yt2_music_done(&music);
    yt2_presenter_done(&presenter);
    if (tmp != NULL && tmp[0] != '\0') {
        yt2_folder_out_close(&out);
    }
    yt2_world_free(&world);
    return 0;
}
