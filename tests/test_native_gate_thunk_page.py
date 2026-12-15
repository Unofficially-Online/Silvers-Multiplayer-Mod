"""Keep live installers from regaining write access to shared executable stubs."""
import re
import unittest
from pathlib import Path

from native_text import code, module

ROOT = Path(__file__).resolve().parents[1]/'src/native/engine'
SOURCES = [p for p in sorted(ROOT.rglob('*')) if p.suffix in ('.h', '.c')
           and p.relative_to(ROOT).parts[0] != 'linux' and 'tests' not in p.relative_to(ROOT).parts]
# a module by its file's stem; a part file (under <module>/ beside <module>.h, also in a subfolder of it) is read
# through its module, and its name may repeat another module's stem
PARTS = {p for p in SOURCES if any(a.with_suffix('.h').exists() for a in p.parents if ROOT in a.parents)}
MODULES = {p.stem: p for p in SOURCES if p not in PARTS}
MODULES['params'] = MODULES['params_trace']   # the PARAMS diagnostic, diagnostics/traces/params_trace.h
# npc_deadline and npc_ready install from the kept parts they include from the npc speech family's folder (both builds)
KEPT = {'npc_deadline': 'determinism/scripts/npc/npc_speak/c_kept_deadline.h',
        'npc_ready': 'determinism/scripts/npc/npc_speak/c_kept_ready.h'}
# Retired with their modules by 0e8f33083 (the Windows diagnostic hooks): contact 848, contact_properties 2048, damage
# 736, mass 512, registry_md 2432. Their thunk slots have no writer left.
INSTALLERS = {
    'agent':256, 'ai':128, 'attention':576,
    'flight':640, 'gravidar':704, 'interrupt':800, 'interrupt_step':896,
    'nested_action':1024, 'npc_deadline':1344, 'npc_enqueue':1216,
    'npc_finish':1280, 'npc_ready':1664, 'npc_rng':1088, 'npc_speak':1152,
    'params':320, 'shape':384,
    'world_identity':944, 'world_created':448,
}


class ThunkPageSourceTests(unittest.TestCase):
    def test_all_preexisting_live_writers_are_checks(self):
        for stem, offset in INSTALLERS.items():
            text = code(module(MODULES[stem]) + ((ROOT/KEPT[stem]).read_text() if stem in KEPT else ''))
            with self.subTest(stem=stem):
                self.assertIn(code(f'if(!thunk_slot_ready({offset})) return 0;'), text)
        self.assertIn(code('if(!thunk_slot_ready(32)) return 0;'), code(module(ROOT/'core/gate.c')))
        # The request entry's trampoline (slot 2496) is written by the pilot inputs' install only.
        self.assertIn(code('!thunk_slot_ready(REQUEST_TRAMPOLINE)'), code((ROOT/'players/input/pilot_inputs/pass.h').read_text()))

    def test_no_live_thunk_protection_or_write_operations(self):
        for path in SOURCES:
            text = path.read_text()
            with self.subTest(path=path.name):
                self.assertNotRegex(text, r'VirtualProtect\s*\(\s*thunk\b')
                self.assertNotRegex(text, r'(?:memcpy|memset)\s*\(\s*thunk\s*(?:\+|,)')
                self.assertNotRegex(text, r'thunk\s*\[[^\]]+\]\s*=')

    def test_single_private_emission_and_checked_seal_before_return(self):
        gate = code(module(ROOT/'core/gate.c'))
        self.assertEqual(gate.count(code('thunk_prepare_page(p)')), 1)
        start = gate.index(code('static unsigned char *make_thunk_using('))
        end = gate.index(code('static unsigned char *make_thunk(void)'), start)
        body = gate[start:end]
        order = [body.index(code(text)) for text in ('allocate(', 'thunk_prepare_page(p)',
                 'protect(p,THUNK_PAGE_SIZE,PAGE_EXECUTE_READ', 'flush(GetCurrentProcess(),p,THUNK_PAGE_SIZE)',
                 'thunk_page_rx(p)', 'return p;')]
        self.assertEqual(order, sorted(order))
        self.assertIn(code('release(p,0,MEM_RELEASE);return NULL;'), body)
        self.assertNotIn('RtlAddFunctionTable', body)
        emit = (ROOT/'x4/thunk_emit.h').read_text()
        self.assertNotRegex(emit, r'VirtualProtect|RtlAddFunctionTable|\b\w+_swap\s*\(')
        # Wait stays independently owned and is emitted only in the private phase.
        self.assertEqual(emit.count('world_wait_prepare_thunk(page)'), 1)

    def test_prefix_unwind_registration_precedes_only_its_feature_publication(self):
        for stem, offset in (('params', 320), ('attention', 576)):   # damage (736): retired by 0e8f33083
            text = code(module(MODULES[stem]))
            body = text[text.index(code(f'static int {stem}_install(')):]
            with self.subTest(stem=stem):
                check = body.index(code(f'if(!thunk_slot_ready({offset})) return 0;'))
                register = body.index(code(f'if(!thunk_unwind_prepare({offset})) return 0;'))
                publish = body.index(code(f'if(!{stem}_swap('))
                self.assertLess(check, register)
                self.assertLess(register, publish)
                self.assertNotIn('thunk_unwind_prepare', text[:text.index(code(f'static int {stem}_install('))])
        unwind = (ROOT/'x4/thunk_unwind.h').read_text()
        self.assertNotIn('RtlDeleteFunctionTable', unwind)
        self.assertNotIn('VirtualFree', unwind)
        emit = (ROOT/'x4/thunk_emit.h').read_text()
        self.assertNotIn('thunk_unwind_prepare(', emit)
        self.assertNotIn('RtlAddFunctionTable', emit)


if __name__ == '__main__':
    unittest.main()
