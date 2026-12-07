"""Rules board_operation and board (tools/dev/native_gate_bot_board.lua) and the stopgap's MD cue
(tools/dev/native_gate_bot_board.xml). Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the
game's boarding)."""
import importlib.util
import unittest
import xml.etree.ElementTree as ElementTree

from mission_bot_harness import ROOT, bot, calls


# The mission's ship to board is 777 (an L trader of another faction), the player's own ship 555 (owner 'player').
# PROPS holds what GetComponentData answers per component; TURRETS the ship's turret slots (their digits), OWN_TURRETS
# the own ship's; W.marines the marines aboard the own ship (tier 1 of three), W.boarded / W.phase / W.op_approach /
# W.op_insertion X4's boarding operation of the player on 777. Every world-changing mock notes its call; reads do not.
BOARD_WORLD = r'''
      W.objtype='board'
      W.marines=0
      W.boarded=false
      W.phase=''
      W.op_approach=30
      W.op_insertion=50
      PROPS={['777']={hullpercent=100,shieldpercent=100,iscapturable=true,isplayerowned=false,canbeclaimed=false,
                      macro='ship_arg_l_trans_container_01_a_macro'},
             ['555']={owner='player'}}
      TURRETS={}
      OWN_TURRETS={}
      local function slots_of(id)
        if tonumber(id)==777 then return TURRETS end
        if tonumber(id)==555 then return OWN_TURRETS end
        return {}
      end
      C.GetActiveObjectiveType=function() return W.objtype end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local props=PROPS[ids[id]]
        if props and b==nil and props[a]~=nil then return props[a] end
        return base_data(id,a,b)
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==777 then return c=='ship' end
        return base_class(id,c)
      end
      C.GetNumUpgradeSlots=function(id,macro,kind)
        if kind=='turret' then return #slots_of(id) end
        return 0
      end
      C.GetUpgradeSlotCurrentComponent=function(id,kind,slot)
        local turret=slots_of(id)[tonumber(slot)]
        if turret then return tonumber(turret)+0ULL end
        return 0ULL
      end
      C.IsComponentOperational=function(id)
        local props=PROPS[tostring(tonumber(id))]
        if props then return props.working~=false end
        return true
      end
      C.GetNumTiersOfRole=function(role) return 3 end
      C.GetRoleTiers2=function(result,count,ship,role,arriving)
        for i=0,2 do
          result[i].skilllevel=i*5
          result[i].amount=i==0 and W.marines or 0
        end
        return 3
      end
      C.IsDefensibleBeingBoardedBy=function(id,faction)
        return W.boarded==true and tonumber(id)==777 and faction=='player'
      end
      C.GetCurrentBoardingPhase=function(id,faction) return W.phase end
      C.GetBoardingRiskThresholds=function(id,faction) return {approach=W.op_approach,insertion=W.op_insertion} end
      C.SetAllTurretsArmed=function(ship,arm) note('turrets_armed:'..tostring(ship)..':'..tostring(arm)) end
      C.CreateBoardingOperation=function(target,faction,approach,insertion)
        note('create:'..tostring(target)..':'..faction..':'..approach..':'..insertion)
        return true
      end
      C.AddAttackerToBoardingOperation=function(target,ship,faction,action,amounts,skills,tiers)
        local marines=tonumber(amounts[0])..':'..tonumber(skills[2])..':'..tiers
        note('add:'..tostring(ship)..':'..faction..':'..action..':'..marines)
        return true
      end
      C.StartBoardingOperation=function(target,faction) note('start:'..tostring(target)..':'..faction);return true end
      local base_event=env.AddUITriggeredEvent
      env.AddUITriggeredEvent=function(screen,control,v)
        if control=='Marines' then note('cheat:Marines:'..tostring(ids[v.ship])..':'..v.amount);return end
        if control=='Hull' then note('cheat:Hull:'..tostring(ids[v.ship])..':'..v.percent);return end
        if control=='BotBoardStart' then
          local ships=tostring(ids[v.ship])..':'..tostring(ids[v.target])
          note('cheat:BotBoardStart:'..ships..':'..v.approach..':'..v.insertion)
          return
        end
        base_event(screen,control,v)
      end
'''


# The boarded ship 777 seen by the hunt rule (order 90): a Xenon ship the player is hostile with.
HOSTILE_777 = r'''
      env.GetContainedObjectsByOwner=function(faction)
        if faction=='xenon' then return {make_id('777')} end
        return {}
      end
      local data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='isenemy' then return ids[id]=='777' end
        return data(id,a,b)
      end
'''


def set_turrets(lua, *working):
    """The ship's turrets 4001, 4002, ...: True works (hull 100), False is destroyed (hull 0)."""
    lines = ['TURRETS={}']
    for index, works in enumerate(working):
        digits = str(4001 + index)
        lines.append("TURRETS[#TURRETS+1]='%s'" % digits)
        lines.append("PROPS['%s']={working=%s,hullpercent=%d}" % (digits, 'true' if works else 'false', 100 if works else 0))
    lua.execute('\n'.join(lines))


def quick(lua, readings=2, per_way=2):
    """Fewer readings per try, so that a test sees the next ways soon."""
    lua.execute('X4LAN_MISSION_BOT.BOARD_TRY_READINGS=%d X4LAN_MISSION_BOT.BOARD_TRIES_PER_WAY=%d' % (readings, per_way))


def readings(lua, first, last):
    """The bot's readings from tick first to tick last, every 10 ticks; the rows it printed."""
    rows = []
    for tick in range(first, last + 1, 10):
        row = lua.eval('reading(%d)' % tick)
        if row:
            rows.append(row)
    return rows


class BoardApproachTests(unittest.TestCase):
    """Steps 1 and 2: to the ship, marines aboard, its turrets and its hull down, the guns stopped at the goal."""

    def test_far_the_autopilot_takes_the_ship_there_and_the_marines_cheat_comes_early(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=9000.0, enemy=True)
        row = lua.eval('reading(10)')
        self.assertIn('action=board_approach_9000_way=follow_follow_start_marines_give=30_try=1', row)
        self.assertIn('objtype=board', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertEqual(calls(g, 'cheat:Marines'), ['cheat:Marines:555:30'])
        self.assertEqual(calls(g, 'aim'), [])            # hostile, and not shot: the fight rule did not answer
        self.assertEqual(calls(g, 'target'), [])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])     # flying already: not asked again

    def test_an_autopilot_that_holds_the_ship_off_is_followed_by_the_close_in(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=3000.0, marines=30)
        quick(lua)
        readings(lua, 10, 30)                       # 3 km off, not nearer: two readings without progress
        self.assertEqual(calls(g, 'key'), [])
        self.assertIn('action=board_approach_3000_way=close_close_in_taps=1', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        lua, g = bot(BOARD_WORLD, subtype='board', sector='s2', marines=30)   # another sector: the autopilot only
        quick(lua)
        readings(lua, 10, 60)
        self.assertEqual(calls(g, 'key'), [])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_near_it_waits_for_the_marines_then_turns_its_own_turrets_off_and_shoots_a_turret(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0)
        set_turrets(lua, True, True, True)
        lua.execute("OWN_TURRETS={'5001'}")
        self.assertIn('action=board_marines_give=30_try=1_follow_start', lua.eval('reading(10)'))
        self.assertIn('action=board_marines_wait_have=0_follow', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'aim'), [])
        g.W.marines = 30
        row = lua.eval('reading(30)')
        self.assertIn('action=board_turrets_3/3_turret=4001_way=follow_follow_fire_own_turrets_off', row)
        self.assertEqual(calls(g, 'turrets_armed'), ['turrets_armed:555ULL:false'])
        self.assertEqual(calls(g, 'target'), ['target:4001ULL'])
        self.assertIn('aim:2:1', calls(g, 'aim'))
        self.assertEqual(calls(g, 'cheat:Marines'), ['cheat:Marines:555:30'])

    def test_an_own_ship_without_turrets_is_not_touched(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        set_turrets(lua, True)
        self.assertIn('action=board_turrets_1/1_turret=4001_way=follow_follow_start_fire objective', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'turrets_armed'), [])

    def test_marines_that_do_not_show_are_given_again_and_without_any_it_stands_by(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0)
        quick(lua)
        rows = readings(lua, 10, 80)
        self.assertEqual(calls(g, 'cheat:Marines'), ['cheat:Marines:555:30', 'cheat:Marines:555:30'])
        self.assertIn('action=board_no_marines_tries=2_follow', rows[-1])
        self.assertEqual(calls(g, 'aim'), [])

    def test_some_marines_after_the_cheats_are_enough_to_go_on(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=4)
        quick(lua)
        rows = readings(lua, 10, 80)
        self.assertEqual(calls(g, 'cheat:Marines'), ['cheat:Marines:555:26', 'cheat:Marines:555:26'])
        self.assertIn('action=board_hull_100', rows[-1])    # no turrets: the hull is next

    def test_a_turret_that_does_not_fall_is_followed_by_the_next_and_then_by_the_close_in(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        quick(lua)
        set_turrets(lua, True, True, True)
        readings(lua, 10, 60)
        self.assertEqual(calls(g, 'target'), ['target:4001ULL', 'target:4002ULL'])
        self.assertEqual(calls(g, 'key'), [])
        row = lua.eval('reading(70)')
        self.assertIn('action=board_turrets_3/3_turret=4003_way=close_close_in_taps=1_fire', row)
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        self.assertIn('autopilot_stop', calls(g, 'autopilot'))      # the close-in flies by the keys

    def test_after_every_way_the_turrets_are_left_and_the_hull_is_next(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        quick(lua)
        set_turrets(lua, True, True, True)
        rows = readings(lua, 10, 130)
        self.assertIn('action=board_hull_100_shield=100_goal=50_way=follow', rows[-1])
        self.assertEqual(calls(g, 'target')[-1], 'target:777ULL')

    def test_a_destroyed_turret_is_progress_and_the_next_working_one_is_aimed(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        set_turrets(lua, True, True)
        lua.eval('reading(10)')
        lua.execute("PROPS['4001'].working=false")
        self.assertIn('action=board_turrets_1/2_turret=4002', lua.eval('reading(20)'))
        lua.execute("PROPS['4002'].working=false")
        self.assertIn('action=board_hull_100', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'target'), ['target:4001ULL', 'target:4002ULL', 'target:777ULL'])

    def test_the_hull_is_brought_down_to_the_goal_and_the_guns_stop_there(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        self.assertIn('action=board_hull_100_shield=100_goal=50_way=follow_follow_start_fire', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'aim'), ['aim:2:1'])
        lua.execute("PROPS['777'].hullpercent=60")
        lua.execute("PROPS['777'].shieldpercent=0")
        self.assertIn('action=board_hull_60_shield=0_goal=50', lua.eval('reading(20)'))
        lua.execute("PROPS['777'].hullpercent=49")
        row = lua.eval('reading(30)')
        self.assertIn('action=board_start_stock_create=true_add=true_start=true_approach=verylow/20_insertion=medium/50_try=1', row)
        self.assertEqual(calls(g, 'aim'), ['aim:2:1', 'aim:0:0'])
        self.assertEqual(calls(g, 'create'), ['create:777ULL:player:20:50'])   # the boarding context's calls, captured

    def test_a_hull_that_does_not_fall_brings_the_close_in_and_then_the_start_without_any_cheat(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        quick(lua)
        readings(lua, 10, 30)                       # the guns with the autopilot: two readings without progress
        self.assertIn('way=close_close_in_taps=1_fire', lua.eval('reading(40)'))
        lua.eval('reading(50)')                     # the guns with the close-in: two readings without progress
        row = lua.eval('reading(60)')
        # every way had its tries: the start takes the risk the hull passes, no cheat on the mission's target
        self.assertIn('action=board_start_stock_create=true_add=true_start=true_approach=verylow/20_insertion=veryhigh/100_try=1', row)
        self.assertNotIn('assisted', row)
        self.assertEqual(calls(g, 'cheat:Hull'), [])
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')
        readings(lua, 70, 120)
        self.assertEqual(calls(g, 'cheat:Hull'), [])
        self.assertFalse(lua.eval('X4LAN_MISSION_BOT.BOARD_HULL_CHEAT'))     # off unless the coordinator turns it on

    def test_the_hull_cheat_only_with_its_flag_and_then_marked_assisted(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        quick(lua)
        lua.execute('X4LAN_MISSION_BOT.BOARD_HULL_CHEAT=true')
        rows = readings(lua, 10, 50)                # the guns with the autopilot, then with the close-in
        self.assertFalse(any('assisted' in row for row in rows))
        row = lua.eval('reading(60)')
        self.assertIn('action=board_hull_100_shield=100_goal=50_way=cheat_assisted_percent=50 ', row)
        self.assertEqual(calls(g, 'cheat:Hull'), ['cheat:Hull:777:50'])
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')
        self.assertIn('way=cheat_assisted_wait', lua.eval('reading(70)'))
        self.assertEqual(calls(g, 'cheat:Hull'), ['cheat:Hull:777:50'])     # once
        lua.execute("PROPS['777'].hullpercent=50")
        expected = 'action=board_start_stock_create=true_add=true_start=true_approach=verylow/20_insertion=medium/50_try=1_assisted '
        self.assertIn(expected, lua.eval('reading(80)'))

    def test_the_turrets_stop_once_the_hull_is_down_to_the_goal(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        set_turrets(lua, True, True, True, True)
        lua.eval('reading(10)')
        lua.execute("PROPS['4001'].working=false")
        lua.execute("PROPS['777'].hullpercent=45")              # missed shots took the hull down
        row = lua.eval('reading(20)')
        self.assertIn('action=board_start_stock_create=true_add=true_start=true_approach=high/80_insertion=medium/50', row)
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')


class BoardStartTests(unittest.TestCase):
    """Step 3: the boarding context's calls only when captured; the MD stopgap only when turned on."""

    def ready(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        lua.execute("PROPS['777'].hullpercent=40")
        return lua, g

    def test_uncaptured_it_holds_by_the_ship_guns_off_and_names_the_risks(self):
        lua, g = self.ready()
        lua.execute('X4LAN_MISSION_BOT.BOARD_STOCK_CAPTURED=false')   # a gate without the boarding claims
        set_turrets(lua, True, True, False, False, False)          # the hull is low already: 2 of 5 left working
        row = lua.eval('reading(10)')
        expected = 'action=board_start=uncaptured_approach=medium/50_insertion=medium/50_follow_start objective'
        self.assertIn(expected, row)
        for name in ('create', 'add', 'start', 'cheat:BotBoardStart'):
            self.assertEqual(calls(g, name), [], name)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_with_the_calls_captured_the_operation_starts_as_the_boarding_context_starts_it(self):
        lua, g = self.ready()
        lua.execute('X4LAN_MISSION_BOT.BOARD_STOCK_CAPTURED=true')
        row = lua.eval('reading(10)')
        expected = 'action=board_start_stock_create=true_add=true_start=true_approach=verylow/20_insertion=medium/50_try=1'
        self.assertIn(expected, row)
        self.assertEqual(calls(g, 'create'), ['create:777ULL:player:20:50'])
        self.assertEqual(calls(g, 'add'), ['add:555ULL:player:maintaindistance:30:10:3'])
        self.assertEqual(calls(g, 'start:'), ['start:777ULL:player'])

    def test_a_start_whose_operation_does_not_show_is_made_again_then_it_stands_by(self):
        lua, g = self.ready()
        quick(lua)
        lua.execute('X4LAN_MISSION_BOT.BOARD_STOCK_CAPTURED=true')
        rows = readings(lua, 10, 70)
        self.assertEqual(len(calls(g, 'create')), 2)
        self.assertIn('action=board_start_failed_tries=2', rows[-1])

    def test_the_md_stopgap_raises_its_cue_only_when_turned_on(self):
        lua, g = self.ready()
        lua.execute('X4LAN_MISSION_BOT.BOARD_STOCK_CAPTURED=false')   # a gate without the boarding claims
        self.assertIn('board_start=uncaptured', lua.eval('reading(10)'))
        lua.execute('X4LAN_MISSION_BOT.BOARD_MD_START=true')
        self.assertIn('action=board_start_md_approach=verylow/20_insertion=medium/50_try=1', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'cheat:BotBoardStart'), ['cheat:BotBoardStart:555:777:20:50'])
        self.assertEqual(calls(g, 'create'), [])

    def test_a_ship_x4_does_not_let_board_is_not_started(self):
        lua, g = self.ready()
        lua.execute("PROPS['777'].iscapturable=false")
        lua.execute('X4LAN_MISSION_BOT.BOARD_STOCK_CAPTURED=true')
        self.assertIn('action=board_not_capturable_follow_start', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'create'), [])

    def test_a_ship_x4_does_not_let_board_is_neither_shot_nor_given_marines(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0)        # full hull, working turrets, no marines
        set_turrets(lua, True, True)
        lua.execute("OWN_TURRETS={'5001'}")
        lua.execute("PROPS['777'].iscapturable=false")
        self.assertIn('action=board_not_capturable_follow_start objective', lua.eval('reading(10)'))
        self.assertIn('action=board_not_capturable_follow objective', lua.eval('reading(20)'))
        for name in ('cheat:Marines', 'aim', 'target', 'turrets_armed'):
            self.assertEqual(calls(g, name), [], name)

    def test_turrets_switched_off_come_on_again_when_x4_will_not_let_the_ship_be_boarded(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        lua.execute("OWN_TURRETS={'5001'}")
        self.assertIn('own_turrets_off', lua.eval('reading(10)'))
        lua.execute("PROPS['777'].iscapturable=false")
        row = lua.eval('reading(20)')
        self.assertIn('action=board_not_capturable_follow_own_turrets_on_why=not_capturable', row)
        self.assertEqual(calls(g, 'turrets_armed'), ['turrets_armed:555ULL:false', 'turrets_armed:555ULL:true'])

    def test_the_risk_levels_are_the_lowest_whose_checks_already_pass(self):
        lua, g = bot(BOARD_WORLD)
        def risk(call):
            return lua.eval('X4LAN_MISSION_BOT.%s.name' % call)
        self.assertEqual(risk('board_risk_for_turrets(6,2)'), 'medium')      # floor(6 x 30 / 100) = 1 < 2 <= 3
        self.assertEqual(risk('board_risk_for_turrets(6,1)'), 'verylow')
        self.assertEqual(risk('board_risk_for_turrets(3,1)'), 'medium')      # md.Boarding rounds down: 3 x 30% = 0
        self.assertEqual(risk('board_risk_for_turrets(0,0)'), 'verylow')     # no turrets: the phase passes
        self.assertEqual(risk('board_risk_for_turrets(4,4)'), 'veryhigh')
        self.assertEqual(risk('board_risk_for_turrets(nil,nil)'), 'veryhigh')
        self.assertEqual(risk('board_risk_for_hull(48)'), 'medium')
        self.assertEqual(risk('board_risk_for_hull(20)'), 'verylow')
        self.assertEqual(risk('board_risk_for_hull(81)'), 'veryhigh')
        self.assertEqual(risk('board_risk_for_hull(nil)'), 'veryhigh')


class BoardOperationTests(unittest.TestCase):
    """Step 4: an operation of the player's runs; its phase says what the guns do, whatever mission the bot reads."""

    def running(self, phase, **world):
        world.setdefault('dist', 1000.0)
        lua, g = bot(BOARD_WORLD, subtype='board', marines=30, boarded=True, phase=phase, **world)
        return lua, g

    def test_pre_approach_shoots_the_turrets_down_to_the_operations_threshold(self):
        lua, g = self.running('pre_approach', op_approach=50)
        set_turrets(lua, True, True, True)
        row = lua.eval('reading(10)')
        expected = 'action=board_op_phase=pre_approach_turrets_3/3_turret=4001_way=follow_follow_start_fire_distance=1000'
        self.assertIn(expected, row)
        self.assertEqual(calls(g, 'target'), ['target:4001ULL'])
        lua.execute("PROPS['4001'].working=false")
        lua.execute("PROPS['4002'].working=false")
        self.assertIn('action=board_op_phase=pre_approach_hold_follow', lua.eval('reading(20)'))   # 1 <= 3 x 50%
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')

    def test_on_md_boardings_turret_step_its_own_count_says_when_the_turrets_are_done(self):
        # X4 counts every turret component, the bot the upgrade slots': by the bot's count 1 <= 3 x 50% is done
        lua, g = self.running('pre_approach', op_approach=50, objtype='destroy', cur=0, max=2)
        set_turrets(lua, True, False, False)
        row = lua.eval('reading(10)')
        self.assertIn('action=board_op_phase=pre_approach_turrets_1/3_x4_left=2_turret=4001_way=follow', row)
        self.assertEqual(calls(g, 'target'), ['target:4001ULL'])
        g.W.cur = 2                                              # X4's step: no turret left to go
        self.assertIn('action=board_op_phase=pre_approach_hold_follow', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')

    def test_another_step_or_no_maximum_leaves_the_bots_own_count(self):
        lua, g = self.running('pre_approach', op_approach=50, objtype='protect', cur=0, max=2)
        set_turrets(lua, True, False, False)
        self.assertIn('action=board_op_phase=pre_approach_hold_follow', lua.eval('reading(10)'))
        lua, g = self.running('pre_approach', op_approach=50, objtype='destroy', cur=0, max=0)
        set_turrets(lua, True, False, False)
        self.assertIn('action=board_op_phase=pre_approach_hold_follow', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), [])

    def test_the_distance_in_the_action_is_a_band_so_the_row_is_not_written_at_every_reading(self):
        lua, g = self.running('approach', dist=1234.0)
        self.assertIn('action=board_op_phase=approach_hold_follow_start_distance=1000 ', lua.eval('reading(10)'))
        self.assertIn('action=board_op_phase=approach_hold_follow_distance=1000 ', lua.eval('reading(20)'))
        g.W.dist = 1420.0
        self.assertFalse(lua.eval('reading(30)'))               # the same row: not written again
        g.W.dist = 1510.0
        self.assertIn('distance=1500 ', lua.eval('reading(40)'))
        lua, g = bot(BOARD_WORLD, subtype='board', dist=9321.0, marines=30)
        self.assertIn('action=board_approach_9000_way=follow_follow_start objective', lua.eval('reading(10)'))

    def test_approach_and_infiltration_hold_fire_by_the_ship_even_when_it_is_hostile(self):
        lua, g = self.running('approach', enemy=True)
        self.assertIn('action=board_op_phase=approach_hold_follow_start_distance=1000', lua.eval('reading(10)'))
        g.W.phase = 'infiltration'
        self.assertIn('action=board_op_phase=infiltration_hold_follow_distance=1000', lua.eval('reading(20)'))
        g.W.phase = 'internalfight'
        self.assertIn('action=board_op_phase=internalfight_hold_follow', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'aim'), [])
        self.assertEqual(calls(g, 'target'), [])
        self.assertEqual(calls(g, 'create'), [])

    def test_pre_infiltration_brings_the_hull_to_the_operations_threshold_and_never_below_the_floor(self):
        lua, g = self.running('pre_infiltration', op_insertion=50)
        lua.execute("PROPS['777'].hullpercent=70")
        expected = 'action=board_op_phase=pre_infiltration_hull_70_shield=100_goal=50_way=follow'
        self.assertIn(expected, lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertEqual(calls(g, 'aim'), ['aim:2:1'])
        lua.execute("PROPS['777'].hullpercent=50")
        self.assertIn('action=board_op_phase=pre_infiltration_hold_follow', lua.eval('reading(20)'))
        g.W.op_insertion = 10                                    # a threshold under the floor: no fire at 14%
        lua.execute("PROPS['777'].hullpercent=14")
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'aim'), ['aim:2:1', 'aim:0:0'])

    def test_far_from_the_ship_it_flies_back_without_firing(self):
        lua, g = self.running('pre_approach', dist=5000.0)
        set_turrets(lua, True, True, True)
        expected = 'action=board_op_phase=pre_approach_to_ship_way=follow_follow_start_distance=5000'
        self.assertIn(expected, lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'aim'), [])

    def test_md_boardings_own_mission_is_held_to_the_boarded_ship_pods_and_hull_step_alike(self):
        lua, g = self.running('approach', enemy=True)
        lua.eval('reading(10)')                                  # the board mission: the operation's ship is remembered
        # md.Boarding's own mission comes first in the list: type fight, its "protect the pods" step on a pod (888)
        lua.execute("MISSIONS={{id='901',name='Boarding Operation'},{id='900',name='Test mission'}}")
        lua.execute("PROPS['888']={macro='ship_gen_xs_boardingpod_01_a_macro'}")
        g.W.subtype = 'fight'
        g.W.objtype = 'protect'
        g.W.target = 888
        row = lua.eval('reading(20)')
        self.assertIn('MT_BOT mission=901 ', row)
        self.assertIn('action=board_op_phase=approach_hold_follow', row)
        self.assertEqual(calls(g, 'target'), [])                 # the pod is not shot (the fight rule would)
        self.assertEqual(calls(g, 'aim'), [])
        # its custom hull step has no object (a place): the hunt rule would pick the hostile ship it sees
        lua.execute(HOSTILE_777)
        g.W.target = 0
        g.W.phase = 'infiltration'
        self.assertIn('action=board_op_phase=infiltration_hold_follow', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'target'), [])
        self.assertEqual(calls(g, 'aim'), [])

    def test_an_operation_that_ends_without_the_ship_is_followed_by_another_up_to_the_attempts(self):
        lua, g = self.running('internalfight')
        lua.eval('reading(10)')
        g.W.boarded = False                                      # the marines lost; the mission still wants the ship
        g.W.marines = 12
        row = lua.eval('reading(20)')
        self.assertIn('action=board_op_ended_attempt=1_marines_give=18_try=1_follow', row)
        self.assertEqual(calls(g, 'cheat:Marines'), ['cheat:Marines:555:18'])
        lua.execute('X4LAN_MISSION_BOT.BOARD_ATTEMPTS=2')
        g.W.boarded = True
        lua.eval('reading(30)')
        g.W.boarded = False
        self.assertIn('action=board_op_ended_attempt=2_gave_up_attempts=2_follow', lua.eval('reading(40)'))


class BoardRearmTests(unittest.TestCase):
    """Rule board_rearm: the own turrets the bot switched off come on again once the board plan ends."""

    def disarmed(self, **world):
        world.setdefault('dist', 1000.0)
        lua, g = bot(BOARD_WORLD, subtype='board', marines=30, **world)
        lua.execute("OWN_TURRETS={'5001'}")
        self.assertIn('own_turrets_off', lua.eval('reading(10)'))
        return lua, g

    def test_a_captured_ship_brings_them_on_once(self):
        lua, g = self.disarmed()
        lua.execute("PROPS['777'].isplayerowned=true")
        self.assertIn('action=board_own_turrets_on_why=captured objective', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'turrets_armed'), ['turrets_armed:555ULL:false', 'turrets_armed:555ULL:true'])
        self.assertNotIn('action=board', lua.eval('reading(30)') or '')
        self.assertEqual(len(calls(g, 'turrets_armed')), 2)

    def test_another_mission_brings_them_on_and_the_board_mission_off_again(self):
        lua, g = self.disarmed()
        g.W.subtype = 'transport'
        g.W.objtype = 'flyto'
        self.assertIn('action=board_own_turrets_on_why=plan_ended', lua.eval('reading(20)'))
        self.assertNotIn('action=board', lua.eval('reading(30)') or '')
        g.W.subtype = 'board'
        g.W.objtype = 'board'
        self.assertIn('own_turrets_off', lua.eval('reading(40)'))
        expected = ['turrets_armed:555ULL:false', 'turrets_armed:555ULL:true', 'turrets_armed:555ULL:false']
        self.assertEqual(calls(g, 'turrets_armed'), expected)

    def test_a_running_operation_keeps_them_off_whatever_mission_is_read(self):
        lua, g = self.disarmed(boarded=True, phase='approach')
        lua.execute("MISSIONS={{id='901',name='Boarding Operation'},{id='900',name='Test mission'}}")
        g.W.subtype = 'fight'
        g.W.objtype = 'protect'
        g.W.target = 0                                           # md.Boarding's object-less step
        self.assertIn('action=board_op_phase=approach_hold', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'turrets_armed'), ['turrets_armed:555ULL:false'])

    def test_the_attempts_spent_bring_them_on(self):
        lua, g = self.disarmed(boarded=True, phase='internalfight')
        lua.execute('X4LAN_MISSION_BOT.BOARD_ATTEMPTS=1')
        g.W.boarded = False
        row = lua.eval('reading(20)')
        self.assertIn('action=board_op_ended_attempt=1_gave_up_attempts=1_follow_own_turrets_on_why=gave_up', row)
        self.assertEqual(calls(g, 'turrets_armed'), ['turrets_armed:555ULL:false', 'turrets_armed:555ULL:true'])

    def test_nothing_switched_off_is_nothing_switched_on(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=1000.0, marines=30)
        lua.eval('reading(10)')
        lua.execute("PROPS['777'].isplayerowned=true")
        self.assertNotIn('own_turrets_on', lua.eval('reading(20)') or '')
        self.assertEqual(calls(g, 'turrets_armed'), [])


class BoardNotTakenTests(unittest.TestCase):
    """What the board rules leave to the others."""

    def test_a_destroy_missions_hostile_ship_is_the_fight_rules(self):
        lua, g = bot(BOARD_WORLD, subtype='destroy', objtype='destroy', dist=800.0, enemy=True)
        row = lua.eval('reading(10)')
        self.assertRegex(row, r'action=\S*fire')
        self.assertNotIn('action=board', row)
        self.assertEqual(calls(g, 'cheat:Marines'), [])

    def test_a_ship_whose_crew_left_it_or_that_is_the_players_already_is_not_boarded(self):
        lua, g = bot(BOARD_WORLD, subtype='board', dist=800.0)
        lua.execute("PROPS['777'].canbeclaimed=true")             # the claim rule's (order 95)
        self.assertNotIn('action=board', lua.eval('reading(10)'))
        lua, g = bot(BOARD_WORLD, subtype='board', dist=800.0)
        lua.execute("PROPS['777'].isplayerowned=true")
        self.assertNotIn('action=board', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'cheat:Marines'), [])

    def test_a_board_objective_without_a_ship_is_the_guidance_flights(self):
        lua, g = bot(BOARD_WORLD, subtype='board', target=0)     # GM_BoardShip's "any ship of this kind" variants
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_another_missions_ship_without_an_operation_is_left_alone(self):
        lua, g = bot(BOARD_WORLD, subtype='escort', objtype='escort', dist=300.0)
        self.assertIn('action=follow', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'turrets_armed'), [])

    def test_no_board_word_and_no_board_objective_is_no_boarding(self):
        lua, g = bot(BOARD_WORLD, subtype='transport', objtype='flyto', dist=800.0)
        self.assertNotIn('action=board', lua.eval('reading(10)'))


class BoardStopgapCueTests(unittest.TestCase):
    """native_gate_bot_board.xml: the stopgap's cue listens for the rule's control and ships by itself."""

    def test_the_cue_makes_the_operation_with_xs_md_actions_on_the_rules_control(self):
        root = ElementTree.parse(ROOT / 'tools/dev/native_gate_bot_board.xml').getroot()
        cue = next(c for c in root.iter('cue') if c.get('name') == 'BotBoardStart')
        event = cue.find('conditions/event_ui_triggered')
        lua, g = bot(BOARD_WORLD)
        self.assertEqual(event.get('control'), "'%s'" % lua.eval('X4LAN_MISSION_BOT.BOARD_MD_CONTROL'))
        self.assertEqual(event.get('screen'), "'X4LAN_UiReplay'")
        actions = {element.tag for element in cue.iter()}
        for tag in ('create_boarding_operation', 'add_boarding_attacker', 'start_boarding_operation'):
            self.assertIn(tag, actions)
        self.assertFalse(lua.eval('X4LAN_MISSION_BOT.BOARD_MD_START'))     # off until the coordinator says so

    def test_the_md_file_reaches_the_overlay_by_itself(self):
        path = ROOT / 'tools/dev/native_gate_defaults.py'
        spec = importlib.util.spec_from_file_location('native_gate_defaults_board_t', path)
        defaults = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(defaults)
        self.assertIn('md/native_gate_bot_board.xml', defaults.MD_FILES)
        self.assertIn('ui/native_gate_bot_board.lua', defaults.UI_FILES)


if __name__ == '__main__':
    unittest.main()
