"""The X4 facts: src/native/engine/x4/data/*.facts -> the C header and the Rust bindings of the x4 library.

    python tools/dev/x4_facts.py                       write src/native/engine/x4/generated/facts.h and (once
                                                       crate exists) src/native/rust/x4/src/generated.rs
    python tools/dev/x4_facts.py --check               exit 1 when a generated file is stale or the data is wrong
    python tools/dev/x4_facts.py --image <9.00 X4.exe> also derive the pin sizes and SHA-256 from the image into
                                                       x4/data/derived.tsv and check every value

The data format is in src/native/engine/x4/data/README.md. Values are X4 9.00 RVAs. Without --image the generator reads
the pins' sizes and hashes from derived.tsv, so no build needs X4.exe. The running build's addresses come from
x4/builds.h; derived.tsv also lists each fact's address in every later build of the build table
(x4/build_table.h, written and proven by tools/dev/x4_build_table.py), and the check fails for an RVA the table
does not map.

Nothing is emitted that costs code or data when unused: constants are #defines, objects are static const (a
compiler drops an unreferenced one), accessors are static inline. So adding facts never changes the gate DLL.
"""
import argparse
import bisect
import hashlib
import re
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
# The library's folder: src/native/engine/x4 in the folder tree, src/native/x4 before it.
LIBRARY = next((p for p in (ROOT / 'src/native/engine/x4', ROOT / 'src/native/x4') if (p / 'data').is_dir()),
               ROOT / 'src/native/x4')
DATA = LIBRARY / 'data'
DERIVED = DATA / 'derived.tsv'
C_OUT = LIBRARY / 'generated/facts.h'
RUST_OUT = ROOT / 'src/native/rust/x4/src/generated.rs'
RUST_CRATE = ROOT / 'src/native/rust/x4/Cargo.toml'
BUILD_TABLE = next((p for p in (ROOT / 'src/native/engine/x4/build_table.h',
                                ROOT / 'src/native/engine/lockstep_build_table.h') if p.exists()),
                   ROOT / 'src/native/engine/lockstep_build_table.h')

SCALARS = {'u8': ('uint8_t', 'u8'), 'i8': ('int8_t', 'i8'), 'u16': ('uint16_t', 'u16'), 'i16': ('int16_t', 'i16'),
           'u32': ('uint32_t', 'u32'), 'i32': ('int32_t', 'i32'), 'u64': ('uint64_t', 'u64'),
           'i64': ('int64_t', 'i64'), 'f32': ('float', 'f32'), 'f64': ('double', 'f64'), 'bool': ('uint8_t', 'bool')}
OPAQUE = {'address', 'vtable'}
FACT_KINDS = {'field', 'slot', 'function', 'pin', 'site', 'sites', 'global', 'rva', 'const', 'table'}
SITE_KEYS = {'in', 'bytes', 'kind', 'modrm', 'target'}
KEYS = {'class': {'base', 'id'}, 'area': set(), 'field': {'type', 'getter'}, 'slot': set(), 'function': {'pin', 'end'},
        'pin': {'len', 'in'}, 'site': SITE_KEYS, 'sites': SITE_KEYS, 'site_row': SITE_KEYS, 'global': set(),
        'rva': set(), 'const': {'type', 'at'}, 'table': {'type', 'fields'}}
# status=audited|verified|evidenced|proposed (tools/dev/x4_verify.py): an inventory fact whose meaning a name audit
# judged RIGHT; one whose existence a machine check of X4 confirmed (the offset is touched on that class, a function
# starts there, ...: not what the name claims); one a sampled hand part's evidence names; one only proposed by the
# folders. The hand-written files' facts are a person's and carry none. The generated comment opens with the
# standing: audited, checked, evidenced or unverified.
STATUSES = ('audited', 'verified', 'evidenced', 'proposed')
MARKS = {'audited': 'audited', 'verified': 'checked', 'evidenced': 'evidenced', 'proposed': 'unverified'}
for _kind in FACT_KINDS:
    KEYS[_kind] = KEYS[_kind] | {'status'}
# What X4's instruction at a site is (x4_patch_site installs by it): a load mov r64,[rip+d32] of the global `target`,
# a rel32 call of the function `target`, a call through a vtable slot (its bytes are `bytes`), or anything else.
SITE_KINDS = {'other': 'X4_SITE_OTHER', 'load': 'X4_SITE_LOAD', 'call': 'X4_SITE_CALL',
              'call_through': 'X4_SITE_CALL_THROUGH', 'jump': 'X4_SITE_JUMP', 'entry': 'X4_SITE_ENTRY',
              'slot': 'X4_SITE_SLOT', 'data': 'X4_SITE_DATA', 'branch': 'X4_SITE_BRANCH',
              'rip_ref': 'X4_SITE_RIP_REF'}
COLUMN_KINDS = {'rva': ('u', 'u32'), 'byte': ('', 'u8'), 'u32': ('u', 'u32'), 'int': ('', 'i32')}
NAME = re.compile(r'[a-z][a-z0-9_]*\Z')


class DataError(Exception):
    pass


class Fact:
    def __init__(self, kind, name, value, text, attrs, desc, where):
        self.kind, self.name, self.value, self.text, self.attrs, self.desc, self.where = \
            kind, name, value, text, attrs, desc, where
        self.rows = []
        self.section = None


class Section:
    def __init__(self, kind, name, attrs, desc, where):
        self.kind, self.name, self.attrs, self.desc, self.where = kind, name, attrs, desc, where
        self.facts = []

    def find(self, kind, name):
        return next((f for f in self.facts if f.kind == kind and f.name == name), None)


# Float constants: given by their bits (exact), emitted as a hex float in C and from_bits in Rust.
FLOATS = {'f32': 32, 'f64': 64}


def c_float(f):
    """The C literal of a float const: a hex float with the same bits (f32: suffix f), and its decimal in a comment."""
    import struct as _struct
    if f.attrs['type'] == 'f32':
        x = _struct.unpack('<f', f.value.to_bytes(4, 'little'))[0]
        return f'{float.hex(x)}f'
    x = _struct.unpack('<d', f.value.to_bytes(8, 'little'))[0]
    return float.hex(x)


def number(text, where):
    try:
        return int(text, 0) if re.match(r'-?0[xX]', text) else int(text)
    except ValueError:
        raise DataError(f'{where}: not a number: {text}') from None


def data_files():
    """The data files: data/*.facts, then data/inventory/*.facts (the facts the reshape's inventory named; a
    section there continues the section of that name in data/)."""
    return sorted(DATA.glob('*.facts')) + sorted((DATA / 'inventory').glob('*.facts'))


def merged(sections):
    """One section per name: a later section of the same name continues the first (its keys must agree)."""
    out, first = [], {}
    for s in sections:
        if s.name not in first:
            first[s.name] = s
            out.append(s)
            continue
        head = first[s.name]
        clash = {k: v for k, v in s.attrs.items() if head.attrs.get(k, v) != v}
        if s.kind != head.kind or clash:
            raise DataError(f'{s.where}: {s.kind} {s.name} again, unlike {head.where}')
        for k, v in s.attrs.items():
            head.attrs.setdefault(k, v)
        for f in s.facts:
            f.section = head
            head.facts.append(f)
    return out


def parse(paths):
    """Sections of every data file, in file order."""
    sections = []
    for path in paths:
        current, last = None, None
        for i, raw in enumerate(path.read_text(encoding='utf-8').split('\n'), 1):
            where = f'{path.name}:{i}'
            if not raw.strip() or raw.lstrip().startswith('#'):
                continue
            body, _, desc = raw.partition(' -- ')
            desc = desc.strip()
            if body.rstrip().endswith(' --'):
                body = body.rstrip()[:-3]
            if raw[:1].isspace():
                if last is None or last.kind not in ('table', 'sites'):
                    raise DataError(f'{where}: an indented line belongs to a table or a site list')
                tokens = body.split()
                if last.kind == 'sites':   # rva key=value ...
                    last.rows.append(([number(tokens[0], where)], keyvals(tokens[1:], 'site_row', where), desc, where))
                else:
                    last.rows.append(([number(t, where) for t in tokens], tokens, desc, where))
                continue
            tokens = body.split()
            kind = tokens[0]
            if kind in ('class', 'area'):
                if len(tokens) < 2:
                    raise DataError(f'{where}: {kind} without a name')
                attrs = keyvals(tokens[2:], kind, where)
                current = Section(kind, tokens[1], attrs, desc, where)
                sections.append(current)
                last = None
                continue
            if kind not in FACT_KINDS:
                raise DataError(f'{where}: unknown kind {kind}')
            if current is None:
                raise DataError(f'{where}: a fact before the first class or area')
            if len(tokens) < 2:
                raise DataError(f'{where}: {kind} without a name')
            name = tokens[1]
            rest = tokens[2:]
            value, text = None, None
            if kind not in ('table', 'sites'):
                if not rest or '=' in rest[0]:
                    raise DataError(f'{where}: {kind} {name} without a value')
                text = rest[0]
                value = number(text, where)
                rest = rest[1:]
            fact = Fact(kind, name, value, text, keyvals(rest, kind, where), desc, where)
            fact.section = current
            current.facts.append(fact)
            last = fact
    return merged(sections)


def keyvals(tokens, kind, where):
    out = {}
    for t in tokens:
        key, eq, value = t.partition('=')
        if not eq:
            raise DataError(f'{where}: expected key=value, got {t}')
        if key not in KEYS[kind]:
            raise DataError(f'{where}: {kind} has no key {key} (keys: {", ".join(sorted(KEYS[kind])) or "none"})')
        out[key] = value
    return out


# Files whose every name must be finished (unfinished_name): the facts the ports asked for. Older files hold
# unfinished names until renamed; tests/test_x4_facts.py keeps their count from rising.
STRICT_FILES = {'port.facts'}


def unfinished_name(s, f):
    """Why a fact's name is unfinished, or None. Name audits failed these shapes: the value or an address as the
    last word (set_attention_3d5660, size_940: two facts told apart by a number), a last word of hex digits
    (construct_6a), the class's word again at the start (constants.constant_pi) or twice in a row."""
    words = f.name.split('_')
    last = words[-1]
    if f.kind != 'slot' and isinstance(f.value, int) and f.value >= 0 and last == f'{f.value:x}':
        return 'its value as the last word'
    if len(last) >= 2 and re.fullmatch(r'[0-9a-f]+', last) and re.search(r'[0-9]', last) and re.search('[a-f]', last):
        return 'a hex number as the last word'
    if words[0].rstrip('s') == s.name.split('_')[-1].rstrip('s'):
        return 'the class word again'
    if any(a.rstrip('s') == b.rstrip('s') for a, b in zip(words, words[1:])):
        return 'a word twice'
    return None


def validate(sections):
    """Names, references and C identifiers: every problem, then DataError."""
    problems = []
    names = {}
    classes = {s.name: s for s in sections if s.kind == 'class'}
    for s in sections:
        if not NAME.match(s.name):
            problems.append(f'{s.where}: name {s.name} is not lower_snake_case')
        if s.name in names:
            problems.append(f'{s.where}: {s.name} again (first {names[s.name].where})')
        names[s.name] = s
        base = s.attrs.get('base')
        if base and base not in classes:
            problems.append(f'{s.where}: base {base} is no class')
        if 'id' in s.attrs:
            number(s.attrs['id'], s.where)
        seen = {}
        for f in s.facts:
            if not NAME.match(f.name):
                problems.append(f'{f.where}: name {f.name} is not lower_snake_case')
            for group in name_groups(f.kind):
                if (group, f.name) in seen:
                    problems.append(f'{f.where}: {f.name} again in {s.name} (first {seen[group, f.name].where})')
                seen[group, f.name] = f
            why = unfinished_name(s, f)
            if why and f.where.split(':')[0] in STRICT_FILES:
                problems.append(f'{f.where}: {f.name}: {why} (name what X4 stores or does there)')
            if f.attrs.get('status', 'verified') not in STATUSES:
                problems.append(f'{f.where}: status is audited, verified, evidenced or proposed')
            if f.kind == 'field' and f.value < 0 and 'type' in f.attrs:
                problems.append(f'{f.where}: a negative offset (a Linux TLS word) takes no type')
            if f.kind == 'field':
                t = f.attrs.get('type')
                if t is not None and t not in SCALARS and t not in OPAQUE and t not in classes:
                    problems.append(f'{f.where}: field type {t} is no scalar, address, vtable or class')
            if f.kind == 'function':
                for key in ('pin', 'end'):
                    if key in f.attrs:
                        number(f.attrs[key], f.where)
                if 'end' in f.attrs and number(f.attrs['end'], f.where) <= f.value:
                    problems.append(f'{f.where}: end before the start')
            if f.kind in ('function', 'pin', 'site', 'global', 'rva') and not 0 <= f.value < 1 << 32:
                problems.append(f'{f.where}: {f.value:#x} is no 9.00 RVA')
            if f.kind in ('site', 'pin'):
                problems += check_site(sections, s, f.attrs, f.where)
            if f.kind == 'pin' and 'len' not in f.attrs:
                problems.append(f'{f.where}: a pin needs len=')
            if f.kind == 'sites':   # the list's keys hold for every row; a row's keys win
                for _v, attrs, _d, where in f.rows:
                    problems += check_site(sections, s, {**f.attrs, **attrs}, where)
                if not f.rows:
                    problems.append(f'{f.where}: a site list without rows')
            if f.kind == 'const' and f.attrs.get('type', 'unsigned') not in ('unsigned', 'int') + tuple(FLOATS):
                problems.append(f'{f.where}: const type is unsigned, int, f32 or f64')
            if f.kind == 'const' and f.attrs.get('type') in FLOATS and not 0 <= f.value < 1 << FLOATS[f.attrs['type']]:
                problems.append(f'{f.where}: a float const is given by its bits: 0x{"0" * 8} (f32) or 16 digits (f64)')
            if 'at' in f.attrs and f.attrs.get('type') not in FLOATS:
                problems.append(f'{f.where}: at= (where X4 keeps the constant) is for float consts')
            if f.kind == 'const' and f.value < 0 and f.attrs.get('type') != 'int':
                problems.append(f'{f.where}: a negative const needs type=int')
            if f.kind == 'table':
                cols = table_columns(f)
                if 'type' not in f.attrs or not cols:
                    problems.append(f'{f.where}: a table needs type= and fields=')
                for values, _t, _d, where in f.rows:
                    if len(values) != len(cols):
                        problems.append(f'{where}: {len(values)} values, {len(cols)} fields')
                if not f.rows:
                    problems.append(f'{f.where}: a table without rows')
    idents = {}
    for s in sections:
        for ident in identifiers(s):
            if ident[0] in idents:
                problems.append(f'{ident[1]}: C name {ident[0]} also made at {idents[ident[0]]}')
            idents[ident[0]] = ident[1]
    if problems:
        raise DataError('\n'.join(problems))
    return classes


def resolve(sections, s, ref, kinds):
    """The fact a reference names: `name` in section s, or `section.name`; None when there is none."""
    owner, dot, name = ref.rpartition('.')
    where = next((x for x in sections if x.name == owner), None) if dot else s
    if where is None:
        return None
    return next((f for f in where.facts if f.name == name and f.kind in kinds), None)


def target_of(sections, s, attrs):
    """A site's target as a number: written as one, or the RVA of the function, global or rva it names."""
    t = attrs.get('target')
    if t is None:
        return 0
    if re.fullmatch(r'0x[0-9a-fA-F]+|\d+', t):
        return int(t, 0)
    f = resolve(sections, s, t, ('function', 'global', 'rva'))
    return f.value if f else None


def check_site(sections, s, attrs, where):
    problems = []
    if 'in' in attrs and not resolve(sections, s, attrs['in'], ('function',)):
        problems.append(f'{where}: in={attrs["in"]}: no such function')
    if 'bytes' in attrs and not re.fullmatch(r'(?:[0-9a-f]{2})+', attrs['bytes']):
        problems.append(f'{where}: bytes= is lowercase hex, two digits a byte')
    if attrs.get('kind', 'other') not in SITE_KINDS:
        problems.append(f'{where}: site kind is one of {", ".join(SITE_KINDS)}')
    if 'target' in attrs and target_of(sections, s, attrs) is None:
        problems.append(f'{where}: target={attrs["target"]}: no such function, global or rva')
    if attrs.get('kind') == 'load' and 'modrm' not in attrs:
        problems.append(f'{where}: a load site needs modrm=')
    for key in ('modrm', 'len'):
        if key in attrs and not re.fullmatch(r'0x[0-9a-fA-F]+|\d+', attrs[key]):
            problems.append(f'{where}: {key}= is a number')
    return problems


NAME_GROUPS = {'field': ('top',), 'const': ('top',), 'table': ('top',), 'sites': ('top', 'site'),
               'function': ('rva',), 'pin': ('rva',), 'global': ('rva',), 'rva': ('rva',), 'site': ('rva', 'site'),
               'slot': ('slot',)}


def name_groups(kind):
    """The namespaces a fact's name lives in within its section: C's X4_RVA_/X4_<C>_/X4_SLOT_ and Rust's module
    top level (fields, constants, tables), site:: and slot::. A name is unique in each."""
    return NAME_GROUPS[kind]


def table_columns(f):
    cols = []
    for part in f.attrs.get('fields', '').split(','):
        name, _, kind = part.partition(':')
        if not part or kind not in COLUMN_KINDS:
            return []
        cols.append((name, kind))
    return cols


def identifiers(s):
    up, low = s.name.upper(), s.name
    out = []
    if s.kind == 'class':
        out += [(f'x4_{low}', s.where), (f'x4_{low}_from_pointer', s.where), (f'x4_{low}_pointer', s.where),
                (f'x4_{low}_is_handle', s.where)]
        if 'id' in s.attrs:
            out.append((f'X4_CLASS_{up}', s.where))
    for f in s.facts:
        n = f.name.upper()
        if f.kind == 'field':
            out.append((f'X4_OFF_{up}_{n}', f.where))
            out.append((f'x4_{low}_read_{f.name}', f.where))
            out.append((f'x4_{low}_read_{f.name}_at', f.where))
            if getter(f):
                out.append((f'x4_{low}_{f.name}', f.where))
        elif f.kind == 'slot':
            out.append((f'X4_SLOT_{up}_{n}', f.where))
        elif f.kind in ('function', 'site', 'global', 'rva'):
            out.append((f'X4_RVA_{up}_{n}', f.where))
            if f.kind == 'function':
                out.append((f'x4_fn_{low}_{f.name}', f.where))
                if 'end' in f.attrs:
                    out.append((f'X4_RVA_{up}_{n}_END', f.where))
            if f.kind == 'site':
                out.append((f'x4_site_{low}_{f.name}', f.where))
                if f.attrs.get('bytes'):
                    out.append((f'X4_{up}_{n}_LENGTH', f.where))
                    out.append((f'x4_{low}_{f.name}_original', f.where))
        elif f.kind == 'pin':
            out.append((f'X4_RVA_{up}_{n}', f.where))
            out.append((f'x4_pin_{low}_{f.name}', f.where))
        elif f.kind in ('const', 'table', 'sites'):
            out.append((f'X4_{up}_{n}', f.where))
            if f.kind in ('table', 'sites'):
                out.append((f'x4_{low}_{f.name}', f.where))
    return out


def getter(f):
    """A generated getter: every typed field, unless the data says getter=no (a hand-written one in x4/)."""
    return f.kind == 'field' and f.attrs.get('type') not in OPAQUE | {None} and f.attrs.get('getter') != 'no'


# ------------------------------------------------------------------ the image and the derived values

class Image:
    """X4.exe laid out as the loader maps it (read only): bytes by RVA and the .pdata function extents."""

    def __init__(self, path):
        raw = Path(path).read_bytes()
        self.sha256 = hashlib.sha256(raw).hexdigest()
        pe = struct.unpack_from('<I', raw, 0x3c)[0]
        count = struct.unpack_from('<H', raw, pe + 6)[0]
        opt_size = struct.unpack_from('<H', raw, pe + 20)[0]
        opt = pe + 24
        size = struct.unpack_from('<I', raw, opt + 56)[0]
        self.base = struct.unpack_from('<Q', raw, opt + 24)[0]   # the preferred image base a stored pointer holds
        headers = struct.unpack_from('<I', raw, opt + 60)[0]
        pdata_rva, pdata_size = struct.unpack_from('<II', raw, opt + 112 + 8 * 3)
        img = bytearray(size)
        img[:headers] = raw[:headers]
        for i in range(count):
            at = opt + opt_size + 40 * i
            vsize, va, rsize, rptr = struct.unpack_from('<IIII', raw, at + 8)
            n = min(rsize, vsize or rsize)
            img[va:va + n] = raw[rptr:rptr + n]
            if raw[at:at + 8].rstrip(b'\0') == b'.text':
                self.text = (va, va + vsize)
        self.img = bytes(img)
        self.size = size
        self.extent = {}
        for k in range(pdata_rva, pdata_rva + pdata_size - 11, 12):
            begin, end, _unwind = struct.unpack_from('<III', self.img, k)
            if begin:
                self.extent[begin] = end

    def sha(self, rva, length):
        return hashlib.sha256(self.img[rva:rva + length]).hexdigest()


def pinned(f):
    return f.kind == 'function'


def derive(sections, image):
    """{key: (rva, size, sha900)} of every function: its .pdata extent or its partial pin, hashed from the image."""
    out, problems = {}, []
    for s in sections:
        for f in s.facts:
            if f.kind == 'function':
                end = image.extent.get(f.value)
                if end is None:
                    problems.append(f'{f.where}: {s.name}.{f.name} {f.value:#x} is no .pdata function start')
                    continue
                size = number(f.attrs['pin'], f.where) if 'pin' in f.attrs else end - f.value
                if size > end - f.value:
                    problems.append(f'{f.where}: pin={size:#x} is longer than the function ({end - f.value:#x})')
                # pin=0: a function the sources call or name but do not pin (no hash: nothing to prove per build)
                out[f'{s.name}.{f.name}'] = (f.value, size, image.sha(f.value, size) if size else '')
            if f.kind == 'pin':
                size = number(f.attrs['len'], f.where)
                out[f'{s.name}.{f.name}'] = (f.value, size, image.sha(f.value, size))
            if f.kind in ('site', 'pin'):
                problems += site_in_image(sections, s, f.value, f.attrs, f.where, image)
            if f.kind == 'const' and 'at' in f.attrs:
                size = FLOATS[f.attrs['type']] // 8
                at = number(f.attrs['at'], f.where)
                kept = int.from_bytes(image.img[at:at + size], 'little') if hasattr(image, 'img') else None
                if kept != f.value:
                    problems.append(f'{f.where}: {s.name}.{f.name}: the image holds {kept:#x} at {at:#x}, not {f.value:#x}')
            if f.kind == 'sites':
                for values, attrs, _d, where in f.rows:
                    problems += site_in_image(sections, s, values[0], {**f.attrs, **attrs}, where, image)
    return out, problems


def site_in_image(sections, s, rva, attrs, where, image):
    """A site's bytes, its place in its function, a load's ModRM and target, a call's target, as the image has them."""
    problems = []
    img = image.img
    if 'bytes' in attrs:
        want = bytes.fromhex(attrs['bytes'])
        if img[rva:rva + len(want)] != want:
            problems.append(f'{where}: the image holds {img[rva:rva + len(want)].hex()} at {rva:#x}, not {want.hex()}')
    if 'in' in attrs:
        fn = resolve(sections, s, attrs['in'], ('function',))
        end = image.extent.get(fn.value)
        if end is not None and not fn.value <= rva < end:
            problems.append(f'{where}: {rva:#x} is outside {attrs["in"]} ({fn.value:#x}..{end:#x})')
    kind = attrs.get('kind')
    target = target_of(sections, s, attrs)
    if kind == 'load':
        modrm = int(attrs['modrm'], 0)
        if img[rva:rva + 3] != bytes([0x48, 0x8b, modrm]):
            problems.append(f'{where}: no mov r64,[rip+d32] with ModRM {modrm:#04x} at {rva:#x}')
        elif target and rva + 7 + struct.unpack_from('<i', img, rva + 3)[0] != target:
            problems.append(f'{where}: the load at {rva:#x} reads {rva + 7 + struct.unpack_from("<i", img, rva + 3)[0]:#x}, '
                            f'not {target:#x}')
    if kind == 'jump':
        if img[rva] != 0xe9:
            problems.append(f'{where}: no jmp rel32 at {rva:#x}')
        elif target and rva + 5 + struct.unpack_from('<i', img, rva + 1)[0] != target:
            problems.append(f'{where}: the jump at {rva:#x} goes elsewhere than {target:#x}')
    if kind == 'entry' and rva not in image.extent:
        problems.append(f'{where}: an entry site at {rva:#x}, which is no .pdata function start')
    if kind == 'slot' and target and struct.unpack_from('<Q', img, rva)[0] != image.base + target:
        problems.append(f'{where}: the pointer at {rva:#x} is not {target:#x}')
    if kind == 'call':
        if img[rva] != 0xe8:
            problems.append(f'{where}: no call rel32 at {rva:#x}')
        elif target and rva + 5 + struct.unpack_from('<i', img, rva + 1)[0] != target:
            problems.append(f'{where}: the call at {rva:#x} goes to {rva + 5 + struct.unpack_from("<i", img, rva + 1)[0]:#x}, '
                            f'not {target:#x}')
    return problems


class BuildMap:
    """The later builds of the build table (x4/build_table.h): 9.00 RVA -> the build's RVA, and the moved pins' hashes."""

    SEG = re.compile(r'\{0x([0-9a-f]+)u,0x([0-9a-f]+)u,(-?\d+)\}')
    PIN = re.compile(r'\{0x([0-9a-f]+)u,(\d+)u,"([0-9a-f]{64})","([0-9a-f]{64})"\}')

    def __init__(self, path):
        text = path.read_text(encoding='utf-8')
        fwd = text[text.index('x4b1_forward'):text.index('x4b1_back')]
        self.rows = sorted((int(a, 16), int(b, 16), int(d)) for a, b, d in self.SEG.findall(fwd))
        self.starts = [r[0] for r in self.rows]
        pins = text[text.index('x4b1_pins['):text.index('x4b1_pin_order')]
        self.pins = {(sha900, int(n)): (int(rva, 16), sha) for rva, n, sha900, sha in self.PIN.findall(pins)}
        m = re.search(r'\{"([^"]+)",(\d+)u,\d+u,\d+ull,"[0-9a-f]{64}",0x[0-9a-f]+u,0x[0-9a-f]+u,x4b1_forward', text)
        self.name = m.group(2) if m else 'build1'
        base = re.search(r'\{"[^"]+",\d+u,\d+u,\d+ull,"[0-9a-f]{64}",0x[0-9a-f]+u,0x([0-9a-f]+)u,NULL', text)
        self.image_size = int(base.group(1), 16)

    def map(self, rva):
        if rva < 0x1000 or rva >= self.image_size:   # the headers and past the image: the same in every build
            return rva
        i = bisect.bisect_right(self.starts, rva) - 1
        if i >= 0 and self.rows[i][0] <= rva < self.rows[i][1]:
            return rva + self.rows[i][2]
        return None


def read_derived():
    out = {}
    if not DERIVED.exists():
        return out
    for line in DERIVED.read_text(encoding='utf-8').split('\n'):
        if not line or line.startswith('#'):
            continue
        cols = line.split('\t')
        out[cols[0]] = (int(cols[1], 16), int(cols[2], 16), cols[3], cols[4:])
    return out


UNMAPPED = set()   # facts the later build's table does not map yet (derived_text)


def derived_text(sections, pins, build):
    """derived.tsv: one row per fact with an address: key, 9.00 RVA, pin size, 9.00 SHA-256, the later build's RVA and
    its SHA-256 (the same when the pinned bytes did not move)."""
    lines = ['# GENERATED by tools/dev/x4_facts.py --image; do not edit. key, 9.00 RVA, pin size, 9.00 SHA-256, '
             f'then the build {build.name if build else "-"}: RVA, SHA-256']
    problems = []
    for s in sections:
        for f in s.facts:
            if f.kind not in ('function', 'pin', 'site', 'global', 'rva'):
                continue
            key = f'{s.name}.{f.name}'
            size, sha = 0, '-'
            if key in pins:
                _rva, size, sha = pins[key]
                sha = sha or '-'
            hot, hot_sha = '-', '-'
            if build is not None:
                h = build.map(f.value)
                if h is None:
                    # A warning: today's sources reach it from a neighbour the table holds (X4P(A)+offset); as an
                    # RVA of its own it maps on a later build only after tools/dev/x4_build_table.py --write.
                    UNMAPPED.add(key)
                    hot = 'unmapped'
                else:
                    hot = f'{h:#x}'
                    hot_sha = sha
                    if sha != '-' and (sha, size) in build.pins:
                        moved_rva, moved_sha = build.pins[sha, size]
                        if moved_rva != h:
                            problems.append(f'{f.where}: {key}: the build table pins it at {moved_rva:#x}, maps it to {hot}')
                        hot_sha = moved_sha
            lines.append(f'{key}\t{f.value:#x}\t{size:#x}\t{sha}\t{hot}\t{hot_sha}')
    return '\n'.join(lines) + '\n', problems


# ------------------------------------------------------------------ C

def c_hex(v, suffix='u'):
    return f'{v:#x}{suffix}'


def c_literal(f, suffix='u'):
    text = f.text if f.text.lower().startswith('0x') or f.text.lower().startswith('-0x') else str(f.value)
    if f.value < 0:
        suffix = ''   # a negative offset or constant is signed
    if f.value >= 1 << 32:
        suffix += 'll'   # 64 bits
    return f'({text}{suffix})' if f.value < 0 else text + suffix


def ancestors(s, classes):
    out = []
    base = s.attrs.get('base')
    while base:
        out.append(base)
        base = classes[base].attrs.get('base')
    return out


def emit_c(sections, classes, pins):
    L = []
    p = L.append
    p('/* GENERATED by tools/dev/x4_facts.py from the files of src/native/engine/x4/data; do not edit.')
    p(' * Every X4 fact the gate names: X4 9.00 RVAs (x4/builds.h maps them to the running build), field')
    p(' * offsets, vtable slots, functions with their pins (size and SHA-256 of the 9.00 bytes), patch sites with')
    p(' * their original bytes, and the value handles with their getters. Unused facts cost nothing: an unreferenced')
    p(' * static const object is not emitted. Needs x4/core.h before it. */')
    p('#pragma once')
    p('')
    p('/* ---- Handles ---- */')
    p('')
    for s in sections:
        if s.kind == 'class':
            p(f'typedef struct {{ uintptr_t raw; }} x4_{s.name}; /* {s.desc} */')
    # Constants and functions first, so that every site and site list after them finds its function.
    later = ('site', 'sites', 'table')
    for s in sections:
        p('')
        p(f'/* ---- {s.name} ---- */')
        p('')
        if s.desc:
            p(f'/* {s.desc} */')
        if 'id' in s.attrs:
            p(f'#define X4_CLASS_{s.name.upper()} {s.attrs["id"]}')
        for f in s.facts:
            if f.kind not in later:
                emit_c_fact(p, s, f, pins, sections)
    for s in sections:
        if not any(f.kind in later for f in s.facts) and not (s.kind == 'class'):
            continue
        p('')
        p(f'/* ---- {s.name}: {"sites, tables and accessors" if s.kind == "class" else "sites and tables"} ---- */')
        p('')
        for f in s.facts:
            if f.kind in later:
                emit_c_fact(p, s, f, pins, sections)
        if s.kind == 'class':
            emit_c_handle(p, s, classes)
    return '\n'.join(fit(L)) + '\n'


def fit(lines, width=110):
    """A trailing comment that makes a line too long goes on its own line above it. A function fact stays on one
    line (tools/dev/x4_build_table.py finds a pin by the numbers on the line of its hash), as do byte arrays."""
    out = []
    for line in lines:
        m = re.match(r'(\s*)(\S.*?) /\* (.*) \*/$', line)
        if len(line) > width and m and not line.lstrip().startswith('/*'):
            out.append(f'{m.group(1)}/* {m.group(3)} */')
            out.append(f'{m.group(1)}{m.group(2)}')
        else:
            out.append(line)
    return out


def comment(desc):
    return f' /* {desc} */' if desc else ''


def emit_c_fact(p, s, f, pins, sections):
    up, low, n = s.name.upper(), s.name, f.name.upper()
    if f'{low}.{f.name}' in UNMAPPED:
        p('/* Not in the build table yet: on a later build reach it from the neighbour the sources name. */')
    if f.kind == 'field':
        p(f'#define X4_OFF_{up}_{n} {c_literal(f)}{comment(f.desc)}')
    elif f.kind == 'slot':
        p(f'#define X4_SLOT_{up}_{n} {f.value}u{comment(f.desc)}')
    elif f.kind in ('global', 'rva'):
        p(f'#define X4_RVA_{up}_{n} {c_hex(f.value)}{comment(f.desc)}')
    elif f.kind == 'const' and f.attrs.get('type') in FLOATS:
        p(f'#define X4_{up}_{n} {c_float(f)}{comment(f.desc)}')
    elif f.kind == 'const':
        p(f'#define X4_{up}_{n} {c_literal(f, "" if f.attrs.get("type") == "int" else "u")}{comment(f.desc)}')
    elif f.kind == 'function':
        p(f'#define X4_RVA_{up}_{n} {c_hex(f.value)}{comment(f.desc)}')
        if 'end' in f.attrs:
            p(f'#define X4_RVA_{up}_{n}_END {c_hex(number(f.attrs["end"], f.where))}')
        key = f'{low}.{f.name}'
        _rva, size, sha = pins[key]
        p(f'static const x4_function x4_fn_{low}_{f.name} = {{{c_hex(f.value)}, {c_hex(size)}, "{sha}", "{key}"}};')
    elif f.kind == 'pin':
        p(f'#define X4_RVA_{up}_{n} {c_hex(f.value)}{comment(f.desc)}')
        key = f'{low}.{f.name}'
        _rva, size, sha = pins[key]
        p(f'static const x4_function x4_pin_{low}_{f.name} = {{{c_hex(f.value)}, {c_hex(size)}, "{sha}", "{key}"}};')
    elif f.kind == 'site':
        p(f'#define X4_RVA_{up}_{n} {c_hex(f.value)}{comment(f.desc)}')
        data = bytes.fromhex(f.attrs.get('bytes', ''))
        original = 'NULL'
        if data:
            original = f'x4_{low}_{f.name}_original'
            p(f'#define X4_{up}_{n}_LENGTH {len(data)}u')
            p(f'static const unsigned char {original}[X4_{up}_{n}_LENGTH] = '
              f'{{{", ".join(f"{b:#04x}" for b in data)}}};')
        p(f'static const x4_site x4_site_{low}_{f.name} = {site_init(sections, s, f.value, f.attrs, original)};')
    elif f.kind == 'sites':
        p(f'/* {f.desc} */')
        p(f'#define X4_{up}_{n} {len(f.rows)}u')
        inits = []
        for i, (values, attrs, desc, _w) in enumerate(f.rows):
            merged = {**f.attrs, **attrs}
            data = bytes.fromhex(merged.get('bytes', ''))
            original = 'NULL'
            if data:
                original = f'x4_{low}_{f.name}_{i}_original'
                p(f'static const unsigned char {original}[{len(data)}] = {{{", ".join(f"{b:#04x}" for b in data)}}};')
            inits.append((site_init(sections, s, values[0], merged, original), desc))
        p(f'static const x4_site x4_{low}_{f.name}[X4_{up}_{n}] = {{')
        for init, desc in inits:
            p(f'        {init},{comment(desc)}')
        p('};')
    elif f.kind == 'table':
        cols = table_columns(f)
        p(f'/* {f.desc} */')
        p(f'#define X4_{up}_{n} {len(f.rows)}u')
        p(f'static const {f.attrs["type"]} x4_{low}_{f.name}[X4_{up}_{n}] = {{')
        cells = []
        for values, texts, desc, _w in f.rows:
            parts = [cell(v, t, kind) for v, t, (_c, kind) in zip(values, texts, cols)]
            cells.append(('{' + ', '.join(parts) + '}' if len(cols) > 1 else parts[0], desc))
        if any(d for _c, d in cells):
            for c, d in cells:
                p(f'        {c},{comment(d)}')
        else:
            per = 5 if len(cols) > 1 else 8
            for i in range(0, len(cells), per):
                p('        ' + ', '.join(c for c, _d in cells[i:i + per]) + (',' if i + per < len(cells) else ''))
        p('};')


def site_init(sections, s, rva, attrs, original):
    """{rva, length, original, within, target, kind, modrm} of an x4_site."""
    data = bytes.fromhex(attrs.get('bytes', ''))
    within = 'NULL'
    if 'in' in attrs:
        fn = resolve(sections, s, attrs['in'], ('function',))
        within = f'&x4_fn_{fn.section.name}_{fn.name}'
    modrm = int(attrs.get('modrm', '0'), 0)
    return (f'{{{c_hex(rva)}, {len(data)}u, {original}, {within}, {c_hex(target_of(sections, s, attrs))}, '
            f'{SITE_KINDS[attrs.get("kind", "other")]}, {modrm:#04x}}}')


def cell(v, text, kind):
    suffix = COLUMN_KINDS[kind][0]
    if kind == 'byte':
        return f'{v:#04x}'
    return (text if text.lower().startswith('0x') else str(v)) + suffix


def emit_c_handle(p, s, classes):
    low = s.name
    p(f'static inline x4_{low} x4_{low}_none(void) {{')
    p(f'    x4_{low} none = {{0}};')
    p('    return none;')
    p('}')
    p(f'/* x4/ only: the handle of an address read from X4. */')
    p(f'static inline x4_{low} x4_{low}_from_raw(uintptr_t raw) {{')
    p(f'    x4_{low} handle = {{raw}};')
    p('    return handle;')
    p('}')
    for base in ancestors(s, classes):
        p(f'static inline x4_{base} x4_{low}_as_{base}(x4_{low} {low}) {{')
        p(f'    x4_{base} handle = {{{low}.raw}};')
        p('    return handle;')
        p('}')
    p('/* The bridge for code not converted yet: a raw pointer as a handle and back (the ratchet counts the uses). */')
    p(f'static inline x4_{low} x4_{low}_from_pointer(const void *pointer) {{')
    p(f'    x4_{low} handle = {{(uintptr_t)pointer}};')
    p('    return handle;')
    p('}')
    p(f'static inline void *x4_{low}_pointer(x4_{low} {low}) {{')
    p(f'    return (void *){low}.raw;')
    p('}')
    # Read-into accessors: the raw read_local(object + offset, out, size) itself, as a macro: the address is computed
    # where the raw read computed it, before the other arguments (an inline function computes it after them, and
    # the compiler then orders the instructions otherwise: a different digest). The handle's class is checked at
    # compile time (sizeof: no code).
    p(f'static inline int x4_{low}_is_handle(x4_{low} handle) {{')
    p('    return handle.raw != 0;')
    p('}')
    for f in s.facts:
        if f.kind != 'field':
            continue
        t = f.attrs.get('type')
        off = f'X4_OFF_{low.upper()}_{f.name.upper()}'
        address = f'(const void *)((handle).raw + {off})'
        check = f'(void)sizeof(x4_{low}_is_handle(handle))'
        if t in SCALARS or t in classes:
            target = '&(out)->raw' if t in classes else '(out)'
            p(f'#define x4_{low}_read_{f.name}(handle, out) ({check}, read_local({address}, {target}, '
              f'sizeof *{target}))')
        else:
            p(f'#define x4_{low}_read_{f.name}(handle, out, size) ({check}, read_local({address}, (out), (size)))')
        # The bridge form for a module that still holds a raw pointer: the same pointer arithmetic as the raw read.
        p(f'#define x4_{low}_read_{f.name}_at(object, out, size) '
          f'read_local((const unsigned char *)(object) + {off}, (out), (size))')
    # Value getters: result structs and handles; they change the code at a call site (gate-tested commits).
    for f in s.facts:
        if not getter(f):
            continue
        t = f.attrs['type']
        off = f'X4_OFF_{low.upper()}_{f.name.upper()}'
        if f.desc:
            p(f'/* {f.desc} */')
        if t in SCALARS:
            r = SCALARS[t][1]
            p(f'static inline x4_{r} x4_{low}_{f.name}(x4_{low} {low}) {{')
            p(f'    return x4_read_{r}({low}.raw + {off});')
            p('}')
        else:
            p(f'static inline x4_{t} x4_{low}_{f.name}(x4_{low} {low}) {{')
            p(f'    x4_{t} handle = {{x4_read_address({low}.raw + {off})}};')
            p('    return handle;')
            p('}')


# ------------------------------------------------------------------ Rust

RUST_KEYWORDS = set('as break const continue else enum extern false fn for if impl in let loop match mod move mut pub '
                    'ref return static struct trait true type unsafe use where while async await dyn abstract become '
                    'box do final macro override priv typeof unsized virtual yield try gen'.split())


def rust_ident(name):
    """A data name as a Rust module or function name: a keyword raw (r#box); crate, self, super cannot be."""
    if name in ('crate', 'self', 'super'):
        return name + '_'
    return f'r#{name}' if name in RUST_KEYWORDS else name


def camel(name):
    return ''.join(w.capitalize() for w in name.split('_'))


def rust_type(t):
    if t in SCALARS:
        return 'bool' if t == 'bool' else t
    if t in OPAQUE:
        return '*mut u8'
    return camel(t)


def emit_rust(sections, classes, pins):
    L = []
    p = L.append
    p('//! GENERATED by tools/dev/x4_facts.py from src/native/engine/x4/data; do not edit.')
    p('//! One module per X4 class or area, as the C header (src/native/engine/x4/generated/facts.h): the same')
    p('//! facts and words.')
    p('//! Every address is an X4 9.00 RVA.')
    p('//! A fact that is only proposed sits in its module\'s `proposed` submodule (`component::proposed::X`,')
    p('//! `component::proposed::slot::Y`), and has no getter: its standing shows at every use, and the path changes')
    p('//! when a check or a blind reading raises it.')
    p('#![allow(missing_docs, dead_code, unused_imports)]')
    p('')
    p('use crate::handle::FieldValue;')
    p('')
    for s in sections:
        if s.kind == 'class':
            base = s.attrs.get('base')
            lead = f'    /// {s.desc}\n' if s.desc else ''
            p(f'crate::handle!(\n{lead}    {camel(s.name)}{", base = " + camel(base) if base else ""}\n);')
    for s in sections:
        p('')
        if s.desc:
            p(f'/// {s.desc}')
        p(f'pub mod {rust_ident(s.name)} {{')
        p('    use crate::facts::{Field, Function, Global, Range, Site, Slot};')
        p('    use crate::handle::*;')
        p('    use super::*;')
        if 'id' in s.attrs:
            p('    /// The class id X4\'s is_class test takes.')
            p(f'    pub const CLASS_ID: i32 = {s.attrs["id"]};')
        rust_facts(p, sections, s, [f for f in s.facts if not proposed(f)], pins)
        unsure = [f for f in s.facts if proposed(f)]
        if unsure:
            # Facts only proposed: their path says so at every use, and moves when an audit raises them.
            p('    /// Proposed facts: named, not yet verified or read blind (tools/dev/x4_verify.py).')
            p('    pub mod proposed {')
            p('        use super::*;')
            rust_facts(lambda text: p(indented(text)), sections, s, unsure, pins)
            p('    }')
        p('}')
        if s.kind == 'class':
            getters = [f for f in s.facts if getter(f) and not proposed(f)]
            if getters:
                p(f'impl {camel(s.name)} {{')
                for f in getters:
                    doc(p, f.desc, 4)
                    p('    #[inline]')
                    p(f'    pub fn {rust_ident(f.name)}(self) -> Option<{rust_type(f.attrs["type"])}> {{')
                    p(f'        self.get({rust_ident(s.name)}::{f.name.upper()})')
                    p('    }')
                p('}')
    return '\n'.join(L) + '\n'


def rust_facts(p, sections, s, facts, pins):
    """The facts of one class or area module (or of its `proposed` submodule: p indents)."""
    for f in facts:
        n = f.name.upper()
        if f.kind == 'field' and 'type' in f.attrs:
            doc(p, f.desc, 4)
            p(f'    pub const {n}: Field<{rust_type(f.attrs["type"])}> = Field::at({f.value:#x});')
        elif f.kind == 'field':   # no type stated yet: the offset alone
            doc(p, f.desc, 4)
            p(f'    pub const {n}: {"isize" if f.value < 0 else "usize"} = {f.value:#x};')
        elif f.kind == 'const' and f.attrs.get('type') in FLOATS:
            doc(p, f.desc, 4)
            t = f.attrs['type']
            p(f'    pub const {n}: {t} = {t}::from_bits({f.value:#x});')
        elif f.kind == 'const':
            doc(p, f.desc, 4)
            wide = f.value >= 1 << 32 or f.value < -(1 << 31)
            ty = ('i64' if wide else 'i32') if f.attrs.get('type') == 'int' else ('u64' if wide else 'u32')
            p(f'    pub const {n}: {ty} = {f.text};')
        elif f.kind == 'table':
            cols = table_columns(f)
            tys = [COLUMN_KINDS[k][1] for _n, k in cols]
            ty = tys[0] if len(tys) == 1 else '(' + ', '.join(tys) + ')'
            doc(p, f.desc, 4)
            p(f'    pub const {n}: [{ty}; {len(f.rows)}] = [')
            for values, texts, desc, _w in f.rows:
                vals = [f'{v:#x}' if k != 'int' else str(v) for v, (_c, k) in zip(values, cols)]
                item = vals[0] if len(vals) == 1 else '(' + ', '.join(vals) + ')'
                p(f'        {item},{" // " + desc if desc else ""}')
            p('    ];')
    groups = [('slot', 'slot'), ('function', 'function'), ('pin', 'pin'), ('site', 'site'), ('global', 'global'),
              ('rva', 'rva')]
    for kind, mod in groups:
        group = [f for f in facts if f.kind == kind or kind == 'site' and f.kind == 'sites']
        if not group:
            continue
        p(f'    pub mod {mod} {{')
        p('        use crate::facts::{Function, Global, Site, SiteKind, Slot};')
        for f in group:
            n = f.name.upper()
            doc(p, f.desc, 8)
            if kind == 'slot':
                p(f'        pub const {n}: Slot = Slot({f.value});')
            elif kind in ('function', 'pin'):
                _rva, size, sha = pins[f'{s.name}.{f.name}']
                p(f'        pub const {n}: Function =')
                p(f'            Function::new({f.value:#x}, {size:#x}, c"{sha}", c"{s.name}.{f.name}");')
            elif kind == 'global':
                p(f'        pub const {n}: Global = Global {{ rva: {f.value:#x} }};')
            elif kind == 'rva':
                p(f'        pub const {n}: u32 = {f.value:#x};')
            elif f.kind == 'site':
                p(f'        pub const {n}: Site = {rust_site(sections, s, f.value, f.attrs, 8)};')
            elif f.kind == 'sites':
                p(f'        pub const {n}: [Site; {len(f.rows)}] = [')
                for values, attrs, desc, _w in f.rows:
                    doc(p, desc, 12)
                    p(f'            {rust_site(sections, s, values[0], {**f.attrs, **attrs}, 12)},')
                p('        ];')
        p('    }')
    ranges = [f for f in facts if f.kind == 'function' and 'end' in f.attrs]
    if ranges:
        p('    pub mod range {')
        p('        use crate::facts::Range;')
        for f in ranges:
            doc(p, f'{f.name}\'s body: {f.desc}', 8)
            p(f'        pub const {f.name.upper()}: Range = Range {{ lo: {f.value:#x}, hi: '
              f'{number(f.attrs["end"], f.where):#x} }};')
        p('    }')


def indented(text):
    """Every line of text four columns further in (a `proposed` module's lines; a site spans several)."""
    return '\n'.join('    ' + line if line else line for line in text.split('\n'))


def proposed(f):
    """Only proposed: in generated.rs under the class's `proposed` module (getters none)."""
    return f.attrs.get('status') == 'proposed'


def rust_site(sections, s, rva, attrs, indent):
    data = bytes.fromhex(attrs.get('bytes', ''))
    within = 'None'
    if 'in' in attrs:
        fn = resolve(sections, s, attrs['in'], ('function',))
        where = 'proposed::function' if proposed(fn) else 'function'
        within = f'Some(&crate::generated::{rust_ident(fn.section.name)}::{where}::{fn.name.upper()})'
    kind = camel(attrs.get('kind', 'other'))
    pad = ' ' * (indent + 4)
    return (f'Site::new(\n{pad}{rva:#x},\n{pad}&[{", ".join(f"{b:#04x}" for b in data)}],\n'
            f'{pad}{within},\n{pad}{target_of(sections, s, attrs):#x},\n'
            f'{pad}SiteKind::{kind},\n{pad}{int(attrs.get("modrm", "0"), 0):#04x},\n{" " * indent})')


def doc(p, text, indent):
    if text:
        p(' ' * indent + f'/// {text}')


# ------------------------------------------------------------------ main

def generate(image_path=None):
    """(outputs {path: text}, problems)"""
    paths = data_files()
    sections = parse(paths)
    classes = validate(sections)
    for s in sections:
        for f in s.facts:
            if f.attrs.get('status') in MARKS:
                mark = MARKS[f.attrs['status']]
                f.desc = mark + (f': {f.desc}' if f.desc else '')
    problems = []
    build = BuildMap(BUILD_TABLE) if BUILD_TABLE.exists() else None
    if image_path:
        pins, problems = derive(sections, Image(image_path))
    else:
        stored = read_derived()
        pins = {k: v[:3] for k, v in stored.items() if v[2] != '-'}
        for s in sections:
            for f in s.facts:
                if f.kind == 'function' and f.attrs.get('pin') == '0':
                    pins[f'{s.name}.{f.name}'] = (f.value, 0, '')
                    continue
                if f.kind in ('function', 'pin') and f'{s.name}.{f.name}' not in pins:
                    problems.append(f'{f.where}: {s.name}.{f.name} has no size and hash yet: run with --image')
                elif f.kind in ('function', 'pin') and pins[f'{s.name}.{f.name}'][0] != f.value:
                    problems.append(f'{f.where}: {s.name}.{f.name} moved since derived.tsv: run with --image')
    if problems:
        return {}, problems
    derived, more = derived_text(sections, pins, build)
    outputs = {C_OUT: emit_c(sections, classes, pins)}
    if RUST_CRATE.exists():   # the Rust bindings, once the gate's Rust crate is in the tree
        outputs[RUST_OUT] = emit_rust(sections, classes, pins)
    if image_path:
        outputs[DERIVED] = derived
    elif DERIVED.exists() and DERIVED.read_text(encoding='utf-8') != derived:
        more.append('derived.tsv is stale (the build table changed?): run with --image')
    for key in sorted(UNMAPPED):
        print(f'warning: {key} is not in the build table: X4P() of it alone is wrong on a later build until '
              'tools/dev/x4_build_table.py --write', file=sys.stderr)
    return outputs, more


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--check', action='store_true', help='exit 1 when a generated file differs or the data is wrong')
    ap.add_argument('--image', type=Path, help='the X4 9.00 X4.exe (read only): derive and check sizes and hashes')
    a = ap.parse_args(argv)
    try:
        outputs, problems = generate(a.image)
    except DataError as error:
        print(error, file=sys.stderr)
        return 1
    for x in problems:
        print(x, file=sys.stderr)
    if problems:
        return 1
    stale = [path for path, text in outputs.items()
             if not path.exists() or path.read_text(encoding='utf-8') != text]
    if a.check:
        for path in stale:
            print(f'stale: {path.relative_to(ROOT).as_posix()}', file=sys.stderr)
        return 1 if stale else 0
    for path in stale:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(outputs[path], encoding='utf-8', newline='\n')
        print(f'wrote {path.relative_to(ROOT).as_posix()}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
