"""The restart after a desync (0.26.3; docs/NETPLAY.md "Restart after a desync").

When a netplay game goes out of sync, the game is saved, the session ends for everyone, the host's launcher continues
that save as a new game by itself and every other launcher joins it again by itself: nobody clicks anything, and a few
minutes later everyone plays the same game again, in sync, where they were (the continue gives every player its ship,
place, inventory and mission back). On by default, in every mode (the master's relay, direct, LAN).

- The host's launcher (Watch, role 'host'): at the game's first desync (its client's sync view: SYNCVIEW_OUT; its own
  relay: DESYNC) or the host's Resync on the session page (RESYNC), when allowed (allowed(): not with X4MP_AUTO_RESTART=0,
  not in the first FIRST_S of a session, at most MAX_RESTARTS in WINDOW_S; the host's Resync is never refused), it tells
  the relay '1' (every page: "Out of sync. The game is saved and restarted for everyone, about 3 minutes."), waits for its
  own desync save (the probe asked it at the first desync, every client at one tick; X4 refusing it during a call or
  cutscene is retried there; the launcher watches the collected file, never a row), then tells the relay '2:<where>'
  (where_word: the continued game's code, the host's lobby port and addresses). Every client then ends its session
  (cause resync) and its launcher closes X4. The host's launcher waits for its relay to end (every client left), and its
  next round (next_round) continues the save: CONTINUE of desync-t<T>, the same mode, name, port, invite token and player,
  started by itself once every player of the old session is back or START_AFTER_S after the lobby opened (the missing
  ones parked).
- Every other launcher (role 'join'): its client's RESYNC_END_SEEN row says where; it closes X4 once its own desync save
  is collected (at most JOIN_SAVE_WAIT_S), and its next round joins again: a LAN game by its invite (the same token), a
  master game by the host's address (direct: its lobby answers with the code) or the code (the master keeps it for the
  continued game), waiting for the host's lobby to open.
- The host's Cancel, a save not made within SAVE_WAIT_S, a relay that cannot be told (the master's relay before this
  release): the relay hears '0' (or nothing) and the game goes on as before, out of sync, the desync save kept.
"""
import os
from pathlib import Path
import re
import time

FIRST_S = 120          # no automatic restart in a session's first two minutes (a session that desyncs at once loops)
WINDOW_S = 1800        # at most MAX_RESTARTS automatic restarts in this many seconds (this launcher, every round)
MAX_RESTARTS = 2
SAVE_WAIT_S = 180      # the host's desync save (X4 refuses it during a call: the probe retries about 2 minutes)
END_WAIT_S = 40        # after '2': the host's client ends at once; its relay ends when every client left (30 s at most)
JOIN_SAVE_WAIT_S = 30  # a joiner's own desync save still being collected when its session ends
START_AFTER_S = 90     # the continued game starts without a missing player this long after its lobby opened
REJOIN_WAIT_S = 300    # a joiner looks for the continued game this long (the host prepares it, its X4 restarts)
LOAD_WAIT_S = 20       # the continued LAN game loads this long after every player is back (a first game: 30 s). A
                       # joiner is 'ready' once its X4 process is up, its page some 10-20 s later: with 10 s (rj2a) its
                       # config was written before the page (the player sees X4's own menu until the load)
SWITCH = 'X4MP_AUTO_RESTART'          # '0': no automatic restart (the host's Resync still restarts)
FIRST_SWITCH = 'X4LS_RESTART_FIRST_S'  # test rigs: another first-minutes guard (laptop_run passes X4LS_ only)

SYNCVIEW_OUT = re.compile(r'SYNCVIEW_OUT first=(\d+)')
RELAY_DESYNC = re.compile(r'NATIVE_GATE DESYNC tick=(\d+) .*?first=(\d+)')
WORD = re.compile(r'RESYNC_WORD slot=(\d+) word=(\S+)')
END_SEEN = re.compile(r'RESYNC_END_SEEN slot=(\d+) where=(\S+)')
ENDED = re.compile(r'SESSION_ENDED slot=\S+ cause=resync ')
RELAY_END = re.compile(r'NATIVE_GATE RESYNC_END ')
DESYNC_SAVE = re.compile(r'desync-t(\d+)\.json$')

HISTORY = []   # time.time() of each restart this launcher made, across its rounds (allowed())
ROUNDS = [0]   # the restarts this launcher's rounds went through (the session summary's restarts; netlobby.run)

TEXT = {
    'saving': 'Out of sync. The game is saved and restarted for everyone, about 3 minutes. Saving...',
    'ending': 'Out of sync. The game is saved: it restarts for everyone now, X4 closes and comes back by itself.',
    'cancelled': 'The restart was cancelled: the game goes on out of sync.',
    'restarting': 'Restarting after the desync: X4 comes back into the game by itself.',
    'back': 'Back in sync.',
}
WHY = {'off': 'automatic restarts are off on the host', 'first': 'in the first 2 minutes of a game',
       'often': 'the game was restarted twice in 30 minutes already', 'master': "the server's relay cannot restart games yet",
       'save': 'the game was not saved in time', 'relay': 'the relay was not told',
       'dropin': 'a game with drop-in slots is not restarted yet'}


def allowed(now, session_start, manual=False, environ=None, history=None):
    """(True, '') when this desync may restart the game; else (False, why: WHY's key). The host's Resync (manual) always may."""
    environ = os.environ if environ is None else environ
    history = HISTORY if history is None else history
    if manual:
        return True, ''
    if str(environ.get(SWITCH, '1')).strip() == '0':
        return False, 'off'
    try:
        first = float(environ.get(FIRST_SWITCH) or FIRST_S)
    except ValueError:
        first = FIRST_S
    if session_start and now - session_start < first:
        return False, 'first'
    if sum(1 for t in history if now - t < WINDOW_S) >= MAX_RESTARTS:
        return False, 'often'
    return True, ''


def slot_key(slot):
    """The slot key of a player without a chat name in the round after a restart (savedgames.name_key's form): the host
    registers it for each nameless slot of the save, the joiner sends it for its old slot, so 3..8 players without names
    get their own slots back too."""
    from . import savedgames
    return savedgames.name_key(f'rejoin-slot-{int(slot)}')


# ---- where the continued game is (the relay's word '2:<where>': hex only, the sync view's characters) ----
IPV4 = re.compile(r'(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})')


def where_word(code='', port=0, addresses=()):
    """'2:<code>:<port>:<addresses>': the code's ASCII in hex, the host's lobby (TCP) port in hex, its first three IPv4
    addresses in hex (8 digits each, ','), '-' for none."""
    code_hex = str(code or '').encode('ascii', 'ignore').hex()[:32] or '-'
    port_hex = f'{int(port):x}' if port and 0 < int(port) < 65536 else '-'
    ips = []
    for address in addresses or ():
        found = IPV4.fullmatch(str(address))
        if found and all(int(part) < 256 for part in found.groups()) and not str(address).startswith('127.'):
            ips.append(''.join(f'{int(part):02x}' for part in found.groups()))
    # at most 3 addresses: with 8 players' digests, round trips and waits the NGSYNC stays within the gate's 400 characters
    return f'2:{code_hex}:{port_hex}:{",".join(ips[:3]) or "-"}'


def parse_where(text):
    """where_word's fields (without its '2:'): {'code', 'port', 'addresses'}; missing parts empty."""
    parts = (str(text or '').split(':') + ['-', '-', '-'])[:3]
    out = {'code': '', 'port': 0, 'addresses': []}
    if re.fullmatch(r'(?:[0-9a-f]{2}){1,16}', parts[0]):
        code = bytes.fromhex(parts[0]).decode('ascii', 'replace')
        if re.fullmatch(r'[A-Za-z0-9-]{1,16}', code):
            out['code'] = code
    if re.fullmatch(r'[0-9a-f]{1,4}', parts[1]):
        port = int(parts[1], 16)
        out['port'] = port if 0 < port < 65536 else 0
    for item in parts[2].split(','):
        if re.fullmatch(r'[0-9a-f]{8}', item):
            out['addresses'].append('.'.join(str(int(item[i:i + 2], 16)) for i in range(0, 8, 2)))
    return out


def desync_save(run_dir):
    """The newest desync save this PC collected in this run (savedgames.entry of RUN/saves/player/desync-t<T>.json, its
    file gzipped and checked), or None."""
    from . import savedgames
    folder = Path(run_dir) / 'saves' / 'player'
    found = []
    for sidecar in folder.glob('desync-t*.json') if folder.is_dir() else ():
        e = savedgames.entry(sidecar)
        if e is not None and str(e['save']).endswith('.gz'):
            found.append(e)
    return max(found, key=lambda e: e['tick']) if found else None


class Watch:
    """One session's restart after a desync on this PC (the module text). role 'host' decides and tells the relay
    (tell(word) -> True when told); 'join' follows. show(phase, text, running) puts the phase on the page (the lobby
    state's resync). monitor_play feeds it every client and relay line, polls it, and ends the session when over()."""

    def __init__(self, role, run_dir, session_start, log=print, tell=None, where=None, show=None, own_relay=False,
                 clock=time.time, off=None):
        self.role = role
        self.run_dir = Path(run_dir)
        self.session_start = session_start
        self.log = log
        self.tell = tell
        self.where = where   # host: a function -> where_word's text (the continued game's code and addresses)
        self.show_cb = show
        self.own_relay = own_relay   # direct, LAN: this PC's relay ends the old session (its RESYNC_END row)
        self.off = off               # never restarted (WHY's key): a game with drop-in slots
        self.clock = clock
        self.phase = 'play'
        self.desync = None       # the first differing step seen
        self.manual = False      # the host's Resync
        self.cancel = False      # the host's Cancel
        self.why = ''
        self.since = None
        self.saved = None        # host: the desync save (savedgames entry)
        self.seen_word = None    # the relay's word as this PC's client saw it (RESYNC_WORD)
        self.seen_where = None   # join: where the continued game is (RESYNC_END_SEEN)
        self.ended = False       # this PC's client ended its session for the restart
        self.relay_over = False
        self.times = {}          # phase -> clock: the restart's parts for the report

    # ---- input ----
    def client_line(self, k, line):
        if 'SYNCVIEW_OUT' in line:
            found = SYNCVIEW_OUT.search(line)
            if found and self.desync is None:
                self.desync = int(found.group(1))
                self.mark('desync')
        if 'RESYNC_' not in line and 'SESSION_ENDED' not in line:
            return
        found = WORD.search(line)
        if found:
            self.seen_word = None if found.group(2) == '-' else found.group(2)
            if self.role == 'join':
                if self.seen_word == '1':
                    self.mark('saving')
                    self.show('saving', TEXT['saving'], True)
                elif self.seen_word is None and self.phase == 'play' and 'saving' in self.times:
                    self.show('cancelled', TEXT['cancelled'])
        found = END_SEEN.search(line)
        if found:
            self.seen_where = parse_where(found.group(2))
            self.ended = True
            self.mark('ended')
        if ENDED.search(line):
            self.ended = True
            self.mark('ended')

    def relay_line(self, line):
        found = RELAY_DESYNC.match(line)
        if found and self.desync is None:
            self.desync = int(found.group(2))
            self.mark('desync')
        if RELAY_END.match(line):
            self.relay_over = True
            self.mark('relay_end')

    def request(self, on):
        """The host's Resync (on) or Cancel (not on)."""
        if self.role != 'host':
            return
        if on:
            if self.phase in ('play', 'off', 'failed', 'cancelled'):
                self.log('rejoin: the host pressed Resync: the game is saved and restarted for everyone')
                self.manual = True
                self.phase = 'play'
        elif self.phase == 'saving':
            self.log('rejoin: the host cancelled the restart')
            self.cancel = True

    # ---- the steps ----
    def mark(self, what):
        self.times.setdefault(what, self.clock())

    def show(self, phase, text, running=False):
        if self.show_cb is not None:
            try:
                self.show_cb({'phase': phase, 'text': text, 'running': bool(running)})
            except Exception as error:   # noqa: BLE001 - the page's line is never worth the restart
                self.log(f'rejoin: the page was not told: {type(error).__name__}: {error}')

    def told(self, word):
        if self.tell is None:
            return False
        try:
            return bool(self.tell(word))
        except Exception as error:   # noqa: BLE001 - a relay that cannot be told: no restart
            self.log(f'rejoin: the relay was not told {word[:1]}: {type(error).__name__}: {error}')
            return False

    def give_up(self, why):
        self.phase = 'failed'
        self.why = why
        self.told('0')
        self.log(f'rejoin: no restart ({WHY.get(why, why)}): the game goes on out of sync, the desync save is kept')
        self.show('failed', f'Out of sync. The game was not restarted: {WHY.get(why, why)}. It goes on; the desync save is kept.')

    def poll(self, keeper=None):
        now = self.clock()
        if self.role == 'join':
            if self.ended and self.phase == 'play':
                self.phase, self.since = 'ending', now
                self.log('rejoin: the session ended for the restart after the desync: X4 closes, then this PC joins the '
                         'continued game by itself')
                self.show('restarting', TEXT['ending'], True)
            if self.phase == 'ending':
                pending = bool(keeper is not None and (keeper.milestone_pending or keeper.zipping()))
                if not pending or now - self.since > JOIN_SAVE_WAIT_S:
                    self.phase = 'over'
            return
        if self.phase == 'play' and (self.desync is not None or self.manual):
            ok, why = (False, self.off) if self.off else allowed(now, self.session_start, manual=self.manual)
            if not ok:
                self.phase, self.why = 'off', why
                self.log(f'rejoin: out of sync at step {self.desync}: no automatic restart ({WHY[why]}); the host can press Resync')
                self.show('flagged', f'Out of sync. No automatic restart ({WHY[why]}): the host can press Resync.')
                return
            if not self.told('1'):
                self.phase, self.why = 'off', 'relay' if self.tell is not None else 'master'
                self.log(f'rejoin: out of sync: no restart ({WHY[self.why]})')
                self.show('flagged', f'Out of sync. No automatic restart ({WHY[self.why]}).')
                return
            self.phase, self.since, self.cancel = 'saving', now, False
            self.mark('saving')
            self.log(f'rejoin: out of sync at step {self.desync}: the game is saved and restarted for everyone')
            self.show('saving', TEXT['saving'], True)
        if self.phase == 'saving':
            if self.cancel:
                self.phase = 'cancelled'
                self.told('0')
                self.show('cancelled', TEXT['cancelled'])
                return
            self.saved = desync_save(self.run_dir)
            if self.saved is None:
                if now - self.since > SAVE_WAIT_S:
                    self.give_up('save')
                return
            word = self.where() if callable(self.where) else where_word()
            if not self.told(word):
                self.give_up('relay')
                return
            self.phase, self.since = 'ending', now
            self.mark('told_end')
            self.log(f"rejoin: saved as {self.saved['save'].name} (save {self.saved['id']}, tick {self.saved['tick']}): "
                     f'every client ends its session now, then this PC continues it')
            self.show('restarting', TEXT['ending'], True)
        if self.phase == 'ending':
            client_done = self.ended or now - self.since > 20
            relay_done = self.relay_over or not self.own_relay or now - self.since > END_WAIT_S
            if client_done and relay_done:
                self.phase = 'over'
                HISTORY.append(now)

    def over(self):
        return self.phase == 'over'

    def result(self):
        """What the next round needs (next_round) and the report's parts."""
        start = self.times.get('desync') or self.times.get('saving')
        parts = {k: round(v - start, 1) for k, v in sorted(self.times.items(), key=lambda kv: kv[1])} if start else {}
        out = {'role': self.role, 'desync': self.desync, 'manual': self.manual, 'parts_s': parts,
               'restarts': len(HISTORY), 'ended_at': self.clock()}
        if self.saved is not None:
            out.update(save_id=self.saved['id'], save=str(self.saved['save']), tick=self.saved['tick'])
        if self.seen_where is not None:
            out['where'] = self.seen_where
        return out


# ---- the next round (netlobby.run) ----
def next_round(result, info):
    """The first request of the lobby round after a restart, or None: the host continues its desync save, a joiner joins
    again. result: the round's (its 'rejoin' from Watch.result); info: the job's session_info['rejoin']."""
    r = (result or {}).get('rejoin') if isinstance(result, dict) else None
    if not isinstance(r, dict) or not isinstance(info, dict):
        return None
    if r.get('role') == 'host':
        if not r.get('save_id'):
            return None
        from . import netplay
        name = netplay.clean_name(info.get('name') or '')
        slot = int(info.get('slot') or 1)
        return f"CONTINUE|{1 if info.get('public') else 0}|{r['save_id']}|{name}|slot={slot}"
    where = r.get('where') or {}
    return join_text(info, where)


def join_text(info, where):
    """The JOINCODE text a joiner joins the continued game with: a LAN game's invite (the host keeps its token), a
    master game's host address in direct mode (its lobby answers with the game's code), else the code."""
    from . import lobby
    mode = info.get('mode')
    port = int(where.get('port') or info.get('tcp_port') or 0)
    addresses = [a for a in [info.get('address'), *(where.get('addresses') or ())] if a]
    addresses = list(dict.fromkeys(addresses))
    if mode == 'lan' and info.get('token') and addresses and port:
        return 'JOINCODE|' + lobby.invite(addresses[0], port - 1, info['token'])
    code = where.get('code') or info.get('code') or ''
    if mode == 'direct' and addresses and port:
        return 'JOINCODE|' + ','.join(f'{a}:{port}' for a in addresses[:4])
    if code:
        return 'JOINCODE|' + code
    if addresses and port:
        return 'JOINCODE|' + ','.join(f'{a}:{port}' for a in addresses[:4])
    return None
