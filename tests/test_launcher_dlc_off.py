"""X4LS_DLC_OFF: DLCs a player leaves out of every view and profile (game.NOT_IN_VIEWS), synthetic installation only."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

SRC = Path(__file__).resolve().parents[1] / 'src'

PROBE = r'''
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from lockstep.launcher import game, gamedata, profile
root = Path(sys.argv[2])
print(','.join(sorted(game.NOT_IN_VIEWS)))
print(','.join(sorted(game.installed_dlcs(root))))
print(','.join(sorted({ext for ext, cat in gamedata.catalogs(root)})))
print(profile.content_xml(['ego_dlc_boron', 'ego_dlc_mini_01']))
'''


def run(env_value, root):
    env = dict(os.environ)
    env.pop('X4LS_DLC_OFF', None)
    if env_value is not None:
        env['X4LS_DLC_OFF'] = env_value
    out = subprocess.run([sys.executable, '-c', PROBE, str(SRC), str(root)], env=env, capture_output=True, text=True,
                         check=True).stdout.splitlines()
    return out[0].split(','), out[1].split(','), chr(10).join(out[3:]), out[2].split(',')


class DlcOff(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        for name in ('ego_dlc_boron', 'ego_dlc_mini_01', 'ego_dlc_mini_02', 'ego_dlc_ventures'):
            folder = self.root / 'extensions' / name
            folder.mkdir(parents=True)
            (folder / 'content.xml').write_text(f'<content id="{name}" version="900"></content>')
            for stem in ('ext_01', 'subst_01'):
                (folder / f'{stem}.cat').write_text('')
                (folder / f'{stem}.dat').write_text('')
        (self.root / '01.cat').write_text('')
        (self.root / '01.dat').write_text('')

    def tearDown(self):
        self.tmp.cleanup()

    def test_unset_leaves_only_ventures_out(self):
        off, installed, _, cats = run(None, self.root)
        self.assertEqual(off, ['ego_dlc_ventures'])
        self.assertEqual(installed, ['ego_dlc_boron', 'ego_dlc_mini_01', 'ego_dlc_mini_02'])
        self.assertEqual(cats, ['base', 'ego_dlc_boron', 'ego_dlc_mini_01', 'ego_dlc_mini_02'])   # Ventures: never game data

    def test_named_packs_are_left_out_and_switched_off(self):
        off, installed, content, cats = run(' ego_dlc_mini_01, ego_dlc_mini_02 ,not_a_dlc', self.root)
        # the installation's catalogs then match a view's (no flip-flop of the game data cache between the two, 3 Dec 2026)
        self.assertEqual(cats, ['base', 'ego_dlc_boron'])
        self.assertEqual(off, ['ego_dlc_mini_01', 'ego_dlc_mini_02', 'ego_dlc_ventures'])   # only ego_dlc_* names count
        self.assertEqual(installed, ['ego_dlc_boron'])
        self.assertIn('<extension id="ego_dlc_mini_01" enabled="false" />', content)
        self.assertNotIn('<extension id="ego_dlc_mini_01" enabled="true" />', content)
        self.assertIn('<extension id="ego_dlc_boron" enabled="true" />', content)


if __name__ == '__main__':
    unittest.main()
