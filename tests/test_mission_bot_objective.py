"""Reader objective (tools/dev/native_gate_bot_objective.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import bot


OBJECTIVE_WORLD = r'''
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=W.step,numBriefingObjectives=W.steps} end
      C.GetMissionObjectiveStep3=function(m,i) if i==W.step then return {actiontext=W.action} end;return {actiontext=nil} end
      X4LAN_MISSION_BOT.rule{name='zz_show',order=1,when=function(ctx) return true end,
        act=function(ctx) return 'saw '..ctx.objective_type..' '..ctx.objective_step..' '..ctx.objective_action_text end}
'''


class ObjectiveReaderTests(unittest.TestCase):
    def test_the_active_objective_is_read_for_the_rules_and_named_in_the_row(self):
        lua, g = bot(OBJECTIVE_WORLD, objtype='talkto', step=2, steps=3, action='Talk')
        row = lua.eval('reading(10)')
        self.assertIn('action=saw_talkto_2_Talk', row)
        self.assertIn('objtype=talkto step=2/3', row)

    def test_nothing_named_reads_as_empty(self):
        lua, g = bot(OBJECTIVE_WORLD, objtype=None, step=0, steps=0, action=None)
        row = lua.eval('reading(10)')
        self.assertIn('objtype=- step=0/0', row)
        self.assertNotIn('reader_error', row)


if __name__ == '__main__':
    unittest.main()
