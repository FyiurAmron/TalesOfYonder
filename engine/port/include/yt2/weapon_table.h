#ifndef YT2_WEAPON_TABLE_H
#define YT2_WEAPON_TABLE_H

#include <stdint.h>

/* DGROUP 6B84h repair threshold table (see weapon_table.c). */
extern const uint8_t yt2_weapon_table_data[];
extern const unsigned int yt2_weapon_table_size;
uint16_t yt2_weapon_table_at(int ax_base, int tier_off, int word);

#endif /* YT2_WEAPON_TABLE_H */
