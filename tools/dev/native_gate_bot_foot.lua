-- On foot (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; rule 'foot', order 150): the errands a
-- person does on foot on a station, done the way a person does them.
--   talk  a person to meet face to face: one the stock UI offers no comm for (GetComponentData 'caninitiatecomm' is
--         false: MD's remote=false actors, the passengers of GM_Transport_Passengers, the guild contacts), one that
--         the comm way reached without moving the objective for M.FOOT_COMM_PATIENCE readings (rule npc's call, or
--         the talk driver's quick calls, M.talk_calls; the next way), or any person of the station the player is
--         docked at or walks on (not aboard a ship). Docked there, a person
--         who takes a comm call is called from the seat first (ctx.talk_to, the ship stays docked); the player gets up
--         only when that comm way did not move the objective. A talk-to objective that points at a station (the
--         person's office is a dynamic interior: X4 makes it at nearby attention) docks there and waits docked. Not in
--         a spacesuit (the suit's rules).
--   hack  a hack objective (objective type 'hack' or the type word hack: GM_HackPanel and its guild and plot
--         wrappers); its target is the room with the panel, or the station before its NPC slots are validated.
-- Phase after phase (one per reading; the walks tick by tick):
--   dock     docked at another station: undock (as rule undock); the autopilot to the errand's station while it is
--            far, then the docking flight (ctx.start_docking); docked there with a person who takes comm: the comm
--            call from the seat
--   getup    GET_UP (INPUT_ACTION_GET_UP 0x115, what the docked menu's Get Up sends), then M.FOOT_STAND_TICKS
--   out      backwards out of the ship's rear (FP_MOVE_BACKWARD for M.FOOT_BACK_TICKS: a docked small ship opens
--            onto the dock behind it, the station walk and hack tests)
--   reach    in the goal's room already (or within M.FOOT_SAME_ROOM metres of the person): on; else the transporter
--   find     the transporters around the player: MD TransporterFind (read only), whose answer reaches this client's
--            tools.transporters
--   pad      the walk onto the nearest one not tried yet (K.foot_walk, M.FOOT_PAD_DISTANCE)
--   travel   the transporter menu's "Travel to" (TransportPlayerToTarget, the call the menu's button makes) on the
--            goal's room: the room itself, a room of the same dynamic interior (its corridor holds the transporter,
--            its office the person or the panels), a room whose ID is near (an interior's rooms are made one after the
--            other), or the room's name; arrived when the player stands in that room, else the next pad. No way
--            there: the errand is given up (a person is not talked to, nor a panel hacked, from another room).
--   walk     up to the person (K.foot_walk to its place, M.FOOT_TALK_RANGE); not reached after M.FOOT_WALK_TRIES
--            walks: given up (no talk from a distance)
--   talk     StartConversationFromMenu('default', person), only next to the person: the interact menu's call (X4's
--            own walk-up talk is the camera pick, which the replay does not carry: W7 of
--            reports/LOCKSTEP-ON-FOOT-20261101.txt). The dialog's drivers are earlier rules (a talk driver runs before
--            this rule and answers first); this rule holds the reading meanwhile (so no later rule calls again) and
--            takes only the hand-in choice (a wanted ware's name, the stock Deliver list). A dialog whose options stay
--            the same for M.FOOT_DIALOG_PATIENCE readings ends (CancelConversation). A talk that ends with the
--            objective still on the person: once more.
--   hack     the Security Decryption System (the Security Slicer for the turrets' panel) by the BotGive cheat a
--            reading before, then the question's Yes (StartControlPanelHack) on the panel the objective names (its
--            text is the panel type's name: RML_Hack_Object), M.FOOT_HACK_TRIES times, else on the next hackable
--            panel of the room; one hack each M.BOT_TRY_READINGS readings that leave the progress where it was. Only
--            in the panel's room (or a room of its dynamic interior, where the transporter lands); a station whose
--            room is not named after M.FOOT_ROOM_WAIT readings: only the named panel of the room the player stands
--            in. A room-level shortcut the backlog accepted: the rule does not walk up to the panel and aim at it
--            (HackPanelAction asks the question within 4 m); it answers the question's Yes in the panel's room.
--            Progress that leaves the objective short of its maximum: the next panel.
--   home     the errand over and the mission elsewhere: the transporter back to the ship (its cockpit, else the
--            room the player stepped out into), the walk to where it stood up, then the seat: every slot turns on
--            the spot until X4's crosshair is on an action of its own ship that is not its airlock nor its
--            transporter, then clicks (as the room tests click the transporter booth; GET_UP does nothing on foot,
--            for player 1 as for players 2..N). No seat after M.FOOT_SEAT_TRIES looks: once more after the
--            transporter to the ship's cockpit, then a give-up row (foot_home_gave_up_seat).
-- Feedback: each phase has its tries; a way that does not get on is followed by the next (comm, then in person; a
-- pad, then the next; the panel named, then the others), and an errand that cannot be done is given up with a row
-- that says why (rule npc's comm answers again for a person). A hack errand given up starts again when the objective
-- names a new room or target on that station, or its progress moves. A moment without a target (between two
-- objectives) holds the errand for M.FOOT_NO_TARGET_READINGS readings before the way home.
-- Order 150: after the hunt (90) and the guidance flight (100), which answer places and never these objects; before
-- undock (200: docked at the person's station, whose target is the person, it undid the docking: live 23 Nov,
-- GM_Transport_Passengers 'undock_granted', then 'autopilot' to the person and 'talk nobody_left' by comm), approach
-- (300: the autopilot to a person 1.8 km inside the station), fight (400: a guild's intro is a fight mission with a
-- talk-to objective) and npc (600: the comm call). A talk driver that answers dialogs sits before this rule (order
-- below 150) and takes an open dialog first. The docking is the dock rule's (250, the backlog's dock_rule): while the
-- dock file's M.dock_due names the errand's station, or its M.dock_leaves says rule undock leaves another dock, this
-- rule stands aside (seated only). It asks no other rule's `when`; it reads those shared helpers.
-- Lockstep: every call here that changes the world is one the UI replay captures (rules run on their own client):
-- GET_UP, the walking keys and the view's axis through this client's record (gate.pilot_stock_inject; a slot 2..N's
-- walking ids are its replay ids), the click as this client's own input (gate.pilot_stock_local, as K.transporter_ui
-- clicks: X4's handler then calls PerformAction, which presentation/ui/menus/ui_compslot.h captures for slot 1's seat and turns
-- into a slot 2..N's sit-down), TransportPlayerToTarget and StartControlPanelHack (exports presentation/ui/menus/ui_compslot.h
-- claims: slot 1, and a slot 2..N while it walks), StartConversationFromMenu, SelectDialogOption, CancelConversation
-- (the conversation family), AddUITriggeredEvent for BotGive and TransporterFind (the events family; TransporterFind
-- only reads), UndockPlayerShip and StartAutoPilot (the dock and autopilot families, as rules undock and approach),
-- the docking flight's own calls. Everything else only reads.
-- The walks need every tick: they run where the docking flight runs (ctx.state.docker, which the module steps every
-- tick while the readings wait; their rows read 'MT_BOT dock foot ...'). A key a walk holds is the module's tap key
-- meanwhile (ctx.state.key), so the bot's stop() lets it go.
-- State (ctx.state): foot_errand (mission, kind, target, station, phase, tries ...), foot_out (the stand-up: ship,
-- station, the place it stood, the room it stepped out into), foot_drive (how the last walk ended), foot_comm (the
-- comm way's readings), foot_gave_up (people not reached), foot_flying (the station the autopilot flies to).
-- MP: on foot, the transporter and the rooms are proven for client 2 (the room tests of 21 Nov); a hacked panel is
-- each player's own memory (core op panel_look); dynamic interiors follow attention; the talk's conversation is the
-- walking player's (conversation owners).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

M.FOOT_ORDER=150
M.FOOT_KEY_GET_UP=0x115          -- INPUT_ACTION_GET_UP: up from the seat (on foot nothing, for every slot)
M.FOOT_KEY_BACK=27               -- FP_MOVE_BACKWARD
M.FOOT_KEY_TURN_RIGHT=29         -- FP_TURN_RIGHT (X4 turns 0.2333 rad a tick on foot)
M.FOOT_AXIS_PITCH=0xe            -- FP_PITCH, an axis: above 0 looks down
M.FOOT_CLICK=0x82                -- TARGETMOUSE_SELECT: a left click on foot
M.FOOT_STAND_TICKS=150           -- ticks after GET_UP before the first step (X4's own player's stand-up animation)
M.FOOT_BACK_TICKS=200            -- ticks of walking backwards out of a docked small ship (the hack and room tests)
M.FOOT_DOCK_TRIES=6              -- docking flights (each at most M.BOT_DOCK_LIMIT ticks)
M.FOOT_GETUP_TRIES=3
M.FOOT_OUT_TRIES=2
M.FOOT_FIND_TRIES=3              -- askings for the transporters around the player
M.FOOT_PAD_TRIES=3               -- transporters walked to
M.FOOT_TRAVEL_TRIES=2            -- "Travel to" that did not carry the player
M.FOOT_TRAVEL_READINGS=2         -- readings after "Travel to" before the room is checked
M.FOOT_WALK_TRIES=2              -- walks up to a person
M.FOOT_TALK_TRIES=2              -- talks with one person
M.FOOT_HACK_TRIES=2              -- hacks of the panel the objective names
M.FOOT_SEAT_TRIES=3
M.FOOT_SEAT_MENU_WAIT=5          -- readings after the interact menu's seat action before the next try
M.FOOT_ROOM_WAIT=5               -- readings for the room of the person or of the panel to be named
M.FOOT_COMM_PATIENCE=3           -- readings after rule npc's comm talk ended, the objective where it was
M.FOOT_DIALOG_PATIENCE=15        -- readings a dialog may stay the same (no driver moved it on) before it ends
M.FOOT_NO_TARGET_READINGS=3      -- readings without a target an errand under way is held (between two objectives)
M.FOOT_DIALOG_OPTIONS=6          -- a dialog's options (dialogmenu.lua: six buttons)
M.FOOT_PAD_DISTANCE=0.6          -- metres: on a transporter's pad
M.FOOT_PAD_REACHED=1.0           -- metres: a walk that ended this near is on the pad
M.FOOT_TALK_RANGE=2.5            -- metres: near enough to talk
M.FOOT_SAME_ROOM=25              -- metres: a person this near is walked to without a transporter
M.FOOT_SEAT_DISTANCE=0.6         -- metres: at the place the player stood up
M.FOOT_PAD_LIMIT=1200            -- ticks a walk onto a pad may take
M.FOOT_WALK_LIMIT=1800           -- ticks a walk to a person or back to the seat may take
M.FOOT_ROOM_ID_SPAN=60           -- an interior's rooms are made one after the other: IDs this near are one interior
M.FOOT_SEAT_STEP_TICKS=1         -- ticks of the turn key per step of the look for the seat
M.FOOT_SEAT_SETTLE=6             -- ticks the view takes to settle before the crosshair is read
M.FOOT_SEAT_STEPS=27             -- steps of one full turn (27 x 0.2333 rad)
M.FOOT_SEAT_TILT_PULSES=15       -- pitch pulses down after a full turn without the seat (about 12 degrees)
M.FOOT_SEAT_PULSE_GAP=2          -- ticks between two pulses (held longer, X4's view speeds up: K.UI_PULSE_GAP)
M.FOOT_SEAT_TURNS=4              -- full turns at most, each a little lower
M.FOOT_SEAT_CLICK_TICKS=2        -- ticks the click is held
M.FOOT_SEAT_LIMIT=2400           -- ticks the look for the seat may take
M.FOOT_DECRYPTION='inv_securitydecryptionsystem'   -- the hack's ware for every panel type but the turrets'
M.FOOT_SLICER='inv_securityslicer'                 -- the turrets' panel's ware
M.FOOT_TURRET_PANEL='hack_all_turrets'
M.FOOT_TALK_OBJECTIVES={talkto=true,pickup_person=true}   -- objective types whose station target hides a person
M.FOOT_DELIVER_PAGE=30135        -- the stock "Deliver..." choice of a hand-in (ReadText page, id)
M.FOOT_DELIVER_ID=120

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { UniverseID component; const char* connection; } UIComponentSlot;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'UIPosRot GetPositionalOffset(UniverseID positionalid, UniverseID spaceid);',
  'UniverseID GetPlayerID(void);',
  'bool IsComponentClass(UniverseID componentid, const char* classname);',
  'bool IsConversationActive(void);',
  'float GetDistanceBetween(UniverseID component1id, UniverseID component2id);',
  'void TransportPlayerToTarget(UIComponentSlot target);',
  'typedef struct { const char* type; const char* name; const char* desc; const char* hackeddesc; int64_t price; int32_t numrequiredwares; bool ishack; bool hacked; double hackduration; double hackexpiretime; } ControlPanelInfo;',
  'ControlPanelInfo GetControlPanelInfo(UIComponentSlot controlpanel);',
  'void StartControlPanelHack(UIComponentSlot target, const char* paneltypeid);',
  'typedef struct { uint32_t messageID; bool obstructed; } CrosshairMessage;',
  'CrosshairMessage GetCurrentCrosshairMessage();',
  'typedef struct { uint64_t poiID; UniverseID componentID; const char* messageType; const char* connectionName; bool isAssociative; bool isMissionTarget; bool isPriorityMissionTarget; bool showIndicator; bool hasAdditionalOffset; } MessageDetails3;',
  'MessageDetails3 GetMessageDetails3(const uint32_t messageid);',
  'typedef struct { uint32_t id; const char* text; const char* type; bool ispossible; bool istobedisplayed; } UIAction;',
  'uint32_t GetNumCompSlotPlayerActions(UIComponentSlot compslot);',
  'uint32_t GetCompSlotPlayerActions(UIAction* result, uint32_t resultlen, UIComponentSlot compslot);'}) do
 pcall(ffi.cdef,line)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Reads (they decide, they change nothing).

-- This client's slot (the probe's tools; 1 in a test world without one).
local function own_slot(ctx)
 return tonumber(ctx.tools.own_slot) or 1
end

-- A C function's answer; nil when it is missing (an older gate, a test world) or raises.
local function c_read(ctx,name,...)
 local arguments={...}
 local count=select('#',...)
 local ok,value=pcall(function()
  return ctx.C[name](unpack(arguments,1,count))
 end)
 if ok then
  return value
 end
 return nil
end

-- Text out of X4's const char* (or a test's string); '' for none.
local function text_of(value)
 if value==nil then
  return ''
 end
 if type(value)=='string' then
  return value
 end
 return ffi.string(value)
end

-- The digits of the context of that class above a component, '0' for none.
local function context_of(ctx,digits,class,include_self)
 if digits==nil or digits=='0' then
  return '0'
 end
 local context=c_read(ctx,'GetContextByClass',ctx.u64(digits),class,include_self and true or false)
 if context==nil then
  return '0'
 end
 return ctx.plain(context)
end

local function is_class(ctx,digits,class)
 return c_read(ctx,'IsComponentClass',ctx.u64(digits),class)==true
end

-- A component that GetComponentData answers for a key ('parent'), as digits; '0' for none.
local function data_id(ctx,digits,key)
 local ok,value=pcall(ctx.env.GetComponentData,ctx.lua_id(digits),key)
 if not ok or value==nil then
  return '0'
 end
 local converted,id=pcall(ctx.env.ConvertIDTo64Bit,value)
 if not converted or id==nil then
  return '0'
 end
 return ctx.plain(id)
end

local function player_digits(ctx)
 local player=c_read(ctx,'GetPlayerID')
 if player==nil then
  return '0'
 end
 return ctx.plain(player)
end

local function player_room(ctx)
 return context_of(ctx,player_digits(ctx),'room',false)
end

local function player_station(ctx)
 return context_of(ctx,player_digits(ctx),'station',false)
end

-- Whether this client's player is on foot: the gate's answer (X4's own player off its seat, a slot 2..N that walks);
-- without one, no ship to sit in and a station around the player.
local function is_walking(ctx)
 local gate=ctx.tools.gate
 if gate and type(gate.pilot_foot_walking)=='function' then
  local ok,answer=pcall(gate.pilot_foot_walking,own_slot(ctx))
  if ok and answer~=nil then
   return answer==1 or answer==true
  end
 end
 if ctx.has_ship then
  return false
 end
 return player_station(ctx)~='0'
end

-- The ship the player left (noted at its stand-up), else the slot's own ship as the gate knows it; '0' for none.
local function foot_ship(ctx)
 local out=ctx.state.foot_out
 if out and out.ship and out.ship~='0' then
  return out.ship
 end
 local gate=ctx.tools.gate
 if gate and type(gate.pilot_ship)=='function' then
  local ok,runtime=pcall(gate.pilot_ship,own_slot(ctx))
  if ok and type(runtime)=='number' then
   return string.format('%.0f',runtime)
  end
 end
 return '0'
end

local function in_own_ship(ctx,ship)
 return ship~='0' and context_of(ctx,player_digits(ctx),'ship',false)==ship
end

-- This client's walking player's place in the station's frame, in metres (the gate's read; nil while it does not
-- walk there).
local function player_place(ctx,station)
 local gate=ctx.tools.gate
 if not gate or type(gate.pilot_foot_place)~='function' then
  return nil
 end
 local ok,x,y,z=pcall(gate.pilot_foot_place,own_slot(ctx),tonumber(station))
 if not ok or type(x)~='number' then
  return nil
 end
 return {x=x,y=y,z=z}
end

-- A component's place in the station's frame (X4's GetPositionalOffset); nil when it cannot be read.
local function place_of(ctx,digits,station)
 local offset=c_read(ctx,'GetPositionalOffset',ctx.u64(digits),ctx.u64(station))
 if offset==nil then
  return nil
 end
 return {x=tonumber(offset.x),y=tonumber(offset.y),z=tonumber(offset.z)}
end

-- Metres between two places of one frame, on the floor (the walks steer by x and z).
local function flat_distance(first,second)
 local dx=second.x-first.x
 local dz=second.z-first.z
 return math.sqrt(dx*dx+dz*dz)
end

local function person_near(ctx,errand,metres)
 local me=player_place(ctx,errand.station)
 local person=place_of(ctx,errand.target,errand.station)
 if not me or not person then
  return false
 end
 return flat_distance(me,person)<=metres
end

-- Whether a conversation is open (X4's own answer; without it, whether the dialog shows an option).
local function conversation_open(ctx)
 local active=c_read(ctx,'IsConversationActive')
 if active~=nil then
  return active==true
 end
 local ok,text=pcall(ctx.env.GetDialogOption,1)
 return ok and text~=nil and tostring(text)~=''
end

-- Metres from the ship to the station in one sector; nil in another sector.
local function station_distance(ctx,station)
 local ok,ship_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(ctx.ship),'sectorid')
 local ok2,station_sector=pcall(ctx.env.GetComponentData,ctx.lua_id(station),'sectorid')
 if not ok or not ok2 or tostring(ship_sector)~=tostring(station_sector) then
  return nil
 end
 return c_read(ctx,'GetDistanceBetween',ctx.ship,ctx.u64(station))
end

local function docked_at(ctx,station)
 if not ctx.has_ship or not ctx.is_docked() then
  return false
 end
 if ctx.state.docked_at==station then
  return true
 end
 return context_of(ctx,ctx.plain(ctx.ship),'station',false)==station
end

-- The station's transporters around this client's walking player (MD TransporterFind's latest answer, in the station's
-- frame), without the own ship's (a small ship's cockpit keypad): {x, y, z, d, name}.
local function own_prefix(ship)
 local number=tonumber(ship)
 if not number or number==0 then
  return nil
 end
 return string.format('0x%x/',number)
end
local function transporter_pads(ctx,ship)
 local answers=ctx.tools.transporters or {}
 local all=answers[own_slot(ctx)] or {}
 local own=own_prefix(ship)
 local pads={}
 for _,pad in ipairs(all) do
  if not (own and tostring(pad.name):sub(1,#own)==own) then
   pads[#pads+1]=pad
  end
 end
 return pads
end

-- The connections of the own ship's transporters (its keypads), which the look for the seat passes by.
local function ship_keypads(ctx,ship)
 local answers=ctx.tools.transporters or {}
 local own=own_prefix(ship)
 local keypads={}
 for _,pad in ipairs(answers[own_slot(ctx)] or {}) do
  local name=tostring(pad.name)
  if own and name:sub(1,#own)==own then
   keypads[name:sub(#own+1)]=true
  end
 end
 return keypads
end

-- What the transporter offers from where the player stands (the probe's reader: GetValidTransporterTargets2 from the
-- floor's connection): {component, connection, name, class}.
local function transport_targets(ctx)
 if type(ctx.tools.transport_targets)~='function' then
  return {}
 end
 local ok,targets=pcall(ctx.tools.transport_targets)
 if not ok or type(targets)~='table' then
  return {}
 end
 return targets
end

-- The target for a room: the room itself, a room of the same dynamic interior (the room's parent is an interior's
-- navcontext: the TransporterMenu's own sorting), a room whose ID is within M.FOOT_ROOM_ID_SPAN, or the room's name.
local function target_for_room(ctx,targets,room)
 for _,target in ipairs(targets) do
  if ctx.plain(target.component)==room then
   return target,'room'
  end
 end
 local interior=data_id(ctx,room,'parent')
 if interior~='0' and is_class(ctx,interior,'navcontext') then
  for _,target in ipairs(targets) do
   if data_id(ctx,ctx.plain(target.component),'parent')==interior then
    return target,'interior'
   end
  end
 end
 local best=nil
 local best_span=M.FOOT_ROOM_ID_SPAN+1
 for _,target in ipairs(targets) do
  if target.class=='room' then
   local span=math.abs((tonumber(ctx.plain(target.component)) or 0)-(tonumber(room) or 0))
   if span<best_span then
    best=target
    best_span=span
   end
  end
 end
 if best then
  return best,'near_id'
 end
 local ok,name=pcall(ctx.env.GetComponentData,ctx.lua_id(room),'name')
 if ok and type(name)=='string' and name~='' then
  for _,target in ipairs(targets) do
   if target.name==name then
    return target,'name'
   end
  end
 end
 return nil,'none'
end

-- The target back to the ship: a transporter of the ship itself (its cockpit), else the room the player stepped out
-- into, else the docking bay the ship is docked in.
local function target_for_ship(ctx,targets,ship,out_room)
 for _,target in ipairs(targets) do
  if context_of(ctx,ctx.plain(target.component),'ship',true)==ship then
   return target,'ship'
  end
 end
 for _,target in ipairs(targets) do
  if out_room and out_room~='0' and ctx.plain(target.component)==out_room then
   return target,'out_room'
  end
 end
 local bay=context_of(ctx,ship,'dockingbay',false)
 for _,target in ipairs(targets) do
  if bay~='0' and ctx.plain(target.component)==bay then
   return target,'bay'
  end
 end
 return nil,'none'
end

local function component_slot(component,connection)
 local slot=ffi.new('UIComponentSlot')
 slot.component=component
 slot.connection=connection
 return slot
end

-- The control panels of a room (the probe's reader, tools.panels: connection, type, ishack, hacked), each with X4's
-- name for it (GetControlPanelInfo), which a hack objective's text is (RML_Hack_Object: the panel type's name). '0':
-- the room the player stands in.
local function panels_of(ctx,room)
 if type(ctx.tools.panels)~='function' then
  return {}
 end
 local wanted=nil
 if room~='0' then
  wanted=ctx.u64(room)
 end
 local ok,used,found=pcall(ctx.tools.panels,wanted)
 if not ok or used==nil or type(found)~='table' then
  return {}
 end
 for _,panel in ipairs(found) do
  panel.room=used
  local info=c_read(ctx,'GetControlPanelInfo',component_slot(used,panel.connection))
  panel.name=info and text_of(info.name) or ''
 end
 return found
end

-- The dialog's hand-in choice, as rule npc takes it: the selectable option that names a ware the mission wants, or the
-- stock "Deliver..." list. The action text, or nil.
local function handin_choice(ctx)
 local deliver=nil
 if ctx.env.ReadText then
  deliver=ctx.env.ReadText(M.FOOT_DELIVER_PAGE,M.FOOT_DELIVER_ID)
 end
 local names={}
 for _,wanted in ipairs(ctx.wares or {}) do
  local ok,name=pcall(ctx.env.GetWareData,wanted.ware,'name')
  if ok and name then
   names[#names+1]=tostring(name)
  end
 end
 for option=1,M.FOOT_DIALOG_OPTIONS do
  local ok,text,selectable=pcall(ctx.env.GetDialogOption,option)
  text=ok and tostring(text or '') or ''
  if text~='' and selectable then
   for _,name in ipairs(names) do
    if text:find(name,1,true) then
     ctx.env.SelectDialogOption(option)
     return 'talk choice='..option..' ware='..ctx.word(name)
    end
   end
   if deliver and text==deliver then
    ctx.env.SelectDialogOption(option)
    return 'talk choice='..option..' list'
   end
  end
 end
 return nil
end

-- The types of the player actions X4 offers at a component's connection (the interact menu's list:
-- GetCompSlotPlayerActions), lower case; empty when they cannot be read.
local function slot_action_types(ctx,component,connection)
 local slot=component_slot(component,connection)
 local count=tonumber(c_read(ctx,'GetNumCompSlotPlayerActions',slot)) or 0
 if count<=0 then
  return {}
 end
 local actions=ffi.new('UIAction[?]',count)
 count=tonumber(c_read(ctx,'GetCompSlotPlayerActions',actions,count,slot)) or 0
 local types={}
 for index=0,count-1 do
  types[#types+1]=text_of(actions[index].type):lower()
 end
 return types
end

-- Whether one of the types names the airlock (its click ejects the player into a spacesuit: CycleAirlockAction).
local function names_airlock(types)
 for _,kind in ipairs(types) do
  if kind:find('airlock',1,true) then
   return true
  end
 end
 return false
end

-- What X4's crosshair is on, when that is an action of the own ship X4 calls possible, not the ship's airlock and not
-- one of the passed connections (the ship's transporter keypads, a click that did not seat the player):
-- {id, connection, name, types}; else nil.
local function seat_in_view(ctx,ship,passed)
 local message=c_read(ctx,'GetCurrentCrosshairMessage')
 local id=message and tonumber(message.messageID) or 0
 if id==0 then
  return nil
 end
 local details=c_read(ctx,'GetMessageDetails3',id)
 if details==nil then
  return nil
 end
 if context_of(ctx,ctx.plain(details.componentID),'ship',true)~=ship then
  return nil
 end
 local connection=text_of(details.connectionName)
 if passed[connection] then
  return nil
 end
 local ok,name,possible=pcall(ctx.env.GetActionInfo,id)
 if not ok or not (possible==true or tostring(possible)=='true') then
  return nil
 end
 local types=slot_action_types(ctx,details.componentID,connection)
 if names_airlock(types) then
  passed[connection]=true                      -- the airlock: never clicked, not looked at again
  return nil
 end
 return {id=id,connection=connection,name=tostring(name),types=table.concat(types,',')}
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Work that needs every tick.

-- The gate as a walk's keys reach it: the state key pressed last is the module's tap key meanwhile (ctx.state.key,
-- which time never lets go), so the bot's stop() lets it go if the bot ends during a walk. A throttle tap under way
-- (the fight's ctx.tap) is let go first, as the module's own tap lets the one before it go.
local function keys_gate(ctx)
 local gate=ctx.tools.gate
 local state=ctx.state
 local keys=setmetatable({},{__index=gate})
 keys.pilot_stock_inject=function(kind,id,value)
  if kind=='state' and value==1 then
   if state.key and state.key~=id and state.key_until~=math.huge then
    gate.pilot_stock_inject('state',state.key,0)
   end
   state.key=id
   state.key_until=math.huge
  elseif kind=='state' and state.key==id then
   state.key=nil
  end
  return gate.pilot_stock_inject(kind,id,value)
 end
 return keys
end

-- The tools a walk of the core steers with (K.foot_walk): the player's own place from the gate, the keys through
-- keys_gate.
local function walk_tools(ctx,station)
 local tools=setmetatable({},{__index=ctx.tools})
 tools.gate=keys_gate(ctx)
 tools.own_slot=own_slot(ctx)
 tools.foot_pose=function()
  return player_place(ctx,station)
 end
 return tools
end

-- Work runs where the docking flight runs: the module steps ctx.state.docker every tick and holds the readings until
-- it is done. `work`: start() (its first words), step(tick) (a row or nil), release() (its keys let go), done, there.
-- It ends when it is done or after `limit` ticks; ctx.state.foot_drive then says how: {name, there, ticks}.
local function drive(ctx,name,work,limit)
 local state=ctx.state
 local driver={done=false}
 function driver.step(tick)
  local row=work.step(tick)
  if work.done or tick>=limit then
   work.release()
   driver.done=true
   state.foot_drive={name=name,there=work.there==true,ticks=tick}
   if not work.done then
    row='limit after='..tick
   elseif not work.there and row==nil then
    row='ends after='..tick
   end
  end
  if row then
   return 'foot '..name..' '..row
  end
  return nil
 end
 state.docker=driver
 state.dock_i=0
 state.foot_drive=nil
 return work.start()
end

-- The end of the last work of that name, forgotten once asked; nil when it was another's or none.
local function take_drive(ctx,name)
 local drove=ctx.state.foot_drive
 if drove and drove.name==name then
  ctx.state.foot_drive=nil
  return drove
 end
 return nil
end

-- A walk to a place of the station (the core's K.foot_walk); `goal()` is asked every tick; there within `distance`.
local function walk_work(ctx,station,goal,distance)
 local core=X4LAN_UI_REPLAY_CORE
 local walk=core.foot_walk(walk_tools(ctx,station),goal,distance)
 local work={done=false,there=false}
 function work.start()
  return walk.start()
 end
 function work.step(tick)
  local row=walk.step(tick)
  if walk.done then
   work.done=true
   work.there=true
  end
  return row
 end
 function work.release()
  walk.release()
 end
 return work
end

-- Out of a docked small ship: backwards for `ticks` ticks.
local function back_work(ctx,ticks)
 local keys=keys_gate(ctx)
 local work={done=false,there=false,held=false}
 function work.start()
  return 'backwards ticks='..ticks
 end
 function work.step(tick)
  if not work.held then
   keys.pilot_stock_inject('state',M.FOOT_KEY_BACK,1)
   work.held=true
  end
  if tick>=ticks then
   work.done=true
   work.there=true
  end
  return nil
 end
 function work.release()
  if work.held then
   keys.pilot_stock_inject('state',M.FOOT_KEY_BACK,0)
   work.held=false
  end
 end
 return work
end

-- The seat as a person finds it: a step of the turn key, the view settles, X4's crosshair is read; on an action of the
-- own ship (seat_in_view) the click, else the next step; a full turn without one tilts the view down a little first,
-- and the last one tilts it back up before the look ends.
local function seat_work(ctx,ship,passed)
 local keys=keys_gate(ctx)
 local gate=ctx.tools.gate
 local work={done=false,there=false,stage='turn',wait=0,steps=0,turns=0,tilted=0,pulse_on=false,turning=false}
 -- The click as this client's own input (a presentation id: X4's handler of the click runs here and its action is
 -- captured), else as a recorded one; let go the same way.
 local function click(value)
  if work.how==nil then
   local local_input=type(gate.pilot_stock_local)=='function'
   if local_input and gate.pilot_stock_local('state',M.FOOT_CLICK,value)==1 then
    work.how='local'
    return
   end
   work.how='record'
   keys.pilot_stock_inject('state',M.FOOT_CLICK,value)
   return
  end
  if work.how=='local' then
   gate.pilot_stock_local('state',M.FOOT_CLICK,value)
   return
  end
  keys.pilot_stock_inject('state',M.FOOT_CLICK,value)
 end
 local stages={}
 -- The view tilted by `count` pulses of the pitch axis (+1 down, -1 up), then `after`: 'settle' (the look goes on) or
 -- 'end'.
 local function start_tilt(value,count,after)
  work.tilt_value=value
  work.tilt_left=count
  work.after_tilt=after
  work.wait=0
  work.stage='tilt'
 end
 function stages.turn()
  keys.pilot_stock_inject('state',M.FOOT_KEY_TURN_RIGHT,1)
  work.turning=true
  work.wait=M.FOOT_SEAT_STEP_TICKS
  work.stage='turning'
 end
 function stages.turning()
  work.wait=work.wait-1
  if work.wait<=0 then
   keys.pilot_stock_inject('state',M.FOOT_KEY_TURN_RIGHT,0)
   work.turning=false
   work.wait=M.FOOT_SEAT_SETTLE
   work.stage='settle'
  end
 end
 function stages.settle()
  work.wait=work.wait-1
  if work.wait<=0 then
   work.stage='look'
  end
 end
 function stages.look()
  local seat=seat_in_view(ctx,ship,passed)
  if seat then
   work.seat=seat
   click(1)
   work.wait=M.FOOT_SEAT_CLICK_TICKS
   work.stage='click'
   local types=seat.types
   if types=='' then
    types='-'
   end
   return 'found id='..seat.id..' connection='..seat.connection..' types='..types..
    ' after_steps='..work.steps..' turns='..work.turns
  end
  work.steps=work.steps+1
  if work.steps<M.FOOT_SEAT_STEPS then
   work.stage='turn'
   return nil
  end
  work.steps=0
  work.turns=work.turns+1
  if work.turns>=M.FOOT_SEAT_TURNS then
   start_tilt(-1,work.tilted,'end')
   return nil
  end
  start_tilt(1,M.FOOT_SEAT_TILT_PULSES,'settle')
  return nil
 end
 function stages.tilt()
  if work.pulse_on then
   keys.pilot_stock_inject('range',M.FOOT_AXIS_PITCH,0)
   work.pulse_on=false
   work.wait=M.FOOT_SEAT_PULSE_GAP
   return nil
  end
  if work.wait>0 then
   work.wait=work.wait-1
   return nil
  end
  if work.tilt_left<=0 then
   if work.after_tilt=='end' then
    work.done=true
    return 'no seat after turns='..work.turns
   end
   work.wait=M.FOOT_SEAT_SETTLE
   work.stage='settle'
   return nil
  end
  keys.pilot_stock_inject('range',M.FOOT_AXIS_PITCH,work.tilt_value)
  work.pulse_on=true
  work.tilt_left=work.tilt_left-1
  work.tilted=work.tilted+work.tilt_value
  return nil
 end
 function stages.click()
  work.wait=work.wait-1
  if work.wait<=0 then
   click(0)
   work.stage='clicked'
   work.done=true
   work.there=true
   return 'clicked how='..work.how
  end
 end
 function work.start()
  return 'looks for the seat'
 end
 function work.step(tick)
  return stages[work.stage]()
 end
 function work.release()
  if work.turning then
   keys.pilot_stock_inject('state',M.FOOT_KEY_TURN_RIGHT,0)
   work.turning=false
  end
  if work.pulse_on then
   keys.pilot_stock_inject('range',M.FOOT_AXIS_PITCH,0)
   work.pulse_on=false
  end
  if work.stage=='click' then
   click(0)
   work.stage='released'
  end
 end
 return work
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The errands.

local function count_try(errand,name)
 errand.tries[name]=(errand.tries[name] or 0)+1
 return errand.tries[name]
end

-- This way does not get on: a person is given up (rule npc's comm answers for it again), any errand goes home.
local function give_up(ctx,errand,why)
 if errand.kind=='talk' and errand.person then
  ctx.state.foot_gave_up=ctx.state.foot_gave_up or {}
  ctx.state.foot_gave_up[errand.target]=true
 end
 errand.after_home=nil
 errand.phase='home'
 return 'gave_up '..why
end

-- The phase that travels: find, pad, travel; `travel` = {room or ship, next, fail} (fail 'giveup' or a phase).
local function start_travel(errand,travel)
 errand.travel=travel
 errand.find_asked=nil
 errand.pads=nil
 errand.pad=nil
 errand.pads_tried={}
 errand.tries.find=nil
 errand.tries.pad=nil
 errand.tries.travel=nil
 errand.phase='find'
end

local function travel_failed(ctx,errand,why)
 local fail='giveup'
 if errand.travel then
  fail=errand.travel.fail
 end
 errand.travel=nil
 if fail=='giveup' then
  return give_up(ctx,errand,why)
 end
 errand.phase=fail
 return 'travel_failed '..why..' then '..fail
end

-- Seated again: the errand is over (idle until the objective asks for another), or begins again after a way home.
local function finish(ctx,errand,text)
 ctx.state.foot_out=nil
 if errand.after_home then
  errand.phase=errand.after_home
  errand.after_home=nil
  errand.tries={}
  return text..' again '..errand.phase
 end
 errand.phase='idle'
 errand.idle_progress=ctx.progress            -- a hack starts again when this moves (keep_errand)
 return text
end

local function arrived(ctx,errand)
 local travel=errand.travel
 local here=player_room(ctx)
 if travel.ship then
  if travel.cockpit then
   return in_own_ship(ctx,foot_ship(ctx)) or here==travel.to
  end
  local out=ctx.state.foot_out or {}
  return in_own_ship(ctx,foot_ship(ctx)) or (out.room~=nil and here==out.room) or here==travel.to
 end
 return here==travel.room or here==travel.to
end

-- The nearest pad not tried yet (by the player's place; MD's distance when the place is not known).
local function nearest_pad(ctx,errand)
 local me=player_place(ctx,errand.station)
 local best=nil
 local best_distance=nil
 for _,pad in ipairs(errand.pads or {}) do
  if not errand.pads_tried[pad.name] then
   local distance=tonumber(pad.d) or 0
   if me then
    distance=flat_distance(me,pad)
   end
   if not best_distance or distance<best_distance then
    best=pad
    best_distance=distance
   end
  end
 end
 return best,best_distance
end

-- The panel to hack: the one the objective's text names and not hacked yet (M.FOOT_HACK_TRIES times: the ware may have
-- come late; another panel type does not count for the mission), else (unless only the named one may be) the next
-- hackable panel not hacked and not tried yet.
local function next_panel(ctx,errand,panels,named_only)
 local wanted=(ctx.text or ''):lower()
 for _,panel in ipairs(panels) do
  local name=(panel.name or ''):lower()
  local tries=errand.panel_tries[panel.connection] or 0
  local named=name~='' and wanted:find(name,1,true)~=nil
  if panel.ishack and not panel.hacked and named and tries<M.FOOT_HACK_TRIES then
   return panel,'named'
  end
 end
 if named_only then
  return nil,'none'
 end
 for _,panel in ipairs(panels) do
  local tries=errand.panel_tries[panel.connection] or 0
  if panel.ishack and not panel.hacked and tries==0 then
   return panel,'next'
  end
 end
 return nil,'none'
end

local function give_item(ctx,ware)
 return ctx.give({{ware=ware,amount=1,inventory=true}})
end

local function with(text,extra)
 if extra then
  return text..' '..extra
 end
 return text
end

local function comm_refused(ctx,person)
 local ok,can=pcall(ctx.env.GetComponentData,ctx.lua_id(person),'caninitiatecomm')
 return ok and can==false
end

-- Whether the comm way was taken with this person: rule npc's call (it is in that rule's list), or the talk driver's
-- quick calls are spent (M.talk_calls, native_gate_bot_talk.lua: its talk_open and talk_aboard call a person in reach
-- before rule npc could).
local function comm_called(ctx,person)
 local state=ctx.state
 if state.talked and state.talked[person] then
  return true
 end
 if type(M.talk_calls)~='function' then
  return false
 end
 return M.talk_calls(ctx,person)>=(M.BOT_TALK_TRIES or 1)
end

-- The comm way with this person ended (called, no talk under way) and the progress stayed where it was for
-- M.FOOT_COMM_PATIENCE readings.
local function comm_tried(ctx,person)
 local state=ctx.state
 local talking=state.talk_npc~=nil or (type(ctx.talking_with)=='function' and ctx.talking_with(person))
 if talking or not comm_called(ctx,person) then
  state.foot_comm=nil
  return false
 end
 local seen=state.foot_comm
 if not seen or seen.target~=person or seen.progress~=ctx.progress then
  state.foot_comm={target=person,progress=ctx.progress,readings=0}
  return false
 end
 seen.readings=seen.readings+1
 return seen.readings>=M.FOOT_COMM_PATIENCE
end

-- Docked at the person's station, a person who takes a comm call is called from the seat first (rule npc's way,
-- ctx.talk_to: the ship stays docked); the text of that reading, or nil once the comm way is over (refused, or ended
-- without moving the objective for M.FOOT_COMM_PATIENCE readings) and the player gets up.
local function comm_from_seat(ctx,errand)
 if errand.kind~='talk' or not errand.person or errand.comm_done then
  return nil
 end
 if comm_refused(ctx,errand.target) or comm_tried(ctx,errand.target) then
  errand.comm_done=true
  return nil
 end
 ctx.settle()
 return 'comm from_seat '..ctx.talk_to({ctx.lua_id(errand.target)},ctx.wares)
end

local PHASE={}

-- The autopilot to the errand's station while it is far or in another sector (as the map's Autopilot); asked again
-- when it has stopped.
local function fly_to_station(ctx,errand)
 if ctx.C.IsAutoPilotActive() and ctx.state.foot_flying==errand.station then
  return 'fly to_station='..errand.station..' flying'
 end
 ctx.state.foot_flying=errand.station
 ctx.env.StartAutoPilot(ctx.lua_id(errand.station))
 return 'fly to_station='..errand.station..' autopilot'
end

-- The errand begins with the player on foot: on this station, from where it stands; elsewhere, back to its ship first.
local function on_foot_start(ctx,errand)
 if player_station(ctx)~=errand.station then
  errand.after_home='dock'
  errand.phase='home'
  return 'on_foot elsewhere: home first'
 end
 errand.phase='reach'
 return PHASE.reach(ctx,errand)
end

function PHASE.dock(ctx,errand)
 local given=nil
 if errand.kind=='hack' then
  given=give_item(ctx,M.FOOT_DECRYPTION)        -- a reading before the hack: MD gives it at the event's apply
 end
 if is_walking(ctx) then
  return with(on_foot_start(ctx,errand),given)
 end
 if docked_at(ctx,errand.station) then
  if errand.kind=='talk' and not errand.person then
   return 'docked wait for_person station='..errand.station
  end
  local comm=comm_from_seat(ctx,errand)
  if comm then
   return comm
  end
  errand.phase='getup'
  return with(PHASE.getup(ctx,errand),given)
 end
 if not ctx.has_ship then
  return 'wait no_ship'
 end
 if ctx.is_docked() then
  -- docked at another station: away from it first, as rule undock does (the dock menu's Undock)
  ctx.state.docked_at=nil
  return with('undock '..text_of(X4LAN_MISSION_BOT.undock(ctx)),given)
 end
 local distance=station_distance(ctx,errand.station)
 if not distance or distance>M.BOT_DOCK_RANGE then
  return with(fly_to_station(ctx,errand),given)
 end
 local count=count_try(errand,'dock')
 if count>M.FOOT_DOCK_TRIES then
  return give_up(ctx,errand,'dock')
 end
 ctx.settle()
 return with(ctx.start_docking(errand.station)..' try='..count,given)
end

function PHASE.getup(ctx,errand)
 local out=ctx.state.foot_out
 if is_walking(ctx) then
  if out and out.since and ctx.tick-out.since<M.FOOT_STAND_TICKS then
   return 'standing up'
  end
  errand.phase='out'
  return PHASE.out(ctx,errand)
 end
 if conversation_open(ctx) then
  return 'getup waits for the conversation'
 end
 local count=count_try(errand,'getup')
 if count>M.FOOT_GETUP_TRIES then
  return give_up(ctx,errand,'getup')
 end
 ctx.state.foot_out={ship=ctx.plain(ctx.ship),station=errand.station,since=ctx.tick}
 ctx.tools.gate.pilot_stock_inject('action',M.FOOT_KEY_GET_UP,0)
 return 'getup try='..count
end

function PHASE.out(ctx,errand)
 local out=ctx.state.foot_out or {station=errand.station}
 ctx.state.foot_out=out
 if out.ship==nil then
  out.ship=foot_ship(ctx)
 end
 if out.stood==nil then
  out.stood=player_place(ctx,errand.station)
 end
 take_drive(ctx,'out')
 if not in_own_ship(ctx,out.ship) then
  out.room=player_room(ctx)
  errand.phase='reach'
  return PHASE.reach(ctx,errand)
 end
 local count=count_try(errand,'out')
 if count>M.FOOT_OUT_TRIES then
  out.room=player_room(ctx)
  errand.phase='reach'
  return 'out still_in_ship on from here'
 end
 return 'out '..drive(ctx,'out',back_work(ctx,M.FOOT_BACK_TICKS),M.FOOT_BACK_TICKS)
end

-- In the person's room (or near): the walk; else the transporter to that room.
local function reach_person(ctx,errand)
 if not errand.person then
  -- a talk-to station with nobody to walk to yet: a while on foot, then back to the seat to wait docked
  if count_try(errand,'person')>M.FOOT_ROOM_WAIT then
   errand.after_home='dock'
   errand.phase='home'
   return 'on_foot nobody: home to wait docked'
  end
  return 'on_foot wait for_person'
 end
 local room=context_of(ctx,errand.target,'room',false)
 if room=='0' then
  if count_try(errand,'room')>M.FOOT_ROOM_WAIT then
   return give_up(ctx,errand,'no_room')
  end
  return 'wait for_room npc='..errand.target
 end
 if room==player_room(ctx) or person_near(ctx,errand,M.FOOT_SAME_ROOM) then
  errand.phase='walk'
  return PHASE.walk(ctx,errand)
 end
 start_travel(errand,{room=room,next='walk',fail='giveup'})
 return PHASE.find(ctx,errand)
end

-- Whether the player stands in the room, or in a room of the same dynamic interior (the transporter lands in its
-- corridor, the office with the panel is beside it): the word for how, or nil.
local function in_room(ctx,room)
 local here=player_room(ctx)
 if here=='0' then
  return nil
 end
 if here==room then
  return 'room'
 end
 local interior=data_id(ctx,room,'parent')
 if interior~='0' and is_class(ctx,interior,'navcontext') and data_id(ctx,here,'parent')==interior then
  return 'interior'
 end
 return nil
end

-- In the panel's room: the hack; else the transporter to it (no way there: given up, no hack from another room). A
-- room never named: the named panel of the room the player stands in.
local function reach_panels(ctx,errand)
 if errand.room=='0' then
  if count_try(errand,'room')<=M.FOOT_ROOM_WAIT then
   return 'wait for_room of the panel'
  end
  errand.phase='hack'
  return PHASE.hack(ctx,errand)
 end
 if in_room(ctx,errand.room) then
  errand.phase='hack'
  return PHASE.hack(ctx,errand)
 end
 start_travel(errand,{room=errand.room,next='hack',fail='giveup'})
 return PHASE.find(ctx,errand)
end

function PHASE.reach(ctx,errand)
 if errand.kind=='talk' then
  return reach_person(ctx,errand)
 end
 return reach_panels(ctx,errand)
end

function PHASE.find(ctx,errand)
 if errand.find_asked then
  local pads=transporter_pads(ctx,foot_ship(ctx))
  if #pads>0 then
   errand.pads=pads
   errand.phase='pad'
   return PHASE.pad(ctx,errand)
  end
 end
 local count=count_try(errand,'find')
 if count>M.FOOT_FIND_TRIES then
  return travel_failed(ctx,errand,'no_transporter')
 end
 local slot=own_slot(ctx)
 if ctx.tools.transporters then
  ctx.tools.transporters[slot]=nil        -- this client's copy of an older answer: the next one is MD's
 end
 errand.find_asked=true
 ctx.env.AddUITriggeredEvent('X4LAN_UiReplay','TransporterFind',{slot=slot})
 return 'find transporters try='..count
end

function PHASE.pad(ctx,errand)
 local drove=take_drive(ctx,'pad')
 if drove and errand.pad then
  local me=player_place(ctx,errand.station)
  if drove.there or (me and flat_distance(me,errand.pad)<=M.FOOT_PAD_REACHED) then
   errand.phase='travel'
   return PHASE.travel(ctx,errand)
  end
  errand.pads_tried[errand.pad.name]=true
 end
 local pad,distance=nearest_pad(ctx,errand)
 if not pad or count_try(errand,'pad')>M.FOOT_PAD_TRIES then
  return travel_failed(ctx,errand,'no_pad_reached')
 end
 errand.pad=pad
 local goal=function()
  return pad
 end
 local walk=walk_work(ctx,errand.station,goal,M.FOOT_PAD_DISTANCE)
 return 'pad '..tostring(pad.name)..' distance='..math.floor(distance)..' '..drive(ctx,'pad',walk,M.FOOT_PAD_LIMIT)
end

function PHASE.travel(ctx,errand)
 local travel=errand.travel
 if travel.asked then
  if arrived(ctx,errand) then
   travel.asked=nil
   errand.phase=travel.next
   return 'travel arrived room='..player_room(ctx)
  end
  travel.waited=travel.waited+1
  if travel.waited<M.FOOT_TRAVEL_READINGS then
   return 'travel wait'
  end
  travel.asked=nil
  if errand.pad then
   errand.pads_tried[errand.pad.name]=true     -- this pad did not carry the player: the next one
  end
  if count_try(errand,'travel')>=M.FOOT_TRAVEL_TRIES then
   return travel_failed(ctx,errand,'not_carried')
  end
  errand.phase='pad'
  return 'travel not_carried room='..player_room(ctx)..' next pad'
 end
 local targets=transport_targets(ctx)
 local target=nil
 local how=nil
 if travel.ship then
  target,how=target_for_ship(ctx,targets,foot_ship(ctx),(ctx.state.foot_out or {}).room)
 else
  target,how=target_for_room(ctx,targets,travel.room)
 end
 if not target then
  return travel_failed(ctx,errand,'no_target targets='..#targets)
 end
 ctx.C.TransportPlayerToTarget(component_slot(target.component,target.connection))
 travel.asked=true
 travel.waited=0
 travel.to=ctx.plain(target.component)
 return 'travel to='..travel.to..' '..ctx.word(tostring(target.name))..' by='..how
end

function PHASE.walk(ctx,errand)
 local drove=take_drive(ctx,'walk')
 if drove and drove.there then
  errand.walked_there=true
 end
 if errand.walked_there or person_near(ctx,errand,M.FOOT_TALK_RANGE) then
  errand.phase='talk'
  return PHASE.talk(ctx,errand)
 end
 if count_try(errand,'walk')>M.FOOT_WALK_TRIES then
  return give_up(ctx,errand,'walk_not_reached npc='..errand.target)   -- no talk from a distance
 end
 local person=errand.target
 local station=errand.station
 local goal=function()
  return place_of(ctx,person,station)
 end
 local walk=walk_work(ctx,station,goal,M.FOOT_TALK_RANGE)
 return 'walk to_npc='..person..' '..drive(ctx,'walk',walk,M.FOOT_WALK_LIMIT)
end

-- Next to the person: the last walk ended there, or the person stands within M.FOOT_TALK_RANGE (when its place reads).
local function beside_person(ctx,errand)
 if person_near(ctx,errand,M.FOOT_TALK_RANGE) then
  return true
 end
 local me=player_place(ctx,errand.station)
 local person=place_of(ctx,errand.target,errand.station)
 if me and person then
  errand.walked_there=nil                      -- the person has walked off: after it again
  return false
 end
 return errand.walked_there==true
end

function PHASE.talk(ctx,errand)
 errand.dialog_readings=0
 errand.dialog_seen=nil
 errand.handed=false
 if conversation_open(ctx) then
  errand.phase='talking'
  return 'talk open npc='..errand.target
 end
 if not beside_person(ctx,errand) then
  errand.phase='walk'
  return PHASE.walk(ctx,errand)
 end
 local count=count_try(errand,'talk')
 if count>M.FOOT_TALK_TRIES then
  return give_up(ctx,errand,'talk')
 end
 errand.phase='talking'
 ctx.env.StartConversationFromMenu('default',ctx.lua_id(errand.target))
 return 'talk start npc='..errand.target..' try='..count
end

-- What the dialog shows (its options' texts), to see whether a driver moved it on.
local function dialog_signature(ctx)
 local texts={}
 for option=1,M.FOOT_DIALOG_OPTIONS do
  local ok,text=pcall(ctx.env.GetDialogOption,option)
  if ok then
   texts[#texts+1]=tostring(text or '')
  end
 end
 return table.concat(texts,'|')
end

-- A dialog open: earlier rules (a talk driver) answer it before this rule is asked; here only the hand-in choice, and
-- the dialog ends once it has stayed the same for M.FOOT_DIALOG_PATIENCE readings.
function PHASE.talking(ctx,errand)
 if not conversation_open(ctx) then
  errand.phase='talk'                          -- the talk ended and the objective is still on this person
  return 'talk ended npc='..errand.target
 end
 if not errand.handed then
  local chosen=handin_choice(ctx)
  if chosen then
   errand.handed=true                          -- one hand-in a talk, as rule npc takes it
   errand.dialog_seen=nil
   return chosen
  end
 end
 local seen=dialog_signature(ctx)
 if seen~=errand.dialog_seen then
  errand.dialog_seen=seen
  errand.dialog_readings=0
  return 'talk dialog npc='..errand.target
 end
 errand.dialog_readings=errand.dialog_readings+1
 if errand.dialog_readings>M.FOOT_DIALOG_PATIENCE then
  ctx.env.CancelConversation()
  return give_up(ctx,errand,'dialog_stalled readings='..errand.dialog_readings)
 end
 return 'talk wait npc='..errand.target..' readings='..errand.dialog_readings
end

-- The room whose panels are hacked: the errand's room while the player stands in it (or its interior); a station that
-- never named its room: the room the player stands in, its named panel only. nil (and why) when the player is
-- elsewhere.
local function hack_room(ctx,errand)
 local room=errand.room or '0'
 if room=='0' then
  return '0',true,'here'
 end
 local how=in_room(ctx,room)
 if not how then
  return nil,false,'not_in_room room='..room..' here='..player_room(ctx)
 end
 return room,false,how
end

function PHASE.hack(ctx,errand)
 if errand.hacked and ctx.progress~=errand.hack_progress then
  local counted=errand.hacked
  errand.hacked=nil
  errand.panel_tries[errand.hack_connection]=M.FOOT_HACK_TRIES   -- counted: that panel is done
  if (ctx.current or 0)<(ctx.maximum or 0) then
   return 'hack counted '..counted..' progress='..ctx.progress..' next'   -- the objective wants more panels
  end
  errand.phase='home'                          -- the objective counted it: no other panel, back to the seat
  return 'hack counted '..counted..' progress='..ctx.progress
 end
 local room,named_only,where=hack_room(ctx,errand)
 if not room then
  return give_up(ctx,errand,where)
 end
 local panels=panels_of(ctx,room)
 if errand.hacked then
  errand.hack_readings=errand.hack_readings+1
  if errand.hack_readings<M.BOT_TRY_READINGS then
   return 'hack wait '..errand.hacked
  end
 end
 local panel,how=next_panel(ctx,errand,panels,named_only)
 if not panel then
  return give_up(ctx,errand,'no_panel panels='..#panels..' in='..where)
 end
 if panel.type==M.FOOT_TURRET_PANEL then
  local given=give_item(ctx,M.FOOT_SLICER)
  if given then
   return 'hack '..given..' for '..panel.connection   -- the hack at the next reading, once MD has given it
  end
 end
 ctx.C.StartControlPanelHack(component_slot(panel.room,panel.connection),panel.type)
 errand.panel_tries[panel.connection]=(errand.panel_tries[panel.connection] or 0)+1
 errand.hacked=panel.connection..' '..panel.type
 errand.hack_connection=panel.connection
 errand.hack_progress=ctx.progress
 errand.hack_readings=0
 return 'hack asked '..errand.hacked..' by='..how..' in='..where..' panels='..#panels
end

function PHASE.home(ctx,errand)
 if not is_walking(ctx) then
  return finish(ctx,errand,'seated')
 end
 local out=ctx.state.foot_out or {}
 local ship=foot_ship(ctx)
 if in_own_ship(ctx,ship) then
  errand.phase='seat'
  return PHASE.seat(ctx,errand)
 end
 -- where it stepped out of the ship, or (a stand-up this bot did not see) the docking bay the ship is docked in
 local here=player_room(ctx)
 local at_ship=(out.room and out.room~='0' and here==out.room) or context_of(ctx,ship,'dockingbay',false)==here
 if at_ship and here~='0' then
  errand.phase='walkin'
  return PHASE.walkin(ctx,errand)
 end
 start_travel(errand,{ship=true,next='walkin',fail='walkin'})
 return 'home '..PHASE.find(ctx,errand)
end

-- Into the ship: to the place the player stood up (it opens onto the seat), then the seat.
function PHASE.walkin(ctx,errand)
 local out=ctx.state.foot_out or {}
 local station=out.station or errand.station
 local drove=take_drive(ctx,'walkin')
 local me=player_place(ctx,station)
 local stood=out.stood
 local there=stood and me and flat_distance(me,stood)<=M.FOOT_SEAT_DISTANCE
 if not stood or drove or there or in_own_ship(ctx,foot_ship(ctx)) then
  errand.phase='seat'
  return PHASE.seat(ctx,errand)
 end
 local goal=function()
  return stood
 end
 local walk=walk_work(ctx,station,goal,M.FOOT_SEAT_DISTANCE)
 return 'walkin to_stood '..drive(ctx,'walkin',walk,M.FOOT_WALK_LIMIT)
end

-- No seat after M.FOOT_SEAT_TRIES looks: outside the ship, the transporter to its cockpit and the looks once more;
-- else a give-up row (the player stays on foot; the sweep judges the row).
local function seat_not_found(ctx,errand,looks)
 if not errand.seat_by_cockpit and not in_own_ship(ctx,foot_ship(ctx)) then
  errand.seat_by_cockpit=true
  errand.tries.seat=nil
  start_travel(errand,{ship=true,cockpit=true,next='seat',fail='giveup'})
  return 'seat not_found looks='..looks..' to the cockpit '..PHASE.find(ctx,errand)
 end
 errand.phase='idle'
 return 'gave_up seat_not_found looks='..looks..' stays on_foot'
end

function PHASE.seat(ctx,errand)
 if not is_walking(ctx) then
  return finish(ctx,errand,'seated')
 end
 if (errand.seat_menu_wait or 0)>0 then
  errand.seat_menu_wait=errand.seat_menu_wait-1
  return 'seat wait_sit'
 end
 local drove=take_drive(ctx,'seat')
 local passed=ctx.state.foot_seat_passed or {}
 ctx.state.foot_seat_passed=passed
 if drove and drove.there and errand.seat_connection then
  passed[errand.seat_connection]=true          -- that click did not seat the player: not that one again
 end
 local count=count_try(errand,'seat')
 if count>M.FOOT_SEAT_TRIES then
  return seat_not_found(ctx,errand,count-1)
 end
 local ship=foot_ship(ctx)
 -- the interact menu's seat action first (M.suit_seat_menu, native_gate_bot_suit_seat.lua): its next try clicks again
 -- while the player is still on foot (a ship's NPC pilot in the chair leaves at the first click)
 local seat=M.suit_seat_menu and M.suit_seat_menu(ctx,ship) or nil
 if seat then
  errand.seat_menu_wait=M.FOOT_SEAT_MENU_WAIT
  return 'seat menu connection='..tostring(seat.connection)..' try='..count
 end
 for connection in pairs(ship_keypads(ctx,ship)) do
  passed[connection]=true
 end
 local work=seat_work(ctx,ship,passed)
 local text=drive(ctx,'seat',work,M.FOOT_SEAT_LIMIT)
 errand.seat_work=work
 return 'seat '..text..' try='..count
end

-- A drive of the seat ends with the connection it clicked (for the next try's feedback).
local function note_seat(errand)
 local work=errand.seat_work
 if work and work.seat then
  errand.seat_connection=work.seat.connection
 end
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Which errand holds now.

local function person_errand(ctx)
 local person=ctx.target_id
 local station=context_of(ctx,person,'station',false)
 if station=='0' then
  return nil
 end
 if context_of(ctx,person,'ship',false)~='0' then
  return nil                                   -- aboard a ship (a passenger in the player's own): not walked to
 end
 local gave_up=ctx.state.foot_gave_up or {}
 if gave_up[person] then
  return nil
 end
 -- on foot on the person's station: it walks over; docked there: the comm from the seat first, then on foot (the
 -- ship stays docked either way: rule undock is held off)
 local walking_here=is_walking(ctx) and player_station(ctx)==station
 if walking_here or docked_at(ctx,station) then
  return {kind='talk',target=person,station=station,person=true}
 end
 if not (comm_refused(ctx,person) or comm_tried(ctx,person)) then
  return nil
 end
 return {kind='talk',target=person,station=station,person=true}
end

local function talk_wanted(ctx)
 if ctx.class=='npc' then
  return person_errand(ctx)
 end
 if ctx.class=='station' and M.FOOT_TALK_OBJECTIVES[ctx.objective_type or ''] then
  return {kind='talk',target=ctx.target_id,station=ctx.target_id,person=false}
 end
 return nil
end

local function hack_wanted(ctx)
 local words=ctx.words or {}
 if ctx.objective_type~='hack' and not words.hack then
  return nil
 end
 local station=context_of(ctx,ctx.target_id,'station',true)
 if station=='0' then
  return nil
 end
 if station==ctx.target_id then
  return {kind='hack',target=station,station=station,room='0'}
 end
 if is_class(ctx,ctx.target_id,'room') then
  return {kind='hack',target=ctx.target_id,station=station,room=ctx.target_id}
 end
 return nil
end

local function wanted_errand(ctx)
 if ctx.target_id==nil or ctx.target_id=='0' then
  return nil
 end
 if ctx.has_ship and is_class(ctx,ctx.plain(ctx.ship),'spacesuit') then
  return nil                                   -- in a spacesuit: the suit's rules
 end
 return hack_wanted(ctx) or talk_wanted(ctx)
end

-- A hack errand begins again (the objective named a new room or target on its station, or its progress moved): from
-- the dock phase, which goes on from where the player is, with fresh tries.
local function restart_hack(errand,why)
 errand.phase='dock'
 errand.tries={}
 errand.panel_tries={}
 errand.pads_tried={}
 errand.hacked=nil
 errand.travel=nil
 errand.restarted=why
end

-- A hack errand whose objective moved: begun again when it was over or given up (idle) or hacking in a room that is
-- no longer the objective's; on its way home, home first and then again.
local function hack_moved(errand,why)
 if errand.phase=='idle' or errand.phase=='hack' then
  restart_hack(errand,why)
 elseif errand.phase=='home' then
  errand.after_home='dock'
 end
end

-- An errand under way goes on while the objective still asks for it: its target, or (the objective following X4's
-- interiors) the person who now stands where a talk-to station was, the room the hack's station now names.
local function keep_errand(ctx,errand)
 if ctx.target_id==errand.target then
  if errand.kind=='hack' and errand.phase=='idle' and errand.idle_progress~=ctx.progress then
   restart_hack(errand,'progress')
  end
  return true
 end
 if errand.kind=='talk' and ctx.class=='npc' and context_of(ctx,ctx.target_id,'station',false)==errand.station then
  local gave_up=ctx.state.foot_gave_up or {}
  if gave_up[ctx.target_id] then
   return false
  end
  errand.target=ctx.target_id
  errand.person=true
  return true
 end
 if errand.kind=='hack' then
  local wanted=hack_wanted(ctx)
  if wanted and wanted.station==errand.station then
   local new_room=wanted.room~='0' and wanted.room~=errand.room
   errand.target=wanted.target
   if wanted.room~='0' then
    errand.room=wanted.room
   end
   if new_room then
    hack_moved(errand,'room')
   else
    hack_moved(errand,'target')
   end
   return true
  end
 end
 return false
end

-- On foot with nothing to do here: the objective is not on this station (or is the own ship, or none).
local function home_wanted(ctx)
 local here=player_station(ctx)
 if here=='0' then
  return false
 end
 local target=ctx.target_id or '0'
 if target=='0' or target==foot_ship(ctx) then
  return true
 end
 local on_station=context_of(ctx,target,'station',false)==here
 local in_a_ship=context_of(ctx,target,'ship',true)~='0'
 return not on_station or in_a_ship
end

local function new_errand(ctx,wanted,phase)
 return {mission=ctx.mission.id,
  kind=wanted.kind,
  target=wanted.target,
  station=wanted.station,
  person=wanted.person,
  room=wanted.room or '0',
  phase=phase,
  tries={},
  panel_tries={},
  pads_tried={}}
end

-- A moment without a target (between two objectives, a cutscene): an errand under way is held for
-- M.FOOT_NO_TARGET_READINGS readings before the way home.
local function held_without_target(ctx,errand)
 if not errand or errand.kind=='home' or errand.phase=='idle' then
  return false
 end
 if (ctx.target_id or '0')~='0' then
  errand.no_target=nil
  return false
 end
 errand.no_target=(errand.no_target or 0)+1
 return errand.no_target<=M.FOOT_NO_TARGET_READINGS
end

local function errand_now(ctx)
 local state=ctx.state
 local current=state.foot_errand
 if current and current.mission~=ctx.mission.id then
  current=nil
 end
 if held_without_target(ctx,current) then
  state.foot_errand=current
  return current
 end
 if current and current.kind~='home' and keep_errand(ctx,current) then
  state.foot_errand=current
  return current
 end
 local wanted=wanted_errand(ctx)
 if wanted then
  state.foot_errand=new_errand(ctx,wanted,'dock')
  return state.foot_errand
 end
 local walking=is_walking(ctx)
 if walking and home_wanted(ctx) then
  if not current or current.kind~='home' then
   current=new_errand(ctx,{kind='home',target='0',station=player_station(ctx)},'home')
  end
  state.foot_errand=current
  return current
 end
 state.foot_errand=nil
 if not walking then
  state.foot_out=nil                           -- seated with no errand: the next stand-up is noted afresh
 end
 return nil
end

-- A context a reading built (the rule registry's own tests ask with bare ones).
local function reading_context(ctx)
 return type(ctx.state)=='table' and type(ctx.tools)=='table' and type(ctx.mission)=='table'
end

-- The docking for the errand is rule dock's (native_gate_bot_dock.lua, the backlog's dock_rule): while that rule flies
-- the ship to the errand's station or docks there, or rule undock leaves another dock, this rule waits; once docked
-- there (or when the dock rule gave up its flights) the errand goes on. Seated only: a walking player docks nothing.
local function left_to_the_dock_rules(ctx,errand)
 if errand.phase~='dock' or is_walking(ctx) or docked_at(ctx,errand.station) then
  return false
 end
 if type(M.dock_due)=='function' and M.dock_due(ctx)==errand.station then
  return true
 end
 return type(M.dock_leaves)=='function' and M.dock_leaves(ctx)
end

M.rule{name='foot',order=M.FOOT_ORDER,
 when=function(ctx)
  if not reading_context(ctx) then
   return false
  end
  local errand=errand_now(ctx)
  if errand==nil or errand.phase=='idle' then
   return false
  end
  return not left_to_the_dock_rules(ctx,errand)
 end,
 act=function(ctx)
  local errand=ctx.state.foot_errand
  if errand.no_target then
   return 'foot '..errand.kind..' hold no_target readings='..errand.no_target..' phase='..errand.phase
  end
  note_seat(errand)
  local text=PHASE[errand.phase](ctx,errand)
  return 'foot '..errand.kind..' '..text
 end}

-- The person of this rule's own talk (StartConversationFromMenu next to the person), for ctx.talking_with.
M.talker{name='foot',with=function(ctx)
 local errand=type(ctx.state)=='table' and ctx.state.foot_errand or nil
 if errand and errand.kind=='talk' and errand.phase=='talking' then
  return errand.target
 end
 return nil
end}

-- The reader foot (order 20): while this client's player is on foot, the room it stands in, in the row (onfoot=<room>;
-- the row's target words are empty then: they are read from the player's ship). ctx.foot_walking, ctx.foot_room.
M.reader{name='foot',order=20,read=function(ctx)
 ctx.foot_walking=false
 if not M.reading(ctx) then
  return
 end
 ctx.foot_walking=is_walking(ctx)
 if ctx.foot_walking then
  ctx.foot_room=player_room(ctx)
  ctx.row_extra[#ctx.row_extra+1]='onfoot='..ctx.foot_room
 end
end}
