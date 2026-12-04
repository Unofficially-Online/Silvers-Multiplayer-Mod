"""tools/dev/x4_rva_map.py: the checkers' copy of x4_rva (lockstep_builds.h)."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import x4_rva_map as m  # noqa: E402


class RvaMapTests(unittest.TestCase):
    def test_rows(self):
        r = m.RvaMap([(0x2000, 0x3000, 0x120), (0x3000, 0x3100, -0x10)], 'test')
        self.assertTrue(r)
        self.assertEqual(r(0x2000), 0x2120)
        self.assertEqual(r(0x2fff), 0x311f)
        self.assertEqual(r(0x3000), 0x2ff0)
        self.assertEqual(r(0x3100), 0x3100)   # no row: its own
        self.assertEqual(r(0x800), 0x800)     # headers: their own

    def test_identity(self):
        r = m.RvaMap()
        self.assertFalse(r)
        self.assertEqual(r(0xeacf66), 0xeacf66)

    def test_builds_of_the_table(self):
        text = m.TABLE.read_text(encoding='utf-8')
        stamps = [int(s, 16) for s in re.findall(r'\{"[^"]+",\d+u,\d+u,\d+ull,"[0-9a-f]{64}",0x([0-9a-f]+)u,', text)]
        self.assertGreaterEqual(len(stamps), 2)
        self.assertFalse(m.for_timestamp(stamps[0]))          # 9.00: the sources' own RVAs
        later = m.for_timestamp(stamps[1])
        self.assertTrue(later)
        start, end, delta = later.rows[len(later.rows) // 2]
        self.assertEqual(later(start), start + delta)
        with self.assertRaises(ValueError):
            m.for_timestamp(0x12345678)


if __name__ == '__main__':
    unittest.main()
