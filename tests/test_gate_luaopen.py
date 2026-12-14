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
        names = re.findall(r"^\s*METHOD\(\s*(\w+)\s*\)", gate, re.MULTILINE)
        self.assertTrue(names, "no METHOD entries in the C gate")
        capacity = re.search(r"lua_CFunction callbacks\[(\d+)\];", gate)
        self.assertIsNotNone(capacity, "missing Lua callback array")
        self.assertEqual(len(names), int(capacity[1]), "resize the callback array when the method list changes")
        self.assertEqual(names, re.findall(r'c"(\w+)"', table))


if __name__ == "__main__":
    unittest.main()
