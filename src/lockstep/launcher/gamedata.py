"""The installed game's libraries and Mission Director scripts, unpacked read-only into a local cache for the start catalog
(tools/dev/native_gate_gamestarts.py) and the session start tool (tools/dev/native_gate_session_start.py).

X4 keeps its files in catalog pairs: NN.cat is a text index (one line per file: path, size, time stamp, MD5) and NN.dat
the files' bytes in that order. The base game's catalogs are <game>/NN.cat, an extension's <game>/extensions/<ext>/ext_NN.cat;
an extension's subst_NN.cat replaces base files. A later catalog wins for the same path, as in X4.

The cache stays on this PC: .local/x4ls/gamedata by default, never in git. It holds one unpacked tree per set of
catalogs, <cache>/<key>/ (<tree>/<ext>/libraries/*.xml, <tree>/<ext>/md/*.xml: the per-extension layout the catalog
reads; <key> from the catalogs' names, sizes and times), and unpack() returns the tree of the game it is given. A DLC no
client runs (game.NOT_IN_VIEWS: Ventures and X4LS_DLC_OFF's) is no part of the game data (catalogs()), so the installed
game (the Steam helper's start table) and a view that leaves it out (the lobby's plot copies) read the same catalogs and
share one tree; game data that does differ (another X4LS_DLC_OFF, another installation, a changed catalog after a game
update) has a tree of its own instead of unpacking one folder over the other in turn.

A tree is unpacked into a folder of its own beside it (.build-<key>-<pid>-<random>) and renamed into place whole once
complete, its stamp inside: a reader finds a complete tree or none, never a half-built one, and a tree in place is never
written again. Two processes that unpack the same tree at once each finish their own; the second rename fails, finds the
first one's tree in place and drops its own. Until 0.25.2 the cache itself was the one tree, removed and unpacked again
in place: live 3 Dec 2026 (X4LS_DLC_OFF set, the helper unpacking the installed game while the lobby unpacked its view)
the removal failed with WinError 145 "The directory is not empty" in the lobby, and the helper read a half-unpacked tree
("CatalogError: gamestarts.xml: ego_dlc_boron patches a library the base game does not have").
"""
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import time

STOCK_EXTENSIONS = ('ego_dlc_boron', 'ego_dlc_mini_01', 'ego_dlc_mini_02', 'ego_dlc_pirate', 'ego_dlc_split',
                    'ego_dlc_terran', 'ego_dlc_timelines')
WANTED = ('libraries/', 'md/')
STAMP = 'catalogs.json'
KEY = re.compile(r'[0-9a-f]{16}')
BUILD_PREFIX = '.build-'   # a tree being unpacked (one process's own)
OLD_PREFIX = '.old-'       # a tree being removed (renamed aside first, so its key's folder goes away whole)
KEEP_TREES = 4             # trees kept: the installed game's, a view's without some DLCs, and the ones before an update
UNUSED_S = 3600            # ... a tree beyond those goes once unused this long; a left .build-/.old- folder this old too
PLACE_TRIES = 20           # renames into place (a scanner or indexer may hold a file of the new folder for a moment)
PLACE_WAIT_S = 0.25


def catalogs(game):
    """[(extension directory name, catalog path)] in the order X4 reads them: base, then each stock extension."""
    from .game import NOT_IN_VIEWS, extra_sources   # extra: test only, third-party content after the DLCs (X4LS_EXTRA_EXTENSIONS)
    game = Path(game)
    out = [('base', cat) for cat in sorted(game.glob('[0-9][0-9].cat'))]
    # A DLC no client runs (NOT_IN_VIEWS: Ventures, X4LS_DLC_OFF) is no part of the game data either: the installation and
    # a view (which leaves it out) then give the same catalogs, so the cache is not rebuilt each time the other one asks.
    stock = [e for e in STOCK_EXTENSIONS if e not in NOT_IN_VIEWS]
    for ext, folder in [(e, game / 'extensions' / e) for e in stock] + [(f.name, f) for f in extra_sources(game)]:
        if not folder.is_dir():
            continue
        out += [('base', cat) for cat in sorted(folder.glob('subst_[0-9][0-9].cat'))]
        out += [(ext, cat) for cat in sorted(folder.glob('ext_[0-9][0-9].cat'))]
    return [(ext, cat) for ext, cat in out if cat.with_suffix('.dat').is_file()]


def index(cat):
    """[(path, size)] of one catalog, in file order (the .dat offsets follow from the sizes)."""
    rows = []
    with open(cat, encoding='utf-8', errors='replace') as lines:
        for line in lines:
            parts = line.rstrip('\r\n').rsplit(' ', 3)
            if len(parts) != 4 or not parts[1].isdigit():
                raise ValueError(f'{cat}: not a catalog line: {line[:80]!r}')
            rows.append((parts[0], int(parts[1])))
    return rows


def safe_parts(path):
    parts = path.replace('\\', '/').split('/')
    if not parts or any(p in ('', '.', '..') or ':' in p for p in parts):
        raise ValueError(f'unsafe catalog path {path!r}')
    return parts


def unpack(game, cache, log=print):
    """The tree of libraries/ and md/ XML of every catalog of `game` in the cache (module text): the one in place when
    the catalogs are unchanged, else unpacked beside it and renamed into place. Returns the tree's folder."""
    cache = Path(cache)
    found = catalogs(game)
    if not found:
        raise SystemExit(f'{game}: no X4 catalogs (NN.cat with NN.dat)')
    stamp = [[ext, cat.name, cat.stat().st_size, int(cat.stat().st_mtime), cat.with_suffix('.dat').stat().st_size] for ext, cat in found]
    tree = cache / tree_key(stamp)
    if complete(tree, stamp):
        used(tree)
        return tree
    cache.mkdir(parents=True, exist_ok=True)
    build = cache / f'{BUILD_PREFIX}{tree.name}-{os.getpid()}-{secrets.token_hex(4)}'
    try:
        count = write_tree(found, build)
        (build / STAMP).write_text(json.dumps(stamp))
        placed = place(build, tree, stamp)
    finally:
        if build.exists():
            remove(build)
    if placed:
        log(f'game data: {count} library and MD files from {len(found)} catalogs into {tree}')
    prune(cache, tree)
    return tree


def tree_key(stamp):
    return hashlib.sha256(json.dumps(stamp).encode('utf-8')).hexdigest()[:16]


def complete(tree, stamp):
    """Whether this tree is in place, whole, for these catalogs (its stamp is written last, before the rename)."""
    try:
        return json.loads((Path(tree) / STAMP).read_text()) == stamp
    except (OSError, ValueError):
        return False


def used(tree):
    """A tree's last use (its stamp's time): prune() removes the long unused ones only."""
    try:
        os.utime(Path(tree) / STAMP)
    except OSError:
        pass


def write_tree(found, folder):
    """Every catalog's libraries/ and md/ XML into folder, a later catalog over an earlier one; the file count."""
    count = 0
    for ext, cat in found:
        offset = 0
        with open(cat.with_suffix('.dat'), 'rb') as dat:
            for path, size in index(cat):
                low = path.lower()
                if low.startswith(WANTED) and low.endswith('.xml'):
                    target = Path(folder).joinpath(ext, *safe_parts(path))
                    target.parent.mkdir(parents=True, exist_ok=True)
                    dat.seek(offset)
                    target.write_bytes(dat.read(size))
                    count += 1
                offset += size
    Path(folder).mkdir(parents=True, exist_ok=True)   # catalogs without any such file: an empty tree, still a tree
    return count


def place(build, tree, stamp, tries=PLACE_TRIES):
    """The finished build renamed to the tree's name: True when this rename put it there, False when another process's
    tree of the same catalogs was there first (this build is then dropped). A folder under the tree's name that is not
    a whole tree of these catalogs (none is made so; a tree removed by hand in part) is put aside first."""
    for _ in range(tries):
        try:
            os.rename(build, tree)
            return True
        except OSError:
            if complete(tree, stamp):
                return False
            if Path(tree).exists():
                set_aside(tree)
            else:
                time.sleep(PLACE_WAIT_S)   # Windows: a scanner holding a file of the build refuses the rename for a moment
    raise OSError(f'game data: the unpacked tree could not be put in place at {tree}')


def set_aside(folder):
    """A folder renamed to a .old- name beside it (it leaves its name whole, at once), then removed as far as it can be
    (a reader may hold a file of it: prune() tries again later)."""
    folder = Path(folder)
    aside = folder.with_name(f'{OLD_PREFIX}{folder.name}-{os.getpid()}-{secrets.token_hex(4)}')
    try:
        os.rename(folder, aside)
    except OSError:
        return False
    remove(aside)
    return True


def remove(folder):
    shutil.rmtree(folder, ignore_errors=True)


def prune(cache, keep, now=None):
    """The cache tidied after a tree was made or found damaged: the trees beyond the KEEP_TREES most recently used that
    have not been used for UNUSED_S, .build-/.old- folders that old (a process that died while unpacking), and the
    flat layout of 0.25.2 and before (its stamp and extension folders at the cache's top). Best effort: whatever is in
    use stays for the next time."""
    cache, now = Path(cache), time.time() if now is None else now

    def age(path):
        try:
            return now - path.stat().st_mtime
        except OSError:
            return 0
    trees = []
    for entry in list(cache.iterdir()) if cache.is_dir() else []:
        if entry.name.startswith((BUILD_PREFIX, OLD_PREFIX)):
            if age(entry) > UNUSED_S:
                remove(entry)
        elif KEY.fullmatch(entry.name) and entry.is_dir() and entry != Path(keep):
            trees.append((age(entry / STAMP) if (entry / STAMP).is_file() else age(entry), entry))
    for unused, tree in sorted(trees)[KEEP_TREES - 1:]:
        if unused > UNUSED_S:
            set_aside(tree)
    try:
        legacy = json.loads((cache / STAMP).read_text())
    except (OSError, ValueError):
        return
    for name in sorted({str(row[0]) for row in legacy if isinstance(row, list) and row}):
        if not KEY.fullmatch(name) and not name.startswith('.') and (cache / name).is_dir():
            set_aside(cache / name)
    try:
        (cache / STAMP).unlink()
    except OSError:
        pass


def _extensions(tree):
    """How many of the game's parts (base and each DLC) a tree's catalogs hold; 0 for an unreadable stamp."""
    try:
        return len({row[0] for row in json.loads((Path(tree) / STAMP).read_text())})
    except (OSError, ValueError, TypeError, IndexError, KeyError):
        return 0


def current(cache):
    """The unpacked tree to read in a cache folder for a tool given only the folder (X4LAN_GAMEDATA, --gamedata): the
    folder itself when it is one tree (a folder made by hand, or the flat cache of 0.25.2 and before), else the tree
    with the most DLCs, the most recently used of those; the folder as it is when it has none. The fullest first: the
    trees of one PC can be of games with other DLCs (a continue unpacks the installed game's, 4 Dec 2026: without the
    two mini DLCs another game's tree had), and a tool reading the stock scripts, the mission catalogue's tests among
    them, wants every story."""
    cache = Path(cache)
    if (cache / 'base').is_dir():
        return cache
    trees = [entry for entry in (cache.iterdir() if cache.is_dir() else ())
             if KEY.fullmatch(entry.name) and (entry / STAMP).is_file()]
    return max(trees, key=lambda tree: (_extensions(tree), (tree / STAMP).stat().st_mtime)) if trees else cache


def default_cache():
    from .session import ROOT
    return Path(os.environ.get('X4LS_GAMEDATA') or ROOT / '.local/x4ls/gamedata')


# ---- the game's own text (t/0001-l<language>.xml), read straight from the catalogs ----
TEXT_REF = re.compile(r'\{\s*(\d{1,9})\s*,\s*(\d{1,9})\s*\}')
TEXT_COMMENT = re.compile(r'(?<!\\)\((?:[^()\\]|\\.)*\)')   # X4 drops unescaped (...) from a text: the writers' notes
TEXT_DEPTH = 4
ENGLISH = 44


def read_file(game, path):
    """The bytes of one file of the game as X4 reads it (the last catalog that has it), or None."""
    wanted = path.replace('\\', '/').lower()
    found = None
    for _ext, cat in catalogs(game):
        offset = 0
        for name, size in index(cat):
            if name.lower() == wanted:
                found = (cat, offset, size)
            offset += size
    if found is None:
        return None
    cat, offset, size = found
    with open(cat.with_suffix('.dat'), 'rb') as dat:
        dat.seek(offset)
        return dat.read(size)


def text_table(data):
    """{(page, id): raw text} of one language file's bytes."""
    import xml.etree.ElementTree as ET
    table = {}
    for page in ET.fromstring(data).iter('page'):
        try:
            page_id = int(page.get('id'))
        except (TypeError, ValueError):
            continue
        for entry in page.iter('t'):
            try:
                table[(page_id, int(entry.get('id')))] = entry.text or ''
            except (TypeError, ValueError):
                continue
    return table


def resolve_text(table, page, line, depth=0):
    """One text as X4 shows it: the writers' notes in parentheses left out, {page,id} references resolved, escaped
    parentheses kept; None when the table has no such line."""
    raw = table.get((int(page), int(line)))
    if raw is None or depth > TEXT_DEPTH:
        return None
    text = TEXT_COMMENT.sub('', raw)
    text = TEXT_REF.sub(lambda m: resolve_text(table, m.group(1), m.group(2), depth + 1) or '', text)
    return text.replace('\\(', '(').replace('\\)', ')').strip()


def texts(game, refs, language=ENGLISH):
    """{(page, id): text} of the game's own text for these references (X4's language file; English by default). A
    reference the game has no text for is left out; an unreadable file gives {}."""
    data = read_file(game, f't/0001-l{int(language):03d}.xml')
    if not data:
        return {}
    try:
        table = text_table(data)
    except Exception:   # a broken file: the names are only labels
        return {}
    out = {}
    for page, line in refs:
        text = resolve_text(table, page, line)
        if text:
            out[(int(page), int(line))] = text
    return out
