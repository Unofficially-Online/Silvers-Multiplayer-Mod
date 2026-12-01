-- The motion reader (a reader of the mission bot, tools/dev/native_gate_mission_bot.lua; order 30): whether the
-- player's ship still moves, read the way the target monitor and the map read a ship.
--   ctx.motion  {autopilot=<bool>, speed=<m/s or nil>, x=, y=, z= (m in its sector, or nil)}
-- Its words in the bot's row: ap=<0|1> speed=<m/s> pos=<x>,<y>,<z> (km in its sector, one decimal); '-' for a value
-- X4 did not give. Why (23 Nov, run 20261123-220428, gm:GM_DeployInPlace:1 with two players): player 2's guidance
-- autopilot read active for 5,000 ticks after the objective said the ship had arrived, so the place rule never said
-- 'arrived', and no row could tell whether the ship still flew or stood with the autopilot on.
-- Read only, the client's own ship: IsAutoPilotActive, GetComponentDetails and GetObjectPositionInSector change nothing.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef uint64_t UniverseID;',
  'typedef struct { const char* name; float hull; float shield; int speed; bool hasShield; } ComponentDetails;',
  'typedef struct { float x; float y; float z; float yaw; float pitch; float roll; } UIPosRot;',
  'ComponentDetails GetComponentDetails(const UniverseID componentid, const char*const connectionname);',
  'UIPosRot GetObjectPositionInSector(UniverseID objectid);',
  'bool IsAutoPilotActive(void);'}) do
 pcall(ffi.cdef,line)
end

-- they change at every reading: a row is written for them only now and then (M.BOT_ROW_EVERY)
M.BOT_ROW_VOLATILE.ap=true
M.BOT_ROW_VOLATILE.speed=true
M.BOT_ROW_VOLATILE.pos=true

local function km(value)
 return string.format('%.1f',value/1000)
end

M.reader{name='motion',order=30,read=function(ctx)
 local C=ctx.C
 local motion={autopilot=false}
 ctx.motion=motion
 if not M.reading(ctx) then
  return
 end
 local ok,active=pcall(C.IsAutoPilotActive)
 motion.autopilot=ok and active==true
 local ship=ctx.own_ship()
 if ship~=nil and tonumber(ship)~=0 then
  local ok2,details=pcall(C.GetComponentDetails,ship,'')
  if ok2 and details~=nil then
   motion.speed=tonumber(details.speed)
  end
  local ok3,place=pcall(C.GetObjectPositionInSector,ship)
  if ok3 and place~=nil then
   motion.x,motion.y,motion.z=tonumber(place.x),tonumber(place.y),tonumber(place.z)
  end
 end
 ctx.row_extra[#ctx.row_extra+1]='ap='..(motion.autopilot and '1' or '0')
 ctx.row_extra[#ctx.row_extra+1]='speed='..(motion.speed and tostring(motion.speed) or '-')
 ctx.row_extra[#ctx.row_extra+1]='pos='..(motion.x and (km(motion.x)..','..km(motion.y)..','..km(motion.z)) or '-')
end}
