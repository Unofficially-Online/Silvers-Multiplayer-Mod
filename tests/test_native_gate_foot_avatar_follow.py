"""How another player's stand-in figure follows its player (native_gate_foot_avatar_follow, a session default; MD cue
AvatarStep / AvatarFollow in tools/dev/native_gate_ui_replay.xml).

Static checks of the switch's path (probe -> core signal -> MD), of the decisions the cue makes on it, and a model of the
cue's per-step decision (the player walks 4 s, stops abruptly, stands 5 s; turns on the spot) with the switch on and off.
The model is the cue's arithmetic written again here (synthetic): it is not evidence of X4's NPC walk. Nothing here runs X4.
"""
from pathlib import Path
import math
import re
import sys
import unittest
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
sys.path.insert(0, str(DEV))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_gate_defaults as defaults  # noqa: E402
import test_native_gate_render_display as display  # noqa: E402

XML = (DEV / 'native_gate_ui_replay.xml').read_text(encoding='utf-8')


def cues():
    doc = ET.parse(DEV / 'native_gate_ui_replay.xml')
    avatar = next(c for c in doc.iter('cue') if c.get('name') == 'Avatar')
    subs = {c.get('name'): c for c in avatar.find('cues').findall('cue')}
    return avatar, subs


class FollowSwitchTests(unittest.TestCase):
    def test_the_switch_reaches_every_slots_figure(self):
        avatar, subs = cues()
        follow = subs['AvatarFollow']
        signal = follow.find('conditions/event_object_signalled')
        self.assertEqual((signal.get('object'), signal.get('param')), ('player.galaxy', "'x4lan_avatar_follow'"))
        self.assertEqual(follow.find('conditions/check_value').get('value'),
                         'event.param2 ge parent.$slot * 100 and event.param2 le parent.$slot * 100 + 46')
        start = {s.get('name'): s.get('exact') for s in avatar.find('actions').findall('set_value')}
        for name, value in (('$followok', 'false'), ('$leadsteps', '45'), ('$stillsteps', '2'), ('$drop', '1.5m'), ('$back', '0.5m')):
            self.assertEqual(start[name], value, name)   # off until the probe says otherwise: the walk as before
        text = ET.tostring(follow, encoding='unicode')
        self.assertIn('exact="1.67m"', text)                 # on: the feet on the floor
        self.assertIn('event.param2 - parent.$slot * 100 - 1', text)
        self.assertNotIn('$stillsteps', text)                # the signal is idempotent (a joiner's own signal changes nothing)
        core = (DEV / 'native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        self.assertIn("'x4lan_avatar_follow',k*100+(a.follow and a.follow+1 or 0)", core)
        self.assertLess(core.index("'x4lan_avatar_lift',"), core.index("'x4lan_avatar_follow',"))   # with the lift, once a session
        probe = (DEV / 'native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn('end)(cfg.native_gate_foot_avatar_follow),', probe)
        self.assertIn("if v==true then return 6 end", probe)

    def test_a_joiner_does_not_tell_again(self):
        """The lift, follow and room tell happens at one tick on every client, so a hot joiner or a rejoin's reloaded X4
        (which starts after it) makes no cue instances the session never made (late joins on 0.26.5.9 and the port line:
        AvatarLift / AvatarFollow / AvatarRoom shared runtime IDs at T+1, the runtime IDs part apart at T+2). A process
        that starts after the tell takes the walk states as they are; the switch false is the old per-process tell."""
        core = (DEV / 'native_gate_ui_replay_core.lua').read_text(encoding='utf-8')
        gate = 'if not a.lift_told and (a.tell_any or tick==a.first+p.slots*a.stagger+1) then'
        self.assertEqual(core.count(gate), 1)
        told = core[core.index(gate):core.index('if not a.walks then')]
        for signal in ("'x4lan_avatar_lift'", "'x4lan_avatar_follow'", "'x4lan_avatar_room'"):
            self.assertIn(signal, told)                      # every tell of the figures sits behind the one tick
        self.assertNotIn('if not a.lift_told then', core)
        walks = core[core.index('if not a.walks then'):core.index("'x4lan_avatar_walk'")]
        self.assertIn('if not a.tell_any and tick>a.first+p.slots*a.stagger+1 then', walks)
        self.assertIn('a.walks[k]=gate.pilot_foot_walking(k)==1', walks)
        probe = (DEV / 'native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn('tell_any=cfg.native_gate_join_avatar_tell==false,', probe)
        # a model of the tell over a session's ticks and a joiner's: exactly one tell, at the same tick, or none for the joiner
        first, slots, stagger = 91, 2, 1
        def tells(ticks, tell_any=False):
            done, out = False, []
            for tick in ticks:
                if tick > first + slots * stagger and not done and (tell_any or tick == first + slots * stagger + 1):
                    done = True
                    out.append(tick)
            return out
        self.assertEqual(tells(range(1, 400)), [first + slots * stagger + 1])
        self.assertEqual(tells(range(2805, 3000)), [])                     # a late joiner (R7r59l: T=2804)
        self.assertEqual(tells(range(2805, 3000), tell_any=True), [2805])  # the old way: the joiner's own extra tell

    def test_a_session_default_after_the_lift(self):
        entry = [e for e in defaults.TABLE['on'] if e[0] == 'native_gate_foot_avatar_follow']
        self.assertEqual(len(entry), 1)
        self.assertEqual((entry[0][1], entry[0][2]), ('true', ('native_gate_foot_avatars',)))
        order = [e[0] for e in defaults.TABLE['on']]
        self.assertEqual(order.index('native_gate_foot_avatar_follow'), order.index('native_gate_foot_avatar_lift') + 1)

    def test_option_values(self):
        def failures(value):
            config = display.RenderDisplayOptionTests.BASE + f'X4LAN_CONFIG.native_gate_foot_avatar_follow = {value}\n'
            return [f for f in display.options.check(config)[1] if 'foot_avatar_follow' in f['rule']]
        for value in ('true', 'false', "'off'", '0', '6', '15', '45'):
            self.assertEqual(failures(value), [], value)
        for value in ('46', "'on'", '-1', '2.5'):
            self.assertEqual(len(failures(value)), 1, value)


class FollowDecisionTests(unittest.TestCase):
    """What AvatarStep decides with the switch on, read from the cue."""

    def setUp(self):
        _, subs = cues()
        self.step = subs['AvatarStep']

    def branch(self, needle):
        return next(e for e in self.step.iter('do_elseif') if needle in e.get('value'))

    def test_a_stop_ends_the_walk_at_once(self):
        stop = self.branch('@parent.$followok and not parent.$settled')
        guard = stop.find('do_if')
        self.assertEqual(guard.get('value'), 'parent.$body.iswalking')
        self.assertEqual(guard.find('stop_actor_walk').get('actor'), 'parent.$body')
        asks = {s.get('name'): s.get('exact') for s in stop.findall('set_value')}
        self.assertEqual(asks['$ask'], '$off gt 0.7')        # one walk back only when it stands away from its place
        self.assertEqual(asks['parent.$settled'], 'true')
        # the stop branch comes before the old 'one last walk' and the walking decision is by the raw step motion
        branches = [e.get('value') for e in self.step.iter('do_elseif')]
        self.assertLess(branches.index('@parent.$followok and not parent.$settled'), branches.index('not parent.$settled and parent.$since ge 2'))
        self.assertIn('<do_if value="$dh * 30 lt 0.25">', XML)
        self.assertIn('<set_value name="$walking" exact="parent.$stillsteps lt 2"/>', XML)
        self.assertIn('<set_value name="$walking" exact="$speed gt 0.25"/>', XML)   # off: as before
        self.assertIn('<set_value name="$lead" exact="if @parent.$followok then parent.$leadsteps else 45"/>', XML)

    def test_a_turn_on_the_spot_places_and_never_walks(self):
        turn = self.branch('@parent.$followok and parent.$settled')
        self.assertIsNone(turn.find('.//start_actor_walk'))
        self.assertFalse(any(s.get('name') == '$ask' for s in turn.iter('set_value')))
        place = turn.find('add_actor_to_room')
        self.assertEqual((place.get('actor'), place.get('object'), place.get('triggeranimation')), ('parent.$body', 'player.room', 'false'))
        self.assertIn('$at.y - parent.$drop', place.find('position').get('y'))
        self.assertIn('parent.$back * sin($yaw)', place.find('position').get('x'))

    def test_inputs_are_simulation_state_only(self):
        text = ET.tostring(self.step, encoding='unicode')
        for word in ('render', 'camera', 'frame', 'realtime', 'player.age gt'):
            self.assertNotIn(word, text)


def model(path, follow, lead=6):
    """The cue's walk decision per step for a player path [(x, z, yaw)] (m, rad): the steps on which the figure's walk
    runs (asked and not yet stopped or arrived), and the asks. The NPC walk itself is modelled as: a walk runs from its
    ask until the body reaches the aim (at the pace asked) or a stop_actor_walk."""
    back, vx, vz, px, pz = 0.5, 0.0, 0.0, path[0][0], path[0][1]
    still, settled, since, askyaw = 2, True, 100, path[0][2]
    bx, bz = px - back * math.sin(path[0][2]), pz - back * math.cos(path[0][2])
    gx, gz, walk, walking_steps, asks, stops = bx, bz, None, [], 0, 0
    for i, (x, z, yaw) in enumerate(path):
        dh = math.hypot(x - px, z - pz)
        vx, vz = vx * 0.75 + (x - px) * 0.25, vz * 0.75 + (z - pz) * 0.25
        speed = math.hypot(vx, vz) * 30
        if follow:
            still = min(still + 1, 1000) if dh * 30 < 0.25 else 0
            walking = still < 2
        else:
            walking = speed > 0.25
        k = (lead if follow else 45) if walking else 0
        ax, az = x - back * math.sin(yaw) + vx * k, z - back * math.cos(yaw) + vz * k
        off = math.hypot(bx - (x - back * math.sin(yaw)), bz - (z - back * math.cos(yaw)))
        left = math.hypot(gx - bx, gz - bz)
        ask = False
        since += 1
        if walking:
            ask = (since >= 6 and left < 1.0) or (since >= 45 and math.hypot(ax - gx, az - gz) > 0.4)
            settled = False
        elif follow and not settled:
            if walk:
                walk, stops = None, stops + 1
            ask, settled, askyaw = off > 0.7, True, yaw
        elif not settled and since >= 2:
            ask, settled = True, True
        elif follow and settled and since >= 15 and abs(yaw - askyaw) > 0.6:
            bx, bz = x - back * math.sin(yaw), z - back * math.cos(yaw)
            askyaw, since, gx, gz = yaw, 0, bx, bz
        elif settled and since >= 15 and abs(yaw - askyaw) > 0.6:
            ask = True
        if ask:
            walk, gx, gz, askyaw, since, asks = (ax, az), ax, az, yaw, 0, asks + 1
        if walk:   # the NPC walks 4.4 m/s at most towards its aim
            d = math.hypot(walk[0] - bx, walk[1] - bz)
            stepm = 4.4 / 30
            if d <= stepm:
                bx, bz, walk = walk[0], walk[1], None
            else:
                bx, bz = bx + (walk[0] - bx) / d * stepm, bz + (walk[1] - bz) / d * stepm
        walking_steps.append(walk is not None)
        px, pz = x, z
    return walking_steps, asks, stops


class FollowModelTests(unittest.TestCase):
    """The owner's case in the model: 4 s walk at 4 m/s, an abrupt stop, 5 s standing; then a turn on the spot."""
    WALK = [(0.0, i * 4.0 / 30, 0.0) for i in range(120)] + [(0.0, 119 * 4.0 / 30, 0.0)] * 150
    TURN = [(0.0, 0.0, 0.0)] * 40 + [(0.0, 0.0, min(math.pi * 0.9, i * 0.1)) for i in range(60)] + [(0.0, 0.0, math.pi * 0.9)] * 60

    def after_stop(self, steps):
        return sum(steps[120:])

    def test_off_walks_on_after_the_stop(self):
        steps, _, _ = model(self.WALK, follow=False)
        self.assertGreater(self.after_stop(steps), 10)   # the 1.5 s lead and the late stop: it walks on

    def test_on_stops_within_three_steps(self):
        for lead in (0, 3, 6):
            steps, asks, stops = model(self.WALK, follow=True, lead=lead)
            self.assertLessEqual(self.after_stop(steps), 3, lead)
            self.assertFalse(any(steps[125:]), lead)

    def test_a_turn_on_the_spot_walks_only_when_off(self):
        off, _, _ = model(self.TURN, follow=False)
        on, asks, _ = model(self.TURN, follow=True)
        self.assertTrue(any(off))
        self.assertFalse(any(on))
        self.assertEqual(asks, 0)


class FigureStopScenarioTests(unittest.TestCase):
    """action_tests.py run figurestop: the plan, and the report from the cue's rows (synthetic log lines)."""

    def setUp(self):
        import action_tests
        self.A = action_tests

    def args(self, **kw):
        import types
        return types.SimpleNamespace(station=self.A.Elevator.STATION, interior='ship_gen_m_corvette_01_macro', max_after=6, **kw)

    def test_the_plan(self):
        plan = self.A.FigureStop.plan(self.args())
        chain = [e for e in plan[0] if e[1] == 'chain'][0][3]
        names = [s[0] for s in chain]
        for name in ('aboard', 'start', 'start_rest', 'walk', 'walk_rest', 'turn', 'turn_rest', 'wall', 'wall_rest'):
            self.assertIn(name, names)
        self.assertLess(names.index('turn'), names.index('wall'))      # the wall walk ends the chain: last
        self.assertEqual([e[3] for e in plan[1] if e[1] == 'chain'][0], [('idle', 'wait', 30)])
        self.assertIs(self.A.SCENARIOS['figurestop'], self.A.FigureStop)

    def report(self, rows_by_client):
        import contextlib
        import io
        import tempfile
        paths = []
        with tempfile.TemporaryDirectory() as d:
            for n, rows in enumerate(rows_by_client, 1):
                path = Path(d) / ('client%d.log' % n)
                path.write_text(''.join('[Scripts] 1.0 *** Context:md.X4LAN_UiReplay.AvatarStep<inst:1>: [X4LAN] %s\n' % r for r in rows), encoding='utf-8')
                paths.append(str(path))
            check, out = self.A.Checks(), io.StringIO()
            with contextlib.redirect_stdout(out):
                self.A.FigureStop.logs_report(check, paths, self.args())
        return check.failed, out.getvalue()

    def test_the_report(self):
        on = ['FOOT_AVATAR_FOLLOW slot=1 follow=true lead=6 drop=1.67 time=1',
              'FOOT_AVATAR_STOP slot=1 steps=200 stops=1 off=0.3 walk=false at=x body_at=y time=2',
              'FOOT_AVATAR_LEGS slot=1 steps=201 after=2 walking=false moved=false follow=true time=2',
              'FOOT_AVATAR_LEGS slot=1 steps=400 after=3 walking=false moved=false follow=true time=3',
              'FOOT_AVATAR_AT slot=1 room=0x1 at=x yaw=0 body_room=0x1 steps=420 time=4 follow=true still=9 stops=2 turns=1 walking=false']
        failed, out = self.report([on, on])
        self.assertEqual(failed, 0, out)
        self.assertIn('at most 3 steps', out)
        late = [r.replace('after=3 ', 'after=20 ') for r in on]
        failed, out = self.report([late, late])
        self.assertEqual(failed, 1, out)                          # the figure walked on: the legs check fails
        failed, out = self.report([on, late])
        self.assertGreaterEqual(failed, 1, out)                   # the clients' rows apart
        off = [r.replace('follow=true', 'follow=false').replace('after=3 ', 'after=20 ') for r in on]
        failed, out = self.report([off, off])
        self.assertEqual(failed, 0, out)
        self.assertIn('switch off', out)


if __name__ == '__main__':
    unittest.main()
