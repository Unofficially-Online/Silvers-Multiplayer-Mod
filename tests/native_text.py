"""The native C sources as text for the tests: the same however the code is laid out in lines.

Tests that look for a piece of C in a module compare code(): the C tokens joined without blanks (one blank only
where two words or numbers meet, or where two signs would make another), comments and braces dropped, each
preprocessor directive on a line of its own. 'if(x) return 0;' and the formatter's 'if (x) {\\n    return 0;\\n}'
(tools/dev/native_format.py) both read 'if(x)return 0;'.

    has(source, needle)        needle's code is in source's code
    code(text, braces=False)   the layout-free text (braces=True keeps { and })
    function(source, name)     code() of the body of the first function definition called name
    module(path, lua=False)    a module's text with its own parts in place (an umbrella reads whole);
                               lua=True: also its Lua files (core/gate.c with its moved gate.* calls)
    x4_values(text)            the x4 library's constants written as their numbers (generated/facts.h)
"""
import functools
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/dev'))
import native_format  # noqa: E402

WORD = set('abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_')
PUNCTUATORS = set(native_format.PUNCTUATORS)


def _needs_blank(before, after):
    if before[-1] in WORD and after[0] in WORD:
        return True
    if before[-1] in WORD and after[0] in ('"', "'"):
        return True   # L"x" is a wide string, L "x" a name and a string
    joined = before[-1] + after[0]
    return any(p.startswith(joined) for p in PUNCTUATORS) and not before[-1] in ')]}' and not after[0] in '([{'


@functools.lru_cache(maxsize=256)
def _tokens(text):
    return tuple(native_format.tokens(text))


@functools.lru_cache(maxsize=256)
def code(text, braces=False):
    out = []
    last = before_last = ''
    for kind, value, _line in _tokens(text):
        if kind == 'comment':
            continue
        if kind == 'eod':
            out.append('\n')
            last = before_last = ''
            continue
        if not braces and value in ('{', '}'):
            continue
        object_like = value == '(' and before_last == 'define'   # '#define X (1)' is no '#define X(1)'
        if value == '(fn':
            value = '('
        if kind == 'directive' and last:
            out.append('\n')
        if last and (object_like or _needs_blank(last, value)):
            out.append(' ')
        out.append(value)
        before_last, last = last, value
    return ''.join(out)


def has(source, needle):
    return code(needle) in code(source)


def function(source, name):
    """code() of the body (without its outer braces) of the first definition of the function called name."""
    tokens = [t for t in _tokens(source) if t[0] != 'comment']
    for i, (kind, value, _line) in enumerate(tokens):
        if kind != 'name' or value != name or i + 1 >= len(tokens) or tokens[i + 1][1] != '(':
            continue
        depth = 0
        j = i + 1
        while j < len(tokens):
            if tokens[j][1] == '(':
                depth += 1
            elif tokens[j][1] == ')':
                depth -= 1
                if depth == 0:
                    break
            j += 1
        if j + 1 < len(tokens) and tokens[j + 1][1] == '{':
            depth = 0
            for k in range(j + 1, len(tokens)):
                if tokens[k][1] == '{':
                    depth += 1
                elif tokens[k][1] == '}':
                    depth -= 1
                    if depth == 0:
                        body = tokens[j + 2:k]
                        return code(_render(body))
    raise ValueError(f'no definition of {name}')


def _render(tokens):
    """Tokens back to text (one blank between each), for code()."""
    out = []
    for kind, value, _line in tokens:
        if kind == 'eod':
            out.append('\n')
        elif kind == 'directive':
            out.append('\n#')
        else:
            out.append(' ' + ('(' if value == '(fn' else value))
    return ''.join(out)


ENGINE = ROOT / 'src/native/engine'


def _lua_file(included):
    return '/lua/' in '/' + included or included.endswith('_lua.h')


def module(path, lua=False, _parts=None):
    """The text of a module with its own parts in place: each #include of a file in its parts folder is replaced
    by that file's text, read the same way. The parts folder is the one named after the module (<dir>/<stem>/
    beside <dir>/<stem>.h), or the module's own folder when the umbrella is <dir>/<stem>/<stem>.h. The module's
    second umbrellas (<dir>/<stem>_parts.h: its C parts in order; <dir>/<stem>_kept.h: the parts that stay C beside
    a Rust twin) are read in place the same way, their parts folder being the module's. With lua, an #include of a Lua file (in a lua/ folder, or
    named *_lua.h) is replaced too. A module without parts reads as its file."""
    path = Path(path)
    relative = path.relative_to(ENGINE)
    folder = relative.parent if relative.parent.name == relative.stem else relative.with_suffix('')
    parts = _parts or folder.as_posix() + '/'
    umbrellas = (parts[:-1] + '_parts.h', parts[:-1] + '_kept.h')
    lines = []
    for line in path.read_text(encoding='utf-8', errors='replace').splitlines(keepends=True):
        m = re.match(r'\s*#\s*include\s+"([^"]+)"', line)
        if m and (m.group(1).startswith(parts) or m.group(1) in umbrellas or (lua and _lua_file(m.group(1)))):
            text = module(ENGINE / m.group(1), lua, parts if m.group(1) in umbrellas else None)
            lines.append(text if text.endswith('\n') else text + '\n')
        else:
            lines.append(line)
    return ''.join(lines)


@functools.lru_cache(maxsize=1)
def _x4_constants():
    """X4 library constant -> its literal as src/native/engine/x4/generated/facts.h defines it."""
    facts = (ENGINE / 'x4/generated/facts.h').read_text(encoding='utf-8', errors='replace')
    return dict(re.findall(r'^#define (X4_\w+) ((?:0x[0-9a-fA-F]+|\d+)[uUlL]*)(?:\s|$)', facts, re.M))


def x4_values(text):
    """The text with each X4 library constant (X4_RVA_, X4_OFF_, X4_SLOT_, X4_<CLASS>_) written as the number the
    generated facts define for it: a test that reads a module's X4 numbers reads them the same once they are named."""
    names = _x4_constants()
    return re.sub(r'\bX4_\w+\b', lambda m: names.get(m.group(0), m.group(0)), text)
