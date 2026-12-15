"""tools/dev/native_format.py's own checks, without clang-format: what counts as a text-only change of C, and how a
#define keeps its one line."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_format as F  # noqa: E402


class CompareTests(unittest.TestCase):
    def test_whitespace_and_added_braces_are_text_only(self):
        old = 'static int f(int a){if(a) return 1;else return 2;}\n'
        new = 'static int f(int a) {\n    if (a) {\n        return 1;\n    } else {\n        return 2;\n    }\n}\n'
        added, why = F.compare(old, new)
        self.assertIsNone(why)
        self.assertEqual(len(added), 4)

    def test_any_other_token_change_is_refused(self):
        for new in ('int x = 2;', 'int y = 1;', 'int x = 1 ;;', 'int x = (1);', 'int x = 1; /* note */'):
            with self.subTest(new=new):
                self.assertIsNotNone(F.compare('int x = 1;', new)[1])

    def test_a_comment_may_be_indented_but_not_reflowed(self):
        old = 'int x;\n    /* one\n       two */\n'
        self.assertIsNone(F.compare(old, 'int x;\n/* one\n   two */\n')[1])
        self.assertIsNotNone(F.compare(old, 'int x;\n/* one two */\n')[1] if False else F.compare(old, 'int x;\n/* one\n   three */\n')[1])

    def test_a_split_string_literal_is_refused(self):
        self.assertIsNotNone(F.compare('const char *s = "ab";', 'const char *s = "a"\n                "b";')[1])

    def test_a_hex_number_ends_before_e_plus_as_with_ms_extensions(self):
        self.assertIsNone(F.compare('x = f(0x109a4ee+13);', 'x = f(0x109a4ee + 13);')[1])

    def test_a_blank_after_a_macro_name_makes_it_another_macro(self):
        self.assertIsNotNone(F.compare('#define F(x) x\n', '#define F (x) x\n')[1])
        self.assertIsNone(F.compare('#define F(x) (x+1)\n', '#define F(x) (x + 1)\n')[1])

    def test_splitting_a_directive_needs_a_continuation(self):
        self.assertIsNone(F.compare('#define A (1+2)\n', '#define A \\\n    (1 + 2)\n')[1])
        self.assertIsNotNone(F.compare('#define A (1+2)\n', '#define A\n    (1 + 2)\n')[1])

    def test_a_defines_trailing_comment_may_move_above_it(self):
        old = '#define RVA 0x1000u /* the entry */\nint x;\n'
        new = '/* the entry */\n#define RVA 0x1000u\nint x;\n'
        self.assertIsNone(F.compare(old, new)[1])
        self.assertIsNotNone(F.compare(old, '#define RVA 0x1000u\nint x; /* the entry */\n')[1])


class DefineTests(unittest.TestCase):
    def test_the_formatter_continued_define_gets_its_comment_above(self):
        source = '    #define LONG_NAME 0x1234u /* a comment that made the line too long */\r\nint x;\r\n'
        out = '#define LONG_NAME \\\r\n    0x1234u /* a comment that made the line too long */\r\nint x;\r\n'
        which = F.continued_defines(source, out)
        self.assertEqual(which, [('LONG_NAME', 0)])
        moved = F.moved_define_comments(source, set(which))
        self.assertEqual(moved, '    /* a comment that made the line too long */\r\n    #define LONG_NAME 0x1234u\r\nint x;\r\n')
        self.assertIsNone(F.compare(source, moved)[1])

    def test_a_define_without_a_comment_or_on_several_lines_stays(self):
        source = '#define A 1\n#define B(x) \\\n    (x)\n#define C 2 // two\n'
        self.assertEqual(F.continued_defines(source, '#define A \\\n 1\n#define B(x) \\\n    (x)\n#define C 2 // two\n'), [])
        self.assertEqual(F.continued_defines(source, source), [])

    def test_the_nth_define_of_a_name_is_the_one_moved(self):
        source = '#ifdef X\n#define N 1 /* one */\n#else\n#define N 2 /* two */\n#endif\n'
        out = '#ifdef X\n#define N 1 /* one */\n#else\n#define N \\\n  2 /* two */\n#endif\n'
        self.assertEqual(F.moved_define_comments(source, set(F.continued_defines(source, out))),
                         '#ifdef X\n#define N 1 /* one */\n#else\n/* two */\n#define N 2\n#endif\n')


class FileTests(unittest.TestCase):
    def test_generated_headers_and_musl_are_left_alone(self):
        patterns = F.ignore_patterns()
        self.assertTrue(F.ignored(F.NATIVE / 'engine/x4/build_table.h', patterns))
        self.assertTrue(F.ignored(F.NATIVE / 'portable_math/musl/pm_exp.h', patterns))
        self.assertFalse(F.ignored(F.NATIVE / 'engine/core/gate.c', patterns))
        # Each pattern names a file as the formatter matches it (fnmatch: a * spans folders, so engine/*/rust.h
        # holds every Rust shell header in the engine's purpose folders).
        files = [path.relative_to(F.NATIVE).as_posix() for path in F.NATIVE.rglob('*') if path.is_file()]
        for pattern in patterns:
            with self.subTest(pattern=pattern):
                named = [name for name in files if F.ignored(F.NATIVE / name, [pattern])]
                self.assertTrue(named, f'{pattern} names no file')

    def test_the_pin_is_one_version_with_its_wheels(self):
        self.assertRegex(F.VERSION, r'^\d+\.\d+\.\d+$')
        self.assertIn(F.VERSION, (F.NATIVE / '.clang-format').read_text(encoding='utf-8') + F.__doc__)
        self.assertTrue(all(len(h) == 64 for h in F.WHEEL_HASHES))


if __name__ == '__main__':
    unittest.main()
