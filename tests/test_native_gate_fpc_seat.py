"""A walking player's controller is not seated by this client's own camera (native_gate_fpc_seat;
src/native/engine/players/camera/fpc_seat.h).

Static checks: the session default, the option checker's values, the probe's arming (true / 'observe') and status row, the
gate's methods, tick check, restore and status row size, the two call sites and their pins. The C half's behaviour (X4's
answer kept for a control position, the camera's alone answered 0, observe, the sites on the pinned images) is the gate's
own test (x4/tests/test_fpc_seat.h). Nothing here runs X4.
"""
from pathlib import Path
import re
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


class FpcSeatWiringTests(unittest.TestCase):
    def test_a_session_default_on_its_own(self):
        entry = [e for e in defaults.TABLE['on'] if e[0] == 'native_gate_fpc_seat']
        self.assertEqual(len(entry), 1)
        self.assertEqual((entry[0][1], entry[0][2]), ('true', ()))
        order = [e[0] for e in defaults.TABLE['on']]
        self.assertEqual(order.index('native_gate_fpc_seat'), order.index('native_gate_fpc_base') + 1)

    def test_the_probe_arms_it_with_the_eye_base_and_logs_its_status(self):
        probe = text(DEV / 'native_gate_probe.lua')
        self.assertIn("gate.fpc_seat(cfg.native_gate_fpc_seat=='observe' and 2 or 1)==1", probe)
        self.assertIn("(cfg.native_gate_fpc_seat==true or cfg.native_gate_fpc_seat=='observe')", probe)
        self.assertIn("log('FPC_SEAT_ARMED '..tostring(gate.fpc_seat_status()))", probe)
        self.assertIn("ticklog.status('FPC_SEAT',tick,gate.fpc_seat_status,'fpc seat status unavailable')", probe)
        body = probe[probe.index('function ticklog.arm_fpc_base()'):]
        body = body[:body.index('\nend\n')]
        self.assertLess(body.index("log('FPC_BASE_ARMED '"), body.index("log('FPC_SEAT_ARMED '"))

    def test_the_gate_installs_checks_and_restores_the_sites(self):
        gate = text(ENGINE / 'core/gate.c') + text(ENGINE / 'core/gate/methods.h')   # the method list is generated there
        tick = text(ENGINE / 'core/gate/tick_body.h')
        finish = text(ENGINE / 'core/gate/finish.h')
        lua = text(ENGINE / 'players/camera/lua/fpc_seat_lua.h')
        for method in ('fpc_seat', 'fpc_seat_status'):
            self.assertIn('METHOD(%s);' % method, gate)
        self.assertIn('#include "players/camera/fpc_seat.h"', gate)
        self.assertIn('if(fpcs.installed&&!fpcs_intact()){finish(FPCS_STOP_REASON);', ''.join(tick.split()))
        self.assertIn('fpcb_restore();fpcs_restore();', ''.join(finish.split()))
        self.assertIn('srow_done("fpc_seat_status",out,sizeof(out),', ''.join(lua.split()))
        module = text(ENGINE / 'x4/ui/walk_sites.h')
        for define in ('#define FPCS_FN 0xd7d2e0u', '#define FPCS_SITE_UPDATE 0xd813afu', '#define FPCS_SITE_START 0xd7ceb4u',
                       '#define FPCS_STOP_REASON 264u', '#define FPCS_POSITION 0x6ab8u'):
            self.assertIn(define, module)
        # the function's pin is the one the foot slots and the walk camera hold
        self.assertIn('#define FPCS_FN_SHA "bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"', module)
        self.assertIn('{0xd7d2e0u,0x84,"bb97323466584f509d5a158283f79a6a71e421b05b9a6593f1ac88ea64d7c5be"}', ''.join(text(ENGINE / 'players/on_foot/pilot_foot_slots/pins.h').split()))
        sites = re.findall(r'\{(FPCS_SITE_\w+),0x([0-9a-f]+)u,0x([0-9a-f]+)u,"([0-9a-f]{64})"\}', ''.join(module.split()))
        self.assertEqual([s[0] for s in sites], ['FPCS_SITE_UPDATE', 'FPCS_SITE_START'])
        for site, pin, size in ((0xd813af, *map(lambda v: int(v, 16), sites[0][1:3])), (0xd7ceb4, *map(lambda v: int(v, 16), sites[1][1:3]))):
            self.assertTrue(pin <= site and site + 5 <= pin + size, hex(site))   # each window holds its call
        tests = text(ENGINE / 'core/tests/test_gate.c')
        self.assertIn('#include "x4/tests/test_fpc_seat.h"', tests)
        self.assertIn('test_fpc_seat_native_image(argv[1]);', tests)
        self.assertIn('    test_fpc_seat();\n', tests)
        self.assertIn('X(fpc_seat_status)', text(ENGINE / 'diagnostics/tests/test_status_row.h'))
        # no other stop reason has the number
        numbers = re.findall(r'#define \w+_STOP_REASON (\d+)u?', ''.join(text(p) for p in ENGINE.rglob('*.h') if 'linux' not in p.parts))
        self.assertEqual(numbers.count('264'), 1)


class FpcSeatOptionTests(unittest.TestCase):
    BASE = display.RenderDisplayOptionTests.BASE

    def failures(self, config):
        return [f for f in options.check(config)[1] if 'fpc_seat' in f['rule']]

    def test_values(self):
        for value in ('true', "'observe'", 'false'):
            self.assertEqual(self.failures(self.BASE + f'X4LAN_CONFIG.native_gate_fpc_seat = {value}\n'), [], value)
        for value in ("'on'", '1', "'sim'"):
            self.assertEqual(len(self.failures(self.BASE + f'X4LAN_CONFIG.native_gate_fpc_seat = {value}\n')), 1, value)


if __name__ == '__main__':
    unittest.main()
