"""Disposable X4 profiles (-personalfolderid) for launcher clients.

Only the ids in PROFILES are ever written; anything else, including the player's
own Steam-id profile, is refused. A client profile is wiped before each session
so no world, autosave or setting carries over. A profile that a running X4 was
started with is never wiped: it belongs to another session on this PC.
"""
import os
import re
import stat
import subprocess
import sys
from pathlib import Path
import shutil

from . import game

ALL_PROFILES = (45850, 45851, 45853, 45854, 45855, 45856, 45857, 45858, 45859, 45860, 45861, 45862,
                45863, 45864, 45865, 45866, 45867, 45868, 45869, 45870)
# A second session on the same PC beside a running one takes its profiles from further down the list: the environment
# variable X4LS_FIRST_PROFILE is the index its client 1 starts at (2: clients 1 and 2 use 45853 and 45854). 45859..45862
# (indexes 8..11) and 45863..45870 (12..19, 3 Dec) are for a test PC that runs many clients at once
# (docs/LAUNCHER.md "other Windows PCs"). Another session's X4 counts as a launcher client by any launcher profile id
# (ownsettings.ours: 45800..45899), not only these: a slot added later never stops an older checkout's sessions.
FIRST_PROFILE = max(0, min(len(ALL_PROFILES) - 1, int(os.environ.get('X4LS_FIRST_PROFILE', '0') or 0)))
PROFILES = ALL_PROFILES[FIRST_PROFILE:] + ALL_PROFILES[:FIRST_PROFILE]
CAPTURE_PROFILE = 45841  # tools/dev/native_gate_snapshot.lua only saves inside .../45841/save
SNAPSHOT_SLOT = 'save_009.xml.gz'


def documents_folder():
    """The Windows Documents folder as X4 sees it: the known folder FOLDERID_Documents, which may be redirected (OneDrive's
    folder backup moves it to %USERPROFILE%\\OneDrive\\Documents, and X4's profiles move with it); %USERPROFILE%\\Documents
    when the shell cannot be asked; off Windows (tests, the Linux tools) the home folder's Documents."""
    return known_documents() or Path(os.environ.get('USERPROFILE') or Path.home()) / 'Documents'


def known_documents():
    """FOLDERID_Documents from the shell (SHGetKnownFolderPath), None off Windows or when the shell has no answer."""
    if os.name == 'nt':
        try:
            import ctypes
            import uuid
            guid = (ctypes.c_ubyte * 16).from_buffer_copy(uuid.UUID('{FDD39AD0-238F-46AF-ADB4-6C85480369C7}').bytes_le)
            path = ctypes.c_wchar_p()
            if ctypes.windll.shell32.SHGetKnownFolderPath(ctypes.byref(guid), 0, None, ctypes.byref(path)) == 0:
                try:
                    if path.value:
                        return Path(path.value)
                finally:
                    ctypes.windll.ole32.CoTaskMemFree(path)
        except (OSError, AttributeError, ValueError):
            pass
    return None


def documents():
    return documents_folder() / 'Egosoft/X4'


def profile_dir(profile, root=None):
    if profile not in (*PROFILES, CAPTURE_PROFILE):
        raise SystemExit(f'profile {profile} is not a disposable launcher profile')
    path = (Path(root) if root else documents()) / str(profile)
    if game.is_link_or_reparse(path):
        raise SystemExit(f'{path} is a link; refusing')
    return path


# Render-only settings turned down for unattended soaks (--fast): more frames per second means more
# admitted ticks per second. Detail distances (lodfactor, effectdistance) stay at 1.0: effectdistance decides which effect
# objects the simulation creates (ownsettings.SESSION_CONFIG), lodfactor only the drawn detail; both
# change what the simulation does; every client gets identical settings either way.
FAST = {'gfxquality': 0, 'shaderquality': 0, 'shadows': 0, 'softshadows': 'false', 'ssao': 0, 'glow': 0, 'uiglow': 0,
        'distortion': 'false', 'ssr': 'false', 'texturequality': 'low', 'chromaticaberration': 'false', 'volumetric': 0,
        'pom': 'off', 'envmapprobes': 'low', 'frameratelimit': 'false', 'presentmode': 'immediate', 'nosound': 'true'}


def config_xml(width, height, fast=False, borderless=False):
    """borderless: X4's borderless window (it fills the screen and cannot be resized: a resize reloads X4's UI).
    X4's own option "confine mouse" is off: a test client that has the focus does not keep the cursor inside its window."""
    extra = ''.join(f'<{k}>{v}</{k}>' for k, v in FAST.items()) if fast else ''
    # stopshipinmenu: the session's (it enters the replayed control path's settings fingerprint, so every client holds
    # one value) is off, X4's own default being on: a menu does not stop a player's ship or end its travel mode (0.24
    # report, 1 Dec: a player who plays with it off saw the map end its travel drive). ownsettings.FORCED the same.
    # speaktargetname: off (X4's default is on). The ship computer's reading of a new target's name is a spoken line,
    # simulation state, and X4 queues it only on a PC whose own input steers by mouse (input +0x9053): on the other PCs
    # it is not there (game 3673526268f130db split at 16095). ownsettings.FORCED the same.
    return ('<?xml version="1.0"?><root><autosave>false</autosave><uisafemode>false</uisafemode><stopshipinmenu>false</stopshipinmenu>'
            '<speaktargetname>false</speaktargetname>'
            f'<fullscreen>false</fullscreen><borderless>{"true" if borderless else "false"}</borderless><res_width>{width}</res_width>'
            f'<res_height>{height}</res_height><antialiasing>0</antialiasing><vsync>false</vsync><confinemouse>false</confinemouse>{extra}</root>\n')


def client_settings(spec, client):
    """X4LS_CLIENT_CONFIG (test only): 'K:key=value,key=value;K2:...' gives client K its own X4 settings, as a person on
    another PC has (resolution, detail distances, graphics quality). [] when the client has none."""
    items = []
    for part in (spec or '').split(';'):
        head, _, body = part.partition(':')
        if head.strip().isdigit() and int(head) == client:
            for pair in body.split(','):
                key, _, value = pair.partition('=')
                if not re.fullmatch(r'[a-z_]+', key.strip()) or not re.fullmatch(r'[\w.\-]+', value.strip()):
                    raise SystemExit(f'X4LS_CLIENT_CONFIG: bad setting {pair!r}')
                items.append((key.strip(), value.strip()))
    return items


def test_own_profile(spec, client):
    """X4LS_TEST_OWN_PROFILE (test only): a folder every test client imports its settings from as a player's start does
    (ownsettings.py), or 'K=DIR;K2=DIR2' per client. None for a client without one: test clients import nothing."""
    for part in (spec or '').split(';'):
        head, sep, body = part.partition('=')
        if sep and head.strip().isdigit():
            if int(head) == client:
                return body.strip() or None
        elif part.strip():
            return part.strip()
    return None


def with_settings(text, items):
    """config.xml text with each (key, value): an element replaced where it is, else added before </root>."""
    for key, value in items:
        element = f'<{key}>{value}</{key}>'
        text, n = re.subn(rf'<{key}>[^<]*</{key}>', element, text)
        if not n:
            text = text.replace('</root>', element + '</root>')
    return text


def content_xml(extension_ids):
    """The profile's extensions: the given ones on, and the official ones no client runs off (game.NOT_IN_VIEWS: X4
    turns on an extension its content.xml does not name, wherever X4 finds it)."""
    from .game import NOT_IN_VIEWS
    rows = ''.join(f'<extension id="{name}" enabled="true" />' for name in extension_ids if name not in NOT_IN_VIEWS)
    rows += ''.join(f'<extension id="{name}" enabled="false" />' for name in sorted(NOT_IN_VIEWS))
    return f'<?xml version="1.0"?><content>{rows}</content>\n'


PROFILE_ARGUMENT = re.compile(r'-personalfolderid\s+(\d+)')
X4_COMMAND = re.compile(r'(?i)\bX4(\.exe)?\b')


def running_profiles():
    """{profile id: pid} of every running X4 that was started with -personalfolderid (this PC's launcher clients, of
    any session and any checkout). An X4 without it is a person's own game and has no profile of ours."""
    found = {}
    try:
        if os.name == 'nt':
            out = subprocess.run(['powershell', '-NoProfile', '-Command',
                                  "Get-CimInstance Win32_Process -Filter \"Name='X4.exe'\" | ForEach-Object { '{0}|{1}' -f $_.ProcessId, $_.CommandLine }"],
                                 capture_output=True, text=True, timeout=60).stdout
            rows = [line.partition('|')[::2] for line in out.splitlines()]
        else:
            rows = []
            for entry in Path('/proc').iterdir():
                if entry.name.isdigit():
                    try:
                        rows.append((entry.name, (entry / 'cmdline').read_bytes().replace(bytes(1), b' ').decode('utf-8', 'replace')))
                    except OSError:
                        pass
    except (OSError, subprocess.SubprocessError):
        return found
    for pid, command in rows:
        match = PROFILE_ARGUMENT.search(command)
        if match and pid.strip().isdigit() and X4_COMMAND.search(command):
            found[int(match.group(1))] = int(pid)
    return found


def refuse_in_use(profile):
    """Wiping the profile of a running client took its config, its arm file and its staged save away under it (two
    sessions on one PC that picked the same pair, 16 Nov). The session that comes second stops here instead."""
    pid = running_profiles().get(int(profile))
    if pid:
        raise SystemExit(f'profile {profile} is in use by a running X4 (pid {pid}): another session on this PC has it; '
                         'take other profiles (X4LS_FIRST_PROFILE) or end that session first')


def _writable_again(remove, path, _error):
    """shutil.rmtree's error handler: the entry is made writable and removed again. OneDrive marks the folders of a
    Documents it backs up read-only, and Windows refuses to remove a read-only folder ("Access is denied", the laptop's
    profiles of 23 Nov); a second refusal is raised as it is. The folder holding it too (where a folder without write
    access is what refuses the removal, as on Linux)."""
    for entry in (os.path.dirname(path), path):
        try:
            os.chmod(entry, os.stat(entry).st_mode | stat.S_IWRITE)
        except OSError:
            pass
    remove(path)


def remove_tree(path):
    """A profile folder and everything in it, read-only entries too."""
    if sys.version_info >= (3, 12):
        shutil.rmtree(path, onexc=_writable_again)
    else:
        shutil.rmtree(path, onerror=_writable_again)


# X4's own UI memory of a profile: which help windows were shown and dismissed (the map's "default behaviour / priority
# orders" help among them), menu layouts, map filters, "don't show again" ticks. UI only (no game state, nothing the
# session sets). A player's multiplayer profile keeps it from one prepare() to the next (it was wiped with the profile,
# so every new prepare, e.g. after each X4 Online install, showed those windows again, 9 Dec); a profile without one
# takes the player's own once (read only), as config.xml and the inputmaps.
UI_MEMORY = ('uidata.xml',)

FIND_OWN = 'find'   # prepare(own=FIND_OWN): the player's own profile (ownsettings.own_profile), for the real profiles only
last_note = ''      # what the last prepare() imported (ownsettings.apply's note), for the caller's log


def own_source(own, root=None):
    """The folder prepare(own=...) imports from: a path as given; FIND_OWN the player's own profile, only for the real
    profiles (root None) and while X4LS_OWN_SETTINGS allows it; None for no import."""
    from . import ownsettings
    if own is None or not ownsettings.enabled():
        return None
    if own == FIND_OWN:
        return ownsettings.own_profile() if root is None else None
    return Path(own) if Path(own).is_dir() else None


speech_lines = 0   # prepare(): the spoken line lengths written into the last profile (speechlengths.py)


def prepare(profile, extension_ids, width=1280, height=720, snapshot=None, root=None, fast=False, borderless=False, settings=(),
            own=None, game=None):
    """Fresh profile: windowed config, autosave and protected UI off, optional snapshot; settings: client_settings().
    own: a player path's own X4 profile (FIND_OWN: found, or a folder) whose window, graphics, sound and control settings
    are copied in (ownsettings.py); last_note says what came over. game: the game folder X4 runs from (a view): the table of
    spoken line lengths from its English text goes into the profile (speechlengths.py; speech_lines: its lines, 0 none)."""
    global last_note
    from . import ownsettings
    path = profile_dir(profile, root)
    if root is None:
        refuse_in_use(profile)   # the real profiles only: a test's own folder has no X4 on it
    source = own_source(own, root)
    kept = ownsettings.remember(path, source) if source and path.is_dir() else {}
    ui_memory = kept_ui_memory(path, source) if own is not None else {}
    if path.exists():
        remove_tree(path)
    (path / 'save').mkdir(parents=True)
    (path / 'config.xml').write_text(with_settings(config_xml(width, height, fast, borderless), settings))
    last_note = ''
    ownsettings.last_held = []
    if source:
        last_note = ownsettings.apply(path, source, kept, settings)
    elif own is not None:
        last_note = 'own settings: none (no own X4 profile found, or X4LS_OWN_SETTINGS=0)'
    (path / 'content.xml').write_text(content_xml(extension_ids))
    for name, data in ui_memory.items():
        (path / name).write_bytes(data)
    if snapshot:
        shutil.copyfile(snapshot, path / 'save' / SNAPSHOT_SLOT)
    global speech_lines
    speech_lines = 0
    if game is not None:
        from . import speechlengths
        speech_lines = speechlengths.write(path, game)
    return path


def kept_ui_memory(path, source):
    """{name: bytes} of UI_MEMORY for a player's profile about to be made again: the profile's own (what its X4 wrote),
    else the player's own profile's (source, only read), else nothing."""
    out = {}
    for name in UI_MEMORY:
        for folder in (path, source):
            if folder is None:
                continue
            try:
                out[name] = (Path(folder) / name).read_bytes()
                break
            except OSError:
                continue
    return out


def stage(profile, snapshot, root=None):
    """Put a save into the snapshot slot of a prepared profile (an early hot joiner: its X4 already waits in the start menu)."""
    staged = profile_dir(profile, root) / 'save' / SNAPSHOT_SLOT
    part = staged.with_name(staged.name + '.part')
    shutil.copyfile(snapshot, part)
    part.replace(staged)
    return staged


def unstage(profile, root=None):
    """Remove the snapshot prepare() staged: the lane tool shares these profiles and refuses to overwrite a staged save."""
    staged = profile_dir(profile, root) / 'save' / SNAPSHOT_SLOT
    if staged.is_file():
        staged.unlink()
        return True
    return False


def collect(profile, logfile, out, root=None):
    """Copy the client's log (and any saves it wrote) into the run directory."""
    path = profile_dir(profile, root)
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    if (path / logfile).is_file():
        shutil.copy2(path / logfile, out / 'engine-output.log')  # the name the census tools read
    if (path / 'x4lan-crash.txt').is_file():  # the crash note (native_gate_crash_note): an unhandled exception's CRASH line
        shutil.copy2(path / 'x4lan-crash.txt', out / 'x4lan-crash.txt')
    # The census record (native_gate_world_record): the objects of the last captures, for tools/dev/census_record_diff.py.
    for record in sorted(path.glob('x4lan-census-*.txt')) if path.is_dir() else []:
        shutil.copy2(record, out / record.name)
    saves = [p for p in (path / 'save').glob('*') if p.is_file() and p.name != SNAPSHOT_SLOT] if (path / 'save').is_dir() else []   # files only: a hot join's save/mpjoin stays
    for save in saves:
        shutil.copy2(save, out / save.name)
