"""Fight targeting (tools/dev/native_gate_bot_targeting.lua: reader and rule targeting, M.targeting_engage) and the hunt
built on it (tools/dev/native_gate_bot_hunt.lua: opposing faction, macro, mass traffic at the station, the hop to the
faction's sector). Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The objective's targets are the list T: {id, class, dist, enemy, sector, owned, hull, shield, ship (a person's ship)}.
# The player's ship is 555 in sector 's1'.
TARGETS_WORLD = r'''
      T={}
      OBJTYPE=nil
      C.GetActiveObjectiveType=function() return OBJTYPE end
      C.GetMissionIDObjective2=function(m)
        return {objectiveText=W.text,curProgress=W.cur,maxProgress=W.max,numTargets=#T}
      end
      C.GetMissionIDObjectiveTarget=function(m,i)
        if T[i] then
          return T[i].id+0ULL
        end
        return 0ULL
      end
      function find(n)
        for _,t in ipairs(T) do
          if t.id==n then
            return t
          end
          if t.ship==n then
            return {id=n,class='ship',dist=t.dist,enemy=t.enemy,sector=t.sector,hull=t.hull,shield=t.shield}
          end
        end
      end
      C.GetContextByClass=function(id,class,self)
        local t=find(tonumber(id))
        if t and t.ship and class=='ship' then
          return t.ship+0ULL
        end
        return 0ULL
      end
      C.IsComponentClass=function(id,c)
        local t=find(tonumber(id))
        return t~=nil and t.class==c
      end
      C.GetDistanceBetween=function(a,b)
        local t=find(tonumber(b))
        return t and t.dist or -1
      end
      env.GetComponentData=function(id,a,b,c)
        if a=='isdocked' then
          return false
        end
        local t=find(tonumber(ids[id] or 0))
        if ids[id]=='555' or not t then
          return 's1'
        end
        if a=='sectorid' or a=='sector' then
          return t.sector or 's1',t.enemy,t.owned
        end
        if a=='hullpercent' then
          return t.hull,t.shield
        end
        return nil
      end
'''


def world(targets, **extra):
    """The bot with the targets (a Lua table text) and W overrides."""
    lua, g = bot(TARGETS_WORLD, **extra)
    lua.execute('T=' + targets)
    return lua, g


MINES = ("{{id=701,class='mine',dist=5000.0,enemy=true},{id=702,class='mine',dist=1500.0,enemy=true},"
         "{id=703,class='mine',dist=3000.0,enemy=true}}")


class TargetPickTests(unittest.TestCase):
    """The nearest of the objective's targets, kept while it is not much farther; a person's ship."""

    def test_the_nearest_of_the_group_is_fought_not_the_first(self):
        lua, g = world(MINES, subtype='destroy')
        row = lua.eval('reading(10)')
        self.assertIn('pick=2/3', row)
        self.assertIn('action=target_702_2/3_close_in_taps=1_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:702ULL'])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_far_the_autopilot_flies_to_the_nearest_with_the_guns_off(self):
        lua, g = world("{{id=701,class='ship',dist=30000.0,enemy=true},{id=702,class='ship',dist=9000.0,enemy=true}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=target_702_2/2_approach_9000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:702'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:702'])      # flying already: not asked again

    def test_the_current_target_stays_until_another_is_clearly_nearer(self):
        lua, g = world(MINES, subtype='destroy')
        lua.eval('reading(10)')
        lua.execute('T[3].dist=1200.0')                                  # 300 m nearer: no switch
        self.assertIn('action=target_702_', lua.eval('reading(20)'))
        lua.execute('T[3].dist=200.0')                                   # 1300 m nearer: the switch
        self.assertIn('action=target_703_3/3_', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'target'), ['target:702ULL', 'target:703ULL'])

    def test_a_person_to_kill_is_fought_in_his_ship_and_not_talked_to(self):
        lua, g = world("{{id=880,class='npc',ship=881,dist=9000.0,enemy=false}}", subtype='destroy')
        row = lua.eval('reading(10)')
        self.assertIn('pick=1/1:person', row)
        self.assertIn('action=target_881_1/1_person_approach_9000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:881'])
        lua.execute('T[1].dist=1500.0')
        self.assertIn('action=target_881_1/1_person_close_in_taps=1_fire', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'talk'), [])
        self.assertEqual(calls(g, 'target'), ['target:881ULL'])

    def test_a_person_whose_ship_cannot_be_read_is_left_to_the_approach_and_the_talk(self):
        lua, g = world("{{id=880,class='npc',dist=9000.0,enemy=false}}", subtype='destroy')   # GetContextByClass: 0
        row = lua.eval('reading(10)')
        self.assertNotIn('pick=', row)
        self.assertIn('action=autopilot', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:880'])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', calls(g, 'aim'))

    def test_a_person_of_a_talk_step_is_left_to_the_talk(self):
        lua, g = world("{{id=880,class='npc',ship=881,dist=1000.0,enemy=false}}", subtype='destroy')
        lua.execute("OBJTYPE='talkto'")
        row = lua.eval('reading(10)')
        self.assertNotIn('pick=', row)
        self.assertEqual(calls(g, 'talk'), ['talk:880'])

    def test_a_person_of_a_mission_that_is_no_fight_is_not_shot(self):
        lua, g = world("{{id=880,class='npc',ship=881,dist=1000.0,enemy=false}}", subtype='deliver')
        row = lua.eval('reading(10)')
        self.assertNotIn('pick=', row)
        self.assertEqual(calls(g, 'aim'), [])

    def test_a_patrol_group_of_ships_is_fought_whatever_the_relation(self):
        lua, g = world("{{id=901,class='ship',dist=1800.0,enemy=false}}", subtype='patrol')
        lua.execute("OBJTYPE='patrol'")
        row = lua.eval('reading(10)')
        self.assertIn('action=target_901_1/1_close_in_taps=1_fire', row)
        self.assertIn('aim:2:1', calls(g, 'aim'))

    def test_a_patrol_station_and_an_escort_group_are_left_alone(self):
        lua, g = world("{{id=950,class='station',dist=4000.0,enemy=false}}", subtype='patrol')
        self.assertNotIn('action=target_', lua.eval('reading(10)'))
        lua, g = world("{{id=901,class='ship',dist=800.0,enemy=false},{id=902,class='ship',dist=900.0,enemy=false}}",
                       subtype='escort')
        row = lua.eval('reading(10)')
        self.assertNotIn('pick=', row)
        self.assertEqual(calls(g, 'aim'), [])

    def test_the_players_own_ship_in_the_list_is_never_picked(self):
        lua, g = world("{{id=701,class='ship',dist=900.0,enemy=false,owned=true},{id=702,class='ship',dist=1500.0,enemy=false}}",
                       subtype='destroy')
        self.assertIn('action=target_702_2/2_', lua.eval('reading(10)'))


class GuardStepTests(unittest.TestCase):
    """Protect, defend, guard and escort steps: their targets are kept alive (we_distress_call: missiontype.fight with
    objective.protect on the friendly ship and objective.destroy on the attackers). A protect step is the guard's
    (native_gate_bot_guard.lua, order 245, before targeting 250 and targeting_hold 260: the backlog's hold_fire, which
    this file's header names as the owner): it watches the protected ship and fights its attackers with a line check, so
    these tests pin the guard's answers there; targeting_hold keeps the defend and guard steps."""

    def test_after_a_group_fight_a_protect_step_does_not_shoot_the_friendly_ship(self):
        lua, g = world("{{id=701,class='ship',dist=1500.0,enemy=true},{id=702,class='ship',dist=2400.0,enemy=true}}",
                       subtype='fight')
        lua.execute("OBJTYPE='destroy'")
        self.assertIn('action=target_701_1/2_', lua.eval('reading(10)'))   # the attackers: fought, the latch set
        before = len(calls(g))
        lua.execute("OBJTYPE='protect';T={{id=801,class='ship',dist=1500.0,enemy=false}}")
        row = lua.eval('reading(20)')
        after = calls(g)[before:]
        self.assertNotIn('pick=', row)
        self.assertIn('action=guard_watch_801_distance=1500', row)       # the guard by the protected ship, guns off
        self.assertNotIn('target:801ULL', after)
        self.assertNotIn('aim:2:1', after)
        self.assertIn('aim:0:0', after)                                    # the guns stop
        lua.eval('reading(30)')
        self.assertNotIn('target:801ULL', calls(g))

    def test_a_fresh_protect_group_of_friendly_ships_is_not_shot(self):
        lua, g = world("{{id=801,class='ship',dist=1500.0,enemy=false},{id=802,class='ship',dist=1800.0,enemy=false}}",
                       subtype='fight')
        lua.execute("OBJTYPE='protect'")
        row = lua.eval('reading(10)')
        self.assertNotIn('pick=', row)
        self.assertIn('action=guard_watch_801_distance=1500', row)       # the guard watches the first protected ship
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', calls(g, 'aim'))

    def test_defend_and_guard_steps_hold_fire_as_well(self):
        for kind in ('defend', 'guard'):
            lua, g = world("{{id=801,class='station',dist=3000.0,enemy=false}}", subtype='destroy')
            lua.execute("OBJTYPE='%s'" % kind)
            self.assertIn('action=target_hold_%s=801' % kind, lua.eval('reading(10)'))
            self.assertEqual(calls(g, 'target'), [])
            self.assertNotIn('aim:2:1', calls(g, 'aim'))

    def test_a_hostile_among_a_protect_steps_targets_is_fought(self):
        lua, g = world("{{id=801,class='ship',dist=1500.0,enemy=false},{id=802,class='ship',dist=1800.0,enemy=true}}",
                       subtype='fight')
        lua.execute("OBJTYPE='protect'")
        row = lua.eval('reading(10)')
        self.assertIn('pick=2/2:guard', row)
        # the guard fights the hostile target the targeting reader picked, once its line to it is clear of the
        # protected ship 801 (gap: the metres between the two)
        self.assertIn('action=guard_objective_802_close_in_taps=1_fire_gap=1500', row)
        self.assertEqual(calls(g, 'target'), ['target:802ULL'])

    def test_a_far_protect_target_is_left_to_the_approach_with_the_guns_off(self):
        lua, g = world("{{id=801,class='ship',dist=9000.0,enemy=false}}", subtype='fight')
        lua.execute("OBJTYPE='protect'")
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', calls(g, 'aim'))

    def test_a_patrol_mission_s_escort_step_does_not_fight_its_group(self):
        lua, g = world("{{id=901,class='ship',dist=1800.0,enemy=false}}", subtype='patrol')
        lua.execute("OBJTYPE='escort'")
        row = lua.eval('reading(10)')
        self.assertNotIn('pick=', row)
        self.assertNotIn('aim:2:1', calls(g, 'aim'))


class PerTargetTests(unittest.TestCase):
    """The close-in's state per target, match speed near a ship, the per-target feedback."""

    def test_a_new_target_starts_without_the_last_ones_throttle_state(self):
        lua, g = world("{{id=701,class='mine',dist=1500.0,enemy=true},{id=702,class='mine',dist=2400.0,enemy=true}}",
                       subtype='destroy')
        lua.eval('reading(10)')
        lua.execute('T[1].dist=1450.0')
        self.assertIn('close_in_taps=2', lua.eval('reading(20)'))
        lua.execute('table.remove(T,1);T[1].dist=1300.0')                 # the first is gone; the last one stays
        row = lua.eval('reading(30)')
        self.assertIn('action=target_702_1/1_close_in_taps=1_fire', row)  # not taps=3, not a turn_back
        self.assertEqual(calls(g, 'target'), ['target:701ULL', 'target:702ULL'])

    def test_after_a_flight_the_close_in_does_not_measure_against_the_distance_before_it(self):
        lua, g = world("{{id=701,class='mine',dist=1300.0,enemy=true},{id=702,class='mine',dist=8000.0,enemy=true}}",
                       subtype='destroy')
        lua.eval('reading(10)')
        lua.execute('T[1].dist=2800.0')
        self.assertIn('approach_2800', lua.eval('reading(20)'))
        lua.execute('T[1].dist=2100.0')
        row = lua.eval('reading(30)')
        self.assertNotIn('turn_back', row)                                 # live 23 Nov: 1317 m, a flight, 2187 m: turn_back
        self.assertIn('close_in', row)

    def test_near_a_ship_it_matches_its_speed_and_a_throttle_tap_lets_go(self):
        lua, g = world("{{id=701,class='ship',dist=500.0,enemy=true},{id=702,class='ship',dist=8000.0,enemy=true}}")
        self.assertIn('action=target_701_1/2_match_fire', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'key'), ['key:91:1'])
        lua.eval('reading(20)')                                           # the same answer: no new row
        self.assertEqual(calls(g, 'key'), ['key:91:1'])                    # held, not pressed again
        lua.execute('T[1].dist=1500.0')
        self.assertIn('close_in_taps=1', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'key'), ['key:91:1', 'key:91:0', 'key:13:1'])

    def test_the_match_key_is_let_go_when_no_reading_renews_it(self):
        lua, g = world("{{id=701,class='ship',dist=500.0,enemy=true},{id=702,class='ship',dist=8000.0,enemy=true}}")
        lua.eval('reading(10)')
        lua.eval('reading(20)')                                           # the interval: 10 ticks, the hold 30
        lua.execute('T={}')
        for tick in range(21, 60):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'key'), ['key:91:1', 'key:91:0'])

    def test_a_target_that_takes_no_damage_is_targeted_again_then_left_for_the_next(self):
        lua, g = world("{{id=701,class='mine',dist=1500.0,enemy=true,hull=100,shield=0},"
                       "{id=702,class='mine',dist=2400.0,enemy=true,hull=100,shield=0}}", subtype='destroy')
        rows = [lua.eval('reading(%d)' % (10 * i)) for i in range(1, 10)]
        self.assertIn('action=target_701_1/2_stale_retarget_way=1', rows[-1])
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:701')
        rows = [lua.eval('reading(%d)' % (10 * i)) for i in range(10, 18)]
        self.assertIn('action=target_701_1/2_stale_skip_way=2', rows[-1])
        self.assertIn('action=target_702_2/2_', lua.eval('reading(180)'))  # the next nearest (701 is skipped)

    def test_damage_keeps_the_target(self):
        lua, g = world("{{id=701,class='mine',dist=1500.0,enemy=true,hull=100,shield=0},"
                       "{id=702,class='mine',dist=2400.0,enemy=true,hull=100,shield=0}}", subtype='destroy')
        for i in range(1, 20):
            lua.execute('T[1].hull=%d' % (100 - 4 * i))
            row = lua.eval('reading(%d)' % (10 * i))
            self.assertNotIn('stale', row or '')


# Ships of the sector by owner: X (xenon, hostile), A (argon, not hostile), traffic near the station 600; other sectors
# 3002 and 3003 of the xenon, 3003 nearer with a xenon station 7001.
HUNT_WORLD = r'''
      SHIPS={
        [4242]={owner='xenon',enemy=true,dist=12000.0,macro='ship_xen_m_fighter_01_a_macro'},
        [4343]={owner='xenon',enemy=true,dist=30000.0,macro='ship_xen_s_fighter_01_a_macro'},
        [5151]={owner='argon',enemy=false,dist=100.0},
        [6161]={owner='criminal',enemy=true,traffic=true,dist=20000.0,anchor=3000.0},
        [6262]={owner='argon',enemy=false,dist=19000.0,anchor=1000.0},
      }
      OPP=nil
      SECTOR='s1'
      OUT={[3002]={},[3003]={7001}}
      C.GetMissionIDDetails=function(m) return {opposingFaction=OPP,activeBriefingStep=1,numBriefingObjectives=1} end
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==600 or n==7001 or n==7002 then return c=='station' end
        if SHIPS[n] then return c=='ship' end
        return tonumber(id)==W.target and c==W.class
      end
      C.GetDistanceBetween=function(a,b)
        local n=tonumber(b)
        if tonumber(a)==600 then return SHIPS[n] and SHIPS[n].anchor or 99999.0 end
        if n==3002 then return 50000000.0 end
        if n==3003 then return 20000000.0 end
        if SHIPS[n] then return SHIPS[n].dist end
        return W.dist
      end
      UNKNOWN={}
      C.IsKnownToPlayer=function(id) return not UNKNOWN[tonumber(id)] end
      C.GetNumSectorsByOwner=function(f) return f=='xenon' and 2 or 0 end
      C.GetSectorsByOwner=function(buf,n,f)
        buf[0]=3002ULL
        buf[1]=3003ULL
        return 2
      end
      env.GetComponentData=function(id,a,b,c)
        local n=tonumber(ids[id] or 0)
        if a=='isdocked' then return false end
        if a=='sectorid' then return SECTOR end
        if a=='name' then return 'Sector '..n end
        local s=SHIPS[n]
        if s and a=='isenemy' then return s.enemy,s.traffic==true,s.macro end
        if a=='sector' then return 's1',W.enemy end
        return SECTOR
      end
      env.ConvertIDTo64Bit=function(u)
        if ids[u] then return ids[u]..'ULL' end
        return tostring(u)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        local here=ids[sector]
        if here then
          if faction=='xenon' and OUT[tonumber(here)] then
            local out={}
            for _,n in ipairs(OUT[tonumber(here)]) do out[#out+1]=make_id(tostring(n)) end
            return out
          end
          return {}
        end
        local out={}
        for n,s in pairs(SHIPS) do
          if s.owner==faction and not s.gone then out[#out+1]=make_id(tostring(n)) end
        end
        table.sort(out,function(x,y) return tonumber(ids[x])<tonumber(ids[y]) end)
        return out
      end
'''

# The argon own the sectors 3002 and 3003 as well (with the stations 7002 and 7001 there): a hop would have a place.
ARGON_SECTORS = r'''
      C.GetNumSectorsByOwner=function(f) return 2 end
      OUT[3002]={7002}
      local listed=env.GetContainedObjectsByOwner
      env.GetContainedObjectsByOwner=function(faction,sector)
        if ids[sector] then
          return listed('xenon',sector)
        end
        return listed(faction,sector)
      end
'''


def hunt(**extra):
    world = {'target': 0, 'subtype': 'destroy'}
    world.update(extra)
    return bot(HUNT_WORLD, **world)


class HuntTests(unittest.TestCase):
    """native_gate_bot_hunt.lua on the targeting: the opposing faction, the macro, mass traffic, the hop."""

    def test_without_a_faction_the_nearest_hostile_ship_as_before(self):
        lua, g = hunt()
        self.assertIn('action=hunt_4242_approach_12000', lua.eval('reading(10)'))

    def test_the_opposing_faction_is_hunted_hostile_or_not(self):
        lua, g = hunt()
        lua.execute("OPP='argon'")
        row = lua.eval('reading(10)')
        self.assertIn('opp=argon', row)
        self.assertIn('action=hunt_5151_match_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:5151ULL'])

    def test_the_macro_the_step_names_is_hunted(self):
        lua, g = hunt()
        lua.execute("W.refs={{'shiptypes_s','ship_xen_s_fighter_01_a_macro'}}")
        self.assertIn('action=hunt_4343_approach_30000', lua.eval('reading(10)'))

    def test_after_a_station_step_the_traffic_near_it_comes_first(self):
        lua, g = hunt(target=600)
        lua.execute("W.class='station'")
        lua.eval('reading(10)')                                           # step 1: the station
        lua.execute('W.target=0')
        row = lua.eval('reading(20)')                                     # step 2: destroy, no target
        self.assertIn('action=hunt_6161_approach_20000', row)            # the criminal traffic, not the nearer xenon

    def test_the_civilian_texts_take_the_named_faction_traffic_and_not_its_police(self):
        lua, g = hunt(target=600)
        lua.execute("W.class='station';OPP='argon';SHIPS[6262].traffic=true")
        lua.execute(ARGON_SECTORS)                                        # the named faction owns sectors to hop to
        lua.eval('reading(10)')
        lua.execute('W.target=0')
        self.assertIn('action=hunt_6262_', lua.eval('reading(20)'))      # traffic near the station, not 5151 at 100 m
        lua.execute('SHIPS[6262].gone=true')
        row = lua.eval('reading(30)')                                     # no argon traffic left: no argon police shot
        self.assertIn('action=hunt_wait_anchor=600_at_9000', row)        # and no hop away from the station
        self.assertNotIn('hunt_hop', row)
        self.assertNotIn('autopilot:7001', calls(g, 'autopilot'))
        self.assertNotIn('autopilot:7002', calls(g, 'autopilot'))
        self.assertNotIn('aim:2:1', calls(g, 'aim'))                      # no shot while it waits

    def test_waiting_at_the_station_it_flies_back_when_it_drifted_out_of_the_radius(self):
        lua, g = hunt(target=600)
        lua.execute("W.class='station';OPP='argon'")
        lua.execute(ARGON_SECTORS)
        lua.eval('reading(10)')
        lua.execute('W.target=0;W.dist=14000.0')
        row = lua.eval('reading(20)')
        self.assertIn('action=hunt_wait_anchor=600_return_14000', row)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:600')
        lua.execute('W.dist=8000.0')
        self.assertIn('action=hunt_wait_anchor=600_at_8000', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot_stop')    # there: still, not on to a hop

    def test_criminal_texts_do_not_leave_the_station_for_a_far_hostile(self):
        lua, g = hunt(target=600)
        lua.execute("W.class='station'")
        lua.eval('reading(10)')
        lua.execute('W.target=0;SHIPS[6161].gone=true')                   # no criminal traffic; xenon far from 600
        row = lua.eval('reading(20)')
        self.assertIn('action=hunt_wait_anchor=600_', row)
        self.assertEqual(calls(g, 'target'), [])

    def test_the_station_is_noted_even_when_another_rule_answers_its_step(self):
        lua, g = hunt(target=600)
        lua.execute("W.class='station';OPP='argon'")
        lua.execute(ARGON_SECTORS)
        lua.execute("X4LAN_MISSION_BOT.rule{name='first',order=1,when=function(ctx) return ctx.kind=='object' end,"
                    "act=function(ctx) return 'first' end}")
        self.assertIn('action=first', lua.eval('reading(10)'))
        lua.execute('W.target=0')
        self.assertIn('action=hunt_wait_anchor=600_', lua.eval('reading(20)'))

    def test_no_prey_in_the_sector_hops_to_the_factions_nearest_sector(self):
        lua, g = hunt()
        lua.execute("OPP='xenon';SHIPS[4242].gone=true;SHIPS[4343].gone=true")
        row = lua.eval('reading(10)')
        self.assertIn('action=hunt_hop_sector=Sector_3003_via=7001_try=1', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:7001'])
        self.assertIn('hop_sector=Sector_3003_via=7001_flying', lua.eval('reading(20)'))
        lua.execute("SECTOR=make_id('3003');OUT[3002]={7002}")             # there, and nothing to shoot: the next one
        self.assertIn('action=hunt_hop_sector=Sector_3002_via=7002_try=1', lua.eval('reading(30)'))

    def test_with_a_faction_named_its_traffic_comes_first(self):
        lua, g = hunt()
        lua.execute("OPP='argon';SHIPS[6262].traffic=true")
        self.assertIn('action=hunt_6262_approach_19000', lua.eval('reading(10)'))   # not the police ship at 100 m

    def test_a_sector_the_player_does_not_know_is_not_hopped_to(self):
        lua, g = hunt()
        lua.execute("OPP='xenon';SHIPS[4242].gone=true;SHIPS[4343].gone=true;OUT[3002]={7002};UNKNOWN[3003]=true")
        self.assertIn('action=hunt_hop_sector=Sector_3002_via=7002_try=1', lua.eval('reading(10)'))

    def test_a_hop_the_autopilot_does_not_take_is_given_up(self):
        lua, g = hunt()
        lua.execute("OPP='xenon';SHIPS[4242].gone=true;SHIPS[4343].gone=true;OUT[3002]={7002}")
        rows = []
        for i in range(1, 5):
            lua.execute('AP=false')
            rows.append(lua.eval('reading(%d)' % (10 * i)))
        self.assertIn('try=3', rows[2])
        self.assertIn('Sector_3003_via=7001_given_up', rows[3])
        lua.execute('AP=false')
        self.assertIn('Sector_3002_via=7002_try=1', lua.eval('reading(50)'))

    def test_no_faction_and_no_prey_leaves_it_to_the_guidance(self):
        lua, g = hunt()
        lua.execute("SHIPS[4242].gone=true;SHIPS[4343].gone=true;SHIPS[6161].gone=true")
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_place_to_fly_to_is_the_guidances(self):
        lua, g = hunt(target=3100)
        lua.execute("W.class='sector';C.GetActiveObjectiveType=function() return 'flyto' end")
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), [])


if __name__ == '__main__':
    unittest.main()
