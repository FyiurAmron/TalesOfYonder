#include "yt2/music.h"

#include "yt2/present.h"
#include "yt2/party.h"
#include "yt2/world.h"
#include "music_tables.h"

#include <stdlib.h>
#include <string.h>

void yt2_music_reset(yt2_music *music);

/*
 * SBFMDRV 1.34 sequencer ported from the engine/c resident emulation
 * (game_sound.c) to typed B2 state: no guest memory, the CTMF block
 * loads into a 64 KiB buffer exactly like fn_PlayMusic's window
 * reads (stale tail included), and OPL writes accumulate with PIT
 * stamps, flushing as opl_batch_timed records followed by the ctrl
 * state (the seam's flush order).
 */

#define YT2_MUSIC_BLOCK_SIZE 65536u
#define YT2_MUSIC_FM_PORT 0x0228u

/* fn_180F9 record directory (DS:0CED3h dword offsets, DS:0CF27h
   word sizes, extracted from SWREG.EXE DGROUP; ids 1..21).  The
   tables begin at 0x84BC7/0x14ED: an earlier extraction started two
   entries late (at true id 3), so every id loaded the record two
   ids on (B1 guest dumps at DS:0CED3 show the true first entries). */
static const uint32_t yt2_music_block_offsets[21] = {
    0x84BC7u, 0x860B4u, 0x86BB9u, 0x87130u, 0x88F60u, 0x89E62u,
    0x8AEE9u, 0x8D10Du, 0x8D3D8u, 0x90366u, 0x91701u, 0x92FE3u,
    0x93507u, 0x94F22u, 0x96F1Cu, 0x98A49u, 0x99CB9u, 0x9B96Cu,
    0x9C34Bu, 0x9C3D6u, 0x9E467u,
};
static const uint16_t yt2_music_block_sizes[21] = {
    0x14EDu, 0x0B05u, 0x0577u, 0x1E30u, 0x0F02u, 0x1087u,
    0x2224u, 0x02CBu, 0x2F8Eu, 0x139Bu, 0x18E2u, 0x0524u,
    0x1A1Bu, 0x1FFAu, 0x1B2Du, 0x1270u, 0x1CB3u, 0x09DFu,
    0x008Bu, 0x2091u, 0x1424u,
};

static void yt2_music_set_status(yt2_music *music, uint8_t value)
{
    music->status_byte = value;
}

static void yt2_music_schedule(yt2_music *music)
{
    music->next_tick_pit =
        music->pit_now + (music->pit_divisor != 0u ? music->pit_divisor
                                                   : 1u);
    music->tick_active = 1;
}

static void yt2_music_write(yt2_music *music, uint8_t reg, uint8_t value)
{
    yt2_opl_timed_write *record;

    if (music->log != NULL) {
        fprintf(music->log, "W %08X %02X %02X\n",
                (unsigned)music->pit_stamp, (unsigned)reg,
                (unsigned)value);
        music->logged_writes++;
    }
    if (music->pending_count >= YT2_MUSIC_WRITE_CAPACITY) {
        yt2_music_flush(music);
        if (music->pending_count >= YT2_MUSIC_WRITE_CAPACITY) {
            return;
        }
    }
    record = (yt2_opl_timed_write *)music->pending +
             music->pending_count;
    record->pit = music->pit_stamp;
    record->reg = reg;
    record->val = value;
    music->pending_count++;
}

void yt2_music_flush(yt2_music *music)
{
    uint32_t offset = 0u;

    if (music == NULL) {
        return;
    }
    /* Install writes are queued by init (driver installer reg 1/8
       snapshot), so this only fires if init was skipped. */
    if (music->install_pending) {
        music->install_pending = 0;
        if (music->enabled) {
            yt2_music_write(music, 0x01u, 0x20u);
            yt2_music_write(music, 0x08u, 0x00u);
        }
    }
    if (music->presenter != NULL && music->out != NULL) {
        while (offset < music->pending_count) {
            uint32_t count = music->pending_count - offset;

            if (count > 128u) {
                count = 128u;
            }
            if (yt2_present_audio_opl_timed(
                    music->presenter, music->out, music->fm_port, count,
                    (const yt2_opl_timed_write *)music->pending +
                        offset) != YT2_STATUS_OK) {
                break;
            }
            offset += count;
        }
    }
    music->pending_count = 0u;
    if (music->ctrl_pending) {
        music->ctrl_pending = 0;
        if (music->presenter != NULL && music->out != NULL) {
            (void)yt2_present_audio_ctrl(music->presenter, music->out,
                                         music->state == 1u ? 1u : 0u);
        }
        if (music->log != NULL) {
            fprintf(music->log, "C %08X %u\n",
                    (unsigned)music->pit_now,
                    music->state == 1u ? 1u : 0u);
        }
    }
}

static uint16_t yt2_music_read16(const uint8_t *at)
{
    return (uint16_t)((uint16_t)at[0] | ((uint16_t)at[1] << 8));
}

static int yt2_music_load_block(yt2_music *music,
                                const yt2_world *world, unsigned int id)
{
    uint32_t offset;
    uint32_t size;
    size_t available;

    if (world == NULL || world->bytes == NULL || id == 0u || id > 21u) {
        return 0;
    }
    offset = yt2_music_block_offsets[id - 1u];
    size = yt2_music_block_sizes[id - 1u];
    if (offset >= world->size) {
        return 0;
    }
    available = world->size - offset;
    if (size > available) {
        size = (uint32_t)available;
    }
    if (size > YT2_MUSIC_BLOCK_SIZE) {
        size = YT2_MUSIC_BLOCK_SIZE;
    }
    memcpy(music->block, world->bytes + offset, size);
    return 1;
}

static void yt2_music_reset_voices(yt2_music *music)
{
    yt2_music *sound = music;

    sound->voice_count = 9u;
    sound->rhythm_shadow = 0xC0u;
    yt2_music_write(music, 0xBDu, 0xC0u);
}

static void yt2_music_load_default_patches(yt2_music *music)
{
    yt2_music *sound = music;
    unsigned voice;

    memset(sound->program, 0, sizeof(sound->program));
    memset(sound->voice_state, 0xFF, sizeof(sound->voice_state));
    for (voice = 0; voice < 9u; voice++) {
        unsigned base = yt2_music_operator_base[voice];
        yt2_music_write(music, 0xBDu, 0xC0u);
        yt2_music_write(music, 0x08u, 0x00u);
        yt2_music_write(music, (uint8_t)(0x20u + base),
                        yt2_music_default_patch[0]);
        yt2_music_write(music, (uint8_t)(0x23u + base),
                        yt2_music_default_patch[1]);
        yt2_music_write(music, (uint8_t)(0x40u + base),
                        yt2_music_default_patch[2]);
        yt2_music_write(music, (uint8_t)(0x43u + base),
                        yt2_music_default_patch[3]);
        yt2_music_write(music, (uint8_t)(0x60u + base),
                        yt2_music_default_patch[4]);
        yt2_music_write(music, (uint8_t)(0x63u + base),
                        yt2_music_default_patch[5]);
        yt2_music_write(music, (uint8_t)(0x80u + base),
                        yt2_music_default_patch[6]);
        yt2_music_write(music, (uint8_t)(0x83u + base),
                        yt2_music_default_patch[7]);
        yt2_music_write(music, (uint8_t)(0xE0u + base),
                        yt2_music_default_patch[8]);
        yt2_music_write(music, (uint8_t)(0xE3u + base),
                        yt2_music_default_patch[9]);
        /* The shipped loader addresses the last byte as [02CEh+voice]+voice,
           not C0h+voice (the stream loader at 0C0Fh does add C0h); keep the
           quirk so the reset leaves the connection registers untouched. */
        yt2_music_write(music, (uint8_t)(base + voice),
                        yt2_music_default_patch[10]);
    }
}

static void yt2_music_load_patch(yt2_music *music, unsigned voice,
                                 unsigned program)
{
    yt2_music *sound = music;
    const uint8_t *record;
    uint8_t tl;
    uint8_t ksl;
    uint8_t attenuation;
    unsigned base;

    if (program >= sound->instrument_count) {
        return;
    }
    record = sound->inst_table + program * 16u;
    if (record + 16u > sound->inst_table_end) {
        return;
    }
    tl = record[3u];
    if (sound->rhythm_mode != 0u && voice >= 7u) {
        tl = record[2u];
    }
    ksl = (uint8_t)(tl & 0xC0u);
    sound->voice_ksl[voice] = ksl;
    attenuation = (uint8_t)(0x3Fu - (tl & 0x3Fu));
    sound->voice_volume[voice] = attenuation;
    sound->volume_input[voice] = attenuation;

    if (sound->rhythm_mode != 0u && voice > 6u) {
        return;                 /* percussion patches share the melodic load */
    }
    base = yt2_music_operator_base[voice];
    yt2_music_write(music, (uint8_t)(0x20u + base),
                    record[0u]);
    yt2_music_write(music, (uint8_t)(0x23u + base),
                    record[1u]);
    yt2_music_write(music, (uint8_t)(0x40u + base),
                    record[2u]);
    yt2_music_write(music, (uint8_t)(0x60u + base),
                    record[4u]);
    yt2_music_write(music, (uint8_t)(0x63u + base),
                    record[5u]);
    yt2_music_write(music, (uint8_t)(0x80u + base),
                    record[6u]);
    yt2_music_write(music, (uint8_t)(0x83u + base),
                    record[7u]);
    yt2_music_write(music, (uint8_t)(0xE0u + base),
                    record[8u]);
    yt2_music_write(music, (uint8_t)(0xE3u + base),
                    record[9u]);
    yt2_music_write(music, (uint8_t)(0xC0u + voice),
                    record[10u]);
}

static uint16_t yt2_music_frequency(yt2_music *music, uint8_t map)
{
    yt2_music *sound = music;
    int16_t octave = (int16_t)((map & 0x70u) >> 2);
    uint16_t semitone = (uint16_t)(map & 0x0Fu);
    int32_t index = (int32_t)semitone * 64 +
                    sound->bend[sound->channel];
    uint32_t table_index;
    uint16_t fnum;

    if (index < 0) {
        index += 0x300;
        octave = (int16_t)(octave - 4);
        if (octave < 0) {
            octave = 0;
            index = 0;
        }
    } else if (index >= 0x300) {
        index -= 0x300;
        octave = (int16_t)(octave + 4);
        if (octave > 0x1C) {
            index = 0x2FF;
            octave = 0x1C;
        }
    }
    table_index = (uint32_t)index;
    if (table_index >= 768u) {
        table_index = 767u;
    }
    fnum = yt2_music_fnum[table_index];
    return (uint16_t)((fnum & 0x00FFu) |
                      (((fnum >> 8) | (uint16_t)octave) << 8));
}

static unsigned yt2_music_allocate(yt2_music *music, uint8_t channel)
{
    yt2_music *sound = music;
    unsigned index;
    unsigned best = 0u;
    uint16_t oldest = 0u;

    for (index = 0; index < sound->voice_count; index++) {
        if (sound->voice_state[index] == (uint8_t)(0x80u | channel)) {
            return index;
        }
    }
    for (index = 0; index < sound->voice_count; index++) {
        if (sound->voice_state[index] == 0xFFu) {
            return index;
        }
    }
    for (index = 0; index < sound->voice_count; index++) {
        if ((sound->voice_state[index] & 0x80u) != 0u) {
            return index;
        }
    }
    for (index = 0; index < sound->voice_count; index++) {
        uint16_t age = (uint16_t)(sound->sequencer_calls -
                                  sound->voice_age[index]);

        if (age >= oldest) {
            oldest = age;
            best = index;
        }
    }
    yt2_music_write(music, (uint8_t)(0xA0u + best),
                    (uint8_t)(sound->voice_freq[best] & 0xFFu));
    yt2_music_write(music, (uint8_t)(0xB0u + best),
                    (uint8_t)(sound->voice_freq[best] >> 8));
    return best;
}

static void yt2_music_note_off(yt2_music *music, uint8_t note)
{
    yt2_music *sound = music;
    unsigned index;

    if (sound->rhythm_mode != 0u && sound->channel >= 0x0Bu) {
        sound->rhythm_shadow = (uint8_t)(
            sound->rhythm_shadow & (uint8_t)~yt2_music_drum_bits[
                sound->channel - 0x0Bu]);
        yt2_music_write(music, 0xBDu, sound->rhythm_shadow);
        return;
    }
    for (index = 0; index < sound->voice_count; index++) {
        if (sound->voice_note[index] == note &&
            (sound->voice_state[index] & 0x0Fu) == sound->channel) {
            sound->voice_state[index] |= 0x80u;
            yt2_music_write(music, (uint8_t)(0xA0u + index),
                            (uint8_t)(sound->voice_freq[index] & 0xFFu));
            yt2_music_write(music, (uint8_t)(0xB0u + index),
                            (uint8_t)(sound->voice_freq[index] >> 8));
            return;
        }
    }
}

static void yt2_music_percussion(yt2_music *music, uint8_t note,
                                 uint8_t velocity)
{
    yt2_music *sound = music;
    unsigned drum = (unsigned)(sound->channel - 0x0Bu);
    unsigned slot = (unsigned)(sound->channel - 5u);
    int32_t volume;
    uint8_t value;
    uint8_t reg;

    if (drum >= 5u || slot >= 11u) {
        return;
    }
    sound->rhythm_shadow |= yt2_music_drum_bits[drum];
    volume = (int16_t)yt2_music_velocity[(velocity + 4u) >> 3];
    volume += sound->voice_volume[slot];
    if (volume < 0) {
        volume = 0;
    } else if (volume > 63) {
        volume = 63;
    }
    value = (uint8_t)((0x3Fu - volume) | sound->voice_ksl[slot]);
    reg = (uint8_t)(0x40u + yt2_music_drum_levels[drum] +
                    (drum == 0u ? 3u : 0u));
    yt2_music_write(music, reg, value);
    sound->voice_note[slot] = note;
    sound->voice_freq[slot] = yt2_music_frequency(music,
                                                  yt2_music_note_map[note]);
    yt2_music_write(music,
                    (uint8_t)(0xA0u + yt2_music_drum_offsets[drum]),
                    (uint8_t)(sound->voice_freq[slot] & 0xFFu));
    yt2_music_write(music,
                    (uint8_t)(0xB0u + yt2_music_drum_offsets[drum]),
                    (uint8_t)(sound->voice_freq[slot] >> 8));
    yt2_music_write(music, 0xBDu, sound->rhythm_shadow);
}

static void yt2_music_note_on(yt2_music *music, uint8_t note,
                              uint8_t velocity)
{
    yt2_music *sound = music;
    unsigned voice;
    uint8_t old_state;
    int32_t volume;
    uint8_t value;
    uint8_t map;
    uint8_t transposed;

    sound->last_note = note;
    sound->last_velocity = velocity;
    if (velocity == 0u) {
        yt2_music_note_off(music, note);
        return;
    }
    if (sound->channel < 16u && sound->gate[sound->channel] == 0u) {
        return;
    }
    if (sound->rhythm_mode != 0u && sound->channel >= 0x0Bu) {
        yt2_music_percussion(music, note, velocity);
        return;
    }
    voice = yt2_music_allocate(music, sound->channel);
    old_state = sound->voice_state[voice];
    sound->voice_state[voice] = sound->channel;
    if ((old_state & 0x7Fu) != sound->channel) {
        yt2_music_load_patch(music, voice, sound->program[sound->channel]);
    }
    volume = (int16_t)yt2_music_velocity[(velocity + 4u) >> 3];
    volume += sound->voice_volume[voice];
    if (volume < 0) {
        volume = 0;
    } else if (volume > 63) {
        volume = 63;
    }
    value = (uint8_t)((0x3Fu - volume) | sound->voice_ksl[voice]);
    yt2_music_write(music,
                    (uint8_t)(0x43u + yt2_music_operator_base[voice]), value);
    transposed = note;
    if ((unsigned)transposed + sound->transpose < 128u) {
        transposed = (uint8_t)(transposed + sound->transpose);
    } else {
        transposed = 127u;
    }
    map = yt2_music_note_map[transposed];
    sound->voice_map[voice] = map;
    sound->voice_note[voice] = note;
    sound->voice_freq[voice] = yt2_music_frequency(music, map);
    sound->voice_age[voice] = sound->sequencer_calls;
    yt2_music_write(music, (uint8_t)(0xA0u + voice),
                    (uint8_t)(sound->voice_freq[voice] & 0xFFu));
    yt2_music_write(music, (uint8_t)(0xB0u + voice),
                    (uint8_t)((sound->voice_freq[voice] >> 8) | 0x20u));
}

static void yt2_music_control(yt2_music *music, uint8_t controller,
                              uint8_t value)
{
    yt2_music *sound = music;
    unsigned index;
    int16_t bend;

    switch (controller) {
    case 0x66u:
        yt2_music_set_status(music, value);
        break;
    case 0x67u:
        yt2_music_load_default_patches(music);
        sound->rhythm_mode = value != 0u ? 1u : 0u;
        sound->voice_count = value != 0u ? 6u : 9u;
        sound->rhythm_shadow = value != 0u ? 0xE0u : 0xC0u;
        yt2_music_write(music, 0xBDu, sound->rhythm_shadow);
        break;
    case 0x68u:
    case 0x69u:
        bend = (int16_t)(int8_t)value;
        if (controller == 0x69u) {
            bend = (int16_t)-bend;
        }
        bend = (int16_t)(bend / 4);
        sound->bend[sound->channel] = bend;
        for (index = 0; index < sound->voice_count; index++) {
            if ((sound->voice_state[index] & 0x0Fu) == sound->channel) {
                sound->voice_freq[index] = yt2_music_frequency(
                    music, sound->voice_map[index]);
                yt2_music_write(music, (uint8_t)(0xA0u + index),
                                (uint8_t)(sound->voice_freq[index] & 0xFFu));
                yt2_music_write(music, (uint8_t)(0xB0u + index),
                                (uint8_t)((sound->voice_freq[index] >> 8) |
                                         ((sound->voice_state[index] & 0x80u)
                                              ? 0u
                                              : 0x20u)));
            }
        }
        break;
    default:
        break;
    }
}

static void yt2_music_program(yt2_music *music, uint8_t program)
{
    yt2_music *sound = music;
    unsigned index;

    if (sound->instrument_count == 0u) {
        return;
    }
    program = (uint8_t)(program % sound->instrument_count);
    sound->program[sound->channel] = program;
    for (index = 0; index < sound->voice_count; index++) {
        if ((sound->voice_state[index] & 0x0Fu) == sound->channel) {
            yt2_music_load_patch(music, index, program);
        }
    }
}

static void yt2_music_silence(yt2_music *music)
{
    yt2_music *sound = music;
    int index;
    uint8_t reg;

    for (index = (int)sound->voice_count - 1; index >= 0; index--) {
        yt2_music_write(music, (uint8_t)(0x80u + index), 0x13u);
        if (sound->voice_state[index] <= 0x7Fu) {
            yt2_music_write(music, (uint8_t)(0xA0u + index),
                            (uint8_t)(sound->voice_freq[index] & 0xFFu));
            yt2_music_write(music, (uint8_t)(0xB0u + index),
                            (uint8_t)(sound->voice_freq[index] >> 8));
        }
    }
    sound->rhythm_shadow &= 0xE0u;
    yt2_music_write(music, 0xBDu, sound->rhythm_shadow);
    for (reg = 0x90u; reg <= 0x95u; reg++) {
        yt2_music_write(music, reg, 0xFFu);
    }
}

static uint32_t yt2_music_read_vlq(yt2_music *music)
{
    yt2_music *sound = music;
    uint32_t value = 0u;
    uint8_t byte;

    do {
        byte = music->block[sound->music_pos++];
        value = (value << 7) | (uint32_t)(byte & 0x7Fu);
    } while ((byte & 0x80u) != 0u && sound->music_pos < 65536u);
    return value;
}

static uint8_t yt2_music_read8(yt2_music *music)
{
    yt2_music *sound = music;

    return music->block[sound->music_pos++];
}

static void yt2_music_jump(yt2_music *music, uint32_t offset)
{
    yt2_music *sound = music;

    sound->music_pos = (uint32_t)((int32_t)sound->music_pos +
                                  (int32_t)offset);
}

static void yt2_music_sequencer(yt2_music *music)
{
    yt2_music *sound = music;
    int stopped;

    sound->sequencer_calls++;
    for (;;) {
        uint8_t first;
        uint8_t note;
        uint8_t velocity;
        uint32_t delay;
        uint32_t jump;

        if (sound->music_pos >= 65536u) {
            sound->delay_active = 0;
            sound->tick_active = 0;
            return;
        }
        first = music->block[sound->music_pos];
        if ((first & 0x80u) != 0u) {
            sound->music_pos++;
            sound->command = (uint8_t)((first >> 4) - 8u);
            sound->channel = (uint8_t)(first & 0x0Fu);
        }
        stopped = 0;
        switch (sound->command) {
        case 0:                 /* 8n note-off */
            note = yt2_music_read8(music);
            (void)yt2_music_read8(music);
            yt2_music_note_off(music, note);
            break;
        case 1:                 /* 9n note-on */
            note = yt2_music_read8(music);
            velocity = yt2_music_read8(music);
            yt2_music_note_on(music, note, velocity);
            break;
        case 2:                 /* An polyphonic aftertouch: ignored */
            (void)yt2_music_read8(music);
            (void)yt2_music_read8(music);
            break;
        case 3:                 /* Bn controller */
            note = yt2_music_read8(music);
            velocity = yt2_music_read8(music);
            yt2_music_control(music, note, velocity);
            break;
        case 4:                 /* Cn program */
            yt2_music_program(music, yt2_music_read8(music));
            break;
        case 5:                 /* Dn channel aftertouch: ignored */
            (void)yt2_music_read8(music);
            break;
        case 6:                 /* En pitch bend: ignored */
            (void)yt2_music_read8(music);
            (void)yt2_music_read8(music);
            break;
        default:                /* Fn */
            switch (sound->channel) {
            case 0x0u:          /* F0 callback + jump */
                sound->music_pos++;
                jump = yt2_music_read_vlq(music);
                yt2_music_jump(music, jump);
                break;
            case 0x0Cu:         /* FC stop */
                stopped = 1;
                break;
            case 0x0Fu:         /* FF marker + jump, or FF 2F stop */
                note = yt2_music_read8(music);
                if (note == 0x2Fu) {
                    stopped = 1;
                } else {
                    jump = yt2_music_read_vlq(music);
                    yt2_music_jump(music, jump);
                }
                break;
            case 0x07u:         /* F7 jump */
                jump = yt2_music_read_vlq(music);
                yt2_music_jump(music, jump);
                break;
            case 0x02u:         /* F2: 2-byte payload */
                (void)yt2_music_read8(music);
                (void)yt2_music_read8(music);
                break;
            case 0x03u:         /* F3: 1-byte payload */
                (void)yt2_music_read8(music);
                break;
            default:            /* F1, F4..F6, F8..FB, FD, FE */
                break;
            }
            break;
        }
        if (stopped != 0) {
            sound->state = 0u;
            sound->delay_active = 0;
            sound->tick_active = 0;
            /* The driver's stop (sub_1376) silences every voice and clears
               the rhythm shadow before it reports idle. */
            yt2_music_silence(music);
            yt2_music_set_status(music, 0u);
            if (sound->repeat_count != 0) {
                sound->music_pos = sound->restart_pos;
                sound->state = 1u;
                sound->delay = (int32_t)yt2_music_read_vlq(music);
                sound->delay_active = 1;
                yt2_music_schedule(music);
                if (sound->repeat_count != -1) {
                    sound->repeat_count--;
                }
            }
            sound->ctrl_pending = 1;
            return;
        }
        delay = yt2_music_read_vlq(music);
        if (delay == 0u) {
            continue;
        }
        sound->delay = (int32_t)(delay - 1u);
        sound->delay_active = 1;
        return;
    }
}

static void yt2_music_tick(yt2_music *music)
{
    yt2_music *sound = music;

    if (sound->state != 1u || !sound->delay_active) {
        return;
    }
    if (sound->delay > 0) {
        sound->delay--;
        return;
    }
    yt2_music_sequencer(music);
}

void yt2_music_set_pending(yt2_music *music, unsigned int id)
{
    if (music != NULL) {
        music->svc_pending = (uint16_t)id;
    }
}

int yt2_music_playing(const yt2_music *music)
{
    return music != NULL && music->status_byte != 0u;
}

void yt2_music_set_fm_port(yt2_music *music, unsigned int port)
{
    if (music != NULL) {
        music->fm_port = (uint16_t)port;
    }
}

void yt2_music_set_enabled(yt2_music *music, int on)
{
    if (music != NULL) {
        music->enabled = on != 0;
    }
}

void yt2_music_attach(yt2_music *music, yt2_presenter *presenter,
                      yt2_folder_out *out)
{
    if (music != NULL) {
        music->presenter = presenter;
        music->out = out;
    }
}

void yt2_music_set_log(yt2_music *music, FILE *stream)
{
    if (music != NULL) {
        music->log = stream;
    }
}

int yt2_music_init(yt2_music *music)
{
    FILE *log;

    if (music == NULL) {
        return YT2_STATUS_ERROR;
    }
    log = music->log; /* a pre-set diagnostics log survives reset */
    memset(music, 0, sizeof(*music));
    music->log = log;
    music->block = (uint8_t *)calloc(1u, YT2_MUSIC_BLOCK_SIZE);
    if (music->block == NULL) {
        return YT2_STATUS_ERROR;
    }
    music->enabled = 1;
    music->fm_port = YT2_MUSIC_FM_PORT;
    music->state = 0u;
    music->voice_count = 9u;
    music->rhythm_shadow = 0xC0u;
    music->pit_divisor = 0x48D3u;
    music->bios_reload = 0xFFFFu;
    music->last_divisor = 0x48D3u;
    music->volume_current = 0xFFu;
    music->volume_target = 0xFFu;
    music->ctrl_pending = 1;
    music->install_pending = 1;
    memset(music->gate, 0x01, sizeof(music->gate));
    /* Installer snapshot (sub_19AF): waveform select on, CSM off,
       queued ahead of every other write. */
    music->install_pending = 0;
    yt2_music_write(music, 0x01u, 0x20u);
    yt2_music_write(music, 0x08u, 0x00u);
    yt2_music_reset(music);
    return YT2_STATUS_OK;
}

void yt2_music_done(yt2_music *music)
{
    if (music != NULL) {
        free(music->block);
        music->block = NULL;
    }
}

void yt2_music_reset(yt2_music *music)
{
    if (music == NULL) {
        return;
    }
    music->repeat_count = 0;
    music->volume_current = 0xFFu;
    music->volume_target = 0xFFu;
    if (music->state != 0u) {
        music->state = 0u;
        music->delay_active = 0;
        music->tick_active = 0;
        yt2_music_silence(music);
        yt2_music_set_status(music, 0u);
    }
    yt2_music_reset_voices(music);
    memset(music->gate, 0x01, sizeof(music->gate));
    music->instrument_count = 0x10u;
    music->inst_table = yt2_music_default_instruments;
    music->inst_table_end =
        yt2_music_default_instruments +
        sizeof(yt2_music_default_instruments);
    yt2_music_load_default_patches(music);
    music->pit_divisor = 0x48D3u;
    music->last_divisor = 0x48D3u;
    music->transpose = 0u;
    music->ctrl_pending = 1;
}

void yt2_music_play(yt2_music *music, const yt2_world *world,
                    unsigned int id, uint32_t pit_now)
{
    uint16_t tempo;

    if (music == NULL || !music->enabled) {
        return;
    }
    music->pit_now = pit_now;
    music->pit_stamp = pit_now;
    music->music_id = (uint16_t)id;
    if (id == 0u) {
        return;
    }
    if (music->status_byte != 0u) {
        return; /* driver busy: request remembered only */
    }
    if (!yt2_music_load_block(music, world, id)) {
        return;
    }
    /* Cmd 2: instrument table at block+6, count at block+24h. */
    music->instrument_count =
        (uint8_t)yt2_music_read16(music->block + 0x24u);
    music->inst_table = music->block + yt2_music_read16(music->block + 6u);
    music->inst_table_end = music->block + YT2_MUSIC_BLOCK_SIZE;
    yt2_music_reset_voices(music);
    yt2_music_load_default_patches(music);
    /* Cmd 4: tempo divisor 0x1234DC / word[block+0Ch]. */
    tempo = yt2_music_read16(music->block + 0x0Cu);
    if (tempo == 0u) {
        return;
    }
    music->pit_divisor = (uint16_t)(0x1234DCu / tempo);
    music->last_divisor = music->pit_divisor;
    /* Cmd 6: start the stream at block+8. */
    music->music_pos = yt2_music_read16(music->block + 8u);
    music->restart_pos = music->music_pos;
    memset(music->bend, 0, sizeof(music->bend));
    memset(music->voice_state, 0xFF, 9u);
    music->delay = (int32_t)yt2_music_read_vlq(music);
    music->delay_active = 1;
    music->sequencer_calls = 0u;
    yt2_music_reset_voices(music);
    music->state = 1u;
    yt2_music_set_status(music, 0xFFu);
    yt2_music_schedule(music);
    music->ctrl_pending = 1;
}

void yt2_music_stop(yt2_music *music)
{
    if (music == NULL || music->state == 0u) {
        return;
    }
    music->state = 0u;
    music->delay_active = 0;
    music->tick_active = 0;
    yt2_music_silence(music);
    yt2_music_set_status(music, 0u);
    music->ctrl_pending = 1;
}

void yt2_music_advance(yt2_music *music, uint32_t pit_now)
{
    unsigned int guard = 0u;

    if (music == NULL) {
        return;
    }
    music->pit_now = pit_now;
    /* Music-service countdown (TickISR dec of v_50F4). */
    if (music->svc_gate && music->svc_countdown > 0u) {
        if (--music->svc_countdown == 0u) {
            music->svc_gate = 0;
            music->svc_due = 1;
        }
    }
    while (music->tick_active && pit_now >= music->next_tick_pit) {
        uint32_t interval =
            music->pit_divisor != 0u ? music->pit_divisor : 1u;

        music->pit_stamp = music->next_tick_pit;
        music->next_tick_pit += interval;
        yt2_music_tick(music);
        if (++guard > 100000u) {
            break;
        }
    }
    music->pit_stamp = pit_now;
}

void yt2_music_service(yt2_music *music, const yt2_world *world,
                       const struct yt2_party *party, int ready)
{
    unsigned int id;

    if (music == NULL || !music->enabled) {
        return;
    }
    if (music->status_byte != 0u) {
        return;
    }
    if (music->svc_due) {
        id = music->svc_pending;
        if (id == 0u && party != NULL) {
            unsigned int scene = party->scene;

            id = scene >= 0x1A4u && scene <= 0x474u ? party->music_id
                                                    : party->hdr54;
        }
        if (id != 0u && ready) {
            music->svc_due = 0;
            music->music_id = (uint16_t)id;
            yt2_music_play(music, world, id, music->pit_now);
        }
        return;
    }
    if (!music->svc_gate) {
        music->svc_countdown = 20u;
        music->svc_gate = 1;
    }
}
