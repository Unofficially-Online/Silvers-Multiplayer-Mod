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
        texts = {part: (ENGINE / part).read_text(encoding='utf-8') for part in parts}
        for part in parts:
            # the umbrella's own include is gone; a part's include of a sibling (the generated rust.h's of types.h) stays
            siblings = sum(INCLUDE.findall(t).count(part) for p, t in texts.items() if p != part)
            self.assertEqual(INCLUDE.findall(text).count(part), siblings, part)
            self.assertIn(texts[part].strip(), text)
        self.assertIn('#include "determinism/attention/view_cameras.h"', text)   # another module stays an include

    def test_a_second_umbrella_reads_in_place_with_the_modules_parts(self):
        for umbrella, second in (('players/input/pilot_inputs.h', 'players/input/pilot_inputs_kept.h'),
                                 ('presentation/ui/replay/ui_replay.h', 'presentation/ui/replay/ui_replay_parts.h')):
            with self.subTest(umbrella):
                parts = [p for p in INCLUDE.findall((ENGINE / second).read_text(encoding='utf-8'))
                         if p.startswith(umbrella[:-2] + '/')]
                self.assertTrue(parts)
                text = module(ENGINE / umbrella)
                self.assertNotIn(f'#include "{second}"', text)
                for part in parts:   # (a part's own include of a sibling part stays an include)
                    self.assertIn((ENGINE / part).read_text(encoding='utf-8').strip(), text)

    def test_a_module_without_parts_reads_as_its_file(self):
        schema = ENGINE / 'core/seed_core/types.h'
        self.assertEqual(module(schema), schema.read_text(encoding='utf-8', errors='replace'))

    def test_lua_also_puts_the_lua_files_in_place(self):
        text = module(ENGINE / 'core/gate.c', lua=True)
        self.assertFalse([p for p in INCLUDE.findall(text) if '/lua/' in '/' + p or p.endswith('_lua.h')])


if __name__ == '__main__':
    unittest.main()
