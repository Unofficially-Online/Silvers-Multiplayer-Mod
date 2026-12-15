"""The steering behaviours a save builds draw alike on every PC (native_gate_load_steer; src/native/engine/determinism/random/load_steer.h).

Static checks: the session default and its prerequisite, the option checker's values, the probe's arming before the load
(true / 'observe'), status row, rows and stop lines, the gate's methods, tick check, restore and status row, the entry's
pins and its stop reason. The C half's behaviour (the key from the saved ID and type on two PCs' words, observe, outside
the load, the rows; the entry armed and called on the pinned images) is the gate's own test (test_load_steer.h).
Nothing here runs X4.
"""
from pathlib import Path
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
ENGINE = ROOT / 'src/native/engine'
sys.path.insert(0, str(DEV))
sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_gate_defaults as defaults  # noqa: E402
import test_native_gate_render_display as display  # noqa: E402

options = display.options


def text(path):
    return path.read_text(encoding='utf-8')


class LoadSteerWiringTests(unittest.TestCase):
    def test_a_session_default_after_the_economy_load_draw(self):
        entry = [e for e in defaults.TABLE['on'] if e[0] == 'native_gate_load_steer']
        self.assertEqual(len(entry), 1)
        self.assertEqual((entry[0][1], entry[0][2]), ('true', ('native_gate_world_identities',)))
        order = [e[0] for e in defaults.TABLE['on']]
        self.assertGreater(order.index('native_gate_load_steer'), order.index('native_gate_world_identities'))
        self.assertIn("[127]='load steer'", text(DEV / 'native_gate_defaults.lua'))

    def test_probe_arms_before_the_load_and_logs(self):
        probe = text(DEV / 'native_gate_probe.lua')
        self.assertIn("gate.load_steer(cfg.native_gate_load_steer=='observe' and 2 or 1)==1", probe)
        self.assertIn("(cfg.native_gate_load_steer==true or cfg.native_gate_load_steer=='observe')", probe)
        self.assertIn("ticklog.status('LOAD_STEER',tick,gate.load_steer_status,'load steer status unavailable')", probe)
        self.assertIn("ticklog.write('LOAD_STEER_ROW '..row)", probe)
        self.assertEqual(probe.count("log('LOAD_STEER_STOP '"), 2)
        # armed in the same pre-load block as the economy load draw, right after it
        self.assertLess(probe.index("log('ECONOMY_LOAD_RNG_ARMED')"), probe.index("log('LOAD_STEER_ARMED '"))

    def test_gate_wiring(self):
        gate = text(ENGINE / 'core/gate.c') + text(ENGINE / 'core/gate/methods.h')   # the method list is generated there
        tick = text(ENGINE / 'core/gate/tick_body.h')
        stop = text(ENGINE / 'core/gate/finish.h')
        rust_stop = text(ROOT / 'src/native/rust/engine/core/gate/stops_finish.rs')
        lua = text(ENGINE / 'determinism/random/lua/load_steer_lua.h')
        self.assertIn('Step::Call(c_api::lstr_restore_c)', rust_stop)
        for method in ('load_steer', 'load_steer_status', 'load_steer_row'):
            self.assertIn('METHOD(%s);' % method, gate)
        self.assertLess(gate.index('#include "session/join/join.h"'), gate.index('#include "determinism/random/load_steer.h"'))
        self.assertIn('if (lstr_installed && !lstr_check()) {\n            finish(LSTR_STOP_REASON);', tick)
        self.assertIn('    eco_restore();\n    lstr_restore();\n', stop)
        self.assertIn('srow_done("load_steer_status", out, sizeof(out),', lua)
        module = text(ENGINE / 'determinism/random/load_steer.h')
        module += text(ENGINE / 'x4/loading/steer_fields.h')
        for define in ('#define LSTR_ENTRY 0xec54b0u', '#define LSTR_STOP_REASON 127u', '#define LSTR_DOGFIGHT2 0x2c4db70u',
                       '#define LSTR_SIDE 0x80u'):
            self.assertIn(define, module)
        self.assertEqual(0xec54b0 & ~15, (0xec54b0 + 4) & ~15)   # one 16-byte block: view_cas_bytes writes it
        self.assertIn('return stats.active && boot_mode && boot_phase < 3;', module)
        tests = text(ENGINE / 'core/tests/test_gate.c')
        self.assertIn('#include "determinism/random/tests/test_load_steer.h"', tests)
        self.assertIn('test_load_steer_native_image(argv[1]);', tests)
        self.assertIn('    test_load_steer();', tests)
        self.assertIn('X(load_steer_status)', text(ENGINE / 'diagnostics/tests/test_status_row.h'))
        self.assertIn('127 LSTR_STOP_REASON', text(ROOT / 'docs/LOCKSTEP-REGISTRY.txt'))


class LoadSteerOptionTests(unittest.TestCase):
    def failures(self, config):
        return [f for f in options.check(config)[1] if 'load_steer' in f['rule']]

    def test_values(self):
        ids = ('X4LAN_CONFIG.native_gate_snapshot_sha = "%s"\n' % ('a' * 64)) + 'X4LAN_CONFIG.native_gate_world_identities = true\n'
        self.assertEqual(self.failures(ids + 'X4LAN_CONFIG.native_gate_load_steer = true\n'), [])
        self.assertEqual(self.failures(ids + "X4LAN_CONFIG.native_gate_load_steer = 'observe'\n"), [])
        self.assertEqual(len(self.failures(ids + "X4LAN_CONFIG.native_gate_load_steer = 'key'\n")), 1)
        self.assertEqual(len(self.failures(ids.split('\n')[0] + '\nX4LAN_CONFIG.native_gate_load_steer = true\n')), 1)


if __name__ == '__main__':
    unittest.main()
