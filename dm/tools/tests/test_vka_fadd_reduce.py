"""vka_spv_fadd_reduce (dm/gfx/vk_android/vka_spv_fadd.c): the translator's float atomic add, a compare-and-swap loop, gets the lanes' values added up over the subgroup in
front of it where every lane's address is the same, and one lane enters the loop with the sum. Checked on hand-made modules of the translator's shapes: a storage buffer word
(the address in the loop or before it, either operand order), the raw global memory helpers, a value made in the loop. Left alone: a loop whose old value is read later, another
operation, another write in the loop, a pixel shader, a helper that is not a compare-and-swap. Built with the host's C compiler; spirv-val runs when SPIRV-Tools is there."""
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path
import unittest

REPO = Path(__file__).resolve().parents[3]
SRC = REPO / 'dm/gfx/vk_android/vka_spv_fadd.c'
MAIN = r'''
#include "vka_spvpatch.h"
#include <stdio.h>
#include <stdlib.h>
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
    uint32_t *w = malloc(n); if (fread(w, 1, n, f) != (size_t)n) return 2; fclose(f);
    size_t on = 0; int sites = 0, left = 0; char err[256]; uint32_t *o = vka_spv_fadd_reduce(w, n / 4, &on, &sites, &left, err, sizeof err);
    printf("%d %d %s\n", sites, left, err); if (!o) return 3;
    f = fopen(v[2], "wb"); fwrite(o, 4, on, f); fclose(f); return 0;
}
'''
CAS, FADD, FMUL, LABEL, BRANCH, CBRANCH, LOOPMERGE, SELMERGE, STORE, LOAD, CHAIN, BITCAST, INE, IAND, SELECT = 230, 129, 133, 248, 249, 250, 246, 247, 62, 61, 65, 124, 171, 199, 169
ELECT, ALLEQ, GFADD, CAP = 333, 336, 350, 17
VOID, FN, U32, I32, F32, BOOL, PIN, LANE, C0, C1, C2, RT, SB, PSB, BUF, PU, ARR, UBS, PUB, UB, PF, FI, H2, H4, V3, PV3, PRIV, PPV = range(2, 30)
MAIN_ID, FIRST = 1, 100


def ins(op, *a): return [(len(a) + 1) << 16 | op, *a]


def module(case):
    w = ins(CAP, 1) + ins(14, 0, 1)
    ps = case == 'pixel'
    w += ins(15, 4 if ps else 5, MAIN_ID, *struct.unpack('<2I', b'main\0\0\0\0'), *([] if ps else [LANE])) + (ins(16, MAIN_ID, 7) if ps else ins(16, MAIN_ID, 17, 64, 1, 1))
    if not ps: w += ins(71, LANE, 11, 27)
    w += ins(71, RT, 6, 4) + ins(72, SB, 0, 35, 0) + ins(71, SB, 3) + ins(71, BUF, 34, 0) + ins(71, BUF, 33, 2)
    w += ins(71, ARR, 6, 16) + ins(72, UBS, 0, 35, 0) + ins(71, UBS, 2) + ins(71, UB, 34, 0) + ins(71, UB, 33, 1)
    w += ins(19, VOID) + ins(33, FN, VOID) + ins(21, U32, 32, 0) + ins(21, I32, 32, 1) + ins(22, F32, 32) + ins(20, BOOL) + ins(23, V3, U32, 3) + ins(32, PV3, 1, V3) + ins(32, PIN, 1, U32)
    w += ins(43, U32, C0, 0) + ins(43, U32, C1, 1) + ins(43, U32, C2, 2)
    w += ins(29, RT, U32) + ins(30, SB, RT) + ins(32, PSB, 2, SB) + ins(59, PSB, BUF, 2) + ins(32, PU, 2, U32)
    w += ins(28, ARR, F32, C2) + ins(30, UBS, ARR) + ins(32, PUB, 2, UBS) + ins(59, PUB, UB, 2) + ins(32, PF, 2, F32)
    w += ins(33, H2, U32, U32, U32) + ins(33, H4, U32, U32, U32, U32, U32) + ins(32, PPV, 6, U32) + ins(59, PPV, PRIV, 6)
    if not ps: w += ins(59, PV3, LANE, 1)
    raw = case.startswith('raw')
    w += ins(54, VOID, MAIN_ID, 0, FN) + ins(LABEL, 100)
    if ps: w += ins(BITCAST, U32, 102, C2)
    else: w += ins(CHAIN, PIN, 101, LANE, C0) + ins(LOAD, U32, 102, 101)
    w += ins(BITCAST, F32, 103, 102)                                     # the lane's value
    w += ins(CHAIN, PF, 104, UB, C0, C1) + ins(LOAD, F32, 105, 104) + ins(BITCAST, U32, 106, 105)   # the address, from the uniform block
    if case == 'outside': w += ins(CHAIN, PU, 130, BUF, C0, 106)
    w += ins(BRANCH, 110) + ins(LABEL, 110) + ins(LOOPMERGE, 119, 118, 0) + ins(BRANCH, 111) + ins(LABEL, 111)
    val = 103
    if case == 'value inside': w += ins(CHAIN, PF, 131, UB, C0, C1) + ins(LOAD, F32, 132, 131); val = 132
    if raw:
        w += ins(57, U32, 112, 150, 106, C1) + ins(BITCAST, F32, 113, 112) + ins(FADD, F32, 114, 113, val) + ins(BITCAST, U32, 115, 114) + ins(57, U32, 116, 160, 106, C1, 112, 115)
    else:
        w += ins(IAND, U32, 120, 106, C1) + (ins(CHAIN, PU, 121, BUF, C0, 120) if case != 'outside' else [])
        at = 130 if case == 'outside' else 121
        w += ins(LOAD, U32, 112, at) + ins(BITCAST, F32, 113, 112)
        w += ins(FMUL if case == 'multiply' else FADD, F32, 114, *((val, 113) if case == 'swapped' else (113, val))) + ins(BITCAST, U32, 115, 114)
        w += ins(IAND, U32, 122, 106, C1) + ins(CHAIN, PU, 123, BUF, C0, C2 if case == 'two words' else 122)
        if case == 'store': w += ins(STORE, 123, C1)
        w += ins(CAS, U32, 116, 130 if case == 'outside' else 123, C1, C0, C0, 115, 112)
    w += ins(INE, BOOL, 117, 116, 112) + ins(BRANCH, 118) + ins(LABEL, 118) + ins(CBRANCH, 117, 110, 119) + ins(LABEL, 119)
    if case == 'old value read': w += ins(CHAIN, PU, 140, BUF, C0, C2) + ins(STORE, 140, 116)
    else: w += ins(CHAIN, PU, 140, BUF, C0, C2) + ins(STORE, 140, C1)
    if case == 'before a branch':   # the block after the loop holds a merge of its own, and a phi names it as the way it came
        w += ins(INE, BOOL, 143, 106, C0) + ins(SELMERGE, 142, 0) + ins(CBRANCH, 143, 141, 142) + ins(LABEL, 141) + ins(BRANCH, 142) + ins(LABEL, 142) + ins(245, U32, 144, C1, 119, C2, 141)
        w += ins(STORE, 140, 144)
    w += ins(253) + ins(56)
    if raw:
        w += ins(54, U32, 150, 0, H2) + ins(55, U32, 151) + ins(55, U32, 152) + ins(LABEL, 153) + ins(STORE, PRIV, 152) + ins(CHAIN, PU, 154, BUF, C0, 151) + ins(LOAD, U32, 155, 154) + ins(254, 155) + ins(56)
        w += ins(54, U32, 160, 0, H4) + ins(55, U32, 161) + ins(55, U32, 162) + ins(55, U32, 163) + ins(55, U32, 164) + ins(LABEL, 165) + ins(CHAIN, PU, 166, BUF, C0, 161)
        w += ins(CAS, U32, 167, 166, C1, C0, C0, *((163, 164) if case == 'raw swapped' else (164, 163))) + ins(254, 167) + ins(56)
    return struct.pack(f'<{5 + len(w)}I', 0x07230203, 0x00010300, 0, 200, 0, *w)


def walk(data):
    w = struct.unpack(f'<{len(data) // 4}I', data); i = 5
    while i < len(w):
        yield w[i] & 0xffff, w[i + 1:i + (w[i] >> 16)]; i += w[i] >> 16


class FaddReduce(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cc = shutil.which('cc') or shutil.which('clang')
        if not cc: raise unittest.SkipTest('no C compiler')
        cls.d = tempfile.TemporaryDirectory(); d = Path(cls.d.name)
        (d / 'm.c').write_text(MAIN)
        r = subprocess.run([cc, '-std=c11', '-O1', '-Wall', '-Werror', '-I', str(SRC.parent), str(SRC), str(d / 'm.c'), '-o', str(d / 'fa')], capture_output=True, text=True)
        if r.returncode: raise AssertionError(r.stderr)
        cls.exe = d / 'fa'

    @classmethod
    def tearDownClass(cls): cls.d.cleanup()

    def run_pass(self, data):
        d = Path(self.d.name); (d / 'in.spv').write_bytes(data)
        r = subprocess.run([str(self.exe), str(d / 'in.spv'), str(d / 'out.spv')], capture_output=True, text=True)
        self.assertIn(r.returncode, (0, 3), r.stderr)
        sites, left = r.stdout.split()[:2]
        return int(sites), int(left), (d / 'out.spv').read_bytes() if r.returncode == 0 else None

    def check_valid(self, data):
        val = shutil.which('spirv-val')
        if not val: return
        p = Path(self.d.name) / 'v.spv'; p.write_bytes(data)
        r = subprocess.run([val, '--target-env', 'vulkan1.1', str(p)], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)

    def rewritten(self, case, leaves=1):
        self.check_valid(module(case))
        sites, _, out = self.run_pass(module(case))
        self.assertEqual(sites, 1, case)
        self.check_valid(out)
        ops = [(op, tuple(a)) for op, a in walk(out)]
        self.assertEqual({a[0] for op, a in ops if op == CAP} & {61, 62, 63}, {61, 62, 63})
        self.assertEqual([len([1 for op, _ in ops if op == k]) for k in (ELECT, ALLEQ, GFADD)], [1, leaves, 1], case)
        for op, a in ops:   # every group operation is over the subgroup, and the sum is a Reduce
            if op in (ELECT, ALLEQ, GFADD): self.assertEqual({x[1]: x[2] for o, x in ops if o == 43}[a[2]], 3)
            if op == GFADD: self.assertEqual(a[3], 0)
        # the loop is entered through a conditional branch whose merge block follows it, and adds what the select chose
        sel = [a for op, a in ops if op == SELECT][0]
        self.assertEqual(sel[3], [a for op, a in ops if op == GFADD][0][1])
        self.assertEqual(len([1 for op, a in ops if op == FADD and sel[1] in a[2:]]), 1)
        i = next(k for k, (op, _) in enumerate(ops) if op == SELMERGE); merge = ops[i][1][0]
        self.assertEqual((ops[i + 1][0], ops[i + 1][1][1]), (CBRANCH, merge))
        self.assertEqual(ops[i + 1][1][2], ops[i + 2][1][0]); self.assertEqual(ops[i + 3], (BRANCH, (110,)))
        self.assertGreater(struct.unpack_from('<I', out, 12)[0], 200)
        return ops

    def test_a_storage_buffer_word(self): self.rewritten('plain')
    def test_the_address_made_before_the_loop(self): self.rewritten('outside')
    def test_the_value_first(self): self.rewritten('swapped')
    def test_a_value_loaded_in_the_loop(self): self.rewritten('value inside')
    def test_the_raw_global_memory_helpers(self): self.rewritten('raw')

    def test_the_block_after_the_loop_is_split(self):
        ops = self.rewritten('before a branch')
        phi = [a for op, a in ops if op == 245][0]
        merge = next(a[0] for op, a in ops if op == SELMERGE)
        self.assertEqual((phi[2], phi[3], phi[4], phi[5]), (C1, merge, C2, 141))   # its rest is the merge block now, and the phi says so

    def test_left_alone(self):
        for case in ('old value read', 'multiply', 'store', 'pixel', 'two words', 'raw swapped'):
            self.check_valid(module(case))
            sites, _, out = self.run_pass(module(case))
            self.assertEqual((sites, out), (0, None), case)


if __name__ == '__main__':
    unittest.main()
