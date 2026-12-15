"""Boot pins: every X4 function a Rust module checks with x4::pin_ok must carry its pin (size and digest).

A fact without a pinned size makes pin_ok false on every image, and the module refuses the session at boot
('<module> refused why=pins'). The native tests never boot X4, so this check stands in for that refusal in the gate:
it reads the generated fact tables and every fact borrowed in a Rust engine file that calls pin_ok.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUST = ROOT / 'src' / 'native' / 'rust'
GENERATED = RUST / 'x4' / 'src' / 'generated.rs'
MODULES = RUST / 'modules.txt'
BUILD_TABLE = ROOT / 'src' / 'native' / 'engine' / 'x4' / 'build_table.h'

MOD_OPEN = re.compile(r'^\s*pub mod (\w+)\s*\{')
CONST = re.compile(r'pub const (\w+): Function =\s*Function::new\((0x[0-9a-fA-F]+), (0x[0-9a-fA-F]+), c"([0-9a-f]*)"',
                   re.S)
# Facts that reach pin_ok: `pin_ok(&a::b::NAME)`, and the items of a list a loop hands to pin_ok
# (`for pin in [&a::NAME, ...] { if !pin_ok(pin)`, or the same over a `const LIST: [&Function; N] = [...]`).
BORROW = re.compile(r'&\s*((?:\w+::)+)([A-Z][A-Z0-9_]*)\b(?!\s*[.(:])')
DIRECT = re.compile(r'pin_ok\(\s*(&\s*(?:\w+::)+[A-Z][A-Z0-9_]*)\s*\)')
LOOP = re.compile(r'for\s+(\w+)\s+in\s+&?\s*(\[[^\]]*\]|[A-Z][A-Z0-9_]*)(?:\.iter\(\))?\s*\{', re.S)
LOOP_BODY = 600


def generated_facts(text):
    """{(module path tuple, NAME): (size, sha)} from generated.rs, module paths from the nested 'pub mod' blocks."""
    facts = {}
    stack = []  # (name, brace depth at its opening)
    depth = 0
    pos = 0
    lines = text.splitlines(keepends=True)
    offsets = []
    for line in lines:
        offsets.append(pos)
        pos += len(line)
    path_at = []  # module path at each line start
    for line in lines:
        path_at.append(tuple(n for n, _ in stack))
        m = MOD_OPEN.match(line)
        if m:
            stack.append((m.group(1), depth))
        depth += line.count('{') - line.count('}')
        while stack and depth <= stack[-1][1]:
            stack.pop()
    import bisect
    for m in CONST.finditer(text):
        i = bisect.bisect_right(offsets, m.start()) - 1
        facts[(path_at[i], m.group(1))] = (int(m.group(3), 16), m.group(4))
    return facts


def pinned_borrows(text):
    """(offset, borrow text) of every fact that reaches pin_ok in one file."""
    for m in DIRECT.finditer(text):
        yield m.start(1), m.group(1)
    for m in LOOP.finditer(text):
        var, items = m.group(1), m.group(2)
        body = text[m.end():m.end() + LOOP_BODY]
        if not re.search(r'pin_ok\(\s*\*?%s\s*\)' % re.escape(var), body):
            continue
        start = m.start(2)
        if not items.startswith('['):
            c = re.search(r'const\s+%s\s*:[^=]*=\s*(\[[^\]]*\])' % re.escape(items), text)
            if not c:
                continue
            items, start = c.group(1), c.start(1)
        for b in BORROW.finditer(items):
            yield start + b.start(), b.group(0)


def pin_references():
    for f in sorted((RUST / 'engine').rglob('*.rs')):
        text = f.read_text(encoding='utf8', errors='replace')
        if 'pin_ok' not in text:
            continue
        for at, borrow in pinned_borrows(text):
            m = BORROW.match(borrow)
            path = tuple(p for p in m.group(1).split('::') if p and p not in ('x4', 'crate', 'super', 'self'))
            yield f.relative_to(ROOT).as_posix(), text.count('\n', 0, at) + 1, path, m.group(2)


def rust_modules():
    mods = {}
    for line in MODULES.read_text(encoding='utf8').splitlines():
        parts = line.split('#')[0].split()
        if len(parts) == 2:
            mods[parts[0]] = parts[1]
    return mods


def module_of(where, mods):
    rel = where.split('src/native/rust/engine/', 1)[1]
    return max((m for m in mods if rel.startswith(m + '/')), key=len, default=None)


class BootPins(unittest.TestCase):
    def test_every_pin_ok_fact_is_pinned(self):
        facts = generated_facts(GENERATED.read_text(encoding='utf8'))
        self.assertGreater(len(facts), 1000, 'generated.rs facts not parsed')
        checked, bad = 0, []
        for where, line, path, name in pin_references():
            hits = [v for (mp, n), v in facts.items() if n == name and mp[-len(path):] == path]
            if not hits:
                continue  # a module's own local fact, not a generated one
            checked += 1
            for size, sha in hits:
                if size == 0 or len(sha) != 64:
                    bad.append('%s:%d %s::%s size=%#x sha=%r' % (where, line, '::'.join(path), name, size, sha[:16]))
        self.assertGreater(checked, 50, 'too few pin_ok references resolved: the pattern no longer matches the code')
        self.assertEqual(bad, [], 'pin_ok on facts without a pin (the module refuses every session at boot):\n'
                         + '\n'.join(bad))

    def test_every_rust_pin_has_a_hotfix_row(self):
        # The DLL finds a 9.00 pin on the hotfix image through build_table.h's row of that digest: a pin a module of
        # the release list builds from Rust, without a row, fails on the hotfix only (9.00 boots, the players' build
        # refuses).
        facts = generated_facts(GENERATED.read_text(encoding='utf8'))
        table = BUILD_TABLE.read_text(encoding='utf8')
        mods = rust_modules()
        missing = set()
        for where, line, path, name in pin_references():
            module = module_of(where, mods)
            if mods.get(module) != 'rust':
                continue
            for (mp, n), (size, sha) in facts.items():
                if n == name and mp[-len(path):] == path and sha and sha not in table:
                    missing.add('%s %s::%s (%s:%d)' % (module, '::'.join(path), name, where, line))
        self.assertEqual(sorted(missing), [], 'Rust-checked pins without a hotfix row in build_table.h (refused on '
                         'the hotfix at boot):\n' + '\n'.join(sorted(missing)))


if __name__ == '__main__':
    unittest.main()
