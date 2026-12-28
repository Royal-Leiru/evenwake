// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen: Ocarina of Time's open quests, in the game's own words and language, read from the player's own game while it runs.
//
// The game data keeps the step each quest is at (an enum whose values are the step names of ChallengeTable). A quest is listed while its step lies between "Ready" (not begun) and
// "Complete", as the game's own log marks it; nothing of the others is shown. Its text file ChallengeMsg/Info_<quest> has the name, and for a step what to do
// next (<step>_NextAction); a step without a text of its own keeps the last one before it, as in the game's log.
#include "hle.h"
#include "dm.h"
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oot_byml.h"
#include "oot_gmd.h"
#include "oot_map.h"

uint8_t *dm_fs_zs(const char *path, size_t *n);

static const struct { const char *name; uint32_t step; } Q[] = {   // the quests of the game's log and the keys of their steps
    {"Get_StoneOfForest", 0x7d776b61}, {"Meet_DekuTree", 0x3372689b}, {"Goto_HyruleCastle", 0xdb89c1a9}, {"Get_StoneOfFire", 0x1002b466}, {"Get_StoneOfWater", 0x5bca02a6},
    {"DoorOfTime", 0x378913ca}, {"AllSage", 0x003694b5}, {"SageOfForest", 0xa9632cca}, {"SageOfFire", 0xeea87aec}, {"SageOfWater", 0x560a64af},
    {"SageOfShadow", 0x7a91dbd5}, {"SageOfSpirit", 0x19189e9d}, {"Defeat_Ganon", 0x746f47c0}, {"Meet_GreatFairy", 0x682d1169}, {"Get_Epona", 0x92431c55},
    {"SubEvent_MaskSalesman", 0xea010310}, {"SubEvent_GetSwordBigGoron", 0x26a2e01c}, {"SubEvent_GetMelodySun", 0x44063c4e}, {"SubEvent_GetScarecrow", 0x9472302b}, {"SubEvent_GetStormSong", 0x7a5b9537},
};
enum { QUESTS = sizeof Q / sizeof *Q };
static const char *const SAGES[5] = {"SageOfForest", "SageOfFire", "SageOfWater", "SageOfShadow", "SageOfSpirit"};   // the five places of the sages' quest, in the order of its texts
static const char *const FAIRIES[5] = {"HavePlayedEvent.Dm_FairyFountain_Din", "HavePlayedEvent.Dm_FairyFountain_Frore", "HavePlayedEvent.Dm_FairyFountain_Wisdom", "HavePlayedEvent.Dm_FairyFountain_Nayru",
    "HavePlayedEvent.Dm_FairyFountain_Courage"};   // the same for the Great Fairies' quest: the game names one place, the first whose fairy has not been met

static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_lang[64] = "USen.Product.110.sarc.zs", g_have[64];   // the text archive the game opened; the one the texts below are from
static struct { uint8_t *p; size_t n; } g_msg[QUESTS], g_places;
static uint8_t *g_table; static size_t g_table_n;                   // ChallengeTable
static _Atomic int g_serial; static _Atomic uint32_t g_last;

void oot_quest_opened(const char *path) {   // any thread: a file of the game
    const char *m = strstr(path, "/Mals/"); if (!m || !strstr(m, ".sarc") || strlen(m + 6) >= sizeof g_lang) return;
    pthread_mutex_lock(&g_mu); if (strcmp(g_lang, m + 6)) { strcpy(g_lang, m + 6); atomic_store(&g_last, 0); } pthread_mutex_unlock(&g_mu);
}

int oot_quest_serial(void) {   // the reading thread: another number whenever a quest moves
    uint32_t h = 2166136261u, v; for (int i = 0; i < QUESTS; i++) { v = 0; gd_enum(Q[i].step, &v); h = (h ^ v) * 16777619u; }
    for (int i = 0; i < 5; i++) h = (h ^ (uint32_t)(gd_bool(gd_hash(FAIRIES[i])) + 1)) * 16777619u;
    if (!h) h = 1;
    if (atomic_exchange(&g_last, h) != h) atomic_fetch_add(&g_serial, 1);
    return atomic_load(&g_serial);
}

static uint32_t le(const uint8_t *p, size_t n, uint64_t at) { uint32_t v = 0; if (at + 4 <= n) memcpy(&v, p + at, 4); return v; }
static void texts(void) {   // g_mu held: the archive's twenty-one files, once a language
    if (!strcmp(g_have, g_lang)) return;
    strcpy(g_have, g_lang); char f[96]; size_t n; snprintf(f, sizeof f, "content:/Mals/%s", g_lang); if (strlen(f) > 3 && strcmp(f + strlen(f) - 3, ".zs")) strcat(f, ".zs");
    for (int i = 0; i < QUESTS; i++) { free(g_msg[i].p); g_msg[i].p = NULL; } free(g_places.p); g_places.p = NULL;
    uint8_t *p = dm_fs_zs(f, &n); int got = 0;
    if (p && n > 0x40 && !memcmp(p, "SARC", 4)) {
        const uint32_t hs = le(p, n, 4) & 0xffff, data = le(p, n, 12), nf = le(p, n, hs + 6ull) & 0xffff; const uint64_t names = hs + 12 + 16ull * nf + 8;
        for (uint32_t i = 0; i < nf; i++) {
            const uint64_t e = hs + 12 + 16ull * i, at = names + 4ull * (le(p, n, e + 4) & 0xffffff); const uint32_t a = le(p, n, e + 8), b = le(p, n, e + 12);
            if (at >= n || !memchr(p + at, 0, n - at) || b < a || (uint64_t)data + b > n) continue;
            const char *nm = (const char *)p + at; uint8_t **to = NULL; size_t *tn = NULL; char q[64];
            if (!strcmp(nm, "LocationMsg/Location.msbt")) { to = &g_places.p; tn = &g_places.n; }
            else if (!strncmp(nm, "ChallengeMsg/Info_", 18)) for (int k = 0; k < QUESTS; k++) { snprintf(q, sizeof q, "%s.msbt", Q[k].name); if (!strcmp(nm + 18, q)) { to = &g_msg[k].p; tn = &g_msg[k].n; } }
            if (to && !*to && (*to = malloc(b - a + 1))) { memcpy(*to, p + data + a, b - a); *tn = b - a; got++; }
        }
    }
    free(p); LOGQ(misc, "oot bottom: %d texts from %s", got, g_lang);
}
static int text(const uint8_t *p, size_t n, const char *label, char *out, size_t room) {   // an MSBT's text without its marks; 0 when the label is not there
    if (!p || n < 0x20 || memcmp(p, "MsgStdBn", 8)) return 0;
    uint64_t lbl = 0, txt = 0; const size_t want = strlen(label);
    for (uint64_t o = 0x20; o + 16 <= n;) { if (!memcmp(p + o, "LBL1", 4)) lbl = o + 16; if (!memcmp(p + o, "TXT2", 4)) txt = o + 16; o = (o + 16 + le(p, n, o + 4) + 15) & ~15ull; }
    if (!lbl || !txt) return 0;
    int64_t row = -1;
    for (uint32_t i = 0, k = le(p, n, lbl); i < k && i < 4096 && row < 0; i++) {
        uint32_t c = le(p, n, lbl + 4 + 8ull * i); uint64_t q = lbl + le(p, n, lbl + 8 + 8ull * i);
        for (; c && q < n; c--) { size_t l = p[q]; if (q + 5 + l > n) break; if (l == want && !memcmp(p + q + 1, label, l)) { row = le(p, n, q + 1 + l); break; } q += 5 + l; }
    }
    if (row < 0 || (uint64_t)row >= le(p, n, txt)) return 0;
    uint64_t q = txt + le(p, n, txt + 4 + 4ull * (uint64_t)row); size_t o = 0; const int wide = p[0x0c] == 1; if (wide) return 0;   // this game's texts are UTF-8
    while (q < n && p[q] && o + 1 < room) {
        const uint8_t c = p[q];
        if (c == 0x0e) { if (q + 7 > n) break; q += 7 + (p[q + 5] | p[q + 6] << 8); continue; }   // a mark: its group, type and size, two bytes each, then its data
        if (c == 0x0f) { q += 5; continue; }
        out[o++] = c == '\n' || c == '\t' ? ' ' : (char)c; q++;
    }
    while (o && ((uint8_t)out[o - 1] & 0xc0) == 0x80 && o + 1 >= room) o--;
    out[o] = 0; return o > 0;
}
static int next_action(int k, uint32_t at, char *out, size_t room) {   // what the step says, or the last step before it that says something
    byml b; bnode r; if (!byml_open(&b, g_table, g_table_n, &r)) return 0;
    char id[96]; snprintf(id, sizeof id, "/%s.", Q[k].name); int said = 0;
    for (uint32_t i = 0; i < count(&b, r); i++) {
        bnode c = item(&b, r, i, NULL), rid = get(&b, c, "__RowId"), steps = get(&b, c, "Steps"); if (rid.t != 0xa0 || !strstr(table(&b, b.strs, rid.v), id)) continue;
        for (uint32_t j = 0; j < count(&b, steps); j++) {
            bnode nm = get(&b, item(&b, steps, j, NULL), "Name"); if (nm.t != 0xa0) continue;
            const char *s = table(&b, b.strs, nm.v); char l[96]; snprintf(l, sizeof l, "%s_NextAction", s); if (text(g_msg[k].p, g_msg[k].n, l, out, room)) said = 1;
            if (gd_hash(s) == at) return said;
        }
    }
    return 0;   // a step this table does not know: nothing is claimed about it
}

__attribute__((visibility("default"))) char *nxhost_bottom_text(int what) {   // UTF-8; the caller frees it.  0: the open quests, a line each: name, tab, what to do next   1: the current place's name
    enum { ROOM = 16384 }; char *out = calloc(1, ROOM), name[256], act[1024], chosen[64] = ""; if (!out) return NULL;
    pthread_mutex_lock(&g_mu); texts();
    if (what == 1) { if (!text(g_places.p, g_places.n, oot_map_place(), out, ROOM)) out[0] = 0; pthread_mutex_unlock(&g_mu); return out; }
    if (!g_table) g_table = dm_fs_zs("content:/RSDB/Challenge.Product.111.rstbl.byml.zs", &g_table_n);
    const uint32_t idle = gd_hash("NotReady"), ready = gd_hash("Ready"), over = gd_hash("Complete"); size_t o = 0; int listed = 0;
    gd_text(0x874c7ed4u, chosen, sizeof chosen);   // the quest marked in the game's log comes first
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < QUESTS; k++) {
        uint32_t step; if ((!strcmp(Q[k].name, chosen)) != (pass == 0) || !gd_enum(Q[k].step, &step) || step == idle || step == ready || step == over) continue;
        if (!text(g_msg[k].p, g_msg[k].n, "Name", name, sizeof name) || !next_action(k, step, act, sizeof act)) { LOGQ(misc, "oot bottom: quest %s has no text for its step %08x", Q[k].name, step); continue; }
        const int sages = !strcmp(Q[k].name, "AllSage") && (step == gd_hash("Step01") || step == gd_hash("Step01_01")), fairies = !strcmp(Q[k].name, "Meet_GreatFairy") && step == gd_hash("GoToHyruleCastle");
        for (int i = 0, more = 1; (sages || fairies) && i < 5 && more; i++) {   // these two end in a list of places
            char l[64], t[128]; uint32_t v; int waits = fairies && gd_bool(gd_hash(FAIRIES[i])) == 0; if (fairies && waits) more = 0;
            for (int j = 0; sages && j < QUESTS; j++) if (!strcmp(Q[j].name, SAGES[i])) waits = gd_enum(Q[j].step, &v) && v != over;
            snprintf(l, sizeof l, "%s_NextActionContent_%02d", sages ? "Step01" : "GoToHyruleCastle", i);
            if (waits && text(g_msg[k].p, g_msg[k].n, l, t, sizeof t)) { strncat(act, sages ? " \xE2\x80\xA2 " : " ", sizeof act - strlen(act) - 1); strncat(act, t, sizeof act - strlen(act) - 1); }
        }
        o += (size_t)snprintf(out + o, ROOM - o, "%s\t%s\n", name, act); if (o >= ROOM) break;
        listed++;
    }
    LOGQ(misc, "oot bottom: %d open quests", listed);
    pthread_mutex_unlock(&g_mu); return out;
}
