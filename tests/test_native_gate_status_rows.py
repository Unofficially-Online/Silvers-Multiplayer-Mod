"""Status rows that do not fit their buffer (diagnostics/status_row.h): the gate cuts, marks and counts the row, the probe
writes it with one ERROR row and the session goes on. Source checks and the probe under its mocks; the rule itself and
every probed row's worst case by format are tested in C (diagnostics/tests/test_status_row.h). Nothing here runs X4."""
from pathlib import Path
import re
import sys
import unittest
from native_text import code, function, module  # noqa: E402

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_native_gate_probe as probe

ROOT = Path(__file__).resolve().parents[1]
ENGINE = ROOT/'src/native/engine'
MARK = ' ...CUT'


def probed_methods():
    """The gate methods the probe asks through ticklog.status, in the probe's order."""
    names = []
    for match in re.finditer(r"ticklog\.status\('[A-Z0-9_]+',\s*[a-z_.]+,\s*(?:function\(\) return )?gate\.([a-z0-9_]+)", probe.SOURCE):
        if match.group(1) not in names:
            names.append(match.group(1))
    return names


def gate_sources():
    # A generated Rust forwarder can have the same Lua name and sort before the original
    # C implementation. Check that implementation, keeping unmatched forwarders visible.
    paths = sorted(ENGINE.rglob('*'), key=lambda path: (path.name in ('rust.h', 'rust_lua.h'), path))
    return {path.relative_to(ENGINE).as_posix(): path.read_text(encoding='utf-8') for path in paths
            if path.suffix in ('.h', '.c') and path.relative_to(ENGINE).parts[0] != 'linux'
            and 'tests' not in path.relative_to(ENGINE).parts}


def method_body(sources, name):
    """code() of the body of static int lua_NAME(lua_State *L), or None. None also for the C build's stub of a
    Rust-only module (cache_prefetch, holo_steponly, pose_local): it gives nil so the probe logs the module ABSENT;
    the row exists only in the Rust build."""
    head = code('static int lua_%s(lua_State *L) {' % name, True)
    for text in sources.values():
        if 'lua_%s(' % name in text and head in code(text, True):
            body = function(text, 'lua_' + name)
            if body == code('p_lua_pushnil(L); return 1;') and '#ifndef X4MP_RUST_' in text:
                return None
            return body
    return None


class StatusRowSourceTests(unittest.TestCase):
    def test_every_probed_status_method_cuts_its_row_instead_of_giving_nil(self):
        sources = gate_sources()
        names = probed_methods()
        self.assertGreater(len(names), 100)
        present = [name for name in names if method_body(sources, name) is not None]
        self.assertGreater(len(present), 100)
        for name in present:
            body = method_body(sources, name)
            self.assertIn(code('srow_done("%s",' % name), body, name)
            # the buffer's first byte is cleared before the builder runs: srow_done tells nothing written from used up
            cleared = re.search(r'\b(\w+)\[0\]=0;', body)
            self.assertIsNotNone(cleared, name)
            self.assertLess(body.index(cleared.group(0)), body.index('srow_done('), name)
            self.assertIn(code('srow_done("%s",%s,sizeof(%s),' % (name, cleared.group(1), cleared.group(1))), body, name)
            # the rule comes last: nothing builds on the row or changes its length between srow_done and the push (the
            # speech row appended its second part after it and gave nil when that part did not fit)
            after = body[body.index(';', body.index('srow_done(')):body.index('p_lua_pushlstring')]
            for word in ('snprintf(', '_status(', 'n=m', 'n+=', 'n=0'):
                self.assertNotIn(word, after, name)

    def test_the_c_test_calls_exactly_the_probed_methods_the_gate_has(self):
        sources = gate_sources()
        present = [name for name in probed_methods() if method_body(sources, name) is not None]
        test = (ENGINE/'diagnostics/tests/test_status_row.h').read_text(encoding='utf-8')
        listed = re.findall(r'X\((\w+)\)', test[test.index('#define SROW_METHODS(X)'):test.index('#define TEST_SROW_FAULTS')])
        self.assertEqual(sorted(listed), sorted(present))
        self.assertEqual(len(listed), len(set(listed)))

    def test_the_rule_the_mark_and_the_count_are_wired(self):
        row = module(ENGINE / 'diagnostics/status_row.h')
        self.assertIn('#define SROW_MARK "%s"' % MARK, row)
        self.assertIn(code('if(have!=capacity-1 && !(n>0 && (size_t)n>=capacity)) return 0;'), code(row))   # room left: nil as before
        gate = module(ENGINE / 'core/gate.c')   # the unit with its parts (core/gate/)
        self.assertLess(gate.index('#include "diagnostics/status_row.h"'), gate.index('static int accept_ui(void) {'))
        self.assertIn('METHOD(status_rows_status);', gate)
        self.assertIn("value:sub(-%d)=='%s' then ticklog.row_cut(name,tick,#value)" % (len(MARK), MARK), probe.SOURCE)
        program = (ENGINE/'core/tests/test_gate.c').read_text(encoding='utf-8')
        self.assertLess(program.index('#define snprintf test_wide_snprintf'), program.index('#include "core/gate.c"'))
        self.assertIn('test_status_row();', program)

    def test_the_rows_that_were_tight_have_room(self):
        sources = gate_sources()
        for name, least in (('weapon_fire_rng_status', 1024), ('pilot_aim_present_status', 2048), ('region_camera_status', 8192)):
            size = re.search(r'char \w+\[(\d+)\];', method_body(sources, name))
            self.assertGreaterEqual(int(size.group(1)), least, name)


class StatusRowProbeTests(unittest.TestCase):
    """The probe under its mocks: the path determinism row stands for any row asked through ticklog.status."""
    setUp = probe.StatusStrideTests.setUp
    run_ticks = probe.StatusStrideTests.run_ticks
    lines = probe.StatusStrideTests.lines
    ticks = staticmethod(probe.StatusStrideTests.ticks)
    MODULES = probe.StatusStrideTests.MODULES

    def test_a_cut_row_is_written_with_one_error_row_and_the_session_goes_on(self):
        lines = self.run_ticks(8, ("gate.path_determinism_status=function() return 'armed=1 frames='..state.issued..'%s' end;" % MARK) +
                               "gate.status_rows_status=function() return 'cuts=3 names=path_determinism_status:3 more=0' end")
        self.assertEqual(self.ticks(lines, 'GATE PATH_DETERMINISM'), list(range(1, 9)))   # every tick after the cut: the session went on
        self.assertTrue(all(line.endswith(MARK) for line in lines if 'GATE PATH_DETERMINISM tick=' in line))
        self.assertEqual(self.lua.globals().reports, 8)
        errors = [line for line in lines if 'ERROR' in line]
        self.assertEqual(len(errors), 1, errors)
        self.assertIn('ERROR STATUS_ROW_CUT name=PATH_DETERMINISM tick=1 bytes=%d seen=1 cuts=3 names=path_determinism_status:3 more=0 ' %
                      len('armed=1 frames=1'+MARK), errors[0])

    def test_an_older_gate_without_the_count_still_reports_the_cut(self):
        lines = self.run_ticks(3, "gate.path_determinism_status=function() return 'armed=1%s' end" % MARK)
        errors = [line for line in lines if 'ERROR' in line]
        self.assertEqual(len(errors), 1, errors)
        self.assertIn('ERROR STATUS_ROW_CUT name=PATH_DETERMINISM tick=1 ', errors[0])
        self.assertIn(' seen=1 nil ', errors[0])
        self.assertEqual(self.lua.globals().reports, 3)

    def test_a_row_that_fits_writes_no_error_row(self):
        lines = self.run_ticks(3)
        self.assertEqual(self.ticks(lines, 'PATH_DETERMINISM'), [1, 2, 3])
        self.assertFalse(any('ERROR' in line for line in lines))

    def test_a_missing_row_is_still_an_error_of_the_probe(self):
        # nil is no size question (the module is not armed, or a part failed with room left): unchanged
        lines = self.run_ticks(3, 'gate.path_determinism_status=function() return nil end')
        self.assertTrue(any('ERROR' in line and 'status unavailable' in line for line in lines))
        self.assertEqual(self.lua.globals().reports, 0)


if __name__ == '__main__':
    unittest.main()
