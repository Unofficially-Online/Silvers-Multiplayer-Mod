"""The length of every spoken line, the same on every PC: the table the gate times lines by (native_gate_speech_language).

X4 times a spoken line by the code points of its text in the PC's own language (lockstep_speech_language.h): two players
whose Steam runs other languages ended every line at other steps. Each PC's launcher makes this table from the game's own
ENGLISH text (t/0001-l044.xml of the base game and of each Egosoft extension it has, read from the catalogs as X4 reads
them; gamedata.py), so every PC with the same game makes the same bytes, and writes it into the profile as SPEECH_FILE.
Nothing of the game's text leaves the PC: the file holds numbers only (page, line, code points), in the player's own
profile, made again at each start (cached by the catalogs' names, sizes and times).

File: b'X4LSPL1\\0', u32 count, u32 0, then count x (u32 page, u32 line, u32 code points), ascending by (page, line); little
endian. A text's code points are counted as X4 shows it: the writers' notes in parentheses out, {page,id} references
resolved (gamedata.resolve_text)."""
import hashlib
import struct
from pathlib import Path

from . import gamedata

SPEECH_FILE = 'x4ls-speech-lengths.bin'
MAGIC = b'X4LSPL1\x00'
ENGLISH_TEXT = 't/0001-l044.xml'
MAX_ENTRIES = 2000000


def english_files(game):
    """[(extension, bytes)] of every English text file X4 reads (base first, then the extensions, in X4's order)."""
    out = []
    for ext, cat in gamedata.catalogs(game):
        offset = 0
        for name, size in gamedata.index(cat):
            if name.replace('\\', '/').lower() == ENGLISH_TEXT:
                with open(cat.with_suffix('.dat'), 'rb') as dat:
                    dat.seek(offset)
                    out.append((ext, dat.read(size)))
            offset += size
    return out


def counts(files):
    """{(page, line): code points} of these English files; a later file's line replaces an earlier one's, as X4 merges them."""
    table = {}
    for _ext, data in files:
        try:
            table.update(gamedata.text_table(data))
        except Exception:   # a broken file: its lines are left out (the same on every PC with the same game)
            continue
    out = {}
    for page, line in table:
        text = gamedata.resolve_text(table, page, line)
        if text is not None and 0 <= page < 1 << 32 and 0 <= line < 1 << 32:
            out[(page, line)] = len(text)   # str length = code points
    return out


def data(table):
    """The file's bytes of {(page, line): code points}."""
    rows = sorted(table.items())[:MAX_ENTRIES]
    body = b''.join(struct.pack('<III', page, line, min(points, 0xffffffff)) for (page, line), points in rows)
    return MAGIC + struct.pack('<II', len(rows), 0) + body


def catalog_key(game):
    """What the table depends on: every catalog's path, size and time (a game update or another DLC set gives another key)."""
    h = hashlib.sha256()
    for ext, cat in gamedata.catalogs(game):
        for part in (cat, cat.with_suffix('.dat')):
            st = part.stat()
            h.update(f'{ext}|{part.name}|{st.st_size}|{st.st_mtime_ns}\n'.encode())
    return h.hexdigest()[:24]


def build(game, cache=None):
    """The file's bytes for this game (from the cache when the catalogs are unchanged)."""
    cache = Path(cache) if cache else gamedata.default_cache()
    key = catalog_key(game)
    cached = cache / f'speech-lengths-{key}.bin'
    if cached.is_file():
        return cached.read_bytes()
    out = data(counts(english_files(game)))
    try:
        cache.mkdir(parents=True, exist_ok=True)
        tmp = cached.with_suffix('.tmp')
        tmp.write_bytes(out)
        tmp.replace(cached)
    except OSError:
        pass
    return out


def write(folder, game, cache=None):
    """Write SPEECH_FILE into a profile folder; the number of lines, or 0 when the game's text could not be read (the gate then
    times every line the same fixed way on this PC: a session whose other PCs have the table would part; the log says so)."""
    try:
        out = build(game, cache)
    except (OSError, ValueError):
        return 0
    (Path(folder) / SPEECH_FILE).write_bytes(out)
    return struct.unpack_from('<I', out, 8)[0]
