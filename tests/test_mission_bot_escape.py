"""Rule escape (tools/dev/native_gate_bot_escape.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import base, bot, calls


# The player's ship 555 at the sector's centre. A hostile Xenon ship 4242 5 km behind it (-x). Gate 6001 60 km ahead
# (+x), gate 6002 80 km behind (past the Xenon), an Argon station 7001 30 km to the side (+z), a mine 8001 1 km behind
# (W.mines). W.ship_x moves the ship; W.objtype is X4's objective type; W.boosting, W.travel what GetPlayerSpeed says.
ESCAPE_WORLD = r'''
      POS={[4242]={-5000,0,0},[6001]={60000,0,0},[6002]={-80000,0,0},[7001]={0,0,30000},[8001]={-1000,0,0},
           [777]={-3000,0,0}}
      CLASS={[4242]='ship',[6001]='gate',[6002]='gate',[7001]='station',[8001]='mine'}
      W.objtype='custom'
      W.ship_x=0
      W.mines=false
      W.gates=true
      W.xenon=true
      W.boosting=false
      W.travel=false
      W.speed=100
      W.suit=false
      C.GetActiveObjectiveType=function() return W.objtype end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==555 and c=='spacesuit' then return W.suit end
        local kind=CLASS[tonumber(id)]
        if kind then return kind==c end
        return base_class(id,c)
      end
      C.GetObjectPositionInSector=function(id)
        local n=tonumber(id)
        if n==555 then return {x=W.ship_x,y=0,z=0} end
        local p=POS[n]
        if p then return {x=p[1],y=p[2],z=p[3]} end
        return nil
      end
      C.GetDistanceBetween=function(a,b)
        local p=POS[tonumber(b)]
        if p then
          local dx=p[1]-W.ship_x
          return math.sqrt(dx*dx+p[2]*p[2]+p[3]*p[3])
        end
        return W.dist
      end
      C.CanStartTravelMode=function(ship) return true end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='isenemy' then return ids[id]=='4242' end
        return base_data(id,a,b)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        if faction=='xenon' and W.xenon then return {make_id('4242')} end
        if faction=='ownerless' then
          local out={}
          if W.gates then out[#out+1]=make_id('6001');out[#out+1]=make_id('6002') end
          if W.mines then out[#out+1]=make_id('8001') end
          return out
        end
        if faction=='argon' then return {make_id('7001')} end
        return {}
      end
      env.GetPlayerSpeed=function() return 0.5,1,W.speed,W.boosting,W.travel,false,0,0 end
'''


def escape_bot(**world):
    settings = dict(target=0, subtype='destroy', text='Escape the patrol', max=0)
    settings.update(world)
    return bot(ESCAPE_WORLD, **settings)


class EscapeWhenTests(unittest.TestCase):
    """What is an escape objective, and what is not."""

    def taken(self, **world):
        lua, g = escape_bot(**world)
        return 'action=escape' in lua.eval('reading(10)')

    def test_escape_texts_and_the_retreat_type_are_escapes(self):
        self.assertTrue(self.taken(text='Escape from the station'))
        self.assertTrue(self.taken(text='Safe position', objtype='flyto'))
        self.assertTrue(self.taken(text='Manouevre out of minefield', objtype='flyto'))
        self.assertTrue(self.taken(text='Something', objtype='retreat'))

    def test_pods_to_protect_a_ship_to_leave_a_fleet_and_a_fight_are_not(self):
        self.assertFalse(self.taken(text='Protect: Escape Pods', objtype='protect'))
        self.assertFalse(self.taken(text='Escape Pods', objtype='flyto'))
        self.assertFalse(self.taken(text='Leave ship', objtype='disembark'))
        self.assertFalse(self.taken(text='Join the fleet', objtype='flyto'))
        self.assertFalse(self.taken(text='Destroy the targets', objtype='destroy'))

    def test_in_a_spacesuit_it_is_the_suit_rules_part(self):
        for world in (dict(text='Escape'), dict(text='Get 6 km away', objtype='retreat')):
            lua, g = escape_bot(suit=True, subtype='plot', **world)   # not a destroy: the hunt stays out
            for t in (10, 20, 30, 40):
                row = lua.eval('reading(%d)' % t) or ''
                self.assertNotIn('action=escape', row)
            # none of the escape's flight: no autopilot to a gate, no travel drive, no boost, no throttle taps
            # (the built-in place rule may still answer: the suit rules come before it)
            for prefix in ('autopilot:600', 'autopilot_stop', 'activity', 'key:17', 'key:13'):
                self.assertEqual(calls(g, prefix), [], (world, prefix))

    def test_on_foot_there_is_no_flight(self):
        lua, g = escape_bot(text='Escape from cell')
        lua.execute('C.GetPlayerOccupiedShipID=function() return 0ULL end')
        self.assertNotIn('action=escape', lua.eval('reading(10)'))


class EscapeActTests(unittest.TestCase):
    """native_gate_bot_escape.lua: away from the threats to a gate, the travel drive, boost; never a fight."""

    def test_without_a_target_it_flies_to_the_gate_away_from_the_enemy_and_never_hunts(self):
        lua, g = escape_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=escape_away_gate_6001_60000_threats=1_way=1/2', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001'])
        self.assertEqual(calls(g, 'target'), [])               # the hunt (a destroy mission) did not answer
        self.assertNotIn('aim:2:1', base.values(g.calls))       # no guns

    def test_flying_it_engages_the_travel_drive_once(self):
        lua, g = escape_bot()
        lua.eval('reading(10)')
        g.W.ship_x = 2000
        self.assertIn('action=escape_away_gate_6001_travel_threats=1', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'activity'), ['activity:travel'])
        g.W.ship_x = 6000
        g.W.travel = True
        self.assertIn('action=escape_away_gate_6001_travel_on', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'activity'), ['activity:travel'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001'])   # not asked again

    def test_standing_still_it_boosts_then_travels_straight_ahead(self):
        lua, g = escape_bot()
        lua.eval('reading(10)')
        lua.execute('AP=false')                                  # the autopilot stopped; the ship does not move
        self.assertIn('action=escape_away_gate_6001_stopped', lua.eval('reading(20)'))
        self.assertIsNone(lua.eval('reading(30)'))               # the same row again is not repeated
        row = lua.eval('reading(40)')                            # the third still reading: the next way
        self.assertIn('action=escape_boost_threats=1_way=2/2', row)
        self.assertEqual(calls(g, 'key'), ['key:17:1'])
        lua.eval('B.step(99)')
        self.assertEqual(calls(g, 'key'), ['key:17:1'])          # held past a throttle tap
        g.W.boosting = True
        g.W.ship_x = 1000
        self.assertIn('action=escape_boost_holding', lua.eval('reading(100)'))
        self.assertEqual(calls(g, 'key'), ['key:17:1', 'key:17:0'])   # let go by the bot at its time
        g.W.boosting = False
        g.W.ship_x = 2000
        row = lua.eval('reading(110)')
        self.assertIn('action=escape_boost_accelerate_taps=1_travel', row)   # throttle up, then the travel drive
        self.assertEqual(calls(g, 'activity'), ['activity:travel'])
        self.assertEqual(calls(g, 'key'), ['key:17:1', 'key:17:0', 'key:13:1'])

    def test_after_the_boost_the_throttle_goes_up_to_the_tap_limit(self):
        lua, g = escape_bot(gates=False)                         # no way out: the boost at once
        lua.eval('reading(10)')
        for t in range(70, 200, 10):
            g.W.ship_x += 1000
            lua.eval('reading(%d)' % t)
        taps = [c for c in calls(g, 'key') if c == 'key:13:1']
        self.assertEqual(len(taps), lua.eval('X4LAN_MISSION_BOT.BOT_TAPS'))
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_a_place_to_flee_to_is_the_guidance_then_the_travel_drive(self):
        lua, g = escape_bot(target=777, text='Flee from the system', objtype='custom')
        lua.execute("W.class='sector'")
        self.assertIn('action=escape_guidance_autopilot_threats=1_way=1/3', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        g.W.ship_x = 1000
        self.assertIn('action=escape_guidance_travel', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_a_station_to_retreat_to_is_flown_to_not_docked_at_and_there_it_waits(self):
        lua, g = escape_bot(target=777, text='Retreat to the Outpost', objtype='custom')
        lua.execute("W.class='station'")
        lua.execute('POS[777]={20000,0,0}')
        self.assertIn('action=escape_guidance_autopilot', lua.eval('reading(10)'))
        lua.execute("C.GetDistanceBetween=function(a,b) return 1000.0 end")
        self.assertIn('action=escape_guidance_arrived', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'dock'), [])
        self.assertEqual(calls(g, 'ui:DockKit'), [])

    def test_an_object_to_get_away_from_is_a_threat(self):
        lua, g = escape_bot(target=777, text='To a Safe Distance', objtype='retreat', xenon=False)
        lua.execute("W.class='ship'")
        row = lua.eval('reading(10)')
        self.assertIn('action=escape_away_gate_6001_60000_threats=1_way=1/2', row)   # the 777 ship 3 km behind

    def test_the_own_ship_as_target_is_an_escape_without_a_target(self):
        lua, g = escape_bot(target=555, text='Retreat', objtype='retreat')
        lua.execute("W.class='ship'")
        row = lua.eval('reading(10)')
        self.assertIn('action=escape_away_gate_6001_60000_threats=1_way=1/2', row)   # away from the Xenon, not 'arrived'
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001'])
        self.assertEqual(calls(g, 'toggle'), [])
        lua.execute("W.text='Escape'")                          # pirate2: escape ship, the player aboard
        self.assertNotIn('arrived', lua.eval('reading(20)') or '')

    def test_a_slow_ship_under_a_working_autopilot_keeps_it(self):
        lua, g = escape_bot(speed=60)                            # 60 m/s: 120 m per two readings, under 300
        lua.eval('reading(10)')
        for t in range(20, 200, 10):
            g.W.ship_x += 120
            lua.eval('reading(%d)' % t)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001'])   # never stopped, never asked again
        self.assertEqual(calls(g, 'key:17'), [])

    def test_a_ship_held_still_under_the_autopilot_moves_on_to_boost(self):
        lua, g = escape_bot(speed=0)
        lua.eval('reading(10)')
        for t in (20, 30):
            lua.eval('reading(%d)' % t)
        self.assertIn('action=escape_boost_threats=1_way=2/2', lua.eval('reading(40)'))
        self.assertIn('autopilot_stop', calls(g, 'autopilot'))

    def test_mines_near_are_fled_from_whoever_owns_them(self):
        lua, g = escape_bot(text='Manouevre out of minefield', objtype='flyto', xenon=False, mines=True)
        self.assertIn('action=escape_away_gate_6001_60000_threats=1', lua.eval('reading(10)'))

    def test_no_threat_and_no_direction_takes_the_nearest_gate(self):
        lua, g = escape_bot(xenon=False)
        self.assertIn('action=escape_away_gate_6001_60000_threats=0', lua.eval('reading(10)'))

    def test_no_way_out_on_the_far_side_boosts_at_once(self):
        lua, g = escape_bot(gates=False)
        lua.execute('POS[7001]={0,0,30000}')                    # the station lies to the side: no way out
        row = lua.eval('reading(10)')
        self.assertIn('action=escape_boost_threats=1_way=2/2_no_way_out', row)
        self.assertEqual(calls(g, 'key'), ['key:17:1'])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_docked_it_undocks_first(self):
        lua, g = escape_bot(text='Escape from the station', docked=True)
        self.assertIn('action=escape_undock_granted', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])

    def test_a_new_objective_starts_its_ways_again(self):
        lua, g = escape_bot(gates=False)
        lua.eval('reading(10)')
        g.W.gates = True
        g.W.text = 'Escape from the station'
        self.assertIn('way=1/2', lua.eval('reading(20)'))


if __name__ == '__main__':
    unittest.main()
