"""tests/native_text.py's module(): a module's text with its own parts in place, for tests that read sources."""
import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from native_text import ENGINE, module  # noqa: E402

INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)


class ModuleTests(unittest.TestCase):
    def test_an_umbrella_in_its_own_folder_reads_with_its_parts(self):
        umbrella = ENGINE / 'determinism/attention/view_points/view_points.h'
        own = umbrella.read_text(encoding='utf-8')
        parts = [p for p in INCLUDE.findall(own) if p.startswith('determinism/attention/view_points/')]
        self.assertTrue(parts)
        text = module(umbrella)
        for part in parts:
            self.assertNotIn(f'#include "{part}"', text)
            self.assertIn((ENGINE / part).read_text(encoding='utf-8').strip(), text)
        self.assertIn('#include "determinism/attention/view_cameras.h"', text)   # another module stays an include

    def test_a_module_without_parts_reads_as_its_file(self):
        schema = ENGINE / 'core/seed_core/types.h'
        self.assertEqual(module(schema), schema.read_text(encoding='utf-8', errors='replace'))

    def test_lua_also_puts_the_lua_files_in_place(self):
        text = module(ENGINE / 'core/gate.c', lua=True)
        self.assertFalse([p for p in INCLUDE.findall(text) if '/lua/' in '/' + p or p.endswith('_lua.h')])


if __name__ == '__main__':
    unittest.main()
