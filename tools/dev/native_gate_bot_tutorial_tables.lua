-- The step tables of the in-game tutorials (tools/dev/native_gate_bot_tutorial.lua: the verbs, the conditions, the
-- feedback). Read from each tutorial's MD (base/md/tutorial_<name>.xml) and its checked playbook (.local/mission-sweep/
-- playbooks/tutorial_tutorial_<name>.json): the hint that asks for a step (its first text id), the briefing step and
-- objective, the UI event the MD waits for. Every hint that waits for a person (pages, or a close without a timeout) is
-- the rule tutorial_hint's in every tutorial below, so a table names only what a hint asks a person to do.
-- Each table's mission is named '<number>) ' .. ReadText(title) by its MD ($MissionName in Trigger).
-- Not tabled: stations_operations (12, like crew: not automatable, the sweep leaves it out).
local M=X4LAN_MISSION_BOT

local MAP_PARAM={0,0,true}           -- the top level tab's parameter of MapMenu (helper.lua Helper.topLevelMenus)
local TAB_PARAM={0,0}                -- of DockedMenu (Ship Interactions) and PlayerInfoMenu
local SATELLITE='eq_arg_satellite_01_macro'
local SATELLITE_NEAR=100             -- metres: deploy's NearSatDetect (player.entity.distanceto lt 100, every 1 s)

-- The map's left sidebar, as a click on its button runs it (menu_map.lua buttonToggleObjectList raises
-- MapMenu/<tab> with 'on' or 'off' itself).
local function sidebar(name,hint,tab)
 return {name=name,hint=hint,verb='call',menu='MapMenu',fn='buttonToggleObjectList',args={tab,n=1}}
end
-- A tab of the map's info panel (menu_map.lua buttonInfoSubMode(mode, column, 'left') raises MapMenu/<mode>).
local function info_tab(name,hint,mode)
 return {name=name,hint=hint,verb='call',menu='MapMenu',fn='buttonInfoSubMode',args={mode,1,'left',n=3}}
end
-- The map opened after the hint asked for it (a map that was open already is closed first: the MD hears its show).
local function open_map(name,hint)
 return {name=name,hint=hint,verb='open',menu='MapMenu',param=MAP_PARAM,fresh=true}
end

-- 1) Input devices: the options menu (settings, controls, profiles) and a key remapped there. Not driven: the remap
-- needs a key pressed while the options menu listens for one, and the options menu holds the game; the row says so.
M.tutorial{name='inputdev',number=1,title={30180,1},hold=true,steps={
 {name='options',verb='wait',why='options_menu_and_remap_need_a_person'},
}}

-- 2) Flight basics (signal list: steps 1 steering, beacons, bars; 2 speed; 3 boost; 4 shields; 5 ship menu, target;
-- 6 fire, collect).
M.tutorial{name='flight',number=2,title={30198,4},hold=true,steps={
 -- step 1 without permanent mouse steering: hint 2005 asks for its toggle key, a local key whose input id the gate does
 -- not name (with X4's option of persistent mouse steering on, the step skips); the beacons after it are the built-in
 -- approach's (the autopilot turns the nose onto each)
 {name='steering',hint=2005,verb='wait',why='mouse_steering_toggle'},
 -- step 2: forward at least 50 m/s (Tutorial_Speed_End_1: velocity.z)
 {name='speed',step=2,kind='place',verb='speed',min=60},
 -- step 3: slowed down, then the boost key (event_player_boost_started); its release ends Stop_Boost by itself
 {name='boost',step=3,kind='place',seq={{verb='stop'},{verb='boost'}}},
 -- step 5: the ship menu opened and closed (DockedMenu '' then menu_close)
 {name='ship_menu',step=5,kind='place',seq={{verb='open',menu='DockedMenu',param=TAB_PARAM},
  {verb='close',menu='DockedMenu'}}},
 -- step 5: a satellite as the target (player.target in $Beacons), then within 500 m of one (objective flyto)
 {name='satellite',step=5,kind='object',verb='approach'},
 -- step 6: the satellites shot (objective destroy, ownerless: no fight words, no enemy), then the drops collected
 {name='fire',step=6,objtype='destroy',verb='fire'},
 {name='collect',step=6,objtype='collect',verb='collect'},
}}

-- 3) Flight modes (steps 1 scan mode and a signal leak; 2 long range scan; 3 travel mode).
-- The signal leak search (objective find, no target) is left out of the hold: the signal leak capability's rule or the
-- place rule flies it.
M.tutorial{name='modes',number=3,title={30196,1},hold=true,hold_except={'find','scan'},steps={
 -- hint 4010: the ship menu, scan mode from its mode list (dropdownMode: StartPlayerActivity), the menu closed while
 -- scan mode is on (Tutorial_Scan_MenuClose looks at the activity at the close; only the first close counts)
 {name='scan_menu',hint=4010,sticky=true,seq={{verb='open',menu='DockedMenu',param=TAB_PARAM,fresh=true},
  {verb='call',menu='DockedMenu',fn='dropdownMode',args={false,'scan',n=2}},{verb='close',menu='DockedMenu'}}},
 -- near the station (objective find): scan mode on again (the autopilot's flight there may have ended it). The leak's
 -- decryption itself (within 350 m, looking at it) is the signal leak capability's, not this table's
 {name='scan_near',step=1,objtype='find',verb='activity',activity='scan'},
 -- hint 4200: long range scan mode; then, its hints read, one scan sent: the secondary trigger held from one reading
 -- to the next (60 ticks, about 2 s at 30 ticks a second) and let go; hint 4203/4205: held longer than 3 s the scan
 -- fails, so no wait between the hold and the release
 {name='lrs_mode',hint=4200,verb='activity',activity='scan_longrange'},
 {name='lrs_scan',step=2,activity='scan_longrange',seq={{verb='wait',readings=1},{verb='missile',hold=1},
  {verb='missile',hold=0}}},
 -- hint 4301: travel mode on; Tutorial_TravelDrive_Speeding passes within 4 s of it, so it is left on for 4 readings
 -- (8 s), then off again (leaving it earlier resets the step)
 {name='travel',hint=4301,sticky=true,seq={{verb='activity',activity='travel'},{verb='wait',readings=4},
  {verb='activity',activity='travel',off=true}}},
}}

-- 4) Missions (one step: a call to answer, the map's mission manager and offers, a mission accepted, the map closed, its
-- three satellites shot). The satellites are the objective of the accepted mission {30190,1000}, not of the tutorial's
-- own: they are shot whichever of the two the bot plays.
local MISSIONS_OFFER={30190,1000}
M.tutorial{name='map_missions',number=4,title={30190,5},hold=true,steps={
 -- a crew member's call on the target monitor with an interaction: answered as its key answers it. The call is the
 -- talk driver's (talk_answer, native_gate_bot_talk.lua, the backlog's answer_call) when it is loaded: it answers
 -- before this table (order 40) and knows whether the question is this player's; this step only stands in without it
 {name='call',test=function(ctx) return M.tutorial_question(ctx)~=0 and M.talk_answer_due==nil end,verb='answer'},
 open_map('open_map',{10021,5004}),
 sidebar('mission_tab',10036,'mission'),
 -- hint 10141 "abort the Tutorial Notification mission": the Abort button's own event (its click raises MapMenu/
 -- missionabort before anything else; the tutorial removes that mission itself). The button's handler acts on the
 -- mission picked in the list, which is a row click: the event stands in for the click
 {name='abort',hint=10141,verb='event',screen='MapMenu',control='missionabort'},
 sidebar('offers_tab',10200,'missionoffer'),
 -- hint 10221: the tutorial's offer {30190,1000} accepted as the map's Accept does
 {name='accept',hint=10221,verb='accept',title=MISSIONS_OFFER},
 -- hint 10300: the map closed before the last satellite is shot (the close's remove_help all would wipe the last tip)
 {name='close_map',hint=10300,verb='close',menu='MapMenu'},
 {name='satellites',hidden='MapMenu',test=function(ctx) return M.tutorial_mission_aim(ctx,MISSIONS_OFFER)~=nil end,
  verb='fire_at',title=MISSIONS_OFFER},
}}

-- 5) Deploying (step 1 the ship menu and a satellite dropped; step 2 near it, targeted, its interact menu).
M.tutorial{name='deploy',number=5,title={30192,1},hold=true,steps={
 {name='ship_menu',hint=8010,verb='open',menu='DockedMenu',param=TAB_PARAM,fresh=true},
 -- hint 8100: the ship stopped (the satellite is to stay within 100 m of it), satellites on board (the deployables
 -- cheat), one dropped from the menu's deploy list (dropdownDeploy: LaunchSatellite from the player's ship)
 {name='deploy',hint=8100,seq={{verb='stop'},{verb='stock',macro=SATELLITE},
  {verb='call',menu='DockedMenu',fn='dropdownDeploy',args={false,'satellite:'..SATELLITE,n=2},open=TAB_PARAM}}},
 {name='close_menu',hint=1010,verb='close',menu='DockedMenu'},
 -- hint 8221 "open the interact menu": in flight X4 opens it on the target with an interact menu ID of its own, which
 -- no Lua call makes; the map's right click on the satellite opens the same menu (InteractMenu '' is what the step
 -- hears)
 {name='interact',hint=8221,seq={{verb='open',menu='MapMenu',param=MAP_PARAM},{verb='interact',object='target'}}},
 -- hint 8230 "deactivate the satellite": its 'detach' row (PerformCompSlotPlayerAction, then InteractMenu/perform
 -- 'detach'). Unless presentation/ui/menus/ui_compslot.h lets that action's class through, the gate refuses the deactivation itself
 -- as it refuses a person's click on it; the tutorial hears the menu's event either way
 {name='deactivate',hint=8230,verb='perform',action='detach'},
 {name='close_map',hint=8240,verb='close',menu='MapMenu'},
 -- step 2: the satellite beside the ship as the target (event_player_changed_target while within 100 m of it, heard
 -- only once the tutorial saw the ship near it): the ship taken under 100 m first; on a retry a target already set is
 -- cleared and set again (a change made before the tutorial listened is lost)
 {name='target_satellite',step=2,kind='object',verb='target',within=SATELLITE_NEAR,refresh=true},
}}

-- 6) Platform (crafting, walking on a station): no UI step of its own beyond its hints.
M.tutorial{name='platform',number=6,title={30197,1},steps={}}

-- 7) Spacesuit (out of the ship, its tools, back in): the suit's flight is the spacesuit capability's; its tips 7100 and
-- 7111 are the hint rule's.
M.tutorial{name='spacesuit',number=7,title={30193,1},steps={}}

-- 8) The map (steps 1 open it; 2 clear the selection, a context menu; 3 a target).
M.tutorial{name='map',number=8,title={30195,1},hold=true,steps={
 open_map('open_map',{5001,5004}),
 -- hint 5232 "select empty space": a left click on the map (its handler picks what is under the cursor: empty space
 -- resets the selection), else the event that click raises (MapMenu/selection_reset). The click runs only in the
 -- map's default mode: in another one it does that mode's work (a build plot reserved, an order's parameter), so the
 -- event is taken at once
 {name='clear_selection',hint={5232,5235},ways={
  {verb='call',menu='MapMenu',fn='onRenderTargetSelect',default_mode=true},
  {verb='event',screen='MapMenu',control='selection_reset'}}},
 -- hint 5233 "open a context menu": the interact menu on the player's ship, as the map's right click on it opens it
 {name='context_menu',hint=5233,verb='interact',object='own'},
 -- hint 5320 "make it the active target": another object of the sector as the target (any change counts)
 {name='set_target',hint={5320,5322},verb='target',other=true},
}}

-- 9) Advanced map (orders of a ship with its own pilot): the map and Property Owned; selecting that ship in the list is a
-- row click (no handler without the row), so the table stops there.
M.tutorial{name='map_advanced',number=9,title={30194,1},hold=true,steps={
 open_map('open_map',{5001,5004}),
 sidebar('property',6010,'propertyowned'),
 {name='select_ship',hint=6030,verb='wait',why='ship_row_click'},
}}

-- 10) Map trading, 11) building stations, 13) capturing ships, 14) boarding, 16) mining: their steps are those of their
-- own capabilities (a cargo ship, station building, claiming, boarding, mining); the hints are the hint rule's.
M.tutorial{name='map_trading',number=10,title={30191,1},steps={}}
M.tutorial{name='stations_building',number=11,title={30189,1},steps={}}
M.tutorial{name='captureship',number=13,title={30187,1},steps={}}
M.tutorial{name='boarding',number=14,title={30186,1},steps={}}
M.tutorial{name='mining',number=16,title={30184,1},steps={}}

-- 12) Crew (steps 1 a ship's info; 2 hire a crew member: the hire's own, a talk and the map's hire mode; 3 the crew tab).
M.tutorial{name='crew',number=12,title={30185,1},hold=true,steps={
 open_map('open_map',5001),
 -- hint 6010: Property Owned 'on' (a click on it while it is open closes it: 'off', then the next try opens it)
 sidebar('property',6010,'propertyowned'),
 -- hint 17005 (step 1) and 17003 (step 3): the info panel; with nothing selected it is the ship the player sits in
 -- (MapMenu/infomenu_open with that ship, MapMenu/info)
 sidebar('ship_info',{17005,17003},'info'),
 -- hint 17141: the crew tab of the info panel (MapMenu/crewinfomenu_open)
 info_tab('crew_tab',17141,'objectcrew'),
}}

-- 15) Shipyards: its gates are licences, blueprints, a wharf and its ship trader (capabilities of their own) and its
-- paged hints 18421 and 18500; the logical station overview's drones node is a click in that menu.
M.tutorial{name='stations_shipyard',number=15,title={30183,1},steps={}}

-- 17) Resupply (steps 1 the map and the context menu of the fleet's resupply ship; 2 Player Information's Global
-- Orders; 3 a ship's info and its Standing Orders). The fleet with a resupplier is a world setup.
M.tutorial{name='resupply',number=17,title={30182,1},hold=true,steps={
 open_map('open_map',{19020,19202}),
 -- hint 19030: the interact menu on the resupplier of the player's fleet (InteractMenu/id with it)
 {name='resupplier_menu',hint=19030,verb='interact',object='resupplier'},
 -- hint 19110: Player Information as its top level tab opens it
 {name='player_info',hint=19110,verb='open',menu='PlayerInfoMenu',param=TAB_PARAM,fresh=true},
 -- hint 19112: its Global Orders (menu_playerinfo.lua buttonTogglePlayerInfo raises PlayerInfoMenu/globalorders)
 {name='global_orders',hint=19112,verb='call',menu='PlayerInfoMenu',fn='buttonTogglePlayerInfo',
  args={'globalorders',n=1}},
 -- hint 19201: a ship's information (the info panel: the ship the player sits in), hint 19213: its Standing Orders
 sidebar('ship_info',{19201,19203},'info'),
 info_tab('standing_orders',19213,'standingorders'),
}}
