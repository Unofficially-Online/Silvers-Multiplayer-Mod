-- The conversation driver and the answers to calls (a reader and rules of the mission bot,
-- tools/dev/native_gate_mission_bot.lua): a mission's talk played as a person plays it, with the stock dialog menu's
-- own calls. Which choice it takes is the policy's (tools/dev/native_gate_bot_talk_policy.lua: text ids, compared
-- with ReadText at run time). Live 23 Nov: GM_Transport_Passengers "Talk to:" opened the passenger's talk from the
-- ship, its choices were 'come on board' and Goodbye; the built-in talk knew neither, cancelled after three readings
-- and never called the passenger again ('talk nobody_left').
--
-- Reader talk (order 30, after the objective reader at 10): what X4 says of its one conversation
-- (C.IsConversationActive and IsConversationCancelling, the stock helper's reads), the dialog's choices while the
-- dialog is up (IsDialogActive; GetDialogOption 1..6 as the stock dialog menu reads them: text, selectable, and the
-- third answer, which the menu draws in its 'instant' colour, the only style it has for MD's highlighted choices:
-- read here as 'highlighted', not seen live yet), a stock menu the conversation opened (Menus: shown and
-- conversationMenu), the target monitor's question (gate.md_media_question, presentation/ui/menus/md_media.h), who may answer in a
-- session with players 2..N (gate.conversation_owner_status, presentation/ui/replay/conversation_owner.h) and the person the
-- objective names. Its words in the row: talk=<dialog|lines|menu:NAME|closing>, dialog=<button:choice,...> (a policy
-- choice by its page.id, another by its first letters; * highlighted, - greyed out), question=<ID>.
-- Without X4's conversation state (another build; the mocked world of tests/test_mission_sweep.py) the talk rules
-- stand aside and the built-in talk (rules npc and station, ctx.talk_to) answers as before.
--
-- Rule talk_answer (order 40, before the hunt at 90 and the guidance flight at 100: a call asks for 10 to 20 s): a
-- question on the target monitor (an incoming call to accept, a contact's call to hand a fleet over, a fleet ship
-- asking for orders) is answered as a click on the monitor answers it, RaisePlayerInteractionEvent(ID) (the
-- question_answer op's call), once; one still asking M.BOT_TALK_ANSWER_AGAIN readings later once more. Not while a
-- conversation runs (X4 lets no ship ask then; the answer would be refused as busy). The talk that follows is MD's.
-- Only a question that cannot be another player's is answered (M.talk_answer_allowed, see Multiplayer below).
--
-- Rule talk (order 45, before every rule that flies or fires): a conversation runs, is this player's, and the reader
-- decided the driver plays this reading (M.talk_decide: ctx.talk_take). While its dialog shows choices, one choice per
-- reading, in this order:
--   1 a wanted choice (M.BOT_TALK_WANTED, the best ranked one, as often as its entry allows in one talk)
--   2 a choice that names a ware the mission wants (an item handed to a person)
--   3 a highlighted choice the policy does not know (MD highlights a mission's own choices)
--   4 in a talk with the objective's person (this driver's call, or the built-in's: ctx.talk_to), or in the talk of a
--     call this driver answered: the first choice the policy does not know, by the dialog's buttons (left column
--     first: accepts sit on the left, declines on the right). Not in a talk of unknown origin (a scene's, another
--     rule's own call of a station's people: their stock errands such as hiring open menus)
--   5 'more options' once (a sub-list may hold the mission's choice)
--   6 leave: 'back' (twice at most), else 'goodbye', else CancelConversation (as Escape ends a talk)
-- A choice is not taken again in the same talk beyond its times (sub-lists and questions come back), and never one
-- of M.BOT_TALK_AVOID by steps 3 and 4. After a choice the next waits for the dialog to change, at most
-- M.BOT_TALK_STALE_READINGS readings. While the person speaks the bot listens and never cancels: a ceremony cut short
-- leaves its mission open (playerreputation). Only a talk without a choice for M.BOT_TALK_LISTEN_TICKS, or with a
-- conversation's menu (a ship to pick, a shop) open for M.BOT_TALK_MENU_TICKS, is given up (CancelConversation).
-- A talk the built-in station rule opened with one of a station's people takes steps 1-3, 5 and 6; when it is over,
-- the built-in goes on to its next person at once.
-- A talk of unknown origin (a rule's own StartConversationFromMenu, as the passenger, hand-in, guild and crew rules
-- make; a scene's talk) is the other rule's first: the driver takes at once only steps 1-3; any other dialog, and any
-- conversation's menu (also in its own talks: the passengers' ship pick, a hire map), is left to the later rules for
-- M.BOT_TALK_OTHER_GRACE readings with the same choices or menu (a menu also M.BOT_TALK_MENU_TICKS), then steps 5-6
-- or the give-up follow. Its lines are not listened to either (the hunt, the flight and the fight go on), only given
-- up after M.BOT_TALK_LISTEN_TICKS. A rule that wants the driver to play its talk records the person in
-- ctx.state.talk_npc (digits), or calls ctx.talk_to, before its call: the talk then counts as the built-in's.
--
-- Rules talk_hold (order 191) and talk_quiet (order 590): the phases left aside (row word talk_aside=dialog|menu|lines)
-- are held for the rules that may choose or click in them. talk_hold takes a dialog or menu after the rules that
-- choose in their own talks (guild 80, passenger 94, hand-in 95, foot 150, crew 190) and before
-- undock (200), dock, the approach and the built-ins, which would leave the station or call into the running talk;
-- talk_quiet takes the lines after the flying and fighting rules and before the built-in npc (600), station (700) and
-- near (900) rules.
--
-- Rules talk_aboard (order 190) and talk_open (order 290): the objective names a person to talk to (a person target
-- that is not to be fought, the target of a talkto, comm or pickup_person objective, or a ship's pilot for a talkto
-- or comm objective on a ship). It is called as the interact menu's Comm calls a person:
-- StartConversationFromMenu('default', person). talk_aboard: the ship is docked where the person is (before undock at
-- 200, which would leave the person's station, and before dock at 250); talk_open: the person is in this sector
-- within M.BOT_TALK_RANGE of the ship, M.BOT_STATION_RANGE when aboard a station (after dock at 250, which docks at a
-- person's station first, and before approach at 300, which would fly on). Farther away the approach flies there.
-- Feedback: a talk that ended with the objective step still naming the person is followed by another, with a fresh
-- choice state: M.BOT_TALK_TRIES quick ones M.BOT_TALK_AGAIN readings apart, then one every M.BOT_TALK_LATER readings
-- (the ship waits there: 'later'); a call that opened nothing in M.BOT_TALK_OPEN_READINGS readings counts as a try.
--
-- Calls (each a person's, captured by the UI replay's conversation family and replayed in this player's scope:
-- K.CONVERSATION of native_gate_ui_replay_core.lua, players/missions/ui_missions.h): StartConversationFromMenu,
-- SelectDialogOption, CancelConversation (Lua globals the core wraps); RaisePlayerInteractionEvent (the guard's hook,
-- UIMIS_C_ANSWER); StopAutoPilot and the guns' let-go (ctx.settle). Reads only otherwise: IsConversationActive,
-- IsConversationCancelling, IsDialogActive, GetDialogOption, ReadText, GetWareData, GetComponentData,
-- GetContextByClass, ConvertIDTo64Bit, IsComponentClass, Menus, gate.md_media_question,
-- gate.conversation_owner_status. State: ctx.state.talk_*.
--
-- Multiplayer: one conversation in the world. Without conversation owners only player 1 talks, answers and chooses
-- (the capture refuses the others: the rules stand aside for players 2..N); with them (native_gate_conversation_slots)
-- any player starts a talk or answers a question, and only the conversation's owner chooses, as
-- conversation_owner_may decides (read here from the status). gate.md_media_question names the newest question on
-- this client, whoever's it is (an answer takes the conversation for this slot on every client), so a question is
-- answered only when it cannot be another player's: the gate names its owner as a second answer (this slot's, or
-- nobody's for player 1), or player 1 answers without conversation owners, or with them while alone in the session
-- (tools.slots). Otherwise the row says question=<ID> answer=owner_unknown (answer=owner_<slot>, not_player_1).
local M=X4LAN_MISSION_BOT
local ffi=require('ffi')

for _,line in ipairs({'bool IsConversationActive(void);','bool IsConversationCancelling(void);'}) do
 pcall(ffi.cdef,line)
end

-- The dialog's buttons (GetDialogOption 1..6): 1 top left, 2 left, 3 bottom left, 4 top right, 5 right, 6 bottom right.
M.BOT_TALK_BUTTONS=6
M.BOT_TALK_RANGE=3000              -- metres: a person in space or aboard a ship is called from this near
M.BOT_TALK_TRIES=3                 -- quick talks with the person of one objective step
M.BOT_TALK_AGAIN=2                 -- readings after a talk before the person is called again
M.BOT_TALK_LATER=30                -- readings between the later calls, once the quick ones are spent
M.BOT_TALK_OPEN_READINGS=3         -- readings a call may take to open its talk
M.BOT_TALK_PICKS=12                -- choices in one talk, then the talk is left
M.BOT_TALK_STALE_READINGS=2        -- readings the same choices may stay after a choice before the next one
M.BOT_TALK_GREYED_READINGS=3       -- readings with greyed-out choices only before the talk is left
M.BOT_TALK_TICKS_PER_SECOND=30
M.BOT_TALK_LISTEN_TICKS=4500       -- 2.5 minutes of lines without a choice: the talk is given up
M.BOT_TALK_MENU_TICKS=900          -- 30 s with the conversation's menu open: the talk is given up
M.BOT_TALK_ANSWERS=2               -- answers to one question
M.BOT_TALK_ANSWER_AGAIN=5          -- readings before a question that still asks is answered again
M.BOT_TALK_ANSWER_TALK=5           -- readings after an answer in which a talk that begins is that call's
M.BOT_TALK_OTHER_GRACE=5           -- readings a dialog or menu of a talk the bot did not open is left to other rules
M.BOT_TALK_WARE_TIMES=2            -- one talk takes a choice naming a wanted ware this often
M.BOT_TALK_MORE_TIMES=1
M.BOT_TALK_BACK_TIMES=2
M.BOT_TALK_LABEL=16                -- letters of a choice the policy does not know, in the row
M.BOT_TALK_HEAD=4                  -- letters a policy text needs before its placeholder to be matched by its start
M.BOT_TALK_INSIDE=8                -- letters a policy text needs to be matched inside a longer choice
M.BOT_TALK_WARE_NAME=3             -- letters a ware's name needs to be matched inside a choice
-- Objective types (GetActiveObjectiveType) whose person is talked to whatever the mission's type words say, and those
-- whose person target is not for talking (it is to be fought, followed, protected or scanned).
M.BOT_TALK_TYPES={talkto=true,comm=true,pickup_person=true}
M.BOT_TALK_SKIP_TYPES={destroy=true,kill=true,attack=true,protect=true,escort=true,follow=true,scan=true,
 board=true,boardship=true,capture=true,claim=true}

-- ---------------------------------------------------------------------------------------------------------------------
-- Texts: a choice is compared in plain words.

-- X4's answers 'true' and 'false' (and 1/0) as a Lua boolean.
local function truthy(value)
 return value~=nil and value~=false and value~=0
end

-- A choice's or a text's words as the policy compares them: no colour or icon codes, one blank between words, lower
-- case.
function M.talk_plain(text)
 local plain=tostring(text or '')
 plain=plain:gsub('\027#%x+#','')          -- a colour: ESC #AARRGGBB#
 plain=plain:gsub('\027%[[^%]]*%]','')     -- an icon: ESC [name]
 plain=plain:gsub('\027%a','')             -- a one-letter code: ESC X
 plain=plain:gsub('%s+',' ')
 plain=plain:match('^%s*(.-)%s*$')
 return plain:lower()
end

-- Whether a choice (plain) is the policy's text (plain): the same words; for a text with a placeholder ($CREDITS$, %s)
-- its words before the placeholder at the choice's start; a long text also inside the choice (an amount added).
function M.talk_matches(choice,wanted)
 if choice=='' or wanted=='' then
  return false
 end
 if choice==wanted then
  return true
 end
 local head=wanted:match('^([^%%%$]*)[%%%$]')
 if head~=nil then
  head=head:match('^(.-)%s*$')
  return #head>=M.BOT_TALK_HEAD and choice:sub(1,#head)==head
 end
 return #wanted>=M.BOT_TALK_INSIDE and choice:find(wanted,1,true)~=nil
end

-- A policy entry's text in the game's language (ReadText), plain; kept per bot (the texts do not change).
function M.talk_text(ctx,entry)
 local cache=ctx.state.talk_texts
 if cache==nil then
  cache={}
  ctx.state.talk_texts=cache
 end
 local key=entry[1]..'.'..entry[2]
 local text=cache[key]
 if text==nil then
  local ok,read=pcall(ctx.env.ReadText,entry[1],entry[2])
  text=''
  if ok and type(read)=='string' then
   text=M.talk_plain(read)
  end
  cache[key]=text
 end
 return text
end

-- A choice's first letters for the row (letters and digits, the rest '_').
function M.talk_short(text)
 local short=M.talk_plain(text):gsub('[^%w]+','_')
 return short:sub(1,M.BOT_TALK_LABEL)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The choices: read, then named by the policy.

-- Whether a policy text begins with the words of a leave choice ('Goodbye.' of a mission is a farewell as well).
local function leave_like(ctx,text)
 for _,entry in ipairs(M.BOT_TALK_LEAVE or {}) do
  local leave=M.talk_text(ctx,entry)
  if leave~='' and text:sub(1,#leave)==leave then
   return true
  end
 end
 return false
end

-- Whether an entry is matched by the same words only: the list says so, the entry says so (exact=true: a short or
-- farewell-like text of one mission), or its text begins like a leave choice. Such a text inside a longer choice, or
-- as the start of one, would end other talks before their own choices.
local function exact_entry(ctx,entry,text,exact)
 return exact or entry.exact==true or leave_like(ctx,text)
end

-- The entry of a policy list whose text this choice is, and its rank; nil when none. exact: the same words only.
local function find_entry(ctx,list,plain,exact)
 for rank,entry in ipairs(list or {}) do
  local text=M.talk_text(ctx,entry)
  local same=text~='' and plain==text
  if same or (not exact_entry(ctx,entry,text,exact) and M.talk_matches(plain,text)) then
   return entry,rank
  end
 end
 return nil
end

-- The policy's word for one choice (option.class): 'leave', 'wanted', 'more', 'avoid', 'ware' or nil (unknown), with
-- its entry and rank and the label of the row. A leave choice is matched by the same words only, first: a farewell of
-- the mission's own is no reason to leave a talk before its other choices.
function M.talk_classify(ctx,option,ware_names)
 local lists={
  {'leave',M.BOT_TALK_LEAVE,true},
  {'wanted',M.BOT_TALK_WANTED,false},
  {'more',M.BOT_TALK_MORE,true},
  {'avoid',M.BOT_TALK_AVOID,false},
 }
 for _,list in ipairs(lists) do
  local entry,rank=find_entry(ctx,list[2],option.plain,list[3])
  if entry then
   option.class=list[1]
   option.entry=entry
   option.rank=rank
   option.label=entry[1]..'.'..entry[2]
   return
  end
 end
 option.label=M.talk_short(option.text)
 for _,name in ipairs(ware_names) do
  if #name>=M.BOT_TALK_WARE_NAME and option.plain:find(name,1,true) then
   option.class='ware'
   return
  end
 end
end

-- The plain names of the wares the mission wants (the hand-over of items in a talk).
function M.talk_ware_names(ctx)
 local names={}
 for _,wanted in ipairs(ctx.wares or {}) do
  local ok,name=pcall(ctx.env.GetWareData,wanted.ware,'name')
  if ok and type(name)=='string' then
   names[#names+1]=M.talk_plain(name)
  end
 end
 return names
end

-- The dialog's choices as the stock dialog menu reads them: {button, text, plain, selectable, highlighted}.
function M.talk_read_options(ctx)
 local env=ctx.env
 local options={}
 if type(env.GetDialogOption)~='function' then
  return options
 end
 for button=1,M.BOT_TALK_BUTTONS do
  local ok,text,selectable,highlighted=pcall(env.GetDialogOption,button)
  if ok and type(text)=='string' and text~='' then
   options[#options+1]={button=button,text=text,plain=M.talk_plain(text),selectable=truthy(selectable),
    highlighted=truthy(highlighted)}
  end
 end
 return options
end

-- The dialog's choices in one row word: button:label, * highlighted, - greyed out.
function M.talk_dialog_word(options)
 local parts={}
 for _,option in ipairs(options) do
  local flags=(option.highlighted and '*' or '')..(option.selectable and '' or '-')
  parts[#parts+1]=option.button..':'..option.label..flags
 end
 return table.concat(parts,',')
end

-- The choices of now as one key (a pick waits for them to change).
local function choices_key(options)
 local parts={}
 for _,option in ipairs(options) do
  parts[#parts+1]=option.button..'='..option.plain..(option.selectable and '' or '-')
 end
 return table.concat(parts,'|')
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The reader: X4's conversation, the question, the owner and the objective's person.

-- X4's conversation: running, ending; nil when X4 cannot be asked.
local function conversation_state(C)
 local ok,active=pcall(function()
  return C.IsConversationActive()
 end)
 if not ok then
  return nil
 end
 local ok2,cancelling=pcall(function()
  return C.IsConversationCancelling()
 end)
 return truthy(active),ok2 and truthy(cancelling)
end

-- Whether the dialog with its choices is up (true when X4 cannot say: the choices tell).
local function dialog_up(env)
 if type(env.IsDialogActive)~='function' then
  return true
 end
 local ok,active=pcall(env.IsDialogActive)
 return ok and truthy(active)
end

-- The name of a stock menu the conversation opened (on screen, opened while a conversation ran), or nil.
function M.talk_shown_menu(env)
 local menus=env.Menus
 if type(menus)~='table' then
  return nil
 end
 for _,menu in ipairs(menus) do
  if type(menu)=='table' and menu.shown and menu.conversationMenu==true and type(menu.name)=='string' then
   return (menu.name:gsub('[^%w_]','_'))
  end
 end
 return nil
end

-- The interaction ID of the target monitor's live question on this client (0 for none) and its owner's slot (0 for
-- nobody), or nil for the owner when the gate does not say (presentation/ui/menus/md_media.h mdv_question returns the newest
-- question whoever owns it; a second answer with mdv_t.owner is the proposed change).
function M.talk_read_question(ctx)
 local gate=ctx.tools and ctx.tools.gate
 if type(gate)~='table' or type(gate.md_media_question)~='function' then
  return 0,nil
 end
 local ok,id,owner=pcall(gate.md_media_question)
 local number=ok and tonumber(id) or 0
 if number<=0 then
  return 0,nil
 end
 return number,tonumber(owner)
end

-- Whether this player may answer the question: only one that cannot be another player's. With the question's owner
-- known: this slot's, or nobody's for player 1. Without it: player 1 without conversation owners (the others cannot
-- talk then), or with them only while this player is alone in the session (tools.slots); else the bot stands aside
-- (row word answer=owner_unknown): an answer takes the conversation for this slot on every client.
function M.talk_answer_allowed(ctx,slot)
 local owner=ctx.talk_question_owner
 local players=tonumber(ctx.tools and ctx.tools.slots) or 1
 if ctx.talk_question<=0 then
  return false,nil
 end
 if not ctx.talk_owners and slot~=1 then
  return false,'not_player_1'
 end
 if owner~=nil then
  if owner==slot or (owner==0 and slot==1) then
   return true,nil
  end
  return false,'owner_'..owner
 end
 if slot==1 and (not ctx.talk_owners or players<=1) then
  return true,nil
 end
 return false,'owner_unknown'
end

-- Who may answer (presentation/ui/replay/conversation_owner.h, as conversation_owner_may decides): with conversation owners the
-- owner, and player 1 when nobody owns it; without them player 1 alone. Starting a talk or answering a question:
-- any player with conversation owners, player 1 without.
function M.talk_read_owner(ctx)
 local tools=ctx.tools or {}
 local gate=type(tools.gate)=='table' and tools.gate or {}
 local slot=tonumber(tools.own_slot) or 1
 local armed=false
 local owner=0
 if type(gate.conversation_owner_status)=='function' then
  local ok,status=pcall(gate.conversation_owner_status)
  if ok and type(status)=='string' then
   armed=status:match('armed=(%d+)')=='1'
   owner=tonumber(status:match(' owner=(%d+)')) or 0
  end
 end
 ctx.talk_owners=armed
 ctx.talk_owner=owner
 if not armed then
  ctx.talk_may=slot==1
  ctx.talk_may_start=slot==1
 elseif owner==0 then
  ctx.talk_may=slot==1
  ctx.talk_may_start=true
 else
  ctx.talk_may=owner==slot
  ctx.talk_may_start=true
 end
 local allowed,why=M.talk_answer_allowed(ctx,slot)
 ctx.talk_may_answer=allowed
 ctx.talk_answer_aside=why
end

-- An object's container (digits), or nil.
local function container_of(ctx,lua)
 local ok,digits=pcall(function()
  local container=ctx.env.GetContextByClass(lua,'container',false)
  if container==nil then
   return nil
  end
  return ctx.plain(ctx.env.ConvertIDTo64Bit(container))
 end)
 if not ok or digits==nil or digits=='0' then
  return nil
 end
 return digits
end

-- Whether a component is of a class (false when it cannot be read).
local function is_class(ctx,digits,class)
 local ok,yes=pcall(function()
  return ctx.C.IsComponentClass(ctx.u64(digits),class)
 end)
 return ok and truthy(yes)
end

-- Where the person is: aboard (the ship is docked where the person is) or near (in this sector within the range).
function M.talk_reach(ctx,person)
 local container=container_of(ctx,person.lua)
 person.container=container
 person.range=M.BOT_TALK_RANGE
 if container~=nil and is_class(ctx,container,'station') then
  person.range=math.max(M.BOT_TALK_RANGE,M.BOT_STATION_RANGE or 0)
 end
 person.aboard=false
 if container~=nil and ctx.is_docked() then
  person.aboard=container_of(ctx,ctx.lua_id(ctx.ship))==container
 end
 local distance=tonumber(ctx.distance) or -1
 person.near=ctx.same_sector==true and distance>=0 and distance<=person.range
 return person
end

-- The pilot of the objective's ship (a talkto or comm objective on a ship), as the interact menu's Comm finds it.
local function pilot_of(ctx)
 local ok,pilot=pcall(ctx.env.GetComponentData,ctx.target_lua,'pilot')
 if not ok or pilot==nil then
  return nil
 end
 local ok2,digits=pcall(function()
  return ctx.plain(ctx.env.ConvertIDTo64Bit(pilot))
 end)
 if not ok2 or digits=='0' or not is_class(ctx,digits,'npc') then
  return nil
 end
 return {digits=digits,lua=pilot,how='pilot'}
end

-- The person the objective wants talked to, with where it is; nil for none.
function M.talk_find_person(ctx)
 if ctx.kind~='object' or not ctx.has_ship or not ctx.lookup_ok then
  return nil
 end
 local kind=ctx.objective_type or ''
 if M.BOT_TALK_SKIP_TYPES[kind] then
  return nil
 end
 local talk_type=M.BOT_TALK_TYPES[kind]==true
 if ctx.class=='npc' then
  if ctx.fight and not talk_type then
   return nil               -- a person of a fight (an assassination): not for a talk
  end
  return M.talk_reach(ctx,{digits=ctx.target_id,lua=ctx.target_lua,how='person'})
 end
 if ctx.class=='ship' and talk_type and not ctx.hostile then
  local pilot=pilot_of(ctx)
  if pilot~=nil then
   return M.talk_reach(ctx,pilot)
  end
 end
 return nil
end

-- The reader's words in the row.
local function row_words(ctx)
 local extra=ctx.row_extra
 if ctx.talk_cancelling then
  extra[#extra+1]='talk=closing'
 elseif ctx.talk_active then
  if ctx.talk_dialog then
   extra[#extra+1]='talk=dialog'
   extra[#extra+1]='dialog='..M.talk_dialog_word(ctx.talk_options)
  elseif ctx.talk_menu~=nil then
   extra[#extra+1]='talk=menu:'..ctx.talk_menu
  else
   extra[#extra+1]='talk=lines'
  end
  if not ctx.talk_may then
   extra[#extra+1]='talk_owner='..tostring(ctx.talk_owner)
  end
 end
 if ctx.talk_aside~=nil then
  extra[#extra+1]='talk_aside='..ctx.talk_aside
 end
 if ctx.talk_question>0 then
  extra[#extra+1]='question='..ctx.talk_question
  if ctx.talk_answer_aside~=nil then
   extra[#extra+1]='answer='..ctx.talk_answer_aside
  end
 end
end

-- The dialog of a running conversation: its choices, named by the policy, or the menu it opened.
local function read_dialog(ctx)
 local options=M.talk_read_options(ctx)
 ctx.talk_dialog=#options>0 and dialog_up(ctx.env)
 if not ctx.talk_dialog then
  ctx.talk_menu=M.talk_shown_menu(ctx.env)
  return
 end
 local names=M.talk_ware_names(ctx)
 for _,option in ipairs(options) do
  M.talk_classify(ctx,option,names)
 end
 ctx.talk_options=options
end

M.reader{name='talk',order=30,read=function(ctx)
 ctx.talk_known=false
 ctx.talk_active=false
 ctx.talk_cancelling=false
 ctx.talk_dialog=false
 ctx.talk_options={}
 ctx.talk_menu=nil
 ctx.talk_person=nil
 ctx.talk_take=false
 ctx.talk_aside=nil
 local question,question_owner=M.talk_read_question(ctx)
 ctx.talk_question=question
 ctx.talk_question_owner=question_owner
 M.talk_read_owner(ctx)
 local active,cancelling=conversation_state(ctx.C)
 if active~=nil then
  ctx.talk_known=true
  ctx.talk_cancelling=cancelling
  ctx.talk_active=active and not cancelling
  if ctx.talk_active then
   read_dialog(ctx)
  end
  ctx.talk_person=M.talk_find_person(ctx)
  M.talk_track(ctx)
  M.talk_decide(ctx)
 end
 row_words(ctx)
end}

-- ---------------------------------------------------------------------------------------------------------------------
-- The bot's record of the talk of now (ctx.state.talk_session): it begins when a conversation is seen running and
-- ends when it is seen over. Kept from what X4 says, once per reading, by whichever talk rule is asked first; it
-- writes the bot's state only.

function M.talk_begin(ctx)
 local state=ctx.state
 local readings=ctx.readings or 0
 local answered=state.talk_answered_at
 local session={picks=0,picked={},stale=0,greyed=0,seen=0,menu_seen=0}
 if state.talk_opening~=nil then
  session.by='bot'              -- the person this driver called
  session.person=state.talk_opening.person
  state.talk_opening=nil
 elseif answered~=nil and readings-answered<=M.BOT_TALK_ANSWER_TALK then
  session.by='answer'           -- the talk MD started for the call this driver answered
 elseif state.talk_npc~=nil then
  session.by='builtin'          -- the person the built-in npc or station rule called (ctx.talk_to)
  session.person=tostring(state.talk_npc)
 else
  session.by='other'            -- a scene's talk, a person who speaks first, another rule's own call
 end
 state.talk_session=session
end

function M.talk_end(ctx)
 local state=ctx.state
 local session=state.talk_session
 state.talk_session=nil
 state.talk_ended_at=ctx.readings or 0
 if session.by=='builtin' then
  state.talk_npc=nil            -- the built-in goes on to its next person (its own wait would cancel nothing)
 end
end

-- The phase of a running talk, once per reading: how many readings the same choices (session.seen) or the same menu
-- (session.menu_seen, since session.menu_since) were shown, and since when the person speaks (session.listen_since).
-- The stand-aside and give-up steps are counted from these, whichever rule answers the reading.
function M.talk_track_phase(ctx,session)
 local tick=ctx.tick or 0
 if ctx.talk_dialog then
  session.listen_since=nil
  session.menu=nil
  local key=choices_key(ctx.talk_options)
  if key~=session.seen_key then
   session.seen_key=key
   session.seen=0
  end
  session.seen=session.seen+1
  return
 end
 session.seen_key=nil
 session.seen=0
 if ctx.talk_menu~=nil then
  session.listen_since=nil
  if session.menu~=ctx.talk_menu then
   session.menu=ctx.talk_menu
   session.menu_since=tick
   session.menu_seen=0
  end
  session.menu_seen=session.menu_seen+1
  return
 end
 session.menu=nil
 session.listen_since=session.listen_since or tick
end

function M.talk_track(ctx)
 local state=ctx.state
 local readings=ctx.readings or 0
 if state.talk_tracked==readings then
  return
 end
 state.talk_tracked=readings
 if ctx.talk_active and state.talk_session==nil then
  M.talk_begin(ctx)
 elseif not ctx.talk_active and state.talk_session~=nil then
  M.talk_end(ctx)
 end
 if ctx.talk_active and state.talk_session~=nil then
  M.talk_track_phase(ctx,state.talk_session)
 end
 local opening=state.talk_opening
 if opening~=nil and not ctx.talk_active and readings-opening.reading>=M.BOT_TALK_OPEN_READINGS then
  state.talk_opening=nil        -- the call opened no talk: its try is spent, the next comes after M.BOT_TALK_AGAIN
  state.talk_ended_at=readings
 end
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Rule talk: the choice of a running conversation.

-- How often this talk took a choice.
local function taken(session,option)
 return session.picked[option.plain] or 0
end

-- The selectable choices of now.
local function open_choices(options)
 local open={}
 for _,option in ipairs(options) do
  if option.selectable then
   open[#open+1]=option
  end
 end
 return open
end

-- The first open choice (by button) that passes the test and was taken fewer than times in this talk.
local function first_of(open,session,times,test)
 for _,option in ipairs(open) do
  if test(option) and taken(session,option)<times then
   return option
  end
 end
 return nil
end

-- Whether this talk may take a choice the policy does not know: a talk with the objective's person (this driver's or
-- the built-in's call), or the talk of a call this driver answered. Not a talk of unknown origin: another rule's
-- talk with a station's people offers the stock errands (hiring opens a menu) and no mission choice.
function M.talk_first_allowed(ctx,session)
 if session.by=='answer' then
  return true
 end
 if session.by=='other' then
  return false
 end
 local person=ctx.talk_person and ctx.talk_person.digits or ctx.target_id
 return session.person~=nil and session.person==person
end

-- The wanted choice of the best rank that may still be taken.
local function best_wanted(open,session)
 local best=nil
 for _,option in ipairs(open) do
  local times=option.class=='wanted' and (option.entry[4] or 1) or 0
  if taken(session,option)<times and (best==nil or option.rank<best.rank) then
   best=option
  end
 end
 return best
end

-- The choice by the policy's steps 1 to 5, and the step's name; nil when none fits (then the talk is left).
function M.talk_choose(ctx,session)
 local open=open_choices(ctx.talk_options)
 local choice=best_wanted(open,session)
 if choice then
  return choice,'policy'
 end
 choice=first_of(open,session,M.BOT_TALK_WARE_TIMES,function(option)
  return option.class=='ware'
 end)
 if choice then
  return choice,'ware'
 end
 choice=first_of(open,session,1,function(option)
  return option.class==nil and option.highlighted
 end)
 if choice then
  return choice,'highlight'
 end
 if M.talk_first_allowed(ctx,session) then
  choice=first_of(open,session,1,function(option)
   return option.class==nil
  end)
  if choice then
   return choice,'first'
  end
 end
 choice=first_of(open,session,M.BOT_TALK_MORE_TIMES,function(option)
  return option.class=='more'
 end)
 if choice then
  return choice,'more'
 end
 return nil
end

-- A choice taken: the stock dialog menu's call (SelectDialogOption with the button), and the talk's record of it.
function M.talk_pick(ctx,session,option,why,key)
 ctx.env.SelectDialogOption(option.button)
 session.picked[option.plain]=taken(session,option)+1
 session.picks=session.picks+1
 session.last_key=key
 session.stale=0
 session.greyed=0
 local named='text='..option.label
 if option.entry~=nil then
  named='id='..option.label..' what='..option.entry[3]
 end
 return 'talk pick='..option.button..' by='..why..' '..named
end

-- The talk left: 'back' first (a sub-list gives way to the one before it), 'goodbye' first when out is set; else
-- CancelConversation, as Escape ends a talk (once per M.BOT_TALK_STALE_READINGS readings with the same choices).
function M.talk_leave(ctx,session,key,why,out)
 local back=nil
 local goodbye=nil
 for _,option in ipairs(open_choices(ctx.talk_options)) do
  if option.class=='leave' then
   if option.entry[3]=='back' then
    if taken(session,option)<M.BOT_TALK_BACK_TIMES then
     back=back or option
    end
   else
    goodbye=goodbye or option
   end
  end
 end
 local choice=back or goodbye
 if out then
  choice=goodbye or back
 end
 if choice~=nil then
  return M.talk_pick(ctx,session,choice,'leave',key)..' '..why
 end
 ctx.env.CancelConversation()
 session.last_key=key
 session.stale=0
 return 'talk cancel '..why
end

-- No choice fits: greyed-out choices only are waited for a little (an item handed over makes one selectable), then
-- the talk is left.
function M.talk_nothing(ctx,session,key)
 if #open_choices(ctx.talk_options)==0 then
  session.greyed=session.greyed+1
  if session.greyed<M.BOT_TALK_GREYED_READINGS then
   return 'talk wait greyed='..session.greyed
  end
  return M.talk_leave(ctx,session,key,'greyed',false)
 end
 return M.talk_leave(ctx,session,key,'nothing_fits',false)
end

-- Whether a conversation's menu has been up long enough to be given up: M.BOT_TALK_MENU_TICKS and more than
-- M.BOT_TALK_OTHER_GRACE readings (until then it is left to the rule that clicks in it).
local function menu_spent(ctx,session)
 local tick=ctx.tick or 0
 local since=session.menu_since or tick
 return tick-since>=M.BOT_TALK_MENU_TICKS and session.menu_seen>M.BOT_TALK_OTHER_GRACE
end

-- Ticks the person has spoken without a choice.
local function listened_ticks(ctx,session)
 local tick=ctx.tick or 0
 return tick-(session.listen_since or tick)
end

-- No dialog: the person speaks, or the conversation opened a menu. Listen; give up only after a long time (the times
-- are kept by M.talk_track_phase).
function M.talk_listen(ctx,session)
 local tick=ctx.tick or 0
 local menu=ctx.talk_menu
 if menu~=nil then
  if not menu_spent(ctx,session) then
   return 'talk menu='..menu..' wait'
  end
  session.menu_since=tick
  session.menu_seen=0
  ctx.env.CancelConversation()
  return 'talk give_up menu='..menu
 end
 local listened=listened_ticks(ctx,session)
 if listened<M.BOT_TALK_LISTEN_TICKS then
  return 'talk listen'
 end
 session.listen_since=tick
 ctx.env.CancelConversation()
 return 'talk give_up listened='..math.floor(listened/M.BOT_TALK_TICKS_PER_SECOND)..'s'
end

-- The steps the talk rule takes at once in a talk of unknown origin; the others wait for the grace period.
local OTHER_AT_ONCE={policy=true,ware=true,highlight=true}

-- Whether the talk rule takes the dialog of now: always in a talk of its own (its call, the built-in's, an answered
-- call's); in a talk of unknown origin (another rule's own call, a scene's) only for a policy, ware or highlighted
-- choice, its own pick still pending, or after M.BOT_TALK_OTHER_GRACE readings with the same choices (the other
-- rule did not choose: then more options or the leave step).
local function takes_dialog(ctx,session)
 if session.by~='other' then
  return true
 end
 if session.last_key~=nil and session.last_key==session.seen_key then
  return true
 end
 if session.picks>=M.BOT_TALK_PICKS then
  return true
 end
 local _,why=M.talk_choose(ctx,session)
 if OTHER_AT_ONCE[why] then
  return true
 end
 return session.seen>M.BOT_TALK_OTHER_GRACE
end

-- What the talk rules do this reading (decided in the reader, after the phase is kept): ctx.talk_take when rule talk
-- (order 45) plays it; else ctx.talk_aside names the phase left to later rules: 'dialog' or 'menu' (held for them by
-- rule talk_hold at 191, after every rule that chooses or clicks in its own talk), or 'lines' of a talk the bot did
-- not open (rule talk_quiet at 590: the flying and fighting rules go on, the built-in npc and station rules do not
-- call anyone into a running talk).
function M.talk_decide(ctx)
 local session=ctx.state.talk_session
 if not ctx.talk_active or ctx.talk_may~=true or session==nil then
  return
 end
 local take=false
 local aside=nil
 if ctx.talk_dialog then
  take=takes_dialog(ctx,session)
  aside='dialog'
 elseif ctx.talk_menu~=nil then
  take=menu_spent(ctx,session)
  aside='menu'
 else
  local own=session.by=='bot' or session.by=='builtin'
  take=own or listened_ticks(ctx,session)>=M.BOT_TALK_LISTEN_TICKS
  aside='lines'
 end
 ctx.talk_take=take
 if not take then
  ctx.talk_aside=aside
 end
end

-- One reading of a running conversation.
function M.talk_drive(ctx)
 local session=ctx.state.talk_session
 if not ctx.talk_dialog then
  return M.talk_listen(ctx,session)
 end
 local key=choices_key(ctx.talk_options)
 if key==session.last_key and session.stale<M.BOT_TALK_STALE_READINGS then
  session.stale=session.stale+1
  return 'talk wait same_choices='..session.stale
 end
 if session.picks>=M.BOT_TALK_PICKS then
  return M.talk_leave(ctx,session,key,'picks='..session.picks,true)
 end
 local choice,why=M.talk_choose(ctx,session)
 if choice==nil then
  return M.talk_nothing(ctx,session,key)
 end
 return M.talk_pick(ctx,session,choice,why,key)
end

-- ---------------------------------------------------------------------------------------------------------------------
-- Rules talk_aboard and talk_open: the call of the objective's person.

-- The key of one objective step's person: the mission, its briefing step, the objective's text, the person.
function M.talk_key(ctx,person)
 local mission=ctx.mission and ctx.mission.id or '?'
 return table.concat({mission,tostring(ctx.objective_step or 0),ctx.text or '',person.digits},'|')
end

-- How often this driver called the person (digits) for the objective step of now: rule foot (native_gate_bot_foot.lua)
-- goes to the person on foot once the quick calls (M.BOT_TALK_TRIES) moved nothing.
function M.talk_calls(ctx,digits)
 local state=ctx.state
 if type(state)~='table' or type(state.talk_tries)~='table' then
  return 0
 end
 return state.talk_tries[M.talk_key(ctx,{digits=digits})] or 0
end

-- The person of this driver's call under way or of the talk it plays, for ctx.talking_with (the module's TALKERS).
M.talker{name='talk',with=function(ctx)
 local state=ctx.state
 if type(state)~='table' then
  return nil
 end
 if state.talk_opening~=nil then
  return state.talk_opening.person
 end
 if state.talk_session~=nil then
  return state.talk_session.person
 end
 return nil
end}

-- The call (StartConversationFromMenu 'default', as the interact menu's Comm): the first M.BOT_TALK_TRIES of one
-- objective step M.BOT_TALK_AGAIN readings after the talk before, later ones every M.BOT_TALK_LATER readings (the
-- person's choice may come later: an office made when its station comes near, an item handed over). The ship waits
-- there meanwhile.
function M.talk_call(ctx)
 local state=ctx.state
 local person=ctx.talk_person
 local key=M.talk_key(ctx,person)
 state.talk_tries=state.talk_tries or {}
 local tries=state.talk_tries[key] or 0
 local readings=ctx.readings or 0
 if state.talk_opening~=nil then
  return 'talk opening npc='..person.digits..' wait'
 end
 local pause=M.BOT_TALK_AGAIN
 local waiting='again_wait'
 if tries>=M.BOT_TALK_TRIES then
  pause=M.BOT_TALK_LATER
  waiting='later'
 end
 local ended=state.talk_ended_at
 if ended~=nil and readings-ended<pause then
  ctx.settle()
  return 'talk npc='..person.digits..' tries='..tries..' '..waiting
 end
 ctx.settle()
 ctx.env.StartConversationFromMenu('default',person.lua)
 tries=tries+1
 state.talk_tries[key]=tries
 state.talk_opening={person=person.digits,reading=readings}
 return 'talk open npc='..person.digits..' '..person.how..' try='..tries..(person.aboard and ' aboard' or '')
end

-- Whether X4's one conversation is free: known, not running, not ending.
local function conversation_free(ctx)
 return ctx.talk_known==true and ctx.talk_active~=true and ctx.talk_cancelling~=true
end

-- The person to call now, or nil: X4's conversation is free, the player may start one, the objective names a person,
-- the ship is there.
local function call_due(ctx)
 if not conversation_free(ctx) or ctx.talk_may_start~=true then
  return nil
 end
 M.talk_track(ctx)
 if ctx.kind~='object' or not ctx.has_ship then
  return nil
 end
 return ctx.talk_person
end

-- ---------------------------------------------------------------------------------------------------------------------
-- The rules.

-- Whether a question is to be answered now: not yet answered, or still asking after M.BOT_TALK_ANSWER_AGAIN readings.
function M.talk_answer_due(state,id,readings)
 local record=(state.talk_answers or {})[id]
 if record==nil then
  return true
 end
 return record.count<M.BOT_TALK_ANSWERS and readings-record.reading>=M.BOT_TALK_ANSWER_AGAIN
end

M.rule{name='talk_answer',order=40,
 when=function(ctx)
  local id=ctx.talk_question
  if type(id)~='number' or id<=0 or ctx.talk_may_answer~=true then
   return false
  end
  if ctx.talk_active==true or ctx.talk_cancelling==true then
   return false
  end
  if type(ctx.env.RaisePlayerInteractionEvent)~='function' then
   return false
  end
  return M.talk_answer_due(ctx.state,id,ctx.readings or 0)
 end,
 act=function(ctx)
  local state=ctx.state
  local id=ctx.talk_question
  state.talk_answers=state.talk_answers or {}
  local record=state.talk_answers[id] or {count=0}
  record.count=record.count+1
  record.reading=ctx.readings or 0
  state.talk_answers[id]=record
  state.talk_answered_at=record.reading
  ctx.env.RaisePlayerInteractionEvent(id)
  return 'call answer id='..id..' try='..record.count
 end}

M.rule{name='talk',order=45,
 when=function(ctx)
  return ctx.talk_known==true and ctx.talk_take==true and ctx.state.talk_session~=nil
 end,
 act=function(ctx)
  return M.talk_drive(ctx)
 end}

-- A dialog or a conversation's menu left to later rules: held here, after every rule that chooses or clicks in its
-- own talk (guild 80, passenger 94, hand-in 95, foot 150, crew 190), before undock (200), dock,
-- the approach and the built-in npc and station rules, which would leave the station or call into the running talk.
M.rule{name='talk_hold',order=191,
 when=function(ctx)
  return ctx.talk_aside=='dialog' or ctx.talk_aside=='menu'
 end,
 act=function(ctx)
  local session=ctx.state.talk_session
  if ctx.talk_aside=='menu' then
   return 'talk aside menu='..tostring(ctx.talk_menu)..' wait'
  end
  return 'talk aside dialog by='..session.by..' seen='..session.seen
 end}

-- The lines of a talk the bot did not open (an MD comm in a fight or a guidance flight): the hunt, the flight and the
-- fight go on before this; the rules after it (npc 600, station 700, near 900) would call into the running talk.
M.rule{name='talk_quiet',order=590,
 when=function(ctx)
  return ctx.talk_aside=='lines'
 end,
 act=function(ctx)
  return 'talk aside lines by='..ctx.state.talk_session.by
 end}

M.rule{name='talk_aboard',order=190,
 when=function(ctx)
  local person=call_due(ctx)
  return person~=nil and person.aboard==true
 end,
 act=function(ctx)
  return M.talk_call(ctx)
 end}

M.rule{name='talk_open',order=290,
 when=function(ctx)
  local person=call_due(ctx)
  return person~=nil and person.near==true
 end,
 act=function(ctx)
  return M.talk_call(ctx)
 end}
