"""Rules claim and claim_aboard (tools/dev/native_gate_bot_claim.lua). Mocked: tests/mission_bot_harness.py (the order
of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# The objective's target 777 is an abandoned ship (W.claimable, W.owner); the player's ship 555 has W.marines and a radar
# range of W.range; W.occupied is the player's occupied ship (555 seated, 0 on foot, 888 the spacesuit). Positions:
# the suit at the origin facing +z, everything else W.dist ahead of it. The zone of the ship is 3333; the ship of a
# control room 4444; the ship that holds the player's ship 555 is W.carrier (0: none, docked at a station or flying).
# W.objtype is X4's active objective type. at(t) is one tick of the bot with TICK set, so KEYLOG holds the tick of each
# flight key change.
CLAIM_WORLD = r'''
      W.claimable=true
      W.defending=false
      W.owner='ownerless'
      W.marines=true
      W.range=5000.0
      W.occupied=555
      W.objtype=nil
      W.carrier=0
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetPlayerOccupiedShipID=function() return W.occupied+0ULL end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==888 then return c=='ship' or c=='spacesuit' end
        if n==4444 or n==555 then return c=='ship' end
        return base_class(id,c)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='canbeclaimed' then return W.claimable,W.defending end
        if a=='owner' then return W.owner end
        if a=='hasavailablemarines' then return W.marines,W.range end
        return base_data(id,a,b)
      end
      C.ClaimShip=function(claimer,target) note('claim:'..tostring(claimer)..':'..tostring(target));return true end
      C.GetUp=function() note('getup');return true end
      C.TransportPlayerToTarget=function(slot) note('transport:'..tostring(slot.component)) end
      C.GetContextByClass=function(id,class,include)
        if class=='zone' then return 3333ULL end
        if class=='ship' and tonumber(id)==555 then return W.carrier+0ULL end
        if class=='ship' then return 4444ULL end
        return 0ULL
      end
      C.GetObjectPositionInSector=function(id)
        if tonumber(id)==888 then return {x=0,y=0,z=0,yaw=0} end
        return {x=0,y=0,z=W.dist,yaw=0}
      end
      TICK=0
      KEYLOG={}
      local base_inject=gate.pilot_stock_inject
      gate.pilot_stock_inject=function(kind,id,value)
        KEYLOG[#KEYLOG+1]={tick=TICK,id=id,on=value}
        return base_inject(kind,id,value)
      end
      function at(t)
        TICK=t
        return B.step(t)
      end
'''

# A docking flight that docks at its first step (the flight itself is the core's; here only the rule's path).
STUB_DOCK = r'''
      X4LAN_UI_REPLAY_CORE.dock_fly=function(tools,station,limit)
        local flight={done=false}
        flight.start=function() note('dock_fly:'..tostring(station));return 'asked' end
        flight.step=function(i)
          flight.done=true
          flight.docked_at=true
          return nil
        end
        return flight
      end
'''


def claim_bot(extra='', **world):
    """The claim world with a claim objective unless the test names another objective type."""
    world.setdefault('objtype', 'claim')
    return bot(CLAIM_WORLD + extra, **world)


def run(lua, first, last):
    """Every tick from first to last (the suit flight and the docking flight step every tick); the rows returned."""
    rows = []
    for tick in range(first, last + 1):
        row = lua.eval('at(%d)' % tick)
        if row:
            rows.append(row)
    return rows


def held_ticks(g, key):
    """Ticks a flight key was held, from KEYLOG's changes: [(on tick, ticks held), ...]."""
    log = g.KEYLOG
    spans = []
    pressed = None
    for i in range(1, len(log) + 1):
        entry = log[i]
        if entry.id != key:
            continue
        if entry.on == 1:
            pressed = entry.tick
        elif pressed is not None:
            spans.append((pressed, entry.tick - pressed))
            pressed = None
    return spans


class ClaimMarinesTests(unittest.TestCase):
    """The marine way: the player's own ship claims (the interact menu's Claim, ClaimShip) within its radar range."""

    def test_in_radar_range_the_ship_claims_at_once_and_fires_nothing(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=claim_marines_ClaimShip=true_try=1_distance=800', row)
        self.assertEqual(calls(g, 'claim'), ['claim:555ULL:777ULL'])
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_the_secure_objective_is_a_claim(self):
        lua, g = claim_bot(subtype='generic', dist=800.0, objtype='secure')
        self.assertIn('action=claim_marines_ClaimShip=true', lua.eval('reading(10)'))

    def test_out_of_radar_range_the_autopilot_flies_there_then_it_stops_and_claims(self):
        lua, g = claim_bot(subtype='salvage', dist=9000.0)
        self.assertIn('action=claim_approach_distance=9000_range=5000', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])      # flying already: not asked again
        g.W.dist = 4000.0
        self.assertIn('action=claim_marines_ClaimShip=true', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot_stop'])
        self.assertEqual(calls(g, 'claim'), ['claim:555ULL:777ULL'])

    def test_another_sector_is_out_of_range(self):
        lua, g = claim_bot(subtype='salvage', dist=10.0, sector='s2')
        self.assertIn('action=claim_approach_distance=-1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'claim'), [])

    def test_docked_it_undocks_first(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0, docked=True)
        self.assertIn('action=claim_undock_granted', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'claim'), [])

    def test_it_waits_for_the_owner_claims_again_then_takes_the_suit(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0)
        lua.eval('reading(10)')
        self.assertIn('action=claim_marines_wait_owner=ownerless', lua.eval('reading(20)'))
        self.assertEqual(len(calls(g, 'claim')), 1)
        wait = int(lua.eval('X4LAN_MISSION_BOT.BOT_CLAIM_WAIT'))
        self.assertIn('try=2', lua.eval('reading(%d)' % (10 + wait)))
        self.assertEqual(len(calls(g, 'claim')), 2)
        self.assertIn('action=claim_marines_no_owner_change_next=suit', lua.eval('reading(%d)' % (10 + 2 * wait)))
        self.assertIn('action=claim_suit_getup=true_try=1', lua.eval('reading(%d)' % (20 + 2 * wait)))
        self.assertEqual(calls(g, 'getup'), ['getup'])

    def test_a_ship_without_marines_gets_the_fixtures_marines_once(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0, marines=False)
        self.assertIn('action=claim_marines_cheat_amount=2', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:Marines'), ['ui:Marines'])
        self.assertIn('action=claim_marines_wait_crew', lua.eval('reading(20)'))
        g.W.marines = True                                               # they came aboard
        self.assertIn('action=claim_marines_ClaimShip=true', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'ui:Marines'), ['ui:Marines'])

    def test_once_the_ship_is_the_players_the_rule_stands_aside(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0)
        lua.eval('reading(10)')
        g.W.claimable = False
        g.W.owner = 'player'
        row = lua.eval('reading(20)')
        self.assertNotIn('action=claim', row)
        self.assertEqual(len(calls(g, 'claim')), 1)


class ClaimNotTakenTests(unittest.TestCase):
    """Targets and objectives the claim leaves to the other rules."""

    def test_a_ship_that_cannot_be_claimed_is_left_to_the_approach(self):
        lua, g = claim_bot(subtype='salvage', dist=9000.0, claimable=False)
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'claim'), [])

    def test_a_ship_defending_against_a_boarding_is_not_claimed(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0, defending=True)
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'claim'), [])

    def test_a_destroy_mission_fights_its_target_unless_the_objective_is_a_claim(self):
        lua, g = claim_bot(subtype='destroy', dist=800.0, objtype='destroy')
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')
        self.assertEqual(calls(g, 'claim'), [])
        lua, g = claim_bot(subtype='destroy', dist=800.0, objtype='claim')
        self.assertIn('action=claim_marines_ClaimShip=true', lua.eval('reading(10)'))

    def test_a_plot_objective_that_is_no_claim_on_a_claimable_ship_is_not_claimed(self):
        # story_yaki's ownerless $XenonScout (destroy), story_criminal Ch5's target (approach, scan, attack) and the
        # backlog's objective-keyed rules (escort, protect, repair): the claim must not take them
        for objtype in ('destroy', 'scan', 'escort', 'protect', 'repair', 'flyto', ''):
            with self.subTest(objtype=objtype):
                lua, g = claim_bot(maintype='plot', subtype='generic', dist=800.0, objtype=objtype)
                row = lua.eval('reading(10)')
                self.assertNotIn('action=claim', row)
                self.assertEqual(calls(g, 'claim'), [])
                self.assertEqual(calls(g, 'ui:Marines'), [])

    def test_no_objective_type_is_no_claim(self):
        lua, g = bot(CLAIM_WORLD, subtype='salvage', dist=800.0)       # X4 names no objective type
        self.assertNotIn('action=claim', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'claim'), [])

    def test_a_station_is_no_claim(self):
        lua, g = claim_bot(subtype='deliver', class_='station', dist=800.0)
        lua.execute("W.class='station'")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'claim'), [])

    def test_a_spacesuit_target_is_no_claim(self):
        lua, g = claim_bot(subtype='salvage', dist=800.0, target=888)
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'claim'), [])


class ClaimSuitTests(unittest.TestCase):
    """The suit way: get up, out in the spacesuit, fly to the ship by the flight keys, claim it, fly home."""

    def to_suit(self, lua, g):
        """From the start to the first suit flight's reading (70)."""
        for tick in (10, 20, 30):
            lua.eval('at(%d)' % tick)                                    # the cheat, then no crew for three readings
        self.assertIn('action=claim_marines_none_aboard_next=suit', lua.eval('at(40)'))
        self.assertIn('action=claim_suit_getup=true_try=1', lua.eval('at(50)'))
        g.W.occupied = 0                                                 # standing in the ship
        self.assertIn('action=claim_suit_out_zone=3333', lua.eval('at(60)'))
        self.assertEqual(calls(g, 'transport'), ['transport:3333ULL'])
        g.W.occupied = 888                                               # out in the suit

    def test_the_whole_suit_claim(self):
        lua, g = claim_bot(subtype='salvage', dist=2000.0, marines=False)
        self.to_suit(lua, g)
        self.assertIn('action=claim_suit_fly_distance=2000_flight=1', lua.eval('at(70)'))
        run(lua, 71, 90)
        self.assertEqual(calls(g, 'key')[:1], ['key:13:1'])              # the throttle up: the target is ahead
        self.assertEqual(calls(g, 'claim'), [])                          # no readings while the suit flies
        g.W.dist = 100.0                                                 # near: the throttle back to zero, then off
        rows = run(lua, 91, 109)
        self.assertTrue(any('MT_BOT dock home after=' in row for row in rows), rows)
        self.assertEqual(held_ticks(g, 13), [(71, 10)])                  # ten ticks up ...
        self.assertEqual(held_ticks(g, 14), [(91, 10)])                  # ... and ten down: the suit stops there
        self.assertEqual(calls(g, 'key')[-1], 'key:14:0')
        self.assertIn('action=claim_suit_ClaimShip=true_try=1_distance=100', lua.eval('at(110)'))
        self.assertEqual(calls(g, 'claim'), ['claim:888ULL:777ULL'])
        self.assertIn('action=claim_suit_wait_owner=ownerless', lua.eval('at(120)'))
        g.W.owner = 'player'
        g.W.claimable = False
        self.assertIn('action=claim_suit_home_dock=555ULL=true_owner=player', lua.eval('at(130)'))
        self.assertEqual(calls(g, 'dock'), ['dock:555ULL'])               # the suit's way home: a docking request
        g.W.occupied = 555                                               # X4 took the player in
        run(lua, 131, 139)
        self.assertIn('action=claim_suit_back_ship=555_owner=player', lua.eval('at(140)'))
        row = lua.eval('at(150)')
        self.assertNotIn('action=claim', row)                            # done: the other rules answer again

    def test_a_second_flight_starts_from_the_set_point_the_first_left(self):
        lua, g = claim_bot(subtype='salvage', dist=2000.0, marines=False)
        self.to_suit(lua, g)
        lua.execute('X4LAN_MISSION_BOT.BOT_CLAIM_SUIT_LIMIT=5')         # the first flight ends at its limit
        self.assertIn('flight=1', lua.eval('at(70)'))
        lua.execute('X4LAN_MISSION_BOT.BOT_CLAIM_SUIT_LIMIT=3600')
        rows = run(lua, 71, 79)
        self.assertTrue(any('MT_BOT dock limit after=5' in row for row in rows), rows)
        self.assertEqual(held_ticks(g, 13), [(71, 4)])                   # the set point is at 4
        self.assertIn('flight=2', lua.eval('at(80)'))
        run(lua, 81, 89)
        self.assertEqual(held_ticks(g, 13), [(71, 4), (81, 6)])          # from 4 to 10, not from 0
        g.W.dist = 100.0
        run(lua, 90, 109)
        self.assertEqual(held_ticks(g, 14), [(90, 10)])                  # all of it back down

    def test_still_seated_after_two_tries_it_gives_up(self):
        lua, g = claim_bot(subtype='salvage', dist=2000.0, marines=False)
        for tick in (10, 20, 30, 40):
            lua.eval('reading(%d)' % tick)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(50, 130, 10)]
        self.assertEqual(calls(g, 'getup'), ['getup', 'getup'])
        self.assertTrue(any('action=claim_suit_seated_given_up' in (row or '') for row in rows), rows)
        self.assertNotIn('action=claim', lua.eval('reading(200)') or 'action=near')

    def test_left_on_foot_after_the_suit_docked_it_sits_down_then_gives_up(self):
        lua, g = claim_bot(subtype='salvage', dist=100.0, marines=False)
        self.to_suit(lua, g)
        self.assertIn('action=claim_suit_ClaimShip=true', lua.eval('at(70)'))
        g.W.owner = 'player'
        g.W.claimable = False
        self.assertIn('action=claim_suit_home_dock=555ULL=true', lua.eval('at(80)'))
        g.W.occupied = 0                                                 # the suit went in, the player stands
        run(lua, 81, 89)
        rows = [lua.eval('at(%d)' % tick) for tick in range(90, 260, 10)]
        self.assertTrue(any('action=claim_suit_sitdown=true_try=1' in (row or '') for row in rows), rows)
        self.assertTrue(any('action=claim_suit_sitdown=true_try=2' in (row or '') for row in rows), rows)
        self.assertTrue(any('sitdown_failed_given_up' in (row or '') for row in rows), rows)
        self.assertEqual(calls(g, 'getup'), ['getup', 'getup', 'getup'])  # the stand-up, then two sit-downs
        self.assertNotIn('action=claim_suit', rows[-1] or '')

    def test_a_suit_flight_given_up_lets_its_keys_go(self):
        lua, g = claim_bot(subtype='salvage', dist=2000.0, marines=False)
        self.to_suit(lua, g)
        lua.execute('X4LAN_MISSION_BOT.BOT_CLAIM_SUIT_LIMIT=5')
        lua.execute('X4LAN_MISSION_BOT.BOT_CLAIM_FLIGHTS=1')
        lua.eval('at(70)')
        run(lua, 71, 79)
        self.assertIn('action=claim_suit_unreachable_given_up_home', lua.eval('at(80)'))
        held = {}
        for i in range(1, len(g.KEYLOG) + 1):
            held[g.KEYLOG[i].id] = g.KEYLOG[i].on
        self.assertTrue(all(value == 0 for key, value in held.items() if key in (6, 7, 8, 9, 13)), held)


class ClaimAboardTests(unittest.TestCase):
    """A claim objective on a ship's control room: dock at that ship, then get up there."""

    def aboard(self, extra='', **world):
        lua, g = claim_bot(extra, subtype='generic', class_='controlroom', dist=3000.0, **world)
        lua.execute("W.class='controlroom'")
        return lua, g

    def test_it_docks_at_the_rooms_ship_then_gets_up(self):
        lua, g = self.aboard(STUB_DOCK)
        row = lua.eval('at(10)')
        self.assertIn('action=claim_aboard_dock_start_asked_try=1', row)
        self.assertEqual(calls(g, 'dock_fly'), ['dock_fly:4444'])
        run(lua, 11, 19)                                                 # the stand-in docks at its first step
        g.W.docked = True
        g.W.carrier = 4444                                               # docked at the Hyperion
        self.assertIn('action=claim_aboard_getup=true_try=1_ship=4444', lua.eval('at(20)'))
        self.assertEqual(calls(g, 'getup'), ['getup'])
        g.W.occupied = 0
        self.assertIn('action=claim_aboard_walking_ship=4444_readings=1', lua.eval('at(30)'))

    def test_docked_elsewhere_it_undocks_before_the_real_docking_flight(self):
        lua, g = self.aboard(docked=True)                                # at a station: no ship holds the player's
        self.assertIn('action=claim_aboard_undock=granted_try=1_ship=4444', lua.eval('at(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertEqual(calls(g, 'getup'), [])
        g.W.docked = False                                               # undocked
        self.assertIn('action=claim_aboard_dock_start_autopilot_try=1', lua.eval('at(20)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4444'])
        run(lua, 21, 60)                                                 # the core's flight asks to dock
        self.assertIn('dock:4444ULL', calls(g, 'dock'))
        self.assertEqual(calls(g, 'getup'), [])
        g.W.docked = True
        g.W.carrier = 4444
        rows = run(lua, 61, 69)
        self.assertTrue(any('MT_BOT dock docked after=' in row for row in rows), rows)
        self.assertIn('action=claim_aboard_getup=true_try=1_ship=4444', lua.eval('at(70)'))

    def test_a_docking_that_ends_elsewhere_undocks_again_and_then_gives_up(self):
        lua, g = self.aboard(STUB_DOCK)
        lua.eval('at(10)')
        rows = []
        for tick in range(11, 400):
            g.W.docked = bool(calls(g, 'dock_fly')) and len(calls(g, 'undock')) < len(calls(g, 'dock_fly'))
            row = lua.eval('at(%d)' % tick)
            if row:
                rows.append(row)
        self.assertEqual(calls(g, 'getup'), [])                          # never got up at the wrong place
        self.assertEqual(len(calls(g, 'dock_fly')), 2)
        self.assertTrue(any('action=claim_aboard_dock_failed_given_up_ship=4444' in row for row in rows), rows)
        self.assertNotIn('action=claim_aboard', rows[-1])                # handed back to the other rules

    def test_a_walk_that_moves_nothing_gives_the_room_up(self):
        lua, g = self.aboard(STUB_DOCK)
        lua.eval('at(10)')
        run(lua, 11, 19)
        g.W.docked = True
        g.W.carrier = 4444
        lua.eval('at(20)')
        g.W.occupied = 0
        rows = [lua.eval('at(%d)' % tick) for tick in range(30, 120, 10)]
        self.assertTrue(any('action=claim_aboard_walking_no_progress_given_up' in (row or '') for row in rows), rows)
        self.assertNotIn('action=claim_aboard', rows[-1] or '')

    def test_a_control_room_without_a_claim_objective_is_not_boarded(self):
        lua, g = self.aboard(STUB_DOCK, objtype='flyto')
        self.assertNotIn('claim_aboard', lua.eval('at(10)'))
        self.assertEqual(calls(g, 'dock_fly'), [])


class ClaimFindTests(unittest.TestCase):
    """M.claim_find and the rule's reading without a mission (for when the bot asks the rules then)."""

    FIND_WORLD = CLAIM_WORLD + r'''
      env.GetContainedObjectsByOwner=function(owner,sector)
        if owner=='ownerless' then return {make_id('777'),make_id('888')} end
        return {}
      end
      function find_ctx(under_test)
        local ctx={state={},C=C,env=env,ship=555ULL,has_ship=true,any=X4LAN_MISSION_BOT.any,kind='object',
                   mission_under_test=under_test}
        ctx.plain=function(id) return tostring(id):match('(%d+)') or '0' end
        ctx.u64=function(id) return tonumber(ctx.plain(id))+0ULL end
        ctx.lua_id=function(id) return make_id(ctx.plain(id)) end
        return ctx
      end
      function claim_rule()
        for _,rule in ipairs(X4LAN_MISSION_BOT.rules) do
          if rule.name=='claim' then return rule end
        end
      end
    '''

    def test_the_nearest_claimable_ownerless_ship_of_the_sector(self):
        lua, g = bot(self.FIND_WORLD, dist=3000.0)
        self.assertEqual(lua.eval('X4LAN_MISSION_BOT.claim_find(find_ctx()).digits'), '777')   # the suit 888 is none
        g.W.claimable = False
        self.assertIsNone(lua.eval('X4LAN_MISSION_BOT.claim_find(find_ctx())'))
        g.W.claimable = True
        g.W.dist = 90000.0                                               # beyond M.BOT_CLAIM_FIND_RANGE
        self.assertIsNone(lua.eval('X4LAN_MISSION_BOT.claim_find(find_ctx())'))

    def test_without_a_mission_only_the_claim_plots_under_test_look_for_one(self):
        lua, g = bot(self.FIND_WORLD, dist=3000.0)
        self.assertFalse(lua.eval('claim_rule().when(find_ctx())'))                       # any other run: never
        self.assertFalse(lua.eval("claim_rule().when(find_ctx('gm:GM_Scan:1'))"))
        self.assertTrue(lua.eval("claim_rule().when(find_ctx('plot:story_research_abandoned_ships'))"))
        self.assertTrue(lua.eval("claim_rule().when(find_ctx('plot:story_research_cypher'))"))
        lua.execute('X4LAN_MISSION_BOT.BOT_CLAIM_WITHOUT_MISSION=true')
        self.assertTrue(lua.eval('claim_rule().when(find_ctx())'))

    def test_with_a_mission_nothing_is_looked_for_beyond_its_target(self):
        lua, g = claim_bot(self.FIND_WORLD[len(CLAIM_WORLD):], target=0, subtype='salvage', dist=3000.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=guidance_autopilot', row)
        self.assertEqual(calls(g, 'claim'), [])


if __name__ == '__main__':
    unittest.main()
