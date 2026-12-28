"""vka_spv_rawload_one (vka_spvpatch.c, DM_VK_RAWLOAD_ONE): a vertex shader direct_raw_loads gave two bodies is cut back to its original main, for identity guest
memory, where every raw load is at its own address and the pool table of the first body is wasted work.

The module of test_vk_gmem_direct goes through the C pass (built here with the host's compiler): main is then the original's, instruction for instruction, the module
is valid, and its outputs are the original's for pointers in pools, across their ends and in none. After vka_spv_rawload's mode 2 the result has no table read and no
branch left in main. A module of one body, one whose second body uses a value of the first, and one whose second body leaves an output of the first unwritten are refused."""
from pathlib import Path
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[0] / 'tools'))
sys.path.insert(0, str(HERE))
import vk_android_spv as spv  # noqa: E402
from test_vk_gmem_direct import M, build, outputs  # noqa: E402
from test_vk_gmem_helpers import pool_table  # noqa: E402

CC = os.environ.get('CC') or shutil.which('clang') or shutil.which('gcc') or shutil.which('cc')
MAIN = r'''
#include <stdio.h>
#include <stdlib.h>
#include "vka_spvpatch.h"
int main(int c, char **v) {   // <in> <out> <mode 2 first?>: 0 cut, 3 left alone
    FILE *f = fopen(v[1], "rb"); if (!f || c < 4) return 1;
    uint32_t *w = malloc(1 << 22), *o; size_t n = fread(w, 4, 1 << 20, f), on = 0; fclose(f);
    if (v[3][0] == '2') {
        int nf = 0; vka_spv_rawload_window(0x10, 8, 0x20); o = vka_spv_rawload_runs(w, n, &on, &nf); if (!o) return 3;
        fprintf(stderr, "%d", nf); f = fopen(v[2], "wb"); fwrite(o, 4, on, f); fclose(f); return 0;
    }
    if (v[3][0] == '1') {
        char err[200] = ""; int calls = 0; vka_spv_rawload_window(0x20, 8, 0x10);
        o = vka_spv_rawload(w, n, 2, &on, &calls, err, sizeof err); if (!o || !calls) { fprintf(stderr, "mode 2: %s\n", err); return 2; }
        w = o; n = on;
    }
    int why; if (!(o = vka_spv_rawload_one(w, n, &on, &why))) return 3;
    f = fopen(v[2], "wb"); fwrite(o, 4, on, f); fclose(f); return 0;
}
'''


def body(m):
    a, e = m.function_range(m.entry_function())
    return m.ins[a:e]


def bare_wide(m):
    """the module with its wide helpers' physical pointers to a uvec4 itself, as the translator writes them (GLSL can only point at a block of one)"""
    m = spv.Module(m.data()); at = {x[2]: x for x in m.ins if x[0] & 0xffff in (spv.OP_CONVERT_U_TO_PTR, spv.OP_TYPE_VECTOR, spv.OP_TYPE_POINTER)}; at.update({x[1]: x for x in m.ins if x[0] & 0xffff in (spv.OP_TYPE_VECTOR, spv.OP_TYPE_POINTER)}); same = {}
    for k in range(len(m.ins) - 1, -1, -1):
        x = m.ins[k]
        if x[0] & 0xffff != spv.OP_ACCESS_CHAIN or x[3] not in at or at[x[3]][0] & 0xffff != spv.OP_CONVERT_U_TO_PTR: continue
        if at[at[x[1]][3]][0] & 0xffff != spv.OP_TYPE_VECTOR if at[x[1]][3] in at else True: continue
        at[x[3]][1] = x[1]; same[x[2]] = x[3]; del m.ins[k]
    for x in m.ins:
        if x[0] & 0xffff == spv.OP_LOAD and x[3] in same: x[3] = same[x[3]]
    assert same
    return spv.Module(m.data())


@unittest.skipUnless(CC and shutil.which('glslangValidator') and shutil.which('spirv-val'), 'needs a C compiler, glslang and SPIRV-Tools')
class RawloadOne(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.t = tempfile.TemporaryDirectory(); cls.d = Path(cls.t.name)
        cls.before, cls.after, _, _ = build(cls.d)
        (cls.d / 'x.c').write_text(MAIN)
        src = HERE.parent / 'vk_android'
        r = subprocess.run([CC, '-O1', '-Wall', '-Wno-unused-function', f'-I{src}', f'-I{src.parent.parent}', '-o', str(cls.d / 'x.exe'), str(cls.d / 'x.c'), str(src / 'vka_spvpatch.c')], capture_output=True, text=True)
        assert r.returncode == 0, r.stderr

    @classmethod
    def tearDownClass(cls): cls.t.cleanup()

    def cut(self, m, mode2=False):
        (self.d / 'i.spv').write_bytes(m.data())
        r = subprocess.run([str(self.d / 'x.exe'), str(self.d / 'i.spv'), str(self.d / 'o.spv'), str(int(mode2))], capture_output=True, text=True)
        self.assertIn(r.returncode, (0, 3), r.stderr)
        if r.returncode: return None
        self.nf = int(r.stderr or 0)
        v = subprocess.run(['spirv-val', '--target-env', 'vulkan1.3', str(self.d / 'o.spv')], capture_output=True, text=True)
        self.assertEqual(v.returncode, 0, v.stdout + v.stderr)
        return spv.Module((self.d / 'o.spv').read_bytes())

    def test_same_main(self):
        one = self.cut(self.after)
        self.assertEqual([x for x in body(one) if x[0] & 0xffff != spv.OP_LABEL], [x for x in body(self.before) if x[0] & 0xffff != spv.OP_LABEL])

    def test_same_outputs(self):
        one = self.cut(self.after); table, pools, sink = pool_table(300); n = 0
        for p in (1, 64, 151, 300):
            s_, e_, _ = pools[p - 1]; mid = (s_ + e_) // 2 & ~3
            for a, b, x in ((s_, mid, 0), (mid, s_, 5), (mid, pools[(p * 7) % 300][0] + 64, 3), (e_ - 160, mid, 0), (mid, e_ - 24, 0), (0, mid, 0), (sink, mid, 2), (mid, mid, M - 1)):
                io = {0: a & M, 1: a >> 32, 2: b & M, 3: b >> 32, 4: x}; n += 1
                self.assertEqual(outputs(one, table, io), outputs(self.after, table, io), f'A {a:#x}, B {b:#x}, x {x:#x}')
        self.assertEqual(n, 32)

    def test_after_mode_2(self):
        one = self.cut(bare_wide(self.after), True)
        ops = [x[0] & 0xffff for x in body(one)]
        self.assertEqual(ops.count(spv.OP_LABEL), 1, 'one straight block')
        self.assertNotIn(spv.OP_BRANCH_CONDITIONAL, ops)

    def test_runs(self):
        """vka_spv_rawload_runs: the runs of four and of two of the original main read at the address itself, the words the pool table gives when every delta is 0"""
        got = self.cut(self.before, 2); self.assertEqual(self.nf, 2)
        table, pools, _ = pool_table(300)
        for k, (s_, e_, _) in enumerate(pools): table[(k + 1) * 8 + 4:(k + 1) * 8 + 6] = [0, 0]
        for p in (1, 64, 151, 300):
            s_, e_, _ = pools[p - 1]; mid = (s_ + e_) // 2 & ~3
            for a, b, x in ((s_, mid, 0), (mid, s_, 5), (mid, pools[(p * 7) % 300][0] + 64, 3), (e_ - 212, mid, 0), (mid, e_ - 48, 0)):
                io = {0: a & M, 1: a >> 32, 2: b & M, 3: b >> 32, 4: x}
                self.assertEqual(outputs(got, table, io), outputs(self.before, table, io), f'A {a:#x}, B {b:#x}, x {x:#x}')

    def test_refused(self):
        self.assertIsNone(self.cut(self.before), 'one body')
        for what in ('value', 'store'):
            m = spv.Module(self.after.data()); a, e = m.function_range(m.entry_function())
            br = max(k for k in range(a, e) if m.ins[k][0] & 0xffff == spv.OP_BRANCH_CONDITIONAL)
            st = next(k for k in range(br, e) if m.ins[k][0] & 0xffff == spv.OP_STORE)
            if what == 'store': del m.ins[st]
            else: m.ins[st] = list(m.ins[st]); m.ins[st][2] = next(x[2] for x in reversed(m.ins[a:br]) if x[0] & 0xffff == spv.OP_STORE)
            m = spv.Module(m.data()); self.assertIsNone(self.cut(m), what)


if __name__ == '__main__':
    unittest.main()
