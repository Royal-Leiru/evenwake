// SPDX-License-Identifier: GPL-3.0-or-later
//
// The vertices of a mesh workgroup that no primitive uses, left out of its compute form (DM_VK_MEMU_SKIP, default off), before vka_memu_cs makes the module compute.
// The translator's entry point (SpirvMeshEntry.cs) ends every mesh program the same way: after the program's last barrier it stores every primitive's indices (a
// primitive past the program's count is (0, 0, 0), or a culled point at 0), then copies every one of the most vertices the program may have from workgroup memory to
// the outputs, whatever the program emitted. As compute each of those copies is 4 stores into the arena per output vec4. The draw reads a vertex only through an index,
// so a vertex above the largest index the workgroup stored is read by nothing: here each invocation keeps the largest index it stored, the workgroup takes the largest
// of those (one atomic an invocation, one more barrier), and each vertex's copy runs only at or below it. Every index and every vertex an index names is stored as
// before; what the arena holds at the others is what it held. A workgroup that fills its vertices pays for the atomic, the barrier and a branch a vertex.
//
// Taken only when the whole entry point has that form: no loop, switch or phi; after its last barrier (outside any branch) nothing but arithmetic, loads and stores to
// outputs, all index stores before the first vertex store, each vertex's stores in one run of one block whose values nothing else uses; no output touched before that
// barrier or by another function (a program whose planes go straight into the outputs). Any other module is left as it came. Plain C, no Vulkan: unit-tested on the
// host (dm/host/tests t_android_memu). GPL-3.0-or-later: see vka_memu_abi.h.
#pragma once
#include "vka_memu_sink.h"

typedef struct { int indices, vertices; const char *refused; } vka_memu_skip_stats;   // index stores read, vertex copies made conditional; why nothing was

enum { SP_IDX = 1, SP_PRIM, SP_VERT, SP_RUNS = 256, SP_DEPTH = 8 };
typedef struct { uint32_t *w; size_t n, cap; int bad; } sp_buf;
static void sp_put(sp_buf *o, const uint32_t *x, size_t n) {
    if (o->bad || n > o->cap - o->n) { o->bad = 1; return; }
    memcpy(o->w + o->n, x, n * 4); o->n += n;
}
#define SP_INS(o, op, ...) do { const uint32_t a_[] = {0, __VA_ARGS__}; uint32_t n_ = sizeof a_ / 4; uint32_t h_ = n_ << 16 | (op); sp_put((o), &h_, 1); sp_put((o), a_ + 1, n_ - 1); } while (0)

// → a new module (malloc) of *out_nw words, or NULL: left as it came
static uint32_t *vka_memu_skip(const uint32_t *w, size_t nw, size_t *out_nw, vka_memu_skip_stats *st) {
    vka_memu_skip_stats none; if (!st) st = &none;
    memset(st, 0, sizeof *st); *out_nw = 0;
    sk_mod S; uint8_t *kind = NULL; uint32_t *run_of = NULL; sp_buf o = {0};
    struct { uint32_t v; size_t s, e; } run[SP_RUNS]; int nrun = 0;
    #define NO(why) do { st->refused = (why); goto out; } while (0)
    if (!sk_read(&S, w, nw)) NO("not read");
    kind = calloc(S.bound, 1); run_of = calloc(S.bound, 4);
    if (!kind || !run_of) NO("out of memory");
    // The declarations: the outputs' kinds, the invocation index, the types and constants needed
    uint32_t entry = 0, lid = 0, u32 = 0, v3u = 0, tbool = 0, pwg = 0, ppriv = 0; size_t ep = 0;
    for (size_t i = 5; i < S.first_fn; i += w[i] >> 16) {
        const uint32_t *x = w + i; uint32_t op = x[0] & 0xffff, len = x[0] >> 16;
        if (op == 15) { if (ep || x[1] != 5364 + 1) NO("not one mesh entry point"); ep = i; entry = x[2]; }
        else if (op == 20) tbool = x[1];
        else if (op == 21 && x[2] == 32 && !x[3]) u32 = x[1];
        else if (op == 23 && u32 && x[2] == u32 && x[3] == 3) v3u = x[1];
        else if (op == 32 && u32 && x[3] == u32) { if (x[2] == SK_SCWorkgroup) pwg = x[1]; else if (x[2] == SK_SCPrivate) ppriv = x[1]; }
        else if (op == 59 && x[3] == 3 && !kind[x[2]]) kind[x[2]] = SP_VERT;   // (its decorations came first)
        else if (op == 72 && len >= 4 && (x[3] == 5271 || (len >= 5 && x[3] == 11 && x[4] == 5299))) NO("a block of per-primitive members");   // (would be read as a vertex's)
        else if (op == 73 || op == 74 || op == 75) NO("decoration groups");
        else if (op == 71 && len >= 3 && x[1] < S.bound) {
            if (x[2] == 5271) kind[x[1]] = SP_PRIM;                              // PerPrimitiveEXT
            else if (x[2] == 11 && len >= 4) {
                if (x[3] == 29) lid = x[1];                                      // LocalInvocationIndex
                else if (x[3] == 5294 || x[3] == 5296) kind[x[1]] = SP_IDX;      // PrimitivePointIndicesEXT, PrimitiveTriangleIndicesEXT
                else if (x[3] == 5295) NO("line indices");
                else if (x[3] == 5299) kind[x[1]] = SP_PRIM;                     // CullPrimitiveEXT
            }
        }
    }
    if (!ep || entry >= S.bound || !S.fid[entry]) NO("no mesh entry point");
    if (!lid || !S.vsc[lid] || !u32 || !tbool) NO("no invocation index, uint or bool");
    const sk_fn *f = &S.fn[S.fid[entry] - 1];
    #define OUTVAR(id) ((id) < S.bound && S.vsc[id] == 3 + 1)
    for (int k = 0; k < S.nfn; k++) if (&S.fn[k] != f)
        for (size_t i = S.fn[k].body; i < S.fn[k].e; i += w[i] >> 16) for (uint32_t t = 1; t < w[i] >> 16; t++) if (OUTVAR(w[i + t]) && !sk_lit(w[i] & 0xffff, t)) NO("an output used in another function");
    // The entry point: its last barrier, then the stores
    size_t bar = 0;
    for (size_t i = f->body; i < f->e; i += w[i] >> 16) if ((w[i] & 0xffff) == 224) bar = i;
    if (!bar) NO("no barrier");
    #define CV(t, ok) (w[bar + (t)] < S.bound && S.isc[w[bar + (t)]] && (ok))
    uint32_t sem = w[bar + 3] < S.bound ? S.cval[w[bar + 3]] : 0;   // it orders lane 0's clear of the maximum too
    if (!CV(1, S.cval[w[bar + 1]] == 2) || !CV(2, S.cval[w[bar + 2]] == 2) || !CV(3, (sem & 0x100) && (sem & 0x18))) NO("a last barrier that does not order workgroup memory");
    #undef CV
    uint32_t stack[SP_DEPTH]; int depth = 0; size_t sync = 0, begin = 0; int want_sync = 0, open = 0;   // begin: where the next vertex's instructions may start
    for (size_t i = f->body; i < f->e;) {
        const uint32_t *x = w + i; uint32_t op = x[0] & 0xffff, len = x[0] >> 16; size_t next = i + len; int after = i > bar;
        if (op == 248) {
            if (depth && stack[depth - 1] == x[1]) depth--;
            if (want_sync && !depth) { sync = next; want_sync = 0; }
            begin = next; open = 0;
        } else if (op == 247) {
            if (depth == SP_DEPTH || next >= f->e || (w[next] & 0xffff) != 250 || w[next + 3] != x[1]) NO("a selection that is not a plain if");
            stack[depth++] = x[1]; open = 0;
        } else if (op == 249 || op == 250 || op == 253) {
            if (op == 250 && (i < f->body + 3 || (w[i - 3] & 0xffff) != 247)) NO("a branch without a merge");
            if (op == 253 && depth) NO("a return inside a branch");
            open = 0;
        } else if (op == 224) { if (i == bar && depth) NO("the last barrier inside a branch"); }
        else if (op == 62) {
            uint32_t sc = sk_sc(&S, x[1]), var = sk_var(&S, x[1]);
            if (sc == ~0u) NO("a store through an unknown pointer");
            if (sc != 3) { if (after) NO("a store that is not an output's after the last barrier"); i = next; continue; }
            if (!after) NO("an output stored before the last barrier");
            const uint32_t *c = S.def[x[1]] ? w + S.def[x[1]] : NULL;
            if (!OUTVAR(var) || !c || ((c[0] & 0xffff) != 65 && (c[0] & 0xffff) != 66) || (c[0] >> 16) < 5 || c[3] != var) NO("an output stored other than by one chain");
            if (kind[var] == SP_VERT) {
                uint32_t v = c[4]; size_t dv = v < S.bound ? S.def[v] : 0;
                if (!dv || S.ty[v] != u32) NO("a vertex index that is no uint value of the function");
                if (want_sync || !st->indices) NO("a vertex stored before the last index");
                if (open && run[nrun - 1].v == v) run[nrun - 1].e = next;
                else {
                    if (nrun == SP_RUNS) NO("too many vertex copies");
                    size_t s = begin; if (dv >= s) s = dv + (w[dv] >> 16);
                    if (s > i) NO("a vertex index made after its use");
                    run[nrun].v = v; run[nrun].s = s; run[nrun++].e = next;
                }
                begin = next; open = 1;
            } else {
                if (kind[var] == SP_IDX) {
                    if (nrun) NO("an index stored after a vertex");
                    uint32_t t = S.ty[x[2]];
                    if (!t || (t != u32 && t != v3u)) NO("an index that is no uint or uvec3 value of the function");
                    st->indices++;
                    if (depth) { want_sync = 1; sync = 0; } else { sync = next; want_sync = 0; }
                }
                begin = next; open = 0;
            }
        } else if (op == 61) { if (after && sk_sc(&S, x[3]) == 3) NO("an output read"); }
        else if (op == 57 || op == 5295) { if (after) NO("a call after the last barrier"); }
        else if (!sk_pure(&S, x) && op != 0 && op != 8 && op != 317 && op != 59) NO("an instruction not known here");
        i = next;
    }
    if (!st->indices || !nrun) NO("no index or no vertex stored");
    if (!sync || sync > run[0].s) NO("no place for the barrier");
    // What a vertex's instructions make is used by them alone
    for (int k = 0; k < nrun; k++) for (size_t i = run[k].s; i < run[k].e; i += w[i] >> 16) if ((w[i] & 0xffff) != 62) { if (!sk_res(&S, w + i)) NO("an instruction not known in a vertex copy"); run_of[w[i + 2]] = (uint32_t)k + 1; }
    for (size_t i = f->body, k = 0; i < f->e; i += w[i] >> 16) {
        while (k < (size_t)nrun && i >= run[k].e) k++;
        uint32_t in = k < (size_t)nrun && i >= run[k].s ? (uint32_t)k + 1 : 0, op = w[i] & 0xffff;
        for (uint32_t t = 1; t < w[i] >> 16; t++) { uint32_t id = w[i + t]; if (id < S.bound && run_of[id] && run_of[id] != in && !sk_lit(op, t)) NO("a vertex copy's value used elsewhere"); }
    }
    // The new module
    o.cap = nw + 256 + 64 * (size_t)(st->indices + nrun); o.w = malloc(o.cap * 4); if (!o.w) NO("out of memory");
    uint32_t id = S.bound, vmax = id++, pmax = id++, c0 = id++, cscope = id++, csem = id++, top = id++;
    uint32_t npwg = pwg ? pwg : id++, nppriv = ppriv ? ppriv : id++;
    int k = 0;
    for (size_t i = 0; i < nw;) {
        if (i == 0) { sp_put(&o, w, 5); i = 5; continue; }
        if (i == S.first_fn) {
            if (!pwg) SP_INS(&o, 32, npwg, SK_SCWorkgroup, u32);
            if (!ppriv) SP_INS(&o, 32, nppriv, SK_SCPrivate, u32);
            SP_INS(&o, 43, u32, c0, 0); SP_INS(&o, 43, u32, cscope, 2); SP_INS(&o, 43, u32, csem, 0x108);   // Workgroup; AcquireRelease | WorkgroupMemory
            SP_INS(&o, 59, npwg, vmax, SK_SCWorkgroup); SP_INS(&o, 59, nppriv, pmax, SK_SCPrivate, c0);
        }
        if (i == bar) {   // the workgroup's largest index starts at 0
            uint32_t l = id++, is0 = id++, t = id++, m = id++;
            SP_INS(&o, 61, u32, l, lid); SP_INS(&o, 170, tbool, is0, l, c0); SP_INS(&o, 247, m, 0); SP_INS(&o, 250, is0, t, m);
            SP_INS(&o, 248, t); SP_INS(&o, 62, vmax, c0); SP_INS(&o, 249, m); SP_INS(&o, 248, m);
        }
        if (i == sync) {
            uint32_t p = id++, r = id++;
            SP_INS(&o, 61, u32, p, pmax); SP_INS(&o, 239, u32, r, vmax, cscope, c0, p);   // OpAtomicUMax, relaxed: the barrier orders it
            SP_INS(&o, 224, cscope, cscope, csem); SP_INS(&o, 61, u32, top, vmax);
        }
        if (k < nrun && i == run[k].s) {   // (a run ends where the next may start: its end is written below, first)
            uint32_t c = id++, t = id++, m = id++;
            SP_INS(&o, 178, tbool, c, run[k].v, top); SP_INS(&o, 247, m, 0); SP_INS(&o, 250, c, t, m); SP_INS(&o, 248, t);
            sp_put(&o, w + i, run[k].e - i);
            SP_INS(&o, 249, m); SP_INS(&o, 248, m);
            i = run[k++].e; st->vertices++; continue;
        }
        const uint32_t *x = w + i; uint32_t op = x[0] & 0xffff, len = x[0] >> 16;
        if (i == ep) { uint32_t h = (len + 2) << 16 | op, add[2] = {vmax, pmax}; sp_put(&o, &h, 1); sp_put(&o, x + 1, len - 1); sp_put(&o, add, 2); i += len; continue; }   // SPIR-V 1.4: every global variable
        if (op == 62 && i > bar && i < f->e && kind[sk_var(&S, x[1])] == SP_IDX) {
            uint32_t p = id++, n = S.ty[x[2]] == u32 ? 1 : 3; SP_INS(&o, 61, u32, p, pmax);
            for (uint32_t j = 0; j < n; j++) {
                uint32_t v = x[2], g, s; if (n > 1) { v = id++; SP_INS(&o, 81, u32, v, x[2], j); }
                g = id++; s = id++; SP_INS(&o, 172, tbool, g, v, p); SP_INS(&o, 169, u32, s, g, v, p); p = s;
            }
            SP_INS(&o, 62, pmax, p);
        }
        sp_put(&o, x, len); i += len;
    }
    if (o.bad) NO("out of room");
    o.w[3] = id; *out_nw = o.n;
    kind[0] = 0; free(kind); free(run_of); sk_free(&S);
    return o.w;
out:
    st->indices = st->vertices = 0; free(o.w); free(kind); free(run_of); sk_free(&S);
    return NULL;
    #undef NO
    #undef OUTVAR
}
#undef SP_INS
