"""The gate's sources name X4 9.00 RVAs; the running build's addresses come from x4/builds.h. This tool keeps them so.

    python tools/dev/x4_rva_rewrite.py --check     list every use the sources still make of the image base directly
    python tools/dev/x4_rva_rewrite.py             rewrite them (after a merge that brought 9.00-only code):
      image+TERM, IMAGE_ALIAS+TERM    -> X4P(TERM), X4B(IMAGE_ALIAS,TERM)   (a 9.00 RVA to the running build's address)
      image[EXPR]                     -> X4P(EXPR)[0]
      LEFT-(uintptr_t)image           -> X4R(LEFT)                         (an address to its 9.00 RVA)
      LEFT-IMAGE_ALIAS                -> X4RB(IMAGE_ALIAS,LEFT)
TERM is one primary expression with its postfix operators (and a leading cast). The code that must keep the running
build's own RVAs (the export table, unwind entries, the pin table's key, the coverage check) is left out by file or by
operand (SKIP, KEEP). After a rewrite read the diff: an RVA computed from live code bytes (a rel32 read from the image
added to a 9.00 RVA) needs X4REL, a byte literal of code needs X4EXPECT, and the per-build table needs
tools/dev/x4_build_table.py --write for any new 9.00 RVA, pin or literal (docs/X4-BUILDS.md).
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import native_tree as T  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
E = ROOT / 'src/native/engine'
SKIP = {'presentation/ui/replay/ui_exports.h', 'x4/unwind.h', 'x4/thunk_unwind.h', 'x4/builds.h', 'x4/build_table.h',
        'x4/builds_linux.h',
        'x4/builds/builds/c_shared.h',   # x4/builds.h's part with the macros themselves (X4P, X4R)
        # native image tests outside a tests/ folder (tests/test_id_maps.h, tests/test_ui_lazy.h include them)
        'x4/id_maps/test_maps.h', 'x4/ui_lazy/test_display.h'}
# Pointers that hold the image (or a test's stand-in) everywhere they appear.
IMAGE_ALIASES = ['pnat_base', 'pcov_base', 'cr_base', 'mfs_base', 'mdv_base', 'vcam_base', 'vev_base', 'image_base', 'x4_base']
ALIASES = ['image'] + IMAGE_ALIASES
# Operands that stay the running build's RVAs: the pin table is keyed by them (hash_ok), the coverage check reads the
# running file's sections, job_rng's slot index is a heap offset, the userdata view's export table entries are the loader's.
KEEP = {'core/gate.c': ('(const unsigned char*)data', 'address'), 'determinism/random/job_rng.h': ('s',),
        'core/gate/pins.h': ('(const unsigned char*)data',),   # gate.c's pin check, now its own part
        'session/userdata.h': ('stub',),   # an export table entry holds the loader's RVA of our jump
        'session/userdata/exports.h': ('stub',)}   # (the same entry, in userdata's exports part)
# Forward uses that stay: the image's own extent in hash_ok, the coverage check's .text from the running image's section
# table (cov_in_text), the macro itself.
KEEP_FORWARD = {'core/gate.c': ('x4_builds[x4_build].image_size', 'sec[i].VirtualAddress'),
                'core/gate/pins.h': ('x4_builds[x4_build].image_size',)}


def kept(term, keep):
    """term is one of keep, blanks aside (the formatter spaces casts and operators)."""
    return ''.join(term.split()) in {''.join(k.split()) for k in keep}


IDENT = re.compile(r'[A-Za-z_]\w*')
NUM = re.compile(r'(?:0[xX][0-9a-fA-F]+|\d+)[uUlL]*')
CAST = re.compile(r'(?:const\s+)?(?:unsigned\s+(?:char|int|long\s+long|long)|unsigned|size_t|uintptr_t|intptr_t|'
                  r'u?int(?:8|16|32|64)_t|DWORD|ULONG|ULONG_PTR|SIZE_T|UINT_PTR|long\s+long|long|int)(?:\s*\*)*')


def skip_ws(s, i):
    while i < len(s) and s[i] in ' \t':
        i += 1
    return i


def match_group(s, i, open_, close):
    """s[i] == open_: index after the matching close (strings and chars skipped)."""
    depth = 0
    j = i
    while j < len(s):
        c = s[j]
        if c in '"\'':
            q = c
            j += 1
            while j < len(s) and s[j] != q:
                j += 2 if s[j] == '\\' else 1
        elif c == open_:
            depth += 1
        elif c == close:
            depth -= 1
            if depth == 0:
                return j + 1
        j += 1
    raise ValueError(f'unbalanced {open_} at {i}')


def term_end(s, i):
    """End of one primary expression with postfix operators starting at s[i], or None."""
    i = skip_ws(s, i)
    if i >= len(s):
        return None
    if s[i] == '(':
        j = match_group(s, i, '(', ')')
        inner = s[i + 1:j - 1].strip()
        if CAST.fullmatch(inner):
            # a cast: the term is the cast and the primary after it
            return term_end(s, j)
    else:
        m = NUM.match(s, i) or IDENT.match(s, i)
        if not m:
            return None
        j = m.end()
    while True:
        k = skip_ws(s, j)
        if k < len(s) and s[k] == '[':
            j = match_group(s, k, '[', ']')
        elif k < len(s) and s[k] == '(' and IDENT.fullmatch(s[i:j].strip() or '_') is not None and s[i] != '(':
            j = match_group(s, k, '(', ')')     # a function-like macro or call: rc_site_target(i)
        elif s.startswith('->', k):
            m = IDENT.match(s, skip_ws(s, k + 2))
            if not m:
                return j
            j = m.end()
        elif k < len(s) and s[k] == '.' and not s.startswith('...', k):
            m = IDENT.match(s, skip_ws(s, k + 1))
            if not m:
                return j
            j = m.end()
        else:
            return j


def code_spans(s):
    """(start, end) of code outside comments, strings and preprocessor #include lines."""
    out = []
    i = 0
    start = 0
    n = len(s)
    while i < n:
        if s.startswith('/*', i):
            out.append((start, i))
            i = s.find('*/', i + 2)
            i = n if i < 0 else i + 2
            start = i
        elif s.startswith('//', i):
            out.append((start, i))
            i = s.find('\n', i)
            i = n if i < 0 else i
            start = i
        elif s[i] == '"' or (s[i] == "'" ):
            q = s[i]
            out.append((start, i))
            i += 1
            while i < n and s[i] != q and s[i] != '\n':
                i += 2 if s[i] == '\\' else 1
            i += 1
            start = i
        else:
            i += 1
    out.append((start, n))
    return out



def rewrite(text):
    spans = code_spans(text)
    in_code = []

    def code_at(pos):
        lo, hi = 0, len(spans)
        while lo < hi:
            mid = (lo + hi) // 2
            if spans[mid][1] <= pos:
                lo = mid + 1
            else:
                hi = mid
        return lo < len(spans) and spans[lo][0] <= pos < spans[lo][1]
    out = []
    last = 0
    count = 0
    for m in IMG.finditer(text):
        if m.start() < last or not code_at(m.start()):
            continue
        e = term_end(text, m.end())
        if e is None:
            continue
        term = text[m.end():e].strip()
        if not term:
            continue
        out.append(text[last:m.start()])
        out.append(f'X4P({term})')
        last = e
        count += 1
    out.append(text[last:])
    text = ''.join(out)
    # image[EXPR] -> X4P(EXPR)[0]
    spans = code_spans(text)
    out, last = [], 0
    for m in IDX.finditer(text):
        if m.start() < last or not code_at_spans(spans, m.start()):
            continue
        e = match_group(text, m.end() - 1, '[', ']')
        inner = text[m.end():e - 1].strip()
        out.append(text[last:m.start()])
        out.append(f'X4P({inner})[0]')
        last = e
        count += 1
    out.append(text[last:])
    return ''.join(out), count


def code_at_spans(spans, pos):
    lo, hi = 0, len(spans)
    while lo < hi:
        mid = (lo + hi) // 2
        if spans[mid][1] <= pos:
            lo = mid + 1
        else:
            hi = mid
    return lo < len(spans) and spans[lo][0] <= pos < spans[lo][1]




IMG = re.compile(r'(?<!->)(?<![\w.])(' + '|'.join(ALIASES) + r')\s*\+(?![+=])')
IDX = re.compile(r'(?<!->)(?<![\w.])image\[')


def rewrite_forward(text, name):
    spans = code_spans(text)
    out, last, count = [], 0, 0
    for m in IMG.finditer(text):
        if m.start() < last or not code_at_spans(spans, m.start()):
            continue
        e = term_end(text, m.end())
        if e is None:
            continue
        term = text[m.end():e].strip()
        if not term or kept(term, KEEP_FORWARD.get(name, ())):
            continue
        out.append(text[last:m.start()])
        out.append(f'X4P({term})' if m.group(1) == 'image' else f'X4B({m.group(1)},{term})')
        last = e
        count += 1
    out.append(text[last:])
    text = ''.join(out)
    spans = code_spans(text)
    out, last = [], 0
    for m in IDX.finditer(text):
        if m.start() < last or not code_at_spans(spans, m.start()):
            continue
        e = match_group(text, m.end() - 1, '[', ']')
        out.append(text[last:m.start()])
        out.append(f'X4P({text[m.end():e - 1].strip()})[0]')
        last = e
        count += 1
    out.append(text[last:])
    return ''.join(out), count


def code_at_spans(spans, pos):
    lo, hi = 0, len(spans)
    while lo < hi:
        mid = (lo + hi) // 2
        if spans[mid][1] <= pos:
            lo = mid + 1
        else:
            hi = mid
    return lo < len(spans) and spans[lo][0] <= pos < spans[lo][1]


def back_group(s, j, open_, close):
    """s[j] == close: index of the matching open."""
    depth = 0
    while j >= 0:
        c = s[j]
        if c == close:
            depth += 1
        elif c == open_:
            depth -= 1
            if depth == 0:
                return j
        j -= 1
    raise ValueError('unbalanced')


def left_start(s, i):
    """Start of the primary expression ending just before index i (exclusive), or None."""
    j = i - 1
    while j >= 0 and s[j] in ' \t':
        j -= 1
    end = j + 1
    while True:
        if j < 0:
            return None
        c = s[j]
        if c == ')':
            o = back_group(s, j, '(', ')')
            k = o - 1
            while k >= 0 and (s[k].isalnum() or s[k] == '_'):
                k -= 1
            if k + 1 < o and not s[k + 1:o].isdigit():   # a call: name(...)
                j = k
            else:
                j = o - 1
        elif c == ']':
            o = back_group(s, j, '[', ']')
            j = o - 1
            continue
        elif c.isalnum() or c == '_':
            while j >= 0 and (s[j].isalnum() or s[j] == '_'):
                j -= 1
        else:
            return None
        # postfix chain: ->name or .name before?
        if j >= 1 and s[j - 1:j + 1] == '->':
            j -= 2
            continue
        if j >= 0 and s[j] == '.' :
            j -= 1
            continue
        start = j + 1
        # a leading cast
        k = j
        while k >= 0 and s[k] in ' \t':
            k -= 1
        if k >= 0 and s[k] == ')':
            o = back_group(s, k, '(', ')')
            if CAST.fullmatch(s[o + 1:k].strip()):
                start = o
                j = o - 1
        return start


def rewrite_reverse(text, name, review):
    count = 0
    for alias in ALIASES:
        if alias == 'base' and name in ('session/join/join_world.h', 'diagnostics/traces/ik_diag.h', 'x4/tls.h', 'determinism/physics/contact.h',
                                        'determinism/physics/shape_order.h', 'determinism/float/rotation_win.h'):
            continue
        pat = re.compile(r'-\s*(?:\(\s*(?:uintptr_t|const unsigned char\s*\*|unsigned char\s*\*|uint64_t|size_t|intptr_t)\s*\)\s*)?' +
                         alias + r'\b(?!\s*[\[(+]|->|\.)')
        spans = code_spans(text)
        out, last = [], 0
        for m in pat.finditer(text):
            if not code_at_spans(spans, m.start()) or m.start() < last:
                continue
            ls = left_start(text, m.start())
            if ls is None or ls < last:
                review.append((name, text.count('\n', 0, m.start()) + 1, 'no left operand', text[max(0, m.start() - 60):m.end()]))
                continue
            left = text[ls:m.start()].strip()
            if left.endswith('_MAX') or kept(left, KEEP.get(name, ())):
                continue
            k = ls - 1
            while k >= 0 and text[k] in ' \t':
                k -= 1
            if k >= 0 and text[k] in '+-*/' and not text[k - 1:k + 1] in ('->', '++', '--'):
                review.append((name, text.count('\n', 0, m.start()) + 1, 'additive chain', text[max(0, ls - 40):m.end()]))
                continue
            out.append(text[last:ls])
            out.append(f'X4R({left})' if alias == 'image' else f'X4RB({alias},{left})')
            last = m.end()
            count += 1
        out.append(text[last:])
        text = ''.join(out)
    return text, count




def run(check, files=None, out=print):
    files = files or [f for f in T.gate_sources() if T.relative(f) not in SKIP]
    review, total = [], 0
    for f in files:
        t = f.read_text(encoding='utf-8')
        new, n = rewrite_forward(t, T.relative(f))
        new, m = rewrite_reverse(new, T.relative(f), review)
        if n + m:
            total += n + m
            out(f'{T.relative(f)}: {n} forward, {m} back')
            if not check:
                f.write_text(new, encoding='utf-8', newline='')
    for r in review:
        out('REVIEW %s:%d %s | %s' % (r[0], r[1], r[2], r[3].replace(chr(10), ' ')[:160]))
    return total, review


def main():
    check = '--check' in sys.argv
    total, review = run(check)
    print(('to rewrite: %d' if check else 'rewritten: %d') % total, 'review:', len(review))
    return 1 if check and (total or review) else 0


if __name__ == '__main__':
    sys.exit(main())
