"""Merge artifacts: every MD script names each cue once; no Python module or class defines a name twice.

X4 keys cues by name within a script: a second cue of the same name (a merge that joined two copies of a block, as the
integration merge d5a48cb21 did with ElevShip / ElevUndock / Research / PlanWatch in tools/dev/native_gate_ui_replay.xml)
is not a second handler the author meant, and the copy that wins need not be the newer one."""
import ast
import re
import subprocess
import unittest
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CUE = re.compile(r'<cue\s+name="([^"]+)"')


def md_scripts():
    out = subprocess.run(['git', 'ls-files', '*.xml'], cwd=ROOT, capture_output=True, text=True, check=True).stdout
    for rel in out.splitlines():
        path = ROOT / rel
        if not path.is_file():
            continue
        text = path.read_text(encoding='utf-8', errors='replace')
        if '<mdscript' in text:
            yield rel, text


class MdCueNamesTests(unittest.TestCase):
    def test_every_md_script_names_each_cue_once(self):
        scripts = list(md_scripts())
        self.assertTrue(scripts)
        twice = {}
        for rel, text in scripts:
            text = re.sub(r'<!--.*?-->', '', text, flags=re.S)
            dups = sorted(n for n, c in Counter(CUE.findall(text)).items() if c > 1)
            if dups:
                twice[rel] = dups
        self.assertEqual(twice, {})

    def test_the_ui_replay_cues_keep_the_newer_copies(self):
        md = (ROOT / 'tools/dev/native_gate_ui_replay.xml').read_text(encoding='utf-8')
        ship = md[md.index('<cue name="ElevShip"'):]
        ship = ship[:ship.index('</cue>')]
        self.assertIn('@global.$X4LAN_ElevMade.{event.param3.$on}', ship)
        self.assertNotIn('$Ship.isdocked', ship)


class PythonDefsTests(unittest.TestCase):
    """The integration merge left five identical second copies (ChainPatternTests, HudTests.test_unstuck..., SessionTests.
    test_order_notes..., action_tests.SpeechLanguage, x4_rva_rewrite.code_at_spans): a second copy that differs would
    silently replace the first (a test class's tests then never run). Property setters (@x.setter) are not copies."""

    def test_no_module_or_class_defines_a_name_twice(self):
        out = subprocess.run(['git', 'ls-files', '*.py'], cwd=ROOT, capture_output=True, text=True, check=True).stdout
        twice = []

        def scan(rel, body, where):
            seen = set()
            for node in body:
                if not isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)):
                    continue
                setter = any(isinstance(d, ast.Attribute) and d.attr in ('setter', 'deleter') for d in node.decorator_list)
                if node.name in seen and not setter:
                    twice.append(f'{rel}:{node.lineno} {where}{node.name}')
                seen.add(node.name)
                if isinstance(node, ast.ClassDef):
                    scan(rel, node.body, node.name + '.')

        for rel in out.splitlines():
            path = ROOT / rel
            if not path.is_file():
                continue
            try:
                tree = ast.parse(path.read_text(encoding='utf-8'))
            except (SyntaxError, UnicodeDecodeError):
                continue
            scan(rel, tree.body, '')
        self.assertEqual(twice, [])


if __name__ == '__main__':
    unittest.main()
