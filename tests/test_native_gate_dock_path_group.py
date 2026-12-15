"""Dock paths in one group (native_gate_dock_path_group; determinism/navigation/path_parallel).

Static checks: the session default and what it needs, the diagnostic rows option, the option checker's rule, the mixed-platform
overlay's off switch, the probe's arming (after gate.path_parallel only) and its row drain, the gate's methods, and the module's
wiring into the parallel pass (key stage, groups, each agent's update, after the pass, the status). The C half's behaviour (two
ships sharing one slot, in either order, on, observe and off, every helper count and schedule) is the gate's own test
(build_native_gate.py --test). Nothing here runs X4.
"""
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
ENGINE = ROOT / 'src/native/engine'
sys.path.insert(0, str(DEV))
import native_gate_defaults as defaults  # noqa: E402
import check_gate_options  # noqa: E402

PROBE = (DEV / 'native_gate_probe.lua').read_text(encoding='utf-8')
PATH = ENGINE / 'determinism/navigation/path_parallel'
GATE = (ENGINE / 'core/gate.c').read_text(encoding='utf-8') + (PATH / 'dock_lua.h').read_text(encoding='utf-8')
# The gate's Lua method list is generated into core/gate/methods.h.
GATE += (ENGINE / 'core/gate/methods.h').read_text(encoding='utf-8')
MODULE = '\n'.join((PATH / name).read_text(encoding='utf-8') for name in
                   ('c_kept_dock.h', 'dock_group.h', 'walk.h', 'groups.h', 'pass.h', 'status.h'))
MODULE += '\n' + (ENGINE / 'x4/navigation/dock_path.h').read_text(encoding='utf-8')


def compact(text):
    return re.sub(r'\s+', '', text)


OVERLAY = (ROOT / 'tools/build_play_overlay.py').read_text(encoding='utf-8')


class WiringTests(unittest.TestCase):
    def test_a_session_default_that_needs_the_parallel_pass(self):
        entry = [e for e in defaults.TABLE['on'] if e[0] == 'native_gate_dock_path_group']
        self.assertEqual(len(entry), 1)
        self.assertEqual(entry[0][1], 'true')
        self.assertIn('native_gate_path_parallel', entry[0][2])
        self.assertIn('native_gate_dock_path_rows', defaults.DIAGNOSTIC_KEYS)

    def test_the_option_rule(self):
        check = lambda text: check_gate_options.probe_rules(text, set())
        on = 'X4LAN_CONFIG.native_gate_path_parallel = 7\nX4LAN_CONFIG.native_gate_dock_path_group = %s\n'
        rules = lambda text: [f['rule'] for f in check(text) if 'dock_path_group' in f['rule']]
        self.assertEqual(rules(on % 'true'), [])
        self.assertEqual(rules(on % "'observe'"), [])
        self.assertEqual(rules(on % 'false'), [])
        self.assertTrue(rules(on % "'all'"))
        self.assertTrue(rules('X4LAN_CONFIG.native_gate_path_parallel = false\nX4LAN_CONFIG.native_gate_dock_path_group = true\n'))

    def test_the_rule_text_is_in_the_checker(self):
        text = (DEV / 'check_gate_options.py').read_text(encoding='utf-8')
        self.assertIn("native_gate_dock_path_group must be true, observe or false", text)
        self.assertIn("native_gate_dock_path_group needs native_gate_path_parallel", text)

    def test_off_in_a_mixed_platform_session(self):
        self.assertIn("'native_gate_dock_path_group=false'", OVERLAY)

    def test_the_probe_arms_it_after_the_parallel_pass_only(self):
        body = re.search(r'function ticklog\.dock_path_group\(\)\n(.*?)\nend\n', PROBE, re.S).group(1)
        self.assertIn("(v==true and 1) or (v=='observe' and 2) or 0", body)
        self.assertIn('gate.dock_path_group(mode,from,to)==1', body)
        self.assertIn("log('DOCK_PATH_GROUP_ARMED mode='", body)
        self.assertRegex(PROBE, r"   ticklog\.path_keyed\(\)\n   ticklog\.dock_path_group\(\)\n  else ticklog\.path_keyed\(true\) end")
        self.assertIn("ticklog.write('DOCK_PATH_ROW '..row)", PROBE)

    def test_the_gate_methods(self):
        self.assertIn(compact('METHOD(dock_path_group);METHOD(dock_path_group_row);'), compact(GATE))
        self.assertIn(compact('pdock_arm((int)mode,(uint64_t)from,(uint64_t)to)'), compact(GATE))

    def test_the_module_is_wired_into_the_pass(self):
        for needle in ('pdock_key(i,k->agent);', 'pdock_merge(t);', 'pdock_enter(i,k->agent);', 'pdock_leave(i,k->agent);',
                       'pdock_after_pass(ppar_ntasks);', 'pdock_own_thread=1;unsigned own=ppar_work(t);pdock_own_thread=0;',
                       'char dock[256];if(pdock_status(dock,sizeof(dock))<=0) {dock[0]=0;}'):
            self.assertIn(compact(needle), compact(MODULE))
        # The classes: UndockPathBehaviour, DockPathBehaviour, DockBehaviour, UndockBehaviour (9.00 RVAs; the build table maps them).
        self.assertIn(compact('pdock_classes[4]={0x2c4e0b0u,0x2c4d850u,0x2c4dff0u,0x2c4df30u}'), compact(MODULE))

    def test_the_first_pass_joins_from_its_waypoints(self):
        # tc1 (10 Dec): the behaviour is made inside the agent's update from its first waypoint's type, and the slot taken in the
        # same update; the key stage reads the waypoints and the pending waypoints for the factory's four types.
        self.assertIn(compact('static const int32_t pdock_types[4]={0xc,0xd,0x32,0x33};'), compact(MODULE))
        for needle in ('#define PDOCK_WAYPOINTS 0x6a8u', '#define PDOCK_PENDING 0x6c0u', '#define PDOCK_WP_SIZE 0x90u',
                       '#define PDOCK_WP_TYPE 0x60u',
                       'pdock_flag[i]=!model?0:pdock_model_behaviour(model)?PDOCK_FLAG_ACTIVE:pdock_asked(agent)?PDOCK_FLAG_ASKED:0;',
                       'if(!pdock_flag[i] && beh) {InterlockedIncrement64(&pdock_late);'):
            self.assertIn(compact(needle), compact(MODULE))
        # Pins of 9.00 (the same bytes in the hotfix), checked before the arming and in the image test.
        pins = re.search(r'static int pdock_pins\(void\) \{\n(.*?)\n\}', MODULE, re.S).group(1)
        self.assertEqual(re.findall(r'X4P\((0x[0-9a-f]+)\),\s*(0x[0-9a-f]+)', pins),
                         [('0xe8d7b7', '0x25'), ('0xe8fc51', '0x33'), ('0xec54c9', '0xe')])
        self.assertIn(compact('(mode==0.0 || pdock_pins())'), compact(GATE))
        self.assertIn('assert(pdock_pins());', (PATH.parent / 'tests/test_path_parallel.h').read_text(encoding='utf-8'))
        # The status: asked, late and the last late step after the nine earlier fields.
        self.assertIn(compact('" dock=%s:%llu:%llu:%llu:%llu:%llu:%llu:%llu:%llu:%llu:%lld:%lld"'), compact(MODULE))


if __name__ == '__main__':
    unittest.main()
