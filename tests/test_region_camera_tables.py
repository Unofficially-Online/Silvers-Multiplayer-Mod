"""Compare the camera's field inventory with the C reference, including labels and order."""

import re
import unittest
from pathlib import Path


NATIVE = Path(__file__).resolve().parents[1] / "src/native"
CAMERA = Path("engine/determinism/attention/region_camera")
HEADER = NATIVE / CAMERA / "fields/addresses.h"
NEEDS = NATIVE / "rust" / CAMERA / "x4_needs.rs"
FACTS = NATIVE / "rust/x4/src/generated.rs"


def field_facts(names):
    """Resolve only the generated globals, sites, functions and integer RVAs named by these rows."""
    modules = {}
    values = {}
    declaration = re.compile(r"^( *)pub (mod|const) (\w+)\b")
    with FACTS.open(encoding="utf-8") as lines:
        for line in lines:
            item = declaration.match(line)
            if not item:
                continue
            indent = len(item[1])
            modules = {level: name for level, name in modules.items() if level < indent}
            if item[2] == "mod":
                modules[indent] = item[3]
                continue
            path = "::".join([*modules.values(), item[3]])
            if path in names:
                # The first argument of Site::new and Function::new is the reference build RVA.
                while ";" not in line:
                    line += next(lines)
                values[path] = int(re.search(r"0x[\da-fA-F_]+", line)[0], 16)
    return values


def reference_rows(header):
    """C concatenates adjacent string literals after removing the macro line continuations."""
    matches = re.findall(r'\bX\((\w+),\s*(0x[\da-f]+)u,\s*((?:"[^"]*"\s*)+)\)', header.replace("\\\n", ""))
    return [(key, int(rva, 16), "".join(re.findall(r'"([^"]*)"', text))) for key, rva, text in matches]


def rust_rows(source):
    """Read rows in their declared order without assuming how the formatter wrapped the arguments."""
    body = source.split("pub static FIELD_ADDRESSES:", 1)[1].split("]);", 1)[0]
    return re.findall(r'field\(\s*c"(\w+)",\s*data::([\w:]+)(?:\.rva)?,\s*c"([^"]*)",?\s*\)', body)


class RegionCameraTables(unittest.TestCase):
    def test_rows(self):
        """Changing the meaning of a valid named address must be detected even if all RVAs stay unique."""
        header = HEADER.read_text(encoding="utf-8")
        reference = reference_rows(header)
        defines = {name: int(value, 16) for name, value in re.findall(r"#define RCF_(\w+) (0x[\da-f]+)u", header)}
        self.assertEqual(len(reference), 74)
        self.assertEqual(len(defines), len(reference))
        self.assertEqual({name: rva for name, rva, _ in reference}, defines)
        self.assertEqual(len(set(defines.values())), len(reference))
        rows = rust_rows(NEEDS.read_text(encoding="utf-8"))
        names = {path for _, path, _ in rows}
        facts = field_facts(names)
        self.assertEqual(facts.keys(), names)
        self.assertEqual([(key, facts[path], what) for key, path, what in rows], reference)


if __name__ == "__main__":
    unittest.main()
