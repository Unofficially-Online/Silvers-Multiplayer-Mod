"""The X4 facts (src/native/engine/x4/data) and their generated C header and Rust bindings (tools/dev/x4_facts.py)."""
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import x4_facts  # noqa: E402


def sections_of(text):
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / 'test.facts'
        path.write_text(text, encoding='utf-8')
        sections = x4_facts.parse([path])
        x4_facts.validate(sections)
        return sections


class Generated(unittest.TestCase):
    def test_generated_files_are_current(self):
        # After an edit of src/native/engine/x4/data: python tools/dev/x4_facts.py (with --image when a function was added
        # or moved, to fill derived.tsv from the 9.00 image).
        self.assertEqual(x4_facts.main(['--check']), 0)

    def test_every_function_has_its_pin(self):
        derived = x4_facts.read_derived()
        for s in x4_facts.parse(sorted(x4_facts.DATA.glob('*.facts'))):
            for f in s.facts:
                if f.kind == 'function' and f.attrs.get('pin') != '0':   # pin=0: named, called, not pinned
                    rva, size, sha, _rest = derived[f'{s.name}.{f.name}']
                    self.assertEqual(rva, f.value)
                    self.assertGreater(size, 0)
                    self.assertRegex(sha, r'^[0-9a-f]{64}$')

    def test_function_facts_stay_on_one_line(self):
        # tools/dev/x4_build_table.py finds a pin by the numbers on the line of its hash.
        text = x4_facts.C_OUT.read_text(encoding='utf-8')
        for line in text.split('\n'):
            if 'static const x4_function' in line:
                self.assertRegex(line, r'= \{0x[0-9a-f]+u, 0x[0-9a-f]+u, "(?:[0-9a-f]{64})?", "[a-z0-9_]+\.[a-z0-9_]+"\};$')


class Data(unittest.TestCase):
    def test_a_section_with_its_facts(self):
        sections = sections_of('class zone  base=component  id=0x6d -- a zone\n'
                               'field attention  0x1ec  type=i32 -- its level\n'
                               'class component -- the root\n')
        zone = sections[0]
        self.assertEqual((zone.kind, zone.name, zone.attrs, zone.desc),
                         ('class', 'zone', {'base': 'component', 'id': '0x6d'}, 'a zone'))
        self.assertEqual([(f.kind, f.name, f.value, f.attrs) for f in zone.facts],
                         [('field', 'attention', 0x1ec, {'type': 'i32'})])

    def test_table_rows(self):
        sections = sections_of('area attention -- x\n'
                               'table loads  type=x4_rip_load  fields=rva:rva,modrm:byte -- loads\n'
                               '    0x753387  0x05\n'
                               '    0x6d230c  0x3d  -- the second\n')
        rows = sections[0].facts[0].rows
        self.assertEqual([(values, desc) for values, _t, desc, _w in rows],
                         [([0x753387, 5], ''), ([0x6d230c, 0x3d], 'the second')])

    def test_a_section_continues_in_another_file(self):
        with tempfile.TemporaryDirectory() as folder:
            a, b = Path(folder) / 'a.facts', Path(folder) / 'b.facts'
            a.write_text('class zone id=0x6d -- a zone\nfield attention 0x1ec type=i32 -- x\n', encoding='utf-8')
            b.write_text('class zone\nfield due 0x2e0 -- x\n', encoding='utf-8')
            sections = x4_facts.parse([a, b])
        self.assertEqual([s.name for s in sections], ['zone'])
        self.assertEqual([f.name for f in sections[0].facts], ['attention', 'due'])

    def test_site_list_rows(self):
        sections = sections_of('area universe -- x\nglobal instance 0x3d198f8 -- x\n'
                               'class positional -- x\nfunction compute_attention 0x753350 -- x\n'
                               'area attention -- x\n'
                               'sites loads  kind=load  target=universe.instance -- x\n'
                               '    0x753387  modrm=0x05  in=positional.compute_attention\n')
        rows = sections[2].facts[0].rows
        self.assertEqual(rows[0][0], [0x753387])
        self.assertEqual(rows[0][1], {'modrm': '0x05', 'in': 'positional.compute_attention'})
        self.assertEqual(x4_facts.target_of(sections, sections[2], sections[2].facts[0].attrs), 0x3d198f8)

    def test_read_into_accessors_keep_the_raw_read(self):
        # The raw read_local(object + offset, out, size) itself, its arguments in their order (macros: an inline
        # function computes the address after the other arguments, and the digest moves).
        text = x4_facts.C_OUT.read_text(encoding='utf-8')
        self.assertIn('#define x4_component_read_attention(handle, out) ((void)sizeof(x4_component_is_handle(handle)), '
                      'read_local((const void *)((handle).raw + X4_OFF_COMPONENT_ATTENTION), (out), sizeof *(out)))',
                      text)
        self.assertIn('#define x4_component_read_attention_at(object, out, size) '
                      'read_local((const unsigned char *)(object) + X4_OFF_COMPONENT_ATTENTION, (out), (size))', text)

    def test_every_field_type_has_its_c_reader(self):
        # A typed field's generated getter returns x4_read_<type>(..): core.h has one reader and one result type
        # per type the data may name (a `type=f64` field once made a getter of a reader that did not exist).
        core = (x4_facts.ROOT / 'src/native/engine/x4/core.h').read_text(encoding='utf-8')
        for c_type, short in x4_facts.SCALARS.values():
            self.assertIn(f'static inline x4_{short} x4_read_{short}(uintptr_t address) {{', core)
            self.assertIn(f'}} x4_{short};', core)

    def test_rejected(self):
        cases = {
            'class zone -- x\nfield a 0x10 type=i32 -- x\nfield a 0x18 type=i32 -- x\n': 'again',
            'class zone -- x\nfield a 0x10 type=nothing -- x\n': 'field type',
            'class zone -- x\nsite s 0x10 in=f -- x\n': 'no such function',
            'class zone -- x\nwidget w 0x10 -- x\n': 'unknown kind',
            'class zone -- x\nfield a 0x10 colour=red -- x\n': 'no key colour',
            'field a 0x10 type=i32 -- x\n': 'before the first class',
            'class zone base=nothing -- x\n': 'is no class',
            'class Zone -- x\n': 'lower_snake_case',
            'class ui -- x\nfunction controller_move 0x10 -- x\narea ui_controller -- x\nfunction move 0x20 -- x\n': 'C name',
            'class zone -- x\nsite s 0x10 bytes=4G -- x\n': 'lowercase hex',
            'class zone -- x\nconst c -0x10 -- x\n': 'type=int',
            'class zone -- x\nsite s 0x10 kind=load -- x\n': 'modrm',
            'class zone -- x\nsite s 0x10 kind=call target=nowhere -- x\n': 'no such function',
            'class zone -- x\npin p 0x10 -- x\n': 'len=',
        }
        for text, words in cases.items():
            with self.assertRaises(x4_facts.DataError, msg=text) as caught:
                sections_of(text)
            self.assertIn(words, str(caught.exception), text)


class Names(unittest.TestCase):
    # Unfinished names in the data (x4_facts.unfinished_name): may only go down. Lower it when a rename lowers the
    # count; a new fact never gets such a name (port.facts refuses them outright).
    UNFINISHED_CEILING = 492

    def test_unfinished_names_do_not_rise(self):
        sections = x4_facts.merged(x4_facts.parse(x4_facts.data_files()))
        count = sum(1 for s in sections for f in s.facts if x4_facts.unfinished_name(s, f))
        self.assertLessEqual(count, self.UNFINISHED_CEILING)

    def test_shapes_the_audits_failed(self):
        sections = sections_of('class component -- x\nfunction set_attention_3d5660 0x3d5660 pin=0 -- x\n'
                               'const size_940 0x940 -- x\nfunction construct_6a 0x10 pin=0 -- x\n'
                               'field component_owner 0x20 -- x\nfield option_options 0x28 -- x\n'
                               'field attention 0x1ec -- x\nslot is_class 0x5 -- x\nconst level_6 0x6 -- x\n')
        s = sections[0]
        found = {f.name: x4_facts.unfinished_name(s, f) for f in s.facts}
        self.assertEqual(found, {'set_attention_3d5660': 'its value as the last word',
                                 'size_940': 'its value as the last word',
                                 'construct_6a': 'a hex number as the last word',
                                 'component_owner': 'the class word again', 'option_options': 'a word twice',
                                 'attention': None, 'is_class': None, 'level_6': 'its value as the last word'})

    def test_port_facts_refuse_them(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'port.facts'
            path.write_text('class zone -- x\nfield word_68 0x68 status=proposed -- x\n', encoding='utf-8')
            with self.assertRaises(x4_facts.DataError) as caught:
                x4_facts.validate(x4_facts.parse([path]))
        self.assertIn('its value as the last word', str(caught.exception))


class Standing(unittest.TestCase):
    """A proposed fact's Rust path says so at every use: <class>::proposed::NAME (PORT.md 3.11)."""

    TEXT = ('class component -- the root\n'
            'field attention  0x1ec  type=i32  status=audited -- its level\n'
            'field guess  0x1f0  type=i32  status=proposed -- maybe a count\n'
            'const kill_reason_hit  0x2  status=proposed -- a kill reason\n'
            'slot is_class  0x5  status=verified -- the class test\n'
            'slot draw  0x2b5  status=proposed -- maybe the draw\n'
            'function connect  0x3d7010  pin=0  status=proposed -- maybe the connect\n'
            'site connect_entry  0x3d7010  in=connect -- its first instruction\n')

    def rust(self):
        sections = sections_of(self.TEXT)
        return x4_facts.emit_rust(sections, {'component'}, {'component.connect': (0x3d7010, 0, '')})

    def test_proposed_facts_sit_in_their_own_module(self):
        text = self.rust()
        head, proposed = text.split('    pub mod proposed {\n')
        self.assertIn('pub const ATTENTION: Field<i32> = Field::at(0x1ec);', head)
        self.assertIn('pub const IS_CLASS: Slot = Slot(5);', head)
        for name in ('GUESS', 'KILL_REASON_HIT', 'DRAW', 'CONNECT'):
            self.assertNotIn(f'pub const {name}:', head)
            self.assertIn(f'pub const {name}:', proposed)
        self.assertIn('        pub mod slot {\n', proposed)
        self.assertIn('        pub mod function {\n', proposed)

    def test_no_getter_hides_a_proposed_field(self):
        text = self.rust()
        self.assertIn('pub fn attention(self)', text)
        self.assertNotIn('pub fn guess(self)', text)

    def test_a_site_in_a_proposed_function_names_its_path(self):
        # Site::new(rva, original, within, ...): the third argument is the function that holds the site.
        self.assertIn('Site::new(\n            0x3d7010,\n            &[],\n'
                      '            Some(&crate::generated::component::proposed::function::CONNECT),\n', self.rust())

    def test_the_c_header_does_not_change(self):
        sections = sections_of(self.TEXT)
        text = x4_facts.emit_c(sections, {'component'}, {'component.connect': (0x3d7010, 0, '')})
        self.assertIn('#define X4_OFF_COMPONENT_GUESS 0x1f0u', text)
        self.assertNotIn('proposed', text.replace('unverified', ''))

    def test_every_proposed_fact_of_the_data_is_under_proposed(self):
        # Every fact marked unverified sits inside a proposed module, every other mark outside one.
        text = x4_facts.RUST_OUT.read_text(encoding='utf-8')
        inside = False
        depth = 0
        for line in text.split('\n'):
            stripped = line.strip()
            if stripped == 'pub mod proposed {':
                inside, depth = True, 0
            elif inside:
                depth += stripped.count('{') - stripped.count('}')
                if depth < 0:
                    inside = False
            if stripped.startswith('/// unverified'):
                self.assertTrue(inside, line)
            elif stripped.startswith(('/// audited', '/// checked', '/// evidenced')):
                self.assertFalse(inside, line)


if __name__ == '__main__':
    unittest.main()


class Floats(unittest.TestCase):
    """A float const is given by its bits; C gets a hex float with the same bits, Rust from_bits."""

    def test_emitted_bit_exact(self):
        sections = sections_of('class jolt_motion_properties -- x\n'
                               'const sphere_inertia_factor  0x40200000  type=f32 -- 2.5\n'
                               'const half  0x3fe0000000000000  type=f64 -- 0.5\n')
        c = x4_facts.emit_c(sections, set(), {})
        self.assertIn('#define X4_JOLT_MOTION_PROPERTIES_SPHERE_INERTIA_FACTOR 0x1.4000000000000p+1f', c)
        self.assertIn('#define X4_JOLT_MOTION_PROPERTIES_HALF 0x1.0000000000000p-1', c)
        rust = x4_facts.emit_rust(sections, set(), {})
        self.assertIn('pub const SPHERE_INERTIA_FACTOR: f32 = f32::from_bits(0x40200000);', rust)
        self.assertIn('pub const HALF: f64 = f64::from_bits(0x3fe0000000000000);', rust)

    def test_rejected(self):
        with self.assertRaises(x4_facts.DataError):
            sections_of('class zone -- x\nconst c 0x140200000 type=f32 -- too wide\n')
        with self.assertRaises(x4_facts.DataError):
            sections_of('class zone -- x\nconst c 0x2 at=0x10 -- at= without a float type\n')
