"""Rule cutscene (tools/dev/native_gate_bot_cutscene.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import base, bot, calls


# X4's full-screen cutscene flag, set by the test (W.cutscene); the harness notes every input a person could make.
CUTSCENE_WORLD = r'''
      C.IsFullscreenCutsceneActive=function() return W.cutscene==true end
'''

# Inputs the bot must not make while a scene plays. Letting go is allowed: aim:0:0 (the guns stop) and key:<id>:0 (a
# throttle tap ends by itself M.BOT_TAP ticks after it began).
INPUTS = ('toggle', 'autopilot', 'target', 'activity', 'dock', 'undock', 'key', 'talk', 'choose',
          'cancel', 'trade', 'signal', 'Launch', 'aim:2', 'scan_start')


def inputs(g):
    made = [c for c in base.values(g.calls) if c.startswith(INPUTS)]
    return [c for c in made if not (c.startswith('key:') and c.endswith(':0'))]


class CutsceneTests(unittest.TestCase):
    """native_gate_bot_cutscene.lua: while a full-screen cutscene plays the bot waits and makes no input; afterwards
    the other rules answer again."""

    def test_during_a_scene_far_from_the_target_no_autopilot_is_started(self):
        lua, g = bot(CUTSCENE_WORLD, cutscene=True)
        row = lua.eval('reading(10)')
        self.assertIn('action=cutscene_wait', row)
        self.assertEqual(inputs(g), [])
        self.assertIn('active:900ULL', base.values(g.calls))          # the mission still became the active one

    def test_the_guidance_flight_is_not_asked_again_while_the_scene_holds_the_ship(self):
        # A destroy objective without a target: the place rule flies by the guidance and asks it 'again' every
        # M.BOT_GUIDANCE_AGAIN readings (story_boron_prelude: the scene's MD stops the autopilot, the toggle would
        # start it again).
        lua, g = bot(CUTSCENE_WORLD, target=0, cutscene=False)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        lua.execute('AP=false')                                       # the scene's MD stopped the autopilot
        before = inputs(g)
        g.W.cutscene = True
        self.assertIn('action=cutscene_wait', lua.eval('reading(20)'))  # rows: once, then every tenth reading
        for tick in range(30, 200, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])        # only the first one, before the scene
        self.assertEqual(inputs(g), before)                           # no input at all while the scene plays

    def test_the_guidance_flight_asks_again_without_the_scene(self):
        # The control case of the test above: the same readings with no scene do toggle the guidance again, so the
        # test above sees the rule's hold, not a world that never asks.
        lua, g = bot(CUTSCENE_WORLD, target=0, cutscene=False)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        lua.execute('AP=false')
        for tick in range(20, 200, 10):
            lua.eval('reading(%d)' % tick)
        self.assertGreater(len(calls(g, 'toggle')), 1)

    def test_a_deploy_makes_no_launch_and_no_stock_cheat_while_the_scene_plays(self):
        # A drop objective: once the guidance autopilot is off the place rule would stock and launch the deployables.
        lua, g = bot(CUTSCENE_WORLD, target=0, subtype='drop', cutscene=False)
        lua.eval('reading(10)')
        lua.execute('AP=false')                                       # the scene's MD stopped the autopilot
        launches = calls(g, 'Launch')
        stock = calls(g, 'ui:Stock')
        g.W.cutscene = True
        for tick in range(20, 200, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'Launch'), launches)
        self.assertEqual(calls(g, 'ui:Stock'), stock)

    def test_guns_that_fire_are_let_go_once_and_nothing_is_pressed(self):
        lua, g = bot(CUTSCENE_WORLD, dist=800.0, cutscene=False)
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')
        before = len(inputs(g))
        g.W.cutscene = True
        self.assertIn('action=cutscene_wait', lua.eval('reading(20)'))
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'aim:0'), ['aim:0:0'])
        self.assertEqual(len(inputs(g)), before)                    # no target, key or autopilot call in the scene

    def test_after_the_scene_one_more_reading_waits_then_the_rules_answer_again(self):
        lua, g = bot(CUTSCENE_WORLD, cutscene=True)
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        lua.eval('reading(30)')
        g.W.cutscene = False
        row = lua.eval('reading(40)')
        self.assertIn('action=cutscene_ended_readings=3', row)
        self.assertEqual(inputs(g), [])
        self.assertIn('action=autopilot', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_long_scene_is_still_waited_out_and_the_row_says_so(self):
        lua, g = bot(CUTSCENE_WORLD, cutscene=True)
        lua.execute('X4LAN_MISSION_BOT.BOT_CUTSCENE_LONG=2')
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        self.assertIn('action=cutscene_wait_long', lua.eval('reading(30)'))
        self.assertEqual(inputs(g), [])

    def test_on_foot_without_a_ship_it_waits_too(self):
        lua, g = bot(CUTSCENE_WORLD + "\n      C.GetPlayerOccupiedShipID=function() return 0ULL end", cutscene=True)
        self.assertIn('action=cutscene_wait', lua.eval('reading(10)'))

    def test_without_a_scene_the_rule_stands_aside(self):
        lua, g = bot(CUTSCENE_WORLD, cutscene=False)
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot', row)
        self.assertNotIn('cutscene', row)

    def test_an_unreadable_flag_reads_as_no_scene(self):
        lua, g = bot("C.IsFullscreenCutsceneActive=function() error('no export') end")
        self.assertIn('action=autopilot', lua.eval('reading(10)'))

    def test_it_is_asked_before_every_other_rule(self):
        lua, g = bot(CUTSCENE_WORLD)
        orders = lua.eval('''(function()
          local list=X4LAN_MISSION_BOT.ordered()
          return list[1].name..' '..list[1].order
        end)()''')
        self.assertEqual(orders, 'cutscene 0')


if __name__ == '__main__':
    unittest.main()
