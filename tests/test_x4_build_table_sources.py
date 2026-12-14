"""The per-build table (src/native/engine/x4/build_table.h) was made from what the sources give it now.

tools/dev/x4_build_table.py takes from the sources their pin hashes, the RVAs they name in X4's data, their byte
literals, the virtual players' byte ranges and the exact reciprocal windows; the header records the digest of these
(however the sources are laid out). A landing that adds or drops one fails here until the table is regenerated with
--write and proven on both images. Where the base image places each pin and literal (numbers near it choose) needs the
9.00 image: `x4_build_table.py --check --base <9.00 X4.exe>` compares that too.
"""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import x4_build_table as T  # noqa: E402


class BuildTableSources(unittest.TestCase):
    def test_the_header_records_what_it_was_made_from(self):
        rec = T.recorded()
        self.assertIsNotNone(rec, 'x4/build_table.h records no sources digest: regenerate it with --write')
        ranges, _sources, _placed, _base = rec
        self.assertTrue(ranges and all(a < b for a, b in ranges), ranges)

    def test_the_sources_give_what_the_table_was_made_from(self):
        rec = T.recorded()
        self.assertIsNotNone(rec, 'x4/build_table.h records no sources digest: regenerate it with --write')
        ranges, sources, _placed, _base = rec
        self.assertEqual(T.source_inputs(ranges), sources,
                         'the sources name other pins, data RVAs, byte literals, byte ranges or reciprocal windows than '
                         'x4/build_table.h was made from: regenerate it (tools/dev/x4_build_table.py --write) and prove '
                         'it on both images')

    def test_unused_generated_facts_do_not_enter_the_table(self):
        # x4/generated/facts.h holds every fact of the data files; only those a source names reach the table, with
        # the facts they name in turn (a site list's function).
        sha = '"' + 'a' * 64 + '"'
        text = T.used_facts('/* a comment { */\n'
                            '#define X4_RVA_UNUSED_GLOBAL 0x2cbe008u\n'
                            'static const x4_function x4_fn_unused = {0x121c1f0u, 0xau, ' + sha + ', "u.f"};\n'
                            '#define X4_RVA_USED_GLOBAL 0x2cc4b30u\n'
                            'static const x4_function x4_fn_named = {0x4759e0u, 0x171u, ' + sha + ', "u.g"};\n'
                            'static const x4_site x4_used_sites[] = {\n'
                            '    {0x4759f0u, 5u, {0}, 0u, &x4_fn_named, 0, 0},\n'
                            '};\n'
                            'static const x4_site x4_unused_sites[] = {\n'
                            '    {0x121c1f0u, 5u, {0}, 0u, &x4_fn_unused, 0, 0},\n'
                            '};\n',
                            used={'X4_RVA_USED_GLOBAL', 'x4_used_sites'})
        kept = [line for line in text.split('\n')]
        self.assertEqual(len(kept), 12)
        self.assertEqual(kept[0], '/* a comment { */')
        self.assertEqual(kept[1:3], ['', ''])
        self.assertIn('0x2cc4b30u', kept[3])
        self.assertIn('0x4759e0u', kept[4])   # named by the kept site list
        self.assertIn('0x4759f0u', kept[6])
        self.assertEqual(kept[8:11], ['', '', ''])


if __name__ == '__main__':
    unittest.main()
