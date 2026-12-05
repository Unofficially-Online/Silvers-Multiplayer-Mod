"""Rule and reader suit (tools/dev/native_gate_bot_suit.lua, with native_gate_bot_suit_flight.lua and
native_gate_bot_suit_tools.lua). Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the
game)."""
import unittest

from mission_bot_harness import bot, calls


# The suit world on top of the harness's: the objective's type (W.objtype), the player's ship 555, its spacesuit 556
# (W.occupied: what X4 says the player is in; 0 on foot), on foot or not (W.walking), the target 777 (W.class), the
# suit's weapons (W.weapons: id, macro, primary groups, launcher), positions in the sector (W.poses: x, y, z, yaw), the
# target's hull, the launcher's ammunition. Every key and call is noted with its kind.
SUIT_WORLD = r'''
      W.class='satellite'
      W.subtype='repair'
      W.objtype='repair'
      W.text='Repair the satellite'
      W.occupied=555
      W.walking=false
      W.hull=50
      W.size=0
      W.ammo=''
      W.active=1
      W.home=555
      W.weapons={{id=601,macro='spacesuit_gen_repairweapon_01_macro',groups={1}}}
      W.poses={[555]={x=0,y=0,z=-300,yaw=0},[556]={x=0,y=0,z=0,yaw=0},[777]={x=0,y=0,z=20,yaw=0}}
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetPlayerOccupiedShipID=function() return W.occupied+0ULL end
      C.GetPlayerContainerID=function() return 555ULL end
      local world_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==556 then
          return c=='spacesuit'
        end
        for _,weapon in ipairs(W.weapons) do
          if weapon.id==n then
            return c=='bomblauncher' and weapon.launcher==true
          end
        end
        return world_class(id,c)
      end
      C.GetContextByClass=function(id,c,self)
        if c=='sector' then
          return 1ULL
        end
        if c=='station' then
          return 888ULL
        end
        return 0ULL
      end
      C.GetObjectPositionInSector=function(id) return W.poses[tonumber(id)] end
      C.TransportPlayerToTarget=function(target) note('transport:'..tostring(target)) end
      C.StopPlayerActivity=function(a) note('activity_stop:'..a) end
      C.GetNumUpgradeSlots=function(id,macro,kind) return #W.weapons end
      C.GetUpgradeSlotCurrentComponent=function(id,kind,slot) return W.weapons[slot].id+0ULL end
      local function weapon_of(id)
        for _,weapon in ipairs(W.weapons) do
          if weapon.id==tonumber(id) then
            return weapon
          end
        end
      end
      C.GetNumWeaponGroupsByWeapon=function(suit,weapon) return #weapon_of(weapon).groups end
      C.GetWeaponGroupsByWeapon=function(buffer,n,suit,weapon)
        for i,group in ipairs(weapon_of(weapon).groups) do
          buffer[i-1].primary=true
          buffer[i-1].idx=group
        end
        return #weapon_of(weapon).groups
      end
      C.GetDefensibleActiveWeaponGroup=function(suit,primary) return W.active end
      C.SetDefensibleActiveWeaponGroup=function(suit,primary,group) note('wgroup:'..tostring(primary)..':'..group) end
      C.SetWeaponGroup=function(suit,weapon,primary,group,on)
        note('wset:'..tonumber(weapon)..':'..group..':'..tostring(on))
      end
      C.GetCurrentAmmoOfWeapon=function(weapon) return W.ammo end
      C.SetAmmoOfWeapon=function(weapon,ammo) note('ammo:'..ammo);return true end
      local world_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local digits=ids[id]
        if a=='macro' then
          local weapon=weapon_of(digits)
          return weapon and weapon.macro or nil
        end
        if a=='hullpercent' then
          return digits=='777' and W.hull or nil
        end
        if a=='size' then
          return digits=='777' and W.size or nil
        end
        return world_data(id,a,b)
      end
      env.ReadText=function(page,id)
        if page==30220 and id==3007 then
          return 'Launch EMP'
        end
        return 'Deliver...'
      end
      gate.pilot_foot_walking=function(slot) return W.walking and 1 or 0 end
      gate.pilot_stock_inject=function(kind,id,value) note(kind..':'..id..':'..value);return 1 end
      gate.ui_replay_missile_hold=function(value) note('secondary:'..value);return 1 end
      tools.own_slot=1
      tools.suit_target=function() return 'zone-target',55 end
      tools.home_id=function()
        if W.home then
          return W.home+0ULL
        end
        error('no ship was left for a suit')
      end
'''

GET_UP = 'action:277:0'      # INPUT_ACTION_GET_UP 0x115
STOP = 'action:123:0'        # the stop key 0x7b


def run(lua, first, last):
    """The bot's rows from tick `first` to tick `last` (one reading every 10 ticks, the flights every tick)."""
    rows = []
    for tick in range(first, last + 1):
        row = lua.eval('reading(%d)' % tick)
        if row:
            rows.append(row)
    return rows


def in_suit(lua):
    lua.execute('W.occupied=556')
    lua.execute('W.walking=false')


def satellite(lua, target):
    """Another satellite of the mission's group as the objective's target."""
    lua.execute('W.target=%d' % target)
    lua.execute('''
      local base=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==%d then
          return c=='satellite'
        end
        return base(id,c)
      end''' % target)


def flown_to(lua, x, y, z):
    """The suit is now at that place (the flight sees it at its next tick)."""
    lua.execute('W.poses[556]={x=%s,y=%s,z=%s,yaw=0}' % (x, y, z))


class SuitOutTests(unittest.TestCase):
    """A repair objective on a satellite: the ship parks, the player stands up and leaves in the suit."""

    def test_far_from_the_satellite_the_approach_flies_and_the_suit_rule_stays_out(self):
        lua, g = bot(SUIT_WORLD, dist=9000.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot', row)
        self.assertIn('suit=-:repair', row)
        self.assertEqual(calls(g, 'action:'), [])

    def test_near_the_satellite_the_ship_closes_in_by_the_throttle_taps(self):
        lua, g = bot(SUIT_WORLD, dist=1200.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_park_close_in_taps=1', row)
        self.assertEqual(calls(g, 'key'), [])
        self.assertEqual(calls(g, 'state:13'), ['state:13:1'])

    def test_parked_it_stops_stands_up_with_the_repair_laser_given_and_leaves_in_the_suit(self):
        lua, g = bot(SUIT_WORLD, dist=300.0)
        self.assertIn('action=suit_park_stop_distance=300', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'action:'), [STOP])
        self.assertIn('action=suit_settle', lua.eval('reading(20)'))
        row = lua.eval('reading(30)')
        self.assertIn('action=suit_getup_try=1_give_weapon_gen_spacesuit_repairlaser_01_mk1=1', row)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:weapon_gen_spacesuit_repairlaser_01_mk1=1:item'])
        self.assertEqual(calls(g, 'action:'), [STOP, GET_UP])
        lua.execute('W.occupied=0')               # on foot in the ship
        lua.execute('W.walking=true')
        row = lua.eval('reading(40)')
        self.assertIn('action=suit_out_zone=55_try=1', row)
        self.assertIn('suit=getup:repair:walk', row)
        self.assertEqual(calls(g, 'transport'), ['transport:zone-target'])
        in_suit(lua)
        row = lua.eval('reading(50)')
        self.assertIn('action=suit_equip_repair_target=777_group=1_own_active_fly_standoff=20', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertEqual(calls(g, 'wgroup'), [])                 # the repair laser's group is the active one

    def test_a_get_up_x4_does_not_take_is_tried_again_and_then_given_up(self):
        lua, g = bot(SUIT_WORLD, dist=300.0)
        rows = run(lua, 1, 200)
        self.assertEqual(calls(g, 'action:'), [STOP, GET_UP, GET_UP, GET_UP])   # five readings apart
        self.assertTrue(any('action=suit_failed_getup_tries=3' in row for row in rows), rows)
        rows = run(lua, 201, 400)
        self.assertTrue(rows)
        self.assertFalse(any('action=suit' in row for row in rows), rows)   # this satellite is left to the others now
        self.assertEqual(calls(g, 'action:'), [STOP, GET_UP, GET_UP, GET_UP])

    def test_use_spacesuit_has_no_target_object_and_still_goes_before_the_guidance_flight(self):
        lua, g = bot(SUIT_WORLD, target=0, objtype='usespacesuit')
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_park_stop', row)
        self.assertEqual(calls(g, 'toggle'), [])
        rows = run(lua, 11, 30)
        self.assertEqual(calls(g, 'ui:BotGive'), [])               # nothing to give for a step that only gets out
        self.assertEqual(calls(g, 'action:'), [STOP, GET_UP])


class SuitFlightTests(unittest.TestCase):
    """The suit's flight keys: strafe to the target's axis, the throttle along it, wound back at the end."""

    def flying(self, **world):
        lua, g = bot(SUIT_WORLD, dist=150.0, **world)
        in_suit(lua)
        lua.execute('W.poses[777]={x=30,y=0,z=150,yaw=0}')        # 30 m right of the suit, 150 m ahead
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_equip_repair', row)
        self.assertIn('fly_standoff=20', row)
        return lua, g

    def test_the_suit_strafes_to_the_axis_and_throttles_along_it(self):
        lua, g = self.flying()
        run(lua, 11, 20)
        self.assertIn('state:7:1', calls(g, 'state:7'))            # right
        self.assertEqual(calls(g, 'state:13'), ['state:13:1'])      # faster, held
        self.assertEqual(calls(g, 'state:6'), [])

    def test_there_it_winds_the_throttle_back_lets_go_and_the_rule_works(self):
        lua, g = self.flying()
        run(lua, 11, 40)                                          # 30 ticks of throttle set point
        flown_to(lua, 30, 0, 130)                                 # on the axis, the standoff ahead
        rows = run(lua, 41, 120)
        arrived = [row for row in rows if 'suit_fly_arrived' in row or 'suit_fly arrived' in row]
        self.assertEqual(len(arrived), 1, rows)
        self.assertEqual(calls(g, 'state:13')[-1], 'state:13:0')
        self.assertEqual(calls(g, 'state:14')[-1], 'state:14:0')
        self.assertEqual(calls(g, 'state:7')[-1], 'state:7:0')
        self.assertTrue(any('action=suit_repair_fire_hull=50_way=1' in row for row in rows), rows)
        self.assertIn('aim:2:1', calls(g, 'aim'))

    def test_a_target_behind_the_suit_is_passed_with_the_clearance_kept(self):
        lua, g = bot(SUIT_WORLD, dist=150.0)
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=-40,yaw=0}')         # behind, on the line
        lua.eval('reading(10)')
        run(lua, 11, 15)
        self.assertEqual(calls(g, 'state:9'), ['state:9:1'])       # down, off the line, while it backs past
        self.assertEqual(calls(g, 'state:14'), ['state:14:1'])     # backwards
        self.assertEqual(calls(g, 'state:7'), [])

    def test_out_of_the_suit_during_a_flight_it_ends_and_lets_every_key_go(self):
        lua, g = self.flying()
        run(lua, 11, 20)
        lua.execute('W.occupied=555')
        rows = run(lua, 21, 22)
        self.assertTrue(any('suit_fly no_suit' in row for row in rows), rows)
        self.assertEqual(calls(g, 'state:13')[-1], 'state:13:0')
        self.assertEqual(calls(g, 'state:7')[-1], 'state:7:0')

    def test_a_flight_that_never_gets_there_ends_at_its_limit_with_the_throttle_wound_back(self):
        lua, g = self.flying()
        rows = run(lua, 11, 1900)                                 # the suit never moves in this world
        self.assertTrue(any('suit_fly limit after=' in row for row in rows), rows)
        faster = calls(g, 'state:13')
        slower = calls(g, 'state:14')
        self.assertEqual(faster[-1], 'state:13:0')
        self.assertEqual(slower[-1], 'state:14:0')
        self.assertTrue(any('action=suit_work_back_fly' in row for row in rows), rows)   # and it flies back once more


class SuitWorkTests(unittest.TestCase):
    """In the suit at the target: the tool, the trigger, the feedback, the next target, home."""

    def at_target(self, **world):
        """In the suit at the satellite's standoff: the equip, a flight that arrives at once, the first work reading."""
        lua, g = bot(SUIT_WORLD, dist=20.0, **world)
        in_suit(lua)
        rows = [lua.eval('reading(10)')] + run(lua, 11, 20)
        self.assertTrue(any('action=suit_equip_repair' in row for row in rows), rows)
        self.assertTrue(any('suit_fly arrived after=1' in row for row in rows), rows)
        self.assertIn('action=suit_repair_fire_hull=50_way=1', rows[-1])
        return lua, g

    def test_the_hull_rising_keeps_the_trigger_held(self):
        lua, g = self.at_target()
        lua.execute('W.hull=70')
        self.assertIn('action=suit_repair_fire_hull=70_way=1', lua.eval('reading(30)'))
        lua.execute('W.hull=90')
        self.assertIn('action=suit_repair_fire_hull=90_way=1', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'aim'), ['aim:2:1'])            # held from the first reading on

    def test_a_hull_that_does_not_rise_brings_the_next_way_the_group_key(self):
        lua, g = self.at_target()
        lua.execute('W.active=2')                                 # the menu's group did not take
        rows = run(lua, 21, 70)
        self.assertTrue(any('repair_hull=50_next_way=2' in row for row in rows), rows)
        self.assertIn('aim:0:0', calls(g, 'aim'))                 # the trigger let go for the new way
        self.assertTrue(any('group=1_own_key' in row for row in rows), rows)
        self.assertEqual(calls(g, 'action:139'), ['action:139:0'])  # SELECT_PRIMARY_WEAPONGROUP_1
        self.assertIn('action=suit_repair_fire_hull=50_way=2', rows[-1])

    def test_the_third_way_comes_closer(self):
        lua, g = self.at_target()
        rows = run(lua, 21, 110)
        self.assertTrue(any('next_way=3' in row for row in rows), rows)
        self.assertIn('fly_standoff=10', rows[-1])                # half the repair laser's standoff

    def test_a_repair_laser_sharing_its_group_with_a_hand_laser_gets_a_group_of_its_own(self):
        lua, g = bot(SUIT_WORLD, dist=20.0)
        lua.execute("W.weapons={{id=602,macro='spacesuit_gen_laser_01_macro',groups={1}},"
                    "{id=601,macro='spacesuit_gen_repairweapon_01_macro',groups={1}}}")
        in_suit(lua)
        row = lua.eval('reading(10)')
        self.assertIn('group=2_grouped_menu', row)
        self.assertEqual(calls(g, 'wset'), ['wset:601:2:true'])
        self.assertEqual(calls(g, 'wgroup'), ['wgroup:true:2'])

    def test_the_next_satellite_near_the_suit_is_flown_to_and_a_far_one_sends_the_suit_home(self):
        lua, g = self.at_target()
        lua.eval('reading(30)')
        satellite(lua, 778)                                       # the first one is repaired: the next of the group
        lua.execute('W.poses[778]={x=0,y=0,z=500,yaw=0}')
        lua.execute('W.dist=500.0')
        row = lua.eval('reading(40)')
        self.assertIn('action=suit_work_next_equip_repair_target=778', row)
        run(lua, 41, 100)
        satellite(lua, 779)                                       # one far off: the ship is the way there
        lua.execute('W.dist=6000.0')
        rows = run(lua, 101, 1990)                                # (the flight to 778 runs to its limit first)
        self.assertTrue(any('suit_work_far_distance=6000' in row for row in rows), rows)
        self.assertIn('dock:555ULL', calls(g, 'dock'))

    def test_after_the_last_repair_the_suit_docks_at_its_ship_at_once_and_sits_down(self):
        lua, g = self.at_target()
        lua.execute('tools.own_slot=2')                           # a slot 2..N sits down as slot 1: the seat's look
        lua.execute('W.objtype=nil')                              # the group is empty: the mission ends in 10 s
        lua.execute('W.target=0')
        self.assertIn('action=suit_linger_over', lua.eval('reading(30)'))
        self.assertIn('aim:0:0', calls(g, 'aim'))
        self.assertIn('action=suit_home_dock_555=true_try=1', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'dock'), ['dock:555ULL'])
        lua.execute('W.occupied=555')                             # X4 took the suit in
        lua.execute('W.walking=true')
        rows = run(lua, 41, 70)
        self.assertTrue(any('suit_fly home' in row for row in rows), rows)
        self.assertTrue(any('suit_home_aboard_flown=home' in row for row in rows), rows)
        self.assertTrue(any('suit_seat_look_ship=555_try=1' in row for row in rows), rows)
        self.assertEqual(calls(g, 'action:277'), [])               # no get-up key on foot: it does nothing there
        lua.execute('W.walking=false')                            # seated (no seat in this world's view: the look
        rows = run(lua, 71, 1500)                                 # turns to its end first)
        self.assertTrue(any('action=suit_seated' in row for row in rows), rows)
        rows = run(lua, 1501, 1600)
        self.assertFalse(any('action=suit' in row for row in rows), rows)   # the trip is over

    def test_with_nothing_to_do_after_a_plot_step_the_suit_waits_for_the_next(self):
        lua, g = bot(SUIT_WORLD, dist=40.0, objtype='launch', subtype='plot')
        lua.execute("W.class='station'")
        lua.execute("W.weapons={{id=603,macro='spacesuit_gen_bomblauncher_01_macro',groups={1},launcher=true}}")
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=40,yaw=0}')
        run(lua, 10, 20)
        lua.execute('W.objtype=nil')                              # the plot's lines before its next step
        lua.execute('W.target=0')
        rows = run(lua, 21, 90)
        self.assertTrue(any('suit_linger_idle=7' in row for row in rows), rows)
        self.assertEqual(calls(g, 'dock'), [])
        self.assertIn('action=suit_linger_over', lua.eval('reading(100)'))

    def test_a_suit_kept_off_its_place_works_from_there_after_two_flights_back(self):
        lua, g = bot(SUIT_WORLD, dist=60.0)
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=60,yaw=0}')          # 60 m ahead: the flights never get it nearer
        rows = run(lua, 10, 6000)
        fire = next(i for i, row in enumerate(rows) if 'action=suit_repair_fire_hull=50' in row)
        flights = [row for row in rows[:fire] if 'suit_fly limit' in row]
        self.assertEqual(len(flights), 3, rows[:fire])            # the first flight and two flights back
        self.assertTrue(any('action=suit_work_back_fly' in row for row in rows[:fire]), rows)

    def test_a_use_spacesuit_step_that_stays_is_given_up_after_a_while_in_the_suit(self):
        lua, g = bot(SUIT_WORLD, target=0, objtype='usespacesuit')
        in_suit(lua)
        rows = run(lua, 10, 110)
        over = next(i for i, row in enumerate(rows) if 'suit_linger_over' in row)
        self.assertTrue(any('suit_home_dock_555' in row for row in rows[over:]), rows)
        lua.execute('W.occupied=555')                             # back aboard, seated
        rows = run(lua, 111, 2900)
        self.assertTrue(any('action=suit_seated' in row for row in rows), rows)
        self.assertFalse(any('action=suit_park' in row for row in rows), rows)   # not out again for that step

    def test_a_suit_left_out_with_a_known_way_home_goes_home(self):
        lua, g = bot(SUIT_WORLD, target=0, objtype=None)
        in_suit(lua)
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_home_dock_555=true_try=1', row)
        self.assertEqual(calls(g, 'toggle'), [])                   # not the guidance flight of a suit


class SuitLeakTests(unittest.TestCase):
    """A data leak on a station's hull: never scanned, approached by the autopilot when far."""

    def leak(self, **world):
        lua, g = bot(SUIT_WORLD, **world)
        lua.execute("W.class='signalleak'")
        return lua, g

    def test_a_far_leak_is_flown_to_by_the_autopilot_and_then_by_its_station(self):
        lua, g = self.leak(dist=5000.0)
        self.assertIn('action=suit_park_autopilot_leak=777_distance=5000', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        lua.execute('AP=false')
        rows = run(lua, 11, 120)
        self.assertTrue(any('autopilot_station=888' in row for row in rows), rows)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:888')

    def test_near_a_leak_the_ship_stops_where_it_is(self):
        lua, g = self.leak(dist=900.0)
        self.assertIn('action=suit_park_stop_distance=900', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'state:13'), [])                 # no taps towards a station's hull

    def test_the_repair_of_a_leak_turns_the_scan_mode_off(self):
        lua, g = self.leak(dist=30.0, objtype='scan', subtype='plot')
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=30,yaw=0}')          # at the scan's standoff
        rows = [lua.eval('reading(10)')] + run(lua, 11, 20)         # a leak scan: the mode on
        self.assertEqual(calls(g, 'activity'), ['activity:scan'])
        lua.execute("W.objtype='repair'")                         # the next step repairs a leak
        lua.execute("W.subtype='repair'")
        row = lua.eval('reading(30)')
        self.assertIn('action=suit_work_next_equip_repair_scan_off', row)
        self.assertIn('fly_standoff=15', row)
        self.assertEqual(calls(g, 'activity_stop'), ['activity_stop:scan'])

    def test_a_scan_of_a_leak_in_the_suit_holds_the_scan_mode_next_to_it(self):
        lua, g = self.leak(dist=30.0, objtype='scan', subtype='plot')
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=30,yaw=0}')
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_equip_scan_target=777_scan_on_fly_standoff=30', row)
        self.assertEqual(calls(g, 'activity'), ['activity:scan'])
        rows = run(lua, 11, 20)
        self.assertIn('action=suit_scan_hold_progress=0_way=1', rows[-1])
        rows = run(lua, 21, 110)
        self.assertFalse(any('next_way' in row for row in rows), rows)  # only the objective tells: more patience
        rows = run(lua, 111, 150)                                 # no progress: the second way starts the scan
        self.assertTrue(any('next_way=2' in row for row in rows), rows)
        self.assertTrue(any('scan_start=1' in row for row in rows), rows)
        self.assertEqual(calls(g, 'scan_start'), ['scan_start'])


class SuitBombTests(unittest.TestCase):
    """The plots' bombs: the launcher, its bombs, one press per reading, the secondary trigger."""

    def bombing(self, text='Launch EMP', **world):
        lua, g = bot(SUIT_WORLD, dist=40.0, objtype='launch', subtype='plot', **world)
        lua.execute("W.class='station'")
        lua.execute("W.text='%s'" % text)
        lua.execute("W.weapons={{id=601,macro='spacesuit_gen_repairweapon_01_macro',groups={1}},"
                    "{id=603,macro='spacesuit_gen_bomblauncher_01_macro',groups={2},launcher=true}}")
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=40,yaw=0}')
        return lua, g

    def test_the_emp_launch_selects_the_launcher_and_the_emp_bombs_and_presses_the_trigger(self):
        lua, g = self.bombing()
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_equip_emp_target=777_group=2_own_menu_ammo_set_'
                      'bomb_player_limpet_emp_01_mk1_macro', row)
        self.assertEqual(calls(g, 'wgroup'), ['wgroup:true:2'])
        self.assertEqual(calls(g, 'ammo'), ['ammo:bomb_player_limpet_emp_01_mk1_macro'])
        rows = run(lua, 11, 20)
        self.assertIn('action=suit_emp_launch_progress=0_way=1', rows[-1])
        self.assertIn('action=suit_emp_release', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'aim'), ['aim:2:1', 'aim:0:0'])   # one press

    def test_another_launch_is_a_limpet_mine(self):
        lua, g = self.bombing(text='Attach 3 bombs to the asteroid')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'ammo'), ['ammo:bomb_player_limpet_mine_01_mk1_macro'])

    def test_bombs_that_do_not_count_bring_the_other_bomb_type_at_the_fourth_way(self):
        lua, g = self.bombing()
        rows = run(lua, 10, 300)
        self.assertTrue(any('next_way=2' in row for row in rows), rows)
        self.assertTrue(any('ammo_key' in row for row in rows), rows)         # the second way: the ammunition key
        self.assertEqual(calls(g, 'action:321'), ['action:321:0'])            # CYCLE_NEXT_ACTIVE_WEAPON_AMMO
        self.assertTrue(any('next_way=3' in row for row in rows), rows)
        flown_to(lua, 0, 0, 20)                                               # the third way's half standoff
        rows = run(lua, 301, 2400)
        fourth = [i for i, row in enumerate(rows) if 'next_way=4' in row]
        self.assertTrue(fourth, rows)
        self.assertIn('ammo_set_bomb_player_limpet_mine_01_mk1_macro', rows[fourth[0] + 1])
        self.assertIn('ammo:bomb_player_limpet_mine_01_mk1_macro', calls(g, 'ammo'))

    def test_a_suit_without_a_launcher_gets_the_items_goes_home_and_out_again_then_gives_up(self):
        lua, g = self.bombing()
        lua.execute("W.weapons={{id=601,macro='spacesuit_gen_repairweapon_01_macro',groups={1}}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_regear_no_weapon_weapons=1_give_weapon_gen_spacesuit_demolition_01_mk1=1_'
                      'give_bomb_player_limpet_emp_01_mk1=6_home_and_out_again', row)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:weapon_gen_spacesuit_demolition_01_mk1=1:item',
                                                  'ui:BotGive:bomb_player_limpet_emp_01_mk1=6:item'])
        rows = run(lua, 11, 20)
        self.assertTrue(any('suit_home_dock_555' in row for row in rows), rows)
        lua.execute('W.occupied=555')                             # X4 took the suit in: on foot aboard
        lua.execute('W.walking=true')
        rows = run(lua, 21, 40)
        self.assertTrue(any('suit_home_aboard_out_again' in row for row in rows), rows)
        self.assertTrue(any('suit_out_zone=55_try=1' in row for row in rows), rows)
        self.assertEqual(calls(g, 'transport'), ['transport:zone-target'])
        self.assertEqual(calls(g, 'action:277'), [])               # not sat down in between
        in_suit(lua)                                              # a suit still without a launcher
        row = lua.eval('reading(50)')
        self.assertIn('action=suit_failed_emp_no_weapon_weapons=1', row)
        rows = run(lua, 51, 60)
        self.assertTrue(any('suit_home_dock_555' in row for row in rows), rows)
        self.assertEqual(len(calls(g, 'ui:BotGive')), 2)           # given once

    def test_on_the_ship_a_bomb_job_gives_the_launcher_and_the_bombs_before_the_exit(self):
        lua, g = bot(SUIT_WORLD, dist=2500.0, objtype='launch', subtype='plot')
        lua.execute("W.class='station'")
        lua.execute("W.text='Launch EMP'")
        run(lua, 1, 30)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:weapon_gen_spacesuit_demolition_01_mk1=1:item',
                                                  'ui:BotGive:bomb_player_limpet_emp_01_mk1=6:item'])
        self.assertEqual(calls(g, 'state:13'), [])                 # a station is not flown into

    def test_a_big_target_is_not_backed_away_from(self):
        lua, g = self.bombing(size=3000.0)
        row = lua.eval('reading(10)')
        self.assertIn('fly_standoff=40', row)                     # nearer than half its size already

    def test_the_trigger_objective_presses_the_secondary_trigger_once_per_reading(self):
        lua, g = bot(SUIT_WORLD, dist=40.0, objtype='trigger', subtype='plot')
        lua.execute("W.class='object'")
        in_suit(lua)
        self.assertIn('action=suit_equip_trigger_target=777', lua.eval('reading(10)'))
        self.assertIn('action=suit_trigger_press', lua.eval('reading(20)'))
        self.assertIn('action=suit_trigger_release', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'secondary'), ['secondary:1', 'secondary:0'])


class SuitLookTests(unittest.TestCase):
    def test_a_hardened_module_of_a_scan_mission_is_looked_at_from_the_suit(self):
        lua, g = bot(SUIT_WORLD, dist=1000.0, objtype='find', subtype='scan')
        lua.execute("W.class='module'")
        self.assertIn('action=suit_park_stop_distance=1000', lua.eval('reading(10)'))
        run(lua, 11, 30)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:software_scannerobjectmk3=1:item'])


class SuitLeakApproachTests(unittest.TestCase):
    """A data leak far off: the ways of its approach, each bounded, and the leak given up after the last."""

    def leak(self, distance):
        lua, g = bot(SUIT_WORLD, dist=distance)
        lua.execute("W.class='signalleak'")
        self.assertIn('action=suit_park_autopilot_leak=777', lua.eval('reading(10)'))
        return lua, g

    def test_an_autopilot_that_stops_short_brings_the_next_ways_and_the_taps_reach_the_stop(self):
        lua, g = self.leak(3000.0)
        lua.execute('AP=false')                                   # X4 refused the leak, or it stopped short
        row = lua.eval('reading(20)')
        self.assertIn('action=suit_park_autopilot_station=888_distance=3000_after=autopilot_off', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot:888'])
        lua.eval('reading(30)')                                   # the station's autopilot on
        lua.execute('AP=false')                                  # at the station's safe distance, 3000 m short
        row = lua.eval('reading(40)')
        self.assertIn('action=suit_park_leak_taps_close_in_taps=1_distance=3000_after=autopilot_off', row)
        self.assertEqual(calls(g, 'state:13'), ['state:13:1'])
        self.assertNotIn('aim:2:1', calls(g, 'aim'))              # guns off towards a station's hull
        lua.execute('W.dist=1400.0')                              # the taps brought it within the take range
        rows = run(lua, 41, 200)
        self.assertTrue(any('suit_park_brake_taps=0' in row for row in rows), rows)
        self.assertTrue(any('suit_park_stop_distance=1400' in row for row in rows), rows)
        self.assertTrue(any('suit_getup_try=1' in row for row in rows), rows)
        self.assertEqual(calls(g, 'action:')[:2], [STOP, GET_UP])
        self.assertEqual(len(calls(g, 'autopilot:')), 2)          # never restarted every reading

    def test_a_way_that_ends_with_the_leak_in_the_suits_reach_stops_there(self):
        lua, g = self.leak(1800.0)
        lua.execute('AP=false')
        self.assertIn('action=suit_park_stop_distance=1800', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'action:'), [STOP])

    def test_a_leak_that_never_comes_near_is_given_up(self):
        lua, g = self.leak(5000.0)
        lua.execute('AP=false')
        lua.eval('reading(20)')
        lua.execute('AP=false')
        rows = run(lua, 21, 600)
        failed = [row for row in rows if 'action=suit_failed_leak_far_taps=no_closer_distance=5000' in row]
        self.assertEqual(len(failed), 1, rows)
        self.assertIn(STOP, calls(g, 'action:'))                  # the engines to rest, no taps left on
        after = rows[rows.index(failed[0]) + 1:]
        self.assertTrue(after)
        self.assertFalse(any('action=suit' in row for row in after), after)


class SuitBigTargetTests(unittest.TestCase):
    """A station in the bot's near range (3000..6000 m): never flown at, the suit flies."""

    def test_a_station_at_4500_m_is_not_closed_in_on_and_the_suit_flies_to_it(self):
        lua, g = bot(SUIT_WORLD, dist=4500.0, objtype='launch', subtype='plot')
        lua.execute("W.class='station'")
        lua.execute("W.text='Launch EMP'")
        lua.execute("W.weapons={{id=603,macro='spacesuit_gen_bomblauncher_01_macro',groups={1},launcher=true}}")
        self.assertIn('action=suit_park_stop_distance=4500', lua.eval('reading(10)'))
        rows = run(lua, 11, 30)
        self.assertTrue(any('suit_getup_try=1' in row for row in rows), rows)
        self.assertEqual(calls(g, 'state:13'), [])
        lua.execute('W.occupied=0')
        lua.execute('W.walking=true')
        lua.eval('reading(40)')
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=4500,yaw=0}')
        row = lua.eval('reading(50)')
        self.assertIn('action=suit_equip_emp_target=777', row)    # the trip's own target: in reach from the suit
        self.assertIn('fly_standoff=50', row)
        self.assertNotIn('dock:', ' '.join(calls(g, 'dock')))


class SuitHomeTests(unittest.TestCase):
    """The way home: bounded, and the trip ends when there is none."""

    def test_without_a_ship_to_go_home_to_the_trip_ends_and_the_others_get_the_readings(self):
        lua, g = bot(SUIT_WORLD, dist=20.0, home=None)
        in_suit(lua)
        rows = [lua.eval('reading(10)')] + run(lua, 11, 20)
        self.assertTrue(any('action=suit_repair_fire' in row for row in rows), rows)
        lua.execute('W.objtype=nil')
        lua.execute('W.target=0')
        lua.eval('reading(30)')                                   # the linger
        self.assertIn('action=suit_home_given_up_no_ship', lua.eval('reading(40)'))
        rows = run(lua, 41, 200)
        self.assertTrue(rows)
        self.assertFalse(any('action=suit' in row for row in rows), rows)

    def test_flights_home_that_never_take_the_player_in_are_capped(self):
        lua, g = bot(SUIT_WORLD, target=0, objtype=None)
        in_suit(lua)
        self.assertIn('action=suit_home_dock_555=true_try=1', lua.eval('reading(10)'))
        rows = run(lua, 11, 9000)                                 # the suit never moves in this world
        self.assertEqual(len(calls(g, 'dock')), 3, rows)
        given_up = [row for row in rows if 'action=suit_home_given_up_tries=3' in row]
        self.assertEqual(len(given_up), 1, rows)
        after = rows[rows.index(given_up[0]) + 1:]
        self.assertFalse(any('action=suit' in row for row in after), after)   # not taken again as one left out

    def test_the_throttle_held_by_a_flight_is_let_go_by_the_bots_stop(self):
        lua, g = bot(SUIT_WORLD, dist=150.0)
        in_suit(lua)
        lua.execute('W.poses[777]={x=0,y=0,z=150,yaw=0}')
        lua.eval('reading(10)')
        run(lua, 11, 20)
        self.assertEqual(calls(g, 'state:13'), ['state:13:1'])
        lua.execute('B.stop()')                                   # the drive window ends during the flight
        self.assertEqual(calls(g, 'state:13'), ['state:13:1', 'state:13:0'])


# Slot 1 aboard and on foot: X4's crosshair (W.cross: the message id, 0 for none; W.cross_conn: its connection on the
# ship 555), the control positions by connection (W.seats), the click as this client's own input.
SEAT_WORLD = r'''
      W.cross=0
      W.cross_conn='con_pilot'
      W.seats={con_pilot='pilot'}
      C.GetCurrentCrosshairMessage=function() return {messageID=W.cross} end
      C.GetMessageDetails3=function(id) return {componentID=555ULL,connectionName=W.cross_conn} end
      C.GetCompSlotControlPosition=function(component,connection) return W.seats[connection] or '' end
      env.GetActionInfo=function(id) return 'Sit down',true end
      gate.pilot_stock_local=function(kind,id,value) note('local:'..kind..':'..id..':'..value);return 1 end
      local world_context=C.GetContextByClass
      C.GetContextByClass=function(id,c,self)
        if c=='ship' and tonumber(id)==555 then
          return 555ULL
        end
        -- the suit flew home to its ship in space: no station around the player or the ship (rule foot's way home
        -- is for a player on foot on a station)
        if c=='station' and (tonumber(id)==1 or tonumber(id)==555) then
          return 0ULL
        end
        return world_context(id,c,self)
      end
'''

CLICK = 'local:state:130:1'

# The interact menu's seat (M.ship_seat, native_gate_bot_ship_find.lua) and its action: W.menu_seat nil, no seat found.
MENU_WORLD = r'''
      W.menu_seat={slot=9,id=7,type='use',connection='con_pilot',position='pilot',possible=false}
      X4LAN_MISSION_BOT.ship_seat=function(ctx,ship) note('seat_ask:'..tostring(ship));return W.menu_seat end
      C.PerformCompSlotPlayerAction=function(slot,id) note('perform:'..tostring(slot)..':'..tostring(id));return true end
'''


class SuitSeatTests(unittest.TestCase):
    """A player back aboard: the look for the seat, its click, and the trip seated."""

    def aboard(self, slot=1):
        """After the last repair, docked in again and on foot: the first look for the seat has begun."""
        lua, g = bot(SUIT_WORLD + SEAT_WORLD + ('\n      tools.own_slot=%d' % slot), dist=20.0)
        in_suit(lua)
        lua.eval('reading(10)')
        run(lua, 11, 20)
        lua.execute('W.objtype=nil')
        lua.execute('W.target=0')
        lua.eval('reading(30)')
        self.assertIn('action=suit_home_dock_555', lua.eval('reading(40)'))
        lua.execute('W.occupied=0')
        lua.execute('W.walking=true')
        rows = run(lua, 41, 60)
        self.assertTrue(any('action=suit_seat_look_ship=555_try=1' in row for row in rows), rows)
        return lua, g

    def aboard_menu(self, slot=1):
        """As aboard(), with the interact menu's seat found: its action is the first try."""
        lua, g = bot(SUIT_WORLD + SEAT_WORLD + MENU_WORLD + ('\n      tools.own_slot=%d' % slot), dist=20.0)
        in_suit(lua)
        lua.eval('reading(10)')
        run(lua, 11, 20)
        lua.execute('W.objtype=nil')
        lua.execute('W.target=0')
        lua.eval('reading(30)')
        self.assertIn('action=suit_home_dock_555', lua.eval('reading(40)'))
        lua.execute('W.occupied=0')
        lua.execute('W.walking=true')
        rows = run(lua, 41, 60)
        self.assertTrue(any('action=suit_seat_menu_ship=555_connection=con_pilot_try=1' in row for row in rows), rows)
        return lua, g

    def test_every_slot_takes_its_seat_by_the_interact_menu_and_again_while_an_npc_pilot_leaves(self):
        for slot in (1, 2, 3, 8):                                 # slot k as slot 1 (no get-up key on foot)
            with self.subTest(slot=slot):
                lua, g = self.aboard_menu(slot)
                self.assertEqual(calls(g, 'perform:'), ['perform:9:7'])
                rows = run(lua, 61, 120)                          # the NPC pilot was sent away: still on foot
                self.assertTrue(any('action=suit_seat_wait_sit' in row for row in rows), rows)
                self.assertTrue(any('action=suit_seat_menu_ship=555_connection=con_pilot_try=2' in row for row in rows), rows)
                self.assertEqual(calls(g, 'perform:'), ['perform:9:7', 'perform:9:7'])
                lua.execute('W.walking=false')                    # the second click took the empty chair
                rows = run(lua, 121, 140)
                self.assertTrue(any('action=suit_seated_by_click' in row for row in rows), rows)
                self.assertEqual(calls(g, 'local:'), [])          # no look, no crosshair click
                self.assertEqual(calls(g, 'state:29'), [])
                self.assertEqual(calls(g, 'action:277'), [])

    def test_a_menu_seat_that_never_seats_is_given_up_after_three_tries(self):
        lua, g = self.aboard_menu(3)
        rows = run(lua, 61, 2000)
        self.assertEqual(calls(g, 'perform:'), ['perform:9:7'] * 3)
        self.assertTrue(any('action=suit_seat_not_found_stays_on_foot_tries=3' in row for row in rows), rows)
        self.assertEqual(calls(g, 'local:'), [])

    def test_no_seat_in_the_menu_falls_back_to_the_look(self):
        lua, g = bot(SUIT_WORLD + SEAT_WORLD + MENU_WORLD + '\n      tools.own_slot=2', dist=20.0)
        lua.execute('W.menu_seat=nil')
        in_suit(lua)
        lua.eval('reading(10)')
        run(lua, 11, 20)
        lua.execute('W.objtype=nil')
        lua.execute('W.target=0')
        lua.eval('reading(30)')
        lua.eval('reading(40)')
        lua.execute('W.occupied=0')
        lua.execute('W.walking=true')
        rows = run(lua, 41, 60)
        self.assertTrue(any('action=suit_seat_look_ship=555_try=1' in row for row in rows), rows)
        self.assertEqual(calls(g, 'seat_ask:'), ['seat_ask:555'])
        self.assertEqual(calls(g, 'perform:'), [])

    def test_the_click_is_made_only_when_the_crosshair_names_the_seat_and_the_trip_ends_seated(self):
        lua, g = self.aboard()
        run(lua, 61, 200)                                         # nothing in view: it turns
        self.assertIn('state:29:1', calls(g, 'state:29'))
        self.assertEqual(calls(g, 'local:'), [])
        lua.execute('W.cross=7')
        lua.execute("W.cross_conn='con_hatch'")                   # an action of the ship, but no seat
        run(lua, 201, 300)
        self.assertEqual(calls(g, 'local:'), [])
        lua.execute("W.cross_conn='con_pilot'")                   # the pilot seat in view
        rows = run(lua, 301, 340)
        self.assertTrue(any('suit_seat found id=7 connection=con_pilot' in row for row in rows), rows)
        self.assertTrue(any('suit_seat clicked how=local' in row for row in rows), rows)
        self.assertEqual(calls(g, 'local:'), [CLICK, 'local:state:130:0'])
        self.assertEqual(calls(g, 'state:29')[-1], 'state:29:0')  # the turn key let go
        self.assertEqual(calls(g, 'action:277'), [])               # slot 1: no get-up key
        lua.execute('W.walking=false')                            # X4 sat the player down
        rows = run(lua, 341, 400)
        self.assertTrue(any('action=suit_seated_by_click' in row for row in rows), rows)
        rows = run(lua, 401, 500)
        self.assertFalse(any('action=suit' in row for row in rows), rows)

    def test_slots_2_to_8_click_their_seat_as_slot_1_does(self):
        for slot in (2, 3, 8):                                    # the get-up key does nothing on foot (pfslot_get_up)
            with self.subTest(slot=slot):
                lua, g = self.aboard(slot)
                lua.execute('W.cross=7')
                rows = run(lua, 61, 80)
                self.assertTrue(any('suit_seat found id=7 connection=con_pilot' in row for row in rows), rows)
                self.assertTrue(any('suit_seat clicked how=local' in row for row in rows), rows)
                self.assertEqual(calls(g, 'local:'), [CLICK, 'local:state:130:0'])
                self.assertEqual(calls(g, 'action:277'), [])
                lua.execute('W.walking=false')                    # X4 sat the player down
                rows = run(lua, 81, 140)
                self.assertTrue(any('action=suit_seated_by_click' in row for row in rows), rows)

    def test_a_seat_never_found_is_given_up_after_three_looks_with_every_key_let_go(self):
        lua, g = self.aboard()
        rows = run(lua, 61, 6000)
        self.assertEqual(len([row for row in rows if 'suit_seat no_seat turns=4' in row]), 3, rows)
        self.assertTrue(any('action=suit_seat_not_found_stays_on_foot_tries=3' in row for row in rows), rows)
        self.assertEqual(calls(g, 'local:'), [])
        self.assertEqual(calls(g, 'state:29')[-1], 'state:29:0')
        self.assertEqual(calls(g, 'range:14')[-1], 'range:14:0')
        downs = len([c for c in calls(g, 'range:14') if c == 'range:14:1'])
        ups = len([c for c in calls(g, 'range:14') if c == 'range:14:-1'])
        self.assertEqual(downs, ups)                              # the view tilted back up after each look

    def test_a_click_that_does_not_seat_the_player_is_not_made_again(self):
        lua, g = self.aboard()
        lua.execute('W.cross=7')
        rows = run(lua, 61, 6000)                                 # the seat in view, but X4 never seats
        self.assertEqual(calls(g, 'local:'), [CLICK, 'local:state:130:0'])
        self.assertTrue(any('action=suit_seat_wait_sit' in row for row in rows), rows)
        self.assertTrue(any('action=suit_seat_not_found_stays_on_foot_tries=3' in row for row in rows), rows)


class SuitClaimTests(unittest.TestCase):
    def test_a_suit_on_rule_claims_trip_is_left_to_it(self):
        claim = r'''
      W.claim_phase='home'
      X4LAN_MISSION_BOT.reader{name='test_claim',order=15,read=function(ctx) ctx.state.claim_phase=W.claim_phase end}
'''
        lua, g = bot(SUIT_WORLD + claim, target=0, objtype=None)
        in_suit(lua)
        self.assertNotIn('action=suit', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'dock'), [])
        lua.execute('W.claim_phase=nil')                          # its trip is over: a suit left out goes home
        self.assertIn('action=suit_home_dock_555=true_try=1', lua.eval('reading(20)'))


class SuitNotTakenTests(unittest.TestCase):
    """What the suit rule leaves to the others."""

    def test_a_hostile_satellite_to_repair_is_never_shot(self):
        lua, g = bot(SUIT_WORLD, dist=2000.0, enemy=True)           # inside the fight's range, outside the take range
        row = lua.eval('reading(10)')
        self.assertIn('action=suit_park_close_in', row)
        self.assertNotIn('aim:2:1', calls(g, 'aim'))

    def test_a_repair_objective_on_a_ship_is_not_a_suit_job(self):
        lua, g = bot(SUIT_WORLD, dist=300.0)
        lua.execute("W.class='ship'")
        row = lua.eval('reading(10)')
        self.assertNotIn('action=suit', row)

    def test_a_leak_scan_from_the_ship_is_not_a_suit_job(self):
        lua, g = bot(SUIT_WORLD, dist=300.0, objtype='scan', subtype='plot')
        lua.execute("W.class='signalleak'")
        self.assertNotIn('action=suit', lua.eval('reading(10)'))

    def test_a_deploy_objective_at_a_place_is_the_guidance_flight(self):
        # the deploy rule's guidance flight (native_gate_bot_deploy.lua, 95, the owner of deploy objectives), no longer
        # the built-in place rule's; not a suit job either way
        lua, g = bot(SUIT_WORLD, target=0, objtype='deploy', subtype='drop')
        row = lua.eval('reading(10)')
        self.assertIn('action=deploy_deploy_guidance_autopilot', row)
        self.assertNotIn('action=suit', row)

    def test_a_destroy_mission_is_the_fight(self):
        lua, g = bot(SUIT_WORLD, dist=800.0, objtype='destroy', subtype='destroy')
        lua.execute("W.class='ship'")
        row = lua.eval('reading(10)')
        self.assertRegex(row, r'action=\S*fire')

    def test_docked_the_ship_is_left_to_the_undock(self):
        lua, g = bot(SUIT_WORLD, dist=300.0, docked=True)
        self.assertNotIn('action=suit', lua.eval('reading(10)'))
        lua, g = bot(SUIT_WORLD, target=0, objtype='usespacesuit', docked=True)
        self.assertNotIn('action=suit', lua.eval('reading(10)'))

    def test_on_foot_without_a_suit_job_nothing_is_done(self):
        # this world puts every walking player on station 888: on foot there with nothing to do, rule foot
        # (native_gate_bot_foot.lua, 150, the backlog's walk_npc) takes the player back to its ship; the suit rule
        # does nothing
        lua, g = bot(SUIT_WORLD, target=0, objtype=None)
        lua.execute('W.occupied=0')
        lua.execute('W.walking=true')
        row = lua.eval('reading(10)')
        self.assertIn('action=foot_home_', row)
        self.assertNotIn('action=suit', row)

    def test_a_suit_left_out_next_to_another_rules_object_is_left_alone(self):
        lua, g = bot(SUIT_WORLD, dist=200.0, objtype='flyto', subtype='plot')
        lua.execute("W.class='ship'")
        in_suit(lua)
        self.assertNotIn('action=suit', lua.eval('reading(10)'))

    def test_without_a_way_home_a_suit_left_out_is_not_taken(self):
        lua, g = bot(SUIT_WORLD, target=0, objtype=None, home=None)
        in_suit(lua)
        self.assertNotIn('action=suit', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
