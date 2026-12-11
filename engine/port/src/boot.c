#include "yt2/boot.h"

#include "yt2/ingamemenu.h"
#include "yt2/status.h"
#include "yt2/text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BOOT_PICTURE_WIDTH 318
#define BOOT_PICTURE_HEIGHT 198

#define STORY_TEXT_SHADOW 0x93u
#define STORY_TEXT_COLOR 0x98u
#define STORY_TEXT_LINE 6

static const char *const story_sleep_lines[] = {
    "NIGHT HAS FALLEN, AND AS YOU SLEEP, YOU DREAM OF",
    "YOUR RECENT ADVENTURE... "
};

static const char *const story_knock_lines[] = {
    "A LOUD KNOCK ON THE DOOR STARTLES YOU FROM",
    "YOUR SLEEP."
};

typedef struct boot_picture_scene {
    unsigned int group;
    unsigned int picture;
    int x;
    int y;
} boot_picture_scene;

static const boot_picture_scene boot_pictures[YT2_BOOT_SCENE_COUNT] = {
    [YT2_BOOT_WEBFOOT] = {0u, 16u, 1, 1},
    [YT2_BOOT_ATTRACT_COMBAT] = {0u, 17u, 1, 0},
    [YT2_BOOT_ATTRACT_MAGIC] = {0u, 18u, 1, 0},
    [YT2_BOOT_ATTRACT_DRAGONS] = {0u, 19u, 1, 0},
    [YT2_BOOT_ATTRACT_TOWER] = {0u, 20u, 1, 0},
    [YT2_BOOT_ATTRACT_SHOP] = {0u, 21u, 1, 0},
    [YT2_BOOT_TITLE] = {0u, 22u, 1, 0},
    [YT2_BOOT_MENU] = {0u, 2u, 1, 1}
};

const char *yt2_boot_scene_name(yt2_boot_scene scene)
{
    switch (scene) {
    case YT2_BOOT_WEBFOOT:
        return "webfoot";
    case YT2_BOOT_STORY_SLEEP:
        return "story-sleep";
    case YT2_BOOT_STORY_KNOCK:
        return "story-knock";
    case YT2_BOOT_ATTRACT_COMBAT:
        return "attract-combat";
    case YT2_BOOT_ATTRACT_MAGIC:
        return "attract-magic";
    case YT2_BOOT_ATTRACT_DRAGONS:
        return "attract-dragons";
    case YT2_BOOT_ATTRACT_TOWER:
        return "attract-tower";
    case YT2_BOOT_ATTRACT_SHOP:
        return "attract-shop";
    case YT2_BOOT_TITLE:
        return "title";
    case YT2_BOOT_MENU:
        return "menu";
    case YT2_BOOT_SCENE_COUNT:
    default:
        return "unknown";
    }
}

static void story_text(yt2_surface *surface, const char *const *lines,
                       size_t line_count, int x, int y)
{
    for (size_t line = 0; line < line_count; line++) {
        yt2_text_draw(surface, x, y + (int)line * STORY_TEXT_LINE,
                      lines[line], STORY_TEXT_SHADOW);
    }
    for (size_t line = 0; line < line_count; line++) {
        yt2_text_draw(surface, x - 1, y - 1 + (int)line * STORY_TEXT_LINE,
                      lines[line], STORY_TEXT_COLOR);
    }
}

/* fn_18F17: B1's central error abort. The code indexes the S18C6
   message table (DS strings verified against SWREG.EXE); code -1
   (and any out-of-range code) prints the default entry. The host
   prints the message and exits with the code, as int 21h AH=4Ch. */
static const char *const yt2_error_messages[20] = {
    "Calling program error.\n\r",
    "Memory allocation error.\n\r",
    "Problem with PICTURE.VGA.\n\r",
    "Problem with pallette data.\n\r",
    "Required Expanded Memory Manager (EMM Ver 4.0 or later)\n\r"
    "was not found or is not functioning properly.\n\r",
    "Minimum of 1MB Expanded RAM must be available.\n\r",
    "An EMM mapping error has occurred.\n\r",
    "Problem with music or sound data.\n\r",
    "Problem with a driver.\n\r",
    "Problem with WORLD.DAT.\n\r",
    "Problem with CURGAME.\n\r"
    "You need to run the install process first.\n\r",
    "Problem with a SAVED GAME file.\n\r",
    "Expanded memory allocation error.\n\r",
    "Problem retreiving text data.\n\r",
    "Problem retreiving NPC data.\n\r",
    "Problem retreiving conversation data.\n\r",
    ".\n\r",
    ".\n\r",
    "Please run Yendorian Tales Chapter 2 from CH2.BAT\n\r",
    "Please run Yendorian Tales Chapter 2 from CH2.BAT\n\r",
};

void yt2_error_abort(int code)
{
    const char *message =
        code >= 1 && code <= 19 ? yt2_error_messages[code]
                                : yt2_error_messages[0];

    fprintf(stderr, "%s", message);
    exit(code);
}

int yt2_boot_render(yt2_surface *surface, const yt2_pictures *pictures,
                    yt2_boot_scene scene)
{
    const boot_picture_scene *scene_picture;
    const uint8_t *image;

    if (surface == NULL || surface->pixels == NULL || pictures == NULL ||
        scene >= YT2_BOOT_SCENE_COUNT) {
        return YT2_STATUS_ERROR;
    }

    yt2_surface_clear(surface, 0u);
    switch (scene) {
    case YT2_BOOT_STORY_SLEEP:
        story_text(surface, story_sleep_lines,
                   sizeof(story_sleep_lines) / sizeof(story_sleep_lines[0]),
                   10, 174);
        return YT2_STATUS_OK;
    case YT2_BOOT_STORY_KNOCK:
        story_text(surface, story_knock_lines,
                   sizeof(story_knock_lines) / sizeof(story_knock_lines[0]),
                   34, 174);
        return YT2_STATUS_OK;
    case YT2_BOOT_WEBFOOT:
    case YT2_BOOT_ATTRACT_COMBAT:
    case YT2_BOOT_ATTRACT_MAGIC:
    case YT2_BOOT_ATTRACT_DRAGONS:
    case YT2_BOOT_ATTRACT_TOWER:
    case YT2_BOOT_ATTRACT_SHOP:
    case YT2_BOOT_TITLE:
    case YT2_BOOT_MENU:
        break;
    case YT2_BOOT_SCENE_COUNT:
    default:
        return YT2_STATUS_ERROR;
    }

    scene_picture = &boot_pictures[scene];
    image = yt2_picture_data(pictures, scene_picture->group,
                             scene_picture->picture);
    if (image == NULL) {
        return YT2_STATUS_ERROR;
    }
    return yt2_surface_blit(surface, scene_picture->x, scene_picture->y,
                            image, BOOT_PICTURE_WIDTH, BOOT_PICTURE_HEIGHT);
}

int yt2_boot_palette(const yt2_world *world, yt2_boot_scene scene,
                     yt2_palette *palette)
{
    const yt2_palette *base;

    if (world == NULL || palette == NULL ||
        scene >= YT2_BOOT_SCENE_COUNT) {
        return YT2_STATUS_ERROR;
    }
    base = yt2_world_palette(world, scene == YT2_BOOT_WEBFOOT ? 8u : 0u);
    if (base == NULL) {
        return YT2_STATUS_ERROR;
    }
    *palette = *base;

    if (scene == YT2_BOOT_STORY_SLEEP || scene == YT2_BOOT_STORY_KNOCK) {
        /* The story screens light only the text range of palette 0. */
        memset(palette->rgb, 0, YT2_PALETTE_SIZE);
        memcpy(palette->rgb + 0x90u * YT2_PALETTE_ENTRY_SIZE,
               base->rgb + 0x90u * YT2_PALETTE_ENTRY_SIZE,
               0x10u * YT2_PALETTE_ENTRY_SIZE);
    }
    return YT2_STATUS_OK;
}

static int boot_lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

/* fn_07010: byte-wise tail scan. A '/' dispatches the next byte
   (case-folded); P/B/W consume their letter, N consumes N then
   requires contiguous O then M/S; unknown letters re-examine as
   plain bytes (so "//P" still dispatches P). Signed-count loop:
   a dispatch at the last byte reads the terminator (no match). */
void yt2_boot_switches_scan(const char *tail, size_t len,
                            yt2_boot_switches *out)
{
    size_t i = 0u;

    if (tail == NULL || out == NULL) {
        return;
    }
    while (i < len) {
        char c = tail[i++];

        if (c != '/') {
            continue;
        }
        if (i >= len) {
            return;
        }
        switch (boot_lower((unsigned char)tail[i])) {
        case 'p':
            out->p = 1;
            i++;
            break;
        case 'b':
            out->b = 1;
            i++;
            break;
        case 'w':
            out->w = 1;
            i++;
            break;
        case 'n':
            i++;
            if (i >= len) {
                return;
            }
            if (boot_lower((unsigned char)tail[i]) != 'o') {
                break;
            }
            i++;
            if (i >= len) {
                return;
            }
            if (boot_lower((unsigned char)tail[i]) == 'm') {
                out->no_music = 1;
                i++;
            } else if (boot_lower((unsigned char)tail[i]) == 's') {
                out->no_sfx = 1;
                i++;
            }
            break;
        default:
            break;
        }
    }
}

static char boot_env_at(const char *s, size_t i)
{
    /* Past-the-end reads see the DOS NUL terminator. */
    size_t len = 0u;

    while (s[len] != '\0') {
        len++;
    }
    return i < len ? s[i] : '\0';
}

static int boot_hexval(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

/* sub_SoundParseEnv + SBFMDRV validation (see boot.h). The A/I
   field scans are case-insensitive over the whole BLASTER value;
   the game decode weights raw (c-'0') bytes 256/16/1 with no
   validation, the driver hex-parses properly and accepts only
   {220,240,260,280}. DMA is never parsed by either. */
void yt2_boot_sound_decide(const char *sound, const char *blaster,
                           yt2_boot_sound *out)
{
    size_t a = 0u;
    size_t i;
    int have_a = 0;
    int have_i = 0;
    unsigned int base = 0u;

    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->port = 0x220u;
    out->fm_port = 0x228u;
    out->irq = 7u;
    /* Native B2 default: with no DOS sound env at all (both
       variables absent), synthesize the canonical pair the
       shipped launchers used to export (A220 I7, FM 228h), so
       yt2p-play DIR has usable music/SFX out of the box. Either
       variable present (even empty) applies the B1 rules below
       strictly, honoring an explicit operator setting. */
    if (sound == NULL && blaster == NULL) {
        out->gate_ok = 1;
        out->driver_ok = 1;
        out->enabled = 1;
        return;
    }
    if (sound == NULL || blaster == NULL) {
        return;
    }
    for (i = 0u; blaster[i] != '\0'; i++) {
        if (!have_a && boot_lower((unsigned char)blaster[i]) == 'a') {
            a = i;
            have_a = 1;
        }
        if (!have_i && boot_lower((unsigned char)blaster[i]) == 'i') {
            char n = boot_env_at(blaster, i + 1u);

            out->irq = (unsigned int)(uint8_t)(n - '0');
            have_i = 1;
        }
    }
    if (!have_a) {
        return;
    }
    {
        static const unsigned int weights[3] = {256u, 16u, 1u};
        unsigned int k;

        out->port = 0u;
        for (k = 0u; k < 3u; k++) {
            char c = boot_env_at(blaster, a + 1u + k);

            out->port = (out->port +
                         (unsigned int)(uint8_t)(c - '0') * weights[k]) &
                        0xFFFFu;
        }
    }
    if (!have_i) {
        return;
    }
    out->gate_ok = 1;
    {
        unsigned int k;
        int ok = 1;

        base = 0u;
        for (k = 0u; k < 3u; k++) {
            int v = boot_hexval(boot_env_at(blaster, a + 1u + k));

            if (v < 0) {
                ok = 0;
                break;
            }
            base = base * 16u + (unsigned int)v;
        }
        if (ok && (base == 0x220u || base == 0x240u || base == 0x260u ||
                   base == 0x280u)) {
            out->driver_ok = 1;
            out->fm_port = base + 8u;
        }
    }
    out->enabled = out->gate_ok && out->driver_ok;
}

void yt2_boot_sound_env(yt2_boot_sound *out)
{
    yt2_boot_sound_decide(getenv("SOUND"), getenv("BLASTER"), out);
}

int yt2_boot_enhanced_value(const char *mode)
{
    return mode != NULL && strcmp(mode, "enhanced") == 0;
}

int yt2_boot_enhanced(void)
{
    return yt2_boot_enhanced_value(getenv("YT2_MODE"));
}

static int boot_exists(const char *dir, const char *name)
{
    char path[1088];
    FILE *probe;

    snprintf(path, sizeof(path), "%s/%s", dir, name);
    probe = fopen(path, "rb");
    if (probe == NULL) {
        return 0;
    }
    fclose(probe);
    return 1;
}

int yt2_boot_decide(const char *dir, yt2_boot_plan *plan)
{
    char name[16];
    unsigned int i;

    if (dir == NULL || plan == NULL) {
        return YT2_STATUS_ERROR;
    }
    plan->curgame = (unsigned int)boot_exists(dir, "CURGAME");
    plan->slots = 0u;
    for (i = 0u; i < YT2_INGAMEMENU_SLOTS; i++) {
        snprintf(name, sizeof(name), "SAVGAME%u", i + 1u);
        if (boot_exists(dir, name)) {
            plan->slots |= 1u << i;
        }
    }
    if (plan->slots != 0u) {
        plan->kind = YT2_BOOT_PLAN_LOAD;
    } else if (plan->curgame) {
        plan->kind = YT2_BOOT_PLAN_TITLE;
    } else {
        plan->kind = YT2_BOOT_PLAN_FULL;
    }
    return YT2_STATUS_OK;
}
