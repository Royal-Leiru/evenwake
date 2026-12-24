// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen for The Legend of Zelda: Ocarina of Time (Switch 2), main build e0f3ccfaf50065ae: the numbers BottomScreen.java shows. Read only: nothing here writes to the game.
//
// Counts: gmd::GameDataMgr's Int table (dm/games/0400486024DEC000/README.md, Cheats): the manager at [main+0x4e842a8], the records at [manager+0xd8], 0x28 bytes each, the current
// value at +0x1c. The record indices are those of the build's GameDataList, as in the profile's cheat file.
// Position: the camera update passes the wide-picture gate (main+0x4c5340, oot_wide.c) with its owner in x19; [x19+0x10] is the camera, whose world matrix is at +0x31c (position,
// then the rows of right, up and back). Its look-at target, the player, is on the guest's stack beside x6 at that moment.
#include "hle.h"
#include "dm.h"
#include <math.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "wide_shape.h"

enum { MGR = 0x4e842a8, INTS = 0xd8, REC = 0x28, VAL = 0x1c };
enum { CAM = 0x10, MATRIX = 0x31c };
static const short INDEX[13] = {963, 964, 965, 967, 962, 1006, 1007, 1011, 1019, 1020, 1021, 1032, 1065};   // BottomScreen's order: life, most life, magic, most magic, rupees, arrows ... tokens

static int probe(void) { static int on = -1; if (on < 0) { const char *e = getenv("DM_OOT_BOTTOM_PROBE"); on = e && *e == '1'; } return on; }
static int ours(void) { const char *b = dm_main_build(); return b && !strcmp(b, "e0f3ccfaf50065ae4ea01eb5aeb13b1a"); }   // empty until the game is loaded
static int rd8(uint64_t at, uint64_t *v) { return at && !(at & 7) && !plat_mem_read(at, v, 8); }

void oot_map_opened(const char *path) __attribute__((weak)); int oot_map_uv(const float at[3], float *u, float *v) __attribute__((weak));   // oot_map.c
void oot_bottom_opened(const char *path) { if (oot_map_opened) oot_map_opened(path); }   // hle_fs.c: every file the game opens

static _Atomic uint32_t g_at[3], g_yaw;   // floats' bits: the player in the world, the way the camera looks (degrees clockwise from north, -z)
static _Atomic unsigned g_updates;
static void put(_Atomic uint32_t *to, float f) { uint32_t u; memcpy(&u, &f, 4); atomic_store_explicit(to, u, memory_order_relaxed); }
static float take(_Atomic uint32_t *from) { uint32_t u = atomic_load_explicit(from, memory_order_relaxed); float f; memcpy(&f, &u, 4); return f; }
void oot_bottom_camera(const uint64_t *r) {   // a guest thread, once a camera and frame
    uint64_t o; float m[12], s[40];   // the camera's world matrix, position first, then its rows; a window of the guest's stack
    if (!ours() || !rd8(r[19] + CAM, &o) || !o || plat_mem_read(o + MATRIX, m, sizeof m)) return;
    float eye[3] = {m[0], m[1], m[2]}, fwd[3] = {-m[5], -m[8], -m[11]};
    if (fabsf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2] - 1) > 0.02f || r[6] < 0x10000 || (r[6] & 3) || plat_mem_read(r[6] - 0x20, s, sizeof s)) return;
    for (int i = 0; i + 6 <= 40; i++) {   // the look-at call's target, its up vector (0, 1, 0) after it: checked against the matrix, so nothing else passes for it
        if (s[i + 3] != 0 || s[i + 4] != 1 || s[i + 5] != 0) continue;
        float d[3] = {s[i] - eye[0], s[i + 1] - eye[1], s[i + 2] - eye[2]}, l = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!(l > 0.3f && l < 60) || !((d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2]) / l > 0.99f)) continue;
        for (int k = 0; k < 3; k++) put(&g_at[k], s[i + k]);
        put(&g_yaw, (float)(atan2(fwd[0], -fwd[2]) * 180 / M_PI));
        atomic_fetch_add_explicit(&g_updates, 1, memory_order_relaxed); return;
    }
}

int oot_bottom_where(float at[3], float *yaw) {
    if (!atomic_load_explicit(&g_updates, memory_order_relaxed)) return 0;
    for (int k = 0; k < 3; k++) at[k] = take(&g_at[k]);
    *yaw = take(&g_yaw); return 1;
}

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
    return 1;
}
