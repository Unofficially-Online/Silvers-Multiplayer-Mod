"""Rule search (tools/dev/native_gate_bot_search.lua). Mocked: tests/mission_bot_harness.py (one reading every 10 ticks).
None of it is evidence of the game's behaviour: the order of the calls and the rows only."""
import unittest

from mission_bot_harness import base, bot, calls


# The player's ship 555 at POS[555] (x, z in the sector's frame); objects of its sector by owner in OWNED, their class
# in CLASS, hostile ones in HOSTILE, ones the player does not know in UNKNOWN, stations of any owner in STATIONS. By
# default (argon): station 601 straight ahead (+z, bearing 0), ship 602 to the right (+x, bearing 90), station 603
# hostile behind, station 604 near the start. The scan mode is an activity that the mode key (input action 0x131 = 305)
# switches when W.mode_works; the trigger is the gate's missile hold, taken when W.hold_ok. STATE is the bot's own
# table (ctx.state), kept by a reader of the test's own.
SEARCH_WORLD = r'''
      POS={[555]={0,0},[601]={0,20000},[602]={20000,0},[603]={0,-20000},[604]={500,500}}
      CLASS={[601]='station',[602]='ship',[603]='station',[604]='station'}
      HOSTILE={[603]=true}
      UNKNOWN={}
      OWNED={argon={601,602,603,604}}
      STATIONS={}
      MODE=false
      local base_inject=gate.pilot_stock_inject
      gate.pilot_stock_inject=function(kind,id,value)
        if kind=='action' and id==0x131 and W.mode_works then MODE=not MODE end
        return base_inject(kind,id,value)
      end
      gate.ui_replay_missile_hold=function(on) note('hold:'..on);return W.hold_ok and 1 or 0 end
      env.GetPlayerActivity=function() return MODE and 'scan_longrange' or 'none' end
      C.CanPerformLongRangeScan=function() return W.can_scan end
      C.GetActiveObjectiveType=function() return W.objtype end
      C.IsKnownToPlayer=function(id) return not UNKNOWN[tonumber(id)] end
      C.GetObjectPositionInSector=function(id)
        local p=POS[tonumber(id)]
        if not p then return nil end
        return {x=p[1],y=0,z=p[2]}
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if CLASS[n] then return c==CLASS[n] end
        if n==555 and c=='spacesuit' then return W.suit==true end
        return base_class(id,c)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='isenemy' then return HOSTILE[tonumber(ids[id])]==true end
        return base_data(id,a,b)
      end
      local function list_of(numbers)
        local out={}
        for i,n in ipairs(numbers or {}) do out[i]=make_id(tostring(n)) end
        return out
      end
      env.GetContainedObjectsByOwner=function(faction,sector) return list_of(OWNED[faction]) end
      env.GetContainedStations=function(sector,all) return list_of(STATIONS) end
      X4LAN_MISSION_BOT.reader{name='peek',order=1,read=function(ctx) STATE=ctx.state end}
      -- every tick from `first` to `last`: the rows, in order
      function run(first,last)
        local rows={}
        for t=first,last do
          local row=B.step(t)
          if row then rows[#rows+1]=row end
        end
        return rows
      end
'''

FIND = dict(target=0, subtype='find', max=2, objtype='find', can_scan=True, hold_ok=True, mode_works=True)
# a pulse's ticks: the mode key at 1, the trigger at 60, its release at 123, the key again at 273
PULSE_TICKS = 60 + 63 + 150
CADET = r'''
      env.ReadText=function(page,id) if page==30284 and id==1015 then return 'Search for the signal' end;return '?' end
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=2,numBriefingObjectives=3} end
      C.GetMissionObjectiveStep3=function(m,i) return {actiontext=W.action} end
'''
CADET_WORLD = dict(objtype='custom', subtype='plot', maintype='plot', max=0, action='Search for the signal')


def search_bot(extra='', **world):
    settings = dict(FIND)
    settings.update(world)
    return bot(SEARCH_WORLD + extra, **settings)


def rows_of(lua, first, last):
    return list(lua.eval('run(%d,%d)' % (first, last)).values())


def arrive(lua):
    """The guidance flight from (0, 0) to (0, -50000) (heading 180) and its arrival at tick 30: the sweep starts with
    the pulse ahead (ticks 31 to 303)."""
    lua.eval('reading(10)')
    lua.execute('POS[555]={0,-50000};AP=true')
    lua.eval('reading(20)')
    lua.execute('AP=false')
    return lua.eval('reading(30)')


def run_until(lua, first, text, limit=3000):
    """Every tick from `first` until a row says `text`: that tick."""
    for tick in range(first, first + limit):
        row = lua.eval('reading(%d)' % tick)
        if row and text in row:
            return tick
    raise AssertionError('no row with ' + text)


def keys_and_holds(g):
    return calls(g, 'key') + calls(g, 'hold')


class SearchTravelTests(unittest.TestCase):
    """The guidance flight to the search area and the pulse on the way in."""

    def test_the_guidance_autopilot_flies_to_the_area_and_is_asked_again_when_the_ship_did_not_move(self):
        lua, g = search_bot()
        self.assertIn('action=search_guidance_try=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        lua.execute('AP=false')                                       # X4 had no guidance yet (live 23 Nov)
        self.assertIn('action=search_guidance_try=2', lua.eval('reading(20)'))
        lua.execute('POS[555]={0,-40000};AP=true')
        self.assertIn('action=search_travel_moved=40000', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])
        self.assertEqual(calls(g, 'ui:Stock'), [])                    # no deployables: the place rule did not answer
        self.assertEqual(calls(g, 'Launch'), [])

    def test_on_the_cadets_custom_step_a_pulse_goes_out_inbound_before_the_arrival(self):
        lua, g = search_bot(CADET, **CADET_WORLD)
        rows = [lua.eval('reading(10)')]
        lua.execute('POS[555]={0,-20000}')                            # the guidance flight: heading 180
        rows.append(lua.eval('reading(20)'))
        lua.execute('POS[555]={0,-40000}')                            # the same heading again: facing the centre
        rows.append(lua.eval('reading(30)'))
        self.assertIn('action=search_lrs_pulse_inbound_pulses=0', rows[-1])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot_stop'])   # the travel stopped for the scan mode
        rows += rows_of(lua, 31, 310)
        self.assertIn('action=search_resume_search_guidance_try=1_last=sent', rows[-1])
        self.assertEqual(keys_and_holds(g), ['key:305:0', 'key:305:0', 'hold:1', 'hold:0'])
        lua.execute('POS[555]={0,-50000}')
        rows.append(lua.eval('reading(320)'))
        self.assertIn('action=search_travel_moved=50000', rows[-1])   # one inbound pulse a flight
        lua.execute('AP=false')
        rows.append(lua.eval('reading(330)'))
        actions = [row.split(' action=')[1] for row in rows if row]
        pulse = [i for i, action in enumerate(actions) if action.startswith('search_lrs_pulse_inbound')]
        arrived = [i for i, action in enumerate(actions) if action.startswith('search_sweep_arrived')]
        self.assertEqual(len(pulse), 1)
        self.assertEqual(len(arrived), 1)
        self.assertLess(pulse[0], arrived[0])

    def test_no_inbound_pulse_in_a_sector_on_the_way_and_a_new_sector_forgets_the_old_places(self):
        lua, g = search_bot(target=950)
        lua.execute("W.class='sector'")                               # the search area is sector 950; the ship is in s1
        lua.eval('reading(10)')
        lua.execute('POS[555]={0,-20000}')
        lua.eval('reading(20)')
        lua.execute('POS[555]={0,-40000}')
        self.assertIn('action=search_travel_moved=40000', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'hold'), [])
        lua.execute("W.own_sector=make_id('950');POS[555]={0,60000};AP=false")   # through a gate, then it ended
        row = lua.eval('reading(40)')
        self.assertIn('action=search_sector_changed_search_guidance_try=1', row)   # not an arrival 100 km away
        lua.execute('POS[555]={0,40000}')
        lua.eval('reading(50)')
        lua.execute('POS[555]={0,20000}')
        self.assertIn('action=search_lrs_pulse_inbound', lua.eval('reading(60)'))


class SearchSweepTests(unittest.TestCase):
    """The sweep at the centre: ahead first, then a marker in each other direction."""

    def test_arrived_it_pulses_ahead_then_turns_to_each_marker_and_pulses_there(self):
        lua, g = search_bot()
        lua.execute('POS[602]={20000,-50000}')                       # the ship to the right of the arrival place
        row = arrive(lua)
        self.assertIn('action=search_sweep_arrived_directions=3_search_lrs_pulse_dir=1/3_ahead_pulses=0', row)
        self.assertEqual(calls(g, 'autopilot'), [])                   # no turn for the pulse ahead
        rows = rows_of(lua, 31, 310)
        self.assertEqual(len(rows), 1)                                # no reading while the pulse runs
        self.assertIn('action=search_aim_dir=2/3_id=601_last=sent', rows[0])
        self.assertEqual(keys_and_holds(g), ['key:305:0', 'key:305:0', 'hold:1', 'hold:0'])
        self.assertEqual(lua.eval('MODE'), False)                     # the mode left again
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:601'])
        lua.execute('POS[555]={0,-49500}')                            # it flew straight at 601
        row = lua.eval('reading(320)')
        self.assertIn('action=search_lrs_pulse_dir=2/3_aligned_pulses=1', row)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot_stop')
        rows = rows_of(lua, 321, 600)
        self.assertIn('action=search_aim_dir=3/3_id=602_last=sent', rows[0])
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:602')

    def test_the_trigger_is_held_for_a_full_charge_and_released_tick_exact(self):
        lua, g = search_bot()
        arrive(lua)
        held = {}
        for t in range(31, 31 + PULSE_TICKS):
            before = len(calls(g, 'hold'))
            lua.eval('reading(%d)' % t)
            if len(calls(g, 'hold')) > before:
                held[calls(g, 'hold')[-1]] = t
        self.assertEqual(held['hold:0'] - held['hold:1'], 63)        # 2.1 s at 30 ticks a second
        self.assertEqual(held['hold:1'] - 31, 59)                     # the mode's key 2 s before

    def test_markers_are_any_known_object_but_legs_only_safe_ones(self):
        lua, g = search_bot()
        # from the centre (0,-50000), heading 180: 603 hostile at 60 degrees right of the heading, xenon station 606
        # (listed by GetContainedStations only) at 120, 601 behind (180), gate 605 at 270; at 240 only a station the
        # player does not know (607) and a lockbox (608)
        lua.execute('''
          POS[603]={-17320,-60000};POS[605]={60000,-50000};POS[606]={-25981,-35000}
          POS[607]={17320,-40000};POS[608]={34641,-30000}
          CLASS[605]='gate';CLASS[606]='station';CLASS[607]='station';CLASS[608]='lockbox'
          HOSTILE[606]=true;UNKNOWN[607]=true
          OWNED.ownerless={605,608};OWNED.argon={601,603,607};STATIONS={606}''')
        self.assertIn('action=search_sweep_arrived_directions=5_', arrive(lua))
        markers = lua.eval("(function() local out={};for i,d in ipairs(STATE.search.directions) do "
                           "out[i]=d.ahead and 'ahead' or d.digits end;return table.concat(out,',') end)()")
        self.assertEqual(markers, 'ahead,603,606,601,605')
        legs = lua.eval("(function() local out={};for i,d in ipairs(STATE.search.leg_directions) do "
                        "out[i]=d.digits..(d.far_only and '*' or '') end;return table.concat(out,',') end)()")
        self.assertEqual(legs, '601,605*,603*,606*')                  # *: only when far beyond the leg's end

    def test_a_ship_not_yet_facing_its_marker_gets_some_readings_then_the_pulse_goes_out_anyway(self):
        lua, g = search_bot()
        arrive(lua)
        rows_of(lua, 31, 310)                                         # the pulse ahead; the aim at 601
        lua.execute('POS[555]={600,-50000}')                         # sliding sideways: not facing 601
        self.assertIn('action=search_aim_turning_dir=2/2', lua.eval('reading(320)'))
        lua.execute('POS[555]={1200,-50000}')
        lua.eval('reading(330)')
        lua.execute('POS[555]={1800,-50000}')
        self.assertIn('action=search_lrs_pulse_dir=2/2_aim_timeout', lua.eval('reading(340)'))


class SearchPatternTests(unittest.TestCase):
    """The legs of the search pattern and the rounds without any direction: later pulses."""

    def sweep_done(self, lua):
        """Arrived (one leg direction: 601), the pulse ahead and the aligned one at 601, the sweep's end at 600."""
        arrive(lua)
        rows_of(lua, 31, 310)
        lua.execute('POS[555]={0,-49500}')
        lua.eval('reading(320)')
        return rows_of(lua, 321, 600)

    def test_with_one_leg_direction_the_leg_end_pulses_ahead_along_the_leg(self):
        lua, g = search_bot()
        self.assertIn('action=search_sweep_done_pulses=2_last=sent', self.sweep_done(lua)[0])
        self.assertIn('action=search_guidance_try=1', lua.eval('reading(610)'))   # a narrowed sphere moved it
        lua.execute('AP=false')                                       # it had not: the autopilot ends where it is
        self.assertIn('action=search_guidance_try=2', lua.eval('reading(620)'))
        lua.execute('AP=false')
        self.assertIn('action=search_leg=1_guidance_still_id=601_length=15000', lua.eval('reading(630)'))
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:601')
        lua.execute('POS[555]={0,-34500}')
        row = lua.eval('reading(640)')
        self.assertIn('action=search_sweep_leg_end_travelled=15000_directions=2_search_lrs_pulse_dir=1/2_ahead_pulses=2',
                      row)
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot_stop')  # the leg's autopilot ended for the pulse
        rows_of(lua, 641, 920)
        self.assertEqual(len(calls(g, 'hold')), 6)                    # three pulses sent

    def test_back_at_the_centre_the_next_leg_flies_at_a_gate_far_beyond_its_end(self):
        lua, g = search_bot()
        # gate 605 60 km behind the arrival heading (in the slot of the pulse ahead: no marker), a leg direction only
        # because it lies more than the leg and M.BOT_SEARCH_LEG_MARGIN away
        lua.execute("POS[605]={0,-110000};CLASS[605]='gate';OWNED.ownerless={605}")
        self.sweep_done(lua)
        lua.eval('reading(610)')
        lua.execute('AP=false')
        lua.eval('reading(620)')
        lua.execute('AP=false')
        self.assertIn('action=search_leg=1_guidance_still_id=601_length=15000', lua.eval('reading(630)'))
        lua.execute('POS[555]={0,-34500}')
        lua.eval('reading(640)')                                      # the leg's end: a sweep there
        done = run_until(lua, 641, 'search_sweep_done')
        self.assertIn('action=search_guidance_try=1', lua.eval('reading(%d)' % (done + 10)))
        lua.execute('POS[555]={0,-49800};AP=false')                   # flown back to the centre
        self.assertIn('action=search_leg=2_back_id=605_length=15000', lua.eval('reading(%d)' % (done + 20)))

    def test_a_gate_near_the_centre_gives_no_leg(self):
        lua, g = search_bot()
        lua.execute("POS[605]={0,-80000};CLASS[605]='gate';OWNED.ownerless={605}")   # 30 km: too near for a leg of 15 km
        self.sweep_done(lua)
        lua.eval('reading(610)')
        lua.execute('AP=false')
        lua.eval('reading(620)')
        lua.execute('AP=false')
        lua.eval('reading(630)')
        lua.execute('POS[555]={0,-34500}')
        lua.eval('reading(640)')
        done = run_until(lua, 641, 'search_sweep_done')
        lua.eval('reading(%d)' % (done + 10))
        lua.execute('POS[555]={0,-49800};AP=false')
        self.assertIn('action=search_leg=2_back_id=601_length=15000', lua.eval('reading(%d)' % (done + 20)))
        autopilot = calls(g, 'autopilot')
        turns = [i for i, call in enumerate(autopilot) if call == 'autopilot:605']
        self.assertEqual(len(turns), 1)                               # the gate was a marker for one turn only,
        self.assertEqual(autopilot[turns[0] + 1], 'autopilot_stop')   # stopped for its pulse, never a leg

    def test_with_no_direction_at_all_it_pulses_ahead_again_each_round(self):
        lua, g = search_bot('OWNED={}')
        row = arrive(lua)
        self.assertIn('action=search_sweep_arrived_directions=1_search_lrs_pulse_dir=1/1_ahead_pulses=0', row)
        rows = rows_of(lua, 31, 310)
        self.assertIn('action=search_sweep_done_pulses=1_last=sent', rows[0])
        lua.eval('reading(320)')
        lua.execute('AP=false')
        lua.eval('reading(330)')
        lua.execute('AP=false')
        self.assertIn('action=search_no_leg_direction_guidance_still', lua.eval('reading(340)'))
        for t in range(350, 400, 10):
            self.assertIn('action=search_idle_', lua.eval('reading(%d)' % t))
        row = lua.eval('reading(400)')
        self.assertIn('action=search_sweep_idle_directions=1_search_lrs_pulse_dir=1/1_ahead_pulses=1', row)
        rows_of(lua, 401, 680)
        self.assertEqual(calls(g, 'hold'), ['hold:1', 'hold:0', 'hold:1', 'hold:0'])

    def test_without_a_known_heading_and_markers_it_pulses_ahead_once(self):
        lua, g = search_bot('OWNED={}')
        lua.eval('reading(10)')
        lua.execute('AP=false')
        lua.eval('reading(20)')
        lua.execute('AP=false')
        self.assertIn('action=search_sweep_here_directions=1_search_lrs_pulse_dir=1/1_ahead', lua.eval('reading(30)'))


class SearchFeedbackTests(unittest.TestCase):
    """X4 refusing the pulse: the reasons, the slot given back, flight alone for a while, then the pulses again."""

    def test_x4_refusing_the_scan_mode_twice_ends_the_pulses_for_a_while(self):
        lua, g = search_bot(mode_works=False)
        arrive(lua)
        rows = rows_of(lua, 31, 100)                                  # the mode was not on at the trigger's tick
        self.assertIn('action=search_aim_dir=2/2_id=601_last=mode_refused', rows[0])
        lua.execute('POS[555]={0,-49500}')
        self.assertIn('search_lrs_pulse_dir=2/2', lua.eval('reading(110)'))
        rows = rows_of(lua, 111, 180)
        self.assertIn('action=search_sweep_skipped_lrs_off_last=mode_refused', rows[0])
        self.assertEqual(calls(g, 'hold'), [])                        # no trigger without the mode
        self.assertEqual(calls(g, 'key'), ['key:305:0', 'key:305:0'])  # the key once a pulse, not pressed back on
        rows_of(lua, 181, 400)
        self.assertTrue(lua.eval('STATE.search.lrs_off'))
        lua.eval('reading(410)')                                      # 30 readings later: the pulses again
        self.assertFalse(lua.eval('STATE.search.lrs_off'))

    def test_x4_that_cannot_scan_at_the_trigger_leaves_the_mode_and_says_so(self):
        lua, g = search_bot(can_scan=False)
        arrive(lua)
        rows = rows_of(lua, 31, 100)
        self.assertIn('action=search_aim_dir=2/2_id=601_last=cannot_scan', rows[0])
        self.assertEqual(keys_and_holds(g), ['key:305:0', 'key:305:0'])   # the mode on, and left again at once
        self.assertEqual(lua.eval('MODE'), False)
        self.assertEqual(lua.eval('STATE.search.lrs_fails'), 1)

    def test_a_momentary_cannot_scan_before_the_trigger_does_not_count(self):
        lua, g = search_bot(can_scan=False)                          # the travel drive still winding down
        arrive(lua)
        rows_of(lua, 31, 50)
        lua.execute('W.can_scan=true')
        rows = rows_of(lua, 51, 310)
        self.assertIn('last=sent', rows[0])
        self.assertEqual(lua.eval('STATE.search.lrs_fails'), 0)

    def test_a_refused_trigger_presses_the_key_back_and_gives_the_slot_back(self):
        lua, g = search_bot(hold_ok=False)
        arrive(lua)
        rows = rows_of(lua, 31, 95)                                   # refused at tick 90, read at once
        self.assertEqual(keys_and_holds(g), ['key:305:0', 'key:305:0', 'hold:1'])
        self.assertEqual(lua.eval('MODE'), False)
        self.assertIsNone(lua.eval('STATE.docker'))                  # the per-tick slot is free again
        self.assertIn('action=search_aim_dir=2/2_id=601_last=hold_refused', rows[0])

    def test_an_unreadable_activity_presses_no_key_and_holds_no_trigger(self):
        lua, g = search_bot("env.GetPlayerActivity=function() error('unreadable') end")
        arrive(lua)
        rows = rows_of(lua, 31, 40)
        self.assertIn('action=search_aim_dir=2/2_id=601_last=mode_unknown', rows[0])
        self.assertEqual(keys_and_holds(g), [])
        self.assertIsNone(lua.eval('STATE.docker'))

    def test_docked_it_undocks_first(self):
        lua, g = search_bot(docked=True)
        # docked, rule undock_place (native_gate_bot_dock.lua, 82, the backlog's undock_rule) leaves the dock for
        # every place objective before the rules of their own; this rule's own undock stays for a dock it keeps
        self.assertIn('action=undock_granted_try=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])


class SearchNotTakenTests(unittest.TestCase):
    """The cases the search must leave to the other rules."""

    def test_a_find_that_wants_a_resource_is_left_to_the_place_rule(self):
        lua, g = search_bot()
        lua.execute("W.refs={{'wares','ore'}}")                       # GM_Find_Resources: the ore to find
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_fight_objective_without_a_target_is_left_to_the_hunt_and_the_guidance(self):
        lua, g = search_bot(subtype='destroy', objtype='destroy')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_known_objective_type_that_is_no_search_is_not_taken_by_the_find_word(self):
        lua, g = search_bot(objtype='flyto')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_custom_objective_with_another_text_is_not_taken(self):
        lua, g = search_bot(objtype='custom', subtype='plot', maintype='plot')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_deploy_mission_is_not_taken(self):
        lua, g = search_bot(objtype='', subtype='drop')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_a_track_ship_find_is_left_to_its_own_behaviour(self):
        lua, g = search_bot(subtype='intelligence')                   # GM_TrackShip: objective.find, intelligence
        self.assertNotIn('action=search', lua.eval('reading(10)'))

    def test_a_player_in_a_spacesuit_is_not_taken(self):
        lua, g = search_bot(suit=True)
        row = lua.eval('reading(10)')
        self.assertNotIn('action=search', row)
        self.assertEqual(calls(g, 'key'), [])

    def test_the_found_object_is_the_other_rules_target(self):
        lua, g = search_bot(target=777, dist=9000.0, objtype='unlock')
        lua.execute("W.class='lockbox'")
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_without_an_objective_type_the_find_word_alone_is_left_to_the_deployables(self):
        lua, g = search_bot(objtype=None)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
