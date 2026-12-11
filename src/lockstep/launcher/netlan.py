"""The host's TCP lobby of a netplay game (the relay's port + 1, every interface) and the joiner's side of it.

One JSON line comes in on each connection (lobby.send / lobby.Lines, as x4ls lobby's admissions always had):
- a join of a game hosted without a master server: {'join': 1, 'release': R, 'kit': K or None, 'token': T or None}.
  A public game takes anyone of the same release; a private one only with the invite code's token. The answer
  names the slot, the relay token and the session files the host's file service offers (TCP, the relay's port);
  the joiner says {'ready': true} once it has built its overlay (since 9 Dec: and its X4 shows the page, 'page': true).
  The start goes to every player on the connection. Before it (9 Dec, slot select) a joiner may say {'take': K}: it
  moves to that free slot (first come), the answer {'moved': K} or {'slot_refused': why}; the 'here' lines carry
  every player's chat name (the hello's name) and slot_info (whose player each slot was) with slot_choice true.
- a check-in of a master game's player in direct mode: {'checkin': GAME_ID, 'slot': K}, once, before the load. The
  address the host sees it from (public, LAN, VLAN or VPN) is what the relay allows (docs/NETPLAY.md "VLANs": who may
  send to a relay is learned, never claimed).
- an older launcher's join (x4ls lobby before netplay): {'token': T, 'kit': K}: a LAN game of the same playtest kit;
  it is ready at once and its start message has the fields it knows.
A join of a game the master holds is refused with the game's code, so the joiner can take the code path instead.
"""
from dataclasses import dataclass
import hmac
from pathlib import Path
import select
import socket
import time

from . import game, lobby, session

HELLO_WAIT_S = 10          # a connection that says nothing for this long is closed
CONNECT_TIMEOUT_S = 1.5    # each LAN candidate gets this long (NETPLAY.md "Same site, other VLAN")
BACKLOG = 16


class AllowList:
    """The relay's allowed sources: the addresses the host's lobby took connections from, in a set (the session file
    service reads it live) and in a file the relay reads again whenever it changes (--allow-file)."""

    def __init__(self, path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        self.addresses = {'127.0.0.1'}   # this PC's own game sends from the loopback address
        self.path.write_text('127.0.0.1\n', encoding='ascii')

    def add(self, address):
        if not session.IPV4.fullmatch(address) or address in self.addresses:
            return False
        self.addresses.add(address)
        with self.path.open('a', encoding='ascii') as out:
            out.write(address + '\n')
        return True


@dataclass
class Player:
    lines: object          # lobby.Lines of the joiner's connection
    ip: str                # the source address the host saw (the relay allows it)
    local: str             # this PC's address the joiner reached (the relay host for that joiner)
    ready: bool
    legacy: bool           # an older launcher: no ready message, the start in the fields it knows
    step: dict | None = None   # the joiner's step ({'step': ...} lines, netplay.clean_step), for the host's page
    step_at: float = 0.0       # monotonic time it last changed
    page: bool = False         # its ready said its X4 shows the page (a launcher since 9 Dec): the short lead
    name: str = ''             # its chat name (the hello's name, 9 Dec; '' from an older launcher)


AWAY_S = 180   # a joiner who left for X4's restart or with an error is shown this long on the host's page


class GameHost:
    """The host's TCP lobby. port: the relay's UDP port; the lobby listens on TCP port + 1 of every interface
    (NETPLAY.md: no primary interface)."""

    def __init__(self, port, clients, release, kit, allow, log=print, bind='0.0.0.0', public=False, token='', host_slot=1):
        self.port = port
        self.clients = clients
        # The host's own slot: 1, or in a continued game the player this PC was in it (savedgames.own_slot); every other
        # slot, slot 1 then too, is a joiner's.
        self.host_slot = host_slot
        self.release = release
        self.kit = kit
        self.allow = allow
        self.log = log
        self.public = public
        self.token = token
        self.game_id = None        # a master game: check-ins are taken for it, joins are sent to its code
        self.code = ''
        self.checkin_slots = set() # the master's joined slots that may check in
        self.checked_in = {}       # slot -> the address it checked in from
        self.files = {}            # the session files a LAN joiner downloads: name -> {size, sha256}
        self.file_port = 0
        self.players = {}          # slot -> Player
        self.slot_keys = {}        # a continued game: slot -> key of its saved player's chat name (savedgames.name_key)
        self.pending = []          # (Lines, ip, local, since)
        self.away = {}             # slot -> (step, monotonic time): left for X4's restart or with an error
        self.host_name = ''        # the host's chat name, and a continued game's slot_info (netplay.slot_info): the
        self.slot_info = []        # 'here' lines and the host's page show whose player each slot was (9 Dec)
        self.told = None
        self.server = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.server.bind((bind, port + 1))
        self.server.listen(BACKLOG)
        self.server.setblocking(False)

    def close(self):
        for entry in [*self.pending, *self.players.values()]:
            lines = entry[0] if isinstance(entry, tuple) else entry.lines
            try:
                lines.sock.close()
            except OSError:
                pass
        self.pending = []
        self.players = {}
        try:
            self.server.close()
        except OSError:
            pass

    def free_slots(self):
        host = getattr(self, 'host_slot', 1)
        return [slot for slot in range(1, self.clients + 1) if slot != host and slot not in self.players]

    def ready_slots(self):
        return sorted(slot for slot, player in self.players.items() if player.ready)

    def all_ready(self):
        return len(self.ready_slots()) == self.clients - 1

    def all_on_page(self):
        """Every joiner's ready said its X4 shows the Multiplayer page (netplay.LOAD_LEAD_S): the load second may be a
        few seconds after the start. An older joiner (no page in its ready, a legacy one) keeps the long wait."""
        return all(player.ready and player.page for player in self.players.values())

    def rows(self):
        """The players as the state's players list: the host first."""
        rows = [{'slot': getattr(self, 'host_slot', 1), 'ready': True, 'host': True}]
        if getattr(self, 'host_name', ''):
            rows[0]['name'] = self.host_name
        now = time.monotonic()
        for slot in sorted(self.players):
            player = self.players[slot]
            row = {'slot': slot, 'ready': player.ready, 'host': False}
            if player.name:
                row['name'] = player.name
            if player.step is not None:
                row['step'] = dict(player.step, age_s=max(0, int(now - player.step_at)))
            rows.append(row)
        return rows

    def away_rows(self):
        """The joiners who left for X4's restart or with an error lately: [{slot, step}] (the state's away)."""
        now = time.monotonic()
        return [{'slot': slot, 'step': dict(step, age_s=max(0, int(now - at)))} for slot, (step, at) in sorted(self.away.items())
                if slot not in self.players and now - at < AWAY_S]

    def poll(self):
        """Accept, answer and follow the players; call it often (it never blocks)."""
        self.accept()
        for entry in list(self.pending):
            self.read_hello(entry)
        for slot, player in list(self.players.items()):
            for message in player.lines.poll():
                if isinstance(message, dict) and message.get('ready'):
                    player.ready = True
                    player.page = message.get('page') is True
                if isinstance(message, dict) and 'take' in message:
                    slot = self.take(slot, message.get('take'))   # the slot it holds from now on
                if isinstance(message, dict) and 'step' in message:
                    from . import netplay
                    step = netplay.clean_step(message['step'])
                    if step is not None and step != player.step:
                        step.pop('age_s', None)
                        player.step, player.step_at = step, time.monotonic()
            if player.lines.closed:
                if player.step is not None and player.step['what'] in ('restart', 'error'):
                    self.away[slot] = (player.step, time.monotonic())
                del self.players[slot]
                player.lines.sock.close()
                self.log(f'netplay: player {slot} ({player.ip}) left')
        self.tell_here()

    def accept(self):
        while select.select([self.server], [], [], 0)[0]:
            try:
                sock, peer = self.server.accept()
            except OSError:
                return
            sock.setblocking(True)
            sock.settimeout(5)
            local = sock.getsockname()[0]
            self.pending.append((lobby.Lines(sock), peer[0], local, time.time()))

    def read_hello(self, entry):
        lines, ip, local, since = entry
        messages = lines.poll()
        if not messages:
            if lines.closed or time.time() - since > HELLO_WAIT_S:
                self.pending.remove(entry)
                lines.sock.close()
            return
        self.pending.remove(entry)
        hello = messages[0]
        if isinstance(hello, dict) and 'checkin' in hello:
            self.check_in(lines, ip, hello)
            return
        why = self.refusal(hello)
        if why:
            self.refuse(lines, ip, why)
            return
        self.admit(lines, ip, local, hello)

    def check_in(self, lines, ip, hello):
        """A master game's player says where it sends from: its address goes into the relay's allow list."""
        slot = hello.get('slot')
        if not self.game_id or hello.get('checkin') != self.game_id or slot not in self.checkin_slots:
            self.refuse(lines, ip, 'not a player of this game')
            return
        self.checked_in[slot] = ip
        if self.allow.add(ip):
            self.log(f'netplay: player {slot} checked in from {ip}')
        self.answer(lines, {'ok': True, 'checked_in': slot})
        lines.sock.close()

    def refusal(self, hello):
        if not isinstance(hello, dict):
            return 'not a lobby message'
        if self.game_id:   # the master holds this game: its slots are the master's
            return 'this game is joined with its code'
        legacy = 'release' not in hello
        token_ok = bool(self.token) and hmac.compare_digest(str(hello.get('token') or ''), self.token)
        if not self.public and not token_ok:
            return 'the invite code is not this game\'s'
        if legacy and hello.get('kit') != self.kit:
            return 'the overlay or the snapshot differs from the host\'s (copy the host\'s kit again)'
        if not legacy and str(hello.get('release')) != self.release:
            return f'this game runs release {self.release}, not {str(hello.get("release"))[:40]}'
        why = game.build_refusal(game.local_build(), hello.get('x4'))
        if why:
            return why
        if not self.free_slots():
            return 'the game is full'
        return None

    def slot_for(self, hello):
        """A joiner's slot: in a continued game the one its chat name had (the hello's name_key), when free; else the
        first free slot no saved player's name holds (a new player's place: add-player, 9 Dec), else the first free one."""
        free = self.free_slots()
        key = hello.get('name_key') if isinstance(hello, dict) else None
        if isinstance(key, str) and key:
            for slot in free:
                if self.slot_keys.get(slot) == key:
                    return slot
        return next((slot for slot in free if not self.slot_keys.get(slot)), free[0])

    def admit(self, lines, ip, local, hello):
        slot = self.slot_for(hello)
        legacy = 'release' not in hello
        answer = {'ok': True, 'slot': slot, 'clients': self.clients, 'token': self.token, 'kit': self.kit}
        if self.files and not legacy:
            answer['files'] = self.files
            answer['file_port'] = self.file_port
        if self.answer(lines, answer):
            name = netplay_name(hello.get('name')) if not legacy else ''
            self.players[slot] = Player(lines, ip, local, ready=legacy, legacy=legacy, name=name)
            self.allow.add(ip)
            self.log(f'netplay: player {slot} joined from {ip}')

    def take(self, slot, wanted):
        """The joiner of `slot` takes the free slot `wanted` before the start (9 Dec, slot select): first come (the polls
        take one message at a time), any slot of the session but the host's; a continued game's saved player's slot too
        (the page says whose it was). Answered {'moved': K} or {'slot_refused': why}; every page hears the new rows.
        Returns the slot it holds now."""
        player = self.players.get(slot)
        if player is None:
            return slot
        why = None
        if type(wanted) is not int or not 1 <= wanted <= self.clients:
            why = 'not a slot of this game'
        elif wanted == getattr(self, 'host_slot', 1):
            why = "that is the host's slot"
        elif wanted != slot and wanted in self.players:
            why = f'player {wanted} is taken'
        if why:
            self.answer(player.lines, {'slot_refused': why, 'slot': slot})
            return slot
        if wanted != slot:
            del self.players[slot]
            self.players[wanted] = player
            self.away.pop(wanted, None)
            self.log(f'netplay: player {slot} ({player.ip}) took slot {wanted}')
        self.answer(player.lines, {'moved': wanted})
        self.tell_here()
        return wanted

    def move(self, slot, to):
        """The host's Move before the start (slotui-1, 11 Dec): the joiner of `slot` goes to slot `to`; a joiner sitting
        there goes to `slot` (a swap). Each moved joiner hears {'moved': K} (as after its own take); every page hears the
        new rows. None when done, else why not (the host's page says it)."""
        host = getattr(self, 'host_slot', 1)
        if type(slot) is not int or type(to) is not int or not 1 <= to <= self.clients:
            return 'not a slot of this game'
        if host in (slot, to):
            return "that is the host's slot"
        player = self.players.get(slot)
        if player is None:
            return f'nobody sits in player {slot}'
        if to == slot:
            return None
        other = self.players.pop(to, None)
        del self.players[slot]
        self.players[to] = player
        if other is not None:
            self.players[slot] = other
        self.away.pop(to, None)
        self.log(f'netplay: the host moved player {slot} to slot {to}' + (f' and player {to} to slot {slot}' if other else ''))
        self.answer(player.lines, {'moved': to})
        if other is not None:
            self.answer(other.lines, {'moved': slot})
        self.tell_here()
        return None

    def kick(self, slot):
        """The host removes the player of `slot` before the start (its page's Remove): told so, its connection closed."""
        player = self.players.pop(slot, None)
        if player is None:
            return False
        self.answer(player.lines, {'removed': True})
        try:
            player.lines.sock.close()
        except OSError:
            pass
        self.log(f'netplay: the host removed player {slot} ({player.ip})')
        self.tell_here()
        return True

    def refuse(self, lines, ip, why):
        message = {'ok': False, 'why': why}
        if self.game_id and self.code:
            message['code'] = self.code
        self.answer(lines, message)
        lines.sock.close()
        self.log(f'netplay: refused {ip}: {why}')

    def answer(self, lines, message):
        try:
            lobby.send(lines.sock, message)
            return True
        except OSError:
            lines.closed = True
            return False

    def tell_here(self):
        """Every player's page says how many are here and who is ready."""
        # who sits where by name too: a swap (the host's Move) keeps the same slots and ready set
        here = (len(self.players) + 1, tuple(self.ready_slots()),
                tuple(sorted((slot, player.name) for slot, player in self.players.items())))
        if here == self.told:
            return
        self.told = here
        for player in self.players.values():
            self.answer(player.lines, {'here': here[0], 'clients': self.clients, 'players': self.rows(),
                                       'slot_info': list(getattr(self, 'slot_info', []) or []), 'slot_choice': True})

    def start(self, arm_at, token):
        """Tell every player the load second; the joiners' source addresses (the relay allows them)."""
        for slot, player in self.players.items():
            start = {'host': player.local, 'port': self.port, 'arm_at': arm_at, 'slot': slot, 'token': token}
            if getattr(self, 'host_slot', 1) != 1:
                start['host_slot'] = self.host_slot   # a continued game hosted by its player K (older joiners ignore it)
            self.answer(player.lines, {'start': start})
        return tuple(dict.fromkeys(player.ip for player in self.players.values()))


def netplay_name(value):
    """A joiner's chat name as its hello said it (shown only): printable, at most 40 bytes; '' for anything else."""
    if not isinstance(value, str):
        return ''
    from . import netplay
    return netplay.clean_name(value)


# ---- the joiner's side ----
def connect_first(addresses, timeout=CONNECT_TIMEOUT_S, log=print):
    """A TCP connection to the first of (host, port) that answers, in the order given (the host's LAN candidates on this
    PC's subnet first, then the others, then its public address). Returns (socket, the IPv4 address connected to, the
    port). Raises OSError naming every address tried."""
    tried = []
    for host, port in addresses:
        try:
            found = socket.getaddrinfo(host, port, socket.AF_INET, socket.SOCK_STREAM)
        except (OSError, UnicodeError) as error:
            tried.append(f'{host}: {error}')
            continue
        for entry in found:
            address = entry[4][0]
            try:
                sock = socket.create_connection((address, port), timeout=timeout)
            except OSError as error:
                tried.append(f'{address}:{port}: {error}')
                continue
            log(f'netplay: reached {address}:{port}' + (f' ({host})' if host != address else ''))
            return sock, address, port
    raise OSError('no address answered: ' + '; '.join(tried[:6]))


def ask(sock, message, timeout):
    """Send one message and wait for one answer on the same connection; (Lines, the answer or None)."""
    sock.settimeout(timeout)
    lines = lobby.Lines(sock)
    lobby.send(sock, message)
    return lines, lines.wait(timeout)


def check_in(addresses, game_id, slot, timeout=CONNECT_TIMEOUT_S, log=print):
    """A master game's joiner in direct mode: check in at the host's lobby, at the first address that takes it. The
    address that worked is the one this PC's game sends to. None when none did."""
    for host, port in addresses:
        try:
            sock, address, _ = connect_first([(host, port)], timeout, log)
        except OSError as error:
            log(f'netplay: no check-in at {host}:{port}: {error}')
            continue
        with sock:
            try:
                _, answer = ask(sock, {'checkin': game_id, 'slot': slot}, timeout + 3)
            except OSError as error:
                log(f'netplay: no check-in at {address}:{port}: {error}')
                continue
        if isinstance(answer, dict) and answer.get('ok'):
            return address
        why = answer.get('why') if isinstance(answer, dict) else 'no answer'
        log(f'netplay: the host at {address}:{port} refused the check-in: {why}')
    return None
