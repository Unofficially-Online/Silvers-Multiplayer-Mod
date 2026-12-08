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


if __name__ == '__main__':
    unittest.main()
