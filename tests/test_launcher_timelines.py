"""A player's own Timelines progress for the session (src/lockstep/launcher/timelines.py): read only, only the reward keys,
into that player's own client config. Synthetic profiles only: no real user file is read."""
import hashlib
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'src'))

from lockstep.launcher import lobby, timelines  # noqa: E402

USERDATA = '''<?xml version="1.0" encoding="UTF-8"?>
<root>
  <unlock_x4gamestart_trade>1</unlock_x4gamestart_trade>
  <scenario_race_1_best_rating>3</scenario_race_1_best_rating>
  <scenario_race_1_best_score>12345</scenario_race_1_best_score>
  <scenario_race_1b_best_rating>5</scenario_race_1b_best_rating>
  <scenario_dragonfyre_best_rating>5</scenario_dragonfyre_best_rating>
  <scenario_escort_1_best_rating>0</scenario_escort_1_best_rating>
  <scenario_m0_boss_battle_best_rating>250</scenario_m0_boss_battle_best_rating>
  <scenario_mining_1_best_rating>4</scenario_mining_1_best_rating>
  <scenario_tharkas_cascade_best_rating>two</scenario_tharkas_cascade_best_rating>
  <hub_a6s4_complete>17</hub_a6s4_complete>
  <hub_a5s4_complete>3</hub_a5s4_complete>
  <story_hq_signal_leak>1</story_hq_signal_leak>
</root>
'''


class Timelines(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.own = Path(self.tmp.name) / 'own'
        self.own.mkdir()
        (self.own / 'userdata.xml').write_text(USERDATA, encoding='utf-8')
        (self.own / 'config.xml').write_text('<root/>', encoding='utf-8')
        env = {k: v for k, v in os.environ.items() if not k.startswith('X4LS_')}
        self.env = mock.patch.dict(os.environ, env, clear=True)
        self.env.start()

    def tearDown(self):
        self.env.stop()
        self.tmp.cleanup()

    def test_only_the_reward_keys(self):
        got = timelines.read(self.own)
        # race_1b, mining_1, a score, an unparsable rating, a zero rating and the other hub step are not rewards
        self.assertEqual(got, {'hub_a6s4': 17, 'scenario_dragonfyre': 5, 'scenario_m0_boss_battle': timelines.RATING_MAX,
                               'scenario_race_1': 3})

    def test_wire_order_is_the_reward_table(self):
        self.assertEqual(len(timelines.KEYS), 12)
        self.assertEqual(len(set(timelines.KEYS)), 12)
        self.assertEqual(timelines.KEYS[-1], 'hub_a6s4')

    def test_config_line(self):
        line = timelines.config_line(timelines.read(self.own))
        self.assertEqual(line, 'X4LAN_CONFIG.native_gate_timelines_own = {ratings = {hub_a6s4 = 17, dragonfyre = 5, '
                               'm0_boss_battle = 99, race_1 = 3}}\n')
        self.assertEqual(timelines.config_line({}), '')

    def test_own_profile_is_only_read(self):
        def snapshot():
            return {p.name: (hashlib.sha256(p.read_bytes()).hexdigest(), p.stat().st_mtime_ns) for p in self.own.iterdir()}
        before = snapshot()
        os.environ['X4LS_OWN_PROFILE'] = str(self.own)
        rows = []
        line = timelines.own_line(rows.append)
        self.assertIn('race_1 = 3', line)
        self.assertEqual(snapshot(), before)
        self.assertEqual(rows, ['timelines: own Timelines progress hub_a6s4=17, dragonfyre=5, m0_boss_battle=99, race_1=3'])
        self.assertNotIn(str(self.own), rows[0])

    def test_switched_off_and_missing(self):
        os.environ['X4LS_OWN_PROFILE'] = str(self.own)
        os.environ['X4LS_TIMELINES'] = '0'
        self.assertEqual(timelines.own_line(), '')
        del os.environ['X4LS_TIMELINES']
        (self.own / 'userdata.xml').unlink()
        rows = []
        self.assertEqual(timelines.own_line(rows.append), '')
        self.assertEqual(rows, ['timelines: no Timelines rewards in the own profile'])

    def test_hostile_files(self):
        self.assertEqual(timelines.parse(b'<!DOCTYPE x [<!ENTITY a "1">]><root><scenario_race_1_best_rating>&a;'
                                         b'</scenario_race_1_best_rating></root>'), {})
        self.assertEqual(timelines.parse(b'not xml'), {})
        self.assertEqual(timelines.parse(b'<root>' + b' ' * (timelines.MAX_BYTES + 1) + b'</root>'), {})

    def test_lanes_read_no_own_profile(self):
        # a test client: X4LS_TEST_TIMELINES per slot, else the test own profile of X4LS_TEST_OWN_PROFILE, else nothing
        os.environ['X4LS_OWN_PROFILE'] = str(self.own)
        self.assertEqual(timelines.test_line(1), '')
        os.environ['X4LS_TEST_TIMELINES'] = '1=race_1:3,escort_1:1,bogus:4;2=dragonfyre:2,hub_a6s4:1'
        self.assertEqual(timelines.test_ratings(os.environ['X4LS_TEST_TIMELINES'], 1),
                         {'scenario_escort_1': 1, 'scenario_race_1': 3})
        self.assertEqual(timelines.test_line(2), 'X4LAN_CONFIG.native_gate_timelines_own = {ratings = {hub_a6s4 = 1, '
                                                  'dragonfyre = 2}}\n')
        self.assertEqual(timelines.test_line(3), '')
        del os.environ['X4LS_TEST_TIMELINES']
        os.environ['X4LS_TEST_OWN_PROFILE'] = f'2={self.own}'
        self.assertEqual(timelines.test_line(1), '')
        self.assertIn('race_1 = 3', timelines.test_line(2))

    def test_session_config_carries_the_line(self):
        with mock.patch.object(lobby.extension, 'config_text', return_value='X4LAN_CONFIG = {}\n'), \
                mock.patch.object(lobby.session, 'client_tail', return_value=''):
            text = lobby.session_config('overlay', ['a.lua'], 2, 47000, 't', 2, 45851, 1, '127.0.0.1', adaptive=False,
                                        chat_name='Ann', timelines=timelines.config_line({'scenario_race_2': 4}))
        self.assertTrue(text.endswith("native_gate_chat_name = 'Ann'\n"
                                      'X4LAN_CONFIG.native_gate_timelines_own = {ratings = {race_2 = 4}}\n'), text)


if __name__ == '__main__':
    unittest.main()
