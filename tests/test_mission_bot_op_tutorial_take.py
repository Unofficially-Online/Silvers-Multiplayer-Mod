"""Plan op tutorial_take (tools/dev/native_gate_bot_op_tutorial_take.lua and .xml): the player under test takes an
in-game tutorial through an MD cue of its own, signalled inside that player's slot scope. Mocked: the op runs under
LuaJIT with the bot world's exports (tests/mission_bot_harness.py); the MD is checked for form, for its agreement with
the Lua op and, when the game data is at hand, for its agreement with the stock tutorial scripts."""
import os
import sys
import re
import unittest
import xml.etree.ElementTree as ET
from pathlib import Path

from mission_bot_harness import ROOT, base

DEV = ROOT / 'tools/dev'
MD = DEV / 'native_gate_bot_op_tutorial_take.xml'
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher.gamedata import current as gamedata_tree  # noqa: E402  (the cache's tree)
GAMEDATA = gamedata_tree(Path(os.environ.get('X4LAN_GAMEDATA', ROOT.parent / 'X4-Multiplayer-audit/.local/x4ls/gamedata')))
X4RE = Path(os.environ.get('X4LAN_X4RE', ROOT.parent / 'x4-re'))

# The script's tools: slot_signal notes what it is asked (slot, signal name, value, the extra list); slot k's ship is
# the Lua ID 1000+k. X4's mission list is MISSIONS ({id, main type}); a signal that is heard appends the missions of
# TAKE_MAKES, as the stock cue Tutorial's create_mission does in the take's frame. The gate's owner table is OWNERS.
TOOLS = r'''
      MISSIONS={};OWNERS={};TAKE_MAKES=nil
      env.GetNumMissions=function() return #MISSIONS end
      env.GetMissionDetails=function(i) local m=MISSIONS[i];return m.id,'name','desc',1,'thread',m.maintype,'sub' end
      gate.mpp_claim=function(k,id) note('claim:'..k..':'..id);OWNERS[id]=k;return 1 end
      gate.mpp_owner=function(id) return OWNERS[id] or 0 end
      session={slot_signal=function(k,name,value,extra)
        note('slot_signal:'..k..':'..name..':'..tostring(value)..':'..extra[1]..':'..extra[2]..':'..extra[3]..':'..tostring(ids[extra[4]]))
        if TAKE_MAKES then for _,m in ipairs(TAKE_MAKES) do MISSIONS[#MISSIONS+1]=m end end
        return 'signalled'
      end}
      tools={gate=gate,C=C,env=env,session=session,slot_lua=function(s) return make_id(tostring(s+1000)) end}
'''


def compile_plan(plan):
    lua, g = base.lua_client()
    lua.execute(TOOLS)
    lua.execute('by=X4LAN_UI_REPLAY_CORE.script(%s,0,tools)' % plan)
    return lua, g


def md_tutorials():
    """[(script name, Start cue, Tutorial cue)] of the MD's list."""
    text = ET.parse(MD).getroot().find('.//set_value[@name="$Tutorials"]').get('exact')
    return re.findall(r"\['(\w+)', md\.(\w+)\.Start, md\.(\w+)\.Tutorial\]", text)


class OpTests(unittest.TestCase):
    def test_it_is_canonical_and_signals_inside_the_slots_scope(self):
        lua, g = compile_plan("{{5,'tutorial_take','tutorial:tutorial_flight',2}}")
        self.assertTrue(lua.eval('by[5][1].canonical'))
        self.assertIsNone(lua.eval('by[5][1].scoped'))
        self.assertEqual(lua.eval('by[5][1].call()'), 'signalled Tutorial_flight slot=2 give=0 via=accept claim=no_mission')
        self.assertEqual(base.values(g.calls), ['slot_signal:2:x4lan_tutorial_take:2:Tutorial_flight:0:accept:1002'])

    def test_the_three_spellings_name_the_same_script(self):
        lua, g = base.lua_client()
        for spelling in ('tutorial:tutorial_map_advanced', 'tutorial_map_advanced', 'Tutorial_map_advanced',
                         'TUTORIAL_MAP_ADVANCED'):
            self.assertEqual(lua.eval("X4LAN_MISSION_BOT.tutorial_script('%s')" % spelling), 'Tutorial_map_advanced')
        self.assertIsNone(lua.eval("X4LAN_MISSION_BOT.tutorial_script('tutorial_global')"))
        self.assertIsNone(lua.eval("X4LAN_MISSION_BOT.tutorial_script(nil)"))

    def test_give_via_and_the_default_slot(self):
        lua, g = compile_plan("{{1,'tutorial_take','tutorial_deploy',nil,1,'start'},{2,'tutorial_take','tutorial_mining',3,true}}")
        self.assertEqual(lua.eval('by[1][1].call()'), 'signalled Tutorial_deploy slot=1 give=1 via=start claim=no_mission')
        self.assertEqual(lua.eval('by[2][1].call()'), 'signalled Tutorial_mining slot=3 give=1 via=accept claim=no_mission')
        self.assertEqual(base.values(g.calls), ['slot_signal:1:x4lan_tutorial_take:1:Tutorial_deploy:1:start:1001',
                                                'slot_signal:3:x4lan_tutorial_take:3:Tutorial_mining:1:accept:1003'])

    def test_an_unknown_tutorial_or_way_signals_nothing_the_same_everywhere(self):
        lua, g = compile_plan("{{1,'tutorial_take','tutorial_global',2},{2,'tutorial_take','tutorial_flight',2,0,'talk'}}")
        self.assertEqual(lua.eval('by[1][1].call()'), 'unknown_tutorial tutorial_global')
        self.assertEqual(lua.eval('by[2][1].call()'), 'unknown_via talk')
        self.assertEqual(base.values(g.calls), [])

    def test_a_refused_scope_is_the_result_and_claims_nothing(self):
        lua, g = base.lua_client()
        lua.execute(TOOLS.replace("return 'signalled'", "return 'no_scope'"))
        lua.execute("TAKE_MAKES={{id=77,maintype='tutorial'}}")
        lua.execute("by=X4LAN_UI_REPLAY_CORE.script({{1,'tutorial_take','tutorial_crew',2}},0,tools)")
        self.assertEqual(lua.eval('by[1][1].call()'), 'no_scope Tutorial_crew slot=2 give=0 via=accept')
        self.assertEqual([c for c in base.values(g.calls) if c.startswith('claim:')], [])

    def test_the_mission_the_take_made_becomes_the_slots(self):
        lua, g = compile_plan("{{5,'tutorial_take','tutorial_flight',2,1}}")
        lua.execute("MISSIONS={{id=40,maintype='fight'}};TAKE_MAKES={{id=77,maintype='tutorial'}}")
        self.assertEqual(lua.eval('by[5][1].call()'),
                         'signalled Tutorial_flight slot=2 give=1 via=accept claim=1 mission=77 owner=2')
        self.assertEqual(base.values(g.calls), ['slot_signal:2:x4lan_tutorial_take:2:Tutorial_flight:1:accept:1002',
                                                'claim:2:77'])

    def test_slot_one_claims_too_for_its_lists(self):
        lua, g = compile_plan("{{5,'tutorial_take','tutorial_map'}}")
        # a mission ID as a Lua ID, whose text is 'ID: <decimal>' as X4's are
        lua.execute("LUA_ID=newproxy(true);getmetatable(LUA_ID).__tostring=function() return 'ID: 91' end")
        lua.execute("TAKE_MAKES={{id=LUA_ID,maintype='tutorial'}}")
        self.assertEqual(lua.eval('by[5][1].call()'), 'signalled Tutorial_map slot=1 give=0 via=accept claim=1 mission=91 owner=1')

    def test_a_tutorial_running_before_or_a_new_mission_of_another_type_is_not_claimed(self):
        lua, g = compile_plan("{{5,'tutorial_take','tutorial_flight',2},{6,'tutorial_take','tutorial_map',2}}")
        # busy in MD: the take makes nothing; the tutorial that runs already keeps its owner
        lua.execute("MISSIONS={{id=12,maintype='tutorial'}};OWNERS['12']=3")
        self.assertEqual(lua.eval('by[5][1].call()'), 'signalled Tutorial_flight slot=2 give=0 via=accept claim=no_mission')
        lua.execute("TAKE_MAKES={{id=50,maintype='fight'}}")
        self.assertEqual(lua.eval('by[6][1].call()'), 'signalled Tutorial_map slot=2 give=0 via=accept claim=no_mission')
        self.assertEqual([c for c in base.values(g.calls) if c.startswith('claim:')], [])
        self.assertEqual(lua.eval("OWNERS['12']"), 3)

    def test_two_new_tutorial_missions_are_ambiguous_and_claim_nothing(self):
        lua, g = compile_plan("{{5,'tutorial_take','tutorial_flight',2}}")
        lua.execute("TAKE_MAKES={{id=77,maintype='tutorial'},{id=78,maintype='tutorial'}}")
        self.assertEqual(lua.eval('by[5][1].call()'),
                         'signalled Tutorial_flight slot=2 give=0 via=accept claim=ambiguous missions=2')
        self.assertEqual([c for c in base.values(g.calls) if c.startswith('claim:')], [])

    def test_without_missions_per_player_in_the_gate_the_mission_is_named_and_not_claimed(self):
        lua, g = compile_plan("{{5,'tutorial_take','tutorial_flight',1}}")
        lua.execute("gate.mpp_claim=nil;TAKE_MAKES={{id=77,maintype='tutorial'}}")
        self.assertEqual(lua.eval('by[5][1].call()'),
                         'signalled Tutorial_flight slot=1 give=0 via=accept claim=no_missions_per_player mission=77')

    def test_the_session_stock_list_is_read_not_this_clients_own_list(self):
        # the menus' list (env) hides other slots' missions on this client; the session's stock readers hold all of them
        lua, g = compile_plan("{{5,'tutorial_take','tutorial_flight',2}}")
        lua.execute('''
          ALL={{id=12,maintype='tutorial'}}
          OWNERS['12']=3
          env.GetNumMissions=function() return 0 end
          session.stock={GetNumMissions=function() return #ALL end,
            GetMissionDetails=function(i) return ALL[i].id,'n','d',1,'t',ALL[i].maintype end}
          local signal=session.slot_signal
          session.slot_signal=function(...) ALL[#ALL+1]={id=77,maintype='tutorial'};return signal(...) end
        ''')
        self.assertEqual(lua.eval('by[5][1].call()'),
                         'signalled Tutorial_flight slot=2 give=0 via=accept claim=1 mission=77 owner=2')
        self.assertEqual(lua.eval("OWNERS['12']"), 3)

    def test_through_the_sessions_own_slot_signal(self):
        # S.slot_signal of the replay core: scope, bypass, generation open, the galaxy signal, all undone in order
        lua, g = base.lua_client()
        lua.execute('''
          S=X4LAN_UI_REPLAY_CORE.session({gate=gate,C=C,env=env,log=log,mask=7,slot_ships=function() return {} end,
            mpp=true,galaxy=function() return 'galaxy' end})
          calls={}
          tools={session=S,slot_lua=function(s) return make_id(tostring(s+1000)) end}
          by=X4LAN_UI_REPLAY_CORE.script({{1,'tutorial_take','tutorial_flight',2}},0,tools)
        ''')
        self.assertEqual(lua.eval('by[1][1].call()'), 'signalled Tutorial_flight slot=2 give=0 via=accept claim=no_mission')
        self.assertEqual(base.values(g.calls), ['scope:2', 'bypass:1', 'generate:2',
                                                'signal:galaxy:x4lan_tutorial_take:2:Tutorial_flight/0',
                                                'generate:0', 'bypass:0', 'unscope:2'])

    def test_with_the_sessions_mission_wrapper_the_claim_reads_x4s_whole_list(self):
        # missions per player on: the session wraps GetNumMissions/GetMissionDetails to this client's own slot's and
        # nobody's (client 1 here); the op reads the session's stock readers, so a tutorial slot 3 owns is seen too
        lua, g = base.lua_client()
        lua.execute('''
          MISSIONS={{id=12,maintype='tutorial'}};OWNERS={['12']=3}
          env.GetNumMissions=function() return #MISSIONS end
          env.GetMissionDetails=function(i) return MISSIONS[i].id,'n','d',1,'t',MISSIONS[i].maintype end
          env.SignalObject=function(o,name,a,b) note('signal:'..name);MISSIONS[#MISSIONS+1]={id=77,maintype='tutorial'} end
          gate.mpp_claim=function(k,id) note('claim:'..k..':'..id);OWNERS[id]=k;return 1 end
          gate.mpp_owner=function(id) return OWNERS[id] or 0 end
          S=X4LAN_UI_REPLAY_CORE.session({gate=gate,C=C,env=env,log=log,mask=7,slot_ships=function() return {} end,
            mpp=true,own_slot=1,galaxy=function() return 'galaxy' end})
          calls={}
          tools={session=S,gate=gate,env=env,slot_lua=function(s) return make_id(tostring(s+1000)) end}
          by=X4LAN_UI_REPLAY_CORE.script({{1,'tutorial_take','tutorial_flight',2}},0,tools)
        ''')
        self.assertEqual(lua.eval('env.GetNumMissions()'), 0)   # this client's list: slot 3's tutorial is hidden
        self.assertEqual(lua.eval('by[1][1].call()'),
                         'signalled Tutorial_flight slot=2 give=0 via=accept claim=1 mission=77 owner=2')
        self.assertEqual(base.values(g.calls)[-1], 'claim:2:77')


class MdTests(unittest.TestCase):
    def test_the_md_is_well_formed_and_hears_the_ops_signal(self):
        root = ET.parse(MD).getroot()
        self.assertEqual(root.tag, 'mdscript')
        self.assertEqual(root.get('name'), 'X4LAN_BotTutorialTake')
        cues = {cue.get('name'): cue for cue in root.iter('cue')}
        self.assertIn('TutorialTake', cues)
        self.assertIn('TutorialTake_Begun', cues)
        event = cues['TutorialTake'].find('conditions/event_object_signalled')
        self.assertEqual(event.get('object'), 'player.galaxy')
        lua_text = (DEV / 'native_gate_bot_op_tutorial_take.lua').read_text(encoding='utf-8')
        signal = re.search(r"TUTORIAL_SIGNAL = '(\w+)'", lua_text).group(1)
        self.assertEqual(event.get('param'), "'%s'" % signal)

    def test_its_script_name_is_its_own(self):
        names = {}
        for path in sorted(DEV.glob('*.xml')):
            try:
                root = ET.parse(path).getroot()
            except ET.ParseError:
                continue
            if root.tag == 'mdscript':
                names.setdefault(root.get('name'), []).append(path.name)
        self.assertEqual(names['X4LAN_BotTutorialTake'], [MD.name])

    def test_the_md_and_the_lua_name_the_same_tutorials(self):
        lua, g = base.lua_client()
        lua_names = list(lua.eval('X4LAN_MISSION_BOT.TUTORIAL_SCRIPTS').values())
        entries = md_tutorials()
        self.assertEqual([name for name, _, _ in entries], lua_names)
        for name, start_script, tutorial_script in entries:
            self.assertEqual((start_script, tutorial_script), (name, name))

    def test_the_rows_name_every_result(self):
        text = MD.read_text(encoding='utf-8')
        for result in ('taken', 'unknown', 'active', 'busy', 'no_offer', 'begun', 'not_begun'):
            self.assertIn("'%s'" % result, text)
        self.assertIn('MT_TUTORIAL_TAKE', text)
        self.assertIn('MT_TUTORIAL_BEGUN', text)

    def test_the_md_reaches_the_overlay(self):
        defaults = base.load('native_gate_defaults_tutorial_take_t', 'tools/dev/native_gate_defaults.py')
        self.assertIn('md/' + MD.name, defaults.MD_FILES)
        self.assertIn('ui/native_gate_bot_op_tutorial_take.lua', defaults.UI_FILES)

    @unittest.skipUnless((GAMEDATA / 'base/md').is_dir(), 'the unpacked game data is not at hand (X4LAN_GAMEDATA)')
    def test_every_tutorial_listed_has_the_stock_cues_the_take_signals(self):
        stock = {}
        for path in sorted((GAMEDATA / 'base/md').glob('tutorial_*.xml')):
            root = ET.parse(path).getroot()
            cues = {cue.get('name'): cue for cue in root.iter('cue')}
            if 'Tutorial' in cues and root.find('.//create_offer') is not None:
                stock[root.get('name')] = cues
        self.assertEqual(sorted(stock), sorted(name for name, _, _ in md_tutorials()))
        for name, cues in stock.items():
            self.assertIn('Start', cues, name)
            starts = [event for event in cues['Tutorial'].find('conditions').iter('event_object_signalled')
                      if event.get('param') == "'start'"]
            self.assertEqual([(e.get('object'), e.get('param2')) for e in starts], [('player.entity', 'Start')], name)
            self.assertIsNotNone(cues['Tutorial'].find('conditions').find('.//event_cue_signalled'), name)
            # what the op's claim rests on: the take's frame makes the mission of the cue Start (the tutorial type),
            # and Start is the root of the tree, so a claim of it covers the cue Tutorial and everything below it
            actions = cues['Tutorial'].find('actions')
            self.assertEqual([(e.get('cue'), e.get('offercue')) for e in actions.iter('create_mission')],
                             [('Start', 'Start')], name)
            self.assertIn(cues['Tutorial'], list(cues['Start'].iter('cue')), name)
            self.assertIn('missiontype.tutorial', [e.get('type') for e in cues['Start'].iter('create_offer')], name)
            # the documented side effect: the take ends the conversation of the offer's actor
            self.assertEqual([e.get('actor') for e in actions.iter('cancel_conversation')], ['$Guide'], name)

    @unittest.skipUnless(os.environ.get('X4LAN_MD_XSD') == '1', 'the stock md.xsd takes about two minutes to compile: X4LAN_MD_XSD=1')
    def test_the_md_is_valid_md(self):
        xsd = X4RE / 'gamescripts/cats/08/libraries/md.xsd'
        if not xsd.exists():
            self.skipTest('x4-re md.xsd not at hand (X4LAN_X4RE)')
        from lxml import etree
        schema = etree.XMLSchema(etree.parse(str(xsd)))
        doc = etree.parse(str(MD))
        self.assertTrue(schema.validate(doc), schema.error_log)


if __name__ == '__main__':
    unittest.main()
