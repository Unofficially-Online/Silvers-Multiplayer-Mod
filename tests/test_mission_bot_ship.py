"""Rule ship (tools/dev/native_gate_bot_ship.lua, reads in native_gate_bot_ship_find.lua): a mission whose wares or
people do not fit the player's ship buys one that has the storage, waits for the build and takes its seat.
Mocked: tests/mission_bot_harness.py, with the build family's real script op 'buy' (native_gate_ui_build_core.lua K.script)
on a mocked commit scope. The order of the calls and the rows, not the game."""
from pathlib import Path
import unittest

from mission_bot_harness import base, bot, calls

ROOT = Path(__file__).resolve().parents[1]
BUILD_CORE = (ROOT / 'tools/dev/native_gate_ui_build_core.lua').read_text(encoding='utf-8')

CONTAINER_M = 'ship_arg_m_trans_container_01_a_macro'
CONTAINER_L = 'ship_arg_l_trans_container_01_a_macro'
FIGHTER_S = 'ship_arg_s_fighter_01_a_macro'
PASSENGER_S = 'ship_arg_s_scout_01_a_macro'

# The player's ship 555 (a fighter with 50 m3 of container storage) in sector s1 of cluster c7; the wharf 3001 in s1
# (an M and an L container freighter, a fighter, a scout), the shipyard 3002 in the cluster (an L freighter only), the
# wharf 3003 in cluster c8. A bought ship becomes ship 8888, first on the slip (a build task), then in the fleet. The
# player: seated in SHIP.occupied, in container SHIP.container, in room SHIP.room; the transporter's targets TARGETS
# (their ship or station by CONTEXT); the cockpit room 9001 of ship 8888 has its seat at Connection03.
SHIP_WORLD = BUILD_CORE + r'''
      local CREW_TYPES={'typedef struct { int unused; } CrewTransferInfo2;','typedef struct { int unused; } AddBuildTask6Container;'}
      for _,line in ipairs(CREW_TYPES) do
        pcall(ffi.cdef,line)
      end
      SHIP={occupied=555,container=555,room=0,money=1000000,people=0,slot=1,refuse=false,
            storage={{transport='container',capacity=50}},new_storage={{transport='container',capacity=8000}}}
      MACROS={[3001]={CONTAINER_M,CONTAINER_L,FIGHTER_S,PASSENGER_S},[3002]={CONTAINER_L},[3003]={CONTAINER_M}}
      MACRO={[CONTAINER_M]={class='ship_m',purpose='trade',tags={container=true},capacity=8000,people=4},
             [CONTAINER_L]={class='ship_l',purpose='trade',tags={container=true},capacity=20000,people=10},
             [FIGHTER_S]={class='ship_s',purpose='fight',tags={container=true},capacity=60,people=0},
             [PASSENGER_S]={class='ship_s',purpose='auxiliary',tags={},capacity=0,people=2}}
      STATIONS={s1={'3001'},c7={'3001','3002'},c8={'3003'}}
      YARD={['3001']={wharf=true,sector='s1',owner='argon'},['3002']={shipyard=true,sector='s1',owner='argon'},
            ['3003']={wharf=true,sector='s9',owner='teladi'}}
      TASKS={}
      FLEET={555}
      TARGETS={}
      CONTEXT={}
      SEAT_TYPES={'transporter','controlposition'}
      -- the control positions of slots (component digits..'/'..connection); the cockpit 9001's pilot seat
      POSITIONS={['9001/Connection03']='aipilot'}
      -- the hulls' trade licences (ware -> licence) and the licences the player holds (licence..'/'..faction)
      LICENCE={}
      HELD={}
      LOCKED={}
      W.volume=2
      W.transport='container'
      W.objtype=''
      W.step=0
      W.steps=0
      local HULL_PRICE=200000
      local BUILD_TOKEN=77ULL

      -- the objective reader's reads (native_gate_bot_objective.lua)
      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      C.GetMissionIDDetails=function(m)
        return {activeBriefingStep=W.step,numBriefingObjectives=W.steps}
      end
      C.GetMissionObjectiveStep3=function(m,i)
        return {actiontext=nil}
      end
      env.HasLicence=function(who,licence,faction)
        return who=='player' and HELD[licence..'/'..tostring(faction)]==true
      end

      -- the storage and the people capacity of the ships and the macros
      local function storage_of(ship)
        if tonumber(ship)==555 then
          return SHIP.storage
        end
        if tonumber(ship)==8888 then
          return SHIP.new_storage
        end
        return {}
      end
      C.GetNumCargoTransportTypes=function(ship,merge)
        return #storage_of(ship)
      end
      C.GetCargoTransportTypes=function(buffer,count,ship,merge,after)
        for i,entry in ipairs(storage_of(ship)) do
          buffer[i-1].transport=entry.transport
          buffer[i-1].capacity=entry.capacity
        end
        return #storage_of(ship)
      end
      C.GetPeopleCapacity=function(id,macro,pilot)
        if macro~='' then
          return MACRO[macro].people
        end
        return SHIP.people
      end

      -- the yards and what they build
      C.GetNumContainerBuilderMacros=function(station)
        return #(MACROS[tonumber(station)] or {})
      end
      C.GetContainerBuilderMacros=function(buffer,count,station)
        local list=MACROS[tonumber(station)] or {}
        for i,macro in ipairs(list) do
          buffer[i-1]=macro
        end
        return #list
      end
      C.GetMacroClass=function(macro)
        return MACRO[macro].class
      end
      C.GetBuildWarePrice=function(station,ware)
        return HULL_PRICE
      end
      env.GetMacroData=function(macro,first,second)
        if first=='ware' then
          return 'ware_'..macro
        end
        return MACRO[macro].purpose,MACRO[macro].tags
      end
      env.GetLibraryEntry=function(library,macro)
        note('library:'..library)
        return {storagecapacity=MACRO[macro].capacity}
      end
      env.GetPlayerMoney=function()
        return SHIP.money
      end
      env.GetContainedStations=function(space,flag)
        local out={}
        for _,digits in ipairs(STATIONS[space] or {}) do
          out[#out+1]=make_id(digits)
        end
        return out
      end
      env.GetClusters=function(known)
        return {'c7','c8'}
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,first,second,third)
        local digits=ids[id] or tostring(id)
        local yard=YARD[digits]
        if yard and first=='isshipyard' then
          return yard.shipyard==true,yard.wharf==true,false,yard.owner
        end
        if yard and first=='sectorid' then
          return yard.sector
        end
        if digits=='555' and first=='sectorid' then
          return 's1','c7'
        end
        if digits=='8888' and first=='macro' then
          return SHIP.built_macro
        end
        return base_data(id,first,second)
      end
      local base_ware=env.GetWareData
      env.GetWareData=function(ware,key)
        if key=='volume' then
          return W.volume
        end
        if key=='tradelicence' then
          -- the configuration's licence read: licence, blueprint-only, research precursors, limited
          return LICENCE[ware] or '',LOCKED[ware]=='blueprint',LOCKED[ware]=='research' and {'research_x'} or {},
            LOCKED[ware]=='limited'
        end
        if key=='transport' and not ware:find('^inv_') then
          return W.transport
        end
        return base_ware(ware,key)
      end

      -- where the player is
      C.GetPlayerOccupiedShipID=function()
        return SHIP.occupied+0ULL
      end
      C.GetPlayerContainerID=function()
        return SHIP.container+0ULL
      end
      C.GetContextByClass=function(id,class,self)
        if tonumber(id)==1 and class=='room' then
          return SHIP.room+0ULL
        end
        if tonumber(id)==1 and class=='cockpit' then
          return (SHIP.cockpit or 0)+0ULL
        end
        if tonumber(id)==555 and class=='container' then
          local station=W.docked and W.docked_at or 0
          return station+0ULL
        end
        local known=CONTEXT[tonumber(id)] or {}
        return (known[class] or 0)+0ULL
      end
      C.GetRoomForTransporter=function(slot)
        return slot.component
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,class)
        if tonumber(id)==9001 then
          return class=='cockpit'
        end
        return base_class(id,class)
      end

      -- the build: the player's tasks at the yard and the fleet
      local function tasks_of(progress)
        local list={}
        for _,task in ipairs(TASKS) do
          if task.building==progress then
            list[#list+1]=task
          end
        end
        return list
      end
      C.GetNumBuildTasks=function(station,module,progress,upgrade)
        return #tasks_of(progress)
      end
      C.GetBuildTasks=function(buffer,count,station,module,progress,upgrade)
        local list=tasks_of(progress)
        for i,task in ipairs(list) do
          buffer[i-1].factionid=task.faction
          buffer[i-1].macro=task.macro
          buffer[i-1].component=task.component+0ULL
        end
        return #list
      end
      C.GetNumAllFactionShips=function(faction)
        return #FLEET
      end
      C.GetAllFactionShips=function(buffer,count,faction)
        for i,ship in ipairs(FLEET) do
          buffer[i-1]=ship+0ULL
        end
        return #FLEET
      end
      C.AddBuildTask6=function(station,object,macro,loadout,price,crew,immediate,name,info)
        note('AddBuildTask6:'..tonumber(station)..':'..macro..':'..tostring(price)..':'..name)
        if SHIP.refuse then
          return 0ULL
        end
        -- SHIP.lost: a task whose ship never shows (no component, not in the fleet)
        TASKS[#TASKS+1]={faction='player',macro=macro,component=SHIP.lost and 0 or 8888,building=true}
        if not SHIP.lost then
          FLEET[#FLEET+1]=8888
        end
        SHIP.built_macro=macro
        return BUILD_TOKEN
      end
      C.SetBuildTaskTransferredMoney=function(id,price)
        note('task_money:'..tostring(id)..':'..tostring(price))
      end
      env.TransferPlayerMoneyTo=function(price,station)
        note('pay:'..tostring(price)..':'..tonumber(station))
      end

      -- boarding: Get Up, the transporter, the seat's action
      C.GetUp=function()
        note('getup')
        return true
      end
      C.TransportPlayerToTarget=function(slot)
        note('transport:'..tonumber(slot.component)..':'..ffi.string(slot.connection))
      end
      C.GetNumCompSlotPlayerActions=function(slot)
        if tonumber(slot.component)==9001 and ffi.string(slot.connection)=='Connection03' then
          return #SEAT_TYPES
        end
        return 0
      end
      C.GetCompSlotPlayerActions=function(buffer,count,slot)
        for i,kind in ipairs(SEAT_TYPES) do
          buffer[i-1].id=i+3
          buffer[i-1].type=kind
          -- not possible: X4's check reads the crosshair, which is not on the seat
          buffer[i-1].ispossible=false
        end
        return #SEAT_TYPES
      end
      C.GetCompSlotControlPosition=function(component,connection)
        return POSITIONS[tostring(tonumber(component))..'/'..connection] or ''
      end
      C.PerformCompSlotPlayerAction=function(slot,id)
        note('seat:'..tonumber(slot.component)..':'..ffi.string(slot.connection)..':'..id)
        return true
      end

      -- the build family's session and tools (the commit scope only notes its name)
      build_session={with_scope=function(name,fn)
        note('scope:'..name)
        return fn()
      end}
      build_tools={ffi=ffi,C=C,env=env,loadout=function(station,macro)
        note('loadout:'..macro)
        return 'preset'
      end}
      tools.build={session=build_session,tools=build_tools,script=X4LAN_UI_BUILD_CORE.script}
      tools.transport_targets=function()
        return TARGETS
      end
      tools.own_slot=SHIP.slot
'''.replace('CONTAINER_M', repr(CONTAINER_M)).replace('CONTAINER_L', repr(CONTAINER_L)) \
   .replace('FIGHTER_S', repr(FIGHTER_S)).replace('PASSENGER_S', repr(PASSENGER_S))




def ship_bot(wares=(('foodrations', 300),), **world):
    """A delivery at a place (no target object) whose wares are `wares`, in the ship world."""
    settings = dict(target=0, subtype='deliver', max=0, dist=20000.0, docked=False)
    settings.update(world)
    lua, g = bot(SHIP_WORLD, **settings)
    lua.execute('W.delivery={%s}' % ','.join("{'%s',%d}" % ware for ware in wares))
    return lua, g


def docked_at_wharf(lua, g):
    g.W.docked = True
    g.W.docked_at = 3001


class ShipNeedTests(unittest.TestCase):
    """When the rule takes a mission, and when it leaves it to the others."""

    def test_wares_too_big_for_the_hold_choose_the_nearest_wharfs_freighter(self):
        lua, g = ship_bot()
        row = lua.eval('reading(10)')
        # 300 + 2 spare units of 2 m3: 604 m3 against 50; the M freighter of the wharf in the player's sector
        self.assertIn('action=ship_need_container=604/50_yard=3001/sector_macro=%s_class=ship_m_hold=8000' % CONTAINER_M, row)
        self.assertIn('library:shiptypes_m', base.values(g.calls))
        self.assertEqual(calls(g, 'toggle'), [])                    # the guidance flight waits

    def test_a_hold_that_takes_the_wares_needs_no_ship(self):
        lua, g = ship_bot()
        lua.execute("SHIP.storage={{transport='container',capacity=5000}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=guidance_autopilot', row)
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    def test_a_storage_list_that_cannot_be_read_is_no_need(self):
        lua, g = ship_bot()
        lua.execute('C.GetNumCargoTransportTypes=nil')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_fight_mission_with_wares_is_not_taken(self):
        lua, g = ship_bot(subtype='destroy')
        self.assertNotIn('action=ship', lua.eval('reading(10)'))

    def test_items_need_no_hold(self):
        lua, g = ship_bot(wares=(('inv_spacefly_eggs', 3),))
        self.assertNotIn('action=ship', lua.eval('reading(10)'))

    def test_a_ware_list_of_a_reader_counts_too(self):
        lua, g = ship_bot(wares=())
        lua.execute(r'''X4LAN_MISSION_BOT.reader{name='zz_briefing',order=20,read=function(ctx)
          ctx.zz_briefing_wares={{ware='medicalsupplies',amount=500,inventory=false}} end}''')
        self.assertIn('action=ship_need_container=1004/50', lua.eval('reading(10)'))

    @staticmethod
    def supply_list(name):
        """A reader that lists GM_LargeSupply's wares as they were live on 24 Nov (180 medical supplies of 2 m3, 192 soja
        husk of 1 m3: 558 m3 with the gift's spare) under the ctx name `name`, against a hold of 540 m3."""
        return r'''
          VOLUMES={medicalsupplies=2,sojahusk=1}
          local ware_data=env.GetWareData
          env.GetWareData=function(ware,key)
            if key=='volume' and VOLUMES[ware] then
              return VOLUMES[ware]
            end
            return ware_data(ware,key)
          end
          SHIP.storage={{transport='container',capacity=540}}
          X4LAN_MISSION_BOT.reader{name='zz_supply_list',order=21,read=function(ctx)
            ctx.%s={{ware='medicalsupplies',amount=180,inventory=false},{ware='sojahusk',amount=192,inventory=false}}
          end}''' % name

    def test_a_trade_load_the_hold_carries_in_a_few_trips_needs_no_ship(self):
        # live 24 Nov (GM_LargeSupply): 'ship_need_container=558/540', then ten minutes towards a wharf in another
        # cluster; the trade rule carries the trade plan's wares trip by trip
        lua, g = ship_bot(wares=())
        lua.execute(self.supply_list('trade_wares'))
        row = lua.eval('reading(10)')
        self.assertNotIn('action=ship', row)
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_the_same_load_wanted_at_once_needs_the_ship(self):
        lua, g = ship_bot(wares=())
        lua.execute(self.supply_list('zz_briefing_wares'))
        self.assertIn('action=ship_need_container=558/540_yard=3001/sector', lua.eval('reading(10)'))

    def test_a_trade_load_beyond_the_trips_of_a_small_hold_needs_the_ship(self):
        lua, g = ship_bot(wares=())
        lua.execute(self.supply_list('trade_wares'))
        lua.execute("SHIP.storage={{transport='container',capacity=50}}")
        self.assertIn('action=ship_need_container=558/50_yard=3001/sector', lua.eval('reading(10)'))

    def test_a_trade_ware_of_a_storage_the_hold_lacks_needs_the_ship(self):
        lua, g = ship_bot(wares=())
        lua.execute(self.supply_list('trade_wares'))
        g.W.transport = 'liquid'
        self.assertIn('action=ship_need_liquid=558/0', lua.eval('reading(10)'))

    def test_passengers_want_an_s_or_m_ship_with_room_for_them(self):
        lua, g = ship_bot(wares=(), subtype='transport', max=2, cur=0, objtype='pickup_person', step=1, steps=2)
        row = lua.eval('reading(10)')
        # the L freighter has room for ten but is too big for a passenger's pad; the fighter has none
        self.assertIn('action=ship_need_people=2/0_yard=3001/sector_macro=%s' % CONTAINER_M, row)

    def test_wares_no_yard_builds_for_are_named_and_left(self):
        lua, g = ship_bot()
        g.W.transport = 'liquid'
        self.assertIn('action=ship_need_liquid=604/0_no_yard_yards=3', lua.eval('reading(10)'))
        self.assertNotIn('action=ship', lua.eval('reading(20)'))    # given up for this mission: the others play it

    def test_a_yard_of_the_cluster_or_the_galaxy_is_taken_when_the_sector_has_none(self):
        lua, g = ship_bot()
        lua.execute("STATIONS.s1={}; STATIONS.c7={}")
        self.assertIn('yard=3003/galaxy_macro=%s' % CONTAINER_M, lua.eval('reading(10)'))

    def test_player_two_names_the_need_and_stands_aside(self):
        lua, g = ship_bot()
        lua.execute('tools.own_slot=2')
        self.assertIn('action=ship_need_container=604/50_refused_slot=2_another_ships_seat_not_captured', lua.eval('reading(10)'))
        self.assertNotIn('action=ship', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    def test_the_rule_runs_before_the_rules_that_use_the_ship(self):
        lua, g = ship_bot()
        order = lua.eval("(function() for _,r in ipairs(X4LAN_MISSION_BOT.rules) do if r.name=='ship' then return r.order end end end)()")
        # before trade 70, hunt 90, barter 92, the 95 group (passenger, handin, fleet, mining) and place 100
        self.assertLess(order, 70)


class ShipPeopleTests(unittest.TestCase):
    """Only a passenger step needs room for people: a transport mission's item pickup and crew hire do not."""

    def people_bot(self, **world):
        settings = dict(wares=(), subtype='transport', max=0, cur=0, step=1, steps=2)
        settings.update(world)
        return ship_bot(**settings)

    def test_a_passenger_step_counts_one_passenger_when_the_objective_counts_none(self):
        lua, g = self.people_bot(objtype='pickup_person')
        self.assertIn('action=ship_need_people=1/0_yard=3001/sector_macro=%s' % CONTAINER_M, lua.eval('reading(10)'))

    def test_a_ship_with_room_needs_none(self):
        lua, g = self.people_bot(objtype='pickup_person')
        lua.execute('SHIP.people=4')
        self.assertNotIn('action=ship', lua.eval('reading(10)'))

    def test_an_item_pickup_of_a_transport_mission_is_not_taken(self):
        # the guild's Retrieve_Dead_Drop, the pirates' RetrieveItem: missiontype.transport, objective.pickup
        lua, g = self.people_bot(objtype='pickup')
        self.assertNotIn('action=ship', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    def test_a_crew_hire_is_left_to_the_crew_rule(self):
        # GM_GetExactCrew: missiontype.transport, objective.acquire_crew, and a reader's crew request
        lua, g = self.people_bot(objtype='acquire_crew', max=3)
        lua.execute(r'''X4LAN_MISSION_BOT.reader{name='zz_crew',order=20,read=function(ctx)
          ctx.crew_request={{role='service',amount=3}} end}''')
        self.assertNotIn('action=ship', lua.eval('reading(10)'))

    def test_a_crew_request_on_a_pickup_person_step_is_left_too(self):
        lua, g = self.people_bot(objtype='pickup_person')
        lua.execute(r'''X4LAN_MISSION_BOT.reader{name='zz_crew',order=20,read=function(ctx)
          ctx.crew_request={{role='service',amount=1}} end}''')
        self.assertNotIn('action=ship', lua.eval('reading(10)'))

    def test_a_passenger_with_a_mining_job_is_left_to_the_mining_rule(self):
        # GMC_Assisted_Task: pickup_person, find, collect, transport (a solid mining ship): 4 or 5 briefing steps
        lua, g = self.people_bot(objtype='pickup_person', steps=5)
        self.assertNotIn('action=ship', lua.eval('reading(10)'))


class ShipLicenceTests(unittest.TestCase):
    """A hull a person may not buy at the yard is left out, and the find row says so."""

    def test_a_hull_without_the_players_licence_is_skipped_for_the_next(self):
        lua, g = ship_bot()
        lua.execute("LICENCE['ware_'..%r]='militaryship'" % CONTAINER_M)
        row = lua.eval('reading(10)')
        self.assertIn('action=ship_need_container=604/50_yard=3001/sector_macro=%s_no_licence=1_class=ship_l' % CONTAINER_L, row)

    def test_a_held_licence_of_the_yards_owner_lets_it_be_bought(self):
        lua, g = ship_bot()
        lua.execute("LICENCE['ware_'..%r]='militaryship'; HELD['militaryship/argon']=true" % CONTAINER_M)
        row = lua.eval('reading(10)')
        self.assertIn('yard=3001/sector_macro=%s_class=ship_m' % CONTAINER_M, row)
        self.assertNotIn('no_licence', row)

    def test_blueprint_only_research_and_limited_hulls_are_locked(self):
        lua, g = ship_bot()
        lua.execute("LOCKED['ware_'..%r]='blueprint'; LOCKED['ware_'..%r]='research'" % (CONTAINER_M, CONTAINER_L))
        lua.execute("LOCKED['ware_'..%r]='limited'; C.HasResearched=function(r) return false end" % FIGHTER_S)
        row = lua.eval('reading(10)')
        # the wharf's three container hulls are locked; the cluster's shipyard builds the L freighter, locked too;
        # the galaxy's wharf the M freighter, locked: nothing left
        self.assertIn('action=ship_need_container=604/50_no_yard_yards=3_locked=5', row)
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    def test_no_licence_anywhere_names_the_count_and_buys_nothing(self):
        lua, g = ship_bot()
        lua.execute("for _,m in ipairs({%r,%r,%r}) do LICENCE['ware_'..m]='trade' end" % (CONTAINER_M, CONTAINER_L, FIGHTER_S))
        self.assertIn('action=ship_need_container=604/50_no_yard_yards=3_no_licence=5', lua.eval('reading(10)'))


class ShipBuyTests(unittest.TestCase):
    """Travel, docking and the purchase."""

    def test_far_from_the_wharf_the_autopilot_flies_there(self):
        lua, g = ship_bot()
        lua.eval('reading(10)')
        self.assertIn('action=ship_fly_yard=3001_distance=20000', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:3001'])
        lua.execute('AP=true')
        self.assertIn('action=ship_flying_yard=3001', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:3001'])

    def test_docked_elsewhere_it_undocks_first(self):
        lua, g = ship_bot()
        g.W.docked = True
        g.W.docked_at = 4040
        lua.eval('reading(10)')
        self.assertIn('action=ship_undock_granted_for=3001', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])

    def test_near_the_wharf_it_docks_and_docked_it_buys_with_the_build_familys_confirm(self):
        lua, g = ship_bot(dist=5000.0)
        lua.eval('reading(10)')
        self.assertIn('action=ship_dock_start_autopilot_yard=3001_try=1', lua.eval('reading(20)'))
        self.assertIn('ui:DockKit', base.values(g.calls))
        docked_at_wharf(lua, g)
        lua.eval('reading(21)')                                     # the docking flight sees the ship docked
        row = lua.eval('reading(30)')
        self.assertIn('action=ship_buy_yard=3001/sector_macro=%s_price=est:300000_task=77' % CONTAINER_M, row)
        self.assertEqual(calls(g, 'scope') + calls(g, 'pay') + calls(g, 'loadout') + calls(g, 'AddBuildTask6') + calls(g, 'task_money'),
                         ['scope:script.buy', 'pay:300000:3001', 'loadout:' + CONTAINER_M,
                          'AddBuildTask6:3001:%s:300000:Mission bot freighter' % CONTAINER_M, 'task_money:77ULL:300000'])

    def test_short_of_credits_the_wallet_cheat_pays_in_first(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.execute('SHIP.money=1000')
        lua.eval('reading(10)')
        self.assertIn('action=ship_wallet_credits=399000_price=est:300000', lua.eval('reading(20)'))
        self.assertIn('ui:Wallet', base.values(g.calls))
        lua.execute('SHIP.money=400000')
        self.assertIn('action=ship_buy_', lua.eval('reading(30)'))

    def test_an_order_that_never_shows_tries_the_next_macro(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.execute('SHIP.refuse=true')
        lua.eval('reading(10)')
        self.assertIn('task=0', lua.eval('reading(20)'))
        rows = [lua.eval('reading(%d)' % t) for t in (30, 40, 50)]
        self.assertIn('action=ship_order_lost_macro=%s_task=0_next_yard=3001/sector_macro=%s' % (CONTAINER_M, CONTAINER_L), rows[-1])
        lua.eval('reading(60)')
        self.assertEqual([c.split(':')[2] for c in calls(g, 'AddBuildTask6')], [CONTAINER_M, CONTAINER_L])

    def test_three_docking_flights_that_fail_send_the_bot_to_the_next_yard(self):
        lua, g = ship_bot(dist=5000.0)
        # a docking flight that ends at once without docking
        lua.execute(r'''X4LAN_UI_REPLAY_CORE.dock_fly=function(tools,station,limit)
          local flight={}
          flight.start=function() note('dockfly:'..tostring(station)); return 'asked' end
          flight.step=function(i) flight.done=true; return 'gave_up' end
          return flight
        end''')
        lua.eval('reading(10)')                                     # find
        rows = []
        for t in (20, 30, 40, 50):
            rows.append(lua.eval('reading(%d)' % t))
            lua.eval('reading(%d)' % (t + 1))                       # the flight's tick: it gives up
        self.assertIn('action=ship_dock_start_asked_yard=3001_try=3', rows[2])
        self.assertIn('action=ship_dock_failed_yard=3001_next_yard=3002/cluster_macro=%s' % CONTAINER_L, rows[3])
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:3001'] * 3)
        self.assertIn('yard=3002', lua.eval('reading(60)'))         # the next yard's docking flight
        self.assertEqual(calls(g, 'dockfly')[-1], 'dockfly:3002')
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    # An autopilot that never begins: X4 takes StartAutoPilot back at once (live 24 Nov: the wharf in another cluster,
    # ap=0 and distance=-1 for ten minutes).
    NEVER_FLIES = "env.StartAutoPilot=function(target) note('autopilot:'..tostring(ids[target])) end"

    def test_a_yard_no_flight_reaches_is_left_for_the_next_one(self):
        lua, g = ship_bot()
        lua.execute(self.NEVER_FLIES)
        lua.eval('reading(10)')                                     # find
        rows = [lua.eval('reading(%d)' % t) for t in (20, 30, 40, 50)]
        self.assertIn('action=ship_fly_yard=3001_distance=20000', rows[0])
        self.assertIn('action=ship_fly_yard=3001_distance=20000_missed=2', rows[2])
        self.assertIn('action=ship_fly_failed_yard=3001_misses=3_next_yard=3002/cluster_macro=%s' % CONTAINER_L, rows[3])
        self.assertIn('action=ship_fly_yard=3002_distance=20000', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:3001'] * 3 + ['autopilot:3002'])

    def test_yards_no_flight_reaches_give_the_purchase_up(self):
        lua, g = ship_bot()
        lua.execute(self.NEVER_FLIES)
        rows = [lua.eval('reading(%d)' % t) or '' for t in range(10, 140, 10)]
        self.assertIn('action=ship_fly_failed_yard=3003_misses=3_yards_unreached=3', rows[-1])
        self.assertNotIn('action=ship', lua.eval('reading(140)') or '')   # the others play it with the ship there is
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    def test_a_flight_that_began_is_no_miss(self):
        lua, g = ship_bot()
        lua.execute(self.NEVER_FLIES)
        lua.eval('reading(10)')
        lua.eval('reading(20)')                                     # asked at 20000 m
        g.W.dist = 15000.0                                          # it flew, and the autopilot ended short
        row = lua.eval('reading(30)')
        self.assertIn('action=ship_fly_yard=3001_distance=15000', row)
        self.assertNotIn('missed=', row)

    def test_a_wallet_cheat_that_brings_nothing_gives_the_purchase_up(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.execute('SHIP.money=1000')
        lua.eval('reading(10)')
        rows = [lua.eval('reading(%d)' % t) for t in (20, 30, 40, 50)]
        self.assertIn('action=ship_wallet_credits=399000', rows[0])
        self.assertIn('action=ship_wallet_wait_money=1000_price=est:300000', rows[1])
        self.assertIn('action=ship_wallet_failed_money=1000_price=est:300000', rows[3])
        self.assertEqual(len(calls(g, 'ui:Wallet')), 1)
        self.assertEqual(calls(g, 'AddBuildTask6'), [])
        self.assertNotIn('action=ship', lua.eval('reading(60)') or '')

    def test_a_stale_docking_record_does_not_buy_while_docked_elsewhere(self):
        lua, g = ship_bot()
        g.W.docked = True
        g.W.docked_at = 4040
        # another rule's docking left the wharf in the bot's record; the ship sits at station 4040
        lua.execute(r'''X4LAN_MISSION_BOT.rule{name='zz_stale',order=1,when=function(ctx)
          ctx.state.docked_at='3001'; return false end,act=function(ctx) return 'none' end}''')
        lua.eval('reading(10)')
        self.assertIn('action=ship_undock_granted_for=3001', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'AddBuildTask6'), [])

    def test_with_the_loadout_on_the_price_adds_up_the_hull_and_its_parts(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.execute(r'''
          X4LAN_MISSION_BOT.BOT_SHIP_PRICE_LOADOUT=true
          PRICES={['ware_'..%r]=200000,ware_engine=10000,ware_shield=5000,ware_missile=100,software_scanner=2000,
                  ware_thruster=3000}
          C.GetBuildWarePrice=function(station,ware) return PRICES[ware] or 0 end
          build_tools.loadout=function(station,macro)
            note('loadout:'..macro)
            return {numengines=2,engines={[0]={macro='engine'},[1]={macro='engine'}},
                    numshieldgroups=1,shieldgroups={[0]={macro='shield',count=3}},
                    numammo=1,ammo={[0]={macro='missile',amount=20}},
                    numsoftware=1,software={[0]={ware='software_scanner'}},
                    thruster={macro='thruster'}}
          end''' % CONTAINER_M)
        lua.eval('reading(10)')
        # 200000 + 2 x 10000 + 3 x 5000 + 20 x 100 + 2000 + 3000
        self.assertIn('_price=242000_task=77', lua.eval('reading(20)'))
        self.assertIn('pay:242000:3001', calls(g, 'pay'))
        self.assertIn('task_money:77ULL:242000', calls(g, 'task_money'))

    def test_a_loadout_that_cannot_be_read_falls_back_to_the_estimate(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.execute('X4LAN_MISSION_BOT.BOT_SHIP_PRICE_LOADOUT=true')   # the world's loadout is the text 'preset'
        lua.eval('reading(10)')
        self.assertIn('_price=est:300000_task=77', lua.eval('reading(20)'))


class ShipBoardTests(unittest.TestCase):
    """The build, then Get Up, the transporter and the seat."""

    def built(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.eval('reading(10)')                                     # find
        lua.eval('reading(20)')                                     # docked there: buy
        return lua, g

    def test_the_build_is_waited_for_then_the_player_gets_up_transports_and_sits(self):
        lua, g = self.built()
        self.assertIn('action=ship_building_macro=%s_tasks=1_ship=8888' % CONTAINER_M, lua.eval('reading(30)'))
        lua.execute('TASKS={}')
        self.assertIn('action=ship_built_ship=8888', lua.eval('reading(40)'))
        self.assertIn('action=ship_getup_from=555_try=1', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'getup'), ['getup'])
        self.assertIn('action=ship_board_wait_after=getup', lua.eval('reading(60)'))
        lua.execute("SHIP.occupied=0; TARGETS={{component=9001ULL,connection='con_cockpit'},{component=3500ULL,connection='con_dock'}}")
        lua.execute('CONTEXT[9001]={ship=8888}; CONTEXT[3500]={station=3001}')
        self.assertIn('action=ship_transport_to=8888_connection=con_cockpit_try=2', lua.eval('reading(70)'))
        self.assertEqual(calls(g, 'transport'), ['transport:9001:con_cockpit'])
        lua.execute('SHIP.container=8888; SHIP.room=9001')
        self.assertIn('action=ship_seat_action=controlposition_position=aipilot_connection=Connection03_possible=no_try=3', lua.eval('reading(80)'))
        self.assertEqual(calls(g, 'seat'), ['seat:9001:Connection03:5'])
        lua.execute('SHIP.occupied=8888')
        self.assertIn('action=ship_seated_ship=8888_tries=3', lua.eval('reading(90)'))
        # seated: the rule stands aside, and the mission's wares go into the new ship's hold
        row = lua.eval('reading(100)')
        self.assertNotIn('action=ship', row)
        self.assertEqual(len(calls(g, 'ui:BotGive')), 2)

    def test_without_a_target_on_the_ship_the_transporter_goes_to_the_station_first(self):
        lua, g = self.built()
        lua.execute('TASKS={}')
        lua.eval('reading(30)')                                     # built
        lua.execute("SHIP.occupied=0; TARGETS={{component=3500ULL,connection='con_dock'}}; CONTEXT[3500]={station=3001}")
        self.assertIn('action=ship_transport_to_station=3001_connection=con_dock', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'transport'), ['transport:3500:con_dock'])

    def test_a_step_that_moves_nothing_is_made_again_and_given_up_at_last(self):
        lua, g = self.built()
        lua.execute('TASKS={}')
        lua.eval('reading(30)')                                     # built
        rows = [lua.eval('reading(%d)' % t) for t in range(40, 420, 10)]
        self.assertEqual(len(calls(g, 'getup')), 12)                # every third reading, M.BOT_SHIP_BOARD_TRIES times
        self.assertTrue(any('action=ship_board_failed_at=555/555' in (row or '') for row in rows))
        self.assertNotIn('action=ship', rows[-1] or '')

    def test_a_build_that_outlasts_its_time_is_given_up(self):
        lua, g = self.built()
        lua.execute('X4LAN_MISSION_BOT.BOT_SHIP_BUILD_READINGS=2')
        rows = [lua.eval('reading(%d)' % t) for t in (30, 40, 50)]
        self.assertIn('action=ship_building_macro=%s_tasks=1' % CONTAINER_M, rows[0])
        self.assertIn('action=ship_build_timeout_macro=%s_tasks=1' % CONTAINER_M, rows[2])
        self.assertNotIn('action=ship', lua.eval('reading(60)') or '')
        self.assertEqual(calls(g, 'getup'), [])

    def test_a_build_whose_ship_never_shows_is_lost(self):
        lua, g = ship_bot()
        docked_at_wharf(lua, g)
        lua.execute('SHIP.lost=true; X4LAN_MISSION_BOT.BOT_SHIP_BUILD_READINGS=3')
        lua.eval('reading(10)')
        lua.eval('reading(20)')                                     # bought: a task without a ship
        self.assertIn('action=ship_building_macro=%s_tasks=1_ship=?' % CONTAINER_M, lua.eval('reading(30)'))
        lua.execute('TASKS={}')                                     # the task is gone, no ship in the fleet
        rows = [lua.eval('reading(%d)' % t) for t in (40, 50, 60, 70)]
        self.assertIn('action=ship_order_wait_macro=%s_task=77' % CONTAINER_M, rows[0])
        self.assertIn('action=ship_build_lost_macro=%s' % CONTAINER_M, rows[2])
        self.assertEqual(calls(g, 'getup'), [])

    def test_undocked_while_boarding_the_bot_flies_back_to_the_yard(self):
        lua, g = self.built()
        lua.execute('TASKS={}')
        lua.eval('reading(30)')                                     # built
        g.W.docked = False
        self.assertIn('action=ship_board_undocked_back_to_yard_try=1', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'getup'), [])
        self.assertIn('action=ship_fly_yard=3001', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:3001'])

    def seated_in_cockpit(self):
        lua, g = self.built()
        lua.execute('TASKS={}')
        lua.eval('reading(30)')                                     # built
        lua.execute('SHIP.occupied=0; SHIP.container=8888; SHIP.room=9001')
        return lua, g

    def test_the_seat_is_the_slot_with_a_control_position_also_when_x4_calls_it_not_possible(self):
        lua, g = self.seated_in_cockpit()
        lua.execute("SEAT_TYPES={'controlposition'}")
        self.assertIn('action=ship_seat_action=controlposition_position=aipilot_connection=Connection03_possible=no',
                      lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'seat'), ['seat:9001:Connection03:4'])

    def test_a_cockpit_component_and_a_pilot_position_win(self):
        lua, g = self.seated_in_cockpit()
        # the room has a gunner's position; the cockpit 9100 has the pilot's under a named connection
        lua.execute(r'''
          SHIP.cockpit=9100
          POSITIONS={['9001/Connection01']='gunner',['9100/con_pilot']='aipilot'}
          local count=C.GetNumCompSlotPlayerActions
          C.GetNumCompSlotPlayerActions=function(slot)
            local key=tostring(tonumber(slot.component))..'/'..ffi.string(slot.connection)
            if POSITIONS[key] then
              return #SEAT_TYPES
            end
            return count(slot)
          end''')
        self.assertIn('position=aipilot_connection=con_pilot', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'seat'), ['seat:9100:con_pilot:5'])

    def test_a_named_post_takes_that_posts_seat_and_none_without_one(self):
        lua, g = self.seated_in_cockpit()
        # the room has a gunner's position, the cockpit 9100 the pilot's: no post named takes the pilot's seat (as before); the
        # gunner named takes the gunner's seat (the test op seat_menu 'gunner': back to a yacht's gunner post); a post the ship
        # does not have finds nothing
        lua.execute(r"""
          SHIP.cockpit=9100
          POSITIONS={['9001/Connection01']='gunner',['9100/con_pilot']='aipilot'}
          local count=C.GetNumCompSlotPlayerActions
          C.GetNumCompSlotPlayerActions=function(slot)
            local key=tostring(tonumber(slot.component))..'/'..ffi.string(slot.connection)
            if POSITIONS[key] then
              return #SEAT_TYPES
            end
            return count(slot)
          end
          local find=X4LAN_MISSION_BOT.ship_seat
          X4LAN_MISSION_BOT.ship_seat=function(ctx,ship,want) SEAT_CTX=ctx;SEAT_SHIP=ship;return find(ctx,ship,want) end""")
        self.assertIn('position=aipilot_connection=con_pilot', lua.eval('reading(40)'))
        seat = lua.eval("X4LAN_MISSION_BOT.ship_seat(SEAT_CTX,SEAT_SHIP,'gunner')")
        self.assertEqual((seat['connection'], seat['position']), ('Connection01', 'gunner'))
        self.assertIsNone(lua.eval("X4LAN_MISSION_BOT.ship_seat(SEAT_CTX,SEAT_SHIP,'engineering')"))
        seat = lua.eval("X4LAN_MISSION_BOT.ship_seat(SEAT_CTX,SEAT_SHIP)")
        self.assertEqual((seat['connection'], seat['position']), ('con_pilot', 'aipilot'))

    def test_no_control_position_in_the_cockpit_names_it_and_performs_nothing(self):
        lua, g = self.seated_in_cockpit()
        lua.execute('POSITIONS={}')
        self.assertIn('action=ship_seat_none_in=8888_try=1', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'seat'), [])

    def test_without_the_control_position_read_an_action_that_names_a_seat_is_taken(self):
        lua, g = self.seated_in_cockpit()
        lua.execute('C.GetCompSlotControlPosition=nil')
        self.assertIn('action=ship_seat_action=controlposition_position=?_connection=Connection03', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'seat'), ['seat:9001:Connection03:5'])


if __name__ == '__main__':
    unittest.main()
