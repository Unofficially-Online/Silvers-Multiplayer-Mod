"""tools/dev/story_offer_check.py: the Terran story's offer after the cadet mission, per slot, from a save (synthetic
saves only: the save shapes of rk24's run 20261201-190132, the stall and the fixed forms)."""
import gzip
import io
from pathlib import Path
import sys
import tempfile
import unittest
from contextlib import redirect_stdout

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import story_offer_check as check  # noqa: E402


def save(slot2, licences2=''):
    """A save's lines: slot 1's stock script before the activation, slot 2's copy in the given states."""
    def script(sid, name, states):
        rows = [f'<script id="{sid}" name="{name}">', '<cue id="1" name="Start" state="complete">']
        rows += [f'<cue id="{10 + i}" name="{c}"' + (f' state="{s}"' if s else '') + ('/>' if c != 'Offer_Management' else '>')
                 for i, (c, s) in enumerate(states.items())]
        return rows + ['</cue>', '</cue>', '</script>']
    lic = (f'<licence type="outercore_access" factions="{licences2}"/>' if licences2 else '')
    rows = ['<savegame>', '<factions>',
            '<faction id="player">', '<licences>', '<licence type="outercore_access" factions="terran"/>', '</licences>', '</faction>',
            '<faction id="x4lan_player2">', '<licences>', '<licence type="generaluseship" factions="argon"/>', lic, '</licences>',
            '</faction>', '<faction id="x4lan_player12"/>', '</factions>', '<md>']
    rows += script(274, 'Story_Yaki', {'Activate_Story': 'waiting', 'Offer_Management': 'waiting', 'Create_Mission_Offer': ''})
    rows += script(275, 'Story_Yaki_P2', slot2)
    return '\n'.join(rows + ['</md>', '</savegame>']) + '\n'


STALLED = {'Activate_Story': 'cancelled', 'Offer_Management': 'complete', 'Mission_Offer_Terran_Cadet_Shortcut': 'cancelled',
           'Create_Mission_Offer': 'waiting', 'Ch1_Escort': 'waiting'}


class StoryOfferCheck(unittest.TestCase):
    def run_main(self, text, *want):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / 's.xml.gz'
            with gzip.open(path, 'wt', encoding='utf-8') as f:
                f.write(text)
            out = io.StringIO()
            with redirect_stdout(out):
                code = check.main([str(path)] + [f'--want={w}' for w in want])
        return code, out.getvalue()

    def test_rk24_stall_is_named_with_the_missing_licence(self):
        code, out = self.run_main(save(STALLED), '2=offered')
        self.assertEqual(code, 1)
        self.assertIn('slot 1: not_activated terran_licences=outercore_access', out)
        self.assertIn('slot 2: stalled (want offered) terran_licences=- ', out)
        self.assertIn('Mission_Offer_Terran_Cadet_Shortcut=cancelled', out)

    def test_pending_and_offered(self):
        pending = dict(STALLED, Mission_Offer_Terran_Cadet_Shortcut='active')
        code, out = self.run_main(save(pending, 'terran'), '2=pending', '1=not_activated')
        self.assertEqual(code, 0, out)
        self.assertIn('slot 2: pending terran_licences=outercore_access', out)
        offered = dict(STALLED, Mission_Offer_Terran_Cadet_Shortcut='complete', Create_Mission_Offer='complete')
        self.assertEqual(self.run_main(save(offered, 'terran'), '2=offered')[0], 0)
        self.assertEqual(check.verdict({'Offer_Management': 'complete', 'Ch1_Escort': 'active'}), 'offered')

    def test_a_slot_without_its_script_fails(self):
        code, out = self.run_main(save(STALLED), '3=offered')
        self.assertEqual(code, 1)
        self.assertIn('slot 3: no Terran story script in the save', out)


if __name__ == '__main__':
    unittest.main()
