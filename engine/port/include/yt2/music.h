#ifndef YT2_MUSIC_H
#define YT2_MUSIC_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/*
 * SBFMDRV 1.34 sequencer port (docs/sbfmdrv.md): the CTMF stream
 * state machine and OPL voice engine, adapted from the engine/c
 * resident emulation (game_sound.c) to typed B2 state. The 64 KiB
 * music buffer reproduces fn_PlayMusic's window loads including
 * stale-tail reads past short windows. OPL writes accumulate with
 * PIT stamps and flush as opl_batch_timed records (<=128) followed
 * by the ctrl state, matching the seam's flush order.
 */

#include "yt2/present.h"

struct yt2_world;
struct yt2_party;

#define YT2_MUSIC_WRITE_CAPACITY 2048u

typedef struct yt2_music {
    int enabled;
    /* Resident API state. */
    const uint8_t *inst_table;
    const uint8_t *inst_table_end;
    uint8_t instrument_count;
    uint32_t music_pos;    /* offset into block buffer */
    uint32_t restart_pos;
    uint8_t state;         /* 0 idle, 1 playing, 2 paused */
    int16_t repeat_count;
    uint8_t voice_count;
    uint8_t rhythm_mode;
    uint8_t rhythm_shadow;
    uint8_t last_note;
    uint8_t last_velocity;
    uint8_t command;
    uint8_t channel;
    int32_t delay;
    int delay_active;
    uint16_t sequencer_calls;
    /* Voice tables. */
    uint8_t voice_state[11];
    uint8_t voice_note[11];
    uint8_t voice_map[11];
    uint8_t voice_ksl[11];
    uint8_t voice_volume[11];
    uint16_t voice_freq[11];
    uint16_t voice_age[11];
    /* Per-channel state. */
    uint8_t program[16];
    int16_t bend[16];
    uint8_t gate[16];
    /* Volume / tempo. */
    uint8_t volume_current;
    uint8_t volume_target;
    uint8_t volume_step;
    uint8_t volume_interval;
    uint8_t volume_countdown;
    uint8_t volume_input[11];
    /* Hardware and timing. */
    uint16_t fm_port;
    uint16_t pit_divisor;
    uint16_t bios_reload;
    uint16_t last_divisor;
    uint16_t transpose;
    uint8_t status_byte;
    uint32_t pit_now;      /* caller PIT at advance/play time */
    uint32_t pit_stamp;    /* stamp for the tick being processed */
    uint32_t next_tick_pit;
    int tick_active;
    /* Music-service countdown (v_50F4 / v_50F6 bit 200h / v_5064 10h). */
    uint16_t svc_pending;  /* v_511A scripted id */
    uint16_t svc_countdown;
    int svc_gate;
    int svc_due;
    uint16_t music_id;     /* v_MusicId (last requested) */
    /* Block buffer + AUDIO output. */
    uint8_t *block;
    uint8_t pending[YT2_MUSIC_WRITE_CAPACITY * 6u];
    uint32_t pending_count;
    int ctrl_pending;
    int install_pending;
    yt2_presenter *presenter;
    yt2_folder_out *out;
    FILE *log;
    uint32_t logged_writes;
} yt2_music;

/* Defaults + resident reset (cmd 8 body); allocates the block buffer. */
int yt2_music_init(yt2_music *music);
/* Release the block buffer. */
void yt2_music_done(yt2_music *music);
/* Attach the AUDIO sink used by flushes (overflow flushes included). */
void yt2_music_attach(yt2_music *music, yt2_presenter *presenter,
                      yt2_folder_out *out);
/* Enable/disable (fn_PlayMusic's SoundState bit-2 gate analog). */
void yt2_music_set_enabled(yt2_music *music, int on);

/* Set the stream FM port (SBFMDRV base+8); call after init. */
void yt2_music_set_fm_port(yt2_music *music, unsigned int port);
/* fn_PlayMusic: queue/load/play track id from WORLD (0 = remember). */
void yt2_music_play(yt2_music *music, const struct yt2_world *world,
                    unsigned int id, uint32_t pit_now);
/* API cmd 7 stop (silence + idle). */
void yt2_music_stop(yt2_music *music);
/* API cmd 8 reset (defaults, patch reload queued). */
void yt2_music_reset(yt2_music *music);
/* Set the v_511A scripted pending id (gate_star). */
void yt2_music_set_pending(yt2_music *music, unsigned int id);
/*
 * Advance the sequencer to pit_now (PIT counts, 1193182 Hz):
 * steps sequencer ticks at the programmed divisor and ticks the
 * music-service countdown once per call (one BIOS tick per call).
 */
void yt2_music_advance(yt2_music *music, uint32_t pit_now);
/*
 * fn_MusicService: when due and idle, pick scripted > party words
 * (94A3, or 94A1 inside scene 1A4h..474h) and play it. `ready`
 * models the v_505E 2000h gate. Call once per BIOS tick.
 */
void yt2_music_service(yt2_music *music, const struct yt2_world *world,
                       const struct yt2_party *party, int ready);
/* Flush pending OPL writes as timed batches, then the ctrl state. */
void yt2_music_flush(yt2_music *music);
/* 1 while a track is playing (status byte nonzero). */
int yt2_music_playing(const yt2_music *music);
/* Diagnostics log in the B1 format (W/C lines). */
void yt2_music_set_log(yt2_music *music, FILE *stream);

#endif /* YT2_MUSIC_H */
