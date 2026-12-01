"""Reader and rule trade (tools/dev/native_gate_bot_trade.lua): wares read from the briefing or the target's offers,
bought where they are sold (or given by the BotGive cheat), carried and sold or delivered. Mocked:
tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The trade world. W.steps are the briefing's step texts (W.active the active step), W.objtype X4's objective type,
# W.faction the mission's faction (GetMissionDetails' 9th answer). Two sectors: 20 'Sacred Relic' and 21 'Ore Belt'.
# STATIONS[id] = {owner, sector, dist, offers, enemy} (the target 777 answers W.trade, as in the base world).
# W.hold is the ship's cargo, W.free what the hold still takes, W.money the wallet, W.dock_at the container the ship
# is docked at (0: none). The docking flight takes one step and docks (W.dock_result 'docked') or not ('limit').
TRADE_WORLD = r'''
      W.objtype=''
      W.steps={}
      W.active=0
      W.faction='argon'
      W.hold={}
      W.free=500
      W.money=1000000
      W.dock_at=0
      W.ship_sector='20'
      W.target_sector='20'
      W.dock_result='docked'
      WARES={'foodrations','medicalsupplies','energycells','spacefuel','wheat','inv_spaceweed'}
      SECTOR_NAMES={['20']='Sacred Relic',['21']='Ore Belt'}
      STATIONS={}

      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      C.GetMissionIDDetails=function(mission)
        return {activeBriefingStep=W.active,numBriefingObjectives=#W.steps}
      end
      C.GetMissionObjectiveStep3=function(mission,index)
        return {text=W.steps[index]}
      end
      C.GetNumWares=function(tags)
        return #WARES
      end
      C.GetWares=function(buffer,count,tags)
        for i,ware in ipairs(WARES) do
          buffer[i-1]=ware
        end
        return #WARES
      end
      C.GetContextByClass=function(id,class,includeself)
        if tonumber(id)==555 then
          return (W.dock_at or 0)+0ULL
        end
        return 0ULL
      end
      env.GetMissionDetails=function(i)
        if type(i)~='number' or not MISSIONS[i] then
          return nil
        end
        return MISSIONS[i].id,'Test mission','',1,'',W.maintype,W.subtype,'',W.faction
      end
      env.GetClusters=function(known)
        return {make_id('10')}
      end
      env.GetSectors=function(cluster)
        return {make_id('20'),make_id('21')}
      end
      local function station_list(test)
        local found={}
        for id,station in pairs(STATIONS) do
          if test(station) then
            found[#found+1]=id
          end
        end
        table.sort(found)
        local list={}
        for _,id in ipairs(found) do
          list[#list+1]=make_id(id)
        end
        return list
      end
      env.GetContainedStationsByOwner=function(owner,sector)
        return station_list(function(station)
          return station.owner==owner and station.sector==ids[sector]
        end)
      end
      env.GetContainedStations=function(sector,flag)
        return station_list(function(station)
          return station.sector==ids[sector]
        end)
      end
      local base_trade=env.GetTradeList
      env.GetTradeList=function(container)
        local station=STATIONS[ids[container]]
        if station then
          return station.offers
        end
        return base_trade(container)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        local key=ids[id]
        if a=='cargo' and key=='555' then
          return W.hold
        end
        if a=='name' and SECTOR_NAMES[key] then
          return SECTOR_NAMES[key]
        end
        if a=='sectorid' and key=='555' then
          return make_id(W.ship_sector)
        end
        if a=='sectorid' and key=='777' then
          return make_id(W.target_sector)
        end
        if a=='sectorid' and STATIONS[key] then
          return make_id(STATIONS[key].sector)
        end
        if a=='isenemy' and STATIONS[key] then
          return STATIONS[key].enemy==true
        end
        return base_data(id,a,b)
      end
      env.GetFreeCargoAfterTradeOrders=function(ship,ware)
        return W.free
      end
      env.GetPlayerMoney=function()
        return W.money
      end
      local base_distance=C.GetDistanceBetween
      C.GetDistanceBetween=function(a,b)
        local station=STATIONS[tostring(tonumber(b))]
        if station then
          return station.dist
        end
        return base_distance(a,b)
      end
      local base_ui=env.AddUITriggeredEvent
      env.AddUITriggeredEvent=function(screen,control,values)
        if control=='Wallet' then
          note('ui:Wallet='..values.credits)
          return
        end
        base_ui(screen,control,values)
      end
      X4LAN_UI_REPLAY_CORE.dock_fly=function(tools,station,limit)
        local flight={done=false}
        function flight.start()
          note('dockfly:'..station)
          return 'flight'
        end
        function flight.step(i)
          flight.done=true
          if W.dock_result=='docked' then
            W.docked=true
            W.dock_at=tonumber(station)
            flight.docked_at=i
          end
          return W.dock_result
        end
        return flight
      end
'''

# A large supply (GM_LargeSupply): no target, deliver words, the counted steps after the main one. Stations in
# sector 20: 901 and 902 argon (buyers), 903 teladi (sells food rations); 904 argon in sector 21 (another sector: no
# buyer).
SUPPLY = r'''
      W.text='Deliver: Foodstuffs to our stations in: Sacred Relic'
      W.steps={'Foodstuffs to our stations in: Sacred Relic',
               'Ware foodrations (100 / 300)',
               'Ware medicalsupplies (0 / 180)'}
      W.active=1
      STATIONS['901']={owner='argon',sector='20',dist=20000.0,offers={
        {id=61,ware='foodrations',isbuyoffer=true,amount=150},
        {id=62,ware='medicalsupplies',isbuyoffer=true,amount=500}}}
      STATIONS['902']={owner='argon',sector='20',dist=5000.0,offers={
        {id=63,ware='medicalsupplies',isbuyoffer=true,amount=50}}}
      STATIONS['903']={owner='teladi',sector='20',dist=3000.0,offers={
        {id=64,ware='foodrations',isselloffer=true,amount=1000,price=10}}}
      STATIONS['904']={owner='argon',sector='21',dist=1000.0,offers={
        {id=65,ware='foodrations',isbuyoffer=true,amount=900}}}
'''


# An autopilot that never begins: StartAutoPilot is asked and X4 takes it back at once (live 24 Nov, run
# 20261124-013922: a station of an unknown sector; ap=0 and the same position for ten minutes).
NEVER_FLIES = "env.StartAutoPilot=function(target) note('autopilot:'..tostring(ids[target])) end"


def world(*parts, **settings):
    """The trade world with these Lua parts (run after it, before the bot is made) and W settings."""
    values = dict(maintype='generic', subtype='deliver', target=0, cur=0, max=0, dist=9000.0)
    values.update(settings)
    if 'class_' in values:
        values['class'] = values.pop('class_')
    return bot(TRADE_WORLD + '\n'.join(parts), **values)


def readings(lua, first, last):
    """The bot's rows of the readings first, first+10, ..., last (None where it wrote none)."""
    return [lua.eval('reading(%d)' % tick) for tick in range(first, last + 1, 10)]


class ReaderTests(unittest.TestCase):
    """What the reader takes for a trade, and what it leaves to the other rules."""

    def test_a_large_supply_reads_its_counted_steps_and_flies_no_guidance(self):
        lua, g = world(SUPPLY)
        row = lua.eval('reading(10)')
        self.assertIn('trade=supply:foodrations=200,medicalsupplies=180', row)
        self.assertIn('action=trade_', row)
        self.assertEqual(calls(g, 'toggle'), [])                   # no Shift+A to a guidance that is not there

    def test_a_place_objective_without_counted_wares_is_left_to_the_guidance(self):
        lua, g = world(SUPPLY, "W.steps={'Foodstuffs to our stations in: Sacred Relic'}")
        row = lua.eval('reading(10)')
        self.assertNotIn('trade=', row)
        self.assertIn('action=guidance_autopilot', row)

    def test_items_of_the_inventory_are_left_to_the_hand_in(self):
        lua, g = world(SUPPLY, "W.steps={'Ware inv_spaceweed (0 / 3)'}")
        self.assertNotIn('trade=', lua.eval('reading(10)'))

    def test_a_fight_mission_is_never_traded(self):
        lua, g = world(SUPPLY, subtype='destroy')
        self.assertNotIn('trade=', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'trade:'), [])

    def test_a_barter_is_never_traded(self):
        lua, g = world("W.steps={'0 / 250 x Ware energycells','Ware wheat 10%'}",
                       "W.trade={{id=81,ware='energycells',isbuyoffer=true,amount=900},"
                       "{id=82,ware='wheat',isbuyoffer=true,amount=400}}",
                       subtype='restock', target=777, class_='station', docked=True, dock_at=777)
        for row in readings(lua, 10, 30):
            self.assertNotIn('trade=', row or '')
        self.assertEqual(calls(g, 'trade:'), [])
        self.assertEqual(calls(g, 'ui:BotGive'), [])

    def test_a_station_supply_takes_the_short_steps_the_station_buys(self):
        lua, g = world("W.steps={'Ware energycells 80%','Ware wheat 10%','Ware spacefuel 5%'}",
                       "W.trade={{id=81,ware='wheat',isbuyoffer=true,amount=400},"
                       "{id=82,ware='energycells',isbuyoffer=true,amount=900}}",
                       subtype='restock', target=777, class_='station', active=2)
        row = lua.eval('reading(10)')
        self.assertIn('trade=restock:wheat=400', row)                # energy cells are done, space fuel is not bought
        self.assertNotIn('trade_offers=unread', row)

    def test_a_restock_station_that_shows_no_offers_gives_the_wares_of_its_short_steps(self):
        # live 24 Nov (GM_SupplyFactory, 'Deliver: Energy Cells 2%', step 2/5): the factory was unknown to the player,
        # X4 listed none of its offers, and no rule traded for ten minutes
        lua, g = world("W.steps={'Ware wheat 80%','Ware energycells 2%','Ware spacefuel 5%'}",
                       subtype='restock', target=777, class_='station', active=2)
        row = lua.eval('reading(10)')
        self.assertIn('trade=restock:energycells=?,spacefuel=? trade_offers=unread', row)
        self.assertIn('action=trade_give_energycells=100', row)     # nobody near sells it: one load of no count

    def test_the_missions_own_offer_named_in_the_objective_is_a_delivery(self):
        lua, g = world("W.steps={'600 Ware spacefuel to the casino','200 Ware wheat to the casino'}",
                       "W.trade={{id=71,ware='spacefuel',isbuyoffer=true,ismissionoffer=true,amount=600},"
                       "{id=72,ware='wheat',isbuyoffer=true,ismissionoffer=true,amount=200},"
                       "{id=70,ware='spacefuel',isbuyoffer=true,amount=50}}",
                       subtype='plot', maintype='plot', target=777, class_='station', objtype='deliver',
                       text='Deliver 600 Ware spacefuel to the casino')
        self.assertIn('trade=offer:spacefuel=600,wheat=200', lua.eval('reading(10)'))

    def test_a_mission_offer_no_text_names_is_none_of_this_missions(self):
        lua, g = world("W.trade={{id=71,ware='spacefuel',isbuyoffer=true,ismissionoffer=true,amount=600}}",
                       subtype='plot', maintype='plot', target=777, class_='station', objtype='deliver',
                       text='Deliver the goods')
        self.assertNotIn('trade=', lua.eval('reading(10)'))

    def test_an_objective_that_is_no_trade_leaves_the_missions_offers_alone(self):
        lua, g = world("W.trade={{id=71,ware='spacefuel',isbuyoffer=true,ismissionoffer=true,amount=600}}",
                       subtype='plot', maintype='plot', target=777, class_='station', objtype='talkto',
                       text='Talk to the owner of the Ware spacefuel')
        self.assertNotIn('trade=', lua.eval('reading(10)'))

    def test_the_built_in_restock_with_its_delivery_list_is_left_to_the_station_rule(self):
        lua, g = world("W.trade={{id=61,ware='energycells',isbuyoffer=true},"
                       "{id=62,ware='energycells',isbuyoffer=true,ismissionoffer=true}}",
                       "W.delivery={{'energycells',40}}",
                       subtype='restock', target=777, class_='station', dist=5000.0, text='Destroy the targets')
        row = lua.eval('reading(10)')
        self.assertNotIn('trade=', row)
        self.assertIn('dock_start', row)


class LoadTests(unittest.TestCase):
    """Nothing of the ware in the hold: bought where it is sold, or the BotGive cheat."""

    def test_a_seller_near_is_flown_to_docked_at_and_bought_from(self):
        lua, g = world(SUPPLY)
        row = lua.eval('reading(10)')
        self.assertIn('action=trade_dock_seller=903_flight=1', row)
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:903'])
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])
        lua.eval('reading(20)')                                     # the flight docks
        row = lua.eval('reading(30)')
        self.assertIn('action=trade_buy_foodrations=200_offer=64_seller=903', row)
        self.assertEqual(calls(g, 'trade:'), ['trade:64:200:true'])
        self.assertEqual(calls(g, 'signal'), ['signal:docked_player_trade_added'])
        self.assertEqual(calls(g, 'ui:BotGive'), [])

    def test_a_short_account_is_topped_up_by_the_wallet_first(self):
        lua, g = world(SUPPLY, docked=True, dock_at=903, money=500)
        row = lua.eval('reading(10)')
        self.assertIn('action=trade_wallet_credits=11500_for_foodrations=200', row)
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet=11500'])
        self.assertEqual(calls(g, 'trade:'), [])
        g.W.money = 12000
        self.assertIn('action=trade_buy_foodrations=200', lua.eval('reading(20)'))

    def test_a_payment_that_never_shows_lets_the_purchase_go_ahead_with_what_there_is(self):
        lua, g = world(SUPPLY, docked=True, dock_at=903, money=500)
        rows = readings(lua, 10, 60)
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet=11500'])
        self.assertIn('action=trade_buy_foodrations=200_offer=64_seller=903', rows[-1])

    def test_nobody_selling_it_the_gift_fills_what_the_hold_takes(self):
        lua, g = world(SUPPLY, "STATIONS['903']=nil", free=120)
        row = lua.eval('reading(10)')
        self.assertIn('action=trade_give_foodrations=120', row)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:foodrations=120:cargo'])

    def test_a_gift_that_never_shows_is_given_again_and_then_given_up(self):
        lua, g = world(SUPPLY, "STATIONS['903']=nil")
        rows = readings(lua, 10, 160)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:foodrations=200:cargo'] * 3)
        self.assertTrue(any(row and 'trade_give_failed_foodrations_gives=3' in row for row in rows))

    def test_purchases_that_never_show_turn_to_the_gift(self):
        lua, g = world(SUPPLY, docked=True, dock_at=903)
        readings(lua, 10, 110)
        self.assertEqual(calls(g, 'trade:'), ['trade:64:200:true', 'trade:64:200:true'])
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:foodrations=200:cargo'])

    def test_a_large_supply_never_buys_from_a_station_that_buys_the_ware_too(self):
        # 905: a trading station of the mission's faction, nearest, that sells food rations and buys them as well
        lua, g = world(SUPPLY, "STATIONS['905']={owner='argon',sector='20',dist=1000.0,offers={"
                       "{id=67,ware='foodrations',isselloffer=true,amount=1000,price=8},"
                       "{id=68,ware='foodrations',isbuyoffer=true,amount=400}}}")
        self.assertIn('action=trade_dock_seller=903_flight=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:903'])

    # 906 sells medical supplies near; docked at 903 the mission buys its food rations first
    MEDICINE_SELLER = ("STATIONS['906']={owner='teladi',sector='20',dist=4000.0,offers={"
                       "{id=69,ware='medicalsupplies',isselloffer=true,amount=1000,price=20}}}")

    def test_after_the_missions_first_bought_load_the_next_load_is_the_gift(self):
        lua, g = world(SUPPLY, self.MEDICINE_SELLER, docked=True, dock_at=903)
        self.assertIn('action=trade_buy_foodrations=200_offer=64_seller=903', lua.eval('reading(10)'))
        lua.execute("W.hold={foodrations=200} W.steps[2]='Ware foodrations (300 / 300)'")
        self.assertIn('action=trade_give_medicalsupplies=180', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'trade:'), ['trade:64:200:true'])
        self.assertEqual(calls(g, 'undock'), [])

    def test_with_two_bought_loads_allowed_the_next_load_is_bought_too(self):
        lua, g = world(SUPPLY, self.MEDICINE_SELLER, "X4LAN_MISSION_BOT.BOT_TRADE_BUY_LOADS=2", docked=True,
                       dock_at=903)
        lua.eval('reading(10)')
        lua.execute("W.hold={foodrations=200} W.steps[2]='Ware foodrations (300 / 300)'")
        self.assertIn('action=trade_undock_granted_seller=906', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'ui:BotGive'), [])

    def test_a_station_supply_may_buy_where_the_ware_is_bought_too(self):
        # the exclusion is the large supply's: a restock buys at the nearest seller of the ware
        lua, g = world("W.steps={'Ware wheat 10%'}",
                       "W.trade={{id=81,ware='wheat',isbuyoffer=true,amount=400}}",
                       "STATIONS['905']={owner='argon',sector='20',dist=1000.0,offers={"
                       "{id=67,ware='wheat',isselloffer=true,amount=1000,price=8},"
                       "{id=68,ware='wheat',isbuyoffer=true,amount=400}}}",
                       subtype='restock', target=777, class_='station', active=1)
        self.assertIn('action=trade_dock_seller=905_flight=1', lua.eval('reading(10)'))


class SellTests(unittest.TestCase):
    """A wanted ware in the hold: to the buyer, docked there, sold."""

    def test_a_carried_ware_goes_to_the_nearest_buyer_of_the_faction_in_the_named_sector(self):
        lua, g = world(SUPPLY, "W.hold={foodrations=200}")
        row = lua.eval('reading(10)')
        self.assertIn('action=trade_autopilot_buyer=901_distance=20000', row)   # 904 is nearer, in another sector
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:901'])
        self.assertIn('action=trade_flying_buyer=901', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:901'])               # flying already: not asked again

    def test_in_range_it_docks_and_docked_it_sells_what_the_buyer_takes(self):
        lua, g = world(SUPPLY, "W.hold={foodrations=200}", "STATIONS['901'].dist=5000.0")
        self.assertIn('action=trade_dock_buyer=901_flight=1', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        row = lua.eval('reading(30)')
        self.assertIn('action=trade_sell_foodrations=150_offer=61_buyer=901', row)
        self.assertEqual(calls(g, 'trade:'), ['trade:61:150:true'])
        self.assertEqual(calls(g, 'signal'), ['signal:docked_player_trade_added'])

    def test_a_whole_trip_buys_carries_and_sells(self):
        lua, g = world(SUPPLY)
        lua.eval('reading(10)')                                     # the seller's dock
        lua.eval('reading(20)')
        self.assertIn('trade_buy_foodrations=200', lua.eval('reading(30)'))
        lua.execute("W.hold={foodrations=200}")
        self.assertIn('action=trade_undock_granted_buyer=901', lua.eval('reading(40)'))
        lua.execute("W.docked=false W.dock_at=0")
        self.assertIn('action=trade_autopilot_buyer=901', lua.eval('reading(50)'))
        lua.execute("STATIONS['901'].dist=5000.0")
        self.assertIn('action=trade_dock_buyer=901_flight=1', lua.eval('reading(60)'))
        lua.eval('reading(70)')
        self.assertIn('action=trade_sell_foodrations=150_offer=61_buyer=901', lua.eval('reading(80)'))
        self.assertEqual(calls(g, 'trade:'), ['trade:64:200:true', 'trade:61:150:true'])
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:903', 'dockfly:901'])

    def test_docked_elsewhere_the_undock_comes_first_then_the_autopilot(self):
        lua, g = world(SUPPLY, "W.hold={foodrations=200}", docked=True, dock_at=903)
        self.assertIn('action=trade_undock_granted_buyer=901', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])
        rows = readings(lua, 20, 40)
        self.assertIn('action=trade_undock_wait_buyer=901', rows[0])
        self.assertIn('action=trade_undock_autopilot_buyer=901', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:901'])

    def test_a_buyer_whose_offer_is_gone_is_left_for_the_next(self):
        lua, g = world(SUPPLY, "W.hold={medicalsupplies=100}")
        self.assertIn('action=trade_dock_buyer=902', lua.eval('reading(10)'))
        lua.eval('reading(20)')                                     # docked at 902
        lua.execute("STATIONS['902'].offers={}")
        self.assertIn('action=trade_no_offer_buyer=902', lua.eval('reading(30)'))
        self.assertIn('action=trade_undock_granted_buyer=901', lua.eval('reading(40)'))

    def test_a_sale_that_never_shows_is_tried_again_then_the_next_buyer(self):
        lua, g = world(SUPPLY, "W.hold={medicalsupplies=100}", docked=True, dock_at=902)
        rows = readings(lua, 10, 110)
        self.assertEqual(calls(g, 'trade:'), ['trade:63:50:true', 'trade:63:50:true'])
        self.assertIn('action=trade_undock_granted_buyer=901', rows[-1])

    def test_docking_flights_that_end_undocked_leave_the_buyer_for_the_next(self):
        lua, g = world(SUPPLY, "W.hold={foodrations=100}", "STATIONS['901'].dist=5000.0",
                       "STATIONS['902'].dist=6000.0",
                       "STATIONS['902'].offers={{id=66,ware='foodrations',isbuyoffer=true,amount=400}}",
                       dock_result='limit')
        readings(lua, 10, 50)
        self.assertEqual(calls(g, 'dockfly'), ['dockfly:901', 'dockfly:901', 'dockfly:902'])

    def test_a_sector_no_text_names_is_the_ships_own(self):
        lua, g = world(SUPPLY, "W.hold={foodrations=200}", "W.ship_sector='21'",
                       text='Deliver: Foodstuffs to our stations')
        self.assertIn('action=trade_dock_buyer=904', lua.eval('reading(10)'))

    def test_a_sale_the_briefing_counts_goes_straight_on(self):
        lua, g = world(SUPPLY, "W.hold={medicalsupplies=100}", docked=True, dock_at=902)
        self.assertIn('action=trade_sell_medicalsupplies=50_offer=63_buyer=902', lua.eval('reading(10)'))
        lua.execute("W.hold={medicalsupplies=50} W.steps[3]='Ware medicalsupplies (50 / 180)'")
        self.assertIn('action=trade_sell_medicalsupplies=50_offer=63_buyer=902', lua.eval('reading(20)'))

    def test_a_sale_the_briefing_never_counts_leaves_that_buyer(self):
        lua, g = world(SUPPLY, "W.hold={medicalsupplies=100}", docked=True, dock_at=902)
        lua.eval('reading(10)')
        lua.execute("W.hold={medicalsupplies=50}")                  # sold, and the count stays at 0 / 180
        rows = readings(lua, 20, 40)
        self.assertIn('action=trade_wait_count_medicalsupplies', rows[0])
        self.assertIn('action=trade_not_counted_medicalsupplies_buyer=902', lua.eval('reading(50)'))
        self.assertIn('action=trade_undock_granted_buyer=901', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'trade:'), ['trade:63:50:true'])

    def test_with_no_buyer_in_sight_it_flies_to_the_missions_sector_to_look(self):
        lua, g = world(SUPPLY, "W.hold={foodrations=200}", "W.ship_sector='21'", "STATIONS['901'].offers={}")
        self.assertIn('action=trade_autopilot_look=901_distance=-1', lua.eval('reading(10)'))   # not 904: sector 21
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:901'])
        lua.execute("W.ship_sector='20'")
        self.assertIn('action=trade_no_buyer_foodrations', lua.eval('reading(20)'))


class RestockTests(unittest.TestCase):
    """A station's supply: the wares it is short of into its own buy offers, trip after trip."""

    STATION = r'''
      W.steps={'Ware energycells 80%','Ware wheat 10%'}
      W.trade={{id=81,ware='wheat',isbuyoffer=true,amount=400},{id=82,ware='energycells',isbuyoffer=true,amount=900}}
'''

    def test_docked_at_the_station_it_gives_sells_and_gives_again_while_it_is_short(self):
        lua, g = world(self.STATION, subtype='restock', target=777, class_='station', active=2, docked=True,
                       dock_at=777)
        self.assertIn('action=trade_give_wheat=400', lua.eval('reading(10)'))
        lua.execute("W.hold={wheat=400}")
        self.assertIn('action=trade_sell_wheat=400_offer=81_buyer=777', lua.eval('reading(20)'))
        lua.execute("W.hold={} W.trade[1].amount=100")
        self.assertIn('action=trade_give_wheat=100', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'trade:'), ['trade:81:400:true'])
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:wheat=400:cargo', 'ui:BotGive:wheat=100:cargo'])

    def test_far_from_the_station_the_load_is_carried_there(self):
        lua, g = world(self.STATION, "W.hold={wheat=400}", subtype='restock', target=777, class_='station', active=2,
                       dist=40000.0)
        self.assertIn('action=trade_autopilot_buyer=777_distance=40000', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])

    def test_docked_where_the_offers_stay_unread_a_carried_ware_rests_and_the_next_goes_on(self):
        lua, g = world("W.steps={'Ware wheat 80%','Ware energycells 2%','Ware spacefuel 5%'}",
                       "W.hold={energycells=100}", subtype='restock', target=777, class_='station', active=2,
                       docked=True, dock_at=777)
        self.assertIn('action=trade_no_offer_buyer=777', lua.eval('reading(10)'))
        self.assertIn('action=trade_give_spacefuel=100', lua.eval('reading(20)'))   # the energy cells rest
        self.assertEqual(calls(g, 'trade:'), [])

    def test_a_ware_the_hold_has_no_room_for_waits_while_the_next_is_traded(self):
        # wheat would go into a storage the ship lacks: the energy cells are loaded first, the rule does not stand aside
        lua, g = world("W.steps={'Ware wheat 10%','Ware energycells 20%'}",
                       "W.trade={{id=81,ware='wheat',isbuyoffer=true,amount=400},"
                       "{id=82,ware='energycells',isbuyoffer=true,amount=900}}",
                       "env.GetFreeCargoAfterTradeOrders=function(ship,ware) if ware=='wheat' then return 0 end "
                       "return W.free end",
                       subtype='restock', target=777, class_='station', active=1, docked=True, dock_at=777)
        self.assertIn('action=trade_give_energycells=500', lua.eval('reading(10)'))


class FlightTests(unittest.TestCase):
    """Far from a station: the autopilot, the mission's guidance to its own station, and asks that never begin."""

    # GM_SupplyFactory as it was live on 24 Nov: the factory 777, unknown to the player, in another sector (21; the
    # module's read 's2'), its offers unread; the ship docked at the offer station 950 in sector 20.
    UNKNOWN = r'''
      W.steps={'Ware wheat 80%','Ware energycells 2%','Ware spacefuel 5%'}
      W.target_sector='21'
      STATIONS['950']={owner='paranid',sector='20',dist=100.0,offers={}}
'''

    def restock(self, *parts, **extra):
        settings = dict(subtype='restock', target=777, class_='station', active=2, sector='s2')
        settings.update(extra)
        return world(self.UNKNOWN, *parts, **settings)

    def test_the_live_restock_of_an_unknown_factory_undocks_and_flies_the_missions_guidance(self):
        lua, g = self.restock("W.hold={energycells=100}", docked=True, dock_at=950)
        self.assertIn('action=trade_undock_granted_buyer=777', lua.eval('reading(10)'))
        lua.execute('W.docked=false W.dock_at=0')
        row = lua.eval('reading(20)')
        self.assertIn('trade=restock:energycells=?,spacefuel=? trade_offers=unread', row)
        self.assertIn('action=trade_guidance_buyer=777_distance=-1', row)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        self.assertEqual(calls(g, 'autopilot:'), [])                # not StartAutoPilot: X4 took it back live
        self.assertIn('action=trade_guidance_flying_buyer=777', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])      # flying: Shift+A is not pressed again

    def test_a_guidance_flight_that_stops_in_another_sector_is_asked_again_as_no_miss(self):
        lua, g = self.restock("W.hold={energycells=100}")
        self.assertIn('action=trade_guidance_buyer=777_distance=-1', lua.eval('reading(10)'))
        lua.execute("AP=false W.ship_sector='22'")                 # through a gate, and the autopilot ended there
        row = lua.eval('reading(20)')                               # the same words: no new row
        self.assertNotIn('missed=', row or '')
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])

    def test_the_mission_is_made_the_active_one_before_its_guidance_is_flown(self):
        lua, g = self.restock("W.hold={energycells=100}", "ACTIVE=901ULL",
                              "C.GetActiveMissionID=function() return ACTIVE end")
        self.assertIn('action=trade_guidance_activate_buyer=777', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'active:'), ['active:900ULL', 'active:900ULL'])   # the bot's first reading, then this
        self.assertEqual(calls(g, 'toggle'), [])
        self.assertIn('action=trade_guidance_buyer=777', lua.eval('reading(20)'))   # once a flight: then Shift+A
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_an_autopilot_flying_elsewhere_is_stopped_before_the_guidance(self):
        lua, g = self.restock("W.hold={energycells=100}", "AP=true")
        self.assertIn('action=trade_guidance_stop_buyer=777', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot_stop'), ['autopilot_stop'])
        self.assertEqual(calls(g, 'toggle'), [])                     # Shift+A would only have turned that one off
        self.assertIn('action=trade_guidance_buyer=777', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_in_the_stations_sector_an_autopilot_that_never_begins_turns_to_the_guidance(self):
        lua, g = self.restock("W.hold={energycells=100}", "W.target_sector='20'", NEVER_FLIES, dist=40000.0,
                              sector='s1')
        rows = readings(lua, 10, 30)
        self.assertIn('action=trade_autopilot_buyer=777_distance=40000', rows[0])
        self.assertIn('action=trade_autopilot_buyer=777_distance=40000_missed=1', rows[1])
        self.assertIn('action=trade_guidance_buyer=777_distance=40000_missed=2', rows[2])
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:777'] * 2)
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])

    def test_the_missions_station_keeps_its_ways_in_turn(self):
        lua, g = self.restock("W.hold={energycells=100}", "W.target_sector='20'", NEVER_FLIES,
                              "C.ToggleAutoPilot=function(c) note('toggle:'..tostring(c)) return true end",
                              dist=40000.0, sector='s1')
        rows = readings(lua, 10, 50)
        self.assertIn('action=trade_guidance_buyer=777_distance=40000_missed=2', rows[2])
        self.assertIn('action=trade_autopilot_buyer=777_distance=40000_missed=2', rows[4])   # round again, never given up
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'] * 2)

    def test_a_seller_no_flight_reaches_is_given_up_and_the_gift_loads_the_ware(self):
        lua, g = world(SUPPLY, NEVER_FLIES, "STATIONS['903'].dist=20000.0")
        rows = readings(lua, 10, 40)
        self.assertIn('action=trade_autopilot_seller=903_distance=20000', rows[0])
        self.assertIn('action=trade_fly_failed_seller=903_ways=1', rows[2])
        self.assertIn('action=trade_give_foodrations=200', rows[3])
        self.assertEqual(calls(g, 'autopilot:'), ['autopilot:903'] * 2)
        self.assertEqual(calls(g, 'toggle'), [])                     # another station's flight never asks the guidance


class OfferTests(unittest.TestCase):
    """The mission's own trade offers (RML_Trade_Wares): delivered into, or bought from."""

    CASINO = r'''
      W.steps={'600 Ware spacefuel to the casino','200 Ware wheat to the casino'}
      W.trade={{id=71,ware='spacefuel',isbuyoffer=true,ismissionoffer=true,amount=600},
               {id=72,ware='wheat',isbuyoffer=true,ismissionoffer=true,amount=200},
               {id=70,ware='spacefuel',isbuyoffer=true,amount=50}}
      W.hold={spacefuel=600,wheat=200}
'''

    def casino(self, **extra):
        settings = dict(subtype='plot', maintype='plot', target=777, class_='station', objtype='deliver',
                        text='Deliver 600 Ware spacefuel to the casino', dist=120000.0)
        settings.update(extra)
        return world(self.CASINO, **settings)

    def test_the_pirate_start_flies_its_hold_to_the_casino_and_delivers_it_into_the_missions_offers(self):
        lua, g = self.casino()
        self.assertIn('action=trade_autopilot_buyer=777', lua.eval('reading(10)'))
        g.W.dist = 5000.0
        self.assertIn('action=trade_dock_buyer=777_flight=1', lua.eval('reading(20)'))
        lua.eval('reading(30)')
        row = lua.eval('reading(40)')
        self.assertIn('trade_sell_spacefuel=600_offer=71_sell_wheat=200_offer=72_buyer=777', row)
        self.assertEqual(calls(g, 'trade:'), ['trade:71:600:true', 'trade:72:200:true'])   # not the station's own 70
        self.assertEqual(calls(g, 'signal'), ['signal:docked_player_trade_added'])     # one Confirm for both

    def test_docked_with_the_wares_the_custom_step_sells_into_the_docks_offers(self):
        lua, g = world("STATIONS['950']={owner='scaleplate',sector='20',dist=100.0,offers={"
                       "{id=91,ware='spacefuel',isbuyoffer=true,ismissionoffer=true,amount=600}}}",
                       "W.hold={spacefuel=600}",
                       subtype='plot', maintype='plot', objtype='custom', text='Ware spacefuel', docked=True,
                       dock_at=950)
        row = lua.eval('reading(10)')
        self.assertIn('trade=offer:spacefuel=600', row)
        self.assertIn('action=trade_sell_spacefuel=600_offer=91_buyer=950', row)
        self.assertEqual(calls(g, 'undock'), [])

    def test_a_large_supply_docked_by_another_missions_offer_never_sells_into_it(self):
        lua, g = world(SUPPLY, "STATIONS['950']={owner='scaleplate',sector='20',dist=100.0,offers={"
                       "{id=91,ware='foodrations',isbuyoffer=true,ismissionoffer=true,amount=600}}}",
                       "W.hold={foodrations=200}", objtype='deliver', docked=True, dock_at=950)
        row = lua.eval('reading(10)')
        self.assertIn('trade=supply:', row)
        self.assertIn('action=trade_undock_granted_buyer=901', row)
        self.assertEqual(calls(g, 'trade:'), [])

    def test_docked_without_the_wares_the_custom_step_is_none_of_the_trades(self):
        lua, g = world("STATIONS['950']={owner='scaleplate',sector='20',dist=100.0,offers={"
                       "{id=91,ware='spacefuel',isbuyoffer=true,ismissionoffer=true,amount=600}}}",
                       subtype='plot', maintype='plot', objtype='custom', text='Ware spacefuel', docked=True,
                       dock_at=950)
        self.assertNotIn('trade=', lua.eval('reading(10)'))

    def test_a_delivery_whose_wares_are_not_in_the_hold_loads_them_first(self):
        lua, g = self.casino(dist=5000.0)
        lua.execute("W.hold={}")
        self.assertIn('action=trade_give_spacefuel=500', lua.eval('reading(10)'))   # the hold takes 500 of 600

    def test_a_buy_objective_buys_from_the_missions_sell_offer(self):
        lua, g = world("W.trade={{id=73,ware='wheat',isselloffer=true,ismissionoffer=true,amount=400,price=5},"
                       "{id=74,ware='wheat',isselloffer=true,amount=900,price=4}}",
                       subtype='plot', maintype='plot', target=777, class_='station', objtype='buy',
                       text='Buy 400 Ware wheat here', docked=True, dock_at=777)
        row = lua.eval('reading(10)')
        self.assertIn('trade=offer:wheat=400', row)
        self.assertIn('action=trade_buy_wheat=400_offer=73_seller=777', row)
        self.assertEqual(calls(g, 'trade:'), ['trade:73:400:true'])

    def test_a_sale_the_missions_station_never_shows_stops_with_sale_refused(self):
        # the restock station's buy offer takes the queued trade, and the hold never changes (the capture refused it)
        lua, g = world(RestockTests.STATION, "W.hold={wheat=400}", subtype='restock', target=777, class_='station',
                       active=2, docked=True, dock_at=777)
        rows = readings(lua, 10, 200)
        self.assertEqual(calls(g, 'trade:'), ['trade:81:400:true'] * 2)        # not queued again after the second
        stops = [row for row in rows if row and 'action=trade_sale_refused_wheat_buyer=777_tries=2' in row]
        self.assertTrue(stops)
        self.assertIn('trade_sale_refused_wheat', rows[-1] or stops[-1])
        self.assertEqual(calls(g, 'ui:BotGive'), [])

    def test_a_purchase_from_the_missions_offer_that_never_shows_stops_with_purchase_refused(self):
        lua, g = world("W.trade={{id=73,ware='wheat',isselloffer=true,ismissionoffer=true,amount=400,price=5}}",
                       subtype='plot', maintype='plot', target=777, class_='station', objtype='buy',
                       text='Buy 400 Ware wheat here', docked=True, dock_at=777)
        rows = readings(lua, 10, 200)
        self.assertEqual(calls(g, 'trade:'), ['trade:73:400:true'] * 2)
        self.assertTrue(any(row and 'action=trade_purchase_refused_wheat_seller=777_tries=2' in row for row in rows))

    def test_a_sale_that_shows_clears_the_refusals(self):
        lua, g = world(RestockTests.STATION, "W.hold={wheat=400}", subtype='restock', target=777, class_='station',
                       active=2, docked=True, dock_at=777)
        readings(lua, 10, 60)                                       # the first sale timed out, the second is queued
        lua.execute("W.hold={wheat=300}")                           # the second shows
        self.assertIn('action=trade_sell_wheat=300', lua.eval('reading(70)'))
        # the count starts again: one more timed-out sale (at 120) is not yet a refusal, as it would be without the reset
        rows = readings(lua, 80, 160)
        self.assertFalse(any(row and 'sale_refused' in row for row in rows))
        self.assertEqual(calls(g, 'trade:'), ['trade:81:400:true'] * 2 + ['trade:81:300:true'] * 2)


class NamesTests(unittest.TestCase):
    """The economy ware names: kept only once X4 named some."""

    def test_a_first_read_without_names_is_asked_again_and_says_so(self):
        lua, g = world(SUPPLY, "W.names_missing=true",
                       "local base_count=C.GetNumWares",
                       "C.GetNumWares=function(tags) if W.names_missing then return 0 end return base_count(tags) end")
        row = lua.eval('reading(10)')
        self.assertIn('trade=no_ware_names', row)
        self.assertNotIn('trade=supply', row)
        g.W.names_missing = False
        rows = readings(lua, 20, 100)
        self.assertTrue(any(row and 'trade=supply:foodrations=200' in row for row in rows))
        # until the rescan the failed read is not repeated
        self.assertIn('trade=no_ware_names', rows[0] or '')


class BarterTests(unittest.TestCase):
    """A barter is the barter rule's, also when only its objective text or its reader tells."""

    STATION = ("W.trade={{id=81,ware='energycells',isbuyoffer=true,ismissionoffer=true,amount=1501}}")

    def test_the_control_without_barter_words_is_a_delivery(self):
        lua, g = world(self.STATION, target=777, class_='station', objtype='deliver',
                       text='Deliver: 1501 Ware energycells')
        self.assertIn('trade=offer:energycells=1501', lua.eval('reading(10)'))

    def test_a_barter_objective_text_with_unread_steps_is_never_traded(self):
        lua, g = world(self.STATION, target=777, class_='station', objtype='deliver',
                       text='Deliver: 0 / 1501 x Ware energycells')
        for row in readings(lua, 10, 30):
            self.assertNotIn('trade=', row or '')
        self.assertEqual(calls(g, 'trade:'), [])

    def test_the_barter_readers_plan_keeps_the_trade_away(self):
        lua, g = world(self.STATION,
                       "X4LAN_MISSION_BOT.reader{name='barter',order=20,read=function(ctx) ctx.barter_phase='receive' end}",
                       target=777, class_='station', objtype='deliver', text='Deliver: 1501 Ware energycells')
        self.assertNotIn('trade=', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'trade:'), [])


# The cargo ship rule's place (tools/dev/native_gate_bot_ship.lua, rule ship at 95), stubbed: it answers every
# reading that reaches it. W.ship_phase sets its plan for this mission; W.need what its M.ship_need answers (nil: no
# need), and every call of it notes how many wares ctx.trade_wares listed.
SHIP_STUB = r'''
      local M=X4LAN_MISSION_BOT
      M.rule{name='ship',order=95,when=function(ctx) return true end,act=function(ctx) return 'ship_stub' end}
      M.reader{name='zz_ship_plan',order=5,read=function(ctx)
        if W.ship_phase then
          ctx.state.ship_plan={mission=ctx.mission.id,phase=W.ship_phase}
        end
      end}
      M.reader{name='zz_wares',order=30,read=function(ctx)
        local words={}
        for _,entry in ipairs(ctx.trade_wares or {}) do
          words[#words+1]=entry.ware..':'..tostring(entry.amount)..':'..tostring(entry.inventory)
        end
        ctx.row_extra[#ctx.row_extra+1]='zz_wares='..table.concat(words,',')
      end}
'''

NEED_STUB = r'''
      X4LAN_MISSION_BOT.ship_need=function(ctx)
        note('need:'..#(ctx.trade_wares or {}))
        return W.need
      end
'''


class StandAsideTests(unittest.TestCase):
    """The rule answers only while it can work, so that the cargo ship rule (95) gets the readings it needs."""

    def test_the_plans_wares_are_published_as_a_ware_list(self):
        lua, g = world(SUPPLY, SHIP_STUB)
        row = lua.eval('reading(10)')
        self.assertIn('zz_wares=foodrations:200:false,medicalsupplies:180:false', row)

    def test_a_job_without_a_count_publishes_the_load(self):
        lua, g = world(SHIP_STUB, "W.trade={{id=73,ware='wheat',isselloffer=true,ismissionoffer=true,price=5}}",
                       subtype='plot', maintype='plot', target=777, class_='station', objtype='buy',
                       text='Buy Ware wheat here')
        self.assertIn('zz_wares=wheat:100:false', lua.eval('reading(10)'))

    def test_an_empty_hold_that_takes_none_leaves_the_reading_to_the_ship_rule(self):
        lua, g = world(SUPPLY, SHIP_STUB, free=0)
        row = lua.eval('reading(10)')
        self.assertIn('trade=supply:', row)
        self.assertIn('action=ship_stub', row)
        self.assertEqual(calls(g, 'ui:BotGive'), [])
        self.assertEqual(calls(g, 'dockfly'), [])

    def test_without_the_ship_rule_the_guidance_gets_it_as_before_the_trade(self):
        lua, g = world(SUPPLY, free=0)
        self.assertNotIn('action=trade_', lua.eval('reading(10)'))

    def test_a_carried_ware_is_still_sold_when_the_hold_takes_no_more(self):
        lua, g = world(SUPPLY, SHIP_STUB, "W.hold={foodrations=200}", free=0)
        self.assertIn('action=trade_autopilot_buyer=901', lua.eval('reading(10)'))

    def test_a_hold_with_room_trades_beside_the_ship_rule(self):
        lua, g = world(SUPPLY, SHIP_STUB)
        self.assertIn('action=trade_dock_seller=903', lua.eval('reading(10)'))

    def test_a_ship_purchase_under_way_has_the_readings_even_with_wares_in_the_hold(self):
        lua, g = world(SUPPLY, SHIP_STUB, "W.hold={foodrations=200}", ship_phase='travel')
        self.assertIn('action=ship_stub', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), [])

    def test_a_ship_rule_that_is_done_or_failed_gives_the_readings_back(self):
        for phase in ('done', 'failed'):
            lua, g = world(SUPPLY, SHIP_STUB, NEED_STUB, "W.need={words='container=900/0'}", ship_phase=phase)
            self.assertIn('action=trade_dock_seller=903', lua.eval('reading(10)'))

    def test_a_ship_need_the_ship_rule_has_not_been_asked_for_takes_an_empty_hold(self):
        lua, g = world(SUPPLY, SHIP_STUB, NEED_STUB, "W.need={words='container=900/100'}")
        self.assertIn('action=ship_stub', lua.eval('reading(10)'))
        self.assertIn('need:2', calls(g, 'need:'))                  # it saw both supply wares
        self.assertEqual(calls(g, 'dockfly'), [])

    def test_a_ship_need_waits_while_the_hold_carries_wares_to_sell(self):
        lua, g = world(SUPPLY, SHIP_STUB, NEED_STUB, "W.need={words='container=900/100'}",
                       "W.hold={foodrations=200}")
        self.assertIn('action=trade_autopilot_buyer=901', lua.eval('reading(10)'))

    def test_no_ship_need_the_trade_goes_on(self):
        lua, g = world(SUPPLY, SHIP_STUB, NEED_STUB)
        self.assertIn('action=trade_dock_seller=903', lua.eval('reading(10)'))
        self.assertTrue(calls(g, 'need:'))

    def test_another_missions_ship_plan_is_not_this_ones(self):
        lua, g = world(SUPPLY, SHIP_STUB, "W.hold={foodrations=200}",
                       "M_OTHER=X4LAN_MISSION_BOT.reader{name='zz_other_plan',order=6,read=function(ctx)"
                       " ctx.state.ship_plan={mission='other',phase='travel'} end}")
        self.assertIn('action=trade_autopilot_buyer=901', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
