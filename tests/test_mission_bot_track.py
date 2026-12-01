"""Rules track and track_band (tools/dev/native_gate_bot_track.lua). Mocked: tests/mission_bot_harness.py."""
import unittest

from mission_bot_harness import base, bot, calls


# The objective's type (the objective reader's GetActiveObjectiveType), its timer (GetMissionIDObjective2's timeout)
# and the course's component (GetActiveGuidanceMissionComponent, id W.course when it is set).
TRACK_WORLD = r'''
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDObjective2=function(m)
        return {objectiveText=W.text,curProgress=W.cur,maxProgress=W.max,numTargets=W.target==0 and 0 or 1,
                timeout=W.timer or -1}
      end
      env.GetActiveGuidanceMissionComponent=function()
        if W.course then return make_id(W.course) end
        return nil
      end
'''

# The autopilot answers no ask: Shift+A and "fly to" leave it off (the ways after it are tried).
STUCK_AUTOPILOT = r'''
      C.ToggleAutoPilot=function(c) note('toggle:'..tostring(c));return false end
      env.StartAutoPilot=function(t) note('autopilot:'..tostring(ids[t])) end
'''

# The band's sector, on the x axis: the player's ship 555 at W.ship_x, the tracked ship 777 at W.target_x (the distance
# is theirs), gate 6001 50 km behind the start (-x), gate 6002 60 km ahead (+x, towards the tracked ship), an Argon
# station 7001 20 km behind (too near to be a way away). W.gates / W.stations take them out of the sector.
BAND_WORLD = r'''
      POS={[6001]={-50000,0,0},[6002]={60000,0,0},[7001]={-20000,0,0}}
      CLASS={[6001]='gate',[6002]='gate',[7001]='station'}
      W.ship_x=0
      W.target_x=0
      W.gates=true
      W.stations=true
      C.GetObjectPositionInSector=function(id)
        local n=tonumber(id)
        if n==555 then return {x=W.ship_x,y=0,z=0} end
        if n==777 then return {x=W.target_x,y=0,z=0} end
        local p=POS[n]
        if p then return {x=p[1],y=p[2],z=p[3]} end
        return nil
      end
      C.GetDistanceBetween=function(a,b) return math.abs(W.target_x-W.ship_x) end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local kind=CLASS[tonumber(id)]
        if kind then return kind==c end
        return base_class(id,c)
      end
      env.GetContainedObjectsByOwner=function(owner,sector)
        if owner=='ownerless' and W.gates then return {make_id('6001'),make_id('6002')} end
        if owner=='argon' and W.stations then return {make_id('7001')} end
        return {}
      end
'''

TRACKSHIP = dict(maintype='generic', subtype='intelligence', objtype='find', target=378, text='Find: Tagged ship',
                 cur=0, max=0)
TRACKSHIP['class'] = 'sector'


def track_bot(extra='', **world):
    return bot(TRACK_WORLD + extra, **world)


def action(row):
    return row.split(' action=')[1].split(' ')[0]


def presses(g):
    """The throttle key presses (a tap's release, key:<id>:0, follows M.BOT_TAP ticks later)."""
    return [c for c in calls(g, 'key') if c.endswith(':1')]


class TrackGuidanceTests(unittest.TestCase):
    """A guidance that moves (GM_TrackShip's tracker points): Shift+A at once whenever the autopilot is off, a moved
    guidance stops the old flight, never a deploy."""

    def test_the_tracker_points_are_flown_by_shift_a_and_never_deployed_at(self):
        lua, g = track_bot(**TRACKSHIP)
        self.assertEqual(action(lua.eval('reading(10)')), 'track_guidance_ask_ok=true_point=0')
        self.assertEqual(action(lua.eval('reading(20)')), 'track_guidance_flying_point=0')
        lua.execute('AP=false')                                     # arrived at the old point: the next one is set
        self.assertEqual(action(lua.eval('reading(30)')), 'track_guidance_ask_ok=true_point=0')
        for t in range(40, 200, 20):
            lua.eval('reading(%d)' % t)                             # flying to the point
            lua.execute('AP=false')                                 # there: it stopped
            lua.eval('reading(%d)' % (t + 10))
        self.assertEqual(len(calls(g, 'toggle')), 10)                # asked again at once whenever it stood
        self.assertEqual(calls(g, 'autopilot:'), [])
        self.assertEqual(calls(g, 'Launch'), [])
        self.assertEqual(calls(g, 'ui:Stock'), [])
        self.assertEqual(calls(g, 'aim'), [])

    def test_a_timer_that_jumps_up_is_a_new_point_the_old_flight_stops_and_is_asked_again(self):
        lua, g = track_bot(timer=100.0, **TRACKSHIP)
        lua.eval('reading(10)')
        g.W.timer = 98.0
        self.assertEqual(action(lua.eval('reading(20)')), 'track_guidance_flying_point=0')
        g.W.timer = 160.0                                           # the next point: a later end time
        self.assertEqual(action(lua.eval('reading(30)')), 'track_guidance_moved_stop_point=1')
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])      # not in the same reading as the stop
        self.assertEqual(action(lua.eval('reading(40)')), 'track_guidance_ask_ok=true_point=1')
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])

    def test_an_autopilot_already_flying_at_the_start_is_stopped_once_then_shift_a(self):
        lua, g = track_bot(**TRACKSHIP)
        lua.execute('AP=true')                                      # another rule's flight, before the objective read
        self.assertEqual(action(lua.eval('reading(10)')), 'track_guidance_moved_stop_point=0')
        self.assertEqual(action(lua.eval('reading(20)')), 'track_guidance_ask_ok=true_point=0')
        self.assertEqual(action(lua.eval('reading(30)')), 'track_guidance_flying_point=0')
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])

    def test_shift_a_that_does_not_start_is_followed_by_the_autopilot_to_the_target(self):
        lua, g = track_bot(STUCK_AUTOPILOT, **TRACKSHIP)
        self.assertEqual(action(lua.eval('reading(10)')), 'track_guidance_ask_ok=false_point=0')
        for t in (20, 30):
            lua.eval('reading(%d)' % t)                             # the same row: none written
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertEqual(action(lua.eval('reading(40)')), 'track_target_autopilot_378_point=0')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:378'])
        self.assertEqual(len(calls(g, 'toggle')), 3)

    def test_the_detection_step_follows_the_ship_without_guns_or_scan(self):
        world = dict(TRACKSHIP, objtype='flyto', target=777, enemy=True, dist=2000.0)
        world['class'] = 'ship'
        lua, g = track_bot(**world)
        self.assertEqual(action(lua.eval('reading(10)')), 'track_ship_autopilot_777_distance=2000')
        self.assertEqual(action(lua.eval('reading(20)')), 'track_ship_following_777_distance=2000')
        lua.execute('AP=false')
        self.assertEqual(action(lua.eval('reading(30)')), 'track_ship_autopilot_777_distance=2000')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot:777'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'target') + calls(g, 'activity'), [])


    def test_gm_scans_fly_to_a_hostile_ship_is_flown_by_the_autopilot_without_fire(self):
        # GM_Scan's RML_FlyTo step: intelligence + objective flyto on the ship to scan (within 15 km)
        world = dict(maintype='generic', subtype='intelligence', objtype='flyto', target=777, enemy=True,
                     dist=20000.0, text='Fly to: Scan target', cur=0, max=0)
        world['class'] = 'ship'
        lua, g = track_bot(**world)
        self.assertEqual(action(lua.eval('reading(10)')), 'track_ship_autopilot_777_distance=20000')
        self.assertNotIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'target') + calls(g, 'activity'), [])

    def test_a_ship_autopilot_that_does_not_start_is_followed_by_shift_a(self):
        world = dict(TRACKSHIP, objtype='flyto', target=777, dist=2000.0)
        world['class'] = 'ship'
        lua, g = track_bot(STUCK_AUTOPILOT, **world)
        self.assertEqual(action(lua.eval('reading(10)')), 'track_ship_autopilot_777_distance=2000')
        for t in (20, 30):
            lua.eval('reading(%d)' % t)                             # asked again, still off
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'] * 3)
        self.assertEqual(action(lua.eval('reading(40)')), 'track_ship_guidance_ask_ok=false_777_distance=2000')
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        for t in (50, 60):
            lua.eval('reading(%d)' % t)
        self.assertEqual(action(lua.eval('reading(70)')), 'track_ship_autopilot_777_distance=2000')
        self.assertEqual(len(calls(g, 'toggle')), 3)


class TrackCourseTests(unittest.TestCase):
    """A course (maintype guidance): Shift+A for every target class until it is gone, no stop short, no guns."""

    def test_a_course_to_an_enemy_station_is_flown_by_shift_a_not_fought(self):
        world = dict(maintype='guidance', subtype='nil', target=777, enemy=True, dist=800.0, cur=0, max=0, course='777')
        world['class'] = 'station'
        lua, g = track_bot(**world)
        self.assertEqual(action(lua.eval('reading(10)')), 'track_guidance_ask_ok=true_point=0')
        self.assertEqual(action(lua.eval('reading(20)')), 'track_guidance_flying_point=0')
        self.assertNotIn('autopilot_stop', base.values(g.calls))    # rule near would have stopped it
        self.assertEqual(calls(g, 'aim') + calls(g, 'target'), [])

    def test_a_new_course_target_stops_the_old_flight(self):
        world = dict(maintype='guidance', subtype='nil', target=0, cur=0, max=0, course='777')
        lua, g = track_bot(**world)
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        g.W.course = '888'                                          # guidance_slot to another ship
        self.assertEqual(action(lua.eval('reading(30)')), 'track_guidance_moved_stop_point=1')
        self.assertEqual(action(lua.eval('reading(40)')), 'track_guidance_ask_ok=true_point=1')

    def test_a_course_object_the_autopilot_does_not_reach_is_closed_by_the_throttle_keys(self):
        world = dict(maintype='guidance', subtype='nil', target=777, dist=3000.0, cur=0, max=0)
        world['class'] = 'station'
        lua, g = track_bot(STUCK_AUTOPILOT, **world)
        for t in (10, 20, 30):
            lua.eval('reading(%d)' % t)                             # Shift+A, the distance stays
        self.assertEqual(action(lua.eval('reading(40)')), 'track_target_autopilot_777_point=0')
        for t in (50, 60):
            lua.eval('reading(%d)' % t)
        self.assertEqual(action(lua.eval('reading(70)')), 'track_throttle_accelerate_distance=3000_point=0')
        self.assertEqual(presses(g), ['key:13:1'])
        g.W.dist = 2500.0                                           # it works: the same way again
        self.assertEqual(action(lua.eval('reading(80)')), 'track_throttle_accelerate_distance=2500_point=0')
        g.W.dist = 2800.0                                           # passed it: back down
        self.assertEqual(action(lua.eval('reading(90)')), 'track_throttle_brake_distance=2800_point=0')
        self.assertEqual(presses(g)[-1], 'key:14:1')
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'] * 3)

    def throttle_way(self):
        world = dict(maintype='guidance', subtype='nil', target=777, dist=3000.0, cur=0, max=0, text='Course')
        world['class'] = 'station'
        lua, g = track_bot(STUCK_AUTOPILOT, **world)
        for t in range(10, 70, 10):
            lua.eval('reading(%d)' % t)                             # Shift+A x3, the target autopilot, two waits
        self.assertEqual(action(lua.eval('reading(70)')), 'track_throttle_accelerate_distance=3000_point=0')
        return lua, g

    def test_a_slow_throttle_approach_counts_as_moving(self):
        lua, g = self.throttle_way()
        for step, t in enumerate(range(80, 130, 10), start=1):
            g.W.dist = 3000.0 - 60.0 * step                        # 60 m a reading: slow, but nearer
            self.assertIn('track_throttle_', action(lua.eval('reading(%d)' % t)))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'] * 3)  # never back to Shift+A
        self.assertEqual(presses(g), ['key:13:1'] * 6)

    def test_a_moved_course_forgets_the_throttle_mark(self):
        lua, g = self.throttle_way()
        g.W.dist = 2800.0
        lua.eval('reading(80)')
        g.W.text = 'Course to elsewhere'                            # a new point, farther than the old mark
        g.W.dist = 3000.0
        rows = [lua.eval('reading(%d)' % t) for t in range(90, 160, 10)]
        self.assertEqual(action(rows[-1]), 'track_throttle_accelerate_distance=3000_point=1')   # no stale brake


class TrackBandTests(unittest.TestCase):
    """A track objective: farther than 12 km and nearer than 80 km, steered by the autopilot, the speed by the keys."""

    def world(self, **extra):
        world = dict(maintype='plot', subtype='plot', objtype='track', target=777, cur=0, max=0)
        world['class'] = 'ship'
        world.update(extra)
        return track_bot(BAND_WORLD, **world)

    def at(self, lua, g, t, ship_x, target_x):
        g.W.ship_x = float(ship_x)
        g.W.target_x = float(target_x)
        return lua.eval('reading(%d)' % t)

    def stopped_in_the_band(self):
        """Far: the autopilot on the ship; 28 km and closing: it ends."""
        lua, g = self.world()
        self.assertEqual(action(self.at(lua, g, 10, 0, 60000)), 'track_band_far_autopilot_distance=60000')
        self.assertEqual(action(self.at(lua, g, 20, 32000, 60000)), 'track_band_hold_stop_autopilot_distance=28000')
        self.assertFalse(lua.eval('AP'))
        return lua, g

    def test_far_the_autopilot_then_it_ends_in_the_band_and_the_keys_keep_the_distance(self):
        lua, g = self.stopped_in_the_band()
        # closing while flying towards it: faster than the tracked ship
        self.assertEqual(action(self.at(lua, g, 30, 36000, 61000)), 'track_band_closing_brake_taps=-1_distance=25000')
        self.assertEqual(action(self.at(lua, g, 40, 48000, 61000)), 'track_band_too_close_brake_taps=-2_distance=13000')
        # falling behind while flying towards it: a tap of accelerate
        self.assertEqual(action(self.at(lua, g, 50, 49000, 69000)),
                         'track_band_behind_accelerate_taps=-1_distance=20000')
        self.assertEqual(action(self.at(lua, g, 60, 50000, 70010)), 'track_band_hold_distance=20010')
        self.assertEqual(presses(g), ['key:14:1', 'key:14:1', 'key:13:1'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot_stop'])
        self.assertEqual(calls(g, 'aim:2') + calls(g, 'target'), [])

    def test_too_close_and_not_closing_brakes_then_flies_away_and_back(self):
        lua, g = self.world()
        for step, t in enumerate((10, 20, 30), start=1):            # 10 km, held steady
            self.assertEqual(action(self.at(lua, g, t, 0, 10000)),
                             'track_band_too_close_brake_taps=-%d_distance=10000' % step)
        # three readings without the distance growing: the next way, away (gate 6001 50 km behind; not the gate
        # ahead, not the station 20 km behind)
        self.assertEqual(action(self.at(lua, g, 40, 0, 10000)), 'track_band_too_close_away_gate_6001_distance=10000')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001'])
        self.assertEqual(action(self.at(lua, g, 50, -10000, 10000)),
                         'track_band_away_flying_gate_6001_distance=20000')
        self.assertEqual(action(self.at(lua, g, 60, -21000, 10000)),
                         'track_band_away_done_stop_autopilot_distance=31000')
        # coasting away past the hold distance: the autopilot turns it back to the ship
        self.assertEqual(action(self.at(lua, g, 70, -23000, 10000)), 'track_band_behind_autopilot_distance=33000')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:6001', 'autopilot_stop', 'autopilot:777'])
        self.assertEqual(presses(g), ['key:14:1'] * 3)         # never accelerate
        self.assertEqual(calls(g, 'aim:2') + calls(g, 'target'), [])

    def test_too_close_without_a_way_out_brakes_into_reverse(self):
        lua, g = self.world(gates=False, stations=False)
        rows = [self.at(lua, g, t, 0, 10000) for t in range(10, 90, 10)]
        self.assertEqual(presses(g), ['key:14:1'] * 6)
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertIn('action=track_band_too_close_reverse_taps=-6_distance=10000', [r for r in rows if r][-1])

    def test_receding_after_passing_the_ship_turns_back_by_the_autopilot_not_the_throttle(self):
        lua, g = self.stopped_in_the_band()
        self.at(lua, g, 30, 40000, 60000)                           # 20 km, closing: one brake tap
        # passed it: 22 km, flying away from it
        self.assertEqual(action(self.at(lua, g, 40, 84000, 62000)),
                         'track_band_behind_away_heading_autopilot_distance=22000')
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:777')
        # the autopilot turns it: still growing, it flies on; falling again inside the hold distance, it ends
        self.assertEqual(action(self.at(lua, g, 50, 86000, 62500)), 'track_band_catching_up_distance=23500')
        self.assertEqual(action(self.at(lua, g, 60, 85000, 63000)), 'track_band_hold_stop_autopilot_distance=22000')
        self.assertNotIn('key:13:1', presses(g))

    def test_taps_that_do_not_hold_the_distance_give_way_to_the_autopilot(self):
        lua, g = self.stopped_in_the_band()
        for step, t in enumerate((30, 40, 50), start=1):            # flying towards it, it gets away 100 m a reading
            self.assertEqual(action(self.at(lua, g, t, 32000 + 1000 * step, 60000 + 1100 * step)),
                             'track_band_behind_accelerate_taps=%d_distance=%d' % (step, 28000 + 100 * step))
        self.assertEqual(action(self.at(lua, g, 60, 36000, 64400)),
                         'track_band_behind_still_receding_autopilot_distance=28400')
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:777')

    def test_another_sector_is_far(self):
        lua, g = self.world(sector='s2')
        self.assertEqual(action(self.at(lua, g, 10, 0, 10)), 'track_band_far_autopilot_distance=-1')
        self.assertEqual(action(self.at(lua, g, 20, 0, 10)), 'track_band_far_following_distance=-1')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])


class TrackLeavesOthersAloneTests(unittest.TestCase):
    """The cases the track rules must not take."""

    def test_an_intelligence_place_that_is_no_find_is_left_to_the_deploy_rule(self):
        # GM_AchieveCoverage: the deploy stays. Its guidance flight is the deploy rule's own now
        # (native_gate_bot_deploy.lua, 95, the coverage it plays), no longer the built-in place rule's
        world = dict(TRACKSHIP, objtype='achieve_coverage')
        lua, g = track_bot(**world)
        row = lua.eval('reading(10)')
        self.assertIn('action=deploy_coverage_guidance_autopilot', row)
        self.assertNotIn('action=track', row)

    def test_without_an_objective_type_the_built_ins_answer(self):
        world = dict(TRACKSHIP, objtype=None)
        lua, g = track_bot(**world)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_scan_objective_on_a_ship_is_left_to_the_scan_rule(self):
        world = dict(subtype='intelligence', objtype='scan', target=777, dist=600.0)
        world['class'] = 'ship'
        lua, g = track_bot(**world)
        self.assertIn('action=scan', lua.eval('reading(10)'))

    def test_a_find_mission_and_a_fight_are_not_tracked(self):
        # GM_FindObject: not this rule's. Its area search is rule search's (native_gate_bot_search.lua, 95, the
        # backlog's search), which flies the guidance first, no longer the built-in place rule's
        lua, g = track_bot(**dict(TRACKSHIP, subtype='find'))
        row = lua.eval('reading(10)')
        self.assertIn('action=search_no_position_guidance_autopilot', row)
        self.assertNotIn('action=track', row)
        world = dict(subtype='destroy', objtype='flyto', target=777, dist=800.0)
        world['class'] = 'ship'
        lua, g = track_bot(**world)
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')

    def test_the_rules_stand_between_hunt_and_place(self):
        lua, g = track_bot()
        names = [rule.name for rule in lua.eval('X4LAN_MISSION_BOT.ordered()').values()]
        self.assertLess(names.index('hunt'), names.index('track'))
        self.assertLess(names.index('track'), names.index('track_band'))
        self.assertLess(names.index('track_band'), names.index('place'))


if __name__ == '__main__':
    unittest.main()
