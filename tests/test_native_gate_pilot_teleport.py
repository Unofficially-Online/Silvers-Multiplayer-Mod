"""X4's move of a player on foot to its ship's bridge, for players 2..N (players/slots/pilot_teleport.h, native_gate_pilot_teleport,
stop reason 222, a session default).

Covers the probe arming it after the foot slots and the bodies on every client (two synthetic clients under LuaJIT, the real
probe, a mocked gate) and its refusals, the PILOT_TELEPORT rows it writes, the option checker, the defaults, the registry
and the C side's wiring (the pass before the walking checks, the restore before the seats' release, the stop reason's
order, the fade's third site). The native half is tested in C: src/native/engine/players/slots/tests/test_pilot_teleport.h."""
from pathlib import Path
import re
import sys
import unittest
from native_text import code, function, module  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tests'))
sys.path.insert(0, str(ROOT/'tools/dev'))
import test_native_gate_pilot_foot as foot  # noqa: E402
import test_native_gate_pilot_stock as stock  # noqa: E402
import check_gate_options  # noqa: E402

ENGINE = ROOT/'src/native/engine'
TELEPORT_H = module(ENGINE/'players/slots/pilot_teleport.h')
REGISTRY = (ROOT/'docs/LOCKSTEP-REGISTRY.txt').read_text(encoding='utf-8')
DEFAULTS = (ROOT/'tools/dev/native_gate_defaults.lua').read_text(encoding='utf-8')

PROBE_TELEPORT = foot.PROBE_FOOT + r'''
  gate.pilot_teleport=function(entry)
    calls[#calls+1]='teleport';calls[#calls+1]='entry='..tostring(entry)
    if TELEPORT_REFUSAL then return 0,TELEPORT_REFUSAL end
    return 1
  end
  teleport_rows=0
  gate.pilot_teleport_frame=function() teleport_rows=teleport_rows+1;if teleport_rows==3 then return 'slot=2 tick=7 room=22fcc2 applied' end;return nil end
'''
ON = dict(native_gate_pilot_foot_bodies=True, native_gate_pilot_foot_slots=True, native_gate_pilot_teleport=True)


class ProbeTests(unittest.TestCase):
    def test_teleport_arms_after_the_foot_slots_and_bodies_on_every_client(self):
        clients = [foot.foot_client(k, prelude=PROBE_TELEPORT, **ON) for k in (1, 2)]
        stock.run(clients, 12)
        for c in clients:
            self.assertEqual(c.errors(), [], c.values('logs')[-3:])
            calls = c.values('calls')
            self.assertLess(calls.index('bodies'), calls.index('teleport'))
            self.assertLess(calls.index('foot_slots'), calls.index('teleport'))
            logs = c.values('logs')
            self.assertTrue(any(f'PILOT_TELEPORT_ARMED slot={c.slot}' in line for line in logs))
            rows = [line for line in logs if 'PILOT_TELEPORT tick=' in line]
            self.assertEqual(len(rows), 1, rows)
            self.assertIn(' slot=2 tick=7 room=22fcc2 applied', rows[0])
        self.assertNotIn('teleport', foot.foot_client(1, prelude=PROBE_TELEPORT, native_gate_pilot_foot_slots=True).values('calls'))

    def test_room_entry_selects_the_same_handler_on_every_client(self):
        for enabled in (True, False):
            clients = [foot.foot_client(k, prelude=PROBE_TELEPORT, native_gate_teleport_room_entry=enabled, **ON)
                       for k in (1, 2)]
            stock.run(clients, 12)
            for c in clients:
                self.assertEqual(c.errors(), [])
                self.assertIn('entry=%d' % enabled, c.values('calls'))

    def test_success_without_a_diagnostic_row_refreshes_the_stock_interior_script(self):
        prelude = PROBE_TELEPORT + r'''
          gate.ui_replay_bypass=function() end
          gate.ui_inventory_player=function(k) return tostring(1000+k) end
          ConvertStringToLuaID=function(id) return 'lua:'..id end
          AddUITriggeredEvent=function(screen,control,list)
            if screen=='X4LAN_PlayerGroups' then calls[#calls+1]=control..' '..table.concat(list,',') end
          end
          gate.pilot_teleport_frame=function()
            teleport_rows=teleport_rows+1
            return nil,teleport_rows==3 and 1 or 0
          end
        '''
        clients = [foot.foot_client(k, prelude=prelude, native_gate_teleport_room_entry=True,
                                    native_gate_player_groups=True, **ON) for k in (1, 2)]
        stock.run(clients, 12)
        for c in clients:
            self.assertEqual(c.errors(), [])
            self.assertEqual([v for v in c.values('calls') if v.startswith('Arrival ')], ['Arrival lua:1001,lua:1002'])

    def test_refusals_name_themselves(self):
        for extra, prelude, why in (
                (dict(ON, native_gate_teleport_room_entry='yes'), PROBE_TELEPORT, 'pilot teleport refused: invalid room entry option'),
                (dict(ON, native_gate_pilot_teleport='yes'), PROBE_TELEPORT, 'pilot teleport refused: native_gate_pilot_teleport must be true'),
                (dict(native_gate_pilot_foot_slots=True, native_gate_pilot_teleport=True), PROBE_TELEPORT,
                 'pilot teleport refused: needs native_gate_pilot_foot_slots and native_gate_pilot_foot_bodies'),
                (ON, PROBE_TELEPORT + "TELEPORT_REFUSAL='pins_teleport:7052f0'", 'pilot teleport refused: pins_teleport:7052f0'),
                (ON, PROBE_TELEPORT + 'gate.pilot_teleport=nil', 'pilot teleport refused: gate without pilot_teleport')):
            with self.subTest(why):
                errors = foot.foot_client(1, prelude=prelude, **extra).errors()
                self.assertTrue(any(why in line for line in errors), errors[-2:])


class MirrorTests(unittest.TestCase):
    def test_the_default_follows_its_prerequisites(self):
        self.assertIn("{'native_gate_pilot_teleport',true,'native_gate_pilot_foot_slots native_gate_pilot_foot_bodies',", DEFAULTS)
        self.assertLess(DEFAULTS.index("{'native_gate_pilot_foot_slots',"), DEFAULTS.index("{'native_gate_pilot_teleport',"))
        self.assertLess(DEFAULTS.index("{'native_gate_pilot_foot_bodies',"), DEFAULTS.index("{'native_gate_pilot_teleport',"))
        self.assertIn("[222]='pilot teleport'", DEFAULTS)
        self.assertEqual(check_gate_options.PROBE_OPTIONS['native_gate_pilot_teleport'], (('true',), (), None))
        self.assertIn("{'native_gate_teleport_room_entry',true,'native_gate_pilot_teleport',", DEFAULTS)
        self.assertNotIn("{'native_gate_teleport_arrival_scene',true,", DEFAULTS)
        self.assertEqual(check_gate_options.PROBE_OPTIONS['native_gate_teleport_room_entry'],
                         (('true',), ('native_gate_pilot_teleport',), None))

    def test_the_stop_reason_and_its_whys_are_registered(self):
        self.assertIn('#define PTELE_STOP_REASON 222u', TELEPORT_H)
        self.assertRegex(REGISTRY, r'\n  222 PTELE_STOP_REASON +players/slots/pilot_teleport\.h \(native_gate_pilot_teleport')
        self.assertNotRegex(REGISTRY, r'free: [^\n]*\b222\b')
        section = REGISTRY.split('222 PTELE_STOP_REASON', 1)[1].split('\n  2', 1)[0]
        whys = set(re.findall(r'ptele_fail\((?:pslot_leave_named\()?"(\w+)"', TELEPORT_H)) | {'slot_camera', 'slot_connected'}
        self.assertEqual(whys, {'teleport_leave', 'teleport_fault', 'teleport_entry_lost', 'teleport_entry_restore', 'slot_camera', 'slot_connected',
                                'undock_leave', 'undock_fault'})
        self.assertEqual(sorted(w for w in whys if w not in section), [])
        inputs = module(ENGINE/'players/input/pilot_inputs/status.h')
        self.assertIn(code('pchair_failed?226u:phelm_failed?225u:ptele_failed?222u:pfoot_failed?'), code(inputs))   # named before the walking checks' 185

    def test_the_pass_and_the_restore_sit_where_the_seats_need_them(self):
        native = module(ENGINE/'players/input/pilot_native/pass.h')
        passes = code(native).split(code('static int pnat_pass('), 1)[1]
        self.assertLess(passes.index(code('ptele_pass(tick)')), passes.index(code('pfslot_pass(tick)')))
        self.assertLess(passes.index(code('pfbody_pass(tick,0)')), passes.index(code('ptele_pass(tick)')))
        # The C twin's restore (the module's rust.h shim of the same name comes first in the module's text), then the
        # Rust twin's chain: the same order in both.
        restore = function(module(ENGINE/'players/input/pilot_native/pass.h'), 'pnat_restore')
        self.assertLess(restore.index(code('pfbody_restore();')), restore.index(code('ptele_restore();')))
        self.assertLess(restore.index(code('ptele_restore();')), restore.index(code('pslot_restore();')))
        rust = (ROOT/'src/native/rust/engine/players/input/pilot_native/modules_restore.rs').read_text(encoding='utf-8')
        at = {name: re.search(rf'\n\s*{name}_restore\(\);', rust).start() for name in ('body', 'teleport', 'slots')}
        self.assertLess(at['body'], at['teleport'])
        self.assertLess(at['teleport'], at['slots'])
        gate = module(ENGINE/'core/gate.c')
        self.assertLess(gate.index('#include "players/on_foot/pilot_foot_doors.h"'), gate.index('#include "players/slots/pilot_teleport.h"'))
        self.assertIn(code('METHOD(pilot_teleport);METHOD(pilot_teleport_frame);'), code(gate))

    def test_the_seat_never_nulls_a_parent_that_x4_holds(self):
        slots = module(ENGINE/'players/slots/pilot_slots.h')
        unseat = slots.split('static void pslot_unseat_player(pslot_slot *s) {', 1)[1].split('\n}', 1)[0]
        self.assertIn(code('if(pslot_listed(s->player)) InterlockedIncrement64(&pslot_unseat_kept); '
                           'else *(unsigned char *volatile*)(s->player+0x70)=NULL;'), code(unseat))
        death = module(ENGINE/'players/slots/pilot_death.h')
        self.assertIn('#define PVEHK_FADE_RET_TELEPORT 0x713c44u', death)
        self.assertIn(code('(ptele_fade_site && ret==PVEHK_FADE_RET_TELEPORT)'), code(death))


if __name__ == '__main__':
    unittest.main()
