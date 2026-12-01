"""Rules mining, mining_asteroid and mining_release (tools/dev/native_gate_bot_mining.lua). Mocked: tests/mission_bot_harness.py
(the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The player's ship 555 in sector 's1' at the origin. Two asteroids of the sector (ownerless): 7002 at x=10 km (nearer,
# its place yields nothing) and 7001 at x=30 km, where the sector yields ore (the only place of the grid that does). A
# resource probe of the player's (8001) in the sector, a fleet miner of the player's (6001) somewhere.
MINING_WORLD = r'''
      W.objtype='pickup'
      W.purpose={}
      W.capacity={}
      W.dists={}
      W.gone={}
      W.rocks=true
      W.probe=false
      W.fleet=false
      W.pilot=true
      W.selectable=true
      W.ore_x=30000
      C.GetActiveObjectiveType=function() return W.objtype end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if W.gone[n] then return false end
        if n==7001 or n==7002 then return c=='asteroid' end
        if n==8001 then return c=='resourceprobe' end
        if n==6001 then return c=='ship' end
        return base_class(id,c)
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local n=tonumber(b)
        if W.dists[n] then return W.dists[n] end
        return base_distance(a,b)
      end
      local places={[555]=0,[7001]=30000,[7002]=10000,[8001]=20000}
      C.GetObjectPositionInSector=function(id) return {x=places[tonumber(id)] or 0,y=0,z=0} end
      local function ore_here(pos) return math.abs(pos.x-W.ore_x)<1 and math.abs(pos.z)<1 end
      C.GetNumMineablesAtSectorPos=function(sector,pos) if ore_here(pos) then return 1 end;return 0 end
      C.GetMineablesAtSectorPos=function(buf,n,sector,pos)
        buf[0].wareid='ore'
        buf[0].amount=50
        return 1
      end
      C.SetAllTurretModes=function(ship,mode) note('turrets:'..tostring(ship)..':'..mode) end
      C.IsOrderSelectableFor=function(order,id) return W.selectable end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='primarypurpose' then return W.purpose[ids[id]] end
        if a=='assignedpilot' then return W.pilot end
        return base_data(id,a,b)
      end
      env.GetWareCapacity=function(id,ware,usable) return W.capacity[ids[id]] or 0 end
      env.GetContainedObjectsByOwner=function(owner,sector)
        if owner=='ownerless' and W.rocks then return {make_id('7002'),make_id('7001')} end
        if owner=='player' and sector~=nil and W.probe then return {make_id('8001')} end
        if owner=='player' and sector==nil and W.fleet then return {make_id('555'),make_id('6001')} end
        return {}
      end
      env.CreateOrder=function(id,order,params,a,b,c)
        note('order:'..ids[id]..':'..order..':'..params.ware..':'..params.destination[2][1]..'/'..params.destination[2][3])
        return 1
      end
'''

# A harvest objective of RML_Harvest_Resources: no target, a progress bar, the ware's name in the text.
HARVEST = dict(target=0, maintype='generic', subtype='transport', text='Collect 60 Ware ore', cur=0, max=60)


def world(lua, **tables):
    for name, value in tables.items():
        lua.execute('W.%s=%s' % (name, value))


def miner_ship(lua):
    """The player flies a miner with room for ore."""
    world(lua, purpose="{['555']='mine'}", capacity="{['555']=200}")


class HarvestFlyTests(unittest.TestCase):
    """The player's own ship mines: turrets, anchor, autopilot, close in, guns, magnet; the next anchor when dry."""

    def test_far_from_the_anchor_the_turrets_mine_and_the_autopilot_flies_to_the_asteroid_that_yields_the_ware(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, dists='{[7002]=1000,[7001]=3000}')
        row = lua.eval('reading(10)')
        self.assertIn('action=mine_ore_fly_turrets=mining_anchor=asteroid:7001_approach_7001_3000', row)
        self.assertEqual(calls(g, 'turrets'), ['turrets:555ULL:mining'])
        self.assertEqual(calls(g, 'target'), ['target:7001ULL'])     # 7002 is nearer, but its place yields no ore
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:7001'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:7001'])  # flying already: not asked again
        self.assertEqual(calls(g, 'turrets'), ['turrets:555ULL:mining'])

    def test_at_the_anchor_it_closes_in_fires_and_holds_the_magnet(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, dists='{[7002]=1000,[7001]=1500}')
        row = lua.eval('reading(10)')
        self.assertRegex(row, r'action=mine_ore_fly_turrets=mining_anchor=asteroid:7001_at_7001_close_in_taps=1_fire_magnet_still=1')
        self.assertIn('key:80:1', calls(g, 'key'))                    # LOOTMAGNET held
        self.assertIn('key:13:1', calls(g, 'key'))                    # a throttle tap in
        self.assertIn('aim:2:1', calls(g, 'aim'))

    def test_an_anchor_that_leaves_the_progress_still_is_dropped_for_the_next(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, dists='{[7002]=1000,[7001]=1500}')
        rows = [lua.eval('reading(%d)' % t) for t in range(10, 80, 10)]
        self.assertIn('anchor_dry=7001', ' '.join(r for r in rows if r))
        self.assertEqual(calls(g, 'target'), ['target:7001ULL', 'target:7002ULL'])

    def test_progress_keeps_the_anchor(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, dists='{[7002]=1000,[7001]=1500}')
        for t in range(10, 120, 10):
            g.W.cur = t                                               # every reading collects more
            lua.eval('reading(%d)' % t)
        self.assertEqual(calls(g, 'target'), ['target:7001ULL'])

    def test_an_asteroid_mined_away_makes_room_for_the_next(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, dists='{[7002]=1000,[7001]=1500}')
        lua.eval('reading(10)')
        lua.execute('W.gone[7001]=true')
        row = lua.eval('reading(20)')
        self.assertIn('anchor_gone=7001', row)
        self.assertEqual(calls(g, 'target')[-1], 'target:7002ULL')

    def test_without_asteroids_the_own_probe_is_the_anchor_and_it_is_not_shot_at(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, rocks='false', probe='true', dists='{[8001]=900}')
        row = lua.eval('reading(10)')
        self.assertIn('anchor=resourceprobe:8001_at_8001', row)
        self.assertNotIn('fire', row)
        self.assertNotIn('aim:2:1', calls(g, 'aim'))
        self.assertIn('key:80:1', calls(g, 'key'))


class HarvestOrderTests(unittest.TestCase):
    """A fleet miner is given the interact menu's "Mine" at the sector's nearest place that yields the ware."""

    def test_a_fleet_miner_is_ordered_to_mine_where_the_sector_yields_the_ware(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        world(lua, fleet='true', purpose="{['6001']='mine'}", capacity="{['6001']=500}")
        row = lua.eval('reading(10)')
        self.assertIn('action=mine_ore_order_miner=6001_at=30000/0/0_yield=50', row)
        self.assertEqual(calls(g, 'order'), ['order:6001:MiningPlayer:ore:30000/0'])
        row = lua.eval('reading(20)')
        self.assertIn('mine_ore_order_miner=6001_wait_still=1', row)
        self.assertEqual(len(calls(g, 'order')), 1)                   # ordered once
        self.assertEqual(calls(g, 'turrets'), [])

    def test_no_progress_after_the_order_tries_the_own_ship_next(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        world(lua, fleet='true', purpose="{['6001']='mine'}", capacity="{['6001']=500,['555']=100}",
              dists='{[7002]=1000,[7001]=3000}')
        rows = [lua.eval('reading(%d)' % t) for t in range(10, 340, 10)]
        text = ' '.join(r for r in rows if r)
        self.assertIn('no_progress_next_way', text)
        self.assertIn('mine_ore_fly_turrets=mining', text)            # the own ship (not a miner) comes after the order

    def test_a_miner_without_a_pilot_is_skipped(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        world(lua, fleet='true', pilot='false', purpose="{['6001']='mine'}", capacity="{['6001']=500}")
        row = lua.eval('reading(10)')
        self.assertIn('no_pilot_next_way', row)
        self.assertEqual(calls(g, 'order'), [])

    def test_no_miner_and_no_room_says_so(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        row = lua.eval('reading(10)')
        self.assertIn('action=mine_ore_no_miner', row)
        self.assertEqual(calls(g, 'order') + calls(g, 'turrets') + calls(g, 'toggle'), [])


class HarvestWhenTests(unittest.TestCase):
    """Only a harvest: a place, a progress bar, X4's pickup/collect (or nothing read) and a mineable ware."""

    def test_the_ware_may_come_from_the_briefing(self):
        lua, g = bot(MINING_WORLD, **dict(HARVEST, text='Collect the resources'))
        miner_ship(lua)
        world(lua, refs="{[1]={'Wares','ore'}}", dists='{[7002]=1000,[7001]=3000}')
        self.assertIn('action=mine_ore_fly', lua.eval('reading(10)'))

    def test_a_fly_to_step_is_left_to_the_guidance(self):
        lua, g = bot(MINING_WORLD, **dict(HARVEST, max=0, text='Fly to the area'))
        g.W.objtype = 'flyto'
        miner_ship(lua)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'turrets'), [])

    def test_a_pickup_of_crates_is_no_harvest(self):
        lua, g = bot(MINING_WORLD, **dict(HARVEST, text='Collect 3 Lockboxes'))
        miner_ship(lua)
        self.assertNotIn('mine_', lua.eval('reading(10)'))

    def test_another_objective_type_naming_ore_is_no_harvest(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        g.W.objtype = 'acquire_ware'
        miner_ship(lua)
        self.assertNotIn('mine_', lua.eval('reading(10)'))

    def test_a_word_inside_another_word_is_no_ware(self):
        lua, g = bot(MINING_WORLD, **dict(HARVEST, text='Collect 60 Ware oreganos'))
        miner_ship(lua)
        self.assertNotIn('mine_', lua.eval('reading(10)'))


class ReleaseTests(unittest.TestCase):
    """When the mission moves on, the magnet is let go and the turrets go back to defend, once."""

    def test_the_next_step_lets_go_of_the_magnet_and_resets_the_turrets(self):
        lua, g = bot(MINING_WORLD, **HARVEST)
        miner_ship(lua)
        world(lua, dists='{[7002]=1000,[7001]=1500}')
        lua.eval('reading(10)')
        g.W.objtype = 'dockat'                                        # collected: dock at the station
        g.W.target = 777
        g.W['class'] = 'station'
        g.W.text = 'Dock at the station'
        row = lua.eval('reading(20)')
        self.assertIn('action=mine_release_magnet_turrets=defend', row)
        self.assertEqual(calls(g, 'key:80'), ['key:80:1', 'key:80:0'])
        self.assertEqual(calls(g, 'turrets')[-1], 'turrets:555ULL:defend')
        row = lua.eval('reading(30)')
        self.assertNotIn('mine_release', row)                         # once: the station rule's turn

    def test_nothing_to_release_never_answers(self):
        lua, g = bot(MINING_WORLD, target=777, subtype='transport', dist=9000.0)
        self.assertNotIn('mine_', lua.eval('reading(10)'))


class AsteroidTargetTests(unittest.TestCase):
    """An asteroid that is a mission's target (the mining tutorial's step 2): mined, not fought."""

    def test_near_an_asteroid_target_it_mines_it(self):
        lua, g = bot(MINING_WORLD, target=777, maintype='tutorial', subtype='custom', dist=1000.0)
        g.W['class'] = 'asteroid'
        row = lua.eval('reading(10)')
        self.assertIn('action=mine_asteroid=777_turrets=mining_close_in_taps=1_fire_magnet', row)
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertIn('key:80:1', calls(g, 'key'))

    def test_far_from_it_the_approach_flies_there(self):
        lua, g = bot(MINING_WORLD, target=777, maintype='tutorial', subtype='custom', dist=9000.0)
        g.W['class'] = 'asteroid'
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'turrets'), [])

    def test_an_asteroid_of_a_destroy_mission_stays_the_fights(self):
        lua, g = bot(MINING_WORLD, target=777, subtype='destroy', dist=1000.0)
        g.W['class'] = 'asteroid'
        row = lua.eval('reading(10)')
        self.assertNotIn('mine_', row)
        self.assertIn('fire', row)
        self.assertEqual(calls(g, 'turrets'), [])

    def test_a_mine_is_no_asteroid(self):
        lua, g = bot(MINING_WORLD, target=777, subtype='patrol', dist=1000.0)
        g.W['class'] = 'mine'
        self.assertNotIn('mine_asteroid', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
