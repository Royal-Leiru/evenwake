// SPDX-License-Identifier: GPL-3.0-or-later
// The reader of oot_gmd.h. Read only: nothing here writes to the game.
//
// The manager is at [main+0x4e842a8]. Each type has a table in it: the number of records, their array at +8, and at +0x10 (capacity at +0x1c) an open hash table of {key, index} pairs
// that starts at key % capacity and ends at an empty key, as the game's own look-up (main+0x58bb40) walks it. A structure's record holds such a table of {member's name, member's key}.
#include "hle.h"
#include "dm.h"
#include <stdio.h>
#include "wide_shape.h"
#include "oot_gmd.h"

enum { MGR = 0x4e842a8, WORLD = 0x4c7e178 };
enum { T_BOOL = 0x10, T_INT = 0xd0, T_FLOAT = 0x190, T_ENUM = 0x250, T_VEC3 = 0x3d0, T_TEXT = 0x610, T_UINT = 0x790, T_STRUCT = 0xc10, FLAGS = 0xc58 };

static int rd(uint64_t at, void *v, size_t n) { return at > 0xffff && !plat_mem_read(at, v, n); }
static int ptr(uint64_t at, uint64_t *v) { return !(at & 7) && rd(at, v, 8) && *v > 0xffff; }

uint32_t gd_hash(const char *s) {
    const uint32_t n = (uint32_t)strlen(s); uint32_t h = 0, k, i = 0;
    for (; i + 4 <= n; i += 4) { memcpy(&k, s + i, 4); k *= 0xcc9e2d51u; k = k << 15 | k >> 17; h ^= k * 0x1b873593u; h = (h << 13 | h >> 19) * 5 + 0xe6546b64u; }
    if (n & 3) { k = 0; memcpy(&k, s + i, n & 3); k *= 0xcc9e2d51u; k = k << 15 | k >> 17; h ^= k * 0x1b873593u; }
    h ^= n; h = (h ^ h >> 16) * 0x85ebca6bu; h = (h ^ h >> 13) * 0xc2b2ae35u; return h ^ h >> 16;
}
static int look(uint64_t entries, uint32_t cap, uint32_t key, uint32_t *v) {
    if (!key || !cap || cap > 1u << 20) return 0;
    for (uint32_t i = key % cap, k = 0; k < 256; k++, i = i + 1 < cap ? i + 1 : 0) {
        uint32_t e[2]; if (!rd(entries + 8ull * i, e, 8) || !e[0]) return 0;
        if (e[0] == key) { *v = e[1]; return 1; }
    }
    return 0;
}
static uint64_t record(int table, uint32_t size, uint32_t key) {
    static _Thread_local struct { uint32_t key; int table; uint64_t mgr, at; } seen[256];   // the records stay where they are while the game runs
    uint64_t base = (uint64_t)(uintptr_t)ws_main_base(), mgr, recs, map; uint32_t n, cap, i; if (!base || !ptr(base + MGR, &mgr)) return 0;
    const uint32_t s = (key ^ (uint32_t)table) & 255; if (seen[s].key == key && seen[s].table == table && seen[s].mgr == mgr) return seen[s].at;
    if (!rd(mgr + (unsigned)table, &n, 4) || !ptr(mgr + (unsigned)table + 8, &recs) || !ptr(mgr + (unsigned)table + 0x10, &map) || !rd(mgr + (unsigned)table + 0x1c, &cap, 4) || !look(map, cap, key, &i) || i >= n) return 0;
    seen[s].key = key; seen[s].table = table; seen[s].mgr = mgr; return seen[s].at = recs + (uint64_t)i * size;
}

int gd_int(uint32_t key, int32_t *v) { uint64_t r = record(T_INT, 0x28, key); return r && rd(r + 0x1c, v, 4); }
int gd_uint(uint32_t key, uint32_t *v) { uint64_t r = record(T_UINT, 0x28, key); return r && rd(r + 0x1c, v, 4); }
int gd_float(uint32_t key, float *v) { uint64_t r = record(T_FLOAT, 0x28, key); return r && rd(r + 0x1c, v, 4); }
int gd_enum(uint32_t key, uint32_t *v) { uint64_t r = record(T_ENUM, 0x38, key); return r && rd(r + 0x1c, v, 4); }
int gd_vec(uint32_t key, float v[3]) { uint64_t r = record(T_VEC3, 0x40, key); return r && rd(r + 0x24, v, 12); }
int gd_bool(uint32_t key) { uint64_t r = record(T_BOOL, 0x18, key); uint8_t v; return r && rd(r + 0x16, &v, 1) ? v & 1 : -1; }
int gd_flag(uint64_t id) {   // actors' flags have no such table: records of {number, value and kind}, sorted by number
    uint64_t base = (uint64_t)(uintptr_t)ws_main_base(), mgr, recs, r[2]; uint32_t n; if (!base || !ptr(base + MGR, &mgr) || !rd(mgr + FLAGS, &n, 4) || !ptr(mgr + FLAGS + 8, &recs) || n > 1u << 20) return -1;
    for (uint32_t a = 0, b = n; a < b;) { const uint32_t m = a + (b - a) / 2; if (!rd(recs + 16ull * m, r, 16)) return -1; if (r[0] == id) return (int)(r[1] >> 32 & 1); if (r[0] < id) a = m + 1; else b = m; }
    return -1;
}
int gd_text(uint32_t key, char *out, size_t n) {
    char t[64]; uint64_t r = record(T_TEXT, 0x108, key); if (!r || !rd(r + 0x74, t, sizeof t)) return 0;
    t[63] = 0; size_t l = strlen(t); if (l >= n) return 0; memcpy(out, t, l + 1); return 1;
}
int gd_field(uint32_t key, uint32_t name, uint32_t *v) {
    uint64_t r = record(T_STRUCT, 0x20, key), map; uint32_t cap; return r && ptr(r + 8, &map) && rd(r + 0x14, &cap, 4) && look(map, cap, name, v);
}

int gd_rooms(const char *dungeon, int n, uint8_t *in) {
    // The world's dungeon component maps a dungeon's name to its structure of rooms: the ordinary one or the Master Quest's, as the running save needs. The structure must be one of the two.
    uint64_t base = (uint64_t)(uintptr_t)ws_main_base(), a, b, map; uint32_t cap, rooms, plain, room, flag; int32_t parts; char mq[64];
    const uint32_t name = gd_hash(dungeon); if (strlen(dungeon) > 56 || !base) return 0;
    if (!ptr(base + WORLD, &a) || !ptr(a, &b) || !ptr(b + 0x1f0, &a) || !rd(a + 0x50, &parts, 4) || parts < 0x20 || !ptr(a + 0x58, &b) || !ptr(b + 0xf8, &a) || !ptr(a + 0x228, &b) || !ptr(b + 8, &map)
        || !rd(b + 0x14, &cap, 4) || !look(map, cap, name, &rooms)) return 0;
    snprintf(mq, sizeof mq, "%s_MQ", dungeon);
    if (!(gd_field(0xe677966eu, name, &plain) && plain == rooms) && !(gd_field(0xe677966eu, gd_hash(mq), &plain) && plain == rooms)) return 0;
    for (int i = 0; i < n; i++) {
        char s[24]; snprintf(s, sizeof s, "DungeonRoom%03d", i);
        int v = gd_field(rooms, gd_hash(s), &room) && gd_field(room, 0xed5a77bcu, &flag) ? gd_bool(flag) : -1; if (v < 0) return 0;
        in[i] = (uint8_t)v;
    }
    return 1;
}

void oot_gmd_dump(const char *out) {   // a developer's look (oot_probe.c, "oot dump"): every enum, number and text the save holds now, by key
    static const struct { int table; uint32_t size; char kind; } T[] = {{T_ENUM, 0x38, 'e'}, {T_UINT, 0x28, 'u'}, {T_INT, 0x28, 'i'}, {T_BOOL, 0x18, 'b'}, {T_TEXT, 0x108, 't'}};
    uint64_t base = (uint64_t)(uintptr_t)ws_main_base(), mgr, recs, map; uint32_t n, cap; FILE *f = fopen(out, "w"); if (!f) return;
    for (unsigned k = 0; k < sizeof T / sizeof *T && ptr(base + MGR, &mgr); k++) {
        const uint64_t t = mgr + (unsigned)T[k].table; if (!rd(t, &n, 4) || !ptr(t + 8, &recs) || !ptr(t + 0x10, &map) || !rd(t + 0x1c, &cap, 4) || cap > 1u << 20) continue;
        for (uint32_t i = 0; i < cap; i++) {
            uint32_t e[2], v; char s[64]; uint8_t b; if (!rd(map + 8ull * i, e, 8) || !e[0] || e[1] >= n) continue;
            if (T[k].kind == 't') { if (gd_text(e[0], s, sizeof s) && s[0]) fprintf(f, "t %08x %s\n", e[0], s); }
            else if (T[k].kind == 'b') { if (rd(recs + (uint64_t)e[1] * T[k].size + 0x16, &b, 1)) fprintf(f, "b %08x %d\n", e[0], b & 1); }
            else if (rd(recs + (uint64_t)e[1] * T[k].size + 0x1c, &v, 4)) fprintf(f, "%c %08x %08x\n", T[k].kind, e[0], v);
        }
    }
    fclose(f);
}
