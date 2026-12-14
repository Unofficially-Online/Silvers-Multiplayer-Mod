-- Station building, part 2 of 3 (with native_gate_bot_build.lua and native_gate_bot_build_station.lua): what the
-- station must hold, read from the mission's briefing as the mission list shows it, and a plan of modules for it from
-- the blueprints the player holds, as a person composes it in the station menu. Read only; no rule of its own.
--   M.build_requirements(ctx)  the briefing's objectives (GetMissionObjectiveStep3 of every step the objective reader
--       counts, ctx.objective_steps; the current objective's text alone without them) read against the texts
--       RML_BuildStation writes them with (ReadText at run time: the class names of the missions' station specs, page
--       30120; production and storage, page 30004; the Administrative Centre, 20104/40001):
--         classes   {<class>={have, want}}: dockarea, pier, defencemodule, radar (modules); turret, missileturret,
--                   shieldgenerator (the modules' equipment)
--         products  {{name, have, want}}: production of a ware (its name as the text gives it)
--         storage   {<kind>=amount}: container, solid or liquid capacity still missing
--         macros    {{name, have, want}}: modules of that name
--         admin     an Administrative Centre (a module that can claim space) is still missing
--         count     how many of them are not met
--   M.build_compose(ctx, requirements, set)  the modules for what is not met, from the player's blueprints of that
--       module set: modules {{macro, why}} in build order (docks first), missing {why} (no blueprint of the player's,
--       or no room: a person can only plan modules it holds blueprints of), equipment {class} (turrets and shields:
--       fitted by the modules' loadout, not planned as modules).
--   M.build_places(size, center, pitch, count) and M.build_spec(modules, places)  the build core's 'plan' text
--       ("macro,-,-,-,x,y,z;...", the station menu's confirm as K.script 'plan' takes it): each module at its own point
--       of a grid inside the plot, without snap connections, the plot's middle plane and its centre first.
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'typedef struct { const char* macro; const char* ware; const char* productionmethodid; } UIBlueprint;',
  'uint32_t GetNumBlueprints(const char* set, const char* category, const char* macroname);',
  'uint32_t GetBlueprints(UIBlueprint* result, uint32_t resultlen, const char* set, const char* category, const char* macroname);'}) do
 pcall(ffi.cdef,line)
end

-- The classes of the missions' station specs (md gm_buildstation.xml Setup_Build_Station_Requirements_*) with their
-- names (one, many) and the station menu's categories a module of the class is in; no category: the modules'
-- equipment.
M.BOT_BUILD_CLASSES={
 {class='dockarea',one={30120,103},many={30120,104},categories={'moduletypes_dock'}},
 {class='pier',one={30120,111},many={30120,112},categories={'moduletypes_dock'}},
 {class='defencemodule',one={30120,101},many={30120,102},categories={'moduletypes_defence'}},
 {class='radar',one={30120,113},many={30120,114},categories={'moduletypes_radar','moduletypes_other'}},
 {class='turret',one={30120,105},many={30120,106}},
 {class='missileturret',one={30120,107},many={30120,108}},
 {class='shieldgenerator',one={30120,109},many={30120,110}},
}
-- RML_BuildStation's storage lines (the label, then the capacity still missing) and its production line (the label,
-- the ware, the count).
M.BOT_BUILD_STORAGE={
 {kind='solid',text={30004,2003}},
 {kind='container',text={30004,2004}},
 {kind='liquid',text={30004,2005}},
}
M.BOT_BUILD_PRODUCT_TEXT={30004,2002}
M.BOT_BUILD_ADMIN_TEXT={20104,40001}
-- Every category of the station menu's module list (menu_station_configuration.lua), for a module asked by name.
M.BOT_BUILD_CATEGORIES={'moduletypes_production','moduletypes_build','moduletypes_storage','moduletypes_habitation',
 'moduletypes_welfare','moduletypes_dock','moduletypes_defence','moduletypes_processing','moduletypes_other',
 'moduletypes_radar','moduletypes_venture'}
M.BOT_BUILD_STORAGE_MAX=8           -- storage modules at most for one kind of storage
M.BOT_BUILD_MARGIN=1500             -- metres between a module's place and the plot's faces
M.BOT_BUILD_SPEC_MAX=2000           -- characters: the gate takes a plan text below 2048 (presentation/ui/menus/ui_build/ui_build_lua.h)

-- ---------------------------------------------------------------------------------------------------------------------
-- The requirements.

local function text_of(pointer)
 if pointer==nil then
  return ''
 end
 local ok,text=pcall(ffi.string,pointer)
 if ok then
  return text
 end
 return ''
end

-- The rest of a text after a head it begins with, or nil.
local function after(text,head)
 if head==nil or #text<#head or text:sub(1,#head)~=head then
  return nil
 end
 return text:sub(#head+1)
end

-- "(have / want)" at the end of a text (the counts RML_BuildStation writes): two numbers, or nil.
local function counts(text)
 local have,want=text:match('%((%d+)%s*/%s*(%d+)%)%s*$')
 if have==nil then
  return nil
 end
 return tonumber(have),tonumber(want)
end

-- The briefing's objective texts, each with whether it is still open (the active step and those after it).
function M.build_steps(ctx)
 local steps={}
 local count=tonumber(ctx.objective_steps) or 0
 local active=tonumber(ctx.objective_step) or 0
 for index=1,count do
  local objective=M.build_read(ctx.C,'GetMissionObjectiveStep3',ctx.mid,index)
  local text=objective~=nil and text_of(objective.text) or ''
  if text~='' then
   steps[#steps+1]={text=text,open=active==0 or index>=active}
  end
 end
 if #steps==0 and (ctx.text or '')~='' then
  steps[1]={text=ctx.text,open=true}
 end
 return steps
end

-- A step of a class of the station specs: its class, the counts; nil when the text names none.
local function class_line(ctx,text)
 for _,spec in ipairs(M.BOT_BUILD_CLASSES) do
  for _,ref in ipairs({spec.one,spec.many}) do
   local rest=after(text,M.build_text(ctx,ref))
   if rest and rest:match('^%s*%(') then
    local have,want=counts(rest)
    if have then
     return spec.class,have,want
    end
   end
  end
 end
 return nil
end

-- A storage line: its kind and the capacity still missing (0: done); nil when the text is none.
local function storage_line(ctx,text)
 for _,storage in ipairs(M.BOT_BUILD_STORAGE) do
  local rest=after(text,M.build_text(ctx,storage.text))
  if rest then
   local amount=rest:match('^%s*(%d+)%s*$')
   if amount then
    return storage.kind,tonumber(amount)
   end
   if rest:match('^%s*$') then
    return storage.kind,0
   end
  end
 end
 return nil
end

-- A production line: the ware's name and the counts; nil when the text is none.
local function product_line(ctx,text)
 local rest=after(text,M.build_text(ctx,M.BOT_BUILD_PRODUCT_TEXT))
 if not rest then
  return nil
 end
 local name,have,want=rest:match('^%s*(.-)%s*%((%d+)%s*/%s*(%d+)%)%s*$')
 if not name then
  return nil
 end
 return name,tonumber(have),tonumber(want)
end

local function read_step(ctx,requirements,step)
 local text=step.text
 local admin=M.build_text(ctx,M.BOT_BUILD_ADMIN_TEXT)
 if admin and after(text,admin) then
  requirements.admin=requirements.admin or step.open
  return
 end
 local kind,amount=storage_line(ctx,text)
 if kind then
  requirements.storage[kind]=amount
  return
 end
 local name,have,want=product_line(ctx,text)
 if name then
  requirements.products[#requirements.products+1]={name=name,have=have,want=want}
  return
 end
 local class,have_class,want_class=class_line(ctx,text)
 if class then
  requirements.classes[class]={have=have_class,want=want_class}
  return
 end
 local macro_name,have_macro,want_macro=text:match('^(.-)%s*%((%d+)%s*/%s*(%d+)%)%s*$')
 if macro_name and macro_name~='' then
  requirements.macros[#requirements.macros+1]={name=macro_name,have=tonumber(have_macro),want=tonumber(want_macro)}
 end
end

-- What the briefing asks the station to hold (see the head of this file).
function M.build_requirements(ctx)
 local requirements={classes={},products={},storage={},macros={},admin=false,count=0}
 for _,step in ipairs(M.build_steps(ctx)) do
  read_step(ctx,requirements,step)
 end
 local open=0
 for _,count in pairs(requirements.classes) do
  if count.have<count.want then
   open=open+1
  end
 end
 for _,list in ipairs({requirements.products,requirements.macros}) do
  for _,entry in ipairs(list) do
   if entry.have<entry.want then
    open=open+1
   end
  end
 end
 for _,amount in pairs(requirements.storage) do
  if amount>0 then
   open=open+1
  end
 end
 if requirements.admin then
  open=open+1
 end
 requirements.count=open
 return requirements
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The modules.

-- The player's blueprints of a module set in a category of the station menu, by macro name: {{macro, ware}}.
function M.build_blueprints(ctx,set,category)
 local list={}
 local count=M.build_number(M.build_read(ctx.C,'GetNumBlueprints',set,category,''))
 if count<=0 then
  return list
 end
 local buffer=ffi.new('UIBlueprint[?]',count)
 local filled=M.build_number(M.build_read(ctx.C,'GetBlueprints',buffer,count,set,category,''))
 for index=0,math.min(filled,count)-1 do
  local entry=buffer[index]
  if entry.macro~=nil then
   list[#list+1]={macro=ffi.string(entry.macro),ware=text_of(entry.ware)}
  end
 end
 table.sort(list,function(first,second)
  return first.macro<second.macro
 end)
 return list
end

local function macro_data(ctx,macro,key)
 return M.build_read(ctx.env,'GetMacroData',macro,key)
end

local function is_class(ctx,macro,class)
 return M.build_read(ctx.env,'IsMacroClass',macro,class)==true
end

-- A module's entry of the station menu's information library (products, storage), {} when none.
local function library_entry(ctx,macro,library)
 local entry=M.build_read(ctx.env,'GetLibraryEntry',macro_data(ctx,macro,'infolibrary') or library,macro)
 if type(entry)=='table' then
  return entry
 end
 return {}
end

-- Venture and showroom docks are for other things than a mission's station.
local function special(ctx,macro)
 return macro_data(ctx,macro,'isventuremodule')==true or macro_data(ctx,macro,'isshowroommodule')==true
end

-- The player's blueprints per category, read once per plan.
local function library_of(ctx,set)
 local read={}
 return function(category)
  if not read[category] then
   read[category]=M.build_blueprints(ctx,set,category)
  end
  return read[category]
 end
end

-- The macros of a class the player has blueprints of, in the class's categories.
local function class_macros(ctx,blueprints,spec)
 local found={}
 for _,category in ipairs(spec.categories) do
  for _,blueprint in ipairs(blueprints(category)) do
   if is_class(ctx,blueprint.macro,spec.class) and not special(ctx,blueprint.macro) then
    found[#found+1]=blueprint.macro
   end
  end
 end
 return found
end

local function spec_of(class)
 for _,spec in ipairs(M.BOT_BUILD_CLASSES) do
  if spec.class==class then
   return spec
  end
 end
 return nil
end

-- want modules of a class (none when want is 0), cycling through the player's blueprints of it.
local function add_class(ctx,plan,blueprints,class,want)
 if want<=0 then
  return
 end
 local found=class_macros(ctx,blueprints,spec_of(class))
 if #found==0 then
  plan.missing[#plan.missing+1]=class
  return
 end
 for index=1,want do
  plan.modules[#plan.modules+1]={macro=found[((index-1)%#found)+1],why=class}
 end
end

-- The defence modules: one Administrative Centre among them when the player has its blueprint (a station of a
-- faction that claims space must be able to claim it; the step only shows once the station stands), the others of
-- the other defence blueprints.
local function add_defence(ctx,plan,blueprints,want,admin)
 local claims={}
 local others={}
 for _,macro in ipairs(class_macros(ctx,blueprints,spec_of('defencemodule'))) do
  if macro_data(ctx,macro,'canclaimownership')==true then
   claims[#claims+1]=macro
  else
   others[#others+1]=macro
  end
 end
 if want<=0 and not admin then
  return
 end
 local placed=0
 if #claims>0 then
  plan.modules[#plan.modules+1]={macro=claims[1],why='admin'}
  placed=1
 elseif admin then
  plan.missing[#plan.missing+1]='admin'
 end
 local index=0
 while placed<want and #others>0 do
  index=index+1
  plan.modules[#plan.modules+1]={macro=others[((index-1)%#others)+1],why='defencemodule'}
  placed=placed+1
 end
 if placed<want then
  plan.missing[#plan.missing+1]='defencemodule'
 end
end

-- Whether a production line's ware text is this ware: its name, or its ID as MD may write a ware into a text
-- (RML_BuildStation joins the label and the ware value; the stock script marks that line's text as unclear).
local function names_ware(ctx,name,ware)
 if ware==nil then
  return false
 end
 if name==ware or name=='ware.'..ware then
  return true
 end
 return M.build_read(ctx.env,'GetWareData',ware,'name')==name
end

-- A production module of the ware a production line names.
local function product_macro(ctx,blueprints,name)
 for _,blueprint in ipairs(blueprints('moduletypes_production')) do
  local entry=library_entry(ctx,blueprint.macro,'moduletypes_production')
  for _,product in ipairs(type(entry.products)=='table' and entry.products or {}) do
   if names_ware(ctx,name,product.ware) then
    return blueprint.macro
   end
  end
 end
 return nil
end

-- The storage module of a kind with the largest capacity, and that capacity.
local function storage_macro(ctx,blueprints,kind)
 local best=nil
 local capacity=0
 for _,blueprint in ipairs(blueprints('moduletypes_storage')) do
  local entry=library_entry(ctx,blueprint.macro,'moduletypes_storage')
  local tags=type(entry.storagetags)=='table' and entry.storagetags or {}
  local room=M.build_number(entry.storagecapacity)
  if tags[kind] and room>capacity then
   best=blueprint.macro
   capacity=room
  end
 end
 return best,capacity
end

-- A module the briefing names by its name.
local function named_macro(ctx,blueprints,name)
 for _,category in ipairs(M.BOT_BUILD_CATEGORIES) do
  for _,blueprint in ipairs(blueprints(category)) do
   if macro_data(ctx,blueprint.macro,'name')==name then
    return blueprint.macro
   end
  end
 end
 return nil
end

local function still(count)
 if not count then
  return 0
 end
 return math.max(0,count.want-count.have)
end

local function add_products(ctx,plan,blueprints,requirements)
 for _,product in ipairs(requirements.products) do
  local want=math.max(0,product.want-product.have)
  if want>0 then
   local macro=product_macro(ctx,blueprints,product.name)
   if macro then
    for _=1,want do
     plan.modules[#plan.modules+1]={macro=macro,why='production'}
    end
   else
    plan.missing[#plan.missing+1]='production'
   end
  end
 end
end

local function add_storage(ctx,plan,blueprints,requirements)
 for _,storage in ipairs(M.BOT_BUILD_STORAGE) do
  local amount=requirements.storage[storage.kind] or 0
  if amount>0 then
   local macro,capacity=storage_macro(ctx,blueprints,storage.kind)
   if macro then
    local wanted=math.min(math.ceil(amount/capacity),M.BOT_BUILD_STORAGE_MAX)
    for _=1,wanted do
     plan.modules[#plan.modules+1]={macro=macro,why=storage.kind}
    end
   else
    plan.missing[#plan.missing+1]=storage.kind
   end
  end
 end
end

local function add_named(ctx,plan,blueprints,requirements)
 for _,named in ipairs(requirements.macros) do
  local want=math.max(0,named.want-named.have)
  if want>0 then
   local macro=named_macro(ctx,blueprints,named.name)
   if macro then
    for _=1,want do
     plan.modules[#plan.modules+1]={macro=macro,why='named'}
    end
   else
    plan.missing[#plan.missing+1]='named'
   end
  end
 end
end

-- The modules for what the briefing asks (see the head of this file).
function M.build_compose(ctx,requirements,set)
 local plan={modules={},missing={},equipment={}}
 local blueprints=library_of(ctx,set or M.BOT_BUILD_SET)
 local classes=requirements.classes
 add_class(ctx,plan,blueprints,'dockarea',still(classes.dockarea))
 add_class(ctx,plan,blueprints,'pier',still(classes.pier))
 add_defence(ctx,plan,blueprints,still(classes.defencemodule),requirements.admin)
 add_class(ctx,plan,blueprints,'radar',still(classes.radar))
 add_products(ctx,plan,blueprints,requirements)
 add_storage(ctx,plan,blueprints,requirements)
 add_named(ctx,plan,blueprints,requirements)
 for _,class in ipairs({'turret','missileturret','shieldgenerator'}) do
  if still(classes[class])>0 then
   plan.equipment[#plan.equipment+1]=class
  end
 end
 return plan
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The places and the plan text.

-- Places for count modules inside a plot (its size and centre offset in metres, in the station's frame): the points
-- of a grid of that pitch at least M.BOT_BUILD_MARGIN inside every face, the plot's middle plane first, then the
-- points nearest its centre. Fewer places than modules when the plot has no more.
function M.build_places(size,center,pitch,count)
 local function steps(side)
  return math.max(0,math.floor((side/2-M.BOT_BUILD_MARGIN)/pitch))
 end
 local reach_x=steps(size.x)
 local reach_y=steps(size.y)
 local reach_z=steps(size.z)
 local points={}
 for step_x=-reach_x,reach_x do
  for step_y=-reach_y,reach_y do
   for step_z=-reach_z,reach_z do
    points[#points+1]={x=step_x,y=step_y,z=step_z}
   end
  end
 end
 table.sort(points,function(first,second)
  if math.abs(first.y)~=math.abs(second.y) then
   return math.abs(first.y)<math.abs(second.y)
  end
  local first_round=first.x*first.x+first.z*first.z
  local second_round=second.x*second.x+second.z*second.z
  if first_round~=second_round then
   return first_round<second_round
  end
  if first.x~=second.x then
   return first.x<second.x
  end
  if first.z~=second.z then
   return first.z<second.z
  end
  return first.y<second.y
 end)
 local places={}
 for index=1,math.min(count,#points) do
  local point=points[index]
  places[index]={x=center.x+point.x*pitch,y=center.y+point.y*pitch,z=center.z+point.z*pitch}
 end
 return places
end

-- The plan text of the modules at their places (one entry each, no snap connection, the identity rotation), as long
-- as the gate takes it; and how many modules it holds.
function M.build_spec(modules,places)
 local entries={}
 local length=0
 for index,place in ipairs(places) do
  local entry=string.format('%s,-,-,-,%.0f,%.0f,%.0f',modules[index].macro,place.x,place.y,place.z)
  if length+#entry+1>M.BOT_BUILD_SPEC_MAX then
   break
  end
  entries[#entries+1]=entry
  length=length+#entry+1
 end
 return table.concat(entries,';'),#entries
end
