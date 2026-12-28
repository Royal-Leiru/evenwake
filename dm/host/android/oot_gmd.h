// SPDX-License-Identifier: GPL-3.0-or-later
// Ocarina of Time's game data (gmd::GameDataMgr, dm/games/0400486024DEC000/README.md, "Game data"), read by the bottom screen: each value by the hash of its name, through the game's own tables.
#pragma once
#include <stdint.h>
#include <string.h>
uint32_t gd_hash(const char *name);                    // MurmurHash3, 32 bits, seed 0: a name's key in every table
int gd_int(uint32_t key, int32_t *v);                  // each: 1 when read, 0 when the build, the save or the key is not there
int gd_uint(uint32_t key, uint32_t *v);
int gd_bool(uint32_t key);                             // -1 unknown, else 0 or 1
int gd_flag(uint64_t id);                              // the same of an actor, by its number in the scene's file (a Gold Skulltula's token: the number with bit 1 turned)
int gd_enum(uint32_t key, uint32_t *v);                // the hash of the current value's name
int gd_float(uint32_t key, float *v);
int gd_vec(uint32_t key, float v[3]);
int gd_text(uint32_t key, char *out, size_t n);
int gd_field(uint32_t key, uint32_t name, uint32_t *v);   // a structure's member: the member's own key
int gd_rooms(const char *dungeon, int n, uint8_t *in);    // which of a dungeon's rooms the player has been in; 0 when that cannot be told
