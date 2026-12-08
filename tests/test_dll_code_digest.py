"""tools/dev/dll_code_digest.py on synthetic PE images: two builds of one tree differ only in the stamp lld derives from
the PDB (paths and times), and the digest without it is equal for them and differs for any other byte."""
import contextlib
import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import dll_code_digest as dcd  # noqa: E402


def image(stamp=1, guid=b'\x11' * 8, body=b'\x90' * 16):
    """A PE32+ file as lld writes one: the COFF time stamp, the CheckSum, a debug directory with a CodeView (RSDS)
    entry and a REPRO entry, each holding the stamp; one section."""
    d = bytearray(0x400)
    d[0:2] = b'MZ'
    struct.pack_into('<I', d, 0x3c, 0x40)
    d[0x40:0x44] = b'PE\0\0'
    struct.pack_into('<HHI', d, 0x44, 0x8664, 1, stamp)
    struct.pack_into('<H', d, 0x54, 240)
    opt = 0x58
    struct.pack_into('<H', d, opt, 0x20b)
    struct.pack_into('<I', d, opt + 64, stamp ^ 0x5a5a)             # CheckSum
    struct.pack_into('<I', d, opt + 108, 16)
    struct.pack_into('<II', d, opt + 112 + 8 * 6, 0x1000, 56)       # the debug directory: two entries
    struct.pack_into('<8sIIII', d, opt + 240, b'.buildid', 0x200, 0x1000, 0x200, 0x200)
    struct.pack_into('<IIHHIIII', d, 0x200, 0, stamp, 0, 0, 2, 0x1d, 0x1038, 0x238)
    struct.pack_into('<IIHHIIII', d, 0x21c, 0, stamp, 0, 0, 16, 0, 0, 0)
    d[0x238:0x23c] = b'RSDS'
    d[0x23c:0x24c] = guid + b'LLD PDB.'
    struct.pack_into('<I', d, 0x24c, 1)
    d[0x250:0x256] = b'x.pdb\0'
    d[0x300:0x300 + len(body)] = body
    return bytes(d)


def run(*argv):
    out, err = io.StringIO(), io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        try:
            code = dcd.main([str(a) for a in argv])
        except SystemExit as stop:      # argparse's errors
            code = stop.code
    return code, out.getvalue(), err.getvalue()


class Digest(unittest.TestCase):
    def test_only_the_stamp_differs(self):
        a, b = image(1, b'\x11' * 8), image(0x59525d49, b'\x22' * 8)
        self.assertNotEqual(a, b)
        self.assertEqual(dcd.stamp_free_digest(a), dcd.stamp_free_digest(b))

    def test_code_data_and_the_pdb_name_count(self):
        self.assertNotEqual(dcd.stamp_free_digest(image(body=b'\x90' * 16)),
                            dcd.stamp_free_digest(image(body=b'\x90' * 15 + b'\xc3')))
        renamed = bytearray(image())
        renamed[0x250] = ord('y')
        self.assertNotEqual(dcd.stamp_free_digest(bytes(renamed)), dcd.stamp_free_digest(image()))

    def test_no_pe(self):
        self.assertIsNone(dcd.stamp_free_digest(b'MZ' + bytes(100)))
        self.assertIsNone(dcd.stamp_free_digest(b''))


class Command(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)
        self.tested = self.write('tested.dll', image(1, b'\x11' * 8))
        self.rebuilt = self.write('rebuilt.dll', image(2, b'\x22' * 8))
        self.changed = self.write('changed.dll', image(2, b'\x22' * 8, b'\xcc' * 16))
        self.code = dcd.stamp_free_digest(image())

    def write(self, name, data):
        path = self.folder / name
        path.write_bytes(data)
        return path

    def test_the_note_is_the_build_pools(self):
        code, out, _ = run(self.tested)
        self.assertEqual(code, 0)
        self.assertRegex(out, r'\ADLL [0-9a-f]{16}, without its build stamp [0-9a-f]{16}\n\Z')
        self.assertIn(self.code[:16], out)
        code, out, _ = run('--full', self.tested)
        self.assertIn(f'without its build stamp {self.code}\n', out)

    def test_expect_passes_for_a_rebuild_and_fails_for_other_code(self):
        self.assertEqual(run('--expect', self.code[:16], self.rebuilt)[0], 0)
        self.assertEqual(run('--expect', self.code.upper(), self.rebuilt)[0], 0)
        code, _, err = run('--expect', self.code[:16], self.changed)
        self.assertEqual(code, 1)
        self.assertIn('not the code that was tested', err)

    def test_expect_takes_hex_only_and_at_least_12_digits(self):
        for wrong in ('', self.code[:11], 'g' * 16, self.code + '0'):
            self.assertEqual(run('--expect', wrong, self.rebuilt)[0], 2, wrong)

    def test_same(self):
        code, out, _ = run('--same', self.tested, self.rebuilt)
        self.assertEqual(code, 0)
        self.assertIn('the same apart from the build stamp', out)
        self.assertEqual(run('--same', self.tested, self.changed)[0], 1)

    def test_a_missing_file_or_no_pe_file(self):
        self.assertEqual(run(self.folder / 'none.dll')[0], 2)
        self.assertEqual(run(self.write('text.dll', b'not a PE file'))[0], 2)


if __name__ == '__main__':
    unittest.main()
