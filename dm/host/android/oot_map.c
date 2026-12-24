// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen: Ocarina of Time's area maps, read from the player's own game while it runs. Nothing of the game is kept or written anywhere.
//
// The game opens UI/CustomTex/Map/Field/Mini_<area>_<state> for its own minimap when an area starts; the same name without Mini_ is the pause menu's large picture of it, which is
// shown here. Where it lies in the world: MapCaptureInfo holds, for each area, the point the picture was taken over (CameraPos X and Z) and the ground it covers from edge to edge
// (Height, which is the picture's width: measured against the game's own arrow in Kokiri Forest); its entries stand in the order of MapMenuInfo's, which names each area's pictures. Dungeons (several floors, several layers) are left to the game's own minimap.
#include "hle.h"
#include "dm.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint8_t *dm_fs_zs(const char *path, size_t *n);

// ---- BYML (the game's data trees), little endian, read in place ----
typedef struct { const uint8_t *p; size_t n; uint32_t keys, strs; } byml;
typedef struct { uint8_t t; uint32_t v; } bnode;   // the type, the value or the offset of a container
static uint32_t u32(const byml *b, uint64_t at) { uint32_t v = 0; if (at + 4 <= b->n) memcpy(&v, b->p + at, 4); return v; }
static uint32_t u24(const byml *b, uint64_t at) { return u32(b, at) & 0xffffff; }
static const char *table(const byml *b, uint32_t tab, uint32_t i) {
    if (!tab || tab + 4ull > b->n || b->p[tab] != 0xc2 || i >= u24(b, tab + 1)) return "";
    uint64_t at = (uint64_t)tab + u32(b, tab + 4 + 4ull * i); return at < b->n && memchr(b->p + at, 0, b->n - at) ? (const char *)b->p + at : "";
}
static int byml_open(byml *b, const uint8_t *p, size_t n, bnode *root) {
    if (!p || n < 16 || memcmp(p, "YB", 2)) return 0;
    *b = (byml){p, n, 0, 0}; b->keys = u32(b, 4); b->strs = u32(b, 8); uint32_t r = u32(b, 12);
    if (!r || r >= n) return 0;
    *root = (bnode){p[r], r}; return 1;
}
static uint32_t count(const byml *b, bnode x) { return x.t == 0xc0 || x.t == 0xc1 ? u24(b, x.v + 1) : 0; }
static bnode item(const byml *b, bnode x, uint32_t i, const char **key) {
    if (key) *key = "";
    if (i >= count(b, x)) return (bnode){0xff, 0};
    if (x.t == 0xc1) { uint64_t at = x.v + 4 + 8ull * i; if (at + 8 > b->n) return (bnode){0xff, 0}; if (key) *key = table(b, b->keys, u24(b, at)); return (bnode){b->p[at + 3], u32(b, at + 4)}; }
    uint64_t at = x.v + 4ull + i, vals = x.v + 4ull + ((count(b, x) + 3) & ~3u); return at < b->n ? (bnode){b->p[at], u32(b, vals + 4ull * i)} : (bnode){0xff, 0};
}
static bnode get(const byml *b, bnode x, const char *key) {
    if (x.t != 0xc1) return (bnode){0xff, 0};
    for (uint32_t i = 0, n = count(b, x); i < n; i++) { const char *k; bnode y = item(b, x, i, &k); if (!strcmp(k, key)) return y; }
    return (bnode){0xff, 0};
}
static float num(bnode x) { float f; memcpy(&f, &x.v, 4); return x.t == 0xd2 ? f : x.t == 0xd1 || x.t == 0xd3 ? (float)(int32_t)x.v : 0; }
static const char *str(const byml *b, bnode x) { return x.t == 0xa0 ? table(b, b->strs, x.v) : ""; }
static void xz(const byml *b, bnode r, const char *a, const char *c, float *x, float *z) { bnode v = get(b, r, a); if (c) v = get(b, v, c); *x = num(get(b, v, "X")); *z = num(get(b, v, "Z")); }

enum { MOST = 80 };
static struct { char tex[48]; float x, z, h; } g_area[MOST];   // the picture's name without its state, the point under its middle, its width on the ground
static int g_areas = -1;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_name[64];           // the current area's picture; "" for none
static float g_shape = 0.72f;     // the picture's height over its width
static int g_serial, g_at = -1;   // counts the areas; g_at: its row in g_area

static size_t bare(const char *n) { size_t l = strlen(n); return l > 3 && n[l - 3] == '_' ? l - 3 : l; }   // KokiriForest_Child_00 -> KokiriForest_Child

static void areas(void) {   // g_mu held
    if (g_areas >= 0) return;
    g_areas = 0;
    size_t cn, mn; uint8_t *c = dm_fs_zs("content:/Game/MapCaptureInfo/MapCaptureInfo.game__MapCaptureInfo.bgyml", &cn), *m = dm_fs_zs("content:/Game/MapMenuInfo/MapMenuInfo.game__ui__MapMenuInfo.bgyml", &mn);
    byml cb, mb; bnode cr, mr;
    if (byml_open(&cb, c, cn, &cr) && byml_open(&mb, m, mn, &mr)) {
        bnode caps = get(&cb, cr, "MapCaptureParamArray"), menu = get(&mb, mr, "MapMenuParamArray");
        for (uint32_t i = 0; i < count(&mb, menu) && i < count(&cb, caps); i++) {
            bnode cap = item(&cb, caps, i, NULL), pos = get(&cb, cap, "CameraPos"), tex = get(&mb, item(&mb, menu, i, NULL), "TextureName"); float h = num(get(&cb, cap, "Height"));
            if (get(&cb, cap, "IsDungeon").v == 1 || !(h > 1)) continue;
            for (uint32_t j = 0; j < count(&mb, tex) && g_areas < MOST; j++) {
                const char *t = str(&mb, item(&mb, tex, j, NULL)); size_t l = bare(t); int k = 0; if (!l || l >= sizeof g_area[0].tex) continue;
                while (k < g_areas && (strncmp(g_area[k].tex, t, l) || g_area[k].tex[l])) k++;   // a later entry of the same picture is the area's own (Ganon's Castle beside Hyrule Castle)
                memcpy(g_area[k].tex, t, l); g_area[k].tex[l] = 0; g_area[k].x = num(get(&cb, pos, "X")); g_area[k].z = num(get(&cb, pos, "Z")); g_area[k].h = h;
                if (k == g_areas) g_areas++;
            }
        }
    }
    free(c); free(m);
    LOGQ(misc, "oot bottom: %d area maps", g_areas);
}

void oot_map_opened(const char *path) {   // any thread: a file of the game
    const char *m = strstr(path, "/CustomTex/Map/"); if (!m) return;
    m += 15; char n[64] = "";
    if (!strncmp(m, "Field/Mini_", 11)) { const char *e = strchr(m + 11, '.'); size_t l = e ? (size_t)(e - m - 11) : 0; if (!l || l >= sizeof n) return; memcpy(n, m + 11, l); n[l] = 0; }
    else if (strncmp(m, "Dungeon/", 8)) return;
    pthread_mutex_lock(&g_mu);
    if (strcmp(n, g_name)) { strcpy(g_name, n); g_serial++; g_at = -1; }
    pthread_mutex_unlock(&g_mu);
}

static int here(void) {   // g_mu held: the current area's row, or -1
    if (g_at >= 0 || !g_name[0]) return g_at;
    areas(); size_t l = bare(g_name);
    for (int k = 0; k < g_areas; k++) if (!strncmp(g_area[k].tex, g_name, l) && !g_area[k].tex[l]) g_at = k;
    return g_at;
}

int oot_map_uv(const float at[3], float *u, float *v) {   // a place in the world on the current picture, 0 to 1
    pthread_mutex_lock(&g_mu);
    int k = here(); if (k >= 0) { *u = 0.5f + (at[0] - g_area[k].x) / g_area[k].h; *v = 0.5f + (at[2] - g_area[k].z) / (g_area[k].h * g_shape); }
    pthread_mutex_unlock(&g_mu);
    return k >= 0 && *u >= 0 && *u <= 1 && *v >= 0 && *v <= 1;
}

__attribute__((visibility("default"))) int nxhost_bottom_map_serial(void) { pthread_mutex_lock(&g_mu); int s = here() >= 0 ? g_serial : 0; pthread_mutex_unlock(&g_mu); return s; }

uint32_t *oot_bntx_argb(const uint8_t *file, size_t n, int *w, int *h, char *why, size_t why_n) __attribute__((weak));   // oot_map_tex.cpp, in this game's host only
__attribute__((visibility("default"))) uint32_t *nxhost_bottom_map(int *w, int *h) {   // the current area's picture, ARGB; the caller frees it
    char n[64], f[160], why[96] = "not in the game's files"; pthread_mutex_lock(&g_mu); strcpy(n, g_name); pthread_mutex_unlock(&g_mu);
    if (!n[0]) return NULL;
    snprintf(f, sizeof f, "content:/UI/CustomTex/Map/Field/%s.bntx.zs", n);
    size_t len; uint8_t *p = dm_fs_zs(f, &len); uint32_t *px = p && oot_bntx_argb ? oot_bntx_argb(p, len, w, h, why, sizeof why) : NULL; free(p);
    if (px) { pthread_mutex_lock(&g_mu); g_shape = (float)*h / (float)*w; pthread_mutex_unlock(&g_mu); }
    if (px) LOGQ(misc, "oot bottom: map %s, %d x %d (%s)", n, *w, *h, why); else LOG("oot bottom: map %s: %s", n, why);
    return px;
}
