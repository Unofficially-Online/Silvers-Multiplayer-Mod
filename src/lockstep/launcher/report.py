"""Send report: everything the developers need after a desync, a stop or a failed host or join, in one zip
(docs/NETPLAY.md, "Problem reports").

What goes in (collect): the helper's logs (helper.log, helper-lobby.log) and the newest one or two game folders of
.local/runs (launcher.log, summary.json, desync-status.json, desyncs.log, errors.log, relay.log, native-barrier.json,
each client's X4 log and crash note), and while a session runs the X4 log it writes now. Only text logs and small JSON:
never a save (.xml.gz, .xml), never the session's files (netplay/, saves/, installed/ with the session's config), never
anything of the player's own X4 profile. A long log keeps its start and its end; the zip stops at REPORT_MAX.

What is taken out (Scrubber) before anything is written into the zip: the Windows user name (in paths and alone), the
PC's name, public IP addresses other than the master's (each becomes ip-1, ip-2, ... so that one address stays one
name), Steam ids, e-mail addresses, relay tokens, and unless the player agrees the players' chat (chat.log and the
chat rows' names and text in the X4 logs).

report.json in the zip says what it holds: the release, the game id and slot (so that the reports of one game's
players link together), what prompted it, the player's note, and every file with its size and what was cut.

Sending (send): the zip goes to the master (POST /api/v1/reports), which answers a short code (R-7KQ2) the player
pastes to us. Without an answer from the master the zip is saved on the Desktop and Explorer shows it."""
from dataclasses import dataclass, field
import io
import ipaddress
import json
import os
from pathlib import Path
import platform
import re
import socket
import subprocess
import sys
import time
import urllib.parse
import zipfile

MIB = 1 << 20
REPORT_MAX = 20 * MIB             # the zip (the master's cap is the same)
FILE_MAX = 6 * MIB                # a text file longer than this keeps its first and last part
FILE_HEAD = 1 * MIB
RAW_MAX = 160 * MIB               # read at most this much text in all (a report is made in seconds)
BARRIER_READ_MAX = 256 * MIB      # a native-barrier.json larger than this is left out
BARRIER_KEEP = 2 * MIB            # ... and one larger than this keeps only the rows around the first desync
NOTE_MAX_BYTES = 150
RUNS_KEPT = 2                     # the newest game folders
RUN_NAME = re.compile(r'\d{8}-\d{6}(?:-(?:lobby|join|hotjoin)\d+(?:-\d+)?)?')
TEXT_SUFFIXES = ('.log', '.txt', '.json')
SKIPPED_PARTS = {'saves', 'save', 'netplay', 'installed', 'upload', 'join', 'snapshot'}
LAST_GAME = 'netplay-last-game.json'
LAST_GAME_S = 6 * 3600            # a game this old is not offered for a report's game id any more
KINDS = ('manual', 'error', 'ended', 'desync', 'session')
CUT_MARK = '\n[... X4 Online report: {left} bytes of the middle are left out ...]\n'
# The order in a run folder: what tells most first, so the cap cuts the least useful.
FIRST = ('summary.json', 'launcher.log', 'desync-status.json', 'desyncs.log', 'errors.log', 'x4lan-crash.txt',
         'relay.log', 'native-barrier.json')


# ---- what is taken out ----
IPV4 = re.compile(r'(?<![\d.])(\d{1,3}(?:\.\d{1,3}){3})(?!\.?\d)')
IPV6 = re.compile(r'(?<![0-9A-Fa-f:.])((?:[0-9A-Fa-f]{0,4}:){2,7}[0-9A-Fa-f]{0,4})(?![0-9A-Fa-f:])')
USERS_PATH = re.compile(r'(?i)(?<![A-Za-z0-9])(Users|home)((?:\\\\|\\|/)+)([^\\/\s"\'<>|:*?]+)')
STEAM_ID = re.compile(r'(?<!\d)7656119\d{10}(?!\d)')
# bounded parts: a long run of letters in a log must not make the search quadratic
EMAIL = re.compile(r'(?<![A-Za-z0-9._%+-])[A-Za-z0-9._%+-]{1,64}@[A-Za-z0-9-]{1,63}(?:\.[A-Za-z0-9-]{1,63}){0,8}\.[A-Za-z]{2,24}')
TOKEN = re.compile(r'(?i)(token\W{0,3})([0-9a-f]{32})')
CHAT_ROW = re.compile(r'NATIVE_GATE (?:CHAT|CHAT_EVENT|CHAT_LOCAL) ')
CHAT_FIELD = re.compile(r'\b(name|old|text)=\S*')


def word(text):
    """A pattern for `text` alone (not inside a longer name), any case."""
    return re.compile(r'(?i)(?<![A-Za-z0-9])' + re.escape(text) + r'(?![A-Za-z0-9])')


class Scrubber:
    """Takes personal data out of a text (apply), counting what it took (counts)."""

    def __init__(self, user_names=(), pc_names=(), home='', keep_ips=(), names=False):
        self.home = str(home or '')
        self.users = [word(name) for name in dict.fromkeys(user_names) if name and len(name) >= 2]
        self.pcs = [word(name) for name in dict.fromkeys(pc_names) if name and len(name) >= 2]
        self.keep = set(keep_ips)
        self.names = names
        self.ips = {}
        self.counts = {}

    def count(self, what, number=1):
        if number:
            self.counts[what] = self.counts.get(what, 0) + number

    def pseudonym(self, address, prefix):
        key = (prefix, address)
        if key not in self.ips:
            self.ips[key] = f'{prefix}-{sum(1 for kind, _ in self.ips if kind == prefix) + 1}'
        return self.ips[key]

    def ip4(self, match):
        text = match.group(1)
        try:
            address = ipaddress.IPv4Address(text)
        except ValueError:
            return text
        if not address.is_global or text in self.keep:
            return text
        self.count('ip')
        return self.pseudonym(text, 'ip')

    def ip6(self, match):
        text = match.group(1)
        if text.count(':') < 2:
            return text
        try:
            address = ipaddress.IPv6Address(text)
        except ValueError:
            return text
        if not address.is_global or str(address) in self.keep:
            return text
        self.count('ip')
        return self.pseudonym(str(address), 'ip6')

    def users_path(self, match):
        if match.group(3).lower() in ('public', 'default', 'all users', '<user>'):
            return match.group(0)
        self.count('user')
        return f'{match.group(1)}{match.group(2)}<user>'

    def chat(self, line):
        if self.names or not CHAT_ROW.search(line):
            return line
        self.count('chat')
        return CHAT_FIELD.sub(lambda m: f'{m.group(1)}=-', line)

    def apply(self, text):
        if not self.names and 'NATIVE_GATE CHAT' in text:
            text = '\n'.join(self.chat(line) for line in text.split('\n'))
        if self.home:
            for spelled in {self.home, self.home.replace('\\', '/'), self.home.replace('\\', '\\\\')}:
                found = text.lower().count(spelled.lower())
                if found:
                    self.count('user', found)
                    text = re.sub(re.escape(spelled), lambda _m: '%USERPROFILE%', text, flags=re.IGNORECASE)
        text = USERS_PATH.sub(self.users_path, text)
        for pattern in self.users:
            text, found = pattern.subn('<user>', text)
            self.count('user', found)
        for pattern in self.pcs:
            text, found = pattern.subn('<pc>', text)
            self.count('pc', found)
        if '@' in text:
            text, found = EMAIL.subn('<email>', text)
            self.count('email', found)
        text, found = STEAM_ID.subn('<steamid>', text)
        self.count('steamid', found)
        text, found = TOKEN.subn(lambda m: m.group(1) + '<token>', text)
        self.count('token', found)
        text = IPV4.sub(self.ip4, text)
        if text.count(':') >= 2:
            text = IPV6.sub(self.ip6, text)
        return text


def this_pc_scrubber(keep_ips=(), names=False, env=os.environ):
    """A Scrubber for this PC: its user name (USERNAME and the profile folder's name), its names, its home folder."""
    home = env.get('USERPROFILE') or os.path.expanduser('~')
    users = [env.get('USERNAME', ''), Path(home).name if home else '']
    try:
        import getpass
        users.append(getpass.getuser())
    except Exception:   # noqa: BLE001 - no user name known: the paths are still scrubbed by their shape
        pass
    pcs = [env.get('COMPUTERNAME', ''), socket.gethostname().split('.')[0]]
    return Scrubber(user_names=users, pc_names=pcs, home=home if len(home) > 3 else '', keep_ips=keep_ips, names=names)


def master_addresses(url):
    """The master's addresses (what the session needs, kept in the logs): its host name's IPv4/IPv6 addresses."""
    host = urllib.parse.urlsplit(url or '').hostname if url else None
    if not host:
        return set()
    try:
        return {info[4][0] for info in socket.getaddrinfo(host, None)}
    except OSError:
        return {host}


# ---- what goes in ----
@dataclass
class Sources:
    """Where a report's files come from: the .local folder (helper logs, the last game), the runs folder, the game
    folder of the session running now (first, whatever its name), and live files (arcname, path) such as the X4 log
    being written."""
    local: Path
    runs: Path
    current: Path | None = None
    live: tuple = ()


@dataclass
class Manifest:
    files: list = field(default_factory=list)     # {name, size, cut}
    left_out: list = field(default_factory=list)  # {name, why}
    runs: list = field(default_factory=list)
    zip_bytes: int = 0
    scrubbed: dict = field(default_factory=dict)

    def summary(self):
        """'helper.log and 2 game folders: 14 files, 1.3 MB' for the page."""
        parts = []
        if any(entry['name'].startswith('helper') for entry in self.files):
            parts.append('the helper log')
        if self.runs:
            parts.append(f'{len(self.runs)} game folder' + ('s' if len(self.runs) != 1 else ''))
        if any(entry['name'].startswith('live/') for entry in self.files):
            parts.append("this game's X4 log")
        what = ', '.join(parts) if parts else 'the report note'
        return f'{what}: {len(self.files)} files, {self.zip_bytes / MIB:.1f} MB'


def newest_runs(runs, count=RUNS_KEPT, current=None):
    """The newest game folders (their names start with the time), the current one first."""
    found = []
    if current is not None and Path(current).is_dir():
        found.append(Path(current))
    try:
        listed = sorted((path for path in Path(runs).iterdir() if path.is_dir() and RUN_NAME.fullmatch(path.name)),
                        key=lambda path: path.name, reverse=True)
    except OSError:
        listed = []
    for path in listed:
        if len(found) >= count:
            break
        if all(path.resolve() != other.resolve() for other in found):
            found.append(path)
    return found[:count]


def run_files(run):
    """The text files of a game folder that go into a report, in their order (FIRST, then the clients', then the rest)."""
    chosen = []
    for path in Path(run).rglob('*'):
        try:
            if not path.is_file():
                continue
        except OSError:
            continue
        relative = path.relative_to(run)
        if any(part.lower() in SKIPPED_PARTS for part in relative.parts[:-1]):
            continue
        if path.suffix.lower() not in TEXT_SUFFIXES:
            continue
        chosen.append(path)

    def rank(path):
        name = path.name
        if name in FIRST:
            return (0, FIRST.index(name), str(path))
        if name == 'engine-output.log':
            return (1, 0, str(path))
        if name.startswith('x4lan-census-'):
            return (3, 0, str(path))
        return (2, 0, str(path))
    return sorted(chosen, key=rank)


def read_text(path, budget):
    """(text, cut): the file as text; a long one keeps its first FILE_HEAD bytes and its end up to FILE_MAX."""
    size = path.stat().st_size
    limit = min(FILE_MAX, max(0, budget))
    with path.open('rb') as handle:
        if size <= limit:
            data = handle.read(limit)
            return data.decode('utf-8', 'replace'), False
        head = handle.read(min(FILE_HEAD, limit // 2))
        tail_size = max(0, limit - len(head))
        handle.seek(max(len(head), size - tail_size))
        tail = handle.read(tail_size)
    left = size - len(head) - len(tail)
    return head.decode('utf-8', 'replace') + CUT_MARK.format(left=left) + tail.decode('utf-8', 'replace'), True


def reduced_barrier(path):
    """native-barrier.json, at most BARRIER_KEEP: its verdict and mismatch fields, and the states of the ticks
    around the first desync (and the last common ones). None when it is too large to read or not JSON."""
    size = path.stat().st_size
    if size <= BARRIER_KEEP:
        return path.read_text(encoding='utf-8', errors='replace'), False
    if size > BARRIER_READ_MAX:
        return None, True
    try:
        data = json.loads(path.read_text(encoding='utf-8', errors='replace'))
    except ValueError:
        return None, True
    if not isinstance(data, dict):
        return None, True
    states = data.get('states') if isinstance(data.get('states'), dict) else {}
    first = data.get('first_digest_mismatch')
    keep = set()
    ticks = sorted(int(tick) for tick in states if str(tick).lstrip('-').isdigit())
    if isinstance(first, int):
        keep.update(tick for tick in ticks if abs(tick - first) <= 3)
    keep.update(ticks[-3:])
    data['states'] = {str(tick): states.get(str(tick), states.get(tick)) for tick in sorted(keep)}
    for heavy in ('released_at', 'live_inputs', 'common_ticks'):
        if heavy in data:
            data[heavy] = f'(left out of the report: {len(data[heavy]) if hasattr(data[heavy], "__len__") else "?"} rows)'
    data['report_reduced'] = 'states: only the ticks around the first desync and the last three'
    return json.dumps(data, indent=1, default=str), True


class ZipWriter:
    """The zip, written entry by entry; an entry that would take it over the cap is left out."""

    def __init__(self, path, cap):
        self.path = Path(path)
        self.cap = cap
        self.handle = self.path.open('wb')
        self.zip = zipfile.ZipFile(self.handle, 'w', zipfile.ZIP_DEFLATED, compresslevel=6)

    def size(self):
        return self.handle.tell()

    def add(self, name, text, reserve=0):
        """True when the entry went in. The compressed size is measured first, so the cap holds."""
        data = text.encode('utf-8')
        buffer = io.BytesIO()
        with zipfile.ZipFile(buffer, 'w', zipfile.ZIP_DEFLATED, compresslevel=6) as probe:
            probe.writestr(name, data)
        if self.size() + len(buffer.getvalue()) + reserve > self.cap:
            return False
        self.zip.writestr(name, data)
        return True

    def close(self):
        self.zip.close()
        self.handle.close()


def collect(sources, out_zip, meta, scrubber, cap=REPORT_MAX, runs_kept=RUNS_KEPT):
    """Write the report zip `out_zip` from `sources`, every text through `scrubber`; meta: the report.json fields
    (release, game, slot, kind, note). Returns the Manifest."""
    manifest = Manifest()
    writer = ZipWriter(out_zip, cap)
    reserve = 64 * 1024   # report.json is written last
    budget = [RAW_MAX]

    def add_file(name, path, kind=None):
        try:
            if kind == 'barrier':
                text, cut = reduced_barrier(path)
                if text is None:
                    manifest.left_out.append({'name': name, 'why': 'too large to read'})
                    return
            else:
                text, cut = read_text(path, budget[0])
        except OSError as error:
            manifest.left_out.append({'name': name, 'why': f'not readable ({type(error).__name__})'})
            return
        budget[0] -= len(text)
        clean = scrubber.apply(text)
        if writer.add(name, clean, reserve):
            manifest.files.append({'name': name, 'size': len(clean.encode('utf-8')), 'cut': cut})
        else:
            manifest.left_out.append({'name': name, 'why': f'the report is full ({cap >> 20} MB)'})

    local = Path(sources.local)
    for name in ('helper.log', 'helper-lobby.log'):
        if (local / name).is_file():
            add_file(name, local / name)
    for path, run in ((path, run) for run in newest_runs(sources.runs, runs_kept, sources.current)
                      for path in run_files(run)):
        relative = path.relative_to(run).as_posix()
        if path.name == 'chat.log' and not scrubber.names:
            manifest.left_out.append({'name': f'runs/{run.name}/{relative}', 'why': 'the chat (names left out)'})
            continue
        if run.name not in manifest.runs:
            manifest.runs.append(run.name)
        add_file(f'runs/{run.name}/{relative}', path, 'barrier' if path.name == 'native-barrier.json' else None)
    for name, path in sources.live:
        path = Path(path)
        if path.is_file():
            add_file(f'live/{name}', path)
    if not manifest.runs:
        manifest.runs = []
    manifest.scrubbed = dict(scrubber.counts)
    report = {'kind': 'x4online-report', 'version': 1, 'made': time.strftime('%Y-%m-%dT%H:%M:%SZ', time.gmtime()),
              **meta, 'names_included': scrubber.names, 'scrubbed': manifest.scrubbed, 'files': manifest.files,
              'left_out': manifest.left_out, 'runs': manifest.runs,
              'system': {'os': platform.platform(terse=True), 'python': sys.version.split()[0]}}
    writer.zip.writestr('report.json', json.dumps(report, indent=1, ensure_ascii=False))
    writer.close()
    manifest.zip_bytes = Path(out_zip).stat().st_size
    return manifest


# ---- the game a report belongs to ----
def remember_game(folder, game_id, slot, players=0, mode=''):
    """The game this PC plays now: its id and slot for a report made later (also after X4 started again)."""
    if folder is None or not game_id:
        return
    try:
        Path(folder).mkdir(parents=True, exist_ok=True)
        (Path(folder) / LAST_GAME).write_text(json.dumps({'game_id': game_id, 'slot': int(slot or 0), 'players': players,
                                                          'mode': mode, 'at': time.time()}) + '\n', encoding='utf-8')
    except OSError:
        pass


def recent_game(folder, now=None, max_age=LAST_GAME_S):
    """The game remember_game kept, while it is recent: {game_id, slot, ...} or None."""
    if folder is None:
        return None
    try:
        data = json.loads((Path(folder) / LAST_GAME).read_text(encoding='utf-8'))
    except (OSError, ValueError):
        return None
    if not isinstance(data, dict) or not isinstance(data.get('game_id'), str):
        return None
    if (now or time.time()) - float(data.get('at') or 0) > max_age:
        return None
    return data


# ---- sending ----
def clean_note(text):
    """The player's note: one line, no control characters, at most NOTE_MAX_BYTES of whole characters."""
    text = ' '.join(''.join(char if char.isprintable() else ' ' for char in str(text or '')).split())
    data = text.encode('utf-8')[:NOTE_MAX_BYTES]
    return data.decode('utf-8', 'ignore').strip()


def desktop_folder():
    """The player's Desktop (Windows' known folder, OneDrive's too), else ~/Desktop, else the home folder."""
    if os.name == 'nt':
        try:
            import ctypes
            from ctypes import wintypes

            class GUID(ctypes.Structure):
                _fields_ = [('a', wintypes.DWORD), ('b', wintypes.WORD), ('c', wintypes.WORD), ('d', ctypes.c_ubyte * 8)]
            desktop = GUID(0xB4BFCC3A, 0xDB2C, 0x424C, (ctypes.c_ubyte * 8)(0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41))
            found = ctypes.c_wchar_p()
            if ctypes.windll.shell32.SHGetKnownFolderPath(ctypes.byref(desktop), 0, None, ctypes.byref(found)) == 0:
                path = Path(found.value)
                ctypes.windll.ole32.CoTaskMemFree(found)
                if path.is_dir():
                    return path
        except (OSError, AttributeError, ValueError):
            pass
    home = Path(os.path.expanduser('~'))
    return home / 'Desktop' if (home / 'Desktop').is_dir() else home


def show_in_explorer(path):
    if os.name == 'nt':
        subprocess.Popen(['explorer', f'/select,{path}'], creationflags=getattr(subprocess, 'CREATE_NO_WINDOW', 0))


@dataclass
class Outcome:
    state: str                 # 'sent', 'saved', 'failed'
    code: str = ''
    path: str = ''
    why: str = ''
    manifest: Manifest | None = None
    others: list = field(default_factory=list)


def make_and_send(sources, meta, names=False, master=None, master_url='', work=None, log=print,
                  desktop=None, show=None, errors=(OSError,)):
    """The whole Send report: collect into work/, send to `master` (a MasterClient or None); without the master's
    answer the zip goes to the Desktop and Explorer shows it. Returns an Outcome."""
    desktop = desktop or desktop_folder
    show = show or show_in_explorer
    work = Path(work or Path(sources.local) / 'reports')
    work.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime('%Y%m%d-%H%M%S')
    zip_path = work / f'X4-Online-report-{stamp}.zip'
    scrubber = this_pc_scrubber(keep_ips=master_addresses(master_url), names=names)
    manifest = collect(sources, zip_path, meta, scrubber)
    log(f'report: {zip_path.name} made ({manifest.summary()}; taken out: '
        f'{", ".join(f"{k} {v}" for k, v in sorted(manifest.scrubbed.items())) or "nothing"})')
    why = 'no X4 Online server is configured'
    if master is not None:
        try:
            answer = master.send_report(zip_path, meta.get('game', ''), meta.get('release', ''), meta.get('slot', 0),
                                        meta.get('kind', 'manual'), meta.get('note', ''), names)
            code = str(answer.get('code') or '')
            log(f'report: sent as {code}')
            zip_path.unlink(missing_ok=True)
            return Outcome('sent', code=code, manifest=manifest, others=list(answer.get('others') or []))
        except errors as error:
            why = str(getattr(error, 'why', '') or error)[:160]
            log(f'report: the server did not take it: {why}')
    try:
        target = Path(desktop()) / zip_path.name
        target.write_bytes(zip_path.read_bytes())
        zip_path.unlink(missing_ok=True)
        try:
            show(target)
        except OSError:
            pass
        log(f'report: saved on the Desktop as {target.name}')
        return Outcome('saved', path=str(target), why=why, manifest=manifest)
    except OSError as error:
        log(f'report: not saved on the Desktop ({error}); it is {zip_path}')
        try:
            show(zip_path)
        except OSError:
            pass
        return Outcome('saved', path=str(zip_path), why=why, manifest=manifest)


# ---- automatic reports (docs/NETPLAY.md, "Problem reports": sent after every game, on by default) ----
SETTINGS = 'report-settings.json'
QUEUE = 'reports/queue'
QUEUE_KEEP_S = 7 * 86400          # an auto report the master never took is dropped after a week
RETRY_S = (300, 900, 3600, 4 * 3600)   # waits after a failed send (the last one repeats)
AUTO_KINDS = ('ended', 'desync', 'stop', 'crash', 'error')


def load_settings(folder):
    """{'auto': True (the default), 'notice_release': the release whose notice the player has seen, 'last': the last
    auto report {code, kind, game, at}}."""
    data = {}
    if folder is not None:
        try:
            data = json.loads((Path(folder) / SETTINGS).read_text(encoding='utf-8'))
        except (OSError, ValueError):
            data = {}
    if not isinstance(data, dict):
        data = {}
    return {'auto': data.get('auto') is not False, 'notice_release': str(data.get('notice_release') or ''),
            'last': data.get('last') if isinstance(data.get('last'), dict) else None}


def save_settings(folder, settings):
    if folder is None:
        return
    try:
        Path(folder).mkdir(parents=True, exist_ok=True)
        path = Path(folder) / SETTINGS
        part = path.with_name(path.name + '.part')
        part.write_text(json.dumps(settings, indent=1) + '\n', encoding='utf-8')
        os.replace(part, path)
    except OSError:
        pass


def queue_folder(folder):
    return Path(folder) / QUEUE


def queue_report(sources, meta, master_url='', log=print):
    """An auto report into the queue (.local/reports/queue/<time>-<kind>.zip and its .json): made now, while the game
    folder is fresh, sent by send_queue when nobody plays. The chat never goes into an auto report."""
    folder = queue_folder(sources.local)
    folder.mkdir(parents=True, exist_ok=True)
    stamp = time.strftime('%Y%m%d-%H%M%S')
    kind = meta.get('kind') if meta.get('kind') in AUTO_KINDS else 'ended'
    zip_path = folder / f'{stamp}-{kind}.zip'
    number = 1
    while zip_path.exists():
        number += 1
        zip_path = folder / f'{stamp}-{kind}-{number}.zip'
    scrubber = this_pc_scrubber(keep_ips=master_addresses(master_url), names=False)
    manifest = collect(sources, zip_path, {**meta, 'kind': kind, 'auto': True}, scrubber)
    entry = {'meta': {**meta, 'kind': kind}, 'made': time.time(), 'tries': 0, 'next_at': 0, 'what': manifest.summary()}
    zip_path.with_suffix('.json').write_text(json.dumps(entry, indent=1) + '\n', encoding='utf-8')
    log(f'report: auto report {zip_path.name} queued ({manifest.summary()})')
    return zip_path


CLAIM_STALE_S = 3600   # a .sending file this old is a send that died with its process: queued again


def queued(folder, now=None):
    """The queued auto reports, oldest first: [(zip path, entry)]. A report being sent by another process of this PC
    (the helper and a lobby share the queue) is <name>.sending and not listed."""
    out = []
    now = now or time.time()
    try:
        for claim in queue_folder(folder).glob('*.sending'):
            if now - claim.stat().st_mtime > CLAIM_STALE_S:
                os.replace(claim, claim.with_suffix('.zip'))
    except OSError:
        pass
    try:
        paths = sorted(queue_folder(folder).glob('*.zip'))
    except OSError:
        return out
    for path in paths:
        try:
            entry = json.loads(path.with_suffix('.json').read_text(encoding='utf-8'))
        except (OSError, ValueError):
            entry = None
        out.append((path, entry if isinstance(entry, dict) else None))
    return out


def drop(path):
    for gone in (path, path.with_suffix('.json')):
        try:
            gone.unlink()
        except OSError:
            pass


def send_queue(folder, master, log=print, now=None, errors=(OSError,), may_send=lambda: True):
    """Every queued auto report that is due goes to `master` (a MasterClient, or None: nothing is sent); one the master
    does not take waits RETRY_S and is tried again, one older than QUEUE_KEEP_S is dropped. Returns the sent
    [(code, entry)]. may_send() is asked before each one (False: a game started; the rest waits)."""
    now = now or time.time()
    sent = []
    for path, entry in queued(folder):
        if entry is None or now - float(entry.get('made') or 0) > QUEUE_KEEP_S:
            log(f'report: auto report {path.name} dropped ({"no description" if entry is None else "older than 7 days"})')
            drop(path)
            continue
        if master is None or now < float(entry.get('next_at') or 0) or not may_send():
            continue
        meta = entry.get('meta') or {}
        claim = path.with_suffix('.sending')
        try:
            os.rename(path, claim)   # this process sends it (another one that tries now does not find it)
            os.utime(claim)
        except OSError:
            continue
        try:
            answer = master.send_report(claim, meta.get('game', ''), meta.get('release', ''), meta.get('slot', 0),
                                        meta.get('kind', 'ended'), meta.get('note', ''), False, auto=True)
        except errors as error:
            why = str(getattr(error, 'why', '') or error)[:160]
            code = getattr(error, 'code', '')
            if code in ('too_large', 'bad_request', 'not_zip'):   # the master will never take it
                log(f'report: auto report {path.name} refused ({why}): dropped')
                drop(claim)
                continue
            try:
                os.rename(claim, path)
            except OSError:
                pass
            tries = int(entry.get('tries') or 0) + 1
            entry.update(tries=tries, next_at=now + RETRY_S[min(tries, len(RETRY_S)) - 1], why=why)
            try:
                path.with_suffix('.json').write_text(json.dumps(entry, indent=1) + '\n', encoding='utf-8')
            except OSError:
                pass
            log(f'report: auto report {path.name} not sent ({why}); try {tries + 1} later')
            if code in ('unreachable', 'rate_limited', 'server_full'):
                break   # the rest waits as well
            continue
        code = str(answer.get('code') or '')
        log(f'report: auto report {path.name} sent as {code}')
        drop(claim)
        sent.append((code, entry))
    return sent


def low_priority():
    """This thread at Windows' lowest priority (the auto report is collected and sent beside other programs)."""
    if os.name != 'nt':
        return
    try:
        import ctypes
        kernel = ctypes.windll.kernel32
        kernel.SetThreadPriority(kernel.GetCurrentThread(), -2)   # THREAD_PRIORITY_LOWEST
    except (OSError, AttributeError):
        pass


def game_end_kind(result, run_dir=None):
    """What a finished session's result (session.monitor_play's, netlobby's) says happened: crash (a client's crash
    note), desync (a digest mismatch), stop (a client's gate stopped), error (it failed), else ended."""
    result = result if isinstance(result, dict) else {}
    if run_dir is not None and any(Path(run_dir).glob('client*/x4lan-crash.txt')):
        return 'crash'
    if result.get('first_desync') is not None or result.get('first_digest_mismatch') is not None:
        return 'desync'
    if result.get('outcome') == 'failed':
        return 'error'
    stopped = result.get('stopped') or {}
    if isinstance(stopped, dict) and any(value not in ('left', 1) for value in stopped.values()):
        return 'stop'
    return 'ended'
