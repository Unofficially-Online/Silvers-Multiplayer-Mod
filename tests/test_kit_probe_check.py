import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools' / 'dev'))
import kit_probe_check as kpc  # noqa: E402


def tree(folder, files):
    for name, text in files.items():
        path = Path(folder) / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text, encoding='utf-8')


DEFAULTS = """D.HELP={
 {'native_gate_join_alpha','hot join: a switch'},
 {'native_gate_join_beta','hot join: another switch'},
 {'native_gate_world_timing_fields','read by the gate itself'},
}
"""


class KitProbeCheckTests(unittest.TestCase):
    def test_a_probe_older_than_its_dll_is_refused_with_the_names(self):
        with tempfile.TemporaryDirectory() as folder:
            tree(folder, {'src/tools/dev/native_gate_defaults.lua': DEFAULTS,
                          'kit/repo/tools/dev/native_gate_probe.lua': "if cfg.native_gate_join_alpha then gate.join_alpha(1) end\n",
                          'kit/repo/tools/dev/native_gate_defaults.lua': "{'native_gate_join_beta','an old copy names it'}\n"})
            self.assertEqual(kpc.check(Path(folder) / 'src', Path(folder) / 'kit'), ['native_gate_join_beta'])
            self.assertEqual(kpc.main(['--source', str(Path(folder) / 'src'), '--kit', str(Path(folder) / 'kit')]), 1)

    def test_a_kit_that_reads_every_key_passes(self):
        with tempfile.TemporaryDirectory() as folder:
            tree(folder, {'src/tools/dev/native_gate_defaults.lua': DEFAULTS,
                          'kit/repo/tools/dev/native_gate_probe.lua': "if cfg.native_gate_join_alpha then end\n",
                          'kit/repo/tools/dev/native_gate_chat.lua': "local b=cfg['native_gate_join_beta']\n"})
            self.assertEqual(kpc.check(Path(folder) / 'src', Path(folder) / 'kit'), [])
            self.assertEqual(kpc.main(['--source', str(Path(folder) / 'src'), '--kit', str(Path(folder) / 'kit')]), 0)

    def test_a_longer_key_is_not_a_mention(self):
        self.assertEqual(kpc.unread_keys(['native_gate_join_beta'], ['cfg.native_gate_join_beta_words=1']),
                         ['native_gate_join_beta'])

    def test_missing_files_refuse(self):
        with tempfile.TemporaryDirectory() as folder:
            self.assertEqual(kpc.main(['--source', folder, '--kit', folder]), 2)

    def test_this_tree_reads_every_key_of_its_own_defaults(self):
        # the repository is its own kit: a key added to the defaults list without a Lua block fails here first
        keys = kpc.defaults_keys((ROOT / kpc.DEFAULTS).read_text(encoding='utf-8'))
        texts = [p.read_text(encoding='utf-8', errors='replace') for p in sorted((ROOT / 'tools' / 'dev').glob('*.lua'))
                 if p.name != 'native_gate_defaults.lua']
        self.assertEqual(kpc.unread_keys(keys, texts), [])


if __name__ == '__main__':
    unittest.main()
