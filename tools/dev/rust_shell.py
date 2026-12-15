"""The C shells of the Rust modules (docs/NATIVE-RUST.md, "A ported module"): written from each module's c_api.rs.

While a ported module's C twin and its C neighbours exist, the C unit reaches the Rust module through a generated
shell, never a hand-written one. From src/native/rust/modules.txt and each listed module's
src/native/rust/engine/<module>/c_api.rs (the x4::c_api! block) this tool writes:
  src/native/engine/<module>/rust.h        what the C unit sees when the module is Rust: its functions as static
                                           inline wrappers of the Rust exports, its variables as the fields of the
                                           Rust state, its Lua methods; the C module's types.h part first
  src/native/engine/<module>/rust_lua.h    its Lua methods, included by its Lua file in place of the C ones (a
                                           module without a Lua file has them in rust.h)
  src/native/engine/<module>/rust_early.h  its #[c_define_early] constants while it is Rust, for C users before
                                           its shell (the C header holding the C twin's definitions includes it
                                           in their place; only a module that has such constants)
  src/native/engine/<module>/rust_check.h  compile-time checks against the C module itself (build with
                                           -DX4MP_RUST_SHELL_CHECK): every C name's type in the shell is the C one
  src/native/engine/x4/rust_imports.h      what the Rust modules ask of C code (every module, always, in Rust builds)
  src/native/engine/x4/rust_checks.h       x4_rust_shell_checks(): constants, struct layouts and linked hub
                                           addresses against C's declarations at the test program's start
A `constants` entry marked #[c_define] (`constants { #[c_define] PVEHK_EVENT_ROOM = ROOM; }`) is also written into the
shell as `#define PVEHK_EVENT_ROOM <value>`, so C neighbours and tests keep the name once the module's C is gone. The
value is read from the Rust expression: a number, an X4 fact (x4::data::<section>::NAME -> X4_<SECTION>_NAME,
...::function::NAME.rva -> X4_RVA_..., ...::NAME.offset -> X4_OFF_...), a `const` of the module's own files or a
`use` of a fact, joined by + - * / % << >> & | ^ ! and parentheses. Anything else names its C text itself:
#[c_define = "<C expression>"]. rust_checks.h compares the C name with the Rust value either way.
#[c_define_early] (or #[c_define_early = "<C expression>"]) also writes the #define into the module's
rust_early.h, for C users included before the module's shell; a `functions` entry marked #[early] puts the
prototype of its static inline wrapper there (rust.h defines it).
A `strings` entry uses the same markers with a static CStr. The shell can read a plain ASCII c"..." literal or a
module-local CStr constant. Give an explicit quoted C literal for a computed string. C compares the string bytes.
A `state` or `hubs` entry marked #[c_typedef = "visit_fn"] names its nullable callback type. A `layouts` entry
marked #[c_typedef] defines its record from the local #[repr(C)] struct. List all fields in order. A `usize`
field may give its C view, a pointer or uintptr_t: `pose: pose as *const c_uchar`; a callback field its typedef
name: `#[c_typedef = "ctor_fn"] ctor: ctor`. See docs/NATIVE-RUST.md.
  src/native/engine/x4/rust_standalone.h   for a test program that includes a module without core/gate.c: a trap
                                           for every C symbol the Rust library asks for
  src/native/engine/core/gate/methods.h    the gate's Lua method list (gate.*) from core/gate/luaopen/methods.rs
                                           NAMES, included twice by core/gate.c's luaopen (count, list)
A standalone test program with its OWN stand-ins of a module's C neighbours (test_creation_forward.c) defines
X4_RUST_OWN_IMPORTS_<NAME> (own_imports_of) before the module's shell, so rust_standalone.h leaves that module's
import traps out, and includes x4/rust_imports.h after its stand-ins: it then holds that module's wrappers only.

Usage:
  python tools/dev/rust_shell.py --write            write every file
  python tools/dev/rust_shell.py --check            fail when a file is stale or a module is not wrapped
  python tools/dev/rust_shell.py --wrap <module>    put the Rust switch into the C module's umbrella and Lua file:
                                                    each file's whole body after its top comment goes inside it
                                                    (includes too), the umbrella's own folder (<module>/<name>.h)
                                                    when it sits there
  python tools/dev/rust_shell.py --uses <module>    the module's file-scope names that other C files use (its C
                                                    interface: every one must be in c_api.rs)
A module is its C path without .h, as modules.txt lists it (presentation/ui/replay/ui_keys).
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT / 'src/native/engine'
RUST = ROOT / 'src/native/rust'
MODULES = RUST / 'modules.txt'
GENERATED = '/* GENERATED by tools/dev/rust_shell.py from {source}; do not edit. */\n'

# ---- modules.txt ----


def read_modules():
    """[(module path, default 'c' or 'rust')] in file order."""
    modules = []
    if not MODULES.exists():
        return modules
    for number, line in enumerate(MODULES.read_text(encoding='utf-8').splitlines(), 1):
        line = line.split('#', 1)[0].strip()
        if not line:
            continue
        parts = line.split()
        if len(parts) != 2 or parts[1] not in ('c', 'rust'):
            raise SystemExit(f'{MODULES}:{number}: "<module path> c|rust" expected')
        modules.append((parts[0], parts[1]))
    return modules


def define_of(module):
    """The C define that selects the Rust module: X4MP_RUST_<file name in capitals>."""
    return 'X4MP_RUST_' + Path(module).name.upper()


def own_imports_of(module):
    """The C define a standalone test program sets to bring its own stand-ins to the module's imports."""
    return 'X4_RUST_OWN_IMPORTS_' + Path(module).name.upper()


# ---- c_api.rs ----


def strip_comments(text):
    """Leave comment markers inside strings alone, including escaped quotes and backslashes."""
    return re.sub(r'"(?:[^"\\]|\\.)*"|//[^\n]*|/\*.*?\*/',
                  lambda m: m[0] if m[0].startswith('"') else ' ', text, flags=re.S)


def matching(text, start, open_ch='{', close_ch='}'):
    """Index of the bracket closing the one at `start`, skipping strings."""
    depth, i, quoted = 0, start, False
    while i < len(text):
        ch = text[i]
        if quoted:
            if ch == '\\':
                i += 2
                continue
            if ch == '"':
                quoted = False
        elif ch == '"':
            quoted = True
        elif ch == open_ch:
            depth += 1
        elif ch == close_ch:
            depth -= 1
            if depth == 0:
                return i
        i += 1
    raise ValueError('unbalanced ' + open_ch)


def split_top(text, separator):
    """Split at `separator` outside (), [], {}, generic <> and strings (`->`, `=>` and spaced comparisons are not
    brackets)."""
    parts, depth, angles, quoted, current, i = [], 0, 0, False, [], 0
    while i < len(text):
        ch = text[i]
        before = text[i - 1] if i else ' '
        if quoted:
            current.append(ch)
            if ch == '\\' and i + 1 < len(text):
                current.append(text[i + 1])
                i += 2
                continue
            if ch == '"':
                quoted = False
        elif ch == '"':
            quoted = True
            current.append(ch)
        elif ch in '([{':
            depth += 1
            current.append(ch)
        elif ch in ')]}':
            depth -= 1
            current.append(ch)
        elif ch == '<' and (before.isalnum() or before in ':_'):
            angles += 1
            current.append(ch)
        elif ch == '>' and angles > 0 and before not in '-=':
            angles -= 1
            current.append(ch)
        elif ch == separator and depth == 0 and angles == 0:
            parts.append(''.join(current).strip())
            current = []
        else:
            current.append(ch)
        i += 1
    tail = ''.join(current).strip()
    if tail:
        parts.append(tail)
    return [p for p in parts if p]


class Api:
    def __init__(self, module, source):
        self.module = module
        self.source = source
        self.prefix = ''
        self.state = []      # (C name, Rust type)
        self.hubs = []       # (C name, Rust type): statics C declares extern (x4::hub!)
        self.hooks = set()   # functions X4 calls through a patch (#[hook]): their C name is the Rust export
        self.includes = []   # C headers the shell includes at its end, in order (c_includes)
        self.functions = []  # (C name, [(arg, type)], result type or None)
        self.lua = []        # C name
        self.imports = []    # (name, [(arg, type)], result type or None, C expression)
        self.c_vars = []     # (name, Rust type, C lvalue, thread): C variables Rust reads and writes in place
        self.own_threads = []  # c_vars marked #[thread_own]: thread-locals the shell defines while the module is Rust
        self.constants = []  # C name
        self.strings = []    # names of static C strings
        self.callbacks = {}  # state name -> typedef name
        self.typedefs = set()  # layout names whose C definitions belong to the shell
        self.views = {}      # (layout name, C field) -> the Rust type C sees for a `usize` field of a typedef
        self.field_callbacks = {}  # (layout name, C field) -> the typedef name of a callback field of a typedef
        self.sources = None
        self.defines = []    # (C name, C text or None, Rust expression): #[c_define] constants the shell defines
        self.early = set()   # #[c_define_early] names: also in the module's rust_early.h
        self.early_functions = []  # #[early] functions: their wrapper's prototype also in the module's rust_early.h
        self.layouts = []    # (C struct tag, Rust type, [(C field, Rust field)])
        self.opaques = []    # (C type, Rust type): a neighbour's record passed by pointer only (no layout mirror)


def name_in_c(name):
    """A C name written in Rust: `r#type` is C's `type`."""
    name = name.strip()
    return name[2:] if name.startswith('r#') else name


def parse_args(text):
    args = []
    for part in split_top(text, ','):
        name, _, kind = part.partition(':')
        args.append((name_in_c(name), kind.strip()))
    return args


def parse_api(module, source=None):
    source = source or RUST / 'engine' / module / 'c_api.rs'
    if not source.exists():
        raise SystemExit(f'{module}: no {source.relative_to(ROOT)}')
    text = strip_comments(source.read_text(encoding='utf-8'))
    at = text.find('c_api!')
    if at < 0:
        raise SystemExit(f'{source}: no x4::c_api! block')
    open_at = text.index('{', at)
    body = text[open_at + 1:matching(text, open_at)]
    api = Api(module, source)
    head = re.match(r'\s*module\s+"([^"]+)"\s+prefix\s+(\w+)\s*;', body)
    if not head:
        raise SystemExit(f'{source}: the block starts with: module "<path>" prefix <ident>;')
    if head.group(1) != module:
        raise SystemExit(f'{source}: module "{head.group(1)}" is not "{module}" (modules.txt)')
    api.prefix = head.group(2)
    rest = body[head.end():]
    end = 0
    sections = r'\b(state|hubs|functions|lua|imports|c_vars|constants|strings|layouts|c_includes|opaque)\s*\{'
    for match in re.finditer(sections, rest):
        if match.start() < end:
            continue
        section = match.group(1)
        brace = match.end() - 1
        end = matching(rest, brace)
        for entry in split_top(rest[brace + 1:end], ';'):
            # Keep the bytes of a C string, including runs of whitespace.
            parse_entry(api, section, entry if section == 'strings' else ' '.join(entry.split()), source)
    return api


def parse_entry(api, section, entry, source):
    def fail():
        raise SystemExit(f'{source}: {section}: cannot read "{entry}"')
    if section in ('state', 'hubs'):
        marker = re.match(r'#\[\s*c_typedef\s*=\s*"([a-zA-Z_]\w*)"\s*\]\s*', entry)
        if marker:
            entry = entry[marker.end():]
        m = re.match(r'(\w+)\s*:\s*(.+?)\s*=\s*(.+)$', entry)
        if not m:
            fail()
        name, kind = m.group(1), m.group(2)
        if marker:
            kind = expand_callback(api, kind)
            if not CALLBACK.fullmatch(kind):
                fail()
            api.callbacks[name] = marker.group(1)
        (api.state if section == 'state' else api.hubs).append((name, kind))
    elif section == 'c_includes':
        m = re.fullmatch(r'"([^"]+)"', entry)
        if not m:
            fail()
        api.includes.append(m.group(1))
    elif section in ('functions', 'imports'):
        m = re.match(r'(?:#\[\s*(hook|return_address|early)\s*\]\s*)?fn\s+(\w+)\s*\(', entry)
        if not m or (m.group(1) and section != 'functions'):
            fail()
        if m.group(1) == 'early':   # C users before the shell call it: its prototype is also in rust_early.h
            api.early_functions.append(m.group(2))
        elif m.group(1):
            api.hooks.add(m.group(2))
        close = matching(entry, m.end() - 1, '(', ')')
        args = parse_args(entry[m.end():close])
        if m.group(1) == 'return_address':   # the entry hands X4's return address as the last argument: not C's
            if not args or len(args) > 11 or re.sub(r'^(?:x4::)?', '', args[-1][1].strip()) != 'Address':
                fail()
            args = args[:-1]
        tail = entry[close + 1:].strip()
        result = None
        if tail.startswith('->'):
            result, _, tail = tail[2:].partition('=')
            result = result.strip()
            tail = '=' + tail
        if not tail.startswith('='):
            fail()
        value = tail[1:].strip()
        if section == 'functions':
            api.functions.append((m.group(2), args, result))
        else:
            if not (value.startswith('"') and value.endswith('"')):
                fail()
            api.imports.append((m.group(2), args, result, value[1:-1].encode().decode('unicode_escape')))
    elif section == 'c_vars':
        m = re.fullmatch(r'(#\[\s*thread(_own)?\s*\]\s*)?(\w+)\s*:\s*(.+?)\s*=\s*"(.+)"', entry)
        if not m:
            fail()
        lvalue = m.group(5).encode().decode('unicode_escape')
        if m.group(2):   # #[thread_own]: the module's own thread-local, under a plain C name
            if not re.fullmatch(r'[A-Za-z_]\w*', lvalue):
                fail()
            api.own_threads.append((m.group(3), m.group(4), lvalue))
        api.c_vars.append((m.group(3), m.group(4), lvalue, bool(m.group(1))))
    elif section == 'lua':
        m = re.match(r'(\w+)\s*=\s*(.+)$', entry)
        if not m:
            fail()
        api.lua.append(m.group(1))
    elif section in ('constants', 'strings'):
        m = re.fullmatch(r'(?:#\[\s*(c_define(?:_early)?)\s*(?:=\s*"((?:[^"\\]|\\.)*)"\s*)?\]\s*)?(\w+)\s*=\s*(.+)',
                         entry, re.S)
        if not m or (m.group(1) == 'c_define_early' and section != 'constants'):
            fail()
        name, expression = m.group(3), m.group(4).strip()
        c_text = m.group(2).encode().decode('unicode_escape') if m.group(2) is not None else None
        if section == 'strings':
            api.strings.append(name)
            if m.group(1):
                c_text = string_define(api, name, c_text, expression)
        else:
            api.constants.append(name)
        if m.group(1):
            api.defines.append((name, c_text, expression))
        if m.group(1) == 'c_define_early':
            api.early.add(name)
    elif section == 'layouts':
        marker = re.match(r'#\[\s*c_typedef\s*\]\s*', entry)
        if marker:
            entry = entry[marker.end():]
        m = re.match(r'(struct|type)\s+(\w+)\s*=\s*(.+?)\s*\{(.*)\}$', entry)
        if not m:
            fail()
        if marker:
            if m.group(1) != 'type' or m.group(2) in api.typedefs:
                fail()
            api.typedefs.add(m.group(2))
        fields = []
        for part in split_top(m.group(4), ','):
            named = re.match(r'\s*#\[\s*c_typedef\s*=\s*"([a-zA-Z_]\w*)"\s*\]\s*', part)
            if named:   # a callback field's C typedef name: only in a record the shell defines
                if not marker:
                    fail()
                part = part[named.end():]
            c_field, _, rust_field = part.partition(':')
            if named:
                api.field_callbacks[(m.group(2), name_in_c(c_field))] = named.group(1)
            rust_field, _, view = (rust_field or c_field).partition(' as ')
            if view:   # the C view of an address field: only in a record the shell defines
                if not marker:
                    fail()
                api.views[(m.group(2), name_in_c(c_field))] = view.strip()
            fields.append((name_in_c(c_field), rust_field.strip()))
        c_name = f'struct {m.group(2)}' if m.group(1) == 'struct' else m.group(2)
        api.layouts.append((m.group(2), c_name, m.group(3), fields))
    elif section == 'opaque':   # `type pslot_slot = PslotSlot`: C's record by pointer only, checked by name
        m = re.fullmatch(r'(struct|type)\s+(\w+)\s*=\s*(\w+)', entry)
        if not m:
            fail()
        api.opaques.append((f'struct {m.group(2)}' if m.group(1) == 'struct' else m.group(2), m.group(3)))


# ---- Rust types as C declarations ----

PRIMITIVES = {
    'u8': 'uint8_t', 'i8': 'int8_t', 'u16': 'uint16_t', 'i16': 'int16_t', 'u32': 'uint32_t', 'i32': 'int32_t',
    'u64': 'uint64_t', 'i64': 'int64_t', 'usize': 'size_t', 'isize': 'intptr_t', 'f32': 'float', 'f64': 'double',
    'u128': 'unsigned __int128', 'uintptr_t': 'uintptr_t', 'c_uchar': 'unsigned char',
    'c_char': 'char', 'c_int': 'int', 'c_uint': 'unsigned', 'c_long': 'long', 'c_ulong': 'unsigned long',
    'c_double': 'double', 'c_float': 'float', 'c_void': 'void', 'void': 'void', 'x4_component': 'x4_component',
    'SRWLOCK': 'SRWLOCK', 'lua_State': 'lua_State', 'Opaque': 'void *', 'Address': 'unsigned char *',
    'CText': 'const char *', 'Flag': 'int', 'bool': None, 'LargeInteger': 'LARGE_INTEGER',
    'CRITICAL_SECTION': 'CRITICAL_SECTION', 'Site': 'x4_patch_site', 'LuaState': 'lua_State *',
    'LPTOP_LEVEL_EXCEPTION_FILTER': 'LPTOP_LEVEL_EXCEPTION_FILTER',
}
NEEDS = re.compile(r'Needs<\s*(\w+)\s*>')   # x4::Needs<N>: an array of N `const x4_function *`
OWN_PAGE = re.compile(r'Option<\s*(?:(?:OwnPage|Stub|CodePage)\s*<[^<>]*>|CodeRegion)\s*>')   # our page/stub/region: `unsigned char *`
OWN_TABLE = re.compile(r'Option<\s*(?:CBlock|RunTable)\s*<\s*(.+?)\s*>\s*>')   # x4::crt::CBlock<T>, x4::own::RunTable<T>: `T *`


CALLBACK = re.compile(r'Option<\s*(?:unsafe\s+)?extern\s+"C"\s+fn\s*\((.*)\)\s*(?:->\s*(.+))?>')


def declare(kind, declarator, structs, const=False, volatile=False):
    """The C declaration of `declarator` with the Rust type `kind`."""
    kind = re.sub(r'\b(?:[A-Za-z_]\w*::)+', '', kind.strip())   # x4::c::c_int, x4::patch::Site
    if OWN_PAGE.fullmatch(kind):
        kind = 'Address'
    m = OWN_TABLE.fullmatch(kind)
    if m:
        return declare(f'*mut {m.group(1)}', declarator, structs, const, volatile)
    if re.fullmatch(r'Option<\s*ExportEntry\s*>', kind):   # x4::exports::ExportEntry: C's `uint32_t *`
        return declare('*mut u32', declarator, structs, const, volatile)
    if re.fullmatch(r'Option<\s*Handler\s*>', kind):   # x4::guard::Handler: C's exception filter pointer
        kind = 'LPTOP_LEVEL_EXCEPTION_FILTER'
    if re.fullmatch(r'Option<\s*Vectored\s*>', kind):   # x4::guard::Vectored: AddVectoredExceptionHandler's PVOID
        kind = 'Opaque'
    m = re.fullmatch(r'Volatile<\s*(.+)\s*>', kind)
    if m:
        return declare(m.group(1), declarator, structs, const, volatile=True)
    space = ' ' if declarator and not declarator.startswith('[') else ''
    m = NEEDS.fullmatch(kind)
    if m:   # x4::Needs<N>: a module's needs list, C's `const x4_function *const name[N]`
        return f'const x4_function *const{space}{declarator}[{m.group(1)}]'
    m = CALLBACK.fullmatch(kind)
    if m:
        params = ', '.join(declare(re.sub(r'^(?:r#)?\w+\s*:(?!:)\s*', '', t), '', structs)
                           for t in split_top(m.group(1), ',')) or 'void'
        pointer = f'*volatile {declarator}' if volatile else f'*{declarator}'   # a volatile function pointer
        return declare(m.group(2) or '()', f'({pointer.rstrip()})({params})', structs)
    if kind == '()':
        return f'void{space}{declarator}'
    m = re.fullmatch(r'\*\s*(mut|const)\s+(.+)', kind) or re.fullmatch(r'&\s*(mut\s+)?(.+)', kind)
    if m:
        pointee_const = m.group(1) in ('const', None) and not kind.startswith('*mut')
        if kind.startswith('&'):
            pointee_const = not m.group(1)
        # this pointer itself const (the pointee of a `*const *mut T`: C's `T *const *`) or volatile
        inner = ('*' + ('const ' if const else '') + ('volatile ' if volatile else '') + declarator).rstrip()
        if inner.endswith(('const', 'volatile')) and declarator:
            inner += ' '
        pointee = m.group(2).strip()
        bare = re.sub(r'^Volatile<\s*(.*?)\s*>$', r'\1', pointee)
        if bare.startswith('[') or NEEDS.fullmatch(bare) or re.match(r'Option<\s*extern', bare):
            inner = f'({inner})'
        return declare(pointee, inner, structs, const=pointee_const)
    m = re.fullmatch(r'\[(.+);\s*(\w+)\]', kind)
    if m:
        return declare(m.group(1), f'{declarator}[{m.group(2)}]', structs, const, volatile)
    if kind in structs:
        base = structs[kind]
    elif kind in PRIMITIVES:
        base = PRIMITIVES[kind]
        if base is None:
            raise SystemExit(f'Rust type {kind} has no C twin: use c_int (a Flag) in c_api.rs')
    else:
        raise SystemExit(f'Rust type "{kind}" in c_api.rs has no C spelling (tools/dev/rust_shell.py PRIMITIVES)')
    qualifiers = ('const ' if const and not base.startswith('const') else '') + ('volatile ' if volatile else '')
    if base.endswith('*'):
        return f'{qualifiers}{base}{declarator}'
    return f'{qualifiers}{base}{space}{declarator}'


def params_c(args, structs):
    return ', '.join(declare(kind, name, structs) for name, kind in args) or 'void'


def type_name(kind, structs):
    return declare(kind, '', structs).strip()


# ---- the files ----


FACTS_H = ENGINE / 'x4/generated/facts.h'
RUST_INT = r'(?:u8|u16|u32|u64|u128|usize|i8|i16|i32|i64|i128|isize)'
DEFINE_TOKEN = re.compile(r'\s*(?:(?P<num>(?:0x[0-9a-fA-F_]+|0b[01_]+|0o[0-7_]+|\d[\d_]*(?:\.\d[\d_]*)?(?:[eE][+-]?\d+)?)'
                          r'(?P<suffix>' + RUST_INT + r'|f32|f64)?)'
                          r'|(?P<path>(?:[A-Za-z_]\w*::)*[A-Za-z_]\w*)(?:\.(?P<attr>rva|offset))?'
                          r'|(?P<op><<|>>|[-+*/%&|^!()]))')
_facts_names = None


def facts_names():
    """Every macro name the generated X4 facts header defines (the facts a #[c_define] may name)."""
    global _facts_names
    if _facts_names is None:
        text = FACTS_H.read_text(encoding='utf-8') if FACTS_H.exists() else ''
        _facts_names = set(re.findall(r'^#define\s+(\w+)', text, re.M))
    return _facts_names


# C's suffix for each Rust integer type, so the name has the same signedness and width in C arithmetic (x64: usize and
# isize are 64 bits; u8 / u16 / u32 read as unsigned int; i8 / i16 / i32 as int)
C_INT_SUFFIX = {'u8': 'u', 'u16': 'u', 'u32': 'u', 'u64': 'ull', 'u128': 'ull', 'usize': 'ull',
                'i8': '', 'i16': '', 'i32': '', 'i64': 'll', 'i128': 'll', 'isize': 'll'}
UNSUFFIXED_INT = re.compile(r'(?<![\w.])(0x[0-9a-fA-F_]+|0b[01_]+|0o[0-7_]+|\d[\d_]*)(?![\w.])')


def c_number(number, suffix):
    """A Rust literal as C writes it: no underscores; 0b / 0o as hex; f32 with C's f; integer suffixes by C_INT_SUFFIX
    (an untyped hex literal as unsigned, as before)."""
    digits = number.replace('_', '')
    if digits[:2] in ('0b', '0o'):
        digits = hex(int(digits, 0))
    if suffix == 'f32':
        return (digits if any(c in digits for c in '.eE') else digits + '.0') + 'f'
    if suffix == 'f64':
        return digits if any(c in digits for c in '.eE') else digits + '.0'
    if any(c in digits for c in '.eE') and not digits.startswith('0x'):
        return digits
    if suffix in C_INT_SUFFIX:
        return digits + C_INT_SUFFIX[suffix]
    return digits + ('u' if digits.startswith('0x') else '')


def module_sources(api):
    """The module's own Rust files, comments removed (where its consts and uses are)."""
    if api.sources is None:
        api.sources = [strip_comments(path.read_text(encoding='utf-8')) for path in sorted(api.source.parent.glob('*.rs'))]
    return api.sources


def string_define(api, name, c_text, expression):
    """Use the literal shared by Rust and C, or an explicit quoted C literal for a computed CStr."""
    literal = r'"(?:[^"\\\x00-\x1f]|\\["\\nrt])*"'
    if c_text is None:
        value = expression
        if re.fullmatch(r'(?:\w+::)*\w+', value):
            key = value.split('::')[-1]
            pattern = rf"\bconst\s+{key}\s*:\s*&\s*(?:'static\s+)?(?:\w+::)*CStr\s*=\s*c({literal})\s*;"
            found = [m[1] for text in module_sources(api) for m in re.finditer(pattern, text)]
            if len(found) == 1:
                c_text = found[0]
        elif value.startswith('c"'):
            c_text = value[1:]
    if not c_text or not c_text.isascii() or not re.fullmatch(literal, c_text):
        raise SystemExit(f'{api.source}: strings: {name} needs a quoted C string or a local CStr literal')
    return c_text


def expand_callback(api, kind):
    """Resolve a module-local alias in Option<Callback> without guessing between definitions."""
    alias = re.fullmatch(r'Option<\s*(?:\w+::)*(\w+)\s*>', kind)
    if not alias:
        return kind
    pattern = rf'\btype\s+{alias[1]}\s*=\s*((?:unsafe\s+)?extern\s+"C"\s+fn\s*\([^;]+);'
    found = [m[1] for text in module_sources(api) for m in re.finditer(pattern, text)]
    if len(found) > 1:
        raise SystemExit(f'{api.source}: ambiguous callback type {kind}')
    return 'Option<' + ' '.join(found[0].split()) + '>' if found else kind


def record_fields(api, rust_type):
    """Read one ordinary named #[repr(C)] record. Refuse conditional fields, packing and custom alignment."""
    name = rust_type.split('::')[-1]
    pattern = (r'((?:#\[[^\]]*\]\s*)*)(?:pub(?:\([^)]*\))?\s+)?struct\s+' + re.escape(name) + r'\s*\{')
    found = [(text, m) for text in module_sources(api) for m in re.finditer(pattern, text)]
    attrs = found[0][1][1] if len(found) == 1 else ''
    if re.findall(r'#\[\s*repr\s*\(\s*([^]]+?)\s*\)\s*\]', attrs) != ['C'] or 'cfg' in attrs:
        raise SystemExit(f'{api.source}: #[c_typedef] needs one local #[repr(C)] struct {rust_type}')
    text, match = found[0]

    def array_size(bound):
        value = c_define_value(api, bound[1])
        if not value or not re.fullmatch(r'(?:0x[\da-fA-F]+|\d+)(?:u|ull)?', value):
            raise SystemExit(f'{api.source}: unknown array size {bound[1]} in {rust_type}')
        return f'; {value}]'

    fields = []
    for part in split_top(text[match.end():matching(text, match.end() - 1)], ','):
        m = re.fullmatch(r'(?:pub(?:\([^)]*\))?\s+)?((?:r#)?\w+)\s*:\s*(.+)', ' '.join(part.split()))
        if not m:
            raise SystemExit(f'{api.source}: unsupported field in {rust_type}: {part}')
        kind = re.sub(r';\s*([a-zA-Z_]\w*)\s*\]', array_size, m[2])
        fields.append((m[1], expand_callback(api, kind)))
    return fields


ADDRESS = re.compile(r'\*\s*(?:const|mut)\s+.+|Address|Opaque|CText|uintptr_t')
SAME_TYPE = {'uint8_t': 'unsigned char', 'uint32_t': 'unsigned', 'int32_t': 'int', 'uintptr_t': 'size_t'}   # Win64


def view_fits(field_type, view, structs):
    """A field's C view keeps its ABI: an address (usize or a pointer) seen as a pointer or uintptr_t, or a
    callback seen as a callback with the same parameters and result, where only pointers may change type."""
    field, view = (re.sub(r'\b(?:[A-Za-z_]\w*::)+', '', t.strip()) for t in (field_type, view))
    if field == 'usize' or ADDRESS.fullmatch(field):
        return bool(ADDRESS.fullmatch(view))
    have, want = CALLBACK.fullmatch(field), CALLBACK.fullmatch(view)
    if not have or not want:
        return False

    def shape(m):
        params = [re.sub(r'^(?:r#)?\w+\s*:(?!:)\s*', '', t) for t in split_top(m.group(1), ',')]
        return params + [m.group(2) or '()']

    def same(a, b):
        a, b = (SAME_TYPE.get(t, t) for t in (declare(a, '', structs), declare(b, '', structs)))
        return a == b or (a.endswith('*') and b.endswith('*'))

    return len(shape(have)) == len(shape(want)) and all(same(a, b) for a, b in zip(shape(have), shape(want)))


def typedef_lines(api, structs):
    """Forward declare records first, so callbacks can take pointers to records listed later."""
    records = [(tag, kind, fields) for tag, _, kind, fields in api.layouts if tag in api.typedefs]
    lines = [f'typedef struct {tag} {tag};' for tag, _, _ in records]
    aliases = {}
    for name, kind in api.state + api.hubs:
        if name in api.callbacks:
            alias = api.callbacks[name]
            declaration = declare(kind, alias, structs)
            if alias in api.typedefs or aliases.setdefault(alias, declaration) != declaration:
                raise SystemExit(f'{api.source}: conflicting typedef {alias}')
    bodies = []
    for tag, kind, fields in records:
        actual = record_fields(api, kind)
        if not fields or [name for name, _ in actual] != [rust for _, rust in fields]:
            raise SystemExit(f'{api.source}: list every field of {kind} in declaration order in layouts')
        bodies.append(f'struct {tag} {{')
        for (c_field, _), (_, field_type) in zip(fields, actual):
            alias = api.field_callbacks.get((tag, c_field))
            if alias:   # a callback field declared with its named typedef, written once from the Rust signature
                declaration = declare(field_type, alias, structs)
                if (not CALLBACK.fullmatch(re.sub(r'\b(?:[A-Za-z_]\w*::)+', '', field_type)) or alias in api.typedefs
                        or aliases.setdefault(alias, declaration) != declaration):
                    raise SystemExit(f'{api.source}: {tag}.{c_field}: conflicting or non-callback typedef {alias}')
                bodies.append(f'    {alias} {c_field};')
                continue
            view = api.views.get((tag, c_field))
            if view:   # an address seen by C as another pointer, or a callback whose pointer parameters C types
                if not view_fits(field_type, view, structs):
                    raise SystemExit(f'{api.source}: {tag}.{c_field}: a C view needs an address field and a pointer, '
                                     'or a callback field and a callback of the same shape')
                field_type = view
            bodies.append('    ' + declare(field_type, c_field, structs) + ';')
        bodies.append('};')
    return lines + [f'typedef {decl};' for decl in aliases.values()] + bodies


def fact_macro(path, attr):
    """x4::data::<section>[::proposed][::<kind>]::NAME[.rva|.offset] as the generated C macro, or None."""
    parts = path.split('::')
    if parts[:2] != ['x4', 'data'] or len(parts) < 4:
        return None
    section, rest = parts[2], [p for p in parts[3:] if p != 'proposed']
    name = rest[-1]
    kind = rest[0] if len(rest) == 2 else None
    if attr == 'rva' and kind in ('function', 'pin', 'site', 'global', 'rva'):
        macro = f'X4_RVA_{section.upper()}_{name.upper()}'
    elif attr == 'offset' and kind is None:
        macro = f'X4_OFF_{section.upper()}_{name.upper()}'
    elif attr is None and kind is None:
        macro = f'X4_{section.upper()}_{name.upper()}'
    else:
        return None
    return macro if macro in facts_names() else None


def mod_blocks(text, mod):
    """The bodies of every inline `mod <mod> { ... }` in a Rust source text."""
    blocks, text = [], re.sub(r'//[^\n]*', '', text)   # a brace in a comment is not code
    for m in re.finditer(r'\bmod\s+' + re.escape(mod) + r'\s*\{', text):
        depth, at = 1, m.end()
        while depth and at < len(text):
            depth += {'{': 1, '}': -1}.get(text[at], 0)
            at += 1
        blocks.append(text[m.end():at - 1])
    return blocks


def resolve_name(api, name, depth):
    """A bare or module path name: the module's `const NAME ... = <expr>;` or `use x4::data::...::NAME;`."""
    parts = name.split('::')
    last = parts[-1]
    sources = list(module_sources(api))
    if len(parts) > 1 and parts[-2] not in ('crate', 'super', 'self'):
        # `family::QUEUE` is the const inside `mod family { ... }`, never a same-named const elsewhere in the module
        inner = [block for text in sources for block in mod_blocks(text, parts[-2])]
        if inner:
            sources = inner
    for text in sources:
        m = re.search(r'\bconst\s+' + last + r'\s*:([^=;]+)=\s*(.+?);', text, re.S)
        if m:
            expression = ' '.join(m.group(2).split())
            kind = m.group(1).strip()
            if kind == 'f32':   # C reads an unsuffixed float as a double: keep the f32's f
                expression = re.sub(r'\b(\d[\d_]*\.\d[\d_]*(?:[eE][+-]?\d+)?)(?!\w)', r'\1f32', expression)
            elif kind in C_INT_SUFFIX:   # the const's type gives its unsuffixed integers their C suffix (10000u)
                expression = UNSUFFIXED_INT.sub(lambda n: n.group(1) + kind, expression)
            return c_define_value(api, expression, depth + 1)
        m = re.search(r'\buse\s+(x4::data::[\w:]*?)::(?:\{[^}]*\b' + last + r'\b[^}]*\}|' + last + r')\s*;', text)
        if m:
            inner = re.search(r'\b(\w+)\s+as\s+' + last + r'\b', m.group(0))
            if inner:
                return None   # a renamed use: name the C text
            return fact_macro(m.group(1) + '::' + last, None)
    return None


def c_define_value(api, expression, depth=0):
    """The C text of a #[c_define] constant's Rust expression, or None when it is not one this tool reads."""
    if depth > 8:
        return None
    out, at, operators = [], 0, False
    while at < len(expression):
        m = DEFINE_TOKEN.match(expression, at)
        if not m or m.end() == at:
            return None
        at = m.end()
        if m.group('num'):
            suffix = m.group('suffix')
            out.append(c_number(m.group('num')[:len(m.group('num')) - len(suffix or '')], suffix))
        elif m.group('path'):
            path, attr = m.group('path'), m.group('attr')
            if path == 'as':
                return None   # a cast: name the C text
            text = fact_macro(path, attr) if path.startswith('x4::') else (
                None if attr else resolve_name(api, path, depth))
            if text is None:
                return None
            out.append(text)
        else:
            out.append('~' if m.group('op') == '!' else m.group('op'))
            operators = operators or m.group('op') not in '()'
    if not out:
        return None
    text = ' '.join(out).replace('( ', '(').replace(' )', ')')
    return f'({text})' if operators or len(out) > 1 else text


def define_lines(api, only=None):
    """The shell's #define of every #[c_define] constant (kept when a C header defines the name already); with
    `only`, of those names."""
    lines = []
    for name, c_text, expression in api.defines:
        if only is not None and name not in only:
            continue
        value = c_text if c_text is not None else c_define_value(api, expression)
        if value is None:
            raise SystemExit(f'{api.source}: constants: #[c_define] {name} = {expression}: not a value this tool reads '
                             '(a number, an X4 fact, a const of the module): write #[c_define = "<C text>"]')
        lines += [f'#ifndef {name}', f'#define {name} {value}', '#endif']
    return lines


def shell(api, structs, *, fixture=False):
    m = api.module
    p = api.prefix
    intro = ['/* The C view of the Rust core self-test. */'] if fixture else [
        f'/* {m} in Rust (src/native/rust/engine/{m}): what the C unit sees of it while it is selected',
        f' * ({define_of(m)}). Variables are the Rust state\'s fields; functions are the Rust exports. */']
    lines = [GENERATED.format(source=api.source.relative_to(ROOT).as_posix()), *intro,
             # its own include guard: an umbrella included twice in one unit (core/sha256.h: nat's digest.h
             # and hybrid.h) keeps its guard inside the Rust switch, so the shell guards itself (core R22)
             f'#ifndef {shell_guard(m)}', f'#define {shell_guard(m)}',
             '#ifndef X4_RUST_BRIDGE', f'#error "{m} in Rust needs the Rust bridge (-DX4_RUST_BRIDGE)"', '#endif',
             '#ifndef X4_GATE_UNIT', '#include "x4/rust_standalone.h" /* a test program without core/gate.c */', '#endif']
    types = ENGINE / m / 'types.h'
    if types.exists():
        lines.append(f'#include "{m}/types.h"')
    shared = ENGINE / m / 'c_shared.h'   # variables C neighbours write: C-owned during the transition
    if shared.exists() and not (api.callbacks or api.typedefs):
        lines.append(f'#include "{m}/c_shared.h"')
    if api.defines:
        lines += ['', '/* ---- Constants C neighbours and tests read by name (#[c_define]; rust_checks.h checks them) */', '']
        lines += define_lines(api)
    if api.callbacks or api.typedefs:
        lines += ['', '/* ---- C types from the Rust state and record layouts ---- */', '']
        lines += typedef_lines(api, structs)
        if shared.exists():
            lines.append(f'#include "{m}/c_shared.h"')
    if api.own_threads:
        # The module's thread-locals: the C module defines them while it is selected, this shell while the Rust is;
        # zero on every thread as C's are; the Rust reaches each in place through its c_vars entry (CThreadVar).
        lines += ['', "/* ---- The module's thread-locals (zero at a thread's start), read in place by the Rust ---- */",
                  '']
        for _, kind, lvalue in api.own_threads:
            lines.append('static _Thread_local ' + declare(kind, lvalue, structs) + ';')
    if api.state:
        lines += ['', '/* ---- State: the Rust fields under the C names ---- */', '']
        for name, kind in api.state:
            getter = f'{p}_state_{name}'
            if name in api.callbacks:
                lines.append(f'{api.callbacks[name]} *{getter}(void);')
            else:
                lines.append(declare(f'*mut {kind}', f'{getter}(void)', structs) + ';')
            lines.append(f'#define {name} (*{getter}())')
    if api.hubs:
        lines += ['', '/* ---- Hubs: Rust statics under the C names (C reads them directly) ---- */', '']
        for name, kind in api.hubs:
            # x4::hub! aligns the whole static. The element type and array stride stay unchanged.
            typed = f'{api.callbacks[name]} {name}' if name in api.callbacks else declare(kind, name, structs)
            lines.append('extern _Alignas(16) ' + typed + ';')
    if api.functions:
        lines += ['', '/* ---- Functions ---- */', '']
        for name, args, result in api.functions:
            export = f'{p}_{name}'
            lines.append(declare(result or '()', f'{export}({params_c(args, structs)})', structs) + ';')
            if name in api.hooks:   # X4 calls it through a patch: the C name is the export's address
                lines.append(f'#define {name} {export}')
                continue
            call = f'{export}({", ".join(a for a, _ in args)})'
            body = f'return {call};' if result else f'{call};'
            lines.append('static inline ' + declare(result or '()', f'{name}({params_c(args, structs)})', structs)
                         + ' {')
            lines.append(f'    {body}')
            lines.append('}')
    if api.lua and not lua_files(m):
        lines += ['', '/* ---- Lua methods (gate.*) ---- */', '']
        lines += lua_wrappers(api)
    if api.includes:
        lines += ['', '/* ---- C headers the Rust module still needs, in this order ---- */', '']
        lines += [f'#include "{path}"' for path in api.includes]
    lines.append(f'#endif /* {shell_guard(m)} */')
    return '\n'.join(lines) + '\n'


def shell_guard(module):
    """The include guard of a module's generated rust.h (X4_RUST_SHELL_<NAME>_H)."""
    return f'X4_RUST_SHELL_{Path(module).name.upper()}_H'


def lua_wrappers(api):
    """The Lua methods under their C names, as static wrappers of the Rust exports."""
    lines = []
    for name in api.lua:
        lines.append(f'int {api.prefix}_{name}(lua_State *L);')
        lines.append(f'static int {name}(lua_State *L) {{')
        lines.append(f'    return {api.prefix}_{name}(L);')
        lines.append('}')
    return lines


def shell_lua(api):
    """<module>/rust_lua.h: the Lua methods, included by the module's Lua file in place of its C methods (where
    lua_State is known)."""
    lines = [GENERATED.format(source=api.source.relative_to(ROOT).as_posix()),
             f'/* {api.module} in Rust: its Lua methods (gate.*), where its C Lua file stood. */']
    lines += lua_wrappers(api)
    return '\n'.join(lines) + '\n'


def top_volatile(kind):
    """Whether a state type is the variable's own volatile (`Volatile<T>` or an array of them, not a Volatile inside
    a pointer or a function type), and the type without that Volatile."""
    m = re.fullmatch(r'\[(.+);\s*(\w+)\]', kind)
    if m:
        volatile, inner = top_volatile(m.group(1).strip())
        return volatile, f'[{inner}; {m.group(2)}]'
    m = re.fullmatch(r'Volatile<\s*(.+?)\s*>', kind)
    return (True, m.group(1)) if m else (False, kind)


def check(api, structs):
    lines = [GENERATED.format(source=api.source.relative_to(ROOT).as_posix()),
             f'/* {api.module}: every C name of c_api.rs has the C module\'s type (compiled with the C module). */']
    for name, kind in api.state + api.hubs:
        lines.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__({name}), {type_name(kind, structs)}), '
                     f'"c_api.rs state {name}: not the C type");')
        plain = re.sub(r'\b(?:[A-Za-z_]\w*::)+', '', kind.strip())
        volatile, inner = top_volatile(plain)   # `Volatile<T>`, or an array of them: the variable's own volatile
        wanted = 1 if volatile else 0
        pointer = type_name(f'*mut Volatile<{inner}>', structs)
        lines.append(f'_Static_assert(_Generic(&({name}), {pointer}: 1, default: 0) == {wanted}, '
                     f'"c_api.rs state {name}: C\'s volatile is spelled x4::c::Volatile<T> there, and only then");')
    for name, args, result in api.functions:
        fn_type = declare(result or '()', f'({params_c(args, structs)})', structs)
        lines.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__({name}), {fn_type}), '
                     f'"c_api.rs function {name}: not the C prototype");')
    for name in api.lua:
        lines.append(f'_Static_assert(__builtin_types_compatible_p(__typeof__({name}), int(lua_State *)), '
                     f'"c_api.rs lua {name}: not a Lua method");')
    return '\n'.join(lines) + '\n'


def name_c_text(lvalue):
    """A C lvalue as text inside a C string literal (quotes and backslashes escaped)."""
    return lvalue.replace('\\', '\\\\').replace('"', '\\"')


def imports(apis):
    lines = [GENERATED.format(source="every module's c_api.rs (imports)"),
             '/* What the Rust modules ask of C code, one wrapper each; included at the end of core/gate.c in Rust',
             ' * builds, after every module, so a wrapper reaches its neighbour whether it is C or Rust. A standalone',
             ' * test program that defines X4_RUST_OWN_IMPORTS_<NAME> gets that module\'s wrappers only, over its own',
             ' * stand-ins. */',
             '#ifndef X4_RUST_IMPORTS_H', '#define X4_RUST_IMPORTS_H', '#ifndef X4_API',
             '#define X4_API __attribute__((used))', '#endif']
    for api in apis:
        if not api.imports and not api.c_vars:
            continue
        lines += ['', f'/* ---- {api.module} ---- */', '',
                  f'#if defined(X4_GATE_UNIT) || defined({own_imports_of(api.module)})']
        structs = api.structs
        for name, args, result, expression in api.imports:
            export = f'{api.prefix}_c_{name}'
            signature = declare(result or '()', f'{export}({params_c(args, structs)})', structs)
            lines.append(f'X4_API {signature};')
            lines.append(f'X4_API {signature} {{')
            for arg, _ in args:
                lines.append(f'    (void){arg};')
            lines.append(f'    return {expression};' if result else f'    {expression};')
            lines.append('}')
        for name, kind, lvalue, thread in api.c_vars:
            # The variable's address (x4::c::CVar) or, for a thread-local, its offset in the gate's static TLS
            # block (x4::c::CThreadVar), asked once; the type is checked against C's own.
            export = f'{api.prefix}_c_{name}_at'
            typed = declare(f'*mut {kind}', 'typed', structs)
            if thread:
                lines.append(f'X4_API size_t {export}(void);')
                lines.append(f'X4_API size_t {export}(void) {{')
            else:
                signature = declare(f'*mut {kind}', f'{export}(void)', structs)
                lines.append(f'X4_API {signature};')
                lines.append(f'X4_API {signature} {{')
            lines.append(f'    {typed} = 0;')
            lines.append(f'    _Static_assert(__builtin_types_compatible_p(__typeof__({lvalue}), __typeof__(*typed)),')
            lines.append(f'                   "c_api.rs c_vars {name}: not the type of {name_c_text(lvalue)}");')
            lines.append('    (void)typed;')
            if thread:
                lines.append(f'    return (size_t)((unsigned char *)&({lvalue}) - x4c_tls_block());')
            else:
                lines.append(f'    return (void *)&({lvalue});')
            lines.append('}')
        lines.append('#endif')
    lines.append('#endif')
    return '\n'.join(lines) + '\n'


# Records whose C definition has a larger C-only variant (#ifdef X4MP_RUST_<MODULE> in the module's types.h): their
# layout equals Rust's only when the module builds from Rust, so their checks compile only then. ui_build's received
# batch and record writer carry the release line's station plans of any size (release d7a943a9a) in C only, until
# the Rust twin carries them (RESHAPE/PORT-CATCHUP.md).
C_SPLIT_LAYOUTS = {'uibuild_rx', 'uibuild_writer'}


def checks(apis):
    lines = [GENERATED.format(source="every module's c_api.rs (constants, layouts, hubs)"),
             '/* Constants, struct layouts and linked hub alignment: checked once at the test program\'s',
             ' * start (core/tests/test_gate.c). */', '#ifndef X4_RUST_CHECKS_H', '#define X4_RUST_CHECKS_H',
             'static inline void x4_rust_check_hub(uintptr_t address, size_t alignment, const char *name) {',
             '    /* Force a read of the linked address. The optimizer assumes the extern declaration holds. */',
             '    volatile uintptr_t linked = address;',
             '    if (linked % alignment != 0) {',
             '        printf("rust shells: %s needs %zu-byte alignment\\n", name, alignment);',
             '        abort();',
             '    }',
             '}',
             '#define X4_RUST_CHECK_HUB(v) x4_rust_check_hub((uintptr_t)&(v), __alignof__(v), #v)',
             '/* A constant as the 64 bits Rust answers (x4::c::ConstBits): an integer by value, a double or float by its',
             ' * bits, so a float macro is compared exactly. */',
             'static inline int64_t x4_rust_const_int(int64_t v) { return v; }',
             'static inline int64_t x4_rust_const_f64(double v) {',
             '    uint64_t b;', '    __builtin_memcpy(&b, &v, 8);', '    return (int64_t)b;', '}',
             'static inline int64_t x4_rust_const_f32(float v) {',
             '    uint32_t b;', '    __builtin_memcpy(&b, &v, 4);', '    return (int64_t)b;', '}',
             '#define X4_RUST_CONST_BITS(v) _Generic((v), double: x4_rust_const_f64, float: x4_rust_const_f32, \\',
             '                                    default: x4_rust_const_int)(v)']
    for api in apis:
        for name in api.constants:
            lines.append(f'int64_t {api.prefix}_const_{name}(void);')
        for name in api.strings:
            lines.append(f'const char *{api.prefix}_string_{name}(void);')
        for tag, _, _, _ in api.layouts:
            lines.append(f'uint64_t {api.prefix}_layout_{tag}(uint32_t index);')
    lines += ['static unsigned x4_rust_shell_checks(void) {', '    unsigned checked = 0;']
    for api in apis:
        if api.hubs:
            lines.append(f'#ifdef {define_of(api.module)}')
            for name, _ in api.hubs:
                lines.append(f'    X4_RUST_CHECK_HUB({name});')
            lines.append('#endif')
        for name in api.constants:
            lines.append(f'    if ({api.prefix}_const_{name}() != X4_RUST_CONST_BITS({name})) {{')
            lines.append(f'        printf("rust shells: {api.module}: {name} differs from C\'s\\n");')
            lines.append('        abort();')
            lines.append('    }')
            lines.append('    ++checked;')
        for name in api.strings:
            lines.append(f'    if (__builtin_strcmp({api.prefix}_string_{name}(), {name}) != 0) {{')
            lines.append(f'        printf("rust shells: {api.module}: {name} differs from C\'s\\n");')
            lines.append('        abort();')
            lines.append('    }')
            lines.append('    ++checked;')
        for tag, c_name, _, fields in api.layouts:
            values = [f'sizeof({c_name})'] + [f'offsetof({c_name}, {c})' for c, _ in fields]
            split = c_name in C_SPLIT_LAYOUTS
            if split:
                lines.append(f'#ifdef {define_of(api.module)}')
            for index, value in enumerate(values):
                lines.append(f'    if ({api.prefix}_layout_{tag}({index}u) != (uint64_t)({value})) {{')
                lines.append(f'        printf("rust shells: {api.module}: {c_name}: {value} differs\\n");')
                lines.append('        abort();')
                lines.append('    }')
                lines.append('    ++checked;')
            if split:
                lines.append('#endif')
    lines += ['    return checked;', '}', '#undef X4_RUST_CHECK_HUB', '#endif']
    return '\n'.join(lines) + '\n'


def rust_symbols():
    """Every C symbol the Rust library declares in an extern block, and every c_api import's export."""
    names = set()
    for path in RUST.rglob('*.rs'):
        if 'target' in path.parts:
            continue
        text = strip_comments(path.read_text(encoding='utf-8'))
        for block in re.finditer(r'extern\s+"(?:C|system)"\s*\{', text):
            end = matching(text, block.end() - 1)
            # the C unit's bridge (x4c_*) and the modules' imports (<prefix>_c_*); not the library's own labels
            for m in re.finditer(r'\bfn\s+(x4c_\w+|x4\w*?_c_\w+)\s*\(', text[block.end():end]):
                names.add(m.group(1))
    return names


# Getters every Rust module may ask in a standalone test program: C's answer there instead of a trap
# (x4::Row asks x4c_row_widest on every row; rust_bridge.h answers 0 outside test_wide_snprintf.h).
STANDALONE_ANSWERS = {'x4c_row_widest': ('int', '0')}
# Calls the C makes itself in such a program: there a module's VirtualProtect is Windows' own (the gate's
# code_protect macro comes with core/gate.c), so the Rust core's protection changes (x4::patch::protect_code and
# the swaps built on it) reach Windows' VirtualProtect, as that C would.
# Each: Windows' declaration in plain C types (a program may include windows.h after this file, or never), our
# function, its call.
STANDALONE_FORWARDS = {
    'x4c_code_protect': (
        '__declspec(dllimport) int VirtualProtect(void *, unsigned long long, unsigned long, unsigned long *)',
        'int x4c_code_protect(void *address, unsigned long long size, unsigned long protect, unsigned long *old)',
        'VirtualProtect(address, size, protect, old)'),
    # the Rust core's allocations (core R23): counted by mem_count's wrappers in the gate, plain calls here;
    # the names in parentheses: a C module's mem_count macros of the same names never expand them
    'x4c_virtual_alloc': (
        '__declspec(dllimport) void *(VirtualAlloc)(void *, unsigned long long, unsigned long, unsigned long)',
        'void *x4c_virtual_alloc(void *at, unsigned long long size, unsigned long type, unsigned long protect)',
        '(VirtualAlloc)(at, size, type, protect)'),
    'x4c_virtual_free': (
        '__declspec(dllimport) int (VirtualFree)(void *, unsigned long long, unsigned long)',
        'int x4c_virtual_free(void *at, unsigned long long size, unsigned long type)',
        '(VirtualFree)(at, size, type)'),
}
# The bridge's SEH shells (rust_bridge.h's x4c_try, x4c_try_finally, x4c_try_finally_flow: plain C over
# function pointers, no gate state), the same C in plain types: x4::guard's catch / finally / finally_flow work
# in such a program (creation_trace_forward's test). MS builtins only (-fms-extensions), no windows.h.
STANDALONE_BODIES = {
    'x4c_try': '''/* rust_bridge.h's x4c_guard and its filter in plain types: EXCEPTION_EXECUTE_HANDLER 1,
 * EXCEPTION_CONTINUE_SEARCH 0; the address is the record's ExceptionAddress (EXCEPTION_RECORD + 16). */
typedef struct {
    int kind;
    unsigned code;
    long (*custom)(void *info, void *context);
    void *custom_context;
    unsigned caught_code;
    void *caught_address;
} x4c_standalone_guard;
static long x4c_standalone_filter(void *info, unsigned code, x4c_standalone_guard *guard) {
    long verdict;
    switch (guard->kind) {
        case 0:
            verdict = code == 0xc0000005u;
            break;
        case 1:
            verdict = code == 0xc0000005u || code == 0x80000001u;
            break;
        case 2:
            verdict = 1;
            break;
        case 3:
            verdict = code == guard->code;
            break;
        default:
            verdict = guard->custom ? guard->custom(info, guard->custom_context) : 0;
            break;
    }
    if (verdict == 1) {
        guard->caught_code = code;
        guard->caught_address = (*(void ***)info)[2];
    }
    return verdict;
}
int x4c_try(x4c_standalone_guard *guard, void (*body)(void *), void *context);
int x4c_try(x4c_standalone_guard *guard, void (*body)(void *), void *context) {
    __try {
        body(context);
    } __except (x4c_standalone_filter(_exception_info(), (unsigned)_exception_code(), guard)) {
        return 0;
    }
    return 1;
}''',
    'x4c_try_finally': '''void x4c_try_finally(void (*body)(void *), void (*cleanup)(void *), void *context);
void x4c_try_finally(void (*body)(void *), void (*cleanup)(void *), void *context) {
    __try {
        body(context);
    } __finally {
        cleanup(context);
    }
}''',
    'x4c_try_finally_flow': '''void x4c_try_finally_flow(void (*body)(void *), void (*cleanup)(void *, int), void *context);
void x4c_try_finally_flow(void (*body)(void *), void (*cleanup)(void *, int), void *context) {
    __try {
        body(context);
    } __finally {
        cleanup(context, _abnormal_termination() ? 1 : 0);
    }
}''',
}
# The C heap of such a program (core R23): <stdlib.h>'s malloc, realloc, free (parenthesized, as above).
STANDALONE_HEAP = '''#include <stdlib.h>
void *x4c_malloc(unsigned long long n);
void *x4c_malloc(unsigned long long n) {
    return (malloc)(n);
}
void *x4c_realloc(void *p, unsigned long long n);
void *x4c_realloc(void *p, unsigned long long n) {
    return (realloc)(p, n);
}
void x4c_free(void *p);
void x4c_free(void *p) {
    (free)(p);
}'''


def early(api):
    """<module>/rust_early.h: the module's #[c_define_early] constants while it is Rust."""
    guard = f'X4_RUST_EARLY_{Path(api.module).name.upper()}_H'
    lines = [GENERATED.format(source=f'src/native/rust/engine/{api.module}/c_api.rs (#[c_define_early])'),
             '/* Constants C users need before the module\'s shell (rust.h defines them again, unchanged). The C',
             ' * header that holds the C twin\'s definitions includes this file in their place. */',
             f'#ifndef {guard}', f'#define {guard}', f'#ifdef {define_of(api.module)}']
    lines += define_lines(api, api.early)
    for name, args, result in api.functions:
        if name in api.early_functions:
            lines.append('static inline ' + declare(result or '()', f'{name}({params_c(args, api.structs)})',
                                                    api.structs) + ';')
    lines += ['#endif', f'#endif /* {guard} */']
    return '\n'.join(lines) + '\n'


def standalone(apis):
    names = rust_symbols()
    for api in apis:
        for name, _, _, _ in api.imports:
            names.add(f'{api.prefix}_c_{name}')
        for name, _, _, _ in api.c_vars:
            names.add(f'{api.prefix}_c_{name}_at')
    lines = [GENERATED.format(source='the Rust library\'s externs and c_api imports'),
             '/* A test program that includes a Rust module without core/gate.c still links the whole Rust library:',
             ' * every C symbol it asks for is here as a trap (never called by such a program). */',
             '#ifndef X4_RUST_STANDALONE_H', '#define X4_RUST_STANDALONE_H']
    for name in sorted(names):
        if name in STANDALONE_FORWARDS:
            declaration, signature, call = STANDALONE_FORWARDS[name]
            lines.append(f'{declaration};')
            lines.append(f'{signature};')
            lines.append(f'{signature} {{')
            lines.append(f'    return {call};')
            lines.append('}')
            continue
        if name in STANDALONE_BODIES:
            lines.append(STANDALONE_BODIES[name])
            continue
        if name in ('x4c_realloc', 'x4c_free'):   # written with x4c_malloc
            continue
        if name == 'x4c_malloc':
            lines.append(STANDALONE_HEAP)
            continue
        if name in STANDALONE_ANSWERS:
            kind, value = STANDALONE_ANSWERS[name]
            lines.append(f'{kind} {name}(void);')
            lines.append(f'{kind} {name}(void) {{')
            lines.append(f'    return {value};')
            lines.append('}')
            continue
        lines.append(f'void {name}(void);')
        lines.append(f'void {name}(void) {{')
        lines.append('    __builtin_trap();')
        lines.append('}')
    lines.append('#endif')
    return own_imports_guarded('\n'.join(lines) + '\n', apis)


def own_imports_guarded(text, apis):
    """rust_standalone.h with each module's import traps inside `#ifndef X4_RUST_OWN_IMPORTS_<NAME>`: a standalone
    test program that brings its own stand-ins takes that module's wrappers from x4/rust_imports.h instead."""
    for api in apis:
        own = own_imports_of(api.module)
        names = [f'{api.prefix}_c_{name}' for name, _, _, _ in api.imports]
        names += [f'{api.prefix}_c_{name}_at' for name, _, _, _ in api.c_vars]
        for name in names:
            trap = f'void {name}(void);\nvoid {name}(void) {{\n    __builtin_trap();\n}}\n'
            text = text.replace(trap, f'#ifndef {own}\n{trap}#endif\n', 1)
    return text


def record_type(kind):
    """The struct a state entry's type holds (`[Marks; 8]` -> Marks); None for C's own spellings."""
    kind = re.sub(r'\b(?:[A-Za-z_]\w*::)+', '', kind.strip())
    while True:
        m = (re.fullmatch(r'\[(.+);\s*\w+\]', kind) or re.fullmatch(r'\*\s*(?:mut|const)\s+(.+)', kind)
             or re.fullmatch(r'Volatile<\s*(.+?)\s*>', kind))
        if not m:
            break
        kind = m.group(1).strip()
    if (kind in PRIMITIVES or OWN_PAGE.fullmatch(kind) or NEEDS.fullmatch(kind) or kind.startswith('Option<')
            or kind == '()'):
        return None
    return kind


THREAD_LOCAL = re.compile(r'\b(?:_Thread_local|__thread|__declspec\s*\(\s*thread\s*\))')
C_DECLARATIONS = []   # (path, text) of the engine's C, read once


def c_declaration(name):
    """The file-scope `static` declaration of a C variable in the engine's C (tests and the Linux gate left out)."""
    if not C_DECLARATIONS:
        for path in sorted(ENGINE.rglob('*.[ch]')):
            if 'tests' in path.parts or 'linux' in path.parts or path.name.startswith('test_'):
                continue
            C_DECLARATIONS.append((path, path.read_text(encoding='utf-8', errors='replace')))
    pattern = re.compile(rf'^[ \t]*static\b[^;(=]*\b{re.escape(name)}\b[^;(]*[;=\[]', re.M)
    for _, text in C_DECLARATIONS:
        if name not in text:   # Skip a full multiline declaration scan of every unrelated source file.
            continue
        m = pattern.search(text)
        if m:
            return m.group(0)
    return None


def problems(api):
    """What the module's Rust breaks of the rules the shells rest on (PORT.md 3.3, 4.4.10)."""
    found = []
    for name, _, lvalue, thread in api.c_vars:
        # A thread-local's address differs per thread: it must be a CThreadVar (#[thread]), a static must not be.
        base = re.match(r'[\s(]*([A-Za-z_]\w*)', lvalue)
        declaration = c_declaration(base.group(1)) if base else None
        if declaration is None:
            found.append(f'{api.source.relative_to(ROOT).as_posix()}: c_vars {name}: no file-scope static '
                         f'declaration of {lvalue!r} in the engine\'s C')
        elif bool(THREAD_LOCAL.search(declaration)) != thread:
            found.append(f'{api.source.relative_to(ROOT).as_posix()}: c_vars {name}: C declares it '
                         f'{"a thread-local" if not thread else "no thread-local"}: '
                         f'{"mark it #[thread]" if not thread else "drop #[thread]"}')
    for name, kind in api.state + api.hubs:
        record = record_type(kind)
        if record and record not in api.structs:
            found.append(f'{api.source.relative_to(ROOT).as_posix()}: state {name}: the record {record} is not in '
                         f'c_api `layouts` (C must compare its layout)')
    folder = api.source.parent
    for path in sorted(folder.glob('*.rs')):
        text = path.read_text(encoding='utf-8')
        for m in re.finditer(r'^[ \t]*pub(?:\([^)]*\))?\s+struct\s+State\b', text, re.M):
            attributes = re.findall(r'#\[[^\n]*\]', text[:m.start()].rsplit('\n\n', 1)[-1])
            if not any(re.fullmatch(r'#\[repr\(C,\s*align\(16\)\)\]', a) for a in attributes):
                found.append(f'{path.relative_to(ROOT).as_posix()}: struct State needs #[repr(C, align(16))]')
    return found


def record_names(api):
    names = {kind.split('::')[-1].strip(): name for _, name, kind, _ in api.layouts}
    names.update({kind: name for name, kind in api.opaques})
    return names


def all_apis():
    apis = []
    for module, _ in read_modules():
        api = parse_api(module)
        api.structs = record_names(api)
        apis.append(api)
    found = [problem for api in apis for problem in problems(api)]
    if found:
        raise SystemExit('\n'.join(found))
    return apis


GATE_METHODS = RUST / 'engine/core/gate/luaopen/methods.rs'


def gate_methods():
    """core/gate/methods.h: the gate's Lua method list (gate.*) from the Rust probe's NAMES, in their order. The
    luaopen of core/gate.c includes it twice: without METHOD for the count (the Rust build's callback array), then
    with METHOD for the list (each a lua_NAME callback, paired with NAMES by index in the Rust build)."""
    names = re.findall(r'c"(\w+)"', GATE_METHODS.read_text(encoding='utf-8'))
    if not names:
        raise SystemExit(f'{GATE_METHODS.relative_to(ROOT).as_posix()}: no method names')
    lines = [GENERATED.format(source=GATE_METHODS.relative_to(ROOT).as_posix()),
             '/* The gate\'s Lua methods (gate.*), in the order of the Rust probe\'s NAMES. core/gate.c\'s luaopen includes',
             ' * this file first without METHOD (the count), then with METHOD(name) defined (the list). */',
             '#ifndef METHOD', f'#define GATE_METHOD_COUNT {len(names)}', '#else']
    lines += [f'    METHOD({name});' for name in names]
    lines.append('#endif')
    return '\n'.join(lines) + '\n'


def outputs():
    apis = all_apis()
    files = {}
    for api in apis:
        files[ENGINE / api.module / 'rust.h'] = shell(api, api.structs)
        files[ENGINE / api.module / 'rust_check.h'] = check(api, api.structs)
        if lua_files(api.module):
            files[ENGINE / api.module / 'rust_lua.h'] = shell_lua(api)
        if api.early or api.early_functions:
            files[ENGINE / api.module / 'rust_early.h'] = early(api)
    files[ENGINE / 'x4/rust_imports.h'] = imports(apis)
    files[ENGINE / 'x4/rust_checks.h'] = checks(apis)
    files[ENGINE / 'x4/rust_standalone.h'] = standalone(apis)
    files[ENGINE / 'core/gate/methods.h'] = gate_methods()
    # The core self-test has no C twin or module switch. Compile a real shell and its comparisons in test_x4_rust.
    fixture = parse_api('x4/tests/views', RUST / 'x4/src/selftest/views/mod.rs')
    files[ENGINE / fixture.module / 'rust.h'] = shell(fixture, record_names(fixture), fixture=True)
    files[ENGINE / fixture.module / 'rust_check.h'] = checks([fixture])
    return apis, files


# ---- the C module's switch ----


def umbrella(module):
    """The module's umbrella: <folder>/<module>.h, or <folder>/<module>/<module>.h when it sits in its own folder."""
    beside = ENGINE / (module + '.h')
    inside = ENGINE / module / (Path(module).name + '.h')
    return inside if not beside.exists() and inside.exists() else beside


def lua_files(module):
    path = Path(module)
    candidates = [ENGINE / path.parent / 'lua' / f'{path.name}_lua.h', ENGINE / module / f'{path.name}_lua.h',
                  ENGINE / path.parent / f'{path.name}_lua.h']
    return [c for c in candidates if c.exists()]


CHECK_INCLUDE = '#ifdef X4MP_RUST_SHELL_CHECK\n#include "{module}/rust_check.h"\n#endif\n'


def check_home(module):
    """The file whose end sees every C name of the module: its Lua file when it has one (core/gate.c includes it
    after the umbrella), else the umbrella."""
    luas = lua_files(module)
    return luas[-1] if luas else umbrella(module)


FOREIGN_INCLUDE = re.compile(r'^#include "([^"]+)"[^\n]*\n', re.M)


def foreign_run(body, module):
    """Where the umbrella includes OTHER modules in the middle of its body (pilot_present's own modules, which use
    its functions): (start, end) of the lines from the first such include to the end of the last; None when there
    is none. Only those includes, blank lines and comment lines may lie between them."""
    runs = [m for m in FOREIGN_INCLUDE.finditer(body) if not m.group(1).startswith(module + '/')]
    if not runs:
        return None
    start, end = runs[0].start(), runs[-1].end()
    for line in body[start:end].splitlines():
        stripped = line.strip()
        if stripped and not FOREIGN_INCLUDE.match(line + '\n') and not (stripped.startswith('/*')
                                                                        and stripped.endswith('*/')):
            raise SystemExit(f'{module}: code between the includes of other modules: {stripped}')
    return start, end


def unswitched(body, define):
    """The body without an earlier switch of this tool (one block, or two around the includes of other modules)."""
    opening = re.match(rf'#ifndef {define}\b[^\n]*\n', body)
    if not opening:
        return body
    body = body[opening.end():]
    middle = re.search(rf'#else\n#include "[^"]*/rust(_lua)?\.h"\n#endif\n(.*?)#ifndef {define}\n', body, re.S)
    if middle:
        own = re.compile(rf'#ifndef {define} /\* {re.escape(OWN_PART_NOTE)} \*/\n(.*?)#endif\n', re.S)
        span = own.sub(lambda m: m.group(1), middle.group(2))
        body = body[:middle.start()] + span + body[middle.end():]
    cut = body.rstrip().rfind('#endif')
    body = body[:cut]
    return re.sub(r'#else\n#include "[^"]*/rust(_lua)?\.h"\n?\s*$', '', body.rstrip() + '\n')


def own_parts_switched(includes, define, module):
    """The include span with the module's OWN parts inside it switched to the C build (`#ifndef define` .. `#endif`
    around each run of adjacent own includes); own parts named c_kept*.h / c_shared*.h stay in both builds (pilot_native
    keeps parts between pilot_stock.h and ui_reload_hold.h, and ports them one by one)."""
    out, run = [], []
    for line in includes.splitlines(keepends=True) + ['']:
        m = FOREIGN_INCLUDE.match(line)
        name = Path(m.group(1)).name if m else ''
        if m and m.group(1).startswith(module + '/') and not name.startswith(('c_kept', 'c_shared')):
            run.append(line)
            continue
        if run:
            out.append(f'#ifndef {define} /* {OWN_PART_NOTE} */\n' + ''.join(run) + '#endif\n')
            run = []
        out.append(line)
    return ''.join(out)


def switched(text, define, module, rust_include, with_check, note):
    """The file's text as the Rust switch wants it: `#ifndef define` (the C, then the type checks when this file
    holds them) `#else` the Rust part `#endif`; an older switch of this tool is rebuilt the same way. When the body
    includes other modules in its middle, those lines stay outside the switch, after the Rust part (they use the
    module's functions, which rust.h then gives): `#ifndef` the C before them `#else` the Rust part `#endif`, the
    includes (the module's own parts among them switched: own_parts_switched), `#ifndef` the C after them (and the
    checks) `#endif`."""
    top = re.match(r'(\s*/\*.*?\*/\s*\n)', text, re.S)
    head = top.group(1) if top else ''
    body = unswitched(text[len(head):], define)
    body = body.replace(CHECK_INCLUDE.format(module=module), '').rstrip() + '\n'
    check = CHECK_INCLUDE.format(module=module) if with_check else ''
    rust = f'#else\n#include "{rust_include}"\n#endif\n'
    run = foreign_run(body, module)
    if run is None:
        return f'{head}#ifndef {define} /* {note} */\n{body.rstrip()}\n{check}{rust}'
    before, includes, after = body[:run[0]], body[run[0]:run[1]], body[run[1]:]
    includes = own_parts_switched(includes, define, module)
    return (f'{head}#ifndef {define} /* {note} */\n{before.rstrip()}\n{rust}{includes}#ifndef {define}\n'
            f'{after.rstrip()}\n{check}#endif\n')


def wrapped(module):
    """The umbrella and each Lua file are switched as `wrap` writes them."""
    define = define_of(module)
    home = check_home(module)
    path = umbrella(module)
    text = path.read_text(encoding='utf-8')
    if text != switched(text, define, module, f'{module}/rust.h', home == path, UMBRELLA_NOTE.format(module=module)):
        return False
    for lua in lua_files(module):
        text = lua.read_text(encoding='utf-8')
        if text != switched(text, define, module, f'{module}/rust_lua.h', home == lua, LUA_NOTE.format(module=module)):
            return False
    return True


# Short notes: the switch line must stay within 110 columns for every module path (the ratchets count it).
UMBRELLA_NOTE = 'the C module; Rust: src/native/rust/engine'
LUA_NOTE = 'the C Lua methods; Rust: rust_lua.h'
OWN_PART_NOTE = 'an own part between other modules: C only'


def wrap(module):
    define = define_of(module)
    home = check_home(module)
    path = umbrella(module)
    text = path.read_text(encoding='utf-8')
    path.write_text(switched(text, define, module, f'{module}/rust.h', home == path, UMBRELLA_NOTE.format(module=module)),
                    encoding='utf-8', newline='\n')
    for lua in lua_files(module):
        text = lua.read_text(encoding='utf-8')
        lua.write_text(switched(text, define, module, f'{module}/rust_lua.h', home == lua, LUA_NOTE.format(module=module)),
                       encoding='utf-8', newline='\n')


# ---- the module's C interface ----

FUNCTION_DEF = re.compile(r'^[A-Za-z_][\w \t\*\(\),]*?\b(\w+)\s*\([^;{]*\)\s*\{', re.M)  # at column 0
FUNCTION_POINTER_STATIC = re.compile(r'^static\s+[\w\s\*]+\(\s*\*\s*(\w+)\s*\)\s*\(', re.M)
MACRO_DEF = re.compile(r'^\s*#\s*define\s+(\w+)', re.M)
TAG_DEF = re.compile(r'^\s*(?:typedef\s+)?(?:struct|enum|union)\s+(\w+)\s*\{', re.M)
KEYWORDS = {'if', 'for', 'while', 'switch', 'return', 'sizeof', 'static', 'const', 'volatile', 'struct', 'union',
            'enum', 'unsigned', 'signed', 'int', 'char', 'long', 'short', 'float', 'double', 'void', '_Thread_local'}


def statement(text, start):
    """The text from `start` to its first `;` outside brackets (None when a `{` body or EOF comes first at depth
    0 after a `(`: a function definition, which FUNCTION_DEF finds)."""
    depth, i = 0, start
    while i < len(text):
        ch = text[i]
        if ch == '"':
            i = text.index('"', i + 1) + 1 if '"' in text[i + 1:] else len(text)
            continue
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        elif ch == ';' and depth == 0:
            return text[start:i]
        i += 1
    return None


def without_brackets(text, opening, closing):
    """The text with every `opening..closing` group (nested) removed."""
    out, depth = [], 0
    for ch in text:
        if ch == opening:
            depth += 1
        elif ch == closing:
            depth = max(depth - 1, 0)
        elif depth == 0:
            out.append(ch)
    return ''.join(out)


def declared_name(declarator):
    """The name a declarator declares (`*names[4] = {..}` -> names); None when there is none."""
    declarator = declarator.split('=', 1)[0]
    declarator = without_brackets(declarator, '[', ']')
    words = [w for w in re.findall(r'[A-Za-z_]\w*', declarator) if w not in KEYWORDS]
    return words[-1] if words else None


def static_names(text):
    """Names of the file-scope statics (column 0), every declarator of `static int a, b = 1;`."""
    names = []
    for m in re.finditer(r'^static\b', text, re.M):
        body = statement(text, m.start())
        if body is None:
            continue
        head = without_brackets(body, '{', '}')   # a struct body and initializer lists go
        first = split_top(head, ',')[0] if head else ''
        if '(' in first.split('=', 1)[0]:
            continue                               # a function or a function pointer: other patterns
        for part in split_top(head, ','):
            name = declared_name(part)
            if name:
                names.append(name)
    return names


def typedef_names(text):
    """Names `typedef` declares: after a struct body, or the (*name) of a function pointer type."""
    names = []
    for m in re.finditer(r'\btypedef\b', text):
        body = statement(text, m.start())
        if body is None:
            continue
        head = without_brackets(body, '{', '}')
        pointer = re.search(r'\(\s*\*\s*(\w+)\s*\)\s*\(', head)
        if pointer:
            names.append(pointer.group(1))
            continue
        name = declared_name(head[len('typedef'):])
        if name:
            names.append(name)
    return names


def without_attributes(text):
    """The text without GNU attributes and declspecs (`__attribute__((unused))`), which stand before names."""
    out, i = [], 0
    for m in re.finditer(r'\b(?:__attribute__|__declspec)\s*\(', text):
        if m.start() < i:
            continue
        out.append(text[i:m.start()])
        i = matching(text, m.end() - 1, '(', ')') + 1
    out.append(text[i:])
    return ''.join(out)


def definitions(text):
    """{name: kind} of a C file's file-scope definitions (comments already stripped)."""
    names = {}
    text = without_attributes(text)
    for m in FUNCTION_DEF.finditer(text):
        if m.group(1) not in KEYWORDS:
            names.setdefault(m.group(1), 'function')
    for name in static_names(text):
        names.setdefault(name, 'variable')
    for m in FUNCTION_POINTER_STATIC.finditer(text):
        names.setdefault(m.group(1), 'variable')
    for m in MACRO_DEF.finditer(text):
        names.setdefault(m.group(1), 'macro')
    for name in typedef_names(text):
        names.setdefault(name, 'type')
    for m in TAG_DEF.finditer(text):
        names.setdefault(m.group(1), 'type')
    for m in re.finditer(r'\benum\b[^{;]*\{([^}]*)\}', text):
        for constant in re.findall(r'\b([A-Z][A-Z0-9_]+)\b\s*(?:=|,|$)', m.group(1)):
            names.setdefault(constant, 'enum value')
    return names


def module_files(module):
    files = [umbrella(module)]
    parts = ENGINE / module
    if parts.is_dir():
        files += sorted(p for p in parts.glob('*.h') if p.name not in ('rust.h', 'rust_check.h', 'rust_lua.h', 'rust_early.h'))  # c_shared.h counts
    files += lua_files(module)
    return list(dict.fromkeys(f for f in files if f.exists()))   # an umbrella inside the folder only once


def uses(module):
    own = module_files(module)
    names = {}
    for path in own:
        for name, kind in definitions(strip_comments(path.read_text(encoding='utf-8'))).items():
            names.setdefault(name, kind)
    own_set = {p.resolve() for p in own}
    users = {name: set() for name in names}
    pattern = re.compile(r'\b(' + '|'.join(map(re.escape, sorted(names, key=len, reverse=True))) + r')\b') if names else None
    for path in ENGINE.rglob('*'):
        if path.suffix not in ('.h', '.c') or path.resolve() in own_set or 'linux' in path.parts:
            continue
        if path.name in ('rust.h', 'rust_check.h', 'rust_lua.h') or path.parent == ENGINE / 'x4' and path.name.startswith('rust_'):
            continue
        text = strip_comments(path.read_text(encoding='utf-8', errors='replace'))
        for m in pattern.finditer(text) if pattern else ():
            users[m.group(1)].add(path.relative_to(ENGINE).as_posix())
    gate = strip_comments((ENGINE / 'core/gate.c').read_text(encoding='utf-8'))
    for name in names:
        if name.startswith('lua_') and re.search(r'\bMETHOD\(\s*' + re.escape(name[4:]) + r'\s*\)', gate):
            names[name] = 'lua'
            users[name].add('core/gate.c (METHOD list)')
    for name in sorted(n for n in names if users[n]):
        print(f'{names[name]:10s} {name:40s} {" ".join(sorted(users[name]))}')


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--write', action='store_true')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--wrap', metavar='MODULE')
    parser.add_argument('--uses', metavar='MODULE')
    args = parser.parse_args()
    if args.uses:
        uses(args.uses)
        return 0
    if args.wrap:
        if args.wrap not in dict(read_modules()):
            raise SystemExit(f'{args.wrap}: add "{args.wrap} c" to {MODULES.relative_to(ROOT)} first')
        wrap(args.wrap)
    apis, files = outputs()
    if args.write or args.wrap:
        for path, text in files.items():
            if not path.exists() or path.read_text(encoding='utf-8') != text:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(text, encoding='utf-8', newline='\n')
                print('wrote', path.relative_to(ROOT).as_posix())
        return 0
    if args.check:
        stale = [p for p, t in files.items() if not p.exists() or p.read_text(encoding='utf-8') != t]
        unwrapped = [a.module for a in apis if not wrapped(a.module)]
        for p in stale:
            print('stale:', p.relative_to(ROOT).as_posix(), '(run tools/dev/rust_shell.py --write)')
        for m in unwrapped:
            print('not wrapped:', m, '(run tools/dev/rust_shell.py --wrap', m + ')')
        return 1 if stale or unwrapped else 0
    parser.print_help()
    return 0


if __name__ == '__main__':
    sys.exit(main())
