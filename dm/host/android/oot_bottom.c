// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen for The Legend of Zelda: Ocarina of Time (Switch 2), main build e0f3ccfaf50065ae: the numbers BottomScreen.java shows. Read only: nothing here writes to the game.
//
// Counts, the item on ZR, the player's place and heading: the game data (oot_gmd.h), by name. The map: oot_map.c. The quests: oot_quest.c.
// Heading and the item's count follow the game's own rules: the map's own heading (Player_Rot_For_Map, degrees counter-clockwise from north), a bow's arrows, a slingshot's seeds.
#include "hle.h"
#include "dm.h"
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oot_gmd.h"
#include "oot_map.h"

enum { LIFE, LIFE_MAX, MAGIC, MAGIC_MAX, RUPEES, ITEM, ITEM_COUNT, TOKENS, PIECES, MAP_U, MAP_V, HEADING, MAP_KIND, MAP_SERIAL, FLOOR, FLOORS, FLOOR_FIRST, FLOOR_BEEN, QUEST_SERIAL, STATUS_N };   // BottomScreen.S_*

// The items that go on ZR, as the game data names them (PlayerStatus.AssignableItem); the picture of each in UI/Tex/Icon; what is counted for it, NULL for an item that is not used up
static const struct { const char *name, *icon, *count; } ITEMS[] = {
    {"Empty", NULL, NULL}, {"DekuStick", "Item_DekuStick", "Item_DekuStick"}, {"DekuNut", "Item_DekuNut", "Item_DekuNut"}, {"Bomb", "Item_Bomb", "Item_Bomb"}, {"Boomerang", "Item_Boomerang", NULL},
    {"SlingShot", "Weapon_Range_SlingShot", "Item_DekuSeed"}, {"Hookshot", "Item_Hookshot", NULL}, {"Longshot", "Item_Longshot", NULL}, {"Hammer", "Item_Hammer", NULL}, {"GlassTruth", "Armor_GlassTruth", NULL},
    {"Bombchu", "Item_Bombchu", "Item_Bombchu"}, {"DinFire", "Item_DinFire", NULL}, {"FaroreWind", "Item_FaroreWind", NULL}, {"NayruLove", "Item_NayruLove", NULL}, {"MagicBean", "Item_MagicBean", "Item_MagicBean"},
    {"FishingRod", "Item_FishingRod", NULL}, {"Lure", "Weapon_Lure", NULL}, {"SinkLure", "Weapon_SinkingLure", NULL}, {"NormalLure", "Weapon_Lure", NULL},
    {"KeatonMask", "Armor_Child_Mask_Keaton", NULL}, {"SkullMask", "Armor_Child_Mask_Skull", NULL}, {"SpookyMask", "Armor_Child_Mask_Spooky", NULL}, {"BunnyMask", "Armor_Child_Mask_Bunny", NULL},
    {"TruthMask", "Armor_Child_Mask_Truth", NULL}, {"GoronMask", "Armor_Child_Mask_Goron", NULL}, {"ZoraMask", "Armor_Child_Mask_Zora", NULL}, {"GerudoMask", "Armor_Child_Mask_Gerudo", NULL},
    {"HeavyBoot", "Armor_Adult_HeavyBoot", NULL}, {"HoverBoot", "Armor_Adult_HoverBoot", NULL}, {"Bow", "Weapon_Range_Bow", "Item_Arrow_Normal"}, {"FireArrow", "Pouch_Range_BowAndArrow_Fire", "Item_Arrow_Normal"},
    {"IceArrow", "Pouch_Range_BowAndArrow_Ice", "Item_Arrow_Normal"}, {"LightArrow", "Pouch_Range_BowAndArrow_Light", "Item_Arrow_Normal"}, {"WeirdEgg", "Item_WeirdEgg", NULL}, {"AlarmCucco", "Item_AlarmCucco", NULL},
    {"ZeldaLetter", "Item_ZeldaLetter", NULL}, {"PocketEgg", "Item_PocketEgg", NULL}, {"PocketCucco", "Item_PocketCucco", NULL}, {"CojiroCucco", "Item_CojiroCucco", NULL}, {"OddMushroom", "Item_OddMushroom", NULL},
    {"OddPowder", "Item_OddPowder", NULL}, {"PoacherSaw", "Item_PoacherSaw", NULL}, {"BrokenSword", "Item_BrokenSword", NULL}, {"Prescription", "Item_Prescription", NULL}, {"EyeballFrog", "Item_EyeballFrog", NULL},
    {"EyeDrop", "Item_EyeDrop", NULL}, {"ClaimCheck", "Item_ClaimCheck", NULL}, {"ScrubBusinessSeed", "Item_ScrubBusinessSeed", "Item_ScrubBusinessSeed"}, {"SheikahWarp", NULL, NULL}, {"Amiibo", NULL, NULL},
};
enum { ITEMS_N = sizeof ITEMS / sizeof *ITEMS, BOTTLE = 100, TOKEN = 200 };   // a picture's number: a row above, 100 + what a bottle holds, the Gold Skulltula token
static const char *const HELD[][2] = {{"Empty", "Item_Bottle"}, {"RedPotion", "Item_Bottle_RedPotion"}, {"GreenPotion", "Item_Bottle_GreenPotion"}, {"BluePotion", "Item_Bottle_BluePotion"}, {"BlueFire", "Item_Bottle_BlueFire"},
    {"Fish", "Item_Bottle_Fish"}, {"Letter", "Item_Bottle_Letter"}, {"BigPoe", "Item_Bottle_BigPoe"}, {"Poe", "Item_Bottle_Poe"}, {"Bug", "Item_Bottle_Bug"}, {"Fairy", "Item_Bottle_Fairy"}, {"MaxMilk", "Item_Bottle_Milk"}, {"HalfMilk", "Item_Bottle_HalfMilk"}};
enum { HELD_N = sizeof HELD / sizeof *HELD };

static int probe(void) { static int on = -1; if (on < 0) { const char *e = getenv("DM_OOT_BOTTOM_PROBE"); on = e && *e == '1'; } return on; }
static int ours(void) { const char *b = dm_main_build(); return b && !strcmp(b, "e0f3ccfaf50065ae4ea01eb5aeb13b1a"); }   // empty until the game is loaded
void oot_map_opened(const char *path), oot_quest_opened(const char *path);   // oot_map.c, oot_quest.c
void oot_bottom_opened(const char *path) { oot_map_opened(path); oot_quest_opened(path); }   // hle_fs.c: every file the game opens

static int stock(const char *item, int32_t *v) { char k[80]; snprintf(k, sizeof k, "PouchData.%s.StockNum", item); return gd_int(gd_hash(k), v); }
static void on_zr(int *item, int *n) {   // -1: not known; n -1: not counted
    *item = *n = -1; int child = gd_bool(gd_hash("Sequence_IsChildhood")); uint32_t v; int32_t c;
    if (child < 0 || !gd_enum(gd_hash(child ? "PlayerStatus.AssignableItem.Child" : "PlayerStatus.AssignableItem.Adult"), &v)) return;
    for (int i = 0; i < ITEMS_N; i++) if (gd_hash(ITEMS[i].name) == v) { *item = i; if (ITEMS[i].count && stock(ITEMS[i].count, &c)) *n = c; return; }
    for (char l = 'A'; l <= 'E'; l++) {
        char b[16], k[96]; snprintf(b, sizeof b, "Bottle%c", l); if (gd_hash(b) != v) continue;
        snprintf(k, sizeof k, "PlayerStatus.AssignableItem.BottleInfo.%s.BottleItem", b); if (!gd_enum(gd_hash(k), &v)) return;
        for (int i = 0; i < HELD_N; i++) if (gd_hash(HELD[i][0]) == v) *item = BOTTLE + i;
        return;
    }
}

uint32_t *oot_bntx_argb(const uint8_t *file, size_t n, int *w, int *h, char *why, size_t why_n) __attribute__((weak));   // oot_map_tex.cpp, in this game's host only
uint8_t *dm_fs_zs(const char *path, size_t *n);
__attribute__((visibility("default"))) uint32_t *nxhost_bottom_icon(int which, int *w, int *h) {   // an item's picture from the player's own game, ARGB; the caller frees it
    const char *n = which == TOKEN ? "Item_Token_Gold" : which >= BOTTLE && which < BOTTLE + HELD_N ? HELD[which - BOTTLE][1] : which >= 0 && which < ITEMS_N ? ITEMS[which].icon : NULL;
    if (!n || !ours() || !oot_bntx_argb) return NULL;
    char f[96], why[96]; size_t l; snprintf(f, sizeof f, "content:/UI/Tex/Icon/%s.bntx.zs", n);
    uint8_t *p = dm_fs_zs(f, &l); uint32_t *px = p ? oot_bntx_argb(p, l, w, h, why, sizeof why) : NULL; free(p); return px;
}

int oot_quest_serial(void);   // oot_quest.c
__attribute__((visibility("default"))) int nxhost_bottom_status(int *out, int n) {
    if (!ours() || n < STATUS_N) return 0;
    static const char *const NUM[] = {"PlayerStatus.Life", "PlayerStatus.MaxLife", "PlayerStatus.MP", "PlayerStatus.MPMax", "PlayerStatus.CurrentRupee"}; int32_t v; float yaw; char scene[64];
    if (!gd_text(0x1d6189dau, scene, sizeof scene) || !scene[0]) return 0;   // the title, or between two saves: the game data holds a new game's values
    for (int i = 0; i < STATUS_N; i++) out[i] = -1;
    for (int i = 0; i < 5; i++) { if (!gd_int(gd_hash(NUM[i]), &v)) return 0; out[LIFE + i] = v; }
    if (out[LIFE_MAX] < 4 || out[LIFE_MAX] > 400) return 0;   // no save loaded yet
    on_zr(&out[ITEM], &out[ITEM_COUNT]);
    if (stock("Item_Token_Gold", &v)) out[TOKENS] = v;
    if (stock("Obj_Heart_Piece", &v)) out[PIECES] = v;
    out[HEADING] = gd_float(gd_hash("Player_Rot_For_Map"), &yaw) && isfinite(yaw) ? (int)lrintf(-yaw * 10) : 0;
    struct oot_map_state m; oot_map_update(&m);
    if (m.u >= 0) { out[MAP_U] = (int)lrintf(m.u * 10000); out[MAP_V] = (int)lrintf(m.v * 10000); }
    out[MAP_KIND] = m.kind; out[MAP_SERIAL] = m.serial; out[FLOOR] = m.floor; out[FLOORS] = m.floors; out[FLOOR_FIRST] = m.first; out[FLOOR_BEEN] = m.been;
    out[QUEST_SERIAL] = oot_quest_serial();
    static _Atomic int beat; if (probe() && atomic_fetch_add(&beat, 1) % 25 == 0)
        LOG("oot bottom: life %d/%d magic %d/%d rupees %d item %d x %d tokens %d pieces %d; map %d #%d at %d %d heading %d, floor %d of %d from %d, been %#x; quests #%d", out[LIFE], out[LIFE_MAX], out[MAGIC], out[MAGIC_MAX],
            out[RUPEES], out[ITEM], out[ITEM_COUNT], out[TOKENS], out[PIECES], out[MAP_KIND], out[MAP_SERIAL], out[MAP_U], out[MAP_V], out[HEADING], out[FLOOR], out[FLOORS], out[FLOOR_FIRST], out[FLOOR_BEEN], out[QUEST_SERIAL]);
    return 1;
}
