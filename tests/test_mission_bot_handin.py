"""Rule handin (tools/dev/native_gate_bot_handin.lua): items handed to a person (GM_BringItems). Mocked:
tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The person (777, class npc) is on station 888; the player's ship (555) docks there. W.inv is the player's inventory
# (nil: unreadable), W.objtype X4's active objective type, W.options the dialog's options ({text, selectable}).
HANDIN_WORLD = r'''
      W.objtype='deliver'
      W.container=888
      W.parent=0
      W.cdist=20000.0
      W.inv={}
      W.dialog={}
      W.dock_result='docked'
      C.GetActiveObjectiveType=function() return W.objtype end
      env.GetPlayerInventory=function()
        if W.inv==nil then
          error('no inventory')
        end
        return W.inv
      end
      C.GetContextByClass=function(id,class,self)
        local n=tonumber(id)
        if n==777 then
          return (W.container or 0)+0ULL
        end
        if n==555 then
          return (W.parent or 0)+0ULL
        end
        return 0ULL
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        if tonumber(id)==888 then
          return c==(W.container_class or 'station')
        end
        return base_class(id,c)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        if tonumber(b)==888 then
          return W.cdist
        end
        return base_distance(a,b)
      end
      local texts={['30135/120']='Deliver...',['1002/3000413']='Hand over all items',['1002/12025']='More...',['1002/20']='Back'}
      env.ReadText=function(page,id) return texts[page..'/'..id] end
      env.GetDialogOption=function(i)
        local o=W.dialog[i]
        if o then
          return o[1],o[2]
        end
        return '',false
      end
      -- the docking flight: one step, then docked (or not: W.dock_result)
      X4LAN_UI_REPLAY_CORE.dock_fly=function(tools,station,limit)
        local F={done=false}
        function F.start()
          note('dockfly:'..station)
          return 'flight'
        end
        function F.step(i)
          F.done=true
          if W.dock_result=='docked' then
            W.docked=true
            W.parent=tonumber(station)
            F.docked_at=i
          end
          return W.dock_result
        end
        return F
      end
'''


def world(**extra):
    settings = dict(subtype='deliver', class_='npc', target=777, cur=0, max=0, dist=20000.0,
                    text='Ware inv_herbicide (0 / 25)')
    settings.update(extra)
    if 'class_' in settings:
        settings['class'] = settings.pop('class_')
    lua, g = bot(HANDIN_WORLD, **settings)
    lua.execute("W.refs={{'inventory_wares','inv_herbicide'}}")
    return lua, g


def gifts(g):
    return calls(g, 'ui:BotGive')


class AmountTests(unittest.TestCase):
    """The full amount from the objective's text, given again while the inventory is short."""

    def test_the_acquire_objective_waits_for_the_core_gift_then_gives_the_shortfall(self):
        lua, g = world(target=0, objtype='acquire_ware')
        row = lua.eval('reading(10)')
        self.assertIn('action=handin_acquire_inv_herbicide=0/25', row)
        self.assertEqual(gifts(g), ['ui:BotGive:inv_herbicide=12:item'])   # the core's one gift, nothing of ours yet
        self.assertEqual(calls(g, 'toggle'), [])                           # no guidance flight to nowhere
        lua.execute("W.inv={inv_herbicide={amount=12}}")
        lua.eval('reading(20)')
        lua.eval('reading(30)')
        self.assertEqual(len(gifts(g)), 1)                                  # waiting for the gift to show
        row = lua.eval('reading(40)')
        self.assertIn('give_inv_herbicide=15_held=12_wanted=25', row)
        self.assertEqual(gifts(g), ['ui:BotGive:inv_herbicide=12:item', 'ui:BotGive:inv_herbicide=15:item'])

    def test_an_unreadable_inventory_is_read_from_the_texts_count(self):
        lua, g = world(target=0, objtype='acquire_ware', text='Ware inv_herbicide (12 / 25)')
        lua.execute('W.inv=nil')
        for tick in (10, 20, 30):
            lua.eval('reading(%d)' % tick)
        row = lua.eval('reading(40)')
        self.assertIn('give_inv_herbicide=15_held=12_wanted=25', row)

    def test_a_place_objective_short_by_its_text_is_an_acquire_without_the_objective_type(self):
        lua, g = world(target=0, objtype=None, text='Ware inv_herbicide (3 / 25)')
        self.assertIn('action=handin_acquire', lua.eval('reading(10)'))

    def test_the_objective_type_without_the_underscore_is_an_acquire_too(self):
        lua, g = world(target=0, objtype='acquireware')
        self.assertIn('action=handin_acquire', lua.eval('reading(10)'))

    def test_the_crew_acquire_objective_is_no_item_hand_in(self):
        lua, g = world(target=0, objtype='acquire_crew', text='Hire crew (0 / 5)')
        self.assertNotIn('handin', lua.eval('reading(10)'))

    def test_the_gifts_stop_at_the_limit(self):
        lua, g = world(target=0, objtype='acquire_ware')
        lua.execute("W.inv={inv_herbicide={amount=0}}")                     # nothing ever shows
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 260, 10)]
        self.assertEqual(len(gifts(g)), 1 + 4)                              # the core's and BOT_HANDIN_GIVES of ours
        self.assertTrue(any(row and 'give_limit_inv_herbicide' in row for row in rows))

    def test_enough_held_gives_nothing(self):
        lua, g = world(target=0, objtype='acquire_ware')
        lua.execute("W.inv={inv_herbicide={amount=30}}")
        for tick in range(10, 80, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(len(gifts(g)), 1)


class PersonTests(unittest.TestCase):
    """A person target: the autopilot to the person's station, the docking flight there, the talk docked."""

    def test_far_from_the_persons_station_the_autopilot_flies_to_the_station(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)')
        lua.execute("W.inv={inv_herbicide={amount=27}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=handin_autopilot_station=888_distance=20000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:888'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:888'])          # flying already: not asked again

    def test_the_deliver_objective_is_taken_in_a_mission_without_hand_in_type_words(self):
        lua, g = world(subtype='transport', objtype='deliver', text='Ware inv_herbicide (25 / 25)')
        lua.execute("W.inv={inv_herbicide={amount=27}}")
        self.assertIn('action=handin_autopilot_station=888', lua.eval('reading(10)'))

    def test_without_an_objective_type_a_text_naming_the_item_is_taken(self):
        lua, g = world(objtype=None, text='Bring Ware inv_herbicide to Someone')
        lua.execute("W.inv={inv_herbicide={amount=27}}")
        self.assertIn('action=handin_autopilot_station=888', lua.eval('reading(10)'))

    def test_in_docking_range_it_docks_and_docked_it_talks_without_undocking(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', cdist=5000.0)
        lua.execute("W.inv={inv_herbicide={amount=27}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=handin_dock_station=888_try=1_dock_start_flight', row)
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:888'])
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])
        lua.eval('reading(11)')                                             # the flight docks
        row = lua.eval('reading(20)')
        self.assertIn('action=handin_talk_start_npc=777_docked=888', row)
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])
        self.assertEqual(calls(g, 'undock'), [])

    def test_docked_where_the_person_is_after_the_target_turned_into_the_person_it_stays(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', docked=True)
        lua.execute("W.inv={inv_herbicide={amount=27}};W.parent=888")
        row = lua.eval('reading(10)')
        self.assertIn('handin_talk_start_npc=777_docked=888', row)
        self.assertEqual(calls(g, 'undock'), [])

    def test_flights_that_do_not_dock_end_in_the_comm_talk(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', cdist=5000.0)
        lua.execute("W.inv={inv_herbicide={amount=27}};W.dock_result='limit'")
        self.assertIn('handin_dock_station=888_try=1', lua.eval('reading(10)'))
        lua.eval('reading(11)')
        self.assertIn('handin_dock_station=888_try=2', lua.eval('reading(20)'))
        lua.eval('reading(21)')
        row = lua.eval('reading(30)')
        self.assertIn('handin_talk_start_npc=777_comm_docks=2', row)

    def test_a_person_on_a_ship_is_flown_to_and_called_without_docking(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', cdist=5000.0)
        lua.execute("W.inv={inv_herbicide={amount=27}};W.container_class='ship'")
        self.assertIn('action=handin_autopilot_ship=888', lua.eval('reading(10)'))
        g.W.cdist = 800.0
        self.assertIn('action=handin_talk_start_npc=777_comm_ship=888', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'dockfly'), [])

    def test_a_person_without_a_container_is_called_where_the_ship_is(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)')
        lua.execute("W.inv={inv_herbicide={amount=27}};W.container=nil")
        self.assertIn('action=handin_talk_start_npc=777', lua.eval('reading(10)'))

    def test_docked_at_another_station_it_undocks_before_the_flight(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', cdist=5000.0, docked=True)
        # the docking flight's docked_at names the person's station, but the ship sits at 999
        lua.execute("W.inv={inv_herbicide={amount=27}};W.parent=999;B.docked_at='888'")
        row = lua.eval('reading(10)')
        self.assertIn('action=handin_undock_from=999_for=station=888_answer=granted', row)
        self.assertNotIn('docked=888', row)
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertEqual(calls(g, 'dockfly'), [])
        self.assertEqual(calls(g, 'talk:'), [])
        self.assertIn('action=handin_undocking_from=999', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])                    # asked once, the ship is leaving
        lua.execute("W.docked=false;W.parent=0")
        self.assertIn('action=handin_dock_station=888_try=1', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:888'])

    def test_docked_at_another_station_far_away_it_undocks_before_the_autopilot(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', docked=True)
        lua.execute("W.inv={inv_herbicide={amount=27}};W.parent=999")
        self.assertIn('action=handin_undock_from=999', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), [])


class TalkTests(unittest.TestCase):
    """The talk through the 'Deliver...' sub-list to the hand-in choice, and the next try when it moved nothing."""

    def docked(self):
        lua, g = world(text='Ware inv_herbicide (25 / 25)', docked=True)
        lua.execute("W.inv={inv_herbicide={amount=27}};W.parent=888")
        self.assertIn('handin_talk_start_npc=777', lua.eval('reading(10)'))
        return lua, g

    def test_the_sub_list_is_followed_to_the_ware_choice_and_the_talk_is_closed(self):
        lua, g = self.docked()
        lua.execute("W.dialog={{'Deliver...',true},{'Leave',true}}")
        self.assertIn('action=handin_talk_choice=1_list', lua.eval('reading(20)'))
        lua.execute("W.dialog={{'Hand over all items',true},{'Hand over 25 Ware inv_herbicide',true},{'Back',true}}")
        row = lua.eval('reading(30)')
        self.assertIn('action=handin_talk_choice=2_ware=Ware_inv_herbicide', row)
        self.assertEqual(calls(g, 'choose'), ['choose:1', 'choose:2'])
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])                   # the same talk throughout
        lua.execute("W.text='Ware inv_herbicide (0 / 0)';W.inv={inv_herbicide={amount=2}}")
        row = lua.eval('reading(40)')
        self.assertIn('action=handin_talk_end_npc=777_moved=true', row)
        self.assertEqual(calls(g, 'cancel'), ['cancel'])

    def test_a_choice_that_moved_nothing_takes_the_batch_choice_next_time(self):
        lua, g = self.docked()
        lua.execute("W.dialog={{'Deliver...',true}}")
        lua.eval('reading(20)')
        lua.execute("W.dialog={{'Hand over all items',true},{'Hand over 25 Ware inv_herbicide',true}}")
        self.assertIn('choice=2_ware', lua.eval('reading(30)'))
        self.assertIn('handin_talk_end_npc=777_moved=false', lua.eval('reading(40)'))
        rows = [lua.eval('reading(%d)' % tick) for tick in range(50, 120, 10)]
        self.assertTrue(any(row and 'handin_retalk' in row for row in rows))
        self.assertEqual(calls(g, 'talk:'), ['talk:777', 'talk:777'])       # asked again after BOT_HANDIN_RETALK
        lua.execute("W.dialog={{'Deliver...',true}}")
        self.assertIn('choice=1_list', lua.eval('reading(200)'))
        lua.execute("W.dialog={{'Hand over all items',true},{'Hand over 25 Ware inv_herbicide',true}}")
        self.assertIn('action=handin_talk_choice=1_batch=Hand_over_all_items', lua.eval('reading(210)'))

    def test_no_hand_in_option_ends_the_talk_after_a_few_readings(self):
        lua, g = self.docked()
        lua.execute("W.dialog={{'Leave',true}}")
        self.assertIn('handin_talk_wait_npc=777_stage=top', lua.eval('reading(20)'))
        lua.eval('reading(30)')
        self.assertIn('handin_talk_nobody_left', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])
        self.assertEqual(calls(g, 'choose'), [])

    def test_the_more_page_of_the_sub_list_is_turned_to_find_the_ware(self):
        lua, g = self.docked()
        lua.execute("W.dialog={{'Deliver...',true}}")
        self.assertIn('choice=1_list', lua.eval('reading(20)'))
        lua.execute("W.dialog={{'Hand over 3 Ware inv_spaceweed',true},{'Back',true},{'More...',true}}")
        self.assertIn('action=handin_talk_choice=3_list', lua.eval('reading(30)'))
        lua.execute("W.dialog={{'Hand over 25 Ware inv_herbicide',true},{'Back',true}}")
        self.assertIn('action=handin_talk_choice=1_ware=Ware_inv_herbicide', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'choose'), ['choose:1', 'choose:3', 'choose:1'])

    def test_an_unselectable_ware_option_is_not_chosen(self):
        lua, g = self.docked()
        lua.execute("W.dialog={{'Hand over 25 Ware inv_herbicide',false}}")
        self.assertIn('handin_talk_wait', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), [])


class StandAsideTests(unittest.TestCase):
    """What the rule leaves to the other rules. A person aboard a station (777 on station 888) is docked at first by
    rule dock (native_gate_bot_dock.lua, 250, the backlog's dock_rule: it flies to the station, not to the person, and
    docks there before the talk rules call), so the talk-to and fly-to steps of a delivery that the built-in npc and
    approach rules answered before the behaviours were merged now pin the dock rule's answer."""

    def test_a_place_objective_that_is_no_acquire_flies_the_guidance(self):
        lua, g = world(target=0, objtype='flyto', text='Fly to the station')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_cargo_wares_are_left_to_the_station_rule(self):
        lua, g = world(class_='station', cdist=5000.0, dist=5000.0)
        lua.execute("W.refs={};W.delivery={{'energycells',40}}")
        row = lua.eval('reading(10)')
        self.assertNotIn('handin', row.split('action=')[1].split(' ')[0])
        self.assertIn('dock_start', row)

    def test_a_talk_of_a_mission_that_is_no_hand_in_is_left_to_the_dock_and_talk_rules(self):
        lua, g = world(subtype='transport', objtype='talkto', dist=50.0, text='Talk to: Someone')
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_approach_person=888_distance=20000', row)
        self.assertNotIn('handin', row)

    def test_a_talk_to_step_of_a_delivery_with_an_item_is_left_to_the_dock_and_talk_rules(self):
        lua, g = world(objtype='talkto', dist=50.0, cdist=50.0, text='Talk to: Someone')
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_person=888_flight=1_dock_start_flight', row)
        self.assertNotIn('handin', row)
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:888'])                # the dock rule's flight, not this rule's

    def test_a_fly_to_step_of_a_delivery_with_an_item_is_left_to_the_dock_rule(self):
        lua, g = world(objtype='flyto', text='Fly to Someone')
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_approach_person=888_distance=20000', row)
        self.assertNotIn('handin', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:888'])            # the person's station
        self.assertEqual(calls(g, 'dockfly'), [])

    def test_without_an_objective_type_a_text_without_the_count_or_the_item_is_left_alone(self):
        lua, g = world(objtype=None, dist=50.0, text='Talk to: Someone')
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_approach_person=888_distance=20000', row)
        self.assertNotIn('handin', row)

    def test_a_station_target_not_docked_at_is_left_to_the_station_rule(self):
        lua, g = world(class_='station', dist=5000.0)
        lua.execute("W.inv={inv_herbicide={amount=27}}")
        row = lua.eval('reading(10)')
        self.assertIn('action=dock_start', row)

    def test_docked_at_the_station_target_its_people_are_asked(self):
        lua, g = world(class_='station', dist=500.0, text='Ware inv_herbicide (25 / 25)')
        lua.execute("W.inv={inv_herbicide={amount=27}};W.npcs={make_id('41')}")
        lua.eval('reading(10)')                                             # the station rule's docking flight
        lua.eval('reading(11)')
        self.assertIn('action=handin_talk_start_npc=41_station=777', lua.eval('reading(20)'))


if __name__ == '__main__':
    unittest.main()
