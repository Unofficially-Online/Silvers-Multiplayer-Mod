"""tools/dev/native_gate_generic_offers.xml (#57): X4's generic missions manager counts its sector limit per player.
Read only: the diff's form, and with X4LAN_GAMEDATA (the unpacked game data of X4 9.00) its application to the stock
md/genericmissions.xml by the gamestarts diff reader. Not evidence of the game's own offers (mission_sweep.py offers is)."""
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
PATCH = DEV / 'native_gate_generic_offers.xml'
MANAGER = "/mdscript/cues/cue[@name='Manager']/cues"


class FormTests(unittest.TestCase):
    def test_it_is_the_stock_scripts_patch_with_our_lines_only(self):
        self.assertEqual(defaults.MD_PATCHES['md/genericmissions.xml'], PATCH.name)
        diff = ET.parse(PATCH).getroot()
        self.assertEqual(diff.tag, 'diff')
        self.assertEqual([(e.tag, e.get('sel'), e.get('pos')) for e in diff], [
            ('add', MANAGER + "/cue[@name='SelectMission']/actions", None),
            ('add', MANAGER + "/cue[@name='SelectMission']/cues/cue[@name='SelectMission_GM_Signal_Cue']/actions/do_elseif/do_if/append_to_list", 'after'),
            ('replace', MANAGER + "/cue[@name='EvaluateSectorMissions']/actions/do_all/do_if/do_if/@value", None)])
        # every line of ours is behind the session's player list: without the gate the stock behaviour
        self.assertEqual(diff[0][0].get('value'), 'global.$X4LAN_Players?')
        self.assertEqual(diff[1][0].get('value'), 'global.$X4LAN_Players? and @$X4LAN_Owner')
        self.assertTrue(diff[2].text.startswith('@$MissionCues.{$i}.$OfferObject.hascontext.{$Sector} and (not global.$X4LAN_Players? or '))
        self.assertIn('(@$MissionCues.{$i}.$X4LAN_Owner or @global.$X4LAN_Players.{1}) == player.entity', diff[2].text)

    @unittest.skipUnless(GAMEDATA, 'needs X4LAN_GAMEDATA (the unpacked game data of X4 9.00, read only)')
    def test_it_applies_to_the_stock_script(self):
        root = ET.parse(Path(GAMEDATA) / 'base/md/genericmissions.xml').getroot()
        stock = root.find(".//cue[@name='EvaluateSectorMissions']/actions/do_all/do_if/do_if").get('value')
        self.assertEqual(stock, '@$MissionCues.{$i}.$OfferObject.hascontext.{$Sector}')
        gamestarts.apply_diff(root, ET.parse(PATCH).getroot(), PATCH.name)
        count = root.find(".//cue[@name='EvaluateSectorMissions']/actions/do_all/do_if/do_if")
        self.assertTrue(count.get('value').startswith(stock + ' and '))
        self.assertEqual([c.tag for c in count], ['set_value', 'do_if'])     # the stock count and its limit check, as they were
        select = root.find(".//cue[@name='SelectMission']/actions")
        self.assertEqual([(c.tag, c.get('value')) for c in select][-1], ('do_if', 'global.$X4LAN_Players?'))
        tracked = root.find(".//cue[@name='SelectMission_GM_Signal_Cue']/actions/do_elseif/do_if")
        self.assertEqual([c.tag for c in tracked], ['set_value', 'debug_text', 'append_to_list', 'do_if'])


if __name__ == '__main__':
    unittest.main()
