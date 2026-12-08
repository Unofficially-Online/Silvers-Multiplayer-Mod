"""The own ship flown ahead by X4's own solver (determinism/flight/own_solver.h), observe only, default off.

The probe (two synthetic stock clients under LuaJIT, a mocked gate) and the option checker. The native half is
tested in C: src/native/engine/determinism/flight/tests/test_own_solver.h. Nothing here runs X4."""
import re
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_own_predict as own

PRELUDE = own.PRELUDE + '''
  solver_calls=0;solver_frames={}
  gate.own_solver=function(mode) solver_calls=solver_calls+1;solver_mode=mode
    if SOLVER_REFUSAL then return 0,SOLVER_REFUSAL end
    return 1 end
  ahead={};gate.render_ahead=function(v) ahead[#ahead+1]=v;return v==11 and 1 or 0 end
  near={};gate.own_solver_near=function(n) near[#near+1]=n;return 1 end
  gate.own_solver_frame=function(tick) solver_frames[#solver_frames+1]=tick;return 'tick='..tick..' h=3 real=0/0' end
  gate.own_solver_delta=function(tick) return 'tick='..tick..' n=1 foreign=0 put=1:ff' end
  gate.own_solver_dump=function(part) return 'part='..part..' bytes=00' end
  gate.own_solver_status=function() return 'armed=1 stage=armed' end
'''


def client(slot, refusal=None, **extra):
    extra.setdefault('native_gate_render_rng_split', True)
    prelude = PRELUDE + (f"SOLVER_REFUSAL='{refusal}'\n" if refusal else '')
    return own.stock.StockClient(slot, slots_all=True, prelude=prelude, **extra)


class OwnSolverProbeTests(unittest.TestCase):
    def test_off_by_default(self):
        clients = [client(k, native_gate_own_predict='present') for k in (1, 2)]
        own.stock.run(clients, 6)
        for c in clients:
            self.assertEqual(c.errors(), [])
            self.assertEqual(c.lua.globals().solver_calls, 0)
            self.assertNotIn('OWN_SOLVER', '\n'.join(c.values('logs')))

    def test_observes_on_the_client_that_asks_and_stays_out_of_the_hash(self):
        clients = [client(k, native_gate_own_predict='present', native_gate_own_solver=[False, 'observe']) for k in (1, 2)]
        own.stock.run(clients, 8)
        for c in clients:
            self.assertEqual(c.errors(), [])
        self.assertEqual(clients[0].values('solver_frames'), [])
        self.assertEqual(clients[1].values('solver_frames'), list(range(1, 9)))
        logs = '\n'.join(clients[1].values('logs'))
        self.assertIn('OWN_SOLVER_ARMED slot=2 mode=observe state=0', logs)
        self.assertEqual(clients[1].lua.globals().solver_mode, 'observe')
        self.assertIn('OWN_SOLVER tick=8 h=3 real=0/0', logs)
        self.assertNotIn('OWN_SOLVER_PUT', logs)
        self.assertNotIn('OWN_SOLVER', ''.join(clients[1].values('hashes')))

    def test_the_rows_for_offline_replays(self):
        clients = [client(k, native_gate_own_predict='present', native_gate_own_solver='observe', native_gate_own_solver_state=4) for k in (1, 2)]
        own.stock.run(clients, 9)
        logs = '\n'.join(clients[0].values('logs'))
        self.assertEqual(clients[0].errors(), [])
        self.assertEqual(len(re.findall('OWN_SOLVER_PUT tick=', logs)), 9)
        self.assertEqual(len(re.findall('OWN_SOLVER_STATE part=', logs)), 2*50)

    def test_the_ships_x4_flies_are_measured_where_asked(self):
        clients = [client(k, native_gate_own_predict='present', native_gate_own_solver='both', native_gate_own_solver_near=[0, 8]) for k in (1, 2)]
        own.stock.run(clients, 4)
        self.assertEqual([c.errors() for c in clients], [[], []])
        self.assertEqual([sorted(set(c.values('near'))) for c in clients], [[], [8]])
        self.assertIn('OWN_SOLVER_NEAR slot=2 ships=8 armed=1', '\n'.join(clients[1].values('logs')))

    def test_the_ships_around_drawn_ahead_where_asked(self):
        clients = [client(k, native_gate_own_predict='present', native_gate_render_ahead=[True, 'on']) for k in (1, 2)]
        own.stock.run(clients, 4)
        self.assertEqual([c.errors() for c in clients], [[], []])
        self.assertEqual([sorted(set(c.values('ahead'))) for c in clients], [[10], [11]])
        c = client(1, native_gate_own_predict='present', native_gate_render_ahead=3)
        self.assertTrue(c.errors() and 'native_gate_render_ahead' in c.errors()[0], c.errors())

    def test_a_refusal_is_logged_and_the_session_goes_on(self):
        clients = [client(k, refusal='pins', native_gate_own_predict='present', native_gate_own_solver='observe') for k in (1, 2)]
        own.stock.run(clients, 6)
        self.assertEqual(clients[0].errors(), [])
        self.assertEqual(clients[0].values('solver_frames'), [])
        self.assertIn('OWN_SOLVER_REFUSED slot=1 why=pins', '\n'.join(clients[0].values('logs')))

    def test_a_recorded_mouse_path_steers_the_slot_it_names(self):
        clients = [client(k, native_gate_own_predict='present') for k in (1, 2)]
        for c in clients:
            c.lua.execute("mouse={};gate.pilot_stock_cursor=function(x,y,z) mouse[#mouse+1]=x..'/'..y..'/'..z;return 1 end;"
                          "X4LAN_CONFIG.native_gate_pilot_cursor_script={[2]={from=3,path='0.1,-0.2,0;0.3,0,0.5'}}")
        own.stock.run(clients, 8)
        self.assertEqual(clients[0].values('mouse'), [])
        self.assertEqual(clients[1].values('mouse'), ['0.1/-0.2/0', '0.3/0/0.5'])

    def test_a_wrong_value_is_refused_before_loading(self):
        for extra in (dict(native_gate_own_solver='draw'), dict(native_gate_own_solver=True),
                      dict(native_gate_own_solver='observe', native_gate_own_solver_state=-1)):
            c = client(1, native_gate_own_predict='present', **extra)
            self.assertTrue(c.errors() and 'own solver refused' in c.errors()[0], c.errors())


class OwnSolverOptionTests(unittest.TestCase):
    def rules(self, text):
        return [f['rule'] for f in own.options.own_solver_rules(text, set())]

    def test_rules(self):
        predict = "X4LAN_CONFIG.native_gate_own_predict = 'present'\n"
        key = 'X4LAN_CONFIG.native_gate_own_solver'
        self.assertEqual(self.rules(predict), [])
        self.assertEqual(self.rules(predict+key+" = 'observe'\n"), [])
        self.assertEqual(self.rules(predict+key+" = 'present'\n"), [])
        self.assertEqual(self.rules(predict+key+" = {'both','observe'}\n"), [])
        self.assertEqual(self.rules(predict+key+" = {false,'observe'}\n"+key+'_state = 600\n'), [])
        self.assertTrue(self.rules(key+" = 'observe'\n"))
        self.assertEqual(self.rules(predict+key+" = 'both'\n"+key+'_near = 16\n'), [])
        self.assertTrue(self.rules(predict+key+" = 'both'\n"+key+'_near = 17\n'))
        self.assertTrue(self.rules(predict+key+" = 'present'\n"+key+'_near = 8\n'))
        self.assertTrue(self.rules(predict+key+' = true\n'))
        self.assertTrue(self.rules(predict+key+'_state = 600\n'))
        self.assertTrue(self.rules(predict+key+" = 'observe'\n"+key+'_state = 0.5\n'))


if __name__ == '__main__':
    unittest.main()
