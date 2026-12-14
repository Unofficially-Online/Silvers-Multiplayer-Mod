"""Compare the camera's instruction templates independently of its write and ownership code."""

from pathlib import Path
import re
import unittest


NATIVE = Path(__file__).resolve().parents[1] / "src" / "native"
MODULE = Path("engine/determinism/attention/region_camera")
CAMERA = NATIVE / MODULE
WRITER = NATIVE / "rust" / MODULE / "install/jump_thunks_write.rs"

# C header, C function stem, Rust templates, installed size (including the variable addresses).
RECIPES = (
    ("near", "jump", "MINING", 74),
    ("mining_speed", "hw_speed", "SPEED", 62),
    ("mining_speed", "hw_wobble", "WOBBLE", 55),
    ("mining_speed", "hw_bump", "BUMP", 59),
    ("region_sim", "rsim_zone", "SECTOR", 112),
    ("region_sim", "rsim_kept", "KEPT", 85),
)


def c_recipe(header, name):
    """Extract one reference recipe, including the branch fields for a relative jump."""
    text = (CAMERA / f"{header}.h").read_text(encoding="utf-8")
    return text.split(f"static unsigned rc_{name}_stub_bytes(", 1)[1].split("\n}", 1)[0]


def octets(source, pattern):
    """Read the literal bytes without treating instruction comments as data."""
    match = re.search(pattern, source, re.DOTALL)
    if match is None:
        raise AssertionError(f"missing instruction template {pattern}")
    literals = re.sub(r"/\*.*?\*/|//[^\n]*", "", match[1], flags=re.DOTALL)
    return bytes(int(token.strip(), 0) for token in literals.split(",") if token.strip())


class RegionCameraThunks(unittest.TestCase):
    def test_instruction_templates(self):
        """Building and checking a stub with the same wrong opcode must still fail this comparison."""
        rust = WRITER.read_text(encoding="utf-8")
        for header, name, template, size in RECIPES:
            with self.subTest(template=template):
                relative = header == "region_sim"
                length = 8 if relative else 16  # hook address and, for absolute jumps, resume address
                body = c_recipe(header, name)
                for part in ("head", "after" if relative else "tail"):
                    expected = octets(body, rf"\b{part}\[\]\s*=\s*\{{(.*?)\}};")
                    key = f"{template}_{part.upper()}"
                    actual = octets(rust, rf"const {key}:\s*\[u8;\s*\d+\]\s*=\s*\[(.*?)\];")
                    self.assertEqual(actual, expected)
                    length += len(actual)
                self.assertEqual(length, size)

    def test_zone_branch_fields(self):
        """The found, untested, walk, keep and skip destinations can repeat in a single suffix."""
        rust = WRITER.read_text(encoding="utf-8")
        for name, writer in (("rsim_zone", "sector"), ("rsim_kept", "kept")):
            with self.subTest(writer=writer):
                body = c_recipe("region_sim", name)
                fields = re.findall(r"\bbase\s*\+\s*(\d+)", body)
                targets = re.findall(r"\bRCF_ZONE_(?:SECTOR|REMOVED)_(\w+)", body)
                self.assertEqual(len(fields), 4)
                self.assertEqual(len(targets), 4)
                expected = [(offset, label.lower()) for offset, label in zip(fields, targets)]
                build = rust.split(f"pub fn {writer}(", 1)[1].split("\n}", 1)[0]
                actual = re.findall(r"\((\d+),\s*(\w+)\)", build)
                self.assertEqual(actual, expected)


if __name__ == "__main__":
    unittest.main()
