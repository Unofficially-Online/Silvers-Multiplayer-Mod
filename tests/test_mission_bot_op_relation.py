"""Plan op relation (tools/dev/native_gate_bot_op_relation.lua) and its MD cue Relation
(tools/dev/native_gate_bot_op_relation.xml).

Mocked: the op runs under LuaJIT with the mocked gate and exports of tests/test_mission_sweep.py (the order of the
calls and the signal's arguments, not the game); the MD is checked for its form and, with X4LAN_MD_XSD=1, against
the stock md.xsd. None of it is evidence of the game's behaviour.
"""
import os
from pathlib import Path
import unittest
import xml.etree.ElementTree as ET

from mission_bot_harness import base

ROOT = Path(__file__).resolve().parents[1]
MD_PATH = ROOT / 'tools/dev/native_gate_bot_op_relation.xml'
X4RE = Path(os.environ.get('X4LAN_X4RE', ROOT.parent / 'x4-re'))

# Slot ships 1001, 1002, 1003; their owners from OWNERS (coop: all 'player').
WORLD = r'''
  OWNERS={['1001']='player',['1002']='player',['1003']='x4lan_player3'}
  env.GetComponentData=function(id,what)
    if what=='owner' then
      return OWNERS[ids[id]]
    end
    return nil
  end
  function slot_lua(k)
    if k>3 then
      error('no slot '..k)
    end
    return make_id(tostring(1000+k))
  end
'''


def compile_plan(lua, plan, session):
    lua.execute(WORLD)
    lua.execute('''
      tools={gate=gate,C=C,env=env,own_slot=1,slots=3,session=%s,slot_lua=slot_lua}
      by=X4LAN_UI_REPLAY_CORE.script(%s,0,tools)
      function run(t)
        local out={}
        for _,e in ipairs(by[t] or {}) do
          out[#out+1]=tostring(e.call())
        end
        return table.concat(out,'|')
      end
    ''' % (session, plan))


MOCK_SESSION = '''{slot_signal=function(k,name,value,extra)
  note('slot_signal:'..k..':'..name..':'..value..':'..extra[1]..':'..tostring(extra[2])..':'..extra[3]..':'..tostring(ids[extra[4]]))
  return 'signalled'
end}'''


class RelationOpTests(unittest.TestCase):
    """The op: canonical, one signal inside the slot's scope with its arguments checked first."""

    def client(self, plan, session=MOCK_SESSION):
        lua, g = base.lua_client()
        compile_plan(lua, plan, session)
        return lua, g

    def test_the_op_is_canonical_and_not_scoped(self):
        lua, _ = self.client("{{1,'relation','argon',0.01,2}}")
        self.assertTrue(lua.eval('by[1][1].canonical'))
        self.assertIsNone(lua.eval('by[1][1].scoped'))
        self.assertTrue(lua.eval("X4LAN_MISSION_BOT.ops.relation.canonical"))

    def test_slot_two_signals_inside_its_scope_with_faction_value_mode_and_ship(self):
        lua, g = self.client("{{1,'relation','teladi',-0.00064,2},{2,'relation','terran','friend',1,'exact'}}")
        self.assertEqual(lua.eval('run(1)'), 'signalled teladi=-0.00064 atleast slot=2')
        self.assertEqual(lua.eval('run(2)'), 'signalled terran=friend exact slot=1')
        self.assertEqual(base.values(g.calls), [
            'slot_signal:2:x4lan_relation:2:teladi:-0.00064:atleast:1002',
            'slot_signal:1:x4lan_relation:1:terran:friend:exact:1001'])

    def test_the_slot_defaults_to_one(self):
        lua, g = self.client("{{1,'relation','argon','dock'}}")
        self.assertEqual(lua.eval('run(1)'), 'signalled argon=dock atleast slot=1')
        self.assertEqual(base.values(g.calls), ['slot_signal:1:x4lan_relation:1:argon:dock:atleast:1001'])

    def test_bad_arguments_are_refused_without_a_signal(self):
        plan = ("{{1,'relation','player',0.1,1},{2,'relation','x4lan_player2',0.1,1},{3,'relation','Argon!',0.1,1},"
                "{4,'relation','argon',1.5,1},{5,'relation','argon','nemesis',1},{6,'relation','argon',0.1,1,'lower'},"
                "{7,'relation',nil,0.1,1}}")
        lua, g = self.client(plan)
        self.assertEqual([lua.eval('run(%d)' % t) for t in range(1, 8)], [
            'refused faction_is_a_player', 'refused faction_is_a_player', 'refused faction_invalid',
            'refused value_out_of_range', 'refused value_unknown', 'refused mode_unknown', 'refused faction_invalid'])
        self.assertEqual(base.values(g.calls), [])

    def test_without_a_session_nothing_is_signalled(self):
        lua, g = self.client("{{1,'relation','argon',0.1,1}}", session='nil')
        self.assertEqual(lua.eval('run(1)'), 'refused no_session')
        self.assertEqual(base.values(g.calls), [])

    def test_a_slot_without_a_ship_still_signals_and_the_cue_refuses_it(self):
        lua, g = self.client("{{1,'relation','argon',0.1,5}}")
        self.assertEqual(lua.eval('run(1)'), 'signalled argon=0.1 atleast slot=5')
        self.assertEqual(base.values(g.calls), ['slot_signal:5:x4lan_relation:5:argon:0.1:atleast:nil'])


class RelationSessionTests(unittest.TestCase):
    """Through the core's own S.slot_signal: the scope of slot k, and the coop fallback without missions per player."""

    def client(self, plan, mpp=True):
        lua, g = base.lua_client()
        lua.execute('''
          S=X4LAN_UI_REPLAY_CORE.session({gate=gate,C=C,env=env,log=log,mask=7,slot_ships=function() return {} end,
            mpp=%s,galaxy=function() return 'galaxy' end})
        ''' % ('true' if mpp else 'nil'))
        compile_plan(lua, plan, 'S')
        lua.execute('calls={}')
        return lua, g

    def test_slot_two_changes_its_standing_inside_its_scope(self):
        lua, g = self.client("{{1,'relation','argon',0.01,2}}")
        self.assertEqual(lua.eval('run(1)'), 'signalled argon=0.01 atleast slot=2')
        self.assertEqual(base.values(g.calls), ['scope:2', 'bypass:1', 'generate:2',
                                                'signal:galaxy:x4lan_relation:2:argon/0.01',
                                                'generate:0', 'bypass:0', 'unscope:2'])

    def test_coop_without_missions_per_player_takes_slot_ones_frame(self):
        lua, g = self.client("{{1,'relation','argon',0.01,2}}", mpp=False)
        self.assertEqual(lua.eval('run(1)'), 'signalled argon=0.01 atleast slot=2 frame=1')
        self.assertEqual(base.values(g.calls), ['bypass:1', 'signal:galaxy:x4lan_relation:2:argon/0.01', 'bypass:0'])

    def test_factions_mode_without_a_scope_is_refused(self):
        # slot 3 has a faction of its own: slot 1's frame would change player 1's standing
        lua, g = self.client("{{1,'relation','argon',0.01,3}}", mpp=False)
        self.assertEqual(lua.eval('run(1)'), 'refused no_scope_own_faction argon=0.01 atleast slot=3')
        self.assertEqual(base.values(g.calls), [])


class RelationMdTests(unittest.TestCase):
    """The cue Relation: well formed, listening to the op's signal, a branch for every range name the op lets through."""

    def setUp(self):
        self.doc = ET.parse(MD_PATH)

    def test_the_md_is_well_formed_and_has_the_cue(self):
        root = self.doc.getroot()
        self.assertEqual(root.tag, 'mdscript')
        self.assertEqual(root.get('name'), 'X4LAN_BotRelation')
        self.assertEqual([cue.get('name') for cue in root.iter('cue')], ['Relation'])

    def test_the_cue_listens_to_the_ops_signal(self):
        lua, _ = base.lua_client()
        signal = lua.eval('X4LAN_MISSION_BOT.RELATION_SIGNAL')
        events = list(self.doc.iter('event_object_signalled'))
        self.assertEqual(len(events), 1)
        self.assertEqual(events[0].get('object'), 'player.galaxy')
        self.assertEqual(events[0].get('param'), "'%s'" % signal)

    def test_every_range_name_has_a_branch(self):
        lua, _ = base.lua_client()
        names = lua.eval("(function() local out={} for name in pairs(X4LAN_MISSION_BOT.RELATION_NAMES) do "
                         "out[#out+1]=name end table.sort(out) return table.concat(out,' ') end)()").split()
        text = MD_PATH.read_text(encoding='utf-8')
        for name in names:
            self.assertIn("$Asked == '%s'" % name, text)
            self.assertIn('$Faction.relation.%s.min' % name, text)

    def test_both_directions_are_set_and_reported(self):
        sets = list(self.doc.iter('set_faction_relation'))
        self.assertEqual(sorted((s.get('faction'), s.get('otherfaction')) for s in sets),
                         [('$Faction', '$Own'), ('$Own', '$Faction')])
        texts = [t.get('text') for t in self.doc.iter('debug_text')]
        self.assertTrue(all('MT_RELATION' in text for text in texts))
        self.assertEqual(len(texts), 2)

    @unittest.skipUnless(os.environ.get('X4LAN_MD_XSD') == '1', 'the stock md.xsd takes about two minutes to compile: X4LAN_MD_XSD=1')
    def test_the_md_is_valid_md(self):
        xsd = X4RE / 'gamescripts/cats/08/libraries/md.xsd'
        if not xsd.exists():
            self.skipTest('x4-re md.xsd not at hand')
        from lxml import etree
        schema = etree.XMLSchema(etree.parse(str(xsd)))
        doc = etree.parse(str(MD_PATH))
        self.assertTrue(schema.validate(doc), schema.error_log)


if __name__ == '__main__':
    unittest.main()
