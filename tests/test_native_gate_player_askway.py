"""tools/dev/native_gate_player_askway.xml: a way asked of a person is its asker's own course. Read only: the diff's form,
the probe's handler, and with X4LAN_GAMEDATA (the unpacked game data of X4 9.00) its application to the stock
md/conversations.xml by the gamestarts diff reader. Not evidence of the game's own guidance (a live run is)."""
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
PATCH = DEV / 'native_gate_player_askway.xml'


class FormTests(unittest.TestCase):
    def setUp(self):
        self.diff = ET.parse(PATCH).getroot()

    def test_it_is_the_stock_scripts_patch(self):
        self.assertEqual(defaults.MD_PATCHES['md/conversations.xml'], PATCH.name)

    def test_each_line_raises_the_askers_event_or_keeps_the_stock_one(self):
        replaces = self.diff.findall('replace')
        self.assertEqual(len(replaces), 2)
        for r in replaces:
            raised = r.find('do_if/raise_lua_event')
            self.assertIn("'X4LAN_AskWay%s'.[global.$X4LAN_Players.indexof.{player.entity}]", raised.get('name'))
            self.assertEqual(r.find('do_if').get('value'), '@global.$X4LAN_Players.indexof.{player.entity} gt 0')
            stock = r.find('do_else/signal_cue_instantly')
            self.assertEqual(stock.get('cue'), 'md.Guidance.NewTarget')

    def test_the_probe_sets_the_course_on_the_askers_client_only(self):
        probe = (DEV / 'native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn("RegisterEvent('X4LAN_AskWay'..tostring(slot),", probe)
        self.assertIn('ffi.C.SetGuidance(ConvertIDTo64Bit(target),', probe)

    @unittest.skipUnless(GAMEDATA, 'X4LAN_GAMEDATA: the unpacked game data')
    def test_it_applies_to_the_stock_script(self):
        root = ET.parse(Path(GAMEDATA) / 'base/md/conversations.xml').getroot()
        gamestarts.apply_diff(root, self.diff, PATCH.name)
        handler = root.find(".//cue[@name='AskForWayFinishedHandler']/actions/do_if")
        self.assertEqual([c.tag for c in handler], ['do_if', 'do_else'])
        raised = [e for e in root.iter('raise_lua_event') if 'X4LAN_AskWay' in (e.get('name') or '')]
        self.assertEqual(len(raised), 2)
        self.assertEqual(sum(1 for e in root.iter('signal_cue_instantly') if e.get('cue') == 'md.Guidance.NewTarget'), 2)


if __name__ == '__main__':
    unittest.main()
