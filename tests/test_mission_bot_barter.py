"""Reader and rule barter (tools/dev/native_gate_bot_barter.lua). Mocked: tests/mission_bot_harness.py (the order of the
calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# A barter station (the harness's target 777) that wants Hydrogen (a resource, liquid) and gives Energy Cells (a
# product, container); the player's ship (555) with a liquid and a container storage. W.steps: the briefing's steps
# {text, action text}; W.cargo: the hold; W.storage: {transport, used, capacity}; W.container: what the docked ship is
# docked at.
BARTER_WORLD = r'''
      W.steps={}
      W.cargo={}
      W.storage={{'liquid',0,500},{'container',0,1000}}
      W.container=777
      W.resources={'hydrogen'}
      W.products={'energycells'}
      W.economy={}
      WARE_NAMES={hydrogen='Hydrogen',energycells='Energy Cells',silicon='Silicon'}
      WARE_TRANSPORT={hydrogen='liquid',energycells='container',silicon='solid'}
      C.GetMissionIDDetails=function(m)
        return {numBriefingObjectives=#W.steps,activeBriefingStep=1}
      end
      C.GetMissionObjectiveStep3=function(m,i)
        local step=W.steps[i]
        return {text=step[1],actiontext=step[2]}
      end
      C.GetNumCargoTransportTypes=function(ship,merge)
        return #W.storage
      end
      C.GetCargoTransportTypes=function(buffer,count,ship,merge,after)
        for i,storage in ipairs(W.storage) do
          buffer[i-1].name=storage[1]
          buffer[i-1].transport=storage[1]
          buffer[i-1].spaceused=storage[2]
          buffer[i-1].capacity=storage[3]
        end
        return #W.storage
      end
      C.GetContextByClass=function(id,class,includeself)
        return W.container+0ULL
      end
      C.GetNumWares=function(tags,research,owner,exclusion)
        return #W.economy
      end
      C.GetWares=function(buffer,count,tags,research,owner,exclusion)
        for i,ware in ipairs(W.economy) do
          buffer[i-1]=ware
        end
        return #W.economy
      end
      local base_ware=env.GetWareData
      env.GetWareData=function(ware,key)
        if key=='name' and WARE_NAMES[ware] then return WARE_NAMES[ware] end
        if key=='transport' and WARE_TRANSPORT[ware] then return WARE_TRANSPORT[ware] end
        if key=='volume' then return 1 end
        return base_ware(ware,key)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if ids[id]=='777' and a=='allresources' then return W.resources end
        if ids[id]=='777' and a=='products' then return W.products end
        if ids[id]=='777' and a=='tradewares' then return {} end
        if ids[id]=='555' and a=='cargo' then return W.cargo end
        return base_data(id,a,b)
      end
'''

RECEIVE = "W.steps={{'0 / 1501 x Hydrogen','Deliver'},{'0 / 3000 x Energy Cells','Collect'}}"


def barter(**world):
    """A GM_BarterWares mission at station 777, 6.1 km off (where the live run's autopilot stopped)."""
    settings = dict(maintype='generic', subtype='restock', class_='station', dist=6170.0, cur=0, max=0,
                    text='Deliver: 0 / 1501 x Hydrogen')
    settings.update(world)
    if 'class_' in settings:
        settings['class'] = settings.pop('class_')
    lua, g = bot(BARTER_WORLD, **settings)
    lua.execute(RECEIVE)
    return lua, g


class BarterReaderTests(unittest.TestCase):
    """The reader: the barter's steps, their wares and kinds, and the phase."""

    def test_the_count_text_is_parsed_with_and_without_the_action_before_it(self):
        lua, g = barter()
        self.assertEqual(list(lua.eval("{X4LAN_MISSION_BOT.barter_parse('Deliver: 0 / 1501 x Hydrogen')}").values()),
                         [0, 1501, 'Hydrogen'])
        self.assertEqual(list(lua.eval("{X4LAN_MISSION_BOT.barter_parse('12 / 30 x Energy Cells')}").values()),
                         [12, 30, 'Energy Cells'])
        self.assertIsNone(lua.eval("X4LAN_MISSION_BOT.barter_parse('Destroy the targets')"))

    def test_the_row_names_the_phase_the_ware_and_what_is_left(self):
        lua, g = barter(dist=20000.0)
        row = lua.eval('B.step(10)')
        self.assertIn('barter=receive:hydrogen:1501', row)

    def test_without_the_stations_lists_the_first_group_of_steps_is_received(self):
        lua, g = barter(docked=True)
        lua.execute("W.resources=nil;W.products=nil;W.economy={'hydrogen','energycells'}")
        row = lua.eval('B.step(10)')
        self.assertIn('barter=receive:hydrogen:1501', row)
        self.assertEqual(calls(g, 'ui:BotBarterGive'), ['ui:BotBarterGive:hydrogen=500:cargo'])

    def test_received_in_full_the_phase_is_collect(self):
        lua, g = barter(dist=20000.0)
        lua.execute("W.steps={{'1501 / 1501 x Hydrogen','Deliver'},{'0 / 3000 x Energy Cells','Collect'}}")
        self.assertIn('barter=collect:energycells:3000', lua.eval('B.step(10)'))


class BarterRuleTests(unittest.TestCase):
    """The rule: dock, the wares into the hold, refills, the reward's space, the next way, and what it leaves alone."""

    def test_far_from_its_own_station_the_approach_rule_flies(self):
        lua, g = barter(dist=20000.0)
        row = lua.eval('B.step(10)')
        self.assertIn('action=autopilot', row)
        self.assertEqual(calls(g, 'ui:BotBarterGive'), [])

    def test_near_and_undocked_it_docks_and_gives_nothing_yet(self):
        lua, g = barter()
        row = lua.eval('B.step(10)')
        self.assertIn('action=barter_dock_start_autopilot_try=1', row)
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])
        self.assertEqual(calls(g, 'ui:BotBarterGive'), [])       # no cargo during the docking flight

    def test_docked_it_fills_the_hold_with_what_fits_and_never_sells(self):
        lua, g = barter(docked=True)
        lua.execute("W.trade={{id=61,ware='hydrogen',isbuyoffer=true}}")
        row = lua.eval('B.step(10)')
        self.assertIn('action=barter_give_hydrogen=500_owed=1501_held=0', row)
        self.assertEqual(calls(g, 'ui:BotBarterGive'), ['ui:BotBarterGive:hydrogen=500:cargo'])
        lua.eval('B.step(20)')                                      # the hold did not change yet: not again
        self.assertEqual(calls(g, 'ui:BotBarterGive'), ['ui:BotBarterGive:hydrogen=500:cargo'])
        self.assertEqual(calls(g, 'trade'), [])
        self.assertEqual(calls(g, 'signal'), [])
        self.assertEqual(calls(g, 'autopilot'), [])                 # docked: no autopilot (it would undock)

    def test_after_a_transfer_the_hold_is_filled_again(self):
        lua, g = barter(docked=True)
        lua.eval('B.step(10)')
        lua.execute("W.cargo={hydrogen=500};W.storage={{'liquid',500,500},{'container',0,1000}}")
        self.assertIn('barter_wait_receive_hydrogen_0/1501_held=500', lua.eval('B.step(20)'))
        lua.execute("W.cargo={};W.storage={{'liquid',0,500},{'container',0,1000}}")
        lua.execute("W.steps={{'500 / 1501 x Hydrogen','Deliver'},{'0 / 3000 x Energy Cells','Collect'}}")
        self.assertIn('barter_give_hydrogen=500_owed=1001_held=0', lua.eval('B.step(30)'))
        self.assertEqual(len(calls(g, 'ui:BotBarterGive')), 2)

    def test_a_ware_without_storage_of_its_type_is_said(self):
        lua, g = barter(docked=True)
        lua.execute("W.storage={{'container',0,1000}}")
        self.assertIn('barter_no_storage_hydrogen_transport=liquid', lua.eval('B.step(10)'))
        self.assertEqual(calls(g, 'ui:BotBarterGive'), [])

    def test_a_full_storage_is_emptied_of_what_the_station_does_not_want(self):
        lua, g = barter(docked=True)
        lua.execute("W.cargo={silicon=0,water=300};W.storage={{'liquid',300,300},{'container',0,1000}}")
        lua.execute("WARE_TRANSPORT.water='liquid'")
        self.assertIn('barter_unload_water=300_for=hydrogen', lua.eval('B.step(10)'))
        self.assertEqual(calls(g, 'ui:BotBarterUnload'), ['ui:BotBarterUnload:water=300:cargo'])

    def test_collecting_the_hold_is_emptied_of_the_reward_when_it_is_full_then_it_waits(self):
        lua, g = barter(docked=True)
        lua.execute("W.steps={{'1501 / 1501 x Hydrogen','Deliver'},{'1000 / 3000 x Energy Cells','Collect'}}")
        lua.execute("W.cargo={energycells=1000};W.storage={{'liquid',0,500},{'container',1000,1000}}")
        self.assertIn('barter_unload_energycells=1000_for=energycells', lua.eval('B.step(10)'))
        lua.execute("W.cargo={};W.storage={{'liquid',0,500},{'container',0,1000}}")
        self.assertIn('barter_wait_collect_energycells_1000/3000_free=1000', lua.eval('B.step(20)'))
        self.assertEqual(len(calls(g, 'ui:BotBarterUnload')), 1)

    def test_a_reward_ship_is_waited_for(self):
        lua, g = barter(docked=True)
        lua.execute("W.steps={{'14976 / 14976 x Energy Cells','Deliver'},{'0 / 1 x Kestrel Vanguard','Collect'}}")
        lua.execute("W.resources={'energycells'};W.products={}")
        self.assertIn('barter_wait_collect_Kestrel_Vanguard_0/1', lua.eval('B.step(10)'))

    def test_no_count_moving_it_docks_again_then_says_it_stalled(self):
        lua, g = barter(docked=True)
        lua.execute("W.cargo={hydrogen=500};W.storage={{'liquid',500,500},{'container',0,1000}}")
        rows = [lua.eval('B.step(%d)' % t) for t in range(10, 220, 10)]
        self.assertIn('action=barter_redock_try=1_undock_granted', rows[-1])
        self.assertEqual(calls(g, 'undock'), ['undock'])
        rows = [lua.eval('B.step(%d)' % t) for t in range(220, 650, 10)]   # docked again: the second try, then stalled
        self.assertEqual(calls(g, 'undock'), ['undock', 'undock'])
        self.assertTrue(any(row and 'action=barter_stalled_receive_redocks=2' in row for row in rows), rows[-3:])

    def test_the_await_step_naming_the_client_keeps_the_ship_docked_and_silent(self):
        lua, g = barter(docked=True)
        lua.eval('B.step(10)')                                      # the station seen: remembered
        g.W.target = 778                                            # IsAwaitingTransfer: the client actor
        g.W['class'] = 'npc'
        row = lua.eval('B.step(20)')
        self.assertIn('action=barter_', row)
        self.assertEqual(calls(g, 'undock'), [])
        self.assertEqual(calls(g, 'talk:'), [])
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_docked_at_another_station_it_undocks(self):
        lua, g = barter(docked=True)
        g.W.container = 999
        self.assertIn('action=barter_undock_elsewhere_granted', lua.eval('B.step(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])

    def test_the_epilogues_plot_barter_is_docked_at_too(self):
        lua, g = barter(maintype='plot', subtype='')
        lua.execute("W.steps={{'Talk to Gantelios','Talk'},{'0 / 800 x Hydrogen','Deliver'},{'0 / 1600 x Energy Cells','Collect'}}")
        self.assertIn('action=barter_dock_start', lua.eval('B.step(10)'))

    def test_a_hostile_station_is_left_to_the_fight(self):
        lua, g = barter(enemy=True, dist=800.0)
        row = lua.eval('B.step(10)')
        self.assertNotIn('action=barter', row)

    def test_an_ordinary_restock_is_left_to_the_station_rule(self):
        lua, g = bot(BARTER_WORLD, subtype='restock', dist=5000.0, cur=0, max=0, text='Deliver the wares')
        g.W['class'] = 'station'
        lua.execute("W.delivery={{'energycells',40}};W.steps={{'Deliver the wares','Deliver'}}")
        row = lua.eval('B.step(10)')
        self.assertNotIn('barter', row)
        self.assertIn('give_energycells=42_cargo', row)
        self.assertIn('dock_start_autopilot', row)


if __name__ == '__main__':
    unittest.main()
