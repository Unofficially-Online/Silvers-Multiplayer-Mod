"""One final name per X4 fact, from the folder inventories' proposals (the reshape's names.tsv).

    python tools/dev/native_x4_names.py --inventory <RESHAPE/inventory> [--atlas <atlas.db>]

Reads every <inventory>/f-*.jsonl (rows: value, kind, class, proposed_name, description, sure, ...) and the facts the
data files hold already (src/native/engine/x4/data), and writes
  names.tsv            kind, value, class, name, C name, description, status, alternatives, folders
  names-uses.tsv       file, line, value, kind, C name: where the folders found each fact (for the converter)
  names-conflicts.txt  what needs a person: one value under several classes, one C name for several values,
                       values that are no number
A fact is (kind, value) for addresses, (kind, class, value) for offsets, slots and constants; a field proposed for a
class and for one of its bases (from the atlas's class table) is the base's. Among several names for one fact the
data file's wins, then the name more folders are sure of, then the most proposed, then the shorter.
Status: data (in the data files), settled (names-overrides.tsv), agreed (every proposal the same), chosen (picked
among alternatives), single.
"""
import argparse
import bisect
import collections
import json
import re
import sqlite3
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import x4_facts  # noqa: E402

KINDS = {'offset': 'field', 'function': 'function', 'global': 'global', 'patch_site': 'site', 'fingerprint': 'pin',
         'size': 'const', 'other_x4': 'const', 'vtable_slot': 'slot'}
ADDRESS_KINDS = {'function', 'global', 'site', 'pin'}
PREFIX = {'field': 'X4_OFF_{C}_{N}', 'slot': 'X4_SLOT_{C}_{N}', 'function': 'x4_fn_{c}_{n}', 'global': 'X4_RVA_{C}_{N}',
          'site': 'X4_RVA_{C}_{N}', 'pin': 'x4_pin_{c}_{n}', 'const': 'X4_{C}_{N}'}
NUMBER = re.compile(r'(-?(?:0x[0-9a-fA-F]+|\d+))[uUlL]*\Z')   # negative: Linux TLS offsets


def snake(name):
    name = name.split('::')[-1] if name else ''
    name = re.sub(r'([a-z0-9])([A-Z])', r'\1_\2', name)
    name = re.sub(r'([A-Z]+)([A-Z][a-z])', r'\1_\2', name)
    return re.sub(r'[^a-z0-9]+', '_', name.lower()).strip('_')


def value_of(row):
    """The proposal's number, or None (floats, byte strings, hashes, prose)."""
    text = str(row.get('value', '')).strip()
    m = NUMBER.match(text)
    if m:
        return int(m.group(1), 0)
    m = re.match(r'(0x[0-9a-fA-F]+)\s*\+\s*(0x[0-9a-fA-F]+|\d+)\Z', text)   # rva+length of a pin
    if m and row.get('kind') == 'fingerprint':
        row.setdefault('pin_size', m.group(2))
        return int(m.group(1), 16)
    m = re.match(r'(\d+)\s*\*\s*8\Z', text)
    if m:
        return int(m.group(1)) * 8
    m = re.fullmatch(r'[A-Z_][A-Z0-9_]*\s*\((0x[0-9a-fA-F]+)\)', text)
    if m:
        return int(m.group(1), 16)
    return None


def load(inventory):
    rows = []
    for path in sorted(Path(inventory).glob('f-*.jsonl')):
        for i, line in enumerate(path.read_text(encoding='utf-8').split('\n'), 1):
            if not line.strip():
                continue
            try:
                row = json.loads(line)
            except json.JSONDecodeError:
                continue
            row['_folder'] = path.stem
            row['_where'] = f'{path.name}:{i}'
            rows.append(row)
    return rows


def bases_of(atlas):
    """snake class -> set of snake base classes (every ancestor), from the atlas's class table."""
    out = collections.defaultdict(set)
    if not atlas or not Path(atlas).exists():
        return out
    db = sqlite3.connect(f'file:{atlas}?mode=ro', uri=True)
    for name, bases in db.execute('select name, bases from cls'):
        s = snake(name)
        for b in (bases or '').split(';'):
            if b and not b.startswith('XLib::') and b != name:
                out[s].add(snake(b))
    return out


def what_of(row, cls, kind):
    """The proposal's name without 'x4_' and its class's words."""
    name = str(row.get('proposed_name', '')).strip()
    name = re.sub(r'^\(ours\)\s*', '', name)
    name = re.sub(r'[^a-z0-9_]', '_', name.lower()).strip('_')
    if name.startswith('x4_'):
        name = name[3:]
    if cls and name.startswith(cls + '_'):
        name = name[len(cls) + 1:]
    elif cls and name == cls:
        name = 'instance' if kind == 'global' else name
    else:
        # Leading words of the class's own name say nothing in its section (class dock_movement_controller:
        # dock_controller_motion -> motion); at least one word stays.
        words, own = name.split('_'), set(cls.split('_')) if cls else set()
        while len(words) > 1 and words[0] in own:
            words = words[1:]
        name = '_'.join(words)
    if kind == 'slot' and name.startswith('slot_'):
        name = name[5:]
    if kind == 'slot' and name.endswith('_slot'):
        name = name[:-5]
    return name or 'unnamed'


def place(path, moved):
    """A proposal's file as the repository path of the folder tree: a path from before the move through the
    tree map, a path relative to the engine folder made whole."""
    path = str(path).replace(chr(92), '/')   # a Windows separator
    if not path.startswith('src/'):
        path = 'src/native/engine/' + path
    return moved.get(path, path)


def merge(into, fact):
    into['proposals'] += fact['proposals']
    into['places'] += fact['places']
    for at, origins in fact['origins'].items():
        into['origins'].setdefault(at, []).extend(origins)


def provenance(origins, name):
    """(folders, sure, stated class, own name, primary) of one place from the proposals that put the fact there: sure
    is 'yes' when a proposal there is sure, else 'no'; the stated class: the classes those proposals gave the pointer
    (empty: none); own name 'yes' when a proposal there proposed `name` itself (else the name was chosen from proposals
    for other places: pick_order's selection table node weight took a range tree node's name); primary 'yes' when this
    is a proposal's own line, 'no' when only a proposal's module-wide list of lines puts it here."""
    folders = sorted({o[0] for o in origins})
    sure = 'yes' if any(o[1] for o in origins) else 'no'
    classes = sorted({o[2] for o in origins if o[2] and o[2] != 'unknown'})
    own = 'yes' if any(o[3] == name for o in origins) else 'no'
    primary = 'yes' if any(len(o) > 4 and o[4] for o in origins) else 'no'
    return ','.join(folders), sure, ','.join(classes), own, primary


def atlas_checks(atlas, bases):
    """A function (kind, class, value) -> 'yes' / 'no' / 'n/a': whether the atlas of X4 9.00 shows the fact. A field:
    X4's code accesses that offset on the class, a base or a derived class (typed accesses); a slot: the class's
    vtables (or a base's or derived class's) have that slot; a function or pin: a function starts at the RVA; a site:
    the RVA lies in a function; a global: X4's code references the RVA or a label names it. A constant: n/a. Without
    an atlas everything is n/a."""
    if not atlas or not Path(atlas).exists():
        return lambda kind, cls, value: 'n/a'
    db = sqlite3.connect(f'file:{atlas}?mode=ro', uri=True)
    names = {i: snake(n) for i, n in db.execute('select id, name from cid')}
    fields = collections.defaultdict(set)
    for c, off in db.execute('select distinct cls, off from tacc'):
        fields[off].add(names.get(c, ''))
    slots = collections.defaultdict(set)
    for c, slot in db.execute('select distinct cls, slot from vt'):
        slots[slot].add(snake(c or ''))
    starts = {r for (r,) in db.execute('select rva from fn')}
    ranges = sorted(db.execute('select a, b from rng'))
    firsts = [a for a, _b in ranges]
    referenced = {d for (d,) in db.execute('select distinct dst from ref')} | \
        {r for (r,) in db.execute('select rva from label')}

    def related(cls, found):
        return any(c == cls or cls in bases.get(c, ()) or c in bases.get(cls, ()) for c in found)

    def check(kind, cls, value):
        if kind == 'field':
            return 'yes' if related(cls, fields.get(value, ())) else 'no'
        if kind == 'slot':
            return 'yes' if related(cls, slots.get(value, ())) else 'no'
        if kind in ('function', 'pin'):
            return 'yes' if value in starts else 'no'
        if kind == 'site':
            k = bisect.bisect_right(firsts, value) - 1
            return 'yes' if k >= 0 and ranges[k][0] <= value < ranges[k][1] else 'no'
        if kind == 'global':
            return 'yes' if value in referenced else 'no'
        return 'n/a'
    return check


# The data file of a class: by the words of its name (the first rule that matches), else misc.
AREAS = [
    ('universe', r'^(universe|galaxy|cluster|sector|zone|highway|gate|region|space|celestial|asteroid|planet)'),
    ('component', r'^(component|positional|object|controllable|container|destructible|defensible|module|walkable)'),
    ('ship', r'^(ship|engine|thruster|shield|hull|cockpit|seat|dock|undock|launch|bay)'),
    ('station', r'^(station|build|construction|production|storage|factory|habitat|wharf|shipyard)'),
    ('entity', r'^(entity|npc|player|person|people|character|crew|actor|conversation|speak|speech)'),
    ('control', r'(controller|_control|^input|^first_person|^camera_control|^steering|^flight)'),
    ('path', r'^(path|pathing|navigation|nav|octree|mesh|agent|travel|move|movement|formation|swarm|follow)'),
    ('physics', r'^(body|rigid|shape|jolt|physics|collision|contact|bullet|missile|weapon|turret|damage|explosion|'
                r'mass|scene)'),
    ('scripts', r'^(ai|script|scripts|action|order|md|cue|interrupt|job|director|blackboard|exec|condition)'),
    ('economy', r'^(ware|trade|cargo|faction|reputation|mission|offer|economy|price|account|money|inventory)'),
    ('ui', r'^(ui|menu|widget|hud|lua|ffi|frame|gui|map|gravidar|radar|text|font|notification|monitor|options)'),
    ('render', r'^(camera|render|anim|animation|effect|sound|audio|video|cutscene|draw|shader|texture|light|'
               r'particle|visual|material)'),
    ('engine', r'^(image|thread|tls|teb|random|rng|memory|smem|alloc|string|event|registry|id|xml|timer|time|'
               r'clock|file|save|load|game|global|x4|lock|mutex|math|hash|crc|log|config|steam|net|online)'),
]
AREA_RES = [(a, re.compile(p)) for a, p in AREAS]
NAME_OK = re.compile(r'[a-z][a-z0-9_]*\Z')


def area_of(cls):
    return next((a for a, p in AREA_RES if p.search(cls)), 'misc')


def clean(name):
    name = re.sub(r'_+', '_', re.sub(r'[^a-z0-9_]', '_', name.lower())).strip('_') or 'unnamed'
    return name if NAME_OK.match(name) else f'at_{name}'


DATA_PREFIX = {'field': 'X4_OFF_{C}_{N}', 'slot': 'X4_SLOT_{C}_{N}', 'function': 'x4_fn_{c}_{n}',
               'pin': 'x4_pin_{c}_{n}', 'global': 'X4_RVA_{C}_{N}', 'rva': 'X4_RVA_{C}_{N}', 'site': 'X4_RVA_{C}_{N}',
               'const': 'X4_{C}_{N}'}


def write_data(out, image, problems, scanned):
    """data/inventory/<area>.facts from names.tsv: every named fact the hand-written data files lack. scanned:
    {pin RVA: lengths} the source scanner found (a proposal without its pin's length takes the only one)."""
    hand_sections = x4_facts.parse(sorted(x4_facts.DATA.glob('*.facts')))
    hand = set()
    for s in hand_sections:
        for f in s.facts:
            hand.add((f.kind, s.name, f.value))
            hand.add((f.kind, f.value))
    extent = image.extent if image else {}
    starts = sorted(extent)
    sections = collections.OrderedDict()
    used = collections.defaultdict(set)   # section -> names taken (one namespace per kind group)
    functions = {}                        # rva -> (class, name) of the function facts written or held
    for s in hand_sections:
        for f in s.facts:
            if f.kind == 'function':
                functions[f.value] = (s.name, f.name)
            for group in x4_facts.name_groups(f.kind):
                used[s.name, group].add(f.name)
    rows = sorted(out, key=lambda r: ({'pin': 0, 'function': 1}.get(r['kind'], 2), r['cls'], r['value'], r['kind'],
                                      r['length'] or 0, r['name']))
    lines = collections.defaultdict(list)
    hand_ids = {s.name: int(s.attrs['id'], 0) for s in hand_sections if 'id' in s.attrs}
    for r in rows:
        given = r   # names.tsv's row: takes the name and class the data file gets
        kind, v, cls = r['kind'], r['value'], clean(r['cls'])
        if cls in ('class', 'class_id'):   # X4's class ids: the id= of a class section (X4_CLASS_<CLASS>)
            if hand_ids.get(clean(r['name'])) == v:
                continue
            cls = 'class_id'
        if r['status'] == 'data' or (kind, cls, v) in hand or kind in ('function', 'global', 'site') and (kind, v) in hand:
            continue
        if kind in ('function', 'pin', 'site', 'global') and not 0x1000 <= v < (image.size if image else 1 << 32):
            problems.append(f'data: {kind} {r["c_name"]} {v:#x} is no address in X4.exe; left out')
            continue
        if kind == 'pin' and r['length'] is None and len(scanned.get(v, ())) == 1:
            r = dict(r, length=next(iter(scanned[v])))   # the one pin of that address the sources hold
        if kind == 'function' and image and not image.text[0] <= v < image.text[1]:
            problems.append(f'data: {kind} {r["c_name"]} {v:#x} is not in .text; left out')
            continue
        name = clean(r['name'])
        desc = re.sub(r'\s+', ' ', r['desc']).replace(' -- ', ' - ').strip()
        line = None
        if kind == 'field':
            line = f'field {name}  {v:#x}'
        elif kind == 'slot':
            line = f'slot {name}  {v}'
        elif kind == 'global':
            line = f'global {name}  {v:#x}'
        elif kind == 'const':
            line = f'const {name}  {v:#x}' + ('  type=int' if v < 0 else '')
        elif kind in ('function', 'pin', 'site'):
            if kind == 'pin' and r['length'] is None:
                problems.append(f'data: pin {r["c_name"]} {v:#x} has no length; left out')
                continue
            if kind != 'site' and v in extent and v not in functions:
                size = extent[v] - v
                pin = f'  pin={r["length"]:#x}' if kind == 'pin' and r['length'] != size else \
                    '' if kind == 'pin' else '  pin=0'
                if kind == 'pin' and r['length'] > size:   # over chained chunks: a region pin
                    line = f'pin {name}  {v:#x}  len={r["length"]:#x}'
                else:
                    line = f'function {name}  {v:#x}{pin}'
                    functions[v] = (cls, None)   # its final name below
            elif kind == 'pin':
                line = f'pin {name}  {v:#x}  len={r["length"]:#x}'
            elif kind == 'function' and image and v not in extent:
                line = f'rva {name}  {v:#x}'   # no .pdata start: a chunk or a label
            elif kind == 'function' and v in functions:
                # the same function under another name: this proposal's places take that name
                owner, fn = functions[v]
                if fn is not None:
                    given['cls'], given['name'], given['c_name'] = owner, fn, f'x4_fn_{owner}_{fn}'
                continue
            else:
                line = f'site {name}  {v:#x}'
            if image and (line.startswith('site') or line.startswith('pin')):
                i = bisect.bisect_right(starts, v) - 1
                if i >= 0 and v < extent[starts[i]] and starts[i] in functions:
                    owner, fn = functions[starts[i]]
                    line += f'  in={fn}' if owner == cls else f'  in={owner}.{fn}'
        groups = x4_facts.name_groups(line.split()[0])
        base = line.split()[1]
        unique = base
        while any(unique in used[cls, group] for group in groups):
            unique = f'{base}_{v & 0xffffffff:x}' if unique == base else unique + '_x'
        for group in groups:
            used[cls, group].add(unique)
        line = line.replace(f' {base} ', f' {unique} ', 1)
        if line.startswith('function ') and functions.get(v) == (cls, None):
            functions[v] = (cls, unique)
        lines[cls].append(f'{line}  -- {desc}' if desc else line)
        written_kind = line.split()[0]
        given['cls'], given['name'] = cls, unique
        given['c_name'] = DATA_PREFIX[written_kind].format(C=cls.upper(), N=unique.upper(), c=cls, n=unique)
        sections.setdefault(cls, area_of(cls))
    folder = x4_facts.DATA / 'inventory'
    folder.mkdir(parents=True, exist_ok=True)
    for old in folder.glob('*.facts'):
        old.unlink()
    by_area = collections.defaultdict(list)
    for cls, area in sections.items():
        by_area[area].append(cls)
    hand_kinds = {s.name: s.kind for s in hand_sections}
    for area, classes in sorted(by_area.items()):
        text = [f'# GENERATED from the reshape inventory (names.tsv) by tools/dev/native_x4_names.py --write-data.',
                '# Edit names in the inventory or tell x4gen; a section here continues the one of that name in data/.',
                '']
        for cls in sorted(classes):
            text.append(f'{hand_kinds.get(cls, "class")} {cls}')
            text += lines[cls]
            text.append('')
        (folder / f'{area}.facts').write_text('\n'.join(text), encoding='utf-8', newline='\n')
    return sum(len(v) for v in lines.values())


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--inventory', required=True, type=Path)
    ap.add_argument('--atlas', type=Path)
    ap.add_argument('--write-data', action='store_true',
                    help='also write src/native/engine/x4/data/inventory/<area>.facts from names.tsv')
    ap.add_argument('--image', type=Path, help='the 9.00 X4.exe (read only): .pdata says which RVAs are functions')
    ap.add_argument('--tree-map', type=Path, help="the move's old path TAB new path (places named by old paths)")
    a = ap.parse_args(argv)
    rows = load(a.inventory)
    moved = {}
    for line in a.tree_map.read_text(encoding='utf-8').splitlines() if a.tree_map else ():
        cols = line.split(chr(9))
        if len(cols) >= 2:
            moved[cols[0]] = cols[1]
    bases = bases_of(a.atlas)
    problems = []
    facts = collections.OrderedDict()
    for row in rows:
        kind = KINDS.get(row.get('kind'))
        if kind is None:
            continue
        if str(row.get('proposed_name', '')).startswith('(ours)') or \
                snake(row.get('class') or '') in ('ours', 'fixture'):
            continue   # our own constants: they stay in their modules, not among X4's facts
        v = value_of(row)
        if v is None:
            problems.append(f'not a number: {row["_where"]} {row.get("kind")} {str(row.get("value"))[:60]} '
                            f'({row.get("proposed_name")})')
            continue
        cls = snake(row.get('class') or '') or 'unknown'
        if kind == 'const' and v >= 0x1000 and re.search(r'(^|_)vtable$', what_of(row, cls, kind)):
            kind = 'global'   # a vtable's address
        if kind == 'slot' and v >= 0x40 and v % 8 == 0 and str(row.get('value', '')).lower().startswith('0x'):
            v //= 8   # a vtable byte offset: the slot index
        length = None
        if kind == 'pin':
            size = row.get('pin_size') or row.get('size')
            length = value_of({'value': size}) if size is not None else None
        key = (kind, v) if kind in ADDRESS_KINDS else (kind, cls, v)
        if kind == 'pin':
            key = (kind, v, length)
        fact = facts.setdefault(key, dict(kind=kind, value=v, length=length, proposals=[], places=[], origins={}))
        lines = row.get('lines') if isinstance(row.get('lines'), list) else [row.get('line')]
        at = [(place(row.get('file', ''), moved), line) for line in lines if isinstance(line, int)]
        fact['places'] += at
        for where in at:
            fact['origins'].setdefault(where, []).append((row['_folder'], bool(row.get('sure')),
                                                          snake(row.get('class') or ''), what_of(row, cls, kind),
                                                          where[1] == row.get('line')))
        fact['proposals'].append((cls, what_of(row, cls, kind), bool(row.get('sure')), row['_folder'],
                                  str(row.get('description', '')).replace('\t', ' ').replace('\n', ' ')))
    # A pin proposed without its length is the one pin of that address with a length, if there is one.
    for key in [k for k in facts if k[0] == 'pin' and k[2] is None]:
        others = [k for k in facts if k[0] == 'pin' and k[1] == key[1] and k[2] is not None]
        if len(others) == 1:
            merge(facts[others[0]], facts.pop(key))
    # A field of a class and of one of its bases is the base's.
    for key in [k for k in facts if k[0] in ('field', 'slot')]:
        kind, cls, v = key
        for base in bases.get(cls, ()):
            other = (kind, base, v)
            if other in facts and other != key and key in facts:
                merge(facts[other], facts.pop(key))
                break
    # The data files' names win.
    # Names a person settled: <inventory>/names-overrides.tsv (kind, value, class, name, note[, from class[,
    # description]]). An offset, slot or constant moves from `from class` to `class`; name '-' drops the fact (our own
    # number, or a pseudo-class split into real ones in data/evidence.facts); a description replaces the proposals'.
    # A pin's value may name its length, 0xADDRESS+0xLENGTH (+0: the pin without one), when one address has several
    # pins; a plain address is every pin there.
    overrides = {}
    opath = a.inventory / 'names-overrides.tsv'
    for line in opath.read_text(encoding='utf-8').splitlines()[1:] if opath.exists() else ():
        cols = line.split(chr(9))
        if len(cols) >= 4 and cols[0] in KINDS.values():
            value, plus, length = cols[1].partition('+')
            v = int(value, 0)
            was = cols[5] if len(cols) > 5 and cols[5] else cols[2]
            key = (cols[0], v) if cols[0] in ADDRESS_KINDS else (cols[0], was, v)
            if cols[0] == 'pin' and plus:
                key = ('pin', v, int(length, 0))
            overrides[key] = (cols[2], cols[3], cols[6] if len(cols) > 6 and cols[6] else None)
    data = {}
    try:
        for s in x4_facts.parse(sorted(x4_facts.DATA.glob('*.facts'))):
            for f in s.facts:
                if f.kind in ('field', 'slot', 'const'):
                    data[(f.kind, s.name, f.value)] = (s.name, f.name, f.desc)
                elif f.kind in ('function', 'global', 'site', 'rva'):
                    data[(f.kind if f.kind != 'rva' else 'global', f.value)] = (s.name, f.name, f.desc)
    except x4_facts.DataError as error:
        problems.append(f'data: {error}')
    out, by_c = [], collections.defaultdict(list)
    for key, fact in facts.items():
        props = fact['proposals']
        classes = collections.Counter(c for c, _n, _s, _f, _d in props)
        if fact['kind'] in ADDRESS_KINDS:
            cls = max(classes, key=lambda c: (c != 'unknown', sum(1 for p in props if p[0] == c and p[2]), classes[c],
                                              -len(c)))
            if len(classes) > 1:
                problems.append(f'classes: {fact["kind"]} {fact["value"]:#x}: {dict(classes)} -> {cls}')
        else:
            cls = key[1]
        names = collections.Counter(n for c, n, _s, _f, _d in props if c == cls) or \
            collections.Counter(n for _c, n, _s, _f, _d in props)
        sure = collections.Counter(n for c, n, s, _f, _d in props if s)
        status = 'agreed' if len(names) == 1 and len(props) > 1 else 'single' if len(props) == 1 else 'chosen'
        name = max(names, key=lambda n: (sure[n], names[n], -len(n), n))
        proposed = name   # the proposals' choice (before a data file's or a person's name)
        dkey = (fact['kind'], cls, fact['value']) if fact['kind'] not in ADDRESS_KINDS else (fact['kind'], fact['value'])
        desc = next((d for c, n, s, _f, d in props if n == name and s), None) or \
            next((d for _c, n, _s, _f, d in props if n == name), '')
        if dkey in data:
            cls, name, desc = data[dkey]
            status = 'data'
        okey = (fact['kind'], fact['value']) if fact['kind'] in ADDRESS_KINDS else (fact['kind'], cls, fact['value'])
        if fact['kind'] == 'pin' and ('pin', fact['value'], fact['length'] or 0) in overrides:
            okey = ('pin', fact['value'], fact['length'] or 0)
        if okey in overrides:
            cls, name, better = overrides[okey]
            if name == '-':
                continue
            desc = better or desc
            status = 'settled'
        alternatives = sorted(set(n for _c, n, _s, _f, _d in props) - {name})
        folders = sorted(set(f for _c, _n, _s, f, _d in props))
        c_name = PREFIX[fact['kind']].format(C=cls.upper(), N=name.upper(), c=cls, n=name)
        row = dict(kind=fact['kind'], value=fact['value'], length=fact['length'], cls=cls, name=name, c_name=c_name,
                   places=fact['places'], origins=fact['origins'], proposed=proposed,
                   desc=desc, status=status, alternatives=alternatives, folders=folders,
                   sure=any(s for _c, _n, s, _f, _d in props))
        out.append(row)
    # Facts an override made one (the same kind, class, name and value: the thread state's words that five classes
    # had named) are one fact with every place.
    merged_rows, seen = [], {}
    for r in out:
        key = (r['kind'], r['cls'], r['name'], r['value'], r['length'])
        if key not in seen:
            seen[key] = r
            merged_rows.append(r)
            continue
        head = seen[key]
        head['places'] = head['places'] + r['places']
        for at, origins in r['origins'].items():
            head['origins'].setdefault(at, []).extend(origins)
        head['folders'] = sorted(set(head['folders']) | set(r['folders']))
        if r['status'] == 'settled':
            head['status'] = 'settled'
    out = merged_rows
    # A constant named exactly like a function, pin or site of its class: with the address's value it is that address
    # again (dropped); else it is that one's length and says _size (a reader took X4_SAFE_POS_SOLVE for the function).
    addresses = {(r['cls'], r['name']): r['value'] for r in out if r['kind'] in ADDRESS_KINDS}
    kept = []
    for r in out:
        if r['kind'] == 'const' and (r['cls'], r['name']) in addresses:
            if addresses[r['cls'], r['name']] == r['value']:
                continue
            r['name'] += '_size'
            r['c_name'] = PREFIX['const'].format(C=r['cls'].upper(), N=r['name'].upper(), c=r['cls'], n=r['name'])
        kept.append(r)
    out = kept
    for r in out:
        by_c[r['c_name']].append(r)
    for c_name, same in by_c.items():
        # A pin without a length is left out of the data (below), so it takes no name from another fact; a function
        # and the pin of its first bytes are one fact (the data line is the function with pin=). A suffix in either
        # case was a pin's length (CUE_CREATE_INSTANCE_65), a name the audit fails.
        kept_rows = [r for r in same if not (r['kind'] == 'pin' and not r['length'])]
        if len(kept_rows) == 2 and kept_rows[0]['value'] == kept_rows[1]['value'] and \
                sorted(r['kind'] for r in kept_rows) == ['function', 'pin']:
            continue
        if len(kept_rows) < 2:
            continue
        same = kept_rows
        if len(same) > 1:
            problems.append(f'one name, {len(same)} values: {c_name} = ' +
                            ', '.join(f'{r["value"]:#x}' + (f'+{r["length"]:#x}' if r['length'] else '') for r in same))
            # The most proposed keeps the name; the others carry their value (a pin its length) until a person
            # decides.
            same.sort(key=lambda r: (r['status'] != 'data', -len(r['folders']), r['value'], r['length'] or 0))
            for r in same[1:]:
                tail = f'{r["length"]:x}' if r['kind'] == 'pin' and r['length'] else f'{r["value"]:x}'
                r['name'] = f'{r["name"]}_{tail}'
                r['c_name'] = PREFIX[r['kind']].format(C=r['cls'].upper(), N=r['name'].upper(), c=r['cls'], n=r['name'])
                r['status'] = 'clash'
    if a.write_data:
        scanned = collections.defaultdict(set)
        facts_jsonl = a.inventory / 'facts.jsonl'
        for line in facts_jsonl.read_text(encoding='utf-8').split('\n') if facts_jsonl.exists() else ():
            if '"kind": "pin"' in line:
                row = json.loads(line)
                scanned[int(row['value'], 16)].add(int(row['length'], 16))
        written = write_data(out, x4_facts.Image(a.image) if a.image else None, problems, scanned)
        print(f'data/inventory: {written} facts written')
    out.sort(key=lambda r: (r['cls'], r['kind'], r['value'], r['length'] or 0, r['name']))
    lines = ['kind\tvalue\tlength\tclass\tname\tc_name\tstatus\tdescription\talternatives\tfolders']
    for r in out:
        lines.append('\t'.join([r['kind'], f'{r["value"]:#x}', f'{r["length"]:#x}' if r['length'] else '', r['cls'],
                                r['name'], r['c_name'], r['status'], r['desc'][:200], ','.join(r['alternatives']),
                                ','.join(r['folders'])]))
    (a.inventory / 'names.tsv').write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    # Each place's provenance: the folders whose proposals put the fact there, whether one of them was sure, the
    # classes they stated for the pointer there, whether the atlas shows the fact, and whether a proposal there gave
    # the name itself. tools/dev/native_x4_convert.py places only sure names; an audit samples by these columns.
    check = atlas_checks(a.atlas, bases)
    uses = ['file\tline\tvalue\tkind\tc_name\tstatus\tfolders\tsure\tstated_class\tatlas\town_name\tprimary']
    for r in out:
        confirmed = check(r['kind'], r['cls'], r['value'])
        for file, line in sorted(set(r['places'])):
            folders, sure, stated, own, primary = provenance(r['origins'].get((file, line), []), r['proposed'])
            uses.append(f'{file}\t{line}\t{r["value"]:#x}\t{r["kind"]}\t{r["c_name"]}\t{r["status"]}\t{folders}\t'
                        f'{sure}\t{stated}\t{confirmed}\t{own}\t{primary}')
    (a.inventory / 'names-uses.tsv').write_text('\n'.join(uses) + '\n', encoding='utf-8', newline='\n')
    (a.inventory / 'names-conflicts.txt').write_text('\n'.join(problems) + '\n', encoding='utf-8', newline='\n')
    status = collections.Counter(r['status'] for r in out)
    kinds = collections.Counter(r['kind'] for r in out)
    print(f'proposals {len(rows)}; facts {len(out)} ({dict(kinds)}); status {dict(status)}; '
          f'classes {len(set(r["cls"] for r in out))}; problems {len(problems)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
