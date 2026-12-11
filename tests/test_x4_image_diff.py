"""tools/dev/x4_image_diff.py on a made-up executable (the process part needs a running X4)."""
import struct
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools/dev'))
import x4_image_diff as diff  # noqa: E402

BASE = 0x140000000


def executable():
    """.text at 0x1000, .rdata at 0x2000 (a relocated pointer at 0x2010), .data at 0x3000 (writable), .reloc at 0x4000."""
    data = bytearray(0x400+4*0x200)
    data[:2] = b'MZ'
    struct.pack_into('<I', data, 0x3c, 0x80)
    data[0x80:0x84] = b'PE\0\0'
    struct.pack_into('<HH', data, 0x84, 0x8664, 4)
    struct.pack_into('<H', data, 0x80+20, 240)
    struct.pack_into('<H', data, 0x98, 0x20b)
    struct.pack_into('<Q', data, 0x98+24, BASE)
    struct.pack_into('<II', data, 0x98+112+8*5, 0x4000, 12)
    struct.pack_into('<II', data, 0x98+112+8*12, 0x2100, 16)
    for i, (name, flags) in enumerate((('.text', 0x60000020), ('.rdata', 0x40000040), ('.data', 0xC0000040), ('.reloc', 0x42000040))):
        at = 0x98+240+40*i
        data[at:at+len(name)] = name.encode()
        struct.pack_into('<IIII', data, at+8, 0x200, 0x1000*(i+1), 0x200, 0x400+0x200*i)
        struct.pack_into('<I', data, at+36, flags)
        if name == '.reloc':
            struct.pack_into('<IIHH', data, 0x400+0x200*i, 0x2000, 12, 0xA010, 0)
    struct.pack_into('<Q', data, 0x600+0x10, BASE+0x1234)
    return bytes(data)


class ImageDiff(unittest.TestCase):
    def test_the_constant_sections_relocated(self):
        image = diff.Image(executable())
        self.assertEqual([s['name'] for s in image.constant()], ['.text', '.rdata'])
        at = image.expected(BASE)
        self.assertEqual(struct.unpack_from('<Q', at[0x2000], 0x10)[0], BASE+0x1234)
        moved = image.expected(0x7ff600000000)
        self.assertEqual(struct.unpack_from('<Q', moved[0x2000], 0x10)[0], 0x7ff600001234)
        self.assertEqual(at[0x1000], moved[0x1000])

    def test_neighbouring_bytes_are_one_range_and_the_import_table_is_left_out(self):
        want = bytes(0x2000)
        have = bytearray(want)
        for i, value in ((5, 1), (9, 2), (0x40, 3), (0xfff, 4), (0x1000, 5), (0x1100, 6)):
            have[i] = value
        self.assertEqual(diff.ranges(0x1000, want, want), [])
        self.assertEqual(diff.ranges(0x1000, want, have, (0x2100, 16)),
                         [[0x1005, '0'*10, '0100000002'], [0x1040, '00', '03'], [0x1fff, '0000', '0405']])
        with self.assertRaises(ValueError):
            diff.ranges(0, want, want[1:])

    def test_not_an_executable(self):
        with self.assertRaises(ValueError):
            diff.Image(b'MZ'+bytes(512))


if __name__ == '__main__':
    unittest.main()
