"""The saved multiplayer games on this PC: what the Multiplayer page's "Continue a game" lists and hosts.

A play session (x4ls play, x4ls lobby, a hosted or joined netplay game) collects its saves into its run folder
(saves.py): RUN/saves/c<K>-t<T>.xml.gz (an autosave: native_gate_save_every, the newest few of a run), RUN/saves/player/
<name>-t<T>.xml.gz (a person's Save game: the in-session page or X4's own save menu) and RUN/saves/milestones/
<story>-M<n>-slot<k>.xml.gz (a finished story chapter), each with its JSON sidecar. This module reads those sidecars in
every run folder: no copy is made, a save is where its session put it.

- A **game** is the line of sessions one save continues another in: the sidecar's 'game' (saves.game_of: a new id for a
  session that started from a new-game session, the id of the save it was continued from otherwise; milestone.py writes
  it into a continued session's session.json). The page lists one row per game, its newest save.
- **Names:** each slot's chat name as the save knew it (the probe's SAVE_SLOT rows, 'names' in the sidecar). A continued
  game gives every returning player its own slot by it: the host registers one key per named slot (name_key, a hash:
  no name goes to the master), the joiner sends its own name's key, and the master or the host's LAN lobby gives it that
  slot when it is free, else the first free one (a newcomer). A save without names (an older build's) is joined in order.
- **Keeping the last few:** tidy() deletes a game's older autosaves beyond KEEP_AUTOSAVES (its named saves and milestones
  stay), across the runs of that game.
"""
import hashlib
import html
import json
from pathlib import Path
import re
import time

KEEP_AUTOSAVES = 3
ROWS_MAX = 12                 # games the page's state carries (the newest)
SAVE_ID = re.compile(r'[0-9a-f]{16}')
GAME_ID = re.compile(r'[0-9a-f]{16}')
NAME_BYTES = 40
SIDECAR_FORMAT = 'X4LAN_MILESTONE_SAVE_1'
KINDS = ('periodic', 'player', 'milestone')
KEY_PREFIX = 'x4online-slot-name|'


def clean(text, limit=NAME_BYTES):
    kept = ''.join(ch for ch in str(text or '') if ch.isprintable() and ch != '|').strip()
    return kept.encode('utf-8')[:limit].decode('utf-8', 'ignore').strip()


def name_key(name):
    """The key of a chat name for the slot match (32 hex; None for no name): case and outer spaces do not count."""
    name = clean(name)
    if not name:
        return None
    return hashlib.sha256((KEY_PREFIX + name.casefold()).encode('utf-8')).hexdigest()[:32]


def save_files(runs):
    """Every sidecar of a session save under the runs folder (RUN/saves/*.json, player/*.json, milestones/*.json)."""
    runs = Path(runs)
    if not runs.is_dir():
        return []
    found = []
    for pattern in ('*/saves/c*-t*.json', '*/saves/player/*.json', '*/saves/milestones/*.json'):
        found += runs.glob(pattern)
    return found


def collected_time(data, path):
    text = data.get('collected')
    if isinstance(text, str):
        try:
            return time.mktime(time.strptime(text, '%Y-%m-%d %H:%M:%S'))
        except ValueError:
            pass
    try:
        return path.stat().st_mtime
    except OSError:
        return 0.0


def entry(sidecar):
    """One save as the list shows it, from its sidecar; None when it is not one that can be continued (no file, another
    format, a session with open slots)."""
    sidecar = Path(sidecar)
    try:
        data = json.loads(sidecar.read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return None
    if not isinstance(data, dict) or data.get('format') != SIDECAR_FORMAT or data.get('kind') not in KINDS:
        return None
    sha = data.get('sha256')
    file = Path(str(data.get('file') or '')).name
    if not (isinstance(sha, str) and re.fullmatch(r'[0-9a-f]{64}', sha)) or not file:
        return None
    save = sidecar.with_name(file)
    if not save.is_file():
        return None
    session = data.get('session') if isinstance(data.get('session'), dict) else {}
    recipe = data.get('recipe') if isinstance(data.get('recipe'), dict) else {}
    if recipe.get('open') or not session.get('players'):
        return None
    game = data.get('game') if isinstance(data.get('game'), dict) else {}
    run = data.get('run') or next((p.parent for p in sidecar.parents if p.name == 'saves'), sidecar.parent)
    game_id = game.get('id') if isinstance(game.get('id'), str) and GAME_ID.fullmatch(game['id']) else 'run-' + Path(str(run)).name
    hz = game.get('tick_hz') if isinstance(game.get('tick_hz'), (int, float)) and game.get('tick_hz') > 0 else 30
    played = game.get('played_ticks') if type(game.get('played_ticks')) is int else int(data.get('tick') or 0)
    names = {}
    for k, name in (data.get('names') or {}).items():
        if str(k).isdigit() and 1 <= int(k) <= 8 and clean(name):
            names[int(k)] = clean(name)
    kind = data['kind']
    if kind == 'player':
        label = clean(data.get('save_name') or 'Saved game')
    elif kind == 'milestone':
        label = clean(data.get('title') or data.get('name') or 'Milestone', 80)
    else:
        label = 'Autosave'
    return {'id': sha[:16], 'sha256': sha, 'save': save, 'sidecar': sidecar, 'kind': kind, 'label': label,
            'game': game_id, 'game_name': clean(game.get('name')), 'start': str(session.get('base_start') or ''),
            'mode': session.get('mode') if session.get('mode') in ('coop', 'factions') else 'coop',
            'players': int(session['players']), 'names': names, 'tick': int(data.get('tick') or 0),
            'played_s': int(played / hz), 'saved_at': collected_time(data, sidecar)}


def scan(runs):
    """Every save that can be continued, newest first."""
    found = [e for e in map(entry, save_files(runs)) if e is not None]
    return sorted(found, key=lambda e: (e['saved_at'], e['tick']), reverse=True)


def games(runs):
    """The saved games, newest first: {id, name, saves (newest first), and the newest save's start, mode, players, names}."""
    grouped = {}
    for e in scan(runs):
        grouped.setdefault(e['game'], []).append(e)
    out = []
    for game_id, saves in grouped.items():
        newest = saves[0]
        name = next((s['game_name'] for s in saves if s['game_name']), '') or newest['label']
        out.append({'id': game_id, 'name': name, 'saves': saves, 'newest': newest})
    return sorted(out, key=lambda g: g['newest']['saved_at'], reverse=True)


def find(runs, save_id):
    """The save of this id (the first 16 hex digits of its SHA-256), or None."""
    if not isinstance(save_id, str) or not SAVE_ID.fullmatch(save_id):
        return None
    return next((e for e in scan(runs) if e['id'] == save_id), None)


def played_text(seconds):
    hours, rest = divmod(max(0, int(seconds)), 3600)
    return f'{hours}:{rest // 60:02d}'


def match_note(names, own_name, players):
    """What the host's page says when its own name is another slot's (the host always plays slot 1), else ''."""
    key = name_key(own_name)
    if not key:
        return ''
    if key == name_key(names.get(1)):
        return ''
    other = next((k for k, name in sorted(names.items()) if k != 1 and name_key(name) == key), None)
    if other is None:
        return ''
    first = names.get(1)
    return (f'You were player {other} in this game. The host plays player 1' + (f" ({first}'s ship)" if first else '')
            + f'; let player 1 host it to get your own ship back.')


def page_rows(runs, own_name='', limit=ROWS_MAX):
    """The state's saved_games: one row per game (its newest save) for the page's "Continue a game"."""
    rows = []
    for game in games(runs)[:limit]:
        e = game['newest']
        names = e['names']
        players = ', '.join(names.get(k) or f'Player {k}' for k in range(1, e['players'] + 1))
        rows.append({'id': e['id'], 'name': clean(game['name']), 'save': clean(e['label'], 80), 'kind': e['kind'],
                     'start': e['start'], 'mode': e['mode'], 'players': e['players'], 'names': clean(players, 160),
                     'date': time.strftime('%Y-%m-%d %H:%M', time.localtime(e['saved_at'])), 'played': played_text(e['played_s']),
                     'saves': len(game['saves']), 'note': match_note(names, own_name, e['players'])})
    return rows


def slot_keys(e):
    """{slot: key} of a save's named slots 2..N (the host's registration; slot 1 is the host's own)."""
    keys = {}
    for k, name in sorted((e or {}).get('names', {}).items()):
        key = name_key(name)
        if 2 <= k <= 8 and key and key not in keys.values():
            keys[str(k)] = key
    return keys


def tidy(runs, keep=KEEP_AUTOSAVES, log=print):
    """Each game keeps its newest `keep` autosaves (across its runs); older ones go (file and sidecar). Named saves and
    milestones stay. Returns how many were deleted."""
    gone = 0
    for game in games(runs):
        autos = [s for s in game['saves'] if s['kind'] == 'periodic']
        for old in autos[keep:]:
            for path in (old['save'], old['sidecar']):
                try:
                    path.unlink()
                except OSError:
                    pass
            gone += 1
    if gone:
        log(f'saved games: {gone} older autosave(s) deleted (each game keeps its newest {keep})')
    return gone


LUA_STRING = r'"((?:[^"\\]|\\.)*)"'


def lua_unescape(text):
    out, i = [], 0
    while i < len(text):
        ch = text[i]
        if ch == '\\' and i + 1 < len(text):
            nxt = text[i + 1]
            digits = re.match(r'\d{1,3}', text[i + 1:])
            if digits:
                out.append(chr(int(digits.group(0)) % 256))
                i += 1 + len(digits.group(0))
                continue
            out.append({'n': '\n', 't': '\t', 'r': '\r'}.get(nxt, nxt))
            i += 2
            continue
        out.append(ch)
        i += 1
    raw = ''.join(out)
    try:
        return raw.encode('latin-1').decode('utf-8')
    except (UnicodeEncodeError, UnicodeDecodeError):
        return raw


def profile_chat_name(profile_dir):
    """The chat name a player chose in this X4 profile (/name, kept by X4 in uidata.xml as X4LAN_CHAT_SAVED.name), or ''."""
    try:
        text = (Path(profile_dir) / 'uidata.xml').read_text(encoding='utf-8', errors='replace')
    except OSError:
        return ''
    found = re.search(r'X4LAN_CHAT_SAVED\s*=\s*\{([^\n]*)', html.unescape(text))
    if not found:
        return ''
    name = re.search(r'\[\s*"name"\s*\]\s*=\s*' + LUA_STRING, found.group(1))
    return clean(lua_unescape(name.group(1))) if name else ''
