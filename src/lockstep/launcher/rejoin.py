"""The restart after a desync, the resync (0.26.3; docs/NETPLAY.md "Restart after a desync").

MANUAL by default (9 Dec, the owner's choice: restarts happen only when the host presses a button): when a netplay game
goes out of sync nothing restarts by itself; the game goes on, every player is told at once (the probe's
mp_menu.oos_watch) and the host's page says so; the host presses Resync when ready (the session page, Escape,
Multiplayer session): the game is saved, the session ends for everyone, the host's launcher continues that save as a new
game by itself and every other launcher joins it again by itself, and a few minutes later everyone plays the same game
again, in sync, where they were (the continue gives every player its ship, place, inventory and mission back). The
automatic restart of 0.26.4 (at the split, no click) is opt-in: X4MP_AUTO_RESTART=1 on the host's PC (auto_mode).
In every mode (the master's relay, direct, LAN).

- The host's launcher (Watch, role 'host'): the host's Resync on the session page (RESYNC; never refused, no loop guard),
  or, with the automatic mode on, the game's first desync (its client's sync view: SYNCVIEW_OUT; its own relay: DESYNC)
  when allowed (allowed(): not within RECENT_S of this launcher's previous automatic restart, at most MAX_RESTARTS in
  WINDOW_S). A press waits for a desync save made after it (the probe asks one at the press: the game continues from
  where the players are, not from the split), it tells
  the relay '1' (every page: "Resync: the game is saved and restarted for everyone, about 4 minutes."), waits for its
  own desync save (the probe asks it at the first desync and at the press, every client at one tick; X4 refusing it during a call or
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
- Automatic mode, a restart nobody pressed: no desync save within SAVE_FALLBACK_S (9 Dec: X4 refused it for 133 s while a story's comm video played line after line):
  the newest other save of this game's run (a periodic, milestone or person's save: fallback_save) is continued instead,
  the play since it lost; the page says so. After the host's press it is never taken by itself.
- The host's Cancel, a save not made within SAVE_WAIT_S and no earlier save, a relay that cannot be told (the master's relay before this
  release): the relay hears '0' (or nothing) and the game goes on as before, out of sync, the desync save kept.
- Whenever the game goes on out of sync (no restart: refused by allowed(), failed or cancelled), the host's page says so
  for as long as the session runs and what to do (advice(): Resync, or stop and continue a save; after a split soon
  after a restart or a third in 30 minutes, the newest save of the game from before a split, savedgames.in_sync_save,
  since a desync save of that line would split again), and every client's probe tells its player the same in its chat,
  again every few minutes (mp_menu.oos_watch). 9 Dec: a game continued after a desync split 6 s in, the rule of the
  time (no automatic restart in a game's first 2 minutes, counted from its lobby's start) kept it from restarting, and
  both players played on in games that differed with nothing on their screens. The loop guard now counts restarts, not
  the game's age: a fresh game that splits at once is restarted, a restarted one that splits again soon is not.
"""
import os
from pathlib import Path
import re
import time

RECENT_S = 600         # no automatic restart within this long of this launcher's previous one (a restart takes about
                       # 4 minutes: a game that splits again within some 6 minutes of coming back is a loop)
WINDOW_S = 1800        # at most MAX_RESTARTS automatic restarts in this many seconds (this launcher, every round)
MAX_RESTARTS = 2
SAVE_WAIT_S = 180      # the host's desync save (X4 refuses it during a call: the probe retries it every 20 steps)
SAVE_FALLBACK_S = 60   # no desync save by then (a call or cutscene that never paused): the newest earlier save of this
                       # game restarts it instead (fallback_save), if it has one; else the wait goes on to SAVE_WAIT_S
END_WAIT_S = 40        # after '2': the host's client ends at once; its relay ends when every client left (30 s at most)
JOIN_SAVE_WAIT_S = 30  # a joiner's own desync save still being collected when its session ends
START_AFTER_S = 90     # the continued game starts without a missing player this long after its lobby opened
REJOIN_WAIT_S = 480    # a joiner looks for the continued game this long (the host prepares it, its X4 restarts: 9 Dec
                       # about 3 minutes from the joiner's round to the host's registration; a busy save takes longer).
                       # Its upload is waited for after that, on its own clock (netjoin.UPLOAD_WAIT_S)
LOAD_WAIT_S = 20       # the continued LAN game loads this long after every player is back (a first game: 30 s). A
                       # joiner is 'ready' once its X4 process is up, its page some 10-20 s later: with 10 s (rj2a) its
                       # config was written before the page (the player sees X4's own menu until the load)
SWITCH = 'X4MP_AUTO_RESTART'          # '1': the automatic restart at a split (opt-in); else MANUAL: the host's Resync only
RIG_SWITCH = 'X4LS_AUTO_RESTART'      # the same for test rigs (laptop_run passes X4LS_ only)
RECENT_SWITCH = 'X4LS_RESTART_RECENT_S'  # test rigs: another RECENT_S (laptop_run passes X4LS_ only)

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
    'saving': 'Resync: the game is saved and restarted for everyone, about 4 minutes. Saving...',
    'ending': 'Out of sync. The game is saved: it restarts for everyone now, X4 closes and comes back by itself.',
    'cancelled': 'The restart was cancelled: the game goes on out of sync.',
    'fallback': 'Out of sync. X4 could not save the game (a call or cutscene kept playing): it restarts for everyone from '
                'the last save ({label}, step {tick}) instead; play since then is lost.',
    'offer': "Resync: X4 has not saved the game yet (a call or cutscene keeps playing; it is tried again every second). "
             "Wait, or press 'Restart from that save' to restart from the last save ({label}, step {tick}) instead: play "
             "since then is lost.",
    'offer_news': "The resync waits for X4's save. You may restart from the last save instead ({label}, step {tick}; play "
                  "since then is lost): type /resync earlier, or Escape, Multiplayer session, Restart from that save.",
    'restarting': 'Restarting after the desync: X4 comes back into the game by itself.',
    'back': 'Back in sync.',
}
WHY = {'manual': 'it restarts only when the host presses Resync', 'recent': 'it split again soon after the last restart',
       'often': 'the game was restarted twice in 30 minutes already', 'master': "the server's relay cannot restart games yet",
       'save': 'the game was not saved in time', 'relay': 'the relay was not told',
       'dropin': 'a game with drop-in slots is not restarted yet', 'cancel': 'the host cancelled it'}


def auto_mode(environ=None):
    """True when the host's launcher restarts a game at its split by itself (X4MP_AUTO_RESTART=1, or X4LS_AUTO_RESTART=1
    for rigs): the 0.26.4 behaviour, opt-in. Off (the default): MANUAL, the host's Resync only."""
    environ = os.environ if environ is None else environ
    return any(str(environ.get(name, '')).strip() == '1' for name in (SWITCH, RIG_SWITCH))


def allowed(now, session_start, manual=False, environ=None, history=None):
    """(True, '') when this desync may restart the game; else (False, why: WHY's key). The host's Resync (manual) always may;
    without the automatic mode (auto_mode) nothing else does ('manual').
    The loop guard counts this launcher's restarts (HISTORY, across its rounds), not the game's age (session_start is
    kept for the callers): a game that splits at once is restarted, one that splits again within RECENT_S of its
    restart is not (its desync save would split again: advice() names an older save)."""
    environ = os.environ if environ is None else environ
    history = HISTORY if history is None else history
    if manual:
        return True, ''
    if not auto_mode(environ):
        return False, 'manual'
    try:
        recent = float(environ.get(RECENT_SWITCH) or RECENT_S)
    except ValueError:
        recent = RECENT_S
    if history and now - max(history) < recent:
        return False, 'recent'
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


def fallback_save(run_dir, upto=None):
    """The newest save of this run that is not a desync save (periodic, milestone, a person's), or None: what the restart
    continues when the desync save cannot be made (SAVE_FALLBACK_S). upto: desync saves up to that tick count too (the
    split's save, made before the host's press: the offer to the host)."""
    from . import savedgames
    found = []
    folder = Path(run_dir) / 'saves'
    for sidecar in folder.glob('*/*.json') if folder.is_dir() else ():
        found_desync = DESYNC_SAVE.search(sidecar.name)
        if found_desync and (upto is None or int(found_desync.group(1)) > upto):
            continue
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
        self.saved = None        # host: the desync save (savedgames entry), or the fallback save
        self.fallback = None     # host: the fallback save looked for (an entry, or False: none)
        self.offer = None        # host, after a press: the earlier save offered to the host (an entry, or False: none)
        self.seen_word = None    # the relay's word as this PC's client saw it (RESYNC_WORD)
        self.seen_where = None   # join: where the continued game is (RESYNC_END_SEEN)
        self.ended = False       # this PC's client ended its session for the restart
        self.relay_over = False
        self.advised = False     # host: the page's advice named the saves (advice(), once the desync save is here)
        self.before = None       # host: the newest desync save's tick when this restart began (-1: none); only a newer one is its save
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
                self.before = None   # a desync save from before the press (the split's) is not this restart's
                self.offer = None
        elif self.phase == 'saving':
            self.log('rejoin: the host cancelled the restart')
            self.cancel = True

    def take_offer(self):
        """The host's 'Restart from that save' (RESYNC|offer): the restart continues the offered earlier save."""
        if self.role != 'host' or self.phase != 'saving' or not self.offer or self.fallback:
            return False
        self.fallback = self.offer
        self.mark('fallback')
        self.log(f"rejoin: the host chose the earlier save {self.offer['save'].name} (tick {self.offer['tick']}): the "
                 f"restart continues it")
        self.show('saving', TEXT['fallback'].format(label=self.offer['label'], tick=self.offer['tick']), True)
        return True

    # ---- the steps ----
    def mark(self, what):
        self.times.setdefault(what, self.clock())

    def show(self, phase, text, running=False, **extra):
        if self.show_cb is not None:
            try:
                self.show_cb({'phase': phase, 'text': text, 'running': bool(running), **extra})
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

    def advice(self, why):
        """The host's page line while the game goes on out of sync without a restart: what happened and what to do. A
        split refused for coming soon after a restart or the third in 30 minutes is a game that splits again from its desync
        save: the newest save of the game from before a split (savedgames.in_sync_save) is the one to continue."""
        step = f' since step {self.desync}' if self.desync is not None else ''
        saved = desync_save(self.run_dir)
        if why == 'manual':
            text = (f"Out of sync{step}: the players' games differ and will not come back together. Nothing restarts by "
                    f"itself: press Resync when you are ready. The game is then saved and restarted for everyone, about "
                    f"4 minutes (X4 closes and comes back by itself, everyone where they are).")
            if HISTORY and self.clock() - max(HISTORY) < RECENT_S and saved is not None:
                older = None
                try:
                    from . import savedgames
                    older = savedgames.in_sync_save(self.run_dir.parent, saved['game'])
                except Exception as error:   # noqa: BLE001 - the advice without the save's name
                    self.log(f'rejoin: no older save found: {type(error).__name__}: {error}')
                if older:
                    text += (f" It split again soon after the last restart: if it splits again, stop and Continue "
                             f"'{older['label']}' (step {older['tick']}), the newest save from before the split.")
            return text
        head = f"Out of sync{step}: the players' games differ and stay apart. No restart ({WHY.get(why, why)})."
        if why in ('recent', 'often'):
            older = None
            if saved is not None:
                try:
                    from . import savedgames
                    older = savedgames.in_sync_save(self.run_dir.parent, saved['game'])
                except Exception as error:   # noqa: BLE001 - the advice without the save's name
                    self.log(f'rejoin: no older save found: {type(error).__name__}: {error}')
            what = (f"Continue '{older['label']}' (step {older['tick']}), the newest save from before the split"
                    if older else 'Continue a save from before the first split')
            return f'{head} Stop the game and host it again: {what}. Its desync save would split again.'
        name = saved['save'].name.split('.')[0] if saved is not None else 'its desync save'
        return f'{head} Press Resync, or stop the game and host it again with Continue from {name}.'

    def advise(self, phase, why):
        text = self.advice(why)
        self.log(f'rejoin: told the page: {text}')
        self.show(phase, text)

    def give_up(self, why):
        self.phase = 'failed'
        self.why = why
        self.told('0')
        self.log(f'rejoin: no restart ({WHY.get(why, why)}): the game goes on out of sync, the desync save is kept')
        self.advise('failed', why)
        self.advised = desync_save(self.run_dir) is not None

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
                self.advise('flagged', why)
                self.advised = desync_save(self.run_dir) is not None
                return
            if not self.told('1'):
                self.phase, self.why = 'off', 'relay' if self.tell is not None else 'master'
                self.log(f'rejoin: out of sync: no restart ({WHY[self.why]})')
                self.advise('flagged', self.why)
                self.advised = desync_save(self.run_dir) is not None
                return
            self.phase, self.since, self.cancel = 'saving', now, False
            if self.before is None:
                newest = desync_save(self.run_dir)
                self.before = newest['tick'] if newest is not None else -1
            self.mark('saving')
            self.log(f'rejoin: out of sync at step {self.desync}: the game is saved and restarted for everyone')
            self.show('saving', TEXT['saving'], True)
        if self.phase in ('off', 'failed', 'cancelled') and not self.advised and desync_save(self.run_dir) is not None:
            self.advised = True   # the desync save came after the line: the line again, with the saves named
            self.advise({'off': 'flagged'}.get(self.phase, self.phase), self.why)
        if self.phase == 'saving':
            if self.cancel:
                self.phase = 'cancelled'
                self.told('0')
                self.why = 'cancel'
                self.advise('cancelled', 'cancel')
                self.advised = desync_save(self.run_dir) is not None
                return
            self.saved = desync_save(self.run_dir)
            if self.saved is not None and self.before is not None and self.saved['tick'] <= self.before:
                self.saved = None   # the split's save (or an older restart's): the press waits for its own
            if self.saved is None and self.fallback is None and not self.manual and now - self.since > SAVE_FALLBACK_S:
                self.fallback = fallback_save(self.run_dir) or False
                if self.fallback:
                    self.mark('fallback')
                    self.log(f"rejoin: no desync save after {SAVE_FALLBACK_S} s (X4 refused it): the restart continues the "
                             f"newest earlier save {self.fallback['save'].name} (tick {self.fallback['tick']}) instead")
                    self.show('saving', TEXT['fallback'].format(label=self.fallback['label'], tick=self.fallback['tick']), True)
            if self.saved is None and self.manual and self.offer is None and now - self.since > SAVE_FALLBACK_S:
                # after the host's press no earlier save is taken by itself: it is offered to the host
                self.offer = fallback_save(self.run_dir, upto=self.before) or False
                if self.offer:
                    self.log(f"rejoin: no desync save after {SAVE_FALLBACK_S} s (X4 refused it): the host may restart from "
                             f"the earlier save {self.offer['save'].name} (tick {self.offer['tick']}) instead")
                    words = {'label': self.offer['label'], 'tick': self.offer['tick']}
                    self.show('saving', TEXT['offer'].format(**words), True, offer=dict(words),
                              news=TEXT['offer_news'].format(**words))
            if self.saved is None and self.fallback:
                self.saved = self.fallback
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


# ---- x4ls play: the resync of a game whose every player is on this PC (a test or a hand-test launch) ----
# 10 Dec, after a hand-test desync: no Resync button could be found. Such a game has no lobby launcher behind it:
# the host's request (the chat's /resync: the probe's X4LAN_RESYNC_UI, a '[X4LAN] LOBBY REQUEST RESYNC' row in its X4 log)
# reached nobody. x4ls play now plays the host's launcher itself (play_watch): the same Watch, its word to its own relay
# through the control file, its session's end; then x4ls play continues the save (milestone.prepare) and plays the
# continued game with the same settings (play_round). X4 closes and comes back, as in the installed app (the no-restart
# design is another piece of work). The probe names /resync in its notice when the config says so
# (native_gate_play_resync, written by session.run for such a game).
PLAY_REQUEST = re.compile(r'\[X4LAN\] LOBBY REQUEST (RESYNC(?:\|cancel|\|offer)?)\s*$')
PLAY_SWITCH = 'X4LS_PLAY_RESYNC'   # '0': x4ls play leaves the host's request alone (the probe then says no resync is offered)


def play_resync_on(environ=None):
    environ = os.environ if environ is None else environ
    return str(environ.get(PLAY_SWITCH, '1')).strip() != '0'


def play_watch(run_dir, control, session_start, log=print, clock=time.time):
    """The host's Watch of an x4ls play game: its relay is this PC's (control: the relay's --control-file)."""
    def tell(word):
        with open(control, 'a', encoding='ascii') as f:
            print(f'resync {word}', file=f)
        log(f"rejoin: told this PC's relay '{word[:1]}'")
        return True
    return Watch('host', run_dir, session_start, log, tell=tell, own_relay=True, clock=clock)


def play_hook(watch, host=None, then=None):
    """monitor_play's client hook for play_watch: every client's lines to the Watch, the host client's requests (Resync,
    Cancel, the earlier save) to it as the lobby launcher's dispatch does (host None: any client's, all on this PC; the
    probe lets only the host's slot ask); then: the hook before it."""
    def hook(k, line):
        try:
            watch.client_line(k, line)
            if (host is None or k == host) and 'LOBBY REQUEST RESYNC' in line:
                found = PLAY_REQUEST.search(line)
                if found and found.group(1) == 'RESYNC|offer':
                    watch.take_offer()
                elif found:
                    watch.request(found.group(1) == 'RESYNC')
        finally:
            if then is not None:
                then(k, line)
    return hook


def play_relay_hook(watch, then=None):
    """monitor_play's relay hook for play_watch: the relay's DESYNC and RESYNC_END rows to the Watch; then: the hook before it."""
    def hook(line):
        try:
            watch.relay_line(line)
        finally:
            if then is not None:
                then(line)
    return hook


def play_continue(result, gate_dll, log=print, prepare=None):
    """The continued game of a resynced x4ls play round (its result's 'rejoin' names the save): a new session folder
    beside the save's run (RUN/resync-t<T>), made by the continue (milestone.prepare). Returns (overlay, snapshot)."""
    r = (result or {}).get('rejoin') if isinstance(result, dict) else None
    if not isinstance(r, dict) or not r.get('save'):
        return None
    from . import milestone
    save = Path(r['save'])
    out = Path(result.get('run_dir') or save.parent) / f"resync-t{r.get('tick')}"
    log(f'resync: continuing {save.name} (step {r.get("tick")}) in {out}')
    made = (prepare or milestone.prepare)(milestone.ContinueOptions(milestone=save, gate_dll=Path(gate_dll), out=out), log=log)
    return Path(made['overlay']), Path(made['save'])
