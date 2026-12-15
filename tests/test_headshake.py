"""The head-shake test DLL (tools/dev/headshake): inert unless its process opts in with shake.cfg.

Builds FreeTrackClient64.dll and its driver with Zig 0.15.2 (X4LAN_ZIG or PATH; Windows only: it is a Windows DLL)
into one temp folder and checks: no shake.cfg beside the exe -> the DLL refuses to load (X4 then sees no FreeTrack
tracker, as without the registry key); a malformed / oversized / unknown-key shake.cfg -> refuses as well; a valid
one -> loads and returns the scripted pose. Synthetic: no X4 runs here.
"""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'tools/dev/headshake'
FLAGS = ['-target', 'x86_64-windows-gnu', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror']


def zig():
    path = os.environ.get('X4LAN_ZIG') or shutil.which('zig')
    if not path or os.name != 'nt':
        return None
    try:
        return path if subprocess.check_output([path, 'version'], text=True).strip() == '0.15.2' else None
    except OSError:
        return None


class HeadShakeDll(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.zig = zig()
        if not cls.zig:
            # a Windows DLL that must load in a Windows process: the run itself is a cross-check from Windows with Zig
            raise unittest.SkipTest('a Windows DLL: cross-check from Windows with Zig 0.15.2 (X4LAN_ZIG)')
        cls.tmp = tempfile.TemporaryDirectory()
        cls.dir = Path(cls.tmp.name)
        subprocess.run([cls.zig, 'cc', *FLAGS, '-shared', str(SOURCE / 'headshake.c'), '-o',
                        str(cls.dir / 'FreeTrackClient64.dll')], check=True)
        subprocess.run([cls.zig, 'cc', *FLAGS, str(SOURCE / 'test_headshake.c'), '-o', str(cls.dir / 'test_headshake.exe')],
                       check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_driver(self, mode, cfg=None):
        target = self.dir / 'shake.cfg'
        if cfg is None:
            target.unlink(missing_ok=True)
        else:
            target.write_bytes(cfg)
        return subprocess.run([str(self.dir / 'test_headshake.exe'), mode], capture_output=True, text=True, cwd=self.dir)

    def test_inert_without_shake_cfg(self):
        out = self.run_driver('refuse')
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn('refused', out.stdout)

    def test_inert_with_an_invalid_shake_cfg(self):
        for bad in (b'', b'amplitude=1\n', b'seed=4\nshake=1\n', b'seed=4\namplitude=9\n', b'seed=4\0\n',
                    b'seed=4\n' + b'#' * 5000 + b'\n'):
            out = self.run_driver('refuse', bad)
            self.assertEqual(out.returncode, 0, '%r: %s' % (bad[:40], out.stdout + out.stderr))

    def test_cfg_in_the_working_folder_only_does_not_opt_in(self):
        # the opt-in is the EXECUTABLE's folder (a test client's view), not the current folder
        with tempfile.TemporaryDirectory() as other:
            (Path(other) / 'shake.cfg').write_text('seed=3\n')
            (self.dir / 'shake.cfg').unlink(missing_ok=True)
            out = subprocess.run([str(self.dir / 'test_headshake.exe'), 'refuse'], capture_output=True, text=True, cwd=other)
            self.assertEqual(out.returncode, 0, out.stdout + out.stderr)

    def test_loads_and_shakes_with_a_valid_shake_cfg(self):
        out = self.run_driver('accept', b'# client 2\nseed=2\namplitude=1\nrate=2\nalternate_mm=30\n')
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn('failures=0', out.stdout)
        log = (self.dir / 'shake.log').read_text()
        self.assertIn('loaded seed=2', log)
        self.assertIn('first FTGetData', log)


class LauncherOptIn(unittest.TestCase):
    """X4LS_HEAD_SHAKE writes shake.cfg into the named clients' views only (and removes a stale one elsewhere)."""

    def test_spec(self):
        import sys
        sys.path.insert(0, str(ROOT / 'src'))
        from lockstep.launcher.session import head_shake_cfg, head_shake_view
        self.assertIsNone(head_shake_cfg(None, 1))
        self.assertIsNone(head_shake_cfg('2', 1))
        self.assertEqual(head_shake_cfg('2', 2), 'seed=2\n')
        self.assertEqual(head_shake_cfg('1:0.5,2:1:3:20', 2), 'seed=2\namplitude=1\nrate=3\nalternate_mm=20\n')
        self.assertEqual(head_shake_cfg('1:0.5,2:1:3:20', 1), 'seed=1\namplitude=0.5\n')
        for bad in ('x', '2:a', '2:1:2:3:4', '2:-1'):
            with self.assertRaises(SystemExit):
                head_shake_cfg(bad, 2)
        with tempfile.TemporaryDirectory() as tmp:
            os.environ['X4LS_HEAD_SHAKE'] = '2'
            try:
                head_shake_view(tmp, 2)
                self.assertEqual((Path(tmp) / 'shake.cfg').read_text(), 'seed=2\n')
                head_shake_view(tmp, 1)
                self.assertFalse((Path(tmp) / 'shake.cfg').exists())
            finally:
                del os.environ['X4LS_HEAD_SHAKE']


if __name__ == '__main__':
    unittest.main()
