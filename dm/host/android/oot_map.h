// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#define OOT_MAP_SHAPE 0.72f   // every map picture is 2000 x 1440
enum { OOT_MAP_NONE, OOT_MAP_FIELD, OOT_MAP_DUNGEON };
struct oot_map_state { int kind, serial, floors, first, floor, been; float u, v; };   // been: the floors the player has been on, a bit each from the lowest
void oot_map_update(struct oot_map_state *s);
const char *oot_map_place(void);
