-- The places every player's map shows, refreshed on every client alike (native_gate_map_fresh). Pure Lua, no engine calls
-- (LuaJIT-tested through tests/test_native_gate_map_fresh.py); the gate side is src/native/engine/presentation/ui/map_fresh.h.
-- X4's map asks X4 to republish the positions in each sector it draws. The simulation reads those published positions, so
-- a request one client makes alone parts the clients (#117): presentation/ui/map_specs.h refuses it. Here the request travels:
-- each client sends the sectors and highways its map and radar draw (changes only), and every client adds X4's own
-- refresh for all of them at the same tick.
-- A place ('ref'): its runtime ID, the same on every client (as the UI replay's references), ten hex digits.
-- Input section 'mapview' (kind 0x5a): version 1, then 1..4 changes of 6 bytes: 1 add or 0 remove, the ID
-- (5 bytes, little endian).
X4LAN_MAP_FRESH_CORE={}
local K=X4LAN_MAP_FRESH_CORE
K.VERSION=1
K.OPS=4          -- changes in one blob
K.SLOT_MAX=16    -- places of one player
K.TOTAL=48       -- places refreshed at one refresh tick; more take turns
K.EVERY=2        -- X4's request publishes in two steps, so every second tick refreshes every step
K.RETRY=90       -- a change that has not come back after this many ticks is sent again
K.HOLD=10        -- no refresh from a join's SAVE_AT until this many ticks after its save tick
local function ref_ok(ref) return type(ref)=='string' and #ref==10 and not ref:find('[^0-9a-f]') and ref~='0000000000' end
K.ref_ok=ref_ok
function K.encode(ops)
 if type(ops)~='table' or #ops<1 or #ops>K.OPS then return nil,'count' end
 local out={string.format('%02x',K.VERSION)}
 for _,op in ipairs(ops) do
  if not ref_ok(op.ref) then return nil,'ref' end
  out[#out+1]=op.add and '01' or '00'
  for i=5,1,-1 do out[#out+1]=op.ref:sub(2*i-1,2*i) end
 end
 return table.concat(out)
end
function K.decode(hex)
 if type(hex)~='string' or hex:find('[^0-9a-f]') or (#hex-2)%12~=0 then return nil,'length' end
 local n=(#hex-2)/12
 if n<1 or n>K.OPS then return nil,'length' end
 if tonumber(hex:sub(1,2),16)~=K.VERSION then return nil,'version' end
 local ops={}
 for i=1,n do
  local at=3+12*(i-1)
  local flags=tonumber(hex:sub(at,at+1),16)
  if flags>1 then return nil,'flags' end
  local id={}
  for j=5,1,-1 do id[#id+1]=hex:sub(at+2*j,at+2*j+1) end
  local ref=table.concat(id)
  if not ref_ok(ref) then return nil,'ref' end
  ops[i]={add=flags==1,ref=ref}
 end
 return ops
end
-- o: slot (this client's), wants() -> 'ref,ref,...' of what this client's map and radar asked for in the last second (its
-- own, never the same on two clients), refresh(ref) -> 1 the place is here and X4's refresh was added, 0 it is not;
-- observe (true: the lists travel, nothing is refreshed), rows (N: rows(tick, ref) every N ticks), log.
function K.client(o)
 local C={sets={},hold_until=0,pending={},refusals=0,refreshes=0,missing=0}
 for k=1,8 do C.sets[k]={list={},has={}} end
 local function remove(s,ref)
  if not s.has[ref] then return end
  s.has[ref]=nil
  for i,r in ipairs(s.list) do if r==ref then table.remove(s.list,i);break end end
 end
 -- Every client, the same tick: slot k's list is empty again (its player left, or joins).
 function C.clear(k) C.sets[k]={list={},has={}} end
 -- Every client, at a join's SAVE_AT for the save tick t: no refresh until t+HOLD, so none is half published in the save.
 function C.hold(t) C.hold_until=math.max(C.hold_until,t+K.HOLD) end
 -- Every player's places, each once, in one order everywhere.
 function C.union()
  local seen,out={},{}
  for k=1,8 do for _,ref in ipairs(C.sets[k].list) do if not seen[ref] then seen[ref]=true;out[#out+1]=ref end end end
  table.sort(out)
  return out
 end
 function C.apply(tick,inputs)
  local receipt={}
  for k=1,math.min(#inputs,8) do
   local hex=inputs[k]
   if hex and hex~='' then
    local ops,why=K.decode(hex)
    if not ops then
     C.refusals=C.refusals+1;receipt[#receipt+1]=k..':refused_'..why
     o.log('MAP_FRESH_REFUSED tick='..tick..' slot='..k..' reason='..why)
    else
     local s=C.sets[k]
     for _,op in ipairs(ops) do
      local done='-'
      if op.add and not s.has[op.ref] and #s.list<K.SLOT_MAX then s.has[op.ref]=true;s.list[#s.list+1]=op.ref;done='+'
      elseif not op.add and s.has[op.ref] then remove(s,op.ref);done='+' end
      if k==o.slot then C.pending[(op.add and '+' or '-')..op.ref]=nil end
      receipt[#receipt+1]=k..':'..(op.add and 'a' or 'd')..op.ref..done
     end
    end
   end
  end
  local held=tick<=C.hold_until
  if tick%K.EVERY==0 and not held then
   local all=C.union()
   local n=#all
   if n>0 then
    local count,first,found=math.min(n,K.TOTAL),0,0
    if n>K.TOTAL then first=(math.floor(tick/K.EVERY)*K.TOTAL)%n end
    if not o.observe then
     for i=0,count-1 do
      if o.refresh(all[(first+i)%n+1])==1 then found=found+1 else C.missing=C.missing+1 end
     end
     C.refreshes=C.refreshes+found
    end
    receipt[#receipt+1]='r'..n..'/'..found
   end
  end
  if o.rows and o.row and tick%o.rows==0 and not held then
   local all=C.union()
   for i=1,math.min(#all,K.TOTAL) do o.row(tick,all[i]) end
  end
  return #receipt>0 and ('MAPVIEW_1|'..table.concat(receipt,',')) or nil
 end
 -- This client's changes: what its map shows against the list every client holds for its slot.
 function C.proposal(tick,budget)
  local mine,wanted,show,count=C.sets[o.slot],{},{},0
  for ref in (o.wants() or ''):gmatch('[^,]+') do if ref_ok(ref) then wanted[#wanted+1]=ref end end
  -- A full list keeps what it holds and is still shown; the rest in the order the map asked.
  for _,ref in ipairs(wanted) do if mine.has[ref] and not show[ref] then show[ref]=true;count=count+1 end end
  for _,ref in ipairs(wanted) do if not show[ref] and count<K.SLOT_MAX then show[ref]=true;count=count+1 end end
  local fit=math.min(K.OPS,budget and math.floor((budget-2)/12) or K.OPS)
  local ops={}
  local function offer(add,ref)
   local key=(add and '+' or '-')..ref
   local at=C.pending[key]
   if #ops<fit and not (at and tick-at<K.RETRY) then ops[#ops+1]={add=add,ref=ref};C.pending[key]=tick end
  end
  for _,ref in ipairs(mine.list) do if not show[ref] then offer(false,ref) end end
  for _,ref in ipairs(wanted) do if show[ref] and not mine.has[ref] then offer(true,ref);show[ref]=nil end end
  for key,at in pairs(C.pending) do if tick-at>=K.RETRY then C.pending[key]=nil end end
  return #ops>0 and K.encode(ops) or nil
 end
 function C.refused() C.pending={} end
 -- A joiner's: the lists and the hold at the save tick.
 function C.state()
  local parts={}
  for k=1,8 do if #C.sets[k].list>0 then parts[#parts+1]=k..':'..table.concat(C.sets[k].list,'+') end end
  return 'v1|'..C.hold_until..'|'..(#parts>0 and table.concat(parts,';') or '-')
 end
 function C.restore(text)
  local hold,list=tostring(text):match('^v1|(%d+)|(.+)$')
  assert(hold,'map fresh: join state '..tostring(text):sub(1,60))
  C.hold_until=tonumber(hold);C.pending={}
  for k=1,8 do C.clear(k) end
  if list~='-' then
   for part in list:gmatch('[^;]+') do
    local k,refs=part:match('^([1-8]):(.+)$')
    assert(k,'map fresh: join state '..part:sub(1,60))
    local s=C.sets[tonumber(k)]
    for ref in refs:gmatch('[^+]+') do
     assert(ref_ok(ref) and not s.has[ref] and #s.list<K.SLOT_MAX,'map fresh: join state place '..ref)
     s.has[ref]=true;s.list[#s.list+1]=ref
    end
   end
  end
 end
 function C.status()
  local counts={}
  for k=1,8 do counts[k]=#C.sets[k].list end
  return 'places='..table.concat(counts,'/')..' all='..#C.union()..' refreshes='..C.refreshes..' missing='..C.missing..
   ' hold='..C.hold_until..' refusals='..C.refusals..' mode='..(o.observe and 'observe' or 'on')
 end
 return C
end
