"""A talking player looks at the same point of its partner on every client (native_gate_talk_look;
src/native/engine/lockstep_talk_look.h).

Static checks: the session default, the option checker's values and the rows rule, the probe's arming (true / 'observe',
rows) and status row, the gate's methods, tick check, restore and status row size, the site, its pins and its stop reason.
The C half's behaviour (the stub run in a frame laid out as X4's, the box on and observing, the rows, the site on the
pinned images) is the gate's own test (test_lockstep_talk_look.h). Nothing here runs X4.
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


class TalkLookWiringTests(unittest.TestCase):
    def test_a_session_default_on_its_own(self):
        entry = [e for e in defaults.TABLE['on'] if e[0] == 'native_gate_talk_look']
        self.assertEqual(len(entry), 1)
        self.assertEqual((entry[0][1], entry[0][2]), ('true', ()))
        order = [e[0] for e in defaults.TABLE['on']]
        self.assertEqual(order.index('native_gate_talk_look'), order.index('native_gate_fpc_seat') + 1)
        self.assertIn("{'native_gate_talk_look_rows',", text(DEV / 'native_gate_defaults.lua'))
        self.assertIn("[265]='talk look'", text(DEV / 'native_gate_defaults.lua'))

    def test_the_probe_arms_it_after_the_seat_and_logs_its_status_and_rows(self):
        probe = text(DEV / 'native_gate_probe.lua')
        self.assertIn("gate.talk_look(cfg.native_gate_talk_look=='observe' and 2 or 1)==1", probe)
        self.assertIn("(cfg.native_gate_talk_look==true or cfg.native_gate_talk_look=='observe')", probe)
        self.assertIn("gate.talk_look_rows()==1", probe)
        self.assertIn("ticklog.status('TALK_LOOK',tick,gate.talk_look_status,'talk look status unavailable')", probe)
        self.assertIn("ticklog.rows_drain('TALK_LOOK_ROW',gate.talk_look_row,ticklog.talk_cursor)", probe)
        self.assertIn('ticklog.talk_cursor=0\n', probe)
        body = probe[probe.index('function ticklog.arm_fpc_base()'):]
        body = body[:body.index('\nend\n')]
        self.assertLess(body.index("log('FPC_SEAT_ARMED '"), body.index("log('TALK_LOOK_ARMED '"))

    def test_the_gate_installs_checks_and_restores_the_site(self):
        gate = text(ENGINE / 'lockstep_gate.c')
        for method in ('talk_look', 'talk_look_rows', 'talk_look_row', 'talk_look_status'):
            self.assertIn('METHOD(%s);' % method, gate)
        self.assertIn('#include "lockstep_talk_look.h"', gate)
        self.assertIn('if(tlook_installed && !tlook_intact()) {finish(TLOOK_STOP_REASON);', gate)
        self.assertIn('fpcs_restore();tlook_restore();', gate)
        self.assertIn('srow_done("talk_look_status",out,sizeof(out),', gate)
        module = text(ENGINE / 'lockstep_talk_look.h')
        for define in ('#define TLOOK_SITE 0xd7ec31u', '#define TLOOK_BACK 0xd7ec4cu', '#define TLOOK_PIN 0xd7ec1cu',
                       '#define TLOOK_PIN_SIZE 0x37u', '#define TLOOK_STOP_REASON 265u', '#define TLOOK_SLOT 0x14c0u'):
            self.assertIn(define, module)
        # the pin's window holds the site's 5 bytes and ends before the way back's first use of the box
        self.assertTrue(0xd7ec1c <= 0xd7ec31 and 0xd7ec31 + 5 <= 0xd7ec1c + 0x37 and 0xd7ec4c < 0xd7ec1c + 0x37)
        self.assertEqual(0xd7ec31 & ~15, (0xd7ec31 + 4) & ~15)   # one 16-byte block: pview_cas writes it
        self.assertIn('static const float tlook_box[8] __attribute__((aligned(16)))', module)
        tests = text(ENGINE / 'test_lockstep_gate.c')
        self.assertIn('#include "test_lockstep_talk_look.h"', tests)
        self.assertIn('test_talk_look_native_image(argv[1]);', tests)
        self.assertIn('    test_talk_look();\n', tests)
        self.assertIn('X(talk_look_status)', text(ENGINE / 'test_lockstep_status_row.h'))
        numbers = re.findall(r'#define \w+_STOP_REASON (\d+)u?', ''.join(text(p) for p in ENGINE.glob('lockstep_*.h')))
        self.assertEqual(numbers.count('265'), 1)
        self.assertIn('265 TLOOK_STOP_REASON', text(ROOT / 'docs/LOCKSTEP-REGISTRY.txt'))


class TalkLookOptionTests(unittest.TestCase):
    BASE = display.RenderDisplayOptionTests.BASE

    def failures(self, config):
        return [f for f in options.check(config)[1] if 'talk_look' in f['rule']]

    def test_values(self):
        for value in ('true', "'observe'", 'false'):
            self.assertEqual(self.failures(self.BASE + f'X4LAN_CONFIG.native_gate_talk_look = {value}\n'), [], value)
        for value in ("'on'", '1', "'sim'"):
            self.assertEqual(len(self.failures(self.BASE + f'X4LAN_CONFIG.native_gate_talk_look = {value}\n')), 1, value)

    def test_rows(self):
        self.assertEqual(self.failures(self.BASE + 'X4LAN_CONFIG.native_gate_talk_look = true\nX4LAN_CONFIG.native_gate_talk_look_rows = true\n'), [])
        self.assertEqual(self.failures(self.BASE + "X4LAN_CONFIG.native_gate_talk_look = 'observe'\nX4LAN_CONFIG.native_gate_talk_look_rows = true\n"), [])
        self.assertEqual(len(self.failures(self.BASE + 'X4LAN_CONFIG.native_gate_talk_look = false\nX4LAN_CONFIG.native_gate_talk_look_rows = true\n')), 1)
        self.assertEqual(len(self.failures(self.BASE + 'X4LAN_CONFIG.native_gate_talk_look = true\nX4LAN_CONFIG.native_gate_talk_look_rows = 2\n')), 1)


if __name__ == '__main__':
    unittest.main()
