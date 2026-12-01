"""Rules build_plot and build_station (tools/dev/native_gate_bot_build.lua, native_gate_bot_build_plan.lua,
native_gate_bot_build_station.lua) and their cheat (tools/dev/native_gate_bot_build.xml).

Mocked: tests/mission_bot_harness.py's bot world, with the build core's own script ops (native_gate_ui_build_core.lua
K.script, the plan and hire ops the rules run) over a mocked build session and gate. The game texts are made-up
tokens (no game text in the repository): the rules read them by their ids. None of it is evidence of the game's
behaviour."""
import re
import unittest
import xml.etree.ElementTree as ElementTree

from mission_bot_harness import ROOT, bot, calls

DEV = ROOT / 'tools/dev'
BUILD_CORE = (DEV / 'native_gate_ui_build_core.lua').read_text(encoding='utf-8')

# The world of a station mission: the sector 4000 (cluster 4100) with the ship 555 in it, the plot 6000 with its build
# storage 6001, the sector's control station 4500, two Argon construction vessels 7001 and 7002 in the sector.
BUILD_WORLD = BUILD_CORE + r'''
      local function digits_of(id)
        return ids[id] or tostring(id):match('^(%d+)')
      end
      W.owned=true
      W.money=1000000000
      W.price=250000
      W.wanted=2000000
      W.storage=true
      W.px=1000
      W.py=0
      W.pz=2000
      W.ship_sector=4000
      W.plan_answer=1
      W.briefing={}
      W.step=1
      STATION={built=0,standing=0,planned=0,tasks=0,builders=0}
      BUILDERS={['7001']={distance=30000,busy=false,own=false},['7002']={distance=5000,busy=false,own=false}}
      -- made-up texts under the ids the rules read
      TEXTS={['30004:2011']='($X$ by $Y$ by $Z$ u)',['30120:101']='T_DEF',['30120:102']='T_DEFS',
        ['30120:103']='T_DOCK',['30120:104']='T_DOCKS',['30120:105']='T_TURRET',['30120:106']='T_TURRETS',
        ['30120:107']='T_MISSILE',['30120:108']='T_MISSILES',['30120:109']='T_SHIELD',['30120:110']='T_SHIELDS',
        ['30120:111']='T_PIER',['30120:112']='T_PIERS',['30120:113']='T_RADAR',['30120:114']='T_RADARS',
        ['30004:2002']='T_PRODUCTION',['30004:2003']='T_SOLID',['30004:2004']='T_CONTAINER',['30004:2005']='T_LIQUID',
        ['20104:40001']='T_ADMIN'}
      env.ReadText=function(page,id) return TEXTS[page..':'..id] end
      env.GetPlayerMoney=function() return W.money end
      -- the briefing, as the objective reader and the build rules read it
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=W.step,numBriefingObjectives=#W.briefing} end
      C.GetMissionObjectiveStep3=function(m,i) return {text=W.briefing[i]} end
      -- the player's blueprints and the modules' data
      BLUEPRINTS={moduletypes_dock={'pier_a_macro','dock_a_macro'},moduletypes_production={'prod_meat_macro','prod_cells_macro'},
        moduletypes_storage={'stor_container_s_macro','stor_container_m_macro','stor_solid_m_macro'},
        moduletypes_defence={'def_disc_macro','def_claim_macro'}}
      MACRO_CLASS={pier_a_macro='pier',dock_a_macro='dockarea',prod_meat_macro='production',prod_cells_macro='production',
        stor_container_s_macro='storage',stor_container_m_macro='storage',stor_solid_m_macro='storage',
        def_disc_macro='defencemodule',def_claim_macro='defencemodule',radar_a_macro='radar'}
      LIBRARY={prod_meat_macro={products={{ware='meat'}}},prod_cells_macro={products={{ware='energycells'}}},
        stor_container_s_macro={storagecapacity=5000,storagetags={container=true}},
        stor_container_m_macro={storagecapacity=10000,storagetags={container=true}},
        stor_solid_m_macro={storagecapacity=10000,storagetags={solid=true}}}
      C.GetNumBlueprints=function(set,category,macro) return #(BLUEPRINTS[category] or {}) end
      C.GetBlueprints=function(buffer,count,set,category,macro)
        local list=BLUEPRINTS[category] or {}
        for i=1,math.min(#list,count) do buffer[i-1].macro=list[i] end
        return math.min(#list,count)
      end
      env.IsMacroClass=function(macro,class) return MACRO_CLASS[macro]==class end
      env.GetMacroData=function(macro,key)
        if key=='infolibrary' then return MACRO_CLASS[macro]=='storage' and 'moduletypes_storage' or 'moduletypes_production' end
        if key=='canclaimownership' then return macro=='def_claim_macro' end
        if key=='name' then return 'Name '..macro end
        return false
      end
      env.GetLibraryEntry=function(library,macro) return LIBRARY[macro] end
      -- the plot, the station and the builders
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local d=digits_of(id)
        if d=='6000' then
          if a=='isplayerowned' then return W.owned end
          if a=='buildstorage' then return W.storage and make_id('6001') or nil end
          if a=='modulesets' then return {'factory'} end
          if a=='owner' then return 'player' end
          if a=='sectorid' then return make_id('4000') end
          if a=='clusterid' then return make_id('4100') end
        end
        if d=='6001' then
          if a=='money' then return 0 end
          if a=='wantedmoney' then return W.wanted end
        end
        if BUILDERS[d] then
          if a=='primarypurpose' then return 'build' end
          if a=='isreallyenemy' then return false end
          if a=='isplayerowned' then return BUILDERS[d].own end
        end
        return base_data(id,a,b)
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if BUILDERS[digits_of(id)] then return c=='ship' end
        return base_class(id,c)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local builder=BUILDERS[digits_of(b)]
        if builder then return builder.distance end
        return base_distance(a,b)
      end
      env.GetContainedObjectsByOwner=function(faction,space)
        if faction~='argon' or digits_of(space)~='4000' then return {} end
        local found={}
        for d in pairs(BUILDERS) do found[#found+1]=make_id(d) end
        table.sort(found,function(x,y) return ids[x]<ids[y] end)
        return found
      end
      C.IsBuilderBusy=function(id) return BUILDERS[digits_of(id)].busy end
      C.IsKnownToPlayer=function(id) return true end
      C.GetNumAllFactionShips=function(faction) return 0 end
      C.GetContextByClass=function(id,class,self)
        if digits_of(id)=='555' then return W.ship_sector+0ULL end
        return 4000ULL
      end
      C.GetObjectPositionInSector=function(id)
        if digits_of(id)=='555' then return {x=W.px,y=W.py,z=W.pz} end
        return {x=7000,y=0,z=2000}
      end
      C.GetNumStationModules=function(id,constructions,wrecks) if constructions then return STATION.standing end return STATION.built end
      C.GetNumPlannedStationModules=function(id,all) return STATION.planned end
      C.GetNumBuildTasks=function(id,module,running,upgrade) if running then return STATION.tasks end return 0 end
      C.GetNumAssignedConstructionVessels=function(id) if digits_of(id)=='6001' then return STATION.builders end return 0 end
      C.GetBuildPlotSize=function(id) return {x=10000,y=10000,z=10000} end
      C.GetBuildPlotCenterOffset=function(id) return {x=0,y=0,z=0} end
      C.GetBuildPlotPayment=function(id,moved) return 0 end
      C.GetBuildPlotPrice=function(sector,position,x,y,z,owner) note('price:'..owner);return W.price end
      C.GetSectorControlStation=function(sector) return 4500ULL end
      -- the calls the families capture: noted
      C.ReserveBuildPlot=function(sector,faction,set,at,x,y,z)
        note(string.format('reserve:%s:%s:%s:%.0f,%.0f,%.0f:%.0fx%.0fx%.0f',digits_of(sector),faction,set,at.x,at.y,at.z,x,y,z))
        return 0ULL
      end
      C.PayBuildPlotSize=function(id,size,center) note(string.format('pay:%s:%.0fx%.0fx%.0f',digits_of(id),size.x,size.y,size.z)) end
      C.SetStationModuleLoadoutLevel=function(id,level) note('loadout:'..digits_of(id)..':'..level) end
      C.GetBuilderHiringFee=function() return 50000 end
      C.RemoveAllOrders=function(id) note('orders_clear:'..digits_of(id)) end
      C.CreateDeployToStationOrder=function(id) note('deploy:'..digits_of(id));return 1 end
      C.EnableOrder=function(id,index) note('enable:'..digits_of(id)..':'..index) end
      env.SetOrderParam=function(ship,index,param,item,value) note('param:'..digits_of(ship)..':'..index..':'..param..':'..digits_of(value)) end
      env.TransferPlayerMoneyTo=function(amount,to) note(string.format('money:%.0f:%s',amount,digits_of(to))) end
      gate.ui_build_plan=function(station,spec)
        note('plan:'..station..':'..spec)
        if W.plan_answer==1 then return 1 end
        return 0,'macro'
      end
      local base_ui=env.AddUITriggeredEvent
      env.AddUITriggeredEvent=function(screen,control,v)
        if control=='BotBuildWares' then note('ui:BotBuildWares:'..digits_of(v.station));return end
        if control=='Wallet' then note(string.format('ui:Wallet:%.0f',v.credits));return end
        return base_ui(screen,control,v)
      end
      -- the build family's session: its commit scope and the plots its apply named
      BUILD_SESSION={plots={}}
      function BUILD_SESSION.with_scope(name,fn,...)
        note('scope:'..name)
        local results={pcall(fn,...)}
        note('flush')
        if not results[1] then error(results[2],0) end
        return unpack(results,2)
      end
      tools.own_slot=1
      tools.build={session=BUILD_SESSION,tools={gate=gate,C=C,env=env,ffi=ffi,own_slot=1},script=X4LAN_UI_BUILD_CORE.script}
'''

CLAIM_TEXT = 'T_PLOT (5 by 4 by 5 u)'
FACTORY = "W.briefing={'T_PLOT (5 by 4 by 5 u)','T_DOCK (0 / 1)','T_PRODUCTION Ware energycells (0/1)','T_CONTAINER 15000'}"
FACTORY_SPEC = ('dock_a_macro,-,-,-,0,0,0;prod_cells_macro,-,-,-,-3000,0,0;stor_container_m_macro,-,-,-,0,0,-3000;'
                'stor_container_m_macro,-,-,-,0,0,3000')


def claim_bot(extra='', **world):
    """A build mission at its claim objective: the plot sector 4000 is the target."""
    values = dict(target=4000, class_='sector', subtype='build', text=CLAIM_TEXT, cur=0, max=0)
    values.update(world)
    values['class'] = values.pop('class_')
    return bot(BUILD_WORLD + extra, **values)


def station_bot(briefing=FACTORY, step=2, **world):
    """A build mission at its station objectives: the plot 6000 is the target."""
    values = dict(target=6000, class_='station', subtype='build', text='T_DOCK (0 / 1)', cur=0, max=0, dist=6000.0, step=step)
    values.update(world)
    values['class'] = values.pop('class_')
    lua, g = bot(BUILD_WORLD, **values)
    lua.execute(briefing)
    return lua, g


def readings(lua, first, count):
    """count readings from tick first (one every 10 ticks): their rows."""
    return [lua.eval('reading(%d)' % (first + 10 * i)) for i in range(count)]


def arrive(lua, first):
    """The guidance autopilot to the place (one reading), then three readings standing there: the last one's row."""
    lua.eval('reading(%d)' % first)
    lua.execute('AP=false')
    rows = readings(lua, first + 10, 3)
    return rows[-1]


class Clock:
    """Readings one after another (every 10 ticks); `until` keeps the autopilot standing before each, as at the place."""

    def __init__(self, lua, tick):
        self.lua = lua
        self.tick = tick

    def read(self, count=1):
        row = None
        for _ in range(count):
            row = self.lua.eval('reading(%d)' % self.tick)
            self.tick += 10
        return row

    def until(self, text, limit=15):
        for _ in range(limit):
            self.lua.execute('AP=false')
            row = self.lua.eval('reading(%d)' % self.tick)
            self.tick += 10
            if row and text in row:
                return row
        raise AssertionError('no row holds ' + text)


class BuildPlotTests(unittest.TestCase):
    """Rule build_plot: the claim objective at a sector whose text ends in the plot size."""

    def test_the_guidance_is_flown_and_the_plot_placed_beside_the_ship_once_it_stands_there(self):
        lua, g = claim_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=build_plot_guidance_autopilot', row)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        self.assertIn('action=build_plot_guidance_flying', lua.eval('reading(20)'))
        lua.execute('AP=false')
        self.assertIn('action=build_plot_guidance_arrived_1', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'reserve'), [])                        # not before it has stood three readings
        lua.eval('reading(40)')
        row = lua.eval('reading(50)')
        self.assertIn('action=build_plot_reserve_10x10x10km_at=7000,0,2000_try=1', row)
        # the asked 5 x 4 x 5 km made 10 km sides; the plot's face 1 km beside the ship (1000 + 5000 + 1000)
        self.assertEqual(calls(g, 'reserve'), ['reserve:4000:player:factory:7000,0,2000:10000x10000x10000'])

    def test_once_the_plot_exists_its_licence_is_bought_in_the_maps_commit_scope(self):
        lua, g = claim_bot()
        arrive(lua, 10)
        self.assertIn('action=build_plot_wait_plot', lua.eval('reading(50)'))
        lua.execute("BUILD_SESSION.plots[1]='6000'")                     # the apply named the new plot
        row = lua.eval('reading(60)')
        self.assertIn('action=build_plot_licence_plot=6000_price=250000_to=4500', row)
        after = calls(g, 'scope')[0]
        self.assertEqual(after, 'scope:MapMenu.buttonBuyPlot')
        names = [c for c in calls(g) if c.split(':')[0] in ('scope', 'money', 'pay', 'flush', 'price')]
        self.assertEqual(names, ['price:player', 'scope:MapMenu.buttonBuyPlot', 'money:250000:4500',
                                 'pay:6000:10000x10000x10000', 'flush'])
        self.assertIn('action=build_plot_wait_count_plot=6000', lua.eval('reading(70)'))

    def test_a_licence_the_wallet_cannot_pay_raises_the_wallet_cheat_first(self):
        lua, g = claim_bot(money=100000)
        arrive(lua, 10)
        lua.execute("BUILD_SESSION.plots[1]='6000'")
        row = lua.eval('reading(50)')
        self.assertIn('action=build_plot_wallet_credits=1150000_plot=6000', row)
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet:1150000'])
        self.assertEqual(calls(g, 'pay'), [])
        g.W.money = 2000000                                             # the cheat applied
        self.assertIn('action=build_plot_licence_plot=6000', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'pay'), ['pay:6000:10000x10000x10000'])

    def test_a_plot_that_does_not_count_is_followed_by_one_on_the_other_side_and_then_the_rule_gives_up(self):
        lua, g = claim_bot()
        arrive(lua, 10)
        clock = Clock(lua, 50)
        lua.execute("BUILD_SESSION.plots[1]='6000'")
        self.assertIn('licence', clock.read())
        self.assertIn('action=build_plot_not_counted_try=1', clock.read(8))     # the objective stayed
        clock.until('try=2')                                                     # standing at the place: the next plot
        self.assertEqual(calls(g, 'reserve')[-1], 'reserve:4000:player:factory:-5000,0,2000:10000x10000x10000')
        lua.execute("BUILD_SESSION.plots[1]='6100'")
        clock.read()
        self.assertEqual(calls(g, 'pay')[-1], 'pay:6100:10000x10000x10000')
        self.assertIn('not_counted_try=2', clock.read(8))
        clock.until('try=3')
        self.assertEqual(calls(g, 'reserve')[-1], 'reserve:4000:player:factory:1000,0,8000:10000x10000x10000')
        lua.execute("BUILD_SESSION.plots[1]='6200'")
        clock.read()
        self.assertIn('not_counted_try=3', clock.read(8))
        self.assertIn('action=build_plot_gave_up_tries=3', clock.read())
        self.assertEqual(len(calls(g, 'reserve')), 3)

    def test_a_reserve_that_never_appears_is_tried_again(self):
        lua, g = claim_bot()
        arrive(lua, 10)
        rows = readings(lua, 50, 5)
        self.assertIn('action=build_plot_no_plot_try=1', rows[-1])
        self.assertEqual(calls(g, 'pay'), [])

    def test_away_from_the_plots_sector_no_plot_is_placed(self):
        lua, g = claim_bot(ship_sector=4999)
        row = arrive(lua, 10)
        self.assertIn('action=build_plot_not_in_sector', row)
        self.assertEqual(calls(g, 'reserve'), [])

    def test_without_the_build_family_it_only_flies_and_says_so(self):
        lua, g = claim_bot('\n      tools.build=nil\n')
        self.assertIn('action=build_plot_build_off_guidance_autopilot', lua.eval('reading(10)'))
        lua.execute('AP=false')
        readings(lua, 20, 4)
        self.assertEqual(calls(g, 'reserve'), [])

    def test_a_place_objective_without_the_plot_size_is_left_to_the_guidance_flight(self):
        lua, g = claim_bot(text='Fly to the sector')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        lua, g = claim_bot(text='Patrol the area (1 2 3)')               # three numbers, not the size text
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        lua.execute('AP=false')
        readings(lua, 20, 4)
        self.assertEqual(calls(g, 'reserve'), [])


class RequirementTests(unittest.TestCase):
    """M.build_requirements and M.build_compose: the briefing's lines and the modules of the player's blueprints."""

    def plan_of(self, briefing, extra=''):
        lua, g = station_bot(briefing)
        lua.execute(extra + r'''
          local M=X4LAN_MISSION_BOT
          ctx={C=C,env=env,mid=900ULL,text='',objective_steps=#W.briefing,objective_step=W.step}
          requirements=M.build_requirements(ctx)
          composed=M.build_compose(ctx,requirements,'factory')
          function macros()
            local out={}
            for _,module in ipairs(composed.modules) do out[#out+1]=module.macro..'/'..module.why end
            return table.concat(out,' ')
          end''')
        return lua, g

    def test_a_factory_briefing_asks_for_a_dock_the_production_and_the_container_storage(self):
        lua, g = self.plan_of(FACTORY)
        self.assertEqual(lua.eval('requirements.count'), 3)
        self.assertEqual(lua.eval('requirements.classes.dockarea.want'), 1)
        self.assertEqual(lua.eval('requirements.products[1].name'), 'Ware energycells')
        self.assertEqual(lua.eval('requirements.storage.container'), 15000)
        self.assertEqual(lua.eval('macros()'), 'dock_a_macro/dockarea prod_cells_macro/production '
                                               'stor_container_m_macro/container stor_container_m_macro/container')
        self.assertEqual(lua.eval('#composed.missing'), 0)

    def test_a_defence_platform_takes_one_administrative_centre_and_names_what_has_no_blueprint(self):
        lua, g = self.plan_of("W.briefing={'T_DEFS (0 / 3)','T_DOCK (0 / 1)','T_PIER (1 / 1)','T_RADAR (0 / 1)',"
                              "'T_TURRETS (0 / 16)','T_SHIELDS (0 / 4)'};W.step=1")
        self.assertEqual(lua.eval('macros()'), 'dock_a_macro/dockarea def_claim_macro/admin def_disc_macro/defencemodule '
                                               'def_disc_macro/defencemodule')    # the pier stands already
        self.assertEqual(lua.eval("table.concat(composed.missing,',')"), 'radar')
        self.assertEqual(lua.eval("table.concat(composed.equipment,',')"), 'turret,shieldgenerator')

    def test_a_production_line_may_name_the_ware_by_its_id(self):
        lua, g = self.plan_of("W.briefing={'T_PRODUCTION ware.meat (0/2)','T_SOLID 5000'};W.step=1")
        self.assertEqual(lua.eval('macros()'), 'prod_meat_macro/production prod_meat_macro/production '
                                               'stor_solid_m_macro/solid')

    def test_done_lines_and_unknown_lines_ask_for_nothing(self):
        lua, g = self.plan_of("W.briefing={'T_DOCK (1 / 1)','T_CONTAINER','Something else'};W.step=3")
        self.assertEqual(lua.eval('requirements.count'), 0)
        self.assertEqual(lua.eval('#composed.modules'), 0)

    def test_the_places_are_a_grid_inside_the_plot_middle_plane_and_centre_first(self):
        lua, g = self.plan_of(FACTORY)
        lua.execute(r'''
          places=X4LAN_MISSION_BOT.build_places({x=10000,y=10000,z=10000},{x=0,y=0,z=500},3000,11)
          function place(i) local p=places[i];return string.format('%.0f,%.0f,%.0f',p.x,p.y,p.z) end''')
        self.assertEqual([lua.eval('place(%d)' % i) for i in range(1, 6)],
                         ['0,0,500', '-3000,0,500', '0,0,-2500', '0,0,3500', '3000,0,500'])
        self.assertEqual(lua.eval('place(10)'), '0,-3000,500')          # the plane below after the nine of the middle one
        self.assertEqual(lua.eval('#X4LAN_MISSION_BOT.build_places({x=4000,y=4000,z=4000},{x=0,y=0,z=0},3000,5)'), 1)


class BuildStationTests(unittest.TestCase):
    """Rule build_station: the plan, the budget, the builder and the building material for the plot."""

    def test_an_empty_plot_gets_the_plan_of_its_briefing_through_the_build_cores_plan_op(self):
        lua, g = station_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=build_station_plan_modules=4/4_pitch=3000_try=1_result=plan_missing=-', row)
        self.assertEqual(calls(g, 'plan:'), ['plan:6000:' + FACTORY_SPEC])
        self.assertEqual([c for c in calls(g) if c.startswith(('scope', 'flush', 'plan:'))],
                         ['scope:script.plan', 'plan:6000:' + FACTORY_SPEC, 'flush'])
        self.assertEqual(calls(g, 'loadout'), [])                         # no turrets or shields asked
        self.assertIn('action=build_station_plan_wait_try=1', lua.eval('reading(20)'))

    def test_a_plan_that_does_not_land_is_tried_at_the_next_pitch_and_then_given_up(self):
        lua, g = station_bot(plan_answer=0)
        row = lua.eval('reading(10)')
        self.assertIn('result=refused=macro', row)
        rows = readings(lua, 20, 4)
        self.assertIn('modules=4/4_pitch=3500_try=2', rows[-1])
        self.assertEqual(calls(g, 'plan:')[-1].split(';')[1], 'prod_cells_macro,-,-,-,-3500,0,0')   # wider apart
        rows = readings(lua, 60, 4)
        self.assertIn('modules=4/4_pitch=2500_try=3', rows[-1])
        rows = readings(lua, 100, 4)
        self.assertIn('action=build_station_plan_gave_up_tries=3_last=refused=macro', rows[-1])
        self.assertEqual(len(calls(g, 'plan:')), 3)

    def test_turrets_and_shields_set_the_stations_equipment_level_before_the_plan(self):
        lua, g = station_bot("W.briefing={'T_DEFS (0 / 3)','T_DOCK (0 / 1)','T_TURRETS (0 / 16)','T_SHIELDS (0 / 4)'}", step=1)
        row = lua.eval('reading(10)')
        self.assertIn('loadout=1:turret,shieldgenerator', row)
        sequence = [c for c in calls(g) if c.startswith(('loadout', 'scope', 'plan:'))]
        self.assertEqual([c.split(':')[0] for c in sequence], ['loadout', 'scope', 'plan'])

    def test_once_planned_the_budget_the_nearest_builder_and_the_building_material_follow(self):
        lua, g = station_bot()
        lua.eval('reading(10)')
        lua.execute('STATION.planned=4')                                  # the plan landed
        row = lua.eval('reading(20)')
        self.assertIn('action=build_station_budget=2000000_hire_builder=7002_hired_known=true_result=order=1_wares_built=0/4', row)
        budget = ['scope:StationConfigurationMenu.buttonSetMoneyToEstimate', 'money:2000000:6001', 'flush']
        hire = ['scope:script.hire', 'money:50000:7002', 'orders_clear:7002', 'deploy:7002', 'param:7002:1:1:6000',
                'enable:7002:1', 'flush']
        cheat = ['ui:BotBuildWares:6000']
        noted = [c for c in calls(g) if c.split(':')[0] in ('scope', 'money', 'flush', 'orders_clear', 'deploy', 'param',
                                                            'enable', 'ui')]
        self.assertEqual(noted[:2], ['scope:script.plan', 'flush'])
        self.assertEqual(noted[2:], budget + hire + cheat)
        lua.execute('STATION.builders=1;STATION.standing=1;STATION.built=1')
        row = lua.eval('reading(30)')
        self.assertIn('action=build_station_builders=1_built=1/4', row)
        self.assertEqual(len(calls(g, 'scope:script.hire')), 1)
        rows = readings(lua, 40, 15)                                       # the cheat again a while later
        self.assertEqual(calls(g, 'ui:BotBuildWares'), cheat * 2)
        self.assertIn('wares', [r for r in rows if r and 'wares' in r][0])

    def test_a_builder_that_does_not_come_is_passed_over_for_the_next(self):
        lua, g = station_bot()
        lua.eval('reading(10)')
        lua.execute('STATION.planned=4')
        lua.eval('reading(20)')
        rows = readings(lua, 30, 15)                                     # M.BOT_BUILD_HIRE_WAIT readings unassigned
        self.assertIn('hire_wait_builder=7002', rows[0])
        self.assertIn('hire_builder=7001', rows[-1])
        self.assertEqual(calls(g, 'deploy'), ['deploy:7002', 'deploy:7001'])

    def test_a_busy_builder_is_not_hired_and_none_left_is_said(self):
        lua, g = station_bot()
        lua.execute("BUILDERS['7001'].busy=true;BUILDERS['7002'].busy=true")
        lua.eval('reading(10)')
        lua.execute('STATION.planned=4')
        self.assertIn('no_builder', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'deploy'), [])

    def test_the_players_own_builder_comes_first_and_costs_no_fee(self):
        lua, g = station_bot()
        lua.execute("BUILDERS['7001'].own=true")
        lua.eval('reading(10)')
        lua.execute('STATION.planned=4')
        self.assertIn('hire_builder=7001_own', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'money:50000'), [])

    def test_a_budget_the_wallet_cannot_pay_raises_the_wallet_cheat(self):
        lua, g = station_bot(money=1000000)
        lua.eval('reading(10)')
        lua.execute('STATION.planned=4')
        self.assertIn('budget_wallet', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet:2000000'])
        self.assertEqual(calls(g, 'money:2000000'), [])

    def test_every_money_transfer_is_inside_a_commit_scope(self):
        lua, g = station_bot()
        lua.eval('reading(10)')
        lua.execute('STATION.planned=4')
        readings(lua, 20, 12)
        inside = False
        for call in calls(g):
            if call.startswith('scope:'):
                inside = True
            elif call == 'flush':
                inside = False
            elif call.startswith('money:'):
                self.assertTrue(inside, call)


class NotTakenTests(unittest.TestCase):
    """What the build rules leave to the others."""

    def test_a_delivery_station_is_left_to_the_station_rule(self):
        lua, g = station_bot(subtype='deliver', dist=5000.0)
        row = lua.eval('reading(10)')
        self.assertNotIn('action=build', row)
        self.assertIn('dock_start', row)
        self.assertEqual(calls(g, 'plan:'), [])

    def test_a_station_with_modules_or_of_another_owner_is_not_planned(self):
        lua, g = station_bot()
        lua.execute('STATION.standing=3;STATION.built=3')
        self.assertNotIn('action=build', lua.eval('reading(10)'))
        lua, g = station_bot(owned=False)
        self.assertNotIn('action=build', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'plan:'), [])

    def test_a_station_without_requirements_is_not_taken(self):
        lua, g = station_bot("W.briefing={'Talk to the manager'}")
        self.assertNotIn('action=build', lua.eval('reading(10)'))

    def test_the_bought_plot_is_built_on_even_in_a_mission_of_another_type(self):
        lua, g = claim_bot(subtype='story')
        arrive(lua, 10)
        lua.execute("BUILD_SESSION.plots[1]='6000'")
        lua.eval('reading(50)')
        lua.execute("W.target=6000;W.class='station';W.text='T_DOCK (0 / 1)';W.step=2;W.dist=6000.0;" + FACTORY)
        self.assertIn('action=build_station_plan', lua.eval('reading(60)'))


class CheatTests(unittest.TestCase):
    """tools/dev/native_gate_bot_build.xml: the cue the rule raises, its own MD file."""

    def test_the_cue_listens_for_the_control_the_rule_raises(self):
        root = ElementTree.parse(DEV / 'native_gate_bot_build.xml').getroot()
        self.assertEqual(root.get('name'), 'X4LAN_BotBuild')
        triggers = [(e.get('screen'), e.get('control')) for e in root.iter('event_ui_triggered')]
        self.assertEqual(triggers, [("'X4LAN_UiReplay'", "'BotBuildWares'")])
        rule = (DEV / 'native_gate_bot_build_station.lua').read_text(encoding='utf-8')
        self.assertIn("ctx.cheat('BotBuildWares',{station=", rule)
        added = [e.get('ware') for e in root.iter('add_cargo')]
        self.assertEqual(added, ['$Wares.{$i}', '$Wares.{$i}'])            # wares only: what the construction misses

    def test_the_rule_files_follow_the_bot_file_convention(self):
        names = sorted(p.name for p in DEV.glob('native_gate_bot_build*.lua'))
        self.assertEqual(names, ['native_gate_bot_build.lua', 'native_gate_bot_build_plan.lua', 'native_gate_bot_build_station.lua'])
        for name in names:
            text = (DEV / name).read_text(encoding='utf-8')
            # no multiple assignment but of a function's several answers (local a,b=f())
            self.assertFalse(re.search(r'^[ \t]*\w+[ \t]*,[ \t]*\w+[ \t]*=[^=]', text, re.M), name)


if __name__ == '__main__':
    unittest.main()
