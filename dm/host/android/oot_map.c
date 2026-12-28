// SPDX-License-Identifier: GPL-3.0-or-later
// Evenwake's bottom screen: Ocarina of Time's maps, read from the player's own game while it runs. Nothing of the game is kept or written anywhere.
//
// Which map: the game data names the running scene (KakarikoVillage_Adult, FireTemple). MapMenuInfo names each scene's picture; MapCaptureInfo, whose entries stand in the same order, holds
// the point it was taken over (CameraPos X and Z) and the ground it covers from edge to edge (Height, which is the picture's width: measured against the game's own arrow in Kokiri Forest).
// A field has one picture, UI/CustomTex/Map/Field/<area>_<state>; the state is the one the game opened for its own minimap (Mini_<area>_<state>).
// A dungeon has a picture a floor, UI/CustomTex/Map/Dungeon/<dungeon>_<floor>[_Lv<water>][_State<nn>]_Main, and <dungeon>_<floor>[_State<nn>]_Alpha at half its size, which says whose ground each point is:
// 255 - room in both channels, the second one for the neighbour where two rooms meet, 0 for none; ..._Grad, as large, is bright at the doors: so far a room that has been found shows of the next one. A room the player has not been in is not drawn; with the dungeon's map in hand its shape is,
// dark. A place can lie inside another's scene (the ranch and the lake in Hyrule Field): LocationArea names those, and the scene's LocationArea actors are the ground they cover. MapParam holds the heights the floors begin at and the ways out. Scenes without a picture (Ganon's Castle's inside, the Training Ground) have no map here either.
#include "hle.h"
#include "dm.h"
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "oot_byml.h"
#include "oot_gmd.h"
#include "oot_map.h"

uint8_t *dm_fs_zs(const char *path, size_t *n);
uint32_t *oot_bntx_argb(const uint8_t *file, size_t n, int *w, int *h, char *why, size_t why_n) __attribute__((weak));   // oot_map_tex.cpp, in this game's host only

static float num(bnode x) { float f; memcpy(&f, &x.v, 4); return x.t == 0xd2 ? f : x.t == 0xd1 || x.t == 0xd3 ? (float)(int32_t)x.v : 0; }
static const char *str(const byml *b, bnode x) { return x.t == 0xa0 ? table(b, b->strs, x.v) : ""; }
static void copy(char *to, size_t n, const char *s) { snprintf(to, n, "%s", s); }

enum { MOST = 96, FLOORS = 8, ROOMS = 64, EXITS = 24, OPENED = 128, ZONES = 48, ZONE_PTS = 64 };
struct exit { float at[3], turn; int floor; };
// What the game marks on its own map, and when: a dungeon's chests (ticked once open), locked doors (until opened) and boss with the compass in hand, over rooms not yet found as well; a shop, a game or a
// fairy's fountain once met; hearts and tokens once taken; a dungeon's entrance. Kinds under 64 are MapParam's IconType of a Facility.
enum { K_BOSS = 0, K_CHEST = 100, K_LOCK, K_BOSS_LOCK, K_TOKEN, K_HEART, K_DUNGEON, MARKS = 480 };
struct mark { float at[3]; uint32_t flag; uint64_t id; uint8_t area, floor, kind; };
static struct mark g_mark[MARKS]; static int g_marks;
struct area {
    char scene[40], place[32], tex[40];   // the scene; its place's name (LocationMsg); its picture without the state, "" for none
    float x, z, h; uint8_t dungeon, floors, exits; int8_t first; float from[FLOORS]; struct exit out[EXITS];
};
static struct area g_area[MOST];
static int g_areas = -1;
struct zone { char scene[40]; int area; uint32_t flag; uint8_t neg, n; float at[ZONE_PTS][2], round; };   // a place inside a scene: a convex piece of ground (x, z), or round about at[0]; not while the flag is known to forbid it (the lake's, its first visit, is an expression the reader does not know: it counts as met)
static struct zone g_zone[ZONES]; static int g_zones;
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static char g_opened[OPENED][56]; static int g_open_n;   // the map pictures the game opened, each once, the newest last
static struct { int area, floor, map; uint8_t in[ROOMS]; int rooms, known; float at[3]; char tex[FLOORS][56], mask[FLOORS][56]; } g_now = {.area = -1};
static int g_serial;

static size_t bare(const char *n) { size_t l = strlen(n); return l > 3 && n[l - 3] == '_' ? l - 3 : l; }   // KokiriForest_Child_00 -> KokiriForest_Child
static struct area *slot(const char *scene) {
    for (int i = 0; i < g_areas; i++) if (!strcmp(g_area[i].scene, scene)) return &g_area[i];
    if (g_areas >= MOST || !*scene || strlen(scene) >= sizeof g_area[0].scene) return NULL;
    struct area *a = &g_area[g_areas++]; memset(a, 0, sizeof *a); copy(a->scene, sizeof a->scene, scene); return a;
}
static void pictures(const byml *cb, bnode caps, const byml *mb, bnode menu) {
    for (uint32_t i = 0; i < count(mb, menu) && i < count(cb, caps); i++) {
        bnode cap = item(cb, caps, i, NULL), pos = get(cb, cap, "CameraPos"), row = item(mb, menu, i, NULL), tex = get(mb, row, "TextureName"), sc = get(mb, row, "BancName"), other = get(mb, row, "ChangeBancInfo");
        float h = num(get(cb, cap, "Height")); if (!(h > 1)) continue;
        for (uint32_t j = 0; j < count(mb, sc) + count(mb, other); j++) {
            uint32_t k = j < count(mb, sc) ? j : 1;   // the other scenes of an area are its adult one's
            const char *s = str(mb, k == j ? item(mb, sc, j, NULL) : get(mb, item(mb, other, j - count(mb, sc), NULL), "BancName")), *t = str(mb, item(mb, tex, k, NULL));
            struct area *a = slot(s); if (!a || !*t || strlen(t) >= sizeof a->tex) continue;   // a later entry is the area's own (Ganon's Castle beside Hyrule Castle)
            copy(a->tex, sizeof a->tex, t); a->tex[bare(t)] = 0; copy(a->place, sizeof a->place, str(mb, get(mb, row, "LocationName")));
            a->x = num(get(cb, pos, "X")); a->z = num(get(cb, pos, "Z")); a->h = h; a->dungeon = get(cb, cap, "IsDungeon").v == 1;
        }
    }
}
static void ways_out(const byml *b, bnode list, struct area *a, int floor) {
    for (uint32_t i = 0; i < count(b, list) && a->exits < EXITS; i++) {
        bnode x = item(b, list, i, NULL), p = get(b, x, "Trans"); if (get(b, x, "IsVisible").v != 1 || get(b, x, "IconType").v == 1 || !str(b, get(b, x, "Location"))[0] || count(b, p) != 3) continue;   // type 2 leads out of a dungeon; into one (type 1, a mark below) and one without a name (a grotto, the Lost Woods' paths) the game's map does not show
        struct exit *e = &a->out[a->exits++]; for (uint32_t k = 0; k < 3; k++) e->at[k] = num(item(b, p, k, NULL));
        e->turn = -num(get(b, x, "IconRotate"));   // counted against the clock
        e->floor = floor;
    }
}
static uint64_t wide(const byml *b, bnode x) { uint64_t v = 0; if ((x.t == 0xd4 || x.t == 0xd5) && (uint64_t)x.v + 8 <= b->n) memcpy(&v, b->p + x.v, 8); return x.t == 0xd1 || x.t == 0xd3 ? x.v : v; }
static void mark(const byml *b, bnode x, const struct area *a, int floor, int kind, uint32_t flag, uint64_t id) {
    bnode p = get(b, x, get(b, x, "IsUseOriginTrans").v == 1 ? "OriginTrans" : "Trans"); if (count(b, p) != 3 || g_marks >= MARKS) return;
    struct mark *m = &g_mark[g_marks++]; for (uint32_t k = 0; k < 3; k++) m->at[k] = num(item(b, p, k, NULL));
    m->area = (uint8_t)(a - g_area); m->floor = (uint8_t)floor; m->kind = (uint8_t)kind; m->flag = flag; m->id = id;
}
static void marks(const byml *b, bnode from, const struct area *a, int floor) {   // a field's, or a floor's
    bnode l = get(b, from, "Facility"), x; uint32_t v; char n[24]; const char *s;
#define EACH(name) l = get(b, from, name); for (uint32_t i = 0; x = item(b, l, i, NULL), i < count(b, l); i++)
    EACH("Facility") { s = str(b, get(b, x, "GameDataHashName")); const int t = (int)num(get(b, x, "IconType")); if (*s ? t > 0 && t < 64 : a->dungeon && !t) mark(b, x, a, floor, t, *s ? gd_hash(s) : 0, 0); }
    EACH("TBox") { snprintf(n, sizeof n, "%llu", (unsigned long long)wide(b, get(b, x, "InstanceID"))); if (gd_field(0xce0c4dfeu, gd_hash(n), &v)) mark(b, x, a, floor, K_CHEST, v, 0); }
    EACH("Door") if (get(b, x, "IsChainLocked").v == 1) { snprintf(n, sizeof n, "%llu", (unsigned long long)wide(b, get(b, x, "InstanceID"))); if (gd_field(0x5dce1b79u, gd_hash(n), &v)) mark(b, x, a, floor, get(b, x, "IsBossRoom").v == 1 ? K_BOSS_LOCK : K_LOCK, v, 0); }
    EACH("CollectSign") mark(b, x, a, floor, K_TOKEN, 0, wide(b, get(b, x, "InstanceID")) ^ 2);
    EACH("CollectHeart") { s = str(b, get(b, x, "GameDataHashName")); mark(b, x, a, floor, K_HEART, *s ? gd_hash(s) : 0, wide(b, get(b, x, "ActorHash"))); }
    EACH("EntranceAnchor") if (get(b, x, "IconType").v == 1 && get(b, x, "IsVisible").v == 1 && gd_field(0x59eb9ab3u, gd_hash(str(b, get(b, x, "Location"))), &v)) mark(b, x, a, floor, K_DUNGEON, v, 0);
#undef EACH
}
static void params(const byml *b, bnode root) {
    for (uint32_t i = 0; i < count(b, root); i++) {
        const char *s; bnode x = item(b, root, i, &s), fl = get(b, x, "Floor"); struct area *a = slot(s); if (!a) continue;
        if (!count(b, get(b, x, "Room"))) { ways_out(b, get(b, x, "EntranceAnchor"), a, 0); marks(b, x, a, 0); continue; }
        a->dungeon = 1; a->first = (int8_t)num(get(b, x, "MinFloor")); a->floors = (uint8_t)(count(b, fl) < FLOORS ? count(b, fl) : FLOORS); if (!a->place[0]) copy(a->place, sizeof a->place, s);
        for (int k = 0; k < a->floors; k++) { bnode f = item(b, fl, (uint32_t)k, NULL); a->from[k] = num(get(b, f, "TransY")); ways_out(b, get(b, f, "EntranceAnchor"), a, k); marks(b, f, a, k); }
    }
}
static void turned(const float r[3], const float v[3], const float t[3], float out[3]) {   // angles about X, Y and Z, in that order
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    out[0] = cz * cy * v[0] + (cz * sy * sx - sz * cx) * v[1] + (cz * sy * cx + sz * sx) * v[2] + t[0];
    out[1] = sz * cy * v[0] + (sz * sy * sx + cz * cx) * v[1] + (sz * sy * cx - cz * sx) * v[2] + t[1];
    out[2] = -sy * v[0] + cy * sx * v[1] + cy * cx * v[2] + t[2];
}
static void xyz(const byml *b, bnode x, float v[3]) { static const char *const K[] = {"X", "Y", "Z"}; for (uint32_t i = 0; i < 3; i++) v[i] = num(x.t == 0xc0 ? item(b, x, i, NULL) : get(b, x, K[i])); }
static void own_shape(const char *actor, const float rot[3], const float at[3], const struct zone *z) {   // an area whose actor has a shape of its own (the ranch's): its convex pieces
    char f[128], head[96]; size_t n; snprintf(f, sizeof f, "content:/Pack/Actor/%s.pack.zs", actor); const int hl = snprintf(head, sizeof head, "Phive/ShapeParam/%s_", actor);
    uint8_t *p = dm_fs_zs(f, &n), *shape = NULL; if (!p || n < 0x28 || memcmp(p, "SARC", 4)) { free(p); return; }
    uint32_t hs = p[4] | p[5] << 8, data, nf; memcpy(&data, p + 12, 4); nf = (uint64_t)hs + 12 <= n ? p[hs + 6] | p[hs + 7] << 8 : 0; const uint64_t nodes = hs + 12ull, names = nodes + 16ull * nf + 8;
    size_t sn = 0;
    for (uint32_t i = 0; i < nf && names < n && !shape; i++) {
        uint32_t e[4]; memcpy(e, p + nodes + 16ull * i, 16); const uint64_t nm = names + 4ull * (e[1] & 0xffffff);
        if (nm + (unsigned)hl < n && !memcmp(p + nm, head, (size_t)hl) && e[3] > e[2] && (uint64_t)data + e[3] <= n && (shape = malloc(e[3] - e[2]))) { sn = e[3] - e[2]; memcpy(shape, p + data + e[2], sn); }
    }
    byml b; bnode r = {0}, list = {0}; if (byml_open(&b, shape, sn, &r)) list = get(&b, r, "Polytope");
    for (uint32_t i = 0; i < count(&b, list) && g_zones < ZONES; i++) {
        bnode q = item(&b, list, i, NULL), vs = get(&b, q, "Vertices"); float qr[3], qt[3], v[3], w[3]; xyz(&b, get(&b, q, "OffsetRotation"), qr); xyz(&b, get(&b, q, "OffsetTranslation"), qt); for (int k = 0; k < 3; k++) qr[k] *= (float)M_PI / 180;
        struct zone *o = &g_zone[g_zones]; *o = *z; o->n = 0; o->round = 0;
        if (count(&b, vs) > ZONE_PTS) { LOG("[RED] oot bottom: %s: a piece of %u points left out", actor, count(&b, vs)); continue; }
        for (uint32_t k = 0; k < count(&b, vs); k++) { xyz(&b, item(&b, vs, k, NULL), v); turned(qr, v, qt, w); turned(rot, w, at, v); o->at[o->n][0] = v[0]; o->at[o->n++][1] = v[2]; }
        if (o->n > 2) g_zones++;
    }
    free(shape); free(p);
}
static void zones_of(const char *scene) {   // the places inside a scene, from its LocationArea actors; the unit shape reaches from -1 to 1
    char dir[40], f[160]; size_t n; copy(dir, sizeof dir, scene); char *u = strstr(dir, "_Child"); if (!u) u = strstr(dir, "_Adult"); const char *who = u ? scene + (u - dir) : ""; if (u) *u = 0;
    snprintf(f, sizeof f, "content:/Banc/%s/%s_Static.bcett.byml.zs", dir, scene); byml b; bnode r; uint8_t *p = dm_fs_zs(f, &n); if (!byml_open(&b, p, n, &r)) { free(p); return; }
    bnode list = get(&b, r, "Actors");
    for (uint32_t i = 0; i < count(&b, list) && g_zones < ZONES; i++) {
        bnode x = item(&b, list, i, NULL), dyn, sh, pres; const char *g = str(&b, get(&b, x, "Gyaml")); if (strncmp(g, "LocationArea", 12)) continue;
        dyn = get(&b, x, "Dynamic"); char name[48]; snprintf(name, sizeof name, "%s%.6s", str(&b, get(&b, dyn, "Location")), who);
        struct zone z = {0}; for (z.area = 0; z.area < g_areas && strcmp(g_area[z.area].scene, name); z.area++) { }
        if (z.area == g_areas || !strcmp(name, scene) || !g_area[z.area].tex[0]) continue;   // the scene's own, or a place without a map (the Temple of Time)
        copy(z.scene, sizeof z.scene, scene); pres = get(&b, x, "Presence"); const char *flag = str(&b, get(&b, pres, "FlagName")); if (*flag) z.flag = gd_hash(flag); z.neg = get(&b, pres, "IsNegation").v == 1;
        float rot[3], at[3], size[3] = {1, 1, 1}; xyz(&b, get(&b, x, "Rotate"), rot); xyz(&b, get(&b, x, "Translate"), at); bnode sc = get(&b, x, "Scale"); if (count(&b, sc) == 3) xyz(&b, sc, size);
        if (g[12]) { own_shape(g, rot, at, &z); continue; }
        sh = get(&b, dyn, "RigidBodyShapeType"); const int kind = sh.t == 0xd1 ? (int)sh.v : 1;   // 1 a box, 3 a cylinder
        if (kind == 3) { z.n = 1; z.at[0][0] = at[0]; z.at[0][1] = at[2]; z.round = size[0]; }
        else if (kind == 1) for (int k = 0; k < 4; k++) { const float v[3] = {k & 1 ? size[0] : -size[0], 0, k & 2 ? size[2] : -size[2]}; float w[3]; turned(rot, v, at, w); z.at[z.n][0] = w[0]; z.at[z.n++][1] = w[2]; }
        else { LOG("[RED] oot bottom: %s: an area of shape %d is not known", name, kind); continue; }
        g_zone[g_zones++] = z;
    }
    free(p);
}
static int within(const struct zone *z, float x, float y) {   // no gap of half a turn or more between the directions to its points
    if (z->round > 0) return hypotf(x - z->at[0][0], y - z->at[0][1]) <= z->round;
    float a[ZONE_PTS], gap; int n = z->n; for (int i = 0; i < n; i++) { float t = atan2f(z->at[i][1] - y, z->at[i][0] - x); int k = i; for (; k && a[k - 1] > t; k--) a[k] = a[k - 1]; a[k] = t; }
    if (n < 3) return 0;
    gap = a[0] + 2 * (float)M_PI - a[n - 1]; for (int i = 1; i < n; i++) gap = fmaxf(gap, a[i] - a[i - 1]);
    return gap <= (float)M_PI;
}
static int place_in(int k, const float at[3]) {   // the scene's area, or the one inside it the player stands in
    for (int i = 0; i < g_zones; i++) if (!strcmp(g_zone[i].scene, g_area[k].scene) && within(&g_zone[i], at[0], at[2]) && (!g_zone[i].flag || gd_bool(g_zone[i].flag) != g_zone[i].neg)) return g_zone[i].area;
    return k;
}
static void areas(void) {   // g_mu held
    if (g_areas >= 0) return;
    g_areas = 0; size_t cn, mn, pn; byml cb, mb, pb; bnode cr, mr, pr;
    uint8_t *c = dm_fs_zs("content:/Game/MapCaptureInfo/MapCaptureInfo.game__MapCaptureInfo.bgyml", &cn), *m = dm_fs_zs("content:/Game/MapMenuInfo/MapMenuInfo.game__ui__MapMenuInfo.bgyml", &mn),
        *p = dm_fs_zs("content:/Banc/BancBasedResource/MapParam.byml.zs", &pn);
    if (byml_open(&cb, c, cn, &cr) && byml_open(&mb, m, mn, &mr)) pictures(&cb, get(&cb, cr, "MapCaptureParamArray"), &mb, get(&mb, mr, "MapMenuParamArray"));
    if (byml_open(&pb, p, pn, &pr)) params(&pb, pr);
    free(c); free(m); free(p);
    size_t ln; byml lb; bnode lr; uint8_t *l = dm_fs_zs("content:/Banc/BancBasedResource/LocationArea.byml.zs", &ln);
    if (byml_open(&lb, l, ln, &lr)) for (uint32_t i = 0; i < count(&lb, lr); i++) { const char *s; bnode x = item(&lb, lr, i, &s); if (count(&lb, get(&lb, x, "LargeZone")) && count(&lb, get(&lb, x, "Zone"))) zones_of(s); }   // a large place with others in it
    free(l);
    LOGQ(misc, "oot bottom: %d scenes, %d pieces of places inside another", g_areas, g_zones);
}

void oot_map_opened(const char *path) {   // any thread: a file of the game
    const char *m = strstr(path, "/CustomTex/Map/"); if (!m) return;
    m += 15; if (!strncmp(m, "Field/Mini_", 11)) m += 11; else if (!strncmp(m, "Dungeon/", 8)) m += 8; else return;
    char n[56]; const char *e = strchr(m, '.'); size_t l = e ? (size_t)(e - m) : 0; if (!l || l >= sizeof n) return;
    memcpy(n, m, l); n[l] = 0;
    LOGQ(misc, "oot bottom: opened %s", n);
    pthread_mutex_lock(&g_mu);
    int i = 0; while (i < g_open_n && strcmp(g_opened[i], n)) i++;
    if (i == g_open_n && g_open_n == OPENED) i = 0;
    if (i < g_open_n) { memmove(g_opened[i], g_opened[i + 1], (size_t)(g_open_n - i - 1) * sizeof g_opened[0]); g_open_n--; }
    strcpy(g_opened[g_open_n++], n);
    pthread_mutex_unlock(&g_mu);
}
static const char *newest(const char *head, const char *tail) {   // g_mu held: the picture the game opened last whose name begins and ends so
    for (int i = g_open_n - 1; i >= 0; i--) { size_t l = strlen(g_opened[i]), h = strlen(head), t = strlen(tail); if (l >= h + t && !strncmp(g_opened[i], head, h) && !strcmp(g_opened[i] + l - t, tail)) return g_opened[i]; }
    return NULL;
}
static void floor_name(const struct area *a, int floor, char *out, size_t n) { int f = a->first + floor; snprintf(out, n, f < 0 ? "%s_B%d" : "%s_%dF", a->tex, f < 0 ? -f : f + 1); }

void oot_map_update(struct oot_map_state *s) {   // the reading thread, before each status: what the bottom screen's map is of, counted in g_serial
    char scene[64]; float at[3]; memset(s, 0, sizeof *s); s->u = s->v = -1;
    if (!gd_text(0x1d6189dau, scene, sizeof scene) || !gd_vec(0x960ad56au, at)) return;   // the scene the save stands in; Player_Pos_For_Map: inside a house or a grotto, its entrance
    pthread_mutex_lock(&g_mu); areas();
    int k = 0; while (k < g_areas && strcmp(g_area[k].scene, scene)) k++;
    k = k == g_areas ? -1 : place_in(k, at);
    const struct area *a = k >= 0 ? &g_area[k] : NULL; int floor = 0, map = 0, known = 0, rooms = 0; uint8_t in[ROOMS] = {0}; char tex[FLOORS][56] = {{0}}, mask[FLOORS][56] = {{0}}, head[56];
    if (a && a->tex[0] && a->dungeon) {
        for (int i = 0; i < a->floors; i++) { floor_name(a, i, head, sizeof head); const char *t = newest(head, "_Main"); if (t) copy(tex[i], sizeof tex[i], t); t = newest(head, "_Alpha"); if (t) copy(mask[i], sizeof mask[i], t); if (at[1] + 0.5f >= a->from[i]) floor = i; }
        while (rooms < ROOMS) {   // as many as the save knows
            char r[24]; uint32_t set, v; snprintf(r, sizeof r, "DungeonRoom%03d", rooms); if (!gd_field(0xe677966eu, gd_hash(a->scene), &set) || !gd_field(set, gd_hash(r), &v)) break;
            rooms++;
        }
        known = rooms && gd_rooms(a->scene, rooms, in);
        char key[80]; snprintf(key, sizeof key, "DungeonInfo.%s.IsGetMap", a->scene); map = gd_bool(gd_hash(key)) == 1;
        snprintf(key, sizeof key, "DungeonInfo.%s", a->scene); uint32_t v, bits; if (gd_field(gd_hash(key), 0x05b159d1u, &v) && gd_uint(v, &bits)) s->been = (int)bits;
        s->floors = a->floors; s->first = a->first; s->floor = floor;
    } else if (a && a->tex[0]) { const char *t = newest(a->tex, ""); if (t && bare(t) == strlen(a->tex)) copy(tex[0], sizeof tex[0], t); }
    s->kind = !a || !a->tex[0] ? OOT_MAP_NONE : !a->dungeon ? OOT_MAP_FIELD : known ? OOT_MAP_DUNGEON : OOT_MAP_NONE;
    if (k != g_now.area || floor != g_now.floor || map != g_now.map || known != g_now.known || rooms != g_now.rooms || memcmp(in, g_now.in, sizeof in) || memcmp(tex, g_now.tex, sizeof tex) || memcmp(mask, g_now.mask, sizeof mask)) {
        g_now.area = k; g_now.floor = floor; g_now.map = map; g_now.known = known; g_now.rooms = rooms; memcpy(g_now.in, in, sizeof in); memcpy(g_now.tex, tex, sizeof tex); memcpy(g_now.mask, mask, sizeof mask); g_serial++;
        char seen[ROOMS + 1]; for (int i = 0; i < rooms; i++) seen[i] = in[i] ? '1' : '0'; seen[rooms] = 0;
        LOGQ(misc, "oot bottom: scene %s, %s, floor %d of %d, rooms %s%s", scene, s->kind == OOT_MAP_NONE ? "no map" : a->tex, floor, a ? a->floors : 0, seen, map ? ", map in hand" : "");
    }
    memcpy(g_now.at, at, sizeof at);
    if (s->kind != OOT_MAP_NONE) { s->u = 0.5f + (at[0] - a->x) / a->h; s->v = 0.5f + (at[2] - a->z) / (a->h * OOT_MAP_SHAPE); if (!(s->u >= 0 && s->u <= 1 && s->v >= 0 && s->v <= 1)) s->u = s->v = -1; }
    s->serial = g_serial;
    pthread_mutex_unlock(&g_mu);
}
const char *oot_map_place(void) { pthread_mutex_lock(&g_mu); const char *p = g_now.area >= 0 ? g_area[g_now.area].place : ""; pthread_mutex_unlock(&g_mu); return p; }   // the table stays

static uint32_t *picture(const char *dir, const char *name, int *w, int *h) {
    char f[160], why[96] = "not in the game's files"; size_t n; snprintf(f, sizeof f, "content:/UI/CustomTex/Map/%s/%s.bntx.zs", dir, name);
    uint8_t *p = dm_fs_zs(f, &n); uint32_t *px = p && oot_bntx_argb ? oot_bntx_argb(p, n, w, h, why, sizeof why) : NULL; free(p);
    if (px) LOGQ(misc, "oot bottom: map %s, %d x %d (%s)", name, *w, *h, why); else LOGQ(misc, "oot bottom: map %s: %s", name, why);
    return px;
}
static uint32_t *first_of(const char *dir, const char *opened, const char *head, const char *const *tails, int *w, int *h) {
    uint32_t *px = opened[0] ? picture(dir, opened, w, h) : NULL;
    for (; !px && *tails; tails++) { char n[72]; snprintf(n, sizeof n, "%s%s", head, *tails); px = picture(dir, n, w, h); }
    return px;
}
static uint32_t *beside(const char *head, const char *main, const char *tail, int *w, int *h) {   // a floor's other picture: of the same state as its map, of none, or the first
    char n[72]; const char *st = strstr(main, "_State"); uint32_t *px = NULL;
    if (st) { snprintf(n, sizeof n, "%s%.8s%s", head, st, tail); px = picture("Dungeon", n, w, h); }
    if (!px) { snprintf(n, sizeof n, "%s%s", head, tail); px = picture("Dungeon", n, w, h); }
    if (!px) { snprintf(n, sizeof n, "%s_State00%s", head, tail); px = picture("Dungeon", n, w, h); }
    return px;
}
static uint32_t *dungeon(const struct area *a, int floor, const char *opened, const char *open_mask, const uint8_t *in, int rooms, int map, int *w, int *h) {
    static const char *const MAIN[] = {"_Main", "_State00_Main", "_Lv3_Main", "_Lv3_State00_Main", NULL};
    char head[56]; floor_name(a, floor, head, sizeof head); int mw = 0, mh = 0, bw = 0, bh = 0;
    uint32_t *px = first_of("Dungeon", opened, head, MAIN, w, h); uint32_t *mask = px && open_mask[0] ? picture("Dungeon", open_mask, &mw, &mh) : NULL; if (px && !mask) mask = beside(head, opened, "_Alpha", &mw, &mh);
    uint32_t *back = NULL; if (mask && map) back = beside(head, opened, "_Back", &bw, &bh);
    int gw = 0, gh = 0; uint32_t *fade = mask ? beside(head, opened, "_Grad", &gw, &gh) : NULL; if (gw != mw || gh != mh) { free(fade); fade = NULL; }
    if (!mask || mw < 1 || mh < 1) { free(px); free(mask); free(back); return NULL; }   // without it nothing says which rooms are still to be found
    long seen = 0, hidden = 0, none = 0;
    for (int y = 0; y < *h; y++) for (int x = 0; x < *w; x++) {
        const size_t at = (size_t)(y * (long)mh / *h) * (size_t)mw + (size_t)(x * (long)mw / *w); uint32_t *p = &px[(size_t)y * (size_t)*w + (size_t)x], m = mask[at]; if (!(*p >> 24)) continue;
        int r = 255 - (int)(m >> 16 & 255), q = 255 - (int)(m >> 24);   // 255 for "none" is beyond every room
        if (r < rooms && in[r]) { seen++; continue; }
        const uint32_t door = fade && q < rooms && in[q] ? fade[at] >> 16 & 255 : 0;
        if (r >= rooms && q >= rooms) none++; else hidden++;
        const uint32_t dark = back && bw == *w && bh == *h ? (back[(size_t)y * (size_t)bw + (size_t)x] & 0xff000000u) | 0x2b2419u : 0;
        if (!door) *p = dark;
        else if (!(dark >> 24)) *p = (*p & 0xffffffu) | (*p >> 24) * door / 255 << 24;
        else { uint32_t c = 0; for (int s = 0; s < 24; s += 8) c |= ((*p >> s & 255) * door + (dark >> s & 255) * (255 - door)) / 255 << s; *p = (dark & 0xff000000u) | c; }
    }
    LOGQ(misc, "oot bottom: %s: %ld points seen, %ld hidden, %ld of no room", head, seen, hidden, none);
    free(mask); free(back); free(fade); return px;
}

__attribute__((visibility("default"))) uint32_t *nxhost_bottom_map(int floor, int *w, int *h) {   // the current map, ARGB, or another floor of the dungeon; the caller frees it
    static const char *const FIELD[] = {"_00", NULL}; struct area a; char opened[56] = "", mask[56] = ""; uint8_t in[ROOMS]; int rooms, map;
    pthread_mutex_lock(&g_mu);
    if (g_now.area < 0) { pthread_mutex_unlock(&g_mu); return NULL; }
    a = g_area[g_now.area]; memcpy(in, g_now.in, sizeof in); rooms = g_now.known ? g_now.rooms : 0; map = g_now.map;
    if (!a.dungeon) floor = 0; else if (floor < 0 || floor >= a.floors) floor = g_now.floor;
    strcpy(opened, g_now.tex[floor]); strcpy(mask, g_now.mask[floor]);
    pthread_mutex_unlock(&g_mu);
    if (!a.tex[0]) return NULL;
    return a.dungeon ? (rooms ? dungeon(&a, floor, opened, mask, in, rooms, map, w, h) : NULL) : first_of("Field", opened, a.tex, FIELD, w, h);
}
__attribute__((visibility("default"))) int nxhost_bottom_exits(int floor, int *out, int most) {   // the ways out of the current map: u and v in 1/10000 and the turn in degrees each; returns how many
    int n = 0; pthread_mutex_lock(&g_mu);
    if (g_now.area >= 0 && g_area[g_now.area].tex[0]) {
        const struct area *a = &g_area[g_now.area]; if (floor < 0) floor = g_now.floor;
        for (int i = 0; i < a->exits && n < most; i++) {
            const struct exit *e = &a->out[i]; float u = 0.5f + (e->at[0] - a->x) / a->h, v = 0.5f + (e->at[2] - a->z) / (a->h * OOT_MAP_SHAPE);
            if (u < 0 || u > 1 || v < 0 || v > 1 || (a->dungeon && e->floor != floor)) continue;
            out[3 * n] = (int)lrintf(u * 10000); out[3 * n + 1] = (int)lrintf(v * 10000); out[3 * n + 2] = (int)lrintf(e->turn); n++;
        }
    }
    pthread_mutex_unlock(&g_mu); return n;
}

__attribute__((visibility("default"))) int nxhost_bottom_marks(int floor, int *out, int most) {   // what is marked on the current map: kind, u and v in 1/10000, whether ticked and the floor each; the boss of every floor
    int n = 0; pthread_mutex_lock(&g_mu);
    if (g_now.area >= 0 && g_area[g_now.area].tex[0]) {
        const struct area *a = &g_area[g_now.area]; char key[80]; snprintf(key, sizeof key, "DungeonInfo.%s.IsGetCompass", a->scene); const int compass = a->dungeon && gd_bool(gd_hash(key)) == 1; if (floor < 0) floor = g_now.floor;
        for (int i = 0; i < g_marks && n < most; i++) {
            const struct mark *m = &g_mark[i]; if (m->area != g_now.area || (a->dungeon && m->floor != floor && m->kind != K_BOSS)) continue;
            const float u = 0.5f + (m->at[0] - a->x) / a->h, v = 0.5f + (m->at[2] - a->z) / (a->h * OOT_MAP_SHAPE); if (u < 0 || u > 1 || v < 0 || v > 1) continue;
            const int is = m->flag ? gd_bool(m->flag) : m->id ? gd_flag(m->id) : 1; int show = is == 1;
            if (m->kind == K_BOSS) show = compass; else if (m->kind == K_CHEST) show = compass && is >= 0; else if (m->kind == K_LOCK || m->kind == K_BOSS_LOCK) show = compass && !is;
            if (!show) continue;
            const int one[5] = {m->kind, (int)lrintf(u * 10000), (int)lrintf(v * 10000), is == 1 && (m->kind == K_CHEST || m->kind == K_TOKEN || m->kind == K_HEART), m->floor}; memcpy(out + 5 * n++, one, sizeof one);
        }
    }
    pthread_mutex_unlock(&g_mu); return n;
}

// A developer's look at every map (oot_probe.c, "oot maps"): that each scene's picture is there, that a dungeon's rooms lie where MapParam puts them, that nothing of a room not yet found is drawn
static int on(const uint32_t *px, int w, int h, float u, float v, int far) {   // is something drawn within far points?
    const int cx = (int)(u * (float)w), cy = (int)(v * (float)h);
    for (int y = cy - far; y <= cy + far; y += 2) for (int x = cx - far; x <= cx + far; x += 2) if (x >= 0 && y >= 0 && x < w && y < h && px[(size_t)y * (size_t)w + (size_t)x] >> 24) return 1;
    return 0;
}
void oot_map_check(void) {
    pthread_mutex_lock(&g_mu); areas(); const int n = g_areas; pthread_mutex_unlock(&g_mu);   // the table does not change after this
    size_t pn; byml b; bnode r = {0}; uint8_t *file = dm_fs_zs("content:/Banc/BancBasedResource/MapParam.byml.zs", &pn); if (!byml_open(&b, file, pn, &r)) { free(file); return; }
    for (int i = 0; i < n; i++) {
        const struct area *a = &g_area[i]; int w = 0, h = 0; if (!a->tex[0]) { LOG("oot maps: %s: NO PICTURE (%s, %d floors)", a->scene, a->place, a->floors); continue; }
        if (!a->dungeon) {
            static const char *const FIELD[] = {"_00", NULL}; uint32_t *px = first_of("Field", "", a->tex, FIELD, &w, &h); int hit = 0; char far[200] = "";
            for (int k = 0; px && k < a->exits; k++) { float u = 0.5f + (a->out[k].at[0] - a->x) / a->h, v = 0.5f + (a->out[k].at[2] - a->z) / (a->h * OOT_MAP_SHAPE); if (on(px, w, h, u, v, 40)) hit++; else snprintf(far + strlen(far), sizeof far - strlen(far), " (%.2f %.2f)", (double)u, (double)v); }
            LOG("oot maps: %s: field %s %s, place %s, %d of %d ways out on it%s", a->scene, a->tex, px ? "ok" : "MISSING", a->place, hit, a->exits, far); free(px); continue;
        }
        bnode rooms = get(&b, get(&b, r, a->scene), "Room"); uint8_t none[ROOMS] = {0}, all[ROOMS]; memset(all, 1, sizeof all); int count_ = (int)count(&b, rooms);
        for (int f = 0; f < a->floors; f++) {
            uint32_t *full = dungeon(a, f, "", "", all, ROOMS, 0, &w, &h), *empty = dungeon(a, f, "", "", none, ROOMS, 0, &w, &h); long left = 0; int at = 0, of = 0, alone = 0; char head[56], miss[200] = ""; floor_name(a, f, head, sizeof head);
            for (size_t k = 0; empty && k < (size_t)w * (size_t)h; k++) left += empty[k] >> 24 ? 1 : 0;
            int mw = 0, mh = 0; uint32_t *mask = full ? beside(head, "", "_Alpha", &mw, &mh) : NULL;
            for (int k = 0; mask && k < count_ && k < ROOMS; k++) {
                bnode x = item(&b, rooms, (uint32_t)k, NULL), c = get(&b, x, "CenterTrans"), fl = get(&b, x, "Floor"); int here = 0; for (uint32_t j = 0; j < count(&b, fl); j++) if ((int)num(item(&b, fl, j, NULL)) == a->first + f) here = 1;
                if (!here || count(&b, c) != 3) continue;
                float u = 0.5f + (num(item(&b, c, 0, NULL)) - a->x) / a->h, v = 0.5f + (num(item(&b, c, 2, NULL)) - a->z) / (a->h * OOT_MAP_SHAPE); of++;
                int ok = 0, got = 0; const int cx = (int)(u * (float)mw), cy = (int)(v * (float)mh);
                for (int y = 0; y < mh; y += 3) for (int z = 0; z < mw; z += 3) { uint32_t m = mask[(size_t)y * (size_t)mw + (size_t)z]; if (255 - (int)(m >> 16 & 255) != k) continue; got++; if (abs(z - cx) < 40 && abs(y - cy) < 40) ok = 1; }
                if (ok) at++; else snprintf(miss + strlen(miss), sizeof miss - strlen(miss), " %d%s", k, got ? "" : "(not on this floor's mask)"); if (got) alone++;
            }
            LOG("oot maps: %s floor %d (%s): %s, %d of %d room centres on their room, %d rooms drawn%s%s; with nothing found %ld points left", a->scene, f, head, full ? "ok" : "MISSING", at, of, alone, miss[0] ? ", not:" : "", miss, left);
            free(full); free(empty); free(mask);
        }
    }
    LOG("oot maps: done, %d scenes", n); free(file);
}
