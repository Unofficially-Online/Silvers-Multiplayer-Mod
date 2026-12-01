"""Rule passenger (tools/dev/native_gate_bot_passenger.lua). Mocked: tests/mission_bot_harness.py (the order of the
calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The passenger (the objective's target 777, a person) waits in station 3000; the destination is ship 4000, a capital
# ship (GM_Transport_Passengers' destinations are L/XL ships: the rule docks only where a ship can dock); the player's
# ship is 555 (docked where W.ship_in says while W.docked). The stock texts: 'Come aboard' (30101/403), 'Goodbye'
# (1002/2), the wait objective 'Wait for the passenger' (30004/5106). The stock ship menu: MENU (rows 3: the own ship,
# 4: another player's ship).
PASSENGER_WORLD = r'''
      W.class='npc'
      W.subtype='transport'
      W.text='Pickup: Otman'
      W.npc_in='3000'
      W.ship_in='3000'
      W.objtype='pickup_person'
      C.GetActiveObjectiveType=function() return W.objtype end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==3000 then return c=='station' end
        if n==4000 then return c=='ship' or c=='ship_l' end
        if n==555 then return c=='ship' end
        return base_class(id,c)
      end
      env.GetContextByClass=function(id,class,self)
        if ids[id]=='777' and W.npc_in then return make_id(W.npc_in) end
        if ids[id]=='555' and W.docked and W.ship_in then return make_id(W.ship_in) end
        return nil
      end
      env.ReadText=function(page,id)
        if page==30101 and id==403 then return 'Come aboard' end
        if page==1002 and id==2 then return 'Goodbye' end
        if page==30004 and id==5106 then return 'Wait for the passenger' end
        if page==30135 and id==120 then return 'Deliver...' end
        return 'text '..page..'/'..id
      end
      MENU={name='PlatformUndockMenu',shown=false,mode='movepassenger',defaulttable='ships',
        rowDataMap={ships={[3]=555,[4]=556}},modeparam={{[555]=true,[556]=true}}}
      MENU.onRowChanged=function(row,data,table_name)
        note('row:'..row..':'..data..':'..table_name)
        MENU.destination=data
      end
      MENU.onSelectElement=function()
        note('select:'..tostring(MENU.destination))
        if MENU.closes then
          MENU.shown=false
        end
      end
      MENU.closes=true
      env.Helper={closeMenu=function(menu,why)
        note('close:'..why)
        menu.shown=false
      end}
      tools.menu=function(name)
        if name=='PlatformUndockMenu' then
          return MENU
        end
      end
'''


def passenger(**world):
    return bot(PASSENGER_WORLD, **world)


class PassengerPickupTests(unittest.TestCase):
    """The pickup: dock at the passenger's container, talk, "come on board", the own ship in the stock menu."""

    def test_away_from_the_passenger_it_docks_at_their_station_not_the_autopilot_to_the_person(self):
        lua, g = passenger(dist=4626.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=passenger_dock_passenger_to=3000_try=1_dock_start_autopilot', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:3000'])
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])

    def test_docked_there_it_talks_chooses_come_on_board_and_picks_its_own_ship(self):
        lua, g = passenger(dist=50.0, docked=True)
        self.assertIn('action=passenger_talk_npc=777_at=3000_try=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])
        lua.execute("W.options={'Come aboard','Goodbye'}")
        self.assertIn('action=passenger_board_choice=1_by=text_npc=777', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), ['choose:1'])
        lua.execute("MENU.shown=true")                              # the MD opens the stock ship menu
        self.assertIn('action=passenger_ship_pick_ship=555_row=3_allowed=true', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'row') + calls(g, 'select'), ['row:3:555:ships', 'select:555'])
        self.assertEqual(calls(g, 'undock'), [])                    # it stayed docked for the boarding

    def test_a_known_passenger_talk_takes_the_only_choice_that_is_not_goodbye(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.eval('reading(10)')
        lua.execute("W.options={'Goodbye','Bring me along'}")
        self.assertIn('action=passenger_board_choice=2_by=only', lua.eval('reading(20)'))

    def test_a_talk_without_the_choice_is_cancelled_and_started_again(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.eval('reading(10)')
        self.assertIn('action=passenger_talk_wait_npc=777', lua.eval('reading(20)'))
        lua.eval('reading(30)')
        self.assertIn('action=passenger_talk_cancel_npc=777_no_choice', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])
        self.assertIn('action=passenger_talk_npc=777_at=3000_try=2', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:777', 'talk:777'])

    def test_a_ship_menu_that_stays_after_the_pick_is_closed_and_the_talk_taken_again(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.execute("MENU.closes=false")                            # the own ship is not of an allowed size
        lua.eval('reading(10)')
        lua.execute("W.options={'Come aboard','Goodbye'}")
        lua.eval('reading(20)')
        lua.execute("MENU.shown=true;W.options={}")
        self.assertIn('ship_pick', lua.eval('reading(30)'))
        self.assertIn('action=passenger_menu_close_stayed=1_ok=true', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'close'), ['close:close'])
        self.assertIn('action=passenger_talk_npc=777', lua.eval('reading(50)'))

    def test_the_own_ship_not_in_the_menu_is_said(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.execute("MENU.rowDataMap={ships={[4]=556}}")
        lua.eval('reading(10)')
        lua.execute("W.options={'Come aboard','Goodbye'}")
        lua.eval('reading(20)')
        lua.execute("MENU.shown=true;W.options={}")
        self.assertIn('action=passenger_ship_not_listed_ship=555_listed=1', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'select'), [])

    def test_choices_that_never_bring_the_ship_menu_end_in_a_hold(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.execute("W.options={'Come aboard','Goodbye'}")
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 300, 10)]
        self.assertEqual(len(calls(g, 'choose')), 4)
        last = [row for row in rows if row][-1]                    # (a row that says the same again is not repeated)
        self.assertIn('action=passenger_hold_no_ship_menu', last)

    def test_a_choice_seen_before_the_ship_is_docked_there_ends_the_talk_and_docks_first(self):
        # GMC_Improve_Station_Defences: generic/deliver, the specialist talked to by the built-in npc rule (comm)
        lua, g = passenger(dist=50.0, subtype='deliver', objtype='talkto')
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))
        lua.execute("W.options={'Come aboard','Goodbye'}")
        self.assertIn('action=passenger_talk_cancel_npc=777_not_docked_at=3000', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), [])
        lua.execute("W.options={}")
        self.assertIn('action=passenger_dock_passenger_to=3000', lua.eval('reading(30)'))


class PassengerWaitAndDeliveryTests(unittest.TestCase):
    """The wait for the boarding, and the docking at the destination ship."""

    def test_the_wait_objective_holds_still_without_the_guidance_autopilot(self):
        lua, g = passenger(target=0, objtype='wait', docked=True, text='Wait for the passenger')
        self.assertIn('action=passenger_hold_wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), [])
        self.assertEqual(calls(g, 'undock'), [])

    def test_the_wait_text_holds_when_the_objective_type_is_not_read(self):
        lua, g = passenger(target=0, objtype=None, docked=True, text='Wait for the passenger')
        self.assertIn('action=passenger_hold_wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), [])

    def test_embark_on_the_own_ship_holds(self):
        lua, g = passenger(target=555, objtype='embark', docked=True, dist=0.0)
        self.assertIn('action=passenger_hold_embark', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_the_destination_ship_undock_then_dock_and_a_failed_flight_is_flown_again(self):
        lua, g = passenger(target=4000, objtype='dockat', docked=True, dist=5000.0, text='Dock at: Heracles')
        self.assertIn('action=passenger_undock_from=3000_answer=granted', lua.eval('reading(10)'))
        self.assertIn('action=passenger_undocking_from=3000', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])           # asked once while it leaves
        g.W.docked = False
        lua.execute('X4LAN_MISSION_BOT.BOT_DOCK_LIMIT=3')
        self.assertIn('action=passenger_dock_ship_to=4000_try=1_dock_start_autopilot', lua.eval('reading(30)'))
        for tick in (31, 32, 33):
            lua.eval('reading(%d)' % tick)                          # the flight ends at its limit, undocked
        self.assertIn('action=passenger_dock_ship_to=4000_try=2', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:4000', 'autopilot:4000'])

    def test_a_far_destination_ship_gets_the_autopilot_first_and_the_docking_flight_within_range(self):
        lua, g = passenger(target=4000, objtype='dockat', dist=20000.0, text='Dock at: Heracles')
        self.assertIn('action=passenger_fly_ship_to=4000_distance=20000', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:4000'])
        self.assertIn('action=passenger_flying_to=4000', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:4000'])   # asked once while it flies
        self.assertEqual(calls(g, 'ui:DockKit'), [])
        g.W.dist = 5000.0
        self.assertIn('action=passenger_dock_ship_to=4000_try=1', lua.eval('reading(30)'))

    def test_a_destination_in_another_sector_gets_the_autopilot(self):
        other_sector = PASSENGER_WORLD + r'''
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if ids[id]=='4000' and a=='sector' then return 's2',false end
        return base_data(id,a,b)
      end
'''
        lua, g = bot(other_sector, target=4000, objtype='dockat', dist=500.0, text='Dock at: Heracles')
        self.assertIn('action=passenger_fly_ship_to=4000', lua.eval('reading(10)'))

    def test_docking_flights_that_keep_ending_undocked_end_in_a_give_up(self):
        lua, g = passenger(target=4000, objtype='dockat', dist=5000.0, text='Dock at: Heracles')
        lua.execute('X4LAN_MISSION_BOT.BOT_DOCK_LIMIT=3')
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 400)]
        self.assertTrue(any('action=passenger_dock_ship_to=4000_try=4' in (row or '') for row in rows))
        self.assertFalse(any('try=5' in (row or '') for row in rows))
        self.assertIn('action=passenger_dock_give_up_to=4000_flights=4', [row for row in rows if row][-1])

    def test_docked_at_the_destination_ship_it_waits(self):
        lua, g = passenger(target=4000, objtype='dockat', docked=True, ship_in='4000')
        self.assertIn('action=passenger_docked_at=4000', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), [])


class PassengerNotTakenTests(unittest.TestCase):
    """What the rule leaves to the others."""

    def test_a_ship_menu_it_did_not_ask_for_is_left_alone(self):
        # (multiplayer: another player's passenger menu on this client's screen)
        lua, g = passenger(dist=50.0, docked=True)
        lua.execute("MENU.shown=true")
        self.assertIn('action=passenger_talk', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'select'), [])

    def test_a_choice_in_a_talk_it_did_not_start_is_left_alone(self):
        lua, g = passenger(target=4000, objtype='dockat', dist=20000.0)
        lua.execute("W.options={'Come aboard','Goodbye'}")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'choose'), [])

    def test_a_station_talk_of_the_station_rule_is_not_answered_with_the_passenger_choice(self):
        lua, g = passenger(target=3000, subtype='deliver', objtype='deliver', dist=500.0, docked=True)
        lua.execute("W.class='station'")
        lua.execute("W.refs={{'inventory_wares','inv_spaceweed'}}")
        lua.execute("W.npcs={make_id('41')}")
        lua.eval('reading(10)')                                     # the station rule's docking flight
        lua.eval('reading(11)')
        # an item delivery at a station: its people are asked by the hand-in rule (native_gate_bot_handin.lua, 95, the
        # owner of item hand-ins) now, no longer by the built-in station rule; the passenger rule still stays out
        self.assertIn('action=handin_talk_start_npc=41_station=3000', lua.eval('reading(20)'))
        lua.execute("W.options={'Come aboard','Goodbye'}")
        self.assertNotIn('passenger', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'choose'), [])

    def test_a_talkto_of_another_mission_is_left_to_the_npc_rule_from_the_first_reading(self):
        lua, g = passenger(dist=50.0, docked=True, subtype='deliver', objtype='talkto')
        lua.execute("W.options={'Deliver...','Goodbye'}")
        row = lua.eval('reading(10)')
        self.assertNotIn('action=passenger', row)
        self.assertIn('action=talk_start_npc=777', row)
        self.assertIn('action=talk_choice=1_list', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'cancel'), [])                    # the mission's own dialog is not cancelled
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_a_transport_pickup_never_takes_the_deliver_list_as_come_on_board(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.eval('reading(10)')
        lua.execute("W.options={'Deliver...','Goodbye'}")
        self.assertIn('action=passenger_talk_wait', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), [])

    def test_the_start_station_is_left_to_the_station_rule(self):
        lua, g = passenger(target=3000, objtype='dockat', dist=5000.0)
        lua.execute("W.class='station'")
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_start_autopilot', row)
        self.assertNotIn('passenger', row)

    def test_a_ship_to_fight_and_a_person_of_a_deliver_mission_are_not_taken(self):
        lua, g = passenger(target=4000, objtype='destroy', subtype='destroy', dist=800.0)
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')
        lua, g = passenger(dist=50.0, subtype='deliver', objtype='deliver')
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))

    def test_a_transport_mission_far_from_a_destination_ship_of_an_escort_is_not_taken(self):
        lua, g = passenger(target=4000, objtype='escort', subtype='escort', dist=20000.0)
        lua.execute("W.subtype='escort'")
        self.assertIn('action=autopilot', lua.eval('reading(10)'))



# GMC_Improve_Station_Defences: generic/deliver; its name is the stock text 30230/1001.
GMC_NAME = r'''
      MISSIONS[1].name='Improve Station Defences'
      local passenger_read=env.ReadText
      env.ReadText=function(page,id)
        if page==30230 and id==1001 then return 'Improve Station Defences' end
        if page==30230 and id==1111 then return 'Come with me' end
        return passenger_read(page,id)
      end
'''


class PassengerLaterObjectiveTests(unittest.TestCase):
    """After the pickup: the same person under another objective is another rule's; the person aboard is not docked
    at."""

    def test_after_the_pickup_a_deliver_objective_on_the_same_person_reaches_the_npc_rule(self):
        # GMC_Improve_Station_Defences step 5: the hand-in of the items to the specialist the ship brought
        lua, g = passenger(dist=50.0, docked=True, subtype='deliver', objtype='talkto')
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(10)'))      # the npc rule's talk
        lua.execute("W.options={'Come aboard','Goodbye'}")
        self.assertIn('action=passenger_board_choice=1_by=text_npc=777', lua.eval('reading(20)'))
        lua.execute("MENU.shown=true;W.options={}")
        self.assertIn('action=passenger_ship_pick_ship=555', lua.eval('reading(30)'))
        lua.execute("W.objtype='deliver';W.options={'Deliver...','Goodbye'}")
        g.W.subtype = 'deliver'
        first = lua.eval('reading(40)')
        self.assertIn('action=talk_start_npc=777', first)
        self.assertIn('action=talk_choice=1_list', lua.eval('reading(50)'))
        rows = [lua.eval('reading(%d)' % tick) for tick in range(60, 200, 10)]
        self.assertFalse(any('action=passenger' in (row or '') for row in rows + [first]))
        self.assertEqual(calls(g, 'choose'), ['choose:1', 'choose:1'])           # come on board, then the list

    def test_its_own_talk_is_ended_when_the_objective_moves_on_from_the_pickup(self):
        lua, g = passenger(dist=50.0, docked=True)
        lua.eval('reading(10)')                                     # the rule's own talk
        lua.execute("W.objtype='deliver'")
        self.assertIn('action=passenger_talk_end_npc=777_objective=deliver', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])

    def test_the_passenger_aboard_the_own_ship_is_held_not_docked_at(self):
        lua, g = passenger(dist=0.0, docked=True, objtype=None, npc_in='555')
        self.assertIn('action=passenger_hold_aboard', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), [])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_a_dockat_objective_on_the_person_is_not_taken(self):
        lua, g = passenger(dist=0.0, docked=True, objtype='dockat', npc_in='555')
        row = lua.eval('reading(10)')
        self.assertNotIn('action=passenger', row)
        self.assertEqual(calls(g, 'undock'), [])

    def test_docked_where_the_container_cannot_be_read_it_does_not_undock(self):
        lua, g = passenger(dist=50.0, docked=True, ship_in=None)
        self.assertIn('action=passenger_hold_dock_unread', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), [])
        lua, g = passenger(target=4000, objtype='dockat', docked=True, ship_in=None, dist=5000.0)
        self.assertIn('action=passenger_hold_dock_unread', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), [])


class PassengerKnownMissionTests(unittest.TestCase):
    """How the rule knows a passenger mission, and the stock texts it knows."""

    def test_gmc_is_known_by_its_name_and_docks_at_the_specialists_station(self):
        lua, g = bot(PASSENGER_WORLD + GMC_NAME, dist=4626.0, subtype='deliver', objtype='talkto')
        self.assertIn('action=passenger_dock_passenger_to=3000_try=1', lua.eval('reading(10)'))

    def test_gmc_docked_there_talks_and_takes_its_come_on_board_text(self):
        lua, g = bot(PASSENGER_WORLD + GMC_NAME, dist=50.0, docked=True, subtype='deliver', objtype='talkto')
        self.assertIn('action=passenger_talk_npc=777_at=3000_try=1', lua.eval('reading(10)'))
        lua.execute("W.options={'Come with me','Goodbye'}")
        self.assertIn('action=passenger_board_choice=1_by=text', lua.eval('reading(20)'))

    def test_gmc_without_its_text_takes_no_other_choice(self):
        # (generic/deliver: no "only choice" fallback; a manager's snitch choice is not come on board)
        lua, g = bot(PASSENGER_WORLD + GMC_NAME, dist=50.0, docked=True, subtype='deliver', objtype='talkto')
        lua.eval('reading(10)')
        lua.execute("W.options={'Bring me along','Goodbye'}")
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'choose'), [])

    def test_talks_that_never_show_the_choice_give_the_person_back(self):
        lua, g = passenger(dist=50.0, docked=True)
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 200, 10)]
        self.assertTrue(any('action=passenger_give_up_npc=777_talks=3_no_choice' in (row or '') for row in rows))
        given_back = rows.index(next(row for row in rows if row and 'give_up' in row))
        self.assertFalse(any('action=passenger' in (row or '') for row in rows[given_back + 1:]))
        # the rule's three talks, then the built-in npc rule's own one
        self.assertEqual(calls(g, 'talk:'), ['talk:777', 'talk:777', 'talk:777', 'talk:777'])

    def test_the_stock_come_on_board_texts_include_the_late_variants_and_the_war_guild(self):
        lua, g = passenger()
        have = lua.eval("""(function()
          local out={}
          for _,pair in ipairs(X4LAN_MISSION_BOT.BOT_PASSENGER_CHOICES) do
            out[#out+1]=pair[1]..'/'..pair[2]
          end
          return table.concat(out,' ')
        end)()""").split()
        for pair in ('30101/103', '30101/2403', '30101/3003', '30101/3103', '30101/3203', '30230/1111', '30231/301',
                     '30210/104003', '30216/104003'):
            self.assertIn(pair, have)


if __name__ == '__main__':
    unittest.main()
