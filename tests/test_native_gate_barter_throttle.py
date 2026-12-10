"""tools/dev/native_gate_barter_throttle.xml (the 9 Dec sweep of local state): md/rml_barterwares.xml's transfer check reads
the ship's speed, not this PC's throttle input (player.input.flight.throttle). Read only: the diff's form, and with
X4LAN_GAMEDATA (the unpacked game data of X4 9.00) its application to the stock script by the gamestarts diff reader. Not
evidence of a live transfer (a barter mission with a throttle lever off zero on one PC is)."""
import os
import sys
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
sys.path.insert(0, str(DEV))
import native_gate_defaults as defaults  # noqa: E402
import native_gate_gamestarts as gamestarts  # noqa: E402

GAMEDATA = os.environ.get('X4LAN_GAMEDATA')
PATCH = DEV / 'native_gate_barter_throttle.xml'


class FormTests(unittest.TestCase):
    def test_it_is_the_stock_scripts_only_patch(self):
        diff = ET.parse(PATCH).getroot()
        self.assertEqual(defaults.MD_PATCHES['md/rml_barterwares.xml'], PATCH.name)
        self.assertEqual(list(defaults.MD_PATCHES.values()).count(PATCH.name), 1)
        self.assertEqual(diff.tag, 'diff')
        self.assertEqual([(e.tag, e.get('sel').endswith('/@exact'), e.text) for e in diff],
                         [('replace', True, '$From.speed != 0'), ('replace', True, '$To.speed != 0')])
        self.assertNotIn('player.input', ET.tostring(diff, encoding='unicode'))


@unittest.skipUnless(GAMEDATA, 'needs X4LAN_GAMEDATA (the unpacked game data of X4 9.00, read only)')
class ApplyTests(unittest.TestCase):
    def test_no_throttle_input_is_left(self):
        root = ET.parse(Path(GAMEDATA) / 'base/md/rml_barterwares.xml').getroot()
        before = [e.get('exact') for e in root.iter('set_value') if e.get('name') == '$Speed']
        self.assertEqual(sum('player.input' in v for v in before), 2)
        gamestarts.apply_diff(root, ET.parse(PATCH).getroot(), PATCH.name)
        after = [e.get('exact') for e in root.iter('set_value') if e.get('name') == '$Speed']
        self.assertEqual(sorted(after), sorted(['$From.speed != 0', '$From.speed', '$To.speed != 0', '$To.speed']))
        self.assertFalse(any('player.input' in v for e in root.iter() for v in e.attrib.values()))


if __name__ == '__main__':
    unittest.main()
