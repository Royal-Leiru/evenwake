// SPDX-License-Identifier: MIT
// The Legend of Zelda: Ocarina of Time (Switch 2): the grass blades' density (DM_OOT_TURF_DENSITY=<10..100>, a percent of the game's own; 100 or unset: the game's).
//
// The turf (the ground's grass blades) is drawn by a task / mesh pipeline from the scenes' Foliage/ResFoliageScene parameters, all of which are in one archive, content:/Pack/
// Foliage.pack.zs: a SARC of binary YAML (BYML) files. hle_fs.c hands the decompressed archive to oot_turf_patch when the game opens it; the scenes' turf density values are
// scaled in place (32-bit floats kept inline in their dictionaries), so no size and no table changes, and the game's file on disk is never written. Read once, when the game
// loads the archive (at its start): a change takes a restart.
//
// DM_OOT_TURF_LOG=1 names the turf parameters found, with the values of the first scenes (to see what a build has).
#include "hle.h"
#include "dm.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { T_ARRAY = 0xc0, T_DICT = 0xc1, T_KEYS = 0xc2, T_FLOAT = 0xd2, DEPTH = 24, SEEN = 4096 };
typedef struct { uint8_t *p; uint32_t n, keys, nkeys; double scale; int log, hits; uint32_t seen[SEEN]; int nseen; const char *file; } byml_t;

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t rd24(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16; }

int oot_turf_percent(void) {   // 100: the game's own
    const char *e = getenv("DM_OOT_TURF_DENSITY");
    if (!e || !*e) return 100;
    char *end; long v = strtol(e, &end, 10);
    return *end || v < 10 || v > 100 ? 100 : (int)v;
}
static int turf_log(void) { const char *e = getenv("DM_OOT_TURF_LOG"); return e && *e && *e != '0'; }
int oot_turf_wants(const char *path) {   // the archive the game opens is the one to patch
    static const char tail[] = "/Pack/Foliage.pack.zs"; size_t n = strlen(path), t = sizeof tail - 1;
    return n >= t && !strcmp(path + n - t, tail) && (oot_turf_percent() < 100 || turf_log());
}

static const char *key_name(const byml_t *b, uint32_t i) {   // the i-th dictionary key, NULL when the table does not hold it
    if (i >= b->nkeys) return NULL;
    uint32_t at = b->keys + 4 + 4 * i; if (at + 4 > b->n) return NULL;
    uint32_t s = b->keys + rd32(b->p + at); if (s >= b->n || !memchr(b->p + s, 0, b->n - s)) return NULL;
    return (const char *)b->p + s;
}
static int seen(byml_t *b, uint32_t at) {   // nodes are shared between places in the tree: each once
    for (int i = 0; i < b->nseen; i++) if (b->seen[i] == at) return 1;
    if (b->nseen == SEEN) return 1;
    b->seen[b->nseen++] = at; return 0;
}
static void walk(byml_t *b, uint32_t at, uint32_t type, int depth) {
    if (depth > DEPTH || at + 4 > b->n || b->p[at] != type || seen(b, at)) return;
    uint32_t n = rd24(b->p + at + 1);
    if (type == T_ARRAY) {   // n type bytes, padded to 4, then n values
        uint32_t v = at + 4 + ((n + 3) & ~3u); if (n > b->n || v + 4ull * n > b->n) return;
        for (uint32_t i = 0; i < n; i++) { uint32_t t = b->p[at + 4 + i]; if (t == T_ARRAY || t == T_DICT) walk(b, rd32(b->p + v + 4 * i), t, depth + 1); }
        return;
    }
    if (at + 4 + 8ull * n > b->n) return;
    for (uint32_t i = 0; i < n; i++) {   // an entry: the key's index (24 bits), the value's type, the value or its offset
        uint8_t *e = b->p + at + 4 + 8 * i; uint32_t t = e[3], v = rd32(e + 4);
        if (t == T_ARRAY || t == T_DICT) { walk(b, v, t, depth + 1); continue; }
        const char *k = key_name(b, rd24(e)); if (!k || strncmp(k, "Turf", 4)) continue;
        float f; memcpy(&f, &v, 4);
        if (b->log) { if (t == T_FLOAT) LOG("oot turf: %s: %s = %g", b->file, k, f); else LOG("oot turf: %s: %s (type %#x) = %#x", b->file, k, t, v); }
        if (t != T_FLOAT || !strstr(k, "Density") || !isfinite(f) || f <= 0 || b->scale >= 1) continue;
        f = (float)(f * b->scale); memcpy(e + 4, &f, 4); b->hits++;
    }
}
static int patch_byml(uint8_t *p, uint32_t n, double scale, int log, const char *file) {
    if (n < 16 || p[0] != 'Y' || p[1] != 'B') return 0;
    byml_t *b = calloc(1, sizeof *b); if (!b) return 0;
    b->p = p; b->n = n; b->keys = rd32(p + 4); b->scale = scale; b->log = log; b->file = file;
    uint32_t root = rd32(p + 12); int hits = 0;
    if (b->keys && b->keys + 4 <= n && p[b->keys] == T_KEYS && root && root + 4 <= n) {
        b->nkeys = rd24(p + b->keys + 1);
        if (p[root] == T_DICT || p[root] == T_ARRAY) walk(b, root, p[root], 0);
        hits = b->hits;
    }
    free(b); return hits;
}
// The archive: SARC (little-endian), its file table SFAT, its names SFNT. Returns the parameters scaled (0: served as it is)
int oot_turf_patch(const char *path, uint8_t *a, size_t an) {
    if (an < 0x20 || an > UINT32_MAX || memcmp(a, "SARC", 4)) { LOG("[RED] oot turf: %s is no SARC archive: the game's own grass", path); return 0; }
    uint32_t hs = a[4] | a[5] << 8, data = rd32(a + 12); const uint8_t *t = a + hs;
    if (hs + 12 > an || memcmp(t, "SFAT", 4)) { LOG("[RED] oot turf: %s has no file table: the game's own grass", path); return 0; }
    uint32_t nf = t[6] | t[7] << 8, names = hs + 12 + 16 * nf + 8; int hits = 0, files = 0, pct = oot_turf_percent(), log = turf_log();
    if (names > an) return 0;
    for (uint32_t i = 0; i < nf; i++) {
        const uint8_t *e = t + 12 + 16 * i; uint32_t attr = rd32(e + 4), b = rd32(e + 8), c = rd32(e + 12); const char *nm = "?";
        if (attr >> 24) { uint64_t s = names + 4ull * (attr & 0xffffff); if (s < an && memchr(a + s, 0, an - s)) nm = (const char *)a + s; }
        if (c < b || (uint64_t)data + c > an) continue;
        if (log && i < 4) LOG("oot turf: file %u of %u: %s, %u bytes", i, nf, nm, c - b);
        int h = patch_byml(a + data + b, c - b, pct / 100.0, log && files < 4, nm);
        if (h || strstr(nm, "Scene")) files++;
        hits += h;
    }
    LOG("oot turf: %s: %d density values in %u files at %d %%", path, hits, nf, pct);
    return hits;
}
