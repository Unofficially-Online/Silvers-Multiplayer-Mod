"""Rules undock_place, undock, dock and reader dock (tools/dev/native_gate_bot_dock.lua). Mocked:
tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The objective's target is 777 (W.class), the player's ship 555. W.containers maps an object to the container it is
# in or docked at (C.GetContextByClass), W.cclass gives a container its class, W.also a second class of an object
# (ship_l), W.cdist a container's distance from the ship. Station 800 is the person's, 900 another one.
DOCK_WORLD = r'''
      W.containers={}
      W.cclass={[800]='station',[900]='station'}
      W.also={}
      W.cdist={}
      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      C.GetContextByClass=function(id,class,includeself)
        local container=W.containers[tonumber(id)]
        if container then
          return container+0ULL
        end
        return 0ULL
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,class)
        local number=tonumber(id)
        if W.also[number]==class then
          return true
        end
        if W.cclass[number] then
          return W.cclass[number]==class
        end
        return base_class(id,class)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local distance=W.cdist[tonumber(b)]
        if distance then
          return distance
        end
        return base_distance(a,b)
      end
'''


# A rule asked first that marks a talk with this person as under way (B.talk_npc) and answers nothing.
TALKING = ("X4LAN_MISSION_BOT.rule{name='zz_talking',order=1,when=function(ctx) ctx.state.talk_npc='%s' "
           "return false end,act=function(ctx) return '' end}")


def world(**changes):
    settings = {'subtype': 'transport', 'class': 'npc', 'dist': 300.0}
    settings.update(changes)
    return bot(DOCK_WORLD, **settings)


class DockForAPersonTests(unittest.TestCase):
    """A person to talk to: the ship docks at the station the person is aboard and stays there."""

    def test_far_the_autopilot_flies_to_the_persons_station_not_to_the_person(self):
        lua, g = world(dist=20000.0)
        lua.execute('W.containers[777]=800 W.cdist[800]=20000')
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_approach_person=800_distance=20000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:800'])
        lua.eval('reading(20)')                                     # flying there: not asked again
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:800'])

    def test_in_range_it_docks_there_and_once_docked_the_talk_rule_answers(self):
        lua, g = world(dist=5200.0)
        lua.execute('W.containers[777]=800 W.cdist[800]=5000')
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_person=800_flight=1_dock_start_autopilot', row)
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:800'])
        lua.execute('DOCK=true')
        for tick in range(11, 100):                                 # the docking flight: asked, granted
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'dock:'), ['dock:800ULL'])
        lua.execute('W.docked=true W.containers[555]=800 W.dist=300')
        lua.eval('reading(100)')                                    # the flight sees the ship docked
        row = lua.eval('reading(110)')
        self.assertIn('action=talk_start_npc=777', row)             # the npc rule: the person is near
        self.assertIn('dockat=800', row)
        self.assertEqual(calls(g, 'undock'), [])

    def test_docked_at_the_persons_station_it_stays_and_the_npc_rule_calls_from_the_dock(self):
        # live 23 Nov (GM_Transport_Passengers): docked, the target turned into the person 1.8 km off; the built-in
        # undocked and the autopilot stood still
        lua, g = world(dist=1816.0, docked=True)
        lua.execute('W.containers[777]=800 W.containers[555]=800')
        row = lua.eval('reading(10)')
        self.assertIn('action=talk_start_npc=777', row)             # aboard counts as near: not the approach
        self.assertIn('dockat=800', row)
        self.assertEqual(calls(g, 'undock'), [])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_docked_there_after_the_talk_the_dock_rule_lets_later_rules_answer(self):
        # the person already talked to ('talk nobody_left' of the npc rule): a rule of its own between the dock
        # rule and the npc rule answers, and nothing flies the docked ship off
        lua, g = world(dist=1816.0, docked=True)
        lua.execute('W.containers[777]=800 W.containers[555]=800')
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))
        rows = [lua.eval('reading(%d)' % tick) for tick in range(20, 70, 10)]   # the talk waits, then ends
        self.assertTrue(any(row and 'action=talk_nobody_left' in row for row in rows), rows)
        lua.execute("X4LAN_MISSION_BOT.rule{name='zz_walk',order=450,when=function(ctx) return ctx.class=='npc' end,"
                    "act=function(ctx) return 'walk' end}")
        self.assertIn('action=walk', lua.eval('reading(70)'))
        self.assertEqual(calls(g, 'undock'), [])
        self.assertEqual(calls(g, 'autopilot'), [])
        self.assertEqual(calls(g, 'ui:DockKit'), [])

    def test_docked_at_another_station_it_undocks_first(self):
        lua, g = world(dist=5200.0, docked=True)
        lua.execute('W.containers[777]=800 W.containers[555]=900')
        row = lua.eval('reading(10)')
        self.assertIn('action=undock_granted_try=1_dock=900', row)
        self.assertEqual(calls(g, 'undock'), ['undock'])

    def test_the_undock_is_the_dock_menus_button_when_that_menu_is_on_screen(self):
        # as a person undocks (menu_docked.lua buttonUndock); the bare call without the menu, or with BOT_UNDOCK_WAY 'call'
        lua, g = world(dist=5200.0, docked=True)
        lua.execute('''
          W.containers[777]=800 W.containers[555]=900
          DOCKED={shown=true,buttonUndock=function() note('button:undock') end}
          tools.menu=function(name) if name=='DockedMenu' then return DOCKED end end
        ''')
        self.assertEqual(lua.eval('ffi.string(X4LAN_MISSION_BOT.undock({tools=tools,C=C}))'), 'granted_button')
        self.assertEqual(lua.eval('X4LAN_MISSION_BOT.undock_way'), 'button')
        self.assertEqual(calls(g, 'button'), ['button:undock'])
        self.assertEqual(calls(g, 'undock'), [])
        lua.execute("DOCKED.shown=false")
        lua.eval('X4LAN_MISSION_BOT.undock({tools=tools,C=C})')
        self.assertEqual((lua.eval('X4LAN_MISSION_BOT.undock_way'), calls(g, 'undock')), ('call', ['undock']))
        lua.execute("DOCKED.shown=true X4LAN_MISSION_BOT.BOT_UNDOCK_WAY='call'")
        lua.eval('X4LAN_MISSION_BOT.undock({tools=tools,C=C})')
        self.assertEqual((lua.eval('X4LAN_MISSION_BOT.undock_way'), calls(g, 'button')), ('call', ['button:undock']))

    def test_flights_that_end_undocked_make_room_for_the_built_ins(self):
        lua, g = world(dist=5200.0)
        lua.execute('W.containers[777]=800 W.cdist[800]=5000 X4LAN_MISSION_BOT.BOT_DOCK_LIMIT=40')
        self.assertIn('flight=1', lua.eval('reading(10)'))
        for tick in range(11, 60):                                  # no dock granted: the flight ends at its limit
            lua.eval('reading(%d)' % tick)
        self.assertIn('action=dock_person=800_flight=2', lua.eval('reading(60)'))
        for tick in range(61, 110):
            lua.eval('reading(%d)' % tick)
        self.assertIn('action=dock_person=800_gave_up_flights=2', lua.eval('reading(110)'))
        row = lua.eval('reading(120)')
        self.assertIn('action=autopilot', row)                      # approach: the old way, to the person
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:777')

    def test_a_dockat_capital_ship_is_docked_at_and_a_small_ship_is_not(self):
        # this world is a transport mission: there a dockat ship is the passenger's destination, which rule passenger
        # (native_gate_bot_passenger.lua, 94) docks at itself; in a mission that carries no passengers this rule does
        lua, g = world(**{'class': 'ship', 'dist': 4000.0, 'objtype': 'dockat'})
        lua.execute("W.also[777]='ship_l'")
        self.assertIn('action=passenger_dock_ship_to=777_try=1_dock_start_autopilot', lua.eval('reading(10)'))
        lua, g = world(**{'class': 'ship', 'subtype': 'generic', 'dist': 4000.0, 'objtype': 'dockat'})
        lua.execute("W.also[777]='ship_l'")
        self.assertIn('action=dock_ship=777_flight=1_dock_start_autopilot', lua.eval('reading(10)'))
        for subtype in ('transport', 'generic'):                    # a small ship: neither docks, the approach flies
            lua, g = world(**{'class': 'ship', 'subtype': subtype, 'dist': 4000.0, 'objtype': 'dockat'})
            self.assertIn('action=autopilot', lua.eval('reading(10)'), subtype)
            self.assertEqual(calls(g, 'ui:DockKit'), [], subtype)

    def test_a_talkto_station_is_docked_at_and_a_plain_station_target_is_not(self):
        lua, g = world(**{'class': 'station', 'subtype': 'generic', 'dist': 5000.0, 'objtype': 'talkto'})
        self.assertIn('action=dock_station=777_flight=1', lua.eval('reading(10)'))
        lua, g = world(**{'class': 'station', 'subtype': 'generic', 'dist': 5000.0})
        self.assertIn('action=near', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:DockKit'), [])

    def test_people_it_does_not_dock_for(self):
        lua, g = world(dist=300.0)
        lua.execute('W.containers[777]=555')                        # aboard the player's own ship
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))
        lua, g = world(dist=3000.0)
        lua.execute("W.containers[777]=801 W.cclass[801]='ship'")   # the pilot of a small ship
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        lua, g = world(dist=3000.0, enemy=True)                     # a person to fight
        lua.execute('W.containers[777]=800')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'ui:DockKit'), [])
        lua, g = world(dist=3000.0)                                 # no container read: the built-ins as before
        lua.execute('C.GetContextByClass=nil')
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])


class UndockTests(unittest.TestCase):
    """Docked where the objective is not: the docked menu's Undock, again, then the autopilot."""

    def test_a_place_objective_undocks_before_the_guidance_flight_and_tries_the_next_way(self):
        lua, g = world(target=0, subtype='patrol', docked=True)
        lua.execute('W.containers[555]=900')
        self.assertIn('action=undock_granted_try=1_dock=900', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), [])                    # not the guidance while docked
        self.assertIn('action=undock_wait_try=1', lua.eval('reading(20)'))
        for tick in range(30, 60, 10):
            lua.eval('reading(%d)' % tick)                          # the same row: not repeated
        self.assertEqual(calls(g, 'undock'), ['undock'])
        lua.eval('reading(60)')                                     # still docked: the same call again
        self.assertEqual(calls(g, 'undock'), ['undock', 'undock'])
        for tick in range(70, 110, 10):
            lua.eval('reading(%d)' % tick)
        self.assertIn('action=undock_granted_try=3', lua.eval('reading(110)'))
        self.assertEqual(calls(g, 'undock'), ['undock', 'undock', 'undock'])
        self.assertEqual(calls(g, 'toggle'), [])                    # never Shift+A while docked
        lua.execute('W.docked=false AP=false')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(120)'))

    def test_an_object_target_elsewhere_ends_with_the_autopilot_to_it(self):
        lua, g = world(**{'class': 'station', 'subtype': 'generic', 'dist': 20000.0, 'docked': True})
        lua.execute('W.containers[555]=900')
        for tick in range(10, 120, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'undock'), ['undock', 'undock'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_objectives_done_docked_stay(self):
        for objtype in ('wait', 'talkto', 'craft'):
            lua, g = world(target=0, docked=True, objtype=objtype)
            lua.execute('W.containers[555]=900')
            lua.eval('reading(10)')
            self.assertEqual(calls(g, 'undock'), [], objtype)
        lua, g = world(**{'class': 'npc', 'docked': True, 'objtype': 'wait'})   # a passenger walking aboard
        lua.execute('W.containers[555]=900 W.containers[777]=800')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'undock'), [])

    def test_the_target_here_stays_and_an_undock_objective_leaves(self):
        lua, g = world(**{'class': 'station', 'subtype': 'deliver', 'docked': True, 'dist': 500.0})
        lua.execute('W.containers[555]=777')                        # docked at the target station
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'undock'), [])
        lua, g = world(**{'class': 'station', 'subtype': 'deliver', 'docked': True, 'dist': 500.0, 'objtype': 'undock'})
        lua.execute('W.containers[555]=777')
        self.assertIn('action=undock_granted', lua.eval('reading(10)'))

    def test_the_own_ship_as_target_stays(self):
        lua, g = world(**{'class': 'ship', 'target': 555, 'docked': True, 'dist': 0.0})
        lua.execute('W.containers[555]=900')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'undock'), [])

    def test_a_talk_with_the_target_person_stays(self):
        # called by comm from another station: the talk goes on, the ship stays where it is
        lua, g = world(dist=5200.0, docked=True)
        lua.execute('W.containers[777]=800 W.containers[555]=900')
        lua.execute(TALKING % '777')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'undock'), [])

    def test_a_talk_that_is_over_does_not_hold_the_ship_for_a_place(self):
        # the review's probe: the talk at the person's station worked, then the objective turned into a flight
        lua, g = world(dist=300.0, docked=True)
        lua.execute('W.containers[777]=800 W.containers[555]=800')
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))
        lua.execute("W.target=0 W.objtype='flyto'")
        row = lua.eval('reading(20)')
        self.assertIn('action=undock_granted_try=1_dock=800', row)
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertEqual(calls(g, 'toggle'), [])                    # not the guidance while docked

    def test_a_talk_that_is_over_does_not_hold_the_ship_for_another_station(self):
        lua, g = world(dist=300.0, docked=True)
        lua.execute('W.containers[777]=800 W.containers[555]=800')
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))
        lua.execute("W.target=901 W.class='station' W.subtype='generic' W.dist=20000 W.objtype='dockat'")
        row = lua.eval('reading(20)')
        self.assertIn('action=undock_granted_try=1_dock=800', row)

    def test_the_dock_rule_stands_aside_for_a_talk_with_the_person_not_docked(self):
        lua, g = world(dist=5200.0)
        lua.execute('W.containers[777]=800 W.cdist[800]=5000')
        lua.execute(TALKING % '777')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'ui:DockKit'), [])
        lua, g = world(dist=5200.0)                                 # a talk with someone else: it docks
        lua.execute('W.containers[777]=800 W.cdist[800]=5000')
        lua.execute(TALKING % '41')
        self.assertIn('action=dock_person=800_flight=1', lua.eval('reading(10)'))

    def test_on_foot_objectives_at_a_dock_stay_and_do_not_press_the_guidance(self):
        # GMC_Retrieve_Dead_Drop: pickup with no object, the crate inside the dead drop the ship is docked at. The
        # waits are other rules' since the behaviours were merged: a transport mission's wait and embark are rule
        # passenger's (94), any other mission's wait the hold's (98); both stay docked as this rule (99) would
        cases = (('pickup', 'transport', 'action=dock_stay_objtype=pickup_dock=900'),
                 ('hack', 'transport', 'action=dock_stay_objtype=hack_dock=900'),
                 ('sabotage', 'transport', 'action=dock_stay_objtype=sabotage_dock=900'),
                 ('wait', 'transport', 'action=passenger_hold_wait'),
                 ('embark', 'transport', 'action=passenger_hold_embark'),
                 ('wait', 'plot', 'action=hold_wait_stay_docked'))
        for objtype, subtype, answer in cases:
            lua, g = world(target=0, docked=True, objtype=objtype, subtype=subtype)
            lua.execute('W.containers[555]=900')
            row = lua.eval('reading(10)')
            self.assertIn(answer, row, (objtype, subtype))
            self.assertEqual(calls(g, 'undock'), [], objtype)
            self.assertEqual(calls(g, 'toggle'), [], objtype)

    def test_an_unknown_objective_type_leaves_only_the_dock_where_the_mission_began(self):
        for objtype in ('', 'custom'):
            lua, g = world(target=0, docked=True, objtype=objtype)  # a docked start: it leaves
            lua.execute('W.containers[555]=900')
            self.assertIn('action=undock_granted_try=1_dock=900', lua.eval('reading(10)'), objtype)
            lua, g = world(target=0, objtype=objtype)               # began in space, docked later: it stays
            lua.execute('W.containers[555]=900')
            lua.eval('reading(10)')
            lua.execute('W.docked=true')
            lua.eval('reading(20)')
            self.assertEqual(calls(g, 'undock'), [], objtype)

    def test_a_target_aboard_the_own_ship_stays(self):
        # a passenger who has walked in: the person's container is the player's ship
        lua, g = world(dist=20.0, docked=True)
        lua.execute('W.containers[777]=555 W.containers[555]=800')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'undock'), [])
        lua.execute("W.target=901 W.class='station' W.subtype='generic' W.dist=20000 W.objtype='dockat'")
        self.assertIn('action=undock_granted', lua.eval('reading(20)'))   # the next step elsewhere leaves

    def test_not_docked_nothing_changes(self):
        lua, g = world(target=0, subtype='patrol')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), [])


if __name__ == '__main__':
    unittest.main()
