"""Rule fleet (tools/dev/native_gate_bot_fleet.lua): buy the ships a mission wants, send them to its spot, leave the
circle, hand them over. Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The mission (id 900): objective.deliver on sector 777 (the target, class sector), type build. Two yards: 8001 (Argon,
# in sector 777, builds a frigate and a fighter) and 8002 (Teladi, in sector 999, a cheaper fighter). The player's
# ship is 555; ships of the player's faction are SHIPS (by digits).
FLEET_WORLD = r'''
      W.target=777
      W.class='sector'
      W.subtype='build'
      W.text='Deliver ships'
      W.objtype='deliver'
      W.step=1
      W.desc=''
      W.requested={}
      W.money=10000000
      W.task='4096'
      W.licence=''
      W.has_licence=false
      W.button=''
      W.question=0
      W.here='999'
      W.pos={x=0,y=0,z=0}
      W.own_name='Own ship'
      MACROS={
        ship_arg_m_frigate_01_a_macro={name='Cerberus',typename='Frigate',ware='ship_arg_m_frigate_01_a',class='ship_m'},
        ship_arg_s_fighter_01_a_macro={name='Elite',typename='Fighter',ware='ship_arg_s_fighter_01_a',class='ship_s'},
        ship_tel_s_fighter_01_a_macro={name='Kestrel',typename='Fighter',ware='ship_tel_s_fighter_01_a',class='ship_s'},
        weapon_x_macro={name='Pulse',ware='weapon_x'},
      }
      PRICES={ship_arg_m_frigate_01_a=1000000,ship_arg_s_fighter_01_a=60000,ship_tel_s_fighter_01_a=50000,weapon_x=10000}
      YARDS={
        ['8001']={owner='argon',sector='777',macros={'ship_arg_m_frigate_01_a_macro','ship_arg_s_fighter_01_a_macro'}},
        ['8002']={owner='teladi',sector='999',macros={'ship_tel_s_fighter_01_a_macro'}},
      }
      SHIPS={}
      SECTORS={}
      local function digits_of(id) return tostring(id):match('%d+') end
      function sector_of(digits)
        SECTORS[digits]=SECTORS[digits] or make_id(digits)
        return SECTORS[digits]
      end
      C.GetActiveObjectiveType=function() return W.objtype end
      C.GetMissionIDDetails=function(m) return {activeBriefingStep=W.step,numBriefingObjectives=3,missionDescription=W.desc} end
      C.GetMissionObjectiveStep3=function(m,i) return {actiontext=nil} end
      C.GetNumRequestedMissionShips=function() return #W.requested end
      C.GetRequestedMissionShips=function(buf,n)
        for i,r in ipairs(W.requested) do
          buf[i-1].missionid=tonumber(r[1])+0ULL
          buf[i-1].macroname=r[2]
          buf[i-1].amount=r[3]
        end
        return #W.requested
      end
      env.GetContainedStationsByOwner=function(faction)
        local out={}
        for _,digits in ipairs({'8001','8002'}) do
          if YARDS[digits].owner==faction then out[#out+1]=make_id(digits) end
        end
        return out
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,...)
        local digits=ids[id]
        local yard=YARDS[digits]
        if yard then
          if a=='canbuildships' then return true,true,true,yard.owner,false end
          if a=='sectorid' then return sector_of(yard.sector) end
        end
        local ship=SHIPS[digits]
        if ship then
          if a=='macro' then return ship.macro end
          if a=='assignedpilot' then return ship.pilot end
          if a=='sectorid' then return sector_of(ship.sector) end
        end
        if digits=='555' then
          if a=='owner' then return 'player' end
          if a=='sectorid' then return sector_of(W.here) end
        end
        return base_data(id,a,...)
      end
      env.GetFactionData=function(owner,key) return true end
      C.GetNumContainerBuilderMacros=function(id) return #YARDS[digits_of(id)].macros end
      C.GetContainerBuilderMacros=function(buf,n,id)
        for i,m in ipairs(YARDS[digits_of(id)].macros) do buf[i-1]=m end
        return #YARDS[digits_of(id)].macros
      end
      env.GetMacroData=function(m,...)
        local d=MACROS[m] or {}
        local keys={...}
        local out={}
        for i,k in ipairs(keys) do out[i]=({name=d.name,shiptypename=d.typename,ware=d.ware})[k] end
        return unpack(out,1,#keys)
      end
      C.GetMacroClass=function(m) return (MACROS[m] or {}).class or '' end
      C.GetBuildWarePrice=function(id,ware) return PRICES[ware] or 0 end
      local base_ware=env.GetWareData
      env.GetWareData=function(ware,key,...)
        if PRICES[ware] then
          if key=='tradelicence' then return W.licence,false,{},false end
          return nil
        end
        return base_ware(ware,key,...)
      end
      env.HasLicence=function(who,licence,owner)
        note('licence:'..licence..':'..owner)
        return W.has_licence
      end
      env.GetPlayerMoney=function() return W.money end
      env.ReadText=function(page,id)
        if page==30004 and id==1050 then return 'Ship' end
        if page==30004 and id==1051 then return 'Ships' end
        return 'Deliver...'
      end
      local base_event=env.AddUITriggeredEvent
      env.AddUITriggeredEvent=function(screen,control,v)
        if control=='Wallet' then note('ui:Wallet:'..v.credits) else base_event(screen,control,v) end
      end
      -- the loadout every purchase takes (a test may set another)
      function LOADOUT()
        return {numweapons=1,weapons={[0]={macro='weapon_x_macro'}},numturrets=0,numshields=0,numengines=0,
          numturretgroups=0,numshieldgroups=0}
      end
      env.Helper={getLoadoutHelper2=function(f1,f2,kind,mid,macro)
        note('mission_loadout:'..macro)
        return LOADOUT()
      end}
      tools.build={session={},
        tools={loadout=function(station,macro,object,level)
          note('loadout:'..macro..':'..tostring(level))
          return LOADOUT()
        end},
        script=function(plan,start,t)
          local e=plan[1]
          return {[start+e[1]]={{op=e[2],call=function(S)
            local station=t.saved_id(e[3])
            t.loadout(station,e[4])
            note('buy:'..tostring(station)..':'..e[4]..':'..e[5]..':'..e[6])
            return W.task
          end}}}
        end}
      C.GetNumAllFactionShips=function(owner)
        local count=0
        for _ in pairs(SHIPS) do
          count=count+1
        end
        return count
      end
      C.GetAllFactionShips=function(buf,n,owner)
        local list={}
        for digits in pairs(SHIPS) do list[#list+1]=digits end
        table.sort(list)
        for i,digits in ipairs(list) do buf[i-1]=tonumber(digits)+0ULL end
        return #list
      end
      C.GetComponentName=function(id)
        local digits=digits_of(id)
        if digits=='555' then return W.own_name end
        return SHIPS[digits] and SHIPS[digits].name or ''
      end
      C.GetObjectPositionInSector=function(id)
        local digits=digits_of(id)
        if digits=='555' then return W.pos end
        return SHIPS[digits].pos
      end
      C.IsOrderSelectableFor=function(order,id) return true end
      env.CreateOrder=function(ship,order,params)
        local d=params.destination
        note('order:'..ids[ship]..':'..order..':'..ids[d[1]]..':'..math.floor(d[2][1]))
        return 0
      end
      C.GetMissionBriefingButton=function(m) return W.button end
      C.MissionBriefingInteractButtonClicked=function(m) note('button:'..tostring(m)) end
      env.RaisePlayerInteractionEvent=function(id) note('answer:'..id) end
      gate.md_media_question=function() return W.question end
'''


def fleet(**world):
    lua, g = bot(FLEET_WORLD)
    for key, value in world.items():
        g.W[key] = value
    return lua, g


def ships(lua, *entries):
    """SHIPS of the player's faction: (digits, macro, sector, x, name, pilot)."""
    for digits, macro, sector, x, name, pilot in entries:
        lua.execute("SHIPS['%s']={macro='%s',sector='%s',pos={x=%d,y=0,z=0},name='%s',pilot=%s}"
                    % (digits, macro, sector, x, name, 'make_id("1")' if pilot else 'nil'))


def arrive(lua):
    """The guidance flight asked (reading 10), then stopped in the mission's sector: the spot is taken at reading 30
    (M.BOT_FLEET_ARRIVED readings of 'guidance arrived'); reading 30's row."""
    lua.eval('reading(10)')
    lua.execute("AP=false")
    lua.execute("W.here='777'")
    lua.eval('reading(20)')
    return lua.eval('reading(30)')


class FleetBuyTests(unittest.TestCase):
    """What the mission wants is bought at the best yard, one purchase a reading."""

    def test_a_listed_macro_is_bought_with_its_mission_loadout_at_a_yard_that_builds_it(self):
        lua, g = fleet()
        lua.execute("W.requested={{'900','ship_arg_m_frigate_01_a_macro',1},{'901','ship_arg_s_fighter_01_a_macro',4}}")
        row = lua.eval('reading(10)')
        # hull 1,000,000 + the loadout's weapon 10,000, and 5 % on top
        self.assertIn('action=fleet_buy_ship_arg_m_frigate_01_a_macro_yard=8001_price=1060500_task=4096_kind=1_bought=1/1', row)
        self.assertEqual(calls(g, 'buy'), ['buy:8001ULL:ship_arg_m_frigate_01_a_macro:1060500:MT Fleet 900 1'])
        self.assertIn('mission_loadout:ship_arg_m_frigate_01_a_macro', calls(g, 'mission_loadout'))
        self.assertEqual(calls(g, 'loadout'), [])                    # not the yard's preset
        lua.eval('reading(20)')                                       # bought already (another mission's line is not ours)
        self.assertEqual(len(calls(g, 'buy')), 1)

    def test_a_ship_type_line_buys_the_cheapest_hull_of_that_type_in_the_missions_sector_first(self):
        lua, g = fleet(desc='Bring us:\n2x Fighter\n Equipment:\n')
        self.assertIn('fleet_buy_ship_arg_s_fighter_01_a_macro_yard=8001', lua.eval('reading(10)'))
        self.assertIn('bought=2/2', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'loadout'), ['loadout:ship_arg_s_fighter_01_a_macro:1'] * 4)   # the high preset
        self.assertIn('action=fleet_guidance_autopilot_ships=0/2', lua.eval('reading(30)'))     # then to the spot
        self.assertEqual(len(calls(g, 'buy')), 2)

    def test_short_of_money_the_wallet_cheat_comes_first_and_the_purchase_at_the_next_reading(self):
        lua, g = fleet(desc='1x Cerberus', money=60500)
        self.assertIn('action=fleet_wallet_credits=1250000_for=ship_arg_m_frigate_01_a_macro', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet:1250000'])
        self.assertEqual(calls(g, 'buy'), [])
        g.W.money = 5000000
        self.assertIn('fleet_buy_ship_arg_m_frigate_01_a_macro', lua.eval('reading(20)'))

    def test_the_wallet_that_brings_no_money_is_tried_again_and_nothing_is_bought_short(self):
        lua, g = fleet(desc='1x Cerberus', money=60500)
        rows = [lua.eval('reading(%d)' % t) for t in range(10, 210, 10)]
        self.assertIn('action=fleet_wallet_credits=1250000_for=ship_arg_m_frigate_01_a_macro_try=1', rows[0])
        self.assertIn('action=fleet_buy_short_money=60500_price=1060500_wallet=1', rows[1])
        self.assertEqual(calls(g, 'buy'), [])
        wallet = g.X4LAN_MISSION_BOT.BOT_FLEET_WALLET_TRIES
        self.assertEqual(len(calls(g, 'ui:Wallet')), wallet)
        self.assertIn('_spent', rows[-1])

    def test_a_refused_purchase_lets_the_wallet_pay_again_for_the_next_yard(self):
        lua, g = fleet(desc='1x Fighter', money=0, task=None)
        self.assertIn('fleet_wallet_credits=', lua.eval('reading(10)'))
        g.W.money = 80000
        self.assertIn('refused=nil', lua.eval('reading(20)'))
        g.W.money = 0                                                 # the refused one's payment is gone
        g.W.task = '77'
        self.assertIn('action=fleet_wallet_credits=', lua.eval('reading(30)'))
        self.assertEqual(len(calls(g, 'ui:Wallet')), 2)
        g.W.money = 80000
        self.assertIn('fleet_buy_ship_tel_s_fighter_01_a_macro_yard=8002_price=', lua.eval('reading(40)'))

    def test_a_yard_that_cannot_build_the_mission_loadout_is_left_out(self):
        lua, g = fleet()
        lua.execute("YARDS['8002'].macros={'ship_tel_s_fighter_01_a_macro','ship_arg_m_frigate_01_a_macro'}")
        lua.execute("C.CanBuildMissionLoadout=function(id,mid,macro) note('can:'..tostring(id)); return tostring(id)~='8001ULL' end")
        lua.execute("W.requested={{'900','ship_arg_m_frigate_01_a_macro',1}}")
        self.assertIn('fleet_buy_ship_arg_m_frigate_01_a_macro_yard=8002', lua.eval('reading(10)'))
        self.assertIn('can:8001ULL', calls(g, 'can'))
        self.assertEqual([c.split(':')[1] for c in calls(g, 'buy')], ['8002ULL'])

    def test_the_price_counts_ammo_units_and_software(self):
        lua, g = fleet(desc='1x Cerberus')
        lua.execute("""
          MACROS.missile_x_macro={ware='missile_x'}
          MACROS.drone_x_macro={ware='drone_x'}
          PRICES.missile_x=1000
          PRICES.drone_x=5000
          PRICES.software_x=20000
          function LOADOUT()
            return {numweapons=0,numturrets=0,numshields=0,numengines=0,numturretgroups=0,numshieldgroups=0,
              numammo=1,ammo={[0]={macro='missile_x_macro',amount=4}},
              numunits=1,units={[0]={macro='drone_x_macro',amount=2}},
              numsoftware=1,software={[0]={ware='software_x'}}}
          end""")
        # 1,000,000 + 4 x 1,000 + 2 x 5,000 + 20,000 = 1,034,000, and 5 % on top
        self.assertIn('price=1085700_', lua.eval('reading(10)'))

    def test_an_empty_loadout_is_the_hull_alone_and_an_unreadable_one_the_fallback(self):
        lua, g = fleet(desc='1x Cerberus')
        lua.execute("function LOADOUT() return {numweapons=0,numturrets=0,numshields=0,numengines=0,numturretgroups=0,numshieldgroups=0} end")
        self.assertIn('price=1050000_', lua.eval('reading(10)'))
        lua, g = fleet(desc='1x Cerberus')
        lua.execute("function LOADOUT() return {numweapons=1} end")   # weapons cannot be read: the read raises
        self.assertIn('price=3150000_', lua.eval('reading(10)'))

    def test_a_refused_purchase_marks_the_yard_and_the_next_yard_is_tried(self):
        lua, g = fleet(desc='1x Fighter', task=None)
        self.assertIn('fleet_buy_ship_arg_s_fighter_01_a_macro_yard=8001_refused=nil', lua.eval('reading(10)'))
        g.W.task = '77'
        self.assertIn('fleet_buy_ship_tel_s_fighter_01_a_macro_yard=8002_price=', lua.eval('reading(20)'))

    def test_a_hull_without_the_licence_is_not_bought(self):
        lua, g = fleet(desc='1x Fighter', licence='military', has_licence=False)
        row = lua.eval('reading(10)')
        self.assertIn('no_yard=Fighter', row)
        self.assertEqual(calls(g, 'buy'), [])
        self.assertIn('licence:military:argon', calls(g, 'licence'))

    def test_without_the_build_family_it_says_so(self):
        lua, g = fleet(desc='1x Fighter')
        lua.execute('tools.build=nil')
        self.assertIn('action=fleet_buy_no_build_family', lua.eval('reading(10)'))


class FleetPlaceTests(unittest.TestCase):
    """The spot is where the guidance ends in the mission's sector; the bought ships are sent there."""

    def test_arrived_the_bought_ships_with_a_pilot_are_sent_to_the_spot_and_waited_for(self):
        lua, g = fleet(desc='2x Fighter')
        ships(lua, ('7001', 'ship_arg_s_fighter_01_a_macro', '999', 90000, 'MT Fleet 900 1', True),
              ('7002', 'ship_arg_s_fighter_01_a_macro', '999', 95000, 'MT Fleet 900 1', True),
              ('7003', 'ship_arg_s_fighter_01_a_macro', '777', 0, 'Somebody else', True))
        self.assertIn('action=fleet_guidance_autopilot_ships=2/2', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'buy'), [])                        # the two of its own are there already
        lua.execute("AP=false")
        lua.execute("W.here='777'")
        lua.execute("W.pos={x=1000,y=0,z=2000}")
        self.assertIn('fleet_guidance_arrived', lua.eval('reading(20)'))
        row = lua.eval('reading(30)')
        self.assertIn('action=fleet_order_ordered=7001_ordered=7002', row)
        orders = calls(g, 'order')
        self.assertEqual(len(orders), 2)
        self.assertTrue(all(o.startswith('order:') and ':MoveWait:777:' in o for o in orders))
        self.assertIn('action=fleet_wait_ships=2/2_near=0', lua.eval('reading(40)'))
        self.assertEqual(len(calls(g, 'order')), 2)                  # not ordered twice
        lua.execute("SHIPS['7001'].sector='777'")
        lua.execute("SHIPS['7001'].pos={x=1200,y=0,z=2000}")
        self.assertIn('near=1', lua.eval('reading(50)'))

    def test_a_ship_that_stands_still_away_from_the_spot_is_ordered_again(self):
        lua, g = fleet(desc='1x Fighter')
        ships(lua, ('7001', 'ship_arg_s_fighter_01_a_macro', '999', 90000, 'MT Fleet 900 1', True))
        arrive(lua)
        self.assertEqual(len(calls(g, 'order')), 1)
        again = g.X4LAN_MISSION_BOT.BOT_FLEET_ORDER_AGAIN
        rows = [lua.eval('reading(%d)' % (40 + 10 * i)) for i in range(again)]
        self.assertEqual(len(calls(g, 'order')), 2)
        self.assertTrue(any(r and 'ordered=7001#2' in r for r in rows))

    def test_a_ship_without_a_pilot_is_named_and_not_ordered(self):
        lua, g = fleet(desc='1x Fighter')
        ships(lua, ('7001', 'ship_arg_s_fighter_01_a_macro', '999', 90000, 'MT Fleet 900 1', False))
        self.assertIn('action=fleet_order_no_pilot=7001', arrive(lua))
        self.assertEqual(calls(g, 'order'), [])

    def test_ships_of_a_plain_ship_line_that_are_not_counted_make_another_hull_the_next_try(self):
        lua, g = fleet(desc='1x Ship', max=1)
        ships(lua, ('7001', 'ship_arg_s_fighter_01_a_macro', '777', 0, 'MT Fleet 900 1', True))
        self.assertIn('action=fleet_wait_ships=1/1_near=1', arrive(lua))
        rows = [lua.eval('reading(%d)' % t) for t in range(40, 160, 10)]
        stepped = [i for i, r in enumerate(rows)
                   if r and 'action=fleet_not_counted_kind=1_next_hull=ship_arg_m_frigate_01_a_macro_yard=8001' in r]
        self.assertEqual(len(stepped), 1)
        # the progress stood for the readings it may: the next hull is bought at the next reading, as a new try
        self.assertIn('fleet_buy_ship_arg_m_frigate_01_a_macro_yard=8001', rows[stepped[0] + 1])
        self.assertIn('kind=1.2_bought=1/1', rows[stepped[0] + 1])
        self.assertEqual(calls(g, 'buy'), ['buy:8001ULL:ship_arg_m_frigate_01_a_macro:1060500:MT Fleet 900 1.2'])

    def test_a_type_line_not_counted_tries_another_hull_of_that_type(self):
        lua, g = fleet(desc='1x Fighter')
        ships(lua, ('7001', 'ship_arg_s_fighter_01_a_macro', '777', 0, 'MT Fleet 900 1', True))
        arrive(lua)
        rows = [lua.eval('reading(%d)' % t) for t in range(40, 160, 10)]
        stepped = [i for i, r in enumerate(rows) if r and 'fleet_not_counted_kind=1_next_hull=' in r]
        self.assertEqual(len(stepped), 1)
        self.assertIn('next_hull=ship_tel_s_fighter_01_a_macro_yard=8002', rows[stepped[0]])
        self.assertIn('fleet_buy_ship_tel_s_fighter_01_a_macro_yard=8002', rows[stepped[0] + 1])

    def test_a_listed_macro_not_counted_is_bought_at_another_yard(self):
        lua, g = fleet()
        lua.execute("YARDS['8002'].macros={'ship_tel_s_fighter_01_a_macro','ship_arg_m_frigate_01_a_macro'}")
        lua.execute("W.requested={{'900','ship_arg_m_frigate_01_a_macro',1}}")
        self.assertIn('fleet_buy_ship_arg_m_frigate_01_a_macro_yard=8001', lua.eval('reading(10)'))
        ships(lua, ('7001', 'ship_arg_m_frigate_01_a_macro', '777', 0, 'MT Fleet 900 1', True))
        lua.eval('reading(20)')
        lua.execute("AP=false")
        lua.execute("W.here='777'")
        lua.eval('reading(30)')
        self.assertIn('action=fleet_wait_ships=1/1_near=1', lua.eval('reading(40)'))
        rows = [lua.eval('reading(%d)' % t) for t in range(50, 170, 10)]
        stepped = [i for i, r in enumerate(rows) if r and 'fleet_not_counted_kind=1_next_hull=' in r]
        self.assertEqual(len(stepped), 1)
        self.assertIn('next_hull=ship_arg_m_frigate_01_a_macro_yard=8002', rows[stepped[0]])
        self.assertIn('fleet_buy_ship_arg_m_frigate_01_a_macro_yard=8002', rows[stepped[0] + 1])
        self.assertEqual([c.split(':')[1] for c in calls(g, 'buy')], ['8001ULL', '8002ULL'])

    def test_with_no_next_hull_left_the_row_says_so_and_nothing_is_bought(self):
        lua, g = fleet()
        lua.execute("W.requested={{'900','ship_arg_m_frigate_01_a_macro',1}}")
        self.assertIn('fleet_buy_', lua.eval('reading(10)'))
        ships(lua, ('7001', 'ship_arg_m_frigate_01_a_macro', '777', 0, 'MT Fleet 900 1', True))
        lua.eval('reading(20)')
        lua.execute("AP=false")
        lua.execute("W.here='777'")
        lua.eval('reading(30)')
        rows = [lua.eval('reading(%d)' % t) for t in range(40, 160, 10)]
        self.assertTrue(any(r and 'action=fleet_not_counted_no_next_hull' in r for r in rows))
        self.assertEqual(len(calls(g, 'buy')), 1)
        self.assertTrue(all('wait_ships=1/1' in r or 'no_next_hull' in r for r in rows[1:] if r))


class FleetHandoverTests(unittest.TestCase):
    """Out of the circle when the player's own ship counts; the hand-over talk by the button or the call."""

    def test_counted_itself_the_player_flies_out_of_the_circle_by_the_throttle_keys(self):
        lua, g = fleet(desc='1x Fighter', objtype='disembark', text='Own ship')
        self.assertIn('action=fleet_leave_taps=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        self.assertEqual(calls(g, 'buy'), [])

    def test_the_button_opens_the_talk_and_the_left_choice_accepts(self):
        lua, g = fleet(desc='1x Fighter', objtype='await', button='Contact client')
        self.assertIn('action=fleet_handover_button=Contact_client', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'button'), ['button:900ULL'])
        self.assertIn('fleet_handover_wait', lua.eval('reading(20)'))
        lua.execute("W.options={[2]='Transfer the ships',[5]='Not now'}")
        self.assertIn('action=fleet_transfer_accept_choice=2_text=Transfer_the_ships', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2'])

    def test_without_a_talk_the_clients_call_is_answered_next(self):
        lua, g = fleet(desc='1x Fighter', objtype='await', button='Contact client', question=42)
        lua.eval('reading(10)')
        for t in (20, 30, 40):
            lua.eval('reading(%d)' % t)
        self.assertEqual(calls(g, 'answer'), ['answer:42'])
        self.assertEqual(len(calls(g, 'button')), 1)

    def test_with_no_button_and_no_call_the_row_says_no_way(self):
        lua, g = fleet(desc='1x Fighter', objtype='await', button='', question=0)
        lua.execute("W.options={[2]='Something else'}")
        self.assertIn('action=fleet_handover_no_way', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'answer'), [])
        self.assertEqual(calls(g, 'button'), [])
        self.assertEqual(calls(g, 'choose'), [])

    def test_the_throttle_taps_are_braked_when_the_disembark_is_over(self):
        lua, g = fleet(desc='1x Fighter', objtype='disembark', text='Own ship')
        lua.eval('reading(10)')
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'key:13:1'), ['key:13:1', 'key:13:1'])
        g.W.objtype = 'await'
        g.W.text = 'Deliver ships'
        g.W.button = 'Contact client'
        self.assertIn('action=fleet_out_brake_taps=1', lua.eval('reading(30)'))
        self.assertIn('action=fleet_out_brake_taps=0', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'key:14:1'), ['key:14:1', 'key:14:1'])
        self.assertEqual(calls(g, 'button'), [])                     # the hand-over once the ship stands
        self.assertIn('action=fleet_handover_button=Contact_client', lua.eval('reading(50)'))

    def test_the_taps_are_braked_when_the_step_moves_on_during_the_disembark(self):
        lua, g = fleet(desc='1x Fighter', objtype='disembark', text='Own ship')
        lua.eval('reading(10)')
        g.W.step = 2
        g.W.objtype = 'flyto'
        self.assertIn('action=fleet_step_over_brake_taps=0', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'key:14:1'), ['key:14:1'])
        self.assertNotIn('action=fleet', lua.eval('reading(30)'))

    def test_a_lone_option_is_not_taken_for_the_accept(self):
        lua, g = fleet(desc='1x Fighter', objtype='await', button='Contact client')
        lua.execute("W.options={[2]='Something else'}")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'choose'), [])


class FleetNotTakenTests(unittest.TestCase):
    """Missions that are not a fleet delivery are left to the other rules."""

    def test_a_place_mission_without_ships_in_its_briefing_is_the_guidance_flights(self):
        lua, g = fleet(desc='Patrol the sector.\n3x Energy Cells', subtype='patrol')
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'buy'), [])

    def test_a_fight_mission_is_not_taken(self):
        lua, g = fleet(desc='1x Fighter', subtype='destroy')
        self.assertNotIn('action=fleet', lua.eval('reading(10)'))

    def test_a_target_object_is_not_taken(self):
        lua, g = fleet(desc='1x Fighter', class_='station')
        lua.execute("W.class='station'")
        self.assertNotIn('action=fleet', lua.eval('reading(10)'))

    def test_a_later_step_of_the_mission_is_not_the_fleets(self):
        lua, g = fleet(desc='1x Fighter')
        self.assertIn('action=fleet_buy_', lua.eval('reading(10)'))
        g.W.step = 2
        g.W.objtype = 'wait'
        g.W.button = 'Contact client'
        lua.execute("W.options={[2]='Yes',[5]='No'}")
        for t in (20, 30, 40):
            row = lua.eval('reading(%d)' % t)
            self.assertFalse(row and 'action=fleet' in row)
        self.assertEqual(calls(g, 'button'), [])
        self.assertEqual(calls(g, 'choose'), [])
        self.assertEqual(len(calls(g, 'buy')), 1)

    def test_a_later_deliver_step_with_ships_is_taken_again(self):
        lua, g = fleet(desc='1x Fighter')
        lua.eval('reading(10)')
        g.W.step = 2
        g.W.objtype = 'wait'
        self.assertNotIn('action=fleet', lua.eval('reading(20)'))
        g.W.step = 3
        g.W.objtype = 'deliver'
        self.assertIn('action=fleet', lua.eval('reading(30)'))

    def test_the_needs_stay_through_the_steps_own_objectives(self):
        lua, g = fleet(desc='1x Fighter')
        lua.eval('reading(10)')
        g.W.objtype = 'wait'
        self.assertIn('action=fleet', lua.eval('reading(20)'))
        g.W.objtype = 'await'
        g.W.button = 'Contact client'
        self.assertIn('action=fleet_handover_button=Contact_client', lua.eval('reading(30)'))

    def test_another_objective_type_is_not_taken(self):
        lua, g = fleet(desc='1x Fighter', objtype='flyto')
        self.assertNotIn('action=fleet', lua.eval('reading(10)'))


if __name__ == '__main__':
    unittest.main()
