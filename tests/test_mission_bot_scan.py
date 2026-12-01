"""Rules scan_any, scan_leak, scan_station, scan_ship, scan_hold and reader scan (tools/dev/native_gate_bot_scan.lua).
Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# X4's active objective type (W.objtype), the scan's state (W.diag: gate.scan_diag's text, nil without one), a station's
# modules (W.modules, W.known), distances by id (W.dists, else W.dist) and ships in the sector (W.ships: digits ->
# {purpose, cargo}).
SCAN_WORLD = r'''
      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      gate.scan_diag=function()
        return W.diag
      end
      C.GetNumStationModules=function(station,constructions,wrecks)
        return #(W.modules or {})
      end
      C.GetStationModules=function(buffer,count,station,constructions,wrecks)
        for i,digits in ipairs(W.modules or {}) do
          buffer[i-1]=tonumber(digits)
        end
        return #(W.modules or {})
      end
      C.IsInfoUnlockedForPlayer=function(id,info)
        return (W.known or {})[tostring(tonumber(id))]==true
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(from,to)
        local digits=tostring(tonumber(to))
        if W.dists and W.dists[digits] then
          return W.dists[digits]
        end
        return base_distance(from,to)
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,class)
        local digits=tostring(tonumber(id))
        if W.ships and W.ships[digits] then
          return class=='ship'
        end
        return base_class(id,class)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,first,second)
        local ship=W.ships and W.ships[ids[id]]
        if ship and first=='primarypurpose' then
          return ship.purpose
        end
        if ship and first=='cargo' then
          return ship.cargo or {}
        end
        if first=='sectorid' and W.own_sector_id and ids[id]~='777' then
          return make_id(W.own_sector_id)
        end
        return base_data(id,first,second)
      end
      env.GetContainedObjectsByOwner=function(faction,sector)
        local out={}
        if faction~='argon' then
          return out
        end
        for digits in pairs(W.ships or {}) do
          out[#out+1]=make_id(digits)
        end
        table.sort(out,function(first,second)
          return ids[first]<ids[second]
        end)
        return out
      end
'''


def world(lua, text):
    lua.execute(text)


class ScanShipTests(unittest.TestCase):
    """A ship's deep scan: followed, scanned, never shot; the start again only when the last scan ended."""

    def test_a_hostile_ship_to_scan_is_followed_and_scanned_not_shot(self):
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='scan', enemy=True, dist=900.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=scan_ship_777_kit_mode_follow_start=1_try=1', row)
        self.assertEqual(calls(g, 'ui:'), ['ui:BotScanKit'])
        self.assertEqual(calls(g, 'activity') + calls(g, 'target') + calls(g, 'autopilot') + calls(g, 'scan'),
                         ['activity:scan', 'target:777ULL', 'autopilot:777', 'scan_start'])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_the_start_is_repeated_only_when_the_scan_has_ended(self):
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='scan', dist=900.0)
        lua.eval('reading(10)')
        g.W.diag = 'control=1 held=1/1 bit=1 view=0/0/0 flags=0/0 scanning=1 can=1'
        self.assertIn('action=scan_ship_777_scanning_try=1', lua.eval('reading(20)'))
        g.W.diag = 'control=1 held=1/1 bit=1 view=0/0/0 flags=0/0 scanning=0 can=1'
        self.assertIn('action=scan_ship_777_start=1_try=2', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'scan'), ['scan_start', 'scan_start'])
        self.assertEqual(calls(g, 'ui:'), ['ui:BotScanKit'])             # the software once

    def test_without_the_gates_answer_it_starts_again_every_few_readings(self):
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='scan', dist=900.0)
        for tick in (10, 20, 30, 40):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'scan'), ['scan_start', 'scan_start'])

    def test_far_it_follows_without_a_start(self):
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='scan', dist=5000.0)
        row = lua.eval('reading(10)')
        self.assertIn('follow_closing_distance=5000', row)
        self.assertEqual(calls(g, 'scan'), [])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_destroy_mission_with_a_scan_step_is_not_taken(self):
        lua, g = bot(SCAN_WORLD, subtype='destroy', objtype='scan', enemy=True, dist=900.0)
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')
        self.assertEqual(calls(g, 'scan'), [])

    def test_an_attack_step_of_an_intelligence_mission_is_left_to_the_fight(self):
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='attack', enemy=True, dist=900.0)
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')
        self.assertIn('aim:2:1', base.values(g.calls))


class ScanHoldTests(unittest.TestCase):
    def test_a_hostile_target_of_an_intelligence_fly_to_is_not_shot(self):
        # the fly-to on a ship of an intelligence mission is rule track's (native_gate_bot_track.lua, 95: it follows
        # the ship with the guns off, GM_Scan's RML_FlyTo step among them), so scan_hold (390) is not reached there
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='flyto', enemy=True, dist=2000.0)
        self.assertIn('action=track_ship_autopilot_777_distance=2000', lua.eval('reading(10)'))
        self.assertNotIn('aim:2:1', base.values(g.calls))


class ScanStationTests(unittest.TestCase):
    """A station's scan: its modules nearest first, in view (the autopilot to each), then closer, then the next."""

    STATION = dict(subtype='intelligence', objtype='scan', class_='station', dist=4000.0, cur=0, max=24)

    def station(self):
        world_values = dict(self.STATION)
        world_values['class'] = world_values.pop('class_')
        lua, g = bot(SCAN_WORLD, **world_values)
        world(lua, "W.modules={'1001','1002','1003'}\nW.known={['1003']=true}\nW.dists={['1001']=3000.0,['1002']=1000.0}")
        return lua, g

    def test_the_nearest_unknown_module_first_then_closer_then_the_next_once_the_progress_moves(self):
        lua, g = self.station()
        row = lua.eval('reading(10)')
        self.assertIn('action=sweep_mode_module=1002_left=2_round=1_fly_distance=1000', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:1002'])
        self.assertEqual(calls(g, 'activity'), ['activity:scan'])
        self.assertIn('flying_distance=1000', lua.eval('reading(20)'))      # the autopilot still on
        world(lua, 'AP=false')
        self.assertIn('look_n=1', lua.eval('reading(30)'))
        self.assertIn('look_n=2', lua.eval('reading(40)'))
        self.assertIn('close_tap_taps=1', lua.eval('reading(50)'))          # still far: the throttle takes it in
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        g.W.cur = 3                                                         # discovered: the next module
        row = lua.eval('reading(60)')
        self.assertIn('seen=1002_progress=3/24_module=1001_left=1', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:1002', 'autopilot:1001'])
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_module_the_player_comes_to_know_counts_as_seen(self):
        lua, g = self.station()
        lua.eval('reading(10)')
        world(lua, "W.known['1002']=true")
        self.assertIn('seen=1002', lua.eval('reading(20)'))

    def test_a_module_close_and_not_seen_is_tried_and_after_all_a_new_round(self):
        lua, g = self.station()
        world(lua, "W.modules={'1002'}\nW.dists={['1002']=200.0}\nAP=false")
        lua.eval('reading(10)')                                              # fly
        for tick in (20, 30):
            lua.eval('reading(%d)' % tick)                                   # look 1, 2 (arrived at once)
        self.assertIn('not_seen_distance=200', lua.eval('reading(40)'))
        self.assertIn('round=2', lua.eval('reading(50)'))
        self.assertIn('module=1002_left=1_round=2', lua.eval('reading(60)'))

    def test_a_hostile_station_is_swept_not_shot(self):
        lua, g = self.station()
        g.W.enemy = True
        self.assertIn('action=sweep', lua.eval('reading(10)'))
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_far_from_the_station_approach_flies_to_it(self):
        lua, g = self.station()
        g.W.dist = 20000.0
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_a_delivery_to_a_station_is_not_swept(self):
        lua, g = bot(SCAN_WORLD, subtype='restock', objtype='', dist=4000.0)
        world(lua, "W.class='station'")
        self.assertNotIn('action=sweep', lua.eval('reading(10)'))


class ScanLeakTests(unittest.TestCase):
    """A signal leak opened in scan mode: the autopilot to it, the throttle in to the unlock's range."""

    def test_a_plot_leak_is_flown_to_then_crept_to_then_waited_at_then_tried_again(self):
        lua, g = bot(SCAN_WORLD, maintype='plot', subtype='', objtype='repair', dist=2000.0, cur=0, max=0)
        world(lua, "W.class='signalleak'")
        row = lua.eval('reading(10)')
        self.assertIn('leak=unlock', row)
        self.assertIn('action=leak_777_mode_fly_try=1_distance=2000', row)
        self.assertEqual(calls(g, 'activity') + calls(g, 'target') + calls(g, 'autopilot'),
                         ['activity:scan', 'target:777ULL', 'autopilot:777'])
        g.W.dist = 300.0
        self.assertIn('flying_distance=300', lua.eval('reading(20)'))
        world(lua, 'AP=false')
        self.assertIn('close_tap_taps=1', lua.eval('reading(30)'))
        g.W.dist = 30.0
        self.assertIn('close_there_brake_taps=0', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'key')[-1], 'key:14:1')
        self.assertIn('unlock_wait=1', lua.eval('reading(50)'))
        self.assertIn('unlock_wait=2', lua.eval('reading(60)'))
        self.assertIn('unlock_no_answer_fly_try=2', lua.eval('reading(70)'))
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:777')
        self.assertNotIn('aim:2:1', base.values(g.calls))

    def test_a_leak_is_given_up_after_its_approaches(self):
        lua, g = bot(SCAN_WORLD, maintype='plot', subtype='', objtype='repair', dist=30.0, cur=0, max=0)
        world(lua, "W.class='signalleak'\nAP=false")
        rows = [lua.eval('reading(%d)' % tick) for tick in range(10, 400, 10)]
        self.assertTrue(any('gave_up_tries=4' in (row or '') for row in rows))
        self.assertEqual(len(calls(g, 'autopilot:777')), 4)

    def test_a_repair_mission_never_unlocks_its_leak(self):
        lua, g = bot(SCAN_WORLD, maintype='generic', subtype='repair', objtype='repair', dist=2000.0, cur=0, max=0)
        world(lua, "W.class='signalleak'")
        row = lua.eval('reading(10)')
        self.assertIn('leak=repair', row)
        self.assertNotIn('action=leak', row)
        self.assertEqual(calls(g, 'activity'), [])


class ScanAnyTests(unittest.TestCase):
    """"Scan any ship that carries <ware>": the sector's freighters and miners, the ware's carriers first."""

    SHIPS = ("W.ships={['2001']={purpose='trade'},['2002']={purpose='fight'},"
             "['2003']={purpose='fight',cargo={energycells=50}}}\n"
             "W.dists={['2001']=5000.0,['2002']=1000.0,['2003']=8000.0}\n"
             "W.own_sector_id='777'")

    def scan_any(self, **extra):
        values = dict(subtype='intelligence', objtype='scan', target=0, cur=0, max=0)
        values.update(extra)
        lua, g = bot(SCAN_WORLD, **values)
        world(lua, self.SHIPS + "\nW.delivery={{'energycells',1}}")
        return lua, g

    def test_the_wares_carrier_first_then_the_trader_and_no_deployables(self):
        lua, g = self.scan_any()
        row = lua.eval('reading(10)')
        self.assertIn('action=scan_any_2003_kit_mode_follow_closing_distance=8000_rank=0_left=2', row)
        world(lua, "W.dists['2003']=900.0\nW.diag='scanning=0 can=1'")
        self.assertIn('start=1_try=1', lua.eval('reading(20)'))
        self.assertIn('start=1_try=2', lua.eval('reading(30)'))
        world(lua, "W.diag='scanning=0 can=0'")                                # the next ship is out of reach
        row = lua.eval('reading(40)')                                        # scanned twice: the next ship
        self.assertIn('action=scan_any_2001_follow_closing_distance=5000_rank=1_left=1', row)
        self.assertEqual(calls(g, 'target'), ['target:2003ULL', 'target:2001ULL'])
        self.assertEqual(calls(g, 'Launch') + calls(g, 'ui:Stock'), [])

    def test_no_ship_to_scan_flies_the_guidance(self):
        lua, g = self.scan_any()
        world(lua, 'W.ships={}')
        self.assertIn('action=scan_any_none_guidance_autopilot', lua.eval('reading(10)'))

    def test_outside_the_objectives_sector_the_guidance_first(self):
        lua, g = self.scan_any(target=777)
        world(lua, "W.class='sector'\nW.own_sector_id='4444'")
        self.assertIn('action=scan_any_to_sector_guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), [])

    def test_a_deploy_objective_at_a_place_still_deploys(self):
        # the deploy is the deploy rule's (native_gate_bot_deploy.lua, 95, no longer the built-in place rule's): at
        # the guidance it waits for the objective's in-range wording, then stocks and launches; scan_any stays out
        lua, g = bot(SCAN_WORLD, subtype='intelligence', objtype='deploy', target=0, max=1)
        lua.eval('reading(10)')
        world(lua, 'AP=false')
        wait = int(lua.eval('X4LAN_MISSION_BOT.BOT_DEPLOY_WORDING_WAIT'))
        rows = [lua.eval('reading(%d)' % (20 + 10 * index)) or '' for index in range(wait + 2)]
        self.assertTrue(all('action=deploy_deploy_' in row for row in rows), rows)
        self.assertIn('stock', rows[wait])
        self.assertIn('launch_satellite', rows[wait + 1])
        self.assertNotIn('scan_any', ' '.join(rows))


if __name__ == '__main__':
    unittest.main()
