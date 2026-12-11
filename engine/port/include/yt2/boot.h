#ifndef YT2_BOOT_H
#define YT2_BOOT_H

#include "yt2/palette.h"
#include "yt2/pictures.h"
#include "yt2/surface.h"
#include "yt2/world.h"

#include <stddef.h>

/*
 * The static scenes of the start-up sequence.  The original fades between
 * them and plays the animated story cutscene in between; this module composes
 * the pictures, palettes and text that the cutscene settles on.
 */

typedef enum yt2_boot_scene {
    YT2_BOOT_WEBFOOT = 0,
    YT2_BOOT_STORY_SLEEP,
    YT2_BOOT_STORY_KNOCK,
    YT2_BOOT_ATTRACT_COMBAT,
    YT2_BOOT_ATTRACT_MAGIC,
    YT2_BOOT_ATTRACT_DRAGONS,
    YT2_BOOT_ATTRACT_TOWER,
    YT2_BOOT_ATTRACT_SHOP,
    YT2_BOOT_TITLE,
    YT2_BOOT_MENU,
    YT2_BOOT_SCENE_COUNT
} yt2_boot_scene;

/* Human-readable scene name for logs and test failures. */
const char *yt2_boot_scene_name(yt2_boot_scene scene);

/* Compose one scene into an already-sized surface. */
/* fn_18F17: print the B1 error message for code and exit with it. */
void yt2_error_abort(int code);

int yt2_boot_render(yt2_surface *surface, const yt2_pictures *pictures,
                    yt2_boot_scene scene);

/* The palette the scene settles on, derived from the shipped data. */
int yt2_boot_palette(const yt2_world *world, yt2_boot_scene scene,
                     yt2_palette *palette);

/*
 * Enhanced boot (YT2_MODE=enhanced in the environment). Vanilla always
 * starts a fresh party and plays the intro; enhanced resumes when the
 * game directory holds prior state: any save slot boots straight to
 * the game menu, a lone CURGAME boots a fresh party to the title
 * menu (intro skipped, CURGAME never read), and an empty directory
 * boots vanilla (fresh party + intro + title).
 */
typedef enum yt2_boot_plan_kind {
    YT2_BOOT_PLAN_FULL = 0,
    YT2_BOOT_PLAN_TITLE,
    YT2_BOOT_PLAN_LOAD
} yt2_boot_plan_kind;

typedef struct yt2_boot_plan {
    yt2_boot_plan_kind kind;
    unsigned int curgame; /* CURGAME exists */
    unsigned int slots;   /* bit i (0-based): SAVGAME(i+1) exists */
} yt2_boot_plan;

/* Nonzero when the process runs in enhanced mode. */
int yt2_boot_enhanced(void);

/* The same decision for an explicit mode value (pure, for tests). */
int yt2_boot_enhanced_value(const char *mode);

/*
 * B1 command-line switches (fn_07010): the PSP tail is scanned
 * byte-wise; any '/' dispatches one case-folded letter (p/b/w/n).
 * /NOM and /NOS need contiguous N-O-M/S. Bits accumulate by OR.
 * /P is set then cleared by start before any consumer (dead bit);
 * /B is the CH2.BAT batch gate; native tools accept it but do not
 * require it. Parsed here, applied by tools.
 */
typedef struct yt2_boot_switches {
    int p;
    int b;
    int w;
    int no_music; /* /NOM */
    int no_sfx;   /* /NOS */
} yt2_boot_switches;

/* Scan a DOS tail (bytes, explicit length) into *out (accumulating). */
void yt2_boot_switches_scan(const char *tail, size_t len,
                            yt2_boot_switches *out);

/*
 * Sound boot decision (fn_SoundInit over sub_SoundParseEnv +
 * SBFMDRV env validation): the game gate searches SOUND= then
 * BLASTER= (A-base decode + a following I-field must exist);
 * the resident driver accepts only FM bases {220,240,260,280}
 * (stream port = base+8). Both variables absent (NULL)
 * synthesizes the canonical native default (A220 I7); either
 * present (even empty) applies the B1 rules strictly.
 * enabled = gate && driver.
 */
typedef struct yt2_boot_sound {
    int gate_ok;
    int driver_ok;
    int enabled;
    unsigned int port;    /* game-decoded A-base (stored, unused) */
    unsigned int fm_port; /* stream port (base+8 when driver_ok) */
    unsigned int irq;
} yt2_boot_sound;

/* Pure decision for explicit env values (NULL = variable absent). */
void yt2_boot_sound_decide(const char *sound, const char *blaster,
                           yt2_boot_sound *out);

/* getenv("SOUND")/getenv("BLASTER") wrapper. */
void yt2_boot_sound_env(yt2_boot_sound *out);

/* Scan dir for CURGAME/SAVGAME1..6 (existence only; loading validates). */
int yt2_boot_decide(const char *dir, yt2_boot_plan *plan);

#endif /* YT2_BOOT_H */
