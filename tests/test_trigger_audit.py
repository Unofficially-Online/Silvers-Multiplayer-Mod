"""tools/dev/trigger_audit.py and the action test 'triggers' read-out: synthetic rows and a synthetic inventory only (no X4)."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
import trigger_audit as ta  # noqa: E402
import action_tests  # noqa: E402

E = {1: '0x1a', 2: '0x2b', 3: '0x3c'}


def row(tree, bind, event, n, owner, player):
    return ('TRIG_AUDIT tree=%s bind=%s event=%s n=%d owner=%s player=%s on=x p=x p2=x sector=a time=2'
            % (tree, bind, event, n, owner, player))


def kind(name, family, ownership):
    return dict(kind=name, family=family, uses=sum(ownership.values()), files=1, scripts={'s': 1}, ownership=ownership)


class TriggerAuditTests(unittest.TestCase):
    def setUp(self):
        rows = ['TRIG_WHO tree=owned k=%d owner=%s player=%s sector=s time=1' % (k, E[k], E[k]) for k in (1, 2, 3)]
        rows.append('TRIG_WHO tree=owned k=102 owner=%s player=%s sector=s time=1' % (E[2], E[2]))   # a deeds ping, no slot
        for k in (1, 2, 3):
            rows.append(row('owned', 'player', 'event_player_boost_started', 1, E[k], E[k]))
            rows.append(row('global', 'player', 'event_player_boost_started', k, E[1], E[k]))
        rows.append(row('owned', 'player', 'event_player_attacked_object', 1, E[1], E[1]))
        rows.append(row('owned', 'entity', 'event_object_changed_zone', 1, E[2], E[1]))   # p2's mission, p1's frame
        rows.append('TRIG_POLL tree=owned owner=%s player=%s sector=a>b ship=c>c' % (E[2], E[2]))
        self.live = action_tests.Triggers.matrix(rows)
        self.live['players'] = [1, 2, 3]

    def test_matrix_slots(self):
        self.assertEqual(self.live['who'], {'1': E[1], '2': E[2], '3': E[3]})
        heard = self.live['heard']
        self.assertEqual(heard['owned']['player event_player_boost_started'], {'1': 1, '2': 1, '3': 1})
        self.assertEqual(heard['global']['player event_player_boost_started'], {'1': 1, '2': 2, '3': 3})
        self.assertEqual(heard['owned']['entity event_object_changed_zone'], {'2': 1})
        self.assertEqual(len(self.live['wrong_frame']), 1)

    def test_chains(self):
        # (c): the first poll row of each slot; the start rows and a later poll do not count
        rows = ['TRIG_CHAIN step=start k=2 starter=%s sector=a time=1' % E[2],
                'TRIG_CHAIN step=poll k=2 starter=%s object=%s player=%s sector=a time=2' % (E[2], E[1], E[1]),
                'TRIG_CHAIN step=poll k=2 starter=%s object=%s player=%s sector=a time=3' % (E[2], E[2], E[2]),
                'TRIG_CHAIN step=poll k=3 starter=%s object=%s player=%s sector=b time=2' % (E[3], E[3], E[3])]
        got = action_tests.Triggers.chains(rows)
        self.assertEqual(got, {2: dict(starter=E[2], object=E[1], player=E[1]), 3: dict(starter=E[3], object=E[3], player=E[3])})
        self.assertTrue(action_tests.Triggers.ROW.search('[X4LAN] ' + rows[0]))

    def test_verdicts(self):
        self.assertEqual(ta.verdict({'1': 1, '2': 1, '3': 1}, [1, 2, 3], 'owned'), 'works')
        self.assertEqual(ta.verdict({'1': 1}, [1, 2, 3], 'owned'), 'BROKEN p2,3')
        self.assertEqual(ta.verdict({'1': 1}, [1, 2, 3], 'global'), 'p1 only (not p2,3)')
        self.assertEqual(ta.verdict({'2': 4}, [1, 2, 3], 'global'), 'p2 only')
        self.assertEqual(ta.verdict({}, [1, 2, 3], 'owned'), 'not reached')

    def test_live_keys(self):
        self.assertEqual(ta.live_key('event_player_boost_started', 'player'), 'player event_player_boost_started')
        self.assertEqual(ta.live_key('event_object_changed_zone @player.entity', 'object'), 'entity event_object_changed_zone')
        self.assertIsNone(ta.live_key('filter player.zone', 'filter'))

    def test_table_columns(self):
        inv = dict(kinds=[kind('event_player_boost_started', 'player', {'owned': 2}),
                          kind('event_player_attacked_object', 'player', {'unowned': 1, 'out': 1}),
                          kind('poll player.sector', 'poll', {'owned': 1}),
                          kind('filter player.zone', 'filter', {'owned': 1})], uses=[])
        text, totals, handlers, records = ta.table(inv, [self.live])
        lines = text.splitlines()
        head = [c.strip() for c in lines[0].strip('|').split('|')]
        self.assertEqual(head[5:11], ['owned p1', 'owned p2', 'owned p3', 'unowned p1', 'unowned p2', 'unowned p3'])
        self.assertEqual(lines[1].count('---'), len(head))
        cells = {line.split('|')[1].strip(): [c.strip() for c in line.strip('|').split('|')] for line in lines[2:]}
        self.assertEqual(cells['event_player_boost_started'][5:11], ['1', '1', '1', '1', '2', '3'])
        self.assertEqual(cells['event_player_boost_started'][-1], 'works / any player')
        self.assertEqual(cells['event_player_attacked_object'][5:8], ['1', '-', '-'])
        self.assertTrue(cells['event_player_attacked_object'][-1].startswith('BROKEN p2,3'))
        self.assertEqual(cells['poll player.sector'][5:8], ['-', 'changed', '-'])
        self.assertEqual(cells['filter player.zone'][5:11], ['n/a'] * 6)
        self.assertTrue(all(len(c) == len(head) for c in cells.values()))
        by = {r['kind']: r for r in records}
        self.assertEqual(by['event_player_attacked_object']['inscope'], 1)


if __name__ == '__main__':
    unittest.main()
