"""Rewrite a module's X4 numbers into the x4 library's names, and list what needs a person.

    python tools/dev/native_x4_convert.py --uses <RESHAPE/inventory/names-uses.tsv> FILE ... [--write]

For every numeric literal of FILE (code, not comments or strings) the reshape's inventory placed (names-uses.tsv:
file, line, value, C name, from tools/dev/native_x4_names.py) and the data files hold (src/native/engine/x4/data, so the
generated header defines the name), the literal becomes the name when it is safe:
  - the name's kind fits where the literal sits: an RVA (X4_RVA_) in an X4P/X4B/hash_ok argument, a pin row, an
    X4R comparison or an RVA table; an offset (X4_OFF_) after `pointer +`, as a read's address or an index; a slot
    (X4_SLOT_) as a vtable index; any of them as the value of a #define;
  - the generated name keeps the literal's type (the name is unsigned: an unsigned literal, or a pointer offset, an
    index or an X4P argument, where the type does not change the code);
  - one name only: the inventory's row on that line, else the one name of that value in the file.
Everything else is listed (line, literal, why) for a person: two names for one value, a kind that does not fit,
a type that would change, an X4 number without a name. With --reads a raw read of a field,
read_local(base + X4_OFF_..., out, size), becomes x4_<class>_read_<field>_at(base, out, size), the same code. Without --write it only lists. Prove the result with the gate DLL's digest
(docs/NATIVE-SOURCE-LAYOUT.md section 8).
"""
import argparse
import collections
import difflib
import fnmatch
import re
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
import native_x4_scan as scan  # noqa: E402
import x4_facts  # noqa: E402

RVA_CONTEXTS = {'rva_arg', 'rva_compare', 'pin_rva', 'rva_table'}
OFFSET_CONTEXTS = {'plus_offset', 'read_arg', 'index'}
TYPE_FREE = {'plus_offset', 'read_arg', 'index', 'rva_arg', 'rva_inner'}   # the literal's type changes no code


def literal_type(text, value):
    """(unsigned, 64 bits) of a C integer literal as the compiler types it (hex: the first type that holds it)."""
    t = text.lower()
    unsigned, wide = 'u' in t, 'll' in t or (t.endswith('l') and not t.endswith('ll'))
    if not wide and value >= 1 << 32:
        wide = True
    if not unsigned and t.startswith('0x') and (value >= 1 << 63 or (1 << 31 <= value < 1 << 32 and not wide)):
        unsigned = True   # a hex literal that does not fit the signed type is unsigned
    return unsigned, wide


def type_free(row):
    """The literal's type changes no code here: an offset after a pointer (not after an integer macro such as
    INT32_MIN), a read's address, an index, an X4P argument, a pin row, a comparison with an X4R value."""
    ctx = set(row['ctx'])
    if ctx & {'read_arg', 'index', 'rva_arg', 'rva_inner', 'rva_compare', 'pin_rva', 'pin_length'}:
        return True
    base = row.get('base') or ''
    return 'plus_offset' in ctx and bool(base) and not base.isupper()


PROPOSED = set()   # the C names of the data's unverified facts (generated_names() leaves them out)


def generated_names():
    """C name -> (kind, value, unsigned) of every verified constant the generated header defines: a fact with
    status=proposed (tools/dev/x4_verify.py: no check of X4 confirmed it) is never placed; its names go to PROPOSED."""
    out = {}
    for s in x4_facts.parse(x4_facts.data_files()):
        up = s.name.upper()
        if 'id' in s.attrs:
            out[f'X4_CLASS_{up}'] = ('const', int(s.attrs['id'], 0), False)
        for f in s.facts:
            n = f.name.upper()
            if f.attrs.get('status') == 'proposed':
                PROPOSED.update({f'X4_OFF_{up}_{n}', f'X4_SLOT_{up}_{n}', f'X4_RVA_{up}_{n}', f'X4_{up}_{n}',
                                 f'x4_fn_{s.name}_{f.name}', f'x4_pin_{s.name}_{f.name}'})
                continue
            if f.kind == 'field':
                out[f'X4_OFF_{up}_{n}'] = ('field', f.value, f.value >= 0)
            elif f.kind == 'slot':
                out[f'X4_SLOT_{up}_{n}'] = ('slot', f.value, True)
            elif f.kind in ('function', 'site', 'global', 'rva', 'pin'):
                out[f'X4_RVA_{up}_{n}'] = ('rva', f.value, True)
                if f.kind in ('function', 'pin'):   # the inventory names the object; a literal takes the RVA
                    out[f'x4_{"fn" if f.kind == "function" else "pin"}_{s.name}_{f.name}'] = \
                        ('rva', f.value, True, f'X4_RVA_{up}_{n}')
            elif f.kind == 'const':
                out[f'X4_{up}_{n}'] = ('const', f.value, f.attrs.get('type') != 'int' and f.value >= 0)
    return out


def field_accessors():
    """X4_OFF_ name -> (class, field, type or None): the read-into accessor x4_<class>_read_<field> of each field."""
    out = {}
    for s in x4_facts.parse(x4_facts.data_files()):
        for f in s.facts:
            if f.kind == 'field':
                out[f'X4_OFF_{s.name.upper()}_{f.name.upper()}'] = (s.name, f.name, f.attrs.get('type'))
    return out


# read_local(BASE + X4_OFF_..., OUT, SIZE), BASE a name (a cast to a byte or void pointer before it allowed)
READ = re.compile(r'\bread_local\(\s*((?:\(\s*(?:const\s+)?(?:unsigned\s+char|uint8_t|char|void)\s*\*\s*\)\s*)?'
                  r'[A-Za-z_]\w*)\s*\+\s*(X4_OFF_\w+)\s*,')


BYTE_POINTER = r'(?:const\s+)?(?:unsigned\s+char|uint8_t|char|void)\s*(?:const\s*)?\*\s*'


def byte_pointer(text, name):
    """Whether every declaration of `name` in the file is a byte or void pointer (pointer + offset counts bytes)."""
    other = re.search(r'\b(?!unsigned\b|const\b|char\b|void\b|uint8_t\b)\w+\s*\*\s*' + re.escape(name) + r'\s*[,;=)\[]',
                      text)
    return bool(re.search(BYTE_POINTER + re.escape(name) + r'\s*[,;=)\[]', text)) and not other


def reads_into_accessors(text, accessors):
    """The raw reads of a field become its bridge accessor x4_<class>_read_<field>_at(base, out, size): the same
    pointer arithmetic and read_local (the handle form, through x4_<class>_from_pointer, changes the code: an
    integer round trip). [(line, accessor)] done."""
    done = []

    def swap(m):
        entry = accessors.get(m.group(2))
        base = m.group(1)
        cast = base.startswith('(')
        if entry is None or not cast and not byte_pointer(text, base):
            return m.group(0)   # a pointer of another type scales the offset: left as it is
        cls, field, _t = entry
        done.append((text.count('\n', 0, m.start()) + 1, f'x4_{cls}_read_{field}_at'))
        return f'x4_{cls}_read_{field}_at({m.group(1)},'
    return READ.sub(swap, text), done


def reason_class(why):
    """The class of what is left: type would change, two names on the line, kind doesn't fit, name missing, byte
    table, slot as byte offset, pin row (step 3), offset not placed (another line of the file names the value: the
    same class's field, or another's?), offset on several pointers, held for a ratchet."""
    if 'an unverified fact' in why:
        return 'unverified fact'
    if 'the frozen Linux gate compiles this code' in why:
        return 'Linux-shared code'
    if 'removed by the name audit' in why:
        return 'removed by the name audit'
    if 'a value-suffixed name' in why:
        return 'value-suffixed name'
    if 'a hex-suffixed name' in why:
        return 'hex-suffixed name'
    if 'a name repeating its class word' in why:
        return 'repeated class word'
    if ': rejected (' in why:
        return 'rejected by the name audit'
    if 'on our own pointer' in why:
        return 'our own pointer'
    if 'a constant named like the function' in why:
        return 'constant named like a function'
    if ': unsure name' in why:
        return 'unsure name'
    if ': class not stated' in why:
        return 'class not stated'
    if ': name chosen elsewhere' in why:
        return 'name chosen elsewhere'
    if ': ambiguous class in the module' in why:
        return 'ambiguous class in the module'
    if 'an array size in a declaration' in why:
        return 'array size'
    if ': no function starts here' in why:
        return 'no function starts here'
    if 'not on this line' in why:
        return 'offset not placed'
    if 'placed on several pointers' in why:
        return 'offset on several pointers'
    if 'would break a ratchet' in why:
        return 'held for a ratchet'
    if 'type would change' in why:
        return 'type would change'
    if why.startswith('two names'):
        return 'two names on the line'
    if 'pin row' in why:
        return 'pin row (step 3)'
    if 'byte table' in why:
        return 'byte table'
    if 'a slot name where' in why:
        return 'slot as byte offset'
    if 'name where the literal sits' in why:
        return "kind doesn't fit"
    if 'do not hold' in why or why == 'no name':
        return 'name missing'
    return 'other'


DOUBT = '\t'   # C name + DOUBT + why: a place the tool does not name (it follows the line like a name)
PROV = '\x1f'   # ... + PROV + folders|sure|stated class|atlas|primary: the place's provenance (names-uses columns)


REMOVED = {}   # (file, line, C name) -> why: single placements the full name audit took out (--removed)
ENGINE = ROOT / 'src/native/engine'
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"', re.M)
NOT_DEFINED = re.compile(r'^\s*#\s*(?:ifndef\s+(\w+)|if\s+!\s*defined\s*\(?\s*(\w+))')
LINUX_GUARDS = set()   # the macros the Linux gate defines before it includes a shared module (PATH_DET_MANAGER, ...)


def linux_shared():
    """The engine's files the frozen Linux gate also compiles (included from linux/, transitively, outside linux/).
    The Linux gate does not include the generated facts, so their shared code must keep its numbers. Also collects
    the macros linux/ defines (LINUX_GUARDS): '#ifndef' one of them opens code only the Windows gate compiles."""
    seen, todo = set(), sorted((ENGINE / 'linux').glob('*.[ch]'))
    for path in todo:
        LINUX_GUARDS.update(re.findall(r'^\s*#\s*define\s+([A-Z_][A-Z0-9_]*)\b',
                                       path.read_text(encoding='utf-8', errors='replace'), re.M))
    while todo:
        path = todo.pop()
        if path in seen or not path.exists():
            continue
        seen.add(path)
        for inc in INCLUDE.findall(path.read_text(encoding='utf-8', errors='replace')):
            for candidate in (ENGINE / inc, path.parent / inc):
                if candidate.exists():
                    todo.append(candidate.resolve())
                    break
    return {p.relative_to(ROOT).as_posix() for p in seen
            if p.is_relative_to(ENGINE) and p.relative_to(ENGINE).parts[0] != 'linux'}


def windows_only_lines(text, guards=frozenset()):
    """The lines inside '#ifndef <X>' (or '#if !defined(<X>)') up to its #else or #endif, where X ends in _OWN_PLATFORM
    or is one of `guards` (the macros the Linux gate defines): the parts of a shared module it does not compile."""
    out, stack = set(), []   # stack of (opens a Windows-only block, still inside its first branch)
    for i, line in enumerate(text.split('\n'), 1):
        directive = re.match(r'\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b', line)
        if directive:
            word = directive.group(1)
            if word in ('if', 'ifdef', 'ifndef'):
                m = NOT_DEFINED.match(line)
                macro = (m.group(1) or m.group(2)) if m else ''
                own = bool(macro) and (macro.endswith('_OWN_PLATFORM') or macro in guards)
                stack.append([own, own])
            elif word in ('elif', 'else') and stack:
                stack[-1][1] = False
            elif word == 'endif' and stack:
                stack.pop()
            continue
        if any(inside for _own, inside in stack):
            out.add(i)
    return out


LINUX_SHARED = None   # computed on first use
# Off by default: the frozen Linux gate has not compiled since before the reshape (RESHAPE FOUND-BUGS.md, 08:15),
# so leaving its shared code unnamed protects no build. --leave-linux-shared turns the rule on for whoever makes it
# build again.
LEAVE_LINUX_SHARED = False


def load_removed(path):
    """names-removed.tsv (file, line, literal, name, why): placements the name audit judged other than RIGHT; the
    line is the unconverted file's, as pass-a-placed lists it."""
    out = {}
    for line in Path(path).read_text(encoding='utf-8').split('\n')[1:] if path else ():
        cols = line.split('\t')
        if len(cols) >= 5 and cols[1].strip().isdigit():
            out[cols[0].strip(), int(cols[1]), cols[3].strip()] = cols[4].strip()
    return out


def load_rejected(path):
    """(file or '*', value, C name) -> why, from a names-rejected.tsv (file, value, c_name, why): names an audit or a
    person found wrong, in one file or ('*') everywhere."""
    out = {}
    for line in Path(path).read_text(encoding='utf-8').split('\n')[1:] if path else ():
        cols = line.split('\t')
        if len(cols) >= 4:
            out[cols[0], int(cols[1].rstrip('uUlL'), 0), cols[2]] = cols[3]
    return out


def load_uses(path, rejected=None):
    """file -> value -> [(line, C name)]. With names-uses' provenance columns (folders, sure, stated class, atlas), a
    place no sure proposal made ('unsure name'), an offset or slot whose pointer's class no proposal stated there
    ('class not stated'), and a place whose proposals named the fact otherwise than the name chosen among all of its
    proposals ('name chosen elsewhere'), carry their doubt after the name: listed for a person, never named; so does a
    name `rejected` (load_rejected) for that file or everywhere. The provenance rides after the name too (convert()
    takes it off; --placed lists it)."""
    rejected = rejected or {}
    out = collections.defaultdict(lambda: collections.defaultdict(list))
    for line in Path(path).read_text(encoding='utf-8').split('\n')[1:]:
        cols = line.split('\t')
        if len(cols) < 5:
            continue
        name = cols[4]
        value = int(cols[2], 0)
        why = rejected.get((cols[0], value, name)) or rejected.get(('*', value, name))
        if why:
            name += DOUBT + 'rejected (' + why + ')'
        elif len(cols) >= 10:
            if cols[7] != 'yes':
                name += DOUBT + 'unsure name'
            elif cols[3] in ('field', 'slot') and not cols[8]:
                name += DOUBT + 'class not stated'
            elif len(cols) >= 11 and cols[10] == 'no' and cols[5] not in ('data', 'settled'):
                name += DOUBT + 'name chosen elsewhere'
            elif cols[3] == 'function' and cols[9] == 'no':
                name += DOUBT + 'no function starts here'   # a pin inside a function named as the function
            name += PROV + '|'.join(cols[6:10] + [cols[11] if len(cols) > 11 else 'yes'])
        out[cols[0]][int(cols[2], 0)].append((int(cols[1]), name))
    return out


def fits_kind(kind, row):
    """Whether a name of this kind fits where the literal sits."""
    ctx = set(row['ctx'])
    if row['define']:
        return True
    if kind == 'rva':
        return bool(ctx & RVA_CONTEXTS) or 'rva_inner' in ctx
    if kind == 'field':
        return bool(ctx & OFFSET_CONTEXTS)
    if kind == 'slot':
        return 'vtable_index' in ctx
    # A constant in a comparison only: after a pointer it is a field (the name audit found a vtable byte offset
    # constant named on self + 0x70, the model's behaviour field).
    return 'compare' in ctx


NOT_X4 = ('NtCurrentTeb', 'NtCurrentPeb', '__readgsqword', 'teb')   # Windows' thread block: never an X4 object
DECLARED_BOUND = re.compile(r'\b[A-Za-z_]\w*(?:\s+|\s*\*+\s*)[A-Za-z_]\w*\s*\[\s*$')   # 'type name[' before a literal


def own_pointer(row):
    """The literal is added to our own buffer or to Windows' thread block, not to an X4 object."""
    base = row.get('base') or ''
    return bool(scan.OUR_BASE.search(base)) or base.startswith(('out', 'buf', 'row', 'nmesh_', 'test_')) or \
        base_name(base) in NOT_X4


def hex_suffixed(name, value):
    """True when the name's last word is a number in hex: the value itself, or digits mixed with a-f."""
    last = name.rsplit('_', 1)[-1].lower()
    if last == f'{value:x}' and len(last) > 2:
        return True
    return len(last) >= 2 and re.fullmatch(r'[0-9a-f]+', last) is not None and re.search(r'[0-9]', last) is not None \
        and re.search(r'[a-f]', last) is not None


def repeated_word(name):
    """True when two neighbouring words of the name are one word (CONSTANTS_CONSTANT, OPTIONS_OPTION)."""
    words = name.split('_')[1:]
    if words and words[0] in ('OFF', 'RVA', 'SLOT'):
        words = words[1:]
    return any(a.rstrip('S') == b.rstrip('S') for a, b in zip(words, words[1:]))


def decide(row, uses_here, generated):
    """(C name, None or a note) to rewrite, or (None, why); why 'quiet' lists nothing."""
    v = row['value']
    candidates = uses_here.get(v, [])
    known = [(line, c) for line, c in candidates if c in generated and generated[c][1] == v]
    if not known:
        if candidates:
            if candidates[0][1] in PROPOSED:
                return None, f'{candidates[0][1]}: an unverified fact (status=proposed)'
            return None, f'named {candidates[0][1]}, which the data files do not hold yet'
        return None, 'no name'
    on_line = sorted({c for line, c in known if line == row['line']})
    if on_line:
        names = on_line
    else:
        # Not placed by the inventory: the value's names in the file whose kind fits here (none: a size, a count);
        # only for a hex literal of at least 0x10 not added to our own buffer.
        if row['text'][:2].lower() != '0x' or v < 0x10 or own_pointer(row):
            return None, 'quiet'
        # Only an RVA names its value wherever it stands. An offset or a slot names a place in one class's object: the
        # same number on another pointer is another class's field (a tree node's +0x10 is no thread state's), and a
        # constant in a comparison is too often our own. Those only where the inventory placed them.
        names = sorted({c for _l, c in known if generated[c][0] == 'rva' and fits_kind('rva', row)})
        if not names:
            offsets = sorted({c for _l, c in known if generated[c][0] in ('field', 'slot') and
                              fits_kind(generated[c][0], row)})
            if offsets:
                return None, f'{", ".join(offsets[:3])}: the file names this offset elsewhere, not on this line'
            return None, 'quiet'
    if len(names) > 1:
        return None, f'two names: {", ".join(names[:3])}'
    name = names[0]
    kind, _value, unsigned = generated[name][:3]
    name = generated[name][3] if len(generated[name]) > 3 else name
    ctx = set(row['ctx'])
    if 'byte_table' in ctx:
        return None, f'{name}: inside a byte table'
    if ctx & {'pin_rva', 'pin_length'}:
        # A pin row {rva, size, "sha"} becomes a needs list in step 3; named here, the formatter splits it over
        # continued lines that the build table's text scanners no longer read as one row.
        return None, f'{name}: in a pin row (step 3)'
    if kind in ('field', 'slot') and own_pointer(row):
        return None, f'{name}: on our own pointer or Windows\' thread block ({row.get("base")}), not an X4 object'
    if kind == 'const' and 'X4_RVA_' + name[3:] in generated:
        # A pin's or a comparison's length named exactly like its function: a reader takes it for the function.
        return None, f'{name}: a constant named like the function {"X4_RVA_" + name[3:]} (needs _length)'
    if kind in ('field', 'const') and name.lower().endswith(f'_{v:x}'):
        # A value-suffixed name: the 'one name, N values' rule gave this value another value's name, so its meaning
        # was never chosen for it (camera +0x40, view_banks_40, is a bank's entries). Never placed until renamed.
        return None, f'{name}: a value-suffixed name, never chosen for its own value'
    if hex_suffixed(name, v):
        # An address or a pin length as the last word (..._2CBEF20, CONSTRUCT_6A): two facts got one name and the
        # tool told them apart by a number, so neither name says what the fact is. The name audit fails them.
        return None, f'{name}: a hex-suffixed name, unfinished'
    if repeated_word(name):
        # The class word again as the name's first word (CONSTANTS_CONSTANT_PI): no name a reader would choose.
        return None, f'{name}: a name repeating its class word'
    fits = fits_kind(kind, row)
    literal_unsigned, literal_wide = literal_type(row['text'], v)
    same_type = literal_unsigned == unsigned and literal_wide == (v >= 1 << 32)
    if not fits:
        return None, f'{name}: a {kind} name where the literal sits ({",".join(row["ctx"]) or "plain"})'
    if not same_type and not type_free(row):
        return None, f'{name}: its type would change ({row["text"]})'
    return name, None


def at_revision(rev, rel):
    """The text of a repository file at a revision, or None."""
    result = subprocess.run(['git', 'show', f'{rev}:{rel}'], cwd=ROOT, capture_output=True)
    return result.stdout.decode('utf-8', 'replace') if result.returncode == 0 else None


def follow_lines(uses_here, old_lits, new_lits):
    """The inventory's rows (line, name) per value moved from the old text's lines to today's: the k-th literal of
    the old text is the one difflib pairs with it in today's (a formatter moves lines, never literals)."""
    old_values = [r['value'] for r in old_lits]
    new_values = [r['value'] for r in new_lits]
    pairs = {}
    for a, b, n in difflib.SequenceMatcher(None, old_values, new_values, autojunk=False).get_matching_blocks():
        for k in range(n):
            pairs[a + k] = b + k
    by_place = collections.defaultdict(list)
    for v, rows in uses_here.items():
        for line, name in rows:
            by_place[line, v].append(name)
    out = collections.defaultdict(list)
    for i, r in enumerate(old_lits):
        for name in by_place.get((r['line'], r['value']), ()):
            if i in pairs:
                out[r['value']].append((new_lits[pairs[i]]['line'], name))
    return out


def base_name(base):
    """The pointer a literal is added to, by its last name ('(unsigned char *)controller' -> 'controller')."""
    names = re.findall(r'[A-Za-z_]\w*', base or '')
    return names[-1] if names else ''


def convert(path, uses, generated, moved=None, accessors=None, rev=None, hold=None, text=None, placed=None):
    """(new text, rewrites [(line, literal, name)], open items [(line, literal, why)]). moved: old path -> new path
    (RESHAPE/tree-map.tsv), for a tree from before the move (the inventory names the new paths). hold: line -> why,
    lines whose literals stay (a ratchet). text: the file's text (default: read from path). placed: a list that gets
    (line, literal, name, provenance 'folders|sure|stated class|atlas') of each named literal."""
    hold = hold or {}
    text = path.read_text(encoding='utf-8') if text is None else text
    lits, _roles, _raw = scan.scan_file(path, None, text=text)
    rel = path.resolve().relative_to(ROOT).as_posix()
    global LINUX_SHARED
    if LINUX_SHARED is None:
        LINUX_SHARED = linux_shared() if LEAVE_LINUX_SHARED else set()
    shared = LINUX_SHARED
    windows_only = windows_only_lines(text, LINUX_GUARDS) if rel in shared else set()
    uses_here = uses.get((moved or {}).get(rel, rel), {})
    old_rel = rel
    if not uses_here and rev:
        # A part of a module split since the inventory (<folder>/<module>/<part>.h): the umbrella's rows and text
        # at REV (the part's literals are a run of the umbrella's).
        umbrella = Path(rel).parent.as_posix() + '.h'
        if umbrella in uses:
            uses_here, old_rel = uses[umbrella], umbrella
    if rev and uses_here:
        old = at_revision(rev, old_rel)
        if old is not None:
            old_lits, _r, _w = scan.scan_file(path, None, text=old)
            uses_here = follow_lines(uses_here, old_lits, lits)
    # The places the inventory doubts (load_uses): never named, listed with their doubt; the rest decide as before.
    # A value the module's proposals gave two or more offset or slot facts (classes): a proposal's module-wide list of
    # lines cannot say which one a line means, so only a proposal's own line is named (the name audit's rule a: nav
    # octree's builder field landed on the octree, a tree node and a lock).
    classes_of = collections.defaultdict(set)
    for v, places in uses_here.items():
        for _line, name in places:
            c = name.partition(PROV)[0].partition(DOUBT)[0]
            if c.startswith(('X4_OFF_', 'X4_SLOT_')):
                classes_of[v].add(c)
    doubts, prov_of = {}, {}
    for v, places in list(uses_here.items()):
        sure = []
        for line, name in places:
            name, _sep, prov = name.partition(PROV)
            if DOUBT not in name and len(classes_of[v]) > 1 and prov.split('|')[-1] == 'no':
                name += DOUBT + 'ambiguous class in the module'
            if DOUBT in name:
                doubts.setdefault((line, v), name.replace(DOUBT, ': '))
            else:
                sure.append((line, name))
                prov_of[line, v, name] = prov
        uses_here[v] = sure

    def provenance_of(row, name):
        """The provenance of the place that gave this literal its name ('inferred': an RVA named by its value)."""
        for line, c in uses_here.get(row['value'], ()):
            if line == row['line'] and (c == name or generated.get(c, ())[3:4] == (name,)):
                return prov_of.get((line, row['value'], c)) or '||||'
        return 'inferred||||'
    # An offset or slot name the inventory placed on pointers of different names in one file: a proposal spread one
    # class's field over another's objects (path_pass's tree node +0x10 took a thread state's name). Left.
    bases = collections.defaultdict(set)
    for row in lits:
        doubted = doubts.get((row['line'], row['value']))
        here = uses_here.get(row['value'], []) + ([(row['line'], doubted.split(': ')[0])] if doubted else [])
        for line, c in here:
            if line == row['line'] and generated.get(c, ('',))[0] in ('field', 'slot'):
                bases[c].add(base_name(row.get('base')))
    spread = {c: sorted(b) for c, b in bases.items() if len(b) > 1}
    done, todo, edits = [], [], []
    for row in lits:
        doubted = doubts.get((row['line'], row['value']))
        if doubted:
            todo.append((row['line'], row['text'], f'{doubted} (the inventory placed it here)'))
            continue
        if row['value'] < 8 and not uses_here.get(row['value']):
            continue   # small numbers nobody named
        name, why = decide(row, uses_here, generated)
        if name and rel in shared and row['line'] not in windows_only:
            name, why = None, f'{name}: the frozen Linux gate compiles this code and has no generated facts'
        if name and (rel, row['line'], name) in REMOVED:
            name, why = None, f'{name}: removed by the name audit ({REMOVED[rel, row["line"], name]})'
        if name and DECLARED_BOUND.search(text, text.rfind('\n', 0, row['col']) + 1, row['col']):
            # The size of an array a declaration makes (unsigned char box[0x30]): our own buffer, never an X4 name
            # (the name audit's rule b).
            name, why = None, f'{name}: an array size in a declaration'
        if name in spread:
            name, why = None, f'{name}: placed on several pointers ({", ".join(spread[name][:4])}): one class?'
        if name and row['line'] in hold:
            name, why = None, f'{name}: held, the named function or line would break a ratchet ({hold[row["line"]]})'
        if name:
            edits.append((row['col'], row['col'] + len(row['text']), name))
            done.append((row['line'], row['text'], name + (f'   ({why})' if why else '')))
            if placed is not None:
                placed.append((row['line'], row['text'], name, provenance_of(row, name)))
        elif why != 'quiet' and (uses_here.get(row['value']) or why != 'no name'):
            todo.append((row['line'], row['text'], why))
    out = text
    for start, end, name in sorted(edits, reverse=True):
        out = out[:start] + name + out[end:]
    if accessors is not None:
        out, reads = reads_into_accessors(out, accessors)
        done += [(line, 'read_local', name) for line, name in reads]
    return out, done, todo


def ratchet_holds(old, new, done):
    """{original line: why} to hold so that `new`, the formatted conversion of `old`, adds no function over 60 lines
    and no line over 110 columns (tools/dev/native_ratchets.py): every line of a function that would cross or gain a
    long line, and the top-level rewrites on a top-level line that would be too long. Empty: nothing grows."""
    import native_ratchets as R

    def spans(t):
        return R.file_level(R.code_tokens(R.F.tokens(t))[1])[0]

    def long_lines(t, functions):
        """{function index or None: [long line numbers]}"""
        out = collections.defaultdict(list)
        for i, line in enumerate(t.split('\n'), 1):
            if len(line) > R.COLUMNS:
                out[next((k for k, (a, b) in enumerate(functions) if a <= i <= b), None)].append(i)
        return out

    old_f, new_f = spans(old), spans(new)
    if len(old_f) != len(new_f):
        return {line: 'the functions differ' for line, _l, _n in done}
    over = lambda span: span[1] - span[0] + 1 > R.FUNCTION_LINES
    holds = {}
    old_long, new_long = long_lines(old, old_f), long_lines(new, new_f)
    for k, (o, n) in enumerate(zip(old_f, new_f)):
        why = 'function over 60 lines' if over(n) and not over(o) else \
            'line over 110' if len(new_long.get(k, ())) > len(old_long.get(k, ())) else None
        if why:
            holds.update({line: why for line in range(o[0], o[1] + 1)})
    if len(new_long.get(None, ())) > len(old_long.get(None, ())):
        lines = new.split('\n')
        for i in new_long[None]:
            for line, _literal, name in done:
                if name.split()[0] in lines[i - 1] and not any(a <= line <= b for a, b in old_f):
                    holds.setdefault(line, 'line over 110')
    return holds


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('files', nargs='+', type=Path)
    ap.add_argument('--uses', required=True, type=Path, help="the inventory's names-uses.tsv")
    ap.add_argument('--write', action='store_true', help='rewrite the files (else only list)')
    ap.add_argument('--tree-map', type=Path, help='old path TAB new path, for a tree from before the move')
    ap.add_argument('--uses-rev', help="the revision whose lines the inventory names (the formatter moved them since)")
    ap.add_argument('--left', type=Path, help='write what is left for a person: file, line, literal, reason, detail')
    ap.add_argument('--reads', action='store_true',
                    help='also turn read_local(base + X4_OFF_..., out, size) into x4_<class>_read_<field>_at')
    ap.add_argument('--rejected', type=Path,
                    help='names-rejected.tsv: file (or *), value, c_name, why: names an audit or a person found wrong')
    ap.add_argument('--removed', type=Path,
                    help='names-removed.tsv: file, line, literal, name, why: single placements the full audit took out')
    ap.add_argument('--placed', type=Path,
                    help='write every name placed with its provenance: file, line, literal, name, folders, sure, '
                         'stated class, atlas (an audit samples by these)')
    ap.add_argument('--leave-linux-shared', action='store_true',
                    help='name nothing the Linux gate also compiles (outside its Windows-only blocks)')
    ap.add_argument('--keep-ratchets', action='store_true',
                    help='with --write: write each file formatted (tools/dev/native_format.py), holding the literals of '
                         'any function or line the rewrite would take over 60 lines or 110 columns')
    a = ap.parse_args(argv)
    if a.keep_ratchets and not a.write:
        ap.error('--keep-ratchets needs --write')
    binary = None
    if a.keep_ratchets:
        import native_format as F
        binary = F.clang_format()
    global LEAVE_LINUX_SHARED
    LEAVE_LINUX_SHARED = a.leave_linux_shared
    generated = generated_names()
    uses = load_uses(a.uses, load_rejected(a.rejected))
    REMOVED.update(load_removed(a.removed))
    moved = {}
    if a.tree_map:
        for line in a.tree_map.read_text(encoding='utf-8').split('\n'):
            cols = line.split('\t')
            if len(cols) >= 2:
                moved[cols[0]] = cols[1]
    total_done = total_todo = 0
    left = ['file\tline\tliteral\treason\tdetail']
    placed_rows = ['file\tline\tliteral\tname\tfolders\tsure\tstated_class\tatlas\tprimary']
    ignore = ROOT / 'src/native/.clang-format-ignore'   # the generated tables: their generator owns their numbers
    generated_files = [line.strip() for line in ignore.read_text(encoding='utf-8').split('\n')
                       if line.strip() and not line.startswith('#')] if ignore.exists() else []
    for path in a.files:
        rel_native = path.resolve().relative_to(ROOT / 'src/native').as_posix()
        if any(fnmatch.fnmatch(rel_native, pattern) for pattern in generated_files):
            print(f'{rel_native}: generated, left as it is', file=sys.stderr)
            continue
        accessors = field_accessors() if a.reads else None
        placed = []
        out, done, todo = convert(path.resolve(), uses, generated, moved, accessors, a.uses_rev, placed=placed)
        if binary is not None and done:
            original, hold = path.read_text(encoding='utf-8'), {}
            for _ in range(8):
                laid = F.text(F.layout(binary, path, out.encode('utf-8', 'surrogateescape')))
                more = {k: v for k, v in ratchet_holds(original, laid, done).items() if k not in hold}
                if not more:
                    out = laid
                    break
                hold.update(more)
                placed = []
                out, done, todo = convert(path.resolve(), uses, generated, moved, accessors, a.uses_rev, hold,
                                          placed=placed)
                if not done:
                    break
            else:
                raise SystemExit(f'{path}: the ratchet holds do not settle')
        total_done += len(done)
        total_todo += len(todo)
        rel = path.resolve().relative_to(ROOT).as_posix()
        for line, literal, name in done:
            print(f'{rel}:{line}: {literal} -> {name}')
        for line, literal, why in todo:
            print(f'{rel}:{line}: {literal} NEEDS A PERSON: {why}')
            left.append(f'{rel}\t{line}\t{literal}\t{reason_class(why)}\t{why}')
        placed_rows += [f'{rel}\t{line}\t{literal}\t{name}\t' + prov.replace('|', '\t')
                        for line, literal, name, prov in placed]
        if a.write and done:
            path.write_text(out, encoding='utf-8', newline='')
    if a.placed:
        a.placed.parent.mkdir(parents=True, exist_ok=True)
        a.placed.write_text('\n'.join(placed_rows) + '\n', encoding='utf-8', newline='\n')
    if a.left:
        a.left.parent.mkdir(parents=True, exist_ok=True)
        a.left.write_text('\n'.join(left) + '\n', encoding='utf-8', newline='\n')
    print(f'{total_done} rewritten{"" if a.write else " (listed only; --write rewrites)"}, {total_todo} for a person',
          file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main())
