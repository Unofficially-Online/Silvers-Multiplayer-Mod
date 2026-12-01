"""Rule station_fight (tools/dev/native_gate_bot_station.lua). Mocked: tests/mission_bot_harness.py, with a station
world of its own (OBJ below): the order of the calls and the rows, not the game."""
import unittest

from mission_bot_harness import base, bot, calls


# The station world: objects by id (class, the station, the ship and the module (holder) a part belongs to, sector,
# place in metres, hull and shield in percent, operational, owned by the player, upgrade slots, modules), the player's
# ship 555 and its pose (W.pose, radians), the objective's targets (W.targets), X4's objective type (W.objtype) and the
# active step's action text (W.action). A tap of a steering state turns the mocked ship by W.turns[state]; W.blind: X4
# answers no pose; W.no_place: X4 answers no part's place; W.shown: the soft target X4 shows (nil: no answer).
STATION_WORLD = r'''
      OBJ={}
      SECTORS={s1=9001,s2=9002}
      W.objtype='destroy'
      W.targets={}
      W.pose={x=0,y=0,z=7000,yaw=0,pitch=0,roll=0}
      W.turns={}
      W.blind=false
      W.no_place=false
      W.shown=nil
      W.action=nil
      local function obj(id)
        return OBJ[tonumber(id)]
      end
      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      C.GetMissionIDObjective2=function(m)
        return {objectiveText=W.text,curProgress=W.cur,maxProgress=W.max,numTargets=#W.targets}
      end
      C.GetMissionIDObjectiveTarget=function(m,i)
        return (W.targets[i] or 0)+0ULL
      end
      C.GetMissionIDDetails=function(m)
        return {activeBriefingStep=1,numBriefingObjectives=1}
      end
      C.GetMissionObjectiveStep3=function(m,i)
        return {actiontext=W.action}
      end
      C.IsComponentClass=function(id,class)
        local o=obj(id)
        if not o then
          return false
        end
        return o.class==class or (class=='module' and o.module==true)
      end
      C.IsComponentOperational=function(id)
        local o=obj(id)
        return o==nil or o.operational~=false
      end
      C.IsSurfaceElement=function(id)
        local o=obj(id)
        return o~=nil and o.surface==true
      end
      C.GetContextByClass=function(id,class,self)
        if tonumber(id)==555 then
          if class=='sector' then
            return SECTORS[W.own_sector]+0ULL
          end
          return 0ULL
        end
        local o=obj(id)
        if not o then
          return 0ULL
        end
        if class=='sector' then
          return SECTORS[o.sector]+0ULL
        end
        if class=='station' then
          return (o.station or 0)+0ULL
        end
        if class=='ship' then
          return (o.ship or 0)+0ULL
        end
        if class=='module' then
          return (o.holder or 0)+0ULL
        end
        return 0ULL
      end
      C.GetNumStationModules=function(station,constructions,wrecks)
        return #(obj(station).modules or {})
      end
      C.GetStationModules=function(buffer,count,station,constructions,wrecks)
        local modules=obj(station).modules or {}
        for i,id in ipairs(modules) do
          buffer[i-1]=id
        end
        return #modules
      end
      C.GetNumUpgradeSlots=function(holder,macro,kind)
        local o=obj(holder)
        return #((o and o.slots and o.slots[kind]) or {})
      end
      C.GetUpgradeSlotCurrentComponent=function(holder,kind,slot)
        return obj(holder).slots[kind][slot]+0ULL
      end
      C.GetObjectPositionInSector=function(id)
        if W.blind then
          error('no pose')
        end
        return W.pose
      end
      C.GetPositionalOffset=function(id,sector)
        local o=obj(id)
        if not o or W.no_place then
          error('no place')
        end
        return o.place
      end
      C.GetDistanceBetween=function(a,b)
        local o=obj(b)
        if not o then
          return W.dist
        end
        local p=W.pose
        return math.sqrt((o.place.x-p.x)^2+(o.place.y-p.y)^2+(o.place.z-p.z)^2)
      end
      C.GetSofttarget2=function()
        if W.shown==nil then
          error('no answer')
        end
        return {softtargetID=W.shown+0ULL}
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local o=OBJ[tonumber(ids[id])]
        if o then
          if a=='sector' then
            return o.sector,o.enemy
          end
          if a=='hullpercent' then
            return o.hull,o.shield
          end
          if a=='isplayerowned' then
            return o.owned==true
          end
        end
        return base_data(id,a,b)
      end
      local base_inject=gate.pilot_stock_inject
      gate.pilot_stock_inject=function(kind,id,value)
        local turn=W.turns[id]
        if kind=='state' and value==1 and turn then
          W.pose.yaw=W.pose.yaw+(turn.yaw or 0)
          W.pose.pitch=W.pose.pitch+(turn.pitch or 0)
        end
        return base_inject(kind,id,value)
      end
'''

# A hostile station 700 straight ahead of the ship (3 km at the ship's place z=7000): module 710 on the near face with
# turrets 711 (1726 m, 10 degrees right) and 712 (1844 m) and shield generator 713 (1910 m), module 720 behind it
# with turret 721 (4500 m).
LAYOUT = r'''
      OBJ[700]={class='station',sector='s1',place={x=0,y=0,z=10000},modules={710,720},
        slots={turret={},shield={}},enemy=true,hull=100,shield=100}
      OBJ[710]={class='storage',module=true,station=700,sector='s1',place={x=0,y=0,z=9000},
        slots={turret={711,712},shield={713}},hull=100,shield=50}
      OBJ[711]={class='turret',surface=true,station=700,holder=710,sector='s1',place={x=300,y=0,z=8700},
        hull=100,shield=0,enemy=true}
      OBJ[712]={class='turret',surface=true,station=700,holder=710,sector='s1',place={x=-400,y=0,z=8800},
        hull=100,shield=0,enemy=true}
      OBJ[713]={class='shieldgenerator',surface=true,station=700,holder=710,sector='s1',place={x=0,y=200,z=8900},
        hull=100,shield=0}
      OBJ[720]={class='production',module=true,station=700,sector='s1',place={x=0,y=0,z=11000},
        slots={turret={721},shield={}},hull=100,shield=50}
      OBJ[721]={class='turret',surface=true,station=700,holder=720,sector='s1',place={x=0,y=0,z=11500},
        hull=100,shield=0}
      W.targets={700}
'''

# Steering states that turn the mocked ship: 4 left, 5 right, 2 nose up, 3 nose down (0.2 rad a tap).
KEYS = r'''
      W.turns={[4]={yaw=-0.2},[5]={yaw=0.2},[2]={pitch=0.2},[3]={pitch=-0.2}}
'''
# Readings the key learning takes when no candidate turns the nose (each of M.STATION_STEER_KEYS once).
NO_KEY_READINGS = 8


def world(extra='', **values):
    lua, g = bot(STATION_WORLD, **values)
    lua.execute(LAYOUT + extra)
    return lua, g


def action(row):
    """The row's action ('' when the reading printed no row: the bot prints one only when something changed)."""
    if row is None:
        return ''
    return row.split(' action=')[1].split(' ')[0]


def presses(g):
    """The state taps (value 1) of the stock record, in order."""
    return [c for c in calls(g, 'key:') if c.endswith(':1')]


def readings(lua, first, count, between=''):
    """count readings from tick first (one every 10 ticks), the Lua between run before each; their actions."""
    actions = []
    for index in range(count):
        if between:
            lua.execute(between)
        actions.append(action(lua.eval('reading(%d)' % (first + 10 * index))))
    return actions


class StationApproachTests(unittest.TestCase):
    """Far from a station to destroy, or a part's station in another sector: X4's autopilot to the station."""

    def test_far_the_autopilot_flies_to_the_station_and_god_is_raised_once(self):
        lua, g = world("W.pose.z=0")
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'station_fight_700_god_approach_autopilot_10000')
        self.assertEqual(calls(g, 'ui:God'), ['ui:God'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:700'])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        row = lua.eval('reading(20)')
        self.assertEqual(action(row), 'station_fight_700_approach_10000')    # flying already: not asked again
        self.assertEqual(calls(g, 'ui:God'), ['ui:God'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:700'])

    def test_an_autopilot_that_stops_short_hands_the_flight_to_the_bot(self):
        lua, g = world("W.pose.z=0")
        lua.eval('reading(10)')
        lua.execute('AP=false')                                       # X4's autopilot stopped by itself, 10 km off
        row = lua.eval('reading(20)')
        self.assertIn('autopilot_stalled_turret_711', action(row))
        self.assertEqual(calls(g, 'target'), ['target:711ULL'])

    def test_a_station_in_another_sector_is_left_to_the_approach_rule(self):
        lua, g = world("OBJ[700].sector='s2'")
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot ', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:700'])
        self.assertEqual(calls(g, 'ui:God'), [])

    def test_a_part_in_another_sector_is_flown_to_by_its_station(self):
        lua, g = world(r'''
          W.targets={711}
          for _,id in ipairs({700,710,711}) do
            OBJ[id].sector='s2'
          end''')
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'station_fight_700_god_approach_autopilot_other_sector')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:700'])      # the station, not the turret


class StationPartTests(unittest.TestCase):
    """Near the station: which part is fought, and the soft target on it."""

    def test_the_turrets_go_first_then_shields_then_modules_then_the_station(self):
        lua, g = world("W.blind=true")
        self.assertIn('turret_711_left=3', action(lua.eval('reading(10)')))
        lua.execute(r'''
          for _,id in ipairs({711,712,721}) do
            OBJ[id].operational=false
          end''')
        self.assertIn('shield_713_left=1', action(lua.eval('reading(20)')))
        lua.execute("OBJ[713].operational=false")
        self.assertIn('module_710_left=2', action(lua.eval('reading(30)')))
        lua.execute(r'''
          OBJ[710].operational=false
          OBJ[720].operational=false''')
        self.assertIn('station_700_left=1', action(lua.eval('reading(40)')))
        self.assertEqual(calls(g, 'target'), ['target:711ULL', 'target:713ULL', 'target:710ULL', 'target:700ULL'])

    def test_the_part_fought_is_kept_while_it_is_there(self):
        lua, g = world("W.blind=true")
        lua.eval('reading(10)')
        lua.execute("W.pose.x=-500")                                  # 712 is the nearest now
        self.assertIn('turret_711', action(lua.eval('reading(20)')))
        self.assertEqual(calls(g, 'target'), ['target:711ULL'])

    def test_the_objectives_turrets_alone_are_fought_never_the_station(self):
        lua, g = world(r'''
          W.blind=true
          W.targets={712,711}''')
        row = lua.eval('reading(10)')
        self.assertIn('target=712/?', row)
        self.assertIn('station_fight_700_god_turret_711_left=2', action(row))   # the nearer of the two
        lua.execute("OBJ[711].operational=false")
        self.assertIn('turret_712_left=1', action(lua.eval('reading(20)')))
        lua.execute("OBJ[712].operational=false")
        self.assertIn('no_part', action(lua.eval('reading(30)')))
        self.assertEqual(calls(g, 'target'), ['target:711ULL', 'target:712ULL'])
        self.assertEqual(base.values(g.calls)[-1], 'aim:0:0')            # guns off

    def test_a_soft_target_x4_did_not_take_is_clicked_again(self):
        lua, g = world(r'''
          W.blind=true
          W.shown=999''')
        readings(lua, 10, 3)
        self.assertEqual(calls(g, 'target'), ['target:711ULL'])
        self.assertIn('retarget', action(lua.eval('reading(40)')))
        self.assertEqual(calls(g, 'target'), ['target:711ULL', 'target:711ULL'])
        lua.execute("W.shown=711")
        readings(lua, 50, 4)
        self.assertEqual(len(calls(g, 'target')), 2)

    def test_of_several_stations_the_nearest_is_fought_and_kept(self):
        lua, g = world(r'''
          W.blind=true
          OBJ[800]={class='station',sector='s1',place={x=0,y=0,z=5000},enemy=true,hull=100}
          W.targets={700,800}''')
        self.assertIn('station_fight_800_god_station_800', action(lua.eval('reading(10)')))
        lua.execute("W.pose.z=9000")                                  # 700 is nearer now
        self.assertIn('station_fight_800_station_800', action(lua.eval('reading(20)')))


class StationFlightTests(unittest.TestCase):
    """The nose and the stand-off: learnt steering keys, X4's autopilot on the part, the throttle keys."""

    def test_near_it_learns_the_keys_then_steers_at_the_turret_and_fires(self):
        lua, g = world(KEYS)
        lua.execute('AP=true')                                        # the approach's autopilot brought the ship
        row = lua.eval('reading(10)')
        self.assertEqual(action(row), 'station_fight_700_god_turret_711_left=3_autopilot_off_way=standoff_'
                                      'd=1726_off=10_try_key=4_taps=0_fire')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot_stop'])
        self.assertIn('key:123:0', base.values(g.calls))               # the stop key
        self.assertIn('aim:2:1', base.values(g.calls))
        damage = "OBJ[711].hull=OBJ[711].hull-5"
        readings(lua, 20, 3, damage)
        lua.execute(damage)
        row = lua.eval('reading(50)')
        self.assertIn('keys=right:5,left:4,up:2,down:3_steer_right_key=5_taps=0_fire', action(row))
        lua.execute(damage)
        row = lua.eval('reading(60)')
        self.assertIn('off=1_taps=0_fire', action(row))               # on the turret: no tap
        self.assertEqual(presses(g), ['key:4:1', 'key:5:1', 'key:2:1', 'key:3:1', 'key:5:1'])
        self.assertNotIn('close_in', row)                             # not the fight rule's ram at 400 m

    def test_the_second_group_of_candidates_is_tried_when_the_first_turns_nothing(self):
        lua, g = world(r'''
          W.turns={[112]={yaw=-0.2},[113]={yaw=0.2},[114]={pitch=0.2},[115]={pitch=-0.2}}''')
        actions = readings(lua, 10, 9, "OBJ[711].hull=OBJ[711].hull-1")
        self.assertIn('keys=right:113,left:112,up:114,down:115_steer_right_key=113', actions[-1])
        self.assertEqual(presses(g)[-1], 'key:113:1')

    def test_a_learning_tap_another_rule_came_between_is_tried_again(self):
        lua, g = world(KEYS)
        self.assertIn('try_key=4', action(lua.eval('reading(10)')))
        lua.execute("W.objtype='flyto'")                              # another rule's reading: the turn is not read
        lua.eval('reading(20)')
        lua.execute("W.objtype='destroy'")
        self.assertIn('try_key=4', action(lua.eval('reading(30)')))
        actions = readings(lua, 40, 4, "OBJ[711].hull=OBJ[711].hull-1")
        self.assertIn('keys=right:5,left:4,up:2,down:3', actions[-1])

    def test_the_keys_stay_learnt_for_the_next_mission(self):
        lua, g = world(KEYS)
        readings(lua, 10, 5, "OBJ[711].hull=OBJ[711].hull-1")
        lua.execute("MISSIONS={{id='901',name='Next mission'}}")
        row = action(lua.eval('reading(60)'))
        self.assertIn('station_fight_700_god_turret_711', row)         # god again: a new mission
        self.assertNotIn('try_key', row)
        self.assertEqual(len(presses(g)), 5)                           # four learnt, one steered

    def test_without_keys_found_the_next_mission_learns_them_again(self):
        lua, g = world("W.pose.yaw=-0.6")
        readings(lua, 10, NO_KEY_READINGS + 1)
        self.assertEqual(len(presses(g)), NO_KEY_READINGS)
        lua.execute("MISSIONS={{id='901',name='Next mission'}}")
        self.assertIn('try_key=4', action(lua.eval('reading(100)')))
        self.assertEqual(len(presses(g)), NO_KEY_READINGS + 1)

    def test_a_key_that_turns_the_other_way_swaps_with_its_opposite(self):
        lua, g = world(KEYS + "W.pose.yaw=-0.4")
        damage = "OBJ[711].hull=OBJ[711].hull-1"
        readings(lua, 10, 5, damage)
        self.assertEqual(presses(g)[-1], 'key:5:1')                   # right, as learnt
        lua.execute(r'''
          W.turns[5]={yaw=-0.2}
          W.turns[4]={yaw=0.2}''')                                     # the keys now turn the other way
        lua.execute(damage)
        self.assertIn('steer_right_key=5', action(lua.eval('reading(60)')))
        lua.execute(damage)
        row = lua.eval('reading(70)')                                 # key 5 turned the nose left
        self.assertIn('keys_swapped', action(row))
        self.assertIn('steer_right_key=4', action(row))

    def test_without_steering_keys_the_autopilot_points_the_ship_at_the_part(self):
        lua, g = world("W.pose.yaw=-0.6")
        readings(lua, 10, NO_KEY_READINGS)
        self.assertEqual(len(presses(g)), NO_KEY_READINGS)
        row = lua.eval('reading(90)')
        self.assertIn('keys=none_autopilot_to_part', action(row))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:711'])
        lua.execute("W.pose.yaw=0.1747")                              # X4's autopilot turned the ship onto it
        row = lua.eval('reading(100)')
        self.assertIn('autopilot_stop', action(row))
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])

    def test_a_refused_autopilot_twice_leaves_the_bot_without_a_way_to_point(self):
        lua, g = world("W.pose.yaw=-0.6")
        readings(lua, 10, NO_KEY_READINGS + 1)
        lua.execute('AP=false')                                       # X4 did not take the part
        self.assertIn('autopilot_refused_autopilot_to_part', action(lua.eval('reading(100)')))
        lua.execute('AP=false')
        row = lua.eval('reading(110)')
        self.assertIn('autopilot_refused_blind', action(row))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:711', 'autopilot:711'])

    def test_without_the_parts_place_the_autopilot_flies_to_the_part_from_beyond_the_band(self):
        lua, g = world(r'''
          W.no_place=true
          W.pose.z=5600''')                                           # 711 is 3114 m off: beyond the band
        row = action(lua.eval('reading(10)'))
        self.assertIn('d=3114_off=-_no_place_autopilot_to_part', row)
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:711'])
        self.assertEqual(presses(g), [])                               # no key learning without angles
        self.assertIn('no_place_autopilot_turning', action(lua.eval('reading(20)')))
        lua.execute("W.pose.z=7300")                                  # X4's autopilot brought the ship into the band
        row = action(lua.eval('reading(30)'))
        self.assertIn('no_place_autopilot_stop', row)
        row = action(lua.eval('reading(40)'))
        self.assertIn('no_place_taps=0_fire', row)                    # inside the band: fire where the nose points
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:711'])

    def test_without_the_parts_place_a_refused_autopilot_moves_on_blind(self):
        lua, g = world(r'''
          W.no_place=true
          W.pose.z=5600''')
        lua.eval('reading(10)')
        lua.execute('AP=false')                                       # X4 did not take the part
        self.assertIn('autopilot_refused_no_place_autopilot_to_part', action(lua.eval('reading(20)')))
        lua.execute('AP=false')
        row = action(lua.eval('reading(30)'))
        self.assertIn('autopilot_refused_no_place_blind_autopilot', row)
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:711', 'autopilot:711', 'autopilot:700'])

    def test_too_close_it_backs_off_and_too_far_it_closes_in(self):
        lua, g = world(r'''
          W.blind=true
          W.pose.z=8400''')                                           # 711 is 424 m off: inside the band
        self.assertIn('off=-_stop_fire', action(lua.eval('reading(10)')))   # the first: X4's speed to a known 0
        self.assertEqual(calls(g, 'key:123'), ['key:123:0'])
        self.assertIn('back_taps=-1', action(lua.eval('reading(20)')))
        self.assertEqual(presses(g), ['key:14:1'])
        lua.execute("W.pose.z=5600")                                  # now 3114 m off: out of the guns' reach
        self.assertIn('off=-_stop_hold_fire', action(lua.eval('reading(30)')))
        self.assertIn('forward_taps=1', action(lua.eval('reading(40)')))
        self.assertEqual(presses(g), ['key:14:1', 'key:13:1'])

    def test_after_another_rule_flew_the_ship_the_speed_is_stopped_first(self):
        lua, g = world(r'''
          W.blind=true
          W.pose.z=5600''')
        readings(lua, 10, 2)                                          # the stop, then one accelerate tap
        self.assertEqual(presses(g), ['key:13:1'])
        lua.execute("W.objtype='flyto'")                              # the next reading is another rule's
        lua.eval('reading(30)')
        lua.execute("W.objtype='destroy'")
        self.assertIn('off=-_stop_hold_fire', action(lua.eval('reading(40)')))
        self.assertEqual(calls(g, 'key:123'), ['key:123:0', 'key:123:0'])

    def test_fire_that_leaves_the_part_whole_moves_to_the_close_band_then_to_the_next_part(self):
        lua, g = world("W.blind=true")
        actions = readings(lua, 10, 6)
        self.assertIn('next_way', actions[-1])
        self.assertTrue(all('next_way' not in row for row in actions[:-1]))
        lua.execute("W.pose.z=7900")                                  # 711 is 854 m off: in the close band
        actions = readings(lua, 70, 5)
        self.assertIn('way=close', actions[0])
        self.assertIn('skip', actions[-1])
        self.assertTrue(all('skip' not in row for row in actions[:-1]))
        self.assertIn('turret_712_left=2_way=standoff', action(lua.eval('reading(120)')))   # 711 left alone
        self.assertEqual(calls(g, 'target'), ['target:711ULL', 'target:712ULL'])

    def test_fire_on_the_modules_shield_around_a_turret_keeps_the_way(self):
        lua, g = world("W.blind=true")
        actions = readings(lua, 10, 12, "OBJ[710].shield=(OBJ[710].shield+3)%50")
        self.assertTrue(all('next_way' not in row and 'skip' not in row for row in actions))

    def test_turrets_all_given_up_are_tried_again_never_the_shields_or_modules(self):
        lua, g = world(r'''
          W.blind=true
          W.pose.z=7900''')                                           # all three turrets in the close band
        lua.execute(r'''
          X4LAN_MISSION_BOT.STATION_TRY_READINGS=1
          X4LAN_MISSION_BOT.STATION_WAYS={'close'}
          X4LAN_MISSION_BOT.STATION_BANDS.part={{min=500,max=5000}}''')
        actions = readings(lua, 10, 12)
        self.assertIn('skips_reset', ' '.join(actions))
        self.assertTrue(all('shield_713' not in row and 'module_' not in row for row in actions))
        self.assertEqual(sorted(set(calls(g, 'target'))), ['target:711ULL', 'target:712ULL', 'target:721ULL'])

    def test_damage_to_the_part_keeps_the_way(self):
        lua, g = world("W.blind=true")
        actions = readings(lua, 10, 12, "OBJ[711].shield=(OBJ[711].shield+3)%10")
        self.assertTrue(all('next_way' not in row and 'skip' not in row for row in actions))


class StationObjectiveTests(unittest.TestCase):
    """Which objectives are station fights, and what the station fight leaves to the other rules."""

    def assert_not_taken(self, extra, **values):
        lua, g = world(extra, **values)
        row = lua.eval('reading(10)')
        self.assertNotIn('station_fight', row)
        self.assertEqual(calls(g, 'ui:God'), [])
        return row

    def test_a_custom_objective_on_a_hostile_group_is_fought(self):
        lua, g = world(r'''
          W.blind=true
          W.objtype='custom'
          OBJ[800]={class='ship',sector='s1',place={x=0,y=0,z=20000},enemy=true,hull=100}
          W.targets={800,700}''', subtype='plot')                     # the Yaki plot's Ch23: ships and stations
        self.assertIn('station_fight_700_god_turret_711', action(lua.eval('reading(10)')))

    def test_the_yaki_custom_fight_step_on_its_last_station_is_fought(self):
        lua, g = world(r'''
          W.blind=true
          W.objtype='custom'
          W.action='Destroy the Xenon'
          env.ReadText=function(page,line)
            if page==30226 and line==13010 then
              return 'Destroy the Xenon'
            end
            return 'Other'
          end''', subtype='plot')
        self.assertIn('station_fight_700_god_turret_711', action(lua.eval('reading(10)')))

    def test_a_custom_objective_on_one_hostile_station(self):
        self.assert_not_taken(r'''
          W.objtype='custom'
          W.action='Investigate the station' ''', subtype='plot')     # the Yaki plot's Ch21_3

    def test_a_guard_mission_near_a_hostile_station_group(self):
        self.assert_not_taken(r'''
          W.objtype=''
          OBJ[800]={class='station',sector='s1',place={x=0,y=0,z=5000},enemy=true,hull=100}
          W.targets={700,800}''', subtype='patrol')

    def test_a_custom_objective_on_a_friendly_station_of_a_plot(self):
        self.assert_not_taken(r'''
          W.objtype='custom'
          OBJ[700].enemy=false''', subtype='plot')

    def test_a_delivery_to_a_friendly_station(self):
        self.assert_not_taken(r'''
          W.objtype='deliver'
          OBJ[700].enemy=false''', subtype='deliver')

    def test_a_scan_of_a_hostile_station(self):
        self.assert_not_taken("W.objtype='scan'", subtype='scan')
        self.assert_not_taken("W.objtype=nil", subtype='intelligence')

    def test_a_talk_in_a_fight_mission(self):
        self.assert_not_taken(r'''
          W.objtype='talkto'
          OBJ[700].enemy=false''', subtype='fight')

    def test_a_friendly_station_of_a_mission_without_fight_words(self):
        self.assert_not_taken(r'''
          W.objtype=nil
          OBJ[700].enemy=false''', subtype='patrol')

    def test_a_ships_turret(self):
        self.assert_not_taken(r'''
          OBJ[900]={class='ship',sector='s1',place={x=0,y=0,z=9000}}
          OBJ[901]={class='turret',surface=true,sector='s1',place={x=0,y=0,z=8900}}
          W.targets={901}''')

    def test_the_engine_of_a_ship_docked_at_a_station(self):
        self.assert_not_taken(r'''
          OBJ[700].enemy=false
          OBJ[900]={class='ship',station=700,sector='s1',place={x=0,y=0,z=9000}}
          OBJ[901]={class='engine',surface=true,station=700,ship=900,sector='s1',place={x=0,y=0,z=8900}}
          W.targets={901}''')

    def test_the_turret_of_a_ship_docked_at_a_station(self):
        self.assert_not_taken(r'''
          OBJ[900]={class='ship',station=700,sector='s1',place={x=0,y=0,z=9000}}
          OBJ[901]={class='turret',surface=true,station=700,ship=900,sector='s1',place={x=0,y=0,z=8900}}
          W.targets={901}''')

    def test_the_players_own_station(self):
        self.assert_not_taken("OBJ[700].owned=true")

    def test_docked(self):
        self.assert_not_taken("W.docked=true")


if __name__ == '__main__':
    unittest.main()
