"""The world target fixture (plan op world_target: tools/dev/native_gate_bot_op_world_target.lua and its MD
tools/dev/native_gate_bot_op_world_target.xml).

Mocked: the op runs under LuaJIT in the core and bot of tests/mission_bot_harness.py, with mocked tools; the tests check
which MD event each plan entry raises (and that nothing else of the client is read), not the game. The MD is checked for
being well-formed and for having the cue of every event; with X4LAN_MD_XSD=1 also against the stock md.xsd."""
import importlib.util
import os
from pathlib import Path
import unittest
import xml.etree.ElementTree as ET

from mission_bot_harness import base

ROOT = Path(__file__).resolve().parents[1]
MD = ROOT / 'tools/dev/native_gate_bot_op_world_target.xml'
X4RE = Path(os.environ.get('X4LAN_X4RE', ROOT.parent / 'x4-re'))

# Tools as K.script hands them to an op: the slots' ships and the saved IDs resolve, and the env takes only the calls a
# canonical fixture may make (any other read of the client's env fails the test).
TOOLS = r'''
  events={}
  allowed={
    AddUITriggeredEvent=function(screen,control,value)
      local copy={}
      for key,item in pairs(value or {}) do
        copy[key]=item
      end
      events[#events+1]={screen=screen,control=control,param=copy}
    end,
    ConvertStringToLuaID=function(digits) return 'runtime:'..digits end}
  strict_env=setmetatable({},{__index=function(_,name)
    local call=allowed[name]
    if call==nil then
      error('a canonical op read the client env: '..tostring(name))
    end
    return call
  end})
  tools={env=strict_env,
    slot_lua=function(slot)
      if slot==1 or slot==2 then
        return 'ship'..slot
      end
      error('no ship of slot '..tostring(slot))
    end,
    saved_lua=function(saved)
      if saved=='00000000000a56bf' then
        return 'saved:'..saved
      end
      error('ui replay script: saved ID unresolved')
    end}
  function run(entry)
    events={}
    local by=X4LAN_UI_REPLAY_CORE.script({entry},0,tools)
    return by[entry[1]][1].call()
  end
'''


def world():
    lua, g = base.lua_client()
    lua.execute(TOOLS)
    return lua, g


def event(lua, key):
    return lua.eval('events[1] and events[1].param.%s' % key)


class RegistryTests(unittest.TestCase):
    def test_the_op_is_canonical_and_not_scoped(self):
        lua, g = world()
        lua.execute("by=X4LAN_UI_REPLAY_CORE.script({{5,'world_target','satellite',1}},0,tools)")
        self.assertTrue(lua.eval('by[5][1].canonical'))
        self.assertIsNone(lua.eval('by[5][1].scoped'))
        self.assertEqual(lua.eval('by[5][1].op'), 'world_target')


class EventTests(unittest.TestCase):
    def test_a_satellite_by_default_is_at_half_hull_for_the_nearest_station(self):
        lua, g = world()
        self.assertEqual(lua.eval("run({5,'world_target','satellite',2})"), 'lua satellite slot=2 percent=50 stations=1')
        self.assertEqual(lua.eval('#events'), 1)
        self.assertEqual(lua.eval('events[1].screen'), 'X4LAN_BotWorldTarget')
        self.assertEqual(lua.eval('events[1].control'), 'Satellite')
        self.assertEqual(event(lua, 'ship'), 'ship2')
        self.assertEqual(event(lua, 'percent'), 50)
        self.assertEqual(event(lua, 'stations'), 1)

    def test_a_satellite_at_80_percent_is_raised_but_named_not_damaged(self):
        lua, g = world()
        answer = lua.eval("run({5,'world_target','satellite',1,80,3})")
        self.assertEqual(answer, 'lua satellite slot=1 percent=80 stations=3 not_damaged_for_repair_missions')
        self.assertEqual(event(lua, 'stations'), 3)

    def test_leaks_name_the_slot_ship_and_the_count(self):
        lua, g = world()
        self.assertEqual(lua.eval("run({7,'world_target','leaks',1,3})"), 'lua leaks slot=1 count=3')
        self.assertEqual(lua.eval('events[1].control'), 'Leaks')
        self.assertEqual(event(lua, 'ship'), 'ship1')
        self.assertEqual(event(lua, 'count'), 3)
        self.assertEqual(lua.eval("run({7,'world_target','leaks'})"), 'lua leaks slot=1 count=2')

    def test_modules_of_the_nearest_station(self):
        lua, g = world()
        self.assertEqual(lua.eval("run({9,'world_target','module',2,30,2})"), 'lua module slot=2 percent=30 count=2')
        self.assertEqual(lua.eval('events[1].control'), 'Module')
        self.assertEqual(event(lua, 'percent'), 30)
        self.assertEqual(event(lua, 'count'), 2)

    def test_hull_takes_a_slot_a_saved_id_or_a_runtime_id(self):
        lua, g = world()
        lua.eval("run({3,'world_target','hull',2,40})")
        self.assertEqual(lua.eval('events[1].control'), 'Hull')
        self.assertEqual(event(lua, 'target'), 'ship2')
        self.assertEqual(event(lua, 'percent'), 40)
        lua.eval("run({3,'world_target','hull','00000000000a56bf',40})")
        self.assertEqual(event(lua, 'target'), 'saved:00000000000a56bf')
        self.assertEqual(lua.eval("run({3,'world_target','hull','id:123456',10})"), 'lua hull target=id:123456 percent=10')
        self.assertEqual(event(lua, 'target'), 'runtime:123456')


class RefusalTests(unittest.TestCase):
    def assert_refused(self, entry, why):
        lua, g = world()
        answer = lua.eval('run(%s)' % entry)
        self.assertTrue(answer.startswith('refused '), answer)
        self.assertIn(why, answer)
        self.assertEqual(lua.eval('#events'), 0)

    def test_an_unknown_kind(self):
        self.assert_refused("{1,'world_target','spawn',1}", 'unknown_kind_spawn')

    def test_a_hull_of_zero_or_above_100_or_not_whole(self):
        self.assert_refused("{1,'world_target','hull',1,0}", 'percent_out_of_range')
        self.assert_refused("{1,'world_target','hull',1,101}", 'percent_out_of_range')
        self.assert_refused("{1,'world_target','satellite',1,12.5}", 'percent_not_whole')
        self.assert_refused("{1,'world_target','hull',1}", 'no_percent')

    def test_counts_beyond_what_the_stock_scripts_take(self):
        self.assert_refused("{1,'world_target','satellite',1,50,9}", 'stations_out_of_range')
        self.assert_refused("{1,'world_target','leaks',1,9}", 'count_out_of_range')
        self.assert_refused("{1,'world_target','module',1,50,0}", 'count_out_of_range')

    def test_targets_that_do_not_resolve(self):
        self.assert_refused("{1,'world_target','satellite',3}", 'no_ship_of_slot_3')
        self.assert_refused("{1,'world_target','leaks','two'}", 'slot_not_a_number')
        self.assert_refused("{1,'world_target','hull','ffffffffffffffff',50}", 'saved_id_unresolved')
        self.assert_refused("{1,'world_target','hull','id:12ab',50}", 'bad_runtime_id')
        self.assert_refused("{1,'world_target','hull','',50}", 'no_target')


class MdTests(unittest.TestCase):
    def cues(self):
        doc = ET.parse(MD)
        self.assertEqual(doc.getroot().get('name'), 'X4LAN_BotWorldTarget')
        found = {}
        for cue in doc.iter('cue'):
            for trigger in cue.iter('event_ui_triggered'):
                found[trigger.get('control')] = (cue.get('name'), trigger.get('screen'), cue.get('instantiate'))
        return found

    def test_every_event_of_the_op_has_its_cue(self):
        found = self.cues()
        for control in ('Satellite', 'Leaks', 'Module', 'Hull'):
            self.assertEqual(found["'%s'" % control], (control, "'X4LAN_BotWorldTarget'", 'true'))

    def test_every_param_the_lua_sends_is_read_by_its_cue(self):
        text = MD.read_text(encoding='utf-8')
        for key in ('ship', 'percent', 'stations', 'count', 'target'):
            self.assertIn('event.param3.$%s' % key, text)

    def test_the_overlays_ship_the_op_and_its_md(self):
        spec = importlib.util.spec_from_file_location('defaults_world_target', ROOT / 'tools/dev/native_gate_defaults.py')
        defaults = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(defaults)
        self.assertIn('ui/native_gate_bot_op_world_target.lua', defaults.bot_files(ROOT / 'tools/dev'))
        self.assertIn('md/native_gate_bot_op_world_target.xml', defaults.bot_md_files(ROOT / 'tools/dev'))

    @unittest.skipUnless(os.environ.get('X4LAN_MD_XSD') == '1', 'the stock md.xsd takes about two minutes to compile: X4LAN_MD_XSD=1')
    def test_the_md_is_valid_md(self):
        xsd = X4RE / 'gamescripts/cats/08/libraries/md.xsd'
        if not xsd.exists():
            self.skipTest('x4-re md.xsd not at hand')
        from lxml import etree
        schema = etree.XMLSchema(etree.parse(str(xsd)))
        doc = etree.parse(str(MD))
        self.assertTrue(schema.validate(doc), schema.error_log)


if __name__ == '__main__':
    unittest.main()
