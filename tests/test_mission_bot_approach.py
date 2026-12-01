"""The built-in approach rule (tools/dev/native_gate_mission_bot.lua, order 300): an autopilot ask that never begins a
flight (X4 drops StartAutoPilot to a target it has no path to, e.g. in a sector the player does not know; live 24 Nov,
gm:GM_Scan:1) is a miss; after M.BOT_APPROACH_MISSES misses the mission's guidance (Shift+A) is flown, and the two ways
take turns. Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import bot, calls


# the target in another sector (no distance), and an autopilot that takes nothing
FAR_WORLD = r'''
      env.StartAutoPilot=function(t) note('autopilot:'..tostring(ids[t])) end
'''


class ApproachTests(unittest.TestCase):
    def world(self, extra=FAR_WORLD):
        lua, g = bot(extra, sector='s2', own_sector='s1', class_='ship')
        lua.execute('AP=false')
        return lua, g

    def actions(self, lua, ticks):
        out = []
        for tick in ticks:
            row = lua.eval('B.step(%d)' % tick)
            out.append(row.split('action=')[1].split(' ')[0] if row else None)
        return out

    def test_a_flight_that_never_begins_turns_to_the_guidance_and_back(self):
        lua, g = self.world()
        acts = self.actions(lua, range(10, 100, 10))
        self.assertEqual(acts[0], 'autopilot')
        # two asks that left the ship where it was: the third reading flies the guidance (Shift+A)
        self.assertIn('approach_guidance', acts)
        first_guidance = acts.index('approach_guidance')
        self.assertEqual(first_guidance, 2, acts)
        self.assertIn('toggle:false', calls(g, 'toggle'))
        # the guidance did not begin either (the mock's toggle sets AP, so clear it): back to the autopilot later
        self.assertGreaterEqual(len(calls(g, 'autopilot:')), 2)

    def test_the_guidance_flight_that_begins_is_followed(self):
        lua, g = self.world()
        acts = self.actions(lua, (10, 20, 30))
        self.assertEqual(acts[2], 'approach_guidance')
        # the mock's ToggleAutoPilot turns the autopilot on: the rule now only follows it, asking nothing more
        self.assertIn('action=approach_guidance_flying', lua.eval('B.step(40)'))
        self.assertIsNone(lua.eval('B.step(50)'), 'nothing new while the guidance flies')
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        self.assertEqual(len(calls(g, 'autopilot:')), 2)   # the two asks before the guidance, none after

    def test_an_autopilot_that_begins_is_never_switched(self):
        lua, g = bot('', sector='s2', own_sector='s1')
        acts = self.actions(lua, (10, 20, 30, 40))
        self.assertEqual(acts[0], 'autopilot')
        self.assertNotIn('approach_guidance', [a for a in acts if a])
        self.assertEqual(calls(g, 'toggle'), [])
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])


if __name__ == '__main__':
    unittest.main()
