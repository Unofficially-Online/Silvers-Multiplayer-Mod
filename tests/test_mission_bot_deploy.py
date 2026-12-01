"""Rule deploy (tools/dev/native_gate_bot_deploy.lua, native_gate_bot_deploy_spread.lua). Mocked:
tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# The objective's type (the objective reader), the deployables' names and ranges, positions in the sector (the ship
# 555, stations 3001, 3002 and 3003 of argon), the ship's sector (W.ship_sector), the stock reads (STOCK) and a
# mineable ware (ice).
DEPLOY_WORLD = r'''
      C.GetActiveObjectiveType=function() return W.objtype end
      NAMES={}
      env.GetMacroData=function(macro,key)
        if key=='name' then return NAMES[macro] end
        if key=='maxradarrange' then return W.radar end
        if key=='resourcedetectionrange' then return W.probe_range end
      end
      POS={[555]={x=0,y=0,z=0,yaw=0},[3001]={x=0,y=0,z=90000,yaw=0},[3002]={x=60000,y=0,z=0,yaw=0},
           [3003]={x=40000,y=0,z=-50000,yaw=0}}
      C.GetObjectPositionInSector=function(id) return POS[tonumber(id)] end
      OBJECTS={argon={'3001','3002','3003'}}
      env.GetContainedObjectsByOwner=function(faction,sector)
        local out={}
        for _,digits in ipairs(OBJECTS[faction] or {}) do out[#out+1]=make_id(digits) end
        return out
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==3001 or n==3002 or n==3003 then return c=='station' end
        return base_class(id,c)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='sectorid' and ids[id]=='555' and W.ship_sector then return make_id(W.ship_sector) end
        return base_data(id,a,b)
      end
      local base_ware=env.GetWareData
      env.GetWareData=function(ware,key)
        if key=='transport' and ware=='ice' then return 'solid' end
        return base_ware(ware,key)
      end
      STOCK=nil
      C.GetNumAllMines=function(ship) if STOCK==nil then error('no read') end;return #STOCK end
      C.GetAllMines=function(list,count,ship)
        for i,entry in ipairs(STOCK) do list[i-1].macro=entry[1];list[i-1].amount=entry[2] end
        return #STOCK
      end
'''

FAR_MINES = 'Deploy: 3x Friend/Foe Mines in target area'
NEAR_MINES = 'Deploy: 3x Friend/Foe Mines'


def deploy_bot(**world):
    settings = dict(target=0, maintype='generic', subtype='drop', objtype='deploy', cur=0, max=3, text=FAR_MINES,
                    radar=40000.0, probe_range=50000.0)
    settings.update(world)
    return bot(DEPLOY_WORLD, **settings)


def arrive(lua, g, tick):
    """The guidance autopilot asked at this reading, then stopped (arrived) for the next."""
    row = lua.eval('reading(%d)' % tick)
    lua.execute('AP=false')
    return row


class DeployKindAndCountTests(unittest.TestCase):
    """A deploy objective: the kind and count it names, only inside its radius, the next way when nothing counts."""

    def test_the_named_kind_is_stocked_to_the_count_and_launched_inside_the_radius_only(self):
        lua, g = deploy_bot()
        self.assertIn('action=deploy_deploy_guidance_autopilot', arrive(lua, g, 10))
        self.assertIn('action=deploy_deploy_wording_wait=1', lua.eval('reading(20)'))  # far wording, none other yet
        self.assertEqual(calls(g, 'ui:Stock'), [])
        g.W.text = NEAR_MINES                                       # X4's in-range wording: the far one less its end
        self.assertIn('action=deploy_deploy_stock_weapon_gen_mine_03_macro=5_way=1/', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'ui:Stock'), ['ui:Stock:weapon_gen_mine_03_macro'])
        self.assertIn('action=deploy_deploy_launch_mine_weapon_gen_mine_03_macro_n=1/3', lua.eval('reading(40)'))
        g.W.cur = 1
        g.W.text = 'Deploy: 2x Friend/Foe Mines'                     # it counted: the same macro again at once
        self.assertIn('launch_mine_weapon_gen_mine_03_macro_n=2/2', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'Launch'), ['LaunchMine:weapon_gen_mine_03_macro'] * 2)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])       # the count in the text asks no new guidance
        g.W.cur = 3
        self.assertIn('action=deploy_deploy_done_3/3', lua.eval('reading(60)'))

    def test_outside_the_radius_the_guidance_is_asked_again_and_nothing_launched(self):
        lua, g = deploy_bot()
        arrive(lua, g, 10)
        g.W.text = NEAR_MINES
        lua.eval('reading(20)')                                     # inside: the stock
        g.W.text = FAR_MINES                                        # left the area (LeftArea's wording)
        row = lua.eval('reading(30)')
        self.assertIn('action=deploy_deploy_outside_far_wording_guidance_again', row)
        self.assertEqual(calls(g, 'Launch'), [])
        self.assertEqual(len(calls(g, 'toggle')), 2)                # the guidance at the start and once more now
        lua.execute('AP=false')
        self.assertIn('action=deploy_deploy_outside_far_wording_wait', lua.eval('reading(40)'))

    def test_a_friend_foe_launch_that_counts_nothing_brings_the_guidance_again_and_no_other_mine(self):
        lua, g = deploy_bot(text=NEAR_MINES)
        arrive(lua, g, 10)
        for tick in (20, 30, 40, 50):
            lua.eval('reading(%d)' % tick)                          # one wording: waits, then stock
        self.assertIn('launch_mine_weapon_gen_mine_03_macro', lua.eval('reading(60)'))
        for tick in (70, 80):
            self.assertIn('deploy_deploy_wait_try=', lua.eval('reading(%d)' % tick))
        row = lua.eval('reading(90)')
        self.assertIn('action=deploy_deploy_guidance_again_way=2/2_named=weapon_gen_mine_03_macro', row)
        self.assertEqual(calls(g, 'toggle')[-1], 'toggle:false')
        self.assertIn('guidance_flying', lua.eval('reading(100)'))
        lua.execute('AP=false')
        self.assertIn('launch_mine_weapon_gen_mine_03_macro_n=2', lua.eval('reading(110)'))
        rows = []
        for tick in range(120, 400, 10):
            rows.append(lua.eval('reading(%d)' % tick) or '')       # stale again and again: only mine_03 (no row: '')
            lua.execute('AP=false')
        self.assertIn('gave_up_ways=2', ' '.join(rows))
        launches = calls(g, 'Launch')
        self.assertEqual(set(launches), {'LaunchMine:weapon_gen_mine_03_macro'})
        self.assertNotIn('LaunchMine:weapon_gen_mine_02_macro', launches)
        self.assertEqual(set(calls(g, 'ui:Stock')), {'ui:Stock:weapon_gen_mine_03_macro'})

    def test_a_kind_named_without_its_macro_goes_on_to_the_kinds_other_macros_only(self):
        lua, g = deploy_bot(text='Deploy: 3x Mines')
        arrive(lua, g, 10)
        for tick in range(20, 400, 10):
            lua.eval('reading(%d)' % tick)
            lua.execute('AP=false')
        launches = set(calls(g, 'Launch'))
        self.assertIn('LaunchMine:weapon_gen_mine_02_macro', launches)
        self.assertEqual({call.split(':')[0] for call in launches}, {'LaunchMine'})   # no satellite, tower, probe

    def test_the_kind_words_are_whole_words_and_the_macro_words_name_a_macro(self):
        lua, g = deploy_bot()
        kind_of = lambda text: lua.eval(
            "(function() local k=X4LAN_MISSION_BOT.deploy_kind_of({text=%r,env=env,mission_lua=make_id('900'),"
            "objective_step=1}) return k and (k.kind..':'..tostring(k.macro)) end)()" % text)
        self.assertEqual(kind_of('Deploy: 1x probe near the mineral field'), 'probe:nil')
        self.assertEqual(kind_of('Deploy: 2x Friend/Foe Mines'), 'mine:weapon_gen_mine_03_macro')
        self.assertEqual(kind_of('Deploy: 1x Advanced Satellite'), 'satellite:eq_arg_satellite_02_macro')
        self.assertEqual(kind_of('Deploy: 2x Nav Beacons'), 'navbeacon:nil')
        self.assertIsNone(kind_of('Deploy: 1x Minefield marker'))

    def test_the_deployables_own_names_pick_the_macro_and_one_unit_is_wanted_without_a_count(self):
        lua, g = deploy_bot(text='Deploy: 1x Advanced Satellite', max=0)
        lua.execute("NAMES={eq_arg_satellite_01_macro='Satellite',eq_arg_satellite_02_macro='Advanced Satellite'}")
        arrive(lua, g, 10)
        for tick in (20, 30, 40):
            lua.eval('reading(%d)' % tick)
        self.assertIn('stock_eq_arg_satellite_02_macro=3', lua.eval('reading(50)'))
        self.assertIn('launch_satellite_eq_arg_satellite_02_macro_n=1/1', lua.eval('reading(60)'))

    def test_laser_towers_by_their_words(self):
        lua, g = deploy_bot(text='Deploy: 4x Laser Towers', max=4)
        arrive(lua, g, 10)
        for tick in (20, 30, 40):
            lua.eval('reading(%d)' % tick)
        self.assertIn('stock_ship_gen_xs_lasertower_01_a_macro=6', lua.eval('reading(50)'))

    def test_units_aboard_are_launched_without_a_stock(self):
        lua, g = deploy_bot()
        lua.execute("STOCK={{'weapon_gen_mine_03_macro',4}}")
        arrive(lua, g, 10)
        g.W.text = NEAR_MINES
        self.assertIn('launch_mine_weapon_gen_mine_03_macro', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'ui:Stock'), [])

    def test_each_mission_keeps_its_own_state(self):
        lua, g = deploy_bot(text=NEAR_MINES)
        arrive(lua, g, 10)
        for tick in (20, 30, 40, 50):
            lua.eval('reading(%d)' % tick)
        lua.execute("MISSIONS={{id='901',name='Next submission'}}")
        g.W.text = 'Deploy: 1x Satellite'
        g.W.max = 0
        arrive(lua, g, 60)
        for tick in (70, 80, 90):
            lua.eval('reading(%d)' % tick)
        self.assertIn('stock_eq_arg_satellite_01_macro=3', lua.eval('reading(100)'))


class NoDeployTests(unittest.TestCase):
    """What the deploy rule must leave alone."""

    def test_a_track_objective_flies_the_guidance_and_deploys_nothing(self):
        # GM_TrackShip's find is rule track's (native_gate_bot_track.lua, 95: the moving guidance), which answers
        # before this file's place wrapper and also launches nothing
        lua, g = deploy_bot(subtype='intelligence', objtype='find', text='Find: Tagged ship', max=0)
        self.assertIn('action=track_guidance_ask_ok=true_point=0', arrive(lua, g, 10))
        for tick in range(20, 120, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'Launch'), [])
        self.assertEqual(calls(g, 'ui:Stock'), [])
        self.assertEqual(len(calls(g, 'toggle')), 2)                # the guidance asked again while it stands

    def test_a_find_objective_without_a_mineable_ware_deploys_nothing(self):
        lua, g = deploy_bot(subtype='find', objtype='find', text='Find: Lockbox', max=2)
        arrive(lua, g, 10)
        for tick in (20, 30, 40):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'Launch'), [])

    def test_an_unknown_objective_type_leaves_the_built_in_place_rule(self):
        lua, g = deploy_bot(objtype=None)
        arrive(lua, g, 10)
        self.assertIn('action=stock_deployables=9', lua.eval('reading(20)'))

    def test_an_object_target_is_not_taken(self):
        lua, g = deploy_bot(target=777, dist=9000.0)
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'toggle'), [])

    def test_the_mode_reads_the_objective_type(self):
        lua, g = deploy_bot()
        mode = lambda objective, words='{}': lua.eval(
            "X4LAN_MISSION_BOT.deploy_mode({has_ship=true,kind='place',objective_type=%s,words=%s,env=env,"
            "mission_lua=make_id('900'),objective_step=1})" % (objective, words))
        self.assertEqual(mode("'deploy'"), 'deploy')
        self.assertEqual(mode("'achieve_coverage'"), 'coverage')
        self.assertEqual(mode("'find'"), 'no_deploy')
        self.assertEqual(mode("'flyto'"), 'no_deploy')
        self.assertIsNone(mode("''", '{drop=true}'))
        self.assertIsNone(mode("'destroy'"))
        lua.execute("W.refs={[1]={'Wares','ice'}}")
        self.assertEqual(mode("'find'"), 'resource')
        self.assertEqual(mode("''", '{find=true}'), 'resource')


class CoverageTests(unittest.TestCase):
    """A coverage objective: the advanced satellite at the centre, then the hexagon points."""

    def start(self):
        lua, g = deploy_bot(subtype='intelligence', objtype='achieve_coverage', text='Achieve coverage', max=0)
        arrive(lua, g, 10)
        return lua, g

    def test_outside_the_circle_it_shows_no_progress_and_the_guidance_is_asked_again(self):
        lua, g = self.start()
        self.assertIn('action=deploy_coverage_outside_no_coverage_progress_guidance_again', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'ui:Stock'), [])

    def test_the_centre_then_the_hexagon_point_by_the_nearest_bearing(self):
        lua, g = self.start()
        g.W.max = 95
        self.assertIn('stock_eq_arg_satellite_02_macro=9', lua.eval('reading(20)'))
        self.assertIn('launch_satellite_eq_arg_satellite_02_macro_n=1_spot=0', lua.eval('reading(30)'))
        g.W.cur = 87                                                # the centre's coverage: radius 1.07 ranges
        row = lua.eval('reading(40)')
        self.assertRegex(row, r'action=deploy_coverage_leg_point=1_heading=3001_distance=214\d\d')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:3001'])
        lua.execute('POS[555]={x=0,y=0,z=20500,yaw=0}')             # within the point's tolerance
        self.assertIn('launch_satellite_eq_arg_satellite_02_macro_n=2_spot=1', lua.eval('reading(50)'))
        self.assertIn('autopilot_stop', calls(g, 'autopilot'))
        for tick in (60, 70, 80):
            lua.eval('reading(%d)' % tick)                          # no more coverage there: the next point
        self.assertEqual(calls(g, 'autopilot:')[-1], 'autopilot:3003')   # 120 degrees on: the station that way

    def test_a_centre_launch_that_changes_nothing_tries_the_basic_satellite(self):
        lua, g = self.start()
        g.W.max = 95
        for tick in (20, 30, 40, 50):
            lua.eval('reading(%d)' % tick)                          # stock, launch, two readings without coverage
        self.assertIn('stock_eq_arg_satellite_01_macro', lua.eval('reading(60)'))
        self.assertIn('launch_satellite_eq_arg_satellite_01_macro_n=2_spot=0', lua.eval('reading(70)'))

    def centre_then_leg(self, lua, g):
        """The centre's satellite (87% coverage), then the leg to hexagon point 1 (0, 0, 21.4 km) begins."""
        g.W.max = 95
        lua.eval('reading(20)')
        lua.eval('reading(30)')
        g.W.cur = 87
        return lua.eval('reading(40)')

    def test_a_near_station_on_the_bearing_is_no_heading_and_a_stalled_leg_goes_on_without_a_launch(self):
        lua, g = self.start()
        lua.execute("POS[3004]={x=0,y=0,z=5000,yaw=0};OBJECTS={argon={'3001','3002','3003','3004'}}")
        lua.execute("local b=C.IsComponentClass;C.IsComponentClass=function(id,c) "
                    "if tonumber(id)==3004 then return c=='station' end return b(id,c) end")
        self.assertIn('leg_point=1_heading=3001_', self.centre_then_leg(lua, g))   # not 3004, 5 km of 21.4
        lua.execute('POS[555]={x=0,y=0,z=500,yaw=0};AP=false')      # X4's autopilot stopped short of the point
        self.assertIn('leg_point=1_heading=3001', lua.eval('reading(50)'))   # it fell since: the autopilot again
        lua.execute('AP=false')
        self.assertIn('action=deploy_coverage_leg_point=1_stalled_next', lua.eval('reading(60)'))
        self.assertIn('leg_point=2_heading=3003', lua.eval('reading(70)'))
        self.assertEqual(len(calls(g, 'Launch')), 1)                # the centre only: none off the point
        self.assertNotIn('autopilot:3004', calls(g, 'autopilot'))

    def test_a_leg_that_starts_moving_away_is_not_passed_until_the_ship_closed_in_and_receded(self):
        lua, g = self.start()
        lua.execute("POS[3005]={x=-40000,y=0,z=21400,yaw=0};OBJECTS={argon={'3001','3002','3003','3005'}}")
        lua.execute("local b=C.IsComponentClass;C.IsComponentClass=function(id,c) "
                    "if tonumber(id)==3005 then return c=='station' end return b(id,c) end")
        self.centre_then_leg(lua, g)
        lua.execute('POS[555]={x=0,y=0,z=-300,yaw=0}')              # still moving the old way
        self.assertIn('leg_point=1_heading=3001', lua.eval('reading(50)'))
        lua.execute('POS[555]={x=5000,y=0,z=15000,yaw=0}')
        self.assertIn('leg_point=1_heading=', lua.eval('reading(60)'))
        lua.execute('POS[555]={x=5000,y=0,z=21400,yaw=0}')          # nearest approach, 5 km off the point
        self.assertIn('leg_point=1_heading=', lua.eval('reading(70)'))
        lua.execute('POS[555]={x=5000,y=0,z=24000,yaw=0}')          # receding: passed
        self.assertIn('launch_satellite_eq_arg_satellite_02_macro_n=2_spot=1', lua.eval('reading(80)'))

    def test_no_heading_object_moves_on_to_the_next_point_without_a_launch(self):
        lua, g = self.start()
        lua.execute('OBJECTS={}')
        self.assertIn('action=deploy_coverage_leg_point=1_no_heading_next', self.centre_then_leg(lua, g))
        self.assertIn('action=deploy_coverage_leg_point=2_no_heading_next', lua.eval('reading(50)'))
        rows = [lua.eval('reading(%d)' % tick) or '' for tick in range(60, 120, 10)]   # no new row: ''
        self.assertIn('pattern_done_spots=6', ' '.join(rows))
        self.assertEqual(len(calls(g, 'Launch')), 1)

    def test_without_the_progress_shown_the_satellites_go_out_blind(self):
        lua, g = self.start()                                       # player 2: X4 shows player 1's progress only
        rows = []
        for tick in range(20, 200, 10):
            rows.append(lua.eval('reading(%d)' % tick) or '')      # no new row: ''
            lua.execute('AP=false')
        self.assertEqual(len([r for r in rows if 'outside_no_coverage_progress_guidance_again' in r]), 2)
        self.assertTrue(any('deploy_coverage_blind_stock_eq_arg_satellite_02_macro' in r for r in rows))
        self.assertTrue(any('deploy_coverage_blind_launch_satellite_eq_arg_satellite_02_macro_n=1_spot=0' in r
                            for r in rows))
        self.assertTrue(any('deploy_coverage_blind_leg_point=1' in r for r in rows))   # stale: the hexagon, not mk1
        self.assertNotIn('ui:Stock:eq_arg_satellite_01_macro', calls(g, 'ui:Stock'))

    def test_the_coverage_radius_from_the_centres_coverage(self):
        lua, g = deploy_bot()
        radius = lua.eval('X4LAN_MISSION_BOT.deploy_coverage_radius(40000,64)')
        self.assertAlmostEqual(radius, 50000.0)
        self.assertAlmostEqual(lua.eval('X4LAN_MISSION_BOT.deploy_coverage_radius(40000,0)'), 42800.0)


class ResourceFindTests(unittest.TestCase):
    """A resource find: probes only, in the find sector, at the centre and then on the spiral."""

    def start(self, **world):
        settings = dict(target=777, subtype='find', objtype='find', text='Find: Ice', max=0, ship_sector='777')
        settings.update(world)
        lua, g = deploy_bot(**settings)
        lua.execute("W.class='sector'")
        lua.execute("W.refs={[1]={'Wares','ice'}}")
        arrive(lua, g, 10)
        return lua, g

    def test_a_probe_at_the_centre_then_the_spiral(self):
        lua, g = self.start()
        self.assertIn('stock_eq_arg_resourceprobe_01_macro=12', lua.eval('reading(20)'))
        self.assertIn('launch_probe_eq_arg_resourceprobe_01_macro_n=1_spot=0', lua.eval('reading(30)'))
        for tick in (40, 50):
            lua.eval('reading(%d)' % tick)
        row = lua.eval('reading(60)')                               # nothing found: the first point of the spiral
        self.assertIn('leg_point=1_heading=3001_distance=85000', row)
        self.assertEqual([c for c in calls(g, 'Launch')], ['LaunchResourceProbe:eq_arg_resourceprobe_01_macro'])

    def test_in_another_sector_it_launches_nothing(self):
        lua, g = self.start(ship_sector='999')
        self.assertIn('action=deploy_resource_outside_other_sector_guidance_again', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'Launch'), [])

    def test_the_next_ware_starts_its_own_search_at_its_own_guidance(self):
        lua, g = self.start()
        lua.eval('reading(20)')
        lua.eval('reading(30)')
        g.W.text = 'Find: Ore'
        self.assertIn('action=deploy_resource_guidance_autopilot', lua.eval('reading(40)'))
        lua.execute('AP=false')
        self.assertIn('launch_probe_eq_arg_resourceprobe_01_macro_n=2_spot=0', lua.eval('reading(50)'))

    def test_the_next_ware_stops_the_legs_autopilot_before_its_guidance(self):
        lua, g = self.start()
        for tick in (20, 30, 40, 50):
            lua.eval('reading(%d)' % tick)
        self.assertIn('leg_point=1_heading=3001', lua.eval('reading(60)'))
        g.W.text = 'Find: Ore'
        self.assertIn('action=deploy_resource_guidance_autopilot', lua.eval('reading(70)'))
        flight = [c for c in calls(g) if c.startswith('autopilot') or c.startswith('toggle')]
        self.assertEqual(flight[-2:], ['autopilot_stop', 'toggle:false'])

    def test_the_spiral_rings(self):
        lua, g = deploy_bot()
        lua.execute("S={centre={x=0,y=0,z=0,yaw=0},spot_macro='eq_arg_resourceprobe_01_macro'}")
        self.assertEqual(lua.eval('#X4LAN_MISSION_BOT.deploy_spiral({env=env},S)'), 18)
        self.assertEqual(lua.eval('X4LAN_MISSION_BOT.deploy_pattern_units("resource")'), 19)


if __name__ == '__main__':
    unittest.main()
