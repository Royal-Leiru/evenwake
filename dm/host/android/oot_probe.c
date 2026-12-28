// SPDX-License-Identifier: GPL-3.0-or-later
// A developer's look at Ocarina of Time's data while the game runs, for the bottom screen (oot_bottom.c). Only with DM_OOT_BOTTOM_PROBE=1, through DM_CTL lines beginning with "oot ". Read only.
//   oot ls <word>            the names of the game's files that hold a word, to the log
//   oot byml <path> <out>    a data tree as text        oot sarc <path> [<entry> <out>]   an archive's entries, or one of them as text (BYML) or bytes
//   oot tex <path> <out>     a picture decoded: width and height as two words, then ARGB        oot xref <text>   where the module's code takes the address of a string
//   oot where                the module's base, the game data manager and its tables
#include "hle.h"
#include "dm.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oot_byml.h"
#include "wide_shape.h"

uint8_t *dm_fs_zs(const char *path, size_t *n); void dm_fs_names(const char *word, int most);

static void text(FILE *f, const byml *b, bnode x, int depth) {
    if (depth > 24) return;
    switch (x.t) {
    case 0xa0: fprintf(f, "\"%s\"", table(b, b->strs, x.v)); return;
    case 0xd0: fputs(x.v ? "true" : "false", f); return;
    case 0xd1: fprintf(f, "%d", (int32_t)x.v); return;
    case 0xd2: { float v; memcpy(&v, &x.v, 4); fprintf(f, "%g", v); return; }
    case 0xd3: fprintf(f, "0x%08x", x.v); return;
    case 0xd4: case 0xd5: case 0xd6: { uint64_t v = u32(b, x.v) | (uint64_t)u32(b, x.v + 4ull) << 32; double d; memcpy(&d, &v, 8); if (x.t == 0xd6) fprintf(f, "%g", d); else fprintf(f, "0x%llx", (unsigned long long)v); return; }
    case 0xff: fputs("null", f); return;
    case 0xc0: case 0xc1: break;
    default: fprintf(f, "<%02x:%x>", x.t, x.v); return;
    }
    int flat = 1; uint32_t n = count(b, x); for (uint32_t i = 0; i < n && flat; i++) { bnode y = item(b, x, i, NULL); flat = y.t != 0xc0 && y.t != 0xc1; }
    fputc(x.t == 0xc0 ? '[' : '{', f);
    for (uint32_t i = 0; i < n; i++) {
        const char *k; bnode y = item(b, x, i, &k); if (i) fputs(", ", f);
        if (!flat || (n > 64 && i % 16 == 0)) fprintf(f, "\n%*s", depth + 1, "");
        if (x.t == 0xc1) fprintf(f, "%s: ", k);
        text(f, b, y, depth + 1);
    }
    fputc(x.t == 0xc0 ? ']' : '}', f);
}
static void put(const char *what, const uint8_t *p, size_t n, const char *out) {
    FILE *f = fopen(out, "wb"); byml b; bnode r; if (!f) { LOG("oot probe: %s cannot be written", out); return; }
    if (byml_open(&b, p, n, &r)) { text(f, &b, r, 0); fputc('\n', f); } else fwrite(p, 1, n, f);
    fclose(f); LOG("oot probe: %s, %zu bytes", what, n);
}

uint32_t *oot_bntx_argb(const uint8_t *file, size_t n, int *w, int *h, char *why, size_t why_n) __attribute__((weak));
static void tex(const char *what, const uint8_t *p, size_t n, const char *out) {
    int wh[2]; char why[96] = ""; uint32_t *px = oot_bntx_argb ? oot_bntx_argb(p, n, &wh[0], &wh[1], why, sizeof why) : NULL; FILE *f = px ? fopen(out, "wb") : NULL;
    if (f) { fwrite(wh, 4, 2, f); fwrite(px, 4, (size_t)wh[0] * wh[1], f); fclose(f); }
    LOG("oot probe: %s, %d x %d %s%s", what, px ? wh[0] : 0, px ? wh[1] : 0, why, f ? "" : " (not written)"); free(px);
}
static void xref(uint64_t base, const char *s) {   // the string's places, then every adrp + add pair of the module that makes one of them
    enum { PART = 1 << 20, OVER = 256 }; size_t l = strlen(s); uint8_t *b = malloc(PART + OVER); uint64_t at[8]; int n = 0; if (!b) return;
    for (uint64_t o = 0; o < 0x5000000 && n < 8; o += PART) {
        if (plat_mem_read(base + o, b, PART + OVER) && plat_mem_read(base + o, b, PART)) continue;
        for (uint8_t *q = b, *e = b + PART; q < e && n < 8 && (q = memchr(q, s[0], (size_t)(e - q))); q++) if (!memcmp(q, s, l + 1) && (q == b || !q[-1])) { at[n] = o + (uint64_t)(q - b); LOG("oot xref: \"%s\" at main+%#llx", s, (unsigned long long)at[n]); n++; }
    }
    int found = 0;
    for (uint64_t o = 0; n && o < 0x5000000 && found < 40; o += PART) {
        if (plat_mem_read(base + o, b, PART + OVER) && plat_mem_read(base + o, b, PART)) continue;
        for (uint32_t i = 0; i < PART / 4; i++) {
            uint32_t w; memcpy(&w, b + 4 * i, 4); if ((w & 0x9f000000) != 0x90000000) continue;
            int64_t im = (int64_t)(((uint64_t)((w >> 5) & 0x7ffff) << 2 | ((w >> 29) & 3)) << 43) >> 31; uint64_t page = ((o + 4ull * i) & ~0xfffull) + (uint64_t)im;
            for (int k = 0; k < n; k++) if ((at[k] & ~0xfffull) == page) for (uint32_t j = i + 1; j < i + 16; j++) {
                uint32_t a; memcpy(&a, b + 4 * j, 4);
                if ((a & 0xffc00000) == 0x91000000 && ((a >> 5) & 31) == (w & 31) && ((a >> 10) & 0xfff) == (at[k] & 0xfff)) { LOG("oot xref: taken at main+%#llx", (unsigned long long)(o + 4ull * j)); found++; break; }
            }
        }
    }
    LOG("oot probe: xref done, %d", found); free(b);
}

void oot_map_check(void);   // oot_map.c
void oot_gmd_dump(const char *out);   // oot_gmd.c
int oot_probe_ctl(char *line) {   // hle_hid.c, the control file's thread
    const char *e = getenv("DM_OOT_BOTTOM_PROBE"); if (!e || *e != '1' || strncmp(line, "oot ", 4)) return 0;
    char *save, *w = strtok_r(line + 4, " ", &save), *a = strtok_r(NULL, " ", &save), *b = strtok_r(NULL, " ", &save), *c = strtok_r(NULL, " ", &save);
    if (w && !strcmp(w, "ls") && a) { dm_fs_names(a, b ? atoi(b) : 400); LOG("oot probe: names done"); return 1; }
    if (w && !strcmp(w, "maps")) { oot_map_check(); return 1; }
    if (w && !strcmp(w, "dump") && a) { oot_gmd_dump(a); LOG("oot probe: dumped"); return 1; }
    if (w && !strcmp(w, "where")) {
        uint64_t base = (uint64_t)(uintptr_t)ws_main_base(), mgr = 0; plat_mem_read(base + 0x4e842a8, &mgr, 8); LOG("oot probe: main %#llx, game data %#llx", (unsigned long long)base, (unsigned long long)mgr); return 1;
    }
    if (w && !strcmp(w, "xref") && a) { xref((uint64_t)(uintptr_t)ws_main_base(), a); return 1; }
    size_t n = 0; uint8_t *p = a ? dm_fs_zs(a, &n) : NULL; if (!p) { LOG("oot probe: %s: nothing", a ? a : "?"); return 1; }
    if (!strcmp(w, "byml") && b) put(a, p, n, b);
    else if (!strcmp(w, "tex") && b) tex(a, p, n, b);
    else if (!strcmp(w, "sarc") && n > 0x20 && !memcmp(p, "SARC", 4)) {
        uint32_t hs = p[4] | p[5] << 8, data; memcpy(&data, p + 12, 4); uint32_t nf = p[hs + 6] | p[hs + 7] << 8; const uint8_t *names = p + hs + 12 + 16ull * nf + 8;
        for (uint32_t i = 0; i < nf; i++) {
            uint32_t s[4]; memcpy(s, p + hs + 12 + 16ull * i, 16); const char *nm = (const char *)names + 4ull * (s[1] & 0xffffff);
            if (!b) LOG("oot sarc: %s %u", nm, s[3] - s[2]); else if (c && !strcmp(nm, b) && (uint64_t)data + s[3] <= n) put(nm, p + data + s[2], s[3] - s[2], c);
        }
        LOG("oot probe: archive done");
    } else put(a, p, n, b ? b : "/dev/null");
    free(p); return 1;
}
