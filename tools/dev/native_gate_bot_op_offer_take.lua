-- Plan op offer_take (the mission bot's op registry, X4LAN_MISSION_BOT.op in native_gate_mission_bot.lua): this
-- client's player takes the offer whose name is a stock text, named in the plan by its text id, so the plan holds no
-- game text and works in every language:
--     {tick,'offer_take',PAGE,ID[,WAY[,GROUP]]}
--   PAGE, ID  the text id of the offer's name ({30211,6000} ...): ReadText(PAGE,ID) on this client at run time. Its
--             placeholders (%s, %1 .. %9, $WORD$) stand for any text, so a name made from a pattern matches too.
--             PAGE 0: any name (with WAY 'thread' or a GROUP: the group's thread offer, whatever its name).
--   WAY       'accept' (the default): the offer's accept, as the map's and the briefing's Accept button send it
--             (SignalObject(actor, 'accept', offer));
--             'thread': the same, among thread offers only (a guild's or a war subscription's thread: the offer's
--             threadtype is sequential or parallel), so the group's other offers of the same name stay;
--             'button': the briefing's interaction button (MissionBriefingInteractButtonClicked, as the briefing and
--             the map call it) on the matching offer, or, when no offer matches, on the matching mission of this
--             player (by its name, or by the button's own text: a Construct Defence or terraforming step that waits
--             on it). Only where the briefing shows a button (GetMissionBriefingButton is not empty).
--   GROUP     a mission group id (GetMissionGroupDetails2: e.g. a guild's or a war front's group), not game text:
--             only offers of that group.
-- An exact name wins over a pattern match; then the lists' order (the briefing board's offers, then the others').
-- An accept or thread take is done once per (PAGE, ID, WAY, GROUP) on this client: the same entry again (a plan that
-- asks every 150 ticks until the guild's contact offers the thread, because X4 offers threads only after the
-- subscribe signal or a sector change) answers 'done' and takes nothing more. A button is clicked at every entry.
-- An offer without an actor is taken in a talk: named ('talk ...'), not taken.
-- Results (the row's result=): 'accepted <type> <faction> <name> id=<offer>[ thread=<threadtype>][ group=<group>]',
--   'button offer|mission <name> id=<id>', 'talk <type> <name>', 'done <key>', 'none text=<page>:<id> offers=<n>',
--   'no_text <page>:<id>', 'no_button <name>'.
--
-- NOT CANONICAL: a person's call on this client, in this player's plan only. It decides from this client's own UI (its
-- offer lists and its language's text); the world changes only through calls the UI replay captures and every client
-- replays in this player's scope: the Lua global SignalObject (K.GLOBALS, the events family; the 'accept' carries the
-- offer's cue, mapped with the missions family, and with missions per player it claims the offer's cue tree for this
-- player first) and the FFI MissionBriefingInteractButtonClicked (the missions family, players/missions/ui_missions.h). Every
-- other call here only reads. Unscoped, as the other accept ops (offer_accept_named, chain_take).
local BOT=X4LAN_MISSION_BOT
local ffi=require('ffi')

BOT.OFFER_TAKE_CDEFS={
 'typedef struct { const char* id; const char* name; bool isstory; } MissionGroupDetails2;',
 'MissionGroupDetails2 GetMissionGroupDetails2(uint64_t missionid);',
 'const char* GetMissionBriefingButton(uint64_t missionid);',
 'void MissionBriefingInteractButtonClicked(uint64_t missionid);'}
BOT.OFFER_TAKE_WAYS={accept=true,thread=true,button=true}
BOT.OFFER_TAKE_LONG_PIECE=3     -- letters a literal piece needs, so that a text of placeholders alone matches nothing
BOT.OFFER_TAKE_EXACT=2          -- match ranks: the same text, every literal piece in order, none
BOT.OFFER_TAKE_PATTERN=1
BOT.OFFER_TAKE_NONE=0
local PLACEHOLDER='\1'          -- stands for a placeholder while a text is cut into its literal pieces

local declared=false
local function declare()
 if declared then
  return
 end
 declared=true
 for _,line in ipairs(BOT.OFFER_TAKE_CDEFS) do
  pcall(ffi.cdef,line)      -- already declared by the probe or a stock menu: that declaration stays
 end
end

-- A C string (or a Lua string, as the tests give) as Lua text; '' for none.
local function text_of(value)
 if type(value)=='string' then
  return value
 end
 if value==nil then
  return ''
 end
 local ok,text=pcall(ffi.string,value)
 if ok then
  return text
 end
 return ''
end

-- Blanks collapsed and trimmed.
local function normal(text)
 local collapsed=tostring(text or ''):gsub('%s+',' ')
 collapsed=collapsed:gsub('^ ','')
 collapsed=collapsed:gsub(' $','')
 return collapsed
end

local function digits(id)
 return tostring(id):match('(%d+)') or '0'
end

-- A name as one word of a row (blanks as _).
local function row_word(text)
 local joined=normal(text):gsub(' ','_')
 return joined
end

-- The literal pieces of a stock text between its placeholders (%1 .. %9, %s, $WORD$), without its escapes, in order.
function BOT.offer_take_pieces(text)
 local cut=normal(text):gsub('\\(.)','%1')
 cut=cut:gsub('%%%d',PLACEHOLDER)
 cut=cut:gsub('%%[sdif]',PLACEHOLDER)
 cut=cut:gsub('%$[%w_]+%$',PLACEHOLDER)
 local pieces={}
 for piece in cut:gmatch('[^'..PLACEHOLDER..']+') do
  piece=normal(piece)
  if piece~='' then
   pieces[#pieces+1]=piece
  end
 end
 return pieces
end

-- How well an offer's name matches the stock text: BOT.OFFER_TAKE_EXACT, BOT.OFFER_TAKE_PATTERN (every literal piece
-- in order, one of them BOT.OFFER_TAKE_LONG_PIECE letters or more) or BOT.OFFER_TAKE_NONE.
function BOT.offer_take_match(name,text)
 local have=normal(name)
 local wanted=normal(text)
 if wanted=='' then
  return BOT.OFFER_TAKE_NONE
 end
 if have==wanted then
  return BOT.OFFER_TAKE_EXACT
 end
 local long=false
 local at=1
 for _,piece in ipairs(BOT.offer_take_pieces(wanted)) do
  local first,last=have:find(piece,at,true)
  if not first then
   return BOT.OFFER_TAKE_NONE
  end
  at=last+1
  long=long or #piece>=BOT.OFFER_TAKE_LONG_PIECE
 end
 if long then
  return BOT.OFFER_TAKE_PATTERN
 end
 return BOT.OFFER_TAKE_NONE
end

-- An offer's threadtype ('' for a single mission): GetMissionOfferDetails' 4th answer, as the briefing reads it.
local function offer_threadtype(tools,offer)
 local details={tools.env.GetMissionOfferDetails(tools.env.ConvertStringToLuaID(offer.id))}
 return tostring(details[4] or '')
end

-- An offer's or a mission's group id ('' for none).
local function group_of(tools,id)
 local ok,details=pcall(function()
  return tools.C.GetMissionGroupDetails2(tools.env.ConvertStringTo64Bit(digits(id)))
 end)
 if ok and details~=nil then
  return text_of(details.id)
 end
 return ''
end

-- The text of a briefing's interaction button ('' for no button).
local function button_text(tools,id)
 local ok,value=pcall(function()
  return tools.C.GetMissionBriefingButton(tools.env.ConvertStringTo64Bit(digits(id)))
 end)
 if ok then
  return text_of(value)
 end
 return ''
end

-- The best matching offer of this client's lists, {offer, threadtype, group} or nil, and how many offers there were.
-- text nil: any name (a pattern match).
local function best_offer(tools,text,way,group)
 local best=nil
 local best_rank=BOT.OFFER_TAKE_NONE
 local offers=tools.missions.offers()
 for _,offer in ipairs(offers) do
  local rank=BOT.OFFER_TAKE_PATTERN
  if text then
   rank=BOT.offer_take_match(offer.name,text)
  end
  if rank>best_rank then
   local threadtype=offer_threadtype(tools,offer)
   local offer_group=group_of(tools,offer.id)
   local kind_ok=way~='thread' or threadtype~=''
   local group_ok=group==nil or offer_group==group
   if kind_ok and group_ok then
    best={offer=offer,threadtype=threadtype,group=offer_group}
    best_rank=rank
   end
  end
 end
 return best,#offers
end

-- The best matching mission of this player's list that has a briefing button: by its name, else by the button's own
-- text. {id, name} or nil.
local function best_mission(tools,text)
 local env=tools.env
 local best=nil
 local best_rank=BOT.OFFER_TAKE_NONE
 for i=1,tonumber(env.GetNumMissions()) or 0 do
  local id,name=env.GetMissionDetails(i)
  local button=button_text(tools,id)
  if button~='' then
   local rank=BOT.offer_take_match(name,text)*2      -- a name match wins over a button text match
   if rank==BOT.OFFER_TAKE_NONE then
    rank=BOT.offer_take_match(button,text)
   end
   if rank>best_rank then
    best={id=digits(id),name=tostring(name)}
    best_rank=rank
   end
  end
 end
 return best
end

-- The briefing's interaction button on the matching offer, else on the matching mission.
local function take_by_button(tools,text,group,text_id)
 local found,count=best_offer(tools,text,'button',group)
 if found then
  local offer=found.offer
  if button_text(tools,offer.id)=='' then
   return 'no_button '..row_word(offer.name)
  end
  tools.C.MissionBriefingInteractButtonClicked(tools.env.ConvertStringTo64Bit(offer.id))
  return 'button offer '..row_word(offer.name)..' id='..offer.id
 end
 local mission=nil
 if text then
  mission=best_mission(tools,text)
 end
 if mission then
  tools.C.MissionBriefingInteractButtonClicked(tools.env.ConvertStringTo64Bit(mission.id))
  return 'button mission '..row_word(mission.name)..' id='..mission.id
 end
 return 'none text='..text_id..' offers='..count
end

-- The accept of the matching offer (its actor's 'accept' signal, as the stock Accept buttons send it): whether it
-- was taken, and the row.
local function take_by_accept(tools,text,way,group,text_id)
 local found,count=best_offer(tools,text,way,group)
 if not found then
  return false,'none text='..text_id..' offers='..count
 end
 local offer=found.offer
 if not offer.actor then
  return false,'talk '..offer.kind..' '..row_word(offer.name)
 end
 tools.missions.marked=tools.missions.marked or {}
 tools.missions.marked[offer.id]=true      -- taken: a later chain_take does not take it again
 tools.env.SignalObject(offer.actor,'accept',tools.env.ConvertStringToLuaID(offer.id))
 local row='accepted '..offer.kind..' '..offer.faction..' '..row_word(offer.name)..' id='..offer.id
 if found.threadtype~='' then
  row=row..' thread='..found.threadtype
 end
 if found.group~='' then
  row=row..' group='..found.group
 end
 return true,row
end

-- The stock text of the plan's text id on this client: the text (nil for page 0), and the row when it has none.
local function read_text(env,page,id)
 if page==0 then
  return nil,nil
 end
 local text=''
 if env.ReadText then
  text=tostring(env.ReadText(page,id) or '')
 end
 if normal(text)=='' or text:find('^ReadText') then     -- X4 answers 'ReadText<page>-<id>' for a missing text
  return nil,'no_text '..page..':'..id
 end
 return text,nil
end

BOT.op{name='offer_take',canonical=false,scoped=false,
 call=function(entry,tools)
  declare()
  local page=tonumber(entry[3]) or 0
  local id=tonumber(entry[4]) or 0
  local way=tostring(entry[5] or 'accept')
  local group=nil
  if entry[6]~=nil then
   group=tostring(entry[6])
  end
  assert(BOT.OFFER_TAKE_WAYS[way],'offer_take: no way '..way..' (accept, thread or button)')
  assert(page~=0 or way=='thread' or group~=nil,'offer_take: a text id, or a thread or a group')
  local text_id=page..':'..id
  local text,missing=read_text(tools.env,page,id)
  if missing then
   return missing
  end
  if way=='button' then
   return take_by_button(tools,text,group,text_id)
  end
  local key=text_id..':'..way..':'..tostring(group or '')
  tools.missions.offer_take_done=tools.missions.offer_take_done or {}
  if tools.missions.offer_take_done[key] then
   return 'done '..key
  end
  local taken,row=take_by_accept(tools,text,way,group,text_id)
  if taken then
   tools.missions.offer_take_done[key]=true
  end
  return row
 end}
