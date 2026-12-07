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

    def test_cover(self):
        # the coverage part: every slot's chain, its plan (the warps canonical in every client's plan) and its rows
        a = type('A', (), {'part': 'cover'})()
        chain = action_tests.Triggers.cover(3)
        names = [s[0] for s in chain]
        for step in ('accept', 'kill', 'fire', 'leak', 'scan', 'dock', 'buy', 'bought', 'undock', 'abort'):
            self.assertIn(step, names)
        self.assertEqual(dict((s[0], s) for s in chain)['kill'][3], 403)
        self.assertEqual(dict((s[0], s) for s in chain)['leak'][3], 503)
        plans = action_tests.Triggers.plan(a)
        self.assertEqual(len(plans), len(action_tests.PLAYERS))
        warps = [e for e in plans[0] if e[1] == 'sector_warp']
        self.assertEqual(sorted(e[2] for e in warps), sorted(action_tests.PLAYERS))
        self.assertTrue(all(p[:-1] == plans[0][:-1] for p in plans))
        self.assertEqual(len({action_tests.Triggers.COVER[k][0] for k in (1, 2, 3)}), 3)
        self.assertGreater(action_tests.Triggers.cover_ticks(chain, worst=True), action_tests.Triggers.cover_ticks(chain))
        self.assertLessEqual(action_tests.Triggers.length(a), 12)
        rows = ['TRIG_COVER step=kill k=2 player=%s ship=[0x9] made=9 sector=s time=4' % E[2],
                'TRIG_COVER step=leak k=2 player=%s ship=[0x9] station=[0x5] leak=[0x7] distance=40 sector=s time=5' % E[2]]
        got = action_tests.Triggers.cover_rows(rows)
        self.assertEqual(got[('kill', 2)]['made'], '9')
        self.assertEqual(got[('leak', 2)]['leak'], '[0x7]')
        self.assertTrue(action_tests.Triggers.ROW.search('[X4LAN] ' + rows[1]))
        md = ''.join(ta.md_block('global', ''))
        self.assertIn('<cue name="TrigC_Kill"', md)
        self.assertIn('<cue name="TrigC_Leak"', md)
        self.assertIn('ware.research_mod_weapon_mk1', md)

    def test_sit_down(self):
        # the seat's menu twice with getup's op, the key without it; the choice follows the core's text
        menu = action_tests.Triggers.sit_down(True)
        self.assertEqual([s[0] for s in menu], ['sit', 'sit_wait', 'sit2', 'sit2_wait'])
        self.assertEqual([s[2] for s in menu if s[1] == 'op'], ['seat_menu', 'seat_menu'])
        self.assertEqual(action_tests.Triggers.sit_down(False)[0], ('sit', 'op', 'input', 'action', action_tests.Triggers.GET_UP, 0))
        core = (action_tests.ROOT / 'tools/dev/native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        self.assertEqual(action_tests.Triggers.sit_down(), action_tests.Triggers.sit_down("op=='seat_menu'" in core))

    def test_objects(self):
        # (a): a row of the tree nobody owns on player.entity whose event.object is player 1's for player 2's frame
        rows = [row('global', 'entity', 'event_object_changed_sector', 1, E[1], E[2]).replace('on=x', 'on=%s' % E[1]),
                row('global', 'entity', 'event_object_signalled', 1, E[1], E[3]).replace('on=x', 'on=%s' % E[3]),
                row('owned', 'entity', 'event_object_signalled', 1, E[2], E[2])]
        self.assertEqual(action_tests.Triggers.objects(rows), rows[:1])
        self.assertIn('entity event_object_signalled', action_tests.Triggers.KINDS)

    def test_ends_groups(self):
        # (b): the matrix keys the report's checks read
        rows = ['TRIG_WHO tree=owned k=%d owner=%s player=%s sector=s time=1' % (k, E[k], E[k]) for k in (1, 2, 3)]
        rows += ['TRIG_AUDIT tree=global bind=conversation event=event_conversation_finished owner=none player=%s n=1 time=2' % E[k] for k in (1, 2, 3)]
        rows += ['TRIG_AUDIT tree=owned bind=group:PlayerShipsGroup event=event_object_signalled owner=%s player=%s n=1 time=3' % (E[2], E[2]),
                 'TRIG_AUDIT tree=global bind=group:PlayerShipsGroup event=event_object_signalled owner=none player=%s n=1 time=3' % E[2]]
        heard = action_tests.Triggers.matrix(rows)['heard']
        self.assertEqual(sorted(heard['global']['conversation event_conversation_finished']), ['1', '2', '3'])
        self.assertEqual(heard['owned']['group:PlayerShipsGroup event_object_signalled'], {'2': 1})
        self.assertEqual(heard['global']['group:PlayerShipsGroup event_object_signalled'], {'2': 1})

    def test_notices(self):
        # (d): the matrix keys the cover report's 'notices' check reads, per tree and frame player
        rows = ['TRIG_WHO tree=owned k=%d owner=%s player=%s sector=s time=1' % (k, E[k], E[k]) for k in (1, 2, 3)]
        rows += ['TRIG_AUDIT tree=%s bind=player event=event_player_trade_completed owner=%s player=%s n=1 time=2' % (
            tree, E[k] if tree == 'owned' else 'none', E[k]) for tree in ('owned', 'global') for k in (1, 2, 3)]
        heard = action_tests.Triggers.matrix(rows)['heard']
        for tree in ('owned', 'global'):
            self.assertEqual(sorted(heard[tree]['player event_player_trade_completed']), ['1', '2', '3'])
        self.assertIn('player event_player_trade_completed', action_tests.Triggers.NOTICES)

    def test_groups_per_object(self):
        # (b) judged per event object: player 3's own mission hears player 2's ship dock through the shared group; the
        # tree nobody owns must hear it in player 2's frame, not player 3's
        ships = ['TRIG_COVER step=kill k=%d player=%s ship=0x5%d made=9 sector=s time=1' % (k, E[k], k) for k in (1, 2, 3)]
        who = ['TRIG_WHO tree=owned k=%d owner=%s player=%s sector=s time=1' % (k, E[k], E[k]) for k in (1, 2, 3)]
        row = 'TRIG_AUDIT tree=%s bind=group:PlayerShipsGroup event=event_object_docked n=1 owner=%s player=%s on=%s p=x p2=y sector=s time=2'
        owned = [row % ('owned', E[3], E[3], '0x52'), row % ('owned', E[2], E[2], '0x52')]
        good = action_tests.Triggers.groups_verdict(action_tests.Triggers.matrix(ships + who + owned + [row % ('global', 'none', E[2], '0x52')]))
        self.assertTrue(good[0], good[1])
        bad = action_tests.Triggers.groups_verdict(action_tests.Triggers.matrix(ships + who + owned + [row % ('global', 'none', E[1], '0x52')]))
        self.assertFalse(bad[0]);self.assertIn('about p2 in p1', bad[1])
        self.assertIsNone(action_tests.Triggers.groups_verdict(action_tests.Triggers.matrix(who + owned)))

    def test_cover_places(self):
        # --cover-places 2,1,3: player 1 starts at player 2's place and docks at its station; default: slot k at place k
        T = action_tests.Triggers
        try:
            T.PLACES = None
            self.assertEqual([T.place(k) for k in (1, 2, 3)], [1, 2, 3])
            T.PLACES = (2, 1, 3)
            self.assertEqual([T.place(k) for k in (1, 2, 3)], [2, 1, 3])
            dock = [s for s in T.cover(1) if s[0] == 'dock'][0]
            self.assertEqual(dock[4], T.COVER[2][4])
        finally:
            T.PLACES = None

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
