"""Rules guild and guild_goal, reader guild and the ops guild_talk/guild_look (tools/dev/native_gate_bot_guild.lua).

Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game). The world: the Antigone
guild's intro mission (900) whose talkto target is the contact 4100, in the office room 4200 of the station 3000; the
player's ship 555; the texts the bot compares choices with, by their ids (TEXTS). SCALEPLATE and TELADI are the same
world for the Scale Plate Pact and the Teladi guild. The thread offers are taken by offer_take
(native_gate_bot_op_offer_take.lua)."""
import unittest

from mission_bot_harness import base, bot, calls


GUILD_WORLD = r'''
      TEXTS={['30205:1']='Antigone Guild',['30205:3']='Guild Office',
             ['1002:3020501']='About the guild.',['1002:3020704']='Join... \\($CREDITS$ Cr\\)',
             ['1002:3000401']='What jobs?',['1002:3000403']='Shall I start?',['1002:3000406']='Any work?',
             ['1002:3000405']='I would like to stop.'}
      env.ReadText=function(page,id) return TEXTS[page..':'..id] or '' end
      GROUPS={['900']='antigone_trade_guild'}
      C.GetMissionGroupDetails2=function(id) return {id=GROUPS[tostring(id):match('%d+')] or ''} end
      MISSIONS={{id='900',name='Antigone Guild'}}
      W.maintype='generic'
      W.subtype='fight'
      W.text='Talk to the contact'
      W.cur=0
      W.max=0
      W.target=4100
      W.class='npc'
      W.money=1000
      W.on_foot=false
      W.room='9999'
      CONTEXT={['4100:station']='3000',['4100:room']='4200',['555:station']='3000'}
      env.GetContextByClass=function(id,class)
        local key=tostring(ids[id])..':'..class
        if key=='1:room' then return make_id(W.room) end
        if key=='1:station' then return make_id('3000') end
        local found=CONTEXT[key]
        return found and make_id(found) or nil
      end
      env.GetPlayerMoney=function() return W.money end
      C.GetPlayerOccupiedShipID=function() if W.on_foot then return 0ULL end;return 555ULL end
      TARGETS={{component=3100ULL,connection='c1',name='Dock Area',class='dockarea'},
               {component=4201ULL,connection='c2',name='Guild Office',class='room'}}
      tools.transport_targets=function() return TARGETS end
      tools.transport_to=function(i,text) note('transport:'..i);return 'moved' end
      OFFERS={}
      missions.offers=function() return OFFERS end
      C.GetNumHQs=function(faction) if faction=='antigone' and W.hq then return 1 end;return 0 end
      C.GetHQs=function(list,count,faction) list[0]=3000ULL;return 1 end
      function rule(name)
        for _,r in ipairs(X4LAN_MISSION_BOT.rules) do
          if r.name==name then return r end
        end
      end
'''

# A rule before every other that keeps the reading's ctx, for the goal rule's tests (the bot does not ask rules
# without a mission yet: the ctx of a reading is made into the goal's).
CAPTURE = r'''
      X4LAN_MISSION_BOT.rule{name='zz_capture',order=0,when=function(ctx) CTX=ctx;return false end,
        act=function(ctx) return 'never' end}
'''


# Thread offers of the map's lists (offer_take reads the threadtype as GetMissionOfferDetails' 4th answer).
THREAD_OFFERS = r'''
      OFFERS={{id='71',name='Other Faction Job',kind='fight',faction='argon',actor=make_id('81')},
              {id='72',name='Setup Satellites',kind='destroy',faction='antigone',actor=make_id('82')}}
      GROUPS['71']='argon_stuff'
      GROUPS['72']='antigone_trade_guild'
      THREADS={['71']='sequential',['72']='sequential'}
      env.GetMissionOfferDetails=function(luaid) return 'name','',0,THREADS[ids[luaid]] or '' end
'''

# The Scale Plate Pact instead of the Antigone guild: its intro (the bar, {20007,1031}, is the contact's interior) and
# its own choices.
SCALEPLATE = (GUILD_WORLD
              .replace("['30205:1']='Antigone Guild'", "['30207:1']='Scale Plate Pact',['20007:1031']='Bar'")
              .replace("GROUPS={['900']='antigone_trade_guild'}", "GROUPS={['900']='scaleplate_pirates'}")
              .replace("MISSIONS={{id='900',name='Antigone Guild'}}", "MISSIONS={{id='900',name='Scale Plate Pact'}}")
              + r'''
      TEXTS['1002:3020703']='I hear you have some work.'
      TEXTS['1002:3020701']='What kind of jobs can I expect?'
      TEXTS['1002:3020702']='Is there some work going?'
''')

# The Teladi guild: its own Join text ({1002,3000407}) and its fee.
TELADI = (GUILD_WORLD
          .replace("['30205:1']='Antigone Guild'", "['30204:1']='Teladi Guild'")
          .replace("GROUPS={['900']='antigone_trade_guild'}", "GROUPS={['900']='teladi_trade_guild'}")
          .replace("MISSIONS={{id='900',name='Antigone Guild'}}", "MISSIONS={{id='900',name='Teladi Guild'}}")
          + r'''
      TEXTS['1002:3020401']='Profit, yes?'
      TEXTS['1002:3000407']='Sign up, pay \\($CREDITS$ Cr\\)'
''')

# The op guild_talk as a plan calls it (each call a plan entry of its own, the tools kept), and a stand-in for the talk
# rule of native_gate_bot_talk.lua (its driver and the reader words the guild rule reads).
OPS = r'''
      function op(...)
        local by=X4LAN_UI_REPLAY_CORE.script({{1,...}},0,tools)
        OP_ENTRY=by[1][1]
        return by[1][1].call()
      end
'''
# (With native_gate_bot_talk.lua merged its rule talk is the one that answers a running talk first; here it stands
# aside, as it does for a talk that is not this player's, so that the guild rule's own answer is seen.)
TALK_RULE = r'''
      TALK={known=true,active=false}
      C.IsConversationActive=function() return TALK.active end
      X4LAN_MISSION_BOT.talk_drive=function(ctx) return 'talk rule' end
      X4LAN_MISSION_BOT.rule{name='talk',order=45,when=function(ctx) return false end,act=function(ctx) return 'never' end}
      X4LAN_MISSION_BOT.reader{name='zz_talk_stand_in',order=30,read=function(ctx)
        ctx.talk_known=TALK.known
        ctx.talk_active=TALK.active
      end}
'''


def waits(lua, first=20):
    """The readings of a talk's whole wait (M.GUILD_TALK_WAIT of them, every 10 ticks from tick `first`): their rows."""
    count = int(lua.eval('X4LAN_MISSION_BOT.GUILD_TALK_WAIT'))
    return [lua.eval('reading(%d)' % (first + 10 * i)) for i in range(count)]


def options(g, lua, *texts):
    lua.execute('W.options={%s}' % ','.join("'%s'" % t for t in texts))


class GuildReaderTests(unittest.TestCase):
    def test_the_intro_mission_is_named_in_the_row(self):
        lua, g = bot(GUILD_WORLD, docked=True)
        row = lua.eval('reading(10)')
        self.assertIn('guild=antigone/intro', row)
        self.assertIn('action=guild_antigone', row)

    def test_a_thread_mission_of_the_guild_is_named_but_not_taken_by_the_rule(self):
        lua, g = bot(GUILD_WORLD + "\n      MISSIONS={{id='900',name='Setup Satellites'}}", docked=True)
        row = lua.eval('reading(10)')
        self.assertIn('guild=antigone ', row)
        self.assertNotIn('guild=antigone/intro', row)
        self.assertNotIn('action=guild', row)

    def test_the_intro_is_known_by_its_name_when_the_group_cannot_be_read(self):
        lua, g = bot(GUILD_WORLD + "\n      C.GetMissionGroupDetails2=nil", docked=True)
        self.assertIn('guild=antigone/intro', lua.eval('reading(10)'))

    def test_another_mission_is_no_guild_and_the_rule_stands_aside(self):
        lua, g = bot(GUILD_WORLD + "\n      MISSIONS={{id='901',name='Destroy them'}};W.class='ship'", dist=800.0)
        row = lua.eval('reading(10)')
        self.assertNotIn('guild', row)
        self.assertRegex(row, r'action=\S*fire')       # the fight rule answers as before


class GuildIntroTests(unittest.TestCase):
    """The intro mission: the fee, the dock, the talk and its choices, and the next way when a way does nothing."""

    def test_far_the_fee_is_raised_and_the_ship_docks_at_the_contacts_station_never_a_fight(self):
        lua, g = bot(GUILD_WORLD, docked=False)
        row = lua.eval('reading(10)')
        self.assertIn('action=guild_antigone_wallet_credits=59000_dock_start', row)
        self.assertIn('ui:Wallet', calls(g, 'ui:'))
        self.assertIn('ui:DockKit', calls(g, 'ui:'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:3000'])
        self.assertEqual(calls(g, 'target'), [])            # missiontype fight: no target, no guns
        self.assertNotIn('aim:2:1', calls(g))

    def test_with_the_fee_in_the_account_no_wallet(self):
        lua, g = bot(GUILD_WORLD, docked=False, money=100000)
        lua.eval('reading(10)')
        self.assertNotIn('ui:Wallet', calls(g, 'ui:'))

    def test_docked_elsewhere_it_undocks_first(self):
        lua, g = bot(GUILD_WORLD + "\n      CONTEXT['555:station']='7777'", docked=True)
        self.assertIn('undock_granted', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'undock'), ['undock'])

    def test_docked_it_talks_and_picks_the_guild_request_then_the_join_never_the_stop(self):
        lua, g = bot(GUILD_WORLD, docked=True, money=100000)
        self.assertIn('action=guild_antigone_talk_comm_npc=4100', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk'), ['talk:4100'])
        options(g, lua, 'I would like to stop.', 'About the guild.')
        self.assertIn('talk_choose=request_option=2', lua.eval('reading(20)'))
        options(g, lua, 'What jobs?', 'Join... (50,000 Cr)')
        self.assertIn('talk_choose=join_option=2', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2', 'choose:2'])
        self.assertEqual(calls(g, 'cancel'), [])

    def test_the_same_choice_is_not_clicked_again_at_once(self):
        lua, g = bot(GUILD_WORLD, docked=True, money=100000)
        lua.eval('reading(10)')
        options(g, lua, 'About the guild.')
        lua.eval('reading(20)')
        self.assertIn('talk_chose=request_wait', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'choose'), ['choose:1'])

    def test_a_silent_talk_gives_way_to_the_office_get_up_transporter_and_face_to_face(self):
        lua, g = bot(GUILD_WORLD, docked=True, money=100000)
        lua.eval('reading(10)')                              # comm talk, nothing answers
        rows = waits(lua)
        self.assertIn('talk_silent_next_way=office', rows[-1])
        self.assertIn('get_up_n=1', lua.eval('reading(1000)'))
        self.assertEqual(calls(g, 'key'), ['key:277:0'])
        g.W.on_foot = True
        self.assertIn('transport_office_to=Guild_Office_n=1', lua.eval('reading(1010)'))
        self.assertEqual(calls(g, 'transport'), ['transport:2'])
        g.W.room = '4201'                                    # the office's corridor, beside the contact's room
        self.assertIn('talk_office_npc=4100', lua.eval('reading(1020)'))
        self.assertEqual(calls(g, 'talk'), ['talk:4100', 'talk:4100'])

    def test_without_the_office_listed_a_hop_to_a_place_of_the_station(self):
        lua, g = bot(GUILD_WORLD + r'''
      TARGETS={{component=3100ULL,connection='c1',name='Dock Area',class='dockarea'}}
      CONTEXT['3100:station']='3000'
''', docked=True, money=100000, on_foot=True)
        lua.execute("X4LAN_MISSION_BOT.GUILD_WAYS={'office'}")
        self.assertIn('transport_hop_to=Dock_Area_n=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'transport'), ['transport:1'])

    def test_options_that_are_not_the_guilds_are_cancelled_after_a_while(self):
        lua, g = bot(GUILD_WORLD, docked=True, money=100000)
        lua.eval('reading(10)')
        options(g, lua, 'Something else.')
        rows = waits(lua)
        self.assertIn('none_guild_listen', rows[0])
        self.assertIn('talk_cancel_next_way=office', rows[-1])
        self.assertEqual(calls(g, 'cancel'), ['cancel'])
        self.assertEqual(calls(g, 'choose'), [])

    def test_a_join_that_leaves_the_mission_there_raises_the_fee_again(self):
        lua, g = bot(GUILD_WORLD, docked=True)
        lua.eval('reading(10)')
        options(g, lua, 'Join... (50,000 Cr)')
        lua.eval('reading(20)')
        options(g, lua)
        for t in (30, 40, 50):
            lua.eval('reading(%d)' % t)
        self.assertIn('join_refused_wallet_credits=59000', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet', 'ui:Wallet'])

    def test_the_contact_not_yet_in_a_room_the_station_is_the_target(self):
        lua, g = bot(GUILD_WORLD + "\n      W.class='station'", docked=True, target=3000)
        self.assertIn('docked_wait_contact', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk'), [])


class GuildGoalTests(unittest.TestCase):
    """No mission: the goal {kind='guild'}: take the guild's thread offer, else dock at the guild's station."""

    def goal(self, extra='', **world):
        lua, g = bot(GUILD_WORLD + CAPTURE + extra + "\n      MISSIONS={{id='901',name='Other'}}", **world)
        lua.eval('reading(10)')
        lua.execute("CTX.kind='goal';CTX.goal={kind='guild',faction='antigone'};CTX.state.guild=nil")
        return lua, g

    def test_the_goal_rule_answers_only_a_guild_goal(self):
        lua, g = self.goal()
        self.assertTrue(lua.eval("rule('guild_goal').when(CTX)"))
        lua.execute("CTX.goal={kind='guild',faction='nobody'}")
        self.assertFalse(lua.eval("rule('guild_goal').when(CTX)"))
        lua.execute("CTX.kind='object'")
        self.assertFalse(lua.eval("rule('guild_goal').when(CTX)"))

    def test_the_guilds_thread_offer_is_taken_by_offer_take_once_and_no_other(self):
        lua, g = self.goal(THREAD_OFFERS)
        self.assertEqual(lua.eval("rule('guild_goal').act(CTX)"),
                         'guild take accepted destroy antigone Setup_Satellites id=72 thread=sequential '
                         'group=antigone_trade_guild')
        self.assertEqual(calls(g, 'signal'), ['signal:accept'])
        self.assertNotEqual(lua.eval("rule('guild_goal').act(CTX)").split()[1], 'take')
        self.assertEqual(calls(g, 'signal'), ['signal:accept'])

    def test_a_guild_offer_that_is_no_thread_is_not_taken(self):
        lua, g = self.goal(THREAD_OFFERS + "\n      THREADS['72']=''")
        self.assertNotEqual(lua.eval("rule('guild_goal').act(CTX)").split()[1], 'take')
        self.assertEqual(calls(g, 'signal'), [])

    def test_without_offers_the_ship_docks_at_the_faction_hq(self):
        lua, g = self.goal(docked=False, hq=True)
        action = lua.eval("rule('guild_goal').act(CTX)")
        self.assertRegex(action, r'^guild antigone wallet credits=59000 station=3000/hq dock start')
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:3000')   # (the capture reading flew to its target)
        self.assertEqual(calls(g, 'ui:')[-2:], ['ui:Wallet', 'ui:DockKit'])

    def test_docked_there_it_waits_for_the_invitation(self):
        lua, g = self.goal(docked=True, hq=True, money=100000)
        self.assertEqual(lua.eval("rule('guild_goal').act(CTX)"), 'guild antigone docked station=3000 wait_invite n=1')

    def test_no_station_of_the_faction_is_said(self):
        lua, g = self.goal(docked=False, hq=False, money=100000)
        self.assertEqual(lua.eval("rule('guild_goal').act(CTX)"), 'guild antigone no_station')


class GuildMoreIntroTests(unittest.TestCase):
    """The other guilds' texts, the one undock, and the talk rule owning the choices."""

    def test_the_teladi_join_is_known_by_its_own_text(self):
        lua, g = bot(TELADI, docked=True, money=100000)
        self.assertIn('guild=teladi/intro', lua.eval('reading(10)'))
        options(g, lua, 'Profit, yes?', 'Sign up, pay (80,000 Cr)')
        self.assertIn('talk_choose=join_option=2', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2'])

    def test_the_teladi_fee_is_its_own(self):
        lua, g = bot(TELADI, docked=False, money=1000)
        self.assertIn('wallet_credits=89000', lua.eval('reading(10)'))

    def test_the_scale_plate_office_is_the_bar_by_its_text(self):
        lua, g = bot(SCALEPLATE + r'''
      TARGETS={{component=3100ULL,connection='c1',name='Dock Area',class='dockarea'},
               {component=9100ULL,connection='c2',name='Bar',class='room'}}
''', docked=True, money=100000, on_foot=True)
        lua.execute("X4LAN_MISSION_BOT.GUILD_WAYS={'office'}")
        self.assertIn('transport_office_to=Bar_n=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'transport'), ['transport:2'])

    def test_docked_elsewhere_the_undock_is_asked_once_while_it_is_under_way(self):
        lua, g = bot(GUILD_WORLD + "\n      CONTEXT['555:station']='7777'", docked=True)
        self.assertIn('undock_granted', lua.eval('reading(10)'))
        wait = int(lua.eval('X4LAN_MISSION_BOT.GUILD_UNDOCK_READINGS'))
        rows = [lua.eval('reading(%d)' % (20 + 10 * i)) for i in range(wait - 1)]
        self.assertIn('undocking_n=1', rows[0])
        self.assertEqual(calls(g, 'undock'), ['undock'])
        self.assertIn('undock_granted', lua.eval('reading(%d)' % (20 + 10 * wait)))
        self.assertEqual(calls(g, 'undock'), ['undock', 'undock'])

    def test_the_rule_hands_its_talk_over_to_the_op(self):
        lua, g = bot(GUILD_WORLD, docked=True, money=100000)
        lua.eval('reading(10)')
        self.assertEqual(lua.eval('tools.guild_handover.antigone.contact'), '4100')
        self.assertEqual(lua.eval('tools.guild_handover.antigone.station'), '3000')

    def test_with_the_talk_rule_loaded_the_rule_only_starts_the_talk_and_never_chooses(self):
        lua, g = bot(GUILD_WORLD + TALK_RULE, docked=True, money=100000)
        self.assertIn('talk_comm_npc=4100', lua.eval('reading(10)'))
        options(g, lua, 'About the guild.')
        lua.execute('TALK.active=true')
        self.assertIn('talk_held_by=talk_rule', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), [])
        lua.execute('TALK.active=false')
        self.assertIn('talk_wait_n=1', lua.eval('reading(30)'))      # the talk ended: waited, then the next way
        self.assertEqual(calls(g, 'choose'), [])
        self.assertEqual(calls(g, 'cancel'), [])

    def test_without_the_talk_readers_words_the_rule_chooses_as_before(self):
        lua, g = bot(GUILD_WORLD + TALK_RULE + "\n      TALK.known=nil", docked=True, money=100000)
        lua.eval('reading(10)')
        options(g, lua, 'About the guild.')
        self.assertIn('talk_choose=request_option=1', lua.eval('reading(20)'))


class GuildTalkOpTests(unittest.TestCase):
    """The op guild_talk: the talk after its mission is gone (Scale Plate), and without an intro (player 2)."""

    def test_scale_plate_the_intro_ends_at_the_talks_start_and_the_op_plays_the_join(self):
        lua, g = bot(SCALEPLATE + OPS, docked=True, money=100000)
        self.assertIn('guild=scaleplate/intro', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk'), ['talk:4100'])
        # MD: event_conversation_started removes SCALEPLATE_PIRATES_Introduction as completed
        lua.execute('MISSIONS={}')
        self.assertEqual(lua.eval('reading(20)'), 'MT_BOT ended mission=900')
        self.assertIsNone(lua.eval('reading(30)'))                   # the bot asks no rule any more
        self.assertEqual(lua.eval("op('guild_talk','scaleplate')"), 'guild scaleplate talk wait n=1')
        self.assertTrue(lua.eval('OP_ENTRY.scoped'))
        self.assertIsNone(lua.eval('OP_ENTRY.canonical'))
        options(g, lua, 'I hear you have some work.')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate')"), 'guild scaleplate talk choose=request option=1')
        options(g, lua, 'What kind of jobs can I expect?', 'Join... (50,000 Cr)')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate')"), 'guild scaleplate talk choose=join option=2')
        options(g, lua)
        g.W.money = 50000                                            # subscribe_start took the fee
        self.assertEqual(lua.eval("op('guild_talk','scaleplate')"), 'guild scaleplate joined paid=50000')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate')"), 'guild scaleplate joined paid=50000')
        self.assertEqual(calls(g, 'choose'), ['choose:1', 'choose:2'])
        self.assertEqual(calls(g, 'talk'), ['talk:4100'])           # the rule's talk, never a second one
        self.assertEqual(calls(g, 'cancel'), [])

    def test_while_the_intro_is_listed_the_op_leaves_the_talk_to_the_rule(self):
        lua, g = bot(SCALEPLATE + OPS, docked=True, money=100000)
        options(g, lua, 'I hear you have some work.')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate wait dialog=rule')
        self.assertEqual(calls(g, 'choose'), [])
        self.assertEqual(calls(g, 'talk'), [])

    def test_with_another_mission_and_the_talk_rule_loaded_the_op_stands_aside(self):
        lua, g = bot(SCALEPLATE + OPS + TALK_RULE + "\n      MISSIONS={{id='901',name='Other'}}")
        options(g, lua, 'I hear you have some work.')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate wait dialog=talk_rule')
        self.assertEqual(calls(g, 'choose'), [])

    def test_with_another_mission_and_no_talk_rule_the_op_plays(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={{id='901',name='Other'}}", money=100000)
        options(g, lua, 'I hear you have some work.')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate talk choose=request option=1')

    def test_player_two_uninvited_the_op_starts_the_talk_and_asks_for_work(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={}", money=100000)
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate talk start npc=4100 n=1')
        self.assertEqual(calls(g, 'talk'), ['talk:4100'])
        options(g, lua, 'Is there some work going?')
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate talk choose=request2 option=1')
        self.assertEqual(calls(g, 'choose'), ['choose:1'])

    def test_without_a_contact_nothing_is_started(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={}", money=100000)
        self.assertEqual(lua.eval("op('guild_talk','scaleplate')"), 'guild scaleplate no_contact')
        self.assertEqual(calls(g, 'talk'), [])

    def test_a_silent_talk_is_waited_for_then_started_again_at_most_three_times(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={}", money=100000)
        wait = int(lua.eval('X4LAN_MISSION_BOT.GUILD_TALK_WAIT'))
        rows = [lua.eval("op('guild_talk','scaleplate',4100)") for _ in range(3 * (wait + 1) + 1)]
        self.assertEqual(rows[1], 'guild scaleplate talk wait n=1')
        self.assertEqual(rows[wait + 1], 'guild scaleplate talk start npc=4100 n=2')
        self.assertEqual(rows[-1], 'guild scaleplate gave_up talks=3')
        self.assertEqual(calls(g, 'talk'), ['talk:4100'] * 3)

    def test_x4s_conversation_running_without_choices_is_listened_to(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={};C.IsConversationActive=function() return true end",
                     money=100000)
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate talk lines')
        self.assertEqual(calls(g, 'talk'), [])

    def test_a_join_that_takes_no_money_raises_the_wallet_and_talks_again(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={}", money=1000)
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"),
                         'guild scaleplate wallet credits=59000 talk start npc=4100 n=1')
        options(g, lua, 'Join... (50,000 Cr)')
        lua.eval("op('guild_talk','scaleplate',4100)")
        options(g, lua)
        join_wait = int(lua.eval('X4LAN_MISSION_BOT.GUILD_JOIN_READINGS'))
        rows = [lua.eval("op('guild_talk','scaleplate',4100)") for _ in range(join_wait)]
        self.assertEqual(rows[-1], 'guild scaleplate join refused wallet credits=59000')
        self.assertEqual(calls(g, 'ui:Wallet'), ['ui:Wallet', 'ui:Wallet'])
        self.assertEqual(lua.eval("op('guild_talk','scaleplate',4100)"), 'guild scaleplate talk start npc=4100 n=1')

    def test_other_options_in_its_own_talk_are_cancelled_after_a_while(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={}", money=100000)
        lua.eval("op('guild_talk','scaleplate',4100)")
        options(g, lua, 'Something else.')
        wait = int(lua.eval('X4LAN_MISSION_BOT.GUILD_TALK_WAIT'))
        rows = [lua.eval("op('guild_talk','scaleplate',4100)") for _ in range(wait)]
        self.assertIn('none_guild listen', rows[0])
        self.assertEqual(rows[-1], 'guild scaleplate talk cancel')
        self.assertEqual(calls(g, 'cancel'), ['cancel'])

    def test_other_options_in_a_talk_it_did_not_start_are_never_cancelled(self):
        lua, g = bot(SCALEPLATE + OPS + "\n      MISSIONS={}", money=100000)
        options(g, lua, 'Something else.')
        wait = int(lua.eval('X4LAN_MISSION_BOT.GUILD_TALK_WAIT'))
        rows = [lua.eval("op('guild_talk','scaleplate')") for _ in range(wait + 2)]
        self.assertIn('none_guild listen', rows[-1])
        self.assertEqual(calls(g, 'cancel'), [])

    def test_an_unknown_guild_is_an_error(self):
        lua, g = bot(SCALEPLATE + OPS)
        with self.assertRaises(Exception):
            lua.eval("op('guild_talk','nobody')")


class GuildLookTests(unittest.TestCase):
    # No headquarters; one station of the faction in the sector, a shipyard when W.shipyard is set.
    STATIONS = r'''
      W.hq=false
      env.GetContainedStationsByOwner=function(faction,sector) return {make_id('3500')} end
      local plain_data=env.GetComponentData
      env.GetComponentData=function(id,a,...)
        if a=='isshipyard' then return W.shipyard==true,false,false end
        return plain_data(id,a,...)
      end
'''

    def test_guild_look_names_the_station_offers_and_missions(self):
        lua, g = bot(GUILD_WORLD + OPS + THREAD_OFFERS + "\n      W.hq=true")
        look = lua.eval("op('guild_look','antigone')")
        self.assertIn('guild=antigone station=3000/hq money=1000 offers=1 72:Setup_Satellites', look)
        self.assertIn('missions=1 Antigone_Guild:intro', look)

    def test_without_an_hq_scale_plate_takes_any_station_the_trade_guilds_only_important_ones(self):
        lua, g = bot(GUILD_WORLD + OPS + self.STATIONS)
        self.assertIn('guild=scaleplate station=3500/sector', lua.eval("op('guild_look','scaleplate')"))
        self.assertIn('guild=antigone station=nil/nil', lua.eval("op('guild_look','antigone')"))

    def test_a_shipyard_of_the_faction_is_a_trade_guilds_station(self):
        lua, g = bot(GUILD_WORLD + OPS + self.STATIONS, shipyard=True)
        self.assertIn('guild=antigone station=3500/sector', lua.eval("op('guild_look','antigone')"))

    def test_the_join_stem_stops_before_the_fee(self):
        lua, g = bot(GUILD_WORLD)
        self.assertEqual(lua.eval("X4LAN_MISSION_BOT.guild_stem(TEXTS['1002:3020704'])"), 'Join...')

if __name__ == '__main__':
    unittest.main()
