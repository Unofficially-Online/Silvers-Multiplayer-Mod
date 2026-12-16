"""Status rows of the native gate: survey, dump and before/after compare (diagnostics/status_builder.h).

  survey OUT.tsv            every function that builds a key=value row into a caller's buffer: file, shape, fields
  dump-list                 writes diagnostics/tests/test_status_dump_list.h (a call of every row function, then the
                            null pass: each printed text pointer null once)
  convert [FUNCTION ...]    writes the builder calls for row functions (a dry run and its count without --write)
  variant --zig Z --out E   the test program with another code layout, for the before side of a proof
  dump --exe E --out DIR    runs the test program's status dump (diagnostics/tests/test_status_dump.h) on both X4 images, twice each
                            (--variant-exe: one run more of the variant)
  compare BEFORE AFTER      two dump folders: every row byte for byte (values that differ between the before runs are
                            clocks or addresses: compared by key only)

A status conversion is proven when compare finds no difference on both images. Nothing here runs X4.
"""
import argparse
import json
import os
import re
import subprocess
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ENGINE = ROOT/'src/native/engine'
# The engine's files in folders by purpose; before the move, one flat folder (lockstep_gate.c beside the modules).
FLAT = (ENGINE/'lockstep_gate.c').exists()
GATE_SOURCE = 'lockstep_gate.c' if FLAT else 'core/gate.c'
TEST_PROGRAM = 'test_lockstep_gate.c' if FLAT else 'core/tests/test_gate.c'
ROTATION_SOURCE = 'portable_rotation.c' if FLAT else 'determinism/float/portable_rotation.c'
STATUS_ROW_TEST = 'test_lockstep_status_row.h' if FLAT else 'diagnostics/tests/test_status_row.h'
DUMP_LIST = ENGINE/('test_lockstep_status_dump_list.h' if FLAT else 'diagnostics/tests/test_status_dump_list.h')
IMAGES = {'hotfix': r'C:\Program Files (x86)\Steam\steamapps\common\X4 Foundations\X4.exe',
          '900': r'C:\x4-900-pinned\X4.exe'}
IDLE_PRIORITY = 0x40   # builds
# The test program runs below normal: at idle, other builds starve its timed waits and its tests fail at random.
TEST_PRIORITY = 0x4000
DUMP_ATTEMPTS = 3   # runs of one dump before it counts as failed
CONVERSION = re.compile(r'%(?P<flags>[-+ #0]*)(?P<width>\*|\d+)?(?:\.(?P<precision>\*|\d+))?'
                        r'(?P<length>hh|h|ll|l|z|j|t|L|I64)?(?P<conversion>[diouxXcspfFeEgGaAn%])')
STRING = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
# Functions that build text into a buffer but are no status row.
NOT_ROWS = {'nat_soap_request',   # an HTTP request body
            'status_continue'}    # the builder's own


# ---- C scanning ----

def mask(text):
    """The text with comments and preprocessor lines blanked and the brackets inside literals replaced (offsets and
    line numbers kept), so brackets can be matched on it."""
    out = list(text)
    i = 0
    n = len(text)
    line_start = True
    while i < n:
        c = text[i]
        if line_start:
            j = i
            while j < n and text[j] in ' \t':
                j += 1
            if j < n and text[j] == '#':
                k = j
                while k < n:
                    if text[k] == '\n' and text[k-1] != '\\' and not (text[k-1] == '\r' and text[k-2] == '\\'):
                        break
                    if text.startswith('/*', k):
                        end = text.find('*/', k+2)
                        end = n if end < 0 else end+2
                        for m in range(k, end):
                            if out[m] != '\n':
                                out[m] = ' '
                        k = end
                        continue
                    if out[k] != '\n':
                        out[k] = ' '
                    k += 1
                i = k
                continue
            line_start = False
        if c == '\n':
            line_start = True
            i += 1
            continue
        if text.startswith('//', i):
            while i < n and text[i] != '\n':
                out[i] = ' '
                i += 1
            continue
        if text.startswith('/*', i):
            end = text.find('*/', i+2)
            end = n if end < 0 else end+2
            for m in range(i, end):
                if out[m] != '\n':
                    out[m] = ' '
            i = end
            continue
        if c in '"\'':
            i += 1
            while i < n and text[i] != c:
                if text[i] == '\\':
                    out[i] = '_'
                    i += 1
                if i < n and text[i] in '{}()[],;?:':
                    out[i] = '_'
                i += 1
            i += 1
            continue
        i += 1
    return ''.join(out)


def functions(text, masked=None):
    """Every top-level function definition: dict(name, result, params, start, body, end)."""
    m = masked if masked is not None else mask(text)
    depth = 0
    boundary = 0
    found = []
    i = 0
    n = len(m)
    while i < n:
        c = m[i]
        if c == '{' and depth == 0:
            header = m[boundary:i]
            close = re.search(r'\)\s*$', header)
            if close and not re.search(r'=\s*$', header):
                close = boundary+close.start()
                level = 0
                k = close
                while k >= boundary:
                    if m[k] == ')':
                        level += 1
                    elif m[k] == '(':
                        level -= 1
                        if level == 0:
                            break
                    k -= 1
                named = re.search(r'(\w+)\s*$', m[boundary:k])
                if named and named.group(1) not in ('if', 'while', 'for', 'switch', 'sizeof', '__attribute__', 'return'):
                    level = 0
                    j = i
                    while j < n:
                        if m[j] == '{':
                            level += 1
                        elif m[j] == '}':
                            level -= 1
                            if level == 0:
                                break
                        j += 1
                    result = m[boundary:boundary+named.start()]
                    result = re.sub(r'__attribute__\s*\(\(.*?\)\)', ' ', result)
                    result = ' '.join(w for w in result.split() if w not in ('static', 'inline', '__inline', '__forceinline'))
                    found.append({'name': named.group(1), 'result': result, 'params': text[k+1:close], 'start': boundary,
                                  'body': i, 'end': j+1})
                    i = j+1
                    boundary = i
                    continue
            depth += 1
        elif c == '{':
            depth += 1
        elif c == '}':
            depth -= 1
            if depth == 0:
                boundary = i+1
        elif c == ';' and depth == 0:
            boundary = i+1
        elif c == '\n' and depth == 0 and i+1 < n and m[i+1] == '#':
            boundary = i+1
        i += 1
    return found


def call_arguments(masked, text, open_paren):
    """The top-level argument texts of the call whose '(' is at open_paren, and the index of its ')'."""
    level = 0
    arguments = []
    start = open_paren+1
    k = open_paren
    while k < len(masked):
        c = masked[k]
        if c in '([{':
            level += 1
        elif c in ')]}':
            level -= 1
            if level == 0:
                arguments.append(text[start:k])
                return arguments, k
        elif c == ',' and level == 1:
            arguments.append(text[start:k])
            start = k+1
        k += 1
    return arguments, k


def split_params(params):
    """[(type, name)] of a parameter list; arrays as pointers."""
    result = []
    for p in params.split(','):
        p = ' '.join(p.split())
        if not p or p == 'void':
            continue
        array = re.match(r'(.*?)(\w+)\s*\[[^\]]*\]$', p)
        if array:
            result.append((array.group(1).strip()+' *', array.group(2)))
            continue
        named = re.match(r'(.*?)(\w+)$', p)
        if named and named.group(1).strip():
            result.append((named.group(1).strip(), named.group(2)))
        else:
            result.append((p, ''))
    return result


def output_parameter(params):
    """The index of the row buffer: the first non-const char * followed by its size; None if none."""
    for i in range(len(params)-1):
        kind, _ = params[i]
        if re.fullmatch(r'char\s*\*', kind) and re.fullmatch(r'size_t|unsigned|int|unsigned int|DWORD', params[i+1][0]):
            return i
    return None


def include_tree(start):
    """Every file the translation unit start includes, as paths from ENGINE (an include names a path from there, or
    from the including file's folder)."""
    seen = set()
    stack = [start]
    while stack:
        name = stack.pop()
        if name in seen or not (ENGINE/name).exists():
            continue
        seen.add(name)
        folder = Path(name).parent
        for found in re.finditer(r'^\s*#\s*include\s+"([^"]+)"', (ENGINE/name).read_text(encoding='utf-8', errors='replace'),
                                 re.M):
            included = found.group(1)
            beside = (folder/included).as_posix()
            stack.append(included if (ENGINE/included).exists() or not (ENGINE/beside).exists() else beside)
    return seen


def probed_methods():
    text = (ENGINE/STATUS_ROW_TEST).read_text(encoding='utf-8')
    return re.findall(r'X\((\w+)\)', text[text.index('#define SROW_METHODS(X)'):text.index('#define TEST_SROW_FAULTS')])


# ---- Survey ----

def row_functions(scope_linux=False):
    """Every function that builds a key=value row into its caller's buffer (and the Lua methods that build one)."""
    files = sorted(p for p in ENGINE.rglob('*') if p.suffix in ('.h', '.c') and not p.name.startswith('test_')
                   and (scope_linux or 'linux' not in p.relative_to(ENGINE).parts))
    rows = []
    lua_bodies = {}
    for path in files:
        relative = path.relative_to(ENGINE).as_posix()
        text = path.read_text(encoding='utf-8', errors='replace')
        masked = mask(text)
        for f in functions(text, masked):
            name = f['name']
            body = text[f['body']:f['end']]
            masked_body = masked[f['body']:f['end']]
            if name.startswith('lua_'):
                lua_bodies[name[4:]] = masked_body
            params = split_params(f['params'])
            out = output_parameter(params)
            out_name = params[out][1] if out is not None else None
            calls = []
            for found in re.finditer(r'\b(snprintf|sprintf|_snprintf)\s*\(', masked_body):
                arguments, _ = call_arguments(masked_body, body, found.end()-1)
                if len(arguments) < 3:
                    continue
                expression = arguments[2].strip()
                calls.append({'line': text.count('\n', 0, f['body']+found.start())+1, 'destination': arguments[0].strip(),
                              'format': ''.join(STRING.findall(expression)), 'format_expression': expression,
                              'arguments': len(arguments)-3, 'computed': not STRING.search(expression)})
            mine = [c for c in calls if out_name and re.match(r'\(?\s*%s\b' % re.escape(out_name), c['destination'])]
            keyed = [c for c in calls if re.search(r'\w=%', c['format'])]
            status_name = bool(re.search(r'_status(_\w+)?$', name)) or name.endswith('_row') or '_row_' in name
            if name in NOT_ROWS:
                continue
            built = bool(out_name and re.search(r'\bstatus_(?:begin|continue)\s*\(\s*%s\b' % re.escape(out_name), masked_body))
            tables = bool(re.search(r'\bp_lua_(?:createtable|setfield|rawseti|newtable)\s*\(', masked_body))
            if name.startswith('lua_') and re.search(r'\bstatus_(?:begin|continue)\s*\(', masked_body):
                rows.append(survey_row(relative, text, f, params, out, 'lua_inline', [], masked_body, body))
                rows[-1]['built'] = 'builder'
                rows[-1]['tables'] = tables
                continue
            if built:
                kind = 'status' if status_name else 'row'
                rows.append(survey_row(relative, text, f, params, out, kind, [], masked_body, body))
                rows[-1]['built'] = 'builder'
                rows[-1]['tables'] = tables
                continue
            if out_name and mine and any(re.search(r'\w=', c['format']) for c in mine):
                kind = 'status' if status_name else 'row'
            elif name.startswith('lua_') and keyed:
                kind = 'lua_inline'
            elif out_name and status_name and re.search(r'\b%s\s*\+' % re.escape(out_name), masked_body):
                kind = 'status_composed'
            else:
                continue
            used = mine if mine else keyed
            rows.append(survey_row(relative, text, f, params, out, kind, used, masked_body, body))
            rows[-1]['tables'] = tables
    probed = set(probed_methods())
    for r in rows:
        methods = sorted(m for m, b in lua_bodies.items() if re.search(r'\b%s\s*\(' % re.escape(r['function']), b))
        if r['kind'] == 'lua_inline':
            methods = [r['function'][4:]]
        r['lua_methods'] = ' '.join(methods) or '-'
        r['probed'] = 'probed' if any(m in probed for m in methods) else '-'
    return rows


def survey_row(relative, text, f, params, out, kind, used, masked_body, body):
    fields = 0
    literal_values = 0
    conversions = set()
    for c in used:
        fields += len(re.findall(r'(?:^|[\s,;(|])[A-Za-z_][\w.\[\]-]*=', c['format']))
        literal_values += len(re.findall(r'(?:^|\s)[A-Za-z_][\w.]*=(?!%)[^\s%]+', c['format']))
        conversions |= {m.group(0) for m in CONVERSION.finditer(c['format']) if m.group('conversion') != '%'}
    shape = []
    shape.append('single' if len(used) == 1 else 'chain%d' % len(used))
    if re.search(r'\b(for|while)\s*\(', masked_body) or re.search(r'\bdo\s*\{', masked_body):
        shape.append('loop')
    if re.search(r'\bif\s*\(', masked_body):
        shape.append('cond')
    if any('?' in c['format_expression'] for c in used):
        shape.append('ternary_format')
    if any(c['computed'] for c in used):
        shape.append('computed_format')
    if any(c['arguments'] >= 12 for c in used):
        shape.append('wide_args')
    longest = max((len(c['format']) for c in used), default=0)
    if longest >= 200:
        shape.append('giant')
    if re.search(r'Acquire(SRW|Critical)|EnterCriticalSection', masked_body):
        shape.append('lock')
    if literal_values:
        shape.append('literal_values')
    if out is not None:
        out_name = params[out][1]
        parts = sorted(set(re.findall(r'\b(\w+)\s*\(\s*%s\s*\+' % re.escape(out_name), masked_body)) - {'snprintf'})
        if parts:
            shape.append('calls:'+'+'.join(parts))
    answers = set()
    for answer in re.findall(r'\breturn\s+([^;]*);', body):
        answer = answer.strip()
        if re.search(r'\?\s*-1\s*:|:\s*-1\s*$', answer):
            answers.add('minus_one')
        elif re.search(r':\s*0\s*$', answer):
            answers.add('zero')
        elif re.fullmatch(r'\(int\)\s*\w+|\w+', answer) and answer not in ('0', '1'):
            answers.add('count')
        elif answer in ('0', '-1', '1'):
            answers.add(answer)
        else:
            answers.add('other')
    norm = re.sub(r'\s+', '', f['params'])
    if re.fullmatch(r'char\*\w+,size_t\w+', norm):
        signature = 'plain'
    elif kind == 'lua_inline':
        signature = 'lua'
    elif out is not None:
        signature = 'extra'
    else:
        signature = 'other'
    return {'file': relative, 'function': f['name'], 'kind': kind, 'signature': signature, 'result': f['result'],
            'params': ' '.join(f['params'].split()),
            'lines': '%d-%d' % (text.count('\n', 0, f['body'])+1, text.count('\n', 0, f['end'])+1),
            'snprintf': len(used), 'fields': fields, 'literal_values': literal_values, 'longest_format': longest,
            'max_args': max((c['arguments'] for c in used), default=0), 'returns': ','.join(sorted(answers)),
            'conversions': ' '.join(sorted(conversions)), 'shape': ','.join(shape), 'built': 'snprintf'}


def survey(args):
    rows = row_functions(args.linux)
    columns = ('file', 'function', 'kind', 'built', 'signature', 'lines', 'snprintf', 'fields', 'literal_values',
               'longest_format', 'max_args', 'returns', 'probed', 'lua_methods', 'conversions', 'shape')
    with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
        f.write('\t'.join(columns)+'\n')
        for r in rows:
            f.write('\t'.join(str(r[c]) for c in columns)+'\n')
    forms = Counter()
    for r in rows:
        forms.update(r['conversions'].split())
    print('%d functions in %d files: %d snprintf calls, %d fields, %d literal values; %d probed; %d conversion forms'
          % (len(rows), len(set(r['file'] for r in rows)), sum(r['snprintf'] for r in rows), sum(r['fields'] for r in rows),
             sum(r['literal_values'] for r in rows), sum(r['probed'] == 'probed' for r in rows), len(forms)))
    print('kinds', dict(Counter(r['kind'] for r in rows)), 'built by', dict(Counter(r['built'] for r in rows)))


# ---- The dump list ----

SCALAR = re.compile(r'(const\s+)?(uint64_t|int64_t|uint32_t|int32_t|uint16_t|uint8_t|unsigned|int|long|long long|unsigned long|'
                    r'unsigned long long|unsigned int|size_t|uintptr_t|char|unsigned char|LONG|LONG64|DWORD|ULONGLONG|BOOL|'
                    r'double|float|bool)$')


def argument_sets(params, out):
    """Argument lists (C text, with o and c for the buffer and its capacity) for one row function; None: not callable
    generically."""
    others = [(i, kind) for i, (kind, _) in enumerate(params) if i not in (out, out+1)]
    if any(re.search(r'\(\s*\*|_fn$|reader$|EXCEPTION_POINTERS|lua_State|\.\.\.', kind) for _, kind in others):
        return None
    scalars = [(i, kind) for i, kind in others if SCALAR.fullmatch(kind)]
    pointers = [(i, kind) for i, kind in others if not SCALAR.fullmatch(kind)]

    def value(kind, choice):
        bare = kind.replace('const ', '')
        if bare in ('double', 'float'):
            return '%s' % (1.25*(choice+1) if choice >= 0 else -3.5)
        if bare in ('char', 'unsigned char'):
            return "'%s'" % chr(ord('a')+max(choice, 0) % 26)
        if choice < 0:
            return '(%s)~0ull' % bare
        return '(%s)%d' % (bare, choice)

    def pointer(kind, pattern):
        if re.fullmatch(r'(const\s+)?char\s*\*', kind):
            return '"text%d"' % pattern if kind.startswith('const') else 'TEST_STATUS_DUMP_TEXT'
        if re.fullmatch(r'(const\s+)?char\s*\*\*', kind):
            return 'TEST_STATUS_DUMP_NAME'
        if re.fullmatch(r'const\s+scen_voice\s*\*', kind):
            return 'test_status_dump_voices()'
        return 'test_status_dump_record()'
    sets = []
    if len(scalars) >= 3:
        choices = [[i+3 for i in range(len(scalars))], [0]*len(scalars)]
    elif len(scalars) == 2:
        choices = [[0, 0], [1, 0], [0, 1], [2, 1], [-1, -1]]
    elif len(scalars) == 1:
        choices = [[0], [1], [2], [7], [-1]]
    else:
        choices = [[]]
    patterns = ['zero', 'pattern'] if pointers else ['none']
    for pattern in patterns:
        for choice in choices:
            values = {}
            for (i, kind), pick in zip(scalars, choice):
                values[i] = value(kind, pick)
            for i, kind in pointers:
                values[i] = pointer(kind, 1)
            values[out] = 'o'
            values[out+1] = 'c'
            label = ' '.join(values[i] for i, _ in scalars)
            if len(scalars) >= 3:   # many values: their kind, not each one (the label stays short)
                label = 'distinct' if choice[0] else 'zeros'
            sets.append((pattern, label, ', '.join(values[i] for i in range(len(params)))))
    return sets


# The null pass: a text the old "%s" printed may be a null pointer (a stage or reason not set yet), which snprintf
# writes as a word; the builder must write the same. The list calls each row function once more per file-scope text
# pointer it prints, with that pointer null, and once per const char * parameter, with that parameter null.
TEXT_POINTER = re.compile(r'^(?:static\s+)?(?:volatile\s+)?(?:const\s+)?char\s*\*\s*(?:volatile\s+)?(\w+)\s*'
                          r'(?:=[^;,]*)?((?:,\s*\*\s*(?:volatile\s+)?\w+\s*(?:=[^;,]*)?)*);', re.M)
# the builder calls that write a caller's text, and the places of their text arguments
BUILDER_TEXTS = {'status_text': (2,), 'status_word': (1,), 'status_append_text': (1,), 'status_key': (1,),
                 'status_key_join': (1, 2)}


def file_scope_texts(tree):
    """{name}: the assignable file-scope char pointers of the files in tree."""
    names = set()
    for name in tree:
        for found in TEXT_POINTER.finditer(mask((ENGINE/name).read_text(encoding='utf-8', errors='replace'))):
            names.add(found.group(1))
            names.update(re.findall(r'\*\s*(?:volatile\s+)?(\w+)', found.group(2) or ''))
    return names


def printed_texts(text, f, out_name, defined, depth=0):
    """The file-scope candidates a row function prints as text, as (name, function text, function): the builder's
    text arguments and its snprintf's %s arguments, also in the parts it hands its row (defined: name -> (text, f))."""
    body = text[f['body']:f['end']]
    masked = mask(body)
    found = []
    for call in re.finditer(r'\b(%s)\s*\(' % '|'.join(BUILDER_TEXTS), masked):
        arguments, _ = call_arguments(masked, body, call.end()-1)
        found += [arguments[i] for i in BUILDER_TEXTS[call.group(1)] if i < len(arguments)]
    parts = []
    for call in re.finditer(r'\b(\w+)\s*\(', masked):
        if call.group(1) in defined and not call.group(1).startswith('status_') and depth < 3:
            arguments, _ = call_arguments(masked, body, call.end()-1)
            params = defined[call.group(1)][1]['params']
            handed_row = any(re.fullmatch(r'&\s*\w+|row|status', a.strip()) for a in arguments) and \
                re.search(r'\bstatus_row\s*\*', params)
            # a part of the old (out, capacity) shape, given the row's end
            handed_buffer = output_parameter(split_params(params)) is not None and any(
                re.match(r'\(?\s*(?:status_at\s*\(|%s\b)' % re.escape(out_name or 'status_at'), a.strip())
                for a in arguments)
            if handed_row or handed_buffer:
                parts.append(call.group(1))
    for call in re.finditer(r'\bsnprintf\s*\(', masked):
        arguments, _ = call_arguments(masked, body, call.end()-1)
        if len(arguments) < 3 or not out_name or not re.match(r'\(?\s*%s\b' % re.escape(out_name), arguments[0].strip()):
            continue
        place = 3
        for conversion in CONVERSION.finditer(''.join(STRING.findall(arguments[2]))):
            if conversion.group('conversion') == '%':
                continue
            place += (conversion.group('width') == '*')+(conversion.group('precision') == '*')
            if conversion.group('conversion') == 's' and place < len(arguments):
                found.append(arguments[place])
            place += 1
    names = []
    for argument in found:
        bare = re.fullmatch(r'\(*\s*(\w+)\s*\)*', argument.strip())
        if bare and bare.group(1) not in [n for n, _, _ in names]:
            names.append((bare.group(1), text, f))
    for part in dict.fromkeys(parts):
        part_text, part_f = defined[part]
        part_params = split_params(part_f['params'])
        part_out = output_parameter(part_params)
        part_out_name = part_params[part_out][1] if part_out is not None else None
        for name, where_text, where in printed_texts(part_text, part_f, part_out_name, defined, depth+1):
            if name not in [n for n, _, _ in names]:
                names.append((name, where_text, where))
    return names


def declared_inside(text, f, name):
    """name is a parameter or a local of the function (it hides a file-scope pointer of that name)."""
    declaration = (r'\b(?!(?:return|else|case|goto|sizeof)\b)\w+\s*\**\s*(?:const\s+|volatile\s+)?%s\s*[=;,\[)]'
                   % re.escape(name))
    return re.search(declaration, f['params']+')') or re.search(declaration, mask(text[f['body']:f['end']]))


RUST_GUARD = re.compile(r'^\s*#\s*(ifndef|ifdef|if|elif|else|endif)\b\s*(\w*)', re.M)


def rust_only_guard(relative, name, cache={}):
    """The X4MP_RUST_<M> macro whose #ifndef holds the row function's C when no Rust shell (rust.h) gives the
    name in that build; None when the function is C in every build or the shell forwards it."""
    if cache.get('engine') != ENGINE:   # one tree per cache (tests point ENGINE elsewhere)
        cache.clear()
        cache['engine'] = ENGINE
        cache['shells'] = '\n'.join(p.read_text(encoding='utf-8', errors='replace')
                                    for p in sorted(ENGINE.rglob('rust.h')))
    if relative not in cache:
        path = ENGINE/relative
        cache[relative] = path.read_text(encoding='utf-8', errors='replace') if path.is_file() else ''
    text = cache[relative]
    found = re.search(r'^[^\n;#]*\b%s\s*\([^;{]*\)\s*\{' % re.escape(name), text, re.M)
    if not found or re.search(r'\b%s\s*\(' % re.escape(name), cache['shells']):
        return None
    stack = []
    for line in RUST_GUARD.finditer(text, 0, found.start()):
        word, macro = line.group(1), line.group(2)
        if word in ('ifndef', 'ifdef', 'if'):
            stack.append(macro if word == 'ifndef' and macro.startswith('X4MP_RUST_') else None)
        elif word in ('else', 'elif') and stack:
            stack[-1] = None
        elif word == 'endif' and stack:
            stack.pop()
    return next((m for m in reversed(stack) if m), None)


def guarded(r, statements):
    """statements under #ifndef X4MP_RUST_<M> when the row function is a C-only helper of a ported part."""
    guard = rust_only_guard(r['file'], r['function']) if 'file' in r else None
    return ['#ifndef %s' % guard]+statements+['#endif'] if guard else statements


def null_calls(rows, tree):
    """The null pass's calls, each as the statements of its own function: a file-scope text the row prints set to
    null around the call (and put back), or a const char * parameter given as null."""
    texts = file_scope_texts(tree)
    defined = {}
    # A generated forwarder such as rust.h can sort before status.h and hide every text in the C body.
    # Index the original definitions first, keeping forwarders as a fallback for names only they define.
    shells = {'rust.h', 'rust_lua.h', 'rust_check.h'}
    for name in sorted(tree, key=lambda path: (Path(path).name in shells, path)):
        source = (ENGINE/name).read_text(encoding='utf-8', errors='replace').replace('\r\n', '\n')
        for f in functions(source):
            defined.setdefault(f['name'], (source, f))
    for r in rows:
        params = split_params(r['params'])
        out = output_parameter(params)
        sets = argument_sets(params, out) if out is not None else None
        if not sets or r['function'] not in defined:
            continue
        source, f = defined[r['function']]
        pattern, label, arguments = sets[0]
        name = '%s(%s)' % (r['function'], label) if label else r['function']
        prepare = ['    test_status_dump_scratch_%s();' % pattern] if pattern != 'none' else []
        wrap = '((void)%s, 0)' if r['result'] == 'void' else '(%s != NULL)' if '*' in r['result'] else '%s'
        for text_name, where_text, where in printed_texts(source, f, params[out][1], defined):
            if text_name in texts and not declared_inside(where_text, where, text_name):
                yield guarded(r, ['    __typeof__(%s) const saved = %s;' % (text_name, text_name),
                                  '    %s = NULL;' % text_name]
                              + prepare+dump_call('%s null %s' % (name, text_name),
                                                  wrap % ('%s(%s)' % (r['function'], arguments)))
                              + ['    %s = saved;' % text_name])
        values = arguments.split(', ')
        for i, (kind, parameter) in enumerate(params):
            if re.fullmatch(r'const\s+char\s*\*', kind) and i not in (out, out+1):
                call = '%s(%s)' % (r['function'], ', '.join(values[:i]+['NULL']+values[i+1:]))
                yield guarded(r, prepare+dump_call('%s null %s' % (name, parameter or i), wrap % call))


DUMP_GROUP_LINES = 50   # lines per function of the dump list (under the ratchet's 60)
DUMP_COLUMNS = 110


def wrapped(first, rest, indent):
    """first + rest as lines of at most DUMP_COLUMNS, broken after the commas of rest."""
    line = first
    lines = []
    for piece in re.split(r'(?<=,) ', rest):
        if len(line)+len(piece) > DUMP_COLUMNS and line.strip():
            lines.append(line.rstrip())
            line = indent
        line += piece+' '
    lines.append(line.rstrip())
    return lines


def dump_call(name, call):
    """TEST_STATUS_DUMP("name", call); in lines of at most DUMP_COLUMNS."""
    one = '    TEST_STATUS_DUMP("%s", %s);' % (name, call)
    if len(one) <= DUMP_COLUMNS:
        return [one]
    return wrapped('    TEST_STATUS_DUMP("%s", ' % name, call+');', ' '*21)


def dump_functions(prefix, groups):
    """A function per group, and the function prefix() calling them, all under DUMP_GROUP_LINES lines."""
    lines = []
    names = []
    for number, group in enumerate(groups):
        names.append('%s_%d' % (prefix, number))
        lines.append('static __attribute__((noinline)) void %s(void) {' % names[-1])
        lines.extend(group)
        lines.append('}')
    parts = [names[i:i+DUMP_GROUP_LINES] for i in range(0, len(names), DUMP_GROUP_LINES)]
    tops = []
    for number, part in enumerate(parts):
        tops.append('%s_part_%d' % (prefix, number))
        lines.append('static void %s(void) {' % tops[-1])
        lines.extend('    %s();' % name for name in part)
        lines.append('}')
    lines.append('static void %s(void) {' % prefix)
    lines.extend('    %s();' % name for name in tops)
    lines.append('}')
    return lines


def dump_list_text():
    """The text of the dump list (LF ends) and the functions left out."""
    tree = include_tree(GATE_SOURCE)
    # in the order of the files: some diagnostic rows read state an earlier call left (both sides of a proof
    # regenerate the list on the same tree)
    found = [r for r in row_functions() if r['file'] in tree]
    rows = [r for r in found if r['kind'] != 'lua_inline']
    # the Lua methods that build a row themselves, asked with the numbers 0, 1 and 2 (a count, then rows)
    lua = sorted((r for r in found if r['kind'] == 'lua_inline' and not r.get('tables')
                  and re.fullmatch(r'lua_State\s*\*\s*\w+', r['params'])), key=lambda r: r['function'])
    lines = ['/* %s: generated by tools/dev/native_status_convert.py dump-list; do not edit.' % DUMP_LIST.name,
             ' * A call of every status row function of the gate TU (the status dump), then the null pass: each text a',
             ' * row prints from a file-scope pointer or a parameter given as null once. */',
             '']
    skipped = []
    groups = []
    current = []
    # each call in a function of its own: a call that faults returns there by longjmp, and no other call's values
    # may be kept in that function's registers across it
    ones = []
    calls = 0
    for r in rows:
        params = split_params(r['params'])
        out = output_parameter(params)
        sets = argument_sets(params, out) if out is not None else None
        if sets is None:
            skipped.append(r['function'])
            continue
        result = r['result']
        if result == 'void':
            wrap = '((void)%s, 0)'
        elif '*' in result:
            wrap = '(%s != NULL)'
        else:
            wrap = '%s'
        for pattern, label, arguments in sets:
            name = '%s(%s)' % (r['function'], label) if label else r['function']
            statement = []
            if pattern != 'none':
                name += ' '+pattern
                statement.append('    test_status_dump_scratch_%s();' % pattern)
            statement += dump_call(name, wrap % ('%s(%s)' % (r['function'], arguments)))
            statement = guarded(r, statement)   # a C-only helper of a ported part: only where its C is
            one = 'test_status_dump_one_%d' % calls
            calls += 1
            ones += ['static __attribute__((noinline)) void %s(void) {' % one]+statement+['}']
            if len(current) >= DUMP_GROUP_LINES:
                groups.append(current)
                current = []
            current.append('    %s();' % one)
    # the null pass, after every other row call (their labels and order stay as they were)
    for statements in null_calls(rows, tree):
        one = 'test_status_dump_one_%d' % calls
        calls += 1
        ones += ['static __attribute__((noinline)) void %s(void) {' % one]+statements+['}']
        if len(current) >= DUMP_GROUP_LINES:
            groups.append(current)
            current = []
        current.append('    %s();' % one)
    if current:
        groups.append(current)
    # the Lua methods in a phase of their own, after the rows: some change state a row function reads
    lua_groups = []
    current = []
    for r in lua:
        for number in (0, 1, 2):
            statement = wrapped('    test_status_dump_lua_number(',
                                '"%s(%d)", %s, %d);' % (r['function'][4:], number, r['function'], number), ' '*32)
            if len(current)+len(statement) > DUMP_GROUP_LINES:
                lua_groups.append(current)
                current = []
            current += statement
    if current:
        lua_groups.append(current)
    lines += ones
    lines += dump_functions('test_status_dump_calls', groups)
    lines += dump_functions('test_status_dump_lua_calls', lua_groups)
    lines += wrapped('/* Not callable without hand-made arguments (function pointers, exception records): ',
                     ', '.join(skipped or ['-'])+' */', ' * ')
    return '\n'.join(lines)+'\n', len(rows)-len(skipped), skipped


def dump_list(args):
    text, count, skipped = dump_list_text()
    if args.check:
        have = DUMP_LIST.read_text(encoding='utf-8').replace('\r\n', '\n') if DUMP_LIST.exists() else ''
        if have != text:
            sys.exit('%s is not what dump-list writes now: run tools/dev/native_status_convert.py dump-list'
                     % DUMP_LIST.name)
        print('%s is current' % DUMP_LIST.name)
        return
    DUMP_LIST.write_text(text, encoding='utf-8')
    print('%s: %d functions, %d calls, %d skipped (%s)' % (DUMP_LIST.name, count, text.count('TEST_STATUS_DUMP('),
                                                           len(skipped), ' '.join(skipped)))


# ---- Conversion: snprintf rows into builder calls ----

class Hand(Exception):
    """This function needs a hand conversion; the message says why."""


SEPARATORS = ' ;,|'
KEY_CHARACTERS = re.compile(r'[A-Za-z0-9_.\[\]\-@>/+#:()]+')
# conversion -> (appender, extra arguments); anything else goes through the format escape hatch
APPENDERS = {
    '%u': ('uint', ''), '%lu': ('uint', ''), '%d': ('int', ''), '%i': ('int', ''), '%ld': ('int', ''),
    '%llu': ('u64', ''), '%zu': ('u64', ''), '%lld': ('i64', ''),
    '%x': ('hex', ''), '%lx': ('hex', ''), '%llx': ('hex_u64', ''), '%016llx': ('hex64', ''),
    '%c': ('char', ''), '%s': ('text', ''), '%f': ('fixed', ', 6'), '%g': ('general', ', 6'),
}
# the casts each appender's parameter makes redundant
NATURAL_CASTS = {
    'uint': ('unsigned', 'unsigned int', 'uint32_t', 'unsigned long'),
    'int': ('int', 'long', 'int32_t'),
    'u64': ('unsigned long long', 'uint64_t', 'ULONGLONG', 'size_t'),
    'i64': ('long long', 'int64_t', 'LONG64', 'LONGLONG'),
    'hex': ('unsigned', 'unsigned int', 'uint32_t', 'unsigned long'),
    'hex_u64': ('unsigned long long', 'uint64_t', 'ULONGLONG'),
    'hex64': ('unsigned long long', 'uint64_t', 'ULONGLONG'),
    'hex_digits': ('unsigned', 'unsigned int', 'uint32_t', 'unsigned long'),
    'hex_u64_digits': ('unsigned long long', 'uint64_t', 'ULONGLONG'),
    'char': ('char',),
    'text': ('const char *', 'char *'),
    'fixed': ('double',),
    'general': ('double',),
}


def appender(conversion):
    """(appender name, extra argument text) for one conversion; None for the escape hatch."""
    if conversion in APPENDERS:
        return APPENDERS[conversion]
    m = CONVERSION.fullmatch(conversion)
    if m.group('flags') == '0' and m.group('width') and m.group('width') != '*' and not m.group('precision'):
        if m.group('conversion') == 'x' and m.group('length') in (None, 'l'):
            return 'hex_digits', ', %d' % int(m.group('width'))
        if m.group('conversion') == 'x' and m.group('length') == 'll':
            return 'hex_u64_digits', ', %d' % int(m.group('width'))
    if not m.group('flags') and not m.group('width') and m.group('precision') and m.group('precision') != '*' \
            and not m.group('length'):
        if m.group('conversion') == 'f':
            return 'fixed', ', %d' % int(m.group('precision'))
        if m.group('conversion') == 'g':
            return 'general', ', %d' % int(m.group('precision'))
    return None


def format_units(literal):
    """A C string literal's content as units: ('text', raw escaped text of one character) or ('conversion', spec)."""
    units = []
    i = 0
    while i < len(literal):
        c = literal[i]
        if c == '\\':
            m = re.match(r'\\(x[0-9a-fA-F]+|[0-7]{1,3}|.)', literal[i:])
            units.append(('text', m.group(0)))
            i += len(m.group(0))
        elif c == '%':
            m = CONVERSION.match(literal, i)
            if not m:
                raise Hand('a format this tool does not read: %r' % literal[i:i+8])
            if m.group('conversion') == '%':
                units.append(('text', '%'))
            elif m.group('conversion') == 'n':
                raise Hand('%n in a format')
            else:
                units.append(('conversion', m.group(0)))
            i = m.end()
        else:
            units.append(('text', c))
            i += 1
    return units


def is_key_start(units, i):
    """A separator character at i that starts a key=value field (ident= follows)."""
    j = i+1
    while j < len(units) and units[j][0] == 'text' and re.fullmatch(r'[A-Za-z0-9_.]', units[j][1]):
        j += 1
    return j > i+1 and j < len(units) and units[j] == ('text', '=')


def split_words(units):
    """[(separator before or '', [units])]: spaces separate always, ; , | only before a key."""
    words = []
    current = []
    before = ''
    for i, unit in enumerate(units):
        if unit[0] == 'text' and unit[1] in SEPARATORS and (unit[1] == ' ' or is_key_start(units, i)):
            words.append((before, current))
            current = []
            before = unit[1]
            continue
        current.append(unit)
    words.append((before, current))
    return words


def strip_cast(argument, kind):
    """The argument without an outermost cast the appender's parameter makes redundant."""
    argument = argument.strip()
    m = re.match(r'\(\s*([A-Za-z_][\w\s]*?\**)\s*\)\s*', argument)
    if not m:
        return argument
    cast = ' '.join(m.group(1).split())
    rest = argument[m.end():]
    if cast not in NATURAL_CASTS.get(kind, ()):
        return argument
    if not re.fullmatch(r'(\(.*\)|[A-Za-z_][\w]*(\s*(\.|->)\s*\w+|\s*\[[^\[\]]*\])*(\s*\([^()]*\))?)', rest, re.S):
        return argument   # the cast binds tighter than the rest of the argument: kept
    if rest.startswith('(') and rest.endswith(')'):
        inner = rest[1:-1]
        depth = 0
        whole = True
        for k, ch in enumerate(inner):
            depth += ch == '('
            depth -= ch == ')'
            if depth < 0:
                whole = False
                break
        if whole and depth == 0:
            rest = inner.strip()
    return rest


def simple_argument(argument):
    """No call and no side effect: evaluating it past a cut changes nothing."""
    bare = re.sub(r'\bsizeof\s*\(', '(', argument)
    bare = re.sub(r'\(\s*(const\s+)?(unsigned\s+|signed\s+)?(long\s+long|long|int|char|short|double|float|size_t|'
                  r'u?int\d+_t|uintptr_t|ULONGLONG|LONG64|DWORD)\s*\**\s*\)', ' ', bare)
    return not re.search(r'\w\s*\(|\+\+|--|[^=!<>]=[^=]', bare)


class Emitter:
    """Builder statements for the snprintf calls of one function."""

    def __init__(self, row, floats=()):
        self.row = row
        self.floats = set(floats)   # local double and float names: a cast of one stays, for the reader
        self.separator = ' '
        self.items_known = False
        self.literals = []
        self.simple = True

    def text(self, units):
        return '"%s"' % ''.join(u[1] for u in units)

    def value_call(self, conversion, argument, key=None):
        found = appender(conversion)
        if not simple_argument(argument):
            self.simple = False
        if found is None:
            if key is None:
                return 'status_append_format(&%s, "%s", %s);' % (self.row, conversion, argument.strip())
            return 'status_format(&%s, "%s", "%s", %s);' % (self.row, key, conversion, argument.strip())
        name, extra = found
        flag = re.fullmatch(r'\s*(?:!!\s*([\w.\[\]>-]+)|([\w.\[\]>-]+)\s*!=\s*0)\s*', argument)
        if key is not None and conversion == '%u' and flag:
            return 'status_flag(&%s, "%s", %s);' % (self.row, key, flag.group(1) or flag.group(2))
        value = strip_cast(argument, name)
        if value in self.floats:
            value = argument.strip()
        if name == 'char' and value != argument.strip():
            value = argument.strip()
        if key is None:
            return 'status_append_%s(&%s, %s%s);' % (name, self.row, value, extra)
        return 'status_%s(&%s, "%s", %s%s);' % (name, self.row, key, value, extra)

    def appends(self, units, arguments):
        lines = []
        pending = []
        for unit in units:
            if unit[0] == 'text':
                pending.append(unit)
                continue
            if pending:
                lines.append('status_append_text(&%s, %s);' % (self.row, self.text(pending)))
                pending = []
            lines.append(self.value_call(unit[1], arguments.pop(0)))
        if pending:
            lines.append('status_append_text(&%s, %s);' % (self.row, self.text(pending)))
        return lines

    def word(self, units, arguments):
        """One item: a key=value field, a bare word, or a word with values."""
        lines = []
        equal = units.index(('text', '=')) if ('text', '=') in units else -1
        key_units = units[:equal] if equal > 0 else None
        if key_units and all(u[0] == 'text' for u in key_units) \
                and KEY_CHARACTERS.fullmatch(''.join(u[1] for u in key_units)):
            key = ''.join(u[1] for u in key_units)
            value = units[equal+1:]
            if not value:
                return ['status_key(&%s, "%s");' % (self.row, key)]
            if len(value) == 1 and value[0][0] == 'conversion':
                return [self.value_call(value[0][1], arguments.pop(0), key)]
            if all(u[0] == 'text' for u in value):
                self.literals.append('%s=%s' % (key, ''.join(u[1] for u in value)))
                return ['status_text(&%s, "%s", %s);' % (self.row, key, self.text(value))]
            lines.append('status_key(&%s, "%s");' % (self.row, key))
            return lines+self.appends(value, arguments)
        if key_units and len(key_units) >= 2 and key_units[-1] == ('conversion', '%u') \
                and all(u[0] == 'text' for u in key_units[:-1]) \
                and KEY_CHARACTERS.fullmatch(''.join(u[1] for u in key_units[:-1])):
            prefix = ''.join(u[1] for u in key_units[:-1])
            index = arguments.pop(0)
            if not simple_argument(index):
                self.simple = False
            lines.append('status_key_indexed(&%s, "%s", %s);' % (self.row, prefix, strip_cast(index, 'uint')))
            value = units[equal+1:]
            if len(value) == 1 and value[0][0] == 'conversion':
                return lines+self.appends(value, arguments)
            return lines+self.appends(value, arguments)
        if key_units == [('conversion', '%s')]:
            name = arguments.pop(0)
            if not simple_argument(name):
                self.simple = False
            return ['status_key(&%s, %s);' % (self.row, name.strip())]+self.appends(units[equal+1:], arguments)
        if key_units and len(key_units) >= 2 and key_units[0] == ('conversion', '%s') \
                and all(u[0] == 'text' for u in key_units[1:]) \
                and KEY_CHARACTERS.fullmatch(''.join(u[1] for u in key_units[1:])):
            name = arguments.pop(0)
            if not simple_argument(name):
                self.simple = False
            lines.append('status_key_join(&%s, %s, %s);' % (self.row, name.strip(), self.text(key_units[1:])))
            return lines+self.appends(units[equal+1:], arguments)
        if all(u[0] == 'text' for u in units):
            return ['status_word(&%s, %s);' % (self.row, self.text(units))]
        return ['status_separate(&%s);' % self.row]+self.appends(units, arguments)

    def call(self, units, arguments, starts, straight):
        """The lines for one snprintf. starts: it begins the row; straight: not inside a condition or loop."""
        arguments = list(arguments)
        words = split_words(units)
        lines = []
        if units and units[-1][0] == 'text' and units[-1][1] in SEPARATORS and len(words) > 1 and not words[-1][1]:
            raise Hand('a format that ends with its separator')
        for number, (before, word) in enumerate(words):
            if not word and number == 0 and before == '':
                continue
            if not word:
                raise Hand('two separators in a row')
            if number == 0 and not starts and before == '':
                lines += self.appends(word, arguments)   # continues the value before it
                continue
            if before and before != self.separator:
                if not straight:
                    raise Hand('the separator changes inside a condition or loop')
                lines.append('status_separator(&%s, "%s");' % (self.row, before))
                self.separator = before
            if number == 0 and not starts and not self.items_known:
                raise Hand('a part with a separator where the row may have no item yet')
            lines += self.word(word, arguments)
            self.items_known = True
        if arguments:
            raise Hand('more arguments than conversions')
        return lines


def literal_format(expression):
    """The format's text if it is string literals only."""
    rest = STRING.sub('', expression).strip()
    if rest:
        raise Hand('a format built at run time or with a macro: %s' % ' '.join(expression.split())[:80])
    return ''.join(STRING.findall(expression))


def statement_context(masked, start):
    """('if'|'for'|'while'|'else'|None, the end of the header) for an unbraced statement body at start."""
    k = start-1
    while k >= 0 and masked[k] in ' \t\r\n':
        k -= 1
    if k >= 3 and masked[k-3:k+1] == 'else' and (k < 4 or not (masked[k-4].isalnum() or masked[k-4] == '_')):
        return 'else', k+1
    if k >= 0 and masked[k] == ')':
        level = 0
        j = k
        while j >= 0:
            if masked[j] == ')':
                level += 1
            elif masked[j] == '(':
                level -= 1
                if level == 0:
                    break
            j -= 1
        word = re.search(r'(\w+)\s*$', masked[:j])
        if word and word.group(1) in ('if', 'for', 'while'):
            return word.group(1), k+1
    return None, None


def block_depth(masked, position):
    depth = 0
    for c in masked[:position]:
        depth += c == '{'
        depth -= c == '}'
    return depth


def inside_loop_or_condition(masked, position):
    """The statement at position (in a function body starting with '{') is not on the function's straight path."""
    if block_depth(masked, position) > 1:
        return True
    kind, _ = statement_context(masked, position)
    return kind is not None


def layout(text, start, end, lines, braces):
    """text with [start, end) replaced by lines, one per line at the indentation of start's line."""
    line_start = text.rfind('\n', 0, start)+1
    indent = re.match(r'[ \t]*', text[line_start:]).group(0)
    before = text[line_start:start].strip()
    line_end = text.find('\n', end)
    line_end = len(text) if line_end < 0 else line_end
    after = text[end:line_end].strip()
    opened = before.count('{') > before.count('}')
    outer = indent
    if opened:
        indent += '    '
    inner = indent+'    ' if braces else indent
    block = ('\n'+inner).join(lines)
    if braces:
        block = '{\n'+inner+block+'\n'+indent+'}'
    elif before:
        block = '\n'+indent+block
    if after and not after.startswith('//') and not after.startswith('/*'):
        block += '\n'+(outer if opened and after.startswith('}') else indent)
    return text[:start]+block+text[end:]


def layout_body(text, header_end, end, lines):
    """An unbraced body of if/else/for/while, [header_end, end), replaced by a braced block of lines."""
    line_start = text.rfind('\n', 0, header_end-1)+1
    indent = re.match(r'[ \t]*', text[line_start:]).group(0)
    line_end = text.find('\n', end)
    line_end = len(text) if line_end < 0 else line_end
    after = text[end:line_end].strip()
    block = ' {\n'+''.join(indent+'    '+line+'\n' for line in lines)+indent+'}'
    if after and not after.startswith('//') and not after.startswith('/*'):
        block += '\n'+indent
    return text[:header_end]+block+text[end:]


def builder_block_is_plain(block):
    """Every statement of the block is a builder call whose arguments have no call and no side effect."""
    lines = [line.strip() for line in block.strip().split('\n') if line.strip()]
    if not lines:
        return False
    for line in lines:
        m = re.fullmatch(r'status_\w+\(&\w+(?:,\s*"(?:[^"\\]|\\.)*")?(.*)\);', line)
        if not m or not simple_argument(m.group(1)):
            return False
    return True


def drop_fits_guards(work, fits):
    """if (x && status_fits(&row)) { calls } -> if (x) { calls }; if (status_fits(&row)) { calls } -> calls."""
    position = 0
    while True:
        wmask = mask(work)
        m = re.compile(r'\bif\s*\(').search(wmask, position)
        if not m:
            return work
        open_paren = m.end()-1
        _, close = call_arguments(wmask, work, open_paren)
        brace = re.compile(r'\s*\{').match(wmask, close+1)
        condition = work[open_paren+1:close]
        if not brace or fits not in condition:
            position = m.end()
            continue
        level = 0
        k = brace.end()-1
        while k < len(wmask):
            level += wmask[k] == '{'
            level -= wmask[k] == '}'
            if level == 0:
                break
            k += 1
        block = work[brace.end():k]
        if re.match(r'\s*else\b', wmask[k+1:]) or not builder_block_is_plain(block):
            position = m.end()
            continue
        rest = condition.replace(fits, '').strip()
        rest = re.sub(r'^&&\s*|\s*&&$', '', rest).strip()
        rest = re.sub(r'&&\s*&&', '&&', rest)
        if rest:
            work = work[:open_paren+1]+rest+work[close:]
            position = m.end()
            continue
        line_start = work.rfind('\n', 0, m.start())+1
        indent = re.match(r'[ \t]*', work[line_start:]).group(0)
        lines = [line.strip() for line in block.strip().split('\n') if line.strip()]
        work = work[:m.start()]+('\n'+indent).join(lines)+work[k+1:]
        position = m.start()


def convert_function(text, f, params):
    """The function's new text (from its start to its end) or Hand."""
    out_index = output_parameter(params)
    if out_index is not None:
        out = params[out_index][1]
        capacity = params[out_index+1][1]
    else:
        # a Lua method that builds its row in a buffer of its own: char out[N]; snprintf(out, sizeof(out), ...)
        local = re.search(r'\bchar\s+(\w+)\s*\[[^\]]+\]\s*;', mask(text[f['body']:f['end']]))
        if not f['name'].startswith('lua_') or not local:
            raise Hand('no row buffer parameter')
        out = local.group(1)
        capacity = 'sizeof(%s)' % out
    head = text[f['start']:f['body']]
    body = text[f['body']:f['end']]
    masked = mask(body)
    row = 'row' if not re.search(r'\brow\b', masked) else 'status'
    if re.search(r'\b%s\b' % row, masked):
        raise Hand('no free name for the row')
    calls = []
    for found in re.finditer(r'\b(v?snprintf|sprintf|strcpy|strcat|memcpy|strncpy|memmove)\s*\(', masked):
        arguments, close = call_arguments(masked, body, found.end()-1)
        destination = ' '.join(arguments[0].split())
        if not re.search(r'\b%s\b' % re.escape(out), destination):
            continue
        if found.group(1) != 'snprintf':
            raise Hand('%s into the row' % found.group(1))
        size = ' '.join(arguments[1].split())
        if destination == out or destination == '&%s[0]' % out:
            if size != capacity:
                raise Hand('the row starts with another size: %s' % size)
            calls.append({'start': found.start(), 'end': close+1, 'kind': 'start', 'arguments': arguments})
            continue
        m = re.fullmatch(r'(?:%s\s*\+\s*(?:\(size_t\)\s*)?(\w+)|&%s\[(\w+)\])' % (re.escape(out), re.escape(out)), destination)
        if not m:
            raise Hand('a write into the row at %s' % destination)
        calls.append({'start': found.start(), 'end': close+1, 'kind': 'append', 'variable': m.group(1) or m.group(2),
                      'size': size, 'arguments': arguments})
    if not calls:
        raise Hand('no snprintf into the row (a row made of parts)')
    variables = {c['variable'] for c in calls if c['kind'] == 'append'}
    starts = [c for c in calls if c['kind'] == 'start']
    if not starts:
        # every write at out + n (one row per loop pass, each counted on): no row to declare, and the answer is the
        # bytes of the whole rows, not one row's length
        raise Hand('rows written only at %s + a length (no first write at %s)' % (out, out))
    work = body
    for number in range(len(calls)-1, -1, -1):
        c = calls[number]
        work = work[:c['start']]+'@%d@' % number+work[c['end']:]
    wmask = mask(work)
    if not variables:
        found = re.search(r'\b(\w+)\s*\+?=\s*@\d+@', wmask)
        variables = {found.group(1)} if found and found.group(1) != 'return' else set()
    if len(variables) > 1:
        raise Hand('more than one length variable: %s' % ' '.join(sorted(variables)))
    var = variables.pop() if variables else None
    for c in calls:
        if c['kind'] == 'append':
            size = c['size']
            if not re.fullmatch(r'\(?\s*(?:\(size_t\)\s*)?\(?%s\s*-\s*(?:\(size_t\)\s*)?%s\)?\s*\)?' % (re.escape(capacity), var),
                                size):
                raise Hand('an append with the size %s' % size)
    v = re.escape(var) if var else r'\b_no_variable_\b'
    cap = re.escape(capacity)
    nonempty = {}
    for number, c in enumerate(calls):
        units = format_units(literal_format(c['arguments'][2]))
        c['units'] = units
        nonempty[number] = any(u[0] == 'text' for u in units)
    first_nonempty = all(nonempty[calls.index(c)] for c in starts)

    def substitute(pattern, replacement, flags=0):
        nonlocal work, wmask
        while True:
            m = re.search(pattern, wmask, flags)
            if not m:
                return
            new = replacement(m) if callable(replacement) else replacement
            work = work[:m.start()]+new+work[m.end():]
            wmask = mask(work)

    fits = 'status_fits(&%s)' % row
    answered_end = set()   # rows started and answered in one return: return (n=snprintf(...))>0 && n<size?n:0;
    answered_count = set()   # a part appended and its count answered: return n+snprintf(out+n,...);

    def answer_end(m):
        answered_end.add(int(m.group(1)))
        return 'return @%s@;' % m.group(1)

    def answer_count(m):
        answered_count.add(int(m.group(1)))
        return 'return @%s@;' % m.group(1)
    if var:
        substitute(r'\breturn\s*\(\s*%s\s*=\s*@(\d+)@\s*\)\s*>\s*0\s*&&\s*\(size_t\)\s*%s\s*<\s*%s\s*\?\s*%s\s*:\s*0\s*;'
                   % (v, v, cap, v), answer_end)
        substitute(r'\breturn\s+(?:\(int\)\s*)?%s\s*\+\s*(?:\(int\)\s*)?@(\d+)@\s*;' % v, answer_count)
        substitute(r'\breturn\s+%s\s*>\s*0\s*&&\s*\(size_t\)\s*%s\s*<\s*%s\s*\?\s*(\(int\)\s*)?%s\s*:\s*0\s*;' % (v, v, cap, v),
                   'return status_end(&%s);' % row)
        substitute(r'\breturn\s+%s\s*<\s*0\s*\|\|\s*\(size_t\)\s*%s\s*>=\s*%s\s*\?\s*-1\s*:\s*(\(int\)\s*)?%s\s*;' % (v, v, cap, v),
                   'return status_end_or_negative(&%s);' % row)
        # the size as (size_t)n < size, or as n < (int)size
        less = r'(?:\(size_t\)\s*%s\s*<\s*%s|(?<![\w.>])%s\s*<\s*\(int\)\s*%s)(?!\w)' % (v, cap, v, cap)
        not_less = r'(?:\(size_t\)\s*%s\s*>=\s*%s|(?<![\w.>])%s\s*>=\s*\(int\)\s*%s)(?!\w)' % (v, cap, v, cap)
        if first_nonempty:
            substitute(r'\b%s\s*>\s*0\s*&&\s*%s' % (v, less), fits)
            substitute(r'\b%s\s*<=\s*0\s*\|\|\s*%s' % (v, not_less), '!'+fits)
        substitute(r'\b%s\s*>=\s*0\s*&&\s*%s' % (v, less), fits)
        substitute(r'\b%s\s*<\s*0\s*\|\|\s*%s' % (v, not_less), '!'+fits)
        substitute(less, fits)
        substitute(not_less, '!'+fits)
        substitute(r'\breturn\s+%s\s*\?\s*(\(int\)\s*)?%s\s*:\s*0\s*;' % (re.escape(fits), v), 'return status_end(&%s);' % row)
        substitute(r'\breturn\s+%s\s*\?\s*(\(int\)\s*)?%s\s*:\s*-1\s*;' % (re.escape(fits), v),
                   'return status_end_or_negative(&%s);' % row)
        substitute(r'\breturn\s+!%s\s*\?\s*-1\s*:\s*(\(int\)\s*)?%s\s*;' % (re.escape(fits), v),
                   'return status_end_or_negative(&%s);' % row)
        substitute(r'\breturn\s+(\(int\)\s*)?%s\s*;' % v, 'return status_length(&%s);' % row)
        # a Lua method pushes the count where it is a value (its tests are rewritten above)
        substitute(r'\bp_lua_pushlstring\s*\(\s*(\w+)\s*,\s*%s\s*,\s*\(size_t\)\s*%s\s*\)' % (re.escape(out), v),
                   lambda m: 'p_lua_pushlstring(%s, %s, (size_t)status_length(&%s))' % (m.group(1), out, row))
    floats = set()
    for declaration in re.findall(r'\b(?:double|float)\s+([^;]+);', masked):
        while re.search(r'\([^()]*\)', declaration):
            declaration = re.sub(r'\([^()]*\)', '', declaration)   # the calls of the initial values
        floats.update(re.findall(r'(?:^|,)\s*(\w+)', declaration))
    emitter = Emitter(row, floats)
    ends = set(re.findall(r'status_(end|end_or_negative|length)\(&', wmask))
    # the statements, first to last
    order = sorted(range(len(calls)), key=lambda k: wmask.index('@%d@' % k))
    started = False
    # rows started in branches (if/else, an early answer): the row is declared where the length was, before them all
    declared = False
    if var:
        declaration = re.search(r'\b(?:int|size_t|unsigned)\s+%s\s*(?:=\s*0\s*)?;' % v, wmask)
        start_at = [wmask.index('@%d@' % k) for k, c in enumerate(calls) if c['kind'] == 'start']
        append_at = [wmask.index('@%d@' % k) for k, c in enumerate(calls) if c['kind'] == 'append']
        branched = len(start_at) > 1 or any(inside_loop_or_condition(wmask, p) for p in start_at)
        if declaration and branched and block_depth(wmask, declaration.start()) == 1 \
                and statement_context(wmask, declaration.start())[0] is None and declaration.start() < min(start_at) \
                and (not append_at or max(start_at) < min(append_at)):
            declared = True
            work = work[:declaration.start()]+'status_row %s = status_begin(%s, %s);' % (row, out, capacity) \
                + work[declaration.end():]
            wmask = mask(work)
    for number in order:
        token = '@%d@' % number
        c = calls[number]
        at = wmask.index(token)
        if c['kind'] == 'start':
            patterns = [
                (r'\b(?:const\s+)?(?:int|size_t|unsigned|long)\s+%s\s*=\s*%s\s*;' % (v, re.escape(token)), 'declare'),
                (r'(?<![\w.>])%s\s*=\s*%s\s*;' % (v, re.escape(token)), 'assign'),
                (r'\breturn\s+%s\s*;' % re.escape(token), 'return_end' if number in answered_end else 'return_count'),
                # snprintf(out, ...); on its own: the count is not kept (a Lua method pushes strlen(out))
                (r'(?<![\w=(,])\s%s\s*;' % re.escape(token), 'declare'),
            ]
        elif number in answered_count:
            patterns = [(r'\breturn\s+%s\s*;' % re.escape(token), 'append_return_count')]
        else:
            # a part counted in its own variable M: int M=snprintf(...); a check of M; n+=M;
            part_head = r'\b(?:const\s+)?(?:int|size_t)\s+(\w+)\s*=\s*(?:\(\w+\)\s*)?%s\s*;\s*' % re.escape(token)
            error = r'\1\s*<\s*0' if not nonempty[number] else r'\1\s*<=?\s*0'
            overflow = (r'(?:\(size_t\)\s*\(\s*%s\s*\+\s*\1\s*\)\s*>=\s*%s|\(size_t\)\s*\1\s*>=\s*%s\s*-\s*(?:\(size_t\)\s*)?%s'
                        r'|%s\s*\+\s*(?:\(size_t\)\s*)?\1\s*>=\s*%s)' % (v, cap, cap, v, v, cap))
            add = r'\s*%s\s*\+=\s*(?:\(\w+\)\s*)?\1\s*;' % v
            # the formatter braces a one-statement body: if (m < 0) { return 0; }
            patterns = [(part_head+r'if\s*\(\s*\1\s*<\s*0\s*\)\s*(?:\{\s*return\s+0\s*;\s*\}|return\s+0\s*;)'+add, 'append'),
                        (part_head+r'if\s*\(\s*%s\s*\|\|\s*%s\s*\)\s*\{?\s*(return\s+0|break)\s*;\s*\}?' % (error, overflow)
                         + add, 'append_check'),
                        (part_head+r'return\s+\1\s*>\s*0\s*&&\s*(?:\(size_t\)\s*\1\s*<\s*%s\s*-\s*(?:\(size_t\)\s*)?%s'
                         r'|\(size_t\)\s*\(\s*%s\s*\+\s*\1\s*\)\s*<\s*%s)\s*\?\s*%s\s*\+\s*\1\s*:\s*0\s*;' % (cap, v, v, cap, v),
                         'append_return_end'),
                        (r'(?<![\w.>])%s\s*\+=\s*(?:\((?:size_t|int)\)\s*)?%s\s*;' % (v, re.escape(token)), 'append'),
                        (r'\b(?:const\s+)?int\s+(\w+)\s*=\s*%s\s*;\s*%s\s*=\s*\1\s*<\s*0\s*\?\s*-1\s*:\s*%s\s*\+\s*\1\s*;'
                         % (re.escape(token), v, v), 'append')]
        for pattern, form in patterns:
            m = re.search(pattern, wmask)
            if m:
                break
        else:
            line = work[max(0, at-60):at+20].replace('\n', ' ')
            raise Hand('a snprintf statement of another form: ...%s...' % ' '.join(line.split()))
        straight = not inside_loop_or_condition(wmask, m.start())
        kind, header = statement_context(wmask, m.start())
        lines = []
        own_block = form in ('return_count', 'return_end')
        if c['kind'] == 'start':
            leading = c['units'][:1] == [('text', ' ')]
            units = c['units'][1:] if leading else c['units']
            if not units:
                raise Hand('a row started with an empty format')
            if declared:
                if leading:
                    raise Hand('a branch starts its row with a separator')
            else:
                # int n = snprintf(out, ...) declares the row where n was declared: C's scopes keep each row apart
                if not own_block and form != 'declare':
                    if started:
                        raise Hand('a second row start')
                    if block_depth(wmask, m.start()) != 1 or kind is not None:
                        raise Hand('the row starts inside a condition or loop')
                    started = True
                if form == 'declare' and kind is not None:
                    raise Hand('a declaration as the body of an if or loop')
                lines.append('status_row %s = status_%s(%s, %s);' % (row, 'continue' if leading else 'begin', out, capacity))
            emitter.separator = ' '
            emitter.items_known = leading
            lines += emitter.call(units, c['arguments'][3:], True, True)
            if declared and emitter.separator != ' ':
                raise Hand('a branch changes the separator')
            if form == 'return_count':
                lines.append('return status_length(&%s);' % row)
            elif form == 'return_end':
                lines.append('return status_end(&%s);' % row)
        else:
            lines += emitter.call(c['units'], c['arguments'][3:], False, straight)
            if form == 'append_return_count':
                lines.append('return status_length(&%s);' % row)
            elif form == 'append_return_end':
                lines.append('return status_end(&%s);' % row)
            elif form == 'append_check':
                action = 'break' if m.group(2).startswith('break') else 'return 0'
                lines += ['if (!status_fits(&%s)) {' % row, '    %s;' % action, '}']
        if kind is not None:
            work = layout_body(work, header, m.end(), lines)
        else:
            # a row declared and answered in its own statement gets its own block when the function has other rows
            # (switch cases); a row declared before needs none, and so does one alone in a block of its own
            declares = any(line.startswith('status_row ') for line in lines)
            alone = wmask[:m.start()].rstrip().endswith('{') and wmask[m.end():].lstrip().startswith('}')
            work = layout(work, m.start(), m.end(), lines, own_block and len(starts) > 1 and declares and not alone)
        wmask = mask(work)
    if var:
        # the declaration of the length, and nothing else of it
        substitute(r'(?m)^[ \t]*(?:int|size_t|unsigned)\s+%s\s*(?:=\s*0\s*)?;[ \t]*\r?\n' % v, '')
        substitute(r'\b(?:int|size_t|unsigned)\s+%s\s*(?:=\s*0\s*)?;' % v, '')
        code = STRING.sub(lambda s: '"'+' '*(len(s.group(0))-2)+'"', wmask)   # keys may be named like the length
        left = re.search(r'(?<!->)(?<!\.)\b%s\b' % v, code)   # a member of that name (r->n) is not the length
        if left:
            raise Hand('the length is used otherwise: ...%s...' % ' '.join(work[max(0, left.start()-50):left.end()+30].split()))
    # a guard that only asked whether the row still fits: the builder writes nothing past a cut, so the guard goes
    # where its block is builder calls without side effects (status_length's count would differ: kept there)
    if 'length' not in ends and 'status_length(' not in work:
        work = drop_fits_guards(work, fits)
        wmask = mask(work)
    if re.search(r'@\d+@', work):
        raise Hand('a snprintf left over')
    if 'status_' not in work:
        raise Hand('nothing converted')
    return head+work, emitter


def module_folder(relative):
    """The folder a file belongs to: its own; for a module's part (name/part.h beside name.h) or a Lua method (lua/)
    the folder of the module."""
    folder = Path(relative).parent
    if folder.name == 'lua':   # a folder's Lua methods (gate.*) belong to it
        folder = folder.parent
    while folder.parent != folder and (ENGINE/folder.parent/(folder.name+'.h')).exists():
        folder = folder.parent
    return folder.as_posix()


def convert(args):
    rows = row_functions()
    wanted = set(args.functions or [])
    results = []
    by_file = {}
    for r in rows:
        if args.folder and module_folder(r['file']) != args.folder.strip('/'):
            continue   # one folder: its own files and its modules' parts, not its subfolders'
        if wanted and r['function'] not in wanted:
            continue
        if r['built'] == 'builder':
            continue   # converted already
        if r['kind'] == 'lua_inline' and r.get('tables'):
            results.append((r, None, 'Lua method that builds a table'))
            continue
        by_file.setdefault(r['file'], []).append(r)
    for relative, items in sorted(by_file.items()):
        path = ENGINE/relative
        raw = path.read_bytes().decode('utf-8')
        crlf = '\r\n' in raw
        text = raw.replace('\r\n', '\n')
        edits = []
        for f in functions(text):
            item = next((r for r in items if r['function'] == f['name']), None)
            if item is None:
                continue
            try:
                new, emitter = convert_function(text, f, split_params(f['params']))
                note = 'literal values: %s' % ' '.join(emitter.literals) if emitter.literals else ''
                results.append((item, new, note))
                edits.append((f['start'], f['end'], new))
            except Hand as why:
                results.append((item, None, str(why)))
        if args.write and edits:
            for start, end, new in sorted(edits, reverse=True):
                text = text[:start]+new+text[end:]
            path.write_bytes((text.replace('\n', '\r\n') if crlf else text).encode('utf-8'))
    converted = [r for r in results if r[1] is not None]
    reasons = Counter(re.sub(r'[:.].*', '', r[2]) for r in results if r[1] is None)
    for item, new, note in results:
        if args.verbose or (wanted and new is None):
            print('%s %s: %s' % (item['file'], item['function'], 'converted' if new is not None else 'HAND: '+note))
        if new is not None and note and (args.verbose or wanted):
            print('  %s' % note)
        if new is not None and args.show:
            print(new)
    print('%d of %d functions converted, %d by hand' % (len(converted), len(results), len(results)-len(converted)))
    for reason, count in reasons.most_common():
        print('  %4d %s' % (count, reason))
    if args.report:
        with open(args.report, 'w', encoding='utf-8', newline='\n') as f:
            f.write('file\tfunction\tresult\tnote\n')
            for item, new, note in results:
                f.write('%s\t%s\t%s\t%s\n' % (item['file'], item['function'], 'tool' if new is not None else 'hand', note))


# ---- Long rows in parts ----

FUNCTION_LINES = 60   # the native rule: no function over 60 lines
PART_LINES = 40       # the most lines a part takes
FIELD_CALL = re.compile(r'    status_\w+\(&row\b.*\);')   # one call on one line, at the body's depth
FIELD_START = re.compile(r'    status_(?!append_)\w+\(&row, "(\w+)"')  # a field with its key
TEXT_KEY = re.compile(r'status_append_text\(&row, "[^"a-z_]*([a-z_][a-z0-9_]*)[:=]')   # ",zones:": zones
LOCAL = re.compile(r'\b(?:const\s+|volatile\s+|static\s+|unsigned\s+|signed\s+|struct\s+)*[A-Za-z_]\w*'
                   r'(?:\s*\*)*\s+\**([A-Za-z_]\w*)\s*(?:\[[^\]]*\])*\s*(?=[=;,)])')


def local_names(head, body):
    """The names a function declares: its parameters and its locals (a generous guess: any 'type name', and
    every name a declaration lists after a comma)."""
    names = set(LOCAL.findall(head)) | set(LOCAL.findall(body))
    masked = mask(body)
    for statement in masked.split(';'):
        if not LOCAL.search(statement):
            continue
        depth = 0
        pieces = ['']
        for c in statement:
            depth += c in '([{'
            depth = max(0, depth-(c in ')]}'))   # a chunk may start inside a closing block
            if c == ',' and depth == 0:
                pieces.append('')
            else:
                pieces[-1] += c
        for piece in pieces[1:]:
            found = re.match(r'\s*\**\s*([A-Za-z_]\w*)\s*(?:\[[^\]]*\])*\s*(?:=|$)', piece)
            if found:
                names.add(found.group(1))
    names.discard('row')
    return names


def field_runs(lines, locals_):
    """Runs (first, last+1) of body lines that are field calls on the row naming no local."""
    runs = []
    first = None
    for i, line in enumerate(lines + ['']):
        free = FIELD_CALL.fullmatch(line) and not (set(re.findall(r'\b[A-Za-z_]\w*\b', mask(line))) & locals_)
        if free and first is None:
            first = i
        elif not free and first is not None:
            runs.append((first, i))
            first = None
    return runs


def part_chunks(lines, first, end):
    """The run cut into parts of at most PART_LINES lines, each starting at a field with its key."""
    chunks = []
    start = first
    while start < end:
        stop = min(end, start+PART_LINES)
        if stop < end:
            while stop > start+1 and not FIELD_START.match(lines[stop]):
                stop -= 1
            if stop == start+1 and not FIELD_START.match(lines[stop]):
                stop = min(end, start+PART_LINES)
        chunks.append((start, stop))
        start = stop
    return chunks


def split_function(text, f):
    """The function in parts that take the row while it is over FUNCTION_LINES lines; (new text, parts made)."""
    head = re.search(r'^[^\n]*\b%s\s*\(' % re.escape(f['name']), text[f['start']:f['body']], re.M)
    start = f['start']+head.start()   # the line of the function's name (f['start'] ends the previous one)
    head_end = f['body']+1
    body = text[head_end:f['end']-1]
    lines = body.strip('\n').split('\n')
    if len(lines)+2 <= FUNCTION_LINES:
        return text, 0
    locals_ = local_names(text[f['start']:f['body']], body)
    runs = sorted(field_runs(lines, locals_), key=lambda r: r[1]-r[0], reverse=True)
    cuts = []
    length = len(lines)+2
    used = set()
    for first, end in runs:
        if length <= FUNCTION_LINES-2:
            break
        for a, b in part_chunks(lines, first, end):
            if b-a < 8:
                continue
            cuts.append((a, b))
            length -= b-a-1
            if length <= FUNCTION_LINES-2:
                break
    if not cuts:
        return text, 0
    helpers = []
    for a, b in sorted(cuts):
        # the part's keys: its fields' keys, or the keys its literal texts write (",zones:" for a list of values)
        keys = [m.group(1) for m in map(FIELD_START.match, lines[a:b]) if m] or \
            [m.group(1) for line in lines[a:b] for m in [TEXT_KEY.search(line)] if m]
        base = '%s_%s' % (f['name'], keys[0] if keys else 'part')
        name, number = base, 1
        while name in used or re.search(r'\b%s\s*\(' % re.escape(name), text):
            number += 1
            name = '%s_%d' % (base, number)
        used.add(name)
        mark = '=' if any(map(FIELD_START.match, lines[a:b])) else ''   # keyed fields read key=
        if len(keys) > 1:
            what = '%s%s to %s%s' % (keys[0], mark, keys[-1], mark)
        else:
            what = '%s%s' % (keys[0], mark) if keys else 'a part'
        helpers.append((a, b, name, '/* %s\'s fields %s */' % (f['name'], what)))
    new_lines = []
    i = 0
    for a, b, name, _ in sorted(helpers):
        new_lines += lines[i:a]+['    %s(&row);' % name]
        i = b
    new_lines += lines[i:]
    parts = ''.join('%s\nstatic void %s(status_row *row) {\n%s\n}\n' % (
        comment, name, '\n'.join(line.replace('(&row', '(row').replace('&row)', 'row)').replace('&row,', 'row,')
                                 for line in lines[a:b])) for a, b, name, comment in sorted(helpers))
    # the parts go before the function and the comment right above it
    lead = start
    above = text[:start].rstrip()
    if above.endswith('*/'):
        opening = above.rfind('/*')
        line_start = text.rfind('\n', 0, opening)+1
        if not text[line_start:opening].strip():
            lead = line_start
    new_body = '\n'+'\n'.join(new_lines)+'\n'
    text = text[:lead]+parts+text[lead:head_end]+new_body+text[f['end']-1:]
    return text, len(helpers)


def split(args):
    rows = row_functions()
    by_file = {}
    for r in rows:
        if args.folder and module_folder(r['file']) != args.folder.strip('/'):
            continue
        if args.functions and r['function'] not in args.functions:
            continue
        if r['built'] == 'builder':
            by_file.setdefault(r['file'], set()).add(r['function'])
    made = 0
    for relative, names in sorted(by_file.items()):
        path = ENGINE/relative
        raw = path.read_bytes().decode('utf-8')
        crlf = '\r\n' in raw
        text = raw.replace('\r\n', '\n')
        changed = False
        for name in sorted(names):
            f = next((x for x in functions(text) if x['name'] == name), None)
            if f is None:
                continue
            text, parts = split_function(text, f)
            if parts:
                changed = True
                made += parts
                f = next(x for x in functions(text) if x['name'] == name)
                left = text[f['body']:f['end']].count('\n')+1
                print('%s %s: %d parts%s' % (relative, name, parts, '' if left <= FUNCTION_LINES else
                                             ', still %d lines (by hand)' % left))
        if changed and args.write:
            path.write_bytes((text.replace('\n', '\r\n') if crlf else text).encode('utf-8'))
    print('%d parts made%s' % (made, '' if args.write else ' (dry run: --write writes them)'))


# ---- Dump and compare ----

# Keys whose values are clocks: never the same in two runs.
# Keys compared by key only: clocks, and join_status's cap_world= (the capture's parts by measured wall-clock time,
# largest first: two processes order equal-looking parts differently, session-15 / main 11 Dec).
CLOCK_KEY = re.compile(r'(?:^|_)(?:us|ns|ms|qpc|clock)$|_us_|_ms_|^cap_world$')


def variant(args):
    """The test program again with its code laid out otherwise (functions aligned to 64 bytes): a 'before' run of it
    shows which row values follow code addresses (our own stubs and functions), not what a status function says."""
    sys.path.insert(0, str(ROOT/'src'))
    from native.engine.build import compiler_path
    mono = ROOT/'third_party/monocypher-4.0.2/src'
    command = [compiler_path(Path(args.zig)), 'cc', '-target', 'x86_64-windows-gnu', '-mcx16', '-std=c11', '-O2', '-Wall',
               '-Wextra', '-Werror', '-fms-extensions', '-ffp-contract=off', '-falign-functions=64']
    if not FLAT:
        command += ['-I', str(ENGINE)]   # the modules name each other by their paths from there
    command += [str(ENGINE/ROTATION_SOURCE), str(ROOT/'src/native/portable_math/portable_math.c'),
                str(ROOT/'src/native/portable_math/portable_decimal.c'), '-I', str(mono), '-I', str(mono/'optional'),
                str(mono/'monocypher.c'), str(mono/'optional/monocypher-ed25519.c'), str(ENGINE/TEST_PROGRAM),
                '-lbcrypt', '-lws2_32', '-o', str(Path(args.out).resolve())]
    sys.exit(subprocess.call([str(c) for c in command], cwd=ROOT, creationflags=IDLE_PRIORITY))


def dump_runs(exe, out, images, places, runs, suffix=None):
    """Each run under the same program name (rows name the program's file)."""
    import shutil
    folder = out/('bin-variant' if suffix else 'bin')
    folder.mkdir(parents=True, exist_ok=True)
    program = folder/'test_gate.exe'
    shutil.copyfile(exe, program)
    bad = 0
    for image in images:
        for at in places:
            for run in ([suffix] if suffix else range(1, runs+1)):
                target = out/('%s-%s-%s.txt' % (image, at, run))
                env = dict(os.environ, X4LAN_STATUS_DUMP=str(target), X4LAN_STATUS_DUMP_AT=at)
                # A test of the program that fails before the dump writes no row: run it again (a timed test can
                # fail on a loaded machine). A run that wrote its dump is never repeated.
                for attempt in range(1, DUMP_ATTEMPTS+1):
                    result = subprocess.run([str(program), IMAGES.get(image, image)], cwd=ROOT, env=env, capture_output=True,
                                            text=True, errors='replace', creationflags=TEST_PRIORITY)
                    (out/('%s-%s-%s.log' % (image, at, run))).write_text(result.stdout+result.stderr, encoding='utf-8')
                    last = [line for line in result.stdout.splitlines() if line.startswith('status dump at')]
                    print('%s %s run %s attempt %d: exit %d %s' % (image, at, run, attempt, result.returncode,
                                                                   last[-1] if last else '(no dump line)'), flush=True)
                    if result.returncode == 0 and last:
                        break
                bad |= result.returncode != 0 or not last
    return bad


def dump(args):
    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    bad = dump_runs(Path(args.exe).resolve(), out, args.images, args.at, args.runs)
    if args.variant_exe:
        bad |= dump_runs(Path(args.variant_exe).resolve(), out, args.images, args.at, 0, 'L')
    sys.exit(1 if bad else 0)


def read_dump(path):
    """{(label, pass): [answer, text]} in file order; a cut pass's capacity goes into its text (it follows the row's
    length, which a clock may change)."""
    rows = {}
    order = []
    if not Path(path).exists():
        return rows, order
    for line in Path(path).read_text(encoding='utf-8', errors='replace').splitlines():
        if line.startswith('#'):
            continue
        parts = line.split('\t')
        cut = re.fullmatch(r'(\w+) ((?:past-)?cut) (\d+)', parts[1])
        values = parts[2:]
        if cut:
            parts[1] = cut.group(1)+' '+cut.group(2)
            values = [values[0], cut.group(3)+':'+(values[1] if len(values) > 1 else '')]
        key = (parts[0], parts[1])
        while key in rows:
            key = (key[0], key[1]+'+')
        rows[key] = values
        order.append(key)
    return rows, order


def field_key(token):
    return token.split('=', 1)[0] if '=' in token else None


def token_names(text):
    """Each token's identity: its key, or its place for a token without one."""
    return [field_key(t) or '#%d' % i for i, t in enumerate(text.split(' '))]


def varying_names(rows):
    """{(label, pass): {token identity}} that differ between the before runs given (one run of each program)."""
    varying = {}
    first = rows[0]
    for other in rows[1:]:
        for key, values in first.items():
            theirs = other.get(key)
            if theirs is None or theirs == values:
                continue
            names = varying.setdefault(key, set())
            if len(values) < 2 or len(theirs) < 2:
                names.add('*')
                continue
            one, two = values[1].split(' '), theirs[1].split(' ')
            if len(one) != len(two):
                names.add('*')
                continue
            for name, a, b in zip(token_names(values[1]), one, two):
                if a != b:
                    names.add(name)
    return varying


def answer_kind(answer):
    return (int(answer) > 0) if answer.lstrip('-').isdigit() else answer


def matches_masked(first, mine, names):
    """first and mine agree in every token whose identity is not in names; those keep their key."""
    if len(mine) != len(first) or answer_kind(first[0]) != answer_kind(mine[0]):
        return False
    if len(first) < 2:
        return True
    one, three = first[1].split(' '), mine[1].split(' ')
    if '*' in names or len(one) != len(three):
        return [field_key(t) for t in one] == [field_key(t) for t in three]
    for name, a, c in zip(token_names(first[1]), one, three):
        if a == c:
            continue
        if name in names or (field_key(a) and CLOCK_KEY.search(field_key(a))):
            if field_key(a) == field_key(c):
                continue
        return False
    return True


NAMED_LITERALS = Path(__file__).resolve().parent/'native_status_named_literals.tsv'


def named_literals():
    """{function: {key}}: fields whose literal became a named constant (the wide pass prints its widest value)."""
    named = {}
    if NAMED_LITERALS.exists():
        for line in NAMED_LITERALS.read_text(encoding='utf-8').splitlines():
            if line.strip() and not line.startswith('#'):
                function, key = line.split('\t')[:2]
                named.setdefault(function, set()).add(key)
    return named


def matches_named(first, mine, keys):
    """The wide pass of a row with named literals: the same tokens but at those keys, whose keys stay."""
    if len(first) < 2 or len(mine) < 2:
        return False
    one, three = first[1].split(' '), mine[1].split(' ')
    if len(one) != len(three):
        return False
    return all(a == c or (field_key(a) == field_key(c) and field_key(a) in keys) for a, c in zip(one, three))


def compare(args):
    """Every row of the after dump against the first before run. A row that differs between the before runs (two runs
    of the program, one run of its layout variant) carries a clock or an address: it is compared token by token, the
    varying tokens (in any of the dumps) and clock keys by key only. A field listed in native_status_named_literals.tsv
    may differ in the widest-value pass only."""
    before = Path(args.before)
    after = Path(args.after)
    named = named_literals()
    stems = sorted(p.name[:-len('-1.txt')] for p in before.glob('*-1.txt'))
    befores = {stem: [read_dump(before/('%s-%s.txt' % (stem, run)))[0] for run in ('1', '2', 'L')] for stem in stems}
    varying = {}
    for stem in stems:
        runs = [rows for rows in befores[stem] if rows]
        for key, names in varying_names(runs).items():
            varying.setdefault(key, set()).update(names)
    # a call whose rows vary in one pass reads something that changes (memory it scans, a clock): its other passes
    # are compared the same way
    by_call = {}
    for (label, kind), names in varying.items():
        by_call.setdefault(label, set()).update(names)
    # a call whose rows change shape between the before runs themselves (a scan of memory: how many it finds) has no
    # text to compare: its rows are counted apart and named
    unstable = {label for label, names in by_call.items() if '*' in names}
    total_bad = 0
    for stem in stems:
        mine = after/(stem+'-1.txt')
        if not mine.exists():
            print('%s: no after dump' % stem)
            total_bad += 1
            continue
        a, order = read_dump(before/(stem+'-1.txt'))
        b, _ = read_dump(mine)
        same = differ = masked_same = faults = named_same = 0
        shapeless = set()
        shown = 0
        named_whole = set()
        for key in order:
            if b.get(key) == a[key]:
                same += 1
                if a[key][0] == '-':
                    faults += 1
                continue
            if key not in b:
                differ += 1
                continue
            if key[0] in by_call:
                if key[1].endswith('cut') or matches_masked(a[key], b[key], by_call[key[0]]):
                    masked_same += 1   # a cut follows its row's length, which a clock or an address changes
                    continue
            elif matches_masked(a[key], b[key], set()) and not key[1].endswith('cut'):
                masked_same += 1   # only clock keys differ (a whole row or a Lua method's)
                continue
            function = re.match(r'[\w]+', key[0]).group(0)
            if function in named and key[1].startswith('wide'):
                if key[1] == 'wide whole' and matches_named(a[key], b[key], named[function]):
                    named_same += 1
                    named_whole.add(key[0])
                    continue
                if key[1] == 'wide cut' and key[0] in named_whole:
                    named_same += 1   # its cut follows the whole row's length
                    continue
            if key[0] in unstable:
                shapeless.add(key[0])
                continue
            differ += 1
            if shown < args.show:
                shown += 1
                print('  %s %s\n    before %s\n    after  %s' % (key[0], key[1], '\t'.join(a[key])[:600],
                                                               '\t'.join(b.get(key, ['(missing)']))[:600]))
        extra = [key for key in b if key not in a]
        print('%s: %d rows identical, %d with a clock or an address (the rest of the row identical), %d wide rows with '
              'named literals, %d DIFFER, %d only after, %d faults (identical)'
              % (stem, same, masked_same, named_same, differ, len(extra), faults))
        if shapeless:
            print('  not comparable (their rows change shape between the before runs): %s' % ' '.join(sorted(shapeless)))
        total_bad += differ+len(extra)
    sys.exit(1 if total_bad else 0)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest='command', required=True)
    p = sub.add_parser('survey')
    p.add_argument('out')
    p.add_argument('--linux', action='store_true', help='also src/native/engine/linux')
    p.set_defaults(run=survey)
    p = sub.add_parser('dump-list')
    p.add_argument('--check', action='store_true', help='only say whether the file is current')
    p.set_defaults(run=dump_list)
    p = sub.add_parser('convert')
    p.add_argument('functions', nargs='*', help='function names (default: every row function, a dry run)')
    p.add_argument('--folder', help='only the files of this folder (a path from src/native/engine, without subfolders)')
    p.add_argument('--write', action='store_true', help='rewrite the sources')
    p.add_argument('--show', action='store_true', help='print each converted function')
    p.add_argument('--verbose', action='store_true')
    p.add_argument('--report', help='a TSV of every function: tool or hand, and why')
    p.set_defaults(run=convert)
    p = sub.add_parser('split', help='a converted row function over 60 lines: its runs of field calls in parts')
    p.add_argument('functions', nargs='*')
    p.add_argument('--folder', help='only the files of this folder (as convert --folder)')
    p.add_argument('--write', action='store_true')
    p.set_defaults(run=split)
    p = sub.add_parser('dump')
    p.add_argument('--exe', required=True, help='test_gate.exe built by build_native_gate.py --test')
    p.add_argument('--out', required=True)
    p.add_argument('--images', nargs='+', default=['hotfix', '900'])
    p.add_argument('--at', nargs='+', default=['start', 'end'])
    p.add_argument('--runs', type=int, default=2)
    p.add_argument('--variant-exe', help='the same test program with another code layout (variant): one run more, -L')
    p.set_defaults(run=dump)
    p = sub.add_parser('variant')
    p.add_argument('--zig', required=True)
    p.add_argument('--out', required=True, help='the test program to write')
    p.set_defaults(run=variant)
    p = sub.add_parser('compare')
    p.add_argument('before')
    p.add_argument('after')
    p.add_argument('--show', type=int, default=20)
    p.set_defaults(run=compare)
    args = parser.parse_args()
    args.run(args)


if __name__ == '__main__':
    main()
