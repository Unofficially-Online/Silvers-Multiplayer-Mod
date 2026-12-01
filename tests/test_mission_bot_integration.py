"""The mission bot as one bot: every rule file loaded together (tools/dev/native_gate_mission_bot.lua and every
tools/dev/native_gate_bot_*.lua, as the overlays load them). Each rule and reader is safe on a bare ctx (a table that
no reading built: the rule registry's own tests ask with such ones, and a rule may be asked before a mission's fields
are read); rules that share an order never hold in one situation (the groups docs/MISSION-BOT-RULES.md names); that
document lists every rule and reader with its file and order.
Mocked: tests/mission_bot_harness.py's Lua world (the order of the calls, not the game)."""
import unittest

from lupa.luajit21 import LuaRuntime

from mission_bot_harness import ROOT, base, bot, calls

DEV = ROOT / 'tools/dev'
DOC = ROOT / 'docs/MISSION-BOT-RULES.md'

# The orders that more than one rule holds, each group mutually exclusive by the rules' conditions (the reasons are in
# docs/MISSION-BOT-RULES.md, "Shared orders"). Rules of one order are asked by name, so a new member of a group, or a
# new shared order, is argued there first; two rules that can hold in one reading take orders of their own instead.
SHARED_ORDERS = {
    80: ['build_plot', 'craft', 'escape', 'guild', 'guild_goal', 'research'],
    95: ['deploy', 'handin', 'mining', 'plot_race_start', 'plot_terraforming_project', 'scan_any', 'search', 'track'],
    96: ['claim_aboard', 'track_band'],
    190: ['crew', 'talk_aboard'],
    240: ['escort', 'station_fight'],
    250: ['build_station', 'dock', 'targeting'],
    270: ['plot_race_ring', 'plot_thefan_finish'],
    275: ['plot_mentor_anomaly', 'plot_thefan_tide', 'plot_welfare_anomaly'],
    290: ['collect', 'scan_ship', 'talk_open'],
}

# Every registration with the file that made it: the module's own first, then each rule file in the overlays' order
# (CURRENT_FILE is set before each one). A later rule or reader of the same name replaces the earlier one, so the last
# file that registered a name is the one in effect.
REGISTRY = r'''
  local M=X4LAN_MISSION_BOT
  REGISTERED={}
  for _,rule in ipairs(M.rules) do
    REGISTERED[#REGISTERED+1]={'rule',rule.name,rule.order,'native_gate_mission_bot.lua'}
  end
  for _,reader in ipairs(M.readers) do
    REGISTERED[#REGISTERED+1]={'reader',reader.name,reader.order,'native_gate_mission_bot.lua'}
  end
  local register_rule=M.rule
  local register_reader=M.reader
  M.rule=function(spec)
    REGISTERED[#REGISTERED+1]={'rule',spec.name,spec.order,CURRENT_FILE}
    return register_rule(spec)
  end
  M.reader=function(spec)
    REGISTERED[#REGISTERED+1]={'reader',spec.name,spec.order,CURRENT_FILE}
    return register_reader(spec)
  end
'''


def registry():
    """{('rule' or 'reader', name): (order, file)} for every rule and reader in effect with all files loaded."""
    lua = LuaRuntime(unpack_returned_tuples=True)
    lua.execute(base.CORE)
    lua.execute(base.BOT)
    lua.execute(REGISTRY)
    for path in sorted(DEV.glob('native_gate_bot_*.lua')):
        lua.globals().CURRENT_FILE = path.name
        lua.execute(path.read_text(encoding='utf-8'))
    found = {}
    rows = lua.globals().REGISTERED
    for index in range(1, len(rows) + 1):
        row = rows[index]
        found[(row[1], row[2])] = (row[3], row[4])
    in_effect = lua.eval("(function() local out={} for _,r in ipairs(X4LAN_MISSION_BOT.rules) do "
                         "out[#out+1]=r.name end return table.concat(out,' ') end)()")
    assert sorted(name for kind, name in found if kind == 'rule') == sorted(in_effect.split())
    return found


def order_text(order):
    """An order as the document writes it: 95, not 95.0."""
    return '%g' % order


def doc_table(heading, columns):
    """The rows of the table under '## <heading>' in the rules document, as lists of cells, without the header row."""
    text = DOC.read_text(encoding='utf-8')
    section = text.split('\n## ' + heading + '\n', 1)[1].split('\n## ', 1)[0]
    rows = []
    for line in section.splitlines():
        if not line.startswith('|') or line.startswith('|---'):
            continue
        cells = [cell.strip() for cell in line.strip().strip('|').split('|')]
        assert len(cells) == columns, line
        rows.append(cells)
    return rows[1:]

# The bare contexts every when() and every reader must take without raising: nothing at all, each kind alone, and the
# fields the registry's tests give (state, words, a class, a ship) without the reading's mission, C, env or tools.
BARE_CONTEXTS = r'''
  BARE={
    {},
    {kind='none'},
    {kind='place'},
    {kind='object'},
    {kind='place',has_ship=true},
    {kind='object',has_ship=true},
    {kind='object',state={}},
    {kind='place',has_ship=true,objective_type='wait',words={}},
    {kind='object',state={},near=true,words={},class='gate',fight=false,wares={}},
    {kind='object',state={},near=true,words={transport=true},class='station',fight=false,wares={}},
    {kind='object',state={},has_ship=true,words={},class='npc',target_id='777',near=true,wares={}},
    {kind='place',state={},has_ship=true,words={find=true},class='none',target_id='0',objective_type='find',wares={}},
    {kind='object',state={},has_ship=true,words={destroy=true},class='ship',target_id='777',fight=true,hostile=true,
     near=true,distance=800,same_sector=true,wares={}},
  }
  -- every registered rule's when and every reader on every bare context: the failures as 'name: error'
  function bare_failures()
    local out={}
    local M=X4LAN_MISSION_BOT
    for index,shape in ipairs(BARE) do
      for _,rule in ipairs(M.rules) do
        local ctx={}
        for key,value in pairs(shape) do
          ctx[key]=type(value)=='table' and {} or value
          if type(value)=='table' then
            for inner,item in pairs(value) do
              ctx[key][inner]=item
            end
          end
        end
        local ok,why=pcall(rule.when,ctx)
        if not ok then
          out[#out+1]='rule '..rule.name..' on bare '..index..': '..tostring(why)
        end
      end
      for _,reader in ipairs(M.readers) do
        local ctx={row_extra={}}
        for key,value in pairs(shape) do
          ctx[key]=value
        end
        local ok,why=pcall(reader.read,ctx)
        if not ok then
          out[#out+1]='reader '..reader.name..' on bare '..index..': '..tostring(why)
        end
      end
    end
    return table.concat(out,'\n')
  end
'''


class BareContextTests(unittest.TestCase):
    """Every rule's when() and every reader on a ctx no reading built: none raises."""

    def test_every_when_and_every_reader_takes_a_bare_ctx(self):
        lua, _ = base.lua_client()
        lua.execute(BARE_CONTEXTS)
        self.assertEqual(lua.eval('bare_failures()'), '')

    def test_a_bare_ctx_is_answered_by_the_rule_list_without_an_error(self):
        lua, _ = base.lua_client()
        lua.execute(BARE_CONTEXTS)
        for index in range(1, 14):
            lua.eval('(function() local rule=X4LAN_MISSION_BOT.choose(BARE[%d]) return rule and rule.name end)()' % index)


class ModuleSharedTests(unittest.TestCase):
    """What the module gives every rule file since the behaviours were merged (the shared changes they asked for)."""

    def test_a_target_aboard_the_dock_is_near_before_any_reader(self):
        # the core's reading, no longer the dock reader: ctx.docked_here and ctx.near for a person on the dock's station
        look = r'''
      C.GetContextByClass=function(id,class,self)
        local n=tonumber(id)
        if n==555 or n==777 then return 800ULL end
        return 0ULL
      end
      X4LAN_MISSION_BOT.reader{name='aa_first_look',order=1,read=function(ctx)
        SEEN=tostring(ctx.near)..'/'..tostring(ctx.docked_here)
      end}'''
        lua, g = bot(look, **{'class': 'npc', 'subtype': 'deliver', 'dist': 1816.0, 'docked': True})
        lua.eval('reading(10)')
        self.assertEqual(lua.eval('SEEN'), 'true/true')
        lua, g = bot(look, **{'class': 'npc', 'subtype': 'destroy', 'dist': 9000.0, 'docked': True})
        lua.eval('reading(10)')
        self.assertEqual(lua.eval('SEEN'), 'false/false')                # a person to fight is no visit

    def test_talking_with_names_the_built_in_talk_and_every_talker(self):
        lua, g = bot(r'''
      TALKING=nil
      X4LAN_MISSION_BOT.talker{name='zz_talker',with=function(ctx) return TALKING end}
      X4LAN_MISSION_BOT.talker{name='zz_broken',with=function(ctx) error('boom') end}
      X4LAN_MISSION_BOT.reader{name='aa_talk_look',order=1,read=function(ctx)
        SEEN=tostring(ctx.talking_with('777'))..'/'..tostring(ctx.talking_with('778'))
      end}''')
        lua.execute("TALKING='777'")
        lua.eval('reading(10)')
        self.assertEqual(lua.eval('SEEN'), 'true/false')
        lua.execute("TALKING=nil")
        lua.execute("X4LAN_MISSION_BOT.reader{name='aa_builtin',order=0,read=function(ctx) ctx.state.talk_npc='778' end}")
        lua.eval('reading(20)')
        self.assertEqual(lua.eval('SEEN'), 'false/true')                 # the built-in talk's person counts too

    def test_the_bots_stop_releases_a_per_tick_work_and_calls_every_stopper(self):
        lua, g = bot(r'''
      X4LAN_MISSION_BOT.stopper{name='zz_stopper',stop=function(state,tools) note('stopper:'..tostring(state.zz_mark)) end}
      X4LAN_MISSION_BOT.rule{name='aa_worker',order=1,when=function(ctx) return not ctx.state.zz_mark end,
        act=function(ctx)
          ctx.state.zz_mark='set'
          ctx.state.mining_magnet=true
          ctx.state.dock_i=0
          ctx.state.docker={done=false,step=function(i) return nil end,release=function() note('released') end}
          return 'work'
        end}''')
        lua.eval('reading(10)')
        lua.execute('B.stop()')
        self.assertIn('released', base.values(g.calls))
        self.assertIn('stopper:set', base.values(g.calls))
        magnet = int(lua.eval('X4LAN_MISSION_BOT.BOT_MINING_KEY_MAGNET'))
        self.assertIn('key:%d:0' % magnet, base.values(g.calls))         # mining's stopper lets its magnet go

    def test_a_tap_can_be_held_longer_and_brake_takes_back_one_close_in_tap(self):
        lua, g = bot(r'''
      X4LAN_MISSION_BOT.rule{name='aa_keys',order=1,when=function(ctx) return true end,
        act=function(ctx)
          if ctx.readings==1 then
            ctx.tap(17,30)
            return 'boost'
          end
          ctx.state.taps=ctx.state.taps or 1
          return 'brake '..tostring(ctx.brake())..' taps='..ctx.state.taps
        end}''')
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'key:17'), ['key:17:1'])
        for tick in range(11, 20):
            lua.eval('reading(%d)' % tick)
        self.assertEqual(calls(g, 'key:17'), ['key:17:1'])               # still held after M.BOT_TAP ticks
        self.assertIn('action=brake_true_taps=0', lua.eval('reading(20)'))
        self.assertEqual(calls(g, 'key:17'), ['key:17:1', 'key:17:0'])   # the brake's key took the slot over
        self.assertIn('action=brake_false_taps=0', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'key:14'), ['key:14:1', 'key:14:0'])

    def test_the_gift_comes_after_the_readers_and_a_reader_can_keep_it_back(self):
        look = r'''
      X4LAN_MISSION_BOT.reader{name='aa_gift_look',order=1,read=function(ctx) READ=tostring(ctx.given) end}
      X4LAN_MISSION_BOT.rule{name='aa_gift_rule',order=1,when=function(ctx) RULE=tostring(ctx.given) return false end,
        act=function(ctx) return '' end}'''
        world = dict(subtype='restock', dist=5000.0, cur=0, max=0)
        world['class'] = 'station'
        lua, g = bot(look, **world)
        lua.execute("W.delivery={{'energycells',40}}")
        lua.eval('reading(10)')
        self.assertEqual(lua.eval('READ'), 'nil')
        self.assertEqual(lua.eval('RULE'), 'give energycells=42 cargo')
        lua, g = bot(look + "\n      X4LAN_MISSION_BOT.reader{name='aa_keep',order=1,read=function(ctx) ctx.give_skip=true end}",
                     **world)
        lua.execute("W.delivery={{'energycells',40}}")
        lua.eval('reading(10)')
        self.assertEqual(calls(g, 'ui:BotGive'), [])

    def test_a_docking_flight_that_ends_docked_elsewhere_is_no_docking_there(self):
        for container, expected in ((777, '777'), (900, 'nil')):
            world = dict(subtype='restock', dist=5000.0, cur=0, max=0)
            world['class'] = 'station'
            lua, g = bot(r'''
      CONTAINER=%d
      C.GetContextByClass=function(id,class,self)
        if tonumber(id)==555 and W.docked then return CONTAINER+0ULL end
        return 0ULL
      end
      X4LAN_MISSION_BOT.reader{name='aa_dock_look',order=1,read=function(ctx) DOCKED_AT=tostring(ctx.state.docked_at) end}'''
                         % container, **world)
            lua.execute("W.delivery={{'energycells',40}}")
            lua.eval('reading(10)')
            lua.execute('DOCK=true')
            for tick in range(11, 100):
                lua.eval('reading(%d)' % tick)
            g.W.docked = True
            lua.eval('reading(100)')                                     # the flight sees the ship docked
            lua.eval('reading(110)')
            self.assertEqual(lua.eval('DOCKED_AT'), expected, container)

    def test_the_guidance_of_a_new_mission_is_asked_although_its_text_is_the_same(self):
        lua, g = bot('', target=0, subtype='generic', max=0)
        self.assertIn('action=guidance_autopilot', lua.eval('reading(10)'))
        lua.execute('AP=false')
        lua.eval('reading(20)')
        self.assertEqual(calls(g, 'toggle'), ['toggle:false'])
        lua.execute("MISSIONS={{id='901',name='Next mission'}}")
        self.assertIn('action=guidance_autopilot', lua.eval('reading(30)'))
        self.assertEqual(calls(g, 'toggle'), ['toggle:false', 'toggle:false'])

    def test_the_built_in_talk_calls_a_person_again_for_a_new_objective(self):
        world = dict(subtype='deliver', dist=50.0)
        world['class'] = 'npc'
        lua, g = bot('', **world)
        rows = [lua.eval('reading(%d)' % tick) or '' for tick in range(10, 60, 10)]
        self.assertTrue(any('action=talk_nobody_left' in row for row in rows), rows)
        self.assertEqual(calls(g, 'talk:'), ['talk:777'])
        g.W.text = 'Talk to: Someone, once more'                         # the next objective names the same person
        self.assertIn('action=talk_start_npc=777', lua.eval('reading(60)'))
        self.assertEqual(calls(g, 'talk:'), ['talk:777', 'talk:777'])


class OrderTests(unittest.TestCase):
    """One owner per situation: rules share an order only in the groups that never hold in one reading."""

    def test_rules_share_an_order_only_in_the_exclusive_groups(self):
        by_order = {}
        for (kind, name), (order, _) in registry().items():
            if kind == 'rule':
                by_order.setdefault(order, []).append(name)
        shared = {int(order): sorted(names) for order, names in by_order.items() if len(names) > 1}
        self.assertEqual(shared, SHARED_ORDERS)

    def test_escape_leaves_the_craft_and_research_objectives_of_its_order(self):
        # escape, craft and research share order 80: an escape phrase in a craft or research objective is no escape
        lua, _ = base.lua_client()
        escape = ("X4LAN_MISSION_BOT.escape_is({has_ship=true,kind='place',objective_type='%s',"
                  "text='Escape the patrol'})")
        self.assertTrue(lua.eval(escape % ''))
        self.assertTrue(lua.eval(escape % 'retreat'))
        self.assertFalse(lua.eval(escape % 'craft'))
        self.assertFalse(lua.eval(escape % 'research'))


class DocTests(unittest.TestCase):
    """docs/MISSION-BOT-RULES.md lists every rule and reader in effect, with its order and file, in the asked order."""

    def documented(self, heading, columns):
        rows = doc_table(heading, columns)
        found = {}
        for cells in rows:
            name = cells[1]
            self.assertNotIn(name, found, 'two rows for ' + name)
            found[name] = (cells[0], cells[2])
        return rows, found

    def registered(self, kind):
        return {name: value for (entry, name), value in registry().items() if entry == kind}

    def test_every_rule_has_its_row_with_its_order_and_file(self):
        _, documented = self.documented('Rules', 5)
        registered = self.registered('rule')
        self.assertEqual(sorted(documented), sorted(registered))
        for name, (order, file_name) in registered.items():
            self.assertEqual(documented[name][0], order_text(order), name)
            self.assertIn(file_name, documented[name][1], name)       # place: deploy's file, undock: dock's

    def test_every_reader_has_its_row_with_its_order_and_file(self):
        _, documented = self.documented('Readers', 4)
        registered = self.registered('reader')
        self.assertEqual(sorted(documented), sorted(registered))
        for name, (order, file_name) in registered.items():
            self.assertEqual(documented[name][0], order_text(order), name)
            self.assertIn(file_name, documented[name][1], name)

    def test_the_rows_stand_in_the_order_the_rules_are_asked(self):
        rows, _ = self.documented('Rules', 5)
        listed = [(float(cells[0]), cells[1]) for cells in rows]
        self.assertEqual(listed, sorted(listed))

    def test_the_shared_orders_are_the_documented_groups(self):
        groups = {}
        for cells in doc_table('Shared orders', 3):
            groups[int(cells[0])] = sorted(name.strip() for name in cells[1].split(','))
        self.assertEqual(groups, SHARED_ORDERS)

    def test_the_module_header_points_at_the_document(self):
        header = (DEV / 'native_gate_mission_bot.lua').read_text(encoding='utf-8').split('\nX4LAN_MISSION_BOT={}', 1)[0]
        self.assertIn('docs/MISSION-BOT-RULES.md', header)


if __name__ == '__main__':
    unittest.main()
