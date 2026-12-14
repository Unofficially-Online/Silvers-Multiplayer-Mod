"""Plan op go (tools/dev/native_gate_bot_op_travel.lua): this client's player goes to a sector, a place in a sector or an
object without a mission, by the map's Plot course and the autopilot. Mocked: LuaJIT with the mocked exports of
tests/mission_bot_harness.py's base (the order of the calls and the answers, not the game)."""
import re
import unittest

from mission_bot_harness import ROOT, base
from native_text import module  # noqa: E402

SOURCE = ROOT / 'tools/dev/native_gate_bot_op_travel.lua'

ERLKING = 'ship_pir_xl_battleship_01_a_macro'
WINDFALL = 'cluster_502_sector001_macro'

# Sector 100 (Windfall III, WINDFALL) and sector 200 (elsewhere) in cluster 10; with W.unknown, Windfall is in cluster 11,
# which only GetClusters(false) lists. The player's ship is 555; two Erlkings (4242 near, 4343 far) in Windfall, owned by
# loanshark; slot 2's ship is 777. The autopilot calls set AP unless W.ap_stays (a captured call applies later).
WORLD = r'''
  W={ship_sector='200',pos={x=0,y=0,z=0},dist={},guidance=nil,activity=nil,unknown=false,ap_stays=false,ship=555}
  AP=false
  local function digits(id) return tostring(id):match('(%d+)') end
  MACROS={['100']='Cluster_502_Sector001_macro',['200']='cluster_001_sector001_macro',['4242']='ship_pir_xl_battleship_01_a_macro',
          ['4343']='ship_pir_xl_battleship_01_a_macro',['4444']='ship_arg_s_fighter_01_a_macro'}
  C.GetPlayerOccupiedShipID=function() return W.ship+0ULL end
  C.IsAutoPilotActive=function() return AP==true end
  C.ToggleAutoPilot=function(check) note('toggle:'..tostring(check));if not W.ap_stays then AP=true end;return true end
  C.SetGuidance=function(id,o) note(string.format('guidance:%s:%d/%d/%d',digits(id),o.x,o.y,o.z));W.guidance=digits(id) end
  C.EndGuidance=function() note('end_guidance');W.guidance=nil end
  C.GetDistanceBetween=function(a,b) return W.dist[digits(b)] or -1 end
  C.GetObjectPositionInSector=function(id) return W.pos end
  C.IsComponentClass=function(id,class) return class=='sector' and (digits(id)=='100' or digits(id)=='200') end
  C.CanStartTravelMode=function(ship) return true end
  C.StartPlayerActivity=function(a) note('activity:'..a) end
  env.ConvertIDTo64Bit=function(u) return tonumber(ids[u])+0ULL end
  env.GetClusters=function(known)
    if known then return {make_id('10')} end
    return {make_id('10'),make_id('11')}
  end
  env.GetSectors=function(cluster)
    if ids[cluster]=='11' then return W.unknown and {make_id('100')} or {} end
    if W.unknown then return {make_id('200')} end
    return {make_id('200'),make_id('100')}
  end
  env.GetComponentData=function(id,field)
    local d=ids[id]
    if field=='macro' then return MACROS[d] end
    if field=='sectorid' then
      if d=='555' then return make_id(W.ship_sector) end
      if d=='4242' or d=='4343' or d=='4444' then return make_id('100') end
      if d=='777' then return make_id(W.slot_sector or '100') end
    end
    return nil
  end
  env.GetContainedStations=function(sector,flag) return {} end
  env.GetContainedObjectsByOwner=function(owner,sector)
    if owner=='loanshark' and ids[sector]=='100' then return {make_id('4343'),make_id('4242')} end
    if owner=='argon' and ids[sector]=='100' then return {make_id('4444')} end
    return {}
  end
  env.GetActiveGuidanceMissionComponent=function() if W.guidance then return make_id(W.guidance) end return nil end
  env.GetPlayerActivity=function() return W.activity end
  tools={C=C,env=env,gate=gate,own_slot=1,
    slot_id=function(k) return ffi.new('UniverseID',k==1 and 555 or 777) end,
    slot_lua=function(k) return make_id(k==1 and '555' or '777') end,
    saved_id=function(name) return 4242ULL end,
    saved_lua=function(name) return make_id('4242') end}
  function go(...)
    local by=X4LAN_UI_REPLAY_CORE.script({{1,'go',...}},0,tools)
    return by[1][1].call()
  end
'''


def world(**values):
    lua, g = base.lua_client()
    lua.execute(WORLD)
    for key, value in values.items():
        g.W[key] = value
    return lua, g


def calls(g):
    return base.values(g.calls)


def clear(lua):
    lua.execute('calls={}')


class CompileTests(unittest.TestCase):
    def test_go_is_a_scoped_players_call_not_a_fixture(self):
        lua, g = world()
        lua.execute("by=X4LAN_UI_REPLAY_CORE.script({{5,'go','sector:%s'}},0,tools)" % WINDFALL)
        self.assertEqual(lua.eval('by[5][1].op'), 'go')
        self.assertTrue(lua.eval('by[5][1].scoped'))
        self.assertIsNone(lua.eval('by[5][1].canonical'))
        self.assertIsNone(lua.eval("X4LAN_MISSION_BOT.ops.go.canonical"))

    def test_a_chain_takes_it_as_a_poll_step(self):
        lua, g = world()
        lua.execute("chain=X4LAN_UI_REPLAY_CORE.chain(tools,{{'there','poll','^arrived',1,10,'go','sector:%s',{1000,0,2000}}},20)" % WINDFALL)
        self.assertIn('step=there n=1 at=0 ok=true plotted', lua.eval('chain.step(0)'))
        lua.execute("W.ship_sector='100';W.pos={x=1000,y=0,z=2000}")
        row = lua.eval('chain.step(1)')
        self.assertIn('step=there n=1 at=1 ok=true arrived', row)
        self.assertIn('chain_end ok=true steps=1/1', row)


class PlaceTests(unittest.TestCase):
    """A place in a sector: the course on the sector with the offset, then Shift+A."""

    def test_far_the_course_then_shift_a_then_flying(self):
        lua, g = world()
        self.assertEqual(lua.eval("go('sector:%s',{1000,0,2000})" % WINDFALL), 'plotted distance=- guidance=100 asked=0')
        self.assertEqual(calls(g), ['guidance:100:1000/0/2000'])
        self.assertEqual(lua.eval("go('sector:%s',{1000,0,2000})" % WINDFALL), 'autopilot distance=- guidance=100 asked=1')
        self.assertEqual(calls(g)[-1], 'toggle:false')
        self.assertEqual(lua.eval("go('sector:%s',{1000,0,2000})" % WINDFALL), 'flying distance=- guidance=100 asked=1')
        self.assertEqual(len(calls(g)), 2)   # flying: nothing asked

    def test_the_macro_is_matched_without_case_and_unknown_sectors_are_looked_up_too(self):
        lua, g = world(unknown=True)
        self.assertTrue(lua.eval("go('sector:CLUSTER_502_SECTOR001_MACRO',{0,0,0})").startswith('plotted'))
        self.assertEqual(calls(g), ['guidance:100:0/0/0'])

    def test_there_the_autopilot_stops_and_the_course_ends(self):
        lua, g = world(ship_sector='100', guidance='100')
        lua.execute('AP=true;W.pos={x=1500,y=0,z=2000}')
        self.assertEqual(lua.eval("go('sector:%s',{1000,0,2000})" % WINDFALL),
                         'arrived stop course_removed distance=500 guidance=none asked=0')
        self.assertEqual(calls(g), ['autopilot_stop', 'end_guidance'])

    def test_keep_leaves_autopilot_and_course(self):
        lua, g = world(ship_sector='100', guidance='100')
        lua.execute('AP=true;W.pos={x=1500,y=0,z=2000}')
        self.assertEqual(lua.eval("go('sector:%s',{1000,0,2000},0,'keep')" % WINDFALL),
                         'arrived distance=500 guidance=100 asked=0')
        self.assertEqual(calls(g), [])

    def test_in_the_sector_but_farther_than_near_it_flies_on(self):
        lua, g = world(ship_sector='100')
        lua.execute('W.pos={x=1000,y=0,z=12000}')
        self.assertEqual(lua.eval("go('sector:%s',{1000,0,2000})" % WINDFALL), 'plotted distance=10000 guidance=100 asked=0')
        lua, g = world(ship_sector='100')
        lua.execute('W.pos={x=1000,y=0,z=12000}')
        self.assertTrue(lua.eval("go('sector:%s',{1000,0,2000},12000)" % WINDFALL).startswith('arrived'))

    def test_a_sector_without_offset_is_reached_by_entering_it(self):
        lua, g = world()
        self.assertTrue(lua.eval("go('sector:%s')" % WINDFALL).startswith('plotted'))
        self.assertEqual(calls(g), ['guidance:100:0/0/0'])
        lua.execute("W.ship_sector='100';W.pos={x=90000,y=0,z=0}")
        self.assertTrue(lua.eval("go('sector:%s')" % WINDFALL).startswith('arrived'))

    def test_an_autopilot_flying_elsewhere_is_stopped_before_shift_a(self):
        lua, g = world()
        lua.execute('AP=true')
        self.assertEqual(lua.eval("go('sector:%s',{0,0,0})" % WINDFALL), 'plotted stop distance=- guidance=100 asked=0')
        self.assertEqual(calls(g), ['guidance:100:0/0/0', 'autopilot_stop'])
        self.assertTrue(lua.eval("go('sector:%s',{0,0,0})" % WINDFALL).startswith('autopilot'))
        self.assertEqual(calls(g)[-1], 'toggle:false')

    def test_an_autopilot_that_does_not_fly_is_asked_again(self):
        lua, g = world(ap_stays=True)
        answers = [lua.eval("go('sector:%s',{0,0,0})" % WINDFALL).split()[0] for _ in range(5)]
        self.assertEqual(answers, ['plotted', 'autopilot', 'stopped', 'again', 'stopped'])
        self.assertEqual([c for c in calls(g) if c.startswith('toggle')], ['toggle:false', 'toggle:false'])

    def test_a_course_that_ended_short_is_plotted_again(self):
        lua, g = world()
        lua.eval("go('sector:%s',{0,0,0})" % WINDFALL)
        lua.eval("go('sector:%s',{0,0,0})" % WINDFALL)
        lua.execute('AP=false;W.guidance=nil')
        self.assertTrue(lua.eval("go('sector:%s',{0,0,0})" % WINDFALL).startswith('plotted again'))
        self.assertEqual(calls(g)[-1], 'guidance:100:0/0/0')

    def test_travel_mode_once_on_a_long_leg(self):
        lua, g = world()
        for _ in range(4):
            lua.eval("go('sector:%s',{0,0,0},0,'travel')" % WINDFALL)
        self.assertEqual([c for c in calls(g) if c.startswith('activity')], ['activity:travel'])
        lua, g = world()
        lua.execute("W.activity='travel'")
        for _ in range(4):
            lua.eval("go('sector:%s',{0,0,0},0,'travel')" % WINDFALL)
        self.assertEqual([c for c in calls(g) if c.startswith('activity')], [])


class ObjectTests(unittest.TestCase):
    """An object: the course on it and the map's Autopilot to it at once."""

    def test_the_nearest_object_of_the_macro_in_the_sector(self):
        lua, g = world(ship_sector='100')
        lua.execute("W.dist={['4242']=40000,['4343']=90000,['4444']=100}")
        target = "'object:%s@%s'" % (ERLKING, WINDFALL)
        self.assertEqual(lua.eval('go(%s,0,30000)' % target), 'plotted autopilot distance=40000 guidance=4242 asked=1')
        self.assertEqual(calls(g), ['guidance:4242:0/0/0', 'autopilot:4242'])
        self.assertTrue(lua.eval('go(%s,0,30000)' % target).startswith('flying distance=40000'))
        lua.execute("W.dist['4242']=25000")
        self.assertEqual(lua.eval('go(%s,0,30000)' % target), 'arrived stop course_removed distance=25000 guidance=none asked=1')

    def test_in_another_sector_the_distance_is_not_taken(self):
        lua, g = world(ship_sector='200')
        lua.execute("W.dist={['4242']=100,['4343']=100}")
        row = lua.eval("go('object:%s@%s',0,30000)" % (ERLKING, WINDFALL))
        self.assertTrue(row.startswith('plotted autopilot distance=-'))

    def test_slot_saved_and_id_targets(self):
        lua, g = world(ship_sector='100')
        lua.execute("W.dist={['777']=50000,['4242']=50000}")
        self.assertTrue(lua.eval("go('slot:2')").startswith('plotted autopilot'))
        self.assertEqual(calls(g), ['guidance:777:0/0/0', 'autopilot:777'])
        clear(lua)
        self.assertTrue(lua.eval("go('saved:erlking')").startswith('plotted autopilot'))
        self.assertEqual(calls(g), ['guidance:4242:0/0/0', 'autopilot:4242'])
        clear(lua)
        self.assertTrue(lua.eval("go('id:4242',0,60000)").startswith('arrived'))

    def test_a_saved_sector_is_a_place(self):
        lua, g = world()
        lua.execute("tools.saved_id=function() return 100ULL end;tools.saved_lua=function() return make_id('100') end")
        self.assertEqual(lua.eval("go('saved:windfall',{5,6,7})"), 'plotted distance=- guidance=100 asked=0')

    def test_refusals(self):
        lua, g = world()
        for target, why in (('sector:nowhere_macro', 'no sector'), ('slot:1', 'own ship'), ('object:%s' % ERLKING, '@'),
                            ('object:x_macro@%s' % WINDFALL, 'no object'), ('place:1', 'unknown target')):
            with self.assertRaisesRegex(Exception, why):
                lua.eval("go('%s')" % target)
        self.assertEqual(calls(g), [])

    def test_on_foot_nothing_is_asked(self):
        lua, g = world(ship=0)
        self.assertEqual(lua.eval("go('sector:%s')" % WINDFALL), 'no_ship')
        self.assertEqual(calls(g), [])


class EndTests(unittest.TestCase):
    def test_end_removes_the_course_and_stops_the_autopilot(self):
        lua, g = world()
        lua.eval("go('sector:%s',{0,0,0})" % WINDFALL)
        lua.eval("go('sector:%s',{0,0,0})" % WINDFALL)
        clear(lua)
        self.assertEqual(lua.eval("go('end')"), 'ended guidance=100 autopilot=true')
        self.assertEqual(calls(g), ['end_guidance', 'autopilot_stop'])
        self.assertIsNone(lua.eval('X4LAN_MISSION_BOT.travel_leg'))
        clear(lua)
        self.assertEqual(lua.eval("go('end')"), 'ended guidance=none autopilot=false')
        self.assertEqual(calls(g), [])


class LockstepTests(unittest.TestCase):
    """What the op may call: a person's calls the UI replay captures (the autopilot and travel families) or keeps local
    (the course), and reads. No MD event, no galaxy signal, no GetZoneAt (it may make a zone no family captures)."""

    CHANGES = {'SetGuidance', 'EndGuidance', 'ToggleAutoPilot', 'StartPlayerActivity', 'StartAutoPilot', 'StopAutoPilot'}
    READS = {'GetClusters', 'GetSectors', 'GetContainedStations', 'GetContainedObjectsByOwner', 'GetComponentData',
             'GetDistanceBetween', 'GetObjectPositionInSector', 'IsComponentClass', 'IsAutoPilotActive',
             'GetActiveGuidanceMissionComponent', 'GetPlayerActivity', 'CanStartTravelMode', 'GetPlayerOccupiedShipID',
             'ConvertIDTo64Bit', 'ConvertStringTo64Bit', 'ConvertStringToLuaID'}

    def code(self):
        lines = SOURCE.read_text(encoding='utf-8').splitlines()
        return '\n'.join(re.sub(r'--.*$', '', line) for line in lines if not line.lstrip().startswith("'"))

    def test_only_captured_or_local_calls_and_reads(self):
        used = set(re.findall(r'\b(?:C|env)\.(\w+)', self.code()))
        self.assertEqual(used - self.CHANGES - self.READS, set())
        self.assertTrue(self.CHANGES <= used)

    def test_no_md_and_no_zone_lookup(self):
        code = self.code()
        for name in ('AddUITriggeredEvent', 'SignalObject', 'slot_signal', 'GetZoneAt', 'canonical'):
            self.assertNotIn(name, code)

    def test_the_captured_calls_are_the_replay_families(self):
        header = module(ROOT / 'src/native/engine/presentation/ui/replay/ui_replay.h')
        for name in ('ToggleAutoPilot', 'StartAutoPilot / StopAutoPilot', 'StartPlayerActivity'):
            self.assertIn(name, header)
        guard = (ROOT / 'tools/dev/ui_guard_inventory.py').read_text(encoding='utf-8')
        self.assertIn("'StartAutoPilot StopAutoPilot'", guard)
        local = (ROOT / 'src/native/engine/determinism/creation/guidance_local.h').read_text(encoding='utf-8')
        self.assertIn('SetGuidance stays local', local)


if __name__ == '__main__':
    unittest.main()
