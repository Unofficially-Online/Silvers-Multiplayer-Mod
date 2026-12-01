"""Reader talk and rules talk_answer, talk, talk_hold, talk_aboard, talk_quiet, talk_open
(tools/dev/native_gate_bot_talk.lua) with the choice policy of tools/dev/native_gate_bot_talk_policy.lua.
Mocked: tests/mission_bot_harness.py (the order of the calls and the rows, not the game)."""
import unittest

from mission_bot_harness import base, bot, calls


# X4's conversation (W.conv, W.cancelling), its dialog (W.dialog, OPTIONS: {text, selectable, highlighted} by button),
# the game's texts by 'page:id' (TEXTS), the target monitor's question (W.question), the containers people and ships
# are in (CONTAINERS by digits), a ship's pilot (PILOTS), the objective's type (W.objtype) and the conversation
# owners' status (W.owners).
TALK_WORLD = r'''
      TEXTS={
        ['30003:10005']='Promotion ceremony',
        ['1002:2']='Goodbye',
        ['1002:20']='Back',
        ['1002:12025']='Show more options',
        ['30135:120']='Deliver...',
        ['1002:3000402']="Let's get started.",
        ['1002:3000405']='I would like to stop.',
        ['1002:3020704']='Join... ($CREDITS$ Cr)',
        ['1002:12300']='Ask for: Job offer',
        ['1002:14002']='Decline the call',
        ['1002:3000401']='What kind of jobs can I expect?',
        ['1002:3021201']="I'm here about The Order.",
        ['30287:1027']='Goodbye.',
      }
      OPTIONS={}
      CONTAINERS={}
      PILOTS={}
      C.IsConversationActive=function()
        return W.conv==true
      end
      C.IsConversationCancelling=function()
        return W.cancelling==true
      end
      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      env.IsDialogActive=function()
        return W.dialog==true
      end
      env.GetDialogOption=function(i)
        local option=OPTIONS[i]
        if option then
          return option[1],option[2]~=false,option[3]==true
        end
        return '',false,false
      end
      env.ReadText=function(page,id)
        return TEXTS[page..':'..id] or ''
      end
      env.RaisePlayerInteractionEvent=function(id)
        note('answer:'..id)
      end
      env.GetContextByClass=function(id,class,self)
        local container=CONTAINERS[ids[id] or '']
        if container then
          return make_id(container)
        end
        return nil
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='pilot' then
          local pilot=PILOTS[ids[id] or '']
          if pilot then
            return make_id(pilot)
          end
          return nil
        end
        return base_data(id,a,b)
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if c=='npc' and n==4545 then
          return true
        end
        if c=='station' and n==888 then
          return W.station_container==true
        end
        return base_class(id,c)
      end
      gate.md_media_question=function()
        return W.question or 0
      end
      gate.conversation_owner_status=function()
        if W.owners==nil then
          return 'armed=0 why=- owner=0 since=0'
        end
        return 'armed=1 why=- owner='..W.owners..' since=0'
      end
'''

# A person to talk to (the objective's target 777, an npc, 1.2 km away in the player's sector).
PERSON = dict(subtype='talkto', target=777, dist=1200.0, objtype='talkto', **{'class': 'npc'})

# A rule that calls a station's people in turn through ctx.talk_to, as the built-in station rule does (whichever rule
# hands items over at a station once other rule files are merged, the talk's choices are this driver's).
STATION_PEOPLE = r'''
      X4LAN_MISSION_BOT.rule{name='zz_station_people',order=50,
        when=function(ctx)
          return ctx.kind=='object' and ctx.class=='station'
        end,
        act=function(ctx)
          return ctx.talk_to(ctx.env.GetNPCs(ctx.u64(ctx.target)) or {},ctx.wares)
        end}
'''


# Another rule that opens its own talk (as the passenger, hand-in, guild and crew rules do with their own
# StartConversationFromMenu, at orders after the talk rule's 45): once, then it chooses 'Come on board' and clicks in
# the conversation's menu when the world lets it (W.zz_choose, W.zz_click).
OWN_TALK_RULE = r'''
      X4LAN_MISSION_BOT.rule{name='zz_own_talk',order=95,
        when=function(ctx)
          if not ctx.talk_active then
            return ctx.state.zz_called~=true
          end
          if ctx.talk_dialog then
            return W.zz_choose==true
          end
          return ctx.talk_menu~=nil and W.zz_click==true
        end,
        act=function(ctx)
          if not ctx.talk_active then
            ctx.state.zz_called=true
            ctx.env.StartConversationFromMenu('default',make_id('4646'))
            return 'own call'
          end
          if ctx.talk_dialog then
            ctx.env.SelectDialogOption(2)
            return 'own choice'
          end
          note('own_menu:'..ctx.talk_menu)
          return 'own menu'
        end}
'''

# An objective at a place, no person: no call of the talk driver.
PLACE = dict(objtype='flyto', target=0, **{'class': 'none'})


def talk(extra='', **world):
    values = dict(PERSON)
    values.update(world)
    return bot(TALK_WORLD + extra, **values)


def options(lua, *entries):
    """The dialog's choices, by button: (button, text[, selectable[, highlighted]])."""
    parts = []
    for entry in entries:
        button = entry[0]
        text = entry[1]
        selectable = 'false' if len(entry) > 2 and entry[2] is False else 'true'
        highlighted = 'true' if len(entry) > 3 and entry[3] else 'false'
        parts.append('[%d]={%r,%s,%s}' % (button, text, selectable, highlighted))
    lua.execute('OPTIONS={%s}' % ','.join(parts))


def open_talk(lua, g, tick=10):
    """The bot calls the person; X4 opens the conversation."""
    row = lua.eval('reading(%d)' % tick)
    g.W.conv = True
    return row


def rows(lua, ticks):
    """The rows of these readings (a reading that says what the last one said gives no row)."""
    out = []
    for tick in ticks:
        row = lua.eval('reading(%d)' % tick)
        if row is not None:
            out.append(row)
    return out


class TalkCallTests(unittest.TestCase):
    """talk_open / talk_aboard: the objective's person is called with the interact menu's Comm."""

    def test_a_person_in_reach_is_called_once_with_the_comm(self):
        lua, g = talk()
        row = lua.eval('reading(10)')
        self.assertIn('action=talk_open_npc=777_person_try=1', row)
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])
        self.assertIn('active:900ULL', base.values(g.calls))
        g.W.conv = True                                             # the talk is open: no second call
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_the_call_comes_before_the_approach_and_far_away_the_approach_flies(self):
        lua, g = talk(dist=2500.0)                                  # not 'near' (1.5 km) for the built-ins
        self.assertIn('action=talk_open_npc=777', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), [])
        lua, g = talk(dist=9000.0)
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), [])

    def test_a_person_aboard_a_station_is_called_from_the_station_range(self):
        lua, g = talk(dist=5000.0, station_container=True)
        lua.execute("CONTAINERS['777']='888'")
        self.assertIn('action=talk_open_npc=777', lua.eval('reading(10)'))
        lua, g = talk(dist=5000.0, station_container=False)       # aboard a ship: called from 3 km only
        lua.execute("CONTAINERS['777']='888'")
        self.assertIn('action=autopilot', lua.eval('reading(10)'))

    def test_docked_where_the_person_is_it_is_called_from_the_dock(self):
        lua, g = talk(dist=30000.0, docked=True)
        lua.execute("CONTAINERS['777']='888'")
        lua.execute("CONTAINERS['555']='888'")
        row = lua.eval('reading(10)')
        self.assertIn('action=talk_open_npc=777_person_try=1_aboard', row)
        self.assertEqual(calls(g, 'undock'), [])

    def test_when_the_station_turns_into_its_person_the_ship_stays_and_calls_it(self):
        # live 23 Nov, GM_Transport_Passengers: docked at the offer station, the objective turned from the station into
        # the passenger aboard it; the built-in undock (order 200) left the station. In a transport mission the
        # passenger is rule passenger's (native_gate_bot_passenger.lua, 94: it talks to the passenger itself, for its
        # come-on-board choice); in any other mission this driver calls the person from the dock (talk_aboard)
        cases = (('transport', 'action=passenger_talk_npc=778_at=777_try=1'),
                 ('deliver', 'action=talk_open_npc=778_person_try=1_aboard'))
        for subtype, answer in cases:
            lua, g = talk(subtype=subtype, dist=500.0, **{'class': 'station'})
            lua.eval('reading(10)')                                 # the station rule's docking flight
            g.W.docked = True
            lua.eval('reading(11)')                                 # docked at 777
            g.W.target = 778
            g.W['class'] = 'npc'
            lua.execute("CONTAINERS['778']='777'")
            lua.execute("CONTAINERS['555']='777'")
            row = lua.eval('reading(20)')
            self.assertIn(answer, row, subtype)
            self.assertEqual(calls(g, 'undock'), [], subtype)
            self.assertEqual(calls(g, 'talk:'), ['talk:778'], subtype)

    def test_a_call_that_opens_nothing_is_tried_again_then_now_and_then(self):
        lua, g = talk()
        rows(lua, range(10, 200, 10))                               # X4 never opens the talk
        self.assertEqual(calls(g, 'talk:'), ['talk:777', 'talk:777', 'talk:777'])
        self.assertIn('action=talk_npc=777_tries=3_later', lua.eval('reading(200)'))
        rows(lua, range(210, 450, 10))
        self.assertEqual(calls(g, 'talk:'), ['talk:777'] * 4)       # 30 readings after the third
        self.assertEqual(calls(g, 'autopilot'), [])                 # it waits there

    def test_a_talk_that_ended_with_the_step_unchanged_is_followed_by_another(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = False
        self.assertIn('action=talk_listen', lua.eval('reading(20)'))
        g.W.conv = False                                            # the talk ended; the objective still names 777
        self.assertIn('tries=1_again_wait', lua.eval('reading(30)'))
        lua.eval('reading(40)')
        self.assertIn('action=talk_open_npc=777_person_try=2', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:777', 'talk:777'])

    def test_a_new_objective_step_talks_again_from_its_first_try(self):
        lua, g = talk()
        rows(lua, range(10, 200, 10))
        g.W.text = 'Talk to the person again'
        self.assertIn('try=1', lua.eval('reading(200)'))

    def test_the_pilot_of_a_ship_is_called_for_a_comm_objective(self):
        lua, g = talk(objtype='comm', **{'class': 'ship'})
        lua.execute("PILOTS['777']='4545'")
        self.assertIn('action=talk_open_npc=4545_pilot_try=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:4545'])

    def test_a_ship_of_another_objective_is_not_called(self):
        lua, g = talk(objtype='destroy', subtype='destroy', dist=800.0, **{'class': 'ship'})
        lua.execute("PILOTS['777']='4545'")
        self.assertRegex(lua.eval('reading(10)'), r'action=\S*fire')
        self.assertEqual(calls(g, 'talk:'), [])

    def test_a_person_to_be_killed_is_not_called_by_the_driver(self):
        # (the built-in npc rule still comms a person target: a person to kill -> its ship is fight_targeting's)
        lua, g = talk(objtype='', subtype='destroy')
        self.assertNotIn('talk_open', lua.eval('reading(10)'))
        lua, g = talk(objtype='kill', subtype='assassinate', dist=2500.0)
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), [])

    def test_a_talkto_objective_of_a_fight_mission_is_still_a_talk(self):
        lua, g = talk(subtype='fight')                             # a war intro: missiontype fight, objective talkto
        self.assertIn('action=talk_open_npc=777', lua.eval('reading(10)'))


class TalkChoiceTests(unittest.TestCase):
    """Rule talk: one choice per reading by the policy, sub-lists kept, the talk left when nothing fits."""

    def test_the_policy_choice_is_taken_and_named_in_the_row(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (1, 'Show me your licences'), (3, 'Promotion ceremony', True, True), (6, 'Goodbye'))
        row = lua.eval('reading(20)')
        self.assertIn('action=talk_pick=3_by=policy_id=30003.10005_what=promotion', row)
        self.assertIn('talk=dialog dialog=1:show_me_your_lic,3:30003.10005*,6:1002.2', row)
        self.assertEqual(calls(g, 'choose'), ['choose:3'])

    def test_while_the_person_speaks_the_bot_listens_and_never_cancels(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = False
        seen = rows(lua, range(20, 1510, 10))
        self.assertGreater(len(seen), 10)                           # a row every tenth reading
        for row in seen:
            self.assertIn('talk=lines', row)
            self.assertIn('action=talk_listen', row)
        self.assertEqual(calls(g, 'cancel'), [])
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])

    def test_a_talk_without_a_choice_for_long_is_given_up(self):
        lua, g = talk('X4LAN_MISSION_BOT.BOT_TALK_LISTEN_TICKS=100')
        open_talk(lua, g)
        g.W.dialog = False
        for tick in range(20, 120, 10):
            lua.eval('reading(%d)' % tick)
        self.assertIn('action=talk_give_up_listened=3s', lua.eval('reading(120)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])

    def test_the_stale_dialog_after_a_choice_is_waited_for_and_the_lines_hide_old_choices(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (2, "I'm here about The Order."), (6, 'Goodbye'))
        self.assertIn('by=policy', lua.eval('reading(20)'))
        self.assertIn('action=talk_wait_same_choices=1', lua.eval('reading(30)'))
        g.W.dialog = False                                          # the person answers: the old choices are not taken
        self.assertIn('action=talk_listen', lua.eval('reading(40)'))
        g.W.dialog = True
        options(lua, (1, 'What kind of jobs can I expect?'), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=1_by=policy_id=1002.3000401', lua.eval('reading(50)'))
        options(lua, (2, 'Tell me about them'), (4, "Let's get started."), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=4_by=policy_id=1002.3000402_what=war_start', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2', 'choose:1', 'choose:4'])
        self.assertEqual(calls(g, 'cancel'), [])

    def test_of_two_wanted_choices_the_better_ranked_is_taken(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (1, 'What kind of jobs can I expect?'), (4, "Let's get started."), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=4_by=policy_id=1002.3000402', lua.eval('reading(20)'))

    def test_the_hand_in_list_is_kept_through_its_sub_list(self):
        lua, g = talk(subtype='deliver', refs=[])
        lua.execute("W.refs={{'inventory_wares','inv_spaceweed'}}")
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (3, 'Deliver...', True, True), (6, 'Goodbye'))
        self.assertIn('what=deliver_list', lua.eval('reading(20)'))
        options(lua, (1, 'Give 4x Ware inv_spaceweed'), (6, 'Back'))
        self.assertIn('action=talk_pick=1_by=ware', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'choose'), ['choose:3', 'choose:1'])

    def test_with_its_own_person_the_first_unknown_choice_is_taken_not_goodbye(self):
        lua, g = talk()                                            # the passenger: 'come on board' and Goodbye
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (2, 'Come on board, I have room'), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=2_by=first_text=come_on_board_i_', lua.eval('reading(20)'))

    def test_a_choice_to_avoid_is_never_taken_by_the_fallbacks(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (1, 'I would like to stop.', True, True), (2, 'Ask for: Job offer'), (6, 'Goodbye'))
        row = lua.eval('reading(20)')
        self.assertIn('action=talk_pick=6_by=leave_id=1002.2_what=goodbye_nothing_fits', row)
        self.assertEqual(calls(g, 'choose'), ['choose:6'])

    def test_a_join_with_its_fee_filled_in_is_matched_by_its_start(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (1, 'What kind of jobs can I expect?'), (4, 'Join... (50,000 Cr)'))
        self.assertIn('action=talk_pick=4_by=policy_id=1002.3020704_what=guild_join', lua.eval('reading(20)'))

    def test_a_station_person_called_through_talk_to_gets_no_unknown_choice(self):
        lua, g = bot(TALK_WORLD + STATION_PEOPLE, subtype='deliver', dist=500.0, **{'class': 'station'})
        lua.execute("W.npcs={make_id('41'),make_id('42')}")
        self.assertIn('action=talk_start_npc=41', lua.eval('reading(10)'))   # ctx.talk_to: the station's first person
        g.W.conv = True
        g.W.dialog = True
        options(lua, (1, 'Hire (2,000 Cr)'), (5, 'Show more options'), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=5_by=more', lua.eval('reading(20)'))
        options(lua, (1, 'Work somewhere else'), (6, 'Back'))
        self.assertIn('action=talk_pick=6_by=leave_id=1002.20_what=back', lua.eval('reading(30)'))
        options(lua, (1, 'Hire (2,000 Cr)'), (5, 'Show more options'), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=6_by=leave_id=1002.2_what=goodbye', lua.eval('reading(40)'))
        g.W.conv = False                                            # over: talk_to calls the next person at once
        self.assertIn('action=talk_start_npc=42', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'cancel'), [])
        self.assertEqual(calls(g, 'talk:'), ['talk:41', 'talk:42'])

    def test_a_highlighted_unknown_choice_is_taken_in_a_station_persons_talk(self):
        lua, g = bot(TALK_WORLD + STATION_PEOPLE, subtype='deliver', dist=500.0, **{'class': 'station'})
        lua.execute("W.npcs={make_id('41')}")
        lua.eval('reading(10)')
        g.W.conv = True
        g.W.dialog = True
        options(lua, (1, 'Hire (2,000 Cr)'), (3, 'Hand over the parcel', True, True), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=3_by=highlight', lua.eval('reading(20)'))

    def test_greyed_out_choices_are_waited_for_then_the_talk_is_left(self):
        lua, g = talk()
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (3, 'Transfer the crew member', False))
        self.assertIn('action=talk_wait_greyed=1', lua.eval('reading(20)'))
        self.assertIn('talk_wait_greyed=2', lua.eval('reading(30)'))
        self.assertIn('action=talk_cancel_greyed', lua.eval('reading(40)'))
        self.assertIn('dialog=3:transfer_the_cre-', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])

    def test_a_talk_of_many_choices_is_left(self):
        lua, g = talk('X4LAN_MISSION_BOT.BOT_TALK_PICKS=2')
        open_talk(lua, g)
        g.W.dialog = True
        for tick, text in ((20, 'First question'), (30, 'Second question'), (40, 'Third question')):
            options(lua, (1, text), (6, 'Goodbye'))
            row = lua.eval('reading(%d)' % tick)
        self.assertIn('action=talk_pick=6_by=leave_id=1002.2_what=goodbye_picks=2', row)

    def test_a_conversation_menu_is_waited_for_then_given_up(self):
        lua, g = talk('X4LAN_MISSION_BOT.BOT_TALK_MENU_TICKS=50')
        # the docked menu is on screen as well: not the conversation's
        lua.execute("env.Menus={{name='DockedMenu',shown=true},"
                    "{name='PlatformUndockMenu',shown=true,conversationMenu=true}}")
        open_talk(lua, g)
        g.W.dialog = False
        row = lua.eval('reading(20)')
        # left to the rule that clicks in it, held from the undock, dock and approach meanwhile
        self.assertIn('action=talk_aside_menu=PlatformUndockMenu_wait', row)
        self.assertIn('talk=menu:PlatformUndockMenu talk_aside=menu', row)
        for row in rows(lua, range(30, 70, 10)):                    # (a reading as the last gives no row)
            self.assertIn('talk_aside_menu', row)
        self.assertIn('action=talk_give_up_menu=PlatformUndockMenu', lua.eval('reading(70)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])
        self.assertEqual(calls(g, 'undock') + calls(g, 'autopilot'), [])

    def test_a_menu_is_given_up_after_its_readings_even_when_its_time_is_short(self):
        lua, g = talk('X4LAN_MISSION_BOT.BOT_TALK_MENU_TICKS=1')
        lua.execute("env.Menus={{name='HireMenu',shown=true,conversationMenu=true}}")
        open_talk(lua, g)
        g.W.dialog = False
        seen = rows(lua, range(20, 70, 10))                         # five readings with the menu up
        self.assertTrue(all('talk_aside_menu=HireMenu_wait' in row for row in seen), seen)
        self.assertIn('action=talk_give_up_menu=HireMenu', lua.eval('reading(70)'))

    def test_a_talk_of_unknown_origin_is_left_to_other_rules_then_left(self):
        # a scene's talk, or another rule's own call of a station's people: no first unknown choice; the dialog is
        # held for the rules after the talk rule for M.BOT_TALK_OTHER_GRACE readings, then the talk is left
        lua, g = talk(**PLACE)
        g.W.conv = True
        g.W.dialog = True
        options(lua, (1, 'Hire (2,000 Cr)'), (5, 'Decline the call'), (6, 'Goodbye'))
        seen = rows(lua, range(10, 60, 10))
        self.assertGreater(len(seen), 0)
        for row in seen:
            self.assertIn('talk_aside=dialog', row)
            self.assertNotIn('talk_pick', row)
        self.assertEqual(calls(g, 'choose'), [])
        row = lua.eval('reading(60)')
        self.assertIn('action=talk_pick=6_by=leave_id=1002.2_what=goodbye_nothing_fits', row)
        self.assertEqual(calls(g, 'choose'), ['choose:6'])

    def test_another_rules_own_talk_keeps_its_choice_and_its_menu(self):
        # review 23 Nov: a rule at 95 opening a talk with 'come on board' and Goodbye got Goodbye at its first reading
        lua, g = talk(OWN_TALK_RULE, **PLACE)
        self.assertIn('action=own_call', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:4646'])
        g.W.conv = True
        g.W.dialog = True
        options(lua, (2, 'Come on board, I have room'), (6, 'Goodbye'))
        self.assertIn('talk_aside=dialog', lua.eval('reading(20)'))       # the other rule thinks a little
        self.assertIn('talk_aside=dialog', lua.eval('reading(30)'))
        g.W.zz_choose = True
        self.assertIn('action=own_choice', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2'])
        g.W.dialog = False                                          # the ship pick opens
        lua.execute("env.Menus={{name='PlatformUndockMenu',shown=true,conversationMenu=true}}")
        self.assertIn('talk_aside=menu', lua.eval('reading(50)'))
        g.W.zz_click = True
        self.assertIn('action=own_menu', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'own_menu:'), ['own_menu:PlatformUndockMenu'])
        self.assertEqual(calls(g, 'cancel'), [])

    def test_another_rules_talk_with_a_policy_choice_is_played_at_once(self):
        lua, g = talk(OWN_TALK_RULE, **PLACE)
        lua.eval('reading(10)')
        g.W.conv = True
        g.W.dialog = True
        options(lua, (1, 'What kind of jobs can I expect?'), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=1_by=policy_id=1002.3000401', lua.eval('reading(20)'))

    def test_the_lines_of_a_comm_in_a_fight_leave_the_fight_going(self):
        # review 23 Nov: a comm's lines turned 'close_in taps=1 fire' into 'talk listen'
        lua, g = talk(objtype='destroy', subtype='destroy', dist=800.0, conv=True, dialog=False, **{'class': 'ship'})
        row = lua.eval('reading(10)')
        self.assertIn('talk=lines talk_aside=lines', row)
        self.assertRegex(row, r'action=\S*fire')
        self.assertEqual(calls(g, 'cancel'), [])

    def test_the_lines_of_a_talk_not_opened_by_the_bot_keep_the_built_in_npc_rule_out(self):
        # a person to be killed: the built-in npc rule (600) would call it into the running talk
        lua, g = talk(objtype='', subtype='destroy', conv=True, dialog=False)
        row = lua.eval('reading(10)')
        self.assertIn('action=talk_aside_lines_by=other', row)
        self.assertEqual(calls(g, 'talk:'), [])

    def test_the_lines_of_a_talk_not_opened_by_the_bot_are_given_up_after_long(self):
        lua, g = talk('X4LAN_MISSION_BOT.BOT_TALK_LISTEN_TICKS=100', conv=True, dialog=False, **PLACE)
        for tick in range(10, 110, 10):
            self.assertNotIn('give_up', lua.eval('reading(%d)' % tick) or '')
        self.assertIn('action=talk_give_up_listened=3s', lua.eval('reading(110)'))
        self.assertEqual(calls(g, 'cancel'), ['cancel'])

    def test_a_talk_of_unknown_origin_takes_its_highlighted_choice(self):
        lua, g = talk(objtype='flyto', target=0, **{'class': 'none'})
        g.W.conv = True
        g.W.dialog = True
        options(lua, (1, 'Hire (2,000 Cr)'), (2, 'Yes, I will help', True, True), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=2_by=highlight_text=yes_i_will_help', lua.eval('reading(10)'))

    def test_a_cancelling_conversation_is_left_alone(self):
        lua, g = talk(dist=2500.0)
        g.W.conv = True
        g.W.cancelling = True
        g.W.dialog = True
        options(lua, (3, 'Promotion ceremony'))
        row = lua.eval('reading(10)')
        self.assertIn('talk=closing', row)
        self.assertIn('action=autopilot', row)                      # no choice, no new call while it ends
        self.assertEqual(calls(g, 'choose') + calls(g, 'talk:'), [])


class AnswerTests(unittest.TestCase):
    """talk_answer: the target monitor's question is answered as a click on the monitor answers it."""

    def test_a_question_is_answered_once_then_once_more_if_it_still_asks(self):
        lua, g = bot(TALK_WORLD, target=0, subtype='patrol', question=42)
        row = lua.eval('reading(10)')
        self.assertIn('action=call_answer_id=42_try=1', row)
        self.assertIn('question=42', row)
        rows(lua, range(20, 60, 10))
        self.assertEqual(calls(g, 'answer'), ['answer:42'])         # it still asks: the next answer waits
        self.assertIn('action=call_answer_id=42_try=2', lua.eval('reading(60)'))
        rows(lua, range(70, 200, 10))
        self.assertEqual(calls(g, 'answer'), ['answer:42', 'answer:42'])

    def test_a_new_question_is_answered_at_once(self):
        lua, g = bot(TALK_WORLD, target=0, subtype='patrol', question=42)
        lua.eval('reading(10)')
        g.W.question = 43
        self.assertIn('action=call_answer_id=43_try=1', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'answer'), ['answer:42', 'answer:43'])

    def test_the_talk_that_follows_an_answer_is_played_with_its_first_choice(self):
        # a contact's call to hand a fleet over: the accept is the mission's own text, on the left
        lua, g = bot(TALK_WORLD, target=0, subtype='patrol', question=42)
        self.assertIn('action=call_answer_id=42', lua.eval('reading(10)'))
        g.W.question = 0
        g.W.conv = True
        g.W.dialog = False
        row = lua.eval('reading(20)')                               # the caller speaks: the flight goes on
        self.assertIn('talk=lines talk_aside=lines', row)
        self.assertNotIn('talk_listen', row)
        g.W.dialog = True
        options(lua, (2, 'Accept the transfer'), (5, 'Not now'))
        self.assertIn('action=talk_pick=2_by=first_text=accept_the_trans', lua.eval('reading(30)'))

    def test_no_answer_while_a_conversation_runs(self):
        lua, g = bot(TALK_WORLD, target=0, subtype='patrol', question=42, conv=True, dialog=True)
        options(lua, (3, 'Promotion ceremony'), (6, 'Goodbye'))
        self.assertIn('what=promotion', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'answer'), [])

    def test_without_a_question_nothing_is_answered(self):
        lua, g = bot(TALK_WORLD, target=0, subtype='patrol')
        self.assertNotIn('call_answer', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'answer'), [])


class MultiplayerTests(unittest.TestCase):
    """The conversation's owner: only the player who may answer chooses; players 2..N talk only with conversation
    owners."""

    def test_player_two_without_conversation_owners_is_not_driven(self):
        # the built-in npc rule's one call is left as it was (the capture refuses it for players 2..N)
        lua, g = talk(question=42)
        lua.execute('tools.own_slot=2')
        row = lua.eval('reading(10)')
        self.assertIn('action=talk_start_npc=777', row)
        self.assertEqual(calls(g, 'answer'), [])
        g.W.conv = True
        g.W.dialog = True
        options(lua, (3, 'Promotion ceremony'), (6, 'Goodbye'))
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'choose'), [])

    def test_with_conversation_owners_another_players_talk_is_not_touched(self):
        lua, g = talk(owners=1, conv=True, dialog=True)
        lua.execute('tools.own_slot=2')
        options(lua, (3, 'Promotion ceremony'), (6, 'Goodbye'))
        row = lua.eval('reading(10)')
        self.assertIn('talk_owner=1', row)
        self.assertEqual(calls(g, 'choose'), [])

    def test_with_conversation_owners_the_owner_chooses(self):
        lua, g = talk(owners=2, conv=True, dialog=True)
        lua.execute('tools.own_slot=2')
        options(lua, (3, 'Promotion ceremony'), (6, 'Goodbye'))
        self.assertIn('what=promotion', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'choose'), ['choose:3'])

    def test_with_conversation_owners_player_two_calls_its_person(self):
        lua, g = talk(owners=0)
        lua.execute('tools.own_slot=2')
        self.assertIn('action=talk_open_npc=777', lua.eval('reading(10)'))

    def test_a_question_of_unknown_owner_is_not_answered_with_other_players(self):
        # review 23 Nov: gate.md_media_question names the newest question whoever owns it; an answer takes the
        # conversation for this slot on every client
        for slot in (2, 1):
            lua, g = bot(TALK_WORLD, target=0, subtype='patrol', question=42, owners=0)
            lua.execute('tools.own_slot=%d' % slot)
            lua.execute('tools.slots=2')
            row = lua.eval('reading(10)')
            self.assertIn('question=42 answer=owner_unknown', row)
            self.assertNotIn('call_answer', row)
            self.assertEqual(calls(g, 'answer'), [])

    def test_a_question_of_unknown_owner_is_answered_by_a_player_alone(self):
        lua, g = bot(TALK_WORLD, target=0, subtype='patrol', question=42, owners=0)
        lua.execute('tools.own_slot=1')
        lua.execute('tools.slots=1')
        self.assertIn('action=call_answer_id=42', lua.eval('reading(10)'))

    def test_a_question_whose_owner_the_gate_names_is_answered_by_its_owner_only(self):
        owner_lua = r'''
      gate.md_media_question=function()
        return W.question or 0,W.question_owner
      end
'''
        lua, g = bot(TALK_WORLD + owner_lua, target=0, subtype='patrol', question=42, question_owner=2, owners=0)
        lua.execute('tools.own_slot=2')
        lua.execute('tools.slots=2')
        self.assertIn('action=call_answer_id=42', lua.eval('reading(10)'))
        lua, g = bot(TALK_WORLD + owner_lua, target=0, subtype='patrol', question=42, question_owner=2, owners=0)
        lua.execute('tools.own_slot=1')
        lua.execute('tools.slots=2')
        row = lua.eval('reading(10)')
        self.assertIn('answer=owner_2', row)
        self.assertEqual(calls(g, 'answer'), [])
        lua, g = bot(TALK_WORLD + owner_lua, target=0, subtype='patrol', question=42, question_owner=0, owners=0)
        lua.execute('tools.own_slot=2')
        lua.execute('tools.slots=2')
        self.assertIn('answer=owner_0', lua.eval('reading(10)'))         # nobody's: player 1's to answer

    def test_with_conversation_owners_no_call_while_another_players_talk_runs(self):
        lua, g = talk(owners=1, conv=True, dist=2500.0)
        lua.execute('tools.own_slot=2')
        self.assertIn('action=autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'talk:'), [])


class CompatibilityTests(unittest.TestCase):
    """Without X4's conversation state the built-in talk answers as before (the mocked world of the sweep's tests)."""

    def test_without_the_conversation_state_the_built_in_talk_runs(self):
        lua, g = talk('C.IsConversationActive=nil', subtype='deliver', conv=True, dialog=True)
        lua.execute("W.refs={{'inventory_wares','inv_spaceweed'}}")
        options(lua, (1, 'Leave'), (2, 'Give 2x Ware inv_spaceweed'))
        row = lua.eval('reading(10)')
        self.assertIn('talk_start_npc=777', row)
        self.assertNotIn('talk=', row)
        self.assertIn('talk_choice=2', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'choose'), ['choose:2'])


class PolicyTests(unittest.TestCase):
    """The policy's table and its text matching."""

    def test_every_entry_names_a_text_id_and_no_choice_is_both_wanted_and_avoided(self):
        lua, g = bot()
        seen = {}
        for name in ('BOT_TALK_WANTED', 'BOT_TALK_AVOID', 'BOT_TALK_LEAVE', 'BOT_TALK_MORE'):
            entries = lua.eval('X4LAN_MISSION_BOT.%s' % name)
            self.assertGreater(len(entries), 0, name)
            for entry in entries.values():
                page = entry[1]
                number = entry[2]
                what = entry[3]
                self.assertIsInstance(page, int)
                self.assertIsInstance(number, int)
                self.assertRegex(what, r'^[a-z_]+$')
                key = (page, number)
                self.assertNotIn(key, seen, '%s in %s and %s' % (key, seen.get(key), name))
                seen[key] = name

    def test_texts_are_compared_in_plain_words(self):
        lua, g = bot()
        plain = lua.eval('X4LAN_MISSION_BOT.talk_plain')
        matches = lua.eval('X4LAN_MISSION_BOT.talk_matches')
        self.assertEqual(plain('\x1b#FF00FF00#Let\'s  get\nstarted.\x1bX '), "let's get started.")
        self.assertTrue(matches('join... (50,000 cr)', 'join... ($credits$ cr)'))
        self.assertTrue(matches('way to: argon prime', 'way to: %s'))
        self.assertFalse(matches('goodbye', 'go%s'))                 # too short a start to tell
        self.assertTrue(matches('give 5x spaceweed (deliver...)', 'deliver...'))
        self.assertFalse(matches('yes please', 'yes'))
        self.assertFalse(matches('', ''))

    def test_a_farewell_of_the_policy_is_matched_by_the_same_words_only(self):
        # review 23 Nov: gs_pirate1's wanted 'Goodbye.' (30287,1027) must not end other talks through a longer choice
        extra = r'''
      table.insert(X4LAN_MISSION_BOT.BOT_TALK_WANTED,{99,1,'test_farewell'})
      TEXTS['99:1']='Goodbye and good luck out there'
'''
        lua, g = talk(extra)
        open_talk(lua, g)
        g.W.dialog = True
        options(lua, (1, 'Goodbye. Take care'), (2, 'Goodbye and good luck out there, pilot'), (6, 'Goodbye'))
        row = lua.eval('reading(20)')
        self.assertIn('dialog=1:goodbye_take_car,2:goodbye_and_good,6:1002.2', row)   # neither is the policy's
        self.assertIn('action=talk_pick=1_by=first', row)
        options(lua, (1, 'Goodbye.'), (6, 'Goodbye'))
        self.assertIn('action=talk_pick=1_by=policy_id=30287.1027_what=casino_leave', lua.eval('reading(30)'))


if __name__ == '__main__':
    unittest.main()
