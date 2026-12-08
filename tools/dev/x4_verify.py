"""Give every X4 fact of the inventory data its standing: status=audited, verified, evidenced or proposed
(src/native/engine/x4/data/inventory). Audited: a name audit judged its MEANING right (a RIGHT verdict, or a name the
audit's finding settled); verified: a machine check confirmed it EXISTS as the kind says (below), not what its name
claims.

    python tools/dev/x4_verify.py --image <9.00 X4.exe> --atlas <atlas.db> [--audit <name-audit .tsv> ...]
        [--evidence <names-overrides.tsv>] [--hand <RESHAPE inventory pass-a-hand>] [--write]

The inventory's facts are the folders' proposals: most were never checked against X4. A fact is verified when a
machine check of X4 9.00 or an audit confirms it:
  - a field: X4's code accesses that offset on that very class (the atlas's typed accesses), or a method of that
    class (its own: in its vtable and not in a base's, or named so by the atlas) accesses its this + offset (a base's
    or a derived class's access says the field belongs there, so it does not count);
  - a slot: that class's vtables (the atlas, from RTTI) have that slot;
  - a function: a .pdata function starts there and the atlas names it with the fact's class and method (a function
    the atlas knows only by its class, vfuncN, says nothing about the name);
  - a pin: it starts at a verified function of its class with the same name;
  - a global: X4's code references it;
  - a site: its kind can be checked (call, load, jump, entry, slot; a site without one gets the kind and target its
    bytes decode to, written into the data), the image agrees (tools/dev/x4_facts.py's site check) and the function
    or global it targets is verified;
  - any fact: the name audit judged a placement of it RIGHT (--audit rows: file, line, value, name, risk, verdict),
    or a person settled its name with evidence (--evidence: names-overrides.tsv rows with a note).
A fact is evidenced when a hand part's evidence row names it (--hand: pass-a-hand/<folder>.tsv, confidence 'checked
against the atlas', 'checked against the 9.00 image' or 'inferred from code') and nameaudit has sampled and passed
that hand part (pass-a-hand/SAMPLED.tsv: folder, hand commit, verdict file, passed|failed). A verdict WRONG, WRONG
CLASS, TOO VAGUE or TOO SPECIFIC makes a fact proposed whatever else says. Everything else is proposed. The
hand-written data files (data/*.facts) are a person's and carry no status. tools/dev/native_x4_convert.py names
verified and evidenced facts; the generated header says which. Without --write it only counts. The atlas is local
(decompiled X4: never committed); the marks are the result.
"""
import argparse
import collections
import re
import sqlite3
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import x4_facts  # noqa: E402

BAD = {'WRONG', 'WRONG CLASS', 'TOO VAGUE', 'TOO SPECIFIC'}
CHECKED_SITES = {'call', 'load', 'jump', 'entry', 'slot'}
HAND_CONFIDENCE = {'checked against the atlas', 'checked against the 9.00 image', 'inferred from code'}


def snake(name):
    name = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', name)
    name = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', name)
    return re.sub(r'[^a-z0-9]+', '_', name.lower()).strip('_')


class Atlas:
    """What the local atlas of X4 9.00 says (read only)."""

    def __init__(self, path):
        db = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
        names = {i: snake(n.split('::')[-1]) for i, n in db.execute('select id, name from cid')}
        self.fields = collections.defaultdict(set)   # offset -> classes whose code accesses it
        for c, off in db.execute('select distinct cls, off from tacc'):
            self.fields[off].add(names.get(c, ''))
        self.slots = collections.defaultdict(set)
        in_vtable = collections.defaultdict(set)   # function -> classes whose vtables hold it
        for c, slot, fn in db.execute('select cls, slot, fn from vt'):
            cls = snake((c or '').split('::')[-1])
            self.slots[slot].add(cls)
            in_vtable[fn].add(cls)
        bases = collections.defaultdict(set)
        for name, base_list in db.execute('select name, bases from cls'):
            for b in (base_list or '').split(';'):
                if b and b != name:
                    bases[snake(name.split('::')[-1])].add(snake(b.split('::')[-1]))
        self.methods = {}   # rva -> (class, method) of a function the atlas names with a class and a method
        for rva, name in db.execute('select rva, name from fn'):
            cm = self.class_method(name or '')
            if cm:
                self.methods[rva] = cm
        # A function's own classes: the atlas names it so, or its vtable holds it and no base's does (an inherited
        # method is the base's).
        self.owners = collections.defaultdict(set)
        for fn, classes in in_vtable.items():
            self.owners[fn] = {c for c in classes if not bases[c] & classes}
        for fn, (cls, _m) in self.methods.items():
            self.owners[fn].add(cls)
        self.this_fields = collections.defaultdict(set)   # offset -> classes whose own methods access this + it
        for off, fn in db.execute("select distinct off, fn from acc where org = 'a0'"):
            for cls in self.owners.get(fn, ()):
                self.this_fields[off].add(cls)
        self.referenced = {d for (d,) in db.execute('select distinct dst from ref')}

    @staticmethod
    def class_method(name):
        """(snake class, snake method) of an atlas function name: A::Class::Method, A::Class_Method; a constructor
        is 'construct', a destructor 'destruct'; None for a name without both (FUN_..., ours, vfuncN)."""
        if name.startswith(('lockstep', 'FUN_', '<lambda')) or '::' not in name:
            return None
        parts = name.split('::')
        if len(parts) >= 3:
            cls, method = parts[-2], parts[-1]
        else:
            cls, _, method = parts[-1].partition('_')
            if not method:
                return None
        if re.fullmatch(r'vfunc\d+(?:_at_0x[0-9a-fA-F]+)?', method) or not cls:
            return None
        if method == cls:
            method = 'construct'
        elif method == '~' + cls:
            method = 'destruct'
        return snake(cls), snake(method)


def decoded_site(image, rva):
    """The site keys X4's bytes at rva decode to: a rel32 call or jump with its target, a RIP-relative 64-bit load
    with its ModRM and target; None for anything else (a compare, the middle of an instruction)."""
    img = image.img
    if img[rva] == 0xe8:   # a call lands on a .pdata function start, else these bytes are no call
        target = rva + 5 + struct.unpack_from('<i', img, rva + 1)[0]
        return {'kind': 'call', 'target': f'{target:#x}'} if target in image.extent else None
    if img[rva] == 0xe9:
        target = rva + 5 + struct.unpack_from('<i', img, rva + 1)[0]
        return {'kind': 'jump', 'target': f'{target:#x}'} if image.text[0] <= target < image.text[1] else None
    if img[rva] == 0x48 and img[rva + 1] == 0x8b and img[rva + 2] & 0xc7 == 0x05:
        target = rva + 7 + struct.unpack_from('<i', img, rva + 3)[0]
        if not 0 < target < image.size:
            return None
        return {'kind': 'load', 'modrm': f'{img[rva + 2]:#04x}', 'target': f'{target:#x}'}
    return None


def c_names(s, f):
    """The C names a placement of this fact may carry."""
    S, N = s.name.upper(), f.name.upper()
    if f.kind == 'field':
        return {f'X4_OFF_{S}_{N}', f'x4_{s.name}_read_{f.name}_at', f'x4_{s.name}_read_{f.name}'}
    if f.kind == 'slot':
        return {f'X4_SLOT_{S}_{N}'}
    if f.kind in ('function', 'pin', 'site', 'global', 'rva'):
        return {f'X4_RVA_{S}_{N}', f'x4_fn_{s.name}_{f.name}', f'x4_pin_{s.name}_{f.name}'}
    if f.kind == 'const':
        return {f'X4_{S}_{N}'}
    return set()


def number(text):
    try:
        return int(text.strip().rstrip('uUlL'), 0)
    except ValueError:
        return None


def audit_verdicts(paths):
    """(C name, value) -> set of verdicts, from the name audit's rows."""
    out = collections.defaultdict(set)
    for path in paths:
        for line in Path(path).read_text(encoding='utf-8').splitlines()[1:]:
            cols = line.split('\t')
            if len(cols) >= 6 and cols[2].strip() and number(cols[2]) is not None:
                out[cols[3].strip(), number(cols[2])].add(cols[5].strip())
    return out


def settled(path):
    """{(kind, class, name): standing} a person settled with evidence (names-overrides.tsv: kind, value, class, name,
    note): 'audited' where the note is the name audit's finding (it judged the meaning), 'verified' where the atlas
    names it so (a machine check); a rename, a merge or a class move by itself raises no standing."""
    out = {}
    for line in Path(path).read_text(encoding='utf-8').splitlines()[1:] if path else ():
        cols = line.split('\t')
        if len(cols) >= 5 and cols[3] != '-':
            if cols[4].startswith('name audit'):
                out[cols[0], cols[2], cols[3]] = 'audited'
            elif cols[4].startswith('atlas names'):
                out[cols[0], cols[2], cols[3]] = 'verified'
    return out


STOCK_EVIDENCE = re.compile(r"module's code and comments say|module comment|\bhistory\b|\bmaybe_", re.I)
X4_ANCHOR = re.compile(r'0x[0-9a-fA-F]{3,}|\b[A-Z][A-Za-z0-9]*::[A-Za-z_]|\bslot \d+|\bvtable\b')


def anchored(evidence, confidence):
    """A hand row's evidence that may make its fact evidenced: no stock text (our own module's comments, history, a
    maybe_ name), and an X4-side anchor (an address, a Class:: name, a slot or vtable) where it says it checked the
    atlas or the image (the name audit's rule for hand rows)."""
    if STOCK_EVIDENCE.search(evidence):
        return False
    return confidence == 'inferred from code' or bool(X4_ANCHOR.search(evidence))


def hand_rows(folder):
    """{C name} that a passed hand part's evidence rows name (pass-a-hand/<folder>.tsv; SAMPLED.tsv passed): a row the
    name audit judged counts only as RIGHT with SUPPORTS evidence; an unjudged row only with anchored evidence."""
    out = set()
    if not folder:
        return out
    folder = Path(folder)
    sampled = folder / 'SAMPLED.tsv'
    passed, judged = set(), {}
    for line in sampled.read_text(encoding='utf-8').splitlines()[1:] if sampled.exists() else ():
        cols = line.split('\t')
        if len(cols) >= 4 and cols[3].strip() == 'passed':
            name = cols[0].strip()
            passed |= {name.replace('/', '-'), name.rsplit('/', 1)[-1]}
            given = cols[2].strip()   # inventory-relative, or from the folder above RESHAPE
            verdicts = next((p for p in (folder.parent / given, folder.parent.parent.parent / given) if p.is_file()),
                            folder.parent / given)
            for row in verdicts.read_text(encoding='utf-8').splitlines()[1:] if verdicts.is_file() else ():
                v = row.split('\t')
                if len(v) >= 11:   # row, file, line, value, name, stratum, status, confidence, name v., evidence v.
                    judged[v[1].strip(), v[2].strip(), v[4].strip()] = (v[8].strip(), v[9].strip())
    for path in sorted(folder.glob('*.tsv')):
        if path.stem not in passed:
            continue
        for line in path.read_text(encoding='utf-8').splitlines()[1:]:
            cols = line.split('\t')
            if len(cols) < 8 or cols[7].strip() not in HAND_CONFIDENCE:
                continue
            verdict = judged.get((cols[0].strip(), cols[1].strip(), cols[3].strip()))
            if verdict is not None:
                if verdict == ('RIGHT', 'SUPPORTS'):
                    out.add(cols[3].strip())
            elif anchored(cols[6], cols[7].strip()):
                out.add(cols[3].strip())
    return out


def statuses(sections, image, atlas, verdicts, evidence=None, hand=frozenset()):
    """{fact: (status, why)} of every inventory fact, and {fact: decoded site keys} of the sites that had none."""
    evidence = evidence or {}
    inventory = [(s, f) for s in sections for f in s.facts if f.where.startswith('inventory/')]
    out, decoded = {}, {}
    by_value = collections.defaultdict(list)   # an address -> its function, global and rva facts
    for s, f in inventory:
        if f.kind in ('function', 'global', 'rva'):
            by_value[f.value].append(f)
    # functions first: pins and sites lean on them
    order = sorted(inventory, key=lambda sf: {'function': 0, 'global': 1}.get(sf[1].kind, 2))
    for s, f in order:
        said = set().union(*(verdicts.get((n, f.value), set()) for n in c_names(s, f))) if verdicts else set()
        if said & BAD:
            out[f] = ('proposed', 'the name audit: ' + ', '.join(sorted(said & BAD)).lower())
            continue
        if 'RIGHT' in said:
            out[f] = ('audited', 'the name audit judged it RIGHT')
            continue
        if (f.kind, s.name, f.name) in evidence:
            out[f] = (evidence[f.kind, s.name, f.name], 'settled with evidence')
            continue
        if f.kind == 'site' and 'kind' not in f.attrs:
            keys = decoded_site(image, f.value)
            if keys:
                decoded[f] = keys
                f.attrs.update(keys)
        out[f] = check(s, f, image, atlas, sections, out, by_value)
        if out[f][0] == 'proposed' and c_names(s, f) & hand:
            out[f] = ('evidenced', 'a sampled hand part')
    return out, decoded


def check(s, f, image, atlas, sections, done, by_value):
    if f.kind == 'field':
        if s.name in atlas.fields.get(f.value, ()):
            return 'verified', 'atlas access'
        if s.name in atlas.this_fields.get(f.value, ()):
            return 'verified', 'its own method accesses this + offset'
        return 'proposed', ''
    if f.kind == 'slot':
        return ('verified', 'atlas vtable') if s.name in atlas.slots.get(f.value, ()) else ('proposed', '')
    if f.kind == 'function':
        cm = atlas.methods.get(f.value)
        if f.value in image.extent and cm == (s.name, f.name):
            return 'verified', 'atlas name'
        return 'proposed', ''
    if f.kind == 'pin':
        fn = next((g for g in s.facts if g.kind == 'function' and g.value == f.value and g.name == f.name), None)
        if fn is not None and done.get(fn, ('',))[0] in ('verified', 'audited'):
            return 'verified', 'its function'
        return 'proposed', ''
    if f.kind == 'global':
        return ('verified', 'referenced') if f.value in atlas.referenced else ('proposed', '')
    if f.kind == 'site':
        kind = f.attrs.get('kind')
        if kind not in CHECKED_SITES or x4_facts.site_in_image(sections, s, f.value, f.attrs, f.where, image):
            return 'proposed', ''
        target = f.attrs.get('target')
        if target:
            if re.fullmatch(r'0x[0-9a-fA-F]+|\d+', target):
                targets = by_value.get(int(target, 0), [])
            else:
                t = x4_facts.resolve(sections, s, target, ('function', 'global', 'rva'))
                targets = [t] if t is not None else []
            if not any(done.get(t, ('',))[0] in ('verified', 'audited') for t in targets):
                return 'proposed', ''
        return 'verified', 'image'
    return 'proposed', ''


STATUS = re.compile(r'\s+status=\w+')


class Named:
    """A data file whose facts say where they are as inventory/<file>:<line> (the hand files share names)."""

    def __init__(self, path):
        self.path = path
        self.name = ('inventory/' if path.parent.name == 'inventory' else '') + path.name

    def read_text(self, **kw):
        return self.path.read_text(**kw)


def write(paths, marks, keys):
    """Every inventory fact line carries status=verified|evidenced|proposed (before its description); a site that
    had no kind gets the keys its bytes decode to."""
    for path in paths:
        lines = path.read_text(encoding='utf-8').split('\n')
        for i, raw in enumerate(lines):
            where = f'inventory/{path.name}:{i + 1}'
            mark = marks.get(where)
            if mark is None:
                continue
            body, sep, desc = raw.partition(' -- ')
            body = STATUS.sub('', body).rstrip()
            extra = ''.join(f'  {k}={v}' for k, v in keys.get(where, {}).items())
            lines[i] = f'{body}{extra}  status={mark}' + (f'  -- {desc.strip()}' if sep else '')
        path.write_text('\n'.join(lines), encoding='utf-8', newline='\n')


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--image', required=True, type=Path, help='the 9.00 X4.exe (read only)')
    ap.add_argument('--atlas', required=True, type=Path)
    ap.add_argument('--audit', type=Path, nargs='*', default=[], help="the name audit's verdict rows")
    ap.add_argument('--evidence', type=Path, help='names-overrides.tsv: names a person settled with evidence')
    ap.add_argument('--hand', type=Path, help="RESHAPE inventory pass-a-hand: the hand parts' evidence rows")
    ap.add_argument('--write', action='store_true')
    a = ap.parse_args(argv)
    files = x4_facts.data_files()
    sections = x4_facts.parse([Named(p) for p in files])
    result, decoded = statuses(sections, x4_facts.Image(a.image), Atlas(a.atlas), audit_verdicts(a.audit),
                               settled(a.evidence), hand_rows(a.hand))
    split = collections.Counter((f.kind, st) for f, (st, _why) in result.items())
    print(f'{"kind":9} {"audited":>8} {"verified":>8} {"evidenced":>9} {"proposed":>8}')
    for kind in sorted({k for k, _ in split}):
        print(f'{kind:9} {split[kind, "audited"]:8} {split[kind, "verified"]:8} {split[kind, "evidenced"]:9} '
              f'{split[kind, "proposed"]:8}')
    totals = collections.Counter(st for (_k, st), n in split.items() for _ in range(n))
    print(f'{"all":9} {totals["audited"]:8} {totals["verified"]:8} {totals["evidenced"]:9} {totals["proposed"]:8}; '
          f'sites given their decoded kind: {len(decoded)}')
    if a.write:
        write([p for p in files if p.parent.name == 'inventory'], {f.where: st for f, (st, _w) in result.items()},
              {f.where: keys for f, keys in decoded.items()})
    return 0


if __name__ == '__main__':
    sys.exit(main())
