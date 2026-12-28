// SPDX-License-Identifier: GPL-3.0-or-later
// The BYML reader of Ocarina of Time's bottom screen (oot_map.c, oot_bottom.c): the game's data trees, read in place from the player's own game while it runs.
#pragma once
#include <stdint.h>
#include <string.h>
typedef struct { const uint8_t *p; size_t n; uint32_t keys, strs; } byml;
typedef struct { uint8_t t; uint32_t v; } bnode;   // the type, the value or the offset of a container
static inline uint32_t u32(const byml *b, uint64_t at) { uint32_t v = 0; if (at + 4 <= b->n) memcpy(&v, b->p + at, 4); return v; }
static inline uint32_t u24(const byml *b, uint64_t at) { return u32(b, at) & 0xffffff; }
static inline const char *table(const byml *b, uint32_t tab, uint32_t i) {
    if (!tab || tab + 4ull > b->n || b->p[tab] != 0xc2 || i >= u24(b, tab + 1)) return "";
    uint64_t at = (uint64_t)tab + u32(b, tab + 4 + 4ull * i); return at < b->n && memchr(b->p + at, 0, b->n - at) ? (const char *)b->p + at : "";
}
static inline int byml_open(byml *b, const uint8_t *p, size_t n, bnode *root) {
    if (!p || n < 16 || memcmp(p, "YB", 2)) return 0;
    *b = (byml){p, n, 0, 0}; b->keys = u32(b, 4); b->strs = u32(b, 8); uint32_t r = u32(b, 12);
    if (!r || r >= n) return 0;
    *root = (bnode){p[r], r}; return 1;
}
static inline uint32_t count(const byml *b, bnode x) { return x.t == 0xc0 || x.t == 0xc1 ? u24(b, x.v + 1) : 0; }
static inline bnode item(const byml *b, bnode x, uint32_t i, const char **key) {
    if (key) *key = "";
    if (i >= count(b, x)) return (bnode){0xff, 0};
    if (x.t == 0xc1) { uint64_t at = x.v + 4 + 8ull * i; if (at + 8 > b->n) return (bnode){0xff, 0}; if (key) *key = table(b, b->keys, u24(b, at)); return (bnode){b->p[at + 3], u32(b, at + 4)}; }
    uint64_t at = x.v + 4ull + i, vals = x.v + 4ull + ((count(b, x) + 3) & ~3u); return at < b->n ? (bnode){b->p[at], u32(b, vals + 4ull * i)} : (bnode){0xff, 0};
}
static inline bnode get(const byml *b, bnode x, const char *key) {
    if (x.t != 0xc1) return (bnode){0xff, 0};
    for (uint32_t i = 0, n = count(b, x); i < n; i++) { const char *k; bnode y = item(b, x, i, &k); if (!strcmp(k, key)) return y; }
    return (bnode){0xff, 0};
}
