"""Reader motion (tools/dev/native_gate_bot_motion.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import bot


MOTION_WORLD = r'''
      C.GetComponentDetails=function(id,connection)
        if W.speed==nil then error('no details') end
        return {name='Ship',hull=100,shield=100,speed=W.speed,hasShield=true}
      end
      C.GetObjectPositionInSector=function(id)
        if W.pos==nil then error('no place') end
        return {x=W.pos[1],y=W.pos[2],z=W.pos[3],yaw=0,pitch=0,roll=0}
      end
      X4LAN_MISSION_BOT.rule{name='zz_show',order=1,when=function(ctx) return true end,
        act=function(ctx) return 'saw '..tostring(ctx.motion.autopilot)..' '..tostring(ctx.motion.speed) end}
'''


class MotionReaderTests(unittest.TestCase):
    def test_the_autopilot_speed_and_place_are_read_and_named_in_the_row(self):
        lua, g = bot(MOTION_WORLD, speed=312)
        lua.execute('AP=true; W.pos={12345.0,-400.0,55100.0}')
        row = lua.eval('reading(10)')
        self.assertIn('action=saw_true_312', row)
        self.assertIn('ap=1 speed=312 pos=12.3,-0.4,55.1', row)

    def test_what_x4_does_not_give_reads_as_a_dash(self):
        lua, g = bot(MOTION_WORLD, speed=None, pos=None)
        row = lua.eval('reading(10)')
        self.assertIn('ap=0 speed=- pos=-', row)
        self.assertNotIn('reader_error', row)

    def test_it_reads_only(self):
        # the same calls whether X4 gives the motion or not: the reader adds none of its own
        seen = []
        for speed, pos in ((0, 'W.pos={0.0,0.0,0.0}'), (None, 'W.pos=nil')):
            lua, g = bot(MOTION_WORLD, speed=speed)
            lua.execute(pos)
            lua.eval('reading(10)')
            seen.append(list(g.calls.values()))
        self.assertEqual(seen[0], seen[1])


if __name__ == '__main__':
    unittest.main()
