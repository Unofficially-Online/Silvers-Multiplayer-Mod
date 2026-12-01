"""Plan op offer_take (tools/dev/native_gate_bot_op_offer_take.lua): this client's player takes the offer whose name is
the stock text of a text id read at run time (an accept, a guild's thread offer, a briefing's interaction button).

Mocked: the op runs under LuaJIT through K.script (tests/mission_bot_harness.py's base.lua_client()) with mocked offer
lists, texts and briefings; the order of the calls and the rows, not the game. The texts below are made up."""
import unittest

from mission_bot_harness import base


WORLD = r'''
  TEXTS={['30211:6000']='Test Thread Alpha',['30211:1']='Join the %s war',['30205:7000']='Clear \\(old\\) $SECTOR$ lanes',
         ['30215:6000']='Build Test Defence',['30215:7']='Hand over'}
  env.ReadText=function(page,id) return TEXTS[page..':'..id] or ('ReadText'..page..'-'..id) end
  -- offers: {id, name, threadtype, maintype, faction, actor id (nil: a talk), group, button text}
  OFFERS={
   {id='501',name='Join the Argon war',thread='',kind='fight',faction='argon',actor='9001',group='argon_war_holyorder',button=''},
   {id='502',name='Test Thread Alpha',thread='',kind='fight',faction='argon',actor='9001',group='argon_war_holyorder',button=''},
   {id='503',name='Test Thread Alpha',thread='sequential',kind='fight',faction='argon',actor='9002',group='argon_war_holyorder',button=''},
   {id='504',name='Clear (old) Grand Exchange lanes',thread='',kind='destroy',faction='teladi',actor='9003',group='',button='Begin'},
   {id='505',name='Join the Argon war party',thread='',kind='talk',faction='argon',actor=nil,group='',button=''},
  }
  local by_id={}
  for _,o in ipairs(OFFERS) do by_id[o.id]=o end
  MISSIONS={{id='ID: 701',name='Build Test Defence',button='Hand over'},{id='ID: 702',name='Other',button=''}}
  C.GetNumCurrentMissionOffers=function(bbs) if bbs then return #OFFERS end return 0 end
  C.GetCurrentMissionOffers=function(list,n,bbs)
    for i=1,#OFFERS do list[i-1]=tonumber(OFFERS[i].id) end
    return #OFFERS
  end
  env.GetMissionOfferDetails=function(luaid)
    local o=by_id[ids[luaid]]
    local actor=o.actor and make_id(o.actor) or nil
    return o.name,'',0,o.thread,o.kind,'sub','',o.faction,0,'',{},1,{},nil,nil,0,0,true,false,nil,0,actor
  end
  C.GetMissionGroupDetails2=function(id)
    local o=by_id[tostring(tonumber(id))]
    return {id=o and o.group or '',name='',isstory=false}
  end
  C.GetMissionBriefingButton=function(id)
    local key=tostring(tonumber(id))
    if by_id[key] then return by_id[key].button end
    for _,m in ipairs(MISSIONS) do if m.id:match('%d+')==key then return m.button end end
    return ''
  end
  C.MissionBriefingInteractButtonClicked=function(id) note('button:'..tostring(tonumber(id))) end
  env.GetNumMissions=function() return #MISSIONS end
  env.GetMissionDetails=function(i) return MISSIONS[i].id,MISSIONS[i].name end
  env.SignalObject=function(actor,name,offer) note('signal:'..tostring(ids[actor])..':'..name..':'..tostring(ids[offer])) end
  tools={env=env,C=C,missions=X4LAN_UI_REPLAY_CORE.mission_tools(C,env)}
  function take(...)
    local entry={1,'offer_take',...}
    local by=X4LAN_UI_REPLAY_CORE.script({entry},0,tools)
    return by[1][1].call()
  end
'''


def world():
    lua, g = base.lua_client()
    lua.execute(WORLD)
    return lua, g


def calls(g):
    return base.values(g.calls)


class OfferTakeTests(unittest.TestCase):

    def test_the_op_is_a_players_call_not_a_fixture(self):
        lua, g = world()
        lua.execute("by=X4LAN_UI_REPLAY_CORE.script({{5,'offer_take',30211,6000}},0,tools)")
        self.assertIsNone(lua.eval('by[5][1].canonical'))
        self.assertIsNone(lua.eval('by[5][1].scoped'))

    def test_the_exact_name_of_the_text_id_is_accepted_through_its_actor(self):
        lua, g = world()
        row = lua.eval('take(30211,6000)')
        self.assertEqual(row, 'accepted fight/sub argon Test_Thread_Alpha id=502 group=argon_war_holyorder')
        self.assertEqual(calls(g), ['signal:9001:accept:502'])
        self.assertTrue(lua.eval("tools.missions.marked['502']"))

    def test_a_thread_take_skips_the_single_mission_of_the_same_name(self):
        lua, g = world()
        row = lua.eval("take(30211,6000,'thread','argon_war_holyorder')")
        self.assertEqual(row, 'accepted fight/sub argon Test_Thread_Alpha id=503 thread=sequential group=argon_war_holyorder')
        self.assertEqual(calls(g), ['signal:9002:accept:503'])

    def test_a_group_thread_without_a_text_id_is_its_first_thread_offer(self):
        lua, g = world()
        self.assertIn('id=503', lua.eval("take(0,0,'thread','argon_war_holyorder')"))
        lua, g = world()
        self.assertTrue(lua.eval("take(0,0,'thread','teladi_guild')").startswith('none text=0:0 offers=5'))
        self.assertEqual(calls(g), [])

    def test_the_same_entry_again_takes_nothing_more(self):
        lua, g = world()
        lua.eval("take(30211,6000,'thread')")
        self.assertEqual(lua.eval("take(30211,6000,'thread')"), 'done 30211:6000:thread:')
        self.assertEqual(calls(g), ['signal:9002:accept:503'])

    def test_placeholders_and_escapes_of_the_text_match_any_words(self):
        lua, g = world()
        self.assertIn('id=504', lua.eval('take(30205,7000)'))
        self.assertEqual(calls(g), ['signal:9003:accept:504'])
        # 'Join the %s war' matches 501 and the talk offer 505; the first in the lists' order wins
        lua, g = world()
        self.assertIn('id=501', lua.eval('take(30211,1)'))

    def test_an_offer_without_an_actor_is_named_as_a_talk(self):
        lua, g = world()
        lua.execute("OFFERS[1].actor=nil")
        self.assertEqual(lua.eval('take(30211,1)'), 'talk fight/sub Join_the_Argon_war')
        self.assertEqual(calls(g), [])
        self.assertIsNone(lua.eval("tools.missions.offer_take_done['30211:1:accept:']"))

    def test_a_missing_text_takes_nothing(self):
        lua, g = world()
        self.assertEqual(lua.eval('take(30211,9999)'), 'no_text 30211:9999')
        self.assertEqual(calls(g), [])

    def test_the_briefing_button_of_an_offer(self):
        lua, g = world()
        self.assertEqual(lua.eval("take(30205,7000,'button')"), 'button offer Clear_(old)_Grand_Exchange_lanes id=504')
        self.assertEqual(calls(g), ['button:504'])
        lua, g = world()
        self.assertEqual(lua.eval("take(30211,6000,'button')"), 'no_button Test_Thread_Alpha')
        self.assertEqual(calls(g), [])

    def test_the_briefing_button_of_a_mission_by_its_name_or_its_button_text(self):
        lua, g = world()
        self.assertEqual(lua.eval("take(30215,6000,'button')"), 'button mission Build_Test_Defence id=701')
        self.assertEqual(lua.eval("take(30215,7,'button')"), 'button mission Build_Test_Defence id=701')
        self.assertEqual(calls(g), ['button:701', 'button:701'])

    def test_a_wrong_way_or_no_text_id_is_refused(self):
        lua, g = world()
        with self.assertRaises(Exception):
            lua.eval("take(30211,6000,'grab')")
        with self.assertRaises(Exception):
            lua.eval('take(0,0)')

    def test_the_match_ranks(self):
        lua, g = world()
        match = lua.eval('X4LAN_MISSION_BOT.offer_take_match')
        self.assertEqual(match('A  name ', 'A name'), 2)
        self.assertEqual(match('Deliver 5 Energy Cells', 'Deliver %1 %2'), 1)
        self.assertEqual(match('Anything', '%s'), 0)
        self.assertEqual(match('lanes Clear', 'Clear $X$ lanes'), 0)


if __name__ == '__main__':
    unittest.main()
