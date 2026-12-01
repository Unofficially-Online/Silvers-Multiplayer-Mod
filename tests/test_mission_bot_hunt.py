"""Rule hunt (tools/dev/native_gate_bot_hunt.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import base, bot, calls


# Two Xenon ships in the player's sector (ids 4242 and 4343), hostile; another faction's ship (5151), not hostile.
HUNT_WORLD = r'''
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==4242 or n==4343 or n==5151 then return c=='ship' end
        return base_class(id,c)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local n=tonumber(b)
        if n==4242 then return W.d1 end
        if n==4343 then return W.d2 end
        if n==5151 then return 100.0 end
        return base_distance(a,b)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='isenemy' then return ids[id]=='4242' or ids[id]=='4343' end
        return base_data(id,a,b)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        if faction=='xenon' and W.xenon then return {make_id('4242'),make_id('4343')} end
        if faction=='argon' then return {make_id('5151')} end
        return {}
      end
'''


class HuntTests(unittest.TestCase):
    """native_gate_bot_hunt.lua: a fight objective without a target object picks the nearest hostile ship of the
    player's sector; without one the guidance flight answers."""

    def test_far_the_nearest_enemy_becomes_the_target_and_the_autopilot_flies_to_it(self):
        lua, g = bot(HUNT_WORLD, target=0, subtype='destroy', d1=12000.0, d2=30000.0, xenon=True)
        row = lua.eval('reading(10)')
        self.assertIn('action=hunt_4242_approach_12000', row)
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])     # the friendly ship nearer still is left alone
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242'])  # flying already: not asked again

    def test_near_it_closes_in_and_fires(self):
        lua, g = bot(HUNT_WORLD, target=0, subtype='destroy', d1=1500.0, d2=30000.0, xenon=True)
        row = lua.eval('reading(10)')
        self.assertRegex(row, r'action=hunt_4242_close_in_taps=1_fire')
        self.assertIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])

    def test_no_enemy_in_the_sector_leaves_it_to_the_guidance_flight(self):
        lua, g = bot(HUNT_WORLD, target=0, subtype='destroy', d1=1500.0, d2=30000.0, xenon=False)
        row = lua.eval('reading(10)')
        self.assertIn('action=guidance_autopilot', row)
        self.assertEqual(calls(g, 'target'), [])

    def test_a_mission_that_is_no_fight_is_not_hunted(self):
        lua, g = bot(HUNT_WORLD, target=0, subtype='drop', d1=1500.0, d2=30000.0, xenon=True)
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'target'), [])


if __name__ == '__main__':
    unittest.main()
