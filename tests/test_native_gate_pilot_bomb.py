"""The suit's bomb launcher of every player (native_gate_pilot_bomb; src/native/engine/players/slots/pilot_bomb.h).

Static checks: the session default and what it needs, the probe's arming and status rows, the gate's methods, tick check
and restore, the stock record's camera pick (PSTK_FLAG_PICK) and its version in the C, Lua and Python codecs, the registry's
entries. The C half's behaviour (slots 1, 3 and 8 in their scopes, the four trigger bytes and the pick written and put back,
the record's pick, the pinned image) is the gate's own test (build_native_gate.py --test --native-image). Nothing here runs X4.
"""
from pathlib import Path
import re
import sys
import unittest
from native_text import code, module  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
DEV = ROOT / 'tools/dev'
ENGINE = ROOT / 'src/native/engine'
sys.path.insert(0, str(DEV))
import native_gate_defaults as defaults  # noqa: E402
import native_text  # noqa: E402


def text(path):
    return path.read_text(encoding='utf-8')


class WiringTests(unittest.TestCase):
    def test_a_session_default_that_needs_the_record_trigger(self):
        entry = [e for e in defaults.TABLE['on'] if e[0] == 'native_gate_pilot_bomb']
        self.assertEqual(len(entry), 1)
        self.assertEqual(entry[0][1], 'true')
        self.assertEqual(entry[0][2], ('native_gate_pilot_fire',))
        order = [e[0] for e in defaults.TABLE['on']]
        self.assertLess(order.index('native_gate_pilot_fire'), order.index('native_gate_pilot_bomb'))
        self.assertIn("'native_gate_pilot_bomb': (('true',), (), None),", text(DEV / 'check_gate_options.py'))

    def test_the_probe_arms_it_after_the_record_trigger_and_logs_its_status(self):
        probe = text(DEV / 'native_gate_probe.lua')
        self.assertIn("gate.pilot_bomb()==1", probe)
        self.assertIn("fire=='record' and pilot_view.stock", probe)
        self.assertIn("log('PILOT_BOMB_ARMED')", probe)
        self.assertIn("ticklog.status('PILOT_BOMB_STATUS',tick,gate.pilot_bomb_status)", probe)
        self.assertEqual(probe.count("log('PILOT_BOMB_STOP '"), 2)
        # armed from the frame function after the record trigger (the body is ticklog.arm_pilot_bomb, outside frame()
        # for LuaJIT's size limit)
        self.assertIn("function ticklog.arm_pilot_bomb(fire)", probe)
        self.assertLess(probe.index("log('PILOT_FIRE_ARMED mode='"), probe.index("ticklog.arm_pilot_bomb(fire)   --"))
        self.assertLess(probe.index("pilot_view.stock=capture and 'capture' or 'replay'"), probe.index("ticklog.arm_pilot_bomb(fire)   --"))

    def test_the_gate_installs_checks_and_restores_the_slot(self):
        gate = native_text.module(ENGINE / 'core/gate.c')
        for method in ('pilot_bomb', 'pilot_bomb_script', 'pilot_bomb_status'):
            self.assertIn('METHOD(%s);' % method, gate)
        self.assertIn('#include "players/slots/pilot_bomb.h"', gate)
        self.assertIn(code('if(pbomb_installed && !pbomb_check()) {finish(PBOMB_STOP_REASON);'), code(gate))
        self.assertIn('    pbomb_uninstall();\n', gate)
        self.assertIn(code('if(pbomb_installed) stats.restored=0;'), code(gate))
        module = native_text.module(ENGINE / 'players/slots/pilot_bomb.h')   # with its parts (the defines are in types.h)
        for define in ('#define PBOMB_STOP_REASON 258u', '#define PBOMB_LAUNCHER_VTABLE 0x2b5fce8u', '#define PBOMB_MOVE_SLOT 674u',
                       '#define PBOMB_MOVE 0x849440u', '#define PBOMB_SHOOT 0x7e5c20u', '#define PBOMB_FIRE_KEYS 0x38f072eu',
                       '#define PBOMB_FIRE2_KEYS 0x38f0730u', '#define PBOMB_PICK 0x6c60u'):
            self.assertIn(define, module)
        pins = re.findall(r'\{(PBOMB_\w+),0x[0-9a-f]+u,"([0-9a-f]{64})"\}', code(module, True))
        self.assertEqual([p[0] for p in pins], ['PBOMB_MOVE', 'PBOMB_SHOOT', 'PBOMB_TARGET', 'PBOMB_THROW'])
        tests = text(ENGINE / 'core/tests/test_gate.c')
        self.assertIn('#include "players/slots/tests/test_pilot_bomb.h"', tests)
        self.assertIn('test_pilot_bomb_image(argv[1]);', tests)
        self.assertIn('    test_pilot_bomb();\n', tests)

    def test_the_record_carries_the_pick_with_the_trigger(self):
        stock = module(ENGINE / 'players/input/pilot_stock.h')
        self.assertIn('#define PSTK_VERSION 5u', stock)
        self.assertIn('#define PSTK_FLAG_PICK 64u', stock)
        self.assertIn('#define PSTK_PICK 44u', stock)
        self.assertRegex(code(stock, True), r'PSTK_FLAGS_KNOWN \([^)]*PSTK_FLAG_PICK[^)]*\)')   # with the stall mark after it (setavote)
        self.assertIn(code('if(!(r->flags&PSTK_FLAG_FIRE)) return 0;'), code(stock))   # a pick only with the trigger
        self.assertIn('pbomb_capture_pick(&pstk_build)', stock)
        for slot_line in ('pstk_pick_replay(1,tick,&r);', 'pstk_pick_replay(k,tick,dead?NULL:&q);', 'pstk_pick_replay(k,tick,NULL);'):
            self.assertIn(code(slot_line), code(stock))
        # 229 bytes stay the most a record takes (the 240-byte blob): 43 + 23 events of 6 + 44
        self.assertIn(code('#define PSTK_PICK_EVENTS_MAX ((PSTK_BYTES_MAX-PSTK_HEAD-PSTK_PICK)/PSTK_EVENT)'), code(stock))
        self.assertEqual((43 + 6 * 31 - 43 - 44) // 6, 23)

    def test_one_stock_version_in_every_codec(self):
        self.assertIn('#define INPUT_STOCK_VERSION 5u', module(ENGINE / 'determinism/physics/hit_claims.h'))
        self.assertIn('K.STOCK_VERSION=5', text(DEV / 'native_gate_inputs_core.lua'))
        self.assertRegex(text(DEV / 'native_gate_inputs.py'), r'\nSTOCK_VERSION = 5\b')

    def test_the_scripted_pick_is_a_test_op_never_a_session_option(self):
        core = text(DEV / 'native_gate_ui_replay_core.lua')
        self.assertIn("elseif op=='bomb_script' then call=function() return tools.gate.pilot_bomb_script(", core)
        self.assertNotIn('bomb_script', text(DEV / 'native_gate_defaults.lua'))
        self.assertNotIn('pilot_bomb_script', text(DEV / 'native_gate_probe.lua'))
        module = text(ENGINE / 'players/slots/pilot_bomb.h')
        self.assertIn(code('if(pbomb_script && pbomb_scripted_pick('), code(module))
        self.assertIn(code('stats.issued>=pilot_stop'), code(module))   # nothing in a slot scope outside the live window

    def test_the_registry_names_the_slot_and_the_stop(self):
        registry = text(ROOT / 'docs/LOCKSTEP-REGISTRY.txt')
        self.assertRegex(registry, r'258 PBOMB_STOP_REASON +players/slots/pilot_bomb\.h')
        self.assertIn("0x2b611f8  U::BombLauncher's vtable slot 674", registry)
        self.assertEqual(0x2b5fce8 + 8 * 674, 0x2b611f8)


if __name__ == '__main__':
    unittest.main()
