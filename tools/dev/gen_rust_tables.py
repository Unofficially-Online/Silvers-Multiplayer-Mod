"""Generate the Rust engine's immutable tables from the checked-in Windows headers.

Run without options to update all three tables, or with --check to report stale files.
No image, symbol data or image-based generators are needed.
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT / 'src/native/engine'
RUST = ROOT / 'src/native/rust/engine'
SOLVER = ENGINE / 'determinism/flight/solver_init_sites.h'
RECIPROCAL = ENGINE / 'determinism/float/exact_reciprocal_sites.h'
GUARD = ENGINE / 'presentation/ui/replay/ui_guard_table.h'


def guard_enums():
    """Read the guard's entry kinds, groups and refusal codes from their C declarations."""
    text = (GUARD.parent / 'ui_guard/types.h').read_text(encoding='utf-8')
    values = {}
    for body in re.findall(r'enum\s*\{([^{}]+)\};', text):
        value = 0
        for field in body.strip().rstrip(',').split(','):
            name, equal, number = field.strip().partition('=')
            if equal:
                value = int(number, 0)
            values[name.strip()] = value
            value += 1
    return values


def define(text, name):
    """Require the generator's unsigned decimal count."""
    match = re.search(rf'^#define {name} (\d+)u$', text, re.MULTILINE)
    if not match:
        raise ValueError(f'missing {name}')
    return int(match[1])


def rows(text, array, count, enums):
    """Parse the generators' one-line initializers, retaining nested arrays and C row order."""
    start = re.search(rf'\b{array}\[{count}\]\s*=\s*\{{\n', text)
    if not start or not text.rstrip().endswith('};'):
        raise ValueError(f'missing or incomplete {array}')
    body = text[start.end():].rstrip()[:-2]

    def literal(match):
        token = match[0]
        if token.startswith('"'):
            return token
        if token.startswith('UIGUARD_'):
            if token not in enums:
                raise ValueError(f'unknown guard constant {token}')
            return str(enums[token])
        return str(int(token.rstrip('uUL'), 0))

    result = []
    for line in body.strip().splitlines():
        line = line.strip()
        if not line.startswith('{') or not line.endswith('},'):
            raise ValueError(f'bad {array} initializer {line!r}')
        # Only the generators' strings, enum names and integer literals differ from JSON arrays.
        data = re.sub(r'"[A-Za-z0-9_]+"|UIGUARD_\w+|(?:0x[0-9a-f]+|\d+)(?:ULL|u)?', literal, line[:-1])
        result.append(json.loads(data.replace('{', '[').replace('}', ']')))
    if len(result) != define(text, count):
        raise ValueError(f'{array} has {len(result)} rows but {count} is {define(text, count)}')
    return result


def pin(sha):
    """Keep all 64 hex digits as a NUL-terminated string, including leading zeroes."""
    if not re.fullmatch('[0-9a-f]{64}', sha):
        raise ValueError('bad SHA-256 pin')
    return f'CText::of(c"{sha}")'


def solver_row(row):
    call, alloc, ctor, size, window, wsize, cat, sha = row
    return [
        f'        call: {call:#x}, alloc: {alloc:#x}, ctor: {ctor:#x}, size: {size:#x},',
        f'        window: {window:#x}, wsize: {wsize}, cat: {cat},',
        f'        sha: {pin(sha)},',
    ]


def window_row(row):
    rva, length, count, digest, instructions = row
    if count != len(instructions) or not 1 <= count <= 4:
        raise ValueError(f'bad instruction count at {rva:#x}')
    fields = [f'        rva: {rva:#x}, length: {length}, count: {count}, digest: 0x{digest:016x},',
              '        insn: [']
    for offset, size, kind, rip in instructions:
        fields.append(f'            Instruction {{ offset: {offset}, length: {size}, kind: {kind}, rip: {rip} }},')
    fields += ['            Instruction::EMPTY,'] * (4 - count)
    return fields + ['        ],']


def byte_array(values, size):
    """C implicitly zeroes the unused end of a fixed array."""
    if not 1 <= len(values) <= size:
        raise ValueError(f'bad array of {size} bytes')
    return '[' + ', '.join(f'0x{v:02x}' if v else '0' for v in values + [0] * (size - len(values))) + ']'


def guard_row(row):
    (name, rva, kind, group, covered, ret, size, strings, checkonly, prefix, tail, code, rip, jcc_at,
     jcc_len, jcc_target, length, sha) = row
    if not re.fullmatch('[A-Za-z0-9_]+', name):
        raise ValueError(f'bad guard name {name!r}')
    return [
        f'        name: CText::of(c"{name}"), rva: {rva:#x},',
        f'        kind: {kind}, group: {group}, covered: {covered}, ret: {ret},',
        f'        size: {size}, strings: {strings}, checkonly: {checkonly}, prefix: {prefix}, tail: {tail:#x},',
        f'        bytes: {byte_array(code, 16)},',
        f'        rip: {byte_array(rip, 2)}, jcc_at: {jcc_at}, jcc_len: {jcc_len}, jcc_target: {jcc_target:#x},',
        f'        pin: {length:#x}, sha: {pin(sha)},',
    ]


TABLES = {
    SOLVER: ('sinit_sites', 'SINIT_SITES', 'Site', 'SITES', solver_row),
    RECIPROCAL: ('xrcp_windows', 'XRCP_WINDOWS', 'Window', 'WINDOWS', window_row),
    GUARD: ('uiguard_table', 'UIGUARD_ENTRIES', 'Entry', 'ENTRIES', guard_row),
}


def render(header, text):
    """Render one named table. The row types and their field documentation live in mod.rs."""
    array, count, record, name, format_row = TABLES[header]
    data = rows(text, array, count, guard_enums() if header == GUARD else {})
    source = header.relative_to(ROOT).as_posix()
    out = [f'//! generated by tools/dev/gen_rust_tables.py from {source}; do not edit',
           'use super::{Instruction, Window};' if header == RECIPROCAL else f'use super::{record};']
    if header != RECIPROCAL:
        out.append('use x4::state::CText;')
    else:
        out += ['', '/// Number of reciprocal instructions rewritten across these windows.',
                f'pub const REWRITTEN: u32 = {define(text, "XRCP_REWRITTEN")};']
    out += ['', f'/// Rows of C\'s {array} in the original index order.',
            '#[rustfmt::skip]', f'pub static {name}: &[{record}] = &[']
    for row in data:
        out += [f'    {record} {{', *format_row(row), '    },']
    return '\n'.join(out + ['];', ''])


def sync(header, *, check=False):
    """Sync only this committed header. A custom output path is never an input."""
    header = header.resolve()
    target = RUST / header.relative_to(ENGINE).with_suffix('') / 'table.rs'
    expected = render(header, header.read_text(encoding='utf-8'))
    if target.is_file() and target.read_text(encoding='utf-8') == expected:
        return True
    if check:
        print(f'{target.relative_to(RUST)} is stale. Run tools/dev/gen_rust_tables.py', file=sys.stderr)
        return False
    target.parent.mkdir(parents=True, exist_ok=True)
    target.write_text(expected, encoding='utf-8', newline='\n')
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true', help='fail on missing or stale Rust tables')
    args = parser.parse_args(argv)
    results = [sync(header, check=args.check) for header in TABLES]
    return 0 if all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
