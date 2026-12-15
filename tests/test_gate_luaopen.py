"""The probe sees the same Lua methods in the same order in both gate builds."""

from pathlib import Path
import re
import unittest


NATIVE = Path(__file__).resolve().parents[1] / "src" / "native"
CORE = NATIVE / "engine" / "core"
RUST = NATIVE / "rust" / "engine" / "core" / "gate"


class GateLuaOpen(unittest.TestCase):
    def test_methods_match_in_order(self):
        """Each C closure must keep the corresponding Rust field name, including after additions."""
        gate = (CORE / "gate.c").read_text(encoding="utf-8")
        part = CORE / "gate" / "luaopen.h"
        if part.exists() and '#include "core/gate/luaopen.h"' in gate:
            gate = gate.replace('#include "core/gate/luaopen.h"', part.read_text(encoding="utf-8"))
        table = (RUST / "luaopen" / "methods.rs").read_text(encoding="utf-8")
        listed = (CORE / "gate" / "methods.h").read_text(encoding="utf-8")
        self.assertIn("lua_CFunction callbacks[GATE_METHOD_COUNT];", gate, "missing Lua callback array")
        self.assertEqual(gate.count('#include "core/gate/methods.h"'), 2, "the count, then the list")
        names = re.findall(r"^\s*METHOD\(\s*(\w+)\s*\)", listed, re.MULTILINE)
        self.assertTrue(names, "no METHOD entries in core/gate/methods.h")
        capacity = re.search(r"#define GATE_METHOD_COUNT (\d+)", listed)
        self.assertIsNotNone(capacity, "missing GATE_METHOD_COUNT")
        self.assertEqual(len(names), int(capacity[1]), "run tools/dev/rust_shell.py --write")
        self.assertEqual(names, re.findall(r'c"(\w+)"', table), "run tools/dev/rust_shell.py --write")
        self.assertNotIn("METHOD(sha256);", gate, "the list lives in core/gate/methods.h only")


if __name__ == "__main__":
    unittest.main()
