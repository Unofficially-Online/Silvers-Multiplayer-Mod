"""The Rust engine's functions each have a one- or two-line doc comment (tools/dev/rust_doc_lines.py)."""
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / 'tools/dev/rust_doc_lines.py'


class RustDocLinesTests(unittest.TestCase):
    def run_tool(self, *paths):
        return subprocess.run([sys.executable, '-B', str(TOOL), *map(str, paths)], capture_output=True, text=True)

    def test_engine_functions_have_short_docs(self):
        result = self.run_tool()
        self.assertEqual(result.returncode, 0, result.stdout)

    def test_missing_and_long_docs_are_found(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / 'sample.rs'
            path.write_text('/// One line.\nfn good() {}\n\nfn bare() {}\n\n/// a\n/// b\n/// c\n#[inline]\n'
                            'pub fn long() {}\n', encoding='utf-8')
            result = self.run_tool(path)
        self.assertEqual(result.returncode, 1)
        self.assertIn('fn bare: no doc line', result.stdout)
        self.assertIn('fn long: 3 doc lines', result.stdout)
        self.assertNotIn('fn good', result.stdout)


if __name__ == '__main__':
    unittest.main()
