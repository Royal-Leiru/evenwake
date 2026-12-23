// vka_spv_fadd_reduce: a float add to one memory word, added up over the subgroup first (plain C, no Vulkan: unit-tested by dm/tools/tests/test_vka_fadd_reduce.py).
//
// Maxwell has a float atomic add; SPIR-V 1.3 has none, so the translator (InstEmitMemory.cs EmitAtomicAddF32) emits a loop: read the word, add, compare-and-swap, again
// until the swap found the value read. Shaders that sum over a workgroup (agl's exposure and visibility meters, effect counters) have all its 64 to 512 invocations add
// to ONE word in the same instant: each round one of them wins and the rest go again. This pass keeps the loop and lets fewer enter it. Before it:
//     same = the address is the same in every running lane (AllEqual on each value the address is made from)
//     v'   = same ? subgroup sum of v : v
//     when same, only the elected lane enters the loop, and the loop adds v'
// The word ends as before: the order of the additions was never defined, and a sum by lanes first is one of the orders (float rounding included). Where the lanes add
// to different words the loop runs as it did. Taken: a loop of the translator's shape and nothing else in it, in a compute module, whose old value nothing reads after the
// loop; the word through an access chain into a storage buffer, or through the raw global memory helpers (int L(lo, hi) and int C(lo, hi, compare, new)). Any other is left.
#include "vka_spvpatch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { OpEntryPoint = 15, OpCapability = 17, OpTypeBool = 20, OpTypeInt = 21, OpTypeFloat = 22, OpTypePointer = 32, OpConstantTrue = 41, OpConstant = 43, OpConstantNull = 46,
       OpSpecConstantTrue = 48, OpSpecConstantOp = 52, OpFunction = 54, OpFunctionParameter = 55, OpFunctionEnd = 56, OpFunctionCall = 57, OpVariable = 59, OpLoad = 61, OpStore = 62,
       OpAccessChain = 65, OpInBoundsAccessChain = 66, OpDecorate = 71, OpVectorShuffle = 79, OpCompositeConstruct = 80, OpCompositeExtract = 81, OpCompositeInsert = 82,
       OpBitcast = 124, OpIAdd = 128, OpFAdd = 129, OpISub = 130, OpIMul = 132, OpLogicalOr = 166, OpLogicalAnd = 167, OpLogicalNot = 168, OpSelect = 169, OpINotEqual = 171,
       OpULessThan = 176, OpShiftRightLogical = 194, OpShiftRightArithmetic = 195, OpShiftLeftLogical = 196, OpBitwiseOr = 197, OpBitwiseAnd = 199,
       OpAtomicLoad = 227, OpAtomicCompareExchange = 230, OpAtomicOr = 241, OpAtomicFlagClear = 319, OpPhi = 245, OpLoopMerge = 246, OpSelectionMerge = 247, OpLabel = 248, OpBranch = 249,
       OpBranchConditional = 250, OpSwitch = 251, OpGroupNonUniformElect = 333, OpGroupNonUniformAllEqual = 336, OpGroupNonUniformFAdd = 350 };
enum { GLCompute = 5, SCUniform = 2, SCPrivate = 6, SCFunction = 7, SCPushConstant = 9, DecBlock = 2, CapGroup = 61, CapVote = 62, CapArith = 63, MAXLEAF = 6, MAXSITE = 64, DEPTH = 24 };

typedef struct { const uint32_t *w; size_t nw; uint32_t bound; uint32_t *def; uint8_t *block; } fa_mod;   // def[id]: word offset of the defining instruction (0 none); block: a Block struct
typedef struct { uint32_t *w; size_t n, cap; int oom; } fa_vec;
typedef struct {
    size_t p, h, m, m_in, fadd;              // word offsets: the OpBranch that enters the loop, the loop's label, the merge block's label, its first instruction, the add
    uint32_t pid, hid, mid, v; int vslot;    // the entering block, the header, the merge block; the value added and its operand's word in the OpFAdd
    uint32_t leaf[MAXLEAF]; int nleaf;       // what the address is made from, besides constants
    uint32_t x, y, vv;                       // new ids: the block after both ways, the block that enters the loop, the value the loop adds
} fa_site;

static const uint32_t *fa_ins(const fa_mod *m, uint32_t id) { return id && id < m->bound && m->def[id] ? m->w + m->def[id] : NULL; }
static uint32_t fa_strip(const fa_mod *m, uint32_t id) {   // through OpBitcast
    for (int n = 0; n < 16; n++) { const uint32_t *x = fa_ins(m, id); if (!x || (x[0] & 0xffff) != OpBitcast) break; id = x[3]; }
    return id;
}
static int fa_in(const fa_mod *m, uint32_t id, const fa_site *s) { return id < m->bound && m->def[id] >= s->h && m->def[id] < s->m; }
static int fa_pure(uint32_t op) {   // operations on ids alone: words 3.. are all ids
    return op == OpBitcast || op == OpIAdd || op == OpISub || op == OpIMul || op == OpSelect || op == OpULessThan || op == OpINotEqual || (op >= OpLogicalOr && op <= OpLogicalNot) ||
           (op >= OpShiftRightLogical && op <= OpBitwiseAnd) || op == OpCompositeConstruct;
}
// A load whose word cannot change while the shader runs: from a uniform block or the push constants
static int fa_steady(const fa_mod *m, const uint32_t *load) {
    const uint32_t *c = fa_ins(m, load[3]);
    if (!c || ((c[0] & 0xffff) != OpAccessChain && (c[0] & 0xffff) != OpInBoundsAccessChain)) return 0;
    const uint32_t *v = fa_ins(m, c[3]); if (!v || (v[0] & 0xffff) != OpVariable) return 0;
    if (v[3] == SCPushConstant) return 1;
    const uint32_t *p = fa_ins(m, v[1]); return v[3] == SCUniform && p && (p[0] & 0xffff) == OpTypePointer && p[3] < m->bound && m->block[p[3]];
}
// The values from outside the loop that id is made from, added to s->leaf; 0 when something in the loop is not a plain function of them
static int fa_leaves(const fa_mod *m, uint32_t id, fa_site *s, int depth) {
    const uint32_t *x = fa_ins(m, id); if (!x || depth > DEPTH) return 0;
    uint32_t op = x[0] & 0xffff, len = x[0] >> 16;
    if ((op >= OpConstantTrue && op <= OpSpecConstantOp) || (op == OpVariable && x[3] != SCFunction)) return 1;
    if (!fa_in(m, id, s) && op != OpAccessChain && op != OpInBoundsAccessChain) {   // (a pointer is not a value AllEqual can take: what its chain reads is)
        const uint32_t *t = fa_ins(m, x[1]); uint32_t k = t ? t[0] & 0xffff : 0; if (k != OpTypeInt && k != OpTypeFloat && k != OpTypeBool) return 0;
        for (int i = 0; i < s->nleaf; i++) if (s->leaf[i] == id) return 1;
        if (s->nleaf == MAXLEAF) return 0;
        s->leaf[s->nleaf++] = id; return 1;
    }
    if (op == OpLoad) return len == 4 && fa_steady(m, x) && fa_leaves(m, x[3], s, depth + 1);
    if (!fa_pure(op) && op != OpAccessChain && op != OpInBoundsAccessChain) return 0;
    for (uint32_t i = 3; i < len; i++) if (!fa_leaves(m, x[i], s, depth + 1)) return 0;
    return 1;
}
static int fa_same(const fa_mod *m, uint32_t a, uint32_t b, int depth) {   // the same value: one id, or the same plain function of the same values
    if (a == b) return 1;
    const uint32_t *x = fa_ins(m, a), *y = fa_ins(m, b);
    if (!x || !y || depth > DEPTH || x[0] != y[0] || x[1] != y[1]) return 0;
    uint32_t op = x[0] & 0xffff, len = x[0] >> 16;
    if (op == OpLoad) { if (len != 4 || !fa_steady(m, x)) return 0; }
    else if (!fa_pure(op) && op != OpAccessChain && op != OpInBoundsAccessChain) return 0;
    for (uint32_t i = 3; i < len; i++) if (!fa_same(m, x[i], y[i], depth + 1)) return 0;
    return 1;
}
// Function f: cas 1, `int f(lo, hi, compare, new)` with one compare-and-swap of the last two and no other write but the pool table's written bit; cas 0, `int f(lo, hi)` that changes no shared memory
static int fa_helper(const fa_mod *m, uint32_t f, int cas) {
    const uint32_t *x = fa_ins(m, f); if (!x || (x[0] & 0xffff) != OpFunction) return 0;
    uint32_t par[4] = {0}; int np = 0, n = 0;
    for (size_t i = m->def[f] + (x[0] >> 16); i < m->nw && (m->w[i] & 0xffff) != OpFunctionEnd; i += m->w[i] >> 16) {
        const uint32_t *q = m->w + i; uint32_t op = q[0] & 0xffff;
        if (op == OpFunctionParameter) { if (np == 4) return 0; par[np++] = q[2]; }
        else if (op == OpStore) { const uint32_t *t = fa_ins(m, q[1]); if (t && ((t[0] & 0xffff) == OpAccessChain || (t[0] & 0xffff) == OpInBoundsAccessChain)) t = fa_ins(m, t[3]);
                                  if (!t || (t[0] & 0xffff) != OpVariable || (t[3] != SCPrivate && t[3] != SCFunction)) return 0; }
        else if (op == OpAtomicCompareExchange) { if (!cas || (q[0] >> 16) != 9 || np != 4 || fa_strip(m, q[7]) != par[3] || fa_strip(m, q[8]) != par[2]) return 0; n++; }
        else if (op == OpAtomicOr && cas) continue;   // (the page's written bit, from the address alone: one lane setting it is enough)
        else if ((op > OpAtomicLoad && op <= 242) || op == OpAtomicFlagClear || op == OpFunctionCall) return 0;
    }
    return np == (cas ? 4 : 2) && n == cas;
}

// The loop at s->h (its label) up to the merge block: 1 when it is a float add's retry loop this pass can take, with v, vslot, fadd and the leaves filled in
static int fa_loop(const fa_mod *m, fa_site *s) {
    const uint32_t *w = m->w; const uint32_t *cas = NULL, *br = NULL; int calls = 0, labels = 0;
    for (size_t i = s->h; i < s->m; i += w[i] >> 16) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (op == OpLabel) { if (++labels > 4) return 0; }
        else if (op == OpBranchConditional) { if (br || len < 4) return 0; br = w + i; }
        else if (op == OpBranch) { const uint32_t *t = fa_ins(m, w[i + 1]); if (!t || !fa_in(m, w[i + 1], s) || m->def[w[i + 1]] <= i) return 0; }   // (only forward, inside)
        else if (op == OpAtomicCompareExchange) { if (cas || len != 9) return 0; cas = w + i; }
        else if (op == OpFunctionCall) calls++;
        else if (op == OpLoopMerge) { if (w[i + 1] != s->mid) return 0; }
        else if (op == OpFAdd) { if (s->fadd) return 0; s->fadd = i; }
        else if (op != OpLoad && op != OpAccessChain && op != OpInBoundsAccessChain && !fa_pure(op)) return 0;
    }
    if (!br || br[2] != s->hid || br[3] != s->mid || !s->fadd) return 0;
    const uint32_t *c = fa_ins(m, br[1]); if (!c || (c[0] & 0xffff) != OpINotEqual) return 0;
    uint32_t a = fa_strip(m, c[3]), b = fa_strip(m, c[4]), found, old, cmp, val;
    const uint32_t *ld;
    if (cas && !calls) {
        found = cas[2]; val = cas[7]; cmp = cas[8]; old = a == found ? b : a; ld = fa_ins(m, old);
        if ((a != found && b != found) || !ld || (ld[0] & 0xffff) != OpLoad || !fa_in(m, old, s) || !fa_same(m, ld[3], cas[3], 0) || !fa_leaves(m, cas[3], s, 0)) return 0;
        for (size_t i = s->h; i < s->m; i += w[i] >> 16) if ((w[i] & 0xffff) == OpLoad && w[i + 2] != old && !fa_steady(m, w + i)) return 0;
    } else if (!cas && calls == 2) {
        const uint32_t *x = fa_ins(m, a), *y = fa_ins(m, b);
        if (!x || !y || (x[0] & 0xffff) != OpFunctionCall || (y[0] & 0xffff) != OpFunctionCall) return 0;
        if ((x[0] >> 16) == 6) { const uint32_t *t = x; x = y; y = t; }
        if ((x[0] >> 16) != 8 || (y[0] >> 16) != 6 || !fa_in(m, x[2], s) || !fa_in(m, y[2], s) || !fa_helper(m, x[3], 1) || !fa_helper(m, y[3], 0)) return 0;
        for (int k = 4; k < 6; k++) if (!fa_same(m, x[k], y[k], 0) || !fa_leaves(m, x[k], s, 0)) return 0;
        for (size_t i = s->h; i < s->m; i += w[i] >> 16) if ((w[i] & 0xffff) == OpLoad && !fa_steady(m, w + i)) return 0;
        found = x[2]; cmp = x[6]; val = x[7]; old = y[2];
    } else return 0;
    (void)found;
    if (fa_strip(m, cmp) != old || fa_strip(m, val) != w[s->fadd + 2]) return 0;
    const uint32_t *t = fa_ins(m, w[s->fadd + 1]); if (!t || (t[0] & 0xffff) != OpTypeFloat || t[2] != 32) return 0;
    if (fa_strip(m, w[s->fadd + 3]) == old) s->vslot = 4; else if (fa_strip(m, w[s->fadd + 4]) == old) s->vslot = 3; else return 0;
    s->v = w[s->fadd + s->vslot];
    fa_site probe = *s; probe.nleaf = 0;   // (the value must be a plain function of values from outside too: it is made again before the loop)
    return fa_strip(m, s->v) != old && fa_leaves(m, s->v, &probe, 0);
}
// The ids an instruction reads, not its literal numbers: word k of x (k >= 1) is an id use
static int fa_use(const uint32_t *x, uint32_t k) {
    uint32_t op = x[0] & 0xffff;
    switch (op) {
    case OpLabel: case OpFunctionParameter: return 0;
    case OpBranch: case OpBranchConditional: case OpSwitch: return k == 1;
    case OpLoopMerge: case OpSelectionMerge: return 0;   // (labels, handled as targets)
    case OpLoad: return k == 3;
    case OpStore: return k <= 2;
    case OpCompositeExtract: return k == 3;
    case OpCompositeInsert: case OpVectorShuffle: return k == 3 || k == 4;
    case 12: return k == 3 || k > 4;   // OpExtInst
    default: return 1;
    }
}

static void fa_put(fa_vec *v, const uint32_t *x, size_t n) {
    if (v->oom) return;
    if (v->n + n > v->cap) { size_t c = v->cap ? v->cap : 4096; while (c < v->n + n) c *= 2; uint32_t *p = realloc(v->w, c * 4); if (!p) { v->oom = 1; return; } v->w = p; v->cap = c; }
    memcpy(v->w + v->n, x, n * 4); v->n += n;
}
#define FA(v, op, ...) do { uint32_t a_[] = {0, __VA_ARGS__}; a_[0] = (uint32_t)(sizeof a_ / 4) << 16 | (op); fa_put((v), a_, sizeof a_ / 4); } while (0)
static uint32_t fa_clone(const fa_mod *m, uint32_t id, const fa_site *s, fa_vec *o, uint32_t *next, int depth) {   // id made again before the loop (fa_leaves said it can be)
    if (!fa_in(m, id, s) || depth > DEPTH) return id;
    const uint32_t *x = fa_ins(m, id); uint32_t len = x[0] >> 16, t[16];
    if (len > 16) { o->oom = 1; return id; }
    memcpy(t, x, len * 4);
    for (uint32_t i = 3; i < len; i++) t[i] = fa_clone(m, x[i], s, o, next, depth + 1);
    t[2] = (*next)++; fa_put(o, t, len); return t[2];
}

uint32_t *vka_spv_fadd_reduce(const uint32_t *w, size_t nw, size_t *out_nw, int *sites, int *left, char *err, size_t errn) {
    *sites = *left = 0; if (errn) err[0] = 0;
    if (nw < 5 || w[0] != 0x07230203) { snprintf(err, errn, "not a SPIR-V module"); return NULL; }
    if (w[1] < 0x00010300 || !w[3]) return NULL;
    // most modules have no compare-and-swap at all: seen in one walk, before anything is allocated
    int have = 0, compute = 0, other = 0;
    for (size_t i = 5; i < nw;) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (!len || i + len > nw) { snprintf(err, errn, "a malformed instruction at word %zu", i); return NULL; }
        if (op == OpAtomicCompareExchange) have = 1;
        else if (op == OpEntryPoint && len >= 4) { if (w[i + 1] == GLCompute) compute = 1; else other = 1; }
        i += len;
    }
    if (!have || !compute || other) return NULL;
    fa_mod m = {w, nw, w[3], calloc(w[3], sizeof(uint32_t)), calloc(w[3], 1)};
    fa_site *s = calloc(MAXSITE, sizeof *s); uint32_t *o = NULL; fa_vec v = {0};
    if (!m.def || !m.block || !s) { snprintf(err, errn, "out of memory"); goto done; }
    uint32_t u32 = 0, boolean = 0, three = 0, caps = 0; size_t cap_end = 0, fn_at = 0; int n = 0;
    for (size_t i = 5; i < nw; i += w[i] >> 16) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16, res = 0;
        if (op == OpLabel || (op >= OpTypeBool && op <= OpTypePointer)) res = len >= 2 ? w[i + 1] : 0;
        else if (op == OpFunction || op == OpFunctionParameter || op == OpFunctionCall || op == OpVariable || op == OpLoad || op == OpAccessChain || op == OpInBoundsAccessChain || op == OpPhi ||
                 (op >= OpConstantTrue && op <= OpSpecConstantOp) || (op >= OpVectorShuffle && op <= OpCompositeInsert) || (op >= 86 && op <= 98) || (op >= 100 && op <= 215) ||
                 op == 12 || op == 1 || op == 83 || op == 84 || op == 68 || op == OpAtomicLoad || (op >= 229 && op <= 242) || (op >= OpGroupNonUniformElect && op <= 366)) res = len >= 3 ? w[i + 2] : 0;
        if (res && res < m.bound) m.def[res] = (uint32_t)i;
        if (op == OpCapability && len == 2 && !fn_at) { cap_end = i + len; if (w[i + 1] >= CapGroup && w[i + 1] <= CapArith) caps |= 1u << (w[i + 1] - CapGroup); }
        else if (op == OpDecorate && len == 3 && w[i + 2] == DecBlock && w[i + 1] < m.bound) m.block[w[i + 1]] = 1;
        else if (op == OpTypeInt && len == 4 && w[i + 2] == 32 && !w[i + 3] && !u32) u32 = w[i + 1];
        else if (op == OpTypeBool && len == 2 && !boolean) boolean = w[i + 1];
        else if (op == OpConstant && len == 4 && u32 && w[i + 1] == u32 && w[i + 3] == 3 && !three) three = w[i + 2];
        else if (op == OpFunction && !fn_at) fn_at = i;
    }
    if (!fn_at || !cap_end || !boolean) goto done;
    uint32_t next = m.bound;
    // the loops: every OpLoopMerge whose header, body and merge block stand in that order with nothing between
    size_t lab = 0;
    for (size_t i = fn_at; i < nw; i += w[i] >> 16) {
        if ((w[i] & 0xffff) == OpLabel) lab = i;
        if ((w[i] & 0xffff) != OpLoopMerge || (w[i] >> 16) < 4 || !lab) continue;
        int cs = 0; const uint32_t *ml = fa_ins(&m, w[i + 1]); if (!ml || m.def[w[i + 1]] <= i) continue;
        size_t end = m.def[w[i + 1]]; for (size_t j = i; j < end; j += w[j] >> 16) { uint32_t op = w[j] & 0xffff; if (op == OpAtomicCompareExchange || op == OpFAdd) cs++; else if (op == OpLoopMerge && j != i) { cs = 0; break; } }
        if (!cs) continue;
        fa_site t = {.h = lab, .m = end, .hid = w[lab + 1], .mid = w[i + 1]};
        if (!fa_loop(&m, &t)) { if (cs > 1) (*left)++; continue; }
        // the way in: one OpBranch from outside, not itself under a merge instruction; the merge block without a phi or a merge of its own loop
        int ok = 1, ways = 0; size_t blk = 0, prev = 0, fend = lab, fbeg = fn_at;
        for (size_t j = fn_at; j < lab; j += w[j] >> 16) if ((w[j] & 0xffff) == OpFunction) fbeg = j;
        while (fend < nw && (w[fend] & 0xffff) != OpFunctionEnd) fend += w[fend] >> 16;
        for (size_t j = fbeg; j < fend && ok; prev = j, j += w[j] >> 16) {
            const uint32_t *x = w + j; uint32_t op = x[0] & 0xffff, len = x[0] >> 16; int inside = j >= t.h && j < t.m;
            if (op == OpLabel) blk = j;
            if (op == OpPhi && (blk == t.h || blk == t.m)) ok = 0;
            if (op == OpLoopMerge && (blk == t.m || (!inside && x[2] == t.mid))) ok = 0;
            if (inside) continue;
            if (op == OpBranch && x[1] == t.hid) { ways++; t.p = j; t.pid = w[blk + 1]; if ((w[prev] & 0xffff) == OpLoopMerge) ok = 0; }
            else if (op == OpBranchConditional || op == OpSwitch) { for (uint32_t k = 2; k < len; k++) if (x[k] == t.hid || x[k] == t.mid) ok = 0; }   // (a switch's literal that looks like the id: left alone too)
            else if (op == OpBranch && x[1] == t.mid) ok = 0;
            for (uint32_t k = 1; k < len && ok; k++) if (fa_use(x, k) && x[k] != t.hid && x[k] != t.mid && fa_in(&m, x[k], &t) && !(op == OpPhi && k > 3 && (k & 1) == 0)) ok = 0;   // the old value read later
        }
        if (!ok || ways != 1 || t.p > t.h || n == MAXSITE) { (*left)++; continue; }
        t.m_in = t.m + 2; t.x = next++; t.y = next++; t.vv = next++; s[n++] = t;
    }
    if (!n) goto done;
    int add_u32 = !u32, add_three = !three;
    if (add_u32) u32 = next++;
    if (add_three) three = next++;
    fa_put(&v, w, cap_end);
    for (uint32_t c = 0; c < 3; c++) if (!(caps >> c & 1)) FA(&v, OpCapability, CapGroup + c);
    fa_put(&v, w + cap_end, fn_at - cap_end);
    if (add_u32) FA(&v, OpTypeInt, u32, 32, 0);
    if (add_three) FA(&v, OpConstant, u32, three, 3);
    for (size_t i = fn_at; i < nw; i += w[i] >> 16) {
        const uint32_t *x = w + i; uint32_t op = x[0] & 0xffff, len = x[0] >> 16; int k, done = 0;
        for (k = 0; k < n && !done; k++) {
            const fa_site *t = &s[k];
            if (i == t->p) {
                uint32_t F = w[t->fadd + 1], val = fa_clone(&m, t->v, t, &v, &next, 0), same = 0, el = next++, no = next++, sum = next++, skip = no;
                for (int l = 0; l < t->nleaf; l++) { uint32_t e = next++; FA(&v, OpGroupNonUniformAllEqual, boolean, e, three, t->leaf[l]);
                                                     if (same) { uint32_t b = next++; FA(&v, OpLogicalAnd, boolean, b, same, e); same = b; } else same = e; }
                FA(&v, OpGroupNonUniformElect, boolean, el, three);
                FA(&v, OpLogicalNot, boolean, no, el);
                if (same) { FA(&v, OpGroupNonUniformFAdd, F, sum, three, 0, val); FA(&v, OpSelect, F, t->vv, same, sum, val); skip = next++; FA(&v, OpLogicalAnd, boolean, skip, same, no); }
                else FA(&v, OpGroupNonUniformFAdd, F, t->vv, three, 0, val);
                FA(&v, OpSelectionMerge, t->x, 0);
                FA(&v, OpBranchConditional, skip, t->x, t->y);
                FA(&v, OpLabel, t->y);
                FA(&v, OpBranch, t->hid); done = 1;
            } else if (i == t->fadd) { uint32_t f[5]; memcpy(f, x, 20); f[t->vslot] = t->vv; fa_put(&v, f, 5); done = 1; }
            else if (i == t->m) { fa_put(&v, x, len); FA(&v, OpBranch, t->x); FA(&v, OpLabel, t->x); done = 1; }
        }
        if (done) continue;
        size_t at = v.n; fa_put(&v, x, len);
        if (op == OpPhi && !v.oom) for (uint32_t q = 4; q < len; q += 2) for (k = 0; k < n; k++) if (x[q] == s[k].mid) v.w[at + q] = s[k].x;   // the rest of a merge block is now block x
    }
    if (v.oom) { snprintf(err, errn, "out of memory"); goto done; }
    v.w[3] = next; o = v.w; *out_nw = v.n; v.w = NULL; *sites = n;
done:
    free(v.w); free(m.def); free(m.block); free(s);
    return o;
}
