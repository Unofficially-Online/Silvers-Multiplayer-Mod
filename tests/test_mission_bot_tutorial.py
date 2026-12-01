"""The in-game tutorials (tools/dev/native_gate_bot_tutorial.lua and its step tables,
tools/dev/native_gate_bot_tutorial_tables.lua): the reader, the hint rule, the step rule and its verbs, the hold rule.
Mocked: tests/mission_bot_harness.py, with a stand-in of the stock help text addon (helptext.lua's queue, its keys and
its close event) and of the stock menus (the call order and the rows, not the game)."""
import unittest

from mission_bot_harness import bot, calls


# The tutorials' mission names come from their MD: '<number>) ' .. ReadText(page, line); every other text is the base
# world's. The help queue, its keys and the menus behave as helptext.lua and the stock menus do for what the bot calls.
TUTORIAL_WORLD = r'''
      TEXTS={[30198]={[4]='Flight Basics'},[30195]={[1]='Map Basics'},[30190]={[5]='Missions',[1000]='Tutorial offer'},
             [30185]={[1]='Crew'},[30188]={[1]='Station Operations'},[30196]={[1]='Flight Modes'},
             [30192]={[1]='Deploying'},[30182]={[1]='Resupply'},[30193]={[1]='Spacesuit'},[30180]={[1]='Input'}}
      env.ReadText=function(page,line)
        local texts=TEXTS[page]
        if texts and texts[line] then
          return texts[line]
        end
        return 'Deliver...'
      end
      env.AddUITriggeredEvent=function(screen,control,value)
        if type(value)=='table' then
          note('ui:'..screen..'/'..tostring(control)..(value.macro and ':'..value.macro or ''))
          return
        end
        note('ui:'..screen..'/'..tostring(control)..'/'..tostring(value))
      end
      -- helptext.lua's queue: one page {text, textid, duration, allowclose} or pages {texts, textids}
      QUEUE={version=2}
      env.__CORE_HELPTEXT_QUEUE=QUEUE
      HELP={page=1,live=true}
      function hint_pages(ids)
        local texts={}
        for index,id in ipairs(ids) do
          texts[index]='text '..id
        end
        return {texts=texts,textids=ids,allowclose=false}
      end
      function hint_page(id,duration,closable)
        return {text='text '..id,textid=id,duration=duration or 0,allowclose=closable and true or false}
      end
      function show(entry)
        QUEUE[#QUEUE+1]=entry
      end
      local function help_close(reason)
        local item=QUEUE[1]
        env.AddUITriggeredEvent('hintclosed',item.textid or item.textids[1],reason)
        table.remove(QUEUE,1)
        HELP.page=1
      end
      env.CallHotkeyScripts=function(action)
        note('hotkey:'..action)
        local item=QUEUE[1]
        if not HELP.live or not item then
          return
        end
        if action=='INPUT_ACTION_ADDON_HELPTEXT_RIGHT' and item.texts then
          if HELP.page<#item.texts then
            HELP.page=HELP.page+1
          else
            help_close('finished')
          end
        elseif action=='INPUT_ACTION_ADDON_HELPTEXT_CLOSE' then
          help_close('playerclosed')
        end
      end
      env.CallEventScripts=function(name,argument)
        note('scripts:'..name..':'..tostring(argument))
        if name=='clearhelptext' and argument=='current' then
          table.remove(QUEUE,1)
        end
      end
      -- the stock menus (the Menus list by name) and the calls that open and close them
      MENUS={}
      local function stock(name)
        local menu={name=name,shown=false}
        MENUS[name]=menu
        return menu
      end
      local map=stock('MapMenu')
      map.buttonToggleObjectList=function(tab)
        note('map_tab:'..tostring(tab))
      end
      map.buttonInfoSubMode=function(mode,column,side)
        note('map_info:'..tostring(mode)..':'..tostring(side))
      end
      map.onRenderTargetSelect=function()
        note('map_click')
      end
      local docked=stock('DockedMenu')
      docked.dropdownMode=function(_,id)
        note('docked_mode:'..id)
        C.StartPlayerActivity(id)
      end
      docked.dropdownDeploy=function(_,id)
        note('docked_deploy:'..id)
      end
      local info=stock('PlayerInfoMenu')
      info.buttonTogglePlayerInfo=function(mode)
        note('playerinfo:'..mode)
      end
      stock('InteractMenu')
      stock('StationOverviewMenu')
      stock('OptionsMenu')
      tools.menu=function(name)
        return MENUS[name]
      end
      env.OpenMenu=function(name,param,argument)
        local parts={}
        for index=1,3 do
          if param[index]~=nil then
            parts[#parts+1]=tostring(param[index])
          end
        end
        note('open:'..name..':'..table.concat(parts,','))
        if MENUS[name] then
          MENUS[name].shown=true
        end
      end
      local function close(menu,how)
        note('close:'..menu.name..':'..how)
        menu.shown=false
      end
      -- helper.lua's openInteractMenu: Helper.interactMenuActive, then the interact menu's showInteractMenu makes its
      -- componentSlot; nothing on that path sets the menu's shown (only Helper's show callback of a menu does)
      local function interact(menu,param)
        note('interact:'..menu.name..':'..tostring(param.component))
        env.Helper.interactMenuActive=true
        MENUS.InteractMenu.componentSlot={}
      end
      env.Helper={closeMenu=close,openInteractMenu=interact}
      -- the objective reader's exports, the player's speed, activity and target, the notification's question
      C.GetActiveObjectiveType=function()
        return W.objtype
      end
      C.GetMissionIDDetails=function(m)
        return {activeBriefingStep=W.step or 0,numBriefingObjectives=6}
      end
      C.GetMissionObjectiveStep3=function(m,i)
        return {actiontext=nil}
      end
      C.StopPlayerActivity=function(activity)
        note('activity_stop:'..activity)
      end
      env.GetPlayerSpeed=function()
        return 0,0,W.speed or 0,false
      end
      env.GetPlayerActivity=function()
        return W.activity
      end
      env.GetPlayerTarget=function()
        if W.player_target then
          return make_id(W.player_target)
        end
        return nil
      end
      gate.md_media_question=function()
        return W.question or 0
      end
      gate.ui_replay_missile_hold=function(hold)
        if W.missile_refused then
          note('missile_refused:'..hold)
          return 0
        end
        note('missile:'..hold)
        return 1
      end
      env.RaisePlayerInteractionEvent=function(id)
        note('answer:'..id)
      end
      OFFERS={}
      missions.offers=function()
        return OFFERS
      end
'''

TUTORIAL_NAMES = {'flight': ' 2) Flight Basics', 'map': ' 8) Map Basics', 'map_missions': ' 4) Missions',
                  'crew': '12) Crew', 'modes': ' 3) Flight Modes', 'deploy': ' 5) Deploying', 'resupply': '17) Resupply',
                  'spacesuit': ' 7) Spacesuit', 'inputdev': ' 1) Input'}

# The interact menu's resupply ship: two resupply ships of the player's, 6002 in a fleet (it has a commander).
RESUPPLY_FLEET = r'''
      env.GetContainedObjectsByOwner=function(owner)
        return {make_id('6001'),make_id('6002')}
      end
      local base_data=env.GetComponentData
      env.GetComponentData=function(id,a,b)
        if a=='shiptype' then
          return W.resuppliers and 'resupplier' or 'fighter'
        end
        return base_data(id,a,b)
      end
      env.GetCommander=function(object)
        if ids[object]=='6002' then
          return make_id('555')
        end
        return nil
      end
      env.GetSubordinates=function(object)
        return {}
      end
'''

# Two Argon stations in the player's sector (4001 nearer than 4002).
SECTOR_STATIONS = r'''
      env.GetContainedObjectsByOwner=function(owner,sector)
        if owner=='argon' then
          return {make_id('4001'),make_id('4002')}
        end
        return {}
      end
      local base_class=C.IsComponentClass
      C.IsComponentClass=function(id,c)
        local n=tonumber(id)
        if n==4001 or n==4002 then
          return c=='station'
        end
        return base_class(id,c)
      end
      C.GetDistanceBetween=function(a,b)
        if tonumber(b)==4001 then
          return 4000.0
        end
        return 9000.0
      end
'''


def tutorial(name, extra='', **world):
    """The bot world with the tutorial `name` as the bot's mission (no target: an objective.custom, unless given)."""
    world.setdefault('target', 0)
    world.setdefault('subtype', 'tutorial')
    world.setdefault('maintype', 'tutorial')
    lua, g = bot(TUTORIAL_WORLD + extra, **world)
    lua.execute("MISSIONS[1].name=%r" % TUTORIAL_NAMES.get(name, name))
    return lua, g


def run(lua, *statements):
    """Lua statements of a test, one each."""
    for statement in statements:
        lua.execute(statement)


def readings(lua, first, last):
    """The rows of the readings first..last (ticks 10 apart), None where a reading said nothing new."""
    return [lua.eval('reading(%d)' % t) for t in range(first, last + 1, 10)]


class ReaderTests(unittest.TestCase):
    """The tutorial reader: which tutorial runs, the hint in front, the menus on screen."""

    def test_a_tutorial_is_known_by_its_number_and_title_and_named_in_the_row(self):
        lua, g = tutorial('flight', step=1)
        run(lua, "show(hint_pages({'2001','2003'}))", 'MENUS.MapMenu.shown=true')
        row = lua.eval('reading(10)')
        self.assertIn('tut=flight hint=2001/2 menus=MapMenu', row)

    def test_another_mission_or_only_the_number_is_no_tutorial(self):
        lua, g = tutorial('12) Station Operations')                 # crew's number, another title: not crew
        run(lua, "show(hint_pages({'992'}))")
        self.assertNotIn('tut=', lua.eval('reading(10)'))
        lua, g = bot(TUTORIAL_WORLD, target=0, subtype='patrol')   # a generic mission: nothing is paged
        run(lua, "show(hint_pages({'992'}))")
        readings(lua, 10, 40)
        self.assertEqual(calls(g, 'hotkey'), [])

    def test_a_tutorial_found_among_the_missions_while_the_bot_plays_its_helper_mission(self):
        lua, g = tutorial('Tutorial notification', step=3)
        run(lua, "MISSIONS[2]={id='901',name=' 4) Missions'}", 'show(hint_page(10036,0,false))')
        row = lua.eval('reading(10)')
        self.assertIn('tut=map_missions/helper hint=10036/1', row)
        self.assertNotIn('tutorial_map_missions_wait', row)        # the hold is for the tutorial's own objectives


class HintTests(unittest.TestCase):
    """Rule tutorial_hint: a hint that waits for a person is read, then paged with its own key, else closed by its
    own event."""

    def test_pages_are_read_then_paged_one_key_a_reading_until_the_box_closes(self):
        lua, g = tutorial('flight', step=1)
        run(lua, "show(hint_pages({'2001','2003'}))", "show(hint_pages({'2060','2061'}))")
        rows = readings(lua, 10, 40)
        self.assertIn('action=tutorial_hint_read_2001', rows[0])
        self.assertIn('action=tutorial_hint_key_2001_page_1/2', rows[2])
        self.assertEqual(calls(g, 'ui:hintclosed'), ['ui:hintclosed/2001/finished'])   # the box's own close
        self.assertIn('action=tutorial_hint_read_2060', lua.eval('reading(50)'))        # the next box is read first
        self.assertEqual(calls(g, 'hotkey'), ['hotkey:INPUT_ACTION_ADDON_HELPTEXT_RIGHT'] * 2)

    def test_one_page_with_a_close_and_no_timeout_is_closed_with_the_close_key(self):
        lua, g = tutorial('map', step=1)
        run(lua, 'show(hint_page(5250,0,true))')
        readings(lua, 10, 30)
        self.assertEqual(calls(g, 'hotkey'), ['hotkey:INPUT_ACTION_ADDON_HELPTEXT_CLOSE'])
        self.assertEqual(calls(g, 'ui:hintclosed'), ['ui:hintclosed/5250/playerclosed'])

    def test_a_hint_that_times_out_or_cannot_be_closed_is_left_alone(self):
        lua, g = tutorial('flight', step=4)
        run(lua, 'show(hint_page(2051,7,true))', 'show(hint_page(2010,0,false))')
        rows = readings(lua, 10, 40)
        self.assertIn('action=tutorial_flight_wait', rows[0])       # the hold rule: its timer, not the guidance
        self.assertEqual(calls(g, 'hotkey'), [])
        self.assertEqual(calls(g, 'toggle'), [])

    def test_a_box_its_key_does_not_close_is_closed_by_its_own_event_and_taken_off_the_screen(self):
        lua, g = tutorial('flight', step=1)
        run(lua, 'HELP.live=false', "show(hint_pages({'992'}))", "show(hint_pages({'2001','2003'}))")
        rows = readings(lua, 10, 60)                                 # read 2, 1 page and 2 more presses, the event
        self.assertEqual(len(calls(g, 'hotkey')), 3)
        self.assertIn('action=tutorial_hint_event_992_cleared', rows[5])
        self.assertEqual(calls(g, 'ui:hintclosed'), ['ui:hintclosed/992/finished'])
        self.assertEqual(calls(g, 'scripts'), ['scripts:clearhelptext:current'])
        self.assertIn('hint=2001/2', lua.eval('reading(70)'))       # the next box is in front

    def test_without_the_ui_dispatch_a_closed_box_stays_and_the_next_ones_are_closed_by_their_events(self):
        lua, g = tutorial('flight', step=1)
        run(lua, 'HELP.live=false', 'env.CallEventScripts=nil', "show(hint_pages({'992'}))",
            "show(hint_pages({'2001','2003'}))")
        readings(lua, 10, 60)
        self.assertIn('hint=2001/2', lua.eval('reading(70)'))       # 992 is noted as closed: 2001 is the one seen
        lua.eval('reading(80)')
        pressed = len(calls(g, 'hotkey'))
        rows = readings(lua, 90, 100)
        self.assertEqual(len(calls(g, 'hotkey')), pressed)           # a key would close the box on screen (992) again
        self.assertIn('action=tutorial_hint_event_2001_left', rows[0])

    def test_a_hint_the_options_menu_hides_is_not_paged(self):
        lua, g = tutorial('flight', step=1)
        run(lua, "show(hint_pages({'992'}))", 'MENUS.OptionsMenu.shown=true')
        readings(lua, 10, 40)
        self.assertEqual(calls(g, 'hotkey'), [])


class FlightTests(unittest.TestCase):
    """The flight tutorial's steps: speed, boost, the ship menu, a satellite targeted, shot and its drops collected."""

    def test_speed_taps_accelerate_until_the_ship_is_fast_enough(self):
        lua, g = tutorial('flight', step=2, speed=20.0)
        self.assertIn('action=tutorial_flight_speed_speed_20_accelerate', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        lua.eval('reading(16)')                                      # the tap is let go after the module's tap ticks
        g.W.speed = 65.0
        self.assertIn('speed_65_reached', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'key'), ['key:13:1', 'key:13:0'])

    def test_boost_slows_down_first_then_holds_the_boost_key(self):
        lua, g = tutorial('flight', step=3, speed=70.0)
        self.assertIn('boost_1/2_stop_key', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'key'), ['key:123:0'])             # the stop action (0x7b)
        g.W.speed = 5.0
        lua.eval('reading(20)')
        self.assertIn('boost_2/2_boost', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'key')[-1], 'key:17:1')
        lua.eval('reading(59)')
        self.assertEqual(calls(g, 'key')[-1], 'key:17:1')            # held for M.BOT_TUTORIAL_HOLD ticks
        lua.eval('reading(60)')
        self.assertEqual(calls(g, 'key')[-1], 'key:17:0')

    def test_the_ship_menu_is_opened_then_closed_and_the_step_rests_when_the_tutorial_moved(self):
        lua, g = tutorial('flight', step=5)
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'open'), ['open:DockedMenu:0,0'])
        lua.eval('reading(20)')                                      # shown: the open finished
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'close'), ['close:DockedMenu:close'])
        lua.eval('reading(40)')
        g.W.text = 'Target a satellite'                              # the tutorial moved on
        readings(lua, 50, 80)
        self.assertEqual(calls(g, 'open'), ['open:DockedMenu:0,0'])

    def test_a_satellite_is_targeted_and_approached_then_shot_then_its_drop_collected(self):
        lua, g = tutorial('flight', step=5, target=777, class_='satellite', dist=3000.0)
        run(lua, "W.class='satellite'")
        self.assertIn('satellite_approach_777_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        g.W.dist = 900.0
        self.assertIn('satellite_approach_777_close_in_taps=1', lua.eval('reading(20)'))
        g.W.step = 6
        g.W.objtype = 'destroy'
        self.assertIn('fire_approach_777', lua.eval('reading(30)'))
        self.assertIn('aim:2:1', calls(g, 'aim'))
        run(lua, "W.objtype='collect'", "W.class='collectable'", 'W.target=778')
        g.W.dist = 1200.0
        self.assertIn('collect_778_magnet', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'autopilot')[-1], 'autopilot:778')
        self.assertEqual(calls(g, 'key')[-1], 'key:80:1')            # the loot magnet (0x50)
        self.assertEqual(calls(g, 'aim')[-1], 'aim:0:0')

    def test_without_permanent_mouse_steering_the_row_says_what_is_missing(self):
        lua, g = tutorial('flight', step=1)
        run(lua, 'show(hint_page(2005,0,false))')
        self.assertIn('action=tutorial_flight_steering_wait_mouse_steering_toggle', lua.eval('reading(10)'))


class MapTests(unittest.TestCase):
    """The map tutorial: the map opened after it was asked for, the selection cleared, a context menu, a target."""

    def test_a_map_open_before_the_hint_is_closed_and_opened_again(self):
        lua, g = tutorial('map', step=1)
        run(lua, 'show(hint_page(5001,0,false))', 'MENUS.MapMenu.shown=true')
        self.assertIn('open_map_reopen_close_MapMenu', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'open'), ['open:MapMenu:0,0,true'])
        self.assertIn('open_map_open_MapMenu_shown', lua.eval('reading(30)'))
        self.assertEqual(len(calls(g, 'close')), 1)

    def test_the_selection_click_is_tried_then_the_event_that_click_raises(self):
        lua, g = tutorial('map', step=2)
        run(lua, 'show(hint_page(5232,0,false))', 'MENUS.MapMenu.shown=true')
        rows = readings(lua, 10, 70)
        self.assertIn('clear_selection_way=1_call_MapMenu.onRenderTargetSelect', rows[0])
        self.assertEqual(calls(g, 'map_click')[0], 'map_click')
        self.assertTrue(any(row and 'clear_selection_way=2_event_MapMenu/selection_reset' in row for row in rows))
        self.assertIn('ui:MapMenu/selection_reset/nil', calls(g, 'ui:MapMenu'))

    def test_the_selection_click_is_not_made_in_another_map_mode(self):
        lua, g = tutorial('map', step=2)
        run(lua, 'show(hint_page(5232,0,false))', 'MENUS.MapMenu.shown=true',
            "MENUS.MapMenu.mode='selectbuildlocation'")
        self.assertIn('clear_selection_way=1_call_MapMenu.onRenderTargetSelect_mode_selectbuildlocation',
                      lua.eval('reading(10)'))
        self.assertIn('clear_selection_way=2_event_MapMenu/selection_reset', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'map_click'), [])

    def test_the_context_menu_is_the_interact_menu_on_the_players_ship(self):
        lua, g = tutorial('map', step=2)
        run(lua, 'show(hint_page(5233,0,false))', 'MENUS.MapMenu.shown=true')
        self.assertIn('context_menu_interact_own_555', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'interact'), ['interact:MapMenu:555ULL'])

    def test_another_object_of_the_sector_becomes_the_target(self):
        lua, g = tutorial('map', SECTOR_STATIONS, step=3, player_target='4001')
        run(lua, 'show(hint_page(5320,0,false))', 'MENUS.MapMenu.shown=true')
        self.assertIn('set_target_target_4002', lua.eval('reading(10)'))   # the nearer one is the current target
        self.assertEqual(calls(g, 'target'), ['target:4002ULL'])


class MenuStepTests(unittest.TestCase):
    """Menus of other tutorials: the map's sidebar and info tabs, the ship menu's modes and deploy list, player info."""

    def test_crew_opens_property_owned_and_the_crew_tab_by_their_handlers(self):
        lua, g = tutorial('crew', step=1)
        run(lua, 'show(hint_page(6010,0,false))', 'MENUS.MapMenu.shown=true')
        self.assertIn('property_call_MapMenu.buttonToggleObjectList_propertyowned', lua.eval('reading(10)'))
        run(lua, 'QUEUE[1]=hint_page(17141,8,false)')                  # a hint that times out asks as well
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'map_'), ['map_tab:propertyowned', 'map_info:objectcrew:left'])

    def test_a_menu_that_is_not_on_screen_is_not_clicked(self):
        lua, g = tutorial('crew', step=1)
        run(lua, 'show(hint_page(6010,0,false))')
        self.assertIn('property_call_MapMenu_not_shown', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'map_'), [])

    def test_a_handler_that_fails_says_so_and_is_tried_again(self):
        lua, g = tutorial('crew', step=1)
        run(lua, 'show(hint_page(6010,0,false))', 'MENUS.MapMenu.shown=true',
            "MENUS.MapMenu.buttonToggleObjectList=function(tab) note('map_tab_failed');error('no sidebar') end")
        self.assertIn('property_call_MapMenu.buttonToggleObjectList_propertyowned_failed', lua.eval('reading(10)'))
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'map_tab'), ['map_tab_failed', 'map_tab_failed'])   # not finished: called again

    def test_modes_scan_mode_from_the_ship_menu_goes_on_after_the_hint_went(self):
        lua, g = tutorial('modes', step=1)
        run(lua, 'show(hint_page(4010,0,false))')
        lua.eval('reading(10)')
        run(lua, 'table.remove(QUEUE,1)', "show(hint_pages({'4011','4013'}))")   # the open took the hint away
        readings(lua, 20, 50)                                         # the new box is read and paged first
        lua.eval('reading(60)')
        run(lua, "W.activity='scan'")
        readings(lua, 70, 80)
        self.assertEqual(calls(g, 'open'), ['open:DockedMenu:0,0'])
        self.assertEqual(calls(g, 'docked_mode'), ['docked_mode:scan'])
        self.assertEqual(calls(g, 'activity'), ['activity:scan'])
        self.assertEqual(calls(g, 'close'), ['close:DockedMenu:close'])

    def test_modes_long_range_scan_is_sent_by_the_trigger_held_one_reading(self):
        lua, g = tutorial('modes', step=2, activity='scan_longrange')
        self.assertIn('lrs_scan_1/3_wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'missile'), [])
        self.assertIn('lrs_scan_2/3_missile_hold', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'missile'), ['missile:1'])
        # let go at the very next reading: the hold lasts one reading (60 ticks in the sweep, about 2 s; over 3 s fails)
        self.assertIn('lrs_scan_3/3_missile_release_held=10', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'missile'), ['missile:1', 'missile:0'])

    def test_modes_a_trigger_the_gate_refuses_is_not_counted_as_held(self):
        lua, g = tutorial('modes', step=2, activity='scan_longrange', missile_refused=True)
        lua.eval('reading(10)')
        self.assertIn('lrs_scan_2/3_missile_refused', lua.eval('reading(20)'))
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'missile'), ['missile_refused:1', 'missile_refused:1'])   # the same entry again

    def test_modes_the_signal_leak_search_is_left_to_the_other_rules(self):
        lua, g = tutorial('modes', step=1, objtype='find', activity='scan')
        self.assertIn('scan_near_activity_scan_on', lua.eval('reading(10)'))
        row = lua.eval('reading(20)')                                 # scan_near rests: no hold for 'find'
        self.assertNotIn('tutorial_modes_wait', row)
        # the find of an area is rule search's (native_gate_bot_search.lua, 95, the backlog's search, which lists
        # tutorial_modes), no longer the built-in place rule's: it flies the guidance first
        self.assertIn('action=search_no_position_guidance_autopilot', row)

    def test_modes_travel_mode_stays_on_four_readings_then_goes_off(self):
        lua, g = tutorial('modes', step=3)
        run(lua, 'show(hint_page(4301,0,false))')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'activity'), ['activity:travel'])
        run(lua, "W.activity='travel'", 'table.remove(QUEUE,1)')
        readings(lua, 20, 70)
        self.assertEqual(calls(g, 'activity_stop'), ['activity_stop:travel'])

    def test_deploy_stops_stocks_and_drops_a_satellite_from_the_menus_list(self):
        lua, g = tutorial('deploy', step=1, speed=0.0)
        run(lua, 'show(hint_page(8100,0,false))', 'MENUS.DockedMenu.shown=true')
        readings(lua, 10, 40)
        self.assertEqual(calls(g, 'ui:X4LAN_UiReplay/Stock'), ['ui:X4LAN_UiReplay/Stock:eq_arg_satellite_01_macro'])
        self.assertEqual(calls(g, 'docked_deploy'), ['docked_deploy:satellite:eq_arg_satellite_01_macro'])

    def test_deploy_opens_the_satellites_interact_menu_from_the_map_and_deactivates_it(self):
        extra = r'''
      MENUS.InteractMenu.buttonPerformPlayerAction=function(id,kind)
        note('perform:'..id..':'..kind)
      end
      C.GetNumCompSlotPlayerActions=function(slot)
        return 2
      end
      C.GetCompSlotPlayerActions=function(actions,count,slot)
        actions[0].id=3
        actions[0].type='info'
        actions[0].ispossible=true
        actions[1].id=7
        actions[1].type='detach'
        actions[1].ispossible=true
        return 2
      end
'''
        lua, g = tutorial('deploy', extra, step=2, target=777, class_='satellite', dist=60.0)
        run(lua, "W.class='satellite'", 'show(hint_page(8221,0,false))')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'open'), ['open:MapMenu:0,0,true'])
        self.assertIn('interact_1/2_open_MapMenu_shown', lua.eval('reading(20)'))   # one entry a reading
        self.assertIn('interact_2/2_interact_target_777', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'interact'), ['interact:MapMenu:777ULL'])
        run(lua, 'QUEUE[1]=hint_page(8230,0,false)')
        row = lua.eval('reading(40)')
        self.assertFalse(lua.eval('MENUS.InteractMenu.shown'))       # opened from the map: never shown
        self.assertIn('menus=MapMenu,InteractMenu', row)
        self.assertIn('deactivate_perform_detach_7', row)
        self.assertEqual(calls(g, 'perform'), ['perform:7:detach'])

    def test_deploy_perform_waits_while_the_interact_menu_is_not_open(self):
        extra = r'''
      MENUS.InteractMenu.buttonPerformPlayerAction=function(id,kind)
        note('perform:'..id..':'..kind)
      end
'''
        lua, g = tutorial('deploy', extra, step=2, target=777, class_='satellite', dist=60.0)
        run(lua, "W.class='satellite'", 'show(hint_page(8230,0,false))',
            'MENUS.InteractMenu.componentSlot={}')                    # a slot left over, the helper says closed
        self.assertIn('deactivate_perform_no_menu', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'perform'), [])

    def test_deploy_a_satellite_that_is_far_is_flown_to_before_it_is_targeted(self):
        lua, g = tutorial('deploy', step=2, target=777, class_='satellite', dist=900.0, speed=40.0)
        run(lua, "W.class='satellite'")
        self.assertIn('target_satellite_target_near_900_autopilot', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot:777'])
        g.W.dist = 300.0                                              # the autopilot ended outside 100 m
        run(lua, 'AP=false')
        self.assertIn('target_satellite_target_near_300_coast', lua.eval('reading(20)'))
        g.W.speed = 5.0
        self.assertIn('target_satellite_target_near_300_creep', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'key'), ['key:13:1'])
        g.W.dist = 60.0
        g.W.speed = 30.0
        self.assertIn('target_satellite_target_near_60_stop_key', lua.eval('reading(40)'))
        self.assertEqual(calls(g, 'target'), [])
        g.W.speed = 2.0                                               # under 100 m since the reading before: targeted
        self.assertIn('target_satellite_target_777', lua.eval('reading(50)'))
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])

    def test_deploy_a_satellite_targeted_too_early_is_cleared_and_targeted_again(self):
        lua, g = tutorial('deploy', step=2, target=777, class_='satellite', dist=50.0, player_target='777')
        run(lua, "W.class='satellite'", "env.RemoveSofttarget=function() note('untarget') W.player_target=nil end",
            'local set=C.SetSofttarget '
            'C.SetSofttarget=function(id,c) W.player_target=tostring(tonumber(id)) return set(id,c) end')
        self.assertIn('target_satellite_target_near_50', lua.eval('reading(10)'))   # near: the tutorial sees it first
        self.assertEqual(calls(g, 'target'), [])
        self.assertIn('target_satellite_target_777_set', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'untarget'), [])                    # the first try takes the target as it is
        rows = readings(lua, 30, 90)                                  # rests, then runs again: cleared, then set
        self.assertTrue(any(row and 'target_satellite_target_777_cleared' in row for row in rows))
        self.assertEqual(calls(g, 'untarget'), ['untarget'])
        self.assertEqual(calls(g, 'target'), ['target:777ULL'])

    def test_resupply_opens_the_interact_menu_on_the_fleets_resupplier_and_player_information(self):
        lua, g = tutorial('resupply', RESUPPLY_FLEET, step=1, resuppliers=True)
        run(lua, 'show(hint_page(19030,0,false))', 'MENUS.MapMenu.shown=true')
        self.assertIn('resupplier_menu_interact_resupplier_6002', lua.eval('reading(10)'))   # the one in a fleet
        run(lua, 'QUEUE[1]=hint_page(19110,7,false)')
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'close'), ['close:MapMenu:close'])   # the map's tab switched for another one
        lua.eval('reading(30)')
        self.assertEqual(calls(g, 'open'), ['open:PlayerInfoMenu:0,0'])
        run(lua, 'QUEUE[1]=hint_page(19112,7,false)')
        lua.eval('reading(40)')
        self.assertEqual(calls(g, 'playerinfo'), ['playerinfo:globalorders'])

    def test_resupply_without_a_fleet_resupplier_opens_nothing(self):
        lua, g = tutorial('resupply', RESUPPLY_FLEET, step=1, resuppliers=False)
        run(lua, 'show(hint_page(19030,0,false))', 'MENUS.MapMenu.shown=true')
        self.assertIn('resupplier_menu_interact_no_resupplier', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'interact'), [])


class MissionsTutorialTests(unittest.TestCase):
    """The missions tutorial: the call answered, the map's tabs, the offer accepted, the abort click's event."""

    def test_the_call_on_the_target_monitor_is_answered(self):
        # the call is answered by the talk driver (native_gate_bot_talk.lua, talk_answer 40, the backlog's answer_call),
        # once; the table's own 'call' step stands in only without that file, so the call is not answered twice
        lua, g = tutorial('map_missions', step=1, question=41)
        self.assertIn('action=call_answer_id=41_try=1', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'answer'), ['answer:41'])
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'answer'), ['answer:41'])

    def test_the_tutorials_offer_is_accepted_as_the_maps_accept_does(self):
        lua, g = tutorial('map_missions', step=1)
        run(lua, 'show(hint_page(10221,0,false))',
            "OFFERS[1]={id='51',name='Other offer',actor=make_id('70')}",
            "OFFERS[2]={id='52',name='Tutorial offer',actor=make_id('71')}")
        self.assertIn('accept_accept_52', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'signal'), ['signal:accept'])

    def test_the_accepted_missions_satellites_are_shot_while_the_bot_plays_the_tutorial(self):
        extra = r'''
      local base_target=C.GetMissionIDObjectiveTarget
      C.GetMissionIDObjectiveTarget=function(m,i)
        if tonumber(m)==902 then
          return 8001ULL
        end
        return base_target(m,i)
      end
'''
        lua, g = tutorial('map_missions', extra, step=1, dist=1500.0)
        run(lua, "MISSIONS[2]={id='902',name='Tutorial offer'}", 'MENUS.MapMenu.shown=true')
        self.assertNotIn('fire_at', lua.eval('reading(10)'))          # not while the map is open
        run(lua, 'MENUS.MapMenu.shown=false')
        self.assertIn('satellites_fire_at_approach_8001_close_in_taps=1_fire', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'target'), ['target:8001ULL'])
        self.assertIn('aim:2:1', calls(g, 'aim'))

    def test_the_abort_click_is_its_event_and_the_map_closes_when_asked(self):
        lua, g = tutorial('map_missions', step=1)
        run(lua, 'show(hint_page(10141,0,false))', 'MENUS.MapMenu.shown=true')
        lua.eval('reading(10)')
        run(lua, 'QUEUE[1]=hint_page(10300,0,false)')
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'ui:MapMenu'), ['ui:MapMenu/missionabort/nil'])
        self.assertEqual(calls(g, 'close'), ['close:MapMenu:close'])


class StepEngineTests(unittest.TestCase):
    """The step rule's feedback, the hold rule, and what the rules leave to the others."""

    def test_a_finished_step_the_tutorial_did_not_move_past_runs_again(self):
        lua, g = tutorial('crew', step=1)
        run(lua, 'show(hint_page(6010,0,false))', 'MENUS.MapMenu.shown=true')
        readings(lua, 10, 50)                                         # a call, a rest of 3 readings, the next call
        self.assertEqual(calls(g, 'map_tab'), ['map_tab:propertyowned', 'map_tab:propertyowned'])

    def test_a_step_whose_hint_comes_back_later_starts_afresh(self):
        lua, g = tutorial('crew', step=1)
        run(lua, 'show(hint_page(5001,0,false))')
        lua.eval('reading(10)')                                       # opened
        run(lua, 'table.remove(QUEUE,1)')
        lua.eval('reading(20)')                                       # no step holds: the episode is over
        run(lua, 'show(hint_page(5001,0,false))')                     # step 3 asks for the map again; it is open still
        self.assertIn('open_map_reopen_close_MapMenu', lua.eval('reading(30)'))

    def test_hold_waits_on_a_tutorials_own_objective_without_a_target(self):
        lua, g = tutorial('flight', step=4)
        run(lua, 'AP=true')
        self.assertIn('action=tutorial_flight_wait', lua.eval('reading(10)'))
        self.assertEqual(calls(g, 'autopilot'), ['autopilot_stop'])
        self.assertEqual(calls(g, 'toggle'), [])

    def test_a_tutorial_without_hold_and_steps_is_left_to_the_other_rules(self):
        lua, g = tutorial('spacesuit', step=2)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))

    def test_inputdev_says_why_it_is_not_driven(self):
        lua, g = tutorial('inputdev', step=1)
        self.assertIn('options_wait_options_menu_and_remap_need_a_person', lua.eval('reading(10)'))

    def test_objective_steps_of_a_tutorial_are_not_taken_for_its_helper_mission(self):
        lua, g = tutorial('Tutorial notification', step=2, speed=10.0)
        run(lua, "MISSIONS[2]={id='901',name=' 2) Flight Basics'}")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'key'), [])                         # flight's speed step is its own objective's

    def test_the_modules_tap_still_keeps_its_release_tick_in_key_until(self):
        # the boost and the magnet are held by the module's ctx.tap(id, ticks) since the behaviours were merged (the
        # stopgap here moved the module's key_until itself): a plain tap ends after M.BOT_TAP ticks, a held one after
        # its ticks, both by the module's own release tick
        lua, g = tutorial('flight', step=4)
        run(lua, "X4LAN_MISSION_BOT.rule{name='tutorial_test_tap',order=1,when=function(ctx) return true end,"
                 "act=function(ctx) ctx.tap(17) KEY_UNTIL=ctx.state.key_until KEY_TICK=ctx.tick "
                 "ctx.tap(17,40) HELD_UNTIL=ctx.state.key_until return 'tapped' end}")
        lua.eval('reading(10)')
        self.assertEqual(lua.eval('KEY_UNTIL'), lua.eval('KEY_TICK') + lua.eval('X4LAN_MISSION_BOT.BOT_TAP'))
        self.assertEqual(lua.eval('HELD_UNTIL'), lua.eval('KEY_TICK') + 40)

    def test_a_table_with_an_unknown_verb_or_two_steps_of_one_name_is_refused(self):
        lua, g = tutorial('flight')
        with self.assertRaises(Exception):
            run(lua, "X4LAN_MISSION_BOT.tutorial{name='zz',number=30,title={1,1},steps={{name='a',verb='jump'}}}")
        with self.assertRaises(Exception):
            run(lua, "X4LAN_MISSION_BOT.tutorial{name='zz',number=30,title={1,1},"
                     "steps={{name='a',verb='wait'},{name='a',verb='wait'}}}")


if __name__ == '__main__':
    unittest.main()
