"""The gate's per-build map (lockstep_builds.h, lockstep_build_table.h) and the rule that keeps the sources on it."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import x4_rva_rewrite as rewrite  # noqa: E402

TABLE = ROOT / 'src/native/engine/lockstep_build_table.h'


class Sources(unittest.TestCase):
    def test_no_direct_image_arithmetic_left(self):
        # Every 9.00 RVA becomes an address through X4P/X4B and every address an RVA through X4R/X4RB: code merged from
        # a branch written for 9.00 only fails here (python tools/dev/x4_rva_rewrite.py rewrites it; read the diff).
        lines = []
        total, review = rewrite.run(True, out=lines.append)
        self.assertEqual((total, review), (0, []), '\n'.join(lines))

    def test_rewrites(self):
        cases = [
            ('a=image+0x12ae9d2u;', 'a=X4P(0x12ae9d2u);'),
            ('memcpy(&rel,image+SITE+1,4);', 'memcpy(&rel,X4P(SITE)+1,4);'),
            ('if(image[0x713c3f]==0xe8)', 'if(X4P(0x713c3f)[0]==0xe8)'),
            ('p=(void**)(pnat_base+tab[i].vtable+8u*slot);', 'p=(void**)(X4B(pnat_base,tab[i].vtable)+8u*slot);'),
            ('x=(uint32_t)(vt-(uintptr_t)image);', 'x=(uint32_t)(X4R(vt));'),
            ('r=(unsigned)((unsigned char*)frames[k+1]-image);', 'r=(unsigned)(X4R((unsigned char*)frames[k+1]));'),
            ('/* image+0x1000 */ s="image+1";', '/* image+0x1000 */ s="image+1";'),
        ]
        for text, want in cases:
            got, _ = rewrite.rewrite_forward(text, 'x.h')
            got, _ = rewrite.rewrite_reverse(got, 'x.h', [])
            self.assertEqual(got, want, text)
        review = []
        rewrite.rewrite_reverse('hi=(uint32_t)(s+bytes-image);', 'x.h', review)
        self.assertEqual(len(review), 1)   # an additive chain is left for a person


class Table(unittest.TestCase):
    def rows(self, name):
        text = TABLE.read_text(encoding='utf-8')
        body = text[text.index('static const x4_segment %s[' % name):]
        body = body[:body.index('};')]
        return [(int(a, 16), int(b, 16), int(d)) for a, b, d in re.findall(r'\{0x([0-9a-f]+)u,0x([0-9a-f]+)u,(-?\d+)\}', body)]

    def test_segments_sorted_disjoint_and_inverse(self):
        forward, back = self.rows('x4b1_forward'), self.rows('x4b1_back')
        self.assertEqual(len(forward), len(back))
        for rows in (forward, back):
            for (a0, b0, _), (a1, _b1, _) in zip(rows, rows[1:]):
                self.assertLess(a0, b0)
                self.assertLessEqual(b0, a1)
        self.assertEqual(sorted((a + d, b + d, -d) for a, b, d in forward), back)
        text_rows = [r for r in forward if r[0] < 0x1bc070c]
        self.assertTrue(text_rows and all(d % 16 == 0 for _a, _b, d in text_rows))   # 16-byte CAS blocks keep their offset

    def test_pins_sorted_by_rva_and_length(self):
        text = TABLE.read_text(encoding='utf-8')
        pins = [(int(a, 16), int(n)) for a, n in re.findall(r'\{0x([0-9a-f]+)u,(\d+)u,"[0-9a-f]{64}","[0-9a-f]{64}"\}', text)]
        self.assertGreater(len(pins), 3000)
        self.assertEqual(pins, sorted(pins))


if __name__ == '__main__':
    unittest.main()
