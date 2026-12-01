"""Rule escort (tools/dev/native_gate_bot_escort.lua). Mocked: tests/mission_bot_harness.py (the order of the calls
and the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# The escorted ship is the objective's target 777 (owner W.owner, hull W.hull). In its sector: Xenon ships 4242 and 4343
# (enemies of the player when W.xenon), a Holy Order ship 6161 (W.order: hostile to argon, not to the player) and an
# argon ship 5151 (a friend). W.anchor_<id> is a ship's distance from the escort, W.self_<id> from the player's ship.
# The mission's faction is W.mfaction (GetMissionIDDetails), W.ally names a faction allied to it; W.guard is the guard
# reader's protected object (ctx.guard_protected). Cheats are noted as cheat:<control>:<ship>:<hull>.
ESCORT_WORLD = r'''
      W.class='ship'
      W.subtype='escort'
      W.text='Escort the trader'
      W.max=0
      W.dist=900.0
      W.hull=100
      W.xenon=true
      W.order=false
      W.anchor_4242=2000.0
      W.self_4242=8000.0
      W.anchor_4343=20000.0
      W.self_4343=20000.0
      W.anchor_6161=1500.0
      W.self_6161=1800.0
      W.health_4242=100
      W.objtype='escort'
      W.owner='argon'
      W.mfaction='argon'
      W.ally=nil
      W.guard=nil
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDDetails=function(mission)
        return {faction=W.mfaction,activeBriefingStep=0,numBriefingObjectives=0}
      end
      C.IsFactionAllyToFaction=function(faction,other)
        return W.ally~=nil and faction==W.ally and other==W.mfaction
      end
      X4LAN_MISSION_BOT.reader{name='guard',order=20,read=function(ctx)
        ctx.guard_protected=W.guard
      end}
      local base_event=env.AddUITriggeredEvent
      env.AddUITriggeredEvent=function(screen,control,values)
        base_event(screen,control,values)
        local ship=values and values.ship and ids[values.ship] or '-'
        note('cheat:'..control..':'..tostring(ship)..':'..tostring(values and values.hull))
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,class)
        local number=tonumber(id)
        if number==4242 or number==4343 or number==5151 or number==6161 then
          return class=='ship'
        end
        return base_class(id,class)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(from,to)
        local key=tostring(tonumber(to))
        if W['anchor_'..key] then
          if tonumber(from)==777 then
            return W['anchor_'..key]
          end
          return W['self_'..key]
        end
        if key=='5151' then
          return 100.0
        end
        return base_distance(from,to)
      end
      C.IsFactionHostileToFaction=function(faction,other)
        return faction=='holyorder' and other=='argon'
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,first,second)
        local digits=ids[id]
        if first=='sectorid' then
          return digits=='777' and W.sector or W.own_sector
        end
        if first=='owner' then
          return digits=='777' and W.owner or nil
        end
        if first=='hullpercent' then
          if digits=='777' then
            return W.hull
          end
          return W['health_'..tostring(digits)]
        end
        if first=='shieldpercent' then
          return 0
        end
        if first=='isenemy' and digits~='777' then
          return digits=='4242' or digits=='4343'
        end
        return base_data(id,first,second)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        if faction=='xenon' and W.xenon then
          return {make_id('4242'),make_id('4343')}
        end
        if faction=='holyorder' and W.order then
          return {make_id('6161')}
        end
        if faction=='argon' then
          return {make_id('5151')}
        end
        return {}
      end
      LAST=''
      local base_step=B.step
      function reading(t)
        local row=base_step(t)
        if row then
          LAST=row
        end
        return row
      end
'''


def escort(**world):
    """The bot world with the escort's mocks; the bot is made before the reading wrapper is set (see ESCORT_WORLD)."""
    lua, g = bot()
    lua.execute(ESCORT_WORLD)
    for key, value in world.items():
        g.W[key] = value
    return lua, g


class EscortChoiceTests(unittest.TestCase):
    """When the escort rule answers, and when it leaves the reading to the other rules."""

    def test_no_attacker_near_an_escort_mission_leaves_the_follow_to_the_approach(self):
        lua, g = escort(xenon=False)
        row = lua.eval('reading(10)')
        self.assertIn('action=follow', row)                          # the approach rule: the same follow
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        self.assertEqual(calls(g, 'target'), [])

    def test_a_follow_objective_follows_its_ship_by_the_autopilot_once(self):
        lua, g = escort(xenon=False, maintype='plot', subtype='plot', objtype='follow')
        self.assertIn('action=escort_follow_777_autopilot', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])    # flying with it already: not asked again

    def test_an_objective_of_type_escort_or_protect_is_taken_without_the_escort_word(self):
        for objective in ('escort', 'protect'):
            lua, g = escort(maintype='plot', subtype='plot', objtype=objective)
            self.assertIn('action=escort_defend_4242', lua.eval('reading(10)'))

    def test_a_follow_objective_only_follows_while_its_ship_is_not_hit(self):
        lua, g = escort(maintype='plot', subtype='plot', objtype='follow')
        self.assertIn('action=escort_follow_777_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), [])                      # the Xenon near it are left alone
        g.W.hull = 90                                                 # now the followed ship is hit
        self.assertIn('action=escort_defend_4242', lua.eval('reading(20)'))

    def test_a_follow_objective_on_a_ship_of_an_ally_of_the_mission_faction_is_followed(self):
        # story_boron Ch2: the mission is the alliance's, Nila's ship Boron's
        lua, g = escort(xenon=False, maintype='plot', subtype='plot', objtype='follow', owner='boron',
                        mfaction='alliance', ally='boron')
        self.assertIn('action=escort_follow_777_autopilot', lua.eval('reading(10)'))

    def test_a_follow_objective_on_another_factions_ship_is_left_to_the_other_rules(self):
        # story_criminal's ship to rob, story_split's getaway ship: a chase, not an escort
        lua, g = escort(maintype='plot', subtype='plot', objtype='follow', owner='teladi', mfaction='scaleplate')
        row = lua.eval('reading(10)')
        self.assertNotIn('action=escort', row)
        self.assertIn('action=near', row)                             # near it: the built-ins' wait (far: approach)
        self.assertEqual(calls(g, 'target'), [])
        lua, g = escort(maintype='plot', subtype='plot', objtype='follow', mfaction='')
        self.assertNotIn('action=escort', lua.eval('reading(10)'))    # no mission faction read: not taken

    def test_a_follow_objective_never_fights_a_ship_hostile_only_to_the_owner(self):
        lua, g = escort(xenon=False, order=True, maintype='plot', subtype='plot', objtype='follow')
        lua.eval('reading(10)')
        g.W.hull = 90
        row = lua.eval('reading(20)')
        self.assertIn('action=escort_follow_777', row)
        self.assertEqual(calls(g, 'target'), [])

    def test_a_follow_objective_with_a_low_hull_raises_no_god(self):
        lua, g = escort(xenon=False, maintype='plot', subtype='plot', objtype='follow', hull=20)
        row = lua.eval('reading(10)')
        self.assertNotIn('assisted', row)
        self.assertEqual(calls(g, 'ui:God'), [])

    def test_a_friendly_ship_of_a_custom_objective_in_a_fight_mission_is_escorted_not_shot(self):
        lua, g = escort(xenon=False, maintype='generic', subtype='fight', objtype='custom')
        row = lua.eval('reading(10)')
        self.assertIn('action=escort_follow_777', row)
        self.assertNotIn('target:777ULL', calls(g, 'target'))
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_custom_objective_on_another_factions_ship_in_a_fight_mission_is_not_escorted(self):
        # the boarding operation (custom 'Damage: Hull' on the ship to board, the mission the player's) and
        # GM_Ambush (custom 'Defeat Ambush'): the target is to be damaged, never escorted or made unkillable
        for faction, owner in (('player', 'argon'), ('argon', 'teladi')):
            lua, g = escort(xenon=False, maintype='generic', subtype='fight', objtype='custom', hull=20,
                            mfaction=faction, owner=owner)
            row = lua.eval('reading(10)')
            self.assertNotIn('action=escort', row)
            self.assertEqual(calls(g, 'ui:God'), [])

    def test_an_escort_word_mission_leaves_its_other_steps_to_the_other_rules(self):
        lua, g = escort(xenon=False, objtype='dockat', dist=800.0, hull=20)
        row = lua.eval('reading(10)')
        self.assertNotIn('action=escort', row)
        self.assertEqual(calls(g, 'ui:God'), [])

    def test_a_protect_objective_the_guard_reads_is_left_to_the_guard(self):
        # WE_Distress_Call: objective.protect in a fight mission; the guard (290) holds fire around it
        lua, g = escort(maintype='generic', subtype='fight', objtype='protect', guard='777', hull=20)
        row = lua.eval('reading(10)')
        self.assertNotIn('action=escort', row)
        self.assertEqual(calls(g, 'ui:God'), [])
        lua, g = escort(maintype='plot', subtype='plot', objtype='escort', guard='777')
        self.assertIn('action=escort_defend_4242', lua.eval('reading(10)'))   # an escort stays the escort's

    def test_a_custom_objective_outside_a_fight_mission_is_left_to_the_other_rules(self):
        lua, g = escort(xenon=False, maintype='plot', subtype='plot', objtype='custom', dist=9000.0)
        self.assertIn('action=autopilot', lua.eval('reading(10)'))

    def test_a_hostile_target_is_left_to_the_fight_rule(self):
        lua, g = escort(subtype='destroy', objtype='destroy', enemy=True, dist=800.0)
        row = lua.eval('reading(10)')
        self.assertNotIn('action=escort', row)
        self.assertIn('target:777ULL', calls(g, 'target'))

    def test_the_departure_station_of_an_escort_is_left_to_the_approach(self):
        lua, g = escort(objtype='flyto', dist=30000.0)
        g.W['class'] = 'station'
        row = lua.eval('reading(10)')
        self.assertIn('action=autopilot', row)

    def test_a_gate_to_protect_is_reached_and_held_there(self):
        lua, g = escort(xenon=False, maintype='plot', subtype='plot', objtype='protect', dist=800.0)
        g.W['class'] = 'gate'
        self.assertIn('action=escort_hold_777', lua.eval('reading(10)'))
        g.W.dist = 30000.0
        self.assertIn('action=escort_follow_777_autopilot', lua.eval('reading(20)'))

    def test_an_enemy_far_from_a_gate_to_protect_is_fought_within_the_anchor_range(self):
        # story_boron Ch5: the gate is protected with radius 15 km and has no hull to fall
        lua, g = escort(maintype='plot', subtype='plot', objtype='protect', dist=800.0, anchor_4242=10000.0,
                        self_4242=10500.0)
        g.W['class'] = 'gate'
        self.assertIn('action=escort_defend_4242_from=10000_approach_10500', lua.eval('reading(10)'))

    def test_in_another_sector_it_catches_up_first(self):
        lua, g = escort(sector='s2', maintype='plot', subtype='plot')
        row = lua.eval('reading(10)')
        self.assertIn('action=escort_follow_777_autopilot_catch_up', row)
        self.assertEqual(calls(g, 'target'), [])


class EscortDefenceTests(unittest.TestCase):
    """The attackers near the escort are fought; none left, it follows again."""

    def test_an_attacker_near_the_escort_is_targeted_and_flown_to(self):
        lua, g = escort()
        row = lua.eval('reading(10)')
        self.assertIn('action=escort_defend_4242_from=2000_approach_8000', row)
        self.assertEqual(calls(g, 'target'), ['target:4242ULL'])     # the friend and the far Xenon are left alone
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4242'])

    def test_in_fight_range_it_closes_in_and_fires(self):
        lua, g = escort(self_4242=1500.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=escort_defend_4242_from=2000_way=close_close_in_taps=1_fire', row)
        self.assertIn('aim:2:1', base.values(g.calls))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])

    def test_no_attacker_left_the_guns_stop_and_it_follows_again(self):
        lua, g = escort(self_4242=1500.0)
        lua.eval('reading(10)')
        g.W.xenon = False
        row = lua.eval('reading(20)')
        self.assertIn('action=escort_clear_follow_777_autopilot', row)
        self.assertEqual(base.values(g.calls)[-2:], ['aim:0:0', 'autopilot:777'])

    def test_an_enemy_near_the_player_is_fought_though_far_from_the_escort(self):
        lua, g = escort(anchor_4242=9000.0, self_4242=1200.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=escort_defend_4242_from=9000_way=close', row)

    def test_a_ship_hostile_to_the_escort_owner_is_fought_near_the_escort_only_while_it_is_hit(self):
        lua, g = escort(xenon=False, order=True)
        self.assertIn('action=follow', lua.eval('reading(10)'))       # passing by, the escort unhurt: left alone
        self.assertEqual(calls(g, 'target'), [])
        g.W.hull = 90
        self.assertIn('action=escort_defend_6161_from=1500_way=close', lua.eval('reading(20)'))
        lua, g = escort(xenon=False, order=True, anchor_6161=7000.0, self_6161=1000.0)
        lua.eval('reading(10)')
        g.W.hull = 90
        self.assertNotIn('defend', lua.eval('reading(20)'))           # out of the (widened) range: left alone
        self.assertEqual(calls(g, 'target'), [])

    def test_the_alarm_ends_after_some_readings_without_a_hit(self):
        lua, g = escort(xenon=False)
        lua.eval('reading(10)')
        g.W.hull = 90                                                 # hit, nobody near: the alarm is on
        lua.eval('reading(20)')
        alarm = lua.eval('X4LAN_MISSION_BOT.BOT_ESCORT_ALARM')
        tick = 30
        for _ in range(alarm):
            lua.eval('reading(%d)' % tick)
            tick += 10
        g.W.order = True                                              # a Holy Order ship passes after the alarm
        lua.eval('reading(%d)' % tick)
        self.assertNotIn('defend', lua.eval('LAST'))
        self.assertEqual(calls(g, 'target'), [])


class EscortFeedbackTests(unittest.TestCase):
    """The ways: an attacker that takes no damage is chased by the autopilot, then left; the escort's hull widens the
    search and, low, raises the assisted god cheat."""

    def test_no_damage_moves_from_close_to_chase_to_skip(self):
        lua, g = escort(self_4242=1500.0, anchor_4343=2500.0, self_4343=1600.0)
        tries = lua.eval('X4LAN_MISSION_BOT.BOT_ESCORT_TRY')
        tick = 10
        for _ in range(tries + 1):                                  # the first reading, then TRY without damage
            lua.eval('reading(%d)' % tick)
            tick += 10
        self.assertIn('way=chase_next_way_fire', lua.eval('LAST'))
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:4242')
        for _ in range(tries + 1):
            lua.eval('reading(%d)' % tick)
            tick += 10
        self.assertIn('defend_4242_from=2000_way=skip_next_way_follow_777_autopilot', lua.eval('LAST'))
        lua.eval('reading(%d)' % tick)
        self.assertIn('action=escort_defend_4343', lua.eval('LAST'))   # the skipped one is left, the next is fought

    def test_damage_keeps_the_way(self):
        lua, g = escort(self_4242=1500.0)
        tries = lua.eval('X4LAN_MISSION_BOT.BOT_ESCORT_TRY')
        tick = 10
        for step in range(tries + 4):
            g.W.health_4242 = 100 - step * 5
            lua.eval('reading(%d)' % tick)
            tick += 10
        self.assertIn('way=close', lua.eval('LAST'))
        self.assertNotIn('next_way', lua.eval('LAST'))

    def test_the_escort_losing_hull_with_nobody_found_widens_the_search(self):
        lua, g = escort(anchor_4242=5000.0)
        self.assertIn('action=follow', lua.eval('reading(10)'))
        g.W.hull = 90
        self.assertIn('action=escort_widen=6000_follow_777', lua.eval('reading(20)'))
        self.assertIn('action=escort_defend_4242_from=5000', lua.eval('reading(30)'))

    def test_a_low_escort_hull_raises_the_god_cheat_once_and_says_assisted(self):
        lua, g = escort(xenon=False, hull=20)
        row = lua.eval('reading(10)')
        self.assertIn('action=escort_assisted_god=777_hull=20_follow_777_autopilot', row)
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'ui:God'), ['ui:God'])

    def test_the_god_is_lifted_when_the_ship_is_no_longer_the_target(self):
        lua, g = escort(xenon=False, hull=20)
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'cheat:'), ['cheat:God:777:nil'])
        lua.execute('W.target=888')                                   # the next step names another object
        release = lua.eval('X4LAN_MISSION_BOT.BOT_ESCORT_RELEASE')
        tick = 20
        for _ in range(release):
            lua.eval('reading(%d)' % tick)
            tick += 10
        self.assertIn('action=escort_release_god=777_hull=0', lua.eval('LAST'))
        self.assertEqual(calls(g, 'cheat:'), ['cheat:God:777:nil', 'cheat:MinHull:777:0'])

    def test_the_god_is_lifted_when_another_mission_is_played(self):
        lua, g = escort(xenon=False, hull=20)
        lua.eval('reading(10)')
        lua.execute("MISSIONS[1]={id='901',name='Next mission'}")
        g.W.hull = 100
        self.assertIn('action=escort_release_god=777_hull=0', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'cheat:')[-1], 'cheat:MinHull:777:0')

    def test_a_short_change_of_target_keeps_the_god(self):
        lua, g = escort(xenon=False, hull=20)
        lua.eval('reading(10)')
        lua.execute('W.target=888')
        lua.eval('reading(20)')
        lua.execute('W.target=777')
        for tick in (30, 40, 50, 60):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'cheat:MinHull'), [])

    def test_a_new_mission_starts_with_the_first_range_again(self):
        lua, g = escort(anchor_4242=5000.0)
        lua.eval('reading(10)')
        g.W.hull = 90
        lua.eval('reading(20)')
        lua.execute("MISSIONS[1]={id='901',name='Next escort'}")
        g.W.hull = 80
        lua.eval('reading(30)')
        self.assertIn('action=follow', lua.eval('LAST'))   # range 3 km again: 4242 at 5 km is not seen


if __name__ == '__main__':
    unittest.main()
