"""Reader and rule crew (tools/dev/native_gate_bot_crew.lua). Mocked: tests/mission_bot_harness.py (the order of the
calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# A crew mission (900, generic/transport) whose station 777 asks for people: W.requests holds {mission, amount,
# {{skill, level}, ...}} entries as GetRequestedMissionNPCs gives them, W.threads a submission's thread. W.people holds a
# station's people ({id, fee, levels, offering}); talking to one offers DefaultComm's 'Hire (fee)' choice (W.offers_hire),
# choosing it opens the map in hire mode for that person (MAP), and its Hire counts the person for the mission
# (W.counts: the request's amount falls). W.docked_at is the station the docked ship is in (GetContextByClass),
# W.stations the sector's other stations, W.dist_to their distances, W.hostile and W.no_docks their kinds.
CREW_WORLD = r'''
      W.class='station'
      W.subtype='transport'
      W.text='Acquire: Pilots: 2'
      W.max=2
      W.dist=5000.0
      W.requests={{'900',2,{{'piloting',3},{'morale',3}}}}
      W.threads={}
      W.people={}
      W.docked_at=nil
      W.money=100000
      W.hire_text='Hire ($FEE$ Cr)'
      W.offers_hire=true
      W.opens_map=true
      W.counts=true
      W.stations={}
      W.dist_to={}
      W.hostile={}
      W.no_docks={}
      W.discounts={}
      local function digits(id)
        if type(id)=='userdata' then
          return ids[id]
        end
        return tostring(id):match('(%d+)')
      end
      local function person_of(id)
        local wanted=digits(id)
        for _,list in pairs(W.people) do
          for _,person in ipairs(list) do
            if person[1]==wanted then
              return person
            end
          end
        end
      end
      C.GetNumSkills=function() return 5 end
      C.GetNumRequestedMissionNPCs=function(station) return #W.requests end
      C.GetRequestedMissionNPCs=function(entries,count,station)
        for i,request in ipairs(W.requests) do
          local entry=entries[i-1]
          entry.missionid=tonumber(request[1])+0ULL
          entry.amount=request[2]
          entry.numskills=#request[3]
          for j,skill in ipairs(request[3]) do
            entry.skills[j-1].id=skill[1]
            entry.skills[j-1].value=skill[2]
          end
        end
        return #W.requests
      end
      C.GetMissionIDDetails=function(m)
        return {threadMissionID=tonumber(W.threads[digits(m)] or 0)+0ULL}
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        return W.dist_to[digits(b)] or base_distance(a,b)
      end
      env.GetNPCs=function(station)
        local out={}
        for _,person in ipairs(W.people[digits(station)] or {}) do
          out[#out+1]=make_id(person[1])
        end
        return out
      end
      env.GetNPCBlackboard=function(npc,name)
        local person=person_of(npc)
        if name=='$HiringFee' then
          return person and person[2]
        end
        if name=='$MissionOfferState' then
          return person and person[4]
        end
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='skills' then
          local list={}
          for name,level in pairs(person_of(id)[3]) do
            list[#list+1]={name=name,value=level}
          end
          return list
        end
        if a=='hiringdiscounts' then
          return W.discounts
        end
        if a=='isenemy' and b=='isdock' then
          return W.hostile[digits(id)]==true,W.no_docks[digits(id)]~=true
        end
        return base_data(id,a,b)
      end
      env.GetContextByClass=function(id,class,include)
        if digits(id)=='555' then
          return W.docked and W.docked_at and make_id(W.docked_at) or nil
        end
        return make_id('777')
      end
      env.GetContainedStations=function(sector,flag)
        local out={}
        for _,station in ipairs(W.stations) do
          out[#out+1]=make_id(station)
        end
        return out
      end
      env.GetPlayerMoney=function() return W.money end
      local base_text=env.ReadText
      env.ReadText=function(page,id)
        if page==1002 and id==3014 then
          return W.hire_text
        end
        return base_text(page,id)
      end
      MAP={name='MapMenu',mode=nil,modeparam={}}
      MAP.buttonHire=function()
        local data=MAP.contextMenuData
        note('hire:'..tostring(data.hireObject)..':'..tostring(data.hireRole)..':'..tostring(data.hireIsMission)..
          ':'..string.format('%.2f',MAP.hiringdiscounts.totalfactor))
        if W.counts then
          W.requests[1][2]=W.requests[1][2]-1
        end
        MAP.mode=nil
        W.options={}
      end
      env.Menus={MAP}
      local talking
      local base_talk=env.StartConversationFromMenu
      env.StartConversationFromMenu=function(kind,npc)
        base_talk(kind,npc)
        talking=npc
        W.options={'Where can I find...','Goodbye'}
        if W.offers_hire then
          W.options={'Hire (3,000 Cr)','Where can I find...','Goodbye'}
        end
      end
      local base_select=env.SelectDialogOption
      env.SelectDialogOption=function(i)
        base_select(i)
        if W.opens_map and W.options[i]=='Hire (3,000 Cr)' then
          MAP.mode='hire'
          MAP.modeparam={'g_hire',talking,true}
          W.options={}
        end
      end
      local base_cancel=env.CancelConversation
      env.CancelConversation=function()
        base_cancel()
        MAP.mode=nil
        W.options={}
      end
'''

# 41 lacks the piloting, 43 the morale; 42 has both (and costs more than 41).
PEOPLE_777 = "W.people['777']={{'41',1000,{piloting=2,morale=4}},{'42',3000,{piloting=4,morale=3}},{'43',2000,{piloting=5,morale=1}}}"


def crew_bot(lua_setup='', **world):
    """The bot world of the harness with a crew mission, then `lua_setup` (Lua run once the world is made)."""
    lua, g = bot(CREW_WORLD, **world)
    if lua_setup:
        lua.execute(lua_setup)
    return lua, g


def docked_at(station):
    return "W.docked=true W.docked_at='%s'" % station


class CrewReaderTests(unittest.TestCase):
    """The request of the objective's station for this mission, in ctx and in the row."""

    def test_the_request_of_this_mission_is_read_and_named_in_the_row(self):
        lua, g = crew_bot("W.requests={{'901',1,{{'engineering',6}}},{'900',2,{{'piloting',3},{'morale',3}}}}")
        row = lua.eval('reading(10)')
        self.assertIn(' crew=2:piloting>=3,morale>=3 ', row)
        self.assertIn('action=crew_dock_at=777_flight=1_dock_start_autopilot', row)

    def test_a_submission_of_this_mission_is_served_by_its_own_id(self):
        lua, g = crew_bot(docked_at('777') + "\nW.requests={{'905',1,{{'piloting',3}}}} W.threads={['905']='900'}\n" +
                          PEOPLE_777)
        for t in (10, 20, 30):
            lua.eval('reading(%d)' % t)
        self.assertEqual(calls(g, 'hire:'), ['hire:777ULL:905:true:1.00'])   # the thread's step is the role

    def test_another_missions_request_leaves_the_station_to_the_station_rule(self):
        lua, g = crew_bot("W.requests={{'901',2,{{'piloting',3}}}}")
        row = lua.eval('reading(10)')
        self.assertNotIn('crew=', row)
        self.assertIn('action=dock_start_autopilot', row)                   # the built-in station rule, as before

    def test_a_world_without_the_export_asks_for_nobody(self):
        lua, g = crew_bot('C.GetNumRequestedMissionNPCs=nil')
        row = lua.eval('reading(10)')
        self.assertNotIn('crew=', row)
        self.assertNotIn('reader_error', row)


class CrewHireTests(unittest.TestCase):
    """Docked: a person whose skills reach the levels is hired into the mission, as a person's talk and clicks do."""

    def test_docked_the_cheapest_person_who_will_do_is_hired_into_the_mission(self):
        lua, g = crew_bot(docked_at('777') + '\n' + PEOPLE_777 + "\nW.discounts={{amount=10}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=crew_talk_npc=42_fee=3000_skills=piloting:4,morale:3_at=777', row)
        self.assertEqual(calls(g, 'talk:'), ['talk:42'])
        self.assertIn('action=crew_choose_hire_npc=42_option=1', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose:'), ['choose:1'])
        self.assertIn('action=crew_hire_npc=42_fee=3000_to=777_mission=900', lua.eval('reading(30)'))
        # the mission's station as the hire's target, the mission's ID as its role, the station's discounts
        self.assertEqual(calls(g, 'hire:'), ['hire:777ULL:900:true:0.90'])
        row = lua.eval('reading(40)')
        self.assertIn('action=crew_delivered_npc=42_left=1', row)
        self.assertIn(' crew=1:', row)
        self.assertEqual(calls(g, 'cancel'), [])
        self.assertEqual(calls(g, 'autopilot'), [])                         # docked: nothing flies
        self.assertEqual(calls(g, 'undock'), [])

    def test_short_of_money_the_wallet_cheat_comes_before_the_talk(self):
        lua, g = crew_bot(docked_at('777') + '\n' + PEOPLE_777 + '\nW.money=500')
        self.assertIn('action=crew_wallet_credits=13000_npc=42', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet'])
        self.assertEqual(calls(g, 'talk:'), [])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'talk:'), ['talk:42'])
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet'])              # once for that person

    def test_a_talk_without_the_hire_choice_ends_and_the_next_person_is_asked(self):
        lua, g = crew_bot(docked_at('777') + '\n' + PEOPLE_777 +
                          "\ntable.insert(W.people['777'],{'44',5000,{piloting=6,morale=6}})\nW.offers_hire=false")
        lua.eval('reading(10)')
        for t in (20, 30):
            lua.eval('reading(%d)' % t)
        self.assertEqual(calls(g, 'cancel'), [])                            # it waits M.BOT_TRY_READINGS readings
        self.assertIn('action=crew_give_up_npc=42_why=no_hire_choice', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])
        lua.eval('reading(50)')
        self.assertEqual(calls(g, 'talk:'), ['talk:42', 'talk:44'])
        self.assertEqual(calls(g, 'choose:'), [])

    def test_no_hire_map_ends_the_talk(self):
        lua, g = crew_bot(docked_at('777') + '\n' + PEOPLE_777 + '\nW.opens_map=false')
        for t in (10, 20, 30, 40):
            lua.eval('reading(%d)' % t)
        self.assertIn('action=crew_give_up_npc=42_why=no_hire_map', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'hire:'), [])

    def test_a_hire_that_is_not_counted_is_given_up_for_the_next_person(self):
        lua, g = crew_bot(docked_at('777') + '\n' + PEOPLE_777 +
                          "\ntable.insert(W.people['777'],{'44',5000,{piloting=6,morale=6}})\nW.counts=false")
        for t in (10, 20, 30, 40, 50):
            lua.eval('reading(%d)' % t)
        self.assertIn('action=crew_give_up_npc=42_why=not_counted', lua.eval('reading(60)'))
        lua.eval('reading(70)')
        self.assertEqual(calls(g, 'talk:'), ['talk:42', 'talk:44'])

    def test_a_hire_button_that_raises_gives_the_person_up_once(self):
        lua, g = crew_bot(docked_at('777') + '\n' + PEOPLE_777 + "\nMAP.buttonHire=function() error('no holomap') end")
        for t in (10, 20):
            lua.eval('reading(%d)' % t)
        self.assertIn('action=crew_give_up_npc=42_why=hire_error:', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])                    # the hire map closes with its talk
        lua.eval('reading(40)')
        self.assertEqual(calls(g, 'talk:'), ['talk:42'])                    # not pressed again: nobody else will do

    def test_people_with_a_mission_offer_or_without_a_fee_are_not_asked(self):
        lua, g = crew_bot(docked_at('777') +
                          "\nW.people['777']={{'45',800,{piloting=9,morale=9},'offering'},{'46',0,{piloting=9,morale=9}}," +
                          "{'47',900,{piloting=9,morale=9}}}")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'talk:'), ['talk:47'])

    def test_docked_at_another_station_its_people_are_hired_for_the_missions_station(self):
        # the bot's docking flight docked there (state.docked_at): the undock rule (200) would undock at once
        lua, g = crew_bot(docked_at('600') + "\nW.people['600']={{'61',2500,{piloting=7,morale=4}}}\n" +
                          "X4LAN_MISSION_BOT.reader{name='zz_docked',order=1,read=function(ctx) ctx.state.docked_at='600' end}")
        for t in (10, 20, 30):
            lua.eval('reading(%d)' % t)
        self.assertEqual(calls(g, 'talk:'), ['talk:61'])
        self.assertEqual(calls(g, 'hire:'), ['hire:777ULL:900:true:1.00'])
        self.assertEqual(calls(g, 'undock'), [])                            # the undock rule did not take it away


class CrewSearchTests(unittest.TestCase):
    """Nobody to hire: the mission's station, then the nearest stations of its sector."""

    def test_near_the_missions_station_the_ship_docks_there(self):
        lua, g = crew_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=crew_dock_at=777_flight=1_dock_start_autopilot', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])

    def test_far_from_the_missions_station_the_approach_rule_flies_there(self):
        lua, g = crew_bot(dist=50000.0)
        row = lua.eval('reading(10)')
        self.assertIn(' crew=2:', row)
        self.assertIn('action=autopilot ', row)                             # the built-in approach

    def test_nobody_who_will_do_the_ship_undocks_for_the_nearest_station_and_docks_there(self):
        lua, g = crew_bot(docked_at('777') + "\nW.people['777']={{'41',1000,{piloting=2,morale=4}}}\n" +
                          "W.stations={'777','778','779','780','781'}\n" +
                          "W.dist_to={['778']=30000.0,['779']=8000.0,['780']=1000.0,['781']=2000.0}\n" +
                          "W.hostile={['780']=true} W.no_docks={['781']=true}")
        row = lua.eval('reading(10)')
        self.assertIn('action=crew_nobody_here_at=777_wanted=piloting>=3,morale>=3_hireable=1_next=779_undock_granted', row)
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertIn('action=crew_undocking_at=777', lua.eval('reading(20)'))    # X4 still holds it: no second undock
        self.assertEqual(calls(g, 'undock'), ['undock'])
        lua.execute('W.docked=false W.docked_at=nil')
        self.assertIn('action=crew_dock_at=779_flight=1_dock_start_autopilot', lua.eval('reading(30)'))
        lua.execute("W.docked=true W.docked_at='779' W.people['779']={{'71',4000,{piloting=3,morale=3}}}")
        lua.eval('reading(31)')                                             # the docking flight sees it docked
        lua.eval('reading(40)')
        self.assertEqual(calls(g, 'talk:'), ['talk:71'])

    def test_docked_where_x4_names_no_station_it_undocks_before_any_docking_flight(self):
        lua, g = crew_bot('W.docked=true W.docked_at=nil')
        row = lua.eval('reading(10)')
        self.assertIn('action=crew_nobody_here_at=?_wanted=piloting>=3,morale>=3_hireable=0_next=777_undock_granted', row)
        self.assertEqual(calls(g, 'autopilot'), [])                         # no docking flight from a docked ship
        lua.execute('W.docked=false')
        self.assertIn('action=crew_dock_at=777_flight=1_dock_start_autopilot', lua.eval('reading(20)'))

    def test_a_station_beyond_the_docking_range_is_flown_to_first(self):
        lua, g = crew_bot(docked_at('777') + "\nW.stations={'778'} W.dist_to={['778']=30000.0}")
        lua.eval('reading(10)')
        lua.execute('W.docked=false W.docked_at=nil')
        self.assertIn('action=crew_fly_to=778_distance=30000', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:778'])
        lua.execute('W.dist=60000.0')                                       # far from the mission's station meanwhile
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:778'])          # still the search's, flying already

    def test_a_station_two_docking_flights_did_not_reach_is_passed_over(self):
        lua, g = crew_bot('X4LAN_MISSION_BOT.BOT_DOCK_LIMIT=3')
        self.assertIn('flight=1', lua.eval('reading(10)'))
        for t in range(11, 20):
            lua.eval('reading(%d)' % t)                                     # the flight ends at its limit, undocked
        self.assertIn('flight=2', lua.eval('reading(20)'))
        for t in range(21, 30):
            lua.eval('reading(%d)' % t)
        row = lua.eval('reading(30)')
        self.assertIn('action=crew_dock_refused_at=777_flights=2_next=nil', row)
        self.assertIn('action=crew_nobody_qualifies_wanted=piloting>=3,morale>=3_searched=1', lua.eval('reading(40)'))

    def test_with_every_station_looked_at_it_stays_and_asks_newcomers(self):
        lua, g = crew_bot(docked_at('777') + "\nW.people['777']={{'41',1000,{piloting=2,morale=4}}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=crew_nobody_qualifies_at=777_wanted=piloting>=3,morale>=3_hireable=1_searched=1', row)
        self.assertEqual(calls(g, 'undock'), [])
        lua.execute("table.insert(W.people['777'],{'48',1500,{piloting=3,morale=5}})")
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'talk:'), ['talk:48'])


class CrewNotTakenTests(unittest.TestCase):
    """The cases the rule must leave to others."""

    def test_a_hostile_missions_station_is_neither_docked_at_nor_shot(self):
        lua, g = crew_bot(enemy=True)
        row = lua.eval('reading(10)')
        self.assertIn('action=crew_nobody_qualifies_wanted=piloting>=3,morale>=3_searched=0', row)
        self.assertEqual(calls(g, 'target:'), [])
        self.assertNotIn('aim:2:1', calls(g, 'aim'))
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_a_ship_target_is_not_a_crew_mission(self):
        lua, g = crew_bot("W.class='ship' W.subtype='destroy'", dist=800.0)
        row = lua.eval('reading(10)')
        self.assertNotIn('crew', row)
        self.assertRegex(row, r'action=\S*fire')

    def test_a_place_objective_is_not_a_crew_mission(self):
        lua, g = crew_bot('W.target=0', max=0)
        row = lua.eval('reading(10)')
        self.assertNotIn('crew', row)
        self.assertIn('action=guidance_autopilot', row)

    def test_a_bare_reading_without_a_request_is_not_taken(self):
        lua, g = crew_bot()
        name = lua.eval("X4LAN_MISSION_BOT.choose({kind='object',state={},near=true,words={transport=true},class='station',"
                        "fight=false,wares={},is_docked=function() return false end}).name")
        self.assertEqual(name, 'station')
        self.assertEqual(lua.eval("X4LAN_MISSION_BOT.choose({kind='object',class='station',crew_request={mission='9'},"
                                  "near=true,state={},is_docked=function() return false end}).name"), 'crew')


if __name__ == '__main__':
    unittest.main()
