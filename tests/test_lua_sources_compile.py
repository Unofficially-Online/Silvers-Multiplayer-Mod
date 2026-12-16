"""Every Lua file of the repository compiles under LuaJIT 2.1 (X4's Lua): a merge that leaves a block unclosed (15 Dec:
the slice-1 merge put a block inside ticklog.unwind's unclosed 'if' in tools/dev/native_gate_probe.lua, and every
run that stages the probe refused before X4 started) fails here instead of in a live run. Compile only, nothing runs.
Data files that are one table literal ('{' first) compile as 'return <file>'."""
import re
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
try:
    from lupa.luajit21 import LuaRuntime
except ImportError:   # pragma: no cover - the suite's machines have lupa
    LuaRuntime = None


def lua_files():
    skip = {'.git', '.local', 'node_modules', 'target'}
    return sorted(p for p in ROOT.rglob('*.lua') if not skip.intersection(p.relative_to(ROOT).parts))


@unittest.skipIf(LuaRuntime is None, 'lupa (LuaJIT) is not installed')
class LuaSourcesCompile(unittest.TestCase):
    def setUp(self):
        self.compile = LuaRuntime().eval(
            'function(s, n) local f, e = loadstring(s, n) if f then return "ok" end return e end')

    def test_the_probe_compiles(self):
        probe = ROOT / 'tools/dev/native_gate_probe.lua'
        self.assertEqual(self.compile(probe.read_text(encoding='utf-8'), '@native_gate_probe.lua'), 'ok')

    def test_every_lua_file_compiles(self):
        files = lua_files()
        self.assertGreater(len(files), 10)
        bad = []
        for path in files:
            text = path.read_text(encoding='utf-8', errors='replace')
            if text.lstrip('﻿ \t\r\n').startswith('{'):
                text = 'return ' + text
            result = self.compile(text, '@' + path.relative_to(ROOT).as_posix())
            if result != 'ok':
                bad.append(result)
        self.assertEqual(bad, [])


def comment_free(text):
    return re.sub(r'--[^\n]*', '', text)


class LuaKFieldsDefined(unittest.TestCase):
    """Every K.<NAME> a Lua file reads is defined somewhere: an assignment (K.A=..., K.A,K.B=...), function K.A, a field
    of a K={...} constructor, or a field of the X4LAN_* global table a K aliases (X4LAN_UI_BUILD_CORE.PLAN_SETTLE_OFF=).
    15 Dec: the train-15 merge kept S.wrap_spread's K.SPREAD read and dropped its definition (and the spread units'
    functions): every two-client session ended at tick 0 with a Lua error, which no compile check sees."""

    def test_every_k_field_read_is_defined(self):
        texts = {p: comment_free(p.read_text(encoding='utf-8', errors='replace')) for p in lua_files()}
        defined, used = set(), {}
        for path, text in texts.items():
            for m in re.finditer(r'((?:\bK\.\w+\s*,\s*)*\bK\.\w+)\s*=(?!=)', text):
                defined.update(re.findall(r'K\.(\w+)', m.group(1)))
            defined.update(re.findall(r'function\s+K\.(\w+)', text))
            defined.update(re.findall(r'\bX4LAN_\w+\.(\w+)\s*=(?!=)', text))
            for m in re.finditer(r'\bK\s*=\s*\{', text):   # a K={...} constructor: its top-level fields
                depth, i, start = 0, m.end() - 1, m.end()
                while i < len(text):
                    depth += {'{': 1, '}': -1}.get(text[i], 0)
                    if depth == 0:
                        break
                    i += 1
                body = text[start:i]
                flat = re.sub(r'\{[^{}]*\}', '', re.sub(r'\{[^{}]*\}', '', body))
                defined.update(re.findall(r'(?:^|[,{\s])(\w+)\s*=(?!=)', flat))
            for name in re.findall(r'\bK\.(\w+)', text):
                used.setdefault(name, set()).add(path.relative_to(ROOT).as_posix())
        missing = {name: sorted(files) for name, files in used.items() if name not in defined}
        self.assertEqual(missing, {})


if __name__ == '__main__':
    sys.exit(unittest.main())
