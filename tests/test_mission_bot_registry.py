"""The mission bot's readers (X4LAN_MISSION_BOT.reader, tools/dev/native_gate_mission_bot.lua): they add ctx fields
before the rules are asked, in order; one that raises is named in the row and skipped. Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import bot, calls


READERS = r'''
      X4LAN_MISSION_BOT.reader{name='zz_second',order=20,read=function(ctx) ctx.zz_second=(ctx.zz_first or '')..'+second' end}
      X4LAN_MISSION_BOT.reader{name='zz_first',order=10,read=function(ctx) ctx.zz_first='first' end}
      X4LAN_MISSION_BOT.reader{name='zz_broken',order=15,read=function(ctx) error('boom') end}
      X4LAN_MISSION_BOT.rule{name='zz_reads',order=1,when=function(ctx) return ctx.zz_second~=nil end,
        act=function(ctx) return 'saw '..ctx.zz_second end}
'''


class ReaderTests(unittest.TestCase):
    def test_readers_run_in_order_before_the_rules_and_a_broken_one_is_named(self):
        lua, g = bot(READERS)
        row = lua.eval('reading(10)')
        self.assertIn('action=saw_first+second', row)
        self.assertIn('reader_error=zz_broken', row)

    def test_a_reader_of_the_same_name_replaces_the_earlier_one(self):
        lua, g = bot(READERS + r'''
      X4LAN_MISSION_BOT.reader{name='zz_first',order=10,read=function(ctx) ctx.zz_first='again' end}
''')
        self.assertIn('action=saw_again+second', lua.eval('reading(10)'))



class OpTests(unittest.TestCase):
    """X4LAN_MISSION_BOT.op: a plan op of a file of its own reaches K.script with its canonical and scoped flags."""

    def test_an_op_of_its_own_file_is_compiled_with_its_flags(self):
        from mission_bot_harness import base
        lua, g = base.lua_client()
        lua.execute(r'''
          X4LAN_MISSION_BOT.op{name='zz_fixture',canonical=true,call=function(e,tools) return 'fixture '..tostring(e[3]) end}
          X4LAN_MISSION_BOT.op{name='zz_click',scoped=true,call=function(e,tools) return 'click' end}
          by=X4LAN_UI_REPLAY_CORE.script({{1,'zz_fixture','argon'},{2,'zz_click'}},0,{})
        ''')
        self.assertTrue(lua.eval('by[1][1].canonical'))
        self.assertIsNone(lua.eval('by[1][1].scoped'))
        self.assertEqual(lua.eval('by[1][1].call()'), 'fixture argon')
        self.assertTrue(lua.eval('by[2][1].scoped'))
        self.assertIsNone(lua.eval('by[2][1].canonical'))
        with self.assertRaises(Exception):
            lua.execute("X4LAN_UI_REPLAY_CORE.script({{1,'zz_nope'}},0,{})")

if __name__ == '__main__':
    unittest.main()
