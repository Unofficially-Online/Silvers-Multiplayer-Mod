"""tools/dev/x4_map_audit.py: the gate's sources against every build's map, and each check on a synthetic map."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import x4_map_audit as A  # noqa: E402

# A synthetic build: .text in two segments, two vtables and two globals that moved apart, a global that did not.
ROWS = [(0x1000, 0x200000, 0), (0x200000, 0x1bc070c, 16),
        (0x2c39480, 0x2c396f8, -4568), (0x2c4ff68, 0x2c51390, -504),
        (0x38f4dc8, 0x38f4dc9, 4), (0x38f4dc9, 0x38f4dca, -18), (0x3d7cf10, 0x3d7cfc0, 0)]
DEFINES = '#define NAV_VT 0x2c51158u\n#define PLAYER_VT 0x2c39488u\n#define FN 0x1fff00u\n#define SITE 0x200010u\n'


def run(code):
    return [(f[2], f[3]) for f in A.audit({'lockstep_x.h': DEFINES + code}, ROWS)]


class GateSources(unittest.TestCase):
    def test_every_build_clean(self):
        sources = A.gate_sources()
        builds = A.builds(A.TABLE.read_text())
        self.assertTrue(builds)
        for name, rows in builds:
            self.assertEqual(A.audit(sources, rows), [], name)


class Checks(unittest.TestCase):
    def test_minus(self):   # path_det_admits until 4 Dec
        self.assertEqual(run('uintptr_t p=(uintptr_t)nav-(uintptr_t)NAV_VT+(uintptr_t)PLAYER_VT;\n'),
                         [('minus', 'nav-(uintptr_t)NAV_VT')])
        self.assertEqual(run('uintptr_t p=nav-x4_rva(NAV_VT)+x4_rva(PLAYER_VT);\n'), [])
        self.assertEqual(run('unsigned o=site-FN;\n'), [])           # an offset inside a function: code

    def test_tail(self):    # cov_in_text until 5 Dec: the end of .text by 9.00's size
        self.assertEqual(run('int in=a<(uintptr_t)X4P(0x1000u)+0x1bbf70cu;\n'), [('tail', 'X4P(0x1000u)+0x1bbf70cu')])
        self.assertEqual(run('void *v=X4P(PLAYER_VT)+8u*6u;\n'), [])
        self.assertEqual(run('void *v=X4P(FN)+0x200u;\n'), [('tail', 'X4P(FN)+0x200u')])

    def test_sum_index_distance_range(self):
        self.assertEqual(run('void *v=X4P(FN+0x200u);\n'), [('sum', 'X4P(FN+0x200u)')])
        self.assertEqual(run('char c=X4P(0x38f4dc8u)[1];\n'), [('index', 'X4P(0x38f4dc8u)[1]')])
        self.assertEqual(run('memcpy(copy+(SITE-FN),&s,2);\n'), [('distance', 'SITE-FN')])
        self.assertEqual(run('if(r>=X4P(FN) && r<X4P(SITE)) n++;\n'), [('range', 'if(r>=X4P(FN)&&r<X4P(SITE))n++;')])

    def test_sized_and_image(self):
        self.assertEqual(run('read_local(X4P(0x38f4dc8u),&v,8);\n'), [('sized', 'read_local(X4P(0x38f4dc8u),&v,8)')])
        self.assertEqual(run('read_local(X4P(0x3d7cf10u),&v,8);\n'), [])
        self.assertEqual(run('void *f=image+0x3d7cf10u;\n'), [('image', 'image+0x3d7cf10u')])
        self.assertEqual(run('const char *s="image+0x3d7cf10u";\n'), [])   # text in a string


if __name__ == '__main__':
    unittest.main()
