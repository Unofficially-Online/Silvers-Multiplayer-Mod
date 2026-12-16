"""tools/dev/native_status_convert.py: the C scanner on small sources, the dump list current with the engine, and the
compare's masking of clocks and addresses. The dump itself runs in the gate's test program (Windows); nothing here runs
X4."""
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_status_convert as nsc  # noqa: E402


class ScannerTests(unittest.TestCase):
    def test_functions_and_their_parameters(self):
        text = ('#define A(x) { x }\n'
                'static int one_status(char *out,size_t size) {\n'
                '    const char *t="}{(";if(size) {out[0]=0;}\n'
                '    return snprintf(out,size,"a=%u b=%s",1u,"x");   /* } */\n'
                '}\n'
                'static const char *two(void) {return "x";}\n'
                'static int three(uint64_t index,char *out,size_t cap,const float cls[21]) {return 0;}\n')
        found = nsc.functions(text)
        self.assertEqual([f['name'] for f in found], ['one_status', 'two', 'three'])
        self.assertEqual(found[0]['result'], 'int')
        self.assertEqual(found[1]['result'], 'const char *')
        params = nsc.split_params(found[2]['params'])
        self.assertEqual(params, [('uint64_t', 'index'), ('char *', 'out'), ('size_t', 'cap'), ('const float *', 'cls')])
        self.assertEqual(nsc.output_parameter(params), 1)
        sets = nsc.argument_sets(params, 1)
        self.assertEqual(sets[0], ('zero', '(uint64_t)0', '(uint64_t)0, o, c, test_status_dump_record()'))

    def test_voice_names_use_terminated_records_without_changing_counts_or_classes(self):
        params = nsc.split_params('const scen_voice *v, unsigned kept, unsigned walked, unsigned playing, '
                                  'unsigned bad, const uint32_t counts[2], const float cls[21], '
                                  'char *out, size_t capacity')
        cases = nsc.argument_sets(params, nsc.output_parameter(params))
        self.assertEqual([(pattern, label) for pattern, label, _ in cases],
                         [(pattern, label) for pattern in ('zero', 'pattern') for label in ('distinct', 'zeros')])
        for _, _, args in cases:
            self.assertTrue(args.startswith('test_status_dump_voices(), '))
            self.assertTrue(args.endswith('test_status_dump_record(), test_status_dump_record(), o, c'))

    def test_the_dump_list_is_current(self):
        text, count, _ = nsc.dump_list_text()
        have = nsc.DUMP_LIST.read_text(encoding='utf-8').replace('\r\n', '\n')
        self.assertEqual(have, text, 'run tools/dev/native_status_convert.py dump-list')
        # The Windows probes and five retired watches accounted for 61 of the original 426 functions.
        self.assertGreaterEqual(count, 365)
        self.assertIn('TEST_STATUS_DUMP("pnat_status null pnat_stage"', have)
        self.assertIn('TEST_STATUS_DUMP("nrw_row_kind(distinct) null kind"', have)


def converted(source):
    """The converted text of the one function in source, or the Hand reason."""
    f = nsc.functions(source)[0]
    try:
        new, _ = nsc.convert_function(source, f, nsc.split_params(f['params']))
    except nsc.Hand as why:
        return 'HAND: %s' % why
    return new


class ConvertTests(unittest.TestCase):
    def test_one_snprintf_becomes_one_call_per_field_with_the_old_answer(self):
        new = converted('static int a_status(char *out,size_t size) {\n'
                        '    int n=snprintf(out,size,"calls=%llu seed=%016llx closed=%u pos=%.1f,%.1f name=%s",\n'
                        '        (unsigned long long)calls,(unsigned long long)seed,closed!=0,x,y,name);\n'
                        '    return n>0 && (size_t)n<size?n:0;\n'
                        '}\n')
        self.assertEqual(new, 'static int a_status(char *out,size_t size) {\n'
                              '    status_row row = status_begin(out, size);\n'
                              '    status_u64(&row, "calls", calls);\n'
                              '    status_hex64(&row, "seed", seed);\n'
                              '    status_flag(&row, "closed", closed);\n'
                              '    status_key(&row, "pos");\n'
                              '    status_append_fixed(&row, x, 1);\n'
                              '    status_append_text(&row, ",");\n'
                              '    status_append_fixed(&row, y, 1);\n'
                              '    status_text(&row, "name", name);\n'
                              '    return status_end(&row);\n'
                              '}')

    def test_a_guard_that_only_asked_for_room_goes_and_a_cast_that_binds_tighter_stays(self):
        new = converted('static int b_status(char *out,size_t capacity) {\n'
                        '    int n=snprintf(out,capacity,"a=%u",a);\n'
                        '    if(n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," b=%llu",(unsigned long long)b*2);\n'
                        '    if(more && n>0 && (size_t)n<capacity) n+=snprintf(out+n,capacity-(size_t)n," c=%d",c);\n'
                        '    return n<0||(size_t)n>=capacity?-1:n;\n'
                        '}\n')
        self.assertIn('    status_u64(&row, "b", (unsigned long long)b*2);\n', new)
        self.assertIn('    if(more) {\n        status_int(&row, "c", c);\n    }\n', new)
        self.assertNotIn('status_fits', new)
        self.assertIn('return status_end_or_negative(&row);', new)

    def test_a_row_started_in_branches_is_declared_where_its_length_was(self):
        new = converted('static int c_row(uint64_t index,char *out,size_t cap) {\n'
                        '    int n;\n'
                        '    if(index>9)\n'
                        '        n=snprintf(out,cap,"index=%llu evicted=1",(unsigned long long)index);\n'
                        '    else\n'
                        '        n=snprintf(out,cap,"index=%llu tick=%llu",(unsigned long long)index,(unsigned long long)t);\n'
                        '    return n>0 && (size_t)n<cap?n:0;\n'
                        '}\n')
        self.assertIn('    status_row row = status_begin(out, cap);\n    if(index>9) {\n', new)
        self.assertIn('        status_text(&row, "evicted", "1");\n    }\n    else {\n', new)
        self.assertNotIn('int n', new)

    def test_what_the_tool_leaves_for_a_hand(self):
        self.assertTrue(converted('static int d_status(char *out,size_t size) {\n'
                                  '    int n=snprintf(out,size,flag?"a=%u":"b=%u",v);\n'
                                  '    return n>0 && (size_t)n<size?n:0;\n'
                                  '}\n').startswith('HAND: a format built at run time'))
        self.assertTrue(converted('static int e_status(char *out,size_t size) {\n'
                                  '    int n=snprintf(out,size,"a=%u",v);\n'
                                  '    out[n-1]=0;\n'
                                  '    return n;\n'
                                  '}\n').startswith('HAND: the length is used otherwise'))
        # one row per loop pass at out + at (the converter once wrote no row declaration for this shape)
        self.assertTrue(converted('static size_t f_rows(char *out,size_t capacity,uint64_t tick) {\n'
                                  '    size_t at=0;\n'
                                  '    for(unsigned i=0;i<4;i++) {\n'
                                  '        const int n=snprintf(out+at,capacity-at,"ROW tick=%llu i=%u\\n",\n'
                                  '            (unsigned long long)tick,i);\n'
                                  '        if(n<=0 || (size_t)n>=capacity-at) {\n'
                                  '            break;\n'
                                  '        }\n'
                                  '        at+=(size_t)n;\n'
                                  '    }\n'
                                  '    return at;\n'
                                  '}\n').startswith('HAND: rows written only at out + a length'))


class NullPassTests(unittest.TestCase):
    def test_printed_texts_are_the_builder_and_percent_s_arguments_also_in_parts(self):
        source = ('static void g_part(status_row *row) {\n'
                  '    status_text(row, "why", g_why);\n'
                  '}\n'
                  'static int g_status(char *out,size_t size) {\n'
                  '    const char *local="x";\n'
                  '    status_row row = status_begin(out, size);\n'
                  '    status_text(&row, "stage", g_stage);\n'
                  '    status_word(&row, local);\n'
                  '    status_text(&row, "kind", "literal");\n'
                  '    g_part(&row);\n'
                  '    return status_end(&row);\n'
                  '}\n'
                  'static int h_status(char *out,size_t size) {\n'
                  '    int n=snprintf(out,size,"a=%*u b=%s c=%d d=%s",4,a,h_stage,c,(h_why));\n'
                  '    return n>0 && (size_t)n<size?n:0;\n'
                  '}\n')
        defined = {f['name']: (source, f) for f in nsc.functions(source)}
        names = lambda f: [n for n, _, _ in nsc.printed_texts(source, defined[f][1], 'out', defined)]
        self.assertEqual(names('g_status'), ['g_stage', 'local', 'g_why'])
        self.assertTrue(nsc.declared_inside(source, defined['g_status'][1], 'local'))
        self.assertFalse(nsc.declared_inside(source, defined['g_status'][1], 'g_stage'))
        self.assertEqual(names('h_status'), ['h_stage', 'h_why'])

    def test_generated_wrapper_does_not_hide_the_row_text(self):
        # The Rust forwarder sorts before status.h. Only the real body reads the stage pointer.
        wrapper = 'static inline int g_status(char *out, size_t cap) { return rust_g_status(out, cap); }\n'
        body = ('static const char *g_stage;\n'
                'static int g_status(char *out, size_t cap) {\n'
                '    status_row row = status_begin(out, cap);\n'
                '    status_text(&row, "stage", g_stage);\n'
                '    return status_end(&row);\n'
                '}\n')
        rows = [{'function': 'g_status', 'result': 'int', 'params': 'char *out, size_t cap'}]
        with tempfile.TemporaryDirectory() as tmp, patch.object(nsc, 'ENGINE', Path(tmp)):
            (Path(tmp) / 'rust.h').write_text(wrapper, encoding='utf-8')
            (Path(tmp) / 'status.h').write_text(body, encoding='utf-8')
            cases = list(nsc.null_calls(rows, {'rust.h', 'status.h'}))
        self.assertEqual(len(cases), 1)
        self.assertIn('g_status null g_stage', '\n'.join(cases[0]))

    def test_a_c_only_helper_of_a_ported_part_is_called_only_where_its_c_is(self):
        # gate_release_refused's case: C under #ifndef X4MP_RUST_GATE, no name in the Rust shell
        body = ('#ifndef X4MP_RUST_G\n'
                'static int g_refused(char *out, size_t cap, const char *why) {\n'
                '    return snprintf(out, cap, "why=%s", why);\n'
                '}\n'
                '#endif\n'
                'static int g_kept(char *out, size_t cap, const char *why) {\n'
                '    return snprintf(out, cap, "why=%s", why);\n'
                '}\n')
        with tempfile.TemporaryDirectory() as tmp, patch.object(nsc, 'ENGINE', Path(tmp)):
            (Path(tmp) / 'rust.h').write_text('/* no forwarders */\n', encoding='utf-8')
            (Path(tmp) / 'g.h').write_text(body, encoding='utf-8')
            self.assertEqual(nsc.rust_only_guard('g.h', 'g_refused'), 'X4MP_RUST_G')
            self.assertIsNone(nsc.rust_only_guard('g.h', 'g_kept'))
            wrapped = nsc.guarded({'file': 'g.h', 'function': 'g_refused'}, ['    call();'])
        self.assertEqual(wrapped, ['#ifndef X4MP_RUST_G', '    call();', '#endif'])

    def test_the_dump_list_has_a_null_pass(self):
        text = nsc.DUMP_LIST.read_text(encoding='utf-8')
        self.assertRegex(text, r'__typeof__\((\w+)\) const saved = \1;\n    \1 = NULL;')


class SplitTests(unittest.TestCase):
    def test_a_long_row_gets_parts_that_take_the_row_and_name_no_local(self):
        fields = ''.join('    status_u64(&row, "f%d", g_%d);\n' % (i, i) for i in range(70))
        text = ('static int g_0;\n'
                '/* The row. */\n'
                'static int long_status(char *out, size_t cap) {\n'
                '    const unsigned local = 3, other = 4;\n'
                '    status_row row = status_begin(out, cap);\n'
                '    status_uint(&row, "local", local);\n'
                + fields +
                '    status_uint(&row, "other", other);\n'
                '    return status_end(&row);\n'
                '}\n')
        f = [x for x in nsc.functions(text) if x['name'] == 'long_status'][0]
        new, parts = nsc.split_function(text, f)
        self.assertGreater(parts, 0)
        found = {x['name']: x for x in nsc.functions(new)}
        whole = found['long_status']
        self.assertLessEqual(new[whole['body']:whole['end']].count('\n') + 1, nsc.FUNCTION_LINES)
        helpers = [name for name in found if name.startswith('long_status_')]
        self.assertEqual(len(helpers), parts)
        for name in helpers:
            body = new[found[name]['body']:found[name]['end']]
            self.assertNotIn('local', body)            # a line naming a local stays in the function
            self.assertNotIn('other', body)
            self.assertNotIn('&row', body)             # a part takes the row
            self.assertLessEqual(body.count('\n') + 1, nsc.PART_LINES + 2)
        # the parts sit above the function's comment, and every field is still there once, in order
        self.assertLess(new.index('static void long_status_'), new.index('/* The row. */'))
        order = [int(m) for m in __import__('re').findall(r'"f(\d+)"', new)]
        self.assertEqual(order, list(range(70)))


class CompareTests(unittest.TestCase):
    def run_compare(self, before_one, before_two, after):
        with tempfile.TemporaryDirectory() as folder:
            folder = Path(folder)
            (folder/'before').mkdir()
            (folder/'after').mkdir()
            (folder/'before/x-start-1.txt').write_text(before_one, encoding='utf-8')
            (folder/'before/x-start-2.txt').write_text(before_two, encoding='utf-8')
            (folder/'after/x-start-1.txt').write_text(after, encoding='utf-8')

            class Arguments:
                before = folder/'before'
                after = folder/'after'
                show = 0
            try:
                nsc.compare(Arguments)
            except SystemExit as stop:
                return stop.code
        return None

    def test_identical_rows_pass_and_a_changed_byte_fails(self):
        rows = 'a_status\tplain whole\t9\tcalls=1 x=2\na_status\tplain cut 5\t0\tcall\n'
        self.assertEqual(self.run_compare(rows, rows, rows), 0)
        self.assertEqual(self.run_compare(rows, rows, rows.replace('x=2', 'x=3')), 1)

    def test_a_clock_is_masked_but_its_neighbours_are_not(self):
        one = 'a_status\tplain whole\t20\tcalls=1 time=100 x=2\na_status\tplain cut 11\t0\tcalls=1 tim\n'
        two = 'a_status\tplain whole\t20\tcalls=1 time=170 x=2\na_status\tplain cut 11\t0\tcalls=1 tim\n'
        self.assertEqual(self.run_compare(one, two, one.replace('time=100', 'time=999')), 0)
        self.assertEqual(self.run_compare(one, two, one.replace('time=100', 'clock=999')), 1)
        self.assertEqual(self.run_compare(one, two, one.replace('calls=1 time=100', 'calls=2 time=100')), 1)


class CompareMaskTests(unittest.TestCase):
    def test_cap_world_is_compared_by_key_only_and_the_rest_of_the_row_still_counts(self):
        first = ('120', 'cap_world=walk:12,navc:3,gravd:3 nav_fields=1 attn_high=-')
        swapped = ('120', 'cap_world=walk:12,gravd:3,navc:3 nav_fields=1 attn_high=-')
        other = ('120', 'cap_world=walk:12,gravd:3,navc:3 nav_fields=2 attn_high=-')
        self.assertTrue(nsc.matches_masked(first, swapped, set()))
        self.assertFalse(nsc.matches_masked(first, other, set()))
        self.assertFalse(nsc.matches_masked(first, ('120', 'cap_walk=walk:12 nav_fields=1 attn_high=-'), set()))

if __name__ == '__main__':
    unittest.main()
