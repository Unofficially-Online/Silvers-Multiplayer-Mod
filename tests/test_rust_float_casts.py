"""The engine has no `as` from a float to an integer (tools/dev/rust_float_casts.py)."""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / 'tools/dev/rust_float_casts.py'


def message(code, text, file_name='engine/x/mod.rs', line=7):
    """One clippy JSON record as cargo prints it."""
    return json.dumps({
        'reason': 'compiler-message',
        'message': {
            'code': {'code': code},
            'message': text,
            'spans': [{'file_name': file_name, 'line_start': line, 'is_primary': True}],
        },
    })


class RustFloatCastsTests(unittest.TestCase):
    def run_tool(self, *args):
        return subprocess.run([sys.executable, '-B', str(TOOL), *map(str, args)], capture_output=True, text=True)

    def run_on(self, lines):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'clippy.json'
            path.write_text('\n'.join(lines) + '\n', encoding='utf-8')
            return self.run_tool('--from-json', path)

    def test_float_to_integer_casts_are_found(self):
        result = self.run_on([
            message('clippy::cast_possible_truncation', 'casting `f64` to `u64` may truncate the value', line=12),
            message('clippy::cast_sign_loss', 'casting `f64` to `u64` may lose the sign of the value', line=12),
            message('clippy::cast_possible_truncation', 'casting `f32` to `i32` may truncate the value',
                    'engine/y/lua_export.rs', 30),
        ])
        self.assertEqual(result.returncode, 1, result.stdout)
        self.assertIn('engine/x/mod.rs:12: casting `f64` to `u64`', result.stdout)
        self.assertIn('engine/y/lua_export.rs:30: casting `f32` to `i32`', result.stdout)

    def test_integer_narrowing_and_other_messages_pass(self):
        result = self.run_on([
            message('clippy::cast_possible_truncation', 'casting `u64` to `u8` may truncate the value'),
            message('clippy::cast_sign_loss', 'casting `i32` to `u32` may lose the sign of the value'),
            message('clippy::cast_precision_loss', 'casting `u64` to `f64` causes a loss of precision'),
            message('clippy::needless_return', 'unneeded `return` statement'),
            '{"reason":"compiler-artifact"}',
            'not json',
        ])
        self.assertEqual(result.returncode, 0, result.stdout)
        self.assertEqual(result.stdout, '')

    def test_clippy_run_refused_off_the_build_machine(self):
        env = {k: v for k, v in os.environ.items() if k != 'X4MP_POOL_BUILD'}
        env['PATH'] = os.path.dirname(sys.executable)   # no cargo to find: a started cargo would end in a traceback
        for flag in (None, '0', ''):
            if flag is not None:
                env['X4MP_POOL_BUILD'] = flag
            result = subprocess.run([sys.executable, '-B', str(TOOL)], capture_output=True, text=True, env=env)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('not a local check: runs cargo: pool only', result.stdout)
            self.assertEqual(result.stderr, '')

    @unittest.skipUnless(shutil.which('cargo') and os.environ.get('X4MP_RUST_TOOL_TESTS')
                         and os.environ.get('X4MP_POOL_BUILD') == '1',
                         'runs cargo: only on the build machine (X4MP_POOL_BUILD=1, X4MP_RUST_TOOL_TESTS=1, cargo)')
    def test_engine_has_no_float_casts(self):
        result = self.run_tool()
        self.assertEqual(result.returncode, 0, result.stdout)


if __name__ == '__main__':
    unittest.main()
