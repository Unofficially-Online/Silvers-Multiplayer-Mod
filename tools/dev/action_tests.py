"""Action tests: both players of a live two-client session do a chain of player actions by script; the test checks
that each action happened in the game and that the clients stayed in sync through it.

    python tools/dev/action_tests.py list
    python tools/dev/action_tests.py run SCENARIO --snapshot SAVE.xml.gz --gate-dll x4lan_gate_64.dll
    python tools/dev/action_tests.py report SCENARIO CLIENT1.log CLIENT2.log [--run RUNDIR]
    python tools/dev/action_tests.py plan SCENARIO

Scenarios (the snapshot is the two-player one: both ships side by side in a sector of Argon stations):
  trade   each player gets money, flies to a station by X4's autopilot, docks, opens the trade menu with the dock
          menu's Trade button, sets an amount and presses Confirm (the stock menus' own handlers), undocks, flies to a
          second station, docks there and sells the ware the same way. --by calls makes the Confirm button's calls
          without the menus.
  orders  each player orders a fleet ship (an Argon fighter with its pilot, handed to the player faction by a fixture)
          as the map and the interact menu do: fly to a place, explore the sector, patrol it, patrol as the default
          behaviour, dock at a station.
  crew    for a fleet ship with a pilot and two crew, each player fires a crew member, fires the captain and promotes
          the remaining crew member to captain (the crew page's calls); then docks at a wharf and hires a person of
          the station for that ship (the comm, the 'Hire' choice, the map's Hire button).
  shipbuy each player buys a scout at the wharf as the ship configuration's Confirm does and waits for it to be built.
  refit   each player docks at the wharf and has its own ship refitted with the wharf's high preset, then undocks.
          The player who asks second is sent to the wharf's second dock, which X4's autopilot does not reach.
  refitorder each player orders that refit for a fleet fighter out in space (the map's "Upgrade" at the wharf, the
          configuration's Confirm); X4's Equip order has the ship's pilot fly it in and dock, and the wharf refits it.
  orders2 more of the interact menu's orders for fleet ships: follow a ship, protect a station, collect the cargo
          the player dropped, pick up a satellite the player launched, attack in range, withdraw from combat.
  repair  each player sends a damaged fleet fighter to the wharf to dock and has it repaired there.
  wing    each player makes one fleet fighter the subordinate of another ("Assign as subordinate"), sends the leader
          8 km off (the subordinate follows), orders the leader to attack a Xenon fighter, and removes the assignment.
  shipsell each player sends a fleet fighter to the wharf to dock and sells it there (the map's "Sell ships").
  crewmove each player moves a crew member from one fleet ship to another (the crew transfer's Confirm).
  fleettrade each player has a fleet courier buy a ware at one station (a trade order), fly to a second station and
          sell it there.
  deploy  each player renames its own ship, launches a satellite, a nav beacon, a resource probe, a mine and a laser
          tower from it, drops cargo, switches its satellite off and on and has it destroy itself.
  systems each player sets its own ship's weapon groups, flight assist and travel mode, then a fleet warship's turret
          modes, armed state and drones (the docked menu and the map's loadout page).
  settings each player changes settings of the player information menu (standing orders, waiting ships, resupply
          level, weapon mode, name, paint, logo) and its own ship's answer to a signal and resupply level.
  storage each player has a fleet fighter dock at a fleet capital ship (a carrier, a resupply ship), puts it into the
          ship's internal storage and retrieves it (the interact menu's entries).
  claim   each player has a fleet frigate claim an abandoned scout (the interact menu's "Claim"): a marine flies over
          and the ship changes to the player faction.
  mining  each player has a fleet miner drop two resource probes at places three kilometres off (the interact menu's
          "Deploy" on a place of the sector) and, when the sector yields ore, mine it ("Mine").
  wingset each player forms a wing of two fleet fighters, switches each of the group's five settings off and on
          (attack on sight, dock at commander, ...), changes the group's role, names the fleet and moves the
          subordinate to a second group.
  routines each player gives a fleet courier automatic trading of one ware and a fleet miner automatic mining, both in
          this sector, as their default behaviour (the map's behaviour page: the routine, its ware, its range, Confirm).
  exchange each player has a fleet courier hand 30 of its 50 energy cells to a fleet capital ship (the map's ware
          exchange between two ships of the player's).
  tradeloop each player puts a fleet courier on repeat orders (the behaviour page) and gives it a buy at one station
          and a sale at another (the trade menu's loop Confirm); the courier buys, sells and buys again.
  hostile each player marks a neutral freighter as hostile (the interact menu's "Mark as hostile" and the Yes of
          X4's question).
  rules   each player makes a blacklist, a fight rule and a trade rule for the faction (the global orders of the
          player information menu), sets the first two for its own ship, renames the blacklist, removes the trade rule.
  dockpair both players dock at one station and watch their dock menus every 10 ticks while the other player docks and
          undocks: does one player's dock or undock close the other's dock menu; after its own undock, is each player's
          dock menu closed and the HUD's top level menu open (--swap: the other player leaves first).
  provoke each player shoots a neutral Terran corvette (a Katana: pilot, shield down, a hull floor) of its own until it
          turns hostile and fires back, then until its pilot bails out; then out in the suit, the repair laser on the
          claim signal, and the ship is the player's. Player 1's attack is the reference: X4's rules for the player's
          aimed shot (the relation boost at full weight, the bail roll at full chance) must hold for player 2 the same.
  modes   each player switches its own flight modes by their keys: travel drive, scan mode, long-range scan and SETA on
          and off (SETA alone: the session waits for the other player, its speed stays 1), and the autopilot by its key
          on a plotted course on and off;
          player 1 first, then player 2. Each client's own HUD reading (mode_look, its presentation scope) must follow
          its own player only, and the other player's cockpit tint and mode sounds must stay off its screen.
  map_travel each player flies at full speed in travel mode, opens the map for 15 s and closes it: travel and speed
          must stay as X4 keeps them for its own player ('stop ship in menus' off); player 1 first, then player 2.
  interact each player opens Ship Interactions in flight from the HUD's top level bar (the button's own handler),
          presses its Flight Assist, opens it from the map's tabs, goes to Ship Information and Back to it, presses
          Flight Assist again; player 1 first, then player 2, the other client's dock menu watched to stay closed.
  mapopen a diagnostic: one player's client opens the map and keeps it open for 100 seconds; nothing else happens.
  mapdrag one player's client opens the map, pans it by window-message drags and zooms it by its wheel handlers for ten
          minutes, then opens the player information with the pointer moving over it (native_gate_ui_frames' A/B: the
          UI_FRAMES rows of that client; --set "native_gate_ui_frames='observe'" for the side without the pass).
  reps    each player comms the Argon representative (one conversation at a time: player 1 first), chooses "I would
          like to buy a blueprint", picks the cheapest blueprint it lacks and presses Confirm, then "Show me your
          licences" and the same for a licence (the shop's own handlers), and ends the conversation. Each player docks
          at the Argon headquarters NLN-075 first: the representative has its shop only while X4 gives it an office
          there. --players 2: player 2 alone at the headquarters, player 1 stays out.
  itemtrader each player docks at a station, comms an item trader of its docks, opens its wares, buys one piece and ends
          the conversation; checks that player's own inventory.
  hack    each player docks, gets up, takes the transporter to the station's Security Office and hacks one of its
          control panels (the question's Yes) with a Security Decryption System from its own inventory.
  course_offers each player plots a course (the map's Plot course) and keeps it while X4's generic offers are made for
          player 1 (as X4's manager does on a sector change and every ten minutes) and for player 2 (the session's
          slot offers), then removes it and the offers are made again. A course is its client's own: the offers must
          read the same active mission on every client (manual 0.24.0 game of 1 Dec: desync at 5891), the census equal.
  course_pos each player plots courses to places in space as a right-click on empty space does (the interact menu's
          plotCourse: GetZoneAt, then SetGuidance) and flies each by Shift+A: open space far off the stations, a place
          inside a station's zone, a place past a gate, and a point off a station (SetGuidance with an offset); player 2
          first. The census every 300 ticks must stay equal (showcase take of 2 Dec: a course to a point off a station
          parted four clients at tick 491).
  aim_target each player flies to three of the snapshot's Xenon fighters in turn, targets each, fires at it with a
          manual aim on it, a manual aim beside it and the aim assist alone, then targets the other player's ship and
          clears its target. The guns' aims are in the receipt (lockstep_pilot_aim.h): an aim that differs between the
          clients parts the digest at once (manual 0.24.0 game 2 of 1 Dec: the cone split first, the hits later).
  accelerator (--session: a Terran Cadet session) each player flies through one of Mars' accelerators by hand, player 2
          first while player 1 waits 363 km away in the same sector, then on the autopilot to a gate beyond it.
  apart   player 1 leaves for a station in another cluster while player 2 stays (--swap: the other way round); then
          each flies straight at its station's centre (it must stop at the hull), docks, gets up, walks out onto the dock
          and must stay on its floor for 20 s (the figure rows' height). The live fault of 3 Dec: the player who stayed
          fell through the station's floor and flew through its hull. `rooms --apart` does the room travel the same way.
  bounty  each player shoots a criminal ship of its own until it is destroyed (player 2 first warped into another
          cluster); with the police licence X4 rewards the kill: the attacked pilot's line, the police representative's
          thanks on the monitor and the bounty's money notice must be the killer's, heard and shown on its client only.
  scene   each player's ship is warped into another cluster (player 2 when player 1's is over, far from player 1); a
          world tree of the Hyperion sighting's shape plays a full-screen scene at that sector change, which must be
          the moving player's, presented on its client and hidden on the other.
  seta    both players get X4's SETA device and press the SETA key in turn (lockstep_seta.h): one alone (the session
          waits), both (6x for everybody), one off (1x, the other still asks), three times in the quiet start; then two
          autopilot legs started at 6x (X4's autopilot takes its travel drive, whose activity ends SETA for everybody:
          X4's own rule); then far apart in other clusters at 6x. Every client reads the session's SETA every 10 ticks:
          the same on all, the rule kept, 6/30 s of game time a tick at full speed. --alone K: only player K asks
          (nothing may change); --clients 3: three players.
  apxtalk one player flies its course on its autopilot while the other engages and stops its own, starts one on a ship
          that then leaves the world ("Target is invalid"), travels, sends a long-range scan and fights two Xenon
          fighters; then the other way round. The flying player's autopilot and activity stay as they were, each screen
          shows its own player's notices and cockpit tint only (0.25.1 two-PC game of 3 Dec).

How a scenario runs: every client's plan (native_gate_ui_replay_script) holds the fixtures (X4's docking computer on
the players' ships, the money) and one `chain` for its own player: steps that each begin when the one before has ended
(native_gate_ui_replay_core.lua K.chain), because flying and docking take as long as they take. The calls are the ones
the stock menus make, captured and replayed on every client as a person's click is; nobody clicks, so what a person
sees on the way (the menu itself, its sliders) is not covered.

What every scenario checks, from each client's own log and the relay's:
  running   no client's gate stopped and the relay saw no error
  chain     each player's chain ran to its last step
  in sync   the world, the players' records and their inputs agree at every tick (the clients' digest parts); the
            runtime ID word alone is reported as a note (see station_walk_test.py). The whole world is hashed every
            1,800 ticks: a run goes on to the capture after its last step, and one without a capture fails this check
and the scenario's own checks of what the game then held (trade: docked, cargo after the buy, undocked, docked at the
second station, cargo after the sale, the account's moves the same on both clients).

`run` starts its own windowed clients with disposable profiles (x4ls play), beside other sessions when
--first-profile, --lanes, --display and --tile-skip keep them apart, and stops the clients it started. Exit code: 0 all
checks passed, 1 a check failed, 2 the run itself did not work.
"""
import argparse
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import station_walk_test as rig  # noqa: E402  (lua values, log readers, window pictures, priorities)

ACCELERATE = 13                      # input state: throttle up
SCRIPT = re.compile(r'UI_REPLAY_SCRIPT tick=(\d+) op=(\w+) ok=(\w+) result=(.*)')
CLOCK = re.compile(r'\] (\d+\.\d+) \[X4LAN\] NATIVE_GATE UI_REPLAY_SCRIPT tick=(\d+) ')   # the log's game time beside a tick
STEP = re.compile(r'^step=(\S+) n=(\d+) at=(\d+) ok=(\w+) ?(.*)$')
END = re.compile(r'^chain_end ok=(\w+) steps=(\d+)/(\d+)(?: why=(\S+))?')
MONEY = re.compile(r'UI_TRADE_MONEY tick=(\d+) UITRADE_1:([^;\s]*)')
APPLIED = re.compile(r'UI_REPLAY_APPLIED tick=(\d+) slot=(\d+) op=(\d+)(?: result=\S+)? what=(\S+)')
REFUSED = re.compile(r'(UI_REPLAY_REFUSED|UI_GUARD_REFUSED|UI_BUILD_REFUSED)\b(?: tick=\d+)? (?:what|op)=(\S+)(?: (?:why|group)=(\S+))?')
BUILT = re.compile(r'UI_BUILD_APPLIED tick=(\d+) slot=(\d+) what=(\S+)')          # the build and assets families' replayed calls
PLAYERS = (1, 2)


def set_players(n):
    """A scenario run with n clients (--clients: the seta scenario's three-player run); every other run has two."""
    global PLAYERS
    PLAYERS = tuple(range(1, n + 1))


def parse(log):
    """One client's log: its chain's step answers, the chain's end, its other script rows, the account's rows, the
    replayed calls, stops."""
    out = {'steps': {}, 'end': None, 'ops': {}, 'money': [], 'applied': [], 'built': [], 'stops': [], 'rows': [], 'refused': {}}
    for line in rig.read_lines(log):
        if 'NATIVE_GATE STOP' in line or 'PILOT_STOP_WHY' in line or 'FOOT_FIGURE_REFUSED' in line:
            out['stops'].append(line.split('[X4LAN] ')[-1][:300])
        m = MONEY.search(line)
        if m:
            out['money'].append((int(m.group(1)), m.group(2)))
            continue
        m = APPLIED.search(line)
        if m:
            out['applied'].append((int(m.group(1)), int(m.group(2)), m.group(4)))
            continue
        m = BUILT.search(line)
        if m:
            out['built'].append((int(m.group(1)), int(m.group(2)), m.group(3)))
            continue
        m = REFUSED.search(line)
        if m:          # what this client's own actions were refused (the session shares no such call, or not for this player)
            key = '%s (%s)' % (m.group(2), m.group(3) or m.group(1).split('_')[1].lower())
            out['refused'][key] = out['refused'].get(key, 0) + 1
            continue
        m = re.search(r'UI_REPLAY_SLOTS tick=(\d+) (\S+)', line)
        if m:          # scenario apxtalk: every slot's activity/target/autopilot as the receipt's column changes
            out.setdefault('slot_rows', []).append((int(m.group(1)), m.group(2)))
            continue
        m = re.search(r'SOUND_WATCH(_NEW)? tick=(-?\d+) (?:start|name)=(\S+)', line)
        if m:          # native_gate_sound_watch: a watched sound's start, every sound's first start
            out.setdefault('new_sounds' if m.group(1) else 'sounds', []).append((int(m.group(2)), m.group(3)))
            continue
        m = re.search(r'MPP_NOTICE tick=(\d+) slot=(\d+) .*cue=NPC_UseCases\.Triggers\.PlayerShipShieldDown', line)
        if m:          # a player's ship lost its shield (MD's crew line; X4 disrupts that ship's travel drive then)
            out.setdefault('shield_down', []).append((int(m.group(1)), int(m.group(2))))
            continue
        m = re.search(r'PILOT_INPUTS tick=\d+ .* contact=(\d+)/(\d+)', line)
        if m:          # the contacts of players 2..N's ships: answered in their own scope / X4's call as it was (the last row)
            out['contact'] = (int(m.group(1)), int(m.group(2)))
            continue
        m = re.search(r'UI_REPLAY_STATUS tick=\d+ .* act=(\S+)', line)
        if m:          # the last activity starts and stops: captured, or X4's own outside the replay, with their callers
            out.setdefault('act', set()).update(m.group(1).split(';'))
            continue
        m = re.search(r'SPEECH_REQUEST tick=(\d+) .*line=(10002:9\d\d)', line)
        if m:          # the autopilot's lines (920 engaged, 921 disengaged, 923..925 its refusals)
            out.setdefault('ap_speech', []).append((int(m.group(1)), m.group(2)))
            continue
        if 'NATIVE_GATE SETA_NOTICE ' in line:   # scenario seta: what the client told its player (lockstep_seta.h, the probe)
            out.setdefault('seta_notices', []).append(line.split('[X4LAN] ')[-1].strip())
            continue
        if 'FRIENDLY_' in line:          # scenario provoke: the fixture's ship (setup, watch, attacked, fires back)
            out.setdefault('friendly', []).append(line.split('[X4LAN] ')[-1].strip())
            continue
        if ' attacks=' in line:          # the fire lease's status: the player attacks' counters, the last one wins
            out['attacks'] = 'attacks=' + line.split(' attacks=', 1)[1].strip()[:400]
        m = rig.FIGURE.search(line)
        if m:          # a walking player's place in its room (MD AvatarStep, every second): slot, room, x, y, z, time
            xyz = [float(v.strip().rstrip('m') or 0) for v in m.group(3).split(',')] if m.group(3) else [0.0, 0.0, 0.0]
            out.setdefault('figures', []).append((int(m.group(1)), m.group(2), xyz[0], xyz[1], xyz[2], float(m.group(7))))
            continue
        if 'UI_REPLAY_WALLET' in line or 'UI_REPLAY_DOCK_KIT' in line:
            out['rows'].append(line.split('[X4LAN] ')[-1].strip())
            continue
        if 'UI_REPLAY_SCRIPT tick=' in line:
            m = CLOCK.search(line)
            if m:      # the game time of a tick: MD's rows (FRIENDLY_WATCH time=) placed among the ticks
                out.setdefault('clock', []).append((float(m.group(1)), int(m.group(2))))
        m = SCRIPT.search(line)
        if not m:
            continue
        tick, op, ok, result = int(m.group(1)), m.group(2), m.group(3) == 'true', re.sub(r' scope=\d\s*$', '', m.group(4).rstrip())
        if op != 'chain':
            out['ops'].setdefault(op, []).append((tick, ok, result))
            continue
        if not ok:          # the chain's own step raised: nothing after it runs
            out['end'] = {'ok': False, 'done': 0, 'of': 0, 'why': 'error: ' + result[:200], 'tick': tick}
            continue
        for part in result.split(' | '):
            s = STEP.match(part)
            if s:
                out['steps'].setdefault(s.group(1), []).append({'tick': tick, 'n': int(s.group(2)), 'at': int(s.group(3)),
                                                                'ok': s.group(4) == 'true', 'text': s.group(5)})
                continue
            e = END.match(part)
            if e:
                out['end'] = {'ok': e.group(1) == 'true', 'done': int(e.group(2)), 'of': int(e.group(3)), 'why': e.group(4), 'tick': tick}
    return out


def answers(client, name):
    return [r for r in client['steps'].get(name, [])]


def last_answer(client, name, starts=None):
    """The last answer of that step (that begins with `starts`), or None."""
    for r in reversed(client['steps'].get(name, [])):
        if r['ok'] and (starts is None or r['text'].startswith(starts)):
            return r
    return None


class Checks:
    def __init__(self):
        self.failed = 0

    def __call__(self, name, ok, detail):
        self.failed += 0 if ok else 1
        print('%-9s %-4s %s' % (name, 'ok' if ok else 'FAIL', detail))

    def note(self, name, detail):
        print('%-9s %-4s %s' % (name, 'note', detail))


def window_end_stops(stops, last):
    """One client's stop lines without those of a session that ran its whole window (left to end by itself, e.g. on
    another test PC): the relay's stop (1) at the window's last tick is how every client closes, and the lines after
    it (its notice, the pilot's stop) follow from it."""
    done = re.search(r' tick=(\d+) failure=none done=True', last or '')
    if not done:
        return list(stops)
    ends = {int(done.group(1)), int(done.group(1)) + 1}
    for i, x in enumerate(stops):
        m = re.search(r'STOP slot=\S+ completed=(\d+) reason=1 ', x)
        if m and int(m.group(1)) in ends:
            return list(stops[:i])
    return list(stops)


def common_checks(check, clients, logs, run_dir):
    last, mismatch, errors = rig.relay_state(run_dir)
    stops = [x for c in clients.values() for x in window_end_stops(c['stops'], last)]
    check('running', not stops and not errors, stops[0] if stops else errors[0][:200] if errors else 'no stop, no relay error; ' + last[:60])
    for k in PLAYERS:
        end = clients[k]['end']
        check('chain', bool(end) and end['ok'], 'player %d: %s' % (k, 'no end row (the chain was still running)' if not end else
              'all %d steps, the last at tick %d' % (end['of'], end['tick']) if end['ok'] else
              'ended after %d of %d steps: %s' % (end['done'], end['of'], end['why'])))
    for k in PLAYERS:          # a refused action is the session saying it does not share that call (for that player)
        refused = clients[k]['refused']
        if refused:
            check.note('refused', "player %d's client was refused: %s" % (k, ', '.join('%s x%d' % (what, n) for what, n in sorted(refused.items()))))


WATCH_FROM, WATCH_EVERY = 300, 300      # ticks into the window: the first reading, and the stride
CAPTURE_EVERY = 1800                    # the clients hash the whole world every so many ticks (the digest's world part)


def watch_rows(ops, minutes):
    """Readings for both clients' plans: every op of `ops` at the same ticks in both, to the window's end (one plan
    entry: the script op `every`)."""
    last = int(minutes * 60 * 30) - 150
    return [(WATCH_FROM, 'every', WATCH_EVERY, last - 1, [tuple(op) for op in ops])] if ops else []


VIEW_READS = ('fleet_look', 'build_look', 'account')   # native_gate_ui_replay_core.lua K.SCOPED: each client's own view


def watch_check(check, clients, ops, mode='coop'):
    # What both clients read at the same tick must be the same text: each reads the same game. Own companies (factions
    # mode): each client's menus read its own company's money, so a reading's money= is its own (the account receipt
    # holds every company's balance and is checked by the digests).
    # The reads of a client's own view (fleet_look, build_look, account: the scoped ops) are its own company's there.
    names = sorted({op[0] for op in ops if not (mode == 'factions' and op[0] in VIEW_READS)})
    if not names:
        return
    own = (lambda text: re.sub(r'(?<![\w])money=\S+', 'money=own', text)) if mode == 'factions' else (lambda text: text)
    rows = [[(tick, name, own(result)) for name in names for tick, ok, result in clients[k]['ops'].get(name, [])] for k in PLAYERS]
    upto = min((max(r[0] for r in rows[k]) if rows[k] else 0) for k in range(2))
    a, b = (sorted(r for r in rows[k] if r[0] <= upto) for k in range(2))
    differ = [x for x in a if x not in b] + [x for x in b if x not in a]
    check('readings', bool(a) and not differ, 'the %d readings (%s) both clients took to tick %d are the same' % (len(a), ', '.join(names), upto) if a and not differ else
          'no reading' if not a else '%d readings differ, the first at tick %d: %s' % (len(differ), min(x[0] for x in differ), sorted(differ)[0][2][:160]))


def world_objects(log, tick):
    """One client's per-object rows of the world capture at `tick` (native_gate_world_pages_window): id -> fields."""
    out, want = {}, b'WORLD_OBJECT tick=%d ' % tick
    try:
        with open(log, 'rb') as f:
            for line in f:
                at = line.find(want)
                if at >= 0:
                    fields = dict(re.findall(r'(\w+)=(\S+)', line[at:].decode('latin1')))
                    fields.pop('nav_raw', None)
                    out[fields.get('id')] = fields
    except OSError:
        pass
    return out


def class_names():
    """Object class by the type word of a WORLD_OBJECT row (the class's vtable in X4.exe), when x4-re's symbols are at hand."""
    names = {}
    try:
        with open(ROOT.parent / 'x4-re' / 'symbols.csv', encoding='utf-8', errors='replace') as f:
            for line in f:          # rva,va,name,kind,...: the vtable rows
                m = re.match(r'0x([0-9a-f]+),0x[0-9a-f]+,([^,]+)::vftable,vtable,', line)
                if m:
                    names[m.group(1).lstrip('0')] = m.group(2)
    except OSError:
        pass
    return names


def world_difference(logs, tick, limit=12):
    """What the two clients' captures at `tick` disagree on, object by object: lines to print."""
    a, b = (world_objects(path, tick) for path in logs)
    if not a or not b:
        return ['  no per-object rows of tick %d in the logs (run with the pages: not --no-pages)' % tick]
    names = class_names()
    lines = ['  %d objects in client 1\'s capture, %d in client 2\'s' % (len(a), len(b))]
    only = [(1, k, a[k]) for k in sorted(set(a) - set(b))] + [(2, k, b[k]) for k in sorted(set(b) - set(a))]
    for client, key, row in only[:limit]:
        lines.append('  only on client %d: object %s class %s parent %s' % (client, key, names.get(row.get('type', '').lstrip('0'), row.get('type')), row.get('parent')))
    differ = [(k, [f for f in a[k] if a[k][f] != b[k].get(f)]) for k in sorted(set(a) & set(b)) if a[k] != b[k]]
    for key, fields in differ[:limit]:
        lines.append('  differs: object %s class %s parent %s in %s' % (key, names.get(a[key].get('type', '').lstrip('0'), a[key].get('type')), a[key].get('parent'), ', '.join(fields)))
    if len(only) > limit or len(differ) > limit:
        lines.append('  ... %d objects on one client only, %d that differ' % (len(only), len(differ)))
    if not only and not differ:
        lines.append('  every object both captures list is the same: the difference is in an object neither lists (unchanged since the load)')
    return lines


def sync_check(check, logs, run_dir, need_capture=False):
    # As station_walk_test.py: which part of the digest differed. The world, the records and the inputs must agree at
    # every tick; the runtime ID word alone is a note.
    parts = [rig.digest_parts(path) for path in logs]
    _, mismatch, _ = rig.relay_state(run_dir)
    if all(parts):
        differ = {}
        both = sorted(set(parts[0]).intersection(*parts[1:]))
        for tick in both:
            for name in parts[0][tick]:
                if name != 'hash' and any(parts[0][tick][name] != other[tick].get(name) for other in parts[1:]):
                    differ.setdefault(name, []).append(tick)
        hard = {name: ticks for name, ticks in differ.items() if name != 'rid'}
        captures = len([tick for tick in both if tick % CAPTURE_EVERY == 0])
        check('in sync', not hard and (captures > 0 or not need_capture), 'world, records and inputs agree at all %d ticks both clients logged (to tick %d; %d captures of the whole world)' %
              (len(both), both[-1] if both else 0, captures) if not hard and (captures or not need_capture) else
              'the run ended before the first capture of the whole world (tick %d): records and inputs agree at the %d ticks logged' % (CAPTURE_EVERY, len(both)) if not hard else
              '; '.join('%s differs at %d ticks from tick %d' % (name, len(ticks), ticks[0]) for name, ticks in sorted(hard.items())))
        if 'world' in hard:          # which objects: the captures' per-object rows
            for line in world_difference(logs, hard['world'][0]):
                print(line)
        if 'rid' in differ:
            check.note('ids', 'the runtime ID word differed at %d ticks, first %d (not counted as a failure)' % (len(differ['rid']), differ['rid'][0]))
    else:
        check('in sync', mismatch is None, 'no digest mismatch' if mismatch is None else 'first mismatch at tick %d, %d mismatching ticks' % mismatch)


# ---- trade ---------------------------------------------------------------------------------------------------------
class Trade:
    """Buy at one station, sell at another, each player with its own ship."""
    name = 'trade'
    minutes = 8
    sets = ()                           # extra config keys of the scenario's session
    marks = ('set_buy', 'bought', 'sold')          # a picture of both windows when a player's step of that name answers
    # The two-player snapshot's sector: MMJ-623 makes food rations, the shipyard NLN-075 ten kilometres on buys them.
    BUY, SELL, WARE, AMOUNT, CREDITS = '0000000000040496', '000000000001451a', 'foodrations', 20, 50000
    LIMIT = 12000

    @staticmethod
    def options(s):
        s.add_argument('--buy-station', default=Trade.BUY, help='saved ID of the station that sells the ware')
        s.add_argument('--sell-station', default=Trade.SELL, help='saved ID of the station that buys it')
        s.add_argument('--ware', default=Trade.WARE)
        s.add_argument('--amount', type=int, default=Trade.AMOUNT)
        s.add_argument('--credits', type=int, default=Trade.CREDITS, help='money the fixture adds to the account before the run')
        s.add_argument('--by', choices=('menu', 'calls'), default='menu',
                       help="menu: the dock menu's Trade button, the trade menu's amount and its Confirm button, by the "
                            "stock menus' own handlers; calls: the calls that Confirm button makes, without the menu")

    @staticmethod
    def chain(k, a):
        ware, amount = a.ware, a.amount
        return [
            ('dock_buy', 'until', '^docked', 'dock_station', a.buy_station, 9000),
            ('settle_buy', 'wait', 60),
            ('at_buy', 'op', 'foot_where'),
            # is the click this stands for offered to a person here? (a script's own calls pass a blocked menu entry)
            ('entry_trade', 'op', 'menu_entry', 'MapMenu', 'buttonConfirmTrade'),
        ] + Trade.deal(k, a, 'buy', a.buy_station, amount) + [
            ('bought', 'poll', '^amount=%d ' % amount, 10, 600, 'cargo', ware),
            # X4 answers 'tradecomputerbusy' for a few seconds after a docked trade, and its dock menu offers the
            # button only once the answer is 'granted': the script waits for that answer as the menu does. (An undock
            # sent while busy is still replayed, and goes through if the computer is free by then: run 2, 17 Nov.)
            ('undock_ready', 'poll', '^granted', 10, 900, 'undock_check'),
            ('undock', 'op', 'undock'),
            ('undocked', 'poll', 'docked=false', 30, 1800, 'foot_where'),
            ('thrust_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('thrust', 'wait', 90),
            ('thrust_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('dock_sell', 'until', '^docked', 'dock_station', a.sell_station, 9000),
            ('settle_sell', 'wait', 60),
            ('at_sell', 'op', 'foot_where'),
        ] + Trade.deal(k, a, 'sell', a.sell_station, -amount) + [
            ('sold', 'poll', '^amount=0 ', 10, 600, 'cargo', ware),
            ('settle_end', 'wait', 360),          # the station pays about seven seconds after the sale
        ]

    @staticmethod
    def deal(k, a, name, station, amount):
        """The steps of one docked trade: `amount` units into the ship (negative: out of it)."""
        look = [('offer_' + name, 'op', 'trade_look', station, a.ware)] + ([('cargo_before', 'op', 'cargo', a.ware)] if name == 'buy' else [])
        if a.by == 'calls':
            return look + [(name, 'op', 'trade_' + name, station, a.ware, abs(amount), k, 1)]
        return [
            # X4 puts the dock menu on screen about five seconds after the docking
            ('dockmenu_' + name + '_wait', 'wait', 180),
            ('dockmenu_' + name, 'op', 'menu_look', 'DockedMenu'),
            ('open_' + name, 'op', 'trade_menu_open', station),                          # "Trade with station"
            ('menu_' + name, 'poll', 'context=trade', 5, 300, 'menu_look', 'MapMenu'),
            ('menu_' + name + '_settle', 'wait', 45),                                    # the menu builds its rows over a few frames
        ] + look + [
            ('amount_' + name, 'op', 'trade_menu_amount', a.ware, amount),               # the ware's amount slider
            ('set_' + name, 'poll', 'amounts=%-?%d', 2, 60, 'menu_look', 'MapMenu'),
            (name, 'op', 'menu_call', 'MapMenu', 'buttonConfirmTrade'),                  # "Confirm"
        ]

    @staticmethod
    def watch(a):
        return [('cargo', a.ware, 1), ('cargo', a.ware, 2)]          # each player's hold and the account, on both clients

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2), (40, 'wallet', a.credits)]
        return [kit + [(60 + 30 * (k - 1), 'chain', Trade.LIMIT, Trade.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        ware, amount = a.ware, a.amount
        stations = {}
        for k in PLAYERS:
            c = clients[k]
            docked = last_answer(c, 'dock_buy', 'docked')
            check('docked', bool(docked), 'player %d at the selling station: %s' % (k, 'tick %d (%s)' % (docked['tick'], docked['text']) if docked else
                  (answers(c, 'dock_buy') or [{'text': 'no row'}])[-1]['text'][:160]))
            entry = last_answer(c, 'entry_trade')
            check('offered', bool(entry) and entry['text'].startswith('open'), "player %d: the trade menu's Confirm button (%s) is %s" % (
                k, 'MapMenu.buttonConfirmTrade', 'open to a person on this client' if entry and entry['text'].startswith('open') else
                'REFUSED to a person in this session (%s): the calls of the script trade, a click would not' % (entry['text'] if entry else 'no row')))
            if a.by == 'menu':
                for name in ('buy', 'sell'):
                    shown, pressed, via, amounts = (last_answer(c, x) for x in ('menu_' + name, name, 'open_' + name, 'set_' + name))
                    opened = bool(shown) and 'context=trade' in shown['text'] and 'immediate=true' in shown['text']
                    check('menu', opened and bool(pressed) and pressed['text'].startswith('called') and bool(amounts), 'player %d, %s: %s; amounts set: %s; Confirm answered %s' % (
                        k, name, 'the trade menu opened for the docked ship (%s; %s)' % (via['text'] if via else '?', shown['text'][:100]) if opened else
                        'the trade menu did not open for the docked ship (%s)' % ((answers(c, 'menu_' + name) or [{'text': 'no row'}])[-1]['text'][:110]),
                        rig.field(amounts['text'], 'amounts') if amounts else 'none', pressed['text'] if pressed else 'nothing'))
            offer = last_answer(c, 'offer_buy')
            price = re.search(r'sell=([\d.]+)/(\d+)', offer['text']) if offer else None
            check('offer', bool(price), "player %d: the station's sell offer for %s: %s" % (k, ware, '%s Cr a unit, %s in stock' % price.groups() if price else
                  (offer['text'] if offer else 'no row')))
            before, got = last_answer(c, 'cargo_before'), last_answer(c, 'bought', 'amount=%d ' % amount)
            had = rig.field(before['text'], 'amount') if before else None
            check('bought', bool(got) and had == '0', 'player %d: %s of %s in its hold before, %s' % (k, had, ware, '%d at tick %d' % (amount, got['tick']) if got else
                  'never %d (%s)' % (amount, (answers(c, 'bought') or [{'text': 'no row'}])[-1]['text'][:120])))
            away = last_answer(c, 'undocked', None)
            away = away if away and 'docked=false' in away['text'] else None
            check('undocked', bool(away), 'player %d: %s' % (k, 'released at tick %d' % away['tick'] if away else 'still docked'))
            docked = last_answer(c, 'dock_sell', 'docked')
            check('docked', bool(docked), 'player %d at the buying station: %s' % (k, 'tick %d (%s)' % (docked['tick'], docked['text']) if docked else
                  (answers(c, 'dock_sell') or [{'text': 'no row'}])[-1]['text'][:160]))
            a_buy, a_sell = last_answer(c, 'at_buy'), last_answer(c, 'at_sell')
            first, second = (rig.field(x['text'], 'station') if x else None for x in (a_buy, a_sell))
            stations[k] = (first, second)
            check('moved', bool(first) and bool(second) and first != second and first != '0' and second != '0',
                  'player %d: docked at station %s for the buy, at station %s for the sale' % (k, first, second))
            offer = last_answer(c, 'offer_sell')
            price = re.search(r'buy=([\d.]+)/(\d+)', offer['text']) if offer else None
            check('offer', bool(price), "player %d: the second station's buy offer for %s: %s" % (k, ware, '%s Cr a unit, wants %s' % price.groups() if price else
                  (offer['text'] if offer else 'no row')))
            sold = last_answer(c, 'sold', 'amount=0 ')
            check('sold', bool(sold), 'player %d: %s' % (k, 'hold empty of %s at tick %d' % (ware, sold['tick']) if sold else
                  'still holds it (%s)' % (answers(c, 'sold') or [{'text': 'no row'}])[-1]['text'][:120]))
        if all(stations.get(k) for k in PLAYERS):
            check('alike', stations[1] == stations[2], 'both players used the same two stations' if stations[1] == stations[2] else 'stations differ: %s' % stations)
        # The account (coop: one wallet; hundredths of a credit): every move at the same tick with the same balance on
        # both clients; after the fixture's money it falls with the buys and rises with the sales.
        rows = [clients[k]['money'] for k in PLAYERS]
        upto = min((r[-1][0] if r else 0) for r in rows)
        same = bool(rows[0]) and [r for r in rows[0] if r[0] <= upto] == [r for r in rows[1] if r[0] <= upto]
        check('account', same, 'the account moved %d times, at the same ticks to the same balances on both clients' % (len(rows[0]) - 1) if same else
              'the account rows differ: client 1 %s, client 2 %s' % (rows[0][-4:], rows[1][-4:]))
        # coop: the one wallet (the receipt's first balance); own companies: each slot's own account, which only that
        # player's own buy and sale move (the receipt's k-th balance)
        for k in (PLAYERS if getattr(a, 'mode', 'coop') == 'factions' else (1,)):
            values = []
            for tick, text in rows[0]:
                fields = text.split(',')
                value = fields[k - 1] if len(fields) >= k else ''
                if value.isdigit() and (not values or values[-1][1] != int(value)):
                    values.append((tick, int(value)))
            moves = [(values[i][0], values[i][1] - values[i - 1][1]) for i in range(1, len(values))]
            gift = next((i for i, (_, d) in enumerate(moves) if d == a.credits * 100), None)
            trades = moves[gift + 1:] if gift is not None else moves
            paid, earned = -sum(d for _, d in trades if d < 0), sum(d for _, d in trades if d > 0)
            whose = "player %d's own account" % k if getattr(a, 'mode', 'coop') == 'factions' else 'the account'
            check('money', gift is not None and paid > 0 and earned > 0, '%s: the fixture paid %s; then %s' % (whose,
                ('%d Cr at tick %d' % (a.credits, moves[gift][0])) if gift is not None else 'NOTHING',
                ', '.join('%+.2f Cr at tick %d' % (d / 100, t) for t, d in trades) or 'no move'))
        last = min((max(x[0] for x in clients[k]['applied']) if clients[k]['applied'] else 0) for k in PLAYERS)
        calls = [[x for x in clients[k]['applied'] if x[2] == 'AddTradeToShipQueue' and x[0] <= last] for k in PLAYERS]
        check('replayed', calls[0] == calls[1] and len(calls[0]) == 2 * len(PLAYERS),
              'the %d trade calls ran on both clients at the same ticks: %s' % (len(calls[0]), ', '.join('slot %d at %d' % (s, t) for t, s, _ in calls[0]))
              if calls[0] == calls[1] else 'trade calls differ: client 1 %s, client 2 %s' % (calls[0], calls[1]))


# ---- orders --------------------------------------------------------------------------------------------------------
class Orders:
    """Each player orders a ship of the shared fleet around: fly to a place, explore, patrol, a default behaviour, dock."""
    name = 'orders'
    minutes = 8
    marks = ('arrived', 'docked')
    # Two Argon fighters with pilots that start beside the players (the snapshot's AAO-226 and NLI-119): the fleet
    # fixture hands them to the player faction at the window's start, on every client.
    SHIPS = {1: '0000000000176a13', 2: '0000000000176a74'}
    # The dock order goes to two other ships (Argon police fighters of the sector, ROQ-362 and YME-361): the six
    # fighters beside the players are the snapshot's fixture, whose state the probe samples every step, and that
    # sampling has no docking state in a play session: a fixture fighter that begins to dock stops every client
    # ("native dock controller requires docking state capture", run 10, 17 Nov).
    DOCKERS = {1: '00000000000a56bf', 2: '00000000000a57a0'}
    SECTOR, STATION = '0000000000000729', '0000000000040496'
    # ...and the snapshot's fight between those fighters and six Xenon stays off: a ship under fire keeps an Attack
    # order in front of whatever it is told (run 8, 17 Nov: the fly-to waited behind it).
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (SHIPS[1], SHIPS[2], DOCKERS[1], DOCKERS[2]), 'native_gate_battle_engage=false')
    LIMIT = 14000
    QUEUED = (('explore', 'Explore'), ('patrol', 'Patrol'), ('dock', 'DockAndWait'))
    # the stock menu entry each scripted order stands for: is that click offered to a person in the session?
    ENTRIES = (('move', 'InteractMenu', 'orderMoveWait'), ('explore', 'InteractMenu', 'orderExplore'), ('patrol', 'MapMenu', 'buttonNewOrder'),
               ('behaviour', 'MapMenu', 'buttonDefaultOrderConfirm'), ('dock', 'InteractMenu', 'orderDock'))

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Orders.STATION, help='saved ID of the station the ships are sent to dock at')
        s.add_argument('--metres', type=int, default=20000, help='how far the first order sends each ship')

    @staticmethod
    def chain(k, a):
        ship, sector, docker = Orders.SHIPS[k], Orders.SECTOR, Orders.DOCKERS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
        ] + [('entry_' + name, 'op', 'menu_entry', menu, function) for name, menu, function in Orders.ENTRIES] + [
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
            ('look_cleared', 'op', 'ship_look', ship),
            ('move', 'op', 'move_by', ship, sector, a.metres if k == 1 else -a.metres, 0, a.metres),
            ('move_queued', 'poll', 'MoveWait/', 10, 300, 'ship_look', ship),
            ('arrived', 'poll', '^near=true', 30, 3600, 'ship_arrived', ship, 2000),
            ('explore', 'op', 'explore', ship, sector),
            ('explore_queued', 'poll', 'Explore/', 10, 300, 'ship_look', ship),
            ('patrol', 'op', 'q_patrol', ship, sector),
            ('patrol_queued', 'poll', 'Patrol/', 10, 300, 'ship_look', ship),
            ('behaviour', 'op', 'behaviour', ship, 'Patrol', sector),
            ('behaviour_wait', 'wait', 30),
            ('behaviour_planned', 'op', 'ship_look', ship),
            ('behaviour_confirm', 'op', 'behaviour_confirm', ship),
            ('behaviour_set', 'try', 'default=Patrol', 10, 300, 'ship_look', ship),
            ('clear_again', 'op', 'clear', ship),
            ('look_end', 'op', 'ship_look', ship),
            ('docker_start', 'op', 'ship_look', docker),
            ('docker_clear', 'op', 'clear', docker),
            ('settle_again', 'wait', 30),
            ('dock', 'op', 'dock', docker, a.station),
            ('dock_queued', 'try', 'DockAndWait/', 10, 300, 'ship_look', docker),
            ('docked', 'try', 'docked=true', 60, 9000, 'ship_look', docker),
            ('docker_end', 'op', 'ship_look', docker),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', ship) for ship in (Orders.SHIPS[1], Orders.SHIPS[2], Orders.DOCKERS[1], Orders.DOCKERS[2])]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Orders.LIMIT, Orders.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            start = last_answer(c, 'look_start')
            text = start['text'] if start else ''
            check('fleet', rig.field(text, 'owner') == 'player' and rig.field(text, 'pilot') not in (None, '0'),
                  "player %d's ship: %s" % (k, text[:170] or 'no row'))
            for name, menu, function in Orders.ENTRIES:
                entry = last_answer(c, 'entry_' + name)
                opened = bool(entry) and entry['text'].startswith('open')
                check('offered', opened, 'player %d: %s (%s.%s) is %s' % (k, name, menu, function, 'open to a person on this client' if opened else
                      'REFUSED to a person in this session (%s)' % (entry['text'] if entry else 'no row')))
            move, there = last_answer(c, 'move'), last_answer(c, 'arrived', 'near=true')
            check('moved', bool(there), 'player %d: %s' % (k, 'the ship reached the place (%s) at tick %d, %s m off' %
                  (rig.field(move['text'], 'to') if move else '?', there['tick'], rig.field(there['text'], 'distance')) if there else
                  'the ship never got there (%s; %s)' % (move['text'][:90] if move else 'no order row', (answers(c, 'arrived') or [{'text': 'no row'}])[-1]['text'])))
            for name, order in Orders.QUEUED:
                asked, row = last_answer(c, name), last_answer(c, name + '_queued')
                queued = bool(row) and order + '/' in row['text']
                check('queued', queued, "player %d: %s %s" % (k, order, 'in the queue of the ship at tick %d (%s)' % (row['tick'], rig.field(row['text'], 'orders')) if queued else
                      'never in the queue (the call answered %s; %s)' % (asked['text'][:60] if asked else 'nothing', rig.field((answers(c, name + '_queued') or [{'text': ''}])[-1]['text'], 'orders'))))
            row = last_answer(c, 'behaviour_set')
            done = bool(row) and 'default=Patrol' in row['text']
            asked, confirmed = last_answer(c, 'behaviour'), last_answer(c, 'behaviour_confirm')
            seen = [x for x in answers(c, 'behaviour_set') if 'default=' in x['text']]
            check('behaviour', done, 'player %d: %s' % (k, 'the default order is Patrol at tick %d' % row['tick'] if done else
                  'the default order stayed %s (the new default order answered %s, the confirm %s)' % (
                      rig.field(seen[-1]['text'], 'default') if seen else '?', asked['text'][:40] if asked else 'nothing', confirmed['text'][:40] if confirmed else 'nothing')))
            start = last_answer(c, 'docker_start')
            text = start['text'] if start else ''
            check('fleet', rig.field(text, 'owner') == 'player' and rig.field(text, 'pilot') not in (None, '0'),
                  "player %d's second ship (for the dock order): %s" % (k, text[:170] or 'no row'))
            rows = [x for x in answers(c, 'docked') if 'docked=' in x['text']]
            done = bool(rows) and 'docked=true' in rows[-1]['text']
            check('docked', done, "player %d: %s" % (k, 'the ship docked at tick %d' % rows[-1]['tick'] if done else
                  'the ship did not dock (%s)' % (rows[-1]['text'][:170] if rows else 'no row')))


# ---- crew ----------------------------------------------------------------------------------------------------------
class Crew:
    """Each player fires a crew member of a fleet ship, fires its captain, promotes a crew member, then hires a person at a station."""
    name = 'crew'
    minutes = 9
    marks = ('fired', 'captain', 'hired_look')
    # Two Argon fighters of the sector that are not the snapshot's fixture (ROQ-362 on police duty: a pilot, a marine
    # and a service crew member; RVS-616 on patrol: a pilot and two service crew). The fleet fixture hands them to the
    # player faction at the window's start, on every client.
    SHIPS = {1: '00000000000a56bf', 2: '00000000000a7949'}
    WHARF = '000000000001b5af'          # AVK-777: S docks and people for hire
    # ...and the shipyard NLN-075 for player 2: at the wharf its ship stays off its granted dock while player 1 is
    # docked there (three runs of 17 Nov; the cause is open)
    YARD = '000000000001451a'
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 15000

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Crew.WHARF, help='saved ID of the station player 1 docks at to hire')
        s.add_argument('--station2', default=Crew.YARD, help="saved ID of the station player 2 docks at to hire")
        s.add_argument('--credits', type=int, default=5000000, help='money the fixture adds to the account before the run')
        s.add_argument('--choice', type=int, default=1, help="the conversation's choice that is 'Hire'")
        # Conversations of players 2..N (native_gate_conversation_slots, a session default since 19 Nov): player 2 hires
        # through its own conversation; each player talks when nobody is in one (X4 has one at a time) and ends it after
        # the hire. --no-conversations: the default off, player 2's hire refused as before (--conversations: kept).
        s.add_argument('--conversations', dest='conversations', action='store_true', default=True, help=argparse.SUPPRESS)
        s.add_argument('--no-conversations', dest='conversations', action='store_false',
                       help="conversation owners off (native_gate_conversation_slots=false): player 2's hire is refused, as before 19 Nov")

    @staticmethod
    def more_sets(a):
        return [] if a.conversations else ['native_gate_conversation_slots=false']

    @staticmethod
    def chain(k, a):
        ship, station = Crew.SHIPS[k], (a.station if k == 1 else a.station2)
        # with conversation owners: talk when the world's one conversation is free, check it is this player's, end it
        # (the menus of another player's conversation open on every client for now: what is open is read, then closed
        # as a person closes a menu that came up by itself)
        free = [('free', 'poll', 'owner=0 .*manager=1%.0 ', 30, 6000, 'conversation_look'),
                ('stray', 'op', 'menu_look', 'MapMenu'), ('stray_close', 'op', 'menu_close', 'MapMenu'),
                ('stray_wait', 'wait', 30)] if a.conversations else []
        owned = [('owned', 'try', 'owner=%d ' % k, 5, 150, 'conversation_look')] if a.conversations else []
        bye = [('bye', 'op', 'conv_cancel'), ('bye_wait', 'wait', 60), ('bye_look', 'op', 'conversation_look'),
               # the other player's conversation held back on this screen too (it may come after this player's)
               ('screen_end', 'try', 'dialogs=[1-9]%d*/[1-9]', 30, 3600, 'conversation_look')] if a.conversations else []
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('crew_fire', 'op', 'crew_fire', ship, 'service'),                  # the crew page's "Fire" on a crew member
            ('fired', 'try', 'people=1/', 10, 600, 'ship_look', ship),
            ('captain_fire', 'op', 'captain_fire', ship),                       # "Fire" on the pilot
            ('no_captain', 'try', ' pilot=0 ', 10, 900, 'ship_look', ship),
            ('promote', 'op', 'crew_promote', ship),                            # "Promote best crew member to captain"
            ('captain', 'try', ' pilot=[1-9]', 10, 1800, 'ship_look', ship),
            ('look_promoted', 'op', 'ship_look', ship),
            # hiring: dock, comm a person of the station who can be hired, the 'Hire' choice, the map's hire menu, its
            # Hire button with the fleet ship and the role
            ('dock', 'until', '^docked', 'dock_station', station, 9000),
            ('settle', 'wait', 240),
            ('money_start', 'op', 'account'),
        ] + free + [
            ('talk', 'op', 'hire_talk', station),
        ] + owned + [
            ('talk_wait', 'wait', 90),
            ('choice', 'op', 'dialog', a.choice),
            ('hire_menu', 'try', 'shown=true mode=hire', 5, 300, 'menu_look', 'MapMenu'),
            ('hire', 'op', 'hire_confirm', ship, 'service'),
            ('hired_wait', 'wait', 600),
            ('hired_look', 'op', 'ship_look', ship),
            ('money_hired', 'op', 'account'),
        ] + bye

    @staticmethod
    def watch(a):
        return [('ship_look', Crew.SHIPS[1]), ('ship_look', Crew.SHIPS[2])]

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2), (40, 'wallet', a.credits)]
        return [kit + [(60 + 30 * (k - 1), 'chain', Crew.LIMIT, Crew.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def people(text):
        """How many people a ship_look row lists, or None."""
        m = re.search(r'people=(\d+)/', text or '')
        return int(m.group(1)) if m else None

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]

            def shown(name):
                rows = [x for x in answers(c, name) if x['text'] != 'gave_up']
                return rows[-1]['text'][:170] if rows else 'no row'

            def held(name, pattern):
                rows = [x for x in answers(c, name) if x['ok'] and re.search(pattern, x['text'])]
                return rows[-1] if rows else None

            start = last_answer(c, 'look_start')
            text = start['text'] if start else ''
            before, crew = rig.field(text, 'pilot'), Crew.people(text)
            check('fleet', rig.field(text, 'owner') == 'player' and before not in (None, '0') and (crew or 0) >= 2,
                  "player %d's ship (a pilot and two crew wanted): %s" % (k, text[:200] or 'no row'))
            row = held('fired', r'people=1/')
            check('fired', bool(row), 'player %d: %s' % (k, 'the service crew member was fired at tick %d (%s -> %s people)' % (row['tick'], crew, Crew.people(row['text'])) if row else
                  'the crew member stayed (fire answered %s; ship %s)' % (shown('crew_fire'), shown('fired'))))
            row = held('no_captain', r' pilot=0 ')
            check('captain', bool(row), 'player %d: %s' % (k, 'the captain was fired, the ship has no pilot at tick %d' % row['tick'] if row else
                  'the captain stayed (fire answered %s; ship %s)' % (shown('captain_fire'), shown('no_captain'))))
            row = held('captain', r' pilot=[1-9]')
            after = rig.field(row['text'], 'pilot') if row else None
            done = bool(row) and after != before
            check('promoted', done, 'player %d: %s' % (k, 'a crew member is the captain at tick %d (pilot %s, was %s; %s people left)' % (row['tick'], after, before, Crew.people(row['text'])) if done else
                  'nobody new became captain (promote answered %s; ship %s)' % (shown('promote'), shown('captain'))))
            docked = last_answer(c, 'dock', 'docked')
            check('docked', bool(docked), 'player %d at the station: %s' % (k, 'tick %d' % docked['tick'] if docked else shown('dock')))
            was, now = (Crew.people((last_answer(c, x) or {'text': ''})['text']) for x in ('look_promoted', 'hired_look'))
            done = was is not None and now is not None and now == was + 1
            check('hired', done, 'player %d: %s' % (k, 'a person of the station is aboard the ship (%d -> %d people; talked to %s)' % (was, now, shown('talk')) if done else
                  'nobody hired (%s -> %s people): talk %s; choice %s; hire menu %s; Hire %s' % (was, now, shown('talk'), shown('choice'), shown('hire_menu'), shown('hire'))))
            if a.conversations:
                # the owner's screen (lockstep_conversation_owner.h, 19 Nov): each client showed its own conversation's
                # dialog and menu and held back the other player's (the status counters: shown/hidden)
                def full(name):
                    rows = [x for x in answers(c, name) if x['text'] != 'gave_up']
                    return rows[-1]['text'] if rows else ''
                look = full('screen_end') if 'dialogs=' in full('screen_end') else full('bye_look')
                screen = re.search(r'dialogs=(\d+)/(\d+) menus=(\d+)/(\d+)', look)
                if screen:
                    ds, dh, ms, mh = (int(x) for x in screen.groups())
                    check('screen', ds > 0 and dh > 0 and ms > 0 and mh > 0,
                          "player %d's client: dialogs shown %d, held back %d; conversation menus shown %d, held back %d "
                          "(its own shown, the other player's held back)" % (k, ds, dh, ms, mh))
                stray = shown('stray')
                if 'shown=true' in stray:
                    check.note('stray', "player %d's client had a menu of another player's conversation open before talking: %s" % (k, stray[:100]))
                mine = held('owned', r'owner=%d ' % k)
                check('talked', bool(mine), 'player %d: %s' % (k, "the conversation was this player's from tick %d (%s)" % (mine['tick'], mine['text'][:120]) if mine else
                      "the conversation was not this player's (free %s; talk %s; owner %s)" % (shown('free')[:120], shown('talk'), shown('owned')[:120])))
            paid = [last_answer(c, name) for name in ('money_start', 'money_hired')]
            if all(paid):
                check.note('fee', 'player %d: the account read %s before and %s after the hire (one wallet for both players)' % (k, paid[0]['text'], paid[1]['text']))


# ---- ship purchase -------------------------------------------------------------------------------------------------
class ShipBuy:
    """Each player buys a ship at a wharf and waits for it to be built."""
    name = 'shipbuy'
    minutes = 10
    marks = ('ordered', 'built')
    WHARF, MACRO, PRICE = '000000000001b5af', 'ship_arg_s_scout_01_a_macro', 150000
    sets = ()
    LIMIT = 16000

    @staticmethod
    def options(s):
        s.add_argument('--station', default=ShipBuy.WHARF, help='saved ID of the wharf or shipyard')
        s.add_argument('--macro', default=ShipBuy.MACRO, help='the ship to buy')
        s.add_argument('--price', type=int, default=ShipBuy.PRICE, help='credits paid for each ship')
        s.add_argument('--credits', type=int, default=1000000, help='money the fixture adds to the account before the run')

    @staticmethod
    def ship_name(k):
        return 'X4LAN_Bought_%d' % k

    @staticmethod
    def chain(k, a):
        name = ShipBuy.ship_name(k)
        return [
            ('fleet_start', 'op', 'fleet_look'),
            ('money_start', 'op', 'account'),
            ('queue_start', 'op', 'build_look', a.station),
            # the ship configuration's Confirm at the wharf: pay, order the build with the station's own preset
            ('order', 'op', 'build', 'buy', a.station, a.macro, a.price, name),
            ('ordered', 'poll', a.macro, 10, 600, 'build_look', a.station),
            ('order_wait', 'wait', 30),
            ('money_ordered', 'op', 'account'),
            # the ship is the player's from the order on; it is built when the wharf's list no longer holds a task
            ('built', 'try', 'building=0 queued=0', 60, 14000, 'build_look', a.station),
            ('fleet_end', 'op', 'fleet_look'),
            ('ship_end', 'op', 'fleet_look'),
        ]

    @staticmethod
    def watch(a):
        return [('fleet_look',), ('build_look', a.station)]

    @staticmethod
    def plan(a):
        return [[(40, 'wallet', a.credits), (90 + 300 * (k - 1), 'chain', ShipBuy.LIMIT, ShipBuy.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]

            def shown(name):
                rows = answers(c, name)
                return rows[-1]['text'][:200] if rows else 'no row'

            order, queued = last_answer(c, 'order'), last_answer(c, 'ordered')
            token = order['text'].split(' ')[0] if order else ''
            # the replayed purchase of this player: X4's build task ID, the same on both clients at the same tick
            tasks = [[x for x in clients[n]['built'] if x[1] == k and x[2].startswith('AddBuildTask6=')] for n in PLAYERS]
            paid = [[x for x in clients[n]['built'] if x[1] == k and x[2].startswith('TransferPlayerMoneyTo(')] for n in PLAYERS]
            done = bool(tasks[0]) and tasks[0] == tasks[1] and tasks[0][0][2] != 'AddBuildTask6=0' and bool(paid[0]) and paid[0] == paid[1] and bool(queued)
            check('ordered', done, 'player %d: %s' % (k, 'paid and ordered on both clients at tick %d (%s, %s); the wharf: %s' %
                  (tasks[0][0][0], paid[0][0][2], tasks[0][0][2], queued['text'][:90]) if done else
                  'no build task on both clients (the order answered %s; client 1 %s, client 2 %s; the wharf: %s)' % (token or 'nothing', tasks[0][:1], tasks[1][:1], shown('ordered'))))
            paid = [last_answer(c, name) for name in ('money_start', 'money_ordered')]
            if all(paid):
                check.note('price', 'player %d: the account read %s before and %s after its order (one wallet for both players)' % (k, paid[0]['text'], paid[1]['text']))
            rows = [x for x in answers(c, 'built') if 'building=' in x['text']]
            fleet = last_answer(c, 'fleet_end')
            done = bool(rows) and 'building=0 queued=0' in rows[-1]['text'] and bool(fleet) and ShipBuy.ship_name(k) in fleet['text']
            before = rig.field((last_answer(c, 'fleet_start') or {'text': ''})['text'], 'ships')
            check('built', done, 'player %d: %s' % (k, 'the wharf finished at tick %d and the ship %s is in the fleet (%s ships before, %s now)' %
                  (rows[-1]['tick'], ShipBuy.ship_name(k), before, rig.field(fleet['text'], 'ships')) if done else
                  'the ship was not built in time (the wharf: %s; the fleet: %s)' % (rows[-1]['text'][:150] if rows else 'no row', fleet['text'][:150] if fleet else 'no row')))


# ---- refit ---------------------------------------------------------------------------------------------------------
class Refit:
    """Each player docks at a wharf and has its ship refitted with the wharf's high preset."""
    name = 'refit'
    minutes = 10          # --in-turn wants --minutes 11
    # ...and 'stall': the ship standing 300-349 m off its dock with the grant (the wharf's second pad, 19-20 Nov)
    marks = ('ordered', 'refitted', ('stall', 'dock', r'^stage=granted .*dock_gap=3[0-4]\d\b'), ('hop_up', 'dock', r'^hop_point '),
             ('hop_end', 'dock', r'^hop_(end|stop) '), ('quickdock', 'dock', r'^quickdock='), ('settle_end', 'dock', r'^settle_end '))
    WHARF, PRICE = '000000000001b5af', 200000
    sets = ()
    LIMIT = 19000
    # The hop to the wharf's second pad, in that pad's frame (y up from the pad, z towards the station's centre; 'here':
    # the ship's own value): the pads of AVK-777 lie in a row inside the open frame of its build module, with beams over
    # them. The first pad is at the row's end and its approach (runs of 20 Nov) came in from beyond the end of the
    # module, 270 m up, down to 105 m and along the row 65 m over the pads, and its autopilot ended 56 m over the pad,
    # where X4's docking took it in; the points are that path, 40 m short of the first pad, and that last place over the
    # second pad (then the dock key; run 20261120-012919 flew the path to 106 m of the pad, and the approach autopilot
    # from there flew the ship back out along the row).
    HOP_ROUTE = (('here', 500, 'here'), (-640, 500, 150), (-640, 270, 150), (-254, 105, -78), (-79, 65, -48), (-10, 56, -47))

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Refit.WHARF, help='saved ID of the wharf or equipment dock')
        s.add_argument('--price', type=int, default=Refit.PRICE, help='credits paid for each refit')
        s.add_argument('--level', type=float, default=1.0, help="the wharf's preset: 0 minimal .. 1 high")
        s.add_argument('--lead', type=int, default=0, help='this player flies first, the other starts 50 seconds later (0: both at once)')
        s.add_argument('--together', action='store_true', help='both players fly to the wharf at the same time (the default; kept as a word for it)')
        s.add_argument('--in-turn', action='store_true',
                       help='player 2 goes when player 1 has undocked and flown clear. It is sent to the second dock all the same '
                            '(runs of 18 Nov), so this only takes longer; kept for looking at that fault')
        s.add_argument('--credits', type=int, default=1000000, help='money the fixture adds to the account before the run')
        s.add_argument('--no-detour', action='store_true',
                       help="no detour to the dock's own face when the dock autopilot stalls (the second ship then stays "
                            'parked on the near side, as on 17-19 Nov: the police ship hunt reproduces with it; no hop either)')
        s.add_argument('--no-hop', action='store_true',
                       help='no hop over the module when the approach stalls within a kilometre of the dock (the second ship '
                            "then stays 300 m off the wharf's second pad, against the module's wall, as on 19-20 Nov)")

    @staticmethod
    def chain(k, a):
        dock = ('dock', 'until', '^docked', 'dock_station', a.station, 9000) + ((False, False, 0, 0) if a.no_detour else
                                                                                (False, False, True, 0) if a.no_hop else
                                                                                (False, False, True, Refit.HOP_ROUTE))
        # one after the other: player 2 waits until player 1's ship has docked and has left again
        turn = [('first_docked', 'try', 'docked=true', 60, 9000, 'ship_look', 1),
                ('first_away', 'try', 'docked=false', 60, 9000, 'ship_look', 1),
                ('first_gone', 'wait', 900)] if k == 2 and a.in_turn else []
        return turn + [
            dock,
            ('settle', 'wait', 120),
            ('fit_start', 'op', 'fit_look', k),
            ('money_start', 'op', 'account'),
            # the dock menu's "Upgrade / repair ship", the configuration's Confirm: pay, order the refit of the docked ship
            ('order', 'op', 'build', 'refit', a.station, k, a.price, a.level),
            ('ordered', 'try', 'building=[1-9]', 10, 600, 'build_look', a.station),
            # the own ship's order queue: X4 gives it an Equip order, which the wharf's refit start reads
            # (aiscripts/build.shiptrader.xml; tools/dev/native_gate_player_refit.xml); the refit call reaches the wharf
            # a few ticks after the build_look above can already answer (the other player's build)
            ('ship_ordered', 'try', 'Equip', 10, 900, 'ship_look', k),
            ('money_ordered', 'op', 'account'),
            ('refitted', 'try', 'building=0 queued=0', 60, 12000, 'build_look', a.station),
            ('fit_end', 'op', 'fit_look', k),
            ('undock_ready', 'poll', '^granted', 10, 900, 'undock_check'),
            ('undock', 'op', 'undock'),
            ('undocked', 'poll', 'docked=false', 30, 1800, 'foot_where'),
            # ...and away from the pad, so the ship does not hover over it for the rest of the run
            ('thrust_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('thrust', 'wait', 300),
            ('thrust_off', 'op', 'input', 'state', ACCELERATE, 0),
        ]

    @staticmethod
    def watch(a):
        return [('fit_look', 1), ('fit_look', 2), ('build_look', a.station)]

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2), (40, 'wallet', a.credits)]
        # the wharf's queued builds and the parts of its start test, every 1,500 ticks once the refits can be ordered
        why = [(t, 'refit_why', a.station) for t in range(4500, Refit.LIMIT, 1500)]
        return [kit + why + [(60 + 30 * (k - 1) + (1500 if a.lead and not a.in_turn and k != a.lead else 0), 'chain', Refit.LIMIT, Refit.chain(k, a))]
                for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]

            def shown(name):
                rows = answers(c, name)
                return rows[-1]['text'][:200] if rows else 'no row'

            docked = last_answer(c, 'dock', 'docked')
            check('docked', bool(docked), 'player %d at the wharf: %s' % (k, 'tick %d' % docked['tick'] if docked else shown('dock')))
            detours = [x['text'][:220] for x in answers(c, 'dock') if x['text'].startswith(('detour ', 'detour_end'))]
            if detours:
                check.note('detour', 'player %d: the dock autopilot stalled; %s' % (k, ' / '.join(detours)))
            hops = [x['text'][:220] for x in answers(c, 'dock') if x['text'].startswith(('hop ', 'hop_point', 'hop_end', 'hop_stop', 'quickdock=',
                                                                                          'settle_end'))]
            if hops:
                check.note('hop', 'player %d: flown by its keys over to the dock; %s' % (k, ' / '.join(hops)))
            order, queued = last_answer(c, 'order'), last_answer(c, 'ordered')
            tasks = [[x for x in clients[n]['built'] if x[1] == k and x[2].startswith('AddBuildTask6=')] for n in PLAYERS]
            done = bool(tasks[0]) and tasks[0] == tasks[1] and tasks[0][0][2] != 'AddBuildTask6=0'
            check('ordered', done, 'player %d: %s' % (k, 'the refit was ordered on both clients at tick %d (%s); the wharf: %s' %
                  (tasks[0][0][0], tasks[0][0][2], queued['text'][:100] if queued else '?') if done else
                  'no refit task on both clients (the order answered %s; client 1 %s, client 2 %s; the wharf: %s)' %
                  (order['text'][:80] if order else 'nothing', tasks[0][:1], tasks[1][:1], shown('ordered'))))
            first, last = last_answer(c, 'fit_start'), last_answer(c, 'fit_end')
            changed = bool(first) and bool(last) and first['text'] != last['text']
            check('refitted', changed, 'player %d: %s' % (k, 'the equipment changed: %s -> %s' % (first['text'][:150], last['text'][:150]) if changed else
                  'the equipment is as before (%s; the wharf: %s)' % (first['text'][:150] if first else 'no row', shown('refitted'))))
            away = last_answer(c, 'undocked')
            away = away if away and 'docked=false' in away['text'] else None
            check('undocked', bool(away), 'player %d: %s' % (k, 'flew off the wharf at tick %d' % away['tick'] if away else 'did not undock after the refit (%s)' % shown('undock_ready')))


class RefitOrder:
    """Each player orders a refit at the wharf for a fleet ship out in space; X4's own pilot flies it in and docks it."""
    name = 'refitorder'
    minutes = 10
    marks = ('equip', 'docked', 'refitted')
    # Two Argon fighters of the sector with their pilots (ROQ-362 and RVS-616), handed to the player faction by the
    # fleet fixture. A ship nobody of the players flies is refitted as a person does it from the map: the ship selected,
    # the wharf's "Upgrade", the configuration's Confirm. X4 gives the ship its 'Equip' order with the build task
    # (order.build.equip: fly there, DockAndWait, ask the station), and the wharf refits it once it is docked.
    SHIPS = {1: '00000000000a56bf', 2: '00000000000a7949'}
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 19000

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Refit.WHARF, help='saved ID of the wharf or equipment dock')
        s.add_argument('--price', type=int, default=Refit.PRICE, help='credits paid for each refit')
        s.add_argument('--level', type=float, default=1.0, help="the wharf's preset: 0 minimal .. 1 high")
        s.add_argument('--credits', type=int, default=1000000, help='money the fixture adds to the account before the run')

    @staticmethod
    def chain(k, a):
        ship = RefitOrder.SHIPS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('fit_start', 'op', 'fit_look', ship),
            ('entry_upgrade', 'op', 'menu_entry', 'InteractMenu', 'buttonUpgrade'),
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
            ('money_start', 'op', 'account'),
            # the ship configuration's Confirm for a ship that is not at the wharf: pay, add the build task for it
            ('order', 'op', 'build', 'refit', a.station, ship, a.price, a.level),
            ('equip', 'try', 'orders=[^ ]*Equip/', 10, 600, 'ship_look', ship),       # X4's Equip order on the ship
            ('queued', 'try', '=[1-9]:', 10, 600, 'build_look', a.station),
            ('money_ordered', 'op', 'account'),
            ('docked', 'poll', 'docked=true', 60, 10000, 'ship_look', ship),
            ('refitted', 'try', 'building=0 queued=0', 60, 12000, 'build_look', a.station),
            ('fit_end', 'op', 'fit_look', ship),
            # the Equip order ends with the build; X4 undocks the ship for what comes next (orders.base)
            ('undocked', 'try', 'docked=false', 30, 1800, 'ship_look', ship),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', RefitOrder.SHIPS[1]), ('ship_look', RefitOrder.SHIPS[2]), ('fit_look', RefitOrder.SHIPS[1]),
                ('fit_look', RefitOrder.SHIPS[2]), ('build_look', a.station)]

    @staticmethod
    def plan(a):
        kit = [(40, 'wallet', a.credits)]
        return [kit + [(120 + 30 * (k - 1), 'chain', RefitOrder.LIMIT, RefitOrder.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            text = fleet_check(check, c, k, 'look_start', 'ship')
            check('away', rig.field(text, 'docked') == 'false', "player %d's ship is out in space at the start (%s)" % (k, rig.field(text, 'at')))
            entry_checks(check, c, k, (('upgrade', 'InteractMenu', 'buttonUpgrade'),))
            order = last_answer(c, 'order')
            tasks = [[x for x in clients[n]['built'] if x[1] == k and x[2].startswith('AddBuildTask6=')] for n in PLAYERS]
            done = bool(tasks[0]) and tasks[0] == tasks[1] and tasks[0][0][2] != 'AddBuildTask6=0'
            check('ordered', done, 'player %d: %s' % (k, 'the refit was ordered on both clients at tick %d (%s); the wharf: %s' %
                  (tasks[0][0][0], tasks[0][0][2], shown(c, 'queued', 100)) if done else
                  'no refit task on both clients (the order answered %s; client 1 %s, client 2 %s)' %
                  (order['text'][:80] if order else 'nothing', tasks[0][:1], tasks[1][:1])))
            row = held(c, 'equip', r'orders=[^ ]*Equip/')
            check('equip', bool(row), 'player %d: %s' % (k, "X4 gave the ship its Equip order at tick %d (%s)" % (row['tick'], rig.field(row['text'], 'orders')) if row else
                  'no Equip order on the ship (%s)' % rig.field(shown(c, 'equip', 600), 'orders')))
            docked = held(c, 'docked', r'docked=true')
            check('docked', bool(docked), 'player %d: %s' % (k, "the ship's pilot docked it at the wharf at tick %d (pad %s)" % (docked['tick'], rig.field(docked['text'], 'bay')) if docked else
                  'the ship did not dock (%s)' % shown(c, 'docked')))
            first, last = last_answer(c, 'fit_start'), last_answer(c, 'fit_end')
            changed = bool(first) and bool(last) and first['text'] != last['text']
            check('refitted', changed, 'player %d: %s' % (k, 'the equipment changed: %s -> %s' % (first['text'][:150], last['text'][:150]) if changed else
                  'the equipment is as before (%s; the wharf: %s)' % (first['text'][:150] if first else 'no row', shown(c, 'refitted'))))
            away = held(c, 'undocked', r'docked=false')
            check.note('undocked', 'player %d: %s' % (k, 'X4 undocked the ship at tick %d after the refit' % away['tick'] if away else
                       'the ship is still docked (%s)' % shown(c, 'undocked', 120)))
            paid = [last_answer(c, name) for name in ('money_start', 'money_ordered')]
            if all(paid):
                check.note('price', 'player %d: the account read %s before and %s after its order (one wallet for both players)' % (k, paid[0]['text'], paid[1]['text']))


# ---- a menu open on one client -------------------------------------------------------------------------------------
class MapOpen:
    """One player opens the map and leaves it open; nobody does anything else (does an open menu change the simulation?)."""
    name = 'mapopen'
    minutes = 3
    marks = ('open_look',)
    sets = ('native_gate_world_hash_stride=300', 'native_gate_world_pages_window={300,5400}')
    LIMIT = 5000

    @staticmethod
    def options(s):
        s.add_argument('--who', type=int, default=2, help='the player whose client opens the menu')
        s.add_argument('--menu', default='MapMenu')
        s.add_argument('--ticks', type=int, default=3000, help='how long it stays open')

    @staticmethod
    def chain(k, a):
        if k != a.who:
            return [('idle', 'wait', 600 + a.ticks + 300)]
        return [
            ('before', 'wait', 600),
            ('open', 'op', 'menu_open', a.menu),
            ('open_wait', 'wait', 60),
            ('open_look', 'op', 'menu_look', a.menu),
            ('held', 'wait', a.ticks),
            ('held_look', 'op', 'menu_look', a.menu),
            ('close', 'op', 'menu_close', a.menu),
            ('after', 'wait', 240),
            ('closed_look', 'op', 'menu_look', a.menu),
        ]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', MapOpen.LIMIT, MapOpen.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        c = clients[a.who]
        shown, held = last_answer(c, 'open_look'), last_answer(c, 'held_look')
        check('open', bool(shown) and 'shown=true' in shown['text'], "player %d's %s: %s" % (a.who, a.menu, shown['text'] if shown else 'no row'))
        check('held', bool(held) and 'shown=true' in held['text'], "still open %d ticks later: %s" % (a.ticks, held['text'] if held else 'no row'))


class ConvMenu:
    """Player 1 talks to a person of the wharf (the crew test's comm after docking: the world's one conversation, player
    1's). While it runs, player 2 presses Escape, Escape again, then opens the map as its key does and closes it. Each
    of those opens a menu through Lua's OpenMenu, where X4 cancels a running conversation unless told to keep it. Player
    1's conversation must go on on both clients through all of it and the clients stay in sync
    (lockstep_conversation_cancel.h); player 1 then ends it.
    Escape is what X4's key runs on the menu on screen: in flight that is the top-level menu (opened at the seating), whose
    closeElement calls onCloseElement('back', its layer 2), which closes it and opens OptionsMenu by
    Helper.closeMenuAndOpenNewMenu; the second Escape is OptionsMenu's onCloseElement('back'). (Escape posted to the
    window by messages, tools/dev/ui_window_input.py, did not reach X4's menus in flight: 3 Dec, no menu event.)"""
    name = 'convmenu'
    minutes = 7
    marks = ('talking', 'esc_look', 'map_look', 'still')
    sets = ('native_gate_world_hash_stride=300',)
    LIMIT = 13000
    TALKING = r'owner=1 .*manager=(?!1\.0)'      # player 1's conversation, the manager not idle

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Crew.WHARF, help='saved ID of the station player 1 docks at to talk')
        s.add_argument('--hold', type=int, default=2400, help='ticks player 1 keeps the conversation after it started')

    @staticmethod
    def chain(k, a):
        if k == 1:
            return [
                ('dock', 'until', '^docked', 'dock_station', a.station, 9000),
                ('settle', 'wait', 240),
                ('free', 'poll', 'owner=0 .*manager=1%.0 ', 30, 6000, 'conversation_look'),
                ('talk', 'op', 'hire_talk', a.station),
                ('owned', 'try', 'owner=1 ', 5, 150, 'conversation_look'),
                ('talking', 'op', 'conversation_look'),
                ('hold', 'wait', a.hold),
                ('still', 'op', 'conversation_look'),
                ('bye', 'op', 'conv_cancel'),
                ('bye_wait', 'wait', 90),
                ('bye_look', 'op', 'conversation_look'),
            ]
        return [
            ('wait_talk', 'poll', 'owner=1 ', 30, 12000, 'conversation_look'),
            ('before_look', 'op', 'menus_shown'),
            ('esc', 'op', 'menu_call', 'TopLevelMenu', 'onCloseElement', 'back', 2),   # Escape on the top-level menu
            ('esc_wait', 'wait', 150),
            ('esc_look', 'op', 'menus_shown'),
            ('esc_conv', 'op', 'conversation_look'),
            ('esc2', 'op', 'menu_call', 'OptionsMenu', 'onCloseElement', 'back'),      # ...and Escape on the options menu
            ('esc2_wait', 'wait', 150),
            ('esc2_look', 'op', 'menus_shown'),
            ('map', 'op', 'menu_open', 'MapMenu'),
            ('map_wait', 'wait', 90),
            ('map_look', 'op', 'menu_look', 'MapMenu'),
            ('map_conv', 'op', 'conversation_look'),
            ('map_held', 'wait', 450),
            ('map_close', 'op', 'menu_close', 'MapMenu'),
            ('after', 'wait', 120),
            ('after_conv', 'op', 'conversation_look'),
        ]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2)]
        return [kit + [(60 + 30 * (k - 1), 'chain', ConvMenu.LIMIT, ConvMenu.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        c1, c2 = clients[1], clients[2]

        def text(c, name):
            row = last_answer(c, name)
            return row['text'] if row else 'no row'
        owned = [x for x in answers(c1, 'owned') if x['ok'] and 'owner=1 ' in x['text']]
        check('talked', bool(owned), "player 1's conversation from tick %s" % (owned[-1]['tick'] if owned else 'never (talk %s)' % text(c1, 'talk')))
        esc = text(c2, 'esc_look')
        check('escape', 'OptionsMenu' in esc and 'OptionsMenu' not in text(c2, 'before_look'),
              "player 2's Escape: %s, %s (before %s; after the second Escape %s)" % (
                  text(c2, 'esc').strip(), esc.strip(), text(c2, 'before_look').strip(), text(c2, 'esc2_look').strip()))
        check('map', 'shown=true' in text(c2, 'map_look'), "player 2's map: %s" % text(c2, 'map_look')[:120])
        for name, label in (('esc_conv', 'after the Escape'), ('map_conv', 'with the map open'), ('after_conv', 'after the map')):
            t = text(c2, name)
            check(name, re.search(ConvMenu.TALKING, t) is not None, "player 1's conversation on client 2 %s: %s" % (label, t[:150]))
        t = text(c1, 'still')
        check('still', re.search(ConvMenu.TALKING, t) is not None, "player 1's conversation on client 1 after player 2's menus: %s" % t[:150])
        m = re.search(r' cancel=\S+', text(c2, 'after_conv'))
        check.note('guard', "client 2's menu-open cancels: %s (installed/kept/refused/passed:why)" % (m.group(0).strip() if m else 'no status'))


class MapDrag:
    """One player opens the map and pans and zooms it for ten minutes, then a fullscreen menu (the player information)
    with the pointer moving over it; the other player plays on (native_gate_ui_frames: the map and the menus in every
    drawn frame). The pans are drags by window messages to that client alone (tools/dev/ui_window_input.py), from the
    run's own loop while the map is shown; the zoom steps are the map's own wheel handlers (onRenderTargetCombinedScroll*),
    out and back in. Run it twice for the A/B: --set "native_gate_ui_frames='observe'" (the measurement without the pass)
    and the default; UI_FRAMES rows of the map's client have the map's picture changes per second and their age."""
    name = 'mapdrag'
    minutes = 14
    marks = ('open_look', 'info_look')
    sets = ('native_gate_world_hash_stride=300',)
    LIMIT = 26000
    state = {}

    @staticmethod
    def options(s):
        s.add_argument('--who', type=int, default=2, help='the player whose client opens the map')
        s.add_argument('--ticks', type=int, default=18000, help='how long the map stays open (ticks)')
        s.add_argument('--info-ticks', type=int, default=2700, help='how long the fullscreen menu stays open afterwards')
        s.add_argument('--zoom-every', type=int, default=120, help='ticks between two wheel steps (out, then back in)')
        s.add_argument('--no-drag', action='store_true', help='no drags (the zoom steps only)')
        s.add_argument('--capture', type=int, default=20, help='seconds of window capture of that client (ffmpeg gfxcapture, one '
                       'frame per window update) a minute into the drags and in the menu phase; 0: none')

    @staticmethod
    def chain(k, a):
        if k != a.who:
            return [('idle', 'wait', 600 + a.ticks + a.info_ticks + 600)]
        return [
            ('before', 'wait', 600),
            ('open', 'op', 'menu_open', 'MapMenu'),
            ('open_wait', 'wait', 90),
            ('open_look', 'op', 'menu_look', 'MapMenu'),
            ('held', 'wait', a.ticks),
            ('held_look', 'op', 'menu_look', 'MapMenu'),
            ('close', 'op', 'menu_close', 'MapMenu'),
            ('closed_wait', 'wait', 120),
            ('info', 'op', 'menu_open', 'PlayerInfoMenu'),
            ('info_wait', 'wait', 90),
            ('info_look', 'op', 'menu_look', 'PlayerInfoMenu'),
            ('info_held', 'wait', a.info_ticks),
            ('info_held_look', 'op', 'menu_look', 'PlayerInfoMenu'),
            ('info_close', 'op', 'menu_close', 'PlayerInfoMenu'),
            ('after', 'wait', 240),
        ]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        start = 60 + 30 * (a.who - 1) + 600 + 120
        end = 60 + 30 * (a.who - 1) + 600 + a.ticks - 60
        zoom = [(start, 'every', 2 * a.zoom_every, end, [('menu_call', 'MapMenu', 'onRenderTargetCombinedScrollDown', 1)]),
                (start + a.zoom_every, 'every', 2 * a.zoom_every, end, [('menu_call', 'MapMenu', 'onRenderTargetCombinedScrollUp', 1)])]
        return [[(60 + 30 * (k - 1), 'chain', MapDrag.LIMIT, MapDrag.chain(k, a))] + (zoom if k == a.who else []) for k in PLAYERS]

    @staticmethod
    def during(a, pids, clients, run_dir):
        """The run loop's hook (every 3 s): while the map is shown on its client, drags across it; once the map's last
        look answered, the pointer over the information menu; ended at that menu's last look (or with the run)."""
        import threading
        state = MapDrag.state
        steps = clients[a.who]['steps']
        if state.get('thread') is None and steps.get('open_look') and not a.no_drag and len(pids) >= a.who:
            state['stop'] = threading.Event()
            state['thread'] = threading.Thread(target=MapDrag.drive, args=(pids[a.who - 1], state, run_dir), daemon=True)
            state['thread'].start()
        if steps.get('held_look'):
            state['phase'] = 'menu'
        if steps.get('info_held_look') and state.get('stop'):
            state['stop'].set()
        # One capture of the map while it is dragged and one of the menu (an independent count of picture changes).
        now = time.time()
        state['run_dir'] = run_dir
        if a.capture and state.get('thread') is not None and len(pids) >= a.who:
            state.setdefault('since', now)
            if 'map' not in state.get('captured', ()) and state.get('phase') != 'menu' and now - state['since'] > 60:
                MapDrag.capture(pids[a.who - 1], run_dir / 'capture-map.md5', a.capture, state, 'map')
                # the map's own area (its sector hexes in the middle of a 1280x720 window): the world drawn behind the map
                # and around it changes in every frame anyway
                MapDrag.capture(pids[a.who - 1], run_dir / 'capture-mapcrop.md5', a.capture, state, 'mapcrop', 'crop=280:370:540:150,')
            if 'menu' not in state.get('captured', ()) and steps.get('info_look'):
                MapDrag.capture(pids[a.who - 1], run_dir / 'capture-menu.md5', min(a.capture, 15), state, 'menu')

    @staticmethod
    def capture(pid, out, seconds, state, name, crop=''):
        """ffmpeg's gfxcapture of that client's window only (no cursor, never the desktop): one frame per window update, a
        hash per frame (framemd5) of a small copy, in the background."""
        import ui_window_input as win
        state.setdefault('captured', set()).add(name)
        try:
            hwnd = win.window_of(pid)
            graph = 'gfxcapture=hwnd=%d:capture_cursor=0:max_framerate=240,hwdownload,format=bgra,%sscale=480:-2' % (hwnd, crop)
            subprocess.Popen(['ffmpeg', '-hide_banner', '-loglevel', 'warning', '-y', '-filter_complex', graph, '-t', str(seconds), '-f', 'framemd5', str(out)],
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=open(str(out) + '.log', 'w'))
        except Exception as error:          # a picture is extra: never the run's end
            print('no capture of player %s window: %s' % (name, error))

    @staticmethod
    def capture_rate(path):
        """(frames, changes, seconds) of a framemd5 file: window updates, those whose picture differs from the one before."""
        tb, rows = 1.0, []
        try:
            for line in Path(path).read_text(encoding='utf-8', errors='replace').splitlines():
                if line.startswith('#tb 0:'):
                    num, _, den = line.split(':', 1)[1].strip().partition('/')
                    tb = float(num) / float(den or 1)
                elif line and not line.startswith('#'):
                    parts = [x.strip() for x in line.split(',')]
                    if len(parts) >= 6:
                        rows.append((int(parts[2]) * tb, parts[5]))
        except (OSError, ValueError):
            return None
        if len(rows) < 2:
            return None
        changes = sum(1 for i in range(1, len(rows)) if rows[i][1] != rows[i - 1][1])
        return len(rows), changes, rows[-1][0] - rows[0][0]

    @staticmethod
    def drive(pid, state, run_dir):
        """Slow drags on the map (90 moves 20 ms apart with the left button held, there and back), then pointer moves
        over the menu; each posted move's wall time and place into <run>/drags.csv."""
        import ui_window_input as win
        log = open(run_dir / 'drags.csv', 'w', encoding='utf-8')
        log.write('time,phase,x,y,flags\n')
        try:
            m = win.mouse(pid)
            # A profile's first map shows X4's question about queued orders over it (contextMenuMode 'orderqueuesetting',
            # a modal Yes / No): its No (C.SetOrderQueueOption('keep')), as a person clicks it; without the question the
            # click lands on the map (a selection at most).
            m.press(0.60, 0.603, win.WM_LDOWN, win.WM_LUP, 1)
            log.write('%.6f,question,%d,%d,0\n' % ((time.time(),) + m.at(0.60, 0.603)))
            time.sleep(1.5)
            legs = (((0.62, 0.62), (0.47, 0.50)), ((0.47, 0.50), (0.62, 0.62)), ((0.60, 0.45), (0.50, 0.62)), ((0.50, 0.62), (0.60, 0.45)))
            n = 0
            while not state['stop'].is_set():
                menu = state.get('phase') == 'menu'
                (fx, fy), (fx2, fy2) = legs[n % len(legs)]
                n += 1
                x0, y0 = m.at(fx, fy)
                x1, y1 = m.at(fx2, fy2)
                flag = 0 if menu else 1
                m.put(x0, y0)
                time.sleep(0.3)
                if not menu:
                    m.put(x0, y0, 1, win.WM_LDOWN)
                    time.sleep(0.12)
                for i in range(1, 91):
                    x, y = x0 + (x1 - x0) * i // 90, y0 + (y1 - y0) * i // 90
                    m.put(x, y, flag)
                    log.write('%.6f,%s,%d,%d,%d\n' % (time.time(), 'menu' if menu else 'map', x, y, flag))
                    time.sleep(0.02)
                if not menu:
                    time.sleep(0.1)
                    m.put(x1, y1, 0, win.WM_LUP)
                m.put(x1, y1)
                m.last = (x1, y1)
                time.sleep(0.8)
        except Exception as error:          # the input is extra: the run's report says what the session did
            log.write('# stopped: %s\n' % error)
        finally:
            log.close()
            try:
                win.release(pid)
            except Exception:
                pass

    @staticmethod
    def report(check, clients, a):
        c = clients[a.who]
        for step, menu in (('open_look', 'map'), ('held_look', 'map'), ('info_look', 'information menu'), ('info_held_look', 'information menu')):
            row = last_answer(c, step)
            check(step.replace('_look', ''), bool(row) and 'shown=true' in row['text'], "player %d's %s: %s" % (a.who, menu, row['text'] if row else 'no row'))

    @staticmethod
    def logs_report(check, logs, a):
        """The UI_FRAMES rows of the map's client: the map's picture changes per second and their age, while it moved."""
        rows = []
        try:
            with open(logs[a.who - 1], 'rb') as f:
                for line in f:
                    at = line.find(b'UI_FRAMES tick=')
                    if at >= 0:
                        rows.append(dict(re.findall(r'(\w+)=(\S+)', line[at:].decode('latin1'))))
        except OSError:
            pass
        if not rows:
            check.note('ui_frames', "no UI_FRAMES row in player %d's log" % a.who)
            return
        moving = [r for r in rows if int(r.get('win_moved', 0)) > 0]
        fps = sorted(int(r.get('map_fps_x10', 0)) / 10 for r in moving)
        age = sorted(int(r.get('win_age_us', 0)) / 1000 for r in moving)
        ui = sorted(int(r.get('ui_fps_x10', 0)) / 10 for r in rows if int(r.get('ui_fps_x10', 0)) > 0)
        last = rows[-1]
        check.note('ui_frames', 'player %d, %s: %d status windows with the map moving: its picture changed %.1f times a second (median; '
                   'max %.1f), %.1f ms old at the draw (median); UI updates %.1f a second (median of %d windows with a menu); '
                   'passes=%s ui_mean_us=%s maps=%s map=%s moved=%s age_us=%s' %
                   (a.who, last.get('mode'), len(moving), fps[len(fps) // 2] if fps else 0, fps[-1] if fps else 0, age[len(age) // 2] if age else 0,
                    ui[len(ui) // 2] if ui else 0, len(ui), last.get('passes'), last.get('ui_mean_us'), last.get('maps'), last.get('map'),
                    last.get('moved'), last.get('age_us')))
        for name in ('map', 'mapcrop', 'menu'):          # the window captures in the run directory
            run_dir = MapDrag.state.get('run_dir')
            got = MapDrag.capture_rate(run_dir / ('capture-%s.md5' % name)) if run_dir else None
            if got:
                check.note('capture', '%s: %d window updates in %.1f s, %d of them a changed picture (%.1f a second)' % (name, got[0], got[2], got[1], got[1] / got[2]))


# ---- helpers of the fleet scenarios --------------------------------------------------------------------------------
def shown(client, name, width=170):
    """The last answer of a step that is not a poll's 'gave_up', cut for a report line."""
    rows = [x for x in answers(client, name) if x['text'] != 'gave_up']
    return rows[-1]['text'][:width] if rows else 'no row'


def held(client, name, pattern):
    """The last answer of a step that matches `pattern`, or None."""
    rows = [x for x in answers(client, name) if x['ok'] and re.search(pattern, x['text'])]
    return rows[-1] if rows else None


def place(text):
    """The x/y/z of a ship_look row, or None."""
    m = re.search(r' at=(-?\d+)/(-?\d+)/(-?\d+)', text or '')
    return tuple(int(x) for x in m.groups()) if m else None


def entry_checks(check, client, k, entries):
    """Is each stock menu entry a scripted action stands for offered to a person in the session?"""
    for name, menu, function in entries:
        entry = last_answer(client, 'entry_' + name)
        opened = bool(entry) and entry['text'].startswith('open')
        check('offered', opened, 'player %d: %s (%s.%s) is %s' % (k, name, menu, function, 'open to a person on this client' if opened else
              'REFUSED to a person in this session (%s)' % (entry['text'] if entry else 'no row')))


def fleet_check(check, client, k, name, what, people=0):
    row = last_answer(client, name)
    text = row['text'] if row else ''
    crew = Crew.people(text)
    check('fleet', rig.field(text, 'owner') == 'player' and rig.field(text, 'pilot') not in (None, '0') and (crew or 0) >= people,
          "player %d's %s: %s" % (k, what, text[:200] or 'no row'))
    return text


# ---- wings ---------------------------------------------------------------------------------------------------------
class Wing:
    """Each player makes one fleet ship the subordinate of another, flies the wing to a place, orders an attack, and removes the assignment."""
    name = 'wing'
    minutes = 8
    marks = ('assigned', 'followed', 'hit')
    # Four of the six Argon fighters beside the players (AAO-226 and NLI-119 lead, UDW-502 and XHK-693 follow) and two
    # of the six Xenon fighters that face them. The snapshot's fight stays off: the players' orders start it.
    LEADERS = {1: '0000000000176a13', 2: '0000000000176a74'}
    SUBS = {1: '0000000000176ad5', 2: '0000000000176b36'}
    TARGETS = {1: '0000000000176c59', 2: '0000000000176c77'}
    SECTOR = '0000000000000729'
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (LEADERS[1], LEADERS[2], SUBS[1], SUBS[2]), 'native_gate_battle_engage=false')
    LIMIT = 13000
    ENTRIES = (('assign', 'InteractMenu', 'buttonAssignCommander'), ('attack', 'InteractMenu', 'orderAttack'), ('remove', 'InteractMenu', 'buttonRemoveAssignment'),
               ('remove_map', 'MapMenu', 'buttonRemoveAssignment'))

    @staticmethod
    def options(s):
        s.add_argument('--metres', type=int, default=8000, help='how far the wing is sent')
        s.add_argument('--assignment', default='defence', help="the subordinate's assignment (defence, attack, interception, ...)")
        s.add_argument('--fight', type=int, default=2400, help='ticks the test waits for the attacked ship to be destroyed')

    @staticmethod
    def chain(k, a):
        leader, sub, target = Wing.LEADERS[k], Wing.SUBS[k], Wing.TARGETS[k]
        return [
            ('look_leader', 'op', 'ship_look', leader),
            ('look_sub', 'op', 'ship_look', sub),
        ] + [('entry_' + name, 'op', 'menu_entry', menu, function) for name, menu, function in Wing.ENTRIES] + [
            ('clear_leader', 'op', 'clear', leader),
            ('clear_sub', 'op', 'clear', sub),
            ('settle', 'wait', 30),
            ('assign', 'op', 'assign', sub, leader, a.assignment, 1),          # "Assign as subordinate"
            ('assigned', 'try', 'commander=[1-9]', 10, 600, 'ship_look', sub),
            ('leader_has', 'op', 'ship_look', leader),
            ('move', 'op', 'move_by', leader, Wing.SECTOR, 0, a.metres if k == 1 else -a.metres, 0),      # the leader flies; the wing follows
            ('arrived', 'try', '^near=true', 30, 3000, 'ship_arrived', leader, 2000),
            ('follow_wait', 'wait', 300),
            ('followed', 'op', 'ship_look', sub),
            ('followed_leader', 'op', 'ship_look', leader),
            ('target_start', 'op', 'ship_look', target),
            ('attack', 'op', 'attack', leader, target),                         # "Attack" on an enemy ship
            ('attack_queued', 'try', 'Attack/', 10, 300, 'ship_look', leader),
            ('hit', 'try', '^state=[dg]', 30, a.fight, 'ship_look', target),      # until it is destroyed (or the wait is over)
            ('leader_after', 'op', 'ship_look', leader),
            ('unassign', 'op', 'unassign', sub),                                # "Remove assignment"
            ('unassigned', 'try', 'commander=0 ', 10, 300, 'ship_look', sub),
            ('look_end', 'op', 'ship_look', sub),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', ship) for group in (Wing.LEADERS, Wing.SUBS, Wing.TARGETS) for ship in (group[1], group[2])]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Wing.LIMIT, Wing.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_leader', 'wing leader')
            fleet_check(check, c, k, 'look_sub', 'subordinate')
            entry_checks(check, c, k, Wing.ENTRIES)
            row, has = held(c, 'assigned', r'commander=[1-9]'), last_answer(c, 'leader_has')
            check('assigned', bool(row), 'player %d: %s' % (k, 'the ship has a commander at tick %d (commander %s; the leader lists %s subordinates)' %
                  (row['tick'], rig.field(row['text'], 'commander'), rig.field(has['text'], 'subs') if has else '?') if row else
                  'no commander (the assignment answered %s; the ship: %s)' % (shown(c, 'assign'), shown(c, 'assigned'))))
            there = held(c, 'arrived', r'^near=true')
            check('moved', bool(there), 'player %d: %s' % (k, 'the leader reached the place at tick %d' % there['tick'] if there else
                  'the leader never got there (%s; %s)' % (shown(c, 'move', 90), shown(c, 'arrived'))))
            spots = [place((last_answer(c, name) or {'text': ''})['text']) for name in ('followed', 'followed_leader')]
            apart = round(sum((x - y) ** 2 for x, y in zip(*spots)) ** 0.5) if all(spots) else None
            check('followed', apart is not None and apart <= 5000, 'player %d: %s' % (k, 'no positions' if apart is None else
                  'the subordinate is %d m from its leader ten seconds after the leader arrived' % apart))
            queued = held(c, 'attack_queued', r'Attack/')
            check('attack', bool(queued), 'player %d: %s' % (k, 'Attack in the queue of the leader at tick %d (%s)' % (queued['tick'], rig.field(queued['text'], 'orders')) if queued else
                  'never in the queue (the order answered %s; %s)' % (shown(c, 'attack', 60), shown(c, 'attack_queued'))))
            start, rows = last_answer(c, 'target_start'), [x for x in answers(c, 'hit') if x['text'] != 'gave_up']
            dead = held(c, 'hit', r'^state=[dg]')
            hurt = [x for x in rows if rig.field(x['text'], 'hull') not in (None, '100') or rig.field(x['text'], 'shield') not in (None, '100')]
            check('hit', bool(dead or hurt), 'player %d: %s' % (k, 'the attacked ship was destroyed by tick %d' % dead['tick'] if dead else
                  'the attacked ship was hit (hull %s, shield %s at tick %d; not destroyed in %d ticks)' %
                  (rig.field(hurt[-1]['text'], 'hull'), rig.field(hurt[-1]['text'], 'shield'), hurt[-1]['tick'], a.fight) if hurt else
                  'the attacked ship was never hit (at the start: %s; at the end: %s)' % (start['text'][:120] if start else 'no row', rows[-1]['text'][:160] if rows else 'no row')))
            gone = held(c, 'unassigned', r'commander=0 ')
            check('removed', bool(gone), 'player %d: %s' % (k, 'the subordinate has no commander at tick %d' % gone['tick'] if gone else
                  'the assignment stayed (the removal answered %s; the ship: %s)' % (shown(c, 'unassign'), shown(c, 'unassigned'))))


# ---- a ship's sale -------------------------------------------------------------------------------------------------
class ShipSell:
    """Each player sends a fleet ship to the wharf and sells it there."""
    name = 'shipsell'
    minutes = 9
    marks = ('docked', 'sold')
    # Two Argon police fighters of the sector with their pilots (HSG-795 and YME-361), handed to the player faction by
    # the fleet fixture; the wharf AVK-777 builds S and M ships, so it takes them.
    SHIPS = {1: '00000000000a5722', 2: '00000000000a57a0'}
    WHARF = '000000000001b5af'
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 15000
    ENTRIES = (('dock', 'InteractMenu', 'orderDock'), ('sell', 'InteractMenu', 'buttonSellShips'), ('confirm', 'MapMenu', 'buttonSellShips'))

    @staticmethod
    def options(s):
        s.add_argument('--station', default=ShipSell.WHARF, help='saved ID of the wharf or shipyard that buys the ships')

    @staticmethod
    def chain(k, a):
        ship = ShipSell.SHIPS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('fleet_start', 'op', 'fleet_look'),
        ] + [('entry_' + name, 'op', 'menu_entry', menu, function) for name, menu, function in ShipSell.ENTRIES] + [
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
            ('dock', 'op', 'dock', ship, a.station),
            ('docked', 'poll', 'docked=true', 60, 10000, 'ship_look', ship),
            ('docked_wait', 'wait', 120),
            ('value', 'op', 'ship_value', ship, a.station),
            ('money_start', 'op', 'account'),
            ('sell', 'op', 'build', 'sell', a.station, ship),                   # the map's "Sell ships": Confirm
            ('sold', 'try', '^mine=false', 10, 600, 'ship_owned', ship),
            ('paid_wait', 'wait', 120),
            ('money_end', 'op', 'account'),
            ('fleet_end', 'op', 'fleet_look'),
        ]

    @staticmethod
    def watch(a):
        return [('fleet_look',), ('ship_owned', ShipSell.SHIPS[1]), ('ship_owned', ShipSell.SHIPS[2]), ('account',)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', ShipSell.LIMIT, ShipSell.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_start', 'ship')
            entry_checks(check, c, k, ShipSell.ENTRIES)
            docked = held(c, 'docked', r'docked=true')
            check('docked', bool(docked), 'player %d: %s' % (k, 'the ship docked at the wharf at tick %d' % docked['tick'] if docked else 'the ship did not dock (%s)' % shown(c, 'docked')))
            value = last_answer(c, 'value')
            text = value['text'] if value else ''
            price = rig.field(text, 'price')
            check('offer', rig.field(text, 'takes') == 'true' and rig.field(text, 'sellable') == 'true', 'player %d: the wharf on the ship: %s' % (k, text or 'no row'))
            sold = held(c, 'sold', r'^mine=false')
            # the replayed sale of this player on both clients: the same calls at the same tick
            calls = [[x for x in clients[n]['built'] if x[1] == k and (x[2].startswith('SellPlayerShip') or x[2].startswith('TransferMoneyToPlayer'))] for n in PLAYERS]
            done = bool(sold) and len(calls[0]) == 2 and calls[0] == calls[1]
            check('sold', done, 'player %d: %s' % (k, 'paid and sold on both clients at tick %d (%s); the ship is no longer the player\'s at tick %d (%s)' %
                  (calls[0][0][0], ', '.join(x[2] for x in calls[0]), sold['tick'], sold['text']) if done else
                  'not sold (the sale answered %s; the ship: %s; replayed on client 1 %s, on client 2 %s)' % (shown(c, 'sell'), shown(c, 'sold'), calls[0][:1], calls[1][:1])))
            before, after = (rig.field((last_answer(c, name) or {'text': ''})['text'], 'ships') for name in ('fleet_start', 'fleet_end'))
            paid = [last_answer(c, name) for name in ('money_start', 'money_end')]
            if all(paid):
                check.note('price', 'player %d: the wharf offered %s Cr; the account read %s before and %s after (one wallet for both players); %s ships before, %s after' %
                           (k, price, paid[0]['text'], paid[1]['text'], before, after))
        # the account at the end against the start: both sales' prices arrived (the watch compares it between the clients)
        rows = sorted(clients[1]['ops'].get('account', []))
        prices = [rig.field((last_answer(clients[k], 'value') or {'text': ''})['text'], 'price') for k in PLAYERS]
        sold = [bool(held(clients[k], 'sold', r'^mine=false')) for k in PLAYERS]
        if rows and all(prices):
            first, last = float(rows[0][2]), float(rows[-1][2])
            due = sum(float(p) for p, s in zip(prices, sold) if s)
            check('paid', abs(last - first - due) < 1.5, 'the account went from %.0f to %.0f Cr: %+.0f, the ships sold were offered %.0f' % (first, last, last - first, due))


# ---- crew from ship to ship ----------------------------------------------------------------------------------------
class CrewMove:
    """Each player transfers a crew member from one fleet ship to another."""
    name = 'crewmove'
    minutes = 6
    marks = ('left', 'arrived')
    # Argon fighters of the sector with their pilots: ROQ-362 (a marine and a service crew member) gives to COO-093,
    # RVS-616 (two service crew) gives to LAG-170. The fleet fixture hands all four to the player faction.
    FROM = {1: '00000000000a56bf', 2: '00000000000a7949'}
    TO = {1: '00000000000a7784', 2: '00000000000a7984'}
    ABOARD = {1: 2, 2: 3}          # people aboard each target ship once the crew member has arrived
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (FROM[1], FROM[2], TO[1], TO[2]),)
    LIMIT = 9000

    @staticmethod
    def options(s):
        s.add_argument('--role', default='service', help='the role of the crew member that moves')

    @staticmethod
    def chain(k, a):
        source, target = CrewMove.FROM[k], CrewMove.TO[k]
        return [
            ('look_from', 'op', 'ship_look', source),
            ('look_to', 'op', 'ship_look', target),
            ('ask', 'op', 'crew_move', source, target, a.role, True),          # the menu's own question before its Confirm is offered
            ('move', 'op', 'crew_move', source, target, a.role),               # the crew transfer's Confirm
            ('left', 'try', 'people=%d/' % 1, 10, 900, 'ship_look', source),
            # the crew list shows the person on the other ship at once; aboard it is when X4's own count says so
            ('arrived', 'try', 'aboard=%d' % CrewMove.ABOARD[k], 30, 6000, 'ship_look', target),
            ('end_from', 'op', 'ship_look', source),
            ('end_to', 'op', 'ship_look', target),
        ]

    @staticmethod
    def apart(first, second):
        spots = [place(first), place(second)]
        return round(sum((x - y) ** 2 for x, y in zip(*spots)) ** 0.5) if all(spots) else '?'

    @staticmethod
    def watch(a):
        return [('ship_look', ship) for group in (CrewMove.FROM, CrewMove.TO) for ship in (group[1], group[2])]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', CrewMove.LIMIT, CrewMove.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            first = fleet_check(check, c, k, 'look_from', 'ship that gives (two crew wanted)', 2)
            second = fleet_check(check, c, k, 'look_to', 'ship that takes')
            had, got = Crew.people(first), Crew.people(second)
            asked = last_answer(c, 'ask')
            check('allowed', bool(asked) and 'reason=-' in asked['text'], "player %d: X4's answer to the menu's question: %s" % (k, asked['text'] if asked else 'no row'))
            # the replayed transfer of this player on both clients
            calls = [[x for x in clients[n]['built'] if x[1] == k and x[2].startswith('PerformCrewExchange2')] for n in PLAYERS]
            moved = last_answer(c, 'move')
            seed = (re.search(r'moved=(\d+)', moved['text']) or [None, None])[1] if moved else None
            left = last_answer(c, 'end_from')
            gone = bool(left) and bool(seed) and Crew.people(left['text']) == (had or 0) - 1 and seed not in left['text']
            check('left', gone and bool(calls[0]) and calls[0] == calls[1], 'player %d: %s' % (k, 'the crew member %s left its ship (%s -> %s people), replayed on both clients at tick %d (%s)' %
                  (seed, had, Crew.people(left['text']), calls[0][0][0], calls[0][0][2]) if gone and calls[0] and calls[0] == calls[1] else
                  'the crew member stayed (the transfer answered %s; the ship: %s; replayed on client 1 %s, on client 2 %s)' % (shown(c, 'move'), shown(c, 'end_from'), calls[0][:1], calls[1][:1])))
            there = last_answer(c, 'end_to')
            listed = bool(there) and bool(seed) and Crew.people(there['text']) == (got or 0) + 1 and seed in there['text']
            before, after = rig.field(second, 'aboard'), rig.field(there['text'], 'aboard') if there else None
            came = listed and before is not None and after is not None and int(after) == int(before) + 1
            row = held(c, 'arrived', r'aboard=%s\b' % after) if came else None
            check('arrived', came, 'player %d: %s' % (k, 'the crew member is aboard the other ship (%s -> %s aboard, by tick %s; the ships are %s m apart)' %
                  (before, after, row['tick'] if row else '?', CrewMove.apart(first, second)) if came else
                  'the crew member is %s (aboard %s -> %s; %s)' % ('listed for the other ship, not aboard it' if listed else 'not on the other ship', before, after, shown(c, 'end_to', 260))))


# ---- a fleet ship trades -------------------------------------------------------------------------------------------
class FleetTrade:
    """Each player has a fleet freighter buy a ware at one station and sell it at another (trade orders)."""
    name = 'fleettrade'
    minutes = 12
    marks = ('bought', 'sold')
    # Two Argon couriers of the sector with their pilots (JHA-419 and XGJ-466, on trade routines of their own until
    # the fleet fixture hands them to the player faction).
    SHIPS = {1: '00000000000a1885', 2: '00000000000a16fe'}
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 20000

    @staticmethod
    def options(s):
        s.add_argument('--buy-station', default=Trade.BUY, help='saved ID of the station that sells the ware')
        s.add_argument('--sell-station', default=Trade.SELL, help='saved ID of the station that buys it')
        s.add_argument('--ware', default=Trade.WARE)
        s.add_argument('--amount', type=int, default=Trade.AMOUNT)
        s.add_argument('--credits', type=int, default=Trade.CREDITS, help='money the fixture adds to the account before the run')

    @staticmethod
    def chain(k, a):
        ship = FleetTrade.SHIPS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('cargo_start', 'op', 'cargo', a.ware, ship),
            ('entry_trade', 'op', 'menu_entry', 'MapMenu', 'buttonConfirmTrade'),
            # the courier's own trade routine ends first: Wait as its default behaviour (the behaviour page's Confirm)
            ('behaviour', 'op', 'behaviour', ship, 'Wait'),
            ('behaviour_wait', 'wait', 30),
            ('behaviour_confirm', 'op', 'behaviour_confirm', ship),
            ('behaviour_set', 'try', 'default=Wait', 10, 300, 'ship_look', ship),
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
            ('offer_buy', 'op', 'trade_look', a.buy_station, a.ware),
            ('buy', 'op', 'trade_buy', a.buy_station, a.ware, a.amount, ship),          # the trade menu's Confirm for a ship that is elsewhere
            ('buy_queued', 'try', 'TradePerform/', 10, 300, 'ship_look', ship),
            ('bought', 'poll', '^amount=%d ' % a.amount, 60, 9000, 'cargo', a.ware, ship),
            # A station's offers are known to the player while one of its ships is near it (a person sees no offer to
            # click before that either: run n2, 18 Nov): the freighter flies to the buyer, then gets the order.
            ('offer_far', 'op', 'trade_look', a.sell_station, a.ware),
            ('go_sell', 'op', 'dock', ship, a.sell_station),                          # "Dock at" the buying station
            ('offer_sell', 'poll', 'buy=', 60, 9000, 'trade_look', a.sell_station, a.ware),
            ('clear_sell', 'op', 'clear', ship),
            ('settle_sell', 'wait', 30),
            ('sell', 'op', 'trade_sell', a.sell_station, a.ware, a.amount, ship),
            ('sell_queued', 'try', 'TradePerform/', 10, 300, 'ship_look', ship),
            ('sold', 'poll', '^amount=0 ', 60, 9000, 'cargo', a.ware, ship),
            ('settle_end', 'wait', 360),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('cargo', a.ware, FleetTrade.SHIPS[1]), ('cargo', a.ware, FleetTrade.SHIPS[2]), ('ship_look', FleetTrade.SHIPS[1]), ('ship_look', FleetTrade.SHIPS[2])]

    @staticmethod
    def plan(a):
        return [[(40, 'wallet', a.credits), (60 + 30 * (k - 1), 'chain', FleetTrade.LIMIT, FleetTrade.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_start', 'freighter')
            start = last_answer(c, 'cargo_start')
            check('fleet', bool(start) and start['text'].startswith('amount=0 '), "player %d's freighter holds none of the ware at the start: %s" % (k, start['text'][:150] if start else 'no row'))
            entry_checks(check, c, k, (('trade', 'MapMenu', 'buttonConfirmTrade'),))
            for name, word, pattern in (('bought', 'buy', r'^amount=%d ' % a.amount), ('sold', 'sell', r'^amount=0 ')):
                queued, done = held(c, word + '_queued', r'TradePerform/'), held(c, name, pattern)
                check(name, bool(done), 'player %d: %s' % (k, 'the freighter holds %s of %s at tick %d (the trade order was in its queue at tick %s)' %
                      (rig.field(done['text'], 'amount'), a.ware, done['tick'], queued['tick'] if queued else '?') if done else
                      'the freighter did not %s (the order answered %s; the station: %s; its queue: %s; its hold: %s)' %
                      (word, shown(c, word, 40), shown(c, 'offer_' + word, 80), rig.field(shown(c, word + '_queued', 400), 'orders'), shown(c, name, 80))))
        rows = sorted(clients[1]['ops'].get('cargo', []))
        if rows:
            check.note('money', 'the account read %s at tick %d and %s at tick %d' % (rig.field(rows[0][2], 'money'), rows[0][0], rig.field(rows[-1][2], 'money'), rows[-1][0]))


# ---- a ship's own actions ------------------------------------------------------------------------------------------
class Deploy:
    """Each player renames its ship, launches a satellite, a nav beacon, a resource probe, a mine and a laser tower, and drops cargo."""
    name = 'deploy'
    minutes = 5
    marks = ('named', 'launched_lasertower', 'dropped', 'destroyed')
    MINE, SATELLITE = 'weapon_gen_mine_01_macro', 'eq_arg_satellite_01_macro'
    KINDS = (('satellite', 'eq_arg_satellite_01_macro', 'Satellites'), ('navbeacon', 'env_deco_nav_beacon_t1_macro', 'NavBeacons'),
             ('probe', 'eq_arg_resourceprobe_01_macro', 'ResourceProbes'), ('mine', 'weapon_gen_mine_01_macro', 'Mines'),
             ('lasertower', 'ship_gen_xs_lasertower_01_a_macro', 'LaserTowers'))
    WARE, HELD, DROPPED = 'energycells', 50, 20
    sets = ()
    LIMIT = 6000

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def ship_name(k):
        return 'X4LAN_Named_%d' % k

    @staticmethod
    def chain(k, a):
        steps = [
            ('look_start', 'op', 'ship_look', k),
            ('deploy_start', 'op', 'deploy_look', k),
            ('name', 'op', 'ship_name', k, Deploy.ship_name(k)),                 # the map's rename
            ('named', 'try', 'name=' + Deploy.ship_name(k), 10, 300, 'ship_look', k),
        ]
        for kind, macro, word in Deploy.KINDS:                                   # the ship menu's "Deploy"
            steps += [('held_' + kind, 'op', 'deploy_count', word),               # how many the ship holds before
                      ('launch_' + kind, 'op', 'launch', kind, macro),
                      ('launched_' + kind, 'try', 'launched=1', 5, 300, 'deploy_count', word),
                      ('mark_' + kind, 'op', 'deploy_mark', macro)]            # the one just launched is this player's
        return steps + [
            ('cargo_start', 'op', 'cargo', Deploy.WARE),
            ('drop', 'op', 'drop_cargo', Deploy.WARE, Deploy.DROPPED),           # the map's "Drop" on a ware of the hold
            ('dropped', 'try', '^amount=%d ' % (Deploy.HELD - Deploy.DROPPED), 10, 300, 'cargo', Deploy.WARE),
            # the interact menu on a deployable of the player's: the satellite off and on again, then destroyed (a
            # mine reads "not active" and "Activate" leaves it so: run p4 of 19 Nov; the entry is the satellite's)
            ('mine_look', 'op', 'deployable_look', Deploy.MINE),
            ('sat_start', 'op', 'deployable_look', Deploy.SATELLITE),
            ('sat_off', 'op', 'deployable_active', Deploy.SATELLITE, False),
            ('sat_isoff', 'try', 'active=false', 10, 300, 'deployable_look', Deploy.SATELLITE),
            ('sat_on', 'op', 'deployable_active', Deploy.SATELLITE, True),
            ('sat_ison', 'try', 'active=true', 10, 300, 'deployable_look', Deploy.SATELLITE),
            ('destroy', 'op', 'deployable_destroy', Deploy.SATELLITE),
            ('destroyed', 'try', 'state=gone', 10, 600, 'deployable_look', Deploy.SATELLITE),
            ('settle', 'wait', 300),
            ('deploy_end', 'op', 'deploy_look', k),
        ]

    @staticmethod
    def watch(a):
        return [('deploy_look', 1), ('deploy_look', 2), ('ship_look', 1), ('ship_look', 2), ('cargo', Deploy.WARE, 1), ('cargo', Deploy.WARE, 2)]

    @staticmethod
    def plan(a):
        kit = [(30 + i, 'launch_stock', k, macro, 1) for k in PLAYERS for i, (kind, macro, word) in enumerate(Deploy.KINDS)]
        kit += [(40, 'hold_stock', k, Deploy.WARE, Deploy.HELD) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Deploy.LIMIT, Deploy.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            start = last_answer(c, 'deploy_start')
            stocked = bool(start) and all(re.search(word.lower() + r':[1-9]', start['text']) for kind, macro, word in Deploy.KINDS)
            check('fixture', stocked, "player %d's ship holds every kind of deployable at the start: %s" % (k, start['text'][:200] if start else 'no row'))
            row = held(c, 'named', 'name=' + Deploy.ship_name(k))
            check('named', bool(row), 'player %d: %s' % (k, 'its ship is named %s at tick %d' % (Deploy.ship_name(k), row['tick']) if row else
                  'the name stayed (the rename answered %s; the ship: %s)' % (shown(c, 'name'), rig.field(shown(c, 'named', 600), 'name'))))
            for kind, macro, word in Deploy.KINDS:
                row = held(c, 'launched_' + kind, 'launched=1')
                check('launched', bool(row), 'player %d: %s' % (k, 'the %s left the ship by tick %d (%s left aboard)' % (kind, row['tick'], rig.field(row['text'], 'left')) if row else
                      'the %s was not launched (the launch answered %s; %s)' % (kind, shown(c, 'launch_' + kind, 40), shown(c, 'launched_' + kind))))
            row = held(c, 'dropped', r'^amount=%d ' % (Deploy.HELD - Deploy.DROPPED))
            check('dropped', bool(row), 'player %d: %s' % (k, '%d %s dropped, %d left in the hold at tick %d' % (Deploy.DROPPED, Deploy.WARE, Deploy.HELD - Deploy.DROPPED, row['tick']) if row else
                  'nothing dropped (the drop answered %s; before: %s; after: %s)' % (shown(c, 'drop', 40), shown(c, 'cargo_start', 60), shown(c, 'dropped', 60))))
            off, on = held(c, 'sat_isoff', r'active=false'), held(c, 'sat_ison', r'active=true')
            check('switched', bool(off and on) and shown(c, 'sat_off', 20) == 'ffi' and shown(c, 'sat_on', 20) == 'ffi', 'player %d: %s' % (k,
                  'its satellite went off at tick %d and on again at tick %d (it was %s)' % (off['tick'], on['tick'], shown(c, 'sat_start', 40).strip()) if off and on else
                  'its satellite did not switch (at the start %s; off: %s, %s; on: %s, %s)' %
                  (shown(c, 'sat_start', 40), shown(c, 'sat_off', 20), shown(c, 'sat_isoff', 40), shown(c, 'sat_on', 20), shown(c, 'sat_ison', 40))))
            row = held(c, 'destroyed', r'state=gone')
            check('destroyed', bool(row), 'player %d: %s' % (k, 'its satellite destroyed itself by tick %d' % row['tick'] if row else
                  'its satellite stayed (the call answered %s; %s)' % (shown(c, 'destroy', 20), shown(c, 'destroyed', 40))))
        # what is out in space at the end, as both clients list it (the watch compares the lists between the clients)
        rows = sorted(clients[1]['ops'].get('deploy_look', []))
        if rows:
            text = rows[-1][2]
            out = int(rig.field(text, 'deployed') or 0)
            check('in space', out >= 2 * len(Deploy.KINDS) - 4, "the player faction's deployables at tick %d: %s" % (rows[-1][0], text.split(' holds=')[0][:260]))


# ---- more orders ---------------------------------------------------------------------------------------------------
class Orders2:
    """Each player gives a fleet ship more of the interact menu's orders: follow, protect a station, collect drops, pick up a satellite, attack in range, withdraw."""
    name = 'orders2'
    minutes = 10
    marks = ('followed', 'collected', 'picked', 'withdraw_queued')
    # The same fighters as the wing scenario's (two each of the six beside the players) and its Xenon targets.
    FIRST, SECOND, TARGETS, SECTOR = Wing.LEADERS, Wing.SUBS, Wing.TARGETS, Wing.SECTOR
    STATION = '0000000000040496'          # MMJ-623
    XENON = ('0000000000176c59', '0000000000176c77', '0000000000176c95', '0000000000176cb3', '0000000000176cd1', '0000000000176cef')
    SATELLITE, WARE, HELD, DROPPED = 'eq_arg_satellite_01_macro', 'energycells', 50, 20
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (FIRST[1], FIRST[2], SECOND[1], SECOND[2]), 'native_gate_battle_engage=false')
    LIMIT = 16000
    ENTRIES = (('follow', 'InteractMenu', 'orderFollow'), ('protect', 'InteractMenu', 'orderProtect'), ('collect', 'InteractMenu', 'orderCollectRadius'),
               ('pickup', 'InteractMenu', 'orderCollectDeployable'), ('attack_range', 'InteractMenu', 'orderAttackInRange'), ('withdraw', 'MapMenu', 'orderWithdrawFromCombat'))

    @staticmethod
    def options(s):
        s.add_argument('--metres', type=int, default=6000, help='how far the followed ship is sent')
        s.add_argument('--fight', type=int, default=1500, help='ticks the test waits for the attack in range to hit a ship')

    @staticmethod
    def chain(k, a):
        first, second, target, sector = Orders2.FIRST[k], Orders2.SECOND[k], Orders2.TARGETS[k], Orders2.SECTOR
        side = 1 if k == 1 else -1
        return [
            ('look_first', 'op', 'ship_look', first),
            ('look_second', 'op', 'ship_look', second),
        ] + [('entry_' + name, 'op', 'menu_entry', menu, function) for name, menu, function in Orders2.ENTRIES] + [
            ('clear_first', 'op', 'clear', first),
            ('clear_second', 'op', 'clear', second),
            ('settle', 'wait', 30),
            # "Follow": the second ship follows the first, which is sent away
            ('follow', 'op', 'order', second, 'Follow', (('target', ('id', first)),)),
            ('follow_queued', 'try', 'Follow/', 10, 300, 'ship_look', second),
            ('move', 'op', 'move_by', first, sector, 0, side * a.metres, 0),
            ('arrived', 'try', '^near=true', 30, 3000, 'ship_arrived', first, 2000),
            ('followed', 'try', '^gap=1?%d?%d?%d$', 30, 1800, 'ship_gap', second, first),          # within 2 km of it
            # "Protect station" for the first ship
            ('protect', 'op', 'order', first, 'ProtectStation', (('station', ('id', Orders2.STATION)),), True),
            ('protect_queued', 'try', 'ProtectStation/', 10, 300, 'ship_look', first),
            # the player drops cargo; "Collect drops in radius" around the player's ship for the second ship
            ('cargo_start', 'op', 'cargo', Orders2.WARE, second),
            ('drop', 'op', 'drop_cargo', Orders2.WARE, Orders2.DROPPED),
            ('dropped', 'try', '^amount=%d ' % (Orders2.HELD - Orders2.DROPPED), 10, 300, 'cargo', Orders2.WARE),
            ('collect', 'op', 'order', second, 'CollectDropsInRadius', (('destination', ('at', sector, k)),), True),
            ('collect_queued', 'try', 'CollectDropsInRadius/', 10, 300, 'ship_look', second),
            ('collected', 'try', '^amount=[1-9]', 30, 3600, 'cargo', Orders2.WARE, second),
            # the player launches a satellite; "Collect" on it for the second ship
            ('held_start', 'op', 'deploy_look', second),
            ('launch', 'op', 'launch', 'satellite', Orders2.SATELLITE),
            ('launched', 'try', 'launched=1', 5, 300, 'deploy_count', 'Satellites'),
            ('launch_wait', 'wait', 120 + 300 * (k - 1)),          # both players' satellites are out before either is picked
            ('pickup', 'op', 'order', second, 'CollectDeployables', (('targetlist', ('list', ('deployed', Orders2.SATELLITE, k))),), True),
            ('pickup_queued', 'try', 'CollectDeployables/', 10, 300, 'ship_look', second),
            ('picked', 'try', 'holds=satellites:[1-9]', 30, 3600, 'deploy_look', second),
            # "Attack targets in range" at the place of a Xenon fighter, then "Withdraw from combat"
            ('attack', 'op', 'order', second, 'AttackInRange', (('destination', ('at', sector, target)),), True),
            ('attack_queued', 'try', 'AttackInRange/', 10, 300, 'ship_look', second),
            ('hit', 'try', '^state=[dg]', 30, a.fight, 'ship_look', target),          # the fight goes on for a while
            ('withdraw', 'op', 'order', second, 'Flee', (('method', 'boost'), ('donotdrop', True), ('deploydistraction', True)), True),
            ('withdraw_queued', 'try', 'Flee/', 5, 300, 'ship_look', second),
            ('look_end', 'op', 'ship_look', second),
        ]

    @staticmethod
    def watch(a):
        ships = [ship for group in (Orders2.FIRST, Orders2.SECOND) for ship in (group[1], group[2])] + list(Orders2.XENON)
        return [('ship_look', ship) for ship in ships] + [('cargo', Orders2.WARE, Orders2.SECOND[1]), ('cargo', Orders2.WARE, Orders2.SECOND[2]),
                                                          ('deploy_look', Orders2.SECOND[1]), ('deploy_look', Orders2.SECOND[2])]

    @staticmethod
    def plan(a):
        kit = [(30, 'launch_stock', k, Orders2.SATELLITE, 1) for k in PLAYERS] + [(40, 'hold_stock', k, Orders2.WARE, Orders2.HELD) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Orders2.LIMIT, Orders2.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_first', 'first ship')
            fleet_check(check, c, k, 'look_second', 'second ship')
            entry_checks(check, c, k, Orders2.ENTRIES)

            def queued(name, order, step):
                # the order as both clients replayed it for this player (a short order is done before a reading of
                # the queue catches it: the satellite 30 m away was aboard within ten ticks, run n7), and the queue
                made = [[x for x in clients[n]['applied'] if x[1] == k and x[2] == 'order=' + order] for n in PLAYERS]
                row = held(c, step + '_queued', order + '/')
                done = bool(made[0]) and made[0] == made[1]
                check('ordered', done, 'player %d: %s %s' % (k, order, 'given on both clients at tick %d%s' % (made[0][0][0], '; in the queue of the ship at tick %d (%s)' %
                      (row['tick'], rig.field(row['text'], 'orders')) if row else '; done before a reading of the queue saw it') if done else
                      'not given on both clients (the order answered %s; client 1 %s, client 2 %s; the queue: %s)' %
                      (shown(c, step, 60), made[0][:1], made[1][:1], rig.field(shown(c, step + '_queued', 400), 'orders'))))
                return row

            queued('follow', 'Follow', 'follow')
            there, near = held(c, 'arrived', r'^near=true'), held(c, 'followed', r'^gap=1?\d?\d?\d$')
            check('followed', bool(there) and bool(near), 'player %d: %s' % (k, 'the followed ship never arrived (%s)' % shown(c, 'arrived') if not there else
                  'the second ship is %s m from the first at tick %d (that one arrived %d m away at tick %d)' % (rig.field(near['text'], 'gap'), near['tick'], a.metres, there['tick']) if near else
                  'the second ship stayed away from the first: %s' % shown(c, 'followed')))
            queued('protect', 'ProtectStation', 'protect')
            queued('collect', 'CollectDropsInRadius', 'collect')
            before, row = last_answer(c, 'cargo_start'), held(c, 'collected', r'^amount=[1-9]')
            check('collected', bool(row), 'player %d: %s' % (k, 'the second ship holds %s %s at tick %d (%s before; the player dropped %d)' %
                  (rig.field(row['text'], 'amount'), Orders2.WARE, row['tick'], rig.field(before['text'], 'amount') if before else '?', Orders2.DROPPED) if row else
                  'the second ship collected nothing (the drop: %s; its hold: %s)' % (shown(c, 'dropped', 50), shown(c, 'collected', 80))))
            queued('pickup', 'CollectDeployables', 'pickup')
            row = held(c, 'picked', r'holds=satellites:[1-9]')
            check('picked', bool(row), 'player %d: %s' % (k, 'the second ship has the satellite aboard at tick %d' % row['tick'] if row else
                  'the satellite was not picked up (the launch: %s; the order answered %s; %s)' % (shown(c, 'launched', 50), shown(c, 'pickup', 60), shown(c, 'picked', 200))))
            queued('attack', 'AttackInRange', 'attack')
            queued('withdraw', 'Flee', 'withdraw')
        # The attack in range takes whatever enemy is near the place, not one ship: the six Xenon fighters as both
        # clients read them during the run (the watch compares every reading between the clients). A shield is full
        # again some time after the ships withdrew, so every reading counts, not the last one.
        seen, dead, hurt = set(), {}, {}
        for tick, ok, text in sorted(clients[1]['ops'].get('ship_look', [])):
            ship = rig.field(text, 'ship')
            if not ok or not ship:
                continue
            if rig.field(text, 'owner') == 'xenon':
                seen.add(ship)
                if rig.field(text, 'hull') != '100' or rig.field(text, 'shield') != '100':
                    hurt.setdefault(ship, (tick, rig.field(text, 'hull'), rig.field(text, 'shield')))
            elif text.startswith('state=dead') and ship in seen:
                dead.setdefault(ship, tick)
        first = min(list(hurt.values()) + [(tick, '0', '0') for tick in dead.values()] or [(0, '-', '-')])
        check('fight', bool(dead or hurt), 'of the %d Xenon fighters read, %d were destroyed and %d damaged%s' %
              (len(seen), len(dead), len(set(hurt) - set(dead)), '; the first damage read at tick %d (hull %s, shield %s)' % first if dead or hurt else ''))


# ---- a repair ------------------------------------------------------------------------------------------------------
class Repair:
    """Each player sends a damaged fleet ship to the wharf and has it repaired there (--own: its own ship, docked by X4's AI)."""
    name = 'repair'
    minutes = 10
    marks = ('docked', 'repaired')
    # Two Argon fighters of the sector with their pilots (ROQ-362 and RVS-616), handed to the player faction by the
    # fleet fixture and damaged by the hull fixture.
    SHIPS = {1: '00000000000a56bf', 2: '00000000000a7949'}
    WHARF = '000000000001b5af'
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 16000

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Repair.WHARF, help='saved ID of the wharf, shipyard or equipment dock')
        s.add_argument('--hull', type=int, default=50, help='the hull percentage the fixture leaves the ships with')
        s.add_argument('--credits', type=int, default=500000, help='money the fixture adds to the account before the run')
        s.add_argument('--own', action='store_true',
                       help="each player's own ship instead: damaged by the fixture, docked at the wharf by X4's own AI (ai_dock_station), "
                            "repaired through the dock menu's path (the station's signal repairs_initiate), then undocked")

    @staticmethod
    def chain(k, a):
        if a.own:
            return [
                ('look_start', 'op', 'ship_look', k),
                ('dock', 'until', '^docked', 'ai_dock_station', a.station, 9000),
                ('docked_wait', 'wait', 120),
                ('money_start', 'op', 'account'),
                ('repair', 'op', 'build', 'repair', a.station, k),          # the ship configuration's Confirm with the repair
                ('repaired', 'try', 'hull=100 ', 30, 5400, 'ship_look', k),
                ('money_end', 'op', 'account'),
                ('look_end', 'op', 'ship_look', k),
                ('undock_ready', 'poll', '^granted', 10, 900, 'undock_check'),
                ('undock', 'op', 'undock'),
                ('undocked', 'poll', 'docked=false', 30, 1800, 'foot_where'),
            ]
        ship = Repair.SHIPS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('entry_dock', 'op', 'menu_entry', 'InteractMenu', 'orderDock'),
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
            ('dock', 'op', 'dock', ship, a.station),
            ('docked', 'poll', 'docked=true', 60, 10000, 'ship_look', ship),
            ('docked_wait', 'wait', 120),
            ('money_start', 'op', 'account'),
            ('repair', 'op', 'build', 'repair', a.station, ship),          # the ship configuration's Confirm with the repair
            ('repaired', 'try', 'hull=100 ', 30, 5400, 'ship_look', ship),
            ('money_end', 'op', 'account'),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', Repair.SHIPS[1]), ('ship_look', Repair.SHIPS[2]), ('account',)]

    @staticmethod
    def plan(a):
        if a.own:   # the players' own ships: X4's docking computer and no NPC pilot (as refit), then the damage
            kit = [(30, 'dock_kit', k) for k in PLAYERS] + [(40, 'wallet', a.credits)] + [(50, 'hull_set', k, a.hull) for k in PLAYERS]
        else:
            kit = [(40, 'wallet', a.credits)] + [(50, 'hull_set', Repair.SHIPS[k], a.hull) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Repair.LIMIT, Repair.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            if a.own:
                start = last_answer(c, 'look_start')
                text = start['text'] if start else ''
                docked = last_answer(c, 'dock', 'docked')
            else:
                text = fleet_check(check, c, k, 'look_start', 'ship')
                entry_checks(check, c, k, (('dock', 'InteractMenu', 'orderDock'),))
                docked = held(c, 'docked', r'docked=true')
            check('fixture', rig.field(text, 'hull') == str(a.hull), "player %d's ship is damaged at the start: hull %s %%" % (k, rig.field(text, 'hull')))
            check('docked', bool(docked), 'player %d: %s' % (k, 'the ship docked at the wharf at tick %d' % docked['tick'] if docked else 'the ship did not dock (%s)' %
                  shown(c, 'dock' if a.own else 'docked')))
            # the replayed repair of this player on both clients: the price paid, then the station's signal
            calls = [[x for x in clients[n]['built'] if x[1] == k and (x[2].startswith('TransferPlayerMoneyTo') or x[2].startswith('SignalObject'))] for n in PLAYERS]
            done = len(calls[0]) >= 2 and calls[0] == calls[1]
            check('ordered', done, 'player %d: %s' % (k, 'paid and ordered on both clients at tick %d (%s; the order answered %s)' %
                  (calls[0][0][0], ', '.join(x[2] for x in calls[0]), shown(c, 'repair', 40)) if done else
                  'no repair on both clients (the order answered %s; client 1 %s, client 2 %s)' % (shown(c, 'repair', 60), calls[0][:2], calls[1][:2])))
            row = held(c, 'repaired', r'hull=100 ')
            check('repaired', bool(row), 'player %d: %s' % (k, 'the hull is at 100 %% at tick %d (was %s %%)' % (row['tick'], rig.field(text, 'hull')) if row else
                  'the hull stayed damaged: hull %s %% (%s)' % (rig.field(shown(c, 'repaired', 600), 'hull'), shown(c, 'repaired', 120))))
            paid = [last_answer(c, name) for name in ('money_start', 'money_end')]
            if all(paid):
                check.note('price', 'player %d: the account read %s before and %s after (one wallet for both players)' % (k, paid[0]['text'], paid[1]['text']))
            if a.own:
                away = last_answer(c, 'undocked')
                away = away if away and 'docked=false' in away['text'] else None
                check('undocked', bool(away), 'player %d: %s' % (k, 'flew off the wharf at tick %d' % away['tick'] if away else 'did not undock after the repair (%s)' % shown(c, 'undock_ready')))


# ---- the faction's rules -------------------------------------------------------------------------------------------
class Rules:
    """Each player makes a blacklist, a fight rule and a trade rule for the faction, sets two of them for its own ship, renames one and removes one."""
    name = 'rules'
    minutes = 4
    marks = ('traderule_made', 'removed')
    sets = ()
    LIMIT = 5000
    KINDS = (('blacklist', 'blacklists'), ('fightrule', 'fightrules'), ('traderule', 'traderules'))

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def names(k):
        return {'blacklist': 'X4LAN_Blacklist_%d' % k, 'fightrule': 'X4LAN_Fightrule_%d' % k, 'traderule': 'X4LAN_Traderule_%d' % k, 'renamed': 'X4LAN_Renamed_%d' % k}

    @staticmethod
    def chain(k, a):
        n = Rules.names(k)
        return [
            ('rules_start', 'op', 'rules_look'),
            # the player information menu's global orders: a new blacklist (sector travel), then this ship uses it
            ('blacklist', 'op', 'fac_blacklist', n['blacklist'], 'sectortravel'),
            ('blacklist_made', 'try', 'has=true', 10, 300, 'rules_has', n['blacklist']),
            ('blacklist_ship', 'op', 'fac_blacklist_ship', 'sectortravel'),
            # a new fight rule for one faction, then this ship uses it
            ('fightrule', 'op', 'fac_fightrule', n['fightrule'], 'xenon'),
            ('fightrule_made', 'try', 'has=true', 10, 300, 'rules_has', n['fightrule']),
            ('fightrule_ship', 'op', 'fac_fightrule_ship', 'attack'),
            # a new trade rule: a whitelist of one faction
            ('traderule', 'op', 'fac_traderule', n['traderule'], ('argon',), True),
            ('traderule_made', 'try', 'has=true', 10, 300, 'rules_has', n['traderule']),
            ('rules_made', 'op', 'rules_look'),
            # the blacklist gets another name; the trade rule is removed
            ('rename', 'op', 'fac_blacklist_name', n['renamed'], 'sectortravel'),
            ('renamed', 'try', 'has=true', 10, 300, 'rules_has', n['renamed']),
            ('remove', 'op', 'fac_traderule_remove'),
            ('removed', 'try', 'has=false', 10, 300, 'rules_has', n['traderule']),
            ('rules_end', 'op', 'rules_look'),
        ]

    @staticmethod
    def watch(a):
        return [('rules_look',)]

    @staticmethod
    def plan(a):
        return [[(120 + 300 * (k - 1), 'chain', Rules.LIMIT, Rules.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c, n = clients[k], Rules.names(k)
            for kind, word in Rules.KINDS:
                row = held(c, kind + '_made', r'has=true')
                check('made', bool(row) and 'kind=' + word in row['text'], 'player %d: %s' % (k, 'the %s %s is listed at tick %d (%s)' % (kind, n[kind], row['tick'], row['text']) if row else
                      'no %s %s (the menu\'s call answered %s; listed: %s)' % (kind, n[kind], shown(c, kind, 40), shown(c, 'rules_made', 200))))
            row = held(c, 'renamed', r'has=true')
            end = last_answer(c, 'rules_end')
            gone = bool(end) and n['blacklist'] not in end['text']
            check('renamed', bool(row) and gone, 'player %d: %s' % (k, 'the blacklist is called %s at tick %d' % (n['renamed'], row['tick']) if row and gone else
                  'the blacklist kept its name (%s; listed: %s)' % (shown(c, 'rename', 40), end['text'][:200] if end else 'no row')))
            row = held(c, 'removed', r'has=false')
            check('removed', bool(row), 'player %d: %s' % (k, 'the trade rule %s is gone at tick %d' % (n['traderule'], row['tick']) if row else
                  'the trade rule stayed (%s; %s)' % (shown(c, 'remove', 40), shown(c, 'removed', 80))))
        # the list at the end, as both clients read it: both players' blacklists and fight rules, no trade rule of theirs
        rows = sorted(clients[1]['ops'].get('rules_look', []))
        if rows:
            text = rows[-1][2]
            want = [Rules.names(k)[x] for k in PLAYERS for x in ('renamed', 'fightrule')]
            check('listed', all(x in text for x in want) and 'X4LAN_Traderule' not in text, 'the faction\'s rules at tick %d: %s' % (rows[-1][0], text[:300]))


# ---- a wing's settings ---------------------------------------------------------------------------------------------
class WingSet:
    """Each player forms a wing, sets its group's switches and role, names the fleet and moves the subordinate to another group."""
    name = 'wingset'
    minutes = 5
    marks = ('assigned', 'named')
    LEADERS, SUBS = Wing.LEADERS, Wing.SUBS
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (LEADERS[1], LEADERS[2], SUBS[1], SUBS[2]), 'native_gate_battle_engage=false')
    LIMIT = 7000
    SWITCHES = (('sight', 'attack on sight'), ('dock', 'dock at the commander'), ('reinforce', 'reinforce the fleet'),
                ('distress', 'respond to distress calls'), ('resupply', 'resupply at the fleet'))
    ENTRIES = (('assign', 'InteractMenu', 'buttonAssignCommander'), ('change', 'InteractMenu', 'buttonChangeAssignment'))

    @staticmethod
    def options(s):
        s.add_argument('--role', default='attack', help="the group's new role (defence at first)")

    @staticmethod
    def fleet(k):
        return 'X4LAN_Fleet_%d' % k

    @staticmethod
    def chain(k, a):
        leader, sub = WingSet.LEADERS[k], WingSet.SUBS[k]
        steps = [
            ('look_leader', 'op', 'ship_look', leader),
            ('look_sub', 'op', 'ship_look', sub),
        ] + [('entry_' + name, 'op', 'menu_entry', menu, function) for name, menu, function in WingSet.ENTRIES] + [
            ('clear_leader', 'op', 'clear', leader),
            ('clear_sub', 'op', 'clear', sub),
            ('settle', 'wait', 30),
            ('assign', 'op', 'assign', sub, leader, 'defence', 1),              # "Assign as subordinate", group 1
            ('assigned', 'try', 'commander=[1-9]', 10, 600, 'ship_look', sub),
            ('wing_start', 'op', 'wing_look', leader, 1),
        ]
        for what, words in WingSet.SWITCHES:                                    # each switch off, then on
            steps += [(what + '_off', 'op', 'wing_set', leader, 1, what, False),
                      (what + '_isoff', 'try', what + '=false', 10, 300, 'wing_look', leader, 1),
                      (what + '_on', 'op', 'wing_set', leader, 1, what, True),
                      (what + '_ison', 'try', what + '=true', 10, 300, 'wing_look', leader, 1)]
        return steps + [
            # the group's role, as the map's dropdown changes it: the ship's order, then the group's own setting
            ('role_ship', 'op', 'assign', sub, leader, a.role, 1),
            ('role', 'op', 'wing_set', leader, 1, 'role', a.role),
            ('role_done', 'try', 'role=' + a.role + ' ', 10, 300, 'wing_look', leader, 1),
            ('name', 'op', 'fleet_name', leader, WingSet.fleet(k)),             # the map's rename of the fleet
            ('named', 'try', 'fleet=' + WingSet.fleet(k), 10, 300, 'wing_look', leader, 1),
            ('regroup', 'op', 'assign', sub, leader, a.role, 2),                # "Change assignment": the same role in group 2
            ('regroup_wait', 'wait', 120),
            ('group2', 'op', 'wing_look', leader, 2),
            ('wing_end', 'op', 'wing_look', leader, 1),
            ('look_end', 'op', 'ship_look', sub),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', ship) for group in (WingSet.LEADERS, WingSet.SUBS) for ship in (group[1], group[2])] + \
               [('wing_look', WingSet.LEADERS[k], g) for k in PLAYERS for g in (1, 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', WingSet.LIMIT, WingSet.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_leader', 'wing leader')
            fleet_check(check, c, k, 'look_sub', 'subordinate')
            entry_checks(check, c, k, WingSet.ENTRIES)
            row = held(c, 'assigned', r'commander=[1-9]')
            check('assigned', bool(row), 'player %d: %s' % (k, 'the ship has a commander at tick %d; its group: %s' % (row['tick'], shown(c, 'wing_start', 140)) if row else
                  'no commander (the assignment answered %s; the ship: %s)' % (shown(c, 'assign'), shown(c, 'assigned'))))
            for what, words in WingSet.SWITCHES:
                off, on = held(c, what + '_isoff', what + '=false'), held(c, what + '_ison', what + '=true')
                check('switch', bool(off and on), 'player %d: "%s" %s' % (k, words, 'went off at tick %d and on at tick %d' % (off['tick'], on['tick']) if off and on else
                      'did not change (off: %s, %s; on: %s, %s)' % (shown(c, what + '_off', 30), rig.field(shown(c, what + '_isoff', 300), what),
                                                                   shown(c, what + '_on', 30), rig.field(shown(c, what + '_ison', 300), what))))
            row = held(c, 'role_done', 'role=' + a.role + ' ')
            check('role', bool(row), 'player %d: %s' % (k, "the group's role is %s at tick %d" % (a.role, row['tick']) if row else
                  'the role stayed %s (the call answered %s)' % (rig.field(shown(c, 'role_done', 300), 'role'), shown(c, 'role', 40))))
            row = held(c, 'named', 'fleet=' + WingSet.fleet(k))
            check('named', bool(row), 'player %d: %s' % (k, 'the fleet is called %s at tick %d' % (WingSet.fleet(k), row['tick']) if row else
                  'the fleet kept its name %s (the call answered %s)' % (rig.field(shown(c, 'named', 300), 'fleet'), shown(c, 'name', 40))))
            end = last_answer(c, 'look_end')
            check('grouped', bool(end) and rig.field(end['text'], 'commander') not in (None, '0'), 'player %d: after the move to group 2 the ship still has its commander (%s); group 2: %s' %
                  (k, rig.field(end['text'], 'commander') if end else 'no row', shown(c, 'group2', 140)))
        # the calls of both players on both clients, as the faction family applied them
        for n in PLAYERS:
            refused = {key: count for key, count in clients[n]['refused'].items() if 'Subordinate' in key or 'FleetName' in key}
            check('shared', not refused, "client %d: %s" % (n, 'none of the wing calls was refused' if not refused else 'refused: %s' % refused))


# ---- automatic trading and mining ----------------------------------------------------------------------------------
class Routines:
    """Each player gives a fleet courier automatic trading and a fleet miner automatic mining as their default behaviour (the map's behaviour page)."""
    name = 'routines'
    minutes = 8
    marks = ('trade_set', 'mine_set', 'traded')
    TRADERS, MINERS = FleetTrade.SHIPS, {1: '000000000008822a', 2: '0000000000095f9a'}
    SECTOR = '0000000000000729'
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (TRADERS[1], TRADERS[2], MINERS[1], MINERS[2]),)
    LIMIT = 24000
    KINDS = (('trade', 'TradeRoutine', TRADERS), ('mine', 'MiningRoutine', MINERS))

    @staticmethod
    def options(s):
        s.add_argument('--ware', default=Trade.WARE, help='the ware the courier trades')
        s.add_argument('--resource', default='ore', help='the ware the miner mines')
        s.add_argument('--credits', type=int, default=Trade.CREDITS, help='money the fixture adds to the account before the run')

    @staticmethod
    def chain(k, a):
        steps = [('entry_behaviour', 'op', 'menu_entry', 'MapMenu', 'buttonDefaultOrderConfirm')]
        for word, routine, ships in Routines.KINDS:
            ship, ware = ships[k], a.ware if word == 'trade' else a.resource
            steps += [
                (word + '_look', 'op', 'ship_look', ship),
                # the ship's own routine ends first: Wait as its default behaviour, and an empty queue
                (word + '_wait', 'op', 'behaviour', ship, 'Wait'),
                (word + '_wait_pause', 'wait', 30),
                (word + '_wait_confirm', 'op', 'behaviour_confirm', ship),
                (word + '_waiting', 'try', 'default=Wait', 10, 300, 'ship_look', ship),
                (word + '_clear', 'op', 'clear', ship),
                (word + '_pause', 'wait', 60),
                (word + '_hold', 'op', 'cargo_gain', ship),
                # the behaviour page: the routine, one ware for its list, this sector as its range, Confirm
                (word + '_new', 'op', 'behaviour', ship, routine),
                (word + '_ware', 'op', 'behaviour_param', ship, 1, ware),
                (word + '_range', 'op', 'behaviour_param', ship, 2, ('id', Routines.SECTOR)),
            ] + ([
                # this sector yields nothing to mine (run p2 of 19 Nov): the miner may gather and sell two gates away
                (word + '_reach', 'op', 'behaviour_param', ship, 4, 2),
                (word + '_sell', 'op', 'behaviour_param', ship, 6, 2),
                (word + '_place', 'op', 'ship_moved', ship, 5000),
            ] if word == 'mine' else []) + [
                (word + '_new_pause', 'wait', 30),
                (word + '_confirm', 'op', 'behaviour_confirm', ship),
                (word + '_set', 'try', 'default=' + routine, 10, 300, 'ship_look', ship),
            ]
        # both run on their own from here: the courier gets a trade order, the miner sets off for its resources
        return steps + [
            ('account_start', 'op', 'account'),
            ('traded', 'try', 'TradePerform/', 30, 5400, 'ship_look', Routines.TRADERS[k]),
            ('mine_off', 'try', 'moved=true', 60, 1800, 'ship_moved', Routines.MINERS[k], 5000),
            ('settle', 'wait', 120),
            ('mined', 'op', 'cargo_gain', Routines.MINERS[k]),
            ('trade_end', 'op', 'ship_look', Routines.TRADERS[k]),
            ('mine_end', 'op', 'ship_look', Routines.MINERS[k]),
            ('account_end', 'op', 'account'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', ships[k]) for word, routine, ships in Routines.KINDS for k in PLAYERS] + [('account',)]

    @staticmethod
    def plan(a):
        return [[(40, 'wallet', a.credits), (120 + 30 * (k - 1), 'chain', Routines.LIMIT, Routines.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            entry_checks(check, c, k, (('behaviour', 'MapMenu', 'buttonDefaultOrderConfirm'),))
            for word, routine, ships in Routines.KINDS:
                what = 'courier' if word == 'trade' else 'miner'
                fleet_check(check, c, k, word + '_look', what)
                row = held(c, word + '_set', 'default=' + routine)
                check('behaviour', bool(row), 'player %d: %s' % (k, "the %s's default behaviour is %s at tick %d" % (what, routine, row['tick']) if row else
                      'the %s did not get %s (new %s, ware %s, range %s, confirm %s; the ship: default %s)' %
                      (what, routine, shown(c, word + '_new', 20), shown(c, word + '_ware', 20), shown(c, word + '_range', 20), shown(c, word + '_confirm', 20),
                       rig.field(shown(c, word + '_set', 600), 'default'))))
            # what the routines then did is the game's: one buyer and one seller of the ware are in the sector, and the
            # sector yields nothing to mine (runs p3 of 19 Nov: one courier took the deal, the miners stayed)
            row = held(c, 'traded', r'TradePerform/')
            check.note('traded', 'player %d: %s' % (k, 'the courier took a trade of its own at tick %d (queue %s)' % (row['tick'], rig.field(row['text'], 'orders')) if row else
                       'the courier found no trade in three minutes (its queue at the end: %s)' % rig.field(shown(c, 'trade_end', 600), 'orders')))
            row = held(c, 'mine_off', r'moved=true')
            check.note('mining', 'player %d: %s' % (k, 'the miner set off on its own by tick %d (%s; its hold: %s)' % (row['tick'], row['text'].strip(), shown(c, 'mined', 40)) if row else
                       'the miner stayed where it was for a minute (%s)' % shown(c, 'mine_off', 60).strip()))
            paid = [last_answer(c, name) for name in ('account_start', 'account_end')]
            if all(paid):
                check.note('money', 'player %d: the account read %s when the routines began and %s at the end (one wallet for both players)' % (k, paid[0]['text'], paid[1]['text']))
        took = [k for k in PLAYERS if held(clients[k], 'traded', r'TradePerform/')]
        check('traded', bool(took), 'a courier on automatic trading took a trade of its own: %s' % (', '.join("player %d's" % k for k in took) or 'none in three minutes'))


# ---- a ship's systems ----------------------------------------------------------------------------------------------
class Systems:
    """Each player sets its own ship's weapon groups, flight assist and travel mode, and a fleet warship's turrets and drones."""
    name = 'systems'
    minutes = 5
    marks = ('travel_on', 'part_done')
    # An Argon frigate and an Argon destroyer of the sector with their pilots (ILV-889 and EDR-066, on patrols of their
    # own until the fleet fixture hands them to the player faction): ships with turrets, which the players' own
    # scouts lack. The frigate has four single turrets and defence drones (run p1, 19 Nov).
    SHIPS = {1: '00000000000a214c', 2: '000000000006f1e7'}
    # other ships whose settings the last reading lists (what another frigate and a carrier hold)
    SURVEY = ('000000000008f987', '0000000000074c58')
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 7000
    DRONES = 'defence'

    @staticmethod
    def options(s):
        s.add_argument('--turrets', default='attackfighters', help='the mode all turrets of the warship get')
        s.add_argument('--group', default='missiledefence', help='the mode its first turret or turret group gets after that')

    @staticmethod
    def chain(k, a):
        ship = Systems.SHIPS[k]
        steps = [
            ('own_start', 'op', 'systems_look', k),
            ('pilot_start', 'op', 'pilot_look'),
            # the docked menu's weapon configuration: weapon 1 joins secondary group 2, which becomes the active one
            ('wg', 'op', 'weapon_group', k, 1, False, 2, True),
            ('wg_done', 'try', r'weapons=%d+:[^, ]*s2', 10, 300, 'systems_look', k),
            ('active', 'op', 'wgroup', 0, 2),
            ('active_done', 'try', r'active=%d+/2 ', 10, 300, 'systems_look', k),
            # flight assist off and on again, travel mode on and off (the keys and the docked menu's mode list)
            ('assist', 'op', 'flight_assist'),
            ('assist_off', 'try', 'assist=false', 10, 300, 'pilot_look'),
            ('assist_back', 'op', 'flight_assist'),
            ('assist_on', 'try', 'assist=true', 10, 300, 'pilot_look'),
            ('travel', 'op', 'travel'),
            ('travel_on', 'try', 'activity=travel', 10, 600, 'pilot_look'),
            ('travel_wait', 'wait', 240),
            ('travel_stop', 'op', 'travel_stop'),
            ('travel_off', 'try', 'activity=none', 10, 600, 'pilot_look'),
            # the fleet warship, as the map's loadout page sets it
            ('look_start', 'op', 'ship_look', ship),
            ('fleet_start', 'op', 'systems_look', ship),
            ('turrets', 'op', 'turrets_mode', a.turrets, ship),
            ('turrets_done', 'try', 'allmode=%s ' % a.turrets, 10, 300, 'systems_look', ship),
            ('part', 'op', 'part_mode', ship, a.group),                 # one turret (or turret group) gets another mode
            ('part_done', 'try', 'first=' + a.group + '/', 10, 300, 'systems_look', ship),
            ('partoff', 'op', 'part_armed', ship, False),               # ...and is disarmed
            ('partoff_done', 'try', 'first=' + a.group + '/false', 10, 300, 'systems_look', ship),
            ('disarm', 'op', 'turrets_armed', False, ship),
            ('disarm_done', 'try', 'allarmed=false ', 10, 300, 'systems_look', ship),
            ('arm', 'op', 'turrets_armed', True, ship),
            ('arm_done', 'try', 'allarmed=true ', 10, 300, 'systems_look', ship),
            ('drone', 'op', 'drone_set', ship, Systems.DRONES, 2),
            ('drone_done', 'try', Systems.DRONES + '/[^/]+#2/', 10, 150, 'systems_look', ship),
            ('dronearm', 'op', 'drone_armed', ship, Systems.DRONES, False),
            ('dronearm_done', 'try', Systems.DRONES + '/[^/]+/false/', 10, 150, 'systems_look', ship),
            ('settle', 'wait', 120),
            ('own_end', 'op', 'systems_look', k),
            ('fleet_end', 'op', 'systems_look', ship),
        ]
        if k == 1:
            steps += [('survey_%d' % i, 'op', 'systems_look', other) for i, other in enumerate(Systems.SURVEY)]
        return steps

    @staticmethod
    def watch(a):
        return [('systems_look', 1), ('systems_look', 2), ('systems_look', Systems.SHIPS[1]), ('systems_look', Systems.SHIPS[2])]

    @staticmethod
    def plan(a):
        return [[(120 + 30 * (k - 1), 'chain', Systems.LIMIT, Systems.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            start = last_answer(c, 'own_start')
            text = start['text'] if start else ''
            check('fixture', (rig.field(text, 'weapons') or '0')[0] != '0', "player %d's own ship has weapons to group: %s" % (k, text[:200] or 'no row'))
            for name, step, pattern, did in (
                    ('grouped', 'wg_done', r'weapons=\d+:[^, ]*s2', 'weapon 1 is in secondary group 2'),
                    ('active', 'active_done', r'active=\d+/2 ', 'secondary group 2 is the active one'),
                    ('assist', 'assist_off', r'assist=false', 'flight assist is off'),
                    ('assist', 'assist_on', r'assist=true', 'flight assist is on again'),
                    ('travel', 'travel_on', r'activity=travel', 'travel mode is on'),
                    ('travel', 'travel_off', r'activity=none', 'travel mode is off again')):
                row = held(c, step, pattern)
                check(name, bool(row), 'player %d: %s' % (k, '%s at tick %d' % (did, row['tick']) if row else
                      'not done: %s (the call answered %s; read: %s)' % (did, shown(c, step.split('_')[0], 40), shown(c, step, 150))))
            text = fleet_check(check, c, k, 'look_start', 'warship')
            start = last_answer(c, 'fleet_start')
            before = start['text'] if start else ''
            check('fixture', rig.field(before, 'first') not in (None, 'none'), "player %d's warship has turrets: %s" % (k, before[:300] or 'no row'))
            for name, step, pattern, did in (
                    ('turrets', 'turrets_done', r'allmode=%s ' % a.turrets, 'all its turrets are set to %s' % a.turrets),
                    ('part', 'part_done', r'first=%s/' % a.group, 'its first turret part is set to %s (%s)' % (a.group, shown(c, 'part', 40))),
                    ('part', 'partoff_done', r'first=%s/false' % a.group, 'that part is disarmed'),
                    ('disarmed', 'disarm_done', r'allarmed=false ', 'all its turrets are disarmed'),
                    ('armed', 'arm_done', r'allarmed=true ', 'all its turrets are armed again')):
                row = held(c, step, pattern)
                check(name, bool(row), 'player %d: %s' % (k, '%s at tick %d' % (did, row['tick']) if row else
                      'not done: %s (the call answered %s; read: %s)' % (did, shown(c, step.split('_')[0], 40), shown(c, step, 260))))
            if (rig.field(before, 'drones') or '0')[0] == '0':
                check.note('drones', "player %d's warship holds no drones (%s): their mode was not set" % (k, rig.field(before, 'drones')))
            else:
                for name, step, pattern, did in (
                        ('drones', 'drone_done', Systems.DRONES + r'/[^/]+#2/', 'its %s drones have their second mode' % Systems.DRONES),
                        ('drones', 'dronearm_done', Systems.DRONES + r'/[^/]+/false/', 'its %s drones are disarmed' % Systems.DRONES)):
                    row = held(c, step, pattern)
                    check(name, bool(row), 'player %d: %s' % (k, '%s at tick %d (%s)' % (did, row['tick'], rig.field(row['text'], 'drones')) if row else
                          'not done: %s (the call answered %s; read: %s)' % (did, shown(c, step.split('_')[0], 40), rig.field(shown(c, step, 900), 'drones'))))
        for i, other in enumerate(Systems.SURVEY):
            row = last_answer(clients[1], 'survey_%d' % i)
            if row:
                check.note('survey', 'ship %s: %s' % (other.lstrip('0'), row['text'][:300]))


# ---- an enemy of one's own choosing --------------------------------------------------------------------------------
class Hostile:
    """Each player marks a neutral ship as hostile (the interact menu's entry and X4's confirmation)."""
    name = 'hostile'
    minutes = 4
    marks = ('marked',)
    # Two Argon freighters of the sector on trade routines of their own (KRI-213 and ZOZ-983): nobody's fleet.
    SHIPS = {1: '000000000009e58a', 2: '0000000000080742'}
    sets = ()
    LIMIT = 4000

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        ship = Hostile.SHIPS[k]
        return [
            ('look_start', 'op', 'relation_look', ship),
            ('mark', 'op', 'mark_hostile', ship),
            ('marked', 'try', 'hostile=true', 10, 600, 'relation_look', ship),
            ('settle', 'wait', 300),
            ('look_end', 'op', 'relation_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('relation_look', Hostile.SHIPS[k]) for k in PLAYERS]

    @staticmethod
    def plan(a):
        return [[(120 + 60 * (k - 1), 'chain', Hostile.LIMIT, Hostile.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            start = shown(c, 'look_start', 80)
            check('fixture', 'hostile=false' in start and 'owner=player' not in start, "player %d's target at the start: %s" % (k, start.strip()))
            row = held(c, 'marked', r'hostile=true')
            check('marked', bool(row), 'player %d: %s' % (k, 'the ship is hostile at tick %d (%s); ten seconds later: %s' % (row['tick'], row['text'].strip(), shown(c, 'look_end', 60).strip()) if row else
                  'the ship is not hostile (the call answered %s; %s)' % (shown(c, 'mark', 30), shown(c, 'marked', 60).strip())))
        # the other client reads the same relation: one faction
        rows = sorted(clients[2]['ops'].get('relation_look', []))
        if rows:
            check.note('relations', 'client 2 reads at tick %d: %s' % (rows[-1][0], ' | '.join(x[2].strip() for x in rows[-2:])))
        for n in PLAYERS:
            refused = {key: count for key, count in clients[n]['refused'].items() if 'RelationBoost' in key}
            check('shared', not refused, 'client %d: %s' % (n, 'the call was not refused' if not refused else 'refused: %s' % refused))


# ---- repeat orders -------------------------------------------------------------------------------------------------
class TradeLoop:
    """Each player puts a fleet courier on repeat orders: buy at one station, sell at another, and again."""
    name = 'tradeloop'
    minutes = 15
    marks = ('bought', 'sold', 'again')
    SHIPS = FleetTrade.SHIPS
    # A police fighter of the player's (HSG-795) docks at the buying station first: a station's offers are known to
    # the player only while a ship of the player's is near it, and a sale order with no offer in sight never sells (run
    # p6 of 19 Nov: the loop went round, SingleSell found nothing 27 km away). A person would send a scout the same way.
    SPOTTER = '00000000000a5722'
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s'}" % (SHIPS[1], SHIPS[2], SPOTTER),)
    LIMIT = 24000

    @staticmethod
    def options(s):
        s.add_argument('--buy-station', default=Trade.BUY, help='saved ID of the station that sells the ware')
        s.add_argument('--sell-station', default=Trade.SELL, help='saved ID of the station that buys it')
        s.add_argument('--ware', default=Trade.WARE)
        s.add_argument('--amount', type=int, default=Trade.AMOUNT)
        s.add_argument('--credits', type=int, default=Trade.CREDITS, help='money the fixture adds to the account before the run')

    @staticmethod
    def chain(k, a):
        ship = TradeLoop.SHIPS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('cargo_start', 'op', 'cargo', a.ware, ship),
            ('entry_loop', 'op', 'menu_entry', 'MapMenu', 'buttonConfirmTradeLoop'),
            # the courier's own routine ends: Wait as its default behaviour
            ('behaviour', 'op', 'behaviour', ship, 'Wait'),
            ('behaviour_wait', 'wait', 30),
            ('behaviour_confirm', 'op', 'behaviour_confirm', ship),
            ('behaviour_set', 'try', 'default=Wait', 10, 300, 'ship_look', ship),
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
        ] + ([('spot', 'op', 'dock', TradeLoop.SPOTTER, a.sell_station),
              ('spotted', 'poll', 'buy=', 60, 9000, 'trade_look', a.sell_station, a.ware)] if k == 1 else
             [('spotted', 'poll', 'buy=', 60, 9000, 'trade_look', a.sell_station, a.ware)]) + [
            # the behaviour page's "Repeat orders", then the trade menu's loop Confirm twice: buy here, sell there
            ('loop', 'op', 'behaviour_loop', ship),
            ('loop_wait', 'wait', 30),
            ('buy', 'op', 'trade_loop_order', ship, 'SingleBuy', a.buy_station, a.ware, a.amount),
            ('buy_wait', 'wait', 20),
            ('sell', 'op', 'trade_loop_order', ship, 'SingleSell', a.sell_station, a.ware, 0),
            ('queued', 'try', 'orders=[2-9],.*SingleBuy.*SingleSell', 10, 300, 'ship_look', ship),
            ('bought', 'poll', '^amount=%d ' % a.amount, 60, 9000, 'cargo', a.ware, ship),
            ('sold', 'poll', '^amount=0 ', 60, 9000, 'cargo', a.ware, ship),
            ('sold_look', 'op', 'ship_look', ship),
            ('again', 'poll', '^amount=%d ' % a.amount, 60, 9000, 'cargo', a.ware, ship),     # the loop: the buy once more
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('cargo', a.ware, TradeLoop.SHIPS[k]) for k in PLAYERS] + [('ship_look', TradeLoop.SHIPS[k]) for k in PLAYERS]

    @staticmethod
    def plan(a):
        return [[(40, 'wallet', a.credits), (60 + 30 * (k - 1), 'chain', TradeLoop.LIMIT, TradeLoop.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_start', 'courier')
            entry_checks(check, c, k, (('loop', 'MapMenu', 'buttonConfirmTradeLoop'),))
            queued = held(c, 'queued', r'SingleSell')
            check('queued', bool(queued), 'player %d: %s' % (k, 'repeat orders and both orders in the queue at tick %d (%s; %s, %s)' %
                  (queued['tick'], rig.field(queued['text'], 'orders'), shown(c, 'buy', 40), shown(c, 'sell', 40)) if queued else
                  'the orders are not in the queue (loop %s, buy %s, sell %s; the queue: %s)' %
                  (shown(c, 'loop', 20), shown(c, 'buy', 40), shown(c, 'sell', 40), rig.field(shown(c, 'queued', 600), 'orders'))))
            for name, did in (('bought', 'bought'), ('sold', 'sold'), ('again', 'bought again: the queue went round')):
                pattern = r'^amount=0 ' if name == 'sold' else r'^amount=%d ' % a.amount
                row = held(c, name, pattern)
                check(name, bool(row), 'player %d: %s' % (k, 'the courier %s at tick %d' % (did, row['tick']) if row else
                      'the courier has not %s (its hold: %s; its queue: %s)' % (did, shown(c, name, 60), rig.field(shown(c, 'look_end', 600) or shown(c, 'sold_look', 600), 'orders'))))
        rows = sorted(clients[1]['ops'].get('cargo', []))
        if rows:
            check.note('money', 'the account read %s at tick %d and %s at tick %d' % (rig.field(rows[0][2], 'money'), rows[0][0], rig.field(rows[-1][2], 'money'), rows[-1][0]))


# ---- wares from ship to ship ---------------------------------------------------------------------------------------
class Exchange:
    """Each player has a fleet courier hand part of its cargo to a fleet capital ship (the map's ware exchange)."""
    name = 'exchange'
    minutes = 10
    marks = ('queued', 'given')
    # The two couriers of `fleettrade` and the two capital ships of `storage`, handed to the player faction by the
    # fleet fixture; the hold fixture puts energy cells into the couriers.
    SHIPS, HOSTS = FleetTrade.SHIPS, {1: '0000000000074c58', 2: '00000000000751bf'}
    WARE, HELD, GIVEN = 'energycells', 50, 30
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (SHIPS[1], SHIPS[2], HOSTS[1], HOSTS[2]),)
    LIMIT = 16000

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        ship, host = Exchange.SHIPS[k], Exchange.HOSTS[k]
        steps = []
        for who in (ship, host):          # both end their own routines: Wait as the default behaviour, an empty queue
            word = 'ship' if who == ship else 'host'
            steps += [(word + '_look', 'op', 'ship_look', who),
                      (word + '_wait', 'op', 'behaviour', who, 'Wait'),
                      (word + '_pause', 'wait', 30),
                      (word + '_confirm', 'op', 'behaviour_confirm', who),
                      (word + '_waiting', 'try', 'default=Wait', 10, 300, 'ship_look', who),
                      (word + '_clear', 'op', 'clear', who)]
        return steps + [
            ('settle', 'wait', 60),
            ('entry_trade', 'op', 'menu_entry', 'MapMenu', 'buttonConfirmTrade'),
            ('hold_start', 'op', 'cargo', Exchange.WARE, ship),
            ('host_start', 'op', 'cargo', Exchange.WARE, host),
            # the trade menu in its exchange mode: virtual cargo on both ships, the list, Confirm, the menu's close
            ('vcargo_on', 'op', 'exchange_vcargo', ship, host, True),
            ('offers', 'poll', 'offers=[1-9]', 10, 600, 'exchange_look', ship, host, Exchange.WARE),
            ('give', 'op', 'trade_exchange', ship, host, Exchange.WARE, Exchange.GIVEN),   # the exchange menu's Confirm
            ('vcargo_off', 'op', 'exchange_vcargo', ship, host, False),
            ('queued', 'try', 'orders=[1-9]', 10, 300, 'ship_look', ship),
            ('given', 'poll', '^amount=%d ' % (Exchange.HELD - Exchange.GIVEN), 60, 9000, 'cargo', Exchange.WARE, ship),
            # the wares reach the capital ship a few seconds after they leave the courier (run p6 of 19 Nov)
            ('host_end', 'try', '^amount=%d ' % Exchange.GIVEN, 30, 900, 'cargo', Exchange.WARE, host),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('cargo', Exchange.WARE, ship) for group in (Exchange.SHIPS, Exchange.HOSTS) for ship in (group[1], group[2])] + \
               [('ship_look', Exchange.SHIPS[k]) for k in PLAYERS]

    @staticmethod
    def plan(a):
        kit = [(40 + k, 'hold_stock', Exchange.SHIPS[k], Exchange.WARE, Exchange.HELD) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Exchange.LIMIT, Exchange.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'ship_look', 'courier')
            fleet_check(check, c, k, 'host_look', 'capital ship')
            entry_checks(check, c, k, (('trade', 'MapMenu', 'buttonConfirmTrade'),))
            start = last_answer(c, 'hold_start')
            had = rig.field(start['text'], 'amount') if start else None
            check('fixture', had is not None and int(had) >= Exchange.HELD, "player %d's courier holds %s %s at the start" % (k, had, Exchange.WARE))
            queued = held(c, 'queued', r'orders=[1-9]')
            row = held(c, 'given', r'^amount=%d ' % (Exchange.HELD - Exchange.GIVEN))
            before, after = (rig.field(shown(c, name, 60), 'amount') for name in ('host_start', 'host_end'))
            check('given', bool(row), 'player %d: %s' % (k, 'the courier holds %d %s at tick %d and the capital ship %s (was %s; the order in the queue at tick %s: %s)' %
                  (Exchange.HELD - Exchange.GIVEN, Exchange.WARE, row['tick'], after, before, queued['tick'] if queued else '?',
                   rig.field(queued['text'], 'orders') if queued else '-') if row else
                  'nothing changed hands (the exchange list: %s; the call answered %s; the queue: %s; the courier: %s)' %
                  (shown(c, 'offers', 60), shown(c, 'give', 30), rig.field(shown(c, 'look_end', 600), 'orders'), shown(c, 'given', 60))))
            if row and before is not None and after is not None:
                check('received', int(after) - int(before) == Exchange.GIVEN, 'player %d: the capital ship gained %d %s' % (k, int(after) - int(before), Exchange.WARE))


# ---- a ship aboard a ship ------------------------------------------------------------------------------------------
class Storage:
    """Each player docks a fleet fighter at a fleet capital ship, puts it into that ship's internal storage and takes it out again."""
    name = 'storage'
    minutes = 10
    marks = ('docked', 'stored', 'fetched')
    # Two Argon fighters with their pilots (ROQ-362 and RVS-616) and two capital ships of the sector that take small
    # ships aboard (the carrier FBA-908 and the resupply ship NPH-107), all handed to the player faction by the fixture.
    SHIPS = {1: '00000000000a56bf', 2: '00000000000a7949'}
    HOSTS = {1: '0000000000074c58', 2: '00000000000751bf'}
    sets = ("native_gate_ui_replay_fleet={'%s','%s','%s','%s'}" % (SHIPS[1], SHIPS[2], HOSTS[1], HOSTS[2]),)
    LIMIT = 16000

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        ship, host = Storage.SHIPS[k], Storage.HOSTS[k]
        return [
            ('look_start', 'op', 'ship_look', ship),
            ('host_start', 'op', 'ship_look', host),
            ('entry_dock', 'op', 'menu_entry', 'InteractMenu', 'orderDock'),
            # the capital ship ends its own patrol or supply run: Wait as its default behaviour
            ('behaviour', 'op', 'behaviour', host, 'Wait'),
            ('behaviour_wait', 'wait', 30),
            ('behaviour_confirm', 'op', 'behaviour_confirm', host),
            ('behaviour_set', 'try', 'default=Wait', 10, 300, 'ship_look', host),
            ('host_clear', 'op', 'clear', host),
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
            ('dock', 'op', 'dock', ship, host),                                   # "Dock at" the capital ship
            ('docked', 'poll', 'docked=true', 60, 10000, 'ship_look', ship),
            ('docked_wait', 'wait', 120),
            ('place_docked', 'op', 'storage_look', ship),
            ('store', 'poll', '^put', 10, 3000, 'store', ship),                    # "Put into storage", once the entry is active
            ('stored', 'try', 'outside=false', 10, 1800, 'storage_look', ship),
            ('stored_wait', 'wait', 300),
            ('retrieve', 'poll', '^requested', 10, 3000, 'retrieve', ship),        # "Retrieve from storage"
            ('fetched', 'try', 'outside=true', 10, 3600, 'storage_look', ship),
            ('fetched_wait', 'wait', 120),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', Storage.SHIPS[k]) for k in PLAYERS] + [('storage_look', Storage.SHIPS[k]) for k in PLAYERS] + [('ship_look', Storage.HOSTS[k]) for k in PLAYERS]

    @staticmethod
    def plan(a):
        return [[(120 + 30 * (k - 1), 'chain', Storage.LIMIT, Storage.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_start', 'fighter')
            fleet_check(check, c, k, 'host_start', 'capital ship')
            entry_checks(check, c, k, (('dock', 'InteractMenu', 'orderDock'),))
            docked = held(c, 'docked', r'docked=true')
            check('docked', bool(docked), 'player %d: %s' % (k, 'the fighter docked at the capital ship at tick %d (%s)' % (docked['tick'], shown(c, 'place_docked', 110)) if docked else
                  'the fighter did not dock (%s)' % shown(c, 'docked')))
            # the replayed calls of this player on both clients
            calls = [[x for x in clients[n]['built'] if x[1] == k and (x[2].startswith('PutShipIntoStorage') or x[2].startswith('RequestShipFromInternalStorage2'))] for n in PLAYERS]
            row = held(c, 'stored', r'outside=false')
            put, greyed = held(c, 'store', r'^put'), [x for x in answers(c, 'store') if x['text'].startswith('greyed')]
            check('stored', bool(row and put), 'player %d: %s' % (k, 'the fighter is in the internal storage at tick %d (four seconds after the docking the entry was greyed out for another %d ticks: %s)' %
                  (row['tick'], put['tick'] - greyed[0]['tick'] if greyed else 0, greyed[0]['text'] if greyed else 'never') if row and put else
                  'the fighter was not stored (the call answered %s; before: %s; then: %s)' % (shown(c, 'store', 40), shown(c, 'place_docked', 110), shown(c, 'stored', 110))))
            row = held(c, 'fetched', r'outside=true')
            check('fetched', bool(row) and bool(held(c, 'retrieve', r'^requested')), 'player %d: %s' % (k, 'the fighter is back at an outside dock at tick %d' % row['tick'] if row and held(c, 'retrieve', r'^requested') else
                  'the fighter did not come out (the call answered %s; then: %s)' % (shown(c, 'retrieve', 40), shown(c, 'fetched', 110))))
            check('replayed', len(calls[0]) >= 2 and calls[0] == calls[1], 'player %d: both calls ran on both clients (%s)' % (k, ', '.join('%s at tick %d' % (x[2], x[0]) for x in calls[0]) or
                  'client 1 %s, client 2 %s' % (calls[0][:2], calls[1][:2])))


# ---- an abandoned ship ---------------------------------------------------------------------------------------------
class Claim:
    """Each player has a fleet frigate claim an abandoned ship: a marine flies over and the ship is the player's."""
    name = 'claim'
    minutes = 8
    marks = ('claim', 'claimed')
    # The two Argon frigates of `systems`; the fixtures give each two marines and put an ownerless scout near it.
    SHIPS = {1: '00000000000a214c', 2: '000000000008f987'}
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 12000
    ABANDON_AT = 900          # when the fixture makes the abandoned ships: the frigates have stopped by then

    @staticmethod
    def options(s):
        s.add_argument('--metres', type=int, default=1500, help='how far from the frigate its abandoned ship appears')
        s.add_argument('--ask', action='store_true', help='leave the standing order for a found abandoned ship as it is: the frigate asks its player for orders '
                                                          '(an interactive notification; it parted the clients until the gate of 19 Nov)')
        s.add_argument('--answer', action='store_true', help='with the question on: a player answers the first one (the key on the notification) and picks '
                                                             '"Claim it" in the conversation, so frigate 1 claims its ship by itself; the other player tries to '
                                                             'answer two seconds later (nothing raised: the conversation is taken or the question over) and has '
                                                             'frigate 2 claim the second ship by order when the questions are over')
        s.add_argument('--answer-by', type=int, choices=(1, 2), default=1, help='with --answer: the player who answers (2: a player 2..N answers, with '
                                                                                'conversation owners; the conversation is its own)')

    @staticmethod
    def wreck(k):
        return 'X4LAN_Abandoned_%d' % k

    @staticmethod
    def chain(k, a):
        ship, name = Claim.SHIPS[k], Claim.wreck(k)
        # the faction's standing order for "found an abandoned ship" (signal 2): ignore, and do not ask (the op's call
        # sets no "ask"); one player sets it for the faction
        quiet = [('quiet', 'op', 'fac_response', 2, 2), ('quiet_wait', 'wait', 20)] if k == 1 and not (a.ask or a.answer) else []
        if a.answer:
            # The question is on every client's monitor about a second after the abandoned ship appears, for ten seconds:
            # frigate 1's comes first. The answering player presses the key at once, the other two seconds later (while
            # a player is in the conversation that follows an answer, X4 lets no other ship ask, run p6 of 19 Nov). The
            # answer makes frigate 1 claim its ship; the other player has frigate 2 claim the second by order.
            first = k == a.answer_by
            asked = [('question', 'poll', 'question=[1-9]', 5, 2400, 'question_look')] + \
                ([] if first else [('answer_pause', 'wait', 60)]) + [('answer', 'op', 'question_answer')]
            ours = asked + [('answer_wait', 'wait', 90),
                            ('choose', 'op', 'dialog', 1),                        # the conversation's first choice: "Claim it"
                            ('crew', 'op', 'ship_look', ship)] if first else \
                asked + [('questions_over', 'wait', 900),
                         ('crew', 'op', 'ship_look', Claim.SHIPS[2]),
                         ('claim', 'op', 'claim', Claim.SHIPS[2], Claim.wreck(2))]
        else:
            ours = [('wreck_wait', 'wait', 60),
                    ('crew', 'op', 'ship_look', ship),
                    ('claim', 'op', 'claim', ship, name)]                         # the interact menu's "Claim"
        return quiet + [
            ('orders_start', 'op', 'settings_look'),
            ('look_start', 'op', 'ship_look', ship),
            # the frigate ends its patrol and stops: Wait as its default behaviour
            ('behaviour', 'op', 'behaviour', ship, 'Wait'),
            ('behaviour_wait', 'wait', 30),
            ('behaviour_confirm', 'op', 'behaviour_confirm', ship),
            ('behaviour_set', 'try', 'default=Wait', 10, 300, 'ship_look', ship),
            ('clear', 'op', 'clear', ship),
            ('wreck', 'poll', 'state=ok', 30, 2400, 'wreck_look', name),          # the fixture's abandoned ship is there
        ] + ours + [
            ('claimed', 'poll', 'owner=player', 60, 7200, 'wreck_look', name),
            ('settle', 'wait', 120),
            ('wreck_end', 'op', 'wreck_look', name),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', Claim.SHIPS[k]) for k in PLAYERS] + [('wreck_look', Claim.wreck(k)) for k in PLAYERS]

    @staticmethod
    def plan(a):
        kit = [(50, 'marines_stock', Claim.SHIPS[k], 2) for k in PLAYERS] + [(Claim.ABANDON_AT + 30 * (k - 1), 'abandon', Claim.SHIPS[k], Claim.wreck(k), a.metres) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Claim.LIMIT, Claim.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_start', 'frigate')
            if k == 1:
                asks = a.ask or a.answer
                check.note('question', 'the standing order for a found abandoned ship: %s (%s)' %
                           (shown(c, 'quiet', 60) if not asks else 'left as it is', 'the frigates ask nobody' if not asks else 'the frigates ask their player: an interactive notification'))
            if a.answer:
                # the answers as every client applied them (the conversation family's event of the answering slot), and the
                # choice; the other player's answer raised nothing (the conversation taken, or the question over)
                rows = [[x for x in clients[n]['applied'] if x[2].startswith('answer(') and x[1] == k] for n in PLAYERS]
                said = shown(c, 'answer', 60)
                if k == a.answer_by:
                    check('answered', said.startswith('answered') and len(rows[0]) == 1 and rows[0] == rows[1],
                          'player %d: %s' % (k, 'its answer to the frigate\'s question was raised on both clients at tick %d (%s), then "Claim it" (%s)' %
                                            (rows[0][0][0], rows[0][0][2], shown(c, 'choose', 20)) if said.startswith('answered') and rows[0] and rows[0] == rows[1] else
                                            'no answer on both clients (the call said %s; client 1 %s, client 2 %s; the question: %s)' %
                                            (said, rows[0][:2], rows[1][:2], shown(c, 'question', 40))))
                else:
                    # the other player's key two seconds later: nothing raised (the conversation taken, the question over),
                    # or the answer to another ship's question that came up by then, the same on both clients; never the
                    # first question a second time
                    refused = {key: count for key, count in c['refused'].items() if 'RaisePlayerInteractionEvent' in key}
                    first = [[x for x in clients[n]['applied'] if x[2].startswith('answer(') and x[1] == a.answer_by] for n in PLAYERS]
                    again = any(x[2] == y[2] for x in rows[0] for y in first[0])
                    check('second', rows[0] == rows[1] and not again, "player %d: its key after player %d's answer %s (the call said %s)" %
                          (k, a.answer_by, ('answered another question on both clients: %s' % ', '.join(x[2] for x in rows[0])) if rows[0] and rows[0] == rows[1] and not again else
                           ('raised nothing on either client (%s)' % (('refused at the capture: %s' % refused) if refused else 'taken or over at the apply')) if not rows[0] and not rows[1] else
                           'differs between the clients or answered the first question again: client 1 %s, client 2 %s' % (rows[0], rows[1]), said))
                    check.note('asked', "player %d's turn: %s" % (k, 'a second question came' if len([x for x in answers(c, 'question') if 'question=' in x['text']]) > 1 else
                               'no other question while the conversation ran (X4 lets one question through at a time)'))
            crew = shown(c, 'crew', 900)
            check('fixture', 'marine:' in crew, "player %d's frigate has marines aboard: people %s" % (k, rig.field(crew, 'people')))
            before = held(c, 'wreck', r'state=ok')
            check('fixture', bool(before) and 'owner=ownerless' in before['text'] and 'claimable=true' in before['text'],
                  "player %d's abandoned ship: %s" % (k, before['text'] if before else shown(c, 'wreck')))
            calls = [[x for x in clients[n]['built'] if x[1] == k and x[2].startswith('ClaimShip')] for n in PLAYERS]
            answer = shown(c, 'claim', 60)
            if not (a.answer and k == a.answer_by):   # (frigate 1 claims by itself after the answer)
                check('ordered', answer.startswith('claimed=true') and len(calls[0]) >= 1 and calls[0] == calls[1], 'player %d: %s' % (k, 'the claim ran on both clients at tick %d (%s)' % (calls[0][0][0], answer)
                      if answer.startswith('claimed=true') and calls[0] and calls[0] == calls[1] else 'no claim on both clients (the call answered %s; client 1 %s, client 2 %s)' % (answer, calls[0][:2], calls[1][:2])))
            row = held(c, 'claimed', r'owner=player')
            check('claimed', bool(row), 'player %d: %s' % (k, 'the ship is the player faction\'s at tick %d (%s)' % (row['tick'], row['text'].strip()) if row else
                  'the ship stayed ownerless (%s)' % shown(c, 'claimed', 120)))


# ---- a fleet ship's deployables, and mining ------------------------------------------------------------------------
class Mining:
    """Each player has a fleet miner drop two resource probes at places a few kilometres off, and mine if the sector yields anything."""
    name = 'mining'
    minutes = 10
    marks = ('dropped_east', 'dropped_west')
    # Two miners for solids of the sector with their pilots (DAH-048 and IYB-310, on mining routines of their own until
    # the fleet fixture hands them to the player faction).
    SHIPS = {1: '000000000008822a', 2: '0000000000095f9a'}
    SECTOR = '0000000000000729'
    # (a miner's deployable storage was full of probes in run p3, so the fixture's satellite did not go in: probes only)
    PROBE, WORD = 'eq_arg_resourceprobe_01_macro', 'ResourceProbes'
    KINDS = (('east', 3000), ('west', -3000))
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (SHIPS[1], SHIPS[2]),)
    LIMIT = 16000

    @staticmethod
    def options(s):
        s.add_argument('--ware', default='ore', help='what to mine')

    @staticmethod
    def chain(k, a):
        ship, sector = Mining.SHIPS[k], Mining.SECTOR
        steps = [
            ('look_start', 'op', 'ship_look', ship),
            ('hold_start', 'op', 'cargo', a.ware, ship),
            ('spot', 'op', 'mine_spot', sector, a.ware, ship),
            # the miner's own routine ends first: Wait as its default behaviour
            ('behaviour', 'op', 'behaviour', ship, 'Wait'),
            ('behaviour_wait', 'wait', 30),
            ('behaviour_confirm', 'op', 'behaviour_confirm', ship),
            ('behaviour_set', 'try', 'default=Wait', 10, 300, 'ship_look', ship),
            ('clear', 'op', 'clear', ship),
            ('settle', 'wait', 30),
        ]
        for n, (kind, east) in enumerate(Mining.KINDS, 1):
            # the interact menu's "Deploy" entry on a place of the sector for the selected ship: an order with its
            # place, the macro and the amount (longer than one event: it travels in parts)
            steps += [('held_' + kind, 'op', 'deploy_count', Mining.WORD, ship),
                      ('drop_' + kind, 'op', 'order', ship, 'DeployObjectAtPosition',
                       (('destination', ('at', sector, ship, east, 0, 2000)), ('objectstodeploy', Mining.PROBE), ('amountstodeploy', 1))),
                      ('dropped_' + kind, 'poll', 'launched=%d' % n, 60, 5000, 'deploy_count', Mining.WORD, ship)]
        return steps + [
            ('gain_start', 'op', 'cargo_gain', ship),
            ('mine', 'op', 'mine', ship, a.ware, sector),                       # the interact menu's "Mine" on a place that yields
            ('mining', 'try', 'MiningPlayer/', 10, 300, 'ship_look', ship),
            ('mined', 'try', 'gain=[1-9]', 60, 600, 'cargo_gain', ship),
            ('hold_end', 'op', 'cargo', a.ware, ship),
            ('look_end', 'op', 'ship_look', ship),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', Mining.SHIPS[k]) for k in PLAYERS] + [('cargo', a.ware, Mining.SHIPS[k]) for k in PLAYERS] + [('deploy_look', 1)]

    @staticmethod
    def plan(a):
        kit = [(40 + k, 'launch_stock', Mining.SHIPS[k], Mining.PROBE, 2) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Mining.LIMIT, Mining.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fleet_check(check, c, k, 'look_start', 'miner')
            for n, (kind, east) in enumerate(Mining.KINDS, 1):
                row = held(c, 'dropped_' + kind, r'launched=%d' % n)
                check('dropped', bool(row), 'player %d: %s' % (k, 'the miner dropped a probe at the place 3 km %s by tick %d (%s)' % (kind, row['tick'], row['text'].strip()) if row else
                      "no probe dropped %s (the order answered %s; the stock: %s; the miner's queue: %s)" %
                      (kind, shown(c, 'drop_' + kind, 40), shown(c, 'dropped_' + kind, 60), rig.field(shown(c, 'look_end', 600), 'orders'))))
            # the order's parts as both clients applied them
            parts = [[x for x in clients[n]['applied'] if x[1] == k and x[2] in ('part', 'order=DeployObjectAtPosition')] for n in PLAYERS]
            check('order', len(parts[0]) >= 4 and parts[0] == parts[1], 'player %d: both deploy orders ran on both clients, each in two parts (%s)' %
                  (k, ', '.join('%s at tick %d' % (x[2], x[0]) for x in parts[0]) or 'client 1 %s, client 2 %s' % (parts[0][:4], parts[1][:4])))
            spot = shown(c, 'spot', 160)
            if not spot.startswith('at='):
                check.note('mining', 'player %d: no place within 200 km of the miner yields %s (%s): the "Mine" order was not given (%s)' % (k, a.ware, spot, shown(c, 'mine', 30)))
                continue
            queued = held(c, 'mining', r'MiningPlayer/')
            row = held(c, 'mined', r'gain=[1-9]')
            check('mining', bool(queued), 'player %d: %s' % (k, 'the mining order is in the queue at tick %d (the place: %s; the order answered %s; the hold gained %s)' %
                  (queued['tick'], spot, shown(c, 'mine', 60), rig.field(row['text'], 'gain') if row else 'nothing in 20 seconds') if queued else
                  'no mining order (the order answered %s; the queue: %s)' % (shown(c, 'mine', 60), rig.field(shown(c, 'look_end', 600), 'orders'))))


# ---- the faction's settings ----------------------------------------------------------------------------------------
class Settings:
    """Each player changes settings of the player information menu: standing orders, waiting ships, resupply, weapon mode, name, paint and logo; and its own ship's."""
    name = 'settings'
    minutes = 4
    marks = ('look_made',)
    sets = ()
    LIMIT = 5000
    NAME = 'X4LAN_Faction'
    # which half of the settings each player changes (--swap: the other half)
    ROLE = {1: 'a', 2: 'b'}

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        mine = [
            # the faction's standing order for one signal (its first response, then its second), ships that wait for the
            # player, the faction's name
            ('response_a', 'op', 'fac_response', 1, 1),
            ('response_a_wait', 'wait', 20),
            ('look_a', 'op', 'settings_look'),
            ('response', 'op', 'fac_response', 1, 2),
            ('wait_off', 'op', 'fac_setting', 'ships_wait', False),
            ('wait_off_done', 'try', 'ships_wait=false', 10, 300, 'settings_look'),
            ('wait_on', 'op', 'fac_setting', 'ships_wait', True),
            ('wait_on_done', 'try', 'ships_wait=true', 10, 300, 'settings_look'),
            ('name', 'op', 'fac_setting', 'name', Settings.NAME),
            ('name_done', 'try', 'name=' + Settings.NAME, 10, 300, 'settings_look'),
        ] if Settings.ROLE[k] == 'a' else [
            # another signal's standing order, the resupply level, the turrets' default mode, the paint and the logo
            ('response_a', 'op', 'fac_response', 2, 1),
            ('response_a_wait', 'wait', 20),
            ('look_a', 'op', 'settings_look'),
            ('response', 'op', 'fac_response', 2, 2),
            ('loadout', 'op', 'fac_setting', 'loadout', 0.5),
            ('loadout_done', 'try', 'loadout=0.50', 10, 300, 'settings_look'),
            ('mode', 'op', 'fac_setting', 'weapon_mode', 'attackenemies'),
            ('mode_done', 'try', 'weapon_mode=attackenemies', 10, 300, 'settings_look'),
            ('paint', 'op', 'fac_setting', 'paint', 2),
            ('logo', 'op', 'fac_setting', 'logo', 2),
        ]
        return [('look_start', 'op', 'settings_look'), ('own_start', 'op', 'systems_look', k)] + mine + [
            # this player's own ship: its answer to a signal and its resupply level (the map's behaviour and loadout pages)
            ('ship_response_a', 'op', 'fac_ship_response', 1, 1),
            ('ship_a_wait', 'wait', 20),
            ('own_a', 'op', 'systems_look', k),
            ('ship_response', 'op', 'fac_ship_response', 1, 2),
            ('ship_resupply', 'op', 'fac_setting', 'resupply', 0.5),
            ('ship_done', 'try', 'resupply=0.50', 10, 300, 'systems_look', k),
            ('settle', 'wait', 90),
            ('look_made', 'op', 'settings_look'),
            ('own_made', 'op', 'systems_look', k),
        ]

    @staticmethod
    def watch(a):
        return [('settings_look',), ('systems_look', 1), ('systems_look', 2)]

    @staticmethod
    def plan(a):
        return [[(120 + 300 * (k - 1), 'chain', Settings.LIMIT, Settings.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        def pair(c, step, signal_first=True):
            """'signal:response' of a response op's answer 'signal/response'."""
            row = last_answer(c, step)
            return row['text'].split()[0].replace('/', ':') if row and '/' in row['text'] else None

        for k in PLAYERS:
            c = clients[k]
            made = last_answer(c, 'look_made')
            after = made['text'] if made else ''
            first, want = pair(c, 'response_a'), pair(c, 'response')
            was = rig.field(shown(c, 'look_a', 900), 'responses') or ''
            done = bool(first and want) and first != want and first in was and want in (rig.field(after, 'responses') or '')
            check('order', done, 'player %d: %s' % (k, "the faction's standing order read %s, then %s" % (first, want) if done else
                  'the standing order did not follow (the calls answered %s and %s; read: %s, then %s)' %
                  (shown(c, 'response_a', 60), shown(c, 'response', 60), was, rig.field(after, 'responses'))))
            tests = ((('waiting', 'wait_off_done', r'ships_wait=false', 'ships do not wait for the player'), ('waiting', 'wait_on_done', r'ships_wait=true', 'ships wait for the player again'),
                      ('name', 'name_done', r'name=' + Settings.NAME, 'the faction is called ' + Settings.NAME)) if Settings.ROLE[k] == 'a' else
                     (('resupply', 'loadout_done', r'loadout=0\.50', 'the faction resupplies to the medium level'), ('mode', 'mode_done', r'weapon_mode=attackenemies', "the turrets' default mode is attackenemies")))
            for name, step, pattern, did in tests:
                row = held(c, step, pattern)
                check(name, bool(row), 'player %d: %s' % (k, '%s at tick %d' % (did, row['tick']) if row else
                      'not done: %s (the call answered %s; read: %s)' % (did, shown(c, step[:-5], 40), shown(c, step, 200))))
            if Settings.ROLE[k] == 'b':
                for what in ('paint', 'logo'):
                    row = last_answer(c, what)
                    value = row['text'].split()[0] if row else None
                    check(what, bool(value) and rig.field(after, what) == value.replace(' ', '_'), 'player %d: %s' % (k, 'the %s is %s' % (what, value) if value and rig.field(after, what) == value else
                          'the %s did not change (the call answered %s; read: %s)' % (what, shown(c, what, 60), rig.field(after, what))))
            own = last_answer(c, 'own_made')
            text = own['text'] if own else ''
            first, want = pair(c, 'ship_response_a'), pair(c, 'ship_response')
            was = rig.field(shown(c, 'own_a', 900), 'responses') or ''
            check('ship', bool(first and want) and first != want and first in was and want in (rig.field(text, 'responses') or '') and rig.field(text, 'resupply') == '0.50',
                  "player %d's own ship: its answer read %s, then %s; resupply level %s (was %s)" %
                  (k, first if first and first in was else 'not ' + str(first), want if want and want in text else 'not ' + str(want), rig.field(text, 'resupply'),
                   rig.field(shown(c, 'own_start', 900), 'resupply')))
        rows = sorted(clients[1]['ops'].get('settings_look', []))
        if rows:
            check.note('settings', 'at tick %d: %s' % (rows[-1][0], rows[-1][2][:330]))


# ---- the transporter between a station's rooms ------------------------------------------------------------------------
class Rooms:
    """Each player docks at a station, gets up, walks to the dock's transporter and travels to another room of the station."""
    name = 'rooms'
    minutes = 10
    sets = ()
    marks = ('out', 'at_pad', 'aimed', 'room', 'look_1', 'look_2', 'look_3', 'look_4') + tuple('cal_%d' % n for n in range(9))
    STATION = '00000000000434b1'      # the Argon factory of the station walk tests
    AWAY = '0000000000026e95'         # BBD-972, an Argon factory in cluster_08 (--apart: another cluster than CZF-533's cluster_14)
    GET_UP, BACK, TURN_RIGHT = 0x115, 27, 29   # INPUT_ACTION_GET_UP; FP_MOVE_BACKWARD (a docked small ship is left backwards); FP_TURN_RIGHT
    LIMIT = 17000
    FIND_EVERY = 300

    # The dock area's central transporter of CZF-533, in the station's frame (x, z): its floor (a docking bay's
    # connection02) offered the station's rooms, and the walk there from a ship's rear is open (run 1 of 21 Nov). The
    # bays' own transporters (connection27, X4's find_player_transporter_slot) lie behind walls: X4's walk check called
    # them out of reach and a straight walk stopped 25 m short.
    PAD = (0.0, 0.0)

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Rooms.STATION, help='saved ID of the station to dock at')
        s.add_argument('--room', default='Security Office', help="the room to travel to (a name in the transporter's list)")
        s.add_argument('--pad', type=float, nargs=2, default=Rooms.PAD, metavar=('X', 'Z'),
                       help="the transporter pad to walk to, in the station's frame")
        s.add_argument('--look', action='store_true', help='a look round only: out of the ship, then a picture of both windows at each quarter turn')
        s.add_argument('--direct', action='store_true', help="travel by the menu's call (TransportPlayerToTarget) instead of the crosshair, click and menu")
        s.add_argument('--calibrate', action='store_true', help='on the pad: each way of tilting and turning the view (recorded or local; mouselook or the FP axes), a picture after each')
        s.add_argument('--apart', action='store_true', help="players far apart: player 1 (player 2 with --swap) is put next to --away's station in "
                       "another cluster first and does it all there, while the other stays (the user's rule: a phase in different clusters)")
        s.add_argument('--away', default=Rooms.AWAY, help="with --apart: saved ID of the leaver's station")

    @staticmethod
    def leaves(k, a):
        return bool(getattr(a, 'apart', False)) and k == (2 if getattr(a, 'swap', False) else 1)

    @staticmethod
    def chain(k, a):
        away = Rooms.leaves(k, a)
        first = [('away', 'op', 'goto_obj', a.away, 3000), ('arrived', 'poll', '^sector=cluster_08', 5, 600, 'place')] if away else                 [('hold', 'wait', 600)] if getattr(a, 'apart', False) else []
        return first + [
            ('dock', 'until', '^docked', 'ai_dock_station', a.away if away else a.station, 9000),
            ('settle', 'wait', 150),
            ('seat', 'op', 'foot_where'),
            ('up', 'op', 'input', 'action', Rooms.GET_UP, 0),
            ('up_wait', 'wait', 150),
            ('stood', 'op', 'foot_where'),
            ('back_on', 'op', 'input', 'state', Rooms.BACK, 1),
            ('back', 'wait', 200),
            ('back_off', 'op', 'input', 'state', Rooms.BACK, 0),
            ('out', 'op', 'foot_where'),
            # the transporters around this player (MD finds them every FIND_EVERY ticks, canonical), the nearest walked to
        ] + ([step for n in range(1, 5) for step in (
                ('turn_%d_on' % n, 'op', 'input', 'state', Rooms.TURN_RIGHT, 1), ('turn_%d' % n, 'wait', 7),
                ('turn_%d_off' % n, 'op', 'input', 'state', Rooms.TURN_RIGHT, 0), ('settle_%d' % n, 'wait', 45),
                ('look_%d' % n, 'op', 'foot_where'), ('look_%d_wait' % n, 'wait', 60))] if a.look else []) + ([] if a.look else [
            # what the transporters around it are (MD, every FIND_EVERY ticks), and what the floor it stands on offers
            ('found', 'try', 'points=[1-9]', 30, 900, 'transporter_look'),
            ('targets_out', 'op', 'transport_list'),
            # the player's figure walks ahead by X4's NPC walk to the transporter's NPC waypoint (round the ledge
            # between the walkway and the pads), the player follows its trail and steps onto the nearest player
            # transporter; then the figure follows its player again (--pad X Z: a straight walk to a known pad instead)
        ] + ([('walk', 'until', '^there', 'walk_point', a.pad[0], a.pad[1], 0.5, 2400)] if a.pad != Rooms.PAD else [
            ('guide', 'op', 'avatar_guide', True),
            ('walk', 'until', '^there', 'walk_guided', 0.5, 5400),
            ('unguide', 'op', 'avatar_guide', False),
        ]) + [
            ('at_pad', 'op', 'foot_where'),
            ('targets', 'op', 'transport_list'),
            # as a person: look at the transporter, click, X4's TransporterMenu, the room's row, "Travel to"
            # (--direct: the menu's call itself, TransportPlayerToTarget)
        ] + (Rooms.calibration() if a.calibrate else []) + ([] if a.calibrate else [('travel', 'op', 'transport_named', a.room)] if a.direct else [
            ('aim', 'until', '^aim', 'transporter_aim', 4200),
            ('aimed', 'op', 'foot_where'),
            ('travel', 'until', '^there', 'transporter_use', a.room, 900),
        ]) + [
            ('travel_wait', 'wait', 300),
            ('room', 'op', 'foot_where'),
            ('targets_room', 'op', 'transport_list'),
        ])

    # The calibration (--calibrate): (name, op, kind, id, value, times) - each pressed `times` times 5 ticks apart, then
    # 40 ticks and a picture (mark cal_N). MOUSELOOK_YAW/PITCH 7/8, FP_YAW/FP_PITCH 0xd/0xe (an axis: set, then 0).
    CALIBRATION = [
        ('cal_1', 'input', 'range', 8, -0.1, 6),          # recorded mouselook pitch, down
        ('cal_2', 'input_local', 'range', 8, -0.1, 6),    # local mouselook pitch, down
        ('cal_3', 'input', 'range', 0xe, -1.0, 6),        # recorded FP pitch axis
        ('cal_4', 'input_local', 'range', 0xe, -1.0, 6),  # local FP pitch axis
        ('cal_5', 'input', 'range', 7, 0.1, 6),           # recorded mouselook yaw
        ('cal_6', 'input_local', 'range', 7, 0.1, 6),     # local mouselook yaw
        ('cal_7', 'input', 'range', 0xd, 1.0, 6),         # recorded FP yaw axis
        ('cal_8', 'input_local', 'range', 0xd, 1.0, 6),   # local FP yaw axis
    ]

    @staticmethod
    def calibration():
        steps = [('cal_0', 'op', 'foot_where')]
        for name, op, kind, ident, value, times in Rooms.CALIBRATION:
            for n in range(times):
                steps.append(('%s_%d' % (name, n), 'op', op, kind, ident, value))
                if ident in (0xd, 0xe):
                    steps.append(('%s_%d_zero' % (name, n), 'op', op, kind, ident, 0.0))
                steps.append(('%s_%d_wait' % (name, n), 'wait', 5))
            steps += [('%s_settle' % name, 'wait', 40), (name, 'op', 'foot_where'), ('%s_look' % name, 'wait', 30)]
        return steps

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2), ('figure_look',)]

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2)]
        find = [(t, 'transporter_find', k) for t in range(1500, Rooms.LIMIT, Rooms.FIND_EVERY) for k in PLAYERS]
        return [kit + find + [(60 + 30 * (k - 1), 'chain', Rooms.LIMIT, Rooms.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            if Rooms.leaves(k, a):
                there = last_answer(c, 'arrived', 'sector=')
                check('apart', bool(there), 'player %d left for another cluster: %s' % (k, there['text'][:90] if there else shown(c, 'arrived')))
            docked = last_answer(c, 'dock', 'docked')
            check('docked', bool(docked), 'player %d at the station: %s' % (k, 'tick %d' % docked['tick'] if docked else shown(c, 'dock')))
            out = last_answer(c, 'out')
            check('out', bool(out) and 'docked=' in out['text'], 'player %d out of its ship: %s' % (k, out['text'][:200] if out else shown(c, 'out')))
            found = last_answer(c, 'found', 'points=')
            check.note('found', 'player %d: player transporters around it (X4\'s find): %s; where it stood: %s' %
                       (k, found['text'][:160] if found else shown(c, 'found'), shown(c, 'targets_out', 160)))
            there = last_answer(c, 'walk', 'there')
            check('walked', bool(there), 'player %d: %s' % (k, 'at the pad at tick %d (%s)' % (there['tick'], there['text'][:160]) if there else shown(c, 'walk')))
            targets = last_answer(c, 'targets')
            check('targets', bool(targets) and a.room in targets['text'], "player %d: the transporter offers %s: %s" % (k, a.room, targets['text'][:300] if targets else shown(c, 'targets')))
            pad, room, went = last_answer(c, 'at_pad'), last_answer(c, 'room'), last_answer(c, 'travel')
            r0 = rig.field(pad['text'], 'room') if pad else None
            r1 = rig.field(room['text'], 'room') if room else None
            # the room the transporter offered under that name (its list where the player stood on the pad)
            offered = re.search(r'(\d+)/[a-z]+/[^/ ]+/' + re.escape(a.room), targets['text']) if targets else None
            to = offered.group(1) if offered else None
            if not a.direct:
                aimed, opened = last_answer(c, 'aim', 'aimed'), last_answer(c, 'travel', 'menu open')
                check('aimed', bool(aimed), 'player %d: %s' % (k, aimed['text'][:220] if aimed else shown(c, 'aim', 220)))
                check('menu', bool(opened), 'player %d: %s' % (k, opened['text'][:160] if opened else shown(c, 'travel', 160)))
            check('travelled', bool(r0 and r1 and r0 != r1 and to and r1 == to), 'player %d: room %s at the pad, room %s after "Travel to" %s (%s)' %
                  (k, r0, r1, a.room, went['text'][:120] if went else shown(c, 'travel', 160)))


# ---- two sectors: one player leaves, the other stays (station floor and hull) -----------------------------------------
class Apart:
    """One player leaves the sector both start in (put next to a station of another cluster) while the other stays; then
    each flies straight at its station's centre, docks there, gets up and walks out onto the dock. Live 3 Dec (0.25.1):
    player 1 jumped to Getsu Fune while player 2 stayed in the Asteroid Belt; the scene table gave player 2's sector a new
    physics scene while the station's bodies stayed in scene A, which went along with player 1: player 2 fell through the
    station's floor (1,900 m, put back in its ship by X4) and flew through its hull. Checked for each player: its ship
    stops at the hull (it never comes near the centre), it steps out of its ship into a room of the station, and it stays
    on the floor there (the figure rows' height, 20 s). --swap: player 2 leaves and player 1 stays."""
    name = 'apart'
    minutes = 9
    sets = ()
    HOME = '00000000000434b1'      # CZF-533 (cluster_14): its docking bay at the station's centre (the room tests' pad 0,0)
    AWAY = '0000000000026e95'      # BBD-972, an Argon factory in cluster_08 (another cluster than cluster_14: no rebase of a scene)
    GET_UP, BACK = 0x115, 27       # as Rooms
    RAM_FROM = 700                 # metres off the station's centre, looking at it (a station without a RAM_AT line)
    # Where each player is put to fly at a station, in the station's frame: 700 m beyond one of its big modules on the ray
    # from the station's centre (the save's module offsets), looking at the centre, so the line goes through that module.
    # A station's centre itself can be empty space (CZF-533's modules all sit 1.2 km and more above it: a flight at the
    # centre passed through, 3 Dec, with both players in one sector).
    RAM_AT = {'00000000000434b1': {1: (0, 1906, 213), 2: (0, 1681, 1854)},       # CZF-533: its dock area; its pier
              '0000000000026e95': {1: (3097, 0, -12), 2: (-3302, 0, 89)}}        # BBD-972: its dock area; its pier
    # (BBD-972's defence modules reach far out: from 700 m past its dock area a ship did not get under way, so 1.5 km there)
    NEAR = 150                     # a ship that comes this close to the centre flew through (a line through empty space passed
                                   # it at 44..84 m, 3 Dec); one that hits stops or glances off far out (BBD-972's pier: 1,224 m)
    FALL = 6.0                     # metres below its first place in the station's room: fallen
    marks = ('ram_on', 'out', 'stand')
    LIMIT = 15000

    @staticmethod
    def options(s):
        s.add_argument('--home', default=Apart.HOME, help="saved ID of the station in the start sector (the one who stays)")
        s.add_argument('--away', default=Apart.AWAY, help='saved ID of the station in another cluster (the one who leaves)')
        s.add_argument('--no-ram', action='store_true', help='leave out the flight at the station')
        s.add_argument('--arrive', default='cluster_08', help="the cluster --away's station is in (the leaver's arrival check)")
        s.add_argument('--dock2', help='saved ID of the station player 2 docks at (with --together: a second station of the sector; '
                       "X4's docking AI leaves the second asker of one station short of its pad)")
        s.add_argument('--together', action='store_true', help="both players are put next to --away's station (another cluster) "
                       "at the same tick, on opposite sides, and do it all there side by side (the gates agent's case of 3 Dec)")
        s.add_argument('--back', action='store_true', help="with --together: 30 s there, then both are put back on opposite sides of "
                       "--home's station at the same tick and do it all there (a round trip between clusters, the gates agent's run 4)")

    @staticmethod
    def leaver(a):
        return 2 if getattr(a, 'swap', False) else 1          # --swap (every scenario's option): player 2 leaves

    @staticmethod
    def leaves(k, a):
        return bool(getattr(a, 'together', False)) or k == Apart.leaver(a)

    @staticmethod
    def chain(k, a):
        leaves, together = Apart.leaves(k, a), bool(getattr(a, 'together', False))
        back = together and bool(getattr(a, 'back', False))
        station = a.home if back else a.away if leaves else a.home
        side = -1 if k == 1 else 1                                       # --together: opposite sides of the station
        # --back: every step before the flight back is of a fixed length, so both players are put back at one tick
        first = [('away', 'op', 'goto_obj', a.away, [0, 0, side * 3000]), ('there', 'wait', 900), ('arrived', 'op', 'place')] if back else \
                [('away', 'op', 'goto_obj', a.away, [0, 0, side * 3000] if together else 3000),
                 ('arrived', 'poll', '^sector=' + getattr(a, 'arrive', 'cluster_08'), 5, 600, 'place')] if leaves else \
                [('hold', 'wait', 600), ('here', 'op', 'place')]          # the other one is gone by now
        ram = [] if a.no_ram else [
            # at rest on the station's own z axis (player 1 in front, player 2 behind), looking at its centre: the same line in
            # every run (the default place's direction depends on where the ship was: from above, CZF-533's centre line is open)
            ('ram_to', 'op', 'goto_obj', station, list(Apart.RAM_AT.get(station, {}).get(k, (0, 0, side * Apart.RAM_FROM)))),
            ('ram_settle', 'wait', 60),
            ('ram_d0', 'op', 'obj_dist', station),
            ('ram_on', 'op', 'input', 'state', ACCELERATE, 1),        # a person's throttle for a second: a slow ram
            ('ram_hold', 'wait', 30),
            ('ram_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('ram', 'try', '^never', 3, 1500, 'obj_dist', station),  # a reading every 30 ticks for 50 s
            ('ram_end', 'op', 'obj_dist', station),
        ]
        dock_at = a.dock2 if k == 2 and getattr(a, 'dock2', None) else station
        return first + ram + [
            ('dock', 'until', '^docked', 'ai_dock_station', dock_at, 9000),
            ('settle', 'wait', 150),
            ('seat', 'op', 'foot_where'),
            ('up', 'op', 'input', 'action', Apart.GET_UP, 0),
            ('up_wait', 'wait', 150),
            ('stood', 'op', 'foot_where'),
            ('back_on', 'op', 'input', 'state', Apart.BACK, 1),
            ('back', 'wait', 200),
            ('back_off', 'op', 'input', 'state', Apart.BACK, 0),
            ('out', 'op', 'foot_where'),
            ('stand', 'wait', 600),                                   # 20 s on the dock: the figure rows sample its height
            ('still', 'op', 'foot_where'),
        ]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2)]
        together = bool(getattr(a, 'together', False))           # both moved at the same tick
        return [kit + [(60 + (0 if together else 30 * (k - 1)), 'chain', Apart.LIMIT, Apart.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c, leaves = clients[k], Apart.leaves(k, a)
            role = ('back with the other from another cluster' if getattr(a, 'back', False) and getattr(a, 'together', False) else
                    'moved with the other into another cluster' if getattr(a, 'together', False) else 'left for another cluster') if leaves else 'stayed in the start sector'
            if leaves:
                there = last_answer(c, 'arrived', 'sector=')
                check('apart', bool(there), 'player %d %s: %s' % (k, role, there['text'][:90] if there else shown(c, 'arrived')))
            if not a.no_ram:
                rows = [r for r in answers(c, 'ram') + answers(c, 'ram_end') if r['ok'] and r['text'].startswith('d=')]
                dist = [(r['tick'], int(rig.field(r['text'], 'd') or -1), int(rig.field(r['text'], 'speed') or -1)) for r in rows
                        if (rig.field(r['text'], 'd') or '').lstrip('-').isdigit()]
                moved = any(abs(b[1] - a_[1]) >= 20 for a_, b in zip(dist, dist[1:]))      # the ship's speed field reads -1
                low = min((d for _, d, _ in dist), default=None)
                at = next((i for i, x in enumerate(dist) if x[1] == low), 0)
                # through: it came near the centre (its line goes through it); a hit stops it or turns it aside far out
                through = low is not None and low <= Apart.NEAR
                check('hull', bool(dist) and moved and not through,
                      'player %d (%s): flown at the station from %s m, nearest %s m to its centre%s (%d readings: %s)' % (
                          k, role, rig.field(last_answer(c, 'ram_d0')['text'], 'd') if last_answer(c, 'ram_d0') else '?', low, ': THROUGH THE STATION' if through else ': stopped at the hull' if moved else ': never moved',
                          len(dist), ', '.join('%d:%dm' % x[:2] for x in dist[:14])))
            docked = last_answer(c, 'dock', 'docked')
            check('docked', bool(docked), 'player %d: %s' % (k, 'docked at tick %d' % docked['tick'] if docked else shown(c, 'dock')))
            seat, out, still = last_answer(c, 'seat'), last_answer(c, 'out'), last_answer(c, 'still')
            seat_room = rig.field(seat['text'], 'room') if seat else None
            out_room = rig.field(out['text'], 'room') if out else None
            still_room = rig.field(still['text'], 'room') if still else None
            check('out', bool(out_room) and out_room not in ('0', seat_room) and rig.field(out['text'], 'station') not in (None, '0'),
                  'player %d stepped out of its ship into a room of the station: room %s (its seat: %s; %s)' % (k, out_room, seat_room, out['text'][:160] if out else 'no row'))
            # The figure rows (every client, every second of a walking player): its height in each room after the seat's.
            rows = [f for f in c.get('figures', []) if f[0] == k and f[1] != (seat_room and '0x%x' % int(seat_room))]
            first = rows[0] if rows else None
            low = min(rows, key=lambda f: f[3]) if rows else None
            fell = bool(first and low and low[1] == first[1] and low[3] < first[3] - Apart.FALL)
            out_station = rig.field(out['text'], 'station') if out else None
            still_station = rig.field(still['text'], 'station') if still else None
            on = bool(still_room) and still_room not in ('0', seat_room) and still_station == out_station   # not put back in its ship
            check('floor', bool(rows) and not fell and on,
                  'player %d on the station (%d figure rows in room %s): first height %.2f m, lowest %.2f m%s; after 20 s room %s of station %s%s' % (
                      k, len(rows), first[1] if first else '-', first[3] if first else 0, low[3] if low else 0,
                      ': FELL THROUGH THE FLOOR' if fell else '', still_room, still_station, '' if on else ' (NOT ON THE STATION: back in its ship?)')
                  if rows else 'player %d: no figure row outside its ship (%s)' % (k, shown(c, 'still')))


# ---- dock pair ------------------------------------------------------------------------------------------------------
class DockPair:
    """Both players dock at one station; one undocks while the other stays docked with its dock menu open: does one player's dock or undock reach the other player's screen?"""
    name = 'dockpair'
    minutes = 6
    # X4's UI hears the engine's playerUndock / playerUndocked events (menu_docked.lua closes the dock menu on the first,
    # menu_toplevel.lua opens the HUD's top level menu on the second); in a session they may be raised for one player
    # only. The player who leaves and the one who stays (--swap exchanges them).
    ROLE = {1: 'leaves', 2: 'stays'}
    STATION = '0000000000040496'          # MMJ-623, where both players dock in the trade scenario
    marks = ('menu_up', ('left', 'undocked', 'docked=false'), 'top_after')
    sets = ()
    LIMIT = 9000

    @staticmethod
    def options(s):
        s.add_argument('--station', dest='dock_at', default=DockPair.STATION, help='saved ID of the station both players dock at')

    @staticmethod
    def chain(k, a):
        leaves = DockPair.ROLE[k] == 'leaves'
        return [
            ('dock', 'until', '^docked', 'dock_station', a.dock_at, 9000),
            ('menu_up', 'poll', 'shown=true', 10, 900, 'menu_look', 'DockedMenu'),     # X4 opens it a few seconds after the docking
            # ...and keeps it open while the ship is docked: read every 10 ticks, through the other player's docking (the one
            # who leaves waits there) and its undocking too (the one who stays); a row 'shown=false' is the tick it closed
            ('held', 'try', 'shown=false', 10, 1500 if leaves else 3000, 'menu_look', 'DockedMenu'),
            ('top_docked', 'op', 'menu_look', 'TopLevelMenu'),
            ('undock_ready', 'poll', '^granted', 10, 900, 'undock_check'),
            ('undock', 'op', 'undock'),
            ('undocked', 'poll', 'docked=false', 30, 1800, 'foot_where'),
            ('top_wait', 'wait', 150),            # menu_toplevel.lua opens the top level menu at the engine's playerUndocked
            ('top_after', 'op', 'menu_look', 'TopLevelMenu'),
            ('dock_after', 'op', 'menu_look', 'DockedMenu'),     # menu_docked.lua closes it at the engine's playerUndock
        ] + ([('after', 'wait', 1800)] if leaves else [])

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2)]
        return [kit + [(60 + 30 * (k - 1), 'chain', DockPair.LIMIT, DockPair.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        events = {}
        for k in PLAYERS:
            c = clients[k]
            docked, undock = last_answer(c, 'dock', 'docked'), last_answer(c, 'undock')
            events[k] = {'docked': docked['tick'] if docked else None, 'undock': undock['tick'] if undock else None}
        for k in PLAYERS:
            c, other = clients[k], 3 - k
            check('docked', events[k]['docked'] is not None, 'player %d (%s): %s' % (k, DockPair.ROLE[k], 'tick %d' % events[k]['docked'] if events[k]['docked'] else 'never'))
            up = last_answer(c, 'menu_up', 'shown=true')
            check('menu', bool(up), 'player %d: its dock menu opened after the docking%s' % (k, ' at tick %d' % up['tick'] if up else ': NEVER'))
            if up:
                rows = answers(c, 'held')
                closed = next((r for r in rows if 'shown=false' in r['text']), None)
                until = closed['tick'] if closed else (events[k]['undock'] or 10 ** 9)          # what the other player did meanwhile
                seen = ', '.join('player %d %s at %d' % (other, name, t) for name, t in sorted(events[other].items(), key=lambda x: x[1] or 0)
                                 if t and up['tick'] <= t <= until)
                check('kept', closed is None, "player %d's dock menu while docked (from tick %d; %s): %s" % (
                    k, up['tick'], seen or 'nothing of player %d meanwhile' % other, 'stayed open' if closed is None else 'CLOSED at tick %d' % closed['tick']))
            top, still = last_answer(c, 'top_after'), last_answer(c, 'dock_after')
            check('top', bool(top) and 'shown=true' in top['text'], "player %d: the HUD's top level menu 150 ticks after its undock: %s" % (k, top['text'][:60] if top else 'no row'))
            check('closed', bool(still) and 'shown=false' in still['text'], "player %d: its dock menu after its undock: %s" % (k, still['text'][:60] if still else 'no row'))


# ---- a plotted course ------------------------------------------------------------------------------------------------
class Guidance:
    """Each player plots a course to a station (the map's Plot course), flies it by Shift+A, then plots another and removes it."""
    name = 'guidance'
    minutes = 7
    sets = ()
    marks = ('plotted', 'flying', 'after')
    # Each player's own station, so a course that reached the wrong client shows: player 1 to the shipyard NLN-075,
    # player 2 to the food factory MMJ-623 (the trade scenario's stations, ten kilometres apart).
    TARGETS = {1: Trade.SELL, 2: Trade.BUY}
    LIMIT = 11000

    @staticmethod
    def options(s):
        s.add_argument('--fly-ticks', type=int, default=4500, help='how long the autopilot flies before the course is looked at again')

    @staticmethod
    def chain(k, a):
        t, other = Guidance.TARGETS[k], Guidance.TARGETS[3 - k]
        return [
            ('before', 'op', 'guidance_look', t),
            ('plot', 'op', 'guidance_set', t),                                      # Plot course
            ('plotted', 'poll', '^guidance=[A-Z]', 5, 300, 'guidance_look', t),
            ('autopilot', 'op', 'ap_toggle'),                                      # Shift+A: the autopilot to the course's target
            ('flying', 'poll', 'autopilot=true', 5, 300, 'guidance_look', t),
            # X4's guidance ends by itself within a kilometre of a station (its arrival check, now from this player)
            ('arrived', 'try', '^guidance=none', 30, a.fly_ticks, 'guidance_look', t),
            ('after', 'op', 'guidance_look', t),
            ('stop', 'op', 'ap_stop'),
            ('plot2', 'op', 'guidance_set', other),                                 # another course...
            ('plotted2', 'poll', '^guidance=[A-Z]', 5, 300, 'guidance_look', other),
            ('remove', 'op', 'guidance_end'),                                       # ...and Remove course
            ('removed', 'poll', '^guidance=none', 5, 300, 'guidance_look'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]   # the ships, on both clients (a guidance itself is its client's own)

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2)]
        return [kit + [(60 + 30 * (k - 1), 'chain', Guidance.LIMIT, Guidance.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            want = {Trade.SELL: 'NLN-075', Trade.BUY: 'MMJ-623'}
            target, other = want[Guidance.TARGETS[k]], want[Guidance.TARGETS[3 - k]]
            first, plotted, flying, after = (last_answer(c, x) for x in ('before', 'plotted', 'flying', 'after'))
            check('plotted', bool(plotted) and ('guidance=%s/' % target) in plotted['text'],
                  'player %d: its own client shows the course to %s: %s' % (k, target, plotted['text'] if plotted else shown(c, 'plotted')))
            check('flying', bool(flying) and 'autopilot=true' in flying['text'],
                  'player %d: Shift+A flies the course: %s' % (k, flying['text'] if flying else shown(c, 'flying')))
            d0 = rig.field(first['text'], 'distance') if first else None
            d1 = rig.field(after['text'], 'distance') if after else None
            closer = bool(d0 and d1 and d0.isdigit() and d1.isdigit() and int(d1) < int(d0) - 1000)
            check('closer', closer, 'player %d: %s m from %s before, %s m after the flight' % (k, d0, target, d1))
            arrived = last_answer(c, 'arrived', 'guidance=none')
            check.note('arrival', 'player %d: %s' % (k, 'the course ended by itself at tick %d (%s)' % (arrived['tick'], arrived['text']) if arrived else
                       'still on at the look (%s)' % (after['text'] if after else '?')))
            plotted2, removed = last_answer(c, 'plotted2'), last_answer(c, 'removed', 'guidance=none')
            check('second', bool(plotted2) and ('guidance=%s/' % other) in plotted2['text'],
                  'player %d: a second course, to %s: %s' % (k, other, plotted2['text'] if plotted2 else shown(c, 'plotted2')))
            check('removed', bool(removed), 'player %d: Remove course %s' % (k, 'cleared it at tick %d' % removed['tick'] if removed else 'left it (%s)' % shown(c, 'removed')))


# ---- a plotted course while the offers are made ----------------------------------------------------------------------
class CourseOffers:
    """Each player plots a course and holds it while the generic offers are made for both players (canonical
    offers_gen, slot 1 outside every scope as X4's manager, slot 2 in its scope as the session's slot offers), then
    removes it and the offers are made once more. The course is its client's display alone (lockstep_mission_owners.h
    'active'); the offers read the simulation's active mission, the same on every client."""
    name = 'course_offers'
    minutes = 8                              # through the session's slot 2 offers at 490, 5890 (courses on) and 11290 (off)
    sets = ()
    marks = ('plotted', 'held', 'removed')
    TARGETS = Guidance.TARGETS
    HOLD = 6000                              # ticks the course stays on after it was plotted: past the slot offers of 5890
    OFFERS = ((1200, 1), (1300, 2), (5000, 1), (5100, 2), (7200, 1), (7300, 2))   # four while both courses are on, two after
    LIMIT = 7500

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        t = CourseOffers.TARGETS[k]
        return [
            ('before', 'op', 'guidance_look', t),
            ('plot', 'op', 'guidance_set', t),                                      # Plot course
            ('plotted', 'poll', '^guidance=[A-Z]', 5, 300, 'guidance_look', t),
            ('hold', 'wait', CourseOffers.HOLD - 30 * (k - 1)),                     # both removed before the last offers
            ('held', 'op', 'guidance_look', t),
            ('remove', 'op', 'guidance_end'),                                       # Remove course
            ('removed', 'poll', '^guidance=none', 5, 300, 'guidance_look'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        offers = [(tick, 'offers_gen', slot) for tick, slot in CourseOffers.OFFERS]
        return [offers + [(60 + 30 * (k - 1), 'chain', CourseOffers.LIMIT, CourseOffers.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        want = {Trade.SELL: 'NLN-075', Trade.BUY: 'MMJ-623'}
        for k in PLAYERS:
            c, target = clients[k], want[CourseOffers.TARGETS[k]]
            plotted, held, removed = last_answer(c, 'plotted'), last_answer(c, 'held'), last_answer(c, 'removed', 'guidance=none')
            check('plotted', bool(plotted) and ('guidance=%s/' % target) in plotted['text'],
                  'player %d: its own client shows the course to %s: %s' % (k, target, plotted['text'] if plotted else shown(c, 'plotted')))
            check('held', bool(held) and ('guidance=%s/' % target) in held['text'],
                  'player %d: the course is still shown after the offers: %s' % (k, held['text'] if held else shown(c, 'held')))
            check('removed', bool(removed), 'player %d: Remove course %s' % (k, 'cleared it at tick %d' % removed['tick'] if removed else 'left it (%s)' % shown(c, 'removed')))
            ran = sorted((tick, ok) for tick, ok, _ in c['ops'].get('offers_gen', []))
            # the plan's ticks are the window's: the session starts its window a fixed offset later (40 ticks)
            shift = ran[0][0] - CourseOffers.OFFERS[0][0] if ran else 0
            check('offers', ran == [(tick + shift, True) for tick, _ in CourseOffers.OFFERS],
                  'client %d: the offers were made at %s: %s' % (k, ', '.join(str(t) for t, _ in CourseOffers.OFFERS), ran or 'never'))


# ---- a course to a place in empty space ------------------------------------------------------------------------------
class CoursePos:
    """Each player plots courses to places in space, as a right-click on empty space of the map or the HUD does (the
    interact menu's "Plot course": InteractMenu.plotCourse(sector, offset) asks GetZoneAt for the zone at the place,
    which makes a temporary zone where there is none, and sets the guidance on that zone), and flies each by Shift+A:
    a place far off the stations (no zone there), one near a station (inside the station's zone) and one in the sector
    beyond a gate. Player 2 first, player 1 --second ticks later: whose course parted the clients shows on its own.
    A course is its client's own (its display); the world, the census and the runtime IDs must stay equal."""
    name = 'course_pos'
    minutes = 12
    marks = ('plotted_a', 'map_seen_a', 'after_a', 'map_seen_c', 'after_c', 'map_seen_n')
    # (leg, where, x, y, z): the place's sector and its offset (lockstep tools op guidance_pos). Each player its own places.
    #  a: open space 30 km above and 20 km beside the player's own ship (Argon Prime: no zone there in the snapshot)
    #  b: 3 km off a station of the sector (inside its zone: X4's own zone, nothing made)
    #  c: 30 km above the gate a gate of the sector leads to (another sector). The snapshot's player knows no sector but
    #     Argon Prime, and X4's autopilot flies known paths only: it says "engaged" and at once "disengaged" (stock), so
    #     leg c checks the plot and the census, not the flight. Not in the default legs.
    #  e: deep open space 60-90 km off the player's own ship, far from every zone (GetZoneAt finds nothing: the sector)
    #  n: 4-5 km off a station in the station's own frame, SetGuidance(station, offset) with no GetZoneAt (the showcase's
    #     guidance_near of 2 Dec, which parted a 4-client take at tick 491)
    LEGS = {1: (('a', 'own', 20000, 30000, 0), ('b', Trade.SELL, 3000, 0, 0), ('c', 'beyond:000000000000072d', 6000, 30000, 6000),
                ('n', 'at:' + Trade.BUY, -4000, 0, 3000), ('e', 'own', -50000, -40000, 60000)),
            2: (('a', 'own', -20000, 30000, 0), ('b', Trade.BUY, -3000, 0, 0), ('c', 'beyond:000000000000072d', -6000, 30000, -6000),
                ('n', 'at:' + Trade.SELL, 4000, 0, 3000), ('e', 'own', 50000, -40000, -60000))}
    FLY = {'a': 3000, 'b': 3000, 'c': 9000, 'n': 3000, 'e': 4000}   # ticks a leg's flight may take before the chain goes on
    LIMIT = 16000
    # census every 300 ticks (one record each, the last 16 kept: tools/dev/census_record_diff.py names a split's objects),
    # the digest's parts every tick, created objects and the runtime IDs by caller (the per-object pages are off: --no-pages)
    sets = ('native_gate_world_hash_stride=300', 'native_gate_world_hash_spread=false', 'native_gate_world_record=16',
            'native_gate_created_rows=true', 'native_gate_runtime_ids_rows=true')

    @staticmethod
    def options(s):
        s.add_argument('--second', type=int, default=2400, help="ticks after player 2's chain that player 1's starts")
        s.add_argument('--legs', default='aebn', help='which legs each player flies, in this order (a, b, c, e, n)')
        s.add_argument('--only', type=int, choices=PLAYERS, help='only this player plots and flies')
        s.add_argument('--map-ticks', type=int, default=150, help='ticks the map stays open in each flight (0: never opened)')

    @staticmethod
    def chain(k, a):
        steps = [('before', 'op', 'course_look')]
        legs = {x[0]: x for x in CoursePos.LEGS[k]}
        for leg, where, x, y, z in (legs[x] for x in a.legs if x in legs):
            steps += [
                ('plot_' + leg, 'op', 'guidance_pos', where, x, y, z),                     # Plot course to that place
                ('plotted_' + leg, 'poll', '^guidance=[0-9]', 5, 300, 'course_look'),
                ('autopilot_' + leg, 'op', 'ap_toggle'),                                  # Shift+A
                ('flying_' + leg, 'poll', 'autopilot=true', 5, 300, 'course_look'),
            ] + ([
                # the map open for a while in flight: X4 draws the course's route there (the route display's own zones)
                ('map_' + leg, 'op', 'menu_open', 'MapMenu'),
                ('map_wait_' + leg, 'wait', a.map_ticks),
                ('map_seen_' + leg, 'op', 'course_look'),
                ('map_close_' + leg, 'op', 'menu_close', 'MapMenu'),
            ] if a.map_ticks else []) + [
                # X4's guidance ends by itself within a kilometre of the place (FlyToPosition's NearComponent)
                ('arrived_' + leg, 'try', '^guidance=none', 30, CoursePos.FLY[leg], 'course_look'),
                ('after_' + leg, 'op', 'course_look'),
                ('stop_' + leg, 'op', 'ap_stop'),
                ('rest_' + leg, 'wait', 60),
            ]
        return steps

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        start = {2: 60, 1: 60 + a.second}
        return [[(start[k], 'chain', CoursePos.LIMIT, CoursePos.chain(k, a))] if not a.only or a.only == k else [] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            if a.only and a.only != k:
                continue
            c = clients[k]
            for leg, where, x, y, z in CoursePos.LEGS[k]:
                if leg not in a.legs:
                    continue
                plot, plotted, flying, after = (last_answer(c, x + '_' + leg) for x in ('plot', 'plotted', 'flying', 'after'))
                check('plotted', bool(plotted), 'player %d leg %s (%s %+d/%+d/%+d): %s; %s' % (
                    k, leg, where, x, y, z, plot['text'] if plot else shown(c, 'plot_' + leg), plotted['text'] if plotted else shown(c, 'plotted_' + leg)))
                check('flying', bool(flying), 'player %d leg %s: Shift+A flies the course: %s' % (k, leg, flying['text'] if flying else shown(c, 'flying_' + leg)))
                arrived = last_answer(c, 'arrived_' + leg, 'guidance=none')
                check.note('arrival', 'player %d leg %s: %s' % (k, leg, 'the course ended by itself at tick %d' % arrived['tick'] if arrived else
                           'still on at the look (%s)' % (after['text'] if after else '?')))

    @staticmethod
    def logs_report(check, logs, a):
        # what lockstep_tempzone_local.h did on each client (native_gate_tempzone_local): its last status row
        for k, path in zip(PLAYERS, logs):
            rows = [x for x in rig.read_lines(Path(path)) if 'NATIVE_GATE TEMPZONE_LOCAL ' in x or 'NATIVE_GATE TEMPZONE_LOCAL_STOP' in x]
            check.note('tempzones', 'client %d: %s' % (k, rows[-1].split('TEMPZONE_LOCAL', 1)[1].strip()[:300] if rows else 'no status row (module off)'))


# ---- targets and the aim assist ----------------------------------------------------------------------------------------
class AimTarget:
    """Each player targets three Xenon fighters in turn and fires at each with a manual aim on it, beside it and the aim
    assist alone, then targets the other player's ship and clears its target."""
    name = 'aim_target'
    minutes = 5
    marks = ('look0', 'peer_look')
    XENON = Orders2.XENON
    TARGETS = {1: (XENON[0], XENON[2], XENON[4]), 2: (XENON[1], XENON[3], XENON[5])}
    # the snapshot's fight between the Argon fighters and the Xenon stays off: only the players' guns start one
    sets = ('native_gate_battle_engage=false',)
    LIMIT = 6000
    # in the ship's frame (metres right, up, ahead): on the target ahead, about 5 degrees beside it (near X4's cone)
    ON, BESIDE = (0, 0, 700), (62, 0, 700)

    @staticmethod
    def options(s):
        s.add_argument('--hold', type=int, default=120, help='ticks each aim fires')

    @staticmethod
    def chain(k, a):
        steps = []
        for i, t in enumerate(AimTarget.TARGETS[k]):
            steps += [
                ('to%d' % i, 'op', 'goto_obj', t, [0, 0, 700]),              # 700 m in front of it, looking at it
                ('placed%d' % i, 'wait', 90),
                ('target%d' % i, 'op', 'target_obj', t),                     # as a click on it
                ('look%d' % i, 'op', 'aim_look'),
                ('on%d' % i, 'op', 'aim_fire', 1) + AimTarget.ON,            # manual aim on it, X4's cone and lock
                ('hold_on%d' % i, 'wait', a.hold),
                ('beside%d' % i, 'op', 'aim_fire', 1) + AimTarget.BESIDE,    # near the cone's edge
                ('hold_beside%d' % i, 'wait', a.hold),
                ('assist%d' % i, 'op', 'aim_fire', 1),                       # the aim assist alone
                ('hold_assist%d' % i, 'wait', a.hold),
                ('stop%d' % i, 'op', 'aim_fire', 0),
            ]
        return steps + [
            ('none', 'op', 'target_none'),
            ('peer', 'op', 'target_slot', 3 - k),                             # the other player's ship, no fire
            ('peer_look', 'op', 'aim_look'),
            ('peer_none', 'op', 'target_none'),
            ('settle', 'wait', 30),                                          # the clear is replayed: ticks later
            ('after', 'op', 'aim_look'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', AimTarget.LIMIT, AimTarget.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            for i in range(len(AimTarget.TARGETS[k])):
                look = last_answer(c, 'look%d' % i)
                check('targeted%d' % i, bool(look) and not re.search(r'target=0(?:ULL)?\b', look['text']),
                      'player %d: its target %d after the click: %s' % (k, i + 1, look['text'] if look else shown(c, 'look%d' % i)))
            peer, after = last_answer(c, 'peer_look'), last_answer(c, 'after')
            check('peer', bool(peer) and not re.search(r'target=0(?:ULL)?\b', peer['text']),
                  "player %d: the other player's ship as its target: %s" % (k, peer['text'] if peer else shown(c, 'peer_look')))
            check('cleared', bool(after) and bool(re.search(r'target=0(?:ULL)?\b', after['text'])),
                  'player %d: no target at the end: %s' % (k, after['text'] if after else shown(c, 'after')))


# ---- accelerators by hand and on the autopilot -----------------------------------------------------------------------
class Accelerator:
    """Each player flies through one of Mars' accelerators by hand (put 5 km in front of it, throttle up, nothing else),
    player 2 first while player 1 waits at the other one, 363 km away in the same sector; then each is put 12 km off its
    accelerator again and flies by the autopilot to a gate beyond it (the autopilot's own path through the accelerator)."""
    name = 'accelerator'
    minutes = 7
    sets = ()
    marks = (('p_jump', 'jumped', None), ('p_ap', 'ap_jumped', None))
    # Run it on a Terran Cadet session (--session: the release's host-x4ep1_gamestart_terran1-2p-coop session.json, with
    # its session-save.xml.gz as --snapshot; both players start in Mars, where that start's players are). Saved IDs of
    # that session: Mars (cluster_101_sector001) FMK-315 to the Moon (cluster_102) and RBA-509 to cluster_100; beyond
    # them the autopilot's targets, the Moon's accelerator to cluster_106 and cluster_100's to cluster_107. (In the
    # Argon snapshot save_009 neither accelerator takes anyone, X4's own player included.)
    GATES = {1: '00000000000006f0', 2: '00000000000006f5'}
    ARRIVE = {1: 'cluster_102_sector001', 2: 'cluster_100_sector001'}
    BEYOND = {1: '0000000000000650', 2: '0000000000000a6d'}
    # the gate leg: the Asteroid Belt's (cluster_100) jump gate CUN-724 to Getsu Fune (cluster_48), by hand, player 2 first
    # while player 1 waits at that sector's accelerator to cluster_107 in the same sector, then player 1
    JUMPGATE, JUMP_ARRIVE, JUMP_WAIT = '0000000000000a70', 'cluster_48_sector001', '0000000000000a6d'
    LIMIT = 12000

    @staticmethod
    def options(s):
        s.add_argument('--hold', type=int, default=1500,
                       help="ticks player 1 waits in front of its accelerator before it throttles up (player 2 passes first)")
        s.add_argument('--no-gate', action='store_true', help='leave out the jump gate leg')

    @staticmethod
    def chain(k, a):
        gate, arrive, beyond = Accelerator.GATES[k], Accelerator.ARRIVE[k], Accelerator.BEYOND[k]
        return [
            ('to_gate', 'op', 'goto_obj', gate, [0, 0, -5000]),       # 5 km in front of it, looking at it
            ('before', 'poll', '^sector=cluster_101_sector001', 5, 300, 'place'),
            ('hold', 'wait', a.hold if k == 1 else 30),
            ('thrust_on', 'op', 'input', 'state', ACCELERATE, 1),     # a person's throttle, nothing else
            ('thrust', 'wait', 200),
            ('thrust_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('jumped', 'try', '^sector=' + arrive, 15, 2400, 'place'),
            ('after', 'op', 'place'),
            ('to_gate2', 'op', 'goto_obj', gate, 12000),               # 12 km off it, at rest
            ('before2', 'poll', '^sector=cluster_101_sector001', 5, 300, 'place'),
            ('autopilot', 'op', 'ap_obj', beyond),
            ('ap_jumped', 'try', '^sector=' + arrive, 15, 2400, 'place'),
            ('ap_stop', 'op', 'ap_stop'),
            ('after2', 'op', 'place'),
        ] + ([] if a.no_gate else [
            # a jump gate by hand: player 2 first while player 1 waits at the other end of the same sector
            ('to_wait', 'op', 'goto_obj', Accelerator.JUMP_WAIT, 3000) if k == 1 else ('to_jumpgate', 'op', 'goto_obj', Accelerator.JUMPGATE, [0, 0, -5000]),
            ('hold_gate', 'wait', a.hold if k == 1 else 60),
            ('to_jumpgate1', 'op', 'goto_obj', Accelerator.JUMPGATE, [0, 0, -5000]) if k == 1 else ('settle_gate', 'wait', 30),
            ('before3', 'poll', '^sector=cluster_100_sector001', 5, 300, 'place'),
            ('thrust3_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('thrust3', 'wait', 200),
            ('thrust3_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('gate_jumped', 'try', '^sector=' + Accelerator.JUMP_ARRIVE, 15, 2400, 'place'),
            ('gate_settle', 'wait', 150),              # the HUD's 'Entering' line comes two seconds after the change
            ('after3', 'op', 'place'),                 # known=SECTOR/ZONE: this client's view of the sector it is in
        ])

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Accelerator.LIMIT, Accelerator.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c, arrive = clients[k], Accelerator.ARRIVE[k]
            before, jumped, ap = last_answer(c, 'before'), last_answer(c, 'jumped', 'sector=' + arrive), last_answer(c, 'ap_jumped', 'sector=' + arrive)
            check('placed', bool(before), 'player %d: in front of its accelerator in Mars: %s' % (k, before['text'][:120] if before else shown(c, 'before')))
            check('by_hand', bool(jumped), 'player %d: by hand through the accelerator to %s: %s' % (
                k, arrive, 'at tick %d (%s)' % (jumped['tick'], jumped['text'][:110]) if jumped else 'not (%s)' % shown(c, 'after')))
            check('autopilot', bool(ap), 'player %d: on the autopilot through it to %s: %s' % (
                k, arrive, 'at tick %d' % ap['tick'] if ap else 'not (%s)' % shown(c, 'after2')))
            if a.no_gate:
                continue
            gate, after = last_answer(c, 'gate_jumped', 'sector=' + Accelerator.JUMP_ARRIVE), last_answer(c, 'after3')
            check('jumpgate', bool(gate), 'player %d: by hand through the jump gate to %s: %s' % (
                k, Accelerator.JUMP_ARRIVE, 'at tick %d' % gate['tick'] if gate else 'not (%s)' % shown(c, 'after3')))
            known = rig.field(after['text'], 'known') if after else None
            check('known', bool(gate) and known == 'true/true', "player %d: its client knows the sector and zone it arrived in (the HUD's "
                  "name, the map, the autopilot's known path): known=%s" % (k, known))


# ---- gates by hand, in travel mode and on the autopilot: each player in turn --------------------------------------------
class Gates:
    """Each player in turn (player 2 first while player 1 waits in Argon Prime, another cluster: --park) through
    the Asteroid Belt's jump gate CUN-724 into Getsu Fune: by hand at normal speed (5 km in front of it, throttle up),
    by hand in travel mode (40 km in front of it: full throttle, the travel drive, nothing else), then on the
    autopilot (12 km off it, to a gate beyond); then in travel mode through its own accelerator in Mars (40 km in front).
    Travel mode crosses the trigger disc (50 m thick) in one step: 70..170 m a step at 30 steps a second. Rows of the
    approach give the speed at the gate. On a Terran Cadet session (--session), as 'accelerator'."""
    name = 'gates'
    minutes = 14
    sets = ()
    marks = (('hand', 'hand_jumped', None), ('travel', 'travel_jumped', None), ('ap', 'ap_jumped', None), ('acc', 'acc_jumped', None))
    JUMPGATE, JUMP_ARRIVE, JUMP_FROM = Accelerator.JUMPGATE, Accelerator.JUMP_ARRIVE, 'cluster_100_sector001'
    BEYOND = '0000000000000633'          # a gate of Getsu Fune: the autopilot's target, through CUN-724
    ARGON_PRIME = '0000000000000a5e'     # a jump gate of Argon Prime (cluster_14_sector001) in that session
    LEGS = (('hand', 'by hand'), ('travel', 'by hand in travel mode'), ('ap', 'on the autopilot'), ('acc', 'through its accelerator in travel mode'))
    LIMIT = 16000

    @staticmethod
    def options(s):
        s.add_argument('--hold', type=int, default=6600, help='ticks player 1 waits before its turn (player 2 goes first)')
        s.add_argument('--far', type=int, default=40000, help='metres in front of the gate a travel-mode leg starts')
        s.add_argument('--first', type=int, default=2, choices=(1, 2), help='the player who goes first')
        s.add_argument('--park', default=Gates.ARGON_PRIME,
                       help="the saved object the waiting player waits 3 km off (default: a jump gate of Argon Prime, another "
                            "cluster entirely: the players far apart, the standing rule of every live test)")

    @staticmethod
    def travel(name, target, far, arrive, start):
        return [
            (name + '_to', 'op', 'goto_obj', target, [0, 0, -far]),
            (name + '_before', 'poll', '^sector=' + start, 5, 300, 'place'),
            (name + '_settle', 'wait', 60),
            (name + '_full', 'op', 'input', 'state', 0xf, 1),
            (name + '_full_hold', 'wait', 10),
            (name + '_full_up', 'op', 'input', 'state', 0xf, 0),
            (name + '_key', 'op', 'travel_key'),
            (name + '_on', 'try', 'activity=travel ', 5, 300, 'mode_look'),
            (name + '_jumped', 'try', '^sector=' + arrive, 10, 3000, 'place'),
            (name + '_mode', 'op', 'mode_look'),
            (name + '_off', 'op', 'travel_stop'),          # off again whatever the gate left (idempotent, unlike the key)
            (name + '_after', 'try', 'activity=none ', 5, 150, 'mode_look'),
        ]

    @staticmethod
    def chain(k, a):
        wait = [] if k == a.first else [('park', 'op', 'goto_obj', a.park, 3000), ('hold', 'wait', a.hold)]
        return wait + [
            ('hand_to', 'op', 'goto_obj', Gates.JUMPGATE, [0, 0, -5000]),
            ('hand_before', 'poll', '^sector=' + Gates.JUMP_FROM, 5, 300, 'place'),
            ('hand_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('hand_thrust', 'wait', 200),
            ('hand_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('hand_jumped', 'try', '^sector=' + Gates.JUMP_ARRIVE, 15, 2400, 'place'),
        ] + Gates.travel('travel', Gates.JUMPGATE, a.far, Gates.JUMP_ARRIVE, Gates.JUMP_FROM) + [
            ('ap_to', 'op', 'goto_obj', Gates.JUMPGATE, 12000),
            ('ap_before', 'poll', '^sector=' + Gates.JUMP_FROM, 5, 300, 'place'),
            ('ap_go', 'op', 'ap_obj', Gates.BEYOND),
            ('ap_jumped', 'try', '^sector=' + Gates.JUMP_ARRIVE, 15, 3000, 'place'),
            ('ap_stop', 'op', 'ap_stop'),
            ('ap_travel_stop', 'op', 'travel_stop'),
        ] + Gates.travel('acc', Accelerator.GATES[k], a.far, Accelerator.ARRIVE[k], 'cluster_101_sector001') + [('end', 'op', 'place')]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Gates.LIMIT, Gates.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def approach(c, name, arrive):
        """The ship's speed (m/s) between the leg's last two rows before its arrival (their pos= and ticks), None without."""
        rows = [r for r in c['steps'].get(name, []) if r['ok'] and not r['text'].startswith('sector=' + arrive)]
        points = [(r['tick'], re.search(r' pos=(-?\d+),(-?\d+),(-?\d+)', r['text'])) for r in rows[-2:]]
        if len(points) < 2 or not all(m for _, m in points) or points[1][0] <= points[0][0]:
            return None
        d = sum((int(x) - int(y)) ** 2 for x, y in zip(points[1][1].groups(), points[0][1].groups())) ** 0.5
        return int(round(d * 30 / (points[1][0] - points[0][0])))

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            for leg, what in Gates.LEGS:
                arrive = Accelerator.ARRIVE[k] if leg == 'acc' else Gates.JUMP_ARRIVE
                got, speed = last_answer(c, leg + '_jumped', 'sector=' + arrive), Gates.approach(c, leg + '_jumped', arrive)
                check(leg, bool(got), 'player %d: %s to %s: %s%s' % (
                    k, what, arrive, 'at tick %d' % got['tick'] if got else 'not (%s)' % shown(c, leg + '_jumped'),
                    '' if speed is None else ', %d m/s on the approach' % speed))


class GatesNear:
    """Both players at the Asteroid Belt's jump gate CUN-724 together: side by side through it by hand (800 m apart),
    side by side through it in travel mode (from 40 km), then each by hand while the other waits 2.5 km beside the gate
    (--side-first, default player 1: the other stays in the sector it left, the 0.25.1 live case). As 'gates', where the other player is 363 km away; same session (--session)."""
    name = 'gatesnear'
    minutes = 12
    sets = ()
    marks = (('hand', 'both_jumped', None), ('travel', 'btravel_jumped', None), ('beside', 'side_jumped', None))
    LEGS = (('both', 'by hand beside the other player'), ('btravel', 'in travel mode beside the other player'),
            ('side', 'by hand while the other waits beside the gate'))
    LIMIT = 16000

    @staticmethod
    def options(s):
        s.add_argument('--far', type=int, default=40000, help='metres in front of the gate the travel-mode leg starts')
        s.add_argument('--side-hold', type=int, default=2400, help='ticks the waiting player stays beside the gate')
        s.add_argument('--side-first', type=int, default=1, choices=(1, 2), help='the player who leaves the sector first in the last leg')
        s.add_argument('--side-x', type=int, default=0,
                       help="the gate-local x of the last leg's start (-400: player 1's spot of the first leg, the same zone)")
        s.add_argument('--leave', type=int, default=0,
                       help='ticks of full throttle after the travel leg, away from the arrival gate, before the last leg (the '
                            're-entry guard X4 keeps for a gate just used)')

    @staticmethod
    def chain(k, a):
        x = -400 if k == 1 else 400
        steps = [
            ('both_to', 'op', 'goto_obj', Gates.JUMPGATE, [x, 0, -5000]),
            ('both_before', 'poll', '^sector=' + Gates.JUMP_FROM, 5, 300, 'place'),
            ('both_settle', 'wait', 60),
            ('both_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('both_thrust', 'wait', 200),
            ('both_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('both_jumped', 'try', '^sector=' + Gates.JUMP_ARRIVE, 15, 2400, 'place'),
            ('both_wait', 'wait', 150),
        ]
        travel = Gates.travel('btravel', Gates.JUMPGATE, a.far, Gates.JUMP_ARRIVE, Gates.JUMP_FROM)
        travel[0] = ('btravel_to', 'op', 'goto_obj', Gates.JUMPGATE, [x, 0, -a.far])
        steps += travel + [('btravel_wait', 'wait', 150)]
        if a.leave:
            steps += [('leave_on', 'op', 'input', 'state', ACCELERATE, 1), ('leave', 'wait', a.leave),
                      ('leave_off', 'op', 'input', 'state', ACCELERATE, 0), ('left', 'op', 'place')]
        hand = [
            ('side_to', 'op', 'goto_obj', Gates.JUMPGATE, [a.side_x, 0, -5000]),
            ('side_before', 'poll', '^sector=' + Gates.JUMP_FROM, 5, 300, 'place'),
            ('side_settle', 'wait', 120),
            ('side_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('side_thrust', 'wait', 200),
            ('side_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('side_jumped', 'try', '^sector=' + Gates.JUMP_ARRIVE, 15, 2400, 'place'),
        ]
        park = [('park_to', 'op', 'goto_obj', Gates.JUMPGATE, [2500, 0, -1500]), ('park_before', 'poll', '^sector=' + Gates.JUMP_FROM, 5, 300, 'place'),
                ('park', 'wait', a.side_hold), ('park_after', 'op', 'place')]
        # --side-first goes by hand first while the other waits beside the gate, and stays on the far side: the other is
        # left alone in the sector the first one left (player 1 first: the live 0.25.1 case, p1 through at 467 s, p2
        # stayed and never went through by hand)
        steps += (hand + [('side_stay', 'wait', a.side_hold), ('side_end', 'op', 'place')]) if k == a.side_first else (park + hand)
        return steps + [('end', 'op', 'place')]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60, 'chain', GatesNear.LIMIT, GatesNear.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            for leg, what in GatesNear.LEGS:
                got, speed = last_answer(c, leg + '_jumped', 'sector=' + Gates.JUMP_ARRIVE), Gates.approach(c, leg + '_jumped', Gates.JUMP_ARRIVE)
                check(leg, bool(got), 'player %d: %s to %s: %s%s' % (
                    k, what, Gates.JUMP_ARRIVE, 'at tick %d' % got['tick'] if got else 'not (%s)' % shown(c, leg + '_jumped'),
                    '' if speed is None else ', %d m/s on the approach' % speed))


# ---- exploring a sector: what player 1 gets and what player 2 gets ---------------------------------------------------
class Explore:
    """One player (--explorer, 1 or 2) explores: by hand through the Asteroid Belt's jump gate into Getsu Fune, then on
    the autopilot through that sector's accelerator into cluster_107; the other player stays at the start in Mars. Every
    client reads, for BOTH players, what its faction view has of the sector each is in (explore_look: known sector, zone,
    cluster, the HUD's name, stations and how many are known) before, after each leg and at the end, plus pictures of
    both windows. Run it with --explorer 1 and --explorer 2 on the same session and compare the two reports
    (tools/dev/explore_diff.py): every difference between what player 1 gets and what player 2 gets is a row."""
    name = 'explore'
    minutes = 6
    sets = ()
    marks = ('arrived', 'arrived2', 'end')
    JUMPGATE, JUMP_ARRIVE = Accelerator.JUMPGATE, Accelerator.JUMP_ARRIVE
    ACCEL, ACCEL_ARRIVE = '0000000000000a6d', 'cluster_107_sector001'
    LIMIT = 9000

    @staticmethod
    def options(s):
        s.add_argument('--explorer', type=int, default=2, choices=(1, 2), help='the player who explores')

    @staticmethod
    def looks(tag):
        return [('look%s_%d' % (tag, j), 'op', 'explore_look', j) for j in PLAYERS]

    @staticmethod
    def chain(k, a):
        if k != a.explorer:
            return [('stay', 'wait', 600)]
        return Explore.looks('0') + [
            ('to_gate', 'op', 'goto_obj', Explore.JUMPGATE, [0, 0, -5000]),
            ('before', 'poll', '^sector=cluster_100_sector001', 5, 300, 'place'),
            ('thrust_on', 'op', 'input', 'state', ACCELERATE, 1),
            ('thrust', 'wait', 200),
            ('thrust_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('arrived', 'try', '^sector=' + Explore.JUMP_ARRIVE, 15, 2400, 'place'),
            ('settle', 'wait', 300),
        ] + Explore.looks('1') + [
            ('to_accel', 'op', 'goto_obj', Explore.ACCEL, 12000),
            ('before2', 'poll', '^sector=cluster_100_sector001', 5, 300, 'place'),
            ('autopilot', 'op', 'ap_obj', Explore.ACCEL),
            ('arrived2', 'try', '^sector=' + Explore.ACCEL_ARRIVE, 15, 3000, 'place'),
            ('ap_stop', 'op', 'ap_stop'),
            ('settle2', 'wait', 300),
        ] + Explore.looks('2') + [('end', 'op', 'place')]

    @staticmethod
    def watch(a):
        return [('explore_look', 1), ('explore_look', 2)]   # the same readings on both clients, compared between them

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Explore.LIMIT, Explore.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        k = a.explorer
        c = clients[k]
        arrived, arrived2 = last_answer(c, 'arrived', 'sector=' + Explore.JUMP_ARRIVE), last_answer(c, 'arrived2', 'sector=' + Explore.ACCEL_ARRIVE)
        check('by_hand', bool(arrived), 'player %d: by hand through the jump gate to %s: %s' % (k, Explore.JUMP_ARRIVE, 'tick %d' % arrived['tick'] if arrived else shown(c, 'arrived')))
        check('autopilot', bool(arrived2), 'player %d: on the autopilot to %s: %s' % (k, Explore.ACCEL_ARRIVE, 'tick %d' % arrived2['tick'] if arrived2 else shown(c, 'arrived2')))
        # what the explorer's client has of each player's sector before and after each leg (explore_diff.py compares the
        # rows of a player 1 run with those of a player 2 run); the other client's readings of the same are the watch's
        for tag in ('0', '1', '2'):
            for j in PLAYERS:
                r = last_answer(c, 'look%s_%d' % (tag, j))
                check.note('look', 'leg%s player%d %s' % (tag, j, r['text'] if r else '-'))
        for tag in ('1', '2'):
            r = last_answer(c, 'look%s_%d' % (tag, k))
            check('known' + tag, bool(r) and ' known=true ' in r['text'] + ' ' and 'name=Unknown' not in r['text'],
                  "player %d's client after leg %s: the sector it is in is known and named: %s" % (k, tag, r['text'] if r else '-'))


# ---- the HUD's Ship Interactions -----------------------------------------------------------------------------------
class Interact:
    """Each player opens Ship Interactions in flight from the HUD's top level bar, presses its Flight Assist button, opens
    it again from the map's tabs, goes to Ship Information and Back to it, and presses Flight Assist again. Player 1
    first, then player 2; meanwhile the other client's dock menu must stay closed (each player's menu is its own)."""
    name = 'interact'
    minutes = 3
    sets = ()
    marks = ('open', 'open2', 'open3')
    OPEN = r'^shown=true mode=cockpit .* own=true'
    LIMIT = 4000
    QUIET = 1200          # ticks the other player's client watches its own dock menu stay closed

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        uses = [
            ('top', 'op', 'menu_open', 'TopLevelMenu'),                             # the HUD's bar (open in flight anyway)
            ('top_up', 'poll', '^shown=true', 5, 150, 'menu_look', 'TopLevelMenu'),
            ('assist_start', 'op', 'pilot_look'),
            ('tab', 'op', 'toplevel_tab', 'cockpit'),                              # click: Ship Interactions
            ('open', 'poll', Interact.OPEN, 5, 300, 'menu_look', 'DockedMenu'),
            ('assist', 'op', 'menu_call', 'DockedMenu', 'buttonFlightAssist'),     # its Flight Assist (the menu closes)
            ('assist_off', 'try', 'assist=false', 10, 300, 'pilot_look'),
            ('closed', 'poll', '^shown=false', 5, 300, 'menu_look', 'DockedMenu'),
            ('map', 'op', 'menu_open', 'MapMenu'),
            ('map_up', 'poll', '^shown=true', 5, 300, 'menu_look', 'MapMenu'),
            ('maptab', 'op', 'toplevel_tab', 'cockpit', 'MapMenu', True),         # the map's tabs: Ship Interactions
            ('open2', 'poll', Interact.OPEN, 5, 300, 'menu_look', 'DockedMenu'),
            ('info', 'op', 'menu_call', 'DockedMenu', 'buttonShipInfo'),          # Ship Information: the map on the own ship
            ('info_up', 'poll', '^shown=true', 5, 300, 'menu_look', 'MapMenu'),
            ('back', 'op', 'menu_back', 'MapMenu'),                                # Back: to Ship Interactions
            ('open3', 'poll', Interact.OPEN, 5, 300, 'menu_look', 'DockedMenu'),
            ('assist_back', 'op', 'menu_call', 'DockedMenu', 'buttonFlightAssist'),
            ('assist_on', 'try', 'assist=true', 10, 300, 'pilot_look'),
            ('end', 'poll', '^shown=false', 5, 300, 'menu_look', 'DockedMenu'),
        ]
        quiet = ('other', 'try', '^shown=true', 10, Interact.QUIET, 'menu_look', 'DockedMenu')   # must give up
        return [('before', 'wait', 300)] + (uses + [quiet] if k == 1 else [quiet] + uses)

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Interact.LIMIT, Interact.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            for step, want in (('tab', 'pressed opens=DockedMenu'), ('maptab', 'pressed opens=DockedMenu'), ('back', 'back to=DockedMenu')):
                row = last_answer(c, step)
                check(step, bool(row) and row['text'] == want, 'player %d: %s answered %s' % (k, step, row['text'] if row else shown(c, step)))
            for step, how in (('open', "the HUD's top level bar"), ('open2', "the map's tabs"), ('open3', 'Back from Ship Information')):
                row = held(c, step, Interact.OPEN)
                check('opened', bool(row), "player %d: Ship Interactions for its own ship from %s: %s" % (k, how, row['text'] if row else shown(c, step)))
            for step, pattern, did in (('assist_off', 'assist=false', 'its Flight Assist button turned flight assist off'),
                                       ('assist_on', 'assist=true', 'and on again')):
                row = held(c, step, pattern)
                check('assist', bool(row), 'player %d: %s' % (k, '%s at tick %d' % (did, row['tick']) if row else 'not done: %s (%s)' % (did, shown(c, step))))
            other = answers(c, 'other')
            seen = [r for r in other if r['ok'] and r['text'].startswith('shown=true')]
            quiet = bool(other) and not seen and other[-1]['text'] == 'gave_up'
            check('own', quiet, "player %d's client kept its dock menu closed while the other player used its own (%s)" % (
                k, 'watched %d ticks' % Interact.QUIET if quiet else seen[0]['text'] if seen else 'not watched: ' + shown(c, 'other')))


# ---- a faction representative's blueprints and licences ---------------------------------------------------------------
class Reps:
    """Each player docks at a faction's headquarters, comms the faction's representative, buys a blueprint and then a
    licence through the conversation's shop (BlueprintOrLicenceTraderMenu), and ends the conversation."""
    name = 'reps'
    minutes = 10
    sets = ()
    marks = ('bp_bought', 'lic_bought', 'bye_look')
    FACTION = 'argon'
    # The representative has its shop only while X4 has given it an office on the headquarters (md/npc_factionrepresentative.xml
    # CreateFactionRepresentativeInterior: when the headquarters comes near a player); from afar its conversation is the
    # generic one ("Where can I find...?", "Goodbye": run 20261121-184129). The Argon headquarters is the shipyard NLN-075 of
    # the snapshot's sector.
    HQ = Crew.YARD
    BLUEPRINTS, LICENCES = 2, 1      # the conversation's choices: 'I would like to buy a blueprint' (left), 'Show me your licences' (top left)
    LIMIT = 16000

    @staticmethod
    def options(s):
        s.add_argument('--faction', default=Reps.FACTION, help="the faction whose representative each player talks to")
        s.add_argument('--hq', default=Reps.HQ, help="saved ID of the faction's headquarters each player docks at first")
        s.add_argument('--no-dock', dest='dock', action='store_false', help='talk by comm from where the players start (no office, no shop)')
        s.add_argument('--players', default='1,2', help="the players who take part, e.g. '2': player 2 alone at the headquarters, player 1 stays out")
        s.add_argument('--credits', type=int, default=20000000, help='money the fixture adds to the account before the run')
        s.add_argument('--no-licence', dest='licence', action='store_false', help='buy only a blueprint')

    @staticmethod
    def who(a):
        return [int(x) for x in str(a.players).split(',') if x.strip()]

    @staticmethod
    def shop(k, a, tag, choice):
        """One visit of the shop from the conversation: the choice, the menu on this player's screen, a pick, Confirm."""
        return [
            (tag + '_choice', 'op', 'dialog', choice),
            (tag + '_menu', 'try', 'shown=BlueprintOrLicenceTraderMenu', 5, 300, 'trader_look'),
            (tag + '_before', 'op', 'library_look', a.faction),
            (tag + '_bought', 'op', 'trader_pick', 1),
            (tag + '_wait', 'wait', 150),
            (tag + '_after', 'op', 'library_look', a.faction),
            (tag + '_back', 'try', 'shown=none', 5, 300, 'trader_look'),
            (tag + '_back_wait', 'wait', 60),
        ]

    @staticmethod
    def chain(k, a):
        # X4 has one conversation at a time: player 1 talks first, player 2 when it is free again
        dock = [
            ('rep_far', 'op', 'rep_look', a.faction),
            ('dock', 'until', '^docked', 'dock_station', a.hq, 9000),
            ('settle', 'wait', 240),
        ] if a.dock else []
        steps = dock + [
            ('rep_near', 'op', 'rep_look', a.faction),
            ('stagger', 'wait', 1 + 300 * (k - 1)),
            ('free', 'poll', 'owner=0 .*manager=1%.0 ', 30, 9000, 'conversation_look'),
            ('start', 'op', 'library_look', a.faction),
            ('talk', 'op', 'rep_talk', a.faction),
            ('owned', 'try', 'owner=%d ' % k, 5, 150, 'conversation_look'),
            ('talk_wait', 'wait', 90),
        ] + Reps.shop(k, a, 'bp', Reps.BLUEPRINTS)
        if a.licence:
            steps += Reps.shop(k, a, 'lic', Reps.LICENCES)
        return steps + [
            ('bye', 'op', 'conv_cancel'), ('bye_wait', 'wait', 60), ('bye_look', 'op', 'conversation_look'),
            # the other player's conversation held back on this screen too, its dialogs and its shop (it may come later)
            ('screen_end', 'try', 'dialogs=[1-9]%d*/[1-9]%d* menus=[1-9]%d*/[1-9]', 30, 4800, 'conversation_look'),
            ('end', 'op', 'library_look', a.faction),
        ]

    @staticmethod
    def watch(a):
        return [('library_look', a.faction), ('rep_look', a.faction)]

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2), (40, 'wallet', a.credits)]
        return [kit + ([(60 + 30 * (k - 1), 'chain', Reps.LIMIT, Reps.chain(k, a) if k in Reps.who(a) else [('idle', 'wait', 30)])]) for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        def num(text, name):
            v = rig.field(text or '', name)
            return int(v) if v and v.lstrip('-').isdigit() else None
        def held(c, name, pattern):
            rows = [x for x in answers(c, name) if x['ok'] and re.search(pattern, x['text'])]
            return rows[-1] if rows else None
        for k in PLAYERS:
            if k not in Reps.who(a):
                check.note('out', 'player %d takes no part (--players %s)' % (k, a.players))
                continue
            c = clients[k]
            if a.dock:
                docked = last_answer(c, 'dock', 'docked')
                check('docked', bool(docked), 'player %d at the headquarters: %s' % (k, 'tick %d' % docked['tick'] if docked else shown(c, 'dock')))
            far, near = last_answer(c, 'rep_far'), last_answer(c, 'rep_near')
            check.note('office', 'player %d: the representative before the dock: %s; after: %s' % (k, far['text'] if far else '-', near['text'] if near else '-'))
            mine = held(c, 'owned', r'owner=%d ' % k)
            check('talked', bool(mine), 'player %d: %s (talk %s)' % (k, "the conversation was this player's from tick %d" % mine['tick'] if mine else
                  "the conversation was not this player's (%s)" % shown(c, 'owned'), shown(c, 'talk')))
            visits = [('bp', 'blueprints', 'blueprint')] + ([('lic', 'licences', 'licence')] if a.licence else [])
            for tag, count, mode in visits:
                menu = last_answer(c, tag + '_menu', 'shown=BlueprintOrLicenceTraderMenu')
                check(tag + '_menu', bool(menu) and ('mode=%s ' % mode) in menu['text'],
                      "player %d: the %s shop on its own screen: %s" % (k, mode, menu['text'] if menu else shown(c, tag + '_menu')))
                bought = last_answer(c, tag + '_bought', 'bought')
                none = last_answer(c, tag + '_bought', 'nothing_to_buy offers=0')
                if none and menu:
                    # the shop showed, but X4 lets this player buy nothing there (a licence needs its faction's standing
                    # or the licence before it: the game's rule, Select greyed out); Cancel closed it
                    check.note(tag + '_bought', 'player %d: the shop offers nothing this player may buy (%s)' % (k, none['text']))
                    back = last_answer(c, tag + '_back', 'shown=none')
                    check(tag + '_closed', bool(back), 'player %d: the shop closed by its Cancel (%s)' % (k, back['text'] if back else shown(c, tag + '_back')))
                    continue
                check(tag + '_bought', bool(bought), 'player %d: %s' % (k, bought['text'] if bought else 'nothing bought (%s)' % shown(c, tag + '_bought')))
                b0, b1 = (last_answer(c, tag + x) for x in ('_before', '_after'))
                n0, n1 = num(b0 and b0['text'], count), num(b1 and b1['text'], count)
                m0, m1 = num(b0 and b0['text'], 'money'), num(b1 and b1['text'], 'money')
                check(tag + '_held', n0 is not None and n1 is not None and n1 > n0,
                      'player %d: %s %s -> %s, money %s -> %s' % (k, count, n0, n1, m0, m1))
                if bought and m0 is not None and m1 is not None:
                    price = num(bought['text'], 'price')
                    check.note(tag + '_paid', 'player %d: paid %s for a price of %s (one wallet for both players in coop)' % (k, m0 - m1, price))
                back = last_answer(c, tag + '_back', 'shown=none')
                check(tag + '_closed', bool(back), 'player %d: the shop closed after Confirm (%s)' % (k, back['text'] if back else shown(c, tag + '_back')))
            look = last_answer(c, 'screen_end') or last_answer(c, 'bye_look')
            screen = re.search(r'dialogs=(\d+)/(\d+) menus=(\d+)/(\d+)', look['text'] if look else '')
            if screen:
                ds, dh, ms, mh = (int(x) for x in screen.groups())
                check('screen', ds > 0 and dh > 0 and ms > 0 and mh > 0,
                      "player %d's client: dialogs shown %d, held back %d; conversation menus shown %d, held back %d" % (k, ds, dh, ms, mh))


# ---- an item trader on a station's dock ------------------------------------------------------------------------------
class ItemTrader:
    """Each player docks at a station, comms an item trader of its docks (a platform actor), opens 'Show me your
    wares' (InventoryTraderMenu), buys one piece of the cheapest ware the trader holds and ends the conversation."""
    name = 'itemtrader'
    minutes = 10
    sets = ()
    marks = ('bought', 'after', 'bye_look')
    STATION = Trade.BUY
    LIMIT = 16000
    INVENTORY = 1                   # the trader's choice 'Show me your wares' (top left)

    @staticmethod
    def options(s):
        s.add_argument('--station', default=ItemTrader.STATION, help='saved ID of the station both players dock at')
        s.add_argument('--type', default='trader', help="the person's type: 'trader' or 'shadyguy'")
        s.add_argument('--players', default='1,2', help="the players who take part, e.g. '2'")
        s.add_argument('--credits', type=int, default=2000000, help='money the fixture adds to the account before the run')

    @staticmethod
    def who(a):
        return [int(x) for x in str(a.players).split(',') if x.strip()]

    @staticmethod
    def chain(k, a):
        return [
            ('dock', 'until', '^docked', 'dock_station', a.station, 9000),
            ('settle', 'wait', 300),
            ('stagger', 'wait', 1 + 300 * (k - 1)),
            ('free', 'poll', 'owner=0 .*manager=1%.0 ', 30, 9000, 'conversation_look'),
            ('before', 'op', 'inv_total'),
            ('talk', 'poll', 'name=', 60, 1800, 'npc_talk', a.station, a.type),
            ('owned', 'try', 'owner=%d ' % k, 5, 150, 'conversation_look'),
            ('talk_wait', 'wait', 90),
            ('choice', 'op', 'dialog', ItemTrader.INVENTORY),
            ('menu', 'try', 'shown=InventoryTraderMenu', 5, 300, 'trader_look'),
            ('bought', 'op', 'itemtrader_buy', 1),
            ('wait', 'wait', 150),
            ('after', 'op', 'inv_total'),
            ('back', 'try', 'shown=none', 5, 300, 'trader_look'),
            ('bye', 'op', 'conv_cancel'), ('bye_wait', 'wait', 60), ('bye_look', 'op', 'conversation_look'),
        ]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2), (40, 'wallet', a.credits)]
        return [kit + [(60 + 30 * (k - 1), 'chain', ItemTrader.LIMIT, ItemTrader.chain(k, a) if k in ItemTrader.who(a) else [('idle', 'wait', 30)])]
                for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        def held(c, name, pattern):
            rows = [x for x in answers(c, name) if x['ok'] and re.search(pattern, x['text'])]
            return rows[-1] if rows else None

        def num(text, name):
            v = rig.field(text or '', name)
            return int(v) if v and v.lstrip('-').isdigit() else None
        for k in PLAYERS:
            if k not in ItemTrader.who(a):
                check.note('out', 'player %d takes no part (--players %s)' % (k, a.players))
                continue
            c = clients[k]
            docked = last_answer(c, 'dock', 'docked')
            check('docked', bool(docked), 'player %d at the station: %s' % (k, 'tick %d' % docked['tick'] if docked else shown(c, 'dock')))
            talk = held(c, 'talk', r'name=')
            check('trader', bool(talk), 'player %d: %s' % (k, 'talks to %s' % talk['text'] if talk else 'no %s on the station (%s)' % (a.type, shown(c, 'talk'))))
            mine = held(c, 'owned', r'owner=%d ' % k)
            check('talked', bool(mine), 'player %d: %s' % (k, "the conversation was this player's" if mine else "not this player's (%s)" % shown(c, 'owned')))
            menu = held(c, 'menu', r'^shown=InventoryTraderMenu')
            check('menu', bool(menu), "player %d: the trader's wares on its own screen: %s" % (k, menu['text'] if menu else shown(c, 'menu')))
            bought = held(c, 'bought', r'^bought')
            check('bought', bool(bought), 'player %d: %s' % (k, bought['text'] if bought else 'nothing bought (%s)' % shown(c, 'bought')))
            b0, b1 = last_answer(c, 'before'), last_answer(c, 'after')
            n0, n1 = num(b0 and b0['text'], 'pieces'), num(b1 and b1['text'], 'pieces')
            m0, m1 = num(b0 and b0['text'], 'money'), num(b1 and b1['text'], 'money')
            check('inventory', n0 is not None and n1 == n0 + 1,
                  "player %d's own inventory: %s -> %s pieces, money %s -> %s" % (k, n0, n1, m0, m1))
            back = held(c, 'back', r'^shown=none')
            check('closed', bool(back), 'player %d: the menu closed after Confirm (%s)' % (k, back['text'] if back else shown(c, 'back')))


# ---- a station's control panel ----------------------------------------------------------------------------------------
class Hack:
    """Each player docks at a station, gets up, walks out of its ship onto the station and hacks a control panel of the
    station's Security Office (the question's Yes: StartControlPanelHack) with a Security Decryption System from its
    own inventory. The room is found by the dock's transporter (its target 'Security Office'); the player does not walk
    there (the walk to a transporter pad is x4mods-ed's open Rooms work), and X4's hack does not ask where the player
    stands, only that it is on the station. The transporter's 'Security Office' is the interior's corridor; the panels
    are connections of the office room beside it (room_gen_securityoffice_01: connection32 hack_watchdogs, 34
    hack_all_turrets, 37 hack_shieldgenerators, 40 hack_engineer), found by --office among the room IDs next to the
    corridor's. Passed for player 2 alone (run 20261121-211253)."""
    name = 'hack'
    minutes = 8
    sets = ()
    marks = ('out', 'hack_wait', 'panels_after')
    STATION = '00000000000434b1'     # CZF-533, an Argon factory: its transporters offer a Security Office (x4mods-ed)
    GET_UP, BACK = 0x115, 27         # INPUT_ACTION_GET_UP; FP_MOVE_BACKWARD (a docked small ship is left backwards)
    TYPES = {1: 'hack_shieldgenerators', 2: 'hack_watchdogs'}
    WARE = 'inv_securitydecryptionsystem'
    LIMIT = 13000

    @staticmethod
    def options(s):
        s.add_argument('--station', default=Hack.STATION, help='saved ID of the station to dock at')
        s.add_argument('--room', default='Security', help="the room with the panels, by a part of its transporter name")
        s.add_argument('--office', default='securityoffice', help="the panels' room beside it, by a part of its macro ('' : the transporter's room)")
        s.add_argument('--players', default='1,2', help="the players who take part, e.g. '2'")

    @staticmethod
    def who(a):
        return [int(x) for x in str(a.players).split(',') if x.strip()]

    # the dock's transporter slots (x4mods-ed: each bay's own is <bay>/connection27) asked from where the player stands
    sets = ("native_gate_transport_connection={'connection27','connection02'}",)

    @staticmethod
    def chain(k, a):
        return [
            ('dock', 'until', '^docked', 'dock_station', a.station, 9000),
            ('settle', 'wait', 240),
            ('up', 'op', 'input', 'action', Hack.GET_UP, 0),
            ('up_wait', 'wait', 150),
            ('seat', 'op', 'foot_where'),
            ('back_on', 'op', 'input', 'state', Hack.BACK, 1),
            ('back', 'wait', 200),
            ('back_off', 'op', 'input', 'state', Hack.BACK, 0),
            ('out', 'op', 'foot_where'),
            ('targets', 'op', 'transport_list'),
            ('panels', 'op', 'panel_find', a.room, a.office),
            ('inv_before', 'op', 'inv_read', Hack.WARE),
            ('hack', 'op', 'hack_yes', Hack.TYPES[k], a.room, a.office),
            ('hack_wait', 'wait', 150),
            ('inv_after', 'op', 'inv_read', Hack.WARE),
            ('panels_after', 'op', 'panel_find', a.room, a.office),
        ]

    @staticmethod
    def watch(a):
        return [('inv_look', k, Hack.WARE) for k in Hack.who(a)]

    @staticmethod
    def plan(a):
        kit = [(30, 'dock_kit', 1), (30, 'dock_kit', 2)] + [(45, 'inv_seed', k, Hack.WARE, 3) for k in Hack.who(a)]
        return [kit + [(60 + 30 * (k - 1), 'chain', Hack.LIMIT, Hack.chain(k, a) if k in Hack.who(a) else [('idle', 'wait', 30)])]
                for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        def num(text, name):
            v = rig.field(text or '', name)
            return int(v) if v and v.lstrip('-').isdigit() else None
        for k in PLAYERS:
            if k not in Hack.who(a):
                check.note('out', 'player %d takes no part (--players %s)' % (k, a.players))
                continue
            c, kind = clients[k], Hack.TYPES[k]
            docked = last_answer(c, 'dock', 'docked')
            check('docked', bool(docked), 'player %d at the station: %s' % (k, 'tick %d' % docked['tick'] if docked else shown(c, 'dock')))
            check.note('targets', 'player %d: %s' % (k, shown(c, 'targets', 600)))
            out = last_answer(c, 'out')
            check('out', bool(out), 'player %d out of its ship: %s' % (k, out['text'][:200] if out else shown(c, 'out')))
            panels = last_answer(c, 'panels')
            check('panels', bool(panels) and kind in panels['text'], 'player %d: %s' % (k, panels['text'] if panels else shown(c, 'panels')))
            hack = last_answer(c, 'hack', 'asked')
            check('asked', bool(hack), 'player %d: %s' % (k, hack['text'] if hack else shown(c, 'hack')))
            w0 = num((last_answer(c, 'inv_before') or {}).get('text'), Hack.WARE)
            w1 = num((last_answer(c, 'inv_after') or {}).get('text'), Hack.WARE)
            check('ware', w0 is not None and w1 == w0 - 1, "player %d's own %s: %s -> %s" % (k, Hack.WARE, w0, w1))
            after = last_answer(c, 'panels_after')
            check.note('panels_after', 'player %d: %s' % (k, after['text'][:300] if after else shown(c, 'panels_after')))
            # the hack applied on every client: the ware left the player's own inventory in its scope, on both clients
            # alike (the readings), and each client's compslot status counted the hack applied
            mine = [r for r in c['ops'].get('inv_look', []) if r[2].startswith('slot=%d ' % k)]
            first, last = (mine[0][2] if mine else ''), (mine[-1][2] if mine else '')
            check('used', bool(mine) and '=3' in first.split()[-1] and first.split()[-1].endswith('=3') and last.split()[-1].endswith('=2'),
                  "player %d's decryption systems read in its scope: first %s, last %s" % (k, first[-60:], last[-60:]))


# ---- flight modes per player ---------------------------------------------------------------------------------------
class Provoke:
    """Each player damages a neutral fighter-class ship until it turns hostile and fires back, then until its pilot bails
    out, and claims it (manual test of 1 Dec, 0.24.0: player 2's Katana in Mars never turned hostile and its crew never
    bailed). The reference is player 1 in the same run; for X4's own controllers on player 1's guns use a --solo 1 run of
    x4ls play with native_gate_pilot_fire_stock={1} and the same plan."""
    name = 'provoke'
    minutes = 14
    marks = ('hostile', 'bailed', 'claimed')
    sets = ()
    LIMIT = 30000
    NAME = 'PV %d'                               # short: the fixture's UI event holds 160 bytes
    MACRO = 'ship_ter_m_corvette_01_a_macro'     # the Katana
    FLOOR = 15                                   # its minimum hull: the shots go on until the pilot bails
    METRES = 450
    REWARPS = 40          # the suit back at the claim signal every 1.5 s for a minute

    @staticmethod
    def options(s):
        s.add_argument('--metres', type=int, default=Provoke.METRES, help="how far ahead of each player's ship its target appears")
        s.add_argument('--no-claim', action='store_true', help='stop after the bail (no suit, no claim)')
        s.add_argument('--response', default='auto', help="the targets' pilots' answer to an attack (X4's 'auto'; 'attack': fight back, never "
                                                         "flee - it then circles out of the static guns' 10-degree reach)")
        s.add_argument('--near', help="a saved station's ID: each player's ship is first put 3 km in front of it (player 1 400 m left, "
                                      "player 2 400 m right), its target between them: an attack within a protective station's reach is "
                                      "X4's police matter (warning, report, the reputation it costs)")
        s.add_argument('--police', type=int, choices=(1, 2), help="with --near: no targets; this player alone shoots the station for "
                                                                 "2.5 minutes (X4's warning, then its report to the police: the relation "
                                                                 "loss); both players read their own faction's relation to its owner "
                                                                 "before and after (--faction)")
        s.add_argument('--hull', type=int, default=70, help="the targets' hull percentage at the start (below 75: the first hit rolls the bail)")
        s.add_argument('--floor', type=int, default=15, help="the targets' minimum hull percentage (75 or more: no bail roll ever, the "
                                                                      "shots go on: X4's warning and its police report)")
        s.add_argument('--armed', action='store_true', help="armed targets with pilots of X4's own skill: they turn hostile and fire back, then "
                                                           "flee or circle (no bail for a player who does not chase them); default unarmed with "
                                                           "pilots of no skill (no flight, no fight: the shots go on to the bail and the claim)")
        s.add_argument('--faction', default='terran', help="the targets' owner (a faction the players are on good terms with: "
                                                          "the relation boost's player rule decides only above X4's hostility threshold)")

    @staticmethod
    def chain(k, a):
        name = Provoke.NAME % k
        near = [('near', 'op', 'goto_obj', a.near, (-400 if k == 1 else 400 * (k - 1), 0, 3000)), ('near_wait', 'wait', 90)] if a.near else []
        if a.near and getattr(a, 'police', None):
            shoot = [('fire', 'op', 'aim_fire', 1, 0, 0, 3000), ('hold', 'wait', 4500), ('cease', 'op', 'aim_fire', 0)] if k == a.police else [('hold', 'wait', 4700)]
            return near + [('rel_start', 'op', 'rel_look', a.faction)] + shoot + [('settle', 'wait', 300), ('rel_end', 'op', 'rel_look', a.faction)]
        steps = near + [
            # the target, made by this player's own client only (a UI event: every client that raised it would make one):
            # its pilot, shield down, a hull floor, a Wait order (it stays), straight ahead (the guns turn 10 degrees at most)
            ('fixture', 'op', 'friendly', k, name, a.faction, Provoke.MACRO, a.metres, 1, 0, a.hull, 1, a.floor, 0, a.response) + (() if a.armed else (1, 0)),
            ('fixture_wait', 'wait', 60),
            ('look_start', 'op', 'friendly_look', name, a.faction),
            ('target', 'op', 'target_named', name, a.faction),
            ('fire', 'op', 'aim_fire', 1),
            # X4 makes the ship hostile through the relation boost of the attacks; it then defends itself
            # (a pilot of no skill may bail before a reading sees it hostile: the chain goes on, the report says which)
            ('hostile', 'try', 'hostile=true', 30, 2400, 'friendly_look', name, a.faction),
            ('answer', 'wait', 600),
            ('bailed', 'poll', 'owner=ownerless', 60, 18000, 'friendly_look', name, a.faction),
            ('cease', 'op', 'aim_fire', 0),
        ]
        if a.no_claim:
            return steps + [('look_end', 'op', 'friendly_look', name, a.faction)]
        return steps + [
            ('stand', 'wait', 60),
            ('stand_up', 'op', 'input', 'action', 0x115, 0),
            ('stand_wait', 'wait', 240),
            ('suit', 'op', 'suit_out'),
            ('suit_wait', 'wait', 300),
            ('leak', 'op', 'leak_goto', name, 'ownerless', 4),
            ('leak_wait', 'wait', 30),
            ('untarget', 'op', 'target_none'),
            ('untarget_wait', 'wait', 30),
            ('repair', 'op', 'aim_fire', 1, 0, 0, 4),
        ] + [step for i in range(Provoke.REWARPS) for step in (
            # the abandoned ship drifts off the suit 4 m from its claim signal (about 2 m/s, coop runs of 1-2 Dec): the
            # fixture puts the suit back at the signal while the repair laser works on it
            ('hold%d' % i, 'wait', 45),
            ('leak%d' % i, 'op', 'leak_goto', name, 'ownerless', 4))] + [
            ('claimed', 'poll', 'owner=player', 30, 3600, 'friendly_look', name, a.faction),
            ('repair_off', 'op', 'aim_fire', 0),
            ('look_end', 'op', 'friendly_look', name, a.faction),
        ]

    @staticmethod
    def watch(a):
        return [('friendly_look', Provoke.NAME % k, a.faction) for k in PLAYERS]

    @staticmethod
    def plan(a):
        # canonical fixture in every plan at the same tick: no harm to the players' ships (each player's target is a step
        # of its own chain)
        kit = [(40, 'god', k) for k in PLAYERS]
        return [kit + [(120 + 30 * (k - 1), 'chain', Provoke.LIMIT, Provoke.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        if getattr(a, 'near', None) and getattr(a, 'police', None):
            for k in PLAYERS:
                c = clients[k]
                start, end = (rig.field(shown(c, n, 60), 'rel') for n in ('rel_start', 'rel_end'))
                try:
                    lost = float(start) - float(end)
                except (TypeError, ValueError):
                    lost = None
                if k == a.police:
                    check('reputation', bool(lost and lost > 0), "player %d (the attacker): its faction's relation to %s %s -> %s" % (k, a.faction, start, end))
                else:
                    check('untouched', lost == 0, "player %d: its faction's relation to %s %s -> %s" % (k, a.faction, start, end))
            for n in PLAYERS:
                check.note('attacks', 'client %d: %s' % (n, clients[n].get('attacks', 'no status row')))
            return
        for k in PLAYERS:
            c, name = clients[k], Provoke.NAME % k
            start = shown(c, 'look_start', 120)
            check('fixture', 'owner=%s' % a.faction in start and 'hostile=false' in start, "player %d's target at the start: %s" % (k, start.strip()))
            row = held(c, 'hostile', r'hostile=true')
            first = held(c, 'hostile', r'pilot=false')
            if row or not first:
                check('hostile', bool(row), 'player %d: %s' % (k, 'the ship turned hostile at tick %d (%s)' % (row['tick'], row['text'].strip()) if row else
                                                             'never hostile (%s)' % shown(c, 'hostile', 120).strip()))
            else:
                check.note('hostile', 'player %d: its crew bailed before a reading saw it hostile (tick %d)' % (k, first['tick']))
            if row is None:
                check.note('provoke', 'player %d: the target at the start: %s' % (k, start.strip()))
            back = [x for n in PLAYERS for x in clients[n].get('friendly', []) if 'FRIENDLY_FIRES_BACK name=%s ' % name in x]
            if getattr(a, 'armed', True):
                check('fires', bool(back), 'player %d: %s' % (k, back[0][:200] if back else 'its target never fired at its ship'))
            row = held(c, 'bailed', r'owner=ownerless')
            check('bailed', bool(row), 'player %d: %s' % (k, 'the crew bailed by tick %d (%s)' % (row['tick'], row['text'].strip()) if row else
                                                        'no bail (%s)' % shown(c, 'bailed', 120).strip()))
            if not a.no_claim:
                row = held(c, 'claimed', r'owner=player')
                check('claimed', bool(row), 'player %d: %s' % (k, 'claimed by tick %d' % row['tick'] if row else 'not claimed (%s)' % shown(c, 'claimed', 120).strip()))
        for n in PLAYERS:
            watch = [x for x in clients[n].get('friendly', []) if x.startswith('FRIENDLY_WATCH')]
            check.note('watch', 'client %d: %d watch rows; last: %s' % (n, len(watch), ' | '.join(w[:230] for w in watch[-2:])))
            check.note('attacks', 'client %d: %s' % (n, clients[n].get('attacks', 'no status row')))
        # one world: both clients read the same rows of the fixture's ships
        # (a client's log may end a row earlier than the other's when the run is over: the rows both have must be equal)
        rows = [[x for x in clients[n].get('friendly', []) if x.startswith(('FRIENDLY_WATCH', 'FRIENDLY_FIRES_BACK'))] for n in PLAYERS]
        both = min(len(r) for r in rows)
        same = all(r[:both] == rows[0][:both] for r in rows)
        check('shared', same, 'the fixture rows of both clients are %s' % ('equal (%d)' % both if same else
                                                                           'apart: %d vs %d rows' % (len(rows[0]), len(rows[1]))))


def gate_rows(path, markers):
    """The rows of a client's log with one of those markers (from the marker on), with their tick when they have one."""
    rows = []
    for line in rig.read_lines(Path(path)):
        for marker in markers:
            at = line.find(marker)
            if at >= 0:
                text = line[at:].strip()
                m = re.search(r' tick=(\d+)', text)
                rows.append((int(m.group(1)) if m else None, text))
                break
    return rows


class Bounty:
    """Each player kills a criminal ship of its own (3 Dec live report on 0.25.1: a player 2's kill of a criminal ship made
    no sound or notice on player 2's client). Player 1 first, then player 2 when player 1's reward is over; player 2's
    ship is warped into a sector of another cluster first (--far; the live case: the killer far from player 1). The
    players' faction gets the police licence of the sector's police (Argon in the snapshot's Argon Prime) first, so X4 rewards the
    kill: md/notifications.xml's IllegalActivity books the bounty with the police's representative and, 45 s later,
    the representative thanks the player on its monitor (use case $IllegalActivity_Station_Defended, lines 2110/2111) and
    pays it (the money notice and its sound). The target's pilot answers the attack (Notifications.PlayerOwnedShipAttacks).
    Checked from both clients' logs, for each player k: the kill is player k's notice on both clients (MPP_NOTICE
    PlayerKills slot=k); the attacked pilot's line, the representative's thanks and the money notice are player k's
    (SPEECH_REQUEST owner=k, MPP_NOTICE PlayerMoneyTransfer slot=k), so client k hears and shows them and the other
    client does not (SPEECH_START muted=0 there, 1 on the other); the reward went through player k's relay (SLOT_RELAY)."""
    name = 'bounty'
    minutes = 7
    sets = ()
    marks = ('killed',)
    LIMIT = 15000
    NAME = 'BT %d'
    MACRO = 'ship_ter_xs_cv_01_a_macro'      # the live report's criminal ship (DOA-003): an XS ship whose pilot answers an attack
    SECOND = 3600                            # player 2's kill starts when player 1's thanks are over
    FAR = '07_sector001'                     # an Argon sector of another cluster (Argon police, as Argon Prime's)

    @staticmethod
    def options(s):
        s.add_argument('--metres', type=int, default=250, help="how far ahead of each player's ship its target appears")
        s.add_argument('--faction', default='criminal', help="the target's owner (an enemy of the sector's police)")
        s.add_argument('--macro', default=Bounty.MACRO, help="the target's ship")
        s.add_argument('--hull', type=int, default=30, help="the target's hull percentage at the start")
        s.add_argument('--no-licence', action='store_true', help="no police licence: X4's reward then comes only from a protective station nearby")
        s.add_argument('--far', default=Bounty.FAR, help="the sector macro (without cluster_ and _macro) player 2's ship is warped into first, "
                                                         "another cluster than player 1's ('' : both stay in the snapshot's sector)")

    @staticmethod
    def chain(k, a):
        name = Bounty.NAME % k
        # player 2 far from player 1 (the live case: another cluster), there before player 1's kill and until its own
        apart = [Scene.warp(k, a.far), ('apart', 'wait', Bounty.SECOND)] if k == 2 and a.far else []
        return apart + [
            # the target, made by this player's own client (its UI event): its pilot (it answers the attack), shield down,
            # its hull, a Wait order, no guns
            ('fixture', 'op', 'friendly', k, name, a.faction, a.macro, a.metres, 1, 0, a.hull, 1, False, 0, 'auto', 1),   # no floor (a UI event holds 160 bytes)
            ('fixture_wait', 'wait', 60),
            ('look_start', 'op', 'friendly_look', name, a.faction),
            ('target', 'op', 'target_named', name, a.faction),
            ('fire', 'op', 'aim_fire', 1),
            # destroyed: its hull at 0 (the wreck keeps its name and owner a while; 'no_ship' once it is gone)
            ('killed', 'poll', 'hull=0 ', 15, 3600, 'friendly_look', name, a.faction),
            ('cease', 'op', 'aim_fire', 0),
            ('untarget', 'op', 'target_none'),
            ('thanks', 'wait', 2700),          # X4's reward: 45 s after the kill, its check every 5 s, the call
        ]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        # canonical fixtures in every plan at the same tick: no harm to the players' ships, and the players' one faction
        # gets the police licence of slot 1's sector's police
        kit = [(40, 'god', k) for k in PLAYERS] + ([] if a.no_licence else [(60, 'police_licence', 1)])
        return [kit + [(120 + 30 * (k - 1) + (0 if k == 1 or a.far else Bounty.SECOND), 'chain', Bounty.LIMIT, Bounty.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            row = held(clients[k], 'killed', r'hull=0 |no_ship')
            start = shown(clients[k], 'look_start', 160)
            check('fixture', ('owner=%s' % a.faction) in start, "player %d's target at the start: %s" % (k, start.strip()))
            check('killed', bool(row), 'player %d: %s' % (k, 'its target was destroyed by tick %d' % row['tick'] if row else
                                                          'its target is still there (%s)' % shown(clients[k], 'killed', 160).strip()))

    @staticmethod
    def logs_report(check, logs, a):
        markers = ('SPEECH_REQUEST', 'SPEECH_START', 'MPP_NOTICE', 'REWARD_RELAY', 'SLOT_RELAY', 'LICENCE_', 'MD_MEDIA tick=')
        rows = [gate_rows(path, markers) for path in logs]
        second = 150 + Bounty.SECOND
        for n in PLAYERS:
            licence = [t for _, t in rows[n - 1] if t.startswith('LICENCE_')]
            check.note('licence', 'client %d: %s' % (n, licence[-1][:200] if licence else 'no LICENCE row'))
        for k in PLAYERS:
            lo, hi = (0, second) if k == 1 else (second, 10 ** 9)
            mine = [[(t, x) for t, x in r if t is not None and lo <= t < hi] for r in rows]
            for n in PLAYERS:
                kills = [x for _, x in mine[n - 1] if x.startswith('MPP_NOTICE') and 'IllegalActivity.PlayerKills' in x]
                if k == 1:          # X4's own kill of player 1 runs outside every scope, a frame of nobody's as before
                    check.note('kill', "player 1's kill on client %d: %s" % (n, kills[0][:160] if kills else 'no notice frame (X4 tells player 1 itself)'))
                else:
                    check('kill', bool(kills) and all(' slot=%d ' % k in x for x in kills),
                          "player %d's kill on client %d: %s" % (k, n, kills[0][:160] if kills else 'no PlayerKills notice frame'))
                attacks = [x for _, x in mine[n - 1] if x.startswith('SPEECH_REQUEST') and 'PlayerOwnedShipAttacks' in x]
                if attacks:
                    check('attacked', all(' owner=%d ' % k in x for x in attacks), "player %d's target's answer, client %d: %s" % (k, n, attacks[0][:170]))
                else:
                    check.note('attacked', "player %d: client %d logged no line of the attacked pilot" % (k, n))
                # the rewarding NPC (REWARD_RELAY npc=) and its lines (the use case's selectspeak 2110/2111: a request of
                # its own page's line 500, two parts)
                npcs = {m.group(1) for m in (re.search(r'^REWARD_RELAY npc=0x([0-9a-f]+) ', x) for _, x in rows[n - 1]) if m}
                thanks = [x for _, x in mine[n - 1] if x.startswith('SPEECH_REQUEST') and re.search(r' speaker=(\w+)', x).group(1) in npcs]
                check('thanks', bool(thanks) and all(' owner=%d ' % k in x for x in thanks),
                      "player %d's thanks requested on client %d: %s" % (k, n, thanks[0][:170] if thanks else 'no line of the rewarding NPC requested'))
                speakers = {re.search(r' speaker=(\w+)', x).group(1) for x in thanks}
                starts = [x for _, x in mine[n - 1] if x.startswith('SPEECH_START') and re.search(r' speaker=(\w+)', x).group(1) in speakers]
                want = 0 if n == k else 1
                check('voice', bool(starts) and all(' muted=%d ' % want in x for x in starts),
                      "player %d's thanks on client %d %s: %s" % (k, n, 'heard' if want == 0 else 'muted', starts[0][:170] if starts else 'no start row'))
                money = [x for _, x in mine[n - 1] if x.startswith('MPP_NOTICE') and 'PlayerMoneyTransfer' in x]
                if k == 1 and not money:   # X4's own money event of player 1: a frame of nobody's (one wallet in coop)
                    check.note('money', "player 1's money notice on client %d: no notice frame (X4's own event, shown on every client)" % n)
                else:
                    check('money', bool(money) and all(' slot=%d ' % k in x for x in money),
                          "player %d's money notice on client %d: %s" % (k, n, money[0][:160] if money else 'no PlayerMoneyTransfer notice frame'))
        for n in PLAYERS:
            relays = sorted({re.search(r'slot=(\d)', x).group(1) for _, x in rows[n - 1] if x.startswith('SLOT_RELAY')})
            check('relay', relays == ['1', '2'], 'client %d: the reward relayed for slots %s' % (n, ','.join(relays) or 'none'))
            media = [x for _, x in rows[n - 1] if x.startswith('MD_MEDIA tick=')]
            ui = re.search(r' ui=(\S+)', media[-1]) if media else None
            check.note('media', 'client %d: ui=%s (starts/none/stops/releases/hidden/shown)' % (n, ui.group(1) if ui else '-'))


class Scene:
    """A world scene that a player's own sector change starts (3 Dec live report on 0.25.1: md.Story_Hyperion's sighting,
    begun at player 1's sector change, showed its full-screen scene on player 2's screen too). The test fixture's world
    tree has the sighting's shape (native_gate_ui_replay.xml PlaceTree): a static trigger that hears the player's
    sector change (event_object_changed_sector on player.entity), its sibling started by signal_cue_instantly, and that
    sibling's sub-cue that plays a full-screen scene (the sighting's 'OrbitIndefinitelySlower', targetmonitor false) a
    moment later in a frame of its own. Player 1's ship is warped into another sector first; the tree is reset by player
    1's plan; then player 2's ship. Checked: each scene is the moving player's (PLACETREE_SCENE player=), presented on
    that player's client and hidden on the other (MD_FULLSCREEN owned/hidden/shown), the clients in sync."""
    name = 'scene'
    minutes = 3
    sets = ()
    marks = ()
    LIMIT = 6000
    SECTORS = {1: '13_sector001', 2: '07_sector001'}   # the warps' sectors: other clusters than the snapshot's Argon Prime and
                                                          # than each other (player 2's scene plays far from player 1)
    SECOND = 1800                # player 2's warp
    RESET = 1500                 # the tree waits again (player 1's plan)

    @staticmethod
    def options(s):
        s.add_argument('--sector', help="one sector macro (without cluster_ and _macro) both players' ships are warped into")

    @staticmethod
    def chain(k, a):
        return [Scene.warp(k, a.sector or Scene.SECTORS[k]), ('after', 'wait', 900)]

    @staticmethod
    def warp(k, sector):
        # the hostile fixture with no ships: only its warp of slot k's ship into that sector (defaults spelled out: a
        # chain step's arguments hold no nil)
        return ('warp', 'op', 'hostile', k, '', 'xenon', 'ship_xen_s_fighter_02_a_macro', 3000, 0, 0, sector)

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        # canonical fixtures in every plan at the same tick: the tree armed (its trigger listens on player 1's object, as
        # a stock world script's does), then made to wait again between the two warps
        kit = [(40, 'god', k) for k in PLAYERS] + [(60, 'place_tree', 1), (Scene.RESET, 'place_tree', 0)]
        return [kit + [(120 + (k - 1) * (Scene.SECOND - 120), 'chain', Scene.LIMIT, Scene.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            row = held(clients[k], 'warp', r'')
            check('warped', bool(row), 'player %d: %s' % (k, row['text'][:120] if row else 'no warp answer'))

    @staticmethod
    def logs_report(check, logs, a):
        rows = [gate_rows(path, ('PLACETREE_', 'MD_FULLSCREEN tick=', 'MISSIONS_PER_PLAYER tick=')) for path in logs]
        players = {}
        for n in PLAYERS:
            scenes = [x for _, x in rows[n - 1] if re.match(r'PLACETREE_SCENE player=0x', x)]
            check('scenes', len(scenes) == 2, 'client %d: %s' % (n, ' / '.join(x[:150] for x in scenes) or 'no scene'))
            players[n] = [re.search(r' player=(\S+)', x).group(1) for x in scenes]
            full = [dict(re.findall(r'(\w+)=(\S+)', x)) for _, x in rows[n - 1] if x.startswith('MD_FULLSCREEN tick=')]
            first, last = (full[0], full[-1]) if full else ({}, {})
            d = {key: int(last.get(key, 0)) - int(first.get(key, 0)) for key in ('seen', 'owned', 'hidden', 'shown')}
            check('owned', d['seen'] == 2 and d['owned'] == 2, 'client %d: full-screen scenes seen +%d, owned +%d' % (n, d['seen'], d['owned']))
            check('shown', d['shown'] == 1 and d['hidden'] == 1, 'client %d: presented +%d (its own player\'s), hidden +%d (the other\'s)' % (n, d['shown'], d['hidden']))
            mpp = [x for _, x in rows[n - 1] if x.startswith('MISSIONS_PER_PLAYER')]
            tree = re.search(r' placetree=(\S+)', mpp[-1]) if mpp else None
            check.note('placetree', 'client %d: placetree=%s (player 1 frames/watched/claims/full)' % (n, tree.group(1) if tree else '-'))
        check('same', players[1] == players[2] and len(set(players[1])) == 2,
              'the scenes\' players: client 1 %s, client 2 %s' % (players[1], players[2]))


class Modes:
    """Each player switches its own travel drive, scan mode, long-range scan, SETA and autopilot by their keys, player 1
    first, then player 2; the other client must show none of it (HUD reading, cockpit tint, mode sounds). SETA asked by
    one player alone changes no speed (lockstep_seta.h: every player must ask)."""
    name = 'modes'
    minutes = 6
    sets = ()
    marks = ('travel_on', 'scan_on', 'lrs_on', 'ap_on')
    TARGETS = {1: Trade.SELL, 2: Trade.BUY}       # the autopilot's course (Guidance's stations)
    LIMIT = 3000
    SECOND = 3300          # player 2's chain starts when player 1's is over
    EVERY = 10             # both clients read their own modes this often (mode_look)
    # (mode, its key step, the activity word its reading must show)
    KEYS = (('travel', ('op', 'travel_key'), 'activity=travel '),
            ('scan', ('op', 'scan_key'), 'activity=scan '),
            ('lrs', ('op', 'input', 'action', 0x131, 0), 'activity=scan_longrange '),
            ('seta', ('op', 'seta_key'), 'activity=seta '))

    @staticmethod
    def options(s):
        s.add_argument('--hold', type=int, default=150, help='ticks each mode stays on')

    @staticmethod
    def chain(k, a):
        steps = [('start', 'op', 'mode_look')]
        for mode, key, word in Modes.KEYS:
            steps += [(mode,) + key, (mode + '_on', 'try', word, 5, 300, 'mode_look')]
            if mode == 'seta':   # asked alone: the session's speed stays 1 (lockstep_seta.h)
                steps.append(('seta_speed', 'op', 'seta_look'))
            steps += [(mode + '_hold', 'wait', a.hold), (mode + '_key2',) + key, (mode + '_off', 'try', 'activity=none ', 5, 300, 'mode_look'),
                      (mode + '_rest', 'wait', 60)]
        steps += [
            # the autopilot by its key (INPUT_ACTION 0xb3, this client's own dispatch) on a plotted course, on and off
            ('plot', 'op', 'guidance_set', Modes.TARGETS[k]),
            ('plotted', 'poll', '^guidance=[A-Z]', 5, 300, 'guidance_look', Modes.TARGETS[k]),
            ('ap', 'op', 'input_local', 'action', 0xb3, 0),
            ('ap_on', 'try', 'autopilot=true ', 5, 300, 'mode_look'),
            ('ap_hold', 'wait', a.hold),
            ('ap_key2', 'op', 'input_local', 'action', 0xb3, 0),
            ('ap_off', 'try', 'autopilot=false ', 5, 300, 'mode_look'),
            ('unplot', 'op', 'guidance_end'),
            ('rest', 'wait', 60),
            ('end', 'op', 'mode_look'),
        ]
        return steps

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        last = int(Modes.minutes * 60 * 30) - 160
        look = [(100, 'every', Modes.EVERY, last, [('mode_look',)])]   # each client's own reading (not compared)
        kit = [(30, 'inv_seed', k, Seta.WARE, 1) for k in PLAYERS]      # X4's SETA device for both players
        return [kit + look + [(60 + (k - 1) * Modes.SECOND, 'chain', Modes.LIMIT, Modes.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def windows(c):
        """(mode, from tick, to tick) for each mode this client's player had on: from its key to the reading that saw it off."""
        out = []
        for mode in [m for m, _, _ in Modes.KEYS] + ['ap']:
            on, off = answers(c, mode), last_answer(c, mode + '_off')
            if on and off:
                out.append((mode, on[0]['tick'], off['tick']))
        return out

    @staticmethod
    def report(check, clients, a):
        def number(text, key):
            value = rig.field(text, key) or ''
            return int(value) if value.isdigit() else 0
        for k in PLAYERS:
            c, other = clients[k], clients[3 - k]
            for mode, _, word in Modes.KEYS:
                for step, want, did in ((mode + '_on', word, '%s on by its key' % mode),
                                        (mode + '_off', 'activity=none ', '%s off again' % mode)):
                    row = held(c, step, want)
                    check(mode, bool(row), 'player %d: %s' % (k, '%s at tick %d on its own HUD' % (did, row['tick']) if row else
                          'not done: %s (read: %s)' % (did, shown(c, step, 150))))
            speed = last_answer(c, 'seta_speed')
            alone = bool(speed) and 'speed=1.0000 ' in speed['text'] and 'engaged=0 ' in speed['text']
            check('seta', alone, 'player %d: asked SETA alone, the session %s' % (k, 'kept speed 1 (waiting for the other)' if alone else
                                                                                  'read %s' % (speed['text'][:90] if speed else 'nothing')))
            for step, want, did in (('ap_on', 'autopilot=true ', 'autopilot on by its key'),
                                    ('ap_off', 'autopilot=false ', 'autopilot off by its key')):
                row = held(c, step, want)
                check('autopilot', bool(row), 'player %d: %s' % (k, '%s at tick %d' % (did, row['tick']) if row else
                      'not done: %s (course: %s; read: %s)' % (did, shown(c, 'plotted', 80), shown(c, step, 150))))
            # The other client while this player's modes were on: its own reading stays off, and its screen gets no
            # cockpit tint or mode sound of this player's (lockstep_md_presentation.h leaves them out there).
            looks = sorted(other['ops'].get('mode_look', []))
            for mode, begin, end in Modes.windows(c):
                seen = [(t, r) for t, ok, r in looks if ok and begin + 5 <= t <= end - 1 and
                        (('activity=none ' not in r) if mode != 'ap' else ('autopilot=true' in r))]
                check('crosstalk', not seen, "player %d's %s (ticks %d..%d): %s" % (
                    k, mode, begin, end, "player %d's own HUD reading stayed off" % (3 - k) if not seen else
                    "player %d's client read %s at tick %d" % (3 - k, seen[0][1][:90], seen[0][0])))
                if mode == 'ap':
                    continue
                before = [r for t, ok, r in looks if ok and t <= begin]
                after = [r for t, ok, r in looks if ok and t >= end]
                if before and after:
                    tint = number(after[0], 'tint_skipped') - number(before[-1], 'tint_skipped')
                    sound = number(after[0], 'sound_skipped') - number(before[-1], 'sound_skipped')
                    if k == 1:   # player 1's modes run md/modes.xml (tint, sounds): on client 1's screen only
                        check('tint', tint > 0, "player 1's %s: client 2 left out %d cockpit tints and %d mode sounds of it" % (mode, tint, sound))
                    else:
                        check.note('tint', "player 2's %s: client 1 left out %d cockpit tints and %d mode sounds" % (mode, tint, sound))


# ---- one player's autopilot, travel and scans beside the other's -------------------------------------------------
class ApXTalk:
    """The 0.25.1 two-PC game of 3 Dec: "if player 1 engages autopilot it breaks it for player 2", "travel mode keeps
    canceling", "the orange UI effect doesn't appear for player 2 when they engage travel mode", "player 2's travel vector
    is warping player 1's", "long range scan sound from player 1 is transmitted to player 2". In each half one player (the
    holder) flies its plotted course on its autopilot the whole time (it starts when the actor's half begins: the actor
    makes the holder's target), while the other (the actor) engages its own
    autopilot and stops it, starts its autopilot on a ship that then leaves the world (X4's "Target is invalid.
    Deactivating autopilot."), uses its travel drive, sends a long-range scan and fights two Xenon fighters. Halves A
    and B start side by side in Argon Prime (player 2 holds in A, player 1 in B; every autopilot flies to a ship with no
    pilot straight ahead, the holder's 120 km away); in C player 1 acts in the Asteroid Belt (the Terran cluster_100) while player 2 holds where B left it,
    in D player 2 acts in cluster_31 while player 1 holds in the Asteroid Belt: far apart, other clusters. Checked: the holder's autopilot and activity do not change at any of the actor's autopilot
    starts and stops (the receipts' slot column, the same on both clients); a client's notices of the other player's
    autopilot are left out on its screen; each client's cockpit tint follows its own player's mode only (player 2's
    travel tinted orange on its own PC, nobody's tint on the other's); the mode sounds of the actor's long-range scan
    start on its own client only (native_gate_sound_watch); the holder's activity and autopilot stay as they were through
    the actor's travel drive, scan and combat (the actor waits for the holder's travel drive before its combat; the
    holder's travel ending within 20 km of its own target is X4's approach, noted, not a fail)."""
    name = 'apxtalk'
    minutes = 10
    marks = ('A_travel_tint', 'B_travel_tint', 'C_travel_tint', 'D_travel_tint', 'C_combat_look', 'D_combat_look')
    WATCH = ('ui_modes_scan_long_on', 'ui_modes_scan_long_off', 'ui_modes_travel_on', 'ui_modes_travel_off', 'ui_modes_scan_on',
             'ui_modes_scan_off')
    sets = ("native_gate_sound_watch={%s}" % ','.join("'%s'" % s for s in WATCH),)
    LIMIT = 18000
    EVERY = 10                 # both clients read their own modes this often (mode_look)
    NAME = 'APX%s %d'          # the actor's autopilot target that then leaves the world (half, player)
    # the holder's autopilot, ticks: each actor's half (about 3,000 ticks, its start waits 450) fits inside its holder's
    HOLD = {'A': 3600, 'B': 3900, 'C': 4000, 'D': 4100}
    APART = 300                # ticks the actor waits after the holder's travel drive started, before its own fight
    HALVES = (('A', 1, 2), ('B', 2, 1), ('C', 1, 2), ('D', 2, 1))     # (half, actor, holder)
    # Every autopilot flies to a fixture ship with no pilot (it stays put) straight ahead: no course to a place (GetZoneAt
    # made temporary zones, and the runtime IDs parted in the second live run, tick 9375, with the courses to places of
    # this test). The holder's is far, so its travel drive runs through the actor's combat and autopilot changes; it lies
    # to the holder's right, not ahead: in half A the players start 1 km apart facing each other, and player 2's course
    # straight ahead ran into player 1's ship (run 20261203-184440: 8..13 m apart from tick 440 to 1023, its own travel
    # drive stopped at 551 by its ship's StopTravelMode, X4's answer to its own ship's contact, and back once player 1 left).
    HOLDER_METRES = 160000
    HOLDER_NAME = 'HOLD%s %d'  # the holder's target (half, holder), made by the actor
    MEET = 9000                # ticks a holder waits for its target (its actor's half to begin)
    ACTOR_METRES = 30000
    MACRO = 'ship_ter_m_corvette_01_a_macro'
    WARPS = {'C': '100_sector001', 'D': '31_sector001'}               # the actor's own sector in the far halves
    MODES = {'travel': 'activity=travel ', 'scan_longrange': 'activity=scan_longrange ', 'scan': 'activity=scan '}
    # X4's autopilot ends its travel drive about 10 km before its target (the drive's approach, autopilot still on): live run
    # 20261203-144919 half B (10.5 km) and D (10.2 km). A holder's travel ending this near is its own course, not another's,
    # unless another player's ship lost its shield then (run 20261203-162448: player 2 hit at 10509, player 1's travel
    # ended at 10510 12.9 km before its target).
    APPROACH = 15000
    ARRIVAL = 3000             # its autopilot ends at its target (run 20261203-162448: player 2 at 7996)
    SHIELD_TICKS = 5

    @staticmethod
    def options(s):
        s.add_argument('--metres', type=int, default=20000, help="how far ahead of the actor's ship its target that leaves appears")
        s.add_argument('--halves', default='ABCD', help="which halves run, in order (A, B: side by side; C, D: other clusters)")

    @staticmethod
    def target(p, k, name, metres):
        """A ship with no pilot METRES straight ahead of slot k's ship (MD Friendly), then this player's autopilot to it."""
        return [
            (p + 'fixture', 'op', 'friendly', k, name, 'terran', ApXTalk.MACRO, metres, 0, 1, 100, 1),
            (p + 'fixture_wait', 'wait', 60),
            (p + 'ap', 'op', 'ap_named', name, 'terran'),
            (p + 'ap_on', 'try', 'autopilot=true ', 5, 300, 'mode_look'),
        ]

    @staticmethod
    def holder(k, half):
        # The holder's course starts with its actor's half: the actor makes the holder's target (its first steps), the
        # holder's autopilot flies to it as soon as it exists. The two chains drift apart (an actor's half is ~1,500 ticks
        # shorter than a holder's): with its own target, player 1's course in half D of run 20261203-173747 started at
        # 2524 and its travel drive ended at 3919 (its approach), before player 2's half began (combat at 6046).
        p = half + '_h_'
        return [
            (p + 'where', 'op', 'place'),
            (p + 'meet', 'try', '^found', 5, ApXTalk.MEET, 'named_look', ApXTalk.HOLDER_NAME % (half, k), 'terran'),
            # its runtime ID is shared some ticks after it appears: an autopilot start one tick after it was refused as
            # unmapped (run 20261203-184440, half C, tick 7348)
            (p + 'meet_wait', 'wait', 30),
            (p + 'ap', 'op', 'ap_named', ApXTalk.HOLDER_NAME % (half, k), 'terran'),
            (p + 'ap_on', 'try', 'autopilot=true ', 5, 300, 'mode_look'),
            (p + 'hold', 'wait', ApXTalk.HOLD[half]),
            (p + 'still', 'op', 'mode_look'),
            (p + 'ap_key2', 'op', 'input_local', 'action', 0xb3, 0),
            (p + 'ap_off', 'try', 'autopilot=false ', 5, 300, 'mode_look'),
            (p + 'rest', 'wait', 60),
        ]

    @staticmethod
    def actor(k, half, a):
        p, name = half + '_', ApXTalk.NAME % (half, k)
        warp = [
            # far apart: this player's ship is put in another cluster first (the hostile fixture's WARP, no ships)
            (p + 'warp', 'op', 'hostile', k, '', 'xenon', 'ship_xen_s_fighter_02_a_macro', 3000, 0, 0, ApXTalk.WARPS[half], 50),
            (p + 'warp_wait', 'wait', 150),
        ] if half in ApXTalk.WARPS else []
        holder = 3 - k
        travel = '^slots=1/[^/]*/1/' if holder == 1 else '^slots=[^,]*,1/[^/]*/1/'   # Lua pattern: the holder's travel and autopilot
        return warp + [
            # the holder's target, far to the right of the holder's ship (FLOOR 0: none): its course starts now
            (p + 'hold_fixture', 'op', 'friendly', holder, ApXTalk.HOLDER_NAME % (half, holder), 'terran', ApXTalk.MACRO,
             0, 0, 1, 100, 1, 0, ApXTalk.HOLDER_METRES),
            (p + 'wait', 'wait', 150),
            # the holder's travel drive runs (its autopilot under way; the receipts' slot column, the same on both clients)
            (p + 'holder_travel', 'try', travel, 5, 1800, 'slot_look'),
            # the holder some km off before the fight starts (its travel drive up to speed)
            (p + 'apart_wait', 'wait', ApXTalk.APART),
            (p + 'where', 'op', 'place'),
            # in combat first, while the holder's travel drive runs: two Xenon fighters 3 km ahead attack this player (its
            # hull no lower than 50 %) for 20 s ("combat tag of player 1 affects player 2 as well")
            (p + 'combat', 'op', 'hostile', k, 'HX%s %d' % (half, k), 'xenon', 'ship_xen_s_fighter_02_a_macro', 3000, 2, 0, '', 50),
            (p + 'combat_hold', 'wait', 600),
            (p + 'combat_look', 'op', 'mode_look'),
            (p + 'combat_end1', 'op', 'destroy_named', 'HX%s %d 1' % (half, k), 'xenon'),
            (p + 'combat_end2', 'op', 'destroy_named', 'HX%s %d 2' % (half, k), 'xenon'),
            (p + 'combat_rest', 'wait', 90),
        ] + ApXTalk.target(p, k, 'APON%s %d' % (half, k), ApXTalk.ACTOR_METRES) + [
            # its own autopilot on, then off by its key
            (p + 'ap_hold', 'wait', 240),
            (p + 'ap_key2', 'op', 'input_local', 'action', 0xb3, 0),
            (p + 'ap_off', 'try', 'autopilot=false ', 5, 300, 'mode_look'),
            (p + 'ap_rest', 'wait', 60),
            # its autopilot to a ship that then leaves the world: move.autopilot's "Target is invalid" (its notice)
            (p + 'bad_fixture', 'op', 'friendly', k, name, 'terran', ApXTalk.MACRO, a.metres, 0, 1, 100, 1),
            (p + 'bad_fixture_wait', 'wait', 60),
            (p + 'bad', 'op', 'ap_named', name, 'terran'),
            (p + 'bad_on', 'try', 'autopilot=true ', 5, 150, 'mode_look'),
            (p + 'bad_fly', 'wait', 150),
            (p + 'kill', 'op', 'destroy_named', name, 'terran'),
            (p + 'bad_end', 'try', 'autopilot=false ', 5, 600, 'mode_look'),
            (p + 'bad_rest', 'wait', 90),
            # its travel drive by its key: its own cockpit tinted, the other's not
            (p + 'travel', 'op', 'travel_key'),
            (p + 'travel_on', 'try', 'activity=travel ', 5, 300, 'mode_look'),
            (p + 'travel_hold', 'wait', 240),
            (p + 'travel_tint', 'op', 'mode_look'),
            (p + 'travel_key2', 'op', 'travel_key'),
            (p + 'travel_off', 'try', 'activity=none ', 5, 300, 'mode_look'),
            (p + 'travel_rest', 'wait', 60),
            # a long-range scan: the mode, a full charge (2.1 s of the secondary trigger), the send, the mode off
            (p + 'lrs', 'op', 'input', 'action', 0x131, 0),
            (p + 'lrs_on', 'try', 'activity=scan_longrange ', 5, 300, 'mode_look'),
            (p + 'charge', 'op', 'missile', 1),
            (p + 'charge_wait', 'wait', 66),
            (p + 'send', 'op', 'missile', 0),
            (p + 'lrs_wait', 'wait', 150),
            (p + 'lrs_key2', 'op', 'input', 'action', 0x131, 0),
            (p + 'lrs_off', 'try', 'activity=none ', 5, 300, 'mode_look'),
            (p + 'end', 'wait', 60),
        ]

    @staticmethod
    def chain(k, a):
        # client 1: actor, holder, actor, holder; client 2: holder, actor, holder, actor (ApXTalk.HALVES)
        steps = []
        for half, actor, holder in ApXTalk.HALVES:
            if half in getattr(a, 'halves', 'ABCD'):
                steps += ApXTalk.actor(k, half, a) if k == actor else ApXTalk.holder(k, half)
        return steps

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        last = int(ApXTalk.minutes * 60 * 30) - 160
        look = [(100, 'every', ApXTalk.EVERY, last, [('mode_look',)])]   # each client's own reading (not compared)
        return [look + [(60, 'chain', ApXTalk.LIMIT, ApXTalk.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def slots(c):
        """[(tick, [(activity, autopilot) per slot])] from the receipt's slot column as it changed (UI_REPLAY_SLOTS)."""
        out = []
        for tick, text in c.get('slot_rows', []):
            row = []
            for part in text.split(','):
                f = part.split('/')
                row.append((f[0], f[2] if len(f) > 2 else '?'))
            out.append((tick, row))
        return out

    @staticmethod
    def distance(c, name, tick):
        """Metres from fixture NAME to the ship it was made near (MD's FRIENDLY_WATCH, about every second) at tick, or None."""
        clock = c.get('clock') or []
        if not clock:
            return None
        when = min(clock, key=lambda x: abs(x[1] - tick))
        if abs(when[1] - tick) > 60:
            return None
        best = None
        for row in c.get('friendly', []):
            m = re.search(r'FRIENDLY_WATCH name=(.+?) time=([\d.]+) .*?distance=(\d+)', row)
            if m and m.group(1) == name:
                d = abs(float(m.group(2)) - (when[0] + (tick - when[1]) / 30.0))
                if best is None or d < best[0]:
                    best = (d, int(m.group(3)))
        return best[1] if best and best[0] <= 5 else None

    @staticmethod
    def approach(h, half, holder, was, now, tick):
        """The holder's own course: its travel ending near its target, its autopilot on (the approach), or its autopilot
        ending at its target (the arrival): the target's distance (metres), else None."""
        if not (was and now):
            return None
        travel_end = was[0] == '1' and now[0] == '0' and now[1] == '1'
        arrival = was[1] == '1' and now[1] == '0' and now[0] == '0'
        if not (travel_end or arrival):
            return None
        if any(k != holder and abs(t - tick) <= ApXTalk.SHIELD_TICKS for t, k in h.get('shield_down', [])):
            return None
        d = ApXTalk.distance(h, ApXTalk.HOLDER_NAME % (half, holder), tick)
        return d if d is not None and d < (ApXTalk.APPROACH if travel_end else ApXTalk.ARRIVAL) else None

    @staticmethod
    def changes(rows, k, lo, hi, start):
        """[(tick, before, after)]: slot k's (activity, autopilot) as it changed in lo..hi, from START."""
        out, now = [], start
        for t, row in rows:
            if lo <= t <= hi and len(row) >= k and row[k - 1] != now:
                out.append((t, now, row[k - 1]))
            if t <= hi and len(row) >= k:
                now = row[k - 1]
        return out

    @staticmethod
    def state_at(rows, tick, k):
        """Slot k's (activity, autopilot) after the last change at or before tick."""
        now = None
        for t, row in rows:
            if t > tick:
                break
            if len(row) >= k:
                now = row[k - 1]
        return now

    @staticmethod
    def report(check, clients, a):
        def number(text, key):
            value = rig.field(text, key) or ''
            return int(value) if value.isdigit() else 0
        rows = ApXTalk.slots(clients[1]) or ApXTalk.slots(clients[2])
        check.note('slots', '%d changes of the slot column (%s)' % (len(rows), 'client 1' if ApXTalk.slots(clients[1]) else 'client 2'))
        for half, actor, holder in [x for x in ApXTalk.HALVES if x[0] in getattr(a, 'halves', 'ABCD')]:
            c, h = clients[actor], clients[holder]
            p = half + '_'
            for step, want, did in ((p + 'ap_on', 'autopilot=true ', 'its autopilot on by its key'),
                                    (p + 'ap_off', 'autopilot=false ', 'its autopilot off by its key'),
                                    (p + 'travel_on', 'activity=travel ', 'its travel drive on'),
                                    (p + 'lrs_on', 'activity=scan_longrange ', 'its long-range scan mode on')):
                row = held(c, step, want)
                check('actor', bool(row), 'half %s, player %d: %s' % (half, actor, '%s at tick %d' % (did, row['tick']) if row else
                      'not done: %s (read: %s)' % (did, shown(c, step, 150))))
            if half in ApXTalk.WARPS:   # far apart: the two players' sectors differ
                there, here = shown(c, p + 'where', 200), shown(h, half + '_h_where', 200)
                apart = rig.field(there, 'sector') not in (None, rig.field(here, 'sector'))
                check('apart', apart, 'half %s: player %d in %s, player %d in %s' % (half, actor, rig.field(there, 'sector'), holder,
                                                                                    rig.field(here, 'sector')))
            on = held(h, half + '_h_ap_on', 'autopilot=true ')
            check('holder', bool(on), 'half %s, player %d: %s' % (half, holder, 'its autopilot on at tick %d' % on['tick'] if on else
                  'its autopilot never came on (%s)' % shown(h, half + '_h_ap_on', 150)))
            # 1. the holder's autopilot and activity at every autopilot start and stop of the actor's (the slot column)
            events = []
            for i in range(1, len(rows)):
                before, after = rows[i - 1][1], rows[i][1]
                if len(before) >= actor and len(after) >= actor and before[actor - 1][1] != after[actor - 1][1]:
                    events.append((rows[i][0], after[actor - 1][1]))
            start = on['tick'] if on else None
            still = last_answer(h, half + '_h_ap_key2')
            end = still['tick'] if still else None
            inside = [(t, v) for t, v in events if start is not None and end is not None and start < t < end]
            check('events', len(inside) >= 2, "half %s: player %d's autopilot changed %d times while player %d's flew (%s)" % (
                half, actor, len(inside), holder, ', '.join('%d:%s' % e for e in inside) or 'none'))
            for t, value in inside:
                was, now = ApXTalk.state_at(rows, t - 1, holder), ApXTalk.state_at(rows, t + 20, holder)
                said = "half %s: player %d's autopilot %s at tick %d; player %d's activity/autopilot %s -> %s" % (
                    half, actor, 'on' if value == '1' else 'off', t, holder, '/'.join(was or ('?', '?')), '/'.join(now or ('?', '?')))
                moved = ApXTalk.changes(rows, holder, t - 1, t + 20, was)
                near = ApXTalk.approach(h, half, holder, was, now, moved[0][0]) if was != now and moved else None
                if near is not None:
                    check.note('crosstalk', '%s: its own course (tick %d, its target %d m away)' % (said, moved[0][0], near))
                else:
                    check('crosstalk', was == now, said)
            if start is not None and end is not None:
                fell = [(t, row[holder - 1]) for t, row in rows if start < t < end and len(row) >= holder and row[holder - 1][1] != '1']
                check.note('held', "half %s: player %d's autopilot %s" % (half, holder, 'on all the time (ticks %d..%d)' % (start, end) if not fell else
                           'off at tick %d (activity %s): its own course ended, or another cause' % (fell[0][0], fell[0][1][0])))
            # 2. the autopilot's own notice (Target is invalid): shown to the actor, left out on the holder's screen
            bad, gone = answers(c, p + 'bad'), last_answer(c, p + 'bad_end')
            note = [x for x in c.get('ap_speech', []) if bad and x[0] >= bad[0]['tick'] and ('10002:925' in x[1] or '10002:924' in x[1])]
            looks = sorted(h['ops'].get('mode_look', []))
            if bad and gone:
                before = [r for t, ok, r in looks if ok and t <= bad[0]['tick']]
                after = [r for t, ok, r in looks if ok and t >= gone['tick'] + 30]
                skipped = number(after[0], 'note_skipped') - number(before[-1], 'note_skipped') if before and after else None
                own = sorted(c['ops'].get('mode_look', []))
                own_before = [r for t, ok, r in own if ok and t <= bad[0]['tick']]
                own_after = [r for t, ok, r in own if ok and t >= gone['tick'] + 30]
                own_skipped = number(own_after[0], 'note_skipped') - number(own_before[-1], 'note_skipped') if own_before and own_after else None
                if note:
                    check('notice', bool(skipped) and skipped > 0 and own_skipped == 0,
                          "half %s: player %d's autopilot notice (%s at tick %d): client %d left out %s notifications, client %d %s" % (
                              half, actor, note[0][1], note[0][0], holder, skipped, actor, own_skipped))
                else:
                    check.note('notice', "half %s: player %d's autopilot gave no 'Target is invalid' line after its target left (client %d left out %s notifications)" % (
                        half, actor, holder, skipped))
            # 3. the cockpit tint: each client's own mode only
            for k in PLAYERS:
                own = sorted(clients[k]['ops'].get('mode_look', []))
                wrong = []
                for t, ok, r in own:
                    if not ok or 'tint=' not in r or rig.field(r, 'tint') == '-':
                        continue
                    mode = rig.field(r, 'activity') in ApXTalk.MODES
                    tinted = rig.field(r, 'tint') == '1'
                    recent = [x for x in own if x[1] and t - 45 <= x[0] < t and (rig.field(x[2], 'activity') in ApXTalk.MODES) != mode]
                    if tinted and not mode and not recent:
                        wrong.append((t, r))
                if half == 'A':   # once per run
                    check('tint_other', not wrong, "client %d's cockpit: %s" % (k, 'tinted only while its own player had a mode on' if not wrong else
                          'tinted with no own mode at tick %d (%s)' % (wrong[0][0], wrong[0][1][:150])))
            tint = held(c, p + 'travel_tint', r'tint=1 rgb=0\.70\d/0\.3[78]\d/0\.0')
            check('tint_own', bool(tint), "half %s: player %d's travel drive: %s" % (half, actor, 'its own cockpit orange at tick %d' % tint['tick'] if tint else
                  'not tinted orange (%s)' % shown(c, p + 'travel_tint', 200)))
            other = [r for t, ok, r in looks if ok and held(c, p + 'travel_on', 'activity=travel ') and
                     held(c, p + 'travel_on', 'activity=travel ')['tick'] + 30 <= t <= (last_answer(c, p + 'travel_key2') or {'tick': 0})['tick']]
            check.note('tint', "half %s: client %d during player %d's travel: %s" % (half, holder, actor, ', '.join(sorted(set(
                'activity=%s tint=%s' % (rig.field(r, 'activity'), rig.field(r, 'tint')) for r in other))) or 'no reading'))
            # 4b. the actor's travel drive and long-range scan: the holder's activity and autopilot as they were ("player 2's
            # travel vector is warping player 1's": nothing of the actor's drive reaches the holder's slot)
            for what, on_step, want, off_step in (('travel drive', 'travel_on', 'activity=travel ', 'travel_off'),
                                                  ('long-range scan', 'lrs_on', 'activity=scan_longrange ', 'lrs_off')):
                began, ended = held(c, p + on_step, want), last_answer(c, p + off_step)
                if not (began and ended):
                    continue
                lo, hi = began['tick'] - 30, ended['tick'] + 30
                moved = [(t, now) for t, was, now in ApXTalk.changes(rows, holder, lo, hi, ApXTalk.state_at(rows, lo, holder))
                         if ApXTalk.approach(h, half, holder, was, now, t) is None]
                check('quiet', not moved, "half %s: player %d's %s (ticks %d..%d): player %d's activity/autopilot %s" % (
                    half, actor, what, lo, hi, holder, 'unchanged' if not moved else 'changed at tick %d to %s' % (moved[0][0], '/'.join(moved[0][1]))))
            # 5. the actor in combat: the holder's activity and autopilot as they were (the slot column)
            fight, calm = last_answer(c, p + 'combat'), last_answer(c, p + 'combat_end1')
            if fight and calm:
                at = ApXTalk.state_at(rows, fight['tick'], holder)
                check('combat_travel', bool(at) and at[0] == '1', "half %s: player %d's travel drive at player %d's combat start (tick %d): %s" % (
                    half, holder, actor, fight['tick'], 'on' if at and at[0] == '1' else 'off (%s): no proof' % '/'.join(at or ('?', '?'))))
                moved = []
                for t, was, now in ApXTalk.changes(rows, holder, fight['tick'], calm['tick'] + 30, at):
                    near = ApXTalk.approach(h, half, holder, was, now, t)
                    if near is None:
                        moved.append((t, now))
                    else:
                        check.note('combat', "half %s: player %d's activity/autopilot %s at tick %d near its target (%d m): its own course" % (
                            half, holder, '/'.join(now), t, near))
                check('combat', not moved, "half %s: player %d in combat (ticks %d..%d): player %d's activity/autopilot %s" % (
                    half, actor, fight['tick'], calm['tick'], holder, 'unchanged' if not moved else
                    'changed at tick %d to %s (the combat of player %d)' % (moved[0][0], '/'.join(moved[0][1]), actor)))
            # 4. the actor's long-range scan: its mode sounds start on its own client only
            lrs, off = held(c, p + 'lrs_on', 'scan_longrange'), last_answer(c, p + 'lrs_off')
            if lrs and off:
                lo, hi = lrs['tick'] - 30, off['tick'] + 60
                heard = [(t, s) for t, s in h.get('sounds', []) if lo <= t <= hi]
                own_heard = [(t, s) for t, s in c.get('sounds', []) if lo <= t <= hi]
                leaked = [x for x in heard if x[1] in ApXTalk.WATCH and 'scan_long' in x[1]]
                check('lrs_sound', not leaked, "half %s: player %d's long-range scan (ticks %d..%d): client %d started %s; client %d %s" % (
                    half, actor, lo, hi, holder, ', '.join('%s@%d' % (s, t) for t, s in heard) or 'no watched sound',
                    actor, ', '.join('%s@%d' % (s, t) for t, s in own_heard) or 'none'))
                new = [x for x in h.get('new_sounds', []) if lo <= x[0] <= hi]
                check.note('lrs_new', "half %s: sounds client %d played for the first time during player %d's scan: %s" % (
                    half, holder, actor, ', '.join('%s@%d' % (s, t) for t, s in new) or 'none'))
        # a bump of a player 2..N's ship disrupted player 1's travel (run 20261203-162448, 7999): PlayerController slot 22
        # in the touching player's own scope now (lockstep_pilot_slots.h pslot_vf22)
        if clients[1].get('contact'):
            check.note('contact', "contacts of player 2's ship answered in its own scope: %d (X4's call as it was: %d)" % clients[1]['contact'])
        stops = sorted({r for r in clients[1].get('act', ()) if r.count(':') >= 4 and r.split(':')[1] == 's' and r.split(':')[2] == '21'},
                       key=lambda r: int(r.split(':')[0]))
        if stops:      # X4's travel stops outside the replay on client 1, its callers (image RVAs): a diagnostic gate's act= rows
            check.note('stops', "client 1, X4's own travel stops outside the replay: %s" % '; '.join(stops[-12:]))


# ---- another player's ship in the menus ---------------------------------------------------------------------------
class OtherShipMenus:
    """Manual test of 0.24.0: "shouldn't be able to add another player's ship to a squad". Each player opens the map,
    right-clicks the other player's ship (the interact menu on it), then a fleet ship with the own and the other player's
    ship selected, then its own fleet ship alone. On the other player's ship and with it selected the entries that would
    change it ("Assign", its orders, rename, crew, trade, transfer) are greyed out with "This is another player's ship.",
    Info and guidance stay open; the own fleet ship's entries stay as they are. The greyed "Assign" entry's own handler is
    run anyway (as a click on it would): the other player's ship never gets a commander (the replay refuses it)."""
    name = 'other_ship_menus'
    minutes = 4
    marks = ('greyed', 'selected', 'own')
    LEADERS = Wing.LEADERS
    sets = ("native_gate_ui_replay_fleet={'%s','%s'}" % (Wing.LEADERS[1], Wing.LEADERS[2]), 'native_gate_battle_engage=false')
    LIMIT = 4000
    CHANGES = ('main_assignments', 'selected_assignments', 'main_orders', 'order/', 'trade/', 'interaction/rename', 'interaction/teleport',
               'interaction/crewtransfer')
    LOOKS = ('/info:', '/guidance:')

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        other, leader = 3 - k, OtherShipMenus.LEADERS[k]
        return [
            ('before', 'wait', 300),
            ('look_start', 'op', 'ship_look', other),
            ('map', 'op', 'menu_open', 'MapMenu'),
            ('map_up', 'poll', '^shown=true', 5, 300, 'menu_look', 'MapMenu'),
            ('on_other', 'op', 'interact_on', other),                            # the map's right click on the other player's ship
            ('rows_other', 'poll', '^rows=[1-9]', 5, 300, 'interact_rows'),
            ('click_assign', 'op', 'interact_click', 'assign'),                  # the greyed "Assign" run anyway
            ('close_other', 'op', 'menu_close', 'InteractMenu'),
            ('on_selected', 'op', 'interact_on', leader, [k, other]),             # a fleet ship, the other player's ship selected
            ('rows_selected', 'poll', '^rows=[1-9]', 5, 300, 'interact_rows'),
            ('close_selected', 'op', 'menu_close', 'InteractMenu'),
            ('on_own', 'op', 'interact_on', leader),                             # the own fleet ship alone
            ('rows_own', 'poll', '^rows=[1-9]', 5, 300, 'interact_rows'),
            ('close_own', 'op', 'menu_close', 'InteractMenu'),
            ('commander', 'try', 'commander=[1-9]', 10, 600, 'ship_look', other),  # must give up
            ('look_end', 'op', 'ship_look', other),
            ('map_close', 'op', 'menu_close', 'MapMenu'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', OtherShipMenus.LIMIT, OtherShipMenus.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def verdicts(text):
        """[(section/type, grey|off|open), ...] of an interact_rows answer."""
        parts = (text or '').split(' ', 2)
        return [tuple(p.rsplit(':', 1)) for p in parts[2].split(',') if ':' in p] if len(parts) == 3 else []

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c, other = clients[k], 3 - k
            for step, mark, want in (('rows_other', 'greyed', "on the other player's ship"), ('rows_selected', 'selected', 'with it selected')):
                row = held(c, step, r'^rows=[1-9]')
                greyed = int(rig.field(row['text'], 'greyed') or 0) if row else 0
                left = [entry for entry, v in OtherShipMenus.verdicts(row['text'] if row else '') if v != 'grey' and any(entry.startswith(x) for x in OtherShipMenus.CHANGES)]
                check(mark, bool(row) and greyed > 0 and not left, "player %d, the interact menu %s: %s" % (
                    k, want, ('%d entries greyed out, %s' % (greyed, row['text'][:220])) if row and not left else
                    ('still open: %s' % ','.join(left)) if left else shown(c, step)))
            row = held(c, 'rows_other', r'^rows=')
            looks = [(entry, v) for entry, v in OtherShipMenus.verdicts(row['text'] if row else '') if any(x in entry + ':' for x in OtherShipMenus.LOOKS)]
            check('looks', bool(row) and all(v != 'grey' for _, v in looks),
                  "player %d: Info and guidance on the other player's ship stay open (%s)" % (k, ','.join('%s:%s' % x for x in looks) or 'none listed'))
            row = held(c, 'rows_own', r'^rows=[1-9]')
            check('own', bool(row) and rig.field(row['text'], 'greyed') == '0', "player %d's own fleet ship: %s" % (k, row['text'][:200] if row else shown(c, 'rows_own')))
            tried = answers(c, 'commander')
            never = bool(tried) and not any(r['ok'] and re.search('commander=[1-9]', r['text']) for r in tried) and tried[-1]['text'] == 'gave_up'
            check('unchanged', never, "player %d: the greyed Assign run anyway (%s) left player %d's ship without a commander (%s)" % (
                k, shown(c, 'click_assign'), other, shown(c, 'look_end')))


class Highway:
    """Each player rides a superhighway by hand (put 5 km in front of its entrance, throttle up, nothing else): player 1
    the Venus/Moon system's (cluster_104) sector 1 entrance, player 2 its sector 2 entrance (the other direction, its own
    tube: native_gate_highway_players). The user's 0.24 test (1 Dec, as player 2): 'riding the highway looks choppy'. The
    own view is the own-ship predictor's drawn ship, which the camera follows; at highway speed its jump test reset it on
    every tick it could check (resets jump:1128), and each reset drew a step without motion. Read on each client: the
    predictor's own-slot jump resets and stale samples during the ride, and the drawn own ship's step per presented frame
    (OWN_PREDICT_STATUS frame_steps=n/still/mean m/max m: still = a frame whose drawn ship did not move while the ship was
    faster than 800 m/s)."""
    name = 'highway'
    minutes = 4
    sets = ()
    marks = (('p_in', 'inside', None), ('p_out', 'out', None))
    # The Terran Cadet session (--session: the release's host-x4ep1_gamestart_terran1-2p-coop session.json and its
    # session-save.xml.gz as --snapshot; both players start in Mars). Saved IDs in that save: cluster_104's superhighway
    # entrances, sector001 [0x199d] and sector002 [0x1984].
    ENTRY = {1: '000000000000199d', 2: '0000000000001984'}
    SECTOR = {1: 'cluster_104_sector001', 2: 'cluster_104_sector002'}
    LIMIT = 6000

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        entry, sector = Highway.ENTRY[k], Highway.SECTOR[k]
        return [
            ('to_entry', 'op', 'goto_obj', entry, [0, 0, -5000]),    # 5 km in front of it, looking at it
            ('before', 'poll', '^sector=' + sector, 5, 300, 'place'),
            ('hold', 'wait', 60),
            ('thrust_on', 'op', 'input', 'state', ACCELERATE, 1),     # a person's throttle, nothing else
            ('inside', 'try', 'highway=superhighway', 5, 1800, 'place'),
            ('thrust_off', 'op', 'input', 'state', ACCELERATE, 0),
            ('ride', 'wait', 150),
            ('riding', 'op', 'place'),
            ('out', 'try', 'highway=nil', 15, 2400, 'place'),
            ('after', 'op', 'place'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', Highway.LIMIT, Highway.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            before, inside, out = last_answer(c, 'before'), last_answer(c, 'inside', None), last_answer(c, 'out')
            check('placed', bool(before), 'player %d: in front of its entrance: %s' % (k, before['text'][:120] if before else shown(c, 'before')))
            check('inside', bool(inside) and 'highway=superhighway' in inside['text'], 'player %d: in the highway: %s' % (
                k, 'at tick %d (%s)' % (inside['tick'], inside['text'][:110]) if inside else 'not (%s)' % shown(c, 'riding')))
            check('out', bool(out), 'player %d: out at the far end: %s' % (k, 'at tick %d' % out['tick'] if out else 'not (%s)' % shown(c, 'after')))

    @staticmethod
    def logs_report(check, logs, a):
        for k, path in zip(PLAYERS, logs):
            status = [x for x in rig.read_lines(Path(path)) if 'OWN_PREDICT_STATUS' in x]
            first, last = (status[0], status[-1]) if status else ('', '')
            def own(line, key):
                part = re.search(r' s%d: own=1(.*?)(?= s\d+: |$)' % k, line)
                m = re.search(r' %s=(\S+)' % key, part.group(1)) if part else None
                return m.group(1) if m else None
            jump = re.search(r'jump:(\d+)', own(last, 'resets') or '') if last else None
            steps = own(last, 'frame_steps')
            check.note('own_view', 'client %d: own slot jump resets %s, stale samples %s, frame steps n/still/mean/max %s' % (
                k, jump.group(1) if jump else '-', own(last, 'stale') or '-', steps or '-'))
            if steps:
                n, still = (int(x) for x in steps.split('/')[:2])
                check('smooth', n > 0 and still * 50 <= n, 'client %d: frames whose drawn own ship stood still at speed: %d of %d '
                      '(at most 2%%)' % (k, still, n))
            if jump:
                check('no_reset', int(jump.group(1)) <= 10, 'client %d: own-ship jump resets %s (the bug: one every second tick '
                      'in the highway)' % (k, jump.group(1)))


class NearTurn:
    """Each player turns its ship near a large one (the user's 0.24 test, 1 Dec: the HUD's square boxes move at 30 fps, and
    'close to another ship, when I turn my ship, the ship appears to stutter'): put 1.5 km (player 1) and 2.5 km (player 2)
    off Mars' Terran trade station, at rest, then yaw left and right and pitch by the stick (held, re-sent every 2 ticks as
    a person's stick), four times. Read on each client: HUD_BOXES (move_mean/max: how far the step's box placement was off
    the drawn ship in each frame, i.e. what the boxes showed before; jitter: the biggest box's change of its screen motion
    from frame to frame, the nearby ship's stutter against the turning camera) and the own view's turn jerk
    (OWN_PREDICT_STATUS frame_turn_jerk=n/rms/max mrad). For the before/after, run it again with
    --set native_gate_hud_boxes=false (the boxes then stay X4's, once a step; jitter is read only with the module on)."""
    name = 'nearturn'
    minutes = 4
    sets = ()
    marks = (('p_near', 'near', None),)
    # The Terran Cadet session (as Highway): Mars' Terran trade station [0x233f3] in cluster_101_sector001.
    STATION = '00000000000233f3'
    OFF = {1: 1500, 2: 2500}
    LIMIT = 5000

    @staticmethod
    def options(s):
        pass

    @staticmethod
    def chain(k, a):
        return [('to_station', 'op', 'goto_obj', NearTurn.STATION, NearTurn.OFF[k]),
                ('near', 'poll', '^sector=cluster_101_sector001', 5, 300, 'place'),
                ('turning', 'wait', NearTurn.END - 600),
                ('after', 'op', 'place')]

    START, END = 600, 2800

    @staticmethod
    def turns():
        """The stick, as plan entries (held: re-sent every 2 ticks), from START: yaw 0.6 left and right, pitch 0.5 down and up,
        90 ticks each with 45 at rest after, four rounds."""
        plan, t = [], NearTurn.START
        for _ in range(4):
            for axis, value in ((1, 0.6), (1, -0.6), (2, 0.5), (2, -0.5)):
                plan += [(t, 'every', 2, t + 90, [['input', 'range', axis, value]]), (t + 92, 'input', 'range', axis, 0.0)]
                t += 135
        return plan

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', NearTurn.LIMIT, NearTurn.chain(k, a))] + NearTurn.turns() for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            near = last_answer(clients[k], 'near')
            check('placed', bool(near), 'player %d: near the station: %s' % (k, near['text'][:120] if near else shown(clients[k], 'near')))

    @staticmethod
    def logs_report(check, logs, a):
        for k, path in zip(PLAYERS, logs):
            lines = rig.read_lines(Path(path))
            boxes = [x for x in lines if 'HUD_BOXES ' in x and 'HUD_BOXES_' not in x]
            status = [x for x in lines if 'OWN_PREDICT_STATUS' in x]
            last = boxes[-1] if boxes else ''
            def field(line, key):
                m = re.search(r' %s=(\S+)' % key, line)
                return m.group(1) if m else None
            part = re.search(r' s%d: own=1(.*?)(?= s\d+: |$)' % k, status[-1]) if status else None
            jerk = re.search(r' frame_turn_jerk=(\S+)', part.group(1)) if part else None
            check.note('boxes', 'client %d: calls %s, moved %s, move mean/max %s/%s, nearby jitter n/rms/max %s, own turn jerk n/rms/max mrad %s, off=%s why=%s' % (
                k, field(last, 'calls'), field(last, 'moved'), field(last, 'move_mean'), field(last, 'move_max'), field(last, 'jitter'),
                jerk.group(1) if jerk else '-', field(last, 'off'), field(last, 'why')))
            if boxes:
                check('boxes_on', field(last, 'off') == '0' and int(field(last, 'calls') or 0) > 0,
                      'client %d: the boxes were placed in every drawn frame (calls %s, off=%s)' % (k, field(last, 'calls'), field(last, 'off')))


class NearCap(NearTurn):
    """Both players turn inside a moving capital's sphere of influence (the user's 0.24 test, 1 Dec, as player 2: 'inside a
    capital ship's sphere of influence, when I turn my ship, the ship appears to stutter'; X4 carries a small ship in the
    capital's local space there). Each is put 250 m above the deck of Mars' patrolling Terran carrier (player 1 300 m ahead
    of its centre, player 2 300 m behind), at rest, then yaws and pitches as in nearturn. Read as nearturn, and RENDER_DISPLAY
    chain_carried (frames whose camera chain carried a displaced member above the own ship: the capital drawn interpolated).
    A before run with an older DLL (no chain fix) gives the jitter to compare."""
    name = 'nearcap'
    # The Terran Cadet session: Mars' Terran carrier [0x6f347] (cluster_101_sector001, order Patrol).
    CARRIER = '000000000006f347'
    AT = {1: [0, 250, 300], 2: [0, 250, -300]}

    @staticmethod
    def chain(k, a):
        return [('to_carrier', 'op', 'goto_obj', NearCap.CARRIER, NearCap.AT[k]),
                ('near', 'poll', '^sector=cluster_101_sector001', 5, 300, 'place'),
                ('turning', 'wait', NearTurn.END - 600),
                ('after', 'op', 'place')]

    @staticmethod
    def plan(a):
        return [[(60 + 30 * (k - 1), 'chain', NearTurn.LIMIT, NearCap.chain(k, a))] + NearTurn.turns() for k in PLAYERS]

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            near, after = last_answer(clients[k], 'near'), last_answer(clients[k], 'after')
            check('placed', bool(near), 'player %d: at the carrier: %s' % (k, near['text'][:120] if near else shown(clients[k], 'near')))
            check.note('after', 'player %d: %s' % (k, after['text'][:150] if after else shown(clients[k], 'after')))

    @staticmethod
    def logs_report(check, logs, a):
        NearTurn.logs_report(check, logs, a)
        for k, path in zip(PLAYERS, logs):
            rows = [x for x in rig.read_lines(Path(path)) if 'RENDER_DISPLAY ' in x]
            m = re.search(r' chain_carried=(\d+)', rows[-1]) if rows else None
            check.note('chain', 'client %d: frames whose camera followed a displaced member above the own ship: %s' % (k, m.group(1) if m else '- (no counter: an older DLL)'))


# ---- travel mode through an open map --------------------------------------------------------------------------------
class MapTravel:
    """Each player flies at full speed in travel mode in open space, opens the map for a while and closes it again;
    player 1 first, then player 2. As in X4 for its own player ('stop ship in menus' off, the session's since 1 Dec):
    the travel drive and the speed stay through the menu."""
    name = 'map_travel'
    minutes = 5
    sets = ()
    marks = ('fast', 'in_map', 'in_map2', 'after')
    LIMIT = 3000
    SECOND = 3000          # player 2's chain starts when player 1's is over
    # open space: 60 km behind a station of the sector (each player its own, Guidance's ten kilometres apart), far from
    # the other player's ship (a ship close by disrupts the travel drive)
    AWAY = {1: (Trade.SELL, (0, 0, -60000)), 2: (Trade.BUY, (0, 0, 60000))}
    PAIRS = (('fast', 'fast_b'), ('in_map', 'in_map_b'), ('in_map2', 'in_map2_b'), ('after', 'after_b'))
    GAP = 30               # ticks between the two readings a speed is taken from

    @staticmethod
    def options(s):
        s.add_argument('--open-ticks', type=int, default=450, help='how long the map stays open')
        s.add_argument('--menu', default='MapMenu')

    @staticmethod
    def chain(k, a):
        target, at = MapTravel.AWAY[k]

        def pair(name):
            return [(name, 'op', 'place'), (name + '_gap', 'wait', MapTravel.GAP), (name + '_b', 'op', 'place'),
                    (name + '_mode', 'op', 'mode_look')]
        return [
            ('away', 'op', 'goto_obj', target, list(at)),
            ('settle', 'wait', 90),
            ('full', 'op', 'input', 'state', 0xf, 1),                # full forward, then the travel drive
            ('full_hold', 'wait', 10),
            ('full_up', 'op', 'input', 'state', 0xf, 0),
            ('travel', 'op', 'travel_key'),
            ('travel_on', 'try', 'activity=travel ', 5, 300, 'mode_look'),
            ('spool', 'wait', 420),                                  # charge, then up to travel speed
        ] + pair('fast') + [
            ('open', 'op', 'menu_open', a.menu),
            ('open_wait', 'wait', 120),
        ] + pair('in_map') + [
            ('open_more', 'wait', max(0, a.open_ticks - 180)),
        ] + pair('in_map2') + [
            ('close', 'op', 'menu_close', a.menu),
            ('closed_wait', 'wait', 120),
        ] + pair('after') + [
            ('travel_key2', 'op', 'travel_key'),
            ('travel_off', 'try', 'activity=none ', 5, 300, 'mode_look'),
        ]

    @staticmethod
    def watch(a):
        return [('ship_look', 1), ('ship_look', 2)]

    @staticmethod
    def plan(a):
        return [[(60 + (k - 1) * MapTravel.SECOND, 'chain', MapTravel.LIMIT, MapTravel.chain(k, a))] for k in PLAYERS]

    @staticmethod
    def speed(c, first, second):
        """m/s between two place readings (their pos= and ticks), None without both."""
        rows = [last_answer(c, x) for x in (first, second)]
        points = [re.search(r' pos=(-?\d+),(-?\d+),(-?\d+)', r['text']) if r else None for r in rows]
        if not all(points) or rows[1]['tick'] <= rows[0]['tick']:
            return None
        d = sum((int(a) - int(b)) ** 2 for a, b in zip(points[1].groups(), points[0].groups())) ** 0.5
        return int(round(d * 30 / (rows[1]['tick'] - rows[0]['tick'])))

    @staticmethod
    def report(check, clients, a):
        for k in PLAYERS:
            c = clients[k]
            fast, in_map, in_map2, after = (MapTravel.speed(c, x, y) for x, y in MapTravel.PAIRS)
            check('travel', bool(held(c, 'travel_on', 'activity=travel ')), 'player %d: travel mode on by its key (%s)' % (k, shown(c, 'travel_on', 80)))
            row = last_answer(c, 'fast_mode')
            check('fast', bool(fast and fast > 300 and row and 'activity=travel ' in row['text']),
                  'player %d: %s m/s in travel before the map (%s)' % (k, fast, row['text'][:40] if row else 'no reading'))
            for name, v, what in (('in_map', in_map, 'just after the map opened'), ('in_map2', in_map2, 'with the map open'),
                                  ('after', after, 'after the map closed')):
                row = last_answer(c, name + '_mode')
                check('activity', bool(row) and 'activity=travel ' in row['text'],
                      'player %d: travel %s (%s)' % (k, what, row['text'][:40] if row else 'no reading'))
                check('speed', bool(fast and v is not None and v >= 0.8 * fast),
                      'player %d: %s m/s %s (%s before the map; X4 keeps the speed through a menu)' % (k, v, what, fast))
            check('travel', bool(held(c, 'travel_off', 'activity=none ')), 'player %d: travel mode off by its key at the end' % k)


# ---- SETA for every player ----------------------------------------------------------------------------------------
class Seta:
    """SETA for every player (lockstep_seta.h, docs/SETA.md). Every player gets X4's SETA device and asks for SETA and stops
    asking with X4's own key (seta_set: the key when its own activity is not already that), in three phases: the quiet start
    side by side (one player alone first: the session waits; then both: 6x for everybody; one stops: 1x, the other still
    asks; three times), an autopilot flight of every ship to a place 6 km off, and far apart (player 2's ship in a Teladi
    cluster, player 3's in another, player 1 in Argon Prime). Every client reads the session's SETA every 10 ticks
    (seta_look): the same reading on all, the gate's rule kept at every reading (SETA runs exactly while every present
    player asks and none is held), each key answered, 6/30 s of game time a tick at full speed. X4's own interruptions (its
    SETA conditions, the autopilot's travel drive) are reported, not failed. --alone K: only player K asks (nothing may
    change); --clients 3: three players."""
    name = 'seta'
    minutes = 7
    sets = ('native_gate_battle_engage=false',)
    marks = ()
    WARE = 'inv_timewarp'               # X4's SETA device: player.timewarp.available, reason 1 of 0x72ced0 without it
    EVERY = 10                          # seta_look on every client
    LAG = 90                            # ticks from a key to the request (input delay; player 1's through md/modes.xml's cues: ~50 live)
    UP, DOWN, FACTOR = 75, 15, 6.0      # lockstep_seta.h at 30 Hz: the ramps, X4's factor
    # (tick, player, 1 ask | 0 stop)
    KEYS = ((300, 1, 1), (900, 2, 1), (2400, 2, 0), (2700, 2, 1), (3900, 1, 0), (4200, 1, 1), (5100, 1, 0), (5130, 2, 0),
            (5400, 1, 1), (5430, 2, 1), (6300, 1, 1), (6330, 2, 1), (7000, 2, 0), (7030, 1, 0),
            (8400, 1, 1), (8430, 2, 1), (10300, 2, 0), (10330, 1, 0))
    # Three players: X4's own interruption at about 96 game seconds after the snapshot (condition 12, "was moved": tick
    # 1303 when SETA runs from tick 900) ends the requests of players 1 and 2 (player 3's goes on), so the quiet phase
    # asks again: player 3 (still asking, waiting), the others join (6x), one off (1x), on again (6x).
    KEYS3 = ((300, 1, 1), (600, 2, 1), (900, 3, 1), (2400, 3, 1), (2700, 1, 1), (3000, 2, 1), (3900, 2, 0), (4200, 2, 1),
             (5100, 1, 0), (5130, 2, 0), (5160, 3, 0),
             (5400, 1, 1), (5430, 2, 1), (5460, 3, 1), (6300, 1, 1), (6330, 2, 1), (6360, 3, 1), (7000, 3, 0), (7030, 2, 0),
             (7060, 1, 0),
             (8400, 1, 1), (8430, 2, 1), (8460, 3, 1), (10300, 3, 0), (10330, 2, 0), (10360, 1, 0))
    PHASES = (('quiet', 300, 5200), ('autopilot', 5300, 7100), ('apart', 8100, 10400))
    # The autopilot phase, two legs: (the course, the autopilot's key). The first, 6 km, with SETA running when the key
    # comes: X4's autopilot takes the travel drive there, whose activity ends SETA (X4's activities are exclusive; its
    # travel listeners start the travel activity with no SETA test, single player alike). The second, 1.5 km, short of
    # the travel drive, asked again before the key: the autopilot flies it at 6x (a few game seconds, so it is read every
    # 2 ticks, DENSE).
    COURSES = ((5300, ('own', 0, 0, 6000), 5600), (6420, ('own', 0, 0, 1500), 6480))
    COURSE_END = 7100
    DENSE = (6480, 2, 6800)
    # readings at 6x each phase needs (the autopilot's: with every autopilot on, the second leg's few game seconds)
    AT_SIX = {'quiet': 30, 'autopilot': 5, 'apart': 30}
    # far apart: slot -> its ship into another cluster (player 1 stays in Argon Prime, cluster 14)
    APART = {2: ('cluster_01_sector001_macro', 12000, 2000, 12000), 3: ('cluster_15_sector001_macro', 12000, 2000, 12000)}
    APART_AT = 8000
    END = 10700

    @staticmethod
    def options(s):
        s.add_argument('--alone', type=int, choices=(1, 2, 3), help='only this player asks for SETA (in every phase); the game '
                                                                       'must stay at 1x')
        s.add_argument('--clients', type=int, choices=(2, 3), default=2, help='players (clients) of the run: 3 adds a third')

    @staticmethod
    def keys(a):
        keys = Seta.KEYS3 if len(PLAYERS) == 3 else Seta.KEYS
        if getattr(a, 'alone', None):
            return tuple((t, a.alone, want) for t, who, want in Seta.KEYS if who == 1)
        return keys

    @staticmethod
    def chain(k, a):
        return [('start', 'op', 'seta_look'), ('hold', 'wait', Seta.END - 200), ('end', 'op', 'seta_look')]

    @staticmethod
    def watch(a):
        return []

    @staticmethod
    def plan(a):
        last = int(Seta.minutes * 60 * 30) - 160
        plans = []
        for k in PLAYERS:
            p = [(60, 'inv_seed', j, Seta.WARE, 1) for j in PLAYERS] + [
                 (90, 'every', Seta.EVERY, last, [('seta_look',)]), (100, 'chain', Seta.END, Seta.chain(k, a)),
                 (Seta.DENSE[0], 'every', Seta.DENSE[1], Seta.DENSE[2], [('seta_look',)])]
            p += [(t, 'seta_set', want) for t, who, want in Seta.keys(a) if who == k]
            for course, where, on in Seta.COURSES:   # each leg arrives (the autopilot stops), or the course ends
                p += [(course, 'guidance_pos') + where, (on, 'input_local', 'action', 0xb3, 0)]
            p += [(Seta.COURSE_END, 'guidance_end')]
            p += [(Seta.APART_AT, 'sector_warp', j) + Seta.APART[j] for j in PLAYERS if j in Seta.APART]   # canonical: every plan
            plans.append(p)
        return plans

    @staticmethod
    def travel_check(check, ticks, rows, looks, begin, end):
        """X4 9.00's autopilot takes its travel drive at once (6 km and 1.5 km alike), and the travel activity ends SETA
        (X4's activities are exclusive; its travel listeners start the travel activity with no SETA test, single player
        alike). Each leg: SETA ran at 6x when the autopilot came on, a travel drive took over, and SETA was off for
        everybody at every reading a travel drive held (the first reading of a travel may still show the step before)."""
        def six(t):
            return rows[t].get('engaged') == '1' and rows[t].get('speed') == '%.4f' % Seta.FACTOR

        def travel(t):
            return any(looks[k].get(t, {}).get('activity') == 'travel' for k in PLAYERS)
        for course, where, on in Seta.COURSES:
            flying = [t for t in ticks if on < t <= on + 200 and all(looks[k].get(t, {}).get('autopilot') == 'true' for k in PLAYERS)]
            first = flying[0] if flying else None
            ran = first is not None and any(six(t) for t in ticks if first - 60 <= t <= first)
            took = first is not None and any(travel(t) for t in ticks if first <= t <= first + 60)
            check('autopilot', ran and took, 'the %d m leg: %s' % (where[3], 'no autopilot on every ship within 200 ticks of its key' if first is None else
                  'SETA %s at 6x when every autopilot was on (tick %d), a travel drive %s within 60 ticks' % (
                      'ran' if ran else 'did not run', first, 'took over' if took else 'did not take over')))
        held = [t for t in ticks if begin <= t <= end and travel(t)]
        late = [t for i, t in enumerate(held) if i and held[i - 1] >= t - Seta.EVERY and rows[t].get('engaged') == '1']
        check('autopilot', held and not late, 'X4 ends SETA for a travel drive: off for everybody at all %d readings a travel drive held%s' % (
              len(held), ', but on at ticks %s' % late[:5] if late else ''))

    @staticmethod
    def looks(client):
        """tick -> the reading's fields (activity, sector, autopilot are this client's own; the rest is the session's)."""
        out = {}
        for tick, ok, result in client['ops'].get('seta_look', []):
            if ok:
                out[tick] = dict(re.findall(r'(\w+)=(\S+)', result))
        return out

    @staticmethod
    def report(check, clients, a):
        looks = {k: Seta.looks(clients[k]) for k in PLAYERS}
        own = ('activity', 'sector', 'autopilot')
        common = sorted(set(looks[1]).intersection(*(set(looks[k]) for k in PLAYERS[1:])))
        shared = lambda r: {key: v for key, v in r.items() if key not in own}
        differ = [(t, k) for t in common for k in PLAYERS[1:] if shared(looks[1][t]) != shared(looks[k][t])]
        check('same', bool(common) and not differ, 'all %d clients read the same SETA and game time at all %d readings (to tick %d)' %
              (len(PLAYERS), len(common), common[-1]) if common and not differ else 'no reading' if not common else
              '%d readings differ, the first at tick %d (client %d): %s / %s' % (len(differ), differ[0][0], differ[0][1],
                                                                                 looks[1][differ[0][0]], looks[differ[0][1]][differ[0][0]]))
        rows = looks[1]
        ticks = sorted(rows)
        num = lambda r, key: int(float(r.get(key, '-1')))
        # The gate's rule at every reading: running exactly while every present player asks and none is held.
        broken = []
        for t in ticks:
            r = rows[t]
            present, requests, veto = num(r, 'present'), num(r, 'requests'), num(r, 'veto')
            want = present > 0 and (requests & present) == present and not (veto & present)
            if (r.get('engaged') == '1') != want:
                broken.append((t, r))
        check('rule', bool(ticks) and not broken, 'at all %d readings SETA ran exactly while every present player asked' % len(ticks)
              if ticks and not broken else 'no reading' if not ticks else
              '%d readings against the rule, the first at tick %d: %s' % (len(broken), broken[0][0], broken[0][1]))
        # Each key answered: the player's request bit as asked within LAG ticks (unless X4 interrupted it there).
        unanswered, answered = [], 0
        for t, k, want in Seta.keys(a):
            seen = [rows[x] for x in ticks if t + 10 <= x <= t + Seta.LAG]
            got = [bool(num(r, 'requests') >> (k - 1) & 1) == bool(want) for r in seen]
            if any(got):
                answered += 1
            else:
                unanswered.append((t, k, want, seen[-1] if seen else None))
        check('keys', not unanswered, 'all %d SETA keys answered within %d ticks' % (answered, Seta.LAG) if not unanswered else
              '%d of %d keys not answered, the first player %d %s at tick %d: %s' % (
                  len(unanswered), answered + len(unanswered), unanswered[0][1], 'ask' if unanswered[0][2] else 'stop',
                  unanswered[0][0], unanswered[0][3]))
        # The speed: 6.0 once the ramp is done, 1.0 once SETA is off and its ramp down done.
        wrong, since, state = [], None, None
        for t in ticks:
            on = rows[t].get('engaged') == '1'
            if on != state:
                state, since = on, t
            speed = float(rows[t].get('speed', '-1'))
            if on and t - since >= Seta.UP + Seta.EVERY and speed != Seta.FACTOR:
                wrong.append((t, speed))
            if not on and t - since >= Seta.DOWN + Seta.EVERY and speed != 1.0:
                wrong.append((t, speed))
        check('speed', not wrong, 'the speed was 6.0 at every settled reading while SETA ran and 1.0 at every other' if not wrong else
              '%d readings with another speed, the first at tick %d: %s' % (len(wrong), wrong[0][0], wrong[0][1]))
        # The game time per tick: 6/30 s between two readings at full speed, 1/30 s between two at rest.
        fast = slow = 0
        fast_game = fast_ticks = 0.0
        bad = []
        for t1, t2 in zip(ticks, ticks[1:]):
            r1, r2 = rows[t1], rows[t2]
            try:
                g = float(r2['game']) - float(r1['game'])
                s1, s2 = float(r1['speed']), float(r2['speed'])
            except (KeyError, ValueError):
                continue
            if s1 == s2 == Seta.FACTOR and r1.get('engaged') == r2.get('engaged') == '1':
                fast += 1
                fast_game += g
                fast_ticks += t2 - t1
                if abs(g - (t2 - t1) * Seta.FACTOR / 30) > 1e-6:
                    bad.append((t2, g))
            elif s1 == s2 == 1.0 and r1.get('engaged') == r2.get('engaged') == '0':
                slow += 1
                if abs(g - (t2 - t1) / 30) > 1e-6:
                    bad.append((t2, g))
        alone = getattr(a, 'alone', None)
        factor = fast_game / (fast_ticks / 30) if fast_ticks else 0.0
        check('factor', not bad and (fast or alone),
              'game time per tick: %d spans at 6x (%.1f game s in %.1f s of steps: factor %.4f), %d spans at 1x, all exact' %
              (fast, fast_game, fast_ticks / 30, factor, slow) if not bad and (fast or alone) else
              'no span at full speed' if not bad else '%d spans off, the first ending at tick %d: %.6f game s' % (len(bad), bad[0][0], bad[0][1]))
        if ticks:
            first, last = float(rows[ticks[0]]['game']), float(rows[ticks[-1]]['game'])
            check('game time', alone or (last - first) / 60 >= 10, '%.1f game minutes in %d ticks (%.1f minutes of steps)' %
                  ((last - first) / 60, ticks[-1] - ticks[0], (ticks[-1] - ticks[0]) / 1800))
        if alone:
            check('alone', all(r.get('engaged') == '0' and r.get('speed') == '1.0000' for r in rows.values()),
                  'player %d asked alone: the session never ran SETA, speed 1 at all %d readings' % (alone, len(rows)))
        # Each phase: readings at full speed (the autopilot's: with every player's own autopilot on; far apart: each moved
        # player's own client reads its ship in that cluster).
        for name, begin, end in Seta.PHASES:
            at_six = [t for t in ticks if begin <= t <= end and rows[t].get('engaged') == '1' and rows[t].get('speed') == '%.4f' % Seta.FACTOR]
            if name == 'autopilot':
                at_six = [t for t in at_six if all(looks[k].get(t, {}).get('autopilot') == 'true' for k in PLAYERS)]
            if name == 'apart':
                for k in PLAYERS:
                    seen = sorted({r.get('sector') for t, r in looks[k].items() if begin <= t <= end})
                    want = Seta.APART[k][0] if k in Seta.APART else None
                    if want:
                        check('apart', seen == [want], "player %d's ship in %s from tick %d (read: %s)" % (k, want, begin, ', '.join(map(str, seen)) or 'nothing'))
                    else:
                        check.note('apart', "player %d's ship read %s while the others were moved" % (k, ', '.join(map(str, seen)) or 'nothing'))
            if not alone and name == 'autopilot' and len(at_six) < Seta.AT_SIX[name]:
                Seta.travel_check(check, ticks, rows, looks, begin, end)
            elif not alone:
                check(name, len(at_six) >= Seta.AT_SIX[name], 'SETA at 6x in the %s phase%s: %d readings (ticks %s..%s)' % (
                    name, ' with every autopilot on' if name == 'autopilot' else '', len(at_six), at_six[0] if at_six else '-', at_six[-1] if at_six else '-'))
        for k in PLAYERS:   # each player's own HUD reading: the SETA activity exactly while its request is on
            # (the request is the boundary's reading of the activity; md/modes.xml may set it inside a frame, so a reading
            # that differs counts only when the next one differs too)
            mine = sorted(looks[k])
            differs = lambda t: (looks[k][t].get('activity') == 'seta') != bool(num(looks[k][t], 'requests') >> (k - 1) & 1)
            off = [(t, looks[k][t].get('activity')) for t, nxt in zip(mine, mine[1:]) if differs(t) and differs(nxt)]
            check('activity', not off, "player %d's own HUD read the SETA activity exactly while its request was on" % k if not off else
                  "player %d's own activity read %s at tick %d against its request (%d readings)" % (k, off[0][1], off[0][0], len(off)))
            notices = clients[k].get('seta_notices', [])
            wanted = ('SETA: waiting for',) + (() if alone else ('SETA 6x', 'SETA off'))
            missing = [w for w in wanted if not any(w in n for n in notices)]
            check('notices', not missing, "client %d told its player: %s" % (k, ' | '.join(sorted({n.split(' text=', 1)[-1][:60] for n in notices})[:6])) if not missing else
                  "client %d never said %s (%d SETA lines)" % (k, ', '.join(repr(m) for m in missing), len(notices)))
        stops = []
        for t in ticks:
            last = rows[t].get('last')
            if last not in (None, '0:0@0') and (not stops or stops[-1] != last):
                stops.append(last)
        if stops:
            check.note('stopped', "X4's interruptions (slot:reason@tick): %s" % ', '.join(stops))
        travel = sorted({t for k in PLAYERS for t, r in looks[k].items() if r.get('activity') == 'travel'})
        if travel:
            check.note('travel', 'a travel drive held a player activity at %d readings (ticks %d..%d): X4 ends SETA for it' % (len(travel), travel[0], travel[-1]))
        if rows:
            check.note('status', 'last reading: %s' % rows[ticks[-1]])


SCENARIOS = {s.name: s for s in (ApXTalk, Bounty, Scene, Gates, GatesNear, Trade, Orders, Orders2, Crew, ShipBuy, Refit, RefitOrder, Repair, Wing, ShipSell, CrewMove, FleetTrade, Deploy, Rules, Systems, Settings, Storage, Exchange, Hostile, TradeLoop, Claim, Mining, WingSet, Routines, DockPair, MapOpen, ConvMenu, MapDrag, Guidance, CourseOffers, CoursePos, AimTarget, Interact, Reps, ItemTrader, Hack, Rooms, Apart, Accelerator, Modes, OtherShipMenus, Highway, NearTurn, NearCap, MapTravel, Explore, Provoke, Seta)}


def ai_docks(plan):
    """--ai-dock: every chain's dock_station step docks the player's own ship by X4's own AI instead (the script op
    ai_dock_station: the autopilot to the station, then X4's dock_player_ship_at, which runs the fleet ships' dock order
    on the ship computer), with the same station and tick limit; the autopilot's detour and hop are left out."""
    def step(s):
        if len(s) >= 5 and s[1] == 'until' and s[3] == 'dock_station':
            return tuple(s[:3]) + ('ai_dock_station', s[4], s[5] if len(s) > 5 else 3000)
        return s
    return [[(e[0], e[1], e[2], [step(s) for s in e[3]]) + tuple(e[4:]) if len(e) >= 4 and e[1] == 'chain' else e for e in client]
            for client in plan]


def ai_dock_note(check, clients, logs):
    """--ai-dock: what each player's AI docks answered, and what the MD cue AiDock did on each client (the ship it
    docked must be the asking player's on both)."""
    for k in PLAYERS:
        rows = ['%s: %s' % (name, r['text'][:140]) for name, got in clients[k]['steps'].items() for r in got
                if r['text'].startswith(('ai_dock', 'autopilot_stop')) or (r['text'].startswith('docked after=') and 'by=ai' in r['text'])]
        check.note('ai_dock', 'player %d: %s' % (k, ' / '.join(rows) or 'no AI dock row'))
    md_note(check, logs, 'UI_REPLAY_AI_DOCK', 'ai_dock_md')


def media_note(check, logs):
    """Each client's last MD_MEDIA row: conversation pictures taken over (conv=installed/adds) and what its monitor was
    not told (ui=starts/none/stops/releases/hidden/shown: hidden = another player's picture)."""
    for n, path in enumerate(logs, 1):
        rows = [x for x in rig.read_lines(Path(path)) if 'MD_MEDIA tick=' in x]
        last = rows[-1] if rows else ''
        conv, ui = re.search(r' conv=(\S+)', last), re.search(r' ui=(\S+)', last)
        check.note('media', 'client %d: conv=%s ui=%s' % (n, conv.group(1) if conv else '-', ui.group(1) if ui else '-'))


def md_note(check, logs, marker, name):
    """The MD rows with that marker on each client, as a note."""
    for n, path in enumerate(logs, 1):
        md = [re.sub(r'^.*?' + marker, marker, x.strip())[:200] for x in rig.read_lines(Path(path)) if marker in x]
        check.note(name, 'client %d: %s' % (n, ' / '.join(md) or 'no %s row' % marker))


def swap_targets(scenario, args):
    """--swap: player 1 gets what the scenario gives player 2 (its fleet ships, stations, targets: the scenario's
    {1: ..., 2: ...} tables, exchanged in place for this process) and player 2 player 1's; full_plan then starts player
    2's chain first. Beside a plain run it tells a difference between the players that stays with the player (the
    session's) from one that moves with the ship or the place (the world's). The names of what was exchanged."""
    swapped, done = [], set()
    for klass in scenario.__mro__:
        for name, value in vars(klass).items():
            if isinstance(value, dict) and set(value) == set(PLAYERS) and id(value) not in done:
                done.add(id(value))
                value[1], value[2] = value[2], value[1]
                swapped.append(name)
    if hasattr(args, 'station') and hasattr(args, 'station2'):          # crew: the stations each player hires at
        args.station, args.station2 = args.station2, args.station
        swapped.append('--station/--station2')
    return swapped


def full_plan(scenario, args, minutes=None):
    """The scenario's plan per client with the watch's readings added to each."""
    readings = watch_rows(scenario.watch(args), minutes or getattr(args, 'minutes', None) or scenario.minutes)
    plan = scenario.plan(args)
    if getattr(args, 'swap', False):          # player 2's chain starts when player 1's would have, and the other way round
        starts = [[e[0] for e in client if len(e) > 1 and e[1] == 'chain'] for client in plan]
        if all(len(x) == 1 for x in starts):
            plan = [[(starts[1 - i][0],) + tuple(e[1:]) if len(e) > 1 and e[1] == 'chain' else e for e in client] for i, client in enumerate(plan)]
    for k, ticks in (getattr(args, 'delay', None) or []):          # --delay K:TICKS: player K's chain starts that much later
        plan = [[(e[0] + ticks,) + tuple(e[1:]) if i == k - 1 and len(e) > 1 and e[1] == 'chain' else e for e in client] for i, client in enumerate(plan)]
    if getattr(args, 'ai_dock', False):
        plan = ai_docks(plan)
    return [list(client) + readings for client in plan]


def delay_value(text):
    """--delay K:TICKS -> (K, TICKS)."""
    k, _, ticks = text.partition(':')
    if int(k) not in PLAYERS or int(ticks) < 0:
        raise argparse.ArgumentTypeError('K:TICKS with K a player (1 or 2) and TICKS >= 0')
    return int(k), int(ticks)


def report(scenario, logs, run_dir, args):
    clients = {k: parse(path) for k, path in zip(PLAYERS, logs)}
    check = Checks()
    common_checks(check, clients, logs, run_dir)
    scenario.report(check, clients, args)
    if hasattr(scenario, 'logs_report'):
        scenario.logs_report(check, logs, args)
    if getattr(args, 'ai_dock', False):
        ai_dock_note(check, clients, logs)
    if scenario is Guidance:   # what the guidance script heard for players 2..N, on each client (native_gate_player_guidance.xml)
        md_note(check, logs, 'GUIDANCE_OWNER', 'guidance_md')
    if scenario is Rooms:      # the transporters MD found around each player, on each client
        md_note(check, logs, 'UI_REPLAY_TRANSPORTER slot=', 'transporter_md')
        md_note(check, logs, 'FOOT_AVATAR_GUIDE', 'guide_md')
        md_note(check, logs, 'FOOT_AVATAR_HELD', 'held_md')
        md_note(check, logs, 'FOOT_AVATAR_GUIDE_TRY', 'guide_try_md')
    if scenario is Interact:   # each client's dock menu opens: a person's (via=tab|back) and the automatic ones it kept out
        md_note(check, logs, 'UI_DOCKED_MENU', 'dock_menu')
    if scenario in (Reps, ItemTrader, Crew):   # the conversation's picture on its owner's monitor only (lockstep_md_media.h talk)
        media_note(check, logs)
    watch_check(check, clients, scenario.watch(args), getattr(args, 'mode', 'coop'))
    sync_check(check, logs, run_dir, need_capture=True)
    return check.failed


def run(scenario, args):
    env = dict(os.environ)
    if args.first_profile is not None:
        env['X4LS_FIRST_PROFILE'] = str(args.first_profile)
        os.environ['X4LS_FIRST_PROFILE'] = str(args.first_profile)
    sys.path.insert(0, str(ROOT / 'src'))
    from lockstep.launcher import profile          # after X4LS_FIRST_PROFILE: it names the profiles of clients 1 and 2
    if (ROOT / '.local/x4ls/session.json').exists():
        print('this checkout has a launcher session recorded: run `python tools/x4ls.py clean` first')
        return 2
    minutes = args.minutes or scenario.minutes
    work = ROOT / '.local/action-tests'
    work.mkdir(parents=True, exist_ok=True)
    overlay = work / 'overlay'
    if getattr(args, 'overlay_only', None):     # for another test PC: DIR/overlay and DIR/session-save.xml.gz, no X4 here
        if args.overlay_only.exists():
            print('%s exists already: name a new folder' % args.overlay_only)
            return 2
        args.overlay_only.mkdir(parents=True)
        overlay = args.overlay_only / 'overlay'
    for stale in (overlay, Path(str(overlay) + '.base')):
        if stale.exists():
            import shutil
            shutil.rmtree(stale)
    # Every world capture with its per-object rows (about 11 MB a capture in each client's log), so a run whose world
    # differs names the objects; and the runtime ID allocations of every tick by caller (RUNTIME_IDS_ROW), which tell a
    # body built a tick apart from a flight spline computed on one client only. A --set of the same key replaces ours.
    sets = ['native_gate_ui_replay_script=' + rig.lua(full_plan(scenario, args, minutes)), 'native_gate_digest_parts={1,90000}']
    if not args.no_pages:
        sets += ['native_gate_world_pages_window={1800,%d}' % (minutes * 1800), 'native_gate_created_rows=true', 'native_gate_runtime_ids_rows=true']
    for more in (list(scenario.sets) + list(getattr(scenario, 'more_sets', lambda a: [])(args)), args.set):   # the scenario's keys replace ours, the caller's replace both
        given = {x.split('=', 1)[0].strip() for x in more}
        sets = [x for x in sets if x.split('=', 1)[0].strip() not in given] + more
    if args.mode == 'factions' and getattr(args, 'credits', None) and not any(x.startswith('native_gate_ui_trade_fund=') for x in sets):
        sets.append('native_gate_ui_trade_fund=%d' % args.credits)   # own companies: the fixture's money for every pool faction too
    made = subprocess.run([sys.executable, str(ROOT / 'tools/build_play_overlay.py'), '--snapshot', str(args.snapshot), '--gate-dll', str(args.gate_dll),
                           '--out', str(overlay), '--players', str(len(PLAYERS)), '--mode', args.mode, '--minutes', str(minutes), '--save-every', '0'] +
                          (['--session', str(args.session)] if getattr(args, 'session', None) else []) +
                          [x for extra in sets for x in ('--set', extra)], cwd=ROOT, env=env, capture_output=True, text=True)
    (work / 'overlay.log').write_text(made.stdout + made.stderr, encoding='utf-8')
    if made.returncode:
        print('the overlay was not built (%s):\n%s' % (work / 'overlay.log', (made.stdout + made.stderr)[-600:]))
        return 2
    if getattr(args, 'overlay_only', None):
        import shutil
        shutil.copyfile(args.snapshot, args.overlay_only / 'session-save.xml.gz')
        print('overlay %s and its snapshot session-save.xml.gz (%d minutes): play them with 2 clients there, then' % (overlay, minutes))
        print('  python tools/dev/action_tests.py report %s CLIENT1_LOG CLIENT2_LOG --run RUN_DIR (the same scenario options)' % scenario.name)
        return 0
    before = set((ROOT / '.local/runs').glob('2*')) if (ROOT / '.local/runs').exists() else set()
    command = [sys.executable, str(ROOT / 'tools/x4ls.py'), 'play', '--clients', str(len(PLAYERS)), '--overlay', str(overlay), '--snapshot', str(args.snapshot),
               '--size', args.size, '--never-focus']
    for name in ('display', 'tile_skip', 'lanes', 'game', 'port'):
        if getattr(args, name) is not None:
            command += ['--' + name.replace('_', '-'), str(getattr(args, name))]
    host_log = open(work / 'host.log', 'w', encoding='utf-8')
    host = subprocess.Popen(command, cwd=ROOT, env=env, stdout=host_log, stderr=subprocess.STDOUT)
    logs = [profile.profile_dir(profile.PROFILES[k]) / ('x4ls-c%d.log' % (k + 1)) for k in range(len(PLAYERS))]
    outcome, run_dir, started, pids, shots = 2, None, None, [], set()
    try:
        deadline = time.time() + 420 + minutes * 60
        while time.time() < deadline:
            time.sleep(3)
            if run_dir is None:
                fresh = sorted(set((ROOT / '.local/runs').glob('2*')) - before) if (ROOT / '.local/runs').exists() else []
                run_dir = fresh[-1] if fresh else None
            errors = [x for x in rig.read_lines(run_dir / 'errors.log') if x.strip()] if run_dir else []
            if host.poll() is not None or (errors and started is None):
                print('the session did not get going%s; see %s' % (': ' + errors[0].strip()[:300] if errors else '', work / 'host.log'))
                break
            if run_dir and started is None and re.search(r'^NATIVE_GATE tick=\d{3,} ', '\n'.join(rig.read_lines(run_dir / 'relay.log')[-3:]), re.M):
                started = time.time()
                pids = [int(x) for x in re.findall(r'client \d+: pid (\d+)', (work / 'host.log').read_text(encoding='utf-8', errors='replace'))]
                print('the clients step (run %s, pids %s): scenario %s' % (run_dir.name, pids, scenario.name), flush=True)
                rig.below_normal(pids)
            if not started:
                continue
            clients = {k: parse(path) for k, path in zip(PLAYERS, logs)}
            for k in PLAYERS:          # a picture of both windows when a marked step of a player has answered
                for mark in tuple(scenario.marks) + tuple(getattr(args, 'mark', None) or ()):
                    # a mark is a step's name, or (picture name, step, pattern): the first row of that step that matches
                    label, step, pattern = (mark, mark, None) if isinstance(mark, str) else mark
                    rows = clients[k]['steps'].get(step) or []
                    if (k, label) not in shots and any(pattern is None or re.search(pattern, r['text']) for r in rows):
                        shots.add((k, label))
                        (run_dir / 'shots').mkdir(exist_ok=True)
                        for c, pid in enumerate(pids, 1):
                            try:
                                rig.window_shot(pid, run_dir / 'shots' / ('p%d-%s-client%d.png' % (k, label, c)))
                            except (OSError, rig.ctypes_error) as error:      # a picture is extra: never the run's end
                                print('no picture of client %d: %s' % (c, error))
            if hasattr(scenario, 'during'):   # a scenario's own input beside the plan (MapDrag: window-message drags)
                scenario.during(args, pids, clients, run_dir)
            if any(c['stops'] for c in clients.values()):
                outcome = 0
                break
            if all(c['end'] for c in clients.values()):
                # ...and on to the world capture after the last step (every CAPTURE_EVERY ticks): what the actions left
                # behind is compared between the clients there, not only the players' records on the way
                due = (max(c['end']['tick'] for c in clients.values()) // CAPTURE_EVERY + 1) * CAPTURE_EVERY + 60
                reached = [int(m.group(1)) for m in (re.search(r'^NATIVE_GATE tick=(\d+) ', line) for line in rig.read_lines(run_dir / 'relay.log')[-3:]) if m]
                if (reached and max(reached) >= due) or due > minutes * 1800 - 150:
                    outcome = 0
                    break
        if started and outcome != 0:
            print('not every step ran in time')
            outcome = 0      # the report names what is missing
        if outcome == 0:
            time.sleep(4)    # the last steps' rows and digests reach both logs
            outcome = 1 if report(scenario, logs, run_dir, args) else 0
            print('run %s; pictures in %s' % (run_dir, run_dir / 'shots'))
    finally:
        if not args.keep:
            subprocess.run([sys.executable, str(ROOT / 'tools/x4ls.py'), 'clean'], cwd=ROOT, env=env, capture_output=True, text=True)
            try:
                host.wait(timeout=30)
            except subprocess.TimeoutExpired:
                host.kill()
        host_log.close()
    return outcome


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    sub.add_parser('list')
    for name in ('run', 'report', 'plan'):
        s = sub.add_parser(name)
        each = s.add_subparsers(dest='scenario', required=True)
        for scenario in SCENARIOS.values():
            one = each.add_parser(scenario.name, help=scenario.__doc__)
            scenario.options(one)
            one.add_argument('--ai-dock', action='store_true',
                             help="the players' own ships dock by X4's own AI, as a fleet ship ordered to dock (a debug tool: "
                                  "X4's dock_player_ship_at; the autopilot flies only to a dock's approach point)")
            one.add_argument('--delay', action='append', type=delay_value, default=[], metavar='K:TICKS',
                             help="player K's chain starts TICKS later (who comes second at a shared station, menu or person)")
            one.add_argument('--mode', choices=('coop', 'factions'), default='coop',
                             help="the session's mode: one shared company (coop) or every player's own (factions: own money, ships, stations)")
            one.add_argument('--swap', action='store_true',
                             help="player 1 gets player 2's ships, stations and targets and player 2 player 1's, and player 2's "
                                  "chain starts first (beside a plain run: is a difference between the players the session's or the world's)")
            if name == 'run':
                one.add_argument('--snapshot', type=Path, required=True, help='the two-player snapshot save (save_009.xml.gz)')
                one.add_argument('--session', type=Path, help="a session's session.json (x4ls new-session; its session-save.xml.gz as --snapshot)")
                one.add_argument('--gate-dll', type=Path, required=True)
                one.add_argument('--minutes', type=int, help='length of the session window (default: the scenario\'s)')
                one.add_argument('--size', default='1280x720')
                one.add_argument('--first-profile', type=int, help='X4LS_FIRST_PROFILE: beside another session, use other profiles')
                one.add_argument('--lanes', help='where this run keeps its client views (beside another session: a folder of its own)')
                one.add_argument('--game', help="the X4 installation the views link (x4ls play --game; default: Steam's)")
                one.add_argument('--display', type=int)
                one.add_argument('--port', type=int, help="the session's relay port (x4ls play --port): two sessions on one PC need their own")
                one.add_argument('--tile-skip', type=int)
                one.add_argument('--set', action='append', default=[], metavar='native_gate_KEY=LUA_VALUE')
                one.add_argument('--keep', action='store_true', help='leave the clients running after the report')
                one.add_argument('--overlay-only', type=Path, metavar='DIR',
                                 help='build the play overlay into DIR/overlay with the snapshot as DIR/session-save.xml.gz and stop '
                                      '(a run on another test PC: tools/dev/laptop_run.py push --save DIR, play, then report)')
                one.add_argument('--no-pages', action='store_true', help="no per-object rows of the world captures (smaller logs; a world difference is then not named)")
                one.add_argument('--mark', action='append', default=[], metavar='STEP',
                                 help="also a picture of both windows when a player's step of that name answers (beside the scenario's own)")
            if name == 'plan':
                one.add_argument('--minutes', type=int, help='length of the session window (default: that of the scenario)')
            if name == 'report':
                one.add_argument('logs', nargs='+', type=Path, help="the clients' logs, client 1 first (two; the seta scenario takes three with --clients 3)")
                one.add_argument('--run', type=Path, help='the run directory (relay.log, errors.log)')
    args = p.parse_args(argv)
    if args.command == 'list':
        for scenario in SCENARIOS.values():
            print('%-10s %s' % (scenario.name, scenario.__doc__))
        return 0
    scenario = SCENARIOS[args.scenario]
    set_players(getattr(args, 'clients', None) or 2)
    if args.command == 'report' and len(args.logs) != len(PLAYERS):
        p.error('report takes %d logs, one per client' % len(PLAYERS))
    if getattr(args, 'swap', False):
        print('swapped between the players: %s; player 2 starts first' % (', '.join(swap_targets(scenario, args)) or 'nothing but the start'), flush=True)
    if args.command == 'plan':
        print(rig.lua(full_plan(scenario, args)))
        return 0
    if args.command == 'report':
        return 1 if report(scenario, args.logs, args.run, args) else 0
    return run(scenario, args)


if __name__ == '__main__':
    sys.exit(main())
