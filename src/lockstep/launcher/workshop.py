"""Get a game's Steam Workshop mods for a joiner: the page's "Get this game's mods" (mods.py, docs/MODS.md).

HOW X4 GETS WORKSHOP MODS (11 Dec 2026, X4 9.00 + hotfix, read from the game's code and seen on a player's PC): not
through Steam's own item install. Steam never downloads X4's items (no steamapps/workshop/content/392160, no download
job in Steam's workshop log); X4 does, ITSELF, once at each start, unless it is started with -noworkshopsync (every X4
of a session is):
- at its start, before the game's content loads, X4 shows its Workshop sync window and waits for it;
- it lists the account's subscribed X4 items (ISteamUGC user query "subscribed");
- each item not installed, or whose Steam update time differs from the lastupdate its content.xml carries, it downloads
  the old way (ISteamRemoteStorage UGCDownload of the item's one file, X4's own archive form) into
  extensions/ws_<id>/ of the folder X4 runs in, writes id="ws_<id>" and lastupdate into its content.xml, and renames the
  folder after the item's file name (extensions/after_the_fall);
- a dependency on an item that is not subscribed gets a stub extensions/ws_<id>/content.xml with error="6";
- the new items are part of that same start: no second start.
So ISteamUGC DownloadItem is not how X4 gets its items (Steam keeps no download of them), and a subscription alone
installs nothing until X4 starts from its own folder with its sync on.

THE BUTTON therefore does two things, on the player's own click each time:
1. SUBSCRIBE: a small child process (python -m lockstep.launcher.workshop) loads the steam_api64.dll of the player's own
   X4 folder (never one of ours), starts the Steam API as X4 (app 392160, the SteamAppId environment variable) and
   subscribes the player's account to each listed item it is not subscribed to (ISteamUGC::SubscribeItem), until Steam
   reports it subscribed (GetItemState). It ends with SteamAPI_Shutdown. Nothing is ever unsubscribed.
2. X4 FETCHES THEM: X4 must start once from its own folder with its sync on. Where the launcher can (the X4 Online
   helper, which serves the page of a Steam-started X4), the page's X4 closes and the helper starts the player's own X4
   from its folder as Steam's Play does (start_own_x4: X4.exe, no switches, the player's own profile); its Workshop
   sync installs the items, and the helper watches X4's extensions folder (wait_installed) until every item is there
   in the host's version; the page then offers Try again. Elsewhere the page says to start X4 from Steam once.

The child writes one JSON object per line: {"item", "step", "state"} while it works, then {"result": "ok",
"subscribed": [id, ...]} or {"result": "error", "why": ...}."""
import ctypes
import json
import os
from pathlib import Path
import subprocess
import sys
import time

APP_ID = 392160
DLL_NAME = 'steam_api64.dll'
EXE_NAME = 'X4.exe'
UGC_ACCESSOR = 'SteamAPI_SteamUGC_v018'
INTERFACE_VERSIONS = b'STEAMUGC_INTERFACE_VERSION018\x00\x00'
SUBSCRIBED = 1               # EItemState
POLL_S = 0.5
ASK_AGAIN_S = 20             # a subscription Steam has not confirmed this long: asked once more
SUBSCRIBE_WAIT_S = 90        # all subscriptions at most this long
INSTALL_POLL_S = 2.0
INSTALL_WAIT_S = 20 * 60     # X4's start with its Workshop sync, at most this long
ITEM_MAX = 32


class WorkshopError(Exception):
    pass


def dll_path(install):
    """The player's own steam_api64.dll beside X4.exe, or None (a copy without one: not a Steam copy)."""
    path = Path(install) / DLL_NAME
    return path if path.is_file() else None


class SteamUGC:
    """The few flat functions of the player's steam_api64.dll this needs. api: a stand-in with the same functions (tests)."""

    def __init__(self, dll=None, api=None):
        self.api = api
        self.ugc = None
        if api is None:
            if dll is None:
                raise WorkshopError('no steam_api64.dll')
            self.api = ctypes.CDLL(str(dll))
            self.declare()

    def declare(self):
        api, u64, vp = self.api, ctypes.c_uint64, ctypes.c_void_p
        api.SteamInternal_SteamAPI_Init.argtypes = [ctypes.c_char_p, ctypes.c_char_p]
        api.SteamInternal_SteamAPI_Init.restype = ctypes.c_int
        getattr(api, UGC_ACCESSOR).argtypes = []
        getattr(api, UGC_ACCESSOR).restype = vp
        api.SteamAPI_ISteamUGC_SubscribeItem.argtypes = [vp, u64]
        api.SteamAPI_ISteamUGC_SubscribeItem.restype = u64
        api.SteamAPI_ISteamUGC_GetItemState.argtypes = [vp, u64]
        api.SteamAPI_ISteamUGC_GetItemState.restype = ctypes.c_uint32
        api.SteamAPI_RunCallbacks.argtypes = []
        api.SteamAPI_RunCallbacks.restype = None
        api.SteamAPI_Shutdown.argtypes = []
        api.SteamAPI_Shutdown.restype = None

    def start(self):
        error = ctypes.create_string_buffer(1024)
        result = self.api.SteamInternal_SteamAPI_Init(INTERFACE_VERSIONS, error)
        if result != 0:
            why = error.value.decode('utf-8', 'replace') if hasattr(error, 'value') else ''
            raise WorkshopError(f'Steam did not start for X4 (code {result}{": " + why if why else ""}): is Steam running '
                                'and signed in?')
        self.ugc = getattr(self.api, UGC_ACCESSOR)()
        if not self.ugc:
            raise WorkshopError('Steam has no Workshop interface for X4 here')

    def stop(self):
        self.api.SteamAPI_Shutdown()

    def pump(self):
        self.api.SteamAPI_RunCallbacks()

    def state(self, item):
        return int(self.api.SteamAPI_ISteamUGC_GetItemState(self.ugc, item))

    def subscribe(self, item):
        return self.api.SteamAPI_ISteamUGC_SubscribeItem(self.ugc, item)


def subscribe_all(steam, items, report=print, clock=time.monotonic, sleep=time.sleep, wait_s=SUBSCRIBE_WAIT_S):
    """Subscribe the player to every item (Workshop ids, ints) not subscribed yet, through `steam` (a started SteamUGC),
    and wait until Steam reports each one subscribed. report(dict) for each step. Returns the ids now subscribed by this
    call. WorkshopError when Steam does not confirm them within wait_s. Never unsubscribes; never asks for a download
    (X4 downloads its items itself: module text)."""
    began = clock()
    asked = {}
    for item in items:
        if steam.state(item) & SUBSCRIBED:
            report({'item': str(item), 'step': 'subscribed already'})
            continue
        steam.subscribe(item)
        asked[item] = clock()
        report({'item': str(item), 'step': 'subscribe'})
    while True:
        steam.pump()
        pending = [item for item in asked if not steam.state(item) & SUBSCRIBED]
        if not pending:
            for item in asked:
                report({'item': str(item), 'step': 'subscribed'})
            return [str(item) for item in asked]
        if clock() - began > wait_s:
            raise WorkshopError('Steam did not confirm the subscription to Workshop item(s) '
                                + ', '.join(str(i) for i in pending) + f' within {wait_s} seconds')
        for item in pending:
            if clock() - asked[item] > ASK_AGAIN_S:
                steam.subscribe(item)   # Steam lost the request: asked once more
                asked[item] = clock()
        sleep(POLL_S)


# ---- step 2: X4's own Workshop sync ----

def own_x4_command(install):
    """The player's own X4 as Steam's Play starts it without launch options: X4.exe of its folder, no switch (so its
    Workshop sync runs, in the player's own profile, where single-player X4 always runs)."""
    return [str(Path(install) / EXE_NAME)]


def start_own_x4(install, popen=subprocess.Popen):
    """Start the player's own X4 from its folder (own_x4_command) with Steam's app id in its environment, as the
    launcher starts every X4 (steam.client_environment). Returns the process."""
    from . import steam
    install = Path(install)
    if not (install / EXE_NAME).is_file():
        raise WorkshopError(f'{install} has no {EXE_NAME}')
    options = {'creationflags': 0x00000008 | 0x00000200} if sys.platform == 'win32' else {}   # detached, own group
    return popen(own_x4_command(install), cwd=str(install), env=steam.client_environment(), **options)


def missing_items(install, wanted):
    """The items of wanted ([{workshop, version}]) that X4's extensions folder does not hold in that version (any
    version when the wanted one is ''), as mods.installed finds them: X4's own copies first."""
    from . import mods
    have = {entry['workshop']: entry for entry in mods.installed(install).values() if entry.get('workshop')}
    out = []
    for item in wanted:
        entry = have.get(str(item.get('workshop')))
        if entry is None or (item.get('version') and entry.get('version') != item.get('version')):
            out.append(item)
    return out


def stamps(install, wanted):
    """{item: lastupdate} of X4's installed copies of the wanted items ('' without one): X4's sync changes it only
    when it downloads the item."""
    from . import mods
    have = {entry['workshop']: entry for entry in mods.installed(install).values() if entry.get('workshop')}
    out = {}
    for item in wanted:
        entry = have.get(str(item.get('workshop')))
        out[str(item.get('workshop'))] = ((mods.content_tag(entry['path']) or {}).get('lastupdate', '')
                                          if entry is not None else '')
    return out


def wait_installed(install, wanted, process=None, on_wait=None, clock=time.monotonic, sleep=time.sleep,
                   wait_s=INSTALL_WAIT_S):
    """Wait until X4's Workshop sync has put every wanted item into X4's extensions folder: in the host's version, or
    freshly downloaded in another (Steam's item moved on since the host's copy: the joiner's compare then names the
    version). process: the X4 started for it (ending before that is a failure); on_wait(missing) each round.
    WorkshopError with the why."""
    began = clock()
    before = stamps(install, wanted)
    while True:
        now = stamps(install, wanted)
        missing = [item for item in missing_items(install, wanted)
                   if now.get(str(item.get('workshop')), '') in ('', before.get(str(item.get('workshop'))))]
        if not missing:
            return
        if on_wait is not None:
            on_wait(missing)
        if process is not None and process.poll() is not None:
            raise WorkshopError('X4 closed before its Workshop sync had ' + ', '.join(names(missing)))
        if clock() - began > wait_s:
            raise WorkshopError(f'X4\'s Workshop sync did not bring {", ".join(names(missing))} within '
                                f'{wait_s // 60} minutes')
        sleep(INSTALL_POLL_S)


def names(items):
    return [str(item.get('name') or item.get('workshop')) for item in items]


# ---- the child process (step 1) ----

def child_main(argv):
    """python -m lockstep.launcher.workshop <X4 folder> <id> [<id> ...]: the child process (see the module text)."""
    if len(argv) < 2:
        print(json.dumps({'result': 'error', 'why': 'usage: <X4 folder> <id> ...'}), flush=True)
        return 2
    install, ids = Path(argv[0]), argv[1:]
    if len(ids) > ITEM_MAX or not all(i.isdigit() and 0 < len(i) <= 20 for i in ids):
        print(json.dumps({'result': 'error', 'why': 'bad Workshop ids'}), flush=True)
        return 2
    dll = dll_path(install)
    if dll is None:
        print(json.dumps({'result': 'error', 'why': f'{install} has no {DLL_NAME}: not a Steam copy of X4'}), flush=True)
        return 2
    os.environ['SteamAppId'] = str(APP_ID)
    os.environ['SteamGameId'] = str(APP_ID)
    try:
        steam = SteamUGC(dll)
        steam.start()
    except (OSError, AttributeError, WorkshopError) as error:
        print(json.dumps({'result': 'error', 'why': str(error)}), flush=True)
        return 1
    try:
        done = subscribe_all(steam, [int(i) for i in ids], report=lambda row: print(json.dumps(row), flush=True))
        print(json.dumps({'result': 'ok', 'subscribed': done}), flush=True)
        return 0
    except WorkshopError as error:
        print(json.dumps({'result': 'error', 'why': str(error)}), flush=True)
        return 1
    finally:
        steam.stop()


NO_WINDOW = 0x08000000


def run_child(install, items, on_row=None, popen=subprocess.Popen, cancelled=None):
    """The child for these items (Workshop ids) of this X4 folder: on_row(dict) for each of its lines. Returns the ids
    it subscribed now; WorkshopError with the child's why."""
    src = Path(__file__).resolve().parents[2]
    command = [sys.executable, '-m', 'lockstep.launcher.workshop', str(install), *[str(i) for i in items]]
    env = dict(os.environ, PYTHONPATH=str(src) + os.pathsep + os.environ.get('PYTHONPATH', ''))
    options = {'creationflags': NO_WINDOW} if sys.platform == 'win32' else {}
    proc = popen(command, cwd=str(src), stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                 encoding='utf-8', errors='replace', env=env, **options)
    result = None
    try:
        for line in proc.stdout:
            if cancelled is not None and cancelled.is_set():
                proc.kill()
                raise WorkshopError('cancelled')
            try:
                row = json.loads(line)
            except ValueError:
                continue
            if not isinstance(row, dict):
                continue
            if 'result' in row:
                result = row
            elif on_row is not None:
                on_row(row)
        proc.wait()
    finally:
        if proc.poll() is None:
            proc.kill()
    if not result:
        raise WorkshopError('the Steam step ended without an answer')
    if result.get('result') != 'ok':
        raise WorkshopError(str(result.get('why') or 'Steam refused'))
    return [str(i) for i in result.get('subscribed') or []]


if __name__ == '__main__':
    sys.exit(child_main(sys.argv[1:]))
