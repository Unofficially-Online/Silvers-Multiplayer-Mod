"""LuaJIT's limits for one function (tools/dev/lua_limits.py), measured on the compiled files: the probe and every other
Lua file load, and no function of any of them is within 10 % of a limit. A function past a limit makes LuaJIT refuse
the WHOLE file (the probe then does not run and no session starts); this test fails first, with the function, the limit
and what to do. Offline: lupa's LuaJIT, no X4."""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools/dev'))
import lua_limits  # noqa: E402

PROBE = ROOT/'tools/dev/native_gate_probe.lua'
MARGIN = 0.10
# What to do for each limit (the probe's frame() and its main chunk hit three of them on 9 Dec 2026).
ADVICE = {'upvalues': 'read the names through a table (pilot_view, ticklog, stages) or split the function',
          'locals': 'put a group of locals nothing later reads in a do ... end block, or into a table',
          'constants': 'split the function',
          'slots': 'split the function or its largest expression',
          'bytecodes': 'move code into another stage (stages.ARM / the step stages before frame()) or its own function'}
# Lua files that are not chunks the game runs (a data table a tool reads).
NOT_CHUNKS = {'perf_plan_battle.lua'}


def message(path, hits):
    return '\n'.join('%s: %s: %d of %d %s (within %d %% of LuaJIT\'s limit): %s' % (
        path.name, r['name'], count, lua_limits.LIMITS[key], key, round(MARGIN * 100), ADVICE[key]) for r, key, count in hits)


class LimitTests(unittest.TestCase):
    def test_the_probe_loads_under_luajit_with_room_left_in_every_function(self):
        rows = lua_limits.measure(PROBE.read_text(encoding='utf-8'), '@' + PROBE.name)
        hits = lua_limits.worst(rows, MARGIN)
        self.assertEqual(hits, [], '\n' + message(PROBE, hits) + '\n\n' + lua_limits.table(rows))

    def test_the_probe_frame_is_a_short_driver(self):
        # frame() only calls the stages; their code lives in stages.* (each measured above like any function).
        rows = {r['name']: r for r in lua_limits.measure(PROBE.read_text(encoding='utf-8'), '@' + PROBE.name)}
        self.assertLess(rows['frame()']['bytecodes'], 400, lua_limits.table(list(rows.values())))

    def test_every_lua_file_loads_under_luajit_with_room_left(self):
        # Every Lua file a kit can ship: the probe, the lobby page (its main chunk held 200 of 200 locals on 9 Dec 2026),
        # the defaults, the UI replay core, the bots, the session pages.
        files = [p for p in sorted((ROOT/'tools/dev').glob('*.lua')) + sorted((ROOT/'ui').glob('*.lua')) if p.name not in NOT_CHUNKS]
        self.assertGreater(len(files), 50)
        for path in files:
            with self.subTest(path.name):
                rows = lua_limits.measure(path.read_text(encoding='utf-8'), '@' + path.name)
                hits = lua_limits.worst(rows, MARGIN)
                self.assertEqual(hits, [], '\n' + message(path, hits))

    def test_the_measure_sees_each_limit(self):
        # The counts are LuaJIT's own: a function one past each limit is refused at load with LuaJIT's message.
        many_upvalues = ''.join('local u%d=%d\n' % (i, i) for i in range(61)) + \
            'return function() return ' + '+'.join('u%d' % i for i in range(61)) + ' end'
        with self.assertRaisesRegex(SyntaxError, 'more than 60 upvalues'):
            lua_limits.measure(many_upvalues)
        rows = lua_limits.measure(''.join('local u%d=%d\n' % (i, i) for i in range(60)) +
                                  'return function() return ' + '+'.join('u%d' % i for i in range(60)) + ' end')
        self.assertEqual(max(r['upvalues'] for r in rows), 60)
        rows = lua_limits.measure('local function f()\n' + ''.join('local v%d=%d\n' % (i, i) for i in range(200)) + 'end')
        self.assertEqual(max(r['locals'] for r in rows), 200)
        with self.assertRaisesRegex(SyntaxError, 'more than 200 local variables'):
            lua_limits.measure('local function f()\n' + ''.join('local v%d=%d\n' % (i, i) for i in range(201)) + 'end')
        rows = lua_limits.measure('local t={}\n' + 'for i=1,3 do t[i]=i end\n' * 2000)
        self.assertGreater(max(r['bytecodes'] for r in rows), 10000)
        with self.assertRaisesRegex(SyntaxError, 'control structure too long|function too long'):
            lua_limits.measure('local t={} if t.x then\n' + 't[1]=t[2]+t[3]\n' * 12000 + 'end')


if __name__ == '__main__':
    unittest.main()
