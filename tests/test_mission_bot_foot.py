"""Rule foot (tools/dev/native_gate_bot_foot.lua): a person met face to face and a panel hacked on a station, on foot,
and the way back to the seat. Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game).

The bot reads every tenth tick here; a walk steps every tick and holds the readings until it ends, and the bot writes
a row only when what it says changes (or every tenth reading), so repeated answers are checked by their calls."""
import unittest

from mission_bot_harness import bot, calls

# The station 4100 with the dock area 4300 (where the player steps out of its ship 555), the cockpit 5600 of that ship
# (its seat 5610), the person 777 in the office 4200 of a dynamic interior (its navcontext 4290) whose corridor 4210
# holds the transporter. The player is 1. W.walking: the player is on foot (no occupied ship; the gate's walk and
# place answer). A "Travel to" puts the player into the room it travels to unless W.carry is false. W.slot_types: the
# player action types X4 lists at a connection (GetCompSlotPlayerActions).
FOOT_WORLD = r'''
      COCKPIT=5600
      PLAYER_SHIP=555
      SEAT=5610
      W.station=4100
      W.person_room=4200
      W.player_room=COCKPIT
      W.walking=false
      W.me={x=0,y=0,z=0}
      W.person={x=100,y=0,z=0}
      W.comm=false
      W.conversation=false
      W.carry=true
      W.pads={}
      W.targets={}
      W.panels={}
      W.panel_names={}
      W.parents={[4200]=4290,[4210]=4290}
      W.navcontexts={[4290]=true}
      W.names={}
      tools.own_slot=1
      tools.transporters={}

      CONTEXTS={}
      CONTEXTS[777]=function(class)
        local holders={station=W.station,room=W.person_room,ship=W.person_ship}
        return holders[class]
      end
      CONTEXTS[1]=function(class)
        local holders={room=W.player_room,station=W.station}
        if W.player_room==COCKPIT then
          holders.ship=PLAYER_SHIP
        end
        return holders[class]
      end
      CONTEXTS[PLAYER_SHIP]=function(class)
        local holders={ship=PLAYER_SHIP,dockingbay=W.bay}
        if W.docked then
          holders.station=W.ship_station or W.station
        end
        return holders[class]
      end
      CONTEXTS[COCKPIT]=function(class)
        local holders={ship=PLAYER_SHIP,station=W.station}
        return holders[class]
      end
      CONTEXTS[SEAT]=CONTEXTS[COCKPIT]
      C.GetContextByClass=function(id,class,include_self)
        local number=tonumber(id)
        if include_self and class=='station' and number==W.station then
          return number+0ULL
        end
        local holder=CONTEXTS[number]
        local answer=nil
        if holder then
          answer=holder(class)
        elseif class=='station' then
          answer=W.station
        end
        return (answer or 0)+0ULL
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,class)
        if class=='navcontext' then
          return W.navcontexts[tonumber(id)]==true
        end
        return base_class(id,class)
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,key,other)
        if key=='caninitiatecomm' then
          return W.comm
        end
        if key=='parent' then
          local parent=W.parents[tonumber(ids[id])]
          if parent then
            return make_id(tostring(parent))
          end
          return nil
        end
        if key=='name' then
          return W.names[tonumber(ids[id])]
        end
        return base_data(id,key,other)
      end
      C.GetPositionalOffset=function(id,space)
        if tonumber(id)==777 then
          return W.person
        end
        return nil
      end
      C.GetPlayerOccupiedShipID=function()
        if W.walking then
          return 0ULL
        end
        return 555ULL
      end
      C.IsConversationActive=function()
        return W.conversation==true
      end
      gate.pilot_foot_walking=function(slot)
        if W.walking then
          return 1
        end
        return 0
      end
      gate.pilot_foot_place=function(slot,space)
        if not W.walking then
          return nil
        end
        return W.me.x,W.me.y,W.me.z
      end
      gate.pilot_ship=function(slot)
        return PLAYER_SHIP
      end
      gate.pilot_stock_local=function(kind,id,value)
        note('local:'..id..':'..value)
        return 1
      end
      local base_event=env.AddUITriggeredEvent
      env.AddUITriggeredEvent=function(screen,control,values)
        if control=='TransporterFind' then
          tools.transporters[values.slot]=W.pads
        end
        return base_event(screen,control,values)
      end
      tools.transport_targets=function()
        return W.targets,'from'
      end
      C.TransportPlayerToTarget=function(slot)
        note('transport:'..tostring(slot.component)..'/'..ffi.string(slot.connection))
        if W.carry then
          W.player_room=tonumber(slot.component)
        end
      end
      tools.panels=function(room)
        local used=room
        if used==nil then
          used=W.player_room+0ULL
        end
        return used,W.panels
      end
      C.GetControlPanelInfo=function(slot)
        return {name=W.panel_names[ffi.string(slot.connection)]}
      end
      C.StartControlPanelHack=function(slot,kind)
        note('hack:'..tostring(slot.component)..'/'..ffi.string(slot.connection)..':'..kind)
      end
      C.GetCurrentCrosshairMessage=function()
        return {messageID=W.cross or 0}
      end
      C.GetMessageDetails3=function(id)
        return {componentID=(W.cross_component or 0)+0ULL,connectionName=W.cross_connection}
      end
      env.GetActionInfo=function(id)
        return 'an action',W.cross_possible
      end
      W.slot_types={}
      C.GetNumCompSlotPlayerActions=function(slot)
        local types=W.slot_types[ffi.string(slot.connection)] or {}
        return #types
      end
      C.GetCompSlotPlayerActions=function(buffer,count,slot)
        local types=W.slot_types[ffi.string(slot.connection)] or {}
        local used=math.min(count,#types)
        for index=1,used do
          buffer[index-1].type=types[index]
        end
        return used
      end
'''

# Two transporters around the dock area (the nearest 5 m away) and what "Travel to" offers there: the interior's
# corridor 4210 (the person's office 4200 is beside it), the dock area 4300 and the own ship's cockpit 5600.
PADS = "W.pads={{x=30,y=0,z=0,d=30,name='0x1004/connection02'},{x=5,y=0,z=0,d=5,name='0x1004/connection05'}}"
TARGETS = ("W.targets={{component=4210,connection='connection01',name='Office 202',class='room'},"
           "{component=4300,connection='connection27',name='Dock Area',class='dockingbay'},"
           "{component=5600,connection='connection05',name='Cockpit',class='cockpit'}}")
GET_UP = 'key:277:0'                  # INPUT_ACTION_GET_UP 0x115 through the record
BACK_ON = 'key:27:1'                  # FP_MOVE_BACKWARD held, let go
BACK_OFF = 'key:27:0'


def run(lua, first, last):
    """Every tick from first to last: the rows the bot answered (readings, and the rows of its walks)."""
    rows = []
    for tick in range(first, last + 1):
        row = lua.eval('reading(%d)' % tick)
        if row:
            rows.append(row)
    return rows


def person_bot(**world):
    """A transport mission whose objective is to talk to the person 777, who takes no comm call."""
    settings = dict(target=777, subtype='transport', cur=0, max=0, dist=5000.0)
    settings.update(world)
    settings['class'] = settings.pop('class_', 'npc')
    return bot(FOOT_WORLD, **settings)


def docked_and_up(**world):
    """Docked at the person's station: the get-up at reading 10, then the player is on foot in its cockpit."""
    lua, g = person_bot(docked=True, **world)
    lua.eval('reading(10)')
    g.W.walking = True
    return lua, g


def out_of_the_ship(**world):
    """Up, the stand-up's wait, the walk backwards out of the ship (ticks 161..360), the player in the dock area 4300
    from tick 300. The reading at tick 360 (the walk's end) is the test's."""
    lua, g = docked_and_up(**world)
    lua.eval('reading(20)')
    run(lua, 160, 300)
    g.W.player_room = 4300
    run(lua, 301, 359)
    return lua, g


class PersonTests(unittest.TestCase):
    """A person the stock UI offers no comm for: the station, the seat, the transporter, the walk, the talk."""

    def test_a_person_without_a_comm_call_docks_at_the_persons_station_first(self):
        lua, g = person_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=foot_talk_dock_start_autopilot_try=1', row)
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4100'])     # the docking flight's autopilot to the station
        self.assertEqual(calls(g, 'ui:DockKit'), ['ui:DockKit'])
        self.assertEqual(calls(g, 'talk:'), [])                         # no comm call

    def test_docked_at_another_station_it_undocks_first(self):
        lua, g = person_bot(docked=True, ship_station=9100)
        self.assertIn('action=foot_talk_undock_granted', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertEqual(calls(g, 'key'), [])                         # nobody gets up there

    def test_a_station_far_away_is_flown_to_by_the_autopilot_first(self):
        lua, g = person_bot(dist=50000.0)
        self.assertIn('action=foot_talk_fly_to_station=4100_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4100'])
        lua.execute('AP=true')
        self.assertIn('action=foot_talk_fly_to_station=4100_flying', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:4100'])     # flying: not asked again

    def test_docked_at_the_persons_station_it_gets_up_and_does_not_undock(self):
        lua, g = person_bot(docked=True)
        row = lua.eval('reading(10)')
        self.assertIn('action=foot_talk_getup_try=1', row)
        self.assertNotIn('onfoot=', row)                               # seated: no room word
        self.assertEqual(calls(g, 'key'), [GET_UP])
        self.assertEqual(calls(g, 'undock'), [])

    def test_up_it_waits_for_the_stand_up_then_walks_backwards_out_of_its_ship(self):
        lua, g = docked_and_up()
        self.assertIn('action=foot_talk_standing_up', lua.eval('reading(20)'))
        self.assertIn('action=foot_talk_out_backwards_ticks=200', lua.eval('reading(160)'))
        run(lua, 161, 359)
        self.assertEqual(calls(g, 'key'), [GET_UP, BACK_ON])
        g.W.player_room = 4300
        run(lua, 360, 360)                                             # 200 ticks later the key is let go
        self.assertEqual(calls(g, 'key'), [GET_UP, BACK_ON, BACK_OFF])

    def test_still_in_its_ship_after_the_walk_it_walks_backwards_once_more(self):
        lua, g = docked_and_up()
        lua.eval('reading(20)')
        run(lua, 160, 361)                                             # the walk ends at 360, the player still aboard
        self.assertEqual(calls(g, 'key'), [GET_UP, BACK_ON, BACK_OFF, BACK_ON])

    def test_out_of_the_ship_and_far_from_the_person_it_asks_for_the_transporters(self):
        lua, g = out_of_the_ship()
        row = lua.eval('reading(360)')
        self.assertIn('action=foot_talk_find_transporters_try=1', row)
        self.assertIn(' onfoot=4300 ', row)                            # the reader foot: the room it stands in
        self.assertEqual(calls(g, 'ui:TransporterFind'), ['ui:TransporterFind'])

    def test_it_walks_onto_the_nearest_pad_and_travels_to_the_persons_interior(self):
        lua, g = out_of_the_ship()
        lua.execute(PADS)
        lua.execute(TARGETS)
        lua.eval('reading(360)')
        row = lua.eval('reading(370)')
        self.assertIn('action=foot_talk_pad_0x1004/connection05_distance=5', row)   # the nearer of the two
        lua.execute('W.me={x=5,y=0,z=0}')
        walked = run(lua, 371, 379)
        self.assertTrue(walked and walked[0].startswith('MT_BOT dock foot pad there'))
        row = lua.eval('reading(380)')
        self.assertIn('action=foot_talk_travel_to=4210_Office_202_by=interior', row)
        self.assertEqual(calls(g, 'transport'), ['transport:4210ULL/connection01'])
        self.assertIn('action=foot_talk_travel_arrived_room=4210', lua.eval('reading(390)'))

    def test_a_travel_that_did_not_carry_the_player_tries_the_next_pad(self):
        lua, g = out_of_the_ship(carry=False)
        lua.execute(PADS)
        lua.execute(TARGETS)
        lua.eval('reading(360)')
        lua.eval('reading(370)')
        lua.execute('W.me={x=5,y=0,z=0}')
        run(lua, 371, 380)
        self.assertIn('action=foot_talk_travel_wait', lua.eval('reading(390)'))
        self.assertIn('travel_not_carried', lua.eval('reading(400)'))
        self.assertIn('action=foot_talk_pad_0x1004/connection02', lua.eval('reading(410)'))   # the other pad

    def test_in_the_persons_room_it_walks_up_to_the_person_and_talks(self):
        lua, g = out_of_the_ship(person_room=4300)                    # the person stands in the dock area
        row = lua.eval('reading(360)')
        self.assertIn('action=foot_talk_walk_to_npc=777', row)
        lua.execute('W.me={x=99,y=0,z=0}')
        run(lua, 361, 369)
        row = lua.eval('reading(370)')
        self.assertIn('action=foot_talk_talk_start_npc=777_try=1', row)
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_in_the_dialog_the_handin_choice_is_taken(self):
        lua, g = out_of_the_ship(person_room=4300, subtype='deliver')
        lua.execute("W.refs={{'inventory_wares','inv_spaceweed'}}")
        lua.execute('W.me={x=99,y=0,z=0}')
        self.assertIn('talk_start', lua.eval('reading(360)'))
        lua.execute('W.conversation=true')
        lua.execute("W.options={'Leave','Give 2x Ware inv_spaceweed'}")
        # the talk driver (native_gate_bot_talk.lua, rule talk 45, before this rule) takes a choice that names a wanted
        # ware at once, also in this rule's own talk; this rule's hand-in pick is for a dialog no driver answers
        self.assertIn('action=talk_pick=2_by=ware', lua.eval('reading(370)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2'])

    def test_an_earlier_talk_driver_answers_the_dialog_and_a_stalled_dialog_ends_after_the_patience(self):
        lua, g = out_of_the_ship(person_room=4300)
        lua.execute('''
          DRIVER_ACTS=0
          DRIVING=true
          X4LAN_MISSION_BOT.rule{name='aa_dialog',order=45,
            when=function(ctx)
              return DRIVING and C.IsConversationActive()
            end,
            act=function(ctx)
              DRIVER_ACTS=DRIVER_ACTS+1
              return 'dialog driver'
            end}
        ''')
        lua.execute('W.me={x=99,y=0,z=0}')
        self.assertIn('talk_start', lua.eval('reading(360)'))
        lua.execute('W.conversation=true')
        for tick in range(370, 470, 10):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(lua.eval('DRIVER_ACTS'), 10)                  # the driver before the rule answers first
        lua.execute('DRIVING=false')                                   # the driver has nothing more to say
        patience = int(lua.eval('X4LAN_MISSION_BOT.FOOT_DIALOG_PATIENCE'))
        self.assertIn('action=foot_talk_talk_dialog_npc=777', lua.eval('reading(470)'))
        for n in range(1, patience + 1):
            self.assertIn('readings=%d' % n, lua.eval('reading(%d)' % (470 + 10 * n)))
        self.assertEqual(calls(g, 'cancel'), [])
        row = lua.eval('reading(%d)' % (480 + 10 * patience))
        self.assertIn('action=foot_talk_gave_up_dialog_stalled_readings=%d' % (patience + 1), row)
        self.assertEqual(calls(g, 'cancel'), ['cancel'])
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_an_open_dialog_is_not_given_to_a_later_rule_and_a_moving_dialog_is_not_ended(self):
        lua, g = out_of_the_ship(person_room=4300)
        lua.execute('''
          LATER_ACTS=0
          LATER_WHEN=0
          X4LAN_MISSION_BOT.rule{name='zz_dialog',order=550,
            when=function(ctx)
              LATER_WHEN=LATER_WHEN+1
              return C.IsConversationActive()
            end,
            act=function(ctx)
              LATER_ACTS=LATER_ACTS+1
              return 'later'
            end}
        ''')
        lua.execute('W.me={x=99,y=0,z=0}')
        self.assertIn('talk_start', lua.eval('reading(360)'))
        lua.execute('W.conversation=true')
        patience = int(lua.eval('X4LAN_MISSION_BOT.FOOT_DIALOG_PATIENCE'))
        for n in range(patience + 5):
            lua.execute("W.options={'Line %d'}" % n)                  # a driver moves the dialog on each reading
            lua.eval('reading(%d)' % (370 + 10 * n))
        self.assertEqual(lua.eval('LATER_ACTS'), 0)                    # the rule holds the reading itself
        self.assertEqual(lua.eval('LATER_WHEN'), 0)                    # and never asks a later rule's when
        self.assertEqual(calls(g, 'cancel'), [])
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_a_walk_that_does_not_reach_the_person_gives_up_without_a_talk(self):
        lua, g = out_of_the_ship(person_room=4300)
        lua.execute('X4LAN_MISSION_BOT.FOOT_WALK_LIMIT=5')            # the person is never reached
        rows = run(lua, 360, 400)
        self.assertTrue(any('action=foot_talk_walk_to_npc=777' in row for row in rows))
        gave_up = [row for row in rows if 'action=foot_talk_gave_up_walk_not_reached_npc=777' in row]
        self.assertEqual(len(gave_up), 1)
        self.assertEqual(calls(g, 'talk:'), [])                        # no StartConversationFromMenu from afar

    def test_a_person_who_takes_a_comm_call_is_left_to_the_comm_call(self):
        # was left to the built-in npc rule: the comm call of a person in reach is the talk driver's now
        # (native_gate_bot_talk.lua, talk_open 290, before npc 600)
        lua, g = person_bot(comm=True, dist=50.0)
        row = lua.eval('reading(10)')
        self.assertIn('action=talk_open_npc=777_person_try=1', row)
        self.assertNotIn('foot', row)

    def test_after_the_comm_way_ended_without_progress_it_goes_in_person(self):
        # the comm way is the talk driver's quick calls (M.BOT_TALK_TRIES, each counted when nothing opened); once they
        # are spent and the objective stayed where it was for M.FOOT_COMM_PATIENCE readings, the errand goes in person
        lua, g = person_bot(comm=True, dist=50.0)
        tries = int(lua.eval('X4LAN_MISSION_BOT.BOT_TALK_TRIES'))
        patience = int(lua.eval('X4LAN_MISSION_BOT.FOOT_COMM_PATIENCE'))
        rows = {}
        for tick in range(10, 300, 10):
            row = lua.eval('reading(%d)' % tick)
            if row:
                rows[tick] = row.split(' action=')[1].split(' ')[0]
        foot_ticks = [tick for tick in sorted(rows) if rows[tick].startswith('foot_')]
        self.assertTrue(foot_ticks, rows)
        first = foot_ticks[0]
        self.assertEqual(rows[first], 'foot_talk_dock_start_autopilot_try=1')
        before = [rows[tick] for tick in sorted(rows) if tick < first]
        self.assertTrue(all(action.startswith('talk_') for action in before), before)
        later = [tick for tick in sorted(rows) if tick < first and rows[tick].endswith('_later')]
        self.assertEqual(first - later[0], 10 * patience)              # the patience after the last quick call
        self.assertEqual(calls(g, 'talk:'), ['talk:777'] * tries)
        self.assertEqual(calls(g, 'cancel'), [])                       # no talk opened: nothing to cancel

    def test_a_person_aboard_a_ship_is_not_walked_to(self):
        # the comm call is the talk driver's (talk_open), as in the test above
        lua, g = person_bot(person_ship=555, dist=50.0)
        self.assertIn('action=talk_open_npc=777_person_try=1', lua.eval('reading(10)'))

    def test_docked_at_its_station_a_person_who_takes_comm_is_called_from_the_seat_first(self):
        lua, g = person_bot(comm=True, docked=True, dist=1800.0)       # live 23 Nov: undocked, then the comm
        self.assertIn('action=foot_talk_comm_from_seat_talk_start_npc=777', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])               # the comm call from the docked seat
        for tick in range(20, 80, 10):
            row = lua.eval('reading(%d)' % tick)
            self.assertFalse(row and 'undock' in row)
        self.assertEqual(calls(g, 'key'), [])                           # still seated meanwhile
        self.assertEqual(calls(g, 'cancel'), ['cancel'])                # that comm talk ended, no progress
        self.assertIn('action=foot_talk_getup_try=1', lua.eval('reading(80)'))   # then in person
        self.assertEqual(calls(g, 'key'), [GET_UP])
        self.assertEqual(calls(g, 'undock'), [])
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_in_a_spacesuit_the_person_is_left_to_the_other_rules(self):
        suit = r'''
      local before_suit=C.IsComponentClass
      C.IsComponentClass=function(id,class)
        if tonumber(id)==555 and class=='spacesuit' then
          return true
        end
        return before_suit(id,class)
      end'''
        lua, g = bot(FOOT_WORLD + suit, target=777, subtype='transport', cur=0, max=0, dist=50.0)
        lua.execute("W.class='npc'")
        row = lua.eval('reading(10)')
        self.assertNotIn('foot', row)
        self.assertIn('action=talk_open_npc=777_person_try=1', row)    # the talk driver's comm call (was rule npc's)

    def test_a_talk_to_objective_at_a_station_docks_and_waits_docked_for_the_person(self):
        objective = "\n      C.GetActiveObjectiveType=function() return 'talkto' end"
        lua, g = bot(FOOT_WORLD + objective, target=4100, subtype='fight', dist=5000.0, docked=True)
        lua.execute("W.class='station'")
        row = lua.eval('reading(10)')
        self.assertIn('action=foot_talk_docked_wait_for_person_station=4100', row)
        self.assertEqual(calls(g, 'aim'), [])                          # a fight mission's station: not shot
        lua.execute('W.target=777')                                    # the office is made: the person is the target
        lua.execute("W.class='npc'")
        self.assertIn('action=foot_talk_getup_try=1', lua.eval('reading(20)'))

    def test_the_bot_stop_lets_a_walk_key_go(self):
        lua, g = docked_and_up()
        lua.eval('reading(20)')
        lua.eval('reading(160)')
        run(lua, 161, 200)
        self.assertEqual(calls(g, 'key')[-1], BACK_ON)
        lua.execute('B.stop()')
        self.assertEqual(calls(g, 'key')[-1], BACK_OFF)


class HackTests(unittest.TestCase):
    """A hack objective: the decryption system, the station, on foot, the question's Yes on the panel."""

    PANELS = ("W.panels={{connection='connection32',type='hack_watchdogs',ishack=true,hacked=false},"
              "{connection='connection40',type='hack_engineer',ishack=true,hacked=false},"
              "{connection='connection34',type='hack_all_turrets',ishack=true,hacked=false}}")
    NAMES = "W.panel_names={connection32='Watchdog Panel',connection40='Engineering Panel',connection34='Turret Panel'}"

    def hack_bot(self, text='Engineering Panel', class_='room', **world):
        settings = dict(target=4200, subtype='hack', text=text, cur=0, max=1, dist=5000.0, docked=True)
        settings.update(world)
        lua, g = bot(FOOT_WORLD, **settings)
        lua.execute("W.class='%s'" % class_)
        lua.execute(self.PANELS)
        lua.execute(self.NAMES)
        return lua, g

    def out_on_the_station(self, room=4300, **world):
        """Up at reading 10, out of the ship into `room` by tick 300; the reading at 360 is the test's."""
        lua, g = self.hack_bot(**world)
        lua.eval('reading(10)')
        g.W.walking = True
        lua.eval('reading(20)')
        run(lua, 160, 300)
        g.W.player_room = room
        run(lua, 301, 359)
        return lua, g

    def without_transporters(self, **world):
        """Out in the dock area, no transporter answers: three askings, then the give-up."""
        lua, g = self.out_on_the_station(**world)
        rows = [lua.eval('reading(%d)' % tick) for tick in (360, 370, 380, 390)]
        return lua, g, rows

    def in_the_panels_room(self, **world):
        """Out of the ship straight into the panel's room 4200: the hack at the reading of 360."""
        lua, g = self.out_on_the_station(room=4200, **world)
        row = lua.eval('reading(360)')
        return lua, g, row

    def test_the_decryption_system_is_given_before_the_player_gets_up(self):
        lua, g = self.hack_bot()
        row = lua.eval('reading(10)')
        self.assertIn('action=foot_hack_getup_try=1_give_inv_securitydecryptionsystem=3_item', row)
        self.assertEqual(calls(g, 'ui:BotGive'), ['ui:BotGive:inv_securitydecryptionsystem=3:item'])
        self.assertEqual(calls(g, 'key'), [GET_UP])

    def test_without_a_transporter_to_the_panels_room_the_hack_is_given_up_and_nothing_is_hacked(self):
        lua, g, rows = self.without_transporters()
        self.assertIn('action=foot_hack_find_transporters_try=1', rows[0])
        self.assertIn('action=foot_hack_find_transporters_try=3', rows[2])
        self.assertIn('action=foot_hack_gave_up_no_transporter', rows[3])
        run(lua, 391, 600)                                             # the way home meanwhile
        self.assertEqual(calls(g, 'hack:'), [])                        # no panel of a room it never reached

    def test_a_travel_that_lands_elsewhere_gives_up_and_does_not_hack(self):
        lua, g = self.out_on_the_station(carry=False)
        lua.execute(PADS)
        lua.execute(TARGETS)
        lua.execute('W.me={x=5,y=0,z=0}')                              # on the nearer pad
        rows = run(lua, 360, 380)
        lua.execute('W.me={x=30,y=0,z=0}')                             # on the other one
        rows += run(lua, 381, 600)
        self.assertTrue(any('foot_hack_travel_to=4210' in row for row in rows))
        self.assertTrue(any('action=foot_hack_gave_up_not_carried' in row for row in rows))
        self.assertEqual(calls(g, 'hack:'), [])

    def test_a_hack_that_does_not_move_the_progress_is_tried_again_then_the_next_panel(self):
        lua, g, row = self.in_the_panels_room()
        self.assertIn('action=foot_hack_hack_asked_connection40_hack_engineer_by=named_in=room', row)
        self.assertIn('action=foot_hack_hack_wait', lua.eval('reading(370)'))
        lua.eval('reading(380)')
        self.assertEqual(len(calls(g, 'hack:')), 1)                    # two readings without progress: still waiting
        lua.eval('reading(390)')                                       # the named panel once more (a late ware)
        for tick in (400, 410):
            lua.eval('reading(%d)' % tick)
        row = lua.eval('reading(420)')
        self.assertIn('action=foot_hack_hack_asked_connection32_hack_watchdogs_by=next', row)
        self.assertEqual(calls(g, 'hack:'), ['hack:4200ULL/connection40:hack_engineer',
                                             'hack:4200ULL/connection40:hack_engineer',
                                             'hack:4200ULL/connection32:hack_watchdogs'])

    def test_progress_after_the_hack_is_not_followed_by_another_panel(self):
        lua, g, row = self.in_the_panels_room()
        g.W.cur = 1                                                    # the objective counted the hack
        self.assertIn('action=foot_hack_hack_counted_connection40_hack_engineer_progress=1/1', lua.eval('reading(370)'))
        for tick in (380, 390, 400):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'hack:'), ['hack:4200ULL/connection40:hack_engineer'])

    def test_progress_short_of_the_maximum_hacks_the_next_named_panel_not_the_same_one(self):
        lua, g, row = self.in_the_panels_room(max=2)
        lua.execute("W.panels[4]={connection='connection41',type='hack_engineer',ishack=true,hacked=false}")
        lua.execute("W.panel_names.connection41='Engineering Panel'")
        g.W.cur = 1
        self.assertIn('action=foot_hack_hack_counted_connection40_hack_engineer_progress=1/2_next',
                      lua.eval('reading(370)'))
        self.assertIn('action=foot_hack_hack_asked_connection41_hack_engineer_by=named', lua.eval('reading(380)'))
        self.assertEqual(calls(g, 'hack:'), ['hack:4200ULL/connection40:hack_engineer',
                                             'hack:4200ULL/connection41:hack_engineer'])

    def test_the_turrets_panel_gets_the_slicer_a_reading_before_its_hack(self):
        lua, g, row = self.in_the_panels_room(text='Turret Panel')
        self.assertIn('action=foot_hack_hack_give_inv_securityslicer=3_item_for_connection34', row)
        self.assertEqual(calls(g, 'hack:'), [])
        self.assertIn('action=foot_hack_hack_asked_connection34_hack_all_turrets', lua.eval('reading(370)'))

    def test_in_the_panels_room_it_hacks_at_once(self):
        lua, g, row = self.in_the_panels_room()
        self.assertIn('action=foot_hack_hack_asked_connection40', row)
        self.assertEqual(calls(g, 'ui:TransporterFind'), [])

    def test_a_transporter_takes_the_player_to_the_panels_room_first(self):
        lua, g = self.out_on_the_station()
        lua.execute(PADS)
        lua.execute(TARGETS)
        lua.eval('reading(360)')
        lua.eval('reading(370)')
        lua.execute('W.me={x=5,y=0,z=0}')
        run(lua, 371, 379)
        self.assertIn('action=foot_hack_travel_to=4210', lua.eval('reading(380)'))
        lua.eval('reading(390)')
        row = lua.eval('reading(400)')                                 # the corridor of the panel's interior
        self.assertIn('action=foot_hack_hack_asked_connection40_hack_engineer_by=named_in=interior', row)

    def test_a_station_without_its_room_named_hacks_only_the_named_panel_where_the_player_stands(self):
        lua, g = self.out_on_the_station(target=4100, class_='station')
        lua.execute("W.panel_names={connection32='Watchdog Panel'}")   # the named one is not here
        wait = int(lua.eval('X4LAN_MISSION_BOT.FOOT_ROOM_WAIT'))
        self.assertIn('action=foot_hack_wait_for_room_of_the_panel', lua.eval('reading(360)'))
        for n in range(1, wait):
            lua.eval('reading(%d)' % (360 + 10 * n))                   # the same answer: no new rows
        row = lua.eval('reading(%d)' % (360 + 10 * wait))
        self.assertIn('action=foot_hack_gave_up_no_panel_panels=3_in=here', row)
        self.assertEqual(calls(g, 'hack:'), [])                        # the other panels of the dock area: not hacked

    def test_the_room_named_after_a_give_up_starts_the_hack_again(self):
        lua, g = self.out_on_the_station(target=4100, class_='station')
        lua.execute('W.panels={}')                                     # nothing to hack in the dock area
        wait = int(lua.eval('X4LAN_MISSION_BOT.FOOT_ROOM_WAIT'))
        for n in range(wait):
            lua.eval('reading(%d)' % (360 + 10 * n))
        self.assertIn('action=foot_hack_gave_up_no_panel_panels=0_in=here', lua.eval('reading(%d)' % (360 + 10 * wait)))
        g.W.walking = False                                            # back in the seat
        self.assertIn('action=foot_hack_seated', lua.eval('reading(420)'))
        lua.eval('reading(430)')                                       # idle: the station, nothing new
        self.assertEqual(calls(g, 'key:277'), [GET_UP])
        lua.execute(self.PANELS)
        lua.execute('W.target=4200')                                   # the slots are validated: the room is named
        lua.execute("W.class='room'")
        self.assertIn('action=foot_hack_getup_try=1', lua.eval('reading(440)'))
        self.assertEqual(calls(g, 'key:277'), [GET_UP, GET_UP])

    def test_a_moment_without_a_target_holds_the_hack_then_the_way_home(self):
        lua, g, row = self.in_the_panels_room()
        g.W.target = 0
        self.assertIn('action=foot_hack_hold_no_target_readings=1_phase=hack', lua.eval('reading(370)'))
        self.assertIn('readings=2', lua.eval('reading(380)'))
        g.W.target = 4200
        self.assertIn('action=foot_hack_hack_wait', lua.eval('reading(390)'))
        g.W.target = 0
        for tick in (400, 410, 420):
            self.assertIn('hold_no_target', lua.eval('reading(%d)' % tick))
        self.assertIn('action=foot_home', lua.eval('reading(430)'))
        self.assertEqual(len(calls(g, 'hack:')), 1)

    def test_a_mission_of_another_kind_at_the_station_is_not_hacked(self):
        lua, g = self.hack_bot(subtype='destroy', target=4100)
        lua.execute("W.class='station'")
        self.assertNotIn('foot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'hack:'), [])


class HomeTests(unittest.TestCase):
    """On foot with the mission elsewhere: back to the ship and into its seat."""

    def walking_bot(self, slot=1, **world):
        settings = dict(target=0, subtype='patrol', cur=0, max=0)
        settings.update(world)
        lua, g = bot(FOOT_WORLD + '\n      tools.own_slot=%d' % slot, **settings)
        g.W.walking = True
        g.W.player_room = 4300
        lua.execute(PADS)
        lua.execute(TARGETS)
        return lua, g

    def back_in_the_cockpit(self, slot=1):
        """The way home from the dock area: the transporters, the nearest pad, "Travel to" the cockpit."""
        lua, g = self.walking_bot(slot)
        self.assertIn('action=foot_home_home_find_transporters_try=1', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        lua.execute('W.me={x=5,y=0,z=0}')
        run(lua, 21, 29)
        self.assertIn('action=foot_home_travel_to=5600_Cockpit_by=ship', lua.eval('reading(30)'))
        self.assertIn('action=foot_home_travel_arrived_room=5600', lua.eval('reading(40)'))
        return lua, g

    def test_slots_2_to_8_on_foot_sit_down_by_the_seats_click_as_slot_1_never_by_the_get_up_key(self):
        for slot in (2, 3, 8):                                         # the get-up key does nothing on foot (pfslot_get_up)
            with self.subTest(slot=slot):
                lua, g = self.back_in_the_cockpit(slot=slot)
                self.assertIn('action=foot_home_seat_looks_for_the_seat_try=1', lua.eval('reading(50)'))
                run(lua, 51, 60)
                self.assertEqual(calls(g, 'key:29'), ['key:29:1', 'key:29:0', 'key:29:1'])
                lua.execute('W.cross=77')
                lua.execute('W.cross_component=5610')
                lua.execute("W.cross_connection='con_seat'")
                lua.execute('W.cross_possible=true')
                rows = run(lua, 61, 69)
                self.assertTrue(any('MT_BOT dock foot seat found id=77 connection=con_seat' in row for row in rows))
                g.W.walking = False                                    # the click's seat is applied
                self.assertEqual(run(lua, 70, 70), ['MT_BOT dock foot seat clicked how=local'])
                self.assertEqual(calls(g, 'local'), ['local:130:1', 'local:130:0'])
                self.assertEqual(calls(g, 'key:277'), [])               # no get-up key on foot
                row = lua.eval('reading(80)')
                self.assertIn('action=guidance_autopilot', row)        # seated: the mission's own rules again
                self.assertNotIn('foot', row)

    def test_found_on_foot_in_its_ships_docking_bay_it_looks_for_its_seat_without_a_transporter(self):
        for slot in (2, 3, 8):
            with self.subTest(slot=slot):
                lua, g = self.walking_bot(slot=slot, bay=4300)         # the ship is docked in the bay it stands in
                self.assertIn('action=foot_home_seat_looks_for_the_seat_try=1', lua.eval('reading(10)'))
                self.assertEqual(calls(g, 'ui:TransporterFind'), [])
                self.assertEqual(calls(g, 'key:277'), [])

    def menu_seat(self, lua, seat=True):
        """The interact menu's seat (M.ship_seat) and its action (PerformCompSlotPlayerAction)."""
        lua.execute("""
          W.menu_seat=%s
          X4LAN_MISSION_BOT.ship_seat=function(ctx,ship) note('seat_ask:'..tostring(ship));return W.menu_seat end
          C.PerformCompSlotPlayerAction=function(slot,id) note('perform:'..tostring(slot)..':'..tostring(id));return true end
        """ % ("{slot=9,id=7,type='use',connection='con_pilot',position='pilot',possible=false}" if seat else 'nil'))

    def test_every_slot_takes_its_seat_by_the_interact_menu_and_again_while_an_npc_pilot_leaves(self):
        for slot in (1, 2, 3, 8):                                      # slot k as slot 1: no get-up key on foot
            with self.subTest(slot=slot):
                lua, g = self.back_in_the_cockpit(slot=slot)
                self.menu_seat(lua)
                self.assertIn('action=foot_home_seat_menu_connection=con_pilot_try=1', lua.eval('reading(50)'))
                self.assertEqual(calls(g, 'perform:'), ['perform:9:7'])
                rows = run(lua, 51, 110)                               # the NPC pilot was sent away: still on foot
                self.assertTrue(any('action=foot_home_seat_wait_sit' in row for row in rows), rows)
                self.assertTrue(any('action=foot_home_seat_menu_connection=con_pilot_try=2' in row for row in rows), rows)
                self.assertEqual(calls(g, 'perform:'), ['perform:9:7', 'perform:9:7'])
                g.W.walking = False                                    # the second click took the empty chair
                rows = run(lua, 111, 140)
                self.assertTrue(any('action=guidance_autopilot' in row for row in rows), rows)
                self.assertEqual(calls(g, 'key:29'), [])               # no look, no crosshair click, no get-up key
                self.assertEqual(calls(g, 'local'), [])
                self.assertEqual(calls(g, 'key:277'), [])

    def test_no_seat_in_the_menu_falls_back_to_the_look(self):
        lua, g = self.back_in_the_cockpit(slot=2)
        self.menu_seat(lua, seat=False)
        self.assertIn('action=foot_home_seat_looks_for_the_seat_try=1', lua.eval('reading(50)'))
        self.assertEqual(len(calls(g, 'seat_ask:')), 1)
        self.assertEqual(calls(g, 'perform:'), [])

    def test_slot_1_turns_until_the_crosshair_is_on_its_seat_and_clicks(self):
        lua, g = self.back_in_the_cockpit(slot=1)
        self.assertIn('action=foot_home_seat_looks_for_the_seat_try=1', lua.eval('reading(50)'))
        run(lua, 51, 60)                                               # a step of the turn, the view settles, nothing
        self.assertEqual(calls(g, 'key:29'), ['key:29:1', 'key:29:0', 'key:29:1'])
        lua.execute('W.cross=77')
        lua.execute('W.cross_component=5610')
        lua.execute("W.cross_connection='con_seat'")
        lua.execute('W.cross_possible=true')
        rows = run(lua, 61, 69)
        self.assertTrue(any('MT_BOT dock foot seat found id=77 connection=con_seat' in row for row in rows))
        g.W.walking = False                                            # the click's seat is applied
        rows = run(lua, 70, 70)
        self.assertEqual(rows, ['MT_BOT dock foot seat clicked how=local'])
        self.assertEqual(calls(g, 'local'), ['local:130:1', 'local:130:0'])   # TARGETMOUSE_SELECT 0x82, once
        self.assertIn('action=guidance_autopilot', lua.eval('reading(80)'))

    def test_a_look_without_the_seat_ends_with_the_view_level_and_the_next_try_follows(self):
        lua, g = self.back_in_the_cockpit(slot=1)
        lua.eval('reading(50)')
        rows = run(lua, 51, 1500)
        self.assertTrue(any(row == 'MT_BOT dock foot seat no seat after turns=4' for row in rows))
        pitch = calls(g, 'key:14:')                                    # FP_PITCH pulses: down 1, up -1, each let go
        self.assertEqual(pitch.count('key:14:1'), 45)                  # three tilts down after the first three turns
        self.assertEqual(pitch.count('key:14:-1'), 45)                 # and as far back up before the look ends
        self.assertTrue(any('action=foot_home_seat_looks_for_the_seat_try=2' in row for row in rows))

    def test_the_look_never_clicks_the_ships_airlock(self):
        lua, g = self.back_in_the_cockpit(slot=1)
        self.assertIn('action=foot_home_seat_looks_for_the_seat_try=1', lua.eval('reading(50)'))
        lua.execute('W.cross=78')
        lua.execute('W.cross_component=5610')
        lua.execute("W.cross_connection='con_airlock'")
        lua.execute('W.cross_possible=true')
        lua.execute("W.slot_types={con_airlock={'cycleairlock'},con_seat={'controlposition'}}")
        rows = run(lua, 51, 120)
        self.assertFalse(any('found' in row for row in rows))
        self.assertEqual(calls(g, 'local'), [])                        # the airlock is never clicked
        lua.execute('W.cross=77')
        lua.execute("W.cross_connection='con_seat'")
        rows = run(lua, 121, 140)
        self.assertTrue(any('seat found id=77 connection=con_seat types=controlposition' in row for row in rows))
        self.assertEqual(calls(g, 'local'), ['local:130:1', 'local:130:0'])

    def test_no_seat_after_its_tries_gives_up_with_a_row_and_the_rule_stands_aside(self):
        lua, g = self.back_in_the_cockpit(slot=1)
        lua.execute('X4LAN_MISSION_BOT.FOOT_SEAT_TURNS=1')            # short looks
        lua.execute('X4LAN_MISSION_BOT.FOOT_SEAT_STEPS=2')
        rows = run(lua, 50, 400)
        tries = int(lua.eval('X4LAN_MISSION_BOT.FOOT_SEAT_TRIES'))
        gave_up = [row for row in rows
                   if 'action=foot_home_gave_up_seat_not_found_looks=%d_stays_on_foot' % tries in row]
        self.assertEqual(len(gave_up), 1)                              # in its cockpit already: no transporter
        after = rows[rows.index(gave_up[0]) + 1:]
        self.assertFalse(any('foot_home' in row for row in after))     # no look again, no loop
        turns = len(calls(g, 'key:29:1'))
        run(lua, 401, 600)
        self.assertEqual(len(calls(g, 'key:29:1')), turns)

    def test_no_seat_outside_the_ship_takes_the_transporter_to_its_cockpit_and_looks_again(self):
        lua, g = self.walking_bot(slot=1, bay=4300)                   # by its ship in the bay, the seat not seen
        lua.execute('X4LAN_MISSION_BOT.FOOT_SEAT_TURNS=1')
        lua.execute('X4LAN_MISSION_BOT.FOOT_SEAT_STEPS=2')
        rows = run(lua, 10, 400)
        self.assertTrue(any('action=foot_home_seat_not_found_looks=3_to_the_cockpit_find_transporters_try=1' in row
                            for row in rows))
        self.assertFalse(any('gave_up' in row for row in rows))

    def test_on_foot_with_the_objective_on_this_station_it_is_left_to_its_rule(self):
        lua, g = self.walking_bot(target=888)
        lua.execute("W.class='collectable'")
        lua.execute('''
          CONTEXTS[888]=function(class)
            if class=='station' then
              return W.station
            end
            return nil
          end
        ''')
        self.assertIn('action=wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'ui:TransporterFind'), [])

    def test_seated_with_nothing_on_foot_to_do_the_rule_stands_aside(self):
        lua, g = bot(FOOT_WORLD)                                       # a destroy mission's ship target
        row = lua.eval('reading(10)')
        self.assertNotIn('foot', row)
        self.assertIn('action=autopilot', row)


if __name__ == '__main__':
    unittest.main()
