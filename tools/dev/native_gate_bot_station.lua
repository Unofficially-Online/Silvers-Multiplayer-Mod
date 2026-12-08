-- Station fights (a rule of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog item fight_station of the
-- 23 Nov mission sweep: GM_Destroy_Objects 5 and 6, the Scale Plate thread's disrupt_station, the war guilds' Station
-- Offensive, the Yaki plot's last chapter). Until now a station was fought as a small ship is: the fight rule closed in
-- on the station's centre to 400 m (inside a hull a kilometre or more across) and fired at that centre, and a station's
-- turret named by the objective (class '?' to the bot) was not fought at all, 'near' within 2.5 km (playbooks of
-- 23 Nov). A person fights a station part by part, from a distance, with the nose on the part. So does the bot:
--
--  station_fight  240  the objective's target is a station to destroy, or turrets, shield generators or modules of a
--                      station (GM_Destroy_Objects 5 points its objective at the station's turrets once the player is
--                      in their sector; disrupt_station at three surface elements), and the objective is a fight: X4's
--                      objective type destroy, kill, attack, defeat or neutralize, or with no type (none read, or
--                      custom) the mission's fight words, or a hostile target of a group (more than one target) or
--                      of the Yaki plot's custom 'destroy the Xenon' step ({30226,13010}) in a mission that is no
--                      scan, delivery or guard mission (a custom step on one station alone, such as the Yaki plot's
--                      'Investigate Station', is not a fight).
--                      After undock (200: out of a station first); before the subtarget rules (246-248), targeting
--                      and dock (250), approach (300) and fight (400): the approach rule would ask X4's autopilot for
--                      a turret, which nobody has seen it take, and the fight rule rams the station's centre. Escort
--                      shares order 240: its targets are ships and protect anchors, never a station to fight. A
--                      ship's parts stay the subtarget rule's, also while the ship is docked at a station (its
--                      station is then in the part's context too: the part's ship context decides). A station in
--                      another sector stands aside for the approach rule (its autopilot flies there); a part in
--                      another sector is flown to by its station.
--                      Not while docked, not the player's own station.
--
-- What it does, in a reading:
--   god        once per mission and ship: MD God (X4's minimum hull) on the player's ship, raised as the bot's other
--              cheats are (ctx.cheat), so that the station's turrets cannot kill it while it stands off
--   approach   farther than M.STATION_ENGAGE from the station's centre: X4's autopilot to the station (StartAutoPilot);
--              when X4's autopilot stops by itself and the ship came no nearer, the bot flies the rest itself
--   the part   a station to destroy: its turrets first, then its shield generators, then its modules, then the
--              station itself (GetStationModules and each holder's upgrade slots, as the stock menus read them); the
--              objective's parts: those only (the mission wants the station alive: GM_Destroy_Objects 5 fails when a
--              turret dies with its station). The nearest one, kept until it is gone or given up. It becomes the soft
--              target (SetSofttarget(part, ''), the interact menu's "Target" on a module or surface element)
--   the nose   pointed at the part by the steering keys (learnt first: the candidate states of M.STATION_STEER_KEYS are
--              tapped one a reading, until every direction has its key, and the turn of the nose is read at the next
--              reading; a key that turns the other way than learnt swaps with its opposite), else by X4's autopilot to
--              the part, else not at all (then the part nearest the nose is taken and the ship moves by the autopilot
--              to the station). Within M.STATION_AIM_CONE the aim assist's gimbals do the rest.
--   stand-off  the distance band of the part's kind (M.STATION_BANDS: a surface element 1-2 km, a module's centre
--              1.5-2.6 km, a station's centre 2-3.5 km): the throttle keys toward it while the nose is on the part, the
--              stop key inside it, decelerate below zero (backwards) when nearer; the first reading the rule flies the
--              ship (and the first after another rule flew it) is the stop key, so that its count of taps is X4's
--   fire       the aim assist's guns (ctx.guns) while the part is within the band's far edge plus M.STATION_FIRE_MARGIN
--              and the nose within M.STATION_FIRE_CONE of it
--   feedback   M.STATION_TRY_READINGS readings of fire in which neither the part's hull or shield, nor the shield of
--              the module (else the station) that holds it (a turret has no shield of its own: fire on the module's
--              shield bubble lands there), nor the objective's progress or target count moved: the next way of
--              M.STATION_WAYS (the close band), then the part is left alone for M.STATION_SKIP_READINGS readings and
--              the next one is taken. The turrets (and the objective's own parts) are never passed by for the
--              next kind while one of them works: when all are left alone they are all candidates again (skips_reset),
--              so that shots never go on to a station's modules while its turrets stand (GM_Destroy_Objects 5 fails
--              when the station dies). An autopilot asked to a part that
--              is not on at the next reading and turned the nose no nearer was refused (M.STATION_AUTOPILOT_REFUSALS
--              of those and nothing points the nose any more). The keys are learnt again at a new mission while none
--              was found. When X4 answers the ship's pose but not the part's place (no_place: no angles), the guns
--              fire inside the band where the nose points, and beyond it X4's autopilot flies to the part (to the
--              station once it was refused)
--
-- Calls that change the world, each a person's and captured by the UI replay (none writes X4's state from Lua):
-- SetSofttarget (the target family: the soft target writer takes any component), StartAutoPilot / StopAutoPilot (the
-- autopilot family), the throttle states 13/14 and the candidate steering states by ctx.tap (the stock record's
-- replay set, players/input/pilot_stock.h pstk_replay_states, which gate.pilot_stock_inject records for slot 1 and slots
-- 2..N alike; released by the bot's own tap after M.BOT_TAP ticks and at its stop), the stop action 0x7b by
-- gate.pilot_stock_inject (pstk_replay_actions), the guns by ctx.guns (gate.pilot_aim_script), MD God by ctx.cheat
-- (AddUITriggeredEvent, the events family). The stock analog steering axes (ranges 1, 2) are not used: a range stays
-- where it was set, and nothing would let it go at the bot's stop or at a mission's end (a shared change would).
-- Everything else is read only: IsComponentClass, GetContextByClass, GetStationModules, GetNumUpgradeSlots,
-- GetUpgradeSlotCurrentComponent, IsComponentOperational, IsSurfaceElement, GetObjectPositionInSector (the ship's
-- pose), GetPositionalOffset (a part's place in the sector's frame), GetDistanceBetween, GetSofttarget2,
-- GetComponentData.
--
-- Multiplayer: the rule runs on the player's own client; every flight input is this player's and is replayed in its
-- scope. A station's damage, and a destroyed station, are universal (every player's world). Kill credit is
-- faction.player's in coop, so any player's shots count for the mission's owner; GM_Destroy_Objects 5 re-points its
-- objective at the turrets on player 1's sector changes only (rml_destroy_components ChooseTarget): a player 2 whose
-- player 1 is elsewhere reads the station itself, and the bot then shoots its turrets first (what the mission wants)
-- but would go on to its modules (unlikely to finish with a fighter's guns; the mission fails if the station dies).
--
-- State: ctx.state.station_* (per mission; the learnt keys stay with the bot). Row words (MT_BOT ... action=...):
--   station_fight <station> [god] approach [autopilot] (other_sector|<metres>)
--   station_fight <station> [god] [autopilot_stalled] <kind> <part> left=<n> [autopilot_off] [retarget] way=<way>
--     d=<metres> off=<degrees> <nose> <speed> fire|hold_fire [next_way|skip] (or no_part: the objective's parts are
--     gone), with <nose> of try_key=<state>, keys=<learnt>, steer <direction> key=<state>, keys_swapped,
--     autopilot_to_part, autopilot_turning, autopilot_stop, autopilot_refused, blind, no_place, and <speed> of stop,
--     taps=<n>,
--     forward|slow|back taps=<n>
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

-- X4's pose of an object: metres in its space, radians (the stock helper's declaration).
if not pcall(ffi.typeof,'UIPosRot') then
 pcall(ffi.cdef,'typedef struct {float x,y,z,yaw,pitch,roll;} UIPosRot;')
end
for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'UniverseID GetContextByClass(UniverseID componentid, const char* classname, bool includeself);',
  'uint32_t GetNumStationModules(UniverseID stationid, bool includeconstructions, bool includewrecks);',
  'uint32_t GetStationModules(UniverseID* result, uint32_t resultlen, UniverseID stationid, bool includeconstructions, bool includewrecks);',
  'size_t GetNumUpgradeSlots(UniverseID destructibleid, const char* macroname, const char* upgradetypename);',
  'UniverseID GetUpgradeSlotCurrentComponent(UniverseID destructibleid, const char* upgradetypename, size_t slot);',
  'bool IsComponentOperational(UniverseID componentid);',
  'bool IsSurfaceElement(const UniverseID componentid);',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'UIPosRot GetPositionalOffset(UniverseID positionalid, UniverseID spaceid);',
  'typedef struct { UniverseID softtargetID; const char* softtargetConnectionName; uint32_t messageID; } SofttargetDetails2;',
  'SofttargetDetails2 GetSofttarget2(void);'}) do
 pcall(ffi.cdef,line)
end

-- Objective types (GetActiveObjectiveType) whose station or station part is fought.
M.STATION_OBJECTIVES={destroy=true,kill=true,attack=true,defeat=true,neutralize=true}
-- Objective types that name no action of their own (none read; objective.custom, as the Yaki plot's last chapter sets
-- on its Xenon group): the mission's fight words or a hostile target decide.
M.STATION_OBJECTIVES_OPEN={['']=true,custom=true}
-- The classes of a station's part the objective may name, and the kind each is fought as.
M.STATION_PART_CLASSES={
 {class='turret',kind='turret'},
 {class='missileturret',kind='turret'},
 {class='shieldgenerator',kind='shield'},
 {class='module',kind='module'},
}
-- A station's own parts in the order a person takes them: what shoots back first, then what shields, then the modules.
M.STATION_PART_ORDER={'turret','shield','module'}
M.STATION_TARGETS_MAX=80         -- objective targets read at most (GM_Destroy_Objects 5 asks for up to 40 turrets)
-- metres from the station's centre: nearer, the bot flies itself (the HUD lets a person pick a station's parts
-- within 9.8 km: targetsystem.lua detailTargetRange)
M.STATION_ENGAGE=8000
M.STATION_STALL=150              -- metres: an autopilot that stopped this little nearer (or less) has stalled
-- Distance bands to hold (metres), per kind of part, the first way's band first. A surface element's place is on the
-- hull; a module's and a station's are their centres, so their bands are wider.
M.STATION_BANDS={
 part={{min=1000,max=2000},{min=500,max=1000}},
 module={{min=1500,max=2600},{min=900,max=1500}},
 station={{min=2000,max=3500},{min=1200,max=2200}},
}
M.STATION_WAYS={'standoff','close'}
M.STATION_FIRE_MARGIN=500        -- metres beyond the band's far edge where the guns already fire
M.STATION_AIM_CONE=0.12          -- radians: the nose this near the part is on it (the aim assist's gimbals: 0.17)
M.STATION_FIRE_CONE=0.3          -- radians: the guns fire while the nose is this near the part
M.STATION_THRUST_CONE=0.35       -- radians: forward throttle only while the nose is this near the part
M.STATION_NEAR_FACTOR=2          -- within this many times the band's far edge the ship slows to M.STATION_TAPS_NEAR
M.STATION_TAPS_FAR=6             -- accelerate taps at most on the way to the band
M.STATION_TAPS_NEAR=2            -- accelerate taps at most near the band
M.STATION_TAPS_BACK=2            -- decelerate taps below zero when nearer than the band
M.STATION_TRY_READINGS=5         -- readings of fire without damage or progress before the next way
M.STATION_SKIP_READINGS=40       -- readings a part given up is left alone
M.STATION_RETARGET=3             -- readings between two soft target clicks while X4 shows another target
M.STATION_KEY_STOP=0x7b          -- the stop action: X4's speed setpoint to 0 (a replayed action of the stock record)
-- Candidate steering states, tapped one a reading to learn which turns the nose which way, until all four directions
-- are known: the stock options' "Steering: Digital" list begins with 4, 5, 2, 3 and then 112..115 (the input maps name
-- INPUT_STATE_STEER_LEFT/RIGHT/UP/DOWN; ego_gameoptions gameoptions.lua), all of them in the stock record's replay set
-- (players/input/pilot_stock.h pstk_replay_states).
M.STATION_STEER_KEYS={4,5,2,3,112,113,114,115}
M.STATION_TURN_MIN=0.004         -- radians a tap must turn the nose to count
M.STATION_ASK_TURN=0.02          -- radians an autopilot ask must turn the nose by the next reading to count as taken
M.STATION_AUTOPILOT_REFUSALS=2   -- refused autopilot asks before nothing points the nose any more
-- The Yaki plot's last chapter (ego_dlc_terran story_yaki.xml Ch23): its custom objective on the Xenon group, whose
-- action text (ReadText of this page and line) marks the step a fight even when one target is left.
M.STATION_CUSTOM_FIGHT_TEXTS={{page=30226,line=13010}}

local OPPOSITE={right='left',left='right',up='down',down='up'}
local STEER_DIRECTIONS={'right','left','up','down'}

-- ---------------------------------------------------------------------------------------------------------------------
-- Reads.

-- A function of ffi.C (or the tests' table), nil when X4 has none of that name.
local function c_function(ctx,name)
 local ok,found=pcall(function()
  return ctx.C[name]
 end)
 if ok then
  return found
 end
 return nil
end

-- A C function of X4's (a read): its answer, nil when it is missing or raises.
local function read_c(ctx,name,...)
 local found=c_function(ctx,name)
 if found==nil then
  return nil
 end
 local ok,value=pcall(found,...)
 if ok then
  return value
 end
 return nil
end

-- GetComponentData's answers for one component, nil when it cannot be read.
local function read_data(ctx,lua_id,...)
 local ok,first,second=pcall(ctx.env.GetComponentData,lua_id,...)
 if ok then
  return first,second
 end
 return nil
end

local function nonzero(id)
 local number=id~=nil and tonumber(id) or nil
 return number~=nil and number~=0
end

local function is_class(ctx,id,class)
 return read_c(ctx,'IsComponentClass',id,class)==true
end

-- Whether a component still works (a component X4 cannot answer for counts as working).
local function operational(ctx,id)
 return read_c(ctx,'IsComponentOperational',id)~=false
end

-- The component's context of a class (its sector, its station), nil for none.
local function context_of(ctx,component,class)
 local context=read_c(ctx,'GetContextByClass',component,class,false)
 if nonzero(context) then
  return context
 end
 return nil
end

local function same_id(first,second)
 return first~=nil and second~=nil and tonumber(first)==tonumber(second)
end

-- A number as whole text ('-' for none), for the rows and the feedback key.
local function whole(value)
 if type(value)=='number' then
  return tostring(math.floor(value))
 end
 return '-'
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Geometry: the sector's frame, metres and radians.

local function dot(first,second)
 return first.x*second.x+first.y*second.y+first.z*second.z
end

-- Three numbers of a pose or an offset, nil when one is missing.
local function point_of(offset)
 if offset==nil then
  return nil
 end
 local point={x=tonumber(offset.x),y=tonumber(offset.y),z=tonumber(offset.z)}
 if point.x==nil or point.y==nil or point.z==nil then
  return nil
 end
 return point
end

-- The player's ship's pose in its sector ({x, y, z, yaw, pitch, roll}), nil when X4 does not answer.
local function pose_of(ctx)
 local raw=read_c(ctx,'GetObjectPositionInSector',ctx.ship)
 local pose=point_of(raw)
 if pose==nil then
  return nil
 end
 pose.yaw=tonumber(raw.yaw)
 pose.pitch=tonumber(raw.pitch)
 pose.roll=tonumber(raw.roll) or 0
 if pose.yaw==nil or pose.pitch==nil then
  return nil
 end
 return pose
end

-- A component's place in the sector's frame, nil when X4 does not answer. A station's part is read by
-- GetPositionalOffset in the sector's frame: GetObjectPositionInSector of a part answers its place in its station (the
-- dock tests of 18 Nov read 88 km for a ship that was about to dock; native_gate_probe.lua tools.dock_gap).
local function place_of(ctx,component,sector)
 return point_of(read_c(ctx,'GetPositionalOffset',component,sector))
end

-- The ship's axes in the sector's frame for a pose: right, up and forward. The repo's audited pitch/yaw/roll
-- convention (tools/dev/portable_rotation_reference.py basis); its forward, (sin yaw cos pitch, sin pitch,
-- cos yaw cos pitch), is the one the probe's aim steers by (native_gate_probe.lua X4LAN_STOCK_AIM_AXES).
function M.station_axes(pose)
 local sin_pitch=math.sin(pose.pitch)
 local cos_pitch=math.cos(pose.pitch)
 local sin_yaw=math.sin(pose.yaw)
 local cos_yaw=math.cos(pose.yaw)
 local sin_roll=math.sin(pose.roll or 0)
 local cos_roll=math.cos(pose.roll or 0)
 local right={
  x=cos_roll*cos_yaw+sin_roll*sin_pitch*sin_yaw,
  y=-sin_roll*cos_pitch,
  z=-cos_roll*sin_yaw+sin_roll*sin_pitch*cos_yaw}
 local up={
  x=sin_roll*cos_yaw-cos_roll*sin_pitch*sin_yaw,
  y=cos_roll*cos_pitch,
  z=-sin_roll*sin_yaw-cos_roll*sin_pitch*cos_yaw}
 local forward={x=cos_pitch*sin_yaw,y=sin_pitch,z=cos_pitch*cos_yaw}
 return {right=right,up=up,forward=forward}
end

-- A direction seen from the nose: right (its yaw) and up (its pitch), and off, the whole angle from the nose (radians).
function M.station_angles(axes,direction)
 local ahead=dot(direction,axes.forward)
 local side=dot(direction,axes.right)
 local lift=dot(direction,axes.up)
 local flat=math.sqrt(ahead*ahead+side*side)
 local length=math.sqrt(flat*flat+lift*lift)
 local off=0
 if length>0 then
  off=math.acos(math.max(-1,math.min(1,ahead/length)))
 end
 return {right=math.atan2(side,ahead),up=math.atan2(lift,flat),off=off}
end

-- How the ship sees a component: {distance, right, up, off}; the angles are nil without the ship's pose or the place.
-- no_place: X4 answered the ship's pose but not the component's place.
local function look(ctx,geometry,component)
 local place=nil
 if geometry.pose then
  place=place_of(ctx,component,geometry.sector)
 end
 if place==nil then
  local distance=tonumber(read_c(ctx,'GetDistanceBetween',ctx.ship,component)) or -1
  return {distance=distance,no_place=geometry.pose~=nil}
 end
 local pose=geometry.pose
 local direction={x=place.x-pose.x,y=place.y-pose.y,z=place.z-pose.z}
 local view=M.station_angles(geometry.axes,direction)
 view.distance=math.sqrt(dot(direction,direction))
 return view
end

-- The fight's geometry this reading: the player's sector, whether the station is in it, the ship's pose and axes, and
-- the metres to the station's centre.
function M.station_geometry(ctx,fight)
 local sector=context_of(ctx,ctx.ship,'sector')
 local station_sector=context_of(ctx,fight.station,'sector')
 local geometry={sector=sector,same=same_id(sector,station_sector)}
 if not geometry.same then
  return geometry
 end
 geometry.pose=pose_of(ctx)
 if geometry.pose then
  geometry.axes=M.station_axes(geometry.pose)
 end
 geometry.distance=look(ctx,geometry,fight.station).distance
 return geometry
end

-- ---------------------------------------------------------------------------------------------------------------------
-- What the objective asks for: a station, or parts of one.

-- Whether the step's action text is one of M.STATION_CUSTOM_FIGHT_TEXTS (ReadText is a read of the game's texts).
local function custom_fight_text(ctx)
 local shown=ctx.objective_action_text or ''
 if shown=='' or type(ctx.env.ReadText)~='function' then
  return false
 end
 for _,entry in ipairs(M.STATION_CUSTOM_FIGHT_TEXTS) do
  local ok,text=pcall(ctx.env.ReadText,entry.page,entry.line)
  if ok and type(text)=='string' and text~='' and text==shown then
   return true
  end
 end
 return false
end

-- Whether the objective is a fight: X4's objective type, or with none named the mission's fight words, or a hostile
-- target of a group or of a known custom fight step, in a mission that is no scan, no delivery (those come to a
-- station they do not shoot) and no guard mission (patrol, protect, rescue: their hostiles are not the station). A
-- custom step on one hostile station alone (the Yaki plot's 'Investigate Station', Ch21_3) is not a fight.
function M.station_wants_fight(ctx)
 local kind=tostring(ctx.objective_type or ''):lower()
 if M.STATION_OBJECTIVES[kind] then
  return true
 end
 if not M.STATION_OBJECTIVES_OPEN[kind] then
  return false
 end
 if M.any(ctx.words,M.BOT_FIGHT_WORDS) then
  return true
 end
 local peaceful=M.any(ctx.words,M.BOT_SCAN_WORDS) or M.any(ctx.words,M.BOT_DOCK_WORDS)
 local guarding=M.any(ctx.words,M.BOT_GUARD_WORDS)
 if ctx.hostile~=true or peaceful or guarding then
  return false
 end
 local group=(tonumber(ctx.num_targets) or 0)>1
 return group or custom_fight_text(ctx)
end

-- The kind of a station's part ('turret', 'shield', 'module', 'surface' for another surface element), nil for none.
local function part_kind(ctx,component)
 for _,entry in ipairs(M.STATION_PART_CLASSES) do
  if is_class(ctx,component,entry.class) then
   return entry.kind
  end
 end
 if read_c(ctx,'IsSurfaceElement',component)==true then
  return 'surface'
 end
 return nil
end

-- One objective target as a station fight's: {station} for a station, {station, part={id, digits, kind}} for a part of
-- one, nil for anything else (a ship, a ship's part, a mine ...). A ship docked at a station sits inside the station's
-- hierarchy (the stock docked menu finds its station by the ship's container context), so a ship's engine or turret
-- has a station context then too: a part with a ship context is a ship's, docked or not.
local function classify(ctx,target)
 if is_class(ctx,target,'station') then
  return {station=target}
 end
 if context_of(ctx,target,'ship')~=nil then
  return nil
 end
 local kind=part_kind(ctx,target)
 if kind==nil then
  return nil
 end
 local station=context_of(ctx,target,'station')
 if station==nil or same_id(station,target) then
  return nil
 end
 return {station=station,part={id=target,digits=ctx.plain(target),kind=kind}}
end

-- Adds one objective target to the fights by station (a station of the player's own is nobody's to shoot).
local function add_target(ctx,fights,by_station,target)
 local found=classify(ctx,target)
 if found==nil then
  return
 end
 local digits=ctx.plain(found.station)
 local fight=by_station[digits]
 if fight==nil then
  local station_lua=ctx.lua_id(found.station)
  if read_data(ctx,station_lua,'isplayerowned')==true then
   return
  end
  fight={station=found.station,digits=digits,lua=station_lua}
  by_station[digits]=fight
  fights[#fights+1]=fight
 end
 if found.part then
  fight.parts=fight.parts or {}
  fight.parts[#fight.parts+1]=found.part
 end
end

-- Of the fights, the one fought already, else the nearest in the player's sector, else the first.
local function pick_fight(ctx,fights)
 local sector=context_of(ctx,ctx.ship,'sector')
 local best=nil
 local best_distance=nil
 for _,fight in ipairs(fights) do
  fight.same=same_id(sector,context_of(ctx,fight.station,'sector'))
  if fight.digits==ctx.state.station_current then
   return fight
  end
  if fight.same then
   local distance=tonumber(read_c(ctx,'GetDistanceBetween',ctx.ship,fight.station)) or -1
   if best==nil or distance<best_distance then
    best=fight
    best_distance=distance
   end
  end
 end
 return best or fights[1]
end

-- The station fight the objective asks for: {station, digits, lua, parts (nil: the station itself), same}, or nil.
function M.station_objective(ctx)
 local count=math.min(math.max(tonumber(ctx.num_targets) or 0,1),M.STATION_TARGETS_MAX)
 local fights={}
 local by_station={}
 for index=1,count do
  local target=read_c(ctx,'GetMissionIDObjectiveTarget',ctx.mid,index)
  if index==1 and not nonzero(target) then
   target=ctx.target
  end
  if nonzero(target) then
   add_target(ctx,fights,by_station,target)
  end
 end
 if #fights==0 then
  return nil
 end
 return pick_fight(ctx,fights)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- A station's parts.

-- The working modules of a station (no constructions, no wrecks), as the stock menus list them.
function M.station_modules(ctx,station)
 local count=tonumber(read_c(ctx,'GetNumStationModules',station,false,false)) or 0
 if count<=0 then
  return {}
 end
 local buffer=ffi.new('UniverseID[?]',count)
 local filled=tonumber(read_c(ctx,'GetStationModules',buffer,count,station,false,false)) or 0
 local modules={}
 for index=0,math.min(filled,count)-1 do
  local module=buffer[index]
  if nonzero(module) and operational(ctx,module) then
   modules[#modules+1]=module
  end
 end
 return modules
end

-- The working components in a holder's slots of one upgrade type (turret, shield), grouped slots included, as the stock
-- menus read a ship's or a module's loadout.
local function slot_components(ctx,holder,upgrade,kind,out,seen)
 local count=tonumber(read_c(ctx,'GetNumUpgradeSlots',holder,'',upgrade)) or 0
 for slot=1,count do
  local component=read_c(ctx,'GetUpgradeSlotCurrentComponent',holder,upgrade,slot)
  if nonzero(component) then
   local digits=ctx.plain(component)
   if not seen[digits] and operational(ctx,component) then
    seen[digits]=true
    out[#out+1]={id=component,digits=digits,kind=kind}
   end
  end
 end
end

-- A station's working parts by kind: {turret={...}, shield={...}, module={...}}, each part {id, digits, kind}.
function M.station_parts(ctx,station)
 local parts={turret={},shield={},module={}}
 local seen={}
 local holders={station}
 for _,module in ipairs(M.station_modules(ctx,station)) do
  local digits=ctx.plain(module)
  if not seen[digits] then
   seen[digits]=true
   holders[#holders+1]=module
   parts.module[#parts.module+1]={id=module,digits=digits,kind='module'}
  end
 end
 for _,holder in ipairs(holders) do
  slot_components(ctx,holder,'turret','turret',parts.turret,seen)
  slot_components(ctx,holder,'shield','shield',parts.shield,seen)
 end
 return parts
end

local function skipped(ctx,digits)
 local until_reading=ctx.state.station_skips[digits]
 return until_reading~=nil and ctx.readings<until_reading
end

-- The candidates in the order they are fought: the objective's working parts, or a station's own parts by kind and the
-- station itself last. A group marked hold is not passed by for the next one while one of its parts works (the
-- objective's own parts; a station's turrets, so that shots never go on to its modules while a turret stands).
local function part_groups(ctx,fight)
 if fight.parts then
  local working={hold=true}
  for _,part in ipairs(fight.parts) do
   if operational(ctx,part.id) then
    working[#working+1]=part
   end
  end
  return {working}
 end
 local parts=M.station_parts(ctx,fight.station)
 local groups={}
 for _,kind in ipairs(M.STATION_PART_ORDER) do
  local group=parts[kind]
  group.hold=kind=='turret'
  groups[#groups+1]=group
 end
 groups[#groups+1]={{id=fight.station,digits=fight.digits,kind='station'}}
 return groups
end

-- The part fought already while it is still a candidate, with the count of its group.
local function current_part(ctx,groups)
 local digits=ctx.state.station_part
 if digits==nil or skipped(ctx,digits) then
  return nil
 end
 for _,group in ipairs(groups) do
  for _,part in ipairs(group) do
   if part.digits==digits then
    return part,#group
   end
  end
 end
 return nil
end

-- How the nose is pointed: 'keys' (steering keys were learnt), 'autopilot' (X4's autopilot to the part), 'none' (the
-- autopilot refused parts in this mission); nil while the keys are not learnt yet.
local function pointing(state)
 if not state.station_learnt then
  return nil
 end
 if state.station_keys_found then
  return 'keys'
 end
 if state.station_autopilot_off then
  return 'none'
 end
 return 'autopilot'
end

-- A group's best candidate: the nearest, or with nothing to point the nose the one nearest the nose; with how many of
-- the group are left. nil when the group is empty or (honour_skips) every part of it is left alone.
local function best_of_group(ctx,group,geometry,honour_skips)
 local by_nose=pointing(ctx.state)=='none'
 local best=nil
 local best_score=nil
 local first=nil
 local left=0
 for _,part in ipairs(group) do
  if not (honour_skips and skipped(ctx,part.digits)) then
   left=left+1
   first=first or part
   local view=look(ctx,geometry,part.id)
   local score=by_nose and view.off or view.distance
   if score~=nil and score>=0 and (best_score==nil or score<best_score) then
    best=part
    best_score=score
   end
  end
 end
 if first==nil then
  return nil,0
 end
 return best or first,left
end

-- The group's parts are candidates again.
local function unskip(ctx,group)
 for _,part in ipairs(group) do
  ctx.state.station_skips[part.digits]=nil
 end
end

-- The first group's best candidate that is not left alone; a group marked hold whose parts are all left alone is
-- taken again from the start (third answer true) instead of going on to the next group.
local function best_part(ctx,groups,geometry)
 for _,group in ipairs(groups) do
  local part,left=best_of_group(ctx,group,geometry,true)
  if part then
   return part,left,false
  end
  if group.hold and #group>0 then
   unskip(ctx,group)
   part,left=best_of_group(ctx,group,geometry,false)
   return part,left,true
  end
 end
 return nil,0,false
end

-- The part to shoot, how many of its group are left, and whether skips were reset for it; nil when the objective's
-- parts are all gone.
function M.station_choose(ctx,fight,geometry)
 local groups=part_groups(ctx,fight)
 local part,left=current_part(ctx,groups)
 if part then
  return part,left,false
 end
 local reset=false
 part,left,reset=best_part(ctx,groups,geometry)
 if part==nil then
  ctx.state.station_skips={}    -- every part was given up: all of them are candidates again
  part,left=best_part(ctx,groups,geometry)
  reset=part~=nil
 end
 return part,left,reset
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The bot's state for a mission, a station, a part.

local function new_part(state,part)
 state.station_part=part and part.digits or nil
 state.station_way=1
 state.station_still=0
 state.station_key=nil
 state.station_asked=nil
end

local function new_station(state,digits)
 state.station_current=digits
 state.station_far=nil
 state.station_stalled=nil
 new_part(state,nil)
end

local function fresh(ctx,fight)
 local state=ctx.state
 if state.station_mission~=ctx.mission.id then
  state.station_mission=ctx.mission.id
  state.station_skips={}
  state.station_refusals=0
  state.station_autopilot_off=nil
  state.station_taps=0
  state.station_pointing=nil
  state.station_flying=nil
  if state.station_learnt and not state.station_keys_found then
   -- the last learning found no steering key (the autopilot may still have turned the ship, or a tap was not read):
   -- learnt again once in each new mission
   state.station_learnt=nil
   state.station_probe=nil
  end
  new_station(state,nil)
 end
 if state.station_current~=fight.digits then
  new_station(state,fight.digits)
 end
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Flight.

-- X4's stop key: the speed setpoint to 0, which the count of taps knows from now on.
local function stop_key(ctx)
 ctx.tools.gate.pilot_stock_inject('action',M.STATION_KEY_STOP,0)
 ctx.state.station_taps=0
 ctx.state.station_synced=true
 ctx.state.taps=0          -- the close-in's own count of accelerate taps: the setpoint is 0 now
end

local function stop_autopilot(ctx)
 local state=ctx.state
 ctx.env.StopAutoPilot()
 state.station_pointing=nil
 state.station_flying=nil
 state.follow=nil
 stop_key(ctx)
end

-- God once per mission and ship: X4's minimum hull on the player's ship (MD God): the turrets cannot kill it.
local function god(ctx,words)
 local state=ctx.state
 local key=ctx.mission.id..'/'..ctx.plain(ctx.ship)
 if state.station_god==key then
  return
 end
 state.station_god=key
 ctx.cheat('God',{ship=ctx.lua_id(ctx.ship)})
 words[#words+1]='god'
end

-- X4's autopilot to the station, asked again only when it stopped or flies elsewhere (the approach rule's own flight to
-- the station counts).
local function fly_to_station(ctx,fight)
 local state=ctx.state
 local flying=ctx.C.IsAutoPilotActive() and (state.station_flying==fight.digits or state.follow==fight.digits)
 if flying then
  return false
 end
 state.station_flying=fight.digits
 state.follow=nil
 ctx.env.StartAutoPilot(fight.lua)
 return true
end

local function approach(ctx,fight,words)
 ctx.guns(false)
 words[#words+1]='approach'
 if fly_to_station(ctx,fight) then
  words[#words+1]='autopilot'
 end
end

-- Farther than M.STATION_ENGAGE from the station's centre: the autopilot flies there, until X4's autopilot stops by
-- itself without coming nearer (it stops at its own distance from a station); from then on the bot flies itself.
local function still_far(ctx,fight,geometry,words)
 local state=ctx.state
 local distance=geometry.distance
 if distance<0 or distance<=M.STATION_ENGAGE or state.station_stalled then
  return false
 end
 local was=state.station_far
 if was and not ctx.C.IsAutoPilotActive() and distance>=was-M.STATION_STALL then
  state.station_stalled=true
  words[#words+1]='autopilot_stalled'
  return false
 end
 state.station_far=distance
 approach(ctx,fight,words)
 words[#words+1]=whole(distance)
 return true
end

-- An autopilot that is not this part's pointing flight ends when the bot flies itself near the station.
local function leave_other_autopilot(ctx,part,words)
 local state=ctx.state
 if not ctx.C.IsAutoPilotActive() or state.station_pointing==part.digits then
  return
 end
 stop_autopilot(ctx)
 words[#words+1]='autopilot_off'
end

-- What the last reading's steering tap did: a learning tap's turn names its key's direction; a steering tap that turned
-- the other way swaps its key with the opposite one, else its turn refines that key's turn per tap.
local function learn_key(keys,key,turn)
 local yaw=turn.right
 local pitch=turn.up
 local size=math.max(math.abs(yaw),math.abs(pitch))
 if size<M.STATION_TURN_MIN then
  return        -- the nose did not turn: no steering key (a strafe or roll key, or none)
 end
 local direction=nil
 if math.abs(yaw)>=math.abs(pitch) then
  direction=yaw>0 and 'right' or 'left'
 else
  direction=pitch>0 and 'up' or 'down'
 end
 if keys[direction]==nil then
  keys[direction]=key
  keys.turn[key]=size
 end
end

local function adjust_key(keys,tapped,turn,words)
 local sideways=tapped.direction=='right' or tapped.direction=='left'
 local amount=sideways and turn.right or turn.up
 local wanted=(tapped.direction=='right' or tapped.direction=='up') and 1 or -1
 if math.abs(amount)<M.STATION_TURN_MIN then
  return
 end
 if amount*wanted<0 then
  local other=OPPOSITE[tapped.direction]
  keys[tapped.direction]=keys[other]
  keys[other]=tapped.key
  words[#words+1]='keys_swapped'
  return
 end
 local known=keys.turn[tapped.key] or math.abs(amount)
 keys.turn[tapped.key]=(known+math.abs(amount))/2
end

local function learn_from_last(ctx,geometry,words)
 local state=ctx.state
 local tapped=state.station_tapped
 state.station_tapped=nil
 if tapped==nil then
  return
 end
 -- a tap of an older reading (another rule answered since, or no pose now) says nothing about that key: a learning
 -- tap is tried again
 if tapped.reading~=ctx.readings-1 or geometry.pose==nil then
  if tapped.learning then
   state.station_probe.next=math.max(1,state.station_probe.next-1)
  end
  return
 end
 -- where the nose points now, seen from the nose as it was at the tap
 local turn=M.station_angles(M.station_axes(tapped.pose),geometry.axes.forward)
 if tapped.learning then
  learn_key(state.station_keys,tapped.key,turn)
  return
 end
 adjust_key(state.station_keys,tapped,turn,words)
end

local function keys_text(keys)
 local parts={}
 for _,direction in ipairs(STEER_DIRECTIONS) do
  if keys[direction] then
   parts[#parts+1]=direction..':'..keys[direction]
  end
 end
 if #parts==0 then
  return 'none'
 end
 return table.concat(parts,',')
end

local function all_directions(keys)
 for _,direction in ipairs(STEER_DIRECTIONS) do
  if keys[direction]==nil then
   return false
  end
 end
 return true
end

-- The steering keys, learnt as a person learns them: each candidate tapped once, one a reading, its turn read at the
-- next (learn_from_last), until every direction has its key. Returns true while a candidate was tapped this reading;
-- when they are learnt the keys point the nose, or X4's autopilot does when none turned it. The keys stay learnt for
-- the bot's later missions.
local function learn_keys(ctx,geometry,words)
 local state=ctx.state
 local probe=state.station_probe
 if probe==nil then
  probe={next=1}
  state.station_probe=probe
  state.station_keys={turn={}}
 end
 local key=M.STATION_STEER_KEYS[probe.next]
 if key==nil or all_directions(state.station_keys) then
  local found=keys_text(state.station_keys)
  state.station_learnt=true
  state.station_keys_found=found~='none'
  words[#words+1]='keys='..found
  return false
 end
 probe.next=probe.next+1
 ctx.tap(key)
 state.station_tapped={key=key,pose=geometry.pose,reading=ctx.readings,learning=true}
 words[#words+1]='try_key='..key
 return true
end

-- One steering tap toward the part, the axis further off first: 'tapped', 'small' (the part is within half a tap's
-- turn: the aim assist's), or 'no_key' (no key for that direction).
local function steer(ctx,geometry,view,words)
 local state=ctx.state
 local keys=state.station_keys
 local axes={{error=view.right,positive='right',negative='left'},{error=view.up,positive='up',negative='down'}}
 if math.abs(view.up)>math.abs(view.right) then
  axes={axes[2],axes[1]}
 end
 local answer='small'
 for _,axis in ipairs(axes) do
  local size=math.abs(axis.error)
  if size>M.STATION_AIM_CONE then
   local direction=axis.error>0 and axis.positive or axis.negative
   local key=keys[direction]
   if key==nil then
    answer='no_key'
   elseif size>=(keys.turn[key] or 0)/2 then
    ctx.tap(key)
    state.station_tapped={key=key,pose=geometry.pose,reading=ctx.readings,direction=direction}
    words[#words+1]='steer '..direction..' key='..key
    return 'tapped'
   end
  end
 end
 return answer
end

-- X4's autopilot to the part turns the ship onto it (a person's Shift+A on a targeted part; whether X4 flies to a
-- turret is unproven live). The ask is checked at the next reading (check_ask).
local function point_by_autopilot(ctx,part,view,words)
 local state=ctx.state
 state.station_pointing=part.digits
 state.station_flying=part.digits
 state.follow=nil
 state.station_asked={off=view.off,distance=view.distance,digits=part.digits}
 ctx.env.StartAutoPilot(ctx.lua_id(part.id))
 words[#words+1]='autopilot_to_part'
end

-- An autopilot asked to the part that is not on now and turned the nose no nearer (nor took the ship nearer) was
-- refused; after M.STATION_AUTOPILOT_REFUSALS of those it is not asked for a part again in this mission.
-- Without angles (no place) only the distance tells.
local function check_ask(ctx,part,view,words)
 local state=ctx.state
 local asked=state.station_asked
 state.station_asked=nil
 if asked==nil or asked.digits~=part.digits or ctx.C.IsAutoPilotActive() then
  return
 end
 if view.off==nil and not view.no_place then
  return            -- no pose: nothing to judge by
 end
 local turned=0
 if asked.off~=nil and view.off~=nil then
  turned=asked.off-view.off
 end
 local closed=asked.distance-view.distance
 if turned>=M.STATION_ASK_TURN or closed>=M.STATION_STALL then
  return
 end
 state.station_pointing=nil
 state.station_refusals=(state.station_refusals or 0)+1
 words[#words+1]='autopilot_refused'
 if state.station_refusals>=M.STATION_AUTOPILOT_REFUSALS then
  state.station_autopilot_off=true
 end
end

-- The autopilot that points the nose ends once the nose is on the part near the band, or the ship is inside the band.
local function end_pointing(ctx,part,view,band,words)
 local state=ctx.state
 if not ctx.C.IsAutoPilotActive() or state.station_pointing~=part.digits then
  return false
 end
 local aimed=view.off~=nil and view.off<=M.STATION_AIM_CONE
 local near=view.distance<=band.max+M.STATION_FIRE_MARGIN
 if (aimed and near) or view.distance<=band.max then
  stop_autopilot(ctx)
  words[#words+1]='autopilot_stop'
  return true
 end
 return false
end

-- With nothing to point the nose: the autopilot to the station takes the ship nearer while the part is beyond the band.
local function approach_blind(ctx,fight,part,view,band,words)
 local state=ctx.state
 words[#words+1]='blind'
 if view.distance<=band.max then
  return
 end
 if fly_to_station(ctx,fight) then
  words[#words+1]='autopilot'
 end
 state.station_pointing=part.digits
end

-- X4 answers the ship's pose but not the part's place (GetPositionalOffset gave nothing): no angles to steer by. Inside
-- the band the guns fire where the nose points (the feedback moves on when they miss); beyond it X4's autopilot flies
-- to the part, or once it was refused, the autopilot to the station takes the ship nearer (blind).
local function point_without_place(ctx,fight,part,view,band,words)
 local state=ctx.state
 words[#words+1]='no_place'
 if end_pointing(ctx,part,view,band,words) then
  return false
 end
 if view.distance<0 or view.distance<=band.max then
  return false
 end
 if ctx.C.IsAutoPilotActive() and state.station_pointing==part.digits then
  words[#words+1]='autopilot_turning'
  return false
 end
 if state.station_autopilot_off then
  approach_blind(ctx,fight,part,view,band,words)
  return false
 end
 point_by_autopilot(ctx,part,view,words)
 return false
end

-- Points the nose at the part, one way a reading. Returns true when the bot's key slot (ctx.tap) was used.
local function point(ctx,fight,part,geometry,view,band,words)
 local state=ctx.state
 learn_from_last(ctx,geometry,words)
 check_ask(ctx,part,view,words)
 if view.no_place then
  return point_without_place(ctx,fight,part,view,band,words)
 end
 if view.off==nil then
  return false          -- no pose: nothing to point by (the guns fire within reach)
 end
 if not state.station_learnt and learn_keys(ctx,geometry,words) then
  return true
 end
 if end_pointing(ctx,part,view,band,words) or view.off<=M.STATION_AIM_CONE then
  return false
 end
 if ctx.C.IsAutoPilotActive() and state.station_pointing==part.digits then
  words[#words+1]='autopilot_turning'      -- X4's autopilot turns the ship onto the part: no key meanwhile
  return false
 end
 local mode=pointing(state)
 if mode=='none' then
  approach_blind(ctx,fight,part,view,band,words)
  return false
 end
 if mode=='keys' then
  local answer=steer(ctx,geometry,view,words)
  if answer~='no_key' or state.station_autopilot_off then
   return answer=='tapped'
  end
 end
 point_by_autopilot(ctx,part,view,words)
 return false
end

-- The accelerate taps wanted at this distance from the part (below zero: backwards).
local function wanted_taps(view,band)
 local distance=view.distance
 if distance<0 then
  return 0
 end
 if distance<band.min then
  return -M.STATION_TAPS_BACK
 end
 if distance<=band.max then
  return 0
 end
 local nose_off=view.off~=nil and view.off>M.STATION_THRUST_CONE
 if nose_off then
  return 0              -- forward only with the nose on the part: the ship flies where its nose points
 end
 if distance<=band.max*M.STATION_NEAR_FACTOR then
  return M.STATION_TAPS_NEAR
 end
 return M.STATION_TAPS_FAR
end

-- The speed by the throttle keys, one tap a reading (none while the autopilot flies or a steering tap used the key):
-- toward the band, the stop key inside it, backwards when nearer. The first reading the station fight flies the ship
-- (or the first after another rule flew it) is the stop key: X4's setpoint is then the one the count of taps knows.
local function throttle(ctx,view,band,key_used,words)
 local state=ctx.state
 if ctx.C.IsAutoPilotActive() then
  return
 end
 if not state.station_synced then
  stop_key(ctx)
  words[#words+1]='stop'
  return
 end
 local level=state.station_taps or 0
 local wanted=wanted_taps(view,band)
 if wanted==level then
  words[#words+1]='taps='..level
  return
 end
 if wanted==0 or (wanted<0 and level>0) or (wanted>0 and level<0) then
  stop_key(ctx)
  words[#words+1]='stop'
  return
 end
 if key_used then
  words[#words+1]='taps='..level
  return
 end
 if wanted>level then
  ctx.tap(M.BOT_KEY_ACCELERATE)
  state.station_taps=level+1
  words[#words+1]='forward taps='..state.station_taps
  return
 end
 ctx.tap(M.BOT_KEY_DECELERATE)
 state.station_taps=level-1
 if wanted<0 then
  words[#words+1]='back taps='..state.station_taps
 else
  words[#words+1]='slow taps='..state.station_taps
 end
end

-- The guns while the part is in reach and the nose near it (without a pose: in reach).
local function fire(ctx,view,band)
 local in_reach=view.distance>=0 and view.distance<=band.max+M.STATION_FIRE_MARGIN
 local aimed=view.off==nil or view.off<=M.STATION_FIRE_CONE
 local firing=in_reach and aimed
 ctx.guns(firing)
 return firing
end

-- The part becomes the soft target (SetSofttarget(part, ''), as the interact menu's "Target" on a surface element or a
-- module): once per part, and again every M.STATION_RETARGET readings while X4 shows another. The fight rule's own
-- target is let go, so that it targets again when it answers.
local function click(ctx,part,words)
 local state=ctx.state
 if state.station_targeted==part.digits then
  local shown=read_c(ctx,'GetSofttarget2')
  local other=shown~=nil and not same_id(shown.softtargetID,part.id)
  local waited=ctx.readings-(state.station_targeted_at or 0)
  if not other or waited<M.STATION_RETARGET then
   return
  end
  words[#words+1]='retarget'
 end
 state.station_targeted=part.digits
 state.station_targeted_at=ctx.readings
 state.target=nil
 ctx.C.SetSofttarget(part.id,'')
end

-- The shield of what holds a surface element: its module, else its station (a station's turret has no shield of its
-- own; fire on the shield bubble around it lands there). nil for a module or a station (their own shield is read).
local function holder_shield(ctx,fight,part)
 if part.kind=='module' or part.kind=='station' then
  return nil
 end
 local holder=context_of(ctx,part.id,'module') or fight.station
 local _,shield=read_data(ctx,ctx.lua_id(holder),'hullpercent','shieldpercent')
 return shield
end

-- Fire that leaves the part's hull and shield, its holder's shield and the objective where they were: the next way,
-- then the next part.
local function feedback(ctx,fight,part,firing,words)
 local state=ctx.state
 local hull,shield=read_data(ctx,ctx.lua_id(part.id),'hullpercent','shieldpercent')
 local key=table.concat({
  tostring(ctx.progress),
  tostring(ctx.num_targets),
  part.digits,
  whole(hull),
  whole(shield),
  whole(holder_shield(ctx,fight,part))},'|')
 if state.station_key~=key then
  state.station_key=key
  state.station_still=0
  return
 end
 if not firing then
  return
 end
 state.station_still=state.station_still+1
 if state.station_still<M.STATION_TRY_READINGS then
  return
 end
 state.station_still=0
 if state.station_way<#M.STATION_WAYS then
  state.station_way=state.station_way+1
  words[#words+1]='next_way'
  return
 end
 state.station_skips[part.digits]=ctx.readings+M.STATION_SKIP_READINGS
 state.station_part=nil
 words[#words+1]='skip'
end

local function band_of(part,way)
 local kind='part'
 if part.kind=='module' or part.kind=='station' then
  kind=part.kind
 end
 return M.STATION_BANDS[kind][way]
end

local function view_words(view,words)
 words[#words+1]='d='..whole(view.distance)
 if view.off then
  words[#words+1]='off='..whole(math.deg(view.off))
 else
  words[#words+1]='off=-'
 end
end

-- Near the station: the part, the nose, the speed, the guns, the feedback.
local function engage(ctx,fight,geometry,words)
 local state=ctx.state
 if state.station_engaged_at~=ctx.readings-1 then
  state.station_synced=false      -- another rule (or the approach) flew the ship at the last reading
 end
 state.station_engaged_at=ctx.readings
 local part,left,reset=M.station_choose(ctx,fight,geometry)
 if part==nil then
  ctx.guns(false)
  words[#words+1]='no_part'
  return
 end
 if reset then
  words[#words+1]='skips_reset'
 end
 if state.station_part~=part.digits then
  new_part(state,part)
 end
 words[#words+1]=part.kind
 words[#words+1]=part.digits
 words[#words+1]='left='..left
 leave_other_autopilot(ctx,part,words)
 click(ctx,part,words)
 local view=look(ctx,geometry,part.id)
 local band=band_of(part,state.station_way)
 words[#words+1]='way='..M.STATION_WAYS[state.station_way]
 view_words(view,words)
 local key_used=point(ctx,fight,part,geometry,view,band,words)
 throttle(ctx,view,band,key_used,words)
 local firing=fire(ctx,view,band)
 if firing then
  words[#words+1]='fire'
 else
  words[#words+1]='hold_fire'
 end
 feedback(ctx,fight,part,firing,words)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rule.

M.rule{name='station_fight',order=240,
 when=function(ctx)
  if ctx.kind~='object' or not ctx.has_ship then
   return false
  end
  if type(ctx.is_docked)~='function' or not M.station_wants_fight(ctx) or ctx.is_docked() then
   return false
  end
  local fight=M.station_objective(ctx)
  ctx.state.station_fight=fight
  if fight==nil then
   return false
  end
  return fight.parts~=nil or fight.same
 end,
 act=function(ctx)
  local fight=ctx.state.station_fight
  fresh(ctx,fight)
  local words={'station_fight',fight.digits}
  god(ctx,words)
  local geometry=M.station_geometry(ctx,fight)
  if not geometry.same then
   approach(ctx,fight,words)
   words[#words+1]='other_sector'
   return table.concat(words,' ')
  end
  if not still_far(ctx,fight,geometry,words) then
   engage(ctx,fight,geometry,words)
  end
  return table.concat(words,' ')
 end}
