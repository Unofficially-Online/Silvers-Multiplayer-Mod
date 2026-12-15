"""A selection's order as one batch (presentation/ui/menus/ui_bulk.h, native_gate_ui_replay_core.lua K.bulk_* /
S.bulk_close / S.apply; native_gate_ui_bulk_orders). The owner, 14 Dec 2026: "assigning ships to stations happens 1 by 1
which is quite slow when a player does a bunch of orders it should be in bulk".

Covers the Lua half under LuaJIT with the native half mocked as ui_bulk.h behaves (the hold, the parts, a slot's
reassembly, the stall drop): the record packs byte for byte (1, 2, 50, 300 ships), the switch off as before. The native
half is tested in C: src/native/engine/presentation/ui/menus/tests/test_ui_bulk.h."""
import importlib.util
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('test_native_gate_ui_replay_bulk', ROOT/'tests/test_native_gate_ui_replay.py')
replay = importlib.util.module_from_spec(spec)
spec.loader.exec_module(replay)
client, values = replay.client, replay.values

# The native half as presentation/ui/menus/ui_bulk.h has it (a part carries 155 bytes, part 0 12 fewer), the send queue, the menus.
MOCK = r'''
  QUEUE={};APPLIED={};GONE={};HELD={};HOLDING=false;PART_DATA=155;CHECK=12;RX={};BULK_ON=true
  local function hex(b) return (b:gsub('.',function(c) return string.format('%02x',c:byte()) end)) end
  local function u32(v) return string.char(v%256,math.floor(v/256)%256,math.floor(v/65536)%256,math.floor(v/16777216)%256) end
  function REF(ship) return string.format('%016x',ship)..string.format('%08x',(ship*2654435761)%4294967296) end
  gate.ui_replay_ref=function(d) return REF(tonumber(d)) end
  -- one event of the client: held while a hold is open, else into the send queue (presentation/ui/replay/ui_replay.h uirep_push)
  function capture(op,bytes,pred)
    if HOLDING then HELD[#HELD+1]={op=op,hex=hex(bytes),pred=pred} else QUEUE[#QUEUE+1]={op=op,hex=hex(bytes)} end
  end
  gate.ui_bulk_hold=function(on) if not BULK_ON then return 0 end HOLDING=on==1;return 1 end
  gate.ui_bulk_count=function() return #HELD end
  gate.ui_bulk_take=function()
    HOLDING=false
    if #HELD==0 then return nil end
    local out={};for i,e in ipairs(HELD) do out[i]=e.op..':'..e.hex..':'..(e.pred and tostring(e.pred) or '') end
    return table.concat(out,';')
  end
  gate.ui_bulk_release=function() local n=#HELD;for _,e in ipairs(HELD) do QUEUE[#QUEUE+1]={op=e.op,hex=e.hex} end HELD={};return n end
  SEQ=0
  gate.ui_bulk_commit=function(h)
    local record=X4LAN_UI_REPLAY_CORE.hex2bin(h);SEQ=SEQ+1
    local n=#record;local parts=math.ceil((n+CHECK)/PART_DATA);local at=1
    for index=0,parts-1 do
      local head=string.char(SEQ%256,index%256,math.floor(index/256),parts%256,math.floor(parts/256))
      local room=PART_DATA
      if index==0 then head=head..u32(n)..string.rep('\0',8);room=PART_DATA-CHECK end
      QUEUE[#QUEUE+1]={op=0x4b,hex=hex(head..record:sub(at,at+room-1))};at=at+room
    end
    HELD={};return parts
  end
  -- every client: a slot's parts reassembled (the check is the C test's); the stall drop after 900 steps
  function new_rx() return {} end
  function bulk_part(rx,slot,h,tick)
    local b=X4LAN_UI_REPLAY_CORE.hex2bin(h)
    local index,count=b:byte(2)+256*b:byte(3),b:byte(4)+256*b:byte(5)
    local x=rx[slot]
    if index==0 then x={data={},next=0,count=count};rx[slot]=x;b=b:sub(1+5+CHECK) else
      if not x or index~=x.next then rx[slot]=nil;return nil,'torn' end
      b=b:sub(6)
    end
    x.data[#x.data+1]=b;x.next=x.next+1;x.last=tick
    if x.next<x.count then return 0 end
    rx[slot]=nil;return 1,hex(table.concat(x.data))
  end
  gate.ui_bulk_event_ok=function(slot,op,h) return 1 end
  gate.ui_replay_queue_run=function(slot,h)
    local ship=tonumber(h:sub(7,22),16)
    if GONE[ship] then APPLIED[#APPLIED+1]=TICK..'|'..slot..'|'..h..'|gone';return false,'gone' end
    APPLIED[#APPLIED+1]=TICK..'|'..slot..'|'..h;return true,'ran'
  end
  -- X4's shape (menu_interactmenu.lua buttonAssignCommander): every selected ship's loop reset, then its order: a create
  -- answering with its predicted index, seven parameters on that index, the enable. The bytes as the queue family has
  -- them: hook, seen u16, the ship's reference, then the call's own.
  STATION=777
  function ev(hook,ship,rest) return string.char(hook,3,0)..X4LAN_UI_REPLAY_CORE.hex2bin(REF(ship))..(rest or '') end
  C.ResetOrderLoop=function(ship) capture(0x44,ev(0x10,ship)) end
  function predicted(ship) return 1+(ship%3) end
  IM={name='InteractMenu',selectedplayerships={}}
  function IM.orderAssignCommander(ship,commander,assignment)
    local p=u32(predicted(ship));local cmd=X4LAN_UI_REPLAY_CORE.hex2bin(REF(commander))
    capture(0x44,ev(0x11,ship,string.char(#assignment)..assignment..cmd..p),predicted(ship))
    for i=1,7 do capture(0x44,ev(0x12,ship,p..string.char(i)..cmd)) end
    capture(0x44,ev(0x13,ship,p))
  end
  function IM.buttonAssignCommander(assignment)
    for _,ship in ipairs(IM.selectedplayerships) do C.ResetOrderLoop(ship);IM.orderAssignCommander(ship,STATION,assignment) end
  end
  function make(own_slot,bulk)
    local S=X4LAN_UI_REPLAY_CORE.session({gate=gate,C=C,env=env,log=log,mask=4+128,slot_ships=function() return {} end,own_slot=own_slot,
      present=function() return true end,local_mark=function() end,menus=function() return {IM} end,bulk_orders=bulk,
      notify=function() end})
    S.unblocked['InteractMenu.orderAssignCommander']=true;S.unblocked['InteractMenu.buttonAssignCommander']=true
    return S
  end
  -- a receiving client: its own rx; S.apply at each tick with that tick's events of every slot
  function receiver(own_slot)
    local S=make(own_slot,true);local rx=new_rx()
    return {S=S,rx=rx,apply=function(tick,list)
      gate.ui_bulk_part=function(slot,h,t) return bulk_part(rx,slot,h,t) end
      gate.ui_bulk_sweep=function(t)
        local mask=0
        for slot,x in pairs(rx) do if t>=x.last+900 then rx[slot]=nil;mask=mask+2^(slot-1) end end
        return mask
      end
      DUE={[tick]=list};TICK=tick;S.apply(tick)
    end}
  end
  -- the stream the sender's queue sends: one section a step, `per` events each (a part is one event)
  function wire(slot,per)
    local ticks={};local t=0
    while #QUEUE>0 do
      t=t+1;local out={}
      for i=1,per do if #QUEUE==0 then break end local e=table.remove(QUEUE,1);out[#out+1]=slot..':'..e.op..':'..e.hex end
      ticks[t]=table.concat(out,';')
    end
    return ticks
  end
  function ships(n,first) local out={};for i=1,n do out[i]=(first or 1000)+i end;return out end
'''


def session(n, slot=2, bulk=True, first=1000):
    lua, g = client()
    lua.execute(MOCK)
    lua.execute('SENDER=make(%d,%s);IM.selectedplayerships=ships(%d,%d)' % (slot, 'true' if bulk else 'nil', n, first))
    return lua, g


class SelectionTests(unittest.TestCase):
    def test_each_player_selects_only_fighters_in_their_sector_before_skipping(self):
        lua, g = client()
        lua.execute('''
          local env = {
            ConvertStringToLuaID=tonumber, ConvertIDTo64Bit=tonumber,
            GetComponentData=function() return 'ship_arg_s_fighter_01_a_macro' end,
            GetContextByClass=function(id) return id % 2 end,
            IsSameComponent=function(a,b) return a == b end,
            GetContainedShipsByOwner=function() return {8, 7, 1, 2, 4, 6, 3, 5} end
          }
          function select_fighters(player,n,skip)
            local C = {GetPlayerOccupiedShipID=function() return player end}
            return X4LAN_UI_REPLAY_CORE.bulk_selection({env=env,C=C},n,skip)
          end
        ''')
        for player, fighters in ((1, [3, 5, 7]), (2, [4, 6, 8])):
            self.assertEqual(values(g.select_fighters(player, 100, 0)), fighters)
            self.assertEqual(values(g.select_fighters(player, 2, 0)), fighters[:2])
            self.assertEqual(values(g.select_fighters(player, 2, 2)), fighters[2:])


class RecordTests(unittest.TestCase):
    """K.bulk_encode / K.bulk_decode: what every client runs is byte for byte what the sender captured."""

    def roundtrip(self, n):
        lua, g = session(n, bulk=False)
        lua.execute('''
          IM.buttonAssignCommander('trade')  -- the switch off: the events as they are, into the queue
          local K=X4LAN_UI_REPLAY_CORE
          events,units={},{}
          for i,e in ipairs(QUEUE) do events[i]={op=e.op,data=K.hex2bin(e.hex),pred=nil} end
          -- the creates' predicted index, the units' ends, as the hold and the session mark them
          local per=10
          for i,s in ipairs(IM.selectedplayerships) do
            events[(i-1)*per+2].pred=predicted(s);units[i]={last=i*per,ref=K.hex2bin(REF(s))}
          end
          record,counts=K.bulk_encode(events,units)
          decoded=assert(K.bulk_decode(record))
          same=#decoded==#events
          for i=1,#events do if decoded[i].op~=events[i].op or decoded[i].data~=events[i].data then same=false end end
          size=#record
        ''')
        self.assertTrue(g.same, n)
        return g

    def test_one_two_fifty_three_hundred_ships_pack_and_unpack_exactly(self):
        sizes = {}
        for n in (1, 2, 50, 300):
            g = self.roundtrip(n)
            sizes[n] = g.size
            self.assertEqual(g.counts.templates + g.counts.repeats, n)
        # the order indices differ (1..3 by ship): three templates at most, every other ship 17 bytes
        self.assertLessEqual(sizes[50], 3 * 600 + 50 * 17)
        self.assertLessEqual(sizes[300], 3 * 600 + 300 * 17)
        self.assertLess(sizes[300], 300 * 10 * 30 / 4)   # under a quarter of the events as they are

    def test_a_copy_of_the_index_that_is_no_index_stays(self):
        lua, g = session(3)
        lua.execute('''
          local K=X4LAN_UI_REPLAY_CORE
          local s={K.hex2bin(REF(11)),K.hex2bin(REF(12)),K.hex2bin(REF(13))}
          local p=string.char(1,0,0,0)
          -- ship 1's events hold its index 1 also as a value that is no index; ships 2 and 3 have index 2 and the same
          -- value 1: the template's indexes are the copies the repeats change, the value stays
          events={{op=0x44,data=s[1]..p..p,pred=1},{op=0x44,data=s[2]..string.char(2,0,0,0)..p,pred=2},{op=0x44,data=s[3]..string.char(2,0,0,0)..p,pred=2}}
          units={{last=1,ref=s[1]},{last=2,ref=s[2]},{last=3,ref=s[3]}}
          record,counts=K.bulk_encode(events,units)
          decoded=assert(K.bulk_decode(record))
          same=#decoded==3
          for i=1,3 do if decoded[i].data~=events[i].data then same=false end end
        ''')
        self.assertTrue(g.same)
        self.assertEqual((g.counts.templates, g.counts.repeats), (1, 2))

    def test_a_malformed_or_nested_record_is_refused_alike(self):
        lua, g = session(1)
        for record, why in (("''", 'version'), ("'\\2'", 'version'), ("'\\1\\1'", 'truncated'), ("'\\1\\9'", 'kind'),
                            ("'\\1\\3'..string.rep('a',12)", 'no_template'), ("'\\1\\0\\75\\0'", 'nested')):
            events, got = lua.eval('X4LAN_UI_REPLAY_CORE.bulk_decode(%s)' % record)
            self.assertIsNone(events, record)
            self.assertEqual(got, why, record)


class SessionTests(unittest.TestCase):
    """A click's orders through the sender's session with the switch off."""

    def test_switch_off_keeps_the_waiting_list(self):
        lua, g = session(50, 2, False)
        lua.execute("IM.buttonAssignCommander('trade');at_click=#QUEUE")
        self.assertEqual(g.at_click, 500)                         # the mock queue never fills: the old path sends at once
        self.assertEqual(len(g.HELD), 0)


class SwitchTests(unittest.TestCase):
    def test_the_switch_is_a_session_default_after_ui_replay(self):
        defaults = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')
        self.assertIn("{'native_gate_ui_bulk_orders',true,'native_gate_ui_replay',", defaults)
        probe = (ROOT/'tools/dev/native_gate_probe.lua').read_text(encoding='utf-8')
        self.assertIn('gate.ui_bulk(1)', probe)
        self.assertIn('bulk_orders=cfg.native_gate_ui_bulk_orders', probe)
        source = (ROOT/'src/native/engine/session/join/join/saver.h').read_text(encoding='utf-8')
        self.assertIn('uibulk_in_flight()', source)


if __name__ == '__main__':
    unittest.main()
