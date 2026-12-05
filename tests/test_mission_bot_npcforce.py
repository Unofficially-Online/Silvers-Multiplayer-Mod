"""The NPC location missions (tools/dev/native_gate_bot_npcforce.lua and .xml): the canonical op npc_force, the bot's
taker npc that takes the client's offer as a person does (dock, talk, "Ask for: Job offer", the briefing's Accept), the
rule npc_leave, the takers of tools/dev/native_gate_mission_bot.lua, and the MD's shape.

Mocked: the Lua runs under LuaJIT with the mocked exports of tests/mission_bot_harness.py (the order of the calls and
the rows, not the game); the MD checks read the file (and, with X4LAN_MD_XSD=1, validate it against the stock md.xsd).
None of it is evidence of the game's behaviour: the sweep's own runs are."""
import importlib.util
import os
import sys
from pathlib import Path
import re
import unittest
import xml.etree.ElementTree as ElementTree

from mission_bot_harness import base, bot, calls


ROOT = Path(__file__).resolve().parents[1]
MD = ROOT / 'tools/dev/native_gate_bot_npcforce.xml'
X4RE = Path(os.environ.get('X4LAN_X4RE', ROOT.parent / 'x4-re'))
sys.path.insert(0, str(ROOT / 'src'))
from lockstep.launcher.gamedata import current as gamedata_tree  # noqa: E402  (the cache's tree)
GAMEDATA = gamedata_tree(Path(os.environ.get('X4LAN_GAMEDATA', ROOT / '.local/x4ls/gamedata')))

# The client (4242) of the offer stands on station 4000; the player's ship is 555 (the harness's world). W.dock_at: the
# station the ship is docked at (0: in space); W.offer: the client's $MissionOfferState.
NPC_WORLD = r'''
      MISSIONS={}
      MENUS={}
      OFFERS={}
      W.offer='offering'
      W.dock_at=0
      W.options={'Goodbye','Ask for: Job offer'}
      tools.menu=function(name) return MENUS[name] end
      missions.offers=function() return OFFERS end
      env.ReadText=function(page,id)
        if page==1002 and id==12300 then
          return 'Ask for: Job offer'
        end
        return 'Deliver...'
      end
      env.GetNPCBlackboard=function(npc,key)
        if key=='$MissionOfferState' and ids[npc]=='4242' then
          return W.offer
        end
        return nil
      end
      C.GetContextByClass=function(id,class,includeself)
        local n=tonumber(id)
        if n==555 and class=='container' then
          return W.dock_at+0ULL
        end
        if n==4242 and class=='station' then
          return 4000ULL
        end
        return 0ULL
      end
      X4LAN_MISSION_BOT.npc_offers={}
      X4LAN_MISSION_BOT.npc_clock=function() return nil end
      X4LAN_MISSION_BOT.npc_offered(1,'client',make_id('4242'))
      X4LAN_MISSION_BOT.npc_offered(1,'station',make_id('4000'))
'''

BRIEFING = ("MENUS.MissionBriefingMenu={shown=true,isOffer=true,missionData={offeractor=make_id('4242')},"
            "buttonAccept=function() note('briefing_accept') end}")


def docked_at(g, station):
    g.W.docked = station != 0
    g.W.dock_at = station


class NpcForceOpTests(unittest.TestCase):
    """{tick,'npc_force',GENERATOR,VARIANT,SLOT}: canonical, the probe's own signal inside that slot's scope."""

    def compile(self, plan):
        lua, g = base.lua_client()
        lua.execute('''
          session={slot_signal=function(k,name,value,extra)
            note('slot_signal:'..k..':'..name..':'..value..':'..extra[1]..':'..extra[2]..':'..tostring(ids[extra[3]]))
            return 'signalled'
          end}
          tools={gate=gate,C=C,env=env,session=session,slot_lua=function(s) return make_id(tostring(s+1000)) end}
          by=X4LAN_UI_REPLAY_CORE.script(%s,0,tools)
        ''' % plan)
        return lua, g

    def test_the_op_is_canonical_and_asks_in_the_slots_scope(self):
        lua, g = self.compile("{{1,'npc_force','GM_Scan',1,2}}")
        self.assertTrue(lua.eval('by[1][1].canonical'))
        self.assertIsNone(lua.eval('by[1][1].scoped'))
        self.assertEqual(lua.eval('by[1][1].call()'), 'signalled GM_Scan:1 slot=2')
        self.assertEqual(base.values(g.calls), ['slot_signal:2:x4lan_npc_force:2:GM_Scan:1:1002'])

    def test_a_slot_without_missions_per_player_says_so(self):
        lua, g = base.lua_client()
        lua.execute('''
          S=X4LAN_UI_REPLAY_CORE.session({gate=gate,C=C,env=env,log=log,mask=7,slot_ships=function() return {} end,
            galaxy=function() return 'galaxy' end})
          tools={gate=gate,C=C,env=env,session=S,slot_lua=function(s) return make_id(tostring(s+1000)) end}
          by=X4LAN_UI_REPLAY_CORE.script({{1,'npc_force','GM_Patrol',2,2}},0,tools)
        ''')
        self.assertEqual(lua.eval('by[1][1].call()'), 'no_missions_per_player GM_Patrol:2 slot=2')


class NpcTakerTests(unittest.TestCase):
    """The taker npc: this client's player's open NPC offer, taken as a person does, every call a captured one."""

    def test_the_offer_is_taken_in_person_dock_talk_ask_accept_then_the_ship_leaves(self):
        lua, g = bot(NPC_WORLD, dist=5000.0)                          # within X4's range for a docking request
        row = lua.eval('reading(10)')
        self.assertEqual(row, 'MT_BOT take=npc action=npc_dock_start_autopilot_station=4000_flight=1')
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])          # X4's docking computer, once
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4000'])
        lua.execute('DOCK=true')
        for tick in range(11, 100):                                    # the docking flight: asked, granted
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'dock:'), ['dock:4000ULL'])
        docked_at(g, 4000)
        lua.eval('reading(100)')                                       # the flight sees the ship docked
        self.assertIn('action=npc_talk_start_client=4242_talk=1', lua.eval('reading(110)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:4242'])
        self.assertIn('action=npc_ask_choice=2', lua.eval('reading(120)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2'])
        self.assertIn('action=npc_brief_wait', lua.eval('reading(130)'))  # the briefing opens at the apply
        lua.execute(BRIEFING)
        self.assertIn('action=npc_accept_menu', lua.eval('reading(140)'))
        self.assertEqual(calls(g, 'briefing_accept'), ['briefing_accept'])
        # the mission is there: the rules play it, and the first is the way out of the client's station
        lua.execute("MISSIONS={{id='901',name='Inspect the Freighter'}}")
        row = lua.eval('reading(150)')
        self.assertIn('MT_BOT mission=901 ', row)
        self.assertIn('action=npc_leave_undock_granted', row)
        self.assertEqual(calls(g, 'undock'), ['undock'])
        docked_at(g, 0)
        self.assertIn('action=autopilot', lua.eval('reading(160)'))      # undocked: the built-ins fly to the target
        self.assertEqual(calls(g, 'undock'), ['undock'])

    def test_without_the_briefing_on_this_client_the_offer_is_accepted_by_the_buttons_own_call(self):
        lua, g = bot(NPC_WORLD)
        lua.execute("OFFERS={{id='9100',name='Job',kind='other/scan',faction='argon',actor=make_id('4242')}}")
        docked_at(g, 4000)
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'choose'), ['choose:2'])
        self.assertIn('npc_brief_wait', lua.eval('reading(30)'))
        lua.eval('reading(40)')                                        # the same again (no row)
        self.assertIn('action=npc_accept_signal_offer=9100', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'signal'), ['signal:accept'])     # SignalObject(client, 'accept', offer)
        self.assertEqual(calls(g, 'cancel'), ['cancel'])            # and the talk ends

    def test_an_accept_that_did_not_take_is_waited_for_then_the_talk_begins_again(self):
        lua, g = bot(NPC_WORLD)
        docked_at(g, 4000)
        lua.execute(BRIEFING)
        rows = [lua.eval('reading(%d)' % tick) for tick in (10, 20, 30)]
        self.assertIn('action=npc_accept_menu', rows[2])
        self.assertIn('action=npc_accept_wait', lua.eval('reading(40)'))     # still offered: its apply tick to come
        lua.eval('reading(50)')
        lua.eval('reading(60)')
        self.assertEqual(calls(g, 'talk:'), ['talk:4242'])
        self.assertIn('action=npc_talk_start_client=4242_talk=2', lua.eval('reading(70)'))

    def test_while_another_player_owns_the_talk_the_taker_waits_and_a_refused_start_does_not_count(self):
        lua, g = bot(NPC_WORLD + r'''
      OWNER=0
      gate.conversation_owner_status=function() return 'armed=1 why=- owner='..OWNER..' since=0 manager=1.0' end
''')
        docked_at(g, 4000)
        self.assertIn('action=npc_talk_start_client=4242_talk=1', lua.eval('reading(10)'))
        lua.execute('OWNER=2')                                         # player 2's talk took the world's conversation
        self.assertIn('action=npc_talk_busy_owner=2', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), [])                       # its job choice on this screen is not ours
        lua.execute('OWNER=0')
        self.assertIn('action=npc_talk_start_client=4242_talk=1', lua.eval('reading(30)'))
        lua.execute('OWNER=1')                                         # this player's own talk: on with it
        self.assertIn('action=npc_ask_choice=2', lua.eval('reading(40)'))

    def test_a_talk_without_the_job_choice_is_ended_and_asked_again_then_given_up(self):
        lua, g = bot(NPC_WORLD)
        lua.execute("W.options={'Goodbye'}")
        docked_at(g, 4000)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 180, 10)]
        self.assertEqual(calls(g, 'talk:'), ['talk:4242'] * 4)
        self.assertEqual(calls(g, 'cancel'), ['cancel'] * 4)
        self.assertIn('action=npc_gave_up_talks=4', rows[16])
        self.assertIsNone(lua.eval('reading(180)'))                  # done: no taker holds, the bot waits

    def test_a_station_to_come_to_is_docked_at_and_its_client_waited_for(self):
        lua, g = bot(NPC_WORLD + r'''
      X4LAN_MISSION_BOT.npc_offers={}
      X4LAN_MISSION_BOT.npc_offered(1,'wait',make_id('4000'))
''')
        serial = lua.eval('X4LAN_MISSION_BOT.npc_offers[1].serial')
        self.assertIn('action=npc_dock_start_autopilot_station=4000_flight=1', lua.eval('reading(10)'))
        docked_at(g, 4000)                                        # the flight sees the ship docked
        for tick in range(11, 20):
            lua.eval('reading(%d)' % tick)
        self.assertIn('action=npc_wait_client_station=4000', lua.eval('reading(20)'))
        # the MD asked again with the player on the station: its client, the same offer
        lua.execute("X4LAN_MISSION_BOT.npc_offered(1,'client',make_id('4242'))")
        self.assertEqual(lua.eval('X4LAN_MISSION_BOT.npc_offers[1].serial'), serial)
        self.assertIn('action=npc_talk_start_client=4242_talk=1', lua.eval('reading(30)'))
        # an offer over: the next client is a new offer
        lua.execute("X4LAN_MISSION_BOT.npc_offered(1,'gone','ended')")
        lua.execute("X4LAN_MISSION_BOT.npc_offered(1,'client',make_id('4242'))")
        self.assertEqual(lua.eval('X4LAN_MISSION_BOT.npc_offers[1].serial'), serial + 1)

    def test_docked_elsewhere_the_ship_undocks_first(self):
        lua, g = bot(NPC_WORLD)
        docked_at(g, 5000)
        self.assertIn('action=npc_undock_from=5000_granted', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertEqual(calls(g, 'talk:'), [])

    def test_flights_that_do_not_dock_end_in_giving_up(self):
        lua, g = bot(NPC_WORLD + '      X4LAN_MISSION_BOT.BOT_DOCK_LIMIT=5\n')
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 80)]
        flights = [r for r in rows if r and 'npc_dock_start' in r]
        self.assertEqual(len(flights), 3)
        self.assertTrue(any(r and 'action=npc_gave_up_flights=3_station=4000' in r for r in rows))

    def test_how_the_offer_stands_decides(self):
        lua, g = bot(NPC_WORLD)
        lua.execute("W.offer='accepted'")
        self.assertIn('action=npc_accepted_client=4242', lua.eval('reading(10)'))
        self.assertTrue(lua.eval('X4LAN_MISSION_BOT.npc_offers[1].done'))
        lua, g = bot(NPC_WORLD)
        lua.execute("W.offer='ended'")
        self.assertIn('action=npc_gone_state=ended', lua.eval('reading(10)'))
        lua, g = bot(NPC_WORLD)
        lua.execute("W.offer=nil")
        self.assertIn('action=npc_wait_state=nil', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        self.assertIn('action=npc_gone_state=nil', lua.eval('reading(30)'))

    def test_the_md_saying_gone_stops_the_taker(self):
        lua, g = bot(NPC_WORLD)
        lua.execute("X4LAN_MISSION_BOT.npc_offered(1,'gone','withdrawn')")
        self.assertEqual(lua.eval('reading(10)'), 'MT_BOT no_mission')
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_only_the_own_slots_fresh_offer_is_taken(self):
        lua, g = bot(NPC_WORLD + r'''
      X4LAN_MISSION_BOT.npc_offers={}
      X4LAN_MISSION_BOT.npc_offered(2,'client',make_id('4242'))
''')
        self.assertEqual(lua.eval('reading(10)'), 'MT_BOT no_mission')     # slot 2's offer: not this client's player's
        # an offer older than M.BOT_NPC_FRESH that no bot took is an earlier test's: left alone
        lua, g = bot(NPC_WORLD + r'''
      X4LAN_MISSION_BOT.npc_offers={}
      X4LAN_MISSION_BOT.npc_clock=function() return CLOCK end
      CLOCK=100
      X4LAN_MISSION_BOT.npc_offered(1,'client',make_id('4242'))
      CLOCK=100+X4LAN_MISSION_BOT.BOT_NPC_FRESH+1
''')
        self.assertEqual(lua.eval('reading(10)'), 'MT_BOT no_mission')
        lua.execute('CLOCK=100')
        docked_at(g, 4000)
        self.assertIn('action=npc_talk_start', lua.eval('reading(20)'))
        lua.execute('CLOCK=100000')                                   # taken by this bot: it goes on however long
        self.assertIn('action=npc_ask_choice=2', lua.eval('reading(30)'))

    def test_the_ship_stays_when_the_objective_is_aboard_the_station(self):
        lua, g = bot(NPC_WORLD)
        docked_at(g, 4000)
        lua.execute(BRIEFING)
        for tick in (10, 20, 30):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'briefing_accept'), ['briefing_accept'])
        lua.execute("MISSIONS={{id='901',name='Talk again'}}")
        g.W.target = 4000
        g.W['class'] = 'station'
        self.assertNotIn('npc_leave', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'undock'), [])


class TakerRegistryTests(unittest.TestCase):
    """X4LAN_MISSION_BOT.taker: asked while the player has no new mission, by order then name; a mission's rules after."""

    TAKERS = r'''
      MISSIONS={}
      X4LAN_MISSION_BOT.taker{name='zz_late',order=20,when=function(ctx) return ctx.kind=='offer' end,
        act=function(ctx) return 'late' end}
      X4LAN_MISSION_BOT.taker{name='zz_early',order=10,when=function(ctx) return ctx.has_ship end,
        act=function(ctx) return 'early '..ctx.plain(ctx.ship) end}
'''

    def test_the_first_taker_answers_without_a_mission_and_the_rules_with_one(self):
        lua, g = bot(self.TAKERS)
        self.assertEqual(lua.eval('reading(10)'), 'MT_BOT take=zz_early action=early_555')
        self.assertIsNone(lua.eval('reading(20)'))                    # the same again: no row
        lua.execute("MISSIONS={{id='900',name='Test mission'}}")
        self.assertIn('MT_BOT mission=900 ', lua.eval('reading(30)'))

    def test_a_taker_of_the_same_name_replaces_the_earlier_one(self):
        lua, g = bot(self.TAKERS + r'''
      X4LAN_MISSION_BOT.taker{name='zz_early',order=30,when=function(ctx) return false end,act=function(ctx) return 'x' end}
''')
        self.assertEqual(lua.eval('reading(10)'), 'MT_BOT take=zz_late action=late')
        with self.assertRaises(Exception):
            lua.execute("X4LAN_MISSION_BOT.taker{name='bad',when=function() end,act=function() end}")   # no order

    def test_no_taker_holds_the_bot_waits_as_before(self):
        lua, g = bot('      MISSIONS={}\n      X4LAN_MISSION_BOT.npc_offers={}\n')
        self.assertEqual(lua.eval('reading(10)'), 'MT_BOT no_mission')
        self.assertIsNone(lua.eval('reading(20)'))


class NpcForceMdTests(unittest.TestCase):
    """MD NpcForce (tools/dev/native_gate_bot_npcforce.xml): its ends, its hold of the stock offers, its ask."""

    def setUp(self):
        self.text = MD.read_text(encoding='utf-8')

    def test_every_end_gives_the_hold_back_first(self):
        lines = [line.strip() for line in self.text.splitlines() if line.strip()]
        ends = [i for i, line in enumerate(lines) if line == '<cancel_cue cue="NpcForce"/>']
        # unknown generator, no offer after the search, the wait's limit, the mission's end, no variant in the wait, no
        # client placed with the player on the station, the offer removed, the take limit, the limit
        self.assertEqual(len(ends), 9)
        for i in ends:
            self.assertEqual(lines[i - 1], '<include_actions ref="md.X4LAN_UiReplay.X4LAN_GmForceRelease"/>')

    def test_a_station_that_lacked_only_a_client_is_waited_at(self):
        root = ElementTree.fromstring(self.text.encode('utf-8'))
        cues = {c.get('name'): c for c in root.iter('cue')}
        near = cues['NpcForce_Wait_Near']
        self.assertEqual(near.get('checkinterval'), '3s')
        checks = [c.get('value') for c in near.iter('check_value')]
        self.assertIn('player.station == $Station or (not $OnlyDocked and $Station.attention ge attention.visible)', checks)
        self.assertEqual(cues['NpcForce_Wait_Limit'].find('delay').get('exact'), '15min')
        report = ElementTree.tostring(cues['NpcForce_Report'], encoding='unicode')
        self.assertIn('<append_to_list name="$Scenic" exact="$Station" />', report)     # the search: a station for the wait
        self.assertIn("raise_lua_event name=\"'X4LAN_NpcForce.Wait%s'.[$Slot]\" param=\"$Station\"",
                      ElementTree.tostring(cues['NpcForce_Wait'], encoding='unicode'))

    def test_the_hold_is_gmforces_own_take_and_release(self):
        # taken once, where the force begins (its root actions), before the first ask
        root = ElementTree.fromstring(self.text.encode('utf-8'))
        force = next(c for c in root.iter('cue') if c.get('name') == 'NpcForce')
        takes = [i.get('ref') for i in force.find('actions').iter('include_actions')]
        self.assertIn('md.X4LAN_UiReplay.X4LAN_GmForceTake', takes)
        self.assertEqual(self.text.count('X4LAN_GmForceTake"'), 1)
        self.assertNotIn('md.GenericMissions.Manager.$Disabled" exact=', self.text)   # only through GmForce's libraries
        # the libraries name the state cue in full, so that another script's include works on the same count
        replay = (ROOT / 'tools/dev/native_gate_ui_replay.xml').read_text(encoding='utf-8')
        self.assertIn('<mdscript name="X4LAN_UiReplay"', replay)
        for name in ('X4LAN_GmForceTake', 'X4LAN_GmForceRelease'):
            library = replay[replay.index('<library name="%s"' % name):]
            library = library[:library.index('</library>')]
            self.assertIn('md.X4LAN_UiReplay.GmForceState.$live', library)
            self.assertNotIn('"GmForceState.', library)

    def test_the_generator_is_asked_as_select_mission_asks_it(self):
        ask = next(line for line in self.text.splitlines() if 'signal_cue_instantly cue="$Cue"' in line)
        for part in ('$Location = $Station', '$ReportSignalCue = $Report', '$MissionVariant = $Variant',
                     '$RemoveOnDespawn = false'):
            self.assertIn(part, ask)
        begin = self.text[self.text.index('<cue name="NpcForce_Begin">'):]
        self.assertIn('<set_value name="$Report" exact="NpcForce_Report"/>', begin[:begin.index('</cue>')])
        root = ElementTree.fromstring(self.text.encode('utf-8'))
        self.assertEqual(root.get('name'), 'X4LAN_BotNpcForce')
        cue = next(c for c in root.iter('cue') if c.get('name') == 'NpcForce')
        self.assertEqual(cue.get('instantiate'), 'true')
        self.assertEqual(cue.get('namespace'), 'this')

    def test_the_generators_are_the_stock_select_missions(self):
        if not (GAMEDATA / 'base/md/npc_missions.xml').is_file():
            self.skipTest('no unpacked game data (X4LAN_GAMEDATA)')
        sweep = base.sweep
        stock = sweep.npc_generators(sweep.mission_catalog.scripts(GAMEDATA))
        listed = re.findall(r"\['(GM_[A-Za-z_]+)', md\.\1\.GenerateNPCMission\]", self.text)
        self.assertEqual(sorted(listed), sorted(stock))
        self.assertEqual(len(stock), 8)                               # 9.00: eight, GM_Transport_Passengers' line commented

    def test_it_ships_with_the_overlays(self):
        spec = importlib.util.spec_from_file_location('native_gate_defaults_npc_t', ROOT / 'tools/dev/native_gate_defaults.py')
        defaults = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(defaults)
        self.assertIn('md/native_gate_bot_npcforce.xml', defaults.MD_FILES)
        self.assertIn('ui/native_gate_bot_npcforce.lua', defaults.UI_FILES)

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
