// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen for The Legend of Zelda: Ocarina of Time (Switch 2), main build e0f3ccfaf50065ae: the numbers BottomScreen.java shows. Read only: nothing here writes to the game.
//
// Counts: gmd::GameDataMgr's Int table (dm/games/0400486024DEC000/README.md, Cheats): the manager at [main+0x4e842a8], the records at [manager+0xd8], 0x28 bytes each, the current
// value at +0x1c. The record indices are those of the build's GameDataList, as in the profile's cheat file.
// Position: the camera update passes the wide-picture gate (main+0x4c5340, oot_wide.c) with the camera in a register; a sead::LookAtCamera keeps its position, target and up vector
// at +0x38, +0x44 and +0x50, and the target is the player.
#include "hle.h"
#include "dm.h"
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "wide_shape.h"

enum { MGR = 0x4e842a8, INTS = 0xd8, REC = 0x28, VAL = 0x1c };
enum { L_POS = 0x38, L_AT = 0x44, L_UP = 0x50 };
static const short INDEX[13] = {963, 964, 965, 967, 962, 1006, 1007, 1011, 1019, 1020, 1021, 1032, 1065};   // BottomScreen's order: life, most life, magic, most magic, rupees, arrows ... tokens

static int probe(void) { static int on = -1; if (on < 0) { const char *e = getenv("DM_OOT_BOTTOM_PROBE"); on = e && *e == '1'; } return on; }
static int ours(void) { static int on = -1; if (on < 0) on = !strcmp(dm_main_build(), "e0f3ccfaf50065ae4ea01eb5aeb13b1a"); return on; }
static int rd8(uint64_t at, uint64_t *v) { return at && !(at & 7) && !plat_mem_read(at, v, 8); }

static _Atomic uint64_t g_cam;      // the camera object the last update went through
static _Atomic unsigned g_updates;
void oot_bottom_camera(const uint64_t *r) {   // a guest thread, once or a few times a frame
    atomic_fetch_add_explicit(&g_updates, 1, memory_order_relaxed);
    uint64_t was = atomic_load_explicit(&g_cam, memory_order_relaxed);
    for (int i = 0; i <= 28; i++) if (was && r[i] == was) return;   // still the one we know
    for (int i = 0; i <= 28; i++) {
        float f[9]; if (!r[i] || (r[i] & 7) || r[i] < 0x10000 || plat_mem_read(r[i] + L_POS, f, sizeof f)) continue;
        double up = f[6] * f[6] + f[7] * f[7] + f[8] * f[8], dx = f[3] - f[0], dy = f[4] - f[1], dz = f[5] - f[2], far = dx * dx + dy * dy + dz * dz;
        if (!(up > 0.98 && up < 1.02 && f[7] > 0.3) || !(far > 0.01 && far < 1e6)) continue;
        atomic_store_explicit(&g_cam, r[i], memory_order_relaxed);
        static _Atomic int said; if (probe() && atomic_fetch_add(&said, 1) < 20) LOG("oot bottom: camera in x%d: at %.2f %.2f %.2f, looking at %.2f %.2f %.2f", i, f[0], f[1], f[2], f[3], f[4], f[5]);
        return;
    }
}

int oot_bottom_where(float at[3], float *yaw) {   // the player in the world and the way the camera looks, clockwise from north (-z), degrees
    uint64_t cam = atomic_load_explicit(&g_cam, memory_order_relaxed); float f[6];
    if (!cam || plat_mem_read(cam + L_POS, f, sizeof f)) return 0;
    memcpy(at, f + 3, 12); *yaw = (float)(atan2(f[3] - f[0], -(f[5] - f[2])) * 180 / M_PI);
    return isfinite(at[0]) && isfinite(at[1]) && isfinite(at[2]) && isfinite(*yaw);
}
int oot_map_uv(const float at[3], float *u, float *v) __attribute__((weak));   // oot_map.cpp

__attribute__((visibility("default"))) int nxhost_bottom_status(int *out, int n) {
    if (!ours() || n < 16) return 0;
    uint64_t base = (uint64_t)(uintptr_t)ws_main_base(), mgr, recs;
    if (!base || !rd8(base + MGR, &mgr) || !rd8(mgr + INTS, &recs) || !recs) return 0;
    for (int i = 0; i < 13; i++) { int32_t v; if (plat_mem_read(recs + (uint64_t)INDEX[i] * REC + VAL, &v, 4)) return 0; out[i] = v; }
    if (out[1] < 4 || out[1] > 400) return 0;   // no save loaded yet
    float at[3], yaw, u, v; out[13] = out[14] = -1; out[15] = 0;
    if (oot_bottom_where(at, &yaw)) {
        out[15] = (int)lrintf(yaw * 10);
        if (oot_map_uv && oot_map_uv(at, &u, &v)) { out[13] = (int)lrintf(u * 10000); out[14] = (int)lrintf(v * 10000); }
        static _Atomic int beat; if (probe() && atomic_fetch_add(&beat, 1) % 25 == 0)
            LOG("oot bottom: life %d/%d magic %d/%d rupees %d counts %d %d %d %d %d %d %d %d; at %.2f %.2f %.2f yaw %.1f; %u camera updates", out[0], out[1], out[2], out[3], out[4], out[5], out[6], out[7], out[8],
                out[9], out[10], out[11], out[12], at[0], at[1], at[2], yaw, atomic_load(&g_updates));
    }
    static _Atomic int listed; void dm_fs_names(const char *word, int most);
    if (probe() && !atomic_exchange(&listed, 1)) dm_fs_names(getenv("DM_OOT_BOTTOM_NAMES") ?: "map", 600);
    return 1;
}
