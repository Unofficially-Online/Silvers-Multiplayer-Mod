"""Rules subtarget, subtarget_lockbox and subtarget_standoff (tools/dev/native_gate_bot_subtarget.lua).

Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game). The world: the objective's
target 777 (W.class; a turret, a lock, a lockbox, an asteroid or a ship), the player's ship 555; W.parent the target's
ship or station (GetTopLevelContainer), W.hull and W.parent_hull the hull percentages, W.objtype the active objective's
type. Ship 777 has engine slots: slot 1 empty, slot 2 engine 6002 (working while W.engine_alive). W.rocks lists the
objective's targets (a rigged field) and W.dists their distances; W.speed the own ship's speed (GetComponentDetails);
W.soft X4's soft target (GetSofttarget2, unread while nil). STATE is the bot's state after each reading.
"""
import unittest

from mission_bot_harness import base, bot, calls


SUBTARGET_WORLD = r'''
      ConvertIDTo64Bit=env.ConvertIDTo64Bit       -- the global the lock list's events convert with
      X4LAN_MISSION_BOT.reader{name='zz_test_state',order=999,read=function(ctx) STATE=ctx.state end}
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==W.target and c=='ship_l' then return W.big==true end
        if W.rocks and c=='asteroid' then
          for _,rock in ipairs(W.rocks) do
            if tonumber(id)==rock then return true end
          end
        end
        return base_class(id,c)
      end
      C.IsSurfaceElement=function(id) return W.surface==true and tonumber(id)==W.target end
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetTopLevelContainer=function(id)
        if tonumber(id)==W.target and W.parent then return W.parent+0ULL end
        return 0ULL
      end
      C.IsComponentOperational=function(id)
        local n=tonumber(id)
        if n==6002 then return W.engine_alive~=false end
        if n==6101 then return W.lock1_alive~=false end
        return true
      end
      C.GetNumUpgradeSlots=function(holder,macro,kind)
        if tonumber(holder)==777 and kind=='engine' then return 2 end
        return 0
      end
      C.GetUpgradeSlotCurrentComponent=function(holder,kind,slot)
        if tonumber(holder)==777 and kind=='engine' and slot==2 then return 6002ULL end
        return 0ULL
      end
      local base_objective=C.GetMissionIDObjective2
      C.GetMissionIDObjective2=function(m)
        local objective=base_objective(m)
        if W.rocks then objective.numTargets=#W.rocks end
        return objective
      end
      local base_member=C.GetMissionIDObjectiveTarget
      C.GetMissionIDObjectiveTarget=function(m,i)
        if W.rocks then
          local rock=W.rocks[i]
          return rock and rock+0ULL or 0ULL
        end
        return base_member(m,i)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local d=W.dists and W.dists[tonumber(b)]
        if d then return d end
        return base_distance(a,b)
      end
      C.GetComponentDetails=function(id,c)
        if W.speed==nil then error('unread') end
        return {speed=W.speed}
      end
      C.GetSofttarget2=function()
        if W.soft==nil then error('unread') end
        return {softtargetID=W.soft+0ULL}
      end
      local base_set=C.SetSofttarget
      C.SetSofttarget=function(id,c)
        if W.soft~=nil then W.soft=tonumber(id) end
        return base_set(id,c)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local digits=ids[id]
        if a=='hullpercent' then
          if digits=='777' then return W.hull end
          if W.parent and digits==tostring(W.parent) then return W.parent_hull end
          return nil
        end
        if a=='macro' then return digits=='777' and W.macro or nil end
        if a=='locks' then
          if digits=='777' and W.locks then return {make_id('6101'),make_id('6102')} end
          return nil
        end
        if a=='sector' and W.parent and digits==tostring(W.parent) then return W.sector end
        return base_data(id,a,b)
      end
      -- the lock list's cue answering (native_gate_bot_subtarget.xml): begin, one event per lock, end
      function md_locks(box,locks,count)
        local B=X4LAN_MISSION_BOT
        B.subtarget_on_locks_begin(nil,make_id(box))
        for _,lock in ipairs(locks) do
          B.subtarget_on_lock(nil,make_id(lock))
        end
        B.subtarget_on_locks_end(nil,count or #locks)
      end
'''

TURRET = dict(class_='turret', parent=7000, hull=80.0, parent_hull=90.0, objtype='destroy')


def world(**overrides):
    """W fields for bot(): class_ becomes the Lua field class (a Python keyword)."""
    fields = dict(overrides)
    if 'class_' in fields:
        fields['class'] = fields.pop('class_')
    return fields


def make(**overrides):
    return bot(SUBTARGET_WORLD, **world(**overrides))


def aims(g):
    """The aim assist's calls: 'aim:2:1' fires, 'aim:0:0' stops."""
    return [c for c in base.values(g.calls) if c.startswith('aim:')]


class SubsystemTests(unittest.TestCase):
    """rule subtarget: a turret, engine, shield or lock of the objective's target."""

    def test_far_the_autopilot_flies_to_the_components_ship_not_to_the_component(self):
        lua, g = make(dist=4000.0, **TURRET)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_turret_777_of=7000_approach_4000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:7000'])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', aims(g))

    def test_in_another_sector_the_autopilot_flies_to_the_components_ship(self):
        lua, g = make(dist=10.0, sector='s2', **TURRET)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_turret_777_of=7000_approach_other_sector', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:7000'])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', aims(g))

    def test_near_it_targets_the_component_closes_in_and_fires(self):
        lua, g = make(dist=1500.0, **TURRET)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_turret_777_of=7000_way=close_close_in_taps=1_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertIn('aim:2:1', aims(g))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])      # targeted once

    def test_a_stalled_way_is_followed_by_match_speed_then_the_stand_off(self):
        lua, g = make(dist=1200.0, **TURRET)
        lua.eval('reading(10)')
        for tick in range(20, 60, 10):                                # nothing moves for four readings
            lua.eval('reading(%d)' % tick)
        row = lua.eval('reading(60)')
        self.assertIn('way=match_matched_fire', row)
        self.assertIn('key:91:1', calls(g, 'key'))                    # match speed (0x5b) tapped once
        for tick in range(70, 100, 10):                                # four more readings: the stand-off
            row = lua.eval('reading(%d)' % tick)
        self.assertIn('way=standoff_standoff_stop_1200_fire', row)
        self.assertIn('key:123:0', calls(g, 'key'))                   # the stop action (0x7b)

    def test_a_falling_hull_keeps_the_way(self):
        lua, g = make(dist=1200.0, **TURRET)
        for tick in range(10, 90, 10):
            g.W.hull = 80.0 - tick / 10.0                             # each reading the turret has lost some hull
            lua.eval('reading(%d)' % tick)
            self.assertEqual(lua.eval('STATE.subtarget_way'), 1)      # still 'close', read from the state
        self.assertEqual(lua.eval('STATE.subtarget_aim_digits'), '777')

    def test_the_next_turret_starts_again_at_the_first_way(self):
        lua, g = make(dist=1200.0, **TURRET)
        for tick in range(10, 70, 10):                                # stalled: the second way
            lua.eval('reading(%d)' % tick)
        self.assertEqual(lua.eval('STATE.subtarget_way'), 2)
        g.W.target = 778                                              # that turret is gone: X4 points at the next
        lua.execute("C.IsComponentClass=(function(old) return function(id,c) "
                    "if tonumber(id)==778 then return c=='turret' end return old(id,c) end end)(C.IsComponentClass)")
        row = lua.eval('reading(70)')
        self.assertIn('subtarget_turret_778_', row)
        self.assertIn('way=close', row)
        self.assertEqual(lua.eval('STATE.subtarget_way'), 1)

    def test_the_guns_stop_while_the_components_ship_is_nearly_dead(self):
        lua, g = make(dist=1200.0, **dict(TURRET, parent_hull=20.0))
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_turret_777_of=7000_hold_fire_parent_hull=20', row)
        self.assertNotIn('aim:2:1', aims(g))
        self.assertEqual(calls(g, 'target'), [])

    def test_the_soft_target_is_set_again_when_another_call_moved_it(self):
        lua, g = make(dist=1200.0, soft=0, **TURRET)
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])      # X4 still has it: no second call
        g.W.soft = 7000                                               # e.g. the fight rule targeted the ship's hull
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'target'), ['target:777ULL', 'target:777ULL'])

    def test_after_another_rule_answered_the_soft_target_is_set_again(self):
        lua, g = make(dist=1200.0, **TURRET)                          # X4's soft target unread: the rule's own memory
        lua.eval('reading(10)')
        g.W.objtype = 'flyto'                                         # one reading under another objective
        self.assertNotIn('subtarget', lua.eval('reading(20)'))
        g.W.objtype = 'destroy'
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'target'), ['target:777ULL', 'target:777ULL'])

    def test_a_ship_whose_objective_names_its_engines_has_its_engine_targeted(self):
        lua, g = make(dist=1500.0, class_='ship', text='Destroy the engines of the freighter', subtype='destroy',
                      objtype='destroy', hull=90.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_engine_6002_of=777_way=close', row)
        self.assertEqual(calls(g, 'target'), ['target:6002ULL'])     # the slot's engine, not the ship

    def test_a_big_ship_whose_objective_names_its_engines_is_no_stand_off(self):
        lua, g = make(dist=1500.0, class_='ship', big=True, text='Destroy the engines of the freighter',
                      subtype='destroy', objtype='destroy', hull=90.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_engine_6002_of=777_way=close', row)
        self.assertNotIn('big_hull', row)

    def test_a_ship_whose_named_engines_are_gone_is_left_to_the_fight(self):
        lua, g = make(dist=1500.0, class_='ship', text='Destroy the engines of the freighter', subtype='destroy',
                      objtype='destroy', engine_alive=False)
        row = lua.eval('reading(10)')
        self.assertIn('action=close_in_taps=1_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])

    def test_a_plain_ship_fight_is_left_to_the_fight_rule(self):
        lua, g = make(dist=1500.0, class_='ship', text='Destroy the targets', objtype='destroy')
        row = lua.eval('reading(10)')
        self.assertIn('action=close_in_taps=1_fire', row)
        self.assertNotIn('subtarget', row)

    def test_a_station_is_left_to_the_station_fight(self):
        lua, g = make(dist=1500.0, class_='station', text='Destroy the turrets of the station', subtype='destroy',
                      objtype='destroy')
        row = lua.eval('reading(10)')
        self.assertNotIn('subtarget', row)

    def test_a_component_of_a_mission_that_is_no_fight_is_not_shot(self):
        lua, g = make(dist=1200.0, subtype='repair', **dict(TURRET, objtype=None))
        row = lua.eval('reading(10)')
        self.assertNotIn('subtarget', row)
        self.assertNotIn('aim:2:1', aims(g))

    def test_a_surface_element_under_a_scan_objective_is_not_shot(self):
        lua, g = make(dist=1200.0, class_='?', surface=True, enemy=True, objtype='scan')
        row = lua.eval('reading(10)')
        self.assertNotIn('subtarget', row)
        self.assertNotIn('aim:2:1', aims(g))
        self.assertEqual(calls(g, 'target'), [])

    def test_a_surface_element_of_a_fight_is_shot_when_x4_names_no_objective(self):
        lua, g = make(dist=1200.0, class_='?', surface=True, enemy=True, objtype=None)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_surface_777_of=-_way=close', row)
        self.assertIn('aim:2:1', aims(g))

    def test_a_hostile_ship_under_a_scan_objective_has_no_shield_shot(self):
        lua, g = make(dist=1500.0, class_='ship', enemy=True, text='Scan the shield generator', objtype='scan')
        row = lua.eval('reading(10)')
        self.assertNotIn('subtarget', row)
        self.assertNotIn('target:6002ULL', calls(g, 'target'))

    def test_a_lock_to_destroy_is_held_at_the_lockbox_band_and_shot(self):
        # the tutorial's objective.destroy on $box.locks.operational.list: a lock, no top-level container (0)
        lua, g = make(dist=500.0, class_='lock', objtype='destroy', subtype='tutorial', hull=100.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_lock_777_of=-_way=standoff_standoff_stop_500_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertEqual(calls(g, 'autopilot'), [])                   # no flight onto the box
        self.assertIn('key:123:0', calls(g, 'key'))
        g.W.dist = 4000.0
        row = lua.eval('reading(20)')
        self.assertIn('action=subtarget_lock_777_of=-_standoff_approach_4000', row)
        self.assertEqual(aims(g)[-1], 'aim:0:0')


class LockboxTests(unittest.TestCase):
    """rule subtarget_lockbox: a lockbox to open, by its locks; never by fire at the box."""

    BOX = dict(class_='lockbox', subtype='find', objtype='unlock', hull=100.0)

    def test_near_the_ship_stops_and_its_working_lock_is_targeted_and_shot(self):
        lua, g = make(dist=500.0, locks=True, lock1_alive=False, **self.BOX)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_lockbox_777_lock=6102_locks=1_from=data_standoff_stop_500_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:6102ULL'])
        self.assertIn('key:123:0', calls(g, 'key'))
        self.assertIn('aim:2:1', aims(g))

    def test_far_the_autopilot_flies_to_the_box_with_the_guns_off(self):
        lua, g = make(dist=3000.0, locks=True, **self.BOX)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_lockbox_777_standoff_approach_3000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertNotIn('aim:2:1', aims(g))

    def test_without_a_lock_list_the_box_is_not_shot_and_the_md_cue_is_asked(self):
        lua, g = make(dist=500.0, **self.BOX)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_lockbox_777_locks=unread_ask_standoff_stop_500', row)
        self.assertEqual(calls(g, 'ui:'), ['ui:SubtargetLocks'])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', aims(g))
        row = lua.eval('reading(20)')
        self.assertIn('locks=unread_hold_standoff_hold_500', row)
        self.assertEqual(calls(g, 'ui:'), ['ui:SubtargetLocks'])      # asked once until M.SUBTARGET_LOCK_ASK_AGAIN
        for tick in range(30, 70, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'ui:'), ['ui:SubtargetLocks', 'ui:SubtargetLocks'])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', aims(g))

    def test_the_md_cues_lock_list_is_shot_lock_by_lock(self):
        lua, g = make(dist=500.0, lock1_alive=True, **self.BOX)
        lua.eval('reading(10)')
        lua.execute("md_locks('777',{'6101','6102'})")
        row = lua.eval('reading(20)')
        self.assertIn('action=subtarget_lockbox_777_lock=6101_locks=2_from=md_standoff_hold_500_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:6101ULL'])
        g.W.lock1_alive = False                                       # the first lock is shot open
        row = lua.eval('reading(30)')
        self.assertIn('lock=6102_locks=1_from=md', row)
        self.assertEqual(calls(g, 'target'), ['target:6101ULL', 'target:6102ULL'])

    def test_an_answer_for_another_box_or_a_refused_one_is_no_list(self):
        lua, g = make(dist=500.0, **self.BOX)
        lua.execute("md_locks('888',{'6101'})")
        lua.execute("md_locks('777',{},-1)")
        row = lua.eval('reading(10)')
        self.assertIn('locks=unread_ask', row)
        self.assertNotIn('aim:2:1', aims(g))

    def test_a_falling_box_hull_stops_the_lock_fire(self):
        lua, g = make(dist=500.0, locks=True, **self.BOX)
        lua.eval('reading(10)')
        g.W.hull = 40.0
        row = lua.eval('reading(20)')
        self.assertIn('hold_fire_box_hull=40', row)
        self.assertEqual(aims(g)[-1], 'aim:0:0')

    def test_a_stalled_lock_fire_moves_to_the_nearer_band(self):
        lua, g = make(dist=500.0, locks=True, **self.BOX)
        row = lua.eval('reading(10)')
        self.assertIn('standoff_stop_500_fire', row)
        for tick in range(20, 70, 10):                                # nothing moves: band 2 (150-400 m)
            row = lua.eval('reading(%d)' % tick) or row
        self.assertEqual(lua.eval('STATE.subtarget_band'), 2)
        self.assertIn('action=subtarget_lockbox_777_standoff_approach_500', row)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:777')

    def test_an_explosive_box_is_held_farther_away(self):
        lua, g = make(dist=500.0, locks=True, macro='sm_gen_lockbox_explosive_01_macro', **self.BOX)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_lockbox_777_explosive_lock=6101_locks=2_from=data_standoff_back_500_fire', row)
        self.assertEqual(calls(g, 'key'), ['key:14:1'])

    def test_a_lockbox_to_collect_is_no_lockbox_to_open(self):
        lua, g = make(dist=500.0, locks=True, **dict(self.BOX, objtype='collect'))
        row = lua.eval('reading(10)')
        self.assertNotIn('subtarget', row)
        self.assertEqual(calls(g, 'target'), [])


class StandoffTests(unittest.TestCase):
    """rule subtarget_standoff: a rigged asteroid field or a big hull, from a distance."""

    ROCK = dict(class_='asteroid', subtype='destroy', objtype='destroy', hull=100.0)

    def field(self, dists, **overrides):
        lua, g = make(**dict(self.ROCK, **overrides))
        rocks = sorted(dists)
        lua.execute('W.rocks={%s}' % ','.join(str(rock) for rock in rocks))
        lua.execute('W.dists={%s}' % ','.join('[%d]=%.1f' % (rock, dists[rock]) for rock in rocks))
        return lua, g

    def test_a_rigged_asteroid_is_approached_held_outside_its_blast_and_shot(self):
        lua, g = make(dist=3000.0, **self.ROCK)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_asteroid_777_field=1_band=1300-2200_standoff_approach_3000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        g.W.dist = 1800.0
        row = lua.eval('reading(20)')
        self.assertIn('action=subtarget_asteroid_777_field=1_band=1300-2200_standoff_stop_1800_fire', row)
        self.assertIn('autopilot_stop', base.values(g.calls))
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertIn('aim:2:1', aims(g))
        g.W.dist = 900.0                                              # drifted inside: back off
        self.assertIn('standoff_back_900_fire', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'key')[-1], 'key:14:1')

    def test_the_nearest_member_of_the_field_is_aimed_at_not_target_one(self):
        lua, g = self.field({777: 3000.0, 778: 1800.0})
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_asteroid_778_field=2_band=1300-2200_standoff_stop_1800_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:778ULL'])
        self.assertEqual(calls(g, 'autopilot'), [])                   # no leg towards 777 past 778

    def test_a_member_under_the_band_on_the_way_backs_the_ship_off(self):
        lua, g = self.field({777: 3000.0, 778: 900.0})
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_asteroid_778_field=2_band=1300-2200_standoff_back_900_fire', row)
        self.assertEqual(calls(g, 'key'), ['key:14:1'])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_the_leg_ends_when_another_member_comes_near_the_flight_line(self):
        lua, g = self.field({777: 4000.0, 778: 5000.0})
        self.assertIn('subtarget_asteroid_777_field=2_band=1300-2200_standoff_approach_4000', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        lua.execute('W.dists[777]=2600.0; W.dists[778]=1250.0')       # the flight passes 778 within 1.3 km
        row = lua.eval('reading(20)')
        self.assertIn('action=subtarget_asteroid_778_field=2_band=1300-2200_standoff_back_1250_fire', row)
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'])   # not flown on
        self.assertIn('autopilot_stop', base.values(g.calls))
        self.assertEqual(calls(g, 'target'), ['target:778ULL'])

    def test_a_field_member_in_another_sector_is_not_counted(self):
        lua, g = self.field({777: 3000.0, 778: 1800.0})
        lua.execute("local old=env.GetComponentData; env.GetComponentData=function(id,a,b) "
                    "if a=='sector' and ids[id]=='778' then return 's9' end return old(id,a,b) end")
        row = lua.eval('reading(10)')
        self.assertIn('subtarget_asteroid_777_field=1_', row)

    def test_the_autopilot_leg_ends_early_by_the_ships_speed(self):
        lua, g = make(dist=3000.0, speed=1500, **self.ROCK)          # 1500 m/s * 1/3 s per reading * 2 = 1000 m
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_asteroid_777_field=1_band=1300-2200_standoff_stop_3000_lead=1000_fire', row)
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertIn('key:123:0', calls(g, 'key'))
        g.W.speed = 0
        g.W.dist = 2400.0                                             # stood within the drift: held, not flown again
        self.assertIn('standoff_hold_2400_fire', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_far_in_the_sector_the_field_is_flown_by_the_stand_off(self):
        lua, g = make(dist=9000.0, **self.ROCK)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_asteroid_777_field=1_band=1300-2200_standoff_approach_9000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertNotIn('aim:2:1', aims(g))

    def test_in_another_sector_the_approach_rule_flies(self):
        lua, g = make(dist=9000.0, sector='s2', **self.ROCK)
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot', row)
        self.assertNotIn('subtarget', row)

    def test_a_big_hull_whose_hull_does_not_fall_gets_the_nearer_band(self):
        lua, g = make(dist=1500.0, class_='ship', big=True, subtype='destroy', objtype='destroy', hull=100.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=subtarget_big_hull_777_band=1200-2200_standoff_stop_1500_fire', row)
        for tick in range(20, 70, 10):
            row = lua.eval('reading(%d)' % tick) or row
        self.assertIn('band=700-1200_standoff_approach_1500', row)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:777')

    def test_a_small_ship_and_a_peaceful_asteroid_are_no_stand_off_targets(self):
        lua, g = make(dist=1500.0, class_='ship', subtype='destroy', objtype='destroy')
        self.assertNotIn('subtarget', lua.eval('reading(10)'))
        lua, g = make(dist=1500.0, **dict(self.ROCK, subtype='mining', objtype=None))
        self.assertNotIn('subtarget', lua.eval('reading(10)'))

    def test_an_asteroid_under_a_scan_objective_is_no_stand_off(self):
        lua, g = make(dist=1500.0, **dict(self.ROCK, objtype='scan'))
        self.assertNotIn('subtarget', lua.eval('reading(10)'))       # what the built-in fight rule does is its own


if __name__ == '__main__':
    unittest.main()
