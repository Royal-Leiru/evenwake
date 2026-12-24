// Ocarina of Time grass density (android/oot_turf.c): which archive is taken, and a made-up archive of two BYML files: density floats scaled once each (also where a node is
// shared), other turf parameters, other keys and other types left alone, sizes unchanged, and broken archives refused without a write outside them.
#include "../android/oot_turf.c"
#include <assert.h>

static uint8_t A[4096]; static size_t an;
static void w16(size_t o, uint32_t v) { A[o] = (uint8_t)v; A[o + 1] = (uint8_t)(v >> 8); }
static void w32(size_t o, uint32_t v) { w16(o, v); w16(o + 2, v >> 16); }
static void wf(size_t o, float f) { uint32_t v; memcpy(&v, &f, 4); w32(o, v); }
static float gf(size_t o) { float f; memcpy(&f, A + o, 4); return f; }
enum { DATA = 0x100, B = DATA, KEYS = 0x10, LEAF = 0x80, ARR = 0xb0, ROOT = 0xc4, BLEN = 0xe0 };
static void entry(size_t o, uint32_t key, uint32_t type, uint32_t v) { w32(o, key | type << 24); w32(o + 4, v); }
static void make(void) {
    static const char *const key[] = {"Other", "TurfDensity", "TurfDensityFar", "TurfStart"};
    memset(A, 0, sizeof A); memcpy(A, "SARC", 4); w16(4, 0x14); w16(6, 0xfeff); w32(12, DATA); an = DATA + 2 * BLEN; w32(8, (uint32_t)an);
    memcpy(A + 0x14, "SFAT", 4); w16(0x18, 12); w16(0x1a, 2);
    w32(0x24, 0x01000000); w32(0x28, 0); w32(0x2c, BLEN); w32(0x34, 0x01000004); w32(0x38, BLEN); w32(0x3c, 2 * BLEN);
    memcpy(A + 0x40, "SFNT", 4); strcpy((char *)A + 0x48, "Scene/A.byml"); strcpy((char *)A + 0x58, "x.txt");
    memcpy(A + B, "YB", 2); w16(B + 2, 7); w32(B + 4, KEYS); w32(B + 12, ROOT);
    w32(B + KEYS, T_KEYS | 4u << 8); uint32_t s = 4 + 4 * 5;
    for (int i = 0; i < 4; i++) { w32(B + KEYS + 4 + 4 * (size_t)i, s); strcpy((char *)A + B + KEYS + s, key[i]); s += (uint32_t)strlen(key[i]) + 1; }
    w32(B + KEYS + 4 + 16, s); assert(KEYS + s <= LEAF);
    w32(B + LEAF, T_DICT | 4u << 8);   // the scene's parameters
    entry(B + LEAF + 4, 0, T_FLOAT, 0); wf(B + LEAF + 8, 3); entry(B + LEAF + 12, 1, T_FLOAT, 0); wf(B + LEAF + 16, 8);
    entry(B + LEAF + 20, 2, 0xd1, 7); entry(B + LEAF + 28, 3, T_FLOAT, 0); wf(B + LEAF + 32, 40);
    w32(B + ARR, T_ARRAY | 2u << 8); A[B + ARR + 4] = A[B + ARR + 5] = T_DICT; w32(B + ARR + 8, LEAF); w32(B + ARR + 12, LEAF);   // the same node twice
    w32(B + ROOT, T_DICT | 1u << 8); entry(B + ROOT + 4, 0, T_ARRAY, ARR);
}
int main(void) {
    unsetenv("DM_OOT_TURF_DENSITY"); unsetenv("DM_OOT_TURF_LOG");
    assert(!oot_turf_wants("content:/Pack/Foliage.pack.zs"));
    static const struct { const char *v; int p; } V[] = {{"", 100}, {"0", 100}, {"9", 100}, {"10", 10}, {"50", 50}, {"100", 100}, {"101", 100}, {"5x", 100}};
    for (size_t i = 0; i < sizeof V / sizeof *V; i++) { setenv("DM_OOT_TURF_DENSITY", V[i].v, 1); assert(oot_turf_percent() == V[i].p); assert(oot_turf_wants("content:/Pack/Foliage.pack.zs") == (V[i].p < 100)); }
    setenv("DM_OOT_TURF_DENSITY", "50", 1);
    assert(!oot_turf_wants("content:/Pack/Other.pack.zs") && !oot_turf_wants("Foliage.pack.zs"));
    static uint8_t O[4096]; make(); memcpy(O, A, sizeof O);
    assert(oot_turf_patch("p", A, an) == 1);
    assert(gf(B + LEAF + 16) == 4 && gf(B + LEAF + 8) == 3 && gf(B + LEAF + 32) == 40 && rd32(A + B + LEAF + 24) == 7);
    memcpy(O + B + LEAF + 16, A + B + LEAF + 16, 4); assert(!memcmp(O, A, sizeof O));   // that float and nothing else
    for (size_t cut = 0; cut < an; cut++) {   // cut short anywhere: exact buffers, so a sanitizer sees a read or write past the end
        make(); uint8_t *q = malloc(cut ? cut : 1); memcpy(q, A, cut); oot_turf_patch("cut", q, cut); free(q);
    }
    for (size_t o = 0; o < an; o++) for (int k = 0; k < 2; k++) { make(); uint8_t *q = malloc(an); memcpy(q, A, an); q[o] = k ? 0xff : (uint8_t)(q[o] + 1); oot_turf_patch("bad", q, an); free(q); }
    puts("ok t_oot_turf"); return 0;
}
