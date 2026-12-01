"""Rule hold (tools/dev/native_gate_bot_hold.lua). Mocked: tests/mission_bot_harness.py (the order of the calls and
the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# The objective's type (the objective reader's GetActiveObjectiveType), its countdown (MissionObjective2.timeout), the
# ship's own sector by ID (W.here: digits; the target is 777), its hull and shield, and a hostile ship 4242 in the
# sector at W.d_enemy metres (W.xenon: present).
HOLD_WORLD = r'''
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDObjective2=function(m)
        return {objectiveText=W.text,curProgress=W.cur,maxProgress=W.max,numTargets=W.target==0 and 0 or 1,
          timeout=W.timeout or -1}
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==4242 then return c=='ship' end
        return base_class(id,c)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        if tonumber(b)==4242 then return W.d_enemy or 99999.0 end
        return base_distance(a,b)
      end
      -- one Lua ID per sector, so that the ship's and a target's sector read alike when they are in one sector (the
      -- targeting reader compares them by ID; a fresh ID at each read would put every target in another sector)
      SECTOR_IDS={}
      local function sector_id(digits)
        SECTOR_IDS[digits]=SECTOR_IDS[digits] or make_id(digits)
        return SECTOR_IDS[digits]
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if ids[id]=='555' and a=='sectorid' then return sector_id(W.here or '777') end
        if ids[id]=='777' and a=='sectorid' and W.class~='sector' then
          return sector_id(W.sector==W.own_sector and (W.here or '777') or W.sector)
        end
        if ids[id]=='555' and a=='hullpercent' then return W.hull end
        if ids[id]=='555' and a=='shieldpercent' then return W.shield end
        if a=='isenemy' then return ids[id]=='4242' end
        return base_data(id,a,b)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        if faction=='xenon' and W.xenon then return {make_id('4242')} end
        return {}
      end
'''

PATROL_SECTOR = dict(objtype='patrol', subtype='patrol', class_='sector', text='Patrol: Sacred Relic', cur=0, max=0)


def hold_bot(**world):
    world = dict(world)
    if 'class_' in world:
        world['class'] = world.pop('class_')
    return bot(HOLD_WORLD, **world)


def row_of(lua, tick):
    return lua.eval('reading(%d)' % tick) or ''


def counting_down(lua, g, ticks, start, fall=10.0):
    """Readings at ticks while the countdown (MissionObjective2.timeout) falls by fall seconds per reading."""
    rows = []
    for index, tick in enumerate(ticks):
        g.W.timeout = start - fall * index
        rows.append(row_of(lua, tick))
    return rows


class HoldPlaceTests(unittest.TestCase):
    """A patrol (or a defend) of a sector: the guidance there, then stay; the guidance again only when drifting out."""

    def test_outside_the_sector_the_guidance_flies_there_once(self):
        lua, g = hold_bot(here='888', **PATROL_SECTOR)
        self.assertIn('action=hold_patrol_return_guidance_no_timer', row_of(lua, 10))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        self.assertIn('action=hold_patrol_return_flying', row_of(lua, 20))     # it flies: not asked again
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_inside_with_the_countdown_running_it_stays_and_asks_nothing(self):
        lua, g = hold_bot(**PATROL_SECTOR)
        # the guidance flight would ask again every 6 readings
        rows = counting_down(lua, g, range(10, 200, 10), start=1150.0)
        self.assertIn('action=hold_patrol_stay_timeout=1150', rows[0])   # one value: not yet a countdown
        self.assertIn('action=hold_patrol_stay_left=19m', rows[1])       # fallen: it runs
        self.assertEqual(calls(g, 'toggle'), [])
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_its_own_guidance_flight_finishes_inside_and_then_it_stays(self):
        lua, g = hold_bot(here='888', timeout=1210.0, **PATROL_SECTOR)
        row_of(lua, 10)                                         # outside: the guidance (the autopilot flies)
        g.W.here = '777'
        self.assertIn('action=hold_patrol_arriving', row_of(lua, 20))
        self.assertEqual(calls(g, 'autopilot_stop'), [])
        lua.execute('AP=false')                                 # arrived: the autopilot ended by itself
        g.W.timeout = 1200.0
        self.assertIn('action=hold_patrol_stay_left=20m', row_of(lua, 30))

    def test_drifting_out_asks_the_guidance_again_and_again_while_it_stands_outside(self):
        lua, g = hold_bot(timeout=910.0, **PATROL_SECTOR)
        row_of(lua, 10)
        g.W.here = '888'                                        # a chase carried the ship into the next sector
        g.W.timeout = 900.0
        self.assertIn('action=hold_patrol_return_guidance_left=15m', row_of(lua, 20))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        lua.execute('AP=false')                                 # the autopilot stopped short
        for tick in range(30, 90, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])

    def test_without_a_countdown_it_asks_the_guidance_again_a_few_times_then_stays(self):
        lua, g = hold_bot(timeout=0.0, **PATROL_SECTOR)
        rows = []
        for tick in range(10, 400, 10):
            rows.append(row_of(lua, tick))
            lua.execute('AP=false')
        self.assertTrue(any('action=hold_patrol_closer_guidance_try=1' in r for r in rows))
        self.assertTrue(any('action=hold_patrol_closer_guidance_try=2' in r for r in rows))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])  # M.BOT_HOLD_CLOSER_TRIES, no more

    def test_a_value_that_does_not_fall_is_no_countdown_and_the_closer_guidance_is_tried(self):
        lua, g = hold_bot(timeout=1200.0, **PATROL_SECTOR)   # an absolute time or a constant, not seconds left
        rows = []
        for tick in range(10, 400, 10):
            rows.append(row_of(lua, tick))
            lua.execute('AP=false')
        self.assertIn('action=hold_patrol_stay_timeout=1200', rows[0])
        self.assertFalse(any('left=' in r for r in rows))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])

    def test_the_countdown_once_seen_needs_no_further_guidance(self):
        lua, g = hold_bot(**PATROL_SECTOR)
        counting_down(lua, g, (10, 20), start=600.0)
        g.W.timeout = 0.0                                       # the timer stands while enemies are near
        for tick in range(20, 200, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'toggle'), [])

    def test_an_autopilot_it_did_not_ask_for_ends_inside_the_sector(self):
        lua, g = hold_bot(timeout=600.0, **PATROL_SECTOR)
        lua.execute('AP=true')                                  # an approach to an enemy that has left the range
        self.assertIn('action=hold_patrol_stop_autopilot', row_of(lua, 10))
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])

    def test_throttle_taps_left_by_a_fight_are_braked(self):
        lua, g = hold_bot(timeout=600.0, **PATROL_SECTOR)
        # the fight's close-in left two accelerate taps in the bot's state (a probe rule sets them once)
        lua.execute("X4LAN_MISSION_BOT.rule{name='zz_taps',order=1,when=function(ctx) if not ctx.state.zz then "
                    "ctx.state.zz=true;ctx.state.taps=2 end;return false end,act=function(ctx) return '' end}")
        self.assertIn('action=hold_patrol_brake_taps=1', row_of(lua, 10))
        self.assertEqual(calls(g, 'key'), ['key:14:1'])

    def test_a_defend_of_a_sector_is_held(self):
        lua, g = hold_bot(here='888', objtype='defend', subtype='crisis', class_='sector', text='Defend', max=0)
        self.assertIn('action=hold_defend_return_guidance', row_of(lua, 10))

    def test_outside_an_autopilot_it_did_not_ask_for_ends_before_the_guidance_toggle(self):
        lua, g = hold_bot(here='888', **PATROL_SECTOR)
        lua.execute('AP=true')                                  # an approach chased a patrol enemy out of the sector
        self.assertIn('action=hold_patrol_return_stop_autopilot', row_of(lua, 10))
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])
        self.assertEqual(calls(g, 'toggle'), [])                # Shift+A would only have turned that autopilot off
        self.assertIn('action=hold_patrol_return_guidance', row_of(lua, 20))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_without_an_objective_type_the_patrol_word_counts(self):
        lua, g = hold_bot(timeout=600.0, **dict(PATROL_SECTOR, objtype=None))
        self.assertIn('action=hold_patrol_stay', row_of(lua, 10))


class HoldStationTests(unittest.TestCase):
    """A patrol of a station (GM_Patrol 1 and 2: a 30 km radius): the autopilot in, then stay."""

    STATION = dict(objtype='patrol', subtype='patrol', class_='station', text='Patrol: Station', max=0)

    def test_far_the_autopilot_flies_in_and_near_it_ends_and_the_ship_stays(self):
        lua, g = hold_bot(dist=40000.0, **self.STATION)
        self.assertIn('action=hold_patrol_return_autopilot', row_of(lua, 10))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        g.W.dist = 12000.0
        self.assertIn('action=hold_patrol_closing', row_of(lua, 20))
        g.W.dist = 5000.0
        self.assertIn('action=hold_patrol_stop_autopilot', row_of(lua, 30))
        self.assertIn('action=hold_patrol_stay', row_of(lua, 40))
        g.W.dist = 11000.0                                      # drifted, still inside the patrol radius: stays
        for tick in range(50, 120, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot_stop'])

    def test_beyond_the_hold_range_it_flies_back(self):
        lua, g = hold_bot(dist=5000.0, **self.STATION)
        row_of(lua, 10)
        g.W.dist = 25000.0
        self.assertIn('action=hold_patrol_return_autopilot', row_of(lua, 20))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_docked_patrol_is_left_to_the_other_rules(self):
        lua, g = hold_bot(dist=500.0, docked=True, **self.STATION)
        self.assertNotIn('action=hold', row_of(lua, 10))


class HoldWaitTests(unittest.TestCase):
    """A wait or await: the ship stays where it is, docked stays docked, the person waited for is not talked to. A
    passenger mission's wait (type word transport) is rule passenger's (native_gate_bot_passenger.lua, 94, before this
    rule at 98: its ship menu and its talks come during such waits); those tests pin the passenger's hold there and this
    rule's answer for the same wait in a mission that carries no passengers."""

    def test_waiting_docked_for_a_passenger_neither_talks_nor_undocks(self):
        lua, g = hold_bot(objtype='wait', subtype='transport', class_='npc', dist=40.0, docked=True,
                          text='Wait for him to disembark', max=0, timeout=300.0)
        self.assertIn('action=passenger_hold_wait', row_of(lua, 10))
        for tick in range(20, 100, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'talk'), [])
        self.assertEqual(calls(g, 'undock'), [])
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertEqual(calls(g, 'toggle'), [])
        lua, g = hold_bot(objtype='wait', subtype='plot', class_='npc', dist=40.0, docked=True,
                          text='Wait for him to disembark', max=0, timeout=300.0)
        self.assertIn('action=hold_wait_stay_docked_timeout=300', row_of(lua, 10))
        for tick in range(20, 100, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'talk'), [])
        self.assertEqual(calls(g, 'undock'), [])

    def test_waiting_docked_inside_the_sector_waited_in_stays_docked(self):
        for subtype, answer in (('transport', 'action=passenger_hold_wait'), ('plot', 'action=hold_wait_stay_docked')):
            lua, g = hold_bot(objtype='wait', subtype=subtype, class_='sector', docked=True,
                              text='Wait for the passengers', max=0)
            self.assertIn(answer, row_of(lua, 10))
            for tick in range(20, 100, 10):
                lua.eval('reading(%d)' % tick)
            self.assertEqual(calls(g, 'toggle'), [])
            self.assertEqual(calls(g, 'undock'), [])
            self.assertEqual(calls(g, 'autopilot'), [])

    def test_waiting_docked_outside_the_sector_waited_in_stays_docked(self):
        lua, g = hold_bot(here='888', objtype='await', subtype='plot', class_='sector', docked=True,
                          text='Await the signal', max=0)
        self.assertIn('action=hold_await_stay_docked', row_of(lua, 10))
        self.assertEqual(calls(g, 'toggle'), [])
        self.assertEqual(calls(g, 'undock'), [])

    def test_waiting_for_a_friendly_ship_in_a_mission_with_fight_words_holds_fire(self):
        lua, g = hold_bot(objtype='wait', subtype='destroy', class_='ship', dist=1500.0, text='Wait for the drones',
                          max=0)
        self.assertIn('action=hold_wait_stay', row_of(lua, 10))
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_waiting_with_a_hostile_target_is_left_to_the_fight(self):
        lua, g = hold_bot(objtype='wait', subtype='plot', class_='ship', dist=800.0, enemy=True, max=0)
        row = row_of(lua, 10)
        self.assertNotIn('action=hold', row)
        self.assertRegex(row, r'action=\S*fire')

    def test_waiting_with_no_target_asks_no_guidance(self):
        for subtype, answer in (('transport', 'action=passenger_hold_wait'), ('plot', 'action=hold_wait_stay')):
            lua, g = hold_bot(objtype='wait', subtype=subtype, target=0, text='Wait for the passenger', max=0)
            self.assertIn(answer, row_of(lua, 10))
            self.assertEqual(calls(g, 'toggle'), [])

    def test_awaiting_a_ship_in_flight_ends_the_autopilot_and_stays(self):
        lua, g = hold_bot(objtype='await', subtype='plot', class_='ship', dist=8000.0, text='Await the ship', max=0)
        lua.execute('AP=true')
        self.assertIn('action=hold_await_stop_autopilot', row_of(lua, 10))
        self.assertIn('action=hold_await_stay', row_of(lua, 20))


class HoldDefenceTests(unittest.TestCase):
    """Guns only when attacked: a hit since the last reading and a hostile ship within range."""

    def test_a_hit_shoots_back_at_the_nearest_hostile_and_the_guns_stop_after_it(self):
        lua, g = hold_bot(timeout=600.0, hull=100.0, shield=100.0, xenon=True, d_enemy=1800.0, **PATROL_SECTOR)
        self.assertNotIn('defend', row_of(lua, 10))
        g.W.shield = 70.0
        row = row_of(lua, 20)
        self.assertIn('action=hold_patrol_stay_timeout=600_defend_4242_1800_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])
        self.assertIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'autopilot'), [])                # it does not chase
        for tick in range(30, 70, 10):                             # no more hits
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')

    def test_no_hit_no_guns_even_with_a_hostile_near(self):
        lua, g = hold_bot(timeout=600.0, hull=100.0, shield=100.0, xenon=True, d_enemy=800.0, **PATROL_SECTOR)
        for tick in range(10, 60, 10):
            lua.eval('reading(%d)' % tick)
        self.assertNotIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'target'), [])

    def test_a_far_attacker_is_not_shot_at(self):
        lua, g = hold_bot(timeout=600.0, hull=100.0, shield=100.0, xenon=True, d_enemy=9000.0, **PATROL_SECTOR)
        row_of(lua, 10)
        g.W.hull = 80.0
        self.assertNotIn('defend', row_of(lua, 20))
        self.assertNotIn('aim:2:1', base.values(g.calls))


    def test_a_hit_taken_while_another_rule_answered_is_no_fresh_hit(self):
        lua, g = hold_bot(timeout=600.0, hull=100.0, shield=100.0, xenon=True, d_enemy=1800.0, **PATROL_SECTOR)
        row_of(lua, 10)                                            # the hold reads hull and shield
        g.W.objtype = 'flyto'                                      # another rule answers this reading
        g.W.shield = 70.0
        self.assertNotIn('action=hold', row_of(lua, 20))
        g.W.objtype = 'patrol'
        self.assertNotIn('defend', row_of(lua, 30))
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))


class HoldDefendHuntTests(unittest.TestCase):
    """A defend of a sector (crisis_xenon_khaak_combo: completed only with a kill): inside, the hunt's calls."""

    DEFEND = dict(objtype='defend', subtype='crisis', class_='sector', text='Defend the sector', max=0)

    def test_a_far_enemy_in_the_sector_gets_the_target_and_the_autopilot(self):
        lua, g = hold_bot(xenon=True, d_enemy=20000.0, **self.DEFEND)
        self.assertIn('action=hold_defend_hunt_4242_approach_20000', row_of(lua, 10))
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        row_of(lua, 20)                                            # it flies: neither target nor autopilot again
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242'])

    def test_a_near_enemy_is_closed_in_on_and_fired_at(self):
        lua, g = hold_bot(xenon=True, d_enemy=1800.0, **self.DEFEND)
        row = row_of(lua, 10)
        self.assertIn('action=hold_defend_hunt_4242_close_in_taps=1_fire', row)
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        self.assertIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'toggle'), [])

    def test_with_the_enemy_gone_the_chase_ends_and_the_ship_stays(self):
        lua, g = hold_bot(xenon=True, d_enemy=20000.0, **self.DEFEND)
        row_of(lua, 10)
        g.W.xenon = False                                          # destroyed or gone
        self.assertIn('action=hold_defend_stop_autopilot', row_of(lua, 20))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242', 'autopilot_stop'])
        self.assertIn('action=hold_defend_stay', row_of(lua, 30))

    def test_a_patrol_with_the_same_enemy_does_not_chase_or_fire(self):
        lua, g = hold_bot(timeout=600.0, xenon=True, d_enemy=1800.0, **PATROL_SECTOR)
        for tick in range(10, 60, 10):
            self.assertNotIn('hunt', row_of(lua, tick))
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))


class HoldLeavesOthersTests(unittest.TestCase):
    """The cases the rule must not take."""

    def test_a_hostile_target_of_a_patrol_is_fought(self):
        lua, g = hold_bot(objtype='patrol', subtype='patrol', class_='ship', dist=800.0, enemy=True, max=0)
        self.assertRegex(row_of(lua, 10), r'action=\S*fire')
        self.assertNotIn('action=hold', row_of(lua, 10))

    def test_a_friendly_ship_target_of_a_patrol_is_left_to_the_targeting(self):
        # was left to the built-in approach: the ship targets of a patrol objective are GM_Patrol's group of enemies,
        # fought whatever their relation by rule targeting (native_gate_bot_targeting.lua, 250), which flies there first
        lua, g = hold_bot(objtype='patrol', subtype='patrol', class_='ship', dist=9000.0, max=0)
        row = row_of(lua, 10)
        self.assertIn('action=target_777_1/1_approach_9000', row)
        self.assertNotIn('action=hold', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_fly_to_objective_of_a_patrol_mission_is_left_to_the_guidance_flight(self):
        lua, g = hold_bot(**dict(PATROL_SECTOR, objtype='flyto'))
        self.assertIn('action=guidance_autopilot', row_of(lua, 10))

    def test_a_patrol_with_no_place_named_is_left_to_the_guidance_flight(self):
        lua, g = hold_bot(objtype='patrol', subtype='patrol', target=0, max=0)
        self.assertIn('action=guidance_autopilot', row_of(lua, 10))

    def test_a_defend_of_ships_is_not_held(self):
        lua, g = hold_bot(objtype='defend', subtype='plot', class_='ship', dist=9000.0, max=0)
        self.assertNotIn('action=hold', row_of(lua, 10))

    def test_other_objectives_are_not_held(self):
        for objtype, subtype in (('deliver', 'deliver'), ('destroy', 'destroy'), ('talkto', 'transport'), (None, 'drop')):
            lua, g = hold_bot(objtype=objtype, subtype=subtype, class_='station', dist=9000.0)
            self.assertNotIn('action=hold', row_of(lua, 10), objtype)


if __name__ == '__main__':
    unittest.main()
