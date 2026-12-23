// What a render condition on two counter records does at record time (dm/gfx/vk_android/vka_rcgpu.h; vka_exec.c "Render conditions on the GPU"): known records decide on the
// CPU; an occlusion report still in flight goes to the GPU only when the comparison is a zero / nonzero test of one query's result, else it stays unknown (drawn).
// Ocarina of Time's culling: "draw if not equal" between last frame's samples-passed report (in flight) and a record no report writes (0)
#include <stdio.h>
#include "../../gfx/vk_android/vka_rcgpu.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static rcg_side known(uint64_t v) { rcg_side s = {1, v, 0, 0, 0, 0, 0}; return s; }
static rcg_side pend(int fresh, uint32_t nq, uint32_t lost, int ok) { rcg_side s = {0, 0, 1, fresh, ok, nq, lost}; return s; }
static rcg_side constant(void) { rcg_side s = {0, 0, 0, 0, 0, 0, 0}; return s; }

int main(void) {
    int why, which, inv;
    CHECK(rcg_use_count(1, 1, 0), "single draw can consume the copied count");
    CHECK(!rcg_use_count(1, 1, 1), "inverted condition needs the global predicate");
    CHECK(!rcg_use_count(1, 0, 0), "keep the original count on a multi-draw");
    CHECK(!rcg_use_count(0, 1, 0), "unavailable or disabled indirect count");
    // Both known: the CPU, both modes (mode 1 = draw if not equal)
    CHECK(rcg_decide(1, known(0), known(0), 2, &why, &which, &inv) == RCG_CPU_SKIP, "equal counts under draw-if-not-equal were not skipped");
    CHECK(rcg_decide(0, known(0), known(0), 2, &why, &which, &inv) == RCG_CPU_DRAW, "equal counts under draw-if-equal were not drawn");
    CHECK(rcg_decide(1, known(5), known(0), 0, &why, &which, &inv) == RCG_CPU_DRAW, "known counts were not decided with the switch off");
    // The game's pattern: one query, nothing counted 1, against 0
    CHECK(rcg_decide(1, pend(1, 1, 0, 1), known(0), 2, &why, &which, &inv) == RCG_GPU && which == 0 && !inv, "draw-if-not-equal against 0 was not a plain predicate on the query");
    CHECK(rcg_decide(0, pend(1, 1, 0, 1), known(0), 2, &why, &which, &inv) == RCG_GPU && inv, "draw-if-equal against 0 was not an inverted predicate (drawn only if the query read 0)");
    CHECK(rcg_decide(1, known(0), pend(1, 1, 0, 1), 2, &why, &which, &inv) == RCG_GPU && which == 1, "the in-flight record second was not the predicate's");
    // Draws counted 1 without a query: equal to them is still a zero test; below them the counts differ whatever the GPU finds
    CHECK(rcg_decide(1, pend(1, 1, 2, 1), known(2), 2, &why, &which, &inv) == RCG_GPU && !inv, "a comparison with the draws counted 1 was not a predicate on the query");
    CHECK(rcg_decide(1, pend(1, 1, 3, 1), known(2), 2, &why, &which, &inv) == RCG_CPU_DRAW, "a known count below the draws counted 1 did not draw under draw-if-not-equal");
    CHECK(rcg_decide(0, pend(0, 4, 3, 0), known(2), 1, &why, &which, &inv) == RCG_CPU_SKIP, "a known count below the draws counted 1 was not skipped under draw-if-equal");
    // No query in the segment: the count is exactly the draws counted 1
    CHECK(rcg_decide(1, pend(1, 0, 0, 0), known(0), 1, &why, &which, &inv) == RCG_CPU_SKIP, "an empty segment against 0 was not skipped under draw-if-not-equal");
    // Fallbacks: today's rule (unknown, drawn) with the reason
    CHECK(rcg_decide(1, pend(1, 1, 0, 1), known(0), 0, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_OFF, "DM_VK_RC_GPU=0 did not keep the old rule");
    CHECK(rcg_decide(1, pend(1, 1, 0, 1), known(0), 1, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_NOFEAT, "no GPU path went to the GPU");
    CHECK(rcg_decide(1, pend(1, 1, 0, 1), pend(1, 1, 0, 1), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_BOTH, "two in-flight records went to the GPU");
    CHECK(rcg_decide(1, constant(), known(0), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_CONST, "a constant record was decided");
    CHECK(rcg_decide(1, pend(0, 1, 0, 1), known(0), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_CHAIN, "a count going on from an earlier report went to the GPU");
    CHECK(rcg_decide(1, pend(1, 1, 0, 1), known(7), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_COUNT, "a comparison with a nonzero count went to the GPU");
    CHECK(rcg_decide(1, pend(1, 2, 0, 1), known(0), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_SPLIT, "a segment of two queries went to the GPU");
    CHECK(rcg_decide(1, pend(1, 1, 0, 0), known(0), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_ORDER, "a result not copied ahead went to the GPU");
    CHECK(rcg_decide(1, pend(1, 1, RCG_SAT, 1), known(RCG_SAT), 2, &why, &which, &inv) == RCG_UNKNOWN && why == RCGF_COUNT, "a saturated count of draws counted 1 was compared exactly");
    // The predicate buffer's slot still holds the query while the query a ring later has not begun
    CHECK(rcg_slot_ok(10, 0, 20, 100, 16384), "a copied slot was not usable");
    CHECK(!rcg_slot_ok(20, 0, 20, 100, 16384), "a slot whose copy is not recorded was usable");
    CHECK(!rcg_slot_ok(5, 6, 20, 100, 16384), "a slot from before the copies began was usable");
    CHECK(!rcg_slot_ok(10, 0, 20, 10 + 16384 + 1, 16384), "a slot the ring reused was usable");
    // Which results are copied: a fresh report of one query at an address a condition tested lately
    CHECK(!rcg_want(0, 500, 1, 1), "a report no condition ever tested was wanted");
    CHECK(rcg_want(400, 500, 1, 1) && rcg_want(500, 500, 1, 1), "a report tested lately was not wanted");
    CHECK(!rcg_want(400, 400 + RCG_KEEP + 1, 1, 1), "a report not tested for long was wanted");
    CHECK(rcg_want(UINT32_MAX - 5, 10, 1, 1), "the submission count's wrap lost a tested report");
    CHECK(!rcg_want(400, 500, 0, 1) && !rcg_want(400, 500, 1, 2) && !rcg_want(400, 500, 1, 0), "a report no predicate can use was wanted");
    // The copies: every wanted query once, in order, inside the ring, no unwanted one
    enum { N = 64 };
    for (uint32_t seed = 1; seed < 400; seed++) {
        uint8_t want[N]; uint32_t x = seed * 2654435761u; for (int i = 0; i < N; i++) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; want[i] = x % 100 < seed % 101; }
        uint64_t from = seed * 7, end = from + seed % (N + 1), s = from, at = from; uint32_t k;
        while ((k = rcg_next_run(want, &s, end, N))) {
            CHECK(s >= at && s + k <= end && s % N + k <= N, "seed %u: a copy of %u at %llu is outside or crosses the ring's end", seed, k, (unsigned long long)s);
            for (; at < s; at++) CHECK(!want[at % N], "seed %u: wanted query %llu was passed over", seed, (unsigned long long)at);
            for (; at < s + k; at++) CHECK(want[at % N], "seed %u: unwanted query %llu was copied", seed, (unsigned long long)at);
            s += k;
        }
        for (; at < end; at++) CHECK(!want[at % N], "seed %u: wanted query %llu was not copied", seed, (unsigned long long)at);
    }
    uint8_t all[N]; for (int i = 0; i < N; i++) all[i] = 1;
    uint64_t s = 60; CHECK(rcg_next_run(all, &s, 70, N) == 4 && s == 60, "a run did not stop at the ring's end");
    s = 64; CHECK(rcg_next_run(all, &s, 70, N) == 6 && s == 64, "the run after the ring's end is not the rest");
    printf("%s: %s\n", __FILE__, fails ? "FAILED" : "ok");
    return fails != 0;
}
