-- Crafting inside missions (rules of the mission bot, tools/dev/native_gate_mission_bot.lua; backlog item craft).
--
-- craft        order 80  the active objective is a craft step (ctx.objective_type 'craft': objective.craft of
--                        Story_Criminal Ch2_3 "Security Decryption System" and Ch5_2b "Security Apparatus", of
--                        RML_Craft_Item and GM_PrisonBreak). The product is the craftable inventory ware whose name the
--                        objective's text (or the active step's action text) holds, else a craftable ware the mission
--                        names (ctx.wares). A person gathers the ingredients and uses a crafting bench; the bot:
--                          1. the ingredients it lacks (the ware's recipe times the count, less what the player holds)
--                             by the item cheat (MD BotGive, inventory), and waits until HasAllResourcesToCraft says yes
--                             (given again after M.BOT_TRY_READINGS readings, M.BOT_CRAFT_GIVES times per way);
--                          2. a way to craft, the next one when a way leaves the product where it was within
--                             M.BOT_TRY_READINGS readings (or the click was refused):
--                               bench    the stock crafting bench menu (CraftingMenu, opened as the bench opens it;
--                                        the cue Ch2_3_OpenedCraftingMenu hears it) and its Craft button with the
--                                        product's row chosen, only when the inventory family has wrapped that button
--                                        (its scope makes the click one captured event of this player's slot)
--                               scope    the inventory family's scripted Craft (S.inventory.script_scope 'craft', the
--                                        path of the script op inv_craft): the same event, without the menu
--                               product  the product itself by the item cheat (BotGive; the playbook's skip
--                                        "inv_seed inv_securitydecryptionsystem 1"), the last resort
--                             then the bench is closed (its menu_close event, as Escape closes it).
--                        Before place (100: Ch5_2b's craft step has no target and the guidance would fly) and approach
--                        (300: Ch2_3's step targets the station's trader room; a person needs the bench, the bot opens
--                        the bench menu where it stands, as the tutorial playbook's menu_open stands in for the walk).
-- craft_bench  order 81  the platform tutorial's crafting step (Tutorial_platform, objective.custom {30197,16}
--                        "Crafting" / {30197,18} "Interact with Crafting Bench": read by ReadText, so in every
--                        language): open the CraftingMenu (its '' event: Tutorial_Crafting_Open, which gives one
--                        inv_salvagedelectronics), then close it (its menu_close: Tutorial_Crafting_Closed wipes the
--                        objective and shows hint 3620, whose timeout ends the tutorial). Opened again only when the
--                        objective's own text still names the step M.BOT_TRY_READINGS readings after the close (a
--                        reopen would remove hint 3620, so the active step's action text, which stays, is not enough).
--
-- Lockstep: the world changes only through calls the UI replay captures: AddUITriggeredEvent (the BotGive cheat; the
-- menu's own show and close events, raised by the stock Helper), and the inventory family's craft scope (kind 1 event:
-- the product and the amount, checked again and run on every client in this player's slot scope). OpenMenu and the
-- menu's fields are this client's presentation. Without the inventory family (tools.session.inventory) or outside a
-- local phase the bot crafts nothing itself (the product cheat is the way then). Reads: GetWares, GetWareData,
-- GetPlayerInventory and HasAllResourcesToCraft (slots 2..N: the family answers for the slot's own player).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({
  'uint32_t GetNumWares(const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);',
  'uint32_t GetWares(const char** result, uint32_t resultlen, const char* tags, bool research, const char* licenceownerid, const char* exclusiontags);'}) do
 pcall(ffi.cdef,line)
end

M.BOT_CRAFT_TAGS='inventory'
M.BOT_CRAFT_EXCLUDE='paintmod clothingmod personalupgrade equipmentmodpart'   -- what the bench's list leaves out
M.BOT_CRAFT_MENU='CraftingMenu'
M.BOT_CRAFT_WAYS={'bench','scope','product'}
M.BOT_CRAFT_GIVES=2          -- gifts of the ingredients in one way before the way counts as failed
M.BOT_CRAFT_DONE_WAIT=6      -- readings with the product made and the step still there before the product cheat
M.BOT_BENCH_TEXTS={{30197,16},{30197,18}}   -- tutorial_platform.xml: the crafting step's custom actions

-- The craftable inventory wares, {ware, name, resources={{ware=, amount=}...}, group}, read once per bot (again while
-- the read gives none).
function M.craft_catalog(ctx)
 local state=ctx.state
 if state.craft_catalog then
  return state.craft_catalog
 end
 local list={}
 local ok,count=pcall(ctx.C.GetNumWares,M.BOT_CRAFT_TAGS,false,nil,M.BOT_CRAFT_EXCLUDE)
 count=ok and tonumber(count) or 0
 if count>0 then
  local names=ffi.new('const char*[?]',count)
  local ok2,got=pcall(ctx.C.GetWares,names,count,M.BOT_CRAFT_TAGS,false,nil,M.BOT_CRAFT_EXCLUDE)
  local listed=math.min(count,ok2 and tonumber(got) or 0)
  for i=0,listed-1 do
   if names[i]~=nil then
    local ware=ffi.string(names[i])
    local ok3,name,resources,group=pcall(ctx.env.GetWareData,ware,'name','resources','groupID')
    if ok3 and type(resources)=='table' and #resources>0 then
     list[#list+1]={ware=ware,name=tostring(name or ''),resources=resources,group=group}
    end
   end
  end
 end
 if #list>0 then
  state.craft_catalog=list
 end
 return list
end

-- The product of the craft step: the craftable ware whose name the objective's text or the step's action text holds
-- (the longest name: "Security Decryption System" before "Decryption Module"), else one the mission names; nil.
function M.craft_product(ctx)
 local catalog=M.craft_catalog(ctx)
 for _,text in ipairs({ctx.text or '',ctx.objective_action_text or ''}) do
  local best
  for _,entry in ipairs(catalog) do
   if entry.name~='' and text:find(entry.name,1,true) and (not best or #entry.name>#best.name) then
    best=entry
   end
  end
  if best then
   return best
  end
 end
 for _,wanted in ipairs(ctx.wares or {}) do
  for _,entry in ipairs(catalog) do
   if entry.ware==wanted.ware then
    return entry
   end
  end
 end
 return nil
end

-- How many of ware the player holds (the inventory the menus read: the slot's own player).
local function held(ctx,ware)
 local ok,inventory=pcall(ctx.env.GetPlayerInventory)
 local item=ok and type(inventory)=='table' and inventory[ware] or nil
 return item and tonumber(item.amount) or 0
end

-- The ingredients the player lacks for count pieces: {{ware=, amount=}...}.
local function lacking(ctx,product,count)
 local out={}
 for _,resource in ipairs(product.resources) do
  local need=(tonumber(resource.amount) or 1)*count-held(ctx,resource.ware)
  if need>0 then
   out[#out+1]={ware=resource.ware,amount=need}
  end
 end
 return out
end

local function has_all(ctx,product,count)
 local check=ctx.env.HasAllResourcesToCraft
 if type(check)=='function' then
  local ok,yes=pcall(check,nil,product.ware,count)
  if ok then
   return yes and true or false
  end
 end
 return #lacking(ctx,product,count)==0
end

-- The stock crafting bench menu's table (nil without one).
local function bench_menu(ctx)
 if type(ctx.tools.menu)=='function' then
  return ctx.tools.menu(M.BOT_CRAFT_MENU)
 end
 for _,menu in ipairs(type(ctx.env.Menus)=='table' and ctx.env.Menus or {}) do
  if type(menu)=='table' and menu.name==M.BOT_CRAFT_MENU then
   return menu
  end
 end
end

-- Open the bench menu as the bench opens it (its show raises CraftingMenu ''); nil when it is open already.
local function open_bench(ctx)
 local menu=bench_menu(ctx)
 if menu and menu.shown then
  return nil
 end
 ctx.env.OpenMenu(M.BOT_CRAFT_MENU,{0,0},nil)
 return 'open bench'
end

-- Close it as Escape does (its close raises CraftingMenu menu_close); nil when it is not open.
local function close_bench(ctx)
 local menu=bench_menu(ctx)
 if not (menu and menu.shown) then
  return nil
 end
 local helper=ctx.env.Helper
 if type(helper)=='table' and type(helper.closeMenu)=='function' then
  helper.closeMenu(menu,'close')
  if type(menu.cleanup)=='function' then
   pcall(menu.cleanup)
  end
  return 'close bench'
 end
 return nil
end

-- The inventory family's session, and whether this is a local phase (a person's click is captured only there).
local function inventory_family(ctx)
 local session=ctx.tools.session
 return type(session)=='table' and type(session.inventory)=='table' and session.inventory or nil
end
local function local_phase(ctx)
 local gate=ctx.tools.gate
 return not (gate and type(gate.ui_replay_local)=='function') or gate.ui_replay_local()==1
end

-- The bench's Craft button for the product: the menu open, the button wrapped by the inventory family, the product
-- listed in its group. Answers 'bench' or nil and why not.
local function click_bench(ctx,product,count)
 local menu=bench_menu(ctx)
 if not (menu and menu.shown) then
  return nil,'bench_closed'
 end
 local stock=menu.x4lan_inventory_stock
 if not (type(stock)=='table' and stock.buttonInventoryCraft and menu.buttonInventoryCraft~=stock.buttonInventoryCraft) then
  return nil,'bench_not_captured'
 end
 local listed=false
 for _,entry in ipairs(type(menu.craftable)=='table' and product.group and menu.craftable[product.group] or {}) do
  if type(entry)=='table' and entry.ware==product.ware then
   listed=true
  end
 end
 if not listed or type(menu.inventoryData)~='table' then
  return nil,'bench_not_listed'
 end
 -- the product's tab and row chosen, the amount set, then the Craft button (what a person's clicks leave behind)
 menu.category=product.group
 menu.inventoryData.mode='craft'
 menu.inventoryData.craftWare={product.ware}
 menu.inventoryData.craftAmount=count
 menu.buttonInventoryCraft()
 return 'bench'
end

-- The inventory family's scripted Craft (the op inv_craft's path): the recipe out, the product in, recorded as one event.
local function craft_scope(ctx,product,count,family)
 local env=ctx.env
 family.script_scope('craft',function()
  for _,resource in ipairs(product.resources) do
   env.RemoveInventory(nil,resource.ware,count*(tonumber(resource.amount) or 1))
  end
  env.AddInventory(nil,product.ware,count,true)
 end)
 return 'scope'
end

M.rule{name='craft',order=80,
 when=function(ctx)
  if not tostring(ctx.objective_type or ''):find('craft',1,true) then
   return false
  end
  ctx.state.craft_product=M.craft_product(ctx)
  return ctx.state.craft_product~=nil
 end,
 act=function(ctx)
  local state=ctx.state
  local product=state.craft_product
  local count=ctx.maximum-ctx.current>0 and ctx.maximum-ctx.current or 1
  local key=ctx.mission.id..'|'..product.ware
  local run=state.craft_run
  if not run or run.key~=key then
   run={key=key,way=1,phase='start',wait=0,gives=0}
   state.craft_run=run
  end
  local way=M.BOT_CRAFT_WAYS[run.way]
  local what=product.ware..' x'..count
  local function next_way(why)
   run.way=run.way%#M.BOT_CRAFT_WAYS+1
   run.phase='start'
   run.wait=0
   run.gives=0
   return 'craft next way='..M.BOT_CRAFT_WAYS[run.way]..' why='..why
  end
  local family=inventory_family(ctx)
  if way~='product' and not family then
   way='product'
   run.way=#M.BOT_CRAFT_WAYS
  end
  -- 1. the ingredients (not for the product cheat)
  if run.phase=='start' then
   run.phase='ready'
   run.wait=0
   if way~='product' then
    run.gives=run.gives+1      -- a give round, also when nothing lacks (HasAllResourcesToCraft may still say no)
    local parts={}
    for _,need in ipairs(lacking(ctx,product,count)) do
     ctx.cheat('BotGive',{ship=ctx.lua_id(ctx.own_ship()),ware=need.ware,amount=need.amount,inventory=true})
     parts[#parts+1]=need.ware..'='..need.amount
    end
    if #parts>0 then
     return 'craft give '..table.concat(parts,' ')..' for='..what..' way='..way
    end
   end
  end
  -- 2. the way, once the ingredients are there
  if run.phase=='ready' then
   if way~='product' and not has_all(ctx,product,count) then
    run.wait=run.wait+1
    if run.wait<M.BOT_TRY_READINGS then
     return 'craft wait ingredients for='..what..' n='..run.wait
    end
    if run.gives<M.BOT_CRAFT_GIVES then
     run.phase='start'
     return 'craft wait ingredients again for='..what
    end
    return next_way('no_ingredients')
   end
   if way~='product' and not local_phase(ctx) then
    return 'craft wait not_local'
   end
   if way=='bench' then
    run.phase='click'
    local opened=open_bench(ctx)
    if opened then
     return 'craft '..opened..' for='..what
    end
   end
   if way~='bench' then
    run.phase='click'
   end
  end
  if run.phase=='click' then
   run.had=held(ctx,product.ware)
   run.phase='made'
   run.wait=0
   if way=='product' then
    ctx.cheat('BotGive',{ship=ctx.lua_id(ctx.own_ship()),ware=product.ware,amount=count,inventory=true})
    return 'craft product give '..what
   end
   local before=tonumber(family.captured) or 0
   local done,why
   if way=='bench' then
    done,why=click_bench(ctx,product,count)
    if not done then
     return next_way(why)
    end
   else
    local ok,err=pcall(craft_scope,ctx,product,count,family)
    if not ok then
     return next_way('error_'..ctx.word(tostring(err):sub(1,40)))
    end
   end
   if (tonumber(family.captured) or 0)<=before then
    return next_way(way..'_refused')
   end
   return 'craft '..way..' '..what..' captured'
  end
  -- 3. the product arrives (the applied event or the cheat), the bench is closed
  if run.phase=='made' then
   local now=held(ctx,product.ware)
   if now>(run.had or 0) then
    run.phase='done'
    run.wait=0
    local closed=close_bench(ctx)
    return 'craft made '..product.ware..'='..now..(closed and ' '..closed or '')
   end
   run.wait=run.wait+1
   if run.wait<M.BOT_TRY_READINGS then
    return 'craft wait product '..what..' n='..run.wait
   end
   close_bench(ctx)
   return next_way(way..'_no_product')
  end
  -- made, and the step is still there: the mission's own reading takes its time; at last the product cheat
  run.wait=run.wait+1
  if run.wait>=M.BOT_CRAFT_DONE_WAIT and M.BOT_CRAFT_WAYS[run.way]~='product' then
   run.way=#M.BOT_CRAFT_WAYS
   run.phase='start'
   run.wait=0
   return 'craft next way=product why=step_stays'
  end
  return 'craft done wait n='..run.wait
 end}

-- The tutorial's crafting step: the objective's text, or the active step's action text of a custom objective.
function M.bench_step(ctx,own_text_only)
 local read=ctx.env.ReadText
 if type(read)~='function' then
  return false
 end
 local function names(text)
  if text==nil or text=='' then
   return false
  end
  for _,ref in ipairs(M.BOT_BENCH_TEXTS) do
   local ok,wanted=pcall(read,ref[1],ref[2])
   if ok and type(wanted)=='string' and wanted~='' and text:find(wanted,1,true) then
    return true
   end
  end
  return false
 end
 if names(ctx.text) then
  return true
 end
 return not own_text_only and tostring(ctx.objective_type or ''):find('custom',1,true)~=nil and names(ctx.objective_action_text)
end

M.rule{name='craft_bench',order=81,
 when=function(ctx)
  if not (ctx.mission and ctx.state and ctx.env) then
   return false      -- no mission read (a rule list asked without one)
  end
  local run=ctx.state.craft_bench
  if run and run.mission==ctx.mission.id and run.phase=='closed' then
   return M.bench_step(ctx,true) and ctx.readings-run.closed_at>=M.BOT_TRY_READINGS
  end
  return M.bench_step(ctx,false)
 end,
 act=function(ctx)
  local state=ctx.state
  local run=state.craft_bench
  if not run or run.mission~=ctx.mission.id then
   run={mission=ctx.mission.id,phase='start',wait=0,opens=0}
   state.craft_bench=run
  end
  if run.phase=='start' or run.phase=='closed' then
   run.phase='open'
   run.wait=0
   run.opens=run.opens+1
   ctx.env.OpenMenu(M.BOT_CRAFT_MENU,{0,0},nil)
   return 'bench open '..M.BOT_CRAFT_MENU..' n='..run.opens
  end
  local closed=close_bench(ctx)
  if closed then
   run.phase='closed'
   run.closed_at=ctx.readings
   return 'bench closed '..M.BOT_CRAFT_MENU
  end
  run.wait=run.wait+1
  if run.wait>=M.BOT_TRY_READINGS then
   run.phase='start'
   return 'bench not_shown again'
  end
  return 'bench wait shown n='..run.wait
 end}
