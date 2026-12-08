"""The counts of the native source rules that may only go down (tests/test_native_ratchets.py holds them there).

    python tools/dev/native_ratchets.py                  each count, the stored ceiling, and what changed
    python tools/dev/native_ratchets.py --where NAME     the files that add to one count, the largest first
    python tools/dev/native_ratchets.py --lower          store every count that went down as its new ceiling

The rules are the owner's (docs/NATIVE-SOURCE-LAYOUT.md): X4's numbers, pointers and reads only inside src/native/engine/x4/,
110 columns, one statement per line, small functions, small folders, short top comments, state in one struct per
module. The counts run over every .c/.h file under src/native that git lists, apart from those in
src/native/.clang-format-ignore (generated headers, musl); the per-module rules leave src/native/engine/x4/ out.
The ceilings are in tests/native_ratchets.json; the test lowers a ceiling when its count went down, never raises one.
"""
import argparse
import collections
import json
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import native_format as F  # noqa: E402

NATIVE = ROOT / 'src/native'
LIBRARY = NATIVE / 'engine/x4'
CEILINGS = ROOT / 'tests/native_ratchets.json'
COLUMNS = 110
FUNCTION_LINES = 60
FOLDER_FILES = 25
TOP_COMMENT_LINES = 10
IMAGE_MACROS = ('X4P', 'X4P_PAGE', 'X4REL')
CAST_FOLLOWERS = ('name', 'number', 'string', 'char')
CAST_OPERATORS = ('(', '&', '*', '-', '+', '!', '~', '++', '--')
NOT_CAST_BEFORE = ('sizeof', '_Alignof', 'alignof', '__alignof__', 'offsetof', '_Generic', 'typeof', '__typeof__')
ATTRIBUTES = ('__attribute__', '__declspec', '__asm__', 'asm', '__asm')
HEX = re.compile(r'0[xX][0-9a-fA-F]')

# What each count is, in the order they are printed.
RULES = {
    'hex_literals_outside_x4': 'hex numbers in code (X4 addresses, offsets and our masks alike) outside x4/',
    'hex_in_comments_outside_x4': 'hex numbers written in comments outside x4/ (addresses are code, not prose)',
    'lines_over_110': f'lines longer than {COLUMNS} characters',
    'lines_with_two_statements': "lines with two or more ';' (a for header's count as one)",
    'functions_over_60_lines': f'function definitions longer than {FUNCTION_LINES} lines',
    'files_over_25_per_folder': f'.c/.h files beyond {FOLDER_FILES} in each folder, summed (a module\'s parts '
                                'folder, lua/ and tests/ are folders of their own)',
    'top_comments_over_10_lines': f'files whose top comment (the first comment, before any code) is over '
                                  f'{TOP_COMMENT_LINES} lines',
    'void_pointers_outside_x4': "'void *' outside x4/",
    'pointer_casts_outside_x4': 'casts to a pointer type outside x4/',
    'read_local_outside_x4': 'read_local and its wrappers (names containing read_local) outside x4/',
    'image_pointers_outside_x4': 'X4P / X4P_PAGE / X4REL (pointers into the X4 image) outside x4/',
    'loose_globals': 'file-level variables that are not const (state belongs in one struct per module)',
}


# Files -----------------------------------------------------------------------------------------------------------

def tracked_c_files():
    """Every .c/.h under src/native that git lists (tracked or new), ignored ones included."""
    listed = subprocess.run(['git', 'ls-files', '--cached', '--others', '--exclude-standard', '--', 'src/native'],
                            cwd=ROOT, capture_output=True, text=True, check=True)
    names = [ROOT / name for name in listed.stdout.splitlines() if name.endswith(F.SUFFIXES)]
    return [path for path in names if path.exists()]


def in_library(path):
    return path.resolve().is_relative_to(LIBRARY.resolve())


# Parsing -----------------------------------------------------------------------------------------------------------

def code_tokens(all_tokens):
    """(tokens without comments, tokens without comments and without preprocessor lines)."""
    code = [t for t in all_tokens if t[0] != 'comment']
    plain = []
    in_directive = False
    for kind, value, line in code:
        if kind == 'directive':
            in_directive = True
        elif kind == 'eod':
            in_directive = False
        elif not in_directive:
            plain.append((kind, value, line))
    return code, plain


def matching(tokens, at, open_, close):
    depth = 0
    for i in range(at, len(tokens)):
        if tokens[i][1] == open_:
            depth += 1
        elif tokens[i][1] == close:
            depth -= 1
            if depth == 0:
                return i
    return len(tokens) - 1


def without_attributes(tokens):
    out = []
    i = 0
    while i < len(tokens):
        if tokens[i][1] in ATTRIBUTES and i + 1 < len(tokens) and tokens[i + 1][1] == '(':
            i = matching(tokens, i + 1, '(', ')') + 1
            continue
        out.append(tokens[i])
        i += 1
    return out


def split_top(tokens, separator):
    parts = [[]]
    depth = 0
    for token in tokens:
        value = token[1]
        if value in ('(', '[', '{', '(fn'):
            depth += 1
        elif value in (')', ']', '}'):
            depth -= 1
        if depth == 0 and value == separator:
            parts.append([])
        else:
            parts[-1].append(token)
    return parts


def outside_braces(tokens):
    """The tokens that are not inside a {...} group (a struct's members, an initializer)."""
    out = []
    depth = 0
    for token in tokens:
        if token[1] == '{':
            depth += 1
        elif token[1] == '}':
            depth -= 1
            if depth == 0:
                out.append(token)
            continue
        if depth == 0:
            out.append(token)
    return out


def mutable_declarators(declaration):
    """How many variables a file-level declaration defines that can change (0 for functions, types, consts)."""
    tokens = without_attributes(declaration)
    if not tokens or tokens[0][1] in ('typedef', 'extern', '_Static_assert', 'static_assert'):
        return 0
    count = 0
    parts = split_top(tokens, ',')
    first = [t[1] for t in outside_braces(parts[0])]
    star = first.index('*') if '*' in first else len(first)
    specifier_const = 'const' in first[:star]
    for part in parts:
        head = outside_braces(split_top(part, '=')[0])
        values = [t[1] for t in head]
        head_values = values
        depth = 0
        is_function = False
        for i, value in enumerate(head_values):
            if value in ('(', '(fn') and depth == 0 and i and head[i - 1][0] == 'name':
                is_function = i + 1 >= len(head_values) or head_values[i + 1] != '*'
                break
            if value in ('(', '[', '{'):
                depth += 1
            elif value in (')', ']', '}'):
                depth -= 1
        if is_function:
            continue
        names = [t for t in head if t[0] == 'name' and t[1] not in ('const', 'volatile', 'restrict')]
        if not names or head_values[-1:] == ['}']:
            continue   # a struct, union or enum without a variable
        pointer = '*' in values
        last_star = max((i for i, v in enumerate(head_values) if v == '*'), default=-1)
        const_pointer = last_star >= 0 and 'const' in head_values[last_star + 1:]
        if (specifier_const and not pointer) or const_pointer:
            continue
        count += 1
    return count


def file_level(plain):
    """(function spans as (first line, last line), loose global count) of one file's tokens."""
    functions = []
    globals_ = 0
    declaration = []
    i = 0
    while i < len(plain):
        kind, value, line = plain[i]
        if value == '{':
            previous = declaration[-1][1] if declaration else ''
            top_equals = any(t[1] == '=' for t in split_top(declaration, ';')[0]) if declaration else False
            if previous == ')' and not top_equals:
                end = matching(plain, i, '{', '}')
                functions.append((line, plain[end][2]))
                declaration = []
                i = end + 1
                continue
            end = matching(plain, i, '{', '}')
            declaration += plain[i:end + 1]
            i = end + 1
            continue
        if value == ';':
            globals_ += mutable_declarators(declaration)
            declaration = []
        elif value == '(':
            end = matching(plain, i, '(', ')')
            declaration += plain[i:end + 1]
            i = end + 1
            continue
        else:
            declaration.append(plain[i])
        i += 1
    return functions, globals_


def pointer_casts(code):
    found = 0
    for i, (kind, value, line) in enumerate(code):
        if value != '(' or (i and code[i - 1][1] in NOT_CAST_BEFORE):
            continue
        j = i + 1
        words = 0
        while j < len(code) and (code[j][0] == 'name' or code[j][1] in ('struct', 'union', 'enum')):
            words += 1
            j += 1
        stars = 0
        while j < len(code) and code[j][1] in ('*', 'const', 'volatile', 'restrict'):
            stars += code[j][1] == '*'
            j += 1
        if not words or not stars or j >= len(code) - 1 or code[j][1] != ')':
            continue
        follower = code[j + 1]
        if follower[0] in CAST_FOLLOWERS or follower[1] in CAST_OPERATORS:
            found += 1
    return found


def top_comment_lines(all_tokens):
    """Lines of a file's top comment: the first block comment, or the first run of // lines, when it comes before
    any code (the sections that follow it, such as 'Entry points', are not part of it)."""
    if not all_tokens or all_tokens[0][0] != 'comment':
        return 0
    first = all_tokens[0]
    if first[1].startswith('/*'):
        return first[1].count('\n') + 1
    last = first[2]
    for kind, value, line in all_tokens[1:]:
        if kind != 'comment' or not value.startswith('//') or line != last + 1:
            break
        last = line
    return last - first[2] + 1


def lines_with_two_statements(code):
    header = set()
    for i, (kind, value, line) in enumerate(code):
        if value == 'for' and i + 1 < len(code) and code[i + 1][1] == '(':
            end = matching(code, i + 1, '(', ')')
            header.update(range(i + 1, end + 1))
    per_line = collections.Counter(line for i, (kind, value, line) in enumerate(code)
                                   if value == ';' and i not in header)
    return sum(1 for n in per_line.values() if n >= 2)


# Counting ----------------------------------------------------------------------------------------------------------

def count_file(path):
    """{rule: count} of one file."""
    return count_text(F.text(path.read_bytes()), outside=not in_library(path))


def count_text(text, outside=True):
    """{rule: count} of one file's text; outside: the file is not in the x4 library (the per-module rules count)."""
    text = text.replace('\r\n', '\n')
    all_tokens = F.tokens(text)
    code, plain = code_tokens(all_tokens)
    counts = collections.Counter()
    lines = text.split('\n')
    counts['lines_over_110'] = sum(1 for line in lines if len(line) > COLUMNS)
    counts['lines_with_two_statements'] = lines_with_two_statements(code)
    counts['top_comments_over_10_lines'] = int(top_comment_lines(all_tokens) > TOP_COMMENT_LINES)
    functions, globals_ = file_level(plain)
    counts['functions_over_60_lines'] = sum(1 for first, last in functions if last - first + 1 > FUNCTION_LINES)
    if outside:
        counts['loose_globals'] = globals_
        counts['hex_literals_outside_x4'] = sum(1 for kind, value, line in code
                                                if kind == 'number' and value[:2] in ('0x', '0X'))
        counts['hex_in_comments_outside_x4'] = sum(len(HEX.findall(value)) for kind, value, line in all_tokens
                                                   if kind == 'comment')
        counts['void_pointers_outside_x4'] = sum(1 for i, t in enumerate(code[:-1])
                                                 if t[1] == 'void' and code[i + 1][1] == '*')
        counts['pointer_casts_outside_x4'] = pointer_casts(code)
        counts['read_local_outside_x4'] = sum(1 for kind, value, line in code
                                              if kind == 'name' and 'read_local' in value)
        counts['image_pointers_outside_x4'] = sum(1 for kind, value, line in code
                                                  if kind == 'name' and value in IMAGE_MACROS)
    return counts


def count_all():
    """({rule: count}, {rule: {file: count}}) over the tree."""
    files = tracked_c_files()
    patterns = F.ignore_patterns()
    totals = collections.Counter({rule: 0 for rule in RULES})
    where = collections.defaultdict(collections.Counter)
    for path in files:
        if F.ignored(path, patterns):
            continue
        name = path.resolve().relative_to(ROOT).as_posix()
        for rule, n in count_file(path).items():
            totals[rule] += n
            if n:
                where[rule][name] += n
    names = [path.resolve().relative_to(ROOT).as_posix() for path in files]
    for folder, n in folder_files(names).items():
        if n > FOLDER_FILES:
            where['files_over_25_per_folder'][folder + '/'] = n - FOLDER_FILES
    totals['files_over_25_per_folder'] = files_over(names)
    return dict(totals), where


def folder_files(names):
    """{folder: .c/.h files directly in it}: a module's parts folder, lua/ and tests/ are folders of their own."""
    return collections.Counter(name.rsplit('/', 1)[0] for name in names)


def files_over(names):
    return sum(n - FOLDER_FILES for n in folder_files(names).values() if n > FOLDER_FILES)


def read_ceilings():
    return json.loads(CEILINGS.read_text(encoding='utf-8'))['ceilings'] if CEILINGS.exists() else {}


def write_ceilings(ceilings):
    data = {'about': 'Ceilings of tools/dev/native_ratchets.py: counts that may only go down. '
                     'tests/test_native_ratchets.py lowers one when its count went down.',
            'rules': RULES, 'ceilings': {rule: ceilings[rule] for rule in RULES if rule in ceilings}}
    CEILINGS.write_text(json.dumps(data, indent=2) + '\n', encoding='utf-8', newline='\n')


def lowered(totals, ceilings):
    """The ceilings with every count that went down as its new value (new rules start at their count)."""
    out = dict(ceilings)
    for rule, n in totals.items():
        if rule not in out or n < out[rule]:
            out[rule] = n
    return out


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n', 1)[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    parser.add_argument('--where', metavar='RULE', choices=sorted(RULES))
    parser.add_argument('--lower', action='store_true', help='store the counts that went down as the new ceilings')
    parser.add_argument('--top', type=int, default=40, help='with --where: how many files')
    args = parser.parse_args(argv)
    totals, where = count_all()
    if args.where:
        for name, n in where[args.where].most_common(args.top):
            print(f'{n:7}  {name}')
        return 0
    ceilings = read_ceilings()
    worse = 0
    for rule in RULES:
        ceiling = ceilings.get(rule)
        state = 'new' if ceiling is None else 'OVER' if totals[rule] > ceiling else \
            'down' if totals[rule] < ceiling else 'same'
        worse += state == 'OVER'
        print(f'{rule:28} {totals[rule]:8} ceiling {ceiling if ceiling is not None else "-":>8}  {state}')
    if args.lower:
        write_ceilings(lowered(totals, ceilings))
        print(f'ceilings written: {CEILINGS.relative_to(ROOT).as_posix()}')
    return 1 if worse else 0


if __name__ == '__main__':
    sys.exit(main())
