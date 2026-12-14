"""The conversion helper that names a module's X4 numbers (tools/dev/native_x4_convert.py) and the solver init table's
check (tools/dev/solver_init_sites.py)."""
import os
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_x4_convert as convert  # noqa: E402
import native_x4_scan as scan  # noqa: E402
import solver_init_sites  # noqa: E402

IMAGE = os.environ.get('X4_IMAGE_900')


def literals(text):
    path = ROOT / 'src/native/engine/x.h'   # only names the rows; the text is given
    rows, _roles, _raw = scan.scan_file(path, None, text=text)
    return rows


class Literals(unittest.TestCase):
    def test_floating_literals_are_no_numbers(self):
        self.assertEqual([r['text'] for r in literals('x = 1e-6 + 2.5f + 0x1p-3 + .5 + 7;')], ['7'])

    def test_a_literals_c_type(self):
        self.assertEqual(convert.literal_type('0x10000', 0x10000), (False, False))
        self.assertEqual(convert.literal_type('0xd1u', 0xd1), (True, False))
        self.assertEqual(convert.literal_type('0x80000000', 0x80000000), (True, False))   # hex past int: unsigned
        self.assertEqual(convert.literal_type('0xffffffffull', 0xffffffff), (True, True))

    def test_type_free_only_after_a_pointer(self):
        rows = literals('a = object + 0x70; b = INT32_MIN + 0x10000; c = X4P(0x3d198f8);')
        free = {r['text']: convert.type_free(r) for r in rows}
        self.assertEqual(free, {'0x70': True, '0x10000': False, '0x3d198f8': True})


class Decide(unittest.TestCase):
    GENERATED = {'X4_OFF_COMPONENT_PARENT': ('field', 0x70, True), 'X4_OFF_OTHER_PARENT': ('field', 0x70, True),
                 'X4_RVA_UNIVERSE_INSTANCE': ('rva', 0x3d198f8, True), 'X4_OURS_MARGIN': ('const', 0x10000, True)}

    def decide(self, text, uses):
        row = literals(text)[0]
        return convert.decide(row, uses, self.GENERATED)

    def test_a_placed_offset_is_named(self):
        self.assertEqual(self.decide('a = read_local(object + 0x70, &p, 8);', {0x70: [(1, 'X4_OFF_COMPONENT_PARENT')]}),
                         ('X4_OFF_COMPONENT_PARENT', None))

    def test_two_names_on_the_line_wait_for_a_person(self):
        name, why = self.decide('a = p + 0x70;', {0x70: [(1, 'X4_OFF_COMPONENT_PARENT'), (1, 'X4_OFF_OTHER_PARENT')]})
        self.assertIsNone(name)
        self.assertTrue(why.startswith('two names'))
        self.assertEqual(convert.reason_class(why), 'two names on the line')

    def test_a_type_change_waits_for_a_person(self):
        name, why = self.decide('if (d == 0x10000) {}', {0x10000: [(1, 'X4_OURS_MARGIN')]})
        self.assertIsNone(name)
        self.assertEqual(convert.reason_class(why), 'type would change')

    def test_a_pin_row_waits_for_step_3(self):
        # Named, the formatter split {rva, size, "sha"} rows over continued macro lines that the build table's and
        # the Linux map's scanners no longer read as one row; step 3 makes them needs lists.
        name, why = self.decide('static const x4_pin p = {0x3d198f8u, 0x40u, "' + 'a' * 64 + '"};',
                                {0x3d198f8: [(1, 'X4_RVA_UNIVERSE_INSTANCE')]})
        self.assertIsNone(name)
        self.assertEqual(convert.reason_class(why), 'pin row (step 3)')

    def test_an_offset_only_where_the_inventory_placed_it(self):
        # The file names +0x70 a component's parent on line 9; on line 1 the pointer may be another class's object.
        name, why = self.decide('a = read_local(node + 0x70, &p, 8);', {0x70: [(9, 'X4_OFF_COMPONENT_PARENT')]})
        self.assertIsNone(name)
        self.assertEqual(convert.reason_class(why), 'offset not placed')

    def test_an_rva_names_its_value_anywhere(self):
        self.assertEqual(self.decide('f = X4P(0x3d198f8);', {0x3d198f8: [(9, 'X4_RVA_UNIVERSE_INSTANCE')]}),
                         ('X4_RVA_UNIVERSE_INSTANCE', None))

    def test_a_constant_after_a_pointer_is_left(self):
        name, why = self.decide('a = read_local(p + 0x10000, &v, 8);', {0x10000: [(1, 'X4_OURS_MARGIN')]})
        self.assertIsNone(name)
        self.assertEqual(convert.reason_class(why), "kind doesn't fit")

    def test_windows_thread_block_is_no_x4_object(self):
        name, why = self.decide('t = *(void ***)((unsigned char *)NtCurrentTeb() + 0x70);',
                                {0x70: [(1, 'X4_OFF_COMPONENT_PARENT')]})
        self.assertIsNone(name)
        self.assertEqual(convert.reason_class(why), 'our own pointer')

    def test_a_function_the_rewrite_takes_over_60_lines_is_held(self):
        old = 'static int f(void) {\n' + '    a();\n' * 58 + '}\n'
        new = 'static int f(void) {\n' + '    a();\n' * 59 + '}\n'
        self.assertEqual(set(convert.ratchet_holds(old, new, [(5, '0x70', 'X4_OFF_COMPONENT_PARENT')])), set(range(1, 61)))
        self.assertEqual(convert.ratchet_holds(old, old, []), {})

    def test_an_unplaced_decimal_is_left_alone(self):
        self.assertEqual(self.decide('memcpy(out + 112, p, 4);', {112: [(9, 'X4_OFF_COMPONENT_PARENT')]}),
                         (None, 'quiet'))


class Spread(unittest.TestCase):
    def test_an_offset_placed_on_several_pointers_is_left(self):
        path = ROOT / 'src/native/engine/x.h'   # only names the file; the text is given
        text = 'a = tls[0x10];\nb = *(unsigned char **)(node + 0x10);\n'
        uses = {'src/native/engine/x.h': {0x10: [(1, 'X4_OFF_COMPONENT_PARENT'), (2, 'X4_OFF_COMPONENT_PARENT')]}}
        generated = {'X4_OFF_COMPONENT_PARENT': ('field', 0x10, True)}
        out, done, todo = convert.convert(path, uses, generated, text=text)
        self.assertEqual(out, text)
        self.assertEqual(done, [])
        self.assertEqual({convert.reason_class(why) for _l, _t, why in todo}, {'offset on several pointers'})


class Provenance(unittest.TestCase):
    def test_only_sure_places_with_a_stated_class_are_named(self):
        import tempfile
        rows = ['file\tline\tvalue\tkind\tc_name\tstatus\tfolders\tsure\tstated_class\tatlas',
                'src/native/engine/x.h\t1\t0x70\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tno\tcomponent\tyes',
                'src/native/engine/x.h\t2\t0x70\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tyes\t\tyes',
                'src/native/engine/x.h\t3\t0x70\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tyes\tcomponent\tyes']
        with tempfile.TemporaryDirectory() as tmp:
            uses_path = Path(tmp) / 'names-uses.tsv'
            uses_path.write_text('\n'.join(rows) + '\n', encoding='utf-8')
            uses = convert.load_uses(uses_path)
        text = ('a = read_local(c + 0x70, &p, 8);\n' * 3)
        generated = {'X4_OFF_COMPONENT_PARENT': ('field', 0x70, True)}
        out, done, todo = convert.convert(ROOT / 'src/native/engine/x.h', uses, generated, text=text)
        self.assertEqual([line for line, _t, _n in done], [3])
        self.assertEqual({line: convert.reason_class(why) for line, _t, why in todo},
                         {1: 'unsure name', 2: 'class not stated'})
        rejected = {('*', 0x70, 'X4_OFF_COMPONENT_PARENT'): 'a positional field'}
        with tempfile.TemporaryDirectory() as tmp:
            uses_path = Path(tmp) / 'names-uses.tsv'
            uses_path.write_text('\n'.join(rows) + '\n', encoding='utf-8')
            uses = convert.load_uses(uses_path, rejected)
        out, done, todo = convert.convert(ROOT / 'src/native/engine/x.h', uses, generated, text=text)
        self.assertEqual(done, [])
        self.assertEqual(convert.reason_class(todo[-1][2]), 'rejected by the name audit')


class AuditRules(unittest.TestCase):
    GENERATED = {'X4_OFF_COMPONENT_PARENT': ('field', 0x30, True), 'X4_OFF_OCTREE_DEPTH': ('field', 0x30, True)}

    def convert(self, rows, text):
        import tempfile
        head = 'file\tline\tvalue\tkind\tc_name\tstatus\tfolders\tsure\tstated_class\tatlas\town_name\tprimary'
        with tempfile.TemporaryDirectory() as tmp:
            uses_path = Path(tmp) / 'names-uses.tsv'
            uses_path.write_text('\n'.join([head] + rows) + '\n', encoding='utf-8')
            uses = convert.load_uses(uses_path)
        return convert.convert(ROOT / 'src/native/engine/x.h', uses, self.GENERATED, text=text)

    def test_a_value_of_two_classes_is_named_on_its_own_line_only(self):
        # One module's proposals gave +0x30 two classes, each with a module-wide list of lines.
        rows = ['src/native/engine/x.h\t1\t0x30\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tyes\tcomponent\tyes\tyes\tyes',
                'src/native/engine/x.h\t2\t0x30\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tyes\tcomponent\tyes\tyes\tno',
                'src/native/engine/x.h\t3\t0x30\tfield\tX4_OFF_OCTREE_DEPTH\tsingle\tf-nav\tyes\toctree\tyes\tyes\tno']
        text = 'a = read_local(c + 0x30, &p, 8);\n' * 3
        _out, done, todo = self.convert(rows, text)
        self.assertEqual([line for line, _t, _n in done], [1])
        self.assertEqual({convert.reason_class(why) for _l, _t, why in todo}, {'ambiguous class in the module'})

    def test_a_value_suffixed_name_is_never_placed(self):
        self.GENERATED = dict(self.GENERATED, X4_OFF_CAMERA_VIEW_BANKS_30=('field', 0x30, True))
        rows = ['src/native/engine/x.h\t1\t0x30\tfield\tX4_OFF_CAMERA_VIEW_BANKS_30\tclash\tf-attn\tyes\tcamera\tyes\tyes\tyes']
        _out, done, todo = self.convert(rows, 'a = read_local(camera + 0x30, &p, 8);\n')
        self.assertEqual(done, [])
        self.assertEqual(convert.reason_class(todo[0][2]), 'value-suffixed name')

    def test_a_hex_suffixed_or_repeated_word_name_is_never_placed(self):
        self.assertTrue(convert.hex_suffixed('X4_RVA_SHIP_BODIES_RANGE_SQUARED_2CBEF20', 0x2cbef20))
        self.assertTrue(convert.hex_suffixed('X4_RVA_AI_SCRIPT_CONTEXT_CONSTRUCT_6A', 0x10631b0))
        self.assertFalse(convert.hex_suffixed('X4_RVA_RDATA_DOUBLE_0_01', 0x2cbe610))
        self.assertFalse(convert.hex_suffixed('X4_RVA_COMBAT_SUM_TURRETS_RANDOM_FLOAT_RANGE_1_SITE', 0x4f2e2e))
        self.assertFalse(convert.hex_suffixed('X4_RVA_DAMAGE_ADD', 0xf0260))
        self.assertTrue(convert.repeated_word('X4_RVA_CONSTANTS_CONSTANT_PI'))
        self.assertTrue(convert.repeated_word('X4_OPTIONS_OPTION_AUTOROLL_SIZE'))
        self.assertFalse(convert.repeated_word('X4_RVA_RDATA_FLOAT_PI'))
        self.GENERATED = dict(self.GENERATED, X4_OFF_CAMERA_CAMERA_TRIGGERS=('field', 0x30, True))
        rows = ['src/native/engine/x.h\t1\t0x30\tfield\tX4_OFF_CAMERA_CAMERA_TRIGGERS\tsingle\tf-attn\tyes\tcamera\tyes\tyes\tyes']
        _out, done, todo = self.convert(rows, 'a = read_local(camera + 0x30, &p, 8);\n')
        self.assertEqual(done, [])
        self.assertEqual(convert.reason_class(todo[0][2]), 'repeated class word')

    def test_a_placement_the_audit_removed_stays_a_number(self):
        rows = ['src/native/engine/x.h\t1\t0x30\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tyes\tcomponent\tyes\tyes\tyes']
        convert.REMOVED[('src/native/engine/x.h', 1, 'X4_OFF_COMPONENT_PARENT')] = "CAN'T TELL"
        try:
            _out, done, todo = self.convert(rows, 'a = read_local(c + 0x30, &p, 8);\n')
        finally:
            convert.REMOVED.clear()
        self.assertEqual(done, [])
        self.assertEqual(convert.reason_class(todo[0][2]), 'removed by the name audit')

    def test_the_windows_only_parts_of_a_linux_shared_module(self):
        text = ('a = 1;\n#ifndef PATH_DET_OWN_PLATFORM\nb = 2;\n#if X\nc = 3;\n#endif\n#else\nd = 4;\n#endif\ne = 5;\n'
                '#if !defined(NAV_OWN_PLATFORM)\nf = 6;\n#endif\n')
        self.assertEqual(convert.windows_only_lines(text), {3, 5, 12})

    def test_an_array_size_in_a_declaration_is_no_offset(self):
        rows = ['src/native/engine/x.h\t1\t0x30\tfield\tX4_OFF_COMPONENT_PARENT\tsingle\tf-nav\tyes\tcomponent\tyes\tyes\tyes']
        _out, done, todo = self.convert(rows, 'unsigned char box[0x30];\n')
        self.assertEqual(done, [])
        self.assertEqual(convert.reason_class(todo[0][2]), 'array size')


class Reads(unittest.TestCase):
    ACCESSORS = {'X4_OFF_COMPONENT_PARENT': ('component', 'parent', None)}

    def test_a_raw_read_on_a_byte_pointer_becomes_the_accessor(self):
        text = 'static int f(unsigned char *object) { return read_local(object + X4_OFF_COMPONENT_PARENT, &p, 8); }'
        out, done = convert.reads_into_accessors(text, self.ACCESSORS)
        self.assertIn('x4_component_read_parent_at(object, &p, 8)', out)
        self.assertEqual(len(done), 1)

    def test_another_pointer_type_scales_the_offset_and_is_left(self):
        text = 'static int f(uint64_t *object) { return read_local(object + X4_OFF_COMPONENT_PARENT, &p, 8); }'
        out, done = convert.reads_into_accessors(text, self.ACCESSORS)
        self.assertEqual((out, done), (text, []))


class Lines(unittest.TestCase):
    def test_the_inventorys_lines_follow_a_reformatted_file(self):
        old = literals('a = p + 0x70; b = q + 0x1ec;\n')
        new = literals('a = p + 0x70;\n\nb = q + 0x1ec;\n')
        moved = convert.follow_lines({0x1ec: [(1, 'X4_OFF_COMPONENT_ATTENTION')]}, old, new)
        self.assertEqual(dict(moved), {0x1ec: [(3, 'X4_OFF_COMPONENT_ATTENTION')]})


class SolverInitSites(unittest.TestCase):
    def test_the_table_reads_whole_and_sorted(self):
        rows = solver_init_sites.rows()
        self.assertGreater(len(rows), 2000)
        self.assertEqual([r['call'] for r in rows], sorted({r['call'] for r in rows}))

    @unittest.skipUnless(IMAGE and Path(IMAGE).exists(), 'X4_IMAGE_900 names no X4 9.00 X4.exe')
    def test_every_row_holds_in_the_image(self):
        import x4_facts
        self.assertEqual(solver_init_sites.check(x4_facts.Image(IMAGE)), [])


if __name__ == '__main__':
    unittest.main()
