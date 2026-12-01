"""Reader and rule guard (tools/dev/native_gate_bot_guard.lua). Mocked: tests/mission_bot_harness.py.

The world: the player's ship 555; the objective's target W.target (777 a mine or a ship, 888 the ship to protect);
888 the protected ship; 779 a second mine of the objective's group; 999 a ship that attacked 888; 4242 a hostile Xenon
ship. Distances by pair in W.d ('555-777' = from the player's ship to 777), else W.dist."""
import unittest

from mission_bot_harness import base, bot, calls


GUARD_WORLD = r'''
      W.d={}
      W.objtype=''
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==888 then return W.protected_alive~=false and c=='ship' end
        if n==779 then return c=='mine' end
        if n==999 or n==4242 then return c=='ship' end
        return base_class(id,c)
      end
      C.GetDistanceBetween=function(a,b)
        local first=tostring(tonumber(a))
        local second=tostring(tonumber(b))
        return W.d[first..'-'..second] or W.d[second..'-'..first] or W.dist
      end
      C.GetActiveObjectiveType=function() return W.objtype end
      local base_objective=C.GetMissionIDObjective2
      C.GetMissionIDObjective2=function(m)
        local objective=base_objective(m)
        if W.group then
          objective.numTargets=#W.group
        end
        return objective
      end
      C.GetMissionIDObjectiveTarget=function(m,i)
        if W.group then
          return (W.group[i] or 0)+0ULL
        end
        if i==1 then
          return W.target+0ULL
        end
        return 0ULL
      end
      C.GetLastAttackInfo=function(id)
        return {attacker=(W.attacker or 0)+0ULL,time=W.attack_time or -1}
      end
      env.GetCurTime=function() return W.now or 100 end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local digits=ids[id]
        if a=='sector' and digits==tostring(W.target) then return W.sector,W.enemy end
        if a=='sectorid' and digits=='888' then return W.protected_sector or W.own_sector end
        if a=='hullpercent' then return W.hull,W.shield end
        if a=='isplayerowned' then return digits==W.player_owned end
        if a=='isenemy' then return digits=='4242' end
        return base_data(id,a,b)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        if faction=='xenon' and W.xenon then return {make_id('4242')} end
        return {}
      end
'''


def distances(lua, **pairs):
    """W.d from keyword pairs: s_777=800 is the distance from the player's ship (555) to 777."""
    names = {'s': '555'}
    for key, value in pairs.items():
        first, second = key.split('_')
        lua.execute("W.d['%s-%s']=%s" % (names.get(first, first), second, float(value)))


def rescue_bot(**world):
    """GM_Rescue_Ship: its first step (fly to the stuck ship 888) read once, then the mines' step on 777."""
    settings = dict(subtype='rescue', target=888, class_='ship', dist=20000.0, cur=0, max=0)
    settings.update(world)
    settings['class'] = settings.pop('class_')
    lua, g = bot(GUARD_WORLD, **settings)
    row = lua.eval('reading(10)')
    # arrived: the approach's autopilot has stopped, and the objective is the mines now
    lua.execute("AP=false;W.target=777;W.class='mine';W.max=5;W.text='Destroy: Mines'")
    lua.execute('calls={}')
    g = lua.globals()
    return lua, g, row


class GuardReaderTests(unittest.TestCase):
    def test_the_ship_to_rescue_is_remembered_into_the_mines_step_and_named_in_the_row(self):
        lua, g, first = rescue_bot()
        self.assertIn('guard=888', first)
        self.assertIn('action=autopilot', first)                      # far: the approach flies there as before
        distances(lua, s_777=1500, s_888=1200, **{'777_888': 900})
        row = lua.eval('reading(20)')
        self.assertIn('target=777/mine', row)
        self.assertIn('guard=888', row)

    def test_a_new_mission_forgets_the_protected_object(self):
        lua, g, first = rescue_bot()
        lua.execute("MISSIONS={{id='901',name='Next'}};W.subtype='destroy'")
        row = lua.eval('reading(20)')
        self.assertNotIn('guard=', row)

    def test_the_line_of_fire(self):
        lua, g = bot(GUARD_WORLD)
        blocked = 'X4LAN_MISSION_BOT.guard_blocked'
        self.assertEqual(lua.eval(blocked + '(1000,1200,250)'), 'near_target')
        self.assertEqual(lua.eval(blocked + '(1000,1500,500)'), 'in_line')      # right behind the target
        self.assertEqual(lua.eval(blocked + '(1000,800,250.5)'), 'near_target')
        self.assertIsNone(lua.eval(blocked + '(1000,1500,1700)'))               # well off the line
        self.assertIsNone(lua.eval(blocked + '(1000,4000,3000)'))               # far behind it: shots fall short
        self.assertIsNone(lua.eval(blocked + '(-1,1500,500)'))                  # unknown: only the clearance counts

    def test_close_to_the_protected_object_the_margins_are_wider(self):
        lua, g = bot(GUARD_WORLD)
        blocked = 'X4LAN_MISSION_BOT.guard_blocked'
        self.assertEqual(lua.eval(blocked + '(2000,1000,350)'), 'near_target')   # 400 m clearance within 1.5 km
        self.assertNotEqual(lua.eval(blocked + '(2000,1700,350.5)'), 'near_target')   # 300 m farther out
        self.assertEqual(lua.eval(blocked + '(1400,1400,438)'), 'in_line')       # 18 degrees: inside the close cone
        self.assertIsNone(lua.eval(blocked + '(1600,1600,500.6)'))               # 18 degrees farther out: clear


class GuardRescueTests(unittest.TestCase):
    """GM_Rescue_Ship: the mines are fought only while the stuck ship is out of the line of fire, and on a leash."""

    def test_a_mine_clear_of_the_ship_is_fought(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=1500, s_888=1200, **{'777_888': 900})
        row = lua.eval('reading(20)')
        self.assertIn('action=guard_target_777_close_in_taps=1_fire_gap=900', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertIn('aim:2:1', base.values(g.calls))

    def test_a_mine_next_to_the_ship_is_held_until_it_comes_away(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=1500, s_888=1300, **{'777_888': 200})
        row = lua.eval('reading(20)')
        self.assertIn('action=guard_target_777_hold_near_target_gap=200_held=1', row)
        self.assertNotIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])            # kept in the sights, not shot
        distances(lua, **{'777_888': 700})                                  # the seeking mine came after the ship
        row = lua.eval('reading(30)')
        self.assertIn('fire_gap=700', row)
        self.assertIn('aim:2:1', base.values(g.calls))

    def test_the_ship_behind_the_mine_holds_fire(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=1000, s_888=1500, **{'777_888': 500})
        self.assertIn('hold_in_line', lua.eval('reading(20)'))
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_held_without_progress_another_mine_of_the_group_with_a_clear_line_is_fought(self):
        lua, g, _ = rescue_bot()
        lua.execute('W.group={777,779}')
        distances(lua, s_777=1500, s_888=1300, s_779=1100, **{'777_888': 200, '779_888': 1400})
        for tick in (20, 30, 40):
            self.assertIn('hold_near_target', lua.eval('reading(%d)' % tick))
        row = lua.eval('reading(50)')
        self.assertIn('action=guard_target_other_779_close_in', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL', 'target:779ULL'])
        self.assertIn('aim:2:1', base.values(g.calls))
        lua.execute('W.cur=1')                                              # progress: the hold count starts again
        self.assertIn('hold_near_target_gap=200_held=1', lua.eval('reading(60)'))

    def test_beyond_the_leash_the_autopilot_takes_the_ship_back_to_the_stuck_ship(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=600, s_888=4500, **{'777_888': 4200})
        row = lua.eval('reading(20)')
        self.assertIn('action=guard_leash_back_to=888_distance=4500', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:888'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        distances(lua, s_888=3000, **{'777_888': 2800})                     # inside the leash, not yet back
        self.assertIn('guard_leash_flying', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:888'])          # asked once
        distances(lua, s_888=1800, **{'777_888': 1500})                     # back: the fight goes on
        row = lua.eval('reading(40)')
        self.assertIn('fire', row)
        self.assertIn('autopilot_stop', base.values(g.calls))

    def test_a_mine_beyond_the_leash_is_not_chased(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=4800, s_888=1000, **{'777_888': 4600})
        row = lua.eval('reading(20)')
        self.assertIn('action=guard_leash_target_beyond=4600', row)
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_near_the_stuck_ship_it_is_never_shot_even_when_it_reads_hostile(self):
        lua, g = bot(GUARD_WORLD, subtype='rescue', target=888, dist=900.0, enemy=True, max=0)
        lua.execute("W['class']='ship'")
        row = lua.eval('reading(10)')
        self.assertIn('action=guard_watch_888', row)
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_destroyed_protected_ship_leaves_the_mines_to_the_fight(self):
        lua, g, _ = rescue_bot()
        lua.execute('W.protected_alive=false')
        distances(lua, s_777=800, **{'777_888': 100})
        row = lua.eval('reading(20)')
        self.assertNotIn('action=guard', row)
        self.assertRegex(row, r'action=\S*fire')


class GuardProtectTests(unittest.TestCase):
    """WE_Distress_Call: a fight mission whose objective protects the container 888: its attackers, never it."""

    def distress(self, **world):
        settings = dict(subtype='fight', objtype='protect', target=888, dist=1000.0, max=0)
        settings.update(world)
        lua, g = bot(GUARD_WORLD, **settings)
        lua.execute("W['class']='ship'")
        return lua, g

    def test_the_container_is_not_shot_and_its_recent_attacker_is(self):
        lua, g = self.distress(attacker=999, attack_time=90.0, now=100.0)
        distances(lua, s_999=1400, **{'999_888': 600})
        row = lua.eval('reading(10)')
        self.assertIn('action=guard_attacked_999_close_in_taps=1_fire_gap=600', row)
        self.assertEqual(calls(g, 'target'), ['target:999ULL'])
        self.assertIn('aim:2:1', base.values(g.calls))

    def test_without_an_attacker_it_waits_by_the_container_with_the_guns_off(self):
        lua, g = self.distress()
        row = lua.eval('reading(10)')
        self.assertIn('action=guard_watch_888_distance=1000', row)
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_an_old_attack_and_a_players_own_shot_name_no_attacker(self):
        lua, g = self.distress(attacker=999, attack_time=10.0, now=100.0)
        self.assertIn('guard_watch', lua.eval('reading(10)'))
        lua, g = self.distress(attacker=999, attack_time=95.0, now=100.0, player_owned='999')
        self.assertIn('guard_watch', lua.eval('reading(10)'))
        lua, g = self.distress(attacker=555, attack_time=95.0, now=100.0)
        self.assertIn('guard_watch', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), [])

    def test_a_hostile_ship_near_the_container_is_fought_one_far_from_it_is_not(self):
        lua, g = self.distress(xenon=True)
        distances(lua, s_4242=2000, **{'4242_888': 1200})
        self.assertIn('action=guard_hostile_4242', lua.eval('reading(10)'))
        lua, g = self.distress(xenon=True)
        distances(lua, s_4242=9000, **{'4242_888': 8000})
        self.assertIn('guard_watch', lua.eval('reading(10)'))

    def test_an_attacker_next_to_the_container_is_held(self):
        lua, g = self.distress(attacker=999, attack_time=95.0, now=100.0)
        distances(lua, s_999=1100, **{'999_888': 150})
        row = lua.eval('reading(10)')
        self.assertIn('action=guard_attacked_999_hold_near_target', row)
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_the_destroy_step_on_an_attacker_keeps_the_container_out_of_the_line(self):
        lua, g = self.distress()
        lua.eval('reading(10)')                                             # the protect step: 888 remembered
        lua.execute("W.objtype='destroy';W.target=999;W.enemy=true")
        distances(lua, s_999=1000, s_888=1500, **{'999_888': 500})
        self.assertIn('action=guard_target_999_hold_in_line', lua.eval('reading(20)'))
        distances(lua, s_888=900, **{'999_888': 1600})
        self.assertIn('action=guard_target_999_close_in', lua.eval('reading(30)'))


class GuardAttackTests(unittest.TestCase):
    """GM_RetrieveItem: an attack objective on a friendly ship: the MinHull floor, then fire to the threshold."""

    def retrieve(self, **world):
        settings = dict(subtype='intelligence', objtype='attack', dist=1200.0, hull=60.0, shield=0.0, max=0)
        settings.update(world)
        return bot(GUARD_WORLD, **settings)

    def test_the_floor_cheat_once_and_fire(self):
        lua, g = self.retrieve()
        row = lua.eval('reading(10)')
        self.assertIn('action=guard_attack_hull=60_shield=0_777_close_in_taps=1_fire_gap=-1_min_hull=5', row)
        self.assertEqual(calls(g, 'ui:MinHull'), ['ui:MinHull'])
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertIn('aim:2:1', base.values(g.calls))
        self.assertNotIn('activity:scan', base.values(g.calls))             # no longer the scan rule's follow
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'ui:MinHull'), ['ui:MinHull'])            # once per target

    def test_at_the_floor_the_guns_keep_firing_until_the_objective_moves_on(self):
        lua, g = self.retrieve(hull=7.0, shield=12.0)
        for tick in (10, 20, 30, 40, 50):
            row = lua.eval('reading(%d)' % tick)
            if row:
                self.assertIn('action=guard_attack_hull=7_shield=12_floor_777', row)
                self.assertNotIn('hold', row)
        self.assertNotIn('aim:0:0', base.values(g.calls))                   # never a pause: the shield stays down
        self.assertEqual(base.values(g.calls).count('aim:2:1'), 1)          # on once, and kept on
        self.assertEqual(calls(g, 'ui:MinHull'), ['ui:MinHull'])

    def test_a_hostile_attack_target_is_left_to_the_fight_and_keeps_its_scripted_floor(self):
        lua, g = self.retrieve(subtype='destroy', enemy=True)
        row = lua.eval('reading(10)')
        self.assertNotIn('action=guard', row)
        self.assertRegex(row, r'action=\S*fire')
        self.assertEqual(calls(g, 'ui:MinHull'), [])

    def test_far_the_approach_flies_there_first(self):
        lua, g = self.retrieve(dist=8000.0)
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:MinHull'), [])


class GuardNotTakenTests(unittest.TestCase):
    """What the guard leaves to the other rules."""

    def test_a_destroy_mission_without_a_protected_object_is_the_fights(self):
        lua, g = bot(GUARD_WORLD, subtype='destroy', objtype='destroy', dist=800.0)
        row = lua.eval('reading(10)')
        self.assertNotIn('guard', row)
        self.assertRegex(row, r'action=close_in\S*fire')

    def test_an_escort_is_left_to_its_rule(self):
        lua, g = bot(GUARD_WORLD, subtype='escort', dist=300.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=follow', row)
        self.assertNotIn('guard', row)

    def test_an_attack_objective_on_a_station_is_not_a_threshold_fight(self):
        lua, g = bot(GUARD_WORLD, subtype='destroy', objtype='attack', dist=800.0)
        lua.execute("W['class']='station'")
        row = lua.eval('reading(10)')
        self.assertNotIn('guard', row)
        self.assertEqual(calls(g, 'ui:MinHull'), [])

    def test_a_place_objective_is_not_guarded(self):
        lua, g, _ = rescue_bot()
        lua.execute('W.target=0')
        row = lua.eval('reading(20)')
        self.assertIn('action=guidance', row)


class GuardLaterStepsTests(unittest.TestCase):
    """GM_Rescue_Ship_2 (Remove Obstacles): fly to the ownerless ship 888 (remembered), claim it, board it, fly it clear,
    dock it at a station. The steps after the fly-to are not the guard's."""

    def later_step(self, objtype, target, class_, **pairs):
        lua, g, _ = rescue_bot()
        lua.execute("W.objtype='%s';W.target=%d;W['class']='%s';W.max=0;W.text='Next step'" % (objtype, target, class_))
        distances(lua, **pairs)
        return lua, g

    def test_a_dock_station_far_from_the_remembered_ship_goes_to_the_approach(self):
        lua, g = self.later_step('dockat', 777, 'station', s_777=7000, s_888=1000, **{'777_888': 6000})
        for tick in (20, 30, 40):
            row = lua.eval('reading(%d)' % tick)
            if row:
                self.assertNotIn('action=guard', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_player_far_from_the_remembered_ship_is_not_pulled_back_to_it(self):
        lua, g = self.later_step('dockat', 777, 'station', s_777=9500, s_888=5000, **{'777_888': 6000})
        row = lua.eval('reading(20)')
        self.assertNotIn('guard_leash', row)
        self.assertNotIn('autopilot:888', base.values(g.calls))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_person_to_talk_to_far_from_the_remembered_ship_is_not_held(self):
        lua, g = self.later_step('talkto', 777, 'npc', s_777=7000, s_888=1000, **{'777_888': 6000})
        row = lua.eval('reading(20)')
        self.assertNotIn('action=guard', row)

    def test_a_claim_or_dock_objective_on_the_remembered_ship_is_not_watched(self):
        for objtype in ('claim', 'board', 'dockat', 'scan', 'repair', 'talkto'):
            lua, g = self.later_step(objtype, 888, 'ship', s_888=900)
            lua.execute('W.dist=900.0')
            row = lua.eval('reading(20)')
            self.assertNotIn('guard_watch', row, objtype)
            self.assertNotIn('action=guard', row, objtype)

    def test_a_fly_to_objective_on_the_remembered_ship_is_watched(self):
        lua, g = self.later_step('flyto', 888, 'ship', s_888=900)
        lua.execute('W.dist=900.0')
        self.assertIn('action=guard_watch_888', lua.eval('reading(20)'))

    def test_the_player_flying_the_remembered_ship_drops_it(self):
        lua, g = self.later_step('flyto', 777, 'station', s_777=7000, **{'888_777': 7000})
        lua.execute('C.GetPlayerOccupiedShipID=function() return 888ULL end')
        row = lua.eval('reading(20)')
        self.assertNotIn('guard=', row)
        self.assertNotIn('action=guard', row)
        lua.execute("W.objtype='dockat'")                                   # forgotten for good
        self.assertNotIn('guard=', lua.eval('reading(30)') or '')

    def test_a_claimed_ship_is_dropped(self):
        lua, g = self.later_step('dockat', 777, 'station', s_777=7000, s_888=500, **{'777_888': 6000})
        lua.execute("W.player_owned='888'")
        row = lua.eval('reading(20)')
        self.assertNotIn('guard=', row)
        self.assertNotIn('action=guard', row)


class GuardBeyondLeashTests(unittest.TestCase):
    """A target beyond the leash: held a few readings, then another way."""

    def test_after_the_held_readings_another_mine_within_the_leash_is_fought(self):
        lua, g, _ = rescue_bot()
        lua.execute('W.group={777,779}')
        distances(lua, s_777=4800, s_888=1000, s_779=1200, **{'777_888': 4600, '779_888': 1700})
        for tick in (20, 30, 40):
            self.assertIn('target_beyond=4600_held=', lua.eval('reading(%d)' % tick))
        row = lua.eval('reading(50)')
        self.assertIn('action=guard_leash_target_beyond=4600_other_779_close_in', row)
        self.assertIn('aim:2:1', base.values(g.calls))

    def test_with_no_other_target_the_far_one_is_approached_and_the_leash_still_holds(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=4800, s_888=1000, **{'777_888': 4600})
        for tick in (20, 30, 40):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'autopilot'), [])
        row = lua.eval('reading(50)')
        self.assertIn('action=guard_leash_target_beyond=4600_approach_777', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        distances(lua, s_777=600, s_888=4300)                               # it followed too far: back to the ship
        self.assertIn('action=guard_leash_back_to=888', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777', 'autopilot:888'])

    def test_with_no_other_target_a_near_one_is_fought_when_its_line_is_clear(self):
        lua, g, _ = rescue_bot()
        distances(lua, s_777=2000, s_888=2500, **{'777_888': 4200})
        for tick in (20, 30, 40):
            self.assertIn('target_beyond=4200_held=', lua.eval('reading(%d)' % tick))
        row = lua.eval('reading(50)')
        self.assertIn('action=guard_leash_target_beyond=4200_near_777_close_in', row)
        self.assertIn('aim:2:1', base.values(g.calls))


BRIEFING = r'''
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=W.step or 1,numBriefingObjectives=#(W.briefing or {})} end
      C.GetMissionObjectiveStep3=function(m,i)
        local step=(W.briefing or {})[i]
        if step then
          return {actiontext=step,text=''}
        end
        return {actiontext=nil,text=nil}
      end
'''

# The targeting reader's read of a candidate (sector, isenemy, isplayerowned): W.hostiles names the hostile ones.
HOSTILES = r'''
      local guard_data=env.GetComponentData
      env.GetComponentData=function(id,a,b,c)
        if a=='sectorid' and b=='isenemy' then
          local digits=ids[id]
          return W.own_sector,(W.hostiles or {})[digits]==true,digits==W.player_owned
        end
        return guard_data(id,a,b,c)
      end
'''

# Ship 999 as an L hull with engine 6002 in its slot 1, and the own ship's speed (the subtarget rules' reads).
BIG_SHIP = r'''
      local guard_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==999 then return c=='ship' or c=='ship_l' end
        return guard_class(id,c)
      end
      C.GetNumUpgradeSlots=function(holder,macro,kind)
        return (tonumber(holder)==999 and kind=='engine') and 1 or 0
      end
      C.GetUpgradeSlotCurrentComponent=function(holder,kind,slot)
        return (tonumber(holder)==999 and kind=='engine' and slot==1) and 6002ULL or 0ULL
      end
      C.GetComponentDetails=function(id,c) return {name='',hull=100,shield=100,speed=400,hasShield=true} end
'''

# A peek at the bot's state before the collect reader (order 20) takes the hunt's record of its prey.
HUNT_PREY_LOOK = r'''
      X4LAN_MISSION_BOT.reader{name='aa_hunt_prey_look',order=1,read=function(ctx)
        HUNT_PREY=type(ctx.state.hunt_prey)=='table' and ctx.state.hunt_prey.digits or nil
      end}
'''


def distress_fight(extra=''):
    """WE_Distress_Call: the fly-to step remembers the container 888 (its briefing has a protect step); then the fight
    step on its attackers. Returns lua, g with the calls of the first reading cleared."""
    lua, g = bot(GUARD_WORLD + BRIEFING + extra, subtype='fight', objtype='flyto', target=888, dist=1000.0, max=0)
    lua.execute("W['class']='ship';W.briefing={'Fly to','Protect','Destroy'}")
    lua.eval('reading(10)')
    lua.execute('calls={}')
    return lua, lua.globals()


class GuardSituationTests(unittest.TestCase):
    """The guard's whole situation (M.guard_owns): while the protected object is in the sector, the rules that fire
    without the line check stand aside, also when the objective's first target is out of the guard's reach (the
    review of 24 Nov: targeting shot a mine 150 m from the stuck ship while the first mine was 3 km away)."""

    def test_a_mine_next_to_the_stuck_ship_is_held_while_the_first_mine_is_beyond_the_fight_range(self):
        lua, g, _ = rescue_bot()
        lua.execute('W.group={777,779}')
        # mine 777 (target 1): 3000 m out, 900 m from the stuck ship; mine 779: 1200 m out, 150 m from it
        distances(lua, s_777=3000, s_888=1500, s_779=1200, **{'777_888': 900, '779_888': 150})
        row = lua.eval('reading(20)')
        self.assertIn('pick=2/2', row)
        self.assertIn('action=guard_pick_779_hold_near_target_gap=150_held=1', row)   # not targeting's fire
        self.assertEqual(calls(g, 'target'), ['target:779ULL'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        distances(lua, **{'779_888': 700})                                  # it came away from the stuck ship
        self.assertIn('action=guard_pick_779_close_in_taps=1_fire_gap=700', lua.eval('reading(30)'))
        self.assertIn('aim:2:1', base.values(g.calls))
        distances(lua, s_779=2800)                                          # no mine in reach: the approach, guns off
        self.assertIn('action=autopilot', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertEqual(base.values(g.calls)[-2:], ['aim:0:0', 'autopilot:777'])

    def test_from_the_groups_pick_to_the_first_mine_the_close_in_starts_afresh(self):
        lua, g, _ = rescue_bot()
        lua.execute('W.group={777,779}')
        distances(lua, s_777=3000, s_888=1300, s_779=1200, **{'777_888': 2000, '779_888': 1400})
        self.assertIn('action=guard_pick_779_close_in_taps=1_fire_gap=1400', lua.eval('reading(20)'))
        distances(lua, s_777=2400)                                          # the first mine is near now: its own fight
        row = lua.eval('reading(30)')
        self.assertIn('action=guard_target_777_close_in_taps=2_fire_gap=2000', row)   # no turn_back from 1200 m
        self.assertEqual(calls(g, 'target'), ['target:779ULL', 'target:777ULL'])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_the_protect_steps_hostile_target_is_fought_with_the_line_check_while_the_protected_ship_is_far(self):
        lua, g = bot(GUARD_WORLD + HOSTILES, subtype='fight', objtype='protect', target=888, max=0)
        lua.execute("W['class']='ship';W.group={888,999};W.hostiles={['999']=true}")
        # the protected ship 3000 m out (not near in a fight mission), its hostile attacker 1800 m out, next to it
        distances(lua, s_888=3000, s_999=1800, **{'999_888': 150})
        row = lua.eval('reading(10)')
        self.assertIn('pick=2/2:guard', row)
        self.assertIn('action=guard_objective_999_hold_near_target_gap=150_held=1', row)
        self.assertEqual(calls(g, 'target'), ['target:999ULL'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        distances(lua, **{'999_888': 1500})                                 # off the line: fired at
        self.assertIn('action=guard_objective_999_close_in_taps=1_fire_gap=1500', lua.eval('reading(20)'))
        self.assertIn('aim:2:1', base.values(g.calls))
        self.assertNotIn('target:888ULL', base.values(g.calls))

    def test_a_big_hull_next_to_the_protected_ship_is_not_shot_from_beyond_the_fight_range(self):
        lua, g = distress_fight(BIG_SHIP)
        lua.execute("W.objtype='destroy';W.target=999;W.enemy=true")
        distances(lua, s_999=3000, s_888=3000, **{'999_888': 80})
        # readings 60 ticks apart: the stand-off's lead (400 m/s) would stop the ship at 3 km and fire
        row = lua.eval('reading(120)')
        self.assertIn('action=autopilot', row)                              # the approach, not subtarget_standoff
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:999'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        distances(lua, s_999=2400)                                          # near: the guard's line check
        self.assertIn('action=guard_target_999_hold_near_target_gap=80_held=1', lua.eval('reading(180)'))
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_ship_whose_engines_the_objective_names_is_not_shot_next_to_the_protected_ship(self):
        lua, g = distress_fight(BIG_SHIP)
        lua.execute("W.objtype='destroy';W.target=999;W.enemy=true;W.text='Destroy the engines of the freighter'")
        # the hull 2600 m out (not near), its engine 2400 m out (within the subtarget rule's fire range)
        distances(lua, s_999=2600, s_6002=2400, s_888=2700, **{'999_888': 100})
        row = lua.eval('reading(20)')
        self.assertIn('action=autopilot', row)                              # not subtarget_engine_6002_..._fire
        self.assertNotIn('target:6002ULL', base.values(g.calls))
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_the_hunts_prey_next_to_the_protected_container_is_the_guards(self):
        lua, g = distress_fight(HUNT_PREY_LOOK)
        lua.execute("W.objtype='destroy';W.target=0;W.xenon=true")         # a destroy step without a target object
        distances(lua, s_4242=1500, s_888=1450, **{'4242_888': 120})
        row = lua.eval('reading(20)')
        self.assertIn('hunt=4242', row)
        self.assertIn('action=guard_prey_4242_hold_near_target_gap=120_held=1', row)
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])
        self.assertNotIn('aim:2:1', base.values(g.calls))
        distances(lua, **{'4242_888': 1500})                                # it came away from the container
        self.assertIn('action=guard_prey_4242_close_in_taps=1_fire_gap=1500', lua.eval('reading(30)'))
        self.assertIn('aim:2:1', base.values(g.calls))
        lua.eval('reading(40)')
        self.assertEqual(lua.eval('HUNT_PREY'), '4242')                    # recorded for the collect reader's loot
        distances(lua, s_4242=6000, **{'4242_888': 1200})                   # out of the fight range: flown to
        self.assertIn('action=guard_prey_approach_4242', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242'])
        self.assertEqual(base.values(g.calls)[-2:], ['aim:0:0', 'autopilot:4242'])

    def test_prey_far_from_the_protected_container_stays_the_hunts(self):
        lua, g = distress_fight()
        lua.execute("W.objtype='destroy';W.target=0;W.xenon=true")
        distances(lua, s_4242=1500, s_888=7000, **{'4242_888': 6000})       # beyond the leash of it
        self.assertIn('action=hunt_4242_close_in_taps=1_fire', lua.eval('reading(20)'))

    def test_the_protected_ship_as_the_hunts_prey_is_never_shot(self):
        own = r'''
      local guard_objects=env.GetContainedObjectsByOwner
      env.GetContainedObjectsByOwner=function(faction,sector)
        if faction=='xenon' and W.stuck_hostile then return {make_id('888')} end
        return guard_objects(faction,sector)
      end
      local hostile_data=env.GetComponentData
      env.GetComponentData=function(id,a,b,c)
        if a=='isenemy' and ids[id]=='888' then return W.stuck_hostile==true end
        return hostile_data(id,a,b,c)
      end'''
        # a rescue in a fight mission: its fly-to remembers the stuck ship 888 whatever it reads; then it reads hostile
        lua, g = bot(GUARD_WORLD + own, maintype='rescue', subtype='fight', objtype='flyto', target=888, dist=1000.0,
                     max=0)
        lua.execute("W['class']='ship'")
        self.assertIn('guard=888', lua.eval('reading(10)'))
        lua.execute("W.objtype='destroy';W.target=0;W.stuck_hostile=true;calls={}")
        distances(lua, s_888=1200)
        row = lua.eval('reading(20)')
        self.assertIn('hunt=888', row)
        self.assertIn('action=guard_prey_888_protected', row)
        g = lua.globals()
        self.assertEqual(calls(g, 'target'), [])
        self.assertNotIn('aim:2:1', base.values(g.calls))


class GuardBriefingTests(unittest.TestCase):
    """WE_Distress_Call: the 'protect' objective may never be read; the fly-to step of a mission whose briefing has a
    protect step remembers the container 888."""

    def distress(self, briefing):
        lua, g = bot(GUARD_WORLD + BRIEFING, subtype='fight', objtype='flyto', target=888, dist=1000.0, max=0)
        lua.execute("W['class']='ship';W.briefing={%s}" % ','.join("'%s'" % step for step in briefing))
        return lua, g

    def test_the_fly_to_step_remembers_the_container_and_the_destroy_step_keeps_it_out_of_the_line(self):
        lua, g = self.distress(['Fly to', 'Protect', 'Destroy'])
        self.assertIn('guard=888', lua.eval('reading(10)'))
        lua.execute("W.objtype='destroy';W.target=999;W.enemy=true")
        distances(lua, s_999=1000, s_888=1500, **{'999_888': 500})
        self.assertIn('action=guard_target_999_hold_in_line', lua.eval('reading(20)'))
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_without_a_protect_step_a_fight_missions_ship_is_not_remembered(self):
        lua, g = self.distress(['Fly to', 'Destroy'])
        row = lua.eval('reading(10)')
        self.assertNotIn('guard=', row)
        self.assertRegex(row, r'action=\S*fire')                           # the fight rule's, as before

    def test_a_hostile_fly_to_target_is_not_remembered(self):
        lua, g = self.distress(['Fly to', 'Protect'])
        lua.execute('W.enemy=true')
        self.assertNotIn('guard=', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
