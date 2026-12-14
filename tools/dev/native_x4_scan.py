"""Inventory of the numbers in the native engine sources: which are X4's facts and which are our own constants.

Every numeric literal of src/native/engine (code only: comments are context, strings are scanned for pins and byte
strings) is classified by the expression it sits in, the #define that names it, the macros' uses across the tree, and
(optional) the local X4 atlas and the pinned X4 9.00 image:

  X4 facts   function (a function's 9.00 RVA), code_site (an RVA inside a function: a call, a patched instruction),
             vtable, global (an RVA in X4's data), rva (an RVA the atlas does not place), rva_delta (an offset added to an
             RVA), pin_length, field (an offset into an X4 object, with a class hint), vtable_slot, tls (an offset into a
             thread's X4 TLS block or TEB), x4_bytes (X4's original code bytes), fingerprint (FNV digest of X4 bytes)
  ours       mask, hash (seeds, domains, mixing constants), capacity (sizes, counts, strides of our buffers), byte (our
             code bytes, wire bytes), other
  generated  the literals of generated tables (the build table, the solver-init sites, the exact reciprocal windows)

Writes, for the RESHAPE inventory (local; the X4 names from the atlas never go into a commit):
  numbers.jsonl   one row per literal: file, line, literal, value, kind, detail, class hint, name, expression, comment
  facts.jsonl     one row per distinct X4 fact (kind + value [+ class]): every name and place it appears under
  summary.txt     counts per kind, per area, per file; how many distinct X4 facts

  python tools/dev/native_x4_scan.py --out <dir> [--atlas <atlas.db>] [--image <9.00 X4.exe>]
"""
import argparse
import bisect
import collections
import json
import os
import re
import sqlite3
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import lockstep_linux_map as L  # noqa: E402

ENGINE = ROOT / 'src/native/engine'
GENERATED = {'lockstep_build_table.h': 'build_table', 'build_table.h': 'build_table',
             'lockstep_solver_init_sites.h': 'solver_init_sites', 'solver_init_sites.h': 'solver_init_sites',
             'lockstep_exact_reciprocal_sites.h': 'exact_reciprocal_windows',
             'exact_reciprocal_sites.h': 'exact_reciprocal_windows', 'facts.h': 'x4_facts'}

TOKEN = re.compile(r'''(?P<com>/\*.*?\*/|//[^\n]*)
    |(?P<str>"(?:[^"\\\n]|\\.)*"|'(?:[^'\\\n]|\\.)*')
    |(?P<float>(?<![\w.])(?:0[xX][0-9a-fA-F]*\.?[0-9a-fA-F]*[pP][+-]?\d+
                           |(?:\d+\.\d*|\.\d+)(?:[eE][+-]?\d+)?
                           |\d+[eE][+-]?\d+)[fFlL]?(?![\w.]))
    |(?P<num>(?<![\w.])(?:0[xX][0-9a-fA-F]+|\d+)(?:[uU]?(?:ll|LL|l|L)?[uU]?)(?![\w.]))
    |(?P<id>[A-Za-z_]\w*)
    |(?P<op>->|<<=?|>>=?|[=!<>]=|&&|\|\||\+\+|--|[-+*/%&|^]=|\#\#|[^\s\w])
    |(?P<nl>\n)''', re.S | re.X)
SHA = re.compile(r'"[0-9a-f]{64}"')
ESCBYTES = re.compile(r'"((?:\\x[0-9a-fA-F]{2}){3,})"')
CLASS_NAME = re.compile(r'\b(?:U|UI|XLib|JPM|MD|AI|Lua)::[A-Za-z_]\w*(?:::[A-Za-z_]\w*)*')

# Calls whose argument (by index) is a 9.00 RVA; hash_ok's second argument is a pin length.
RVA_ARGS = {'X4P': (0,), 'X4B': (1,), 'X4EXPECT': (0,), 'X4D': (0, 1), 'X4REL': (0,), 'x4_rva': (0,),
            'x4_rva_miss': (0,), 'X4PIN': (0,)}
LENGTH_ARGS = {'hash_ok': (1,), 'X4EXPECT': (2,)}
RVA_OF = {'X4R', 'X4RB', 'x4_rva900', 'x4_rva900_of'}
READS = {'read_local', 'join_read', 'sample_read', 'created_read', 'hread', 'creation_read', 'script_rng_read',
         'opred_bank_read', 'wp_read', 'uibuild_read', 'wui_read', 'transition_read', 'actor_all_read', 'world_hash_read',
         'registry_presence_read', 'rotation_observed_read', 'read_u64', 'read_u32', 'read_ptr', 'safe_read'}
COMPARE = {'==', '!=', '<', '<=', '>', '>=', '-'}
MASK_OPS = {'&', '|', '^', '&=', '|=', '^=', '<<', '>>', '<<=', '>>=', '~'}

RVA_NAME = re.compile(r'(?:^|_)(?:RVA|FN|FUNC|ENTRY|CALL|CALLS|SITE|RET|RETURN|VTABLE|VT|VTBL|TARGET|HOOK|JMP|JUMP|'
                      r'BRANCH|TAIL|HEAD|START|POST|PRE|LOOP|GLOBAL|MANAGER|UNIVERSE|LOCK|MAP|ADDR|LOAD|STORE|TABLE_RVA)(?:_|$|\d)')
SIZE_NAME = re.compile(r'(?:^|_)(?:SIZE|LEN|LENGTH|PIN|PINLEN|SPAN|N)(?:_|$|\d)')
OFF_NAME = re.compile(r'(?:^|_)(?:OFF|OFFSET|FIELD|AT|MEMBER|WORD|FLAG|FLAGS|COUNT_AT|STATE|ID|PARENT|OWNER|PTR)(?:_|$|\d)')
SLOT_NAME = re.compile(r'(?:^|_)(?:SLOT|VSLOT|VCALL|METHOD)(?:_|$|\d)')
TLS_NAME = re.compile(r'(?:^|_)(?:TLS|TEB)(?:_|$|\d)')
CAP_NAME = re.compile(r'(?:^|_)(?:CAP|CAPACITY|MAX|MIN|LIMIT|COUNT|SLOTS|ENTRIES|WORDS|BUCKETS|ROWS|TABLE|RING|QUEUE|'
                      r'BUF|BUFFER|BYTES|PAGE|PAGES|STACK|DEPTH|BATCH|HISTORY|LOG|KEEP|MS|US|NS|TICKS|STEPS|TIMEOUT|'
                      r'PERIOD|BITS|SHIFT|MASK|SEED|DOMAIN|SALT|MAGIC|VERSION|TAG|KIND|OP|REASON|STOP|CODE|ERR)(?:_|$|\d)')

CLASS_HINTS = [
    (r'universe', 'universe'), (r'galaxy', 'galaxy'), (r'cluster', 'cluster'), (r'sector', 'sector'),
    (r'tempzone|zone', 'zone'), (r'highway|hwy', 'highway'), (r'gate', 'gate'), (r'station', 'station'),
    (r'ship', 'ship'), (r'dock|bay', 'dockingbay'), (r'controllable', 'controllable'), (r'container', 'container'),
    (r'component|comp\b|comp_|^comp', 'component'), (r'object|obj\b|obj_|^obj', 'object'),
    (r'positional', 'positional'), (r'room', 'room'), (r'walk', 'walkablemodule'), (r'module', 'module'),
    (r'npc|person|entity|actor|character|char\b', 'entity'), (r'pctl|player_controller|controller|ctl\b', 'controller'),
    (r'player', 'player'), (r'cue', 'md_cue'), (r'\bmd_|^md|script', 'script'), (r'order', 'order'),
    (r'weapon', 'weapon'), (r'turret', 'turret'), (r'bullet|shot|projectile', 'bullet'), (r'missile', 'missile'),
    (r'rigid|body', 'body'), (r'physics|scene|shape|collision', 'physics'), (r'camera|cam\b|cam_|^cam', 'camera'),
    (r'menu|widget|frame|ui_|^ui', 'ui'), (r'event', 'event'), (r'job', 'job'), (r'agent', 'agent'),
    (r'solver', 'solver'), (r'nav|path|octree|mesh', 'nav'), (r'mission', 'mission'), (r'faction', 'faction'),
    (r'seat|slot', 'slot'), (r'cockpit', 'cockpit'), (r'hud', 'hud'), (r'sound|audio|voice|speech', 'sound'),
    (r'anim', 'anim'), (r'lua', 'lua'), (r'conversation|conv', 'conversation'), (r'trade|ware|cargo', 'trade'),
    (r'engine', 'engine'), (r'shield', 'shield'), (r'hull', 'hull'), (r'thread|worker', 'thread'),
]
OUR_BASE = re.compile(r'(?:^|_)(?:page|stub|stubs|buf|buffer|out|row|rows|tramp|trampoline|thunk|code|line|text|msg|'
                      r'packet|pkt|wire|blob|scratch|tmp|args|frame_ours|cave|pool|arena|heap|state|ctx|tab|table)'
                      r'(?:_|$|\d)', re.I)
CLASS_HINT_RES = [(re.compile(p), c) for p, c in CLASS_HINTS]


def class_hint(*names):
    for name in names:
        if not name:
            continue
        low = name.lower()
        for pattern, cls in CLASS_HINT_RES:
            if pattern.search(low):
                return cls
    return None


def literal_value(text):
    core = re.match(r'(0[xX][0-9a-fA-F]+|\d+)', text).group(1)
    return int(core, 16) if core[:2].lower() == '0x' else int(core)


# ------------------------------------------------------------------ X4 knowledge (local only)

class Atlas:
    """Names and places of X4 9.00 RVAs from the local atlas (Ghidra's reading; names may be wrong)."""

    def __init__(self, path, image):
        self.fn_starts, self.fn_names, self.fn_sizes = [], [], []
        self.ranges = []
        self.vtables, self.labels = {}, {}
        self.sections = []
        self.image_size = 0
        self.img = None
        self.field_classes = {}
        self.class_names = {}
        if path and Path(path).exists():
            db = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
            for rva, name, size in db.execute('select rva,name,size from fn order by rva'):
                self.fn_starts.append(rva)
                self.fn_names.append(name)
                self.fn_sizes.append(size or 0)
            self.ranges = sorted(db.execute('select a,b,fn from rng'))
            self.range_starts = [r[0] for r in self.ranges]
            for vt, cls in db.execute('select vt,cls from vt where slot=0'):
                self.vtables.setdefault(vt, cls)
            for rva, name in db.execute("select rva,name from label where rva>0 and name not like 'switchD%' "
                                        "and name not like 'caseD%' and name not like 'LAB_%'"):
                self.labels.setdefault(rva, name)
            self.class_names = dict(db.execute('select id,name from cid'))
            counts = collections.defaultdict(collections.Counter)
            for cls, off, n in db.execute('select cls,off,count(*) from tacc group by cls,off'):
                counts[off][self.class_names.get(cls, str(cls))] += n
            self.field_classes = counts
            self.fn_index = {rva: i for i, rva in enumerate(self.fn_starts)}
        if image and Path(image).exists():
            raw = Path(image).read_bytes()
            pe = struct.unpack_from('<I', raw, 0x3c)[0]
            count = struct.unpack_from('<H', raw, pe + 6)[0]
            opt_size = struct.unpack_from('<H', raw, pe + 20)[0]
            self.image_size = struct.unpack_from('<I', raw, pe + 24 + 56)[0]
            headers = struct.unpack_from('<I', raw, pe + 24 + 60)[0]
            img = bytearray(self.image_size)   # laid out as the loader maps it (index = RVA)
            img[:headers] = raw[:headers]
            for i in range(count):
                at = pe + 24 + opt_size + 40 * i
                name = raw[at:at + 8].rstrip(b'\0').decode('ascii', 'replace')
                vsize, va, rsize, rptr = struct.unpack_from('<IIII', raw, at + 8)
                self.sections.append((name, va, va + max(vsize, rsize), rptr, rsize))
                n = min(rsize, vsize or rsize)
                img[va:va + n] = raw[rptr:rptr + n]
            self.img = bytes(img)

    def section(self, rva):
        for name, a, b, _p, _s in self.sections:
            if a <= rva < b:
                return name
        return None

    def function_of(self, rva):
        """(start, name, size) of the function holding rva, or None."""
        if not self.ranges:
            return None
        i = bisect.bisect_right(self.range_starts, rva) - 1
        if i >= 0 and self.ranges[i][0] <= rva < self.ranges[i][1]:
            fn = self.ranges[i][2]
            j = self.fn_index.get(fn)
            return (fn, self.fn_names[j] if j is not None else None, self.fn_sizes[j] if j is not None else 0)
        return None

    def place(self, rva):
        """(kind, atlas name, detail) of a 9.00 RVA: function, code_site, vtable, global, or None when outside X4."""
        if self.image_size and not 0x1000 <= rva < self.image_size:
            return None
        j = self.fn_index.get(rva) if self.fn_starts else None
        if j is not None:
            return 'function', self.fn_names[j], f'size {self.fn_sizes[j]:#x}'
        if rva in self.vtables:
            return 'vtable', self.vtables[rva], ''
        f = self.function_of(rva)
        if f:
            return 'code_site', f[1], f'{f[1]}+{rva - f[0]:#x}'
        sec = self.section(rva)
        if sec in ('.data', '.rdata', '_RDATA', '.tls', '.bss'):
            return 'global', self.labels.get(rva), sec
        if sec == '.text':
            return 'code_site', None, '.text outside a known function'
        if sec:
            return 'rva', None, sec
        return ('rva', None, '') if not self.image_size else None

    def bytes_near(self, rva, data, slack=16):
        if self.img is None:
            return None
        for k in range(-slack, slack + 1):
            a = rva + k
            if 0 <= a and self.img[a:a + len(data)] == data:
                return a
        return None


# ------------------------------------------------------------------ sources

def area_of(path):
    rel = path.relative_to(ENGINE).as_posix()
    if path.name in GENERATED:
        return 'generated'
    if rel.startswith('linux/'):
        return 'linux'
    if path.name.startswith('test_'):
        return 'test'
    return 'main'


def engine_files():
    files = [p for p in sorted(ENGINE.rglob('*')) if p.is_file() and p.suffix in ('.h', '.c', '.S', '.inc')]
    return files


class Tok:
    __slots__ = ('kind', 'text', 'line', 'pos', 'end')

    def __init__(self, kind, text, line, pos, end):
        self.kind, self.text, self.line, self.pos, self.end = kind, text, line, pos, end


def tokenize(text):
    """Tokens (com, str, num, id, op) with line numbers; newlines as 'nl'."""
    out, line = [], 1
    for m in TOKEN.finditer(text):
        kind = m.lastgroup
        s = m.group(0)
        if kind == 'nl':
            out.append(Tok('nl', '\n', line, m.start(), m.end()))
            line += 1
            continue
        out.append(Tok(kind, s, line, m.start(), m.end()))
        line += s.count('\n')
    return out


class Frame:
    __slots__ = ('kind', 'callee', 'arg', 'elems', 'start_tok', 'define')

    def __init__(self, kind, callee, start_tok, define):
        self.kind, self.callee, self.arg, self.elems, self.start_tok, self.define = kind, callee, 0, [], start_tok, define


def scan_file(path, macros_global, text=None):
    """Every numeric literal of a file with its syntactic context; also macro uses by role. text: the file's
    content when it is not the file on disk (an older revision)."""
    if text is None:
        text = path.read_text(encoding='utf-8', errors='replace')
    toks = tokenize(text)
    raw_lines = text.split('\n')
    comments_by_line = collections.defaultdict(list)
    for t in toks:
        if t.kind == 'com':
            body = re.sub(r'^/[/*]+|\*+/$', '', t.text).strip()
            body = re.sub(r'\s*\n\s*\*?\s*', ' ', body)
            comments_by_line[t.line + t.text.count('\n')].append((t.line, body))
    code = [t for t in toks if t.kind != 'com']
    lits, macro_roles = [], collections.defaultdict(collections.Counter)
    stack = []
    define, define_depth, define_line, at_line_start = None, 0, 0, True
    prev_sig = []    # the last significant tokens (no newlines)
    i = 0
    n = len(code)
    pending_rva_of = []   # stack depth of open X4R( calls whose close is followed by a comparison
    while i < n:
        t = code[i]
        if t.kind == 'nl':
            continuing = prev_sig and prev_sig[-1].text == '\\' and prev_sig[-1].line == t.line
            if define is not None and not continuing:
                del stack[define_depth:]
                define = None
            at_line_start = True
            i += 1
            continue
        if at_line_start and t.text == '#':
            j = i + 1
            if j < n and code[j].kind == 'id' and code[j].text == 'define' and j + 1 < n and code[j + 1].kind == 'id':
                define, define_depth, define_line = code[j + 1].text, len(stack), t.line
                prev_sig = [t, code[j], code[j + 1]]
                i = j + 2
                if i < n and code[i].text == '(' and code[i].pos == code[j + 1].end:   # function-like macro
                    while i < n and code[i].text != ')':
                        i += 1
                    i += 1
                at_line_start = False
                continue
        at_line_start = False
        if t.kind == 'op' and t.text in '([{':
            callee = prev_sig[-1].text if t.text == '(' and prev_sig and prev_sig[-1].kind == 'id' else None
            if t.text == '[' and prev_sig and prev_sig[-1].kind == 'id':
                callee = prev_sig[-1].text
            stack.append(Frame(t.text, callee, len(lits), define))
        elif t.kind == 'op' and t.text in ')]}':
            want = {')': '(', ']': '[', '}': '{'}[t.text]
            k = len(stack) - 1
            while k >= 0 and stack[k].kind != want:
                k -= 1
            if k >= 0:
                frame = stack[k]
                del stack[k:]
                if frame.kind == '{':
                    finish_brace(frame, lits)
                if frame.kind == '(' and frame.callee in RVA_OF:
                    # X4R(p) == NAME / X4R(p) - 0x...: the other side is a 9.00 RVA
                    j = i + 1
                    if j + 1 < n and code[j].text in COMPARE:
                        nxt = code[j + 1]
                        if nxt.kind == 'num':
                            pending_rva_of.append(j + 1)
                        elif nxt.kind == 'id':
                            macro_roles[nxt.text]['rva'] += 1
        elif t.kind == 'op' and t.text == ',' and stack:
            top = stack[-1]
            top.arg += 1
        elif t.kind == 'str':
            if stack and stack[-1].kind == '{':
                stack[-1].elems.append((stack[-1].arg, 'sha' if SHA.fullmatch(t.text) else 'str', None))
        elif t.kind == 'id':
            if stack and stack[-1].kind == '{':
                stack[-1].elems.append((stack[-1].arg, 'id', t.text))
            role = context_role(stack, prev_sig, code, i)
            if role:
                macro_roles[t.text][role] += 1
            # NUM == X4R(...) and NAME == X4R(...)
        elif t.kind == 'num':
            row = literal_row(path, t, code, i, stack, prev_sig, define, raw_lines, comments_by_line, pending_rva_of)
            if stack and stack[-1].kind == '{':
                stack[-1].elems.append((stack[-1].arg, 'num', len(lits)))
            lits.append(row)
        prev_sig.append(t)
        if len(prev_sig) > 6:
            del prev_sig[0]
        i += 1
    # comparisons X4R(...) == literal found on the way
    return lits, macro_roles, raw_lines


def finish_brace(frame, lits):
    """A row {rva, length, "sha"} is a pin; a run of small numbers is a byte table."""
    elems = frame.elems
    nums = [v for _a, k, v in elems if k == 'num']
    if any(k == 'sha' for _a, k, _v in elems):
        # {rva, length, "sha"} or longer rows {site, n, k, function, length, "sha"}: the X4 RVAs are tried by
        # value (classify), a small number right after one is its length.
        last_big = False
        for a, k, v in elems:
            if k != 'num':
                last_big = False
                continue
            if lits[v]['value'] >= 0x1000 and not (last_big and lits[v]['value'] < 0x20000):
                lits[v]['ctx'].append('pin_rva')
                last_big = True
            elif last_big or a == 1:
                lits[v]['ctx'].append('pin_length')
                last_big = False
        frame.callee = '__pin_row__'
    elif len(nums) >= 2 and sum(1 for v in nums if lits[v]['value'] >= 0x10000) * 2 >= len(nums):
        for v in nums:
            if lits[v]['value'] >= 0x10000:
                lits[v]['ctx'].append('rva_table')
    top_args = {a for a, k, _v in elems}
    if len(nums) >= 3 and len(nums) == len(elems) and len(top_args) == len(nums) and \
            all(lits[v]['value'] <= 0xff for v in nums):
        for v in nums:
            lits[v]['ctx'].append('byte_table')
            lits[v]['table'] = nums[0]


def context_role(stack, prev_sig, code, i):
    """Role of an identifier from where it sits: rva, pin_length, field, slot."""
    if not stack:
        return None
    top = stack[-1]
    if top.kind == '(' and top.callee in RVA_ARGS and top.arg in RVA_ARGS[top.callee]:
        return 'rva' if not (prev_sig and prev_sig[-1].text in '+-' and prev_sig[-1].kind == 'op'
                             and len(prev_sig) > 1 and prev_sig[-2].kind != 'op') else 'rva_delta'
    if top.kind == '(' and top.callee in LENGTH_ARGS and top.arg in LENGTH_ARGS[top.callee]:
        return 'pin_length'
    if prev_sig and prev_sig[-1].text == '+' and len(prev_sig) > 1 and \
            (prev_sig[-2].kind == 'id' or prev_sig[-2].text == ')') and prev_sig[-2].text not in RVA_ARGS:
        base = prev_sig[-2].text
        if base == 'image':
            return 'rva'
        return 'offset_ours' if OUR_BASE.search(base) else 'offset'
    return None


def enclosing(stack, kinds=('(',)):
    for f in reversed(stack):
        if f.kind in kinds:
            return f
    return None


def literal_row(path, t, code, i, stack, prev_sig, define, raw_lines, comments_by_line, pending):
    value = literal_value(t.text)
    ctx = []
    top = stack[-1] if stack else None
    prev = prev_sig[-1] if prev_sig else None
    prev2 = prev_sig[-2] if len(prev_sig) > 1 else None
    nxt = code[i + 1] if i + 1 < len(code) else None
    base = None
    if i in pending:
        ctx.append('rva_compare')
    if top is not None and top.kind == '(' and top.callee in RVA_ARGS and top.arg in RVA_ARGS[top.callee]:
        if prev is not None and prev.text in ('+', '-') and prev2 is not None and prev2.kind != 'op':
            ctx.append('rva_delta')
        else:
            ctx.append('rva_arg')
    elif any(f.kind == '(' and f.callee in RVA_ARGS and f.arg in RVA_ARGS[f.callee] for f in stack):
        ctx.append('rva_inner')
    if top is not None and top.kind == '(' and top.callee in LENGTH_ARGS and top.arg in LENGTH_ARGS[top.callee]:
        ctx.append('pin_length')
    if prev is not None and prev.text == '+' and prev2 is not None and prev2.kind == 'id' and prev2.text == 'image':
        ctx.append('rva_arg')
    if prev is not None and prev.text in ('+', '-') and prev2 is not None and (prev2.kind == 'id' or prev2.text in (')', ']')):
        base = prev2.text if prev2.kind == 'id' else None
        if prev2.text in (')', ']'):
            # the identifier before the matching paren: (unsigned char*)object+0x10 / f(x)+0x10
            depth, k = 0, len(prev_sig) - 2
            base = None
            for back in range(i - 2, max(-1, i - 40), -1):
                tt = code[back]
                if tt.text in (')', ']'):
                    depth += 1
                elif tt.text in ('(', '['):
                    depth -= 1
                    if depth == 0:
                        b = code[back - 1] if back > 0 else None
                        if b is not None and b.kind == 'id':
                            base = b.text
                        else:
                            inner = [x.text for x in code[back + 1:i - 1] if x.kind == 'id']
                            base = inner[-1] if inner else None
                        break
        ctx.append('plus_offset')
    if top is not None and top.kind == '[' and top.callee and re.search(r'vt|vtable|vtbl', top.callee, re.I):
        ctx.append('vtable_index')
        base = top.callee
    elif top is not None and top.kind == '[' and top.callee and prev is not None and prev.text == '[' and \
            nxt is not None and nxt.text == ']':
        ctx.append('index')
        base = top.callee
    if top is not None and top.kind == '(' and top.callee in READS and top.arg == 0:
        ctx.append('read_arg')
    if prev is not None and prev.text in MASK_OPS:
        ctx.append('mask_op')
    if nxt is not None and nxt.text in ('&', '|', '^') and nxt.kind == 'op':
        ctx.append('mask_op')
    if prev is not None and prev.text in ('==', '!=') or nxt is not None and nxt.text in ('==', '!='):
        ctx.append('compare')
    if prev is not None and prev.text == '[' or (top is not None and top.kind == '[' and not ctx):
        pass
    if top is not None and top.kind == '(' and top.callee in ('__readgsqword', '__readgsdword', '__readfsqword',
                                                               'readgs', '__readgsbyte'):
        ctx.append('teb')
    line = t.line
    text_line = raw_lines[line - 1] if line - 1 < len(raw_lines) else ''
    comment = ' '.join(b for _l, b in comments_by_line.get(line, ()))
    above = comments_by_line.get(line - 1, ())
    above_text = ' '.join(b for _l, b in above)
    callee = top.callee if top is not None and top.kind == '(' else None
    try:
        name = path.relative_to(ENGINE).as_posix()
    except ValueError:
        name = path.name
    return dict(file=name, line=line, col=t.pos, text=t.text, value=value,
                ctx=ctx, define=define, base=base, callee=callee, expr=text_line.strip()[:200],
                comment=comment[:240], above=above_text[:240], table=None)


# ------------------------------------------------------------------ classification

ALL_ONES = {(1 << k) - 1 for k in range(1, 65)}


def classify(row, roles, atlas, macro_values):
    """kind, detail and class hint of one literal."""
    v, ctx, name = row['value'], row['ctx'], row['define']
    role = roles.get(name) if name else None
    area = row['area']
    is_hex = row['text'][:2].lower() == '0x'
    hint_text = ' '.join(x for x in (row['comment'], row['above'] if name else '') if x)
    m = CLASS_NAME.search(hint_text)
    cls_named = m.group(0) if m else None

    def x4_place(kind_if_unknown='rva'):
        if area == 'linux':
            return 'rva', None, 'linux image'
        p = atlas.place(v) if atlas else None
        if p is None:
            if atlas and atlas.image_size:
                return None
            return kind_if_unknown, None, ''
        return p

    # generated tables
    if area == 'generated':
        return 'generated', GENERATED.get(Path(row['file']).name, 'table'), None
    if 'pin_length' in ctx or (role and role.most_common(1)[0][0] == 'pin_length' and v < 0x400000):
        return 'pin_length', '', None
    if 'pin_rva' in ctx or 'rva_table' in ctx:
        p = x4_place()
        if p and (p[0] in ('function', 'code_site', 'vtable') or 'pin_rva' in ctx or p[1]):
            return p[0], p[2] or '', p[1]
    if 'pin_length' in ctx:
        return 'pin_length', '', None
    if 'byte_table' in ctx:
        return row.get('byte_kind', 'byte'), '', None
    if any(c in ctx for c in ('rva_arg', 'rva_compare')) or (role and role['rva'] and not role['offset']):
        p = x4_place()
        if p:
            return p[0], p[2] or '', p[1]
    if 'rva_delta' in ctx or (role and role['rva_delta']):
        return 'rva_delta', '', None
    if 'teb' in ctx:
        return 'tls', 'TEB', None
    if 'vtable_index' in ctx:
        return 'vtable_slot', f'slot {v}', class_hint(row['base'])
    if name and TLS_NAME.search(name) and v < 0x10000:
        return 'tls', '', None
    slot_text = re.search(r'\bv?table slot (\d+)|\bslot (\d+)', hint_text)
    if name and SLOT_NAME.search(name) and v < 0x4000 or slot_text and is_hex and v % 8 == 0 and v < 0x4000 \
            and int(slot_text.group(1) or slot_text.group(2)) * 8 == v:
        return 'vtable_slot', f'slot {v // 8 if v % 8 == 0 and v >= 0x40 else v}', class_hint(name)
    if role and role['offset_ours'] and not role['offset'] and not role['rva']:
        return 'capacity', 'offset in our memory', None
    if 'plus_offset' in ctx and row['base'] and OUR_BASE.search(row['base']):
        return 'capacity', 'offset in our memory', None
    if 'index' in ctx and is_hex and v < 0x10000:
        return 'field', 'index', cls_named or class_hint(row['base'], name)
    if 'plus_offset' in ctx or (role and role['offset'] and not role['rva']):
        b = (row['base'] or '').lower()
        if re.search(r'vt|vtable|vtbl', b) and v % 8 == 0 and v < 0x4000:
            return 'vtable_slot', f'slot {v // 8}', class_hint(name)
        if re.search(r'tls|teb', b):
            return 'tls', '', None
        if 'rva_inner' in ctx or b in macro_values and macro_values[b] is not None and macro_values[b] >= 0x1000 \
                and roles.get(b) and roles[b]['rva']:
            return 'rva_delta', '', None
        if v < 0x10000 and is_hex and not ('mask_op' in ctx):
            return 'field', '', cls_named or class_hint(row['base'], name)
    if name and OFF_NAME.search(name) and v < 0x10000 and is_hex and not CAP_NAME.search(name):
        return 'field', 'by name', cls_named or class_hint(name)
    # A bare literal or define: an RVA when its name says so or its value is a function start of X4.
    if is_hex and atlas and 0x1000 <= v < (atlas.image_size or 0x8000000) and area != 'linux':
        p = atlas.place(v)
        named_rva = name and RVA_NAME.search(name) and not CAP_NAME.search(name)
        in_code = p and p[0] in ('function', 'code_site') and v >= 0x10000 and (v & 0xfff or p[0] == 'function')
        if p and 'mask_op' not in ctx and (named_rva and v >= 0x10000 or in_code or p[0] == 'vtable' and v >= 0x100000):
            return p[0], (p[2] or '') + (' (by name)' if named_rva else ' (by value)'), p[1]
    # our constants
    if 'mask_op' in ctx or v in ALL_ONES and v >= 0xff:
        return 'mask', '', None
    if v >= 1 << 32 or row['text'].rstrip('uUlL') != row['text'] and 'll' in row['text'].lower() and v >= 1 << 24:
        return 'hash', '', None
    if name and CAP_NAME.search(name):
        return 'capacity', '', None
    if v <= 0xff:
        return 'byte', '', None
    return 'other', '', None


X4_KINDS = {'function', 'code_site', 'vtable', 'global', 'rva', 'rva_delta', 'pin_length', 'field', 'vtable_slot', 'tls',
            'x4_bytes', 'fingerprint'}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', required=True, type=Path)
    ap.add_argument('--atlas', type=Path, default=os.environ.get('X4_ATLAS_DB'),
                    help='the local atlas database (names and places of X4 RVAs; env X4_ATLAS_DB)')
    ap.add_argument('--image', type=Path, default=os.environ.get('X4_IMAGE_900'),
                    help='the X4 9.00 X4.exe, read only (env X4_IMAGE_900)')
    a = ap.parse_args()
    atlas = Atlas(a.atlas, a.image)
    files = engine_files()
    texts = {f: f.read_text(encoding='utf-8', errors='replace') for f in files}
    win_texts = [L.strip_comments(t) for f, t in texts.items() if area_of(f) != 'linux']
    macros = L.collect_macros(win_texts)
    macro_values = {}
    for name in macros:
        macro_values[name] = L.evaluate(name, macros)
    rows, roles = [], collections.defaultdict(collections.Counter)
    byte_strings = []
    pin_shas = []
    for f in files:
        lits, macro_roles, raw_lines = scan_file(f, macros)
        area = area_of(f)
        for name, c in macro_roles.items():
            if area != 'linux':
                roles[name].update(c)
        for r in lits:
            r['area'] = area
        rows.extend(lits)
        if area == 'generated':
            continue
        text = texts[f]
        for mm in SHA.finditer(text):
            pin_shas.append((f.relative_to(ENGINE).as_posix(), text.count('\n', 0, mm.start()) + 1, mm.group(0)[1:-1], area))
        for mm in ESCBYTES.finditer(text):
            data = bytes(int(h, 16) for h in re.findall(r'\\x([0-9a-fA-F]{2})', mm.group(1)))
            byte_strings.append((f, text.count('\n', 0, mm.start()) + 1, data, area))
    # Rows {NAME, NAME, "sha"}: names in the first two places are an RVA and a length.
    for f in files:
        if area_of(f) in ('linux', 'generated'):
            continue
        t = L.strip_comments(texts[f])
        for mm in L.TABLE_ROW.finditer(t):
            for k, role in ((1, 'rva'), (2, 'pin_length')):
                for ident in re.findall(r'\b[A-Z_][A-Z0-9_]*\b', mm.group(k)):
                    roles[ident][role] += 1
        for mm in L.HASH_CALL.finditer(t):
            for ident in re.findall(r'\b[A-Z_][A-Z0-9_]*\b', mm.group(2)):
                roles[ident]['pin_length'] += 1
            if mm.group(4):
                roles[mm.group(4)]['sha'] += 1
    # byte tables: X4's original bytes when the image holds them at an RVA named nearby
    by_file_rows = collections.defaultdict(list)
    for idx, r in enumerate(rows):
        by_file_rows[r['file']].append(idx)
    for fname, idxs in by_file_rows.items():
        tables = collections.defaultdict(list)
        for idx in idxs:
            r = rows[idx]
            if r['table'] is not None and 'byte_table' in r['ctx']:
                tables[(r['line'], r['table'])].append(idx)
        if not tables:
            continue
        flines = texts[ENGINE / fname].split('\n')
        for (line, _t), members in tables.items():
            data = bytes(rows[k]['value'] for k in members)
            window = '\n'.join(flines[max(0, line - 4):line + 2])
            hit = None
            if len(data) >= 3 and atlas.img is not None and rows[members[0]]['area'] != 'linux':
                for v in L_numbers(window, macros):
                    if 0x1000 <= v < atlas.image_size:
                        hit = atlas.bytes_near(v, data)
                        if hit is not None:
                            break
                if hit is None and len(data) >= 5:
                    at = atlas.img.find(data, 0x1000)
                    if at >= 0 and atlas.img.find(data, at + 1) < 0:
                        hit = at
            for k in members:
                rows[k]['byte_kind'] = 'x4_bytes' if hit is not None else 'byte'
                if hit is not None:
                    rows[k]['bytes_at'] = hit
    # classify
    counts = collections.Counter()
    facts = {}
    for r in rows:
        kind, detail, cls = classify(r, roles, atlas, macro_values)
        r['kind'], r['detail'], r['class'] = kind, detail, cls
        counts[r['area'], kind] += 1
    # facts: distinct X4 values
    for r in rows:
        k = r['kind']
        if k not in X4_KINDS or r['area'] == 'generated':
            continue
        v = r['value']
        if k == 'field':
            key = (r['area'] == 'linux', k, r['class'] or '?', v)
        elif k == 'x4_bytes':
            key = (r['area'] == 'linux', k, r.get('bytes_at'), 0)
            v = r.get('bytes_at') or 0
        elif k == 'rva_delta':
            continue   # part of an RVA expression; the full site is a fact of its own below
        elif k == 'pin_length':
            continue   # attached to its pin
        else:
            key = (r['area'] == 'linux', k, '', v)
        fact = facts.get(key)
        if fact is None:
            fact = facts[key] = dict(linux=key[0], kind=k, value=v, cls=r['class'] if k == 'field' else None,
                                     atlas=r['class'] if k != 'field' else None, detail=r['detail'],
                                     names=collections.Counter(), files=collections.Counter(), uses=0, areas=set())
        fact['uses'] += 1
        fact['areas'].add(r['area'])
        fact['files'][r['file']] += 1
        if r['define']:
            fact['names'][r['define']] += 1
    # RVA expressions X4P(NAME+0x10): the evaluated site
    site_exprs = collections.Counter()
    for f in files:
        if area_of(f) in ('linux', 'generated'):
            continue
        t = L.strip_comments(texts[f])
        for mm in L.IMAGE_REF.finditer(t):
            expr = mm.group(1)
            if '+' in expr or '-' in expr:
                v = L.evaluate(expr, macros)
                if v is not None:
                    site_exprs[v] += 1
    for v, nuses in site_exprs.items():
        p = atlas.place(v)
        if not p:
            continue
        key = (False, p[0], '', v)
        if key not in facts:
            facts[key] = dict(linux=False, kind=p[0], value=v, cls=None, atlas=p[1], detail=p[2] + ' (expression)',
                              names=collections.Counter(), files=collections.Counter(), uses=0, areas={'main'})
        facts[key]['uses'] += nuses
    # pins: sha strings with their (rva, length) when the build-table method finds them
    pin_rows = []
    try:
        pins_l, _refs, _unres = L.extract_sites([f for f in files if area_of(f) not in ('linux', 'generated')
                                                 and f.suffix == '.h' or f.name == 'lockstep_gate.c'])
        for p in pins_l:
            pin_rows.append(p)
    except Exception as error:   # noqa: BLE001  the inventory goes on without them
        print(f'pins: {error}', file=sys.stderr)
    distinct_pins = {(p['rva'], p['length'], p['sha256']) for p in pin_rows}
    for rva, n, sha in distinct_pins:
        key = (False, 'pin', '', (rva, n))
        p = atlas.place(rva)
        facts[key] = dict(linux=False, kind='pin', value=rva, length=n, sha=sha, cls=None, atlas=p[1] if p else None,
                          detail=p[2] if p else '', names=collections.Counter(), files=collections.Counter(), uses=0,
                          areas={'main'})
    for p in pin_rows:
        facts[(False, 'pin', '', (p['rva'], p['length']))]['files'][p['file']] += 1
        facts[(False, 'pin', '', (p['rva'], p['length']))]['uses'] += 1
    # byte strings "\x48\x8b..." near an RVA: X4's bytes
    bs_x4 = 0
    for f, line, data, area in byte_strings:
        if area == 'linux' or atlas.img is None:
            continue
        flines = texts[f].split('\n')
        window = '\n'.join(flines[max(0, line - 4):line + 2])
        hit = None
        for v in L_numbers(window, macros):
            if 0x1000 <= v < atlas.image_size:
                hit = atlas.bytes_near(v, data)
                if hit is not None:
                    break
        if hit is not None:
            bs_x4 += 1
            key = (False, 'x4_bytes', '', hit)
            fact = facts.setdefault(key, dict(linux=False, kind='x4_bytes', value=hit, cls=None, atlas=None,
                                              detail='byte string', names=collections.Counter(),
                                              files=collections.Counter(), uses=0, areas=set()))
            fact['uses'] += 1
            fact['areas'].add(area)
            fact['files'][f.relative_to(ENGINE).as_posix()] += 1
    # field facts: the atlas's classes with accesses at that offset
    for key, fact in facts.items():
        if fact['kind'] == 'field' and atlas.field_classes:
            top = atlas.field_classes.get(fact['value'])
            fact['atlas_classes'] = [c for c, _n in top.most_common(6)] if top else []
        if fact['kind'] in ('function', 'code_site') and fact.get('atlas'):
            m2 = re.match(r'((?:\w+::)*\w+)::\w+$', fact['atlas'])
            fact['cls'] = m2.group(1) if m2 else None
    write(a.out, rows, facts, counts, pin_shas, byte_strings, bs_x4, files, pin_rows)


def L_numbers(window, macros):
    vals = []
    for mm in re.finditer(r'(?<![\w.])(0x[0-9a-fA-F]+|\d+)', window):
        g = mm.group(1)
        vals.append(int(g, 16) if g.lower().startswith('0x') else int(g))
    for mm in re.finditer(r'\b[A-Z_][A-Z0-9_]*\b', window):
        if mm.group(0) in macros:
            v = L.evaluate(mm.group(0), macros)
            if v is not None:
                vals.append(v)
    return vals


def write(out, rows, facts, counts, pin_shas, byte_strings, bs_x4, files, pin_rows):
    out.mkdir(parents=True, exist_ok=True)
    with (out / 'numbers.jsonl').open('w', encoding='utf-8', newline='\n') as fh:
        for r in rows:
            if r['area'] == 'generated':
                continue
            row = dict(file=r['file'], line=r['line'], text=r['text'], value=f'{r["value"]:#x}', kind=r['kind'],
                       detail=r['detail'], cls=r['class'], name=r['define'], base=r['base'], ctx=r['ctx'],
                       area=r['area'], expr=r['expr'], comment=r['comment'] or r['above'])
            if r.get('bytes_at') is not None:
                row['bytes_at'] = f'{r["bytes_at"]:#x}'
            fh.write(json.dumps(row, ensure_ascii=False) + '\n')
    with (out / 'facts.jsonl').open('w', encoding='utf-8', newline='\n') as fh:
        for key in sorted(facts, key=lambda k: (k[0], k[1], str(k[2]), str(k[3]))):
            fact = facts[key]
            row = dict(kind=fact['kind'], value=f'{fact["value"]:#x}', linux=fact['linux'], cls=fact['cls'],
                       atlas=fact['atlas'], detail=fact['detail'], uses=fact['uses'],
                       names=[n for n, _c in fact['names'].most_common()], files=dict(fact['files'].most_common()),
                       areas=sorted(fact['areas']))
            if fact['kind'] == 'pin':
                row['length'] = f'{fact["length"]:#x}'
                row['sha'] = fact['sha']
            if 'atlas_classes' in fact:
                row['atlas_classes'] = fact['atlas_classes']
            fh.write(json.dumps(row, ensure_ascii=False) + '\n')
    lines = []
    p = lines.append
    hexrows = [r for r in rows if r['text'][:2].lower() == '0x']
    p('Native engine numbers (tools/dev/native_x4_scan.py)')
    p(f'files scanned: {len(files)}; literals: {len(rows)} (hex {len(hexrows)})')
    areas = ('main', 'test', 'linux', 'generated')
    p('')
    p('HEX literals by area and kind:')
    hk = collections.Counter((r['area'], r['kind']) for r in hexrows)
    kinds = sorted({k for _a, k in hk}, key=lambda k: (k not in X4_KINDS, k))
    p(f'  {"kind":<14}' + ''.join(f'{a:>11}' for a in areas) + f'{"total":>11}')
    for k in kinds:
        p(f'  {k:<14}' + ''.join(f'{hk[a, k]:>11}' for a in areas) + f'{sum(hk[a, k] for a in areas):>11}')
    tot = collections.Counter(r['area'] for r in hexrows)
    x4tot = collections.Counter(r['area'] for r in hexrows if r['kind'] in X4_KINDS)
    p(f'  {"X4 total":<14}' + ''.join(f'{x4tot[a]:>11}' for a in areas) + f'{sum(x4tot.values()):>11}')
    p(f'  {"all":<14}' + ''.join(f'{tot[a]:>11}' for a in areas) + f'{sum(tot.values()):>11}')
    p('')
    p('Decimal literals classified as X4 facts (by context): ' + ', '.join(
        f'{k} {n}' for k, n in collections.Counter(r['kind'] for r in rows if r['text'][:2].lower() != '0x'
                                                   and r['kind'] in X4_KINDS).most_common()))
    p('')
    nf = collections.Counter((f['linux'], f['kind']) for f in facts.values())
    where = collections.Counter()
    for f in facts.values():
        ar = f['areas']
        where[f['linux'], f['kind'], 'main' if ar == {'main'} else 'test' if ar == {'test'} else 'both']+= 1
    p('Distinct X4 facts (the same value under any name is one fact; fields by class hint + offset):')
    p(f'  {"kind":<20}{"total":>7}{"main only":>11}{"test only":>11}{"both":>7}{"named":>7}')
    for (lin, k), c in sorted(nf.items()):
        named = sum(1 for f in facts.values() if f['linux'] == lin and f['kind'] == k and f['names'])
        p(f'  {("linux " if lin else "") + k:<20}{c:>7}{where[lin, k, "main"]:>11}{where[lin, k, "test"]:>11}'
          f'{where[lin, k, "both"]:>7}{named:>7}')
    p(f'  total Windows facts: {sum(c for (lin, _k), c in nf.items() if not lin)}; Linux: '
      f'{sum(c for (lin, _k), c in nf.items() if lin)}')
    multi = [f for f in facts.values() if len(f['names']) > 1]
    p(f'  facts under 2+ module-local names: {len(multi)}; most names: ' + '; '.join(
        f'{f["value"]:#x} x{len(f["names"])}' for f in sorted(multi, key=lambda f: -len(f['names']))[:8]))
    p('')
    p(f'SHA-256 pin strings: {len(pin_shas)} ({len({s for _f, _l, s, _a in pin_shas})} distinct); '
      f'pins resolved to (rva, length): {len(pin_rows)} rows, '
      f'{len({(q["rva"], q["length"]) for q in pin_rows})} distinct')
    p(f'escaped byte strings: {len(byte_strings)}; X4 bytes by image match: {bs_x4}')
    p('')
    p('X4 hex literals per file (main + test, top 40):')
    pf = collections.Counter(r['file'] for r in hexrows if r['kind'] in X4_KINDS and r['area'] in ('main', 'test'))
    for f, c in pf.most_common(40):
        p(f'  {c:>6} {f}')
    p(f'  files with any: {len(pf)}')
    (out / 'summary.txt').write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    print('\n'.join(lines))


if __name__ == '__main__':
    main()
