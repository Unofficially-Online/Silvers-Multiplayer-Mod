"""The native source rules may only get better: every count of tools/dev/native_ratchets.py stays at or below its
ceiling in tests/native_ratchets.json, and a count that went down becomes its new ceiling there (commit the json)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_ratchets as R  # noqa: E402


class RatchetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.totals, cls.where = R.count_all()
        cls.ceilings = R.read_ceilings()

    def test_every_rule_has_a_ceiling(self):
        self.assertEqual(sorted(self.ceilings), sorted(R.RULES))

    def test_no_count_goes_up(self):
        for rule, about in R.RULES.items():
            with self.subTest(rule=rule):
                self.assertLessEqual(self.totals[rule], self.ceilings.get(rule, 0),
                                     f'{about}: {self.totals[rule]}, ceiling {self.ceilings.get(rule)}; where: '
                                     f'python tools/dev/native_ratchets.py --where {rule}')

    def test_a_count_that_went_down_is_the_new_ceiling(self):
        if any(self.totals[rule] > self.ceilings.get(rule, 0) for rule in R.RULES):
            self.skipTest('a count went up (test_no_count_goes_up)')
        lowered = R.lowered(self.totals, self.ceilings)
        if lowered != self.ceilings:
            R.write_ceilings(lowered)
        self.assertEqual(R.read_ceilings(), lowered)


class CountTests(unittest.TestCase):
    SAMPLE = '\n'.join([
        '/* top */',
        '#define A 0x10 /* 0x20 */',
        'static int a, b = 2;',
        'static const int c = 3;',
        'static const char *name = "x";',
        'static const char *const names[] = {"a"};',
        'static void (*hook)(int);',
        'static int f(void);',
        'static struct { int x; } state;',
        'struct s { int y; };',
        'enum { E1, E2 };',
        'typedef int t;',
        'extern int e;',
        'static int f(void) { void *p = (void *)0x1234; int *q = (int *)p; a = 1; b = 2;',
        '    for (int i = 0; i < 2; i++) { a++; }',
        '    return read_local(X4P(0x10), q, 4); }',
        ''])

    def test_each_rule_counts_what_it_says(self):
        counts = R.count_text(self.SAMPLE)
        self.assertEqual(counts['loose_globals'], 5)               # a, b, name (the pointer changes), hook, state
        self.assertEqual(counts['hex_literals_outside_x4'], 3)
        self.assertEqual(counts['hex_in_comments_outside_x4'], 1)
        self.assertEqual(counts['void_pointers_outside_x4'], 2)
        self.assertEqual(counts['pointer_casts_outside_x4'], 2)
        self.assertEqual(counts['read_local_outside_x4'], 1)
        self.assertEqual(counts['image_pointers_outside_x4'], 1)
        self.assertEqual(counts['lines_with_two_statements'], 3)   # the struct lines and the function's first line
        self.assertEqual(counts['functions_over_60_lines'], 0)
        self.assertEqual(counts['top_comments_over_10_lines'], 0)

    def test_the_library_is_left_out_of_the_module_rules(self):
        counts = R.count_text(self.SAMPLE, outside=False)
        self.assertEqual(counts['hex_literals_outside_x4'], 0)
        self.assertEqual(counts['loose_globals'], 0)
        self.assertEqual(counts['lines_with_two_statements'], 3)

    def test_long_functions_and_top_comments(self):
        long_function = 'int f(void) {\n' + 'x();\n' * 60 + '}\n'
        self.assertEqual(R.count_text(long_function)['functions_over_60_lines'], 1)
        self.assertEqual(R.count_text('int f(void) {\n' + 'x();\n' * 58 + '}\n')['functions_over_60_lines'], 0)
        self.assertEqual(R.count_text('/*\n' + ' * line\n' * 10 + ' */\nint x;\n')['top_comments_over_10_lines'], 1)
        self.assertEqual(R.count_text('// a\n' * 11 + 'int x;\n')['top_comments_over_10_lines'], 1)
        # the sections after a short top comment ('How it works', 'Entry points') are not the top comment
        sections = '/* what\n * when */\n\n/* Entry points.\n' + ' * f()\n' * 20 + ' */\nint x;\n'
        self.assertEqual(R.count_text(sections)['top_comments_over_10_lines'], 0)

    def test_parts_lua_and_tests_folders_count_on_their_own(self):
        names = [f'src/native/engine/players/m{i}.h' for i in range(20)]
        names += [f'src/native/engine/players/m0/part{i}.h' for i in range(10)]
        names += [f'src/native/engine/players/tests/test_m{i}.h' for i in range(10)]
        self.assertEqual(R.files_over(names), 0)
        self.assertEqual(R.files_over(names + [f'src/native/engine/players/n{i}.h' for i in range(8)]), 3)


if __name__ == '__main__':
    unittest.main()
