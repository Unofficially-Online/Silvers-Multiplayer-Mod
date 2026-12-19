"""Live feature matrix: the player features the owner plays every day, run as two-client scenarios on the second test PC
against one build (a release kit or a test kit), one table per build. A candidate goes to the owner only with a green
matrix (docs/TESTING.md, "Feature matrix").

    python tools/dev/feature_matrix.py list
    python tools/dev/feature_matrix.py run --kit KIT [--commit SHA] [--rows A,B] [--cells A1,B2] [--name LABEL]
    python tools/dev/feature_matrix.py table RESULTS.json [RESULTS.json ...]      the tables again (and a comparison)

A kit is a folder with KIT.txt (its `checkout` line names the source commit) and native/x4lan_gate_64.dll: a release kit
(.local/release/<version>/kit) or one made for a test (copy the pool DLL into <kit>/native, write KIT.txt). A checkout
that is not in this repository (a public release commit) needs --commit: the internal commit of the same source.

What a run does for each scenario of the chosen rows, all from the build's OWN tree (a detached worktree of the commit
under .local/fm-trees, so the build's own Lua, MD and replay ops are tested, with this file's scenarios added):
  1. action_tests.py run SCENARIO --overlay-only: the play overlay (the build's extension + the kit's DLL + the plan);
  2. laptop_run.py push (the commit's archive once, then each overlay) and laptop_run.py x4ls ... play on the second
     PC: two windowed clients, disposable profiles of this matrix's slot, 150 ms emulated round trip, the run's window
     capped (each job under 17.5 minutes);
  3. action_tests.py report SCENARIO on the fetched client logs (client<k>/engine-output.log): every check line is read
     and its player number (the 'player K' / 'client K' of the line) puts it into that player's cell.
A cell is PASS when every check of it is ok, FAIL when one fails or a check it needs is missing, ERROR when the run
itself did not work (no logs), NOT RUN when its row was not chosen, MANUAL when no honest automatic check exists (the
reason is in the row list). Exit code 1 on any FAIL or ERROR.

Synthetic vs real: the scenarios replay the stock menus' and X4's own calls on every client as a person's input is
replayed (action_tests.py's docstring); seat_look and person_talk aim X4's crosshair by the mission bot and click
through X4's own action. Hardware mouse and keyboard paths are NOT covered here: those rows are MANUAL.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DEV = Path(__file__).resolve().parent
LOCAL = ROOT / '.local'
SNAPSHOT = LOCAL / 'snap/save_009.xml.gz'          # the two-player snapshot of the action tests (sha256 78163510...)
# The second PC: its name in ~/.x4mp/machines.json (laptop_run.machine_config), $X4MP_MATRIX_MACHINE (default 'second').
MACHINE = os.environ.get('X4MP_MATRIX_MACHINE') or 'second'
SLOT, PROFILES, LANES, RELAY_PORT = MACHINE + '-a', '45863,45864', 'C:\\x4ls-lanes-mx1', 47760
PAIR_NAME = 'mx1'
# Another pair of the second PC (the gate's parallel runs): FM_PAIR='SLOT|PROFILES|LANES|RELAY_PORT|NAME' (main hands pairs out)
# The head-shake test (laptop_run --head-shake, the second PC only): FM_HEAD_SHAKE='K[:AMP[:RATE[:ALT_MM]]],...' makes those
# clients' cameras wobble every frame through X4's FreeTrack support (tools/dev/headshake); the key is restored after each job.
HEAD_SHAKE = ['--head-shake', os.environ['FM_HEAD_SHAKE']] if os.environ.get('FM_HEAD_SHAKE') else []
if os.environ.get('FM_PAIR'):
    SLOT, PROFILES, LANES, RELAY_PORT, PAIR_NAME = os.environ['FM_PAIR'].split('|')
    RELAY_PORT = int(RELAY_PORT)
DEFAULT_PAIR = '|'.join(map(str, (SLOT, PROFILES, LANES, RELAY_PORT, PAIR_NAME)))
# A pair of the MAIN PC (the real-input half: real clicks and number keys by SendInput), only when main hands one out:
# FM_MAIN='FIRST_PROFILE_INDEX|PROFILES|LANES|RELAY_PORT|NAME' (C:/x4ls-locks/PROFILES.txt). Runs there: display 3, the
# clients muted by the mixer watcher (laptop_run.start_mute on the lanes folder), below-normal priority, never while
# C:/x4ls-locks/USER-PLAYING.txt exists.
MAIN_PAIR = os.environ.get('FM_MAIN', '')
if MAIN_PAIR:
    MACHINE = 'main'
    MAIN_FIRST, PROFILES, LANES, RELAY_PORT, PAIR_NAME = MAIN_PAIR.split('|')
    RELAY_PORT = int(RELAY_PORT)
USER_PLAYING = Path('C:/x4ls-locks/USER-PLAYING.txt')
GAME = 'C:\\x4-hotfix-634655'                       # the owner's X4 build (Steam's current hotfix) on the second PC
NET_DELAY = 150                                     # ms round trip (the owner's rule for live tests)
JOB_MIN = 17                                        # laptop_run job cap (the rules: each run under 17.5 minutes)

# Runs: one scenario run gives several cells. args: action_tests options; minutes: the session window.
RUNS = {
    'dockseat': dict(scenario='dockseat', args=[], minutes=12),
    'dockmenu': dict(scenario='dockseat', args=['--via', 'menu'], minutes=12),
    'getup': dict(scenario='getupkey', args=['--clients', '2', '--near'], minutes=7),
    'talk': dict(scenario='onfoottalk', args=['--players', '1,2', '--room', 'Trader', '--metres', '15', '--together', '--delay', '2:3000'], minutes=12),
    'trader': dict(scenario='itemtrader', args=[], minutes=10),
    'reps': dict(scenario='reps', args=[], minutes=10),
    # several blueprints in ONE Confirm (13 Dec: seven were refused as too long for one event), the two-Confirm control,
    # and one buyer alone (the price paid once, by the buyer only)
    'reps_b7': dict(scenario='reps', args=['--basket', '7', '--no-licence'], minutes=10),
    'reps_b3': dict(scenario='reps', args=['--basket', '3', '--no-licence'], minutes=10),
    'reps_ctl': dict(scenario='reps', args=['--control', '--no-licence'], minutes=10),
    'reps_p1': dict(scenario='reps', args=['--players', '1'], minutes=10),
    'reps_p2': dict(scenario='reps', args=['--players', '2'], minutes=10),
    'convmenu': dict(scenario='convmenu', args=[], minutes=7),
    # rows C from tele-2's scenarios (contrib/ferrite-tele-2): only in trees that hold them, otherwise the cells are ABSENT
    'teleport': dict(scenario='teleport', args=['--first', '2'], minutes=9),
    'fasttravel': dict(scenario='fasttravel', args=[], minutes=12),
    # the station transporter three times in a row from the booth each trip arrives at (rooms --repeat 2), both players at
    # the same booths, then far apart (the owner's report of 13 Dec: player 2's second use did nothing); needs a tree with
    # the rooms test's --repeat (contrib/ferrite-tele-8 on), otherwise the run is an ERROR
    'rooms3': dict(scenario='rooms', args=['--repeat', '2'], minutes=8),
    'rooms3apart': dict(scenario='rooms', args=['--repeat', '2', '--apart'], minutes=8),
    # the transporter to a room and back to the own ship's dock area (the row of its docking bay, picked by the bay's ID),
    # own companies, the ships held docked: the 0.27.1 report (player 2 fell ~50 m), which C6 / C7 never travel
    'roomshome': dict(scenario='rooms', args=['--next-room', '@home', '--hold', '--mode', 'factions'], minutes=9),
    # own companies: each player gets up in its docked ship (the NPC pilot it came with, no hold) and walks to the pad; the
    # ship stays docked with no Undock order (0.27.1: player 2's ship undocked at the get-up); coop is the control
    'shipstays': dict(scenario='rooms', args=['--ship-stays', '--mode', 'factions'], minutes=9),
    'shipstays_c': dict(scenario='rooms', args=['--ship-stays', '--mode', 'coop'], minutes=9),
    # REAL INPUT kind: the click / key goes into the client's window (tools/dev/fm_input_driver.py beside the run)
    'dockseat_in': dict(scenario='dockseat', args=['--input'], minutes=12, input=True),
    'talkin': dict(scenario='talkinput', args=['--players', '1,2', '--delay', '2:3000'], minutes=12, input=True),
    # benches on foot (13 Dec): the taking player alone at the wharf's corner, the other player in another cluster
    'bench': dict(scenario='bench', args=['--players', '2'], minutes=10),
    'bench_p1': dict(scenario='bench', args=['--players', '1'], minutes=10),
    'bench_wa': dict(scenario='bench', args=['--players', '1', '--others', 'dock', '--benches', 'mod'], minutes=10),
    # Built modules' element slots (determinism/random/slot_walk.h): player 2 elsewhere asks GetDefensibleSpeeds 8 times a step from
    # step 600 (the map's ship info: X4's equipment walk inside the frame) while the NPC economy builds; SLOT_WALK_ROW rows.
    # slotwalk_c = the control (the walk on the thread's word), slotwalk = the fix. The verdict is the run's sync + rows.
    'slotwalk': dict(scenario='getupkey', args=['--clients', '2', '--elsewhere', '2', '--set', 'native_gate_slot_walk_rows=true',
                                                '--set', 'native_gate_test_ui_speeds={slot=2,from=600,to=1000000,per=8}'], minutes=11),
    'slotwalk_c': dict(scenario='getupkey', args=['--clients', '2', '--elsewhere', '2', '--set', 'native_gate_slot_walk=false',
                                                  '--set', 'native_gate_test_ui_speeds={slot=2,from=600,to=1000000,per=8}'], minutes=11),
    # the notification type 'NPC awaiting orders' (desync of 13 Dec): player 2's box, player 1's ship arrives
    'notifyhail': dict(scenario='notifyhail', args=[], minutes=9),
    'notifyhail_b': dict(scenario='notifyhail', args=['--leave-box'], minutes=9),
    'notifyhail_re': dict(scenario='notifyhail', args=['--recheck'], minutes=13),
}

# The REAL INPUT cell of a feature: cell id -> (run, check names). The table shows both kinds; the release gate needs both.
INPUT = {
    'A1': ('dockseat_in', ['docked', 'stood', 'sat']),
    'A2': ('dockseat_in', ['stood2', 'sat2']),
    'A3': ('dockseat_in', ['undocked', 'stood3', 'sat3']),
    'B1': ('talkin', ['at_pad', 'travelled', 'near', 'aimed', 'talk', 'talked']),
    'B2': ('talkin', ['key_choice']),
    'B5': ('talkin', ['key_choice']),
}
# Checks whose input is a REAL key press (SendInput). The second PC's console session is locked (measured 13 Dec, LogonUI in
# session 1): real input does not reach a test X4 there, only window messages do. Such a cell on the second PC is RIG.
REAL_KEY_CHECKS = {'key_choice'}
REAL_KEY_RIG = "RIG: a real key press; the second PC's console is locked (SendInput does not reach X4): run it on the main PC"
REMOTE_PYTHONW = 'C:\\x4mp\\venv-bench\\Scripts\\pythonw.exe'
# ssh to the second PC: its host from ~/.x4mp/machines.json. A long connect timeout: a busy PC's banner comes late, and
# its sshd penalises connections that end before they authenticate (laptop_run.SSH_OPTS and run_ssh hold the rule).


def ssh_cmd():
    """ssh to the second PC: its host from ~/.x4mp/machines.json, laptop_run's options (ConnectTimeout 90)."""
    sys.path.insert(0, str(DEV))
    import laptop_run as lr               # noqa: E402
    return ['ssh', *lr.SSH_OPTS, lr.machine_config(MACHINE)['host']]


def remote_cmd(command, log):
    """One command on the second PC by ssh under laptop_run's rule (ConnectTimeout 90, a refused connection tried again
    after 5 minutes, laptop_run.run_ssh); its output (also into the log)."""
    sys.path.insert(0, str(DEV))
    import laptop_run                     # noqa: E402
    p = laptop_run.run_ssh(ssh_cmd() + [command], 300)
    text = p.stdout.decode('utf-8', 'replace')
    with open(log, 'a', encoding='utf-8') as out:
        out.write('\n$ ssh %s\n%s%s' % (command[:160], text[-2000:], p.stderr.decode('utf-8', 'replace')[-400:]))
    return text


def remote_name(info):
    """The build's folder on the second PC: x4ls keeps one session per folder, so each pair has its own (runs before
    13 Dec 04:50: fm-<commit> alone)."""
    return 'fm-%s-%s' % (info['commit'][:10], PAIR_NAME)

# Cells: id, row, feature, run, the check names (None: every check of that player in the run), players.
CELLS = [
    ('A1', 'A', 'sit in the own ship\'s pilot chair while DOCKED (look + click)', 'dockseat', ['docked', 'stood', 'sat'], (1, 2)),
    ('A2', 'A', 'get up while docked, sit again', 'dockseat', ['stood2', 'sat2'], (1, 2)),
    ('A3', 'A', 'sit after the ship UNDOCKED (the Hyperion case)', 'dockseat', ['undocked', 'stood3', 'sat3'], (1, 2)),
    ('A4', 'A', 'in space: up by the key, sit by look + click, up again', 'getup', ['stood', 'key_on_foot', 'sat', 'key_on_foot2'], (1, 2)),
    ('A6', 'A', "the chair by its OWN look + click (no interact-menu fallback): docked, again, after the undock", 'dockseat',
     ['sat_click', 'sat2_click', 'sat3_click'], (1, 2)),
    ('A7', 'A', "the interact menu's 'Take Command of Ship' (no chair click): docked, again, after the undock", 'dockmenu',
     ['sat', 'sat2', 'undocked', 'sat3'], (1, 2)),
    ('A8', 'A', "take the chair by talking to the NPC pilot in it ('take control' line)", None,
     'MANUAL: no scenario yet (needs a conversation-choice step: the number key on the main PC or a scripted choice)', (1, 2)),
    ('A5', 'A', "take the chair of another own-faction ship", None, 'MANUAL: no scenario yet (walk to another docked ship of the faction)', (1, 2)),
    ('A15', 'A', "the ship modification workbench at a wharf's corner (player 2, player 1 far away): the crosshair names it, the "
     "click opens its modify menu on the own docked ship, one mod installed from the own parts", 'bench',
     ['mod_bench', 'mod_aimed', 'mod_menu', 'mod_own', 'mod_done', 'inv_modpart_nividiumcrystallite'], (2,)),
    ('A16', 'A', "a crafting bench at a wharf's corner (player 2, player 1 far away): the crosshair names it, the click opens the "
     "crafting menu, one item crafted into the own inventory", 'bench', ['craft_bench', 'craft_aimed', 'craft_menu', 'craft_done', 'inv_inv_neuralstimulator'], (2,)),
    ('A17', 'A', 'A15 and A16 for player 1 (player 2 far away): the control', 'bench_p1', None, (1,)),
    ('A18', 'A', "the workaround: player 1's workbench at the wharf offers player 2's docked ship", 'bench_wa', ['mod_menu', 'others_listed'], (1,)),
    ('B1', 'B', 'walk to the pad, ride to Trader\'s Corner, aim at a person (15 m) and click: the conversation is the player\'s', 'talk',
     ['at_pad', 'travelled', 'near', 'aimed', 'clicked', 'talk', 'talked'], (1, 2)),
    ('B2', 'B', 'item trader: comm, its wares, buy one piece (own inventory)', 'trader', None, (1, 2)),
    ('B3', 'B', 'faction representative: comm, buy a blueprint and a licence', 'reps', None, (1, 2)),
    ('B6', 'B', 'faction representative: SEVEN blueprints selected together, bought in one Confirm', 'reps_b7', None, (1, 2)),
    ('B7', 'B', 'faction representative: three blueprints selected together, bought in one Confirm', 'reps_b3', None, (1, 2)),
    ('B8', 'B', 'faction representative: one blueprint, then one more in a second Confirm (control)', 'reps_ctl', None, (1, 2)),
    ('B9', 'B', 'faction representative: player 1 alone buys (price paid once)', 'reps_p1', None, (1,)),
    ('B10', 'B', 'faction representative: player 2 alone buys (price paid once)', 'reps_p2', None, (2,)),
    ('B4', 'B', "another player's menus (Escape, map) keep player 1's conversation", 'convmenu', None, (1, 2)),
    ('B5', 'B', 'dialogue choices by the mouse and by number keys; walking while another player talks', None,
     'MANUAL: hardware mouse/keyboard input (the replay enters below the input capture)', (1, 2)),
    ('C5', 'C', 'spacesuit out and back to the own ship', 'getup', ['suit', 'home'], (1, 2)),
    ('C1', 'C', "the map's Teleport onto an own ship and the other player's ship (one-call open + click: the stock menu "
     "closes when the cursor leaves it)", 'teleport', None, (1, 2)),
    ('C2', 'C', 'Shift+D onto an own ship in internal storage (X4 brings it out on both clients, then the trip)', 'fasttravel', None, (1, 2)),
    ('C6', 'C', 'station transporter: walk onto the pad, 3 trips in a row by look + click + Travel to, each from the booth '
     'the last one arrived at; both players at the same booths', 'rooms3', ['walked', 'menu', 'travelled', 'trip2', 'trip3'], (1, 2)),
    ('C7', 'C', 'station transporter 3 trips in a row as C6, the players far apart (player 1 at another station)', 'rooms3apart',
     ['walked', 'menu', 'travelled', 'trip2', 'trip3'], (1, 2)),
    ('C8', 'C', "station transporter to a room and back to the own ship's dock area (the row of its docking bay), own "
     "companies: the player arrives in that dock area and stands (0.27.1: player 2 fell through the floor)", 'roomshome',
     ['walked', 'menu', 'travelled', 'menu2', 'travel2', 'stands_h1', 'stands_h2'], (1, 2)),
    ('C9', 'C', 'own companies: player 2 steps out of its docked ship (its NPC pilot aboard): the ship stays docked, no '
     'Undock order, 600 ticks (0.27.1: it flew off the pad); player 1 the same', 'shipstays', ['out', 'shipstays'], (1, 2)),
    ('C9C', 'C', "C9's control in coop: the ship stays", 'shipstays_c', ['out', 'shipstays'], (1, 2)),
    ('E1', 'E', "player 2 switches off 'NPC awaiting orders', player 1's ship arrives: the setting is the session's, no hail on one PC only", 'notifyhail', None, (1, 2)),
    ('E2', 'E', "the same with the box left on (the control): the hail on both clients", 'notifyhail_b', None, (1, 2)),
    ('E3', 'E', "E1, then player 1 switches it on again and the ship arrives once more", 'notifyhail_re', None, (1, 2)),
    ('E7', 'E', 'construction-built modules equal on both clients: every simulation equipment walk (SLOT_WALK_ROW ui=0) with the same '
     'key, ordinal, draws and elements on both, in sync while one client\'s UI runs the walk', 'slotwalk', None, (1,)),
    ('E7C', 'E', 'E7\'s control: the walk on the thread\'s word (native_gate_slot_walk=false)', 'slotwalk_c', None, (1,)),
]
ROW_NAMES = {'A': 'ON FOOT', 'B': 'TALK', 'C': 'MOVE', 'D': 'FLY', 'E': 'WORLD', 'F': 'SESSION'}
CHECK = re.compile(r'^(\w[\w ]*?)\s+(ok|FAIL|note) (.*)$')     # name (%-9s, 'in sync' has a space), state, detail
WHO = re.compile(r'\b(?:player|client) (\d)\b')


def git(*args, cwd=ROOT):
    return subprocess.run(['git', '-c', 'gc.auto=0', *args], cwd=str(cwd), capture_output=True, text=True)


def kit_info(kit, commit=None):
    kit = Path(kit).resolve()
    text = (Path(kit) / 'KIT.txt').read_text(encoding='utf-8', errors='replace')
    checkout = re.search(r'^checkout\s+(\w+)', text, re.M)
    release = re.search(r'^release\s+(\S+)', text, re.M)
    dll = Path(kit) / 'native/x4lan_gate_64.dll'
    if not dll.is_file():
        raise SystemExit('no native/x4lan_gate_64.dll in %s' % kit)
    want = commit or (checkout.group(1) if checkout else None)
    full = git('rev-parse', '--verify', '%s^{commit}' % want).stdout.strip() if want else ''
    if not full:
        raise SystemExit('checkout %s of %s is not in this repository: give --commit (the internal commit of the same source)' % (want, kit))
    return dict(commit=full, release=release.group(1) if release else full[:12], dll=dll, kit=str(kit))


def tree_for(commit):
    tree = LOCAL / 'fm-trees' / commit[:12]
    if not (tree / 'tools/dev/action_tests.py').is_file():
        out = git('worktree', 'add', '--detach', str(tree), commit)
        if out.returncode:
            raise SystemExit('worktree for %s: %s' % (commit[:12], out.stderr[-400:]))
    rig_patch(tree)
    return tree


RIG_MARK = '-- feature matrix rig: aim only'
# The closing-search aim (tools/dev/fm_rig_aim.lua): copied into the tree as a mission-bot file, so the overlay's bot file
# list (native_gate_defaults.bot_files: native_gate_bot_*.lua in name order) loads it after native_gate_bot_suit_seat.lua.
AIM_LUA, AIM_AS = DEV / 'fm_rig_aim.lua', 'native_gate_bot_zz_fm_aim.lua'
TALK_TICKS = 4200        # the walk-up talk's op ticks (3000 in the trees): the walk, the capped fines, then the search


def rig_patch(tree):
    """The REAL INPUT cells' one change to the build's TEST rig (tools/dev Lua, never part of a player's game): the seat
    look can stop at the aim (op fm_aim true: X4's crosshair on the chair, no click), so that the click comes from the
    test client's window (tools/dev/fm_input_driver.py). Applied to the matrix's own disposable tree only. And the aim
    itself: the seat look and the walk-up talk's last aim become the closing search of fm_rig_aim.lua."""
    (tree / 'tools/dev' / AIM_AS).write_bytes(AIM_LUA.read_bytes())
    bot = tree / 'tools/dev/native_gate_bot_suit_seat.lua'
    core = tree / 'tools/dev/native_gate_ui_replay_core.lua'
    text = bot.read_text(encoding='utf-8')
    if RIG_MARK not in text:
        old = '   look.seat = seat\n   click(1)\n'
        if text.count(old) != 1:
            raise SystemExit('rig patch: the seat look of %s is not the known one' % bot)
        text = text.replace(old, "   look.seat = seat\n   if M.FM_AIM_ONLY then %s\n    finish('aimed')\n    return 'suit_seat aimed id=' .. seat.id .. ' connection=' .. seat.connection\n   end\n   click(1)\n" % RIG_MARK)
        bot.write_text(text, encoding='utf-8', newline='\n')
    # The walk-up talk's chain waited on the Lua pattern '^talk_(result|failed)': Lua has no alternation, so it never
    # matched, the step ran out ('talk:never'), the conversation was never read ('talked: no row') and player 1 kept the
    # person while player 2 came (possible=false). Every build's tree had it (measured: v5 and tip runs of 13 Dec).
    tests = tree / 'tools/dev/action_tests.py'
    text = tests.read_text(encoding='utf-8')
    # its report read the conversation's owner only at the row's start; the row begins with 'armed=..' (tip, 13 Dec)
    old_owner = "owned = last_answer(c, 'talked', 'owner=%d ' % k)"
    if old_owner in text:
        text = text.replace(old_owner, "owned = next((r for r in reversed(c['steps'].get('talked', [])) if r['ok'] and (' owner=%d ' % k) in ' ' + r['text']), None)")
        tests.write_text(text, encoding='utf-8', newline='\n')
    old = "('talk', 'until', '^talk_(result|failed)', 'person_talk'"
    if old in text:
        text = text.replace(old, "('talk', 'until', '^talk_[af][ia][mi]' if a.aim_only else '^talk_[rf][ea][si]', 'person_talk'")
        tests.write_text(text, encoding='utf-8', newline='\n')
    text = sync_patch(text)
    tests.write_text(text, encoding='utf-8', newline='\n')
    old = "'person_talk', a.metres, 3000)"
    if old in text:
        text = text.replace(old, "'person_talk', a.metres, %d)" % TALK_TICKS)
        tests.write_text(text, encoding='utf-8', newline='\n')
    crew_patch(tree)
    text = core.read_text(encoding='utf-8')
    if RIG_MARK not in text:
        old = "  elseif op=='seat_look' then\n"
        if text.count(old) != 1:
            raise SystemExit('rig patch: no single seat_look op in %s' % core)
        text = text.replace(old, "  elseif op=='fm_aim' then call=function() %s\n    local B=X4LAN_MISSION_BOT\n    if not B then return 'fm_aim no_bot' end\n    B.FM_AIM_ONLY=e[3] and true or nil\n    return 'fm_aim '..tostring(B.FM_AIM_ONLY) end\n" % RIG_MARK + old)
        core.write_text(text, encoding='utf-8', newline='\n')


SYNC_MARK = "# feature matrix rule: records compared up to the relay's last released tick"
SYNC_OLD = ("    _, mismatch, _ = rig.relay_state(run_dir)\n    if all(parts):\n        differ = {}\n"
            "        both = sorted(set(parts[0]).intersection(*parts[1:]))\n")
SYNC_NEW = SYNC_OLD + (
    "        " + SYNC_MARK + " (main 13 Dec): a client\n"
    "        # steps a few ticks further locally while the session ends (the rc1 B1 run of 07:24: 'pilot' differed only at\n"
    "        # 21642.. after the relay's last tick 21640); those ticks are listed 'after end', not scored; a difference at or\n"
    "        # before that tick is a desync the relay missed (FAIL)\n"
    "        end = relay_released(run_dir)\n"
    "        tail = [t for t in both if end is not None and t > end]\n"
    "        both = [t for t in both if end is None or t <= end]\n"
    "        if tail:\n"
    "            late = sorted(n for n in parts[0][tail[0]] if n != 'hash' and any(parts[0][t].get(n) != o[t].get(n) for t in tail for o in parts[1:]))\n"
    "            getattr(check, 'note', lambda *a: None)('after end', \"ticks %d..%d logged after the relay's last released tick %d: not scored%s\" % (\n"
    "                tail[0], tail[-1], end, ('; they differ in ' + '+'.join(late)) if late else ''))\n")
SYNC_HELPER = (
    "def relay_released(run_dir):\n"
    "    \"\"\"The last tick the relay released: the larger of its last 'NATIVE_GATE tick=N' row and 'released=N'; None without\n"
    "    a relay log (then every tick both clients logged is compared).\"\"\"\n"
    "    path = Path(run_dir) / 'relay.log' if run_dir else None\n"
    "    if not path or not path.is_file():\n"
    "        return None\n"
    "    last = None\n"
    "    for line in path.read_text(encoding='utf-8', errors='replace').splitlines():\n"
    "        m = re.match(r'NATIVE_GATE tick=(\\d+)', line) or re.search(r'\\breleased=(\\d+)', line)\n"
    "        if m:\n"
    "            last = max(last or 0, int(m.group(1)))\n"
    "    return last\n"
    "\n"
    "\n"
    "def sync_check(")


def sync_patch(text):
    """action_tests.py's sync_check with the relay-end rule (SYNC_NEW): an older build tree's 'in sync' row then scores
    the records only up to the relay's last released tick; the text unchanged when it has the rule already."""
    if SYNC_MARK in text:
        return text
    if text.count(SYNC_OLD) != 1 or text.count('def sync_check(') != 1:
        raise SystemExit('rig patch: the sync check of action_tests.py is not the known one')
    return text.replace(SYNC_OLD, SYNC_NEW).replace('def sync_check(', SYNC_HELPER, 1)


CREW_MARK = 'CREW (apcrew)'
CREW2_MARK = 'CREW 2 (apcrewl)'
CREW2_BRANCH = (
    '     <do_if value="$Docks.count gt 0 and @event.param3.$crew == 2">\n'
    '      <!-- CREW 2 (apcrewl): the crewed ship made 4 km off the station and docked by its own NPC pilot (DockAndWait), so\n'
    '           X4 docks it at a pier as it docks any large ship (a ship made at a pier dock is not docked for X4: isdocked\n'
    '           false, 13 Dec) -->\n'
    '      <create_ship name="$Ship" macro="$Macro" zone="$Station.zone">\n'
    '       <owner exact="faction.player" overridenpc="true"/>\n'
    '       <pilot><select faction="faction.argon" tags="tag.aipilot"/></pilot>\n'
    '       <position x="$Station.position.x + 4km" y="$Station.position.y + 500m" z="$Station.position.z + 1km"/>\n'
    '      </create_ship>\n'
    '      <do_if value="@$Ship.isoperational">\n'
    '       <create_order object="$Ship" id="\'DockAndWait\'" immediate="true">\n'
    '        <param name="destination" value="$Station"/>\n'
    '        <param name="dockfollowers" value="false"/>\n'
    '        <param name="noattackresponse" value="true"/>\n'
    '       </create_order>\n'
    '      </do_if>\n'
    '     </do_if>\n')


def crew_patch(tree):
    """The crewed ship of the apcrew cell (D3) in a build's TEST rig that has not got it (trees before it): the fixture
    elev_ship's sixth value CREW makes the ship with an NPC pilot of its own (MD ElevShip's <pilot>), as in
    tools/dev/native_gate_ui_replay.xml since contrib/ferrite-ap-10. Applied to the matrix's own disposable tree only."""
    md = tree / 'tools/dev/native_gate_ui_replay.xml'
    core = tree / 'tools/dev/native_gate_ui_replay_core.lua'
    text = md.read_text(encoding='utf-8')
    if CREW_MARK not in text:
        old = ('     <do_if value="$Docks.count gt 0">\n'
               '      <create_ship name="$Ship" macro="$Macro" dock="$Docks.{1}">\n'
               '       <owner exact="faction.player" overridenpc="true"/>\n'
               '      </create_ship>\n'
               '     </do_if>\n')
        if text.count(old) != 1:
            raise SystemExit('crew patch: the ElevShip cue of %s is not the known one' % md)
        new = ('     <do_if value="$Docks.count gt 0 and @event.param3.$crew">\n'
               '      <!-- %s: the ship with an NPC pilot of its own -->\n'
               '      <create_ship name="$Ship" macro="$Macro" dock="$Docks.{1}">\n'
               '       <owner exact="faction.player" overridenpc="true"/>\n'
               '       <pilot><select faction="faction.argon" tags="tag.aipilot"/></pilot>\n'
               '      </create_ship>\n'
               '     </do_if>\n'
               '     <do_elseif value="$Docks.count gt 0">\n'
               '      <create_ship name="$Ship" macro="$Macro" dock="$Docks.{1}">\n'
               '       <owner exact="faction.player" overridenpc="true"/>\n'
               '      </create_ship>\n'
               '     </do_elseif>\n') % CREW_MARK
        md.write_text(text.replace(old, new), encoding='utf-8', newline='\n')
    text = md.read_text(encoding='utf-8')
    if CREW2_MARK not in text:
        # CREW 2 (apcrewl): the crewed large ship docked at a pier by its own NPC pilot, as in tools/dev/native_gate_ui_replay.xml
        # since contrib/ferrite-ap-11
        heads = ('     <do_if value="$Docks.count gt 0 and @event.param3.$crew">\n',
                 '      </create_ship>\n     </do_if>\n     <do_elseif value="$Docks.count gt 0">\n')
        if any(text.count(h) != 1 for h in heads):
            raise SystemExit('crew patch: the crewed ElevShip branch of %s is not the known one' % md)
        text = text.replace(heads[0], CREW2_BRANCH + heads[0].replace('<do_if ', '<do_elseif '))
        text = text.replace(heads[1], '      </create_ship>\n     </do_elseif>\n     <do_elseif value="$Docks.count gt 0">\n')
        md.write_text(text, encoding='utf-8', newline='\n')
    text = core.read_text(encoding='utf-8')
    if 'function K.hyp_bridge(' in text and "elseif op=='tick_at'" in text and 'crew=e[6]' in text:
        return
    # (old, new) pairs: the fixture's CREW value; the way aboard: the station's transporter onto a ship docked at another
    # dock of the same station (a pier: the docked menu's Go to Ship lists only its own dock's ships), K.hyp_claim's way
    # with the ship given (op crew_board SHIP, scoped: this client's own player)
    edits = [
        ('station=tools.saved_lua(e[4]),macro=e[5]})', 'station=tools.saved_lua(e[4]),macro=e[5],crew=e[6]})'),
        ('function K.hyp_claim(tools)\n', 'function K.hyp_claim(tools,key)   -- key: a ship of a test op (crew_board), else the mission\'s\n'),
        (' local hyp\n for i=1,tonumber(env.GetNumMissions()) or 0 do\n',
         ' local hyp=key and id(K.ship_digits(tools,key)) or nil\n for i=1,(not key) and tonumber(env.GetNumMissions()) or 0 do\n'),
        ("  elseif op=='hyp_claim' then call=function() return K.hyp_claim(tools) end\n",
         "  elseif op=='hyp_claim' then call=function() return K.hyp_claim(tools) end\n"
         "  -- Test only (apcrew, scoped): {tick,'crew_board',SHIP}: one step of this client's player's way aboard SHIP docked at\n"
         "  -- the station its own ship is docked at (K.hyp_claim: get up, then the station's transporter to that ship's bridge).\n"
         "  elseif op=='crew_board' then call=function() return K.hyp_claim(tools,e[3]) end\n"),
        ('function K.goto_ship(tools,slot)\n', 'K.SCOPED.crew_board=true\nfunction K.goto_ship(tools,slot)\n'),
        # crew_board: the player stands on the station's floor already (it got up and stepped out of its small ship
        # backwards); standing in a small ship's cockpit room is no seat
        ("  if tonumber(C.GetContextByClass(player,'cockpit',false))~=0 then\n",
         "  if not key and tonumber(C.GetContextByClass(player,'cockpit',false))~=0 then\n"),
    ]
    # apcrewl's bridge step (crew_board aboard a large ship: its own transporter to the bridge, K.hyp_bridge) and the
    # chains' meeting op tick_at, as in this file's own tree since contrib/ferrite-ap-12 (the text taken from there)
    own = (DEV / 'native_gate_ui_replay_core.lua').read_text(encoding='utf-8').replace('\r\n', '\n')
    start, end = own.find('-- Test only (crew_board aboard the ship already)'), own.find('function K.ship_digits(tools,key)\n')
    tick_at = own.find("  -- Test only (read only): {tick,'tick_at',T}")
    if min(start, end, tick_at) < 0:
        raise SystemExit('crew patch: K.hyp_bridge / tick_at not found in %s' % DEV)
    tick_at = own[tick_at:own.index('\n', own.index("elseif op=='tick_at'", tick_at)) + 1]
    edits += [
        (" if plain(aboard)==plain(hyp) then return 'hyp_claim result=aboard ship='..plain(hyp) end\n",
         " if plain(aboard)==plain(hyp) then\n  if key then return K.hyp_bridge(tools,hyp,plain) end\n  return 'hyp_claim result=aboard ship='..plain(hyp)\n end\n"),
        ('function K.ship_digits(tools,key)\n', own[start:end] + 'function K.ship_digits(tools,key)\n'),
        ("  elseif op=='crew_board' then call=function() return K.hyp_claim(tools,e[3]) end\n",
         "  elseif op=='crew_board' then call=function() return K.hyp_claim(tools,e[3]) end\n" + tick_at),
    ]
    changed = False
    for old, new in edits:
        if new in text:
            continue
        if text.count(old) != 1:
            raise SystemExit('crew patch: %r is not single in %s' % (old[:40], core))
        text, changed = text.replace(old, new), True
    if changed:
        core.write_text(text, encoding='utf-8', newline='\n')


def action_tests(tree, argv, log):
    """action_tests.py of the build's tree with this file's scenarios added (subcommand _at)."""
    cmd = [sys.executable, '-B', str(Path(__file__).resolve()), '_at', str(tree)] + [str(x) for x in argv]
    with open(log, 'a', encoding='utf-8') as out:
        out.write('\n$ %s\n' % ' '.join(cmd))
        out.flush()
        return subprocess.run(cmd, cwd=str(tree), stdout=out, stderr=subprocess.STDOUT).returncode


def laptop(argv, log, timeout_s=None):
    cmd = [sys.executable, '-B', str(Path(__file__).resolve()), '_lr'] + [str(x) for x in argv]
    with open(log, 'a', encoding='utf-8') as out:
        out.write('\n$ %s\n' % ' '.join(cmd))
        out.flush()
        try:
            return subprocess.run(cmd, cwd=str(ROOT), stdout=out, stderr=subprocess.STDOUT, timeout=timeout_s).returncode
        except subprocess.TimeoutExpired:
            out.write('TIMEOUT after %s s\n' % timeout_s)
            return 124


def run_one_main(info, key, label, work, log):
    """One scenario run on a MAIN-PC pair (FM_MAIN): x4ls play of the build's tree on this PC, the input driver with real
    input (--machine main) and the mute watcher beside it; returns (status, checks, run_dir, tag)."""
    spec = RUNS[key]
    tree = tree_for(info['commit'])
    tag = 'fm-%s-%s-%s' % (label, key, time.strftime('%H%M%S'))
    if USER_PLAYING.exists():
        return 'ERROR', [('main', 'FAIL', 'USER-PLAYING.txt exists: no X4 on the main PC', None)], None, tag
    overlay_dir = work / 'push' / tag / tag
    rc = action_tests(tree, ['run', spec['scenario'], *spec['args'], '--snapshot', SNAPSHOT, '--gate-dll', info['dll'],
                             '--minutes', spec['minutes'], '--overlay-only', overlay_dir], log)
    if rc or not (overlay_dir / 'overlay').is_dir():
        return 'ERROR', [('overlay', 'FAIL', 'action_tests --overlay-only exit %s' % rc, None)], None, tag
    sys.path.insert(0, str(DEV))
    import laptop_run                     # noqa: E402
    quiet = 0x08000000 | 0x00004000          # CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS (the X4 inherit it)
    out = open(log, 'a', encoding='utf-8')
    started = time.time()
    driver = None
    if spec.get('input'):
        driver = subprocess.Popen([sys.executable, '-B', str(DEV / 'fm_input_driver.py'), '--lanes', LANES, '--profiles', PROFILES,
                                   '--machine', 'main', '--minutes', str(JOB_MIN + 3), '--log', str(work / ('%s-driver.log' % tag))],
                                  stdout=out, stderr=subprocess.STDOUT, creationflags=quiet)
    mute = laptop_run.start_mute(work / 'push' / tag, [LANES])
    secs = spec['minutes'] * 60 + 240
    env = dict(os.environ, X4LS_FIRST_PROFILE=str(MAIN_FIRST), X4LS_DLC_OFF='')
    cmd = [sys.executable, '-B', str(tree / 'tools/x4ls.py'), 'play', '--overlay', str(overlay_dir / 'overlay'),
           '--snapshot', str(overlay_dir / 'session-save.xml.gz'), '--clients', '2', '--net-delay', str(NET_DELAY),
           '--close-when-over', '--never-focus', '--size', '1280x720', '--timeout', str(secs), '--display', '3',
           '--lanes', LANES, '--port', str(RELAY_PORT)]
    out.write('\n$ %s\n' % ' '.join(cmd))
    out.flush()
    try:
        rc = subprocess.run(cmd, cwd=str(tree), env=env, stdout=out, stderr=subprocess.STDOUT, creationflags=quiet,
                            timeout=(JOB_MIN + 1) * 60).returncode
    except subprocess.TimeoutExpired:
        rc = 124
    finally:
        for proc in (driver, mute):
            if proc and proc.poll() is None:
                proc.terminate()
    runs = sorted((p.parent for root in (tree / '.local', Path(LANES)) if root.is_dir() for p in root.rglob('summary.json')
                   if p.stat().st_mtime > started), key=lambda d: (d / 'summary.json').stat().st_mtime)
    if not runs:
        return 'ERROR', [('run', 'FAIL', 'no run folder with a summary.json (x4ls play exit %s)' % rc, None)], None, tag
    run_dir = runs[-1]
    logs = [run_dir / ('client%d' % k) / 'engine-output.log' for k in (1, 2)]
    if not all(p.is_file() for p in logs):
        return 'ERROR', [('logs', 'FAIL', 'client logs missing in %s' % run_dir, None)], run_dir, tag
    report_log = work / ('%s-report.txt' % tag)
    if report_log.exists():
        report_log.unlink()
    action_tests(tree, ['report', spec['scenario'], *spec['args'], *logs, '--run', run_dir], report_log)
    return 'DONE', read_report(report_log), run_dir, tag


def run_one(info, key, label, work, log):
    """One scenario run on the second PC (a MAIN-PC pair when FM_MAIN is set); returns (status, checks, run_dir, tag)."""
    if MAIN_PAIR:
        return run_one_main(info, key, label, work, log)
    spec = RUNS[key]
    tree = tree_for(info['commit'])
    tag = 'fm-%s-%s-%s' % (label, key, time.strftime('%H%M%S'))
    if ("name = '%s'" % spec['scenario']) not in (tree / 'tools/dev/action_tests.py').read_text(encoding='utf-8') + (DEV / 'feature_matrix_scenarios.py').read_text(encoding='utf-8'):
        return 'ABSENT', [('scenario', 'note', 'scenario %s is not in the tree of %s' % (spec['scenario'], info['commit'][:12]), None)], None, tag
    stage = work / 'push' / tag
    overlay_dir = stage / tag
    rc = action_tests(tree, ['run', spec['scenario'], *spec['args'], '--snapshot', SNAPSHOT, '--gate-dll', info['dll'],
                             '--minutes', spec['minutes'], '--overlay-only', overlay_dir], log)
    if spec.get('input') and (overlay_dir / 'overlay').is_dir():   # the window-input driver and its two input tools beside the overlay
        for f in ('fm_input_driver.py', 'ui_window_input.py', 'ui_clicks.py'):
            (overlay_dir / f).write_bytes((DEV / f).read_bytes())
        rw = ('C:/x4mp/%s/save/%s' % (remote_name(info), tag)).replace('/', '\\')
        (overlay_dir / 'driver.cmd').write_text('@"%s" "%s\\fm_input_driver.py" --lanes %s --profiles %s --machine %s --minutes %d --log "%s\\driver.log"\r\n'
                                                % (REMOTE_PYTHONW.replace('\\\\', '\\'), rw, LANES, PROFILES, 'second', JOB_MIN + 3, rw), encoding='ascii')
    if rc or not (overlay_dir / 'overlay').is_dir():
        return 'ERROR', [('overlay', 'FAIL', 'action_tests --overlay-only exit %s' % rc, None)], None, tag
    name = remote_name(info)
    common = ['--machine', MACHINE, '--slot', SLOT, '--name', name, '--lanes', LANES]
    for attempt in range(3):             # a refused connection: laptop_run waits 5 minutes per try itself (run_ssh)
        with push_lock():                # several pairs push to the second PC: one push at a time
            pushed = laptop(['push', '--machine', MACHINE, '--name', name, '--commit', info['commit'], '--dll', info['dll'], '--save', stage], log, 3600)
        if not pushed:
            break
        time.sleep(300)
    if pushed:
        return 'ERROR', [('push', 'FAIL', 'laptop_run push failed (see %s)' % log, None)], None, tag
    out = work / 'runs' / tag
    remote = 'C:/x4mp/%s/save/%s' % (name, tag)
    rwin = remote.replace('/', '\\')
    if spec.get('input'):
        remote_cmd('schtasks /Create /TN fm-input-%s /TR "%s\\driver.cmd" /SC ONCE /SD 01/01/2020 /ST 00:00 /IT /F && schtasks /Run /TN fm-input-%s' % (PAIR_NAME, rwin, PAIR_NAME), log)
    secs = spec['minutes'] * 60 + 240
    rc = laptop(['x4ls', *common, '--clients', '2', '--game', GAME, '--env', 'X4LS_DLC_OFF=', '--full-render', '--tag', tag,
                 '--lock-name', ROOT.name, '--lock-what', 'feature matrix %s' % tag, '--timeout-min', JOB_MIN,
                 '--poll-s', 15, '--fetch-max-mb', 90, '--fetch-pack', '--out', out, *HEAD_SHAKE, '--',
                 'play', '--overlay', remote + '/overlay', '--snapshot', remote + '/session-save.xml.gz', '--clients', '2',
                 '--net-delay', NET_DELAY, '--close-when-over', '--never-focus', '--size', '1280x720', '--timeout', secs],
                log, (JOB_MIN + 30) * 60)        # room for laptop_run's 5-minute waits after a refused connection
    laptop(['stop', *common], log, 1500)
    if spec.get('input'):
        # one connection: the task ended and deleted, the driver's log read
        got = remote_cmd('schtasks /End /TN fm-input-%s >nul 2>&1 & schtasks /Delete /TN fm-input-%s /F >nul 2>&1 & type %s\\driver.log' % (PAIR_NAME, PAIR_NAME, rwin), log)
        (work / ('%s-driver.log' % tag)).write_text(got, encoding='utf-8')
    runs = sorted(p.parent for p in out.rglob('summary.json'))
    if not runs:
        return 'ERROR', [('run', 'FAIL', 'no fetched run (laptop_run x4ls exit %s)' % rc, None)], None, tag
    run_dir = runs[-1]
    logs = [run_dir / ('client%d' % k) / 'engine-output.log' for k in (1, 2)]
    if not all(p.is_file() for p in logs):
        return 'ERROR', [('logs', 'FAIL', 'client logs missing in %s' % run_dir, None)], run_dir, tag
    report_log = work / ('%s-report.txt' % tag)
    if report_log.exists():
        report_log.unlink()
    action_tests(tree, ['report', spec['scenario'], *spec['args'], *logs, '--run', run_dir], report_log)
    return 'DONE', read_report(report_log), run_dir, tag


class push_lock:
    """A lock folder on this PC around a push (stale after 35 minutes: a push is capped at 30)."""
    PATH = LOCAL / 'fm_push.lock'

    def __enter__(self):
        while True:
            try:
                self.PATH.mkdir()
                return self
            except FileExistsError:
                try:
                    if time.time() - self.PATH.stat().st_mtime > 35 * 60:
                        self.PATH.rmdir()
                        continue
                except OSError:
                    pass
                time.sleep(5)

    def __exit__(self, *exc):
        try:
            self.PATH.rmdir()
        except OSError:
            pass


def merge_results(dirs):
    """One build's results from several folders (one per pair): per cell and player the entry of the latest run (the
    run tag ends in its start time HHMMSS)."""
    merged = None
    def when(v):
        m = re.search(r'-(\d{6})$', v.get('run') or '')
        return m.group(1) if m else ''
    for d in dirs:
        path = Path(d) / 'results.json'
        if not path.is_file():
            continue
        r = json.loads(path.read_text(encoding='utf-8'))
        if merged is None:
            merged = dict(r, cells={}, runs={})
        for cid, players in r['cells'].items():
            for k, v in players.items():
                old = merged['cells'].setdefault(cid, {}).get(k)
                if old is None or when(v) >= when(old):
                    merged['cells'][cid][k] = v
        merged['runs'].update({'%s:%s' % (Path(d).name, k): v for k, v in r['runs'].items()})
    return merged


def read_report(report_log):
    checks = []
    for line in Path(report_log).read_text(encoding='utf-8', errors='replace').splitlines():
        m = CHECK.match(line)
        if m and m.group(2) != 'note':
            who = WHO.search(m.group(3))
            checks.append((m.group(1), m.group(2), m.group(3)[:1500], int(who.group(1)) if who else None))
    return checks


BY_CLICK = {'A1': 'sat_click', 'A2': 'sat2_click', 'A3': 'sat3_click'}   # the action chair cells: seated by the click or the menu


def cell_result(cell, status, checks, tag):
    cid, row, feature, key, names, players = cell
    out = cell_result0(cell, status, checks, tag)
    # the rig's aim gave up (fm_rig_aim.lua 'aim_failed': the crosshair never named the person): nothing is known of the
    # feature, so the cell is RIG, never FAIL (main's rule, 13 Dec); a FAIL after a good aim stays a FAIL
    for k, v in out.items():
        aimed = next((c for c in checks if c[0] == 'aimed' and c[3] == k), None)
        if v['result'] == 'FAIL' and aimed and aimed[1] == 'FAIL' and 'aim_failed' in aimed[2]:
            v.update(result='RIG', why='RIG: the rig did not aim (aim_failed): ' + v['why'])
    if cid == 'A6':
        # a stage whose looks did not click the seat TWICE says nothing about the chair's click (reads=none, or the
        # crosshair named X4's own pilot 'Talk@..'; the first click on a chair X4's pilot holds only sends the pilot
        # away, for player 1 too): RIG; a FAIL needs two clicks on the seat that did not seat the player
        for k, v in out.items():
            if v['result'] != 'FAIL':
                continue
            real = []
            for stage in ('sat', 'sat2', 'sat3'):
                click = next((c for c in checks if c[0] == stage + '_click' and c[3] == k), None)
                sat = next((c for c in checks if c[0] == stage and c[3] == k), None)
                if click and click[1] == 'FAIL' and sat and sat[2].count('seat_look result=clicked') >= 2:
                    real.append(stage)
            if not real:
                v.update(result='RIG', why="RIG: the rig's looks clicked the seat fewer than twice at each failed stage; " + v['why'])
            else:
                v['why'] = 'the seat was clicked twice and the player not seated at %s; ' % ', '.join(real) + v['why']
    if cid in BY_CLICK and key == 'dockseat':
        for k, v in out.items():
            c = next((c for c in checks if c[0] == BY_CLICK[cid] and c[3] == k), None)
            if v['result'] == 'PASS' and c:
                v['how'] = 'by click' if c[1] == 'ok' else 'by Take Command'
            elif v['result'] == 'PASS':      # a run before A6: the sat check names the menu step's answers
                sat = next((c for c in checks if c[0] == BY_CLICK[cid].replace('_click', '') and c[3] == k), None)
                if sat and 'seat_menu result=performed' in sat[2]:
                    v['how'] = 'by Take Command'
                elif sat and 'seat_menu result=seated' in sat[2]:
                    v['how'] = 'by click'
    return out


def cell_result0(cell, status, checks, tag):
    cid, row, feature, key, names, players = cell
    out = {}
    for k in players:
        if status == 'ABSENT':
            out[k] = dict(result='NOT RUN', run='', why=checks[0][2] if checks else status)
            continue
        if status != 'DONE':
            out[k] = dict(result='ERROR', run=tag, why=checks[0][2] if checks else status)
            continue
        mine = [c for c in checks if c[3] == k and (names is None or c[0] in names)]
        session = [c for c in checks if c[3] is None]
        missing = [n for n in (names or []) if not any(c[0] == n for c in mine)]
        bad = [c for c in mine + session if c[1] == 'FAIL']
        if not mine and names is None:
            missing = ['(no check of player %d)' % k]
        result = 'FAIL' if bad or missing else 'PASS'
        why = '; '.join(['%s: %s' % (c[0], c[2][:160]) for c in bad[:2]] + ['missing %s' % n for n in missing])
        out[k] = dict(result=result, run=tag, why=why)
    return out


INPUT_AIM = {'A1i': 'sat', 'A2i': 'sat2', 'A3i': 'sat3'}   # the chair's window click needs the rig's aim on the seat first


def input_result(twin, status, checks, tag, machine=MACHINE):
    out = cell_result(twin, status, checks, tag)
    cid = twin[0] + 'i'
    if cid in INPUT_AIM:
        for k, v in out.items():
            sat = next((c for c in checks if c[0] == INPUT_AIM[cid] and c[3] == k), None)
            undock = next((c for c in checks if c[0] == 'undocked' and c[3] == k), None)
            if v['result'] != 'FAIL' or not sat:
                continue
            if cid == 'A3i' and undock and undock[1] == 'FAIL' and 'occupied=0 ' in undock[2] + ' ' and sat[1] == 'ok':
                v.update(result='RIG', why='RIG: the player was not seated at the undock (the stage before), so this stage ran docked; it sat by the click there; ' + v['why'])
            elif sat[1] == 'FAIL' and sat[2].count('result=aimed') < 2:
                # the first click on a chair X4's own pilot holds only sends the pilot away: a FAIL needs two aimed clicks
                v.update(result='RIG', why="RIG: the rig's look aimed at the seat fewer than twice, so fewer than two window clicks hit it; " + v['why'])
    if machine != 'main' and REAL_KEY_CHECKS & set(twin[4] or ()):     # a MAIN-PC pair (FM_MAIN) has MACHINE 'main'
        for v in out.values():
            if v['result'] != 'PASS':
                v.update(result='RIG', why=REAL_KEY_RIG + ('; ' + v['why'] if v.get('why') else ''))
    # The control: player 1 gets the same input in the same run. When NO player's input took effect, the input path (the
    # click's place, the window, the driver) is suspect before the game: RIG until a control passes (main's rule, 13 Dec).
    if len(out) > 1 and all(v['result'] == 'FAIL' for v in out.values()):
        for v in out.values():
            v.update(result='RIG', why='RIG: no player\'s window input took effect (the control, player 1, failed too); ' + v['why'])
    return out


def table(results):
    lines = ['### %s (%s, commit %s)' % (results['label'], results['release'], results['commit'][:12]), '',
             '| cell | feature | p1 action | p1 input | p2 action | p2 input |', '|---|---|---|---|---|---|']
    for cell in CELLS:
        row = []
        for k in ('1', '2'):
            for cid in (cell[0], cell[0] + 'i'):
                c = (results['cells'].get(cid) or {}).get(k)
                if c:
                    row.append(' '.join(x for x in (c['result'], c.get('how') and '(%s)' % c['how'], c.get('run') or '') if x))
                else:
                    row.append('NOT RUN' if cid == cell[0] or cell[0] in INPUT else 'n/a')
        lines.append('| %s | %s | %s |' % (cell[0], cell[2], ' | '.join(row)))
    return '\n'.join(lines)


def compare(base, other):
    """Cells PASS on `base` and FAIL on `other`: the regressions."""
    out = []
    for cell in CELLS:
        for cid in (cell[0], cell[0] + 'i'):
            for k in ('1', '2'):
                a = (base['cells'].get(cid) or {}).get(k)
                b = (other['cells'].get(cid) or {}).get(k)
                if a and b and a['result'] == 'PASS' and b['result'] in ('FAIL', 'ERROR'):
                    out.append('%s player %s: %s: PASS on %s, %s on %s (%s)' % (cid, k, cell[2], base['label'], b['result'], other['label'], b['why'][:200]))
    return out


# The release gate: rows A and B, both kinds. One job = one runner call (one scenario run, ~21 min on a pair).
GATE_JOBS = [('A1,A2,A3,A6', 'action'), ('A1,A2,A3', 'input'), ('B1', 'action'), ('B1,B2,B5', 'input'),
             ('B2', 'action'), ('B3', 'action'), ('B4', 'action')]
GATE_ROWS = ('A', 'B')
# The input cells that need REAL input (SendInput): the main-PC half of the gate (the second PC's console is locked)
GATE_MAIN = {'B2i', 'B5i'}
GATE_SEPARATE = ("ALSO REQUIRED, NOT IN THIS COMMAND: (1) the feature matrix's main-PC half (real key / mouse cells: %s); "
                 "(2) the START CHECK with one host Resync in place on the packaged kit (the lobby flow, a live agent per "
                 "candidate); (3) the chair REPLAY row (journal replay of the recorded chair-after-undock failure on a "
                 "three-X4 slot: FAIL on the old DLL, PASS on the candidate)." % ', '.join(sorted(GATE_MAIN)))


def gate(a):
    """Every GATE_JOBS job on the given pairs (one worker per pair, jobs taken in turn), the results merged; exit 0 only when
    every gate cell PASSes on both players; 1 on any FAIL / ERROR; 2 when none failed but a cell is RIG / MANUAL / NOT RUN
    (the gate is then not passed: fix the rig, run again)."""
    import threading
    if a.machine == 'main':
        print('GATE INCOMPLETE: the main-PC half (%s) is not wired yet: it runs when main gives a main-PC pair.' % ', '.join(sorted(GATE_MAIN)))
        print(GATE_SEPARATE)
        return 2
    if a.from_results:          # the gate's jobs ran through the pair workers (.local/fm_worker.sh): the verdict only
        label = a.from_results
        work = LOCAL / 'fm' / (label + '-gate')
        work.mkdir(parents=True, exist_ok=True)
        log = open(work / 'gate.log', 'a', encoding='utf-8', buffering=1)
        merged = merge_results([LOCAL / 'fm' / label] + sorted((LOCAL / 'fm').glob(label + '@*')))
        if not merged:
            raise SystemExit('no results for %s' % label)
        return gate_verdict(merged, work, log, a.machine)
    info = kit_info(a.kit, a.commit)
    label = a.name or Path(a.kit).resolve().name
    work = LOCAL / 'fm' / (label + '-gate')
    work.mkdir(parents=True, exist_ok=True)
    pairs = [x for x in (a.pairs or DEFAULT_PAIR).split(';') if x.strip()]
    jobs = list(GATE_JOBS)
    lock = threading.Lock()
    log = open(work / 'gate.log', 'a', encoding='utf-8', buffering=1)

    def say(text):
        with lock:
            line = '%s %s' % (time.strftime('%H:%M:%S'), text)
            log.write(line + '\n')
            print(line, flush=True)

    def worker(n, pair):
        time.sleep(n * a.stagger_s)                  # the pushes of one build into one remote folder: one at a time
        name = pair.split('|')[4]
        while True:
            with lock:
                if not jobs:
                    return
                cells, kind = jobs.pop(0)
            say('%s: %s %s ...' % (name, cells, kind))
            cmd = [sys.executable, '-B', '-u', str(Path(__file__).resolve()), 'run', '--kit', info['kit'], '--commit', info['commit'],
                   '--name', label, '--cells', cells, '--kind', kind, '--out', str(work / name)]
            env = dict(os.environ, FM_PAIR=pair, PYTHONUTF8='1')
            with open(work / ('%s-runner-out.log' % name), 'a', encoding='utf-8') as out:
                rc = subprocess.run(cmd, cwd=str(ROOT), env=env, stdout=out, stderr=subprocess.STDOUT).returncode
            say('%s: %s %s exit %s' % (name, cells, kind, rc))

    if a.dry_run:
        print('gate %s commit %s on %d pair(s): %s' % (label, info['commit'][:12], len(pairs), GATE_JOBS))
        return 0
    say('GATE START %s (%s, commit %s) pairs %s' % (label, info['release'], info['commit'][:12], ', '.join(x.split('|')[4] for x in pairs)))
    threads = [threading.Thread(target=worker, args=(n, x)) for n, x in enumerate(pairs)]
    for th in threads:
        th.start()
    for th in threads:
        th.join()
    merged = dict(label=label, release=info['release'], commit=info['commit'], kit=info['kit'], cells={}, runs={})
    for sub in sorted(work.glob('*/results.json')):
        r = json.loads(sub.read_text(encoding='utf-8'))
        for cid, v in r['cells'].items():
            merged['cells'].setdefault(cid, {}).update(v)
        merged['runs'].update({'%s:%s' % (sub.parent.name, k): v for k, v in r['runs'].items()})
    return gate_verdict(merged, work, log, a.machine)


def gate_verdict(merged, work, log, machine):
    def say(text):
        line = '%s %s' % (time.strftime('%H:%M:%S'), text)
        log.write(line + '\n')
        print(line, flush=True)
    label = merged['label']
    (work / 'results.json').write_text(json.dumps(merged, indent=1), encoding='utf-8')
    md = table(merged)
    (work / 'table.md').write_text(md + '\n', encoding='utf-8')
    print(md)
    want = []
    for cell in CELLS:
        if cell[1] not in GATE_ROWS:
            continue
        kinds = {kind for cells, kind in GATE_JOBS if cell[0] in cells.split(',')}
        for kind in kinds:
            cid = cell[0] + ('i' if kind == 'input' else '')
            for k in cell[5]:
                got = (merged['cells'].get(cid) or {}).get(str(k)) or dict(result='NOT RUN', why='')
                want.append((cid, k, got['result'], got.get('why', '')))
    want = [w for w in want if w[0] not in GATE_MAIN]      # the main-PC half's cells
    failed = [w for w in want if w[2] in ('FAIL', 'ERROR')]
    open_ = [w for w in want if w[2] not in ('PASS', 'FAIL', 'ERROR')]
    for w in failed + open_:
        say('GATE %s %s player %d: %s' % (w[2], w[0], w[1], w[3][:220]))
    verdict = 'FAIL' if failed else 'INCOMPLETE' if open_ else 'PASS'
    say('GATE %s %s (%s half): %d cells, %d PASS, %d FAIL/ERROR, %d RIG/other' % (
        verdict, label, machine, len(want), len(want) - len(failed) - len(open_), len(failed), len(open_)))
    say(GATE_SEPARATE)
    return 1 if failed else 2 if open_ else 0


def main(argv=None):
    argv = sys.argv[1:] if argv is None else argv
    if argv[:1] == ['_at']:                   # action_tests.py of another tree, this file's scenarios added
        tree = Path(argv[1]).resolve()
        sys.path.insert(0, str(tree / 'tools/dev'))
        import action_tests as at             # noqa: E402  (the tree's own)
        sys.path.insert(0, str(DEV))
        import feature_matrix_scenarios       # noqa: E402
        feature_matrix_scenarios.register(at)
        return at.main(argv[2:])
    if argv[:1] == ['_lr']:                   # laptop_run.py with this matrix's slot (its own profiles and lanes)
        sys.path.insert(0, str(DEV))
        import laptop_run as lr               # noqa: E402
        original = lr.machine_config

        def config(name, *a, **kw):
            cfg = original(name, *a, **kw)
            if name == MACHINE:
                cfg['slots'][SLOT] = dict(profiles=PROFILES, lanes=LANES, relay_port=RELAY_PORT)
            return cfg
        lr.machine_config = config
        return lr.main(argv[1:])
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='command', required=True)
    sub.add_parser('list')
    r = sub.add_parser('run')
    r.add_argument('--kit', type=Path, required=True)
    r.add_argument('--commit', help="the source commit when the kit's checkout is not in this repository")
    r.add_argument('--rows', default='A,B,C,D,E,F')
    r.add_argument('--cells', help='only these cells, e.g. A1,A3')
    r.add_argument('--name', help='a label for the build (default: the kit folder)')
    r.add_argument('--kind', default='action,input', help="the cells' kinds: action (scripted, below the input capture), input (window input)")
    r.add_argument('--out', type=Path, help='results folder (default .local/fm/<label>)')
    r.add_argument('--dry-run', action='store_true', help='the runs it would make, nothing started')
    q = sub.add_parser('rescore', help="the cells again from a build's report files (after a change of the cell rules)")
    q.add_argument('folder', type=Path)
    g = sub.add_parser('gate', help='the release gate: rows A and B, both kinds, exit 0 only when every cell passes')
    g.add_argument('--kit', type=Path)
    g.add_argument('--from-results', metavar='LABEL', help="no runs: the verdict of LABEL's results (.local/fm/LABEL and LABEL@PAIR)")
    g.add_argument('--commit')
    g.add_argument('--name')
    g.add_argument('--pairs', help="pairs of the second PC, ';'-separated 'SLOT|PROFILES|LANES|RELAY_PORT|NAME' (default: pair 1, %s)" % DEFAULT_PAIR)
    g.add_argument('--stagger-s', type=int, default=330, help='seconds between the pairs\' starts (their pushes)')
    g.add_argument('--machine', choices=('second', 'main'), default='second',
                   help='second: the second PC half (action cells + window-click input cells); main: the real-input half')
    g.add_argument('--dry-run', action='store_true')
    m = sub.add_parser('merge', help="one build's results of every pair (.local/fm/LABEL and LABEL@PAIR) -> .local/fm/LABEL-all")
    m.add_argument('label')
    t = sub.add_parser('table')
    t.add_argument('results', nargs='+', type=Path)
    a = p.parse_args(argv)
    if a.command == 'list':
        for cell in CELLS:
            print('%-3s %-8s %-10s %s' % (cell[0], ROW_NAMES[cell[1]], cell[3] or 'MANUAL', cell[2]))
        return 0
    if a.command == 'rescore':
        path = a.folder / 'results.json'
        results = json.loads(path.read_text(encoding='utf-8'))
        for key, run in results['runs'].items():
            reports = sorted(a.folder.glob('fm-%s-%s-*-report.txt' % (results['label'], key)))
            if run['status'] != 'DONE' or not reports:
                continue
            tag = reports[-1].name[:-len('-report.txt')]
            run.update(checks=read_report(reports[-1]), tag=tag)
            for cell in CELLS:
                if cell[3] == key:
                    results['cells'][cell[0]] = {str(k): v for k, v in cell_result(cell, 'DONE', run['checks'], tag).items()}
                if INPUT.get(cell[0], (None,))[0] == key:
                    twin = cell[:3] + (key, INPUT[cell[0]][1]) + cell[5:]
                    results['cells'][cell[0] + 'i'] = {str(k): v for k, v in input_result(twin, 'DONE', run['checks'], tag).items()}
        path.write_text(json.dumps(results, indent=1), encoding='utf-8')
        md = table(results)
        (a.folder / 'table.md').write_text(md + '\n', encoding='utf-8')
        print(md)
        return 0
    if a.command == 'gate':
        return gate(a)
    if a.command == 'merge':
        dirs = [LOCAL / 'fm' / a.label] + sorted((LOCAL / 'fm').glob(a.label + '@*'))
        merged = merge_results(dirs)
        if not merged:
            raise SystemExit('no results for %s' % a.label)
        out = LOCAL / 'fm' / (a.label + '-all')
        out.mkdir(parents=True, exist_ok=True)
        (out / 'results.json').write_text(json.dumps(merged, indent=1), encoding='utf-8')
        md = table(merged)
        (out / 'table.md').write_text(md + '\n', encoding='utf-8')
        print('merged %s -> %s' % (', '.join(d.name for d in dirs if (d / 'results.json').is_file()), out / 'results.json'))
        return 0
    if a.command == 'table':
        res = [json.loads(Path(x).read_text(encoding='utf-8')) for x in a.results]
        for x in res:
            print(table(x) + '\n')
        for x in res[1:]:
            for line in compare(res[0], x) or ['no regression of %s against %s' % (x['label'], res[0]['label'])]:
                print(line)
        return 0
    info = kit_info(a.kit, a.commit)
    label = a.name or Path(a.kit).resolve().name
    rows = set(a.rows.upper().split(','))
    only = set(a.cells.upper().split(',')) if a.cells else None
    chosen = [c for c in CELLS if c[1] in rows and (only is None or c[0] in only)]
    kinds = set(a.kind.split(','))
    keys = [k for k in RUNS if ('action' in kinds and any(c[3] == k for c in chosen))
            or ('input' in kinds and any(INPUT.get(c[0], (None,))[0] == k for c in chosen))]
    if a.dry_run:
        print('build %s commit %s dll %s; runs: %s' % (label, info['commit'][:12], info['dll'], ', '.join(keys) or 'none'))
        return 0
    if not SNAPSHOT.is_file():
        raise SystemExit('the snapshot %s is missing (copy save_009.xml.gz, sha256 78163510...)' % SNAPSHOT)
    work = (a.out or LOCAL / 'fm' / label).resolve()      # absolute: the scenario runs in the build's tree
    work.mkdir(parents=True, exist_ok=True)
    path = work / 'results.json'
    results = json.loads(path.read_text(encoding='utf-8')) if path.is_file() else dict(label=label, cells={}, runs={})
    results.update(label=label, release=info['release'], commit=info['commit'], kit=info['kit'])
    for cell in chosen:
        if cell[3] is None:
            results['cells'][cell[0]] = {str(k): dict(result='MANUAL', run='', why=cell[4]) for k in cell[5]}
    log = work / 'runner.log'
    for key in keys:
        print('%s %s: %s ...' % (time.strftime('%H:%M:%S'), label, key), flush=True)
        status, checks, run_dir, tag = run_one(info, key, label, work, log)
        if path.is_file():              # the file again: a rescore or another run may have written it during this run
            fresh = json.loads(path.read_text(encoding='utf-8'))
            results['cells'] = dict(fresh.get('cells', {}), **{c: results['cells'][c] for c in results['cells'] if c not in fresh.get('cells', {})})
            results['runs'] = dict(fresh.get('runs', {}), **{r: results['runs'][r] for r in results['runs'] if r not in fresh.get('runs', {})})
        results['runs'][key] = dict(status=status, run_dir=str(run_dir) if run_dir else None, checks=checks, tag=tag)
        for cell in chosen:
            if cell[3] == key:
                results['cells'][cell[0]] = {str(k): v for k, v in cell_result(cell, status, checks, tag).items()}
            if INPUT.get(cell[0], (None,))[0] == key:
                twin = cell[:3] + (key, INPUT[cell[0]][1]) + cell[5:]
                results['cells'][cell[0] + 'i'] = {str(k): v for k, v in input_result(twin, status, checks, tag).items()}
        path.write_text(json.dumps(results, indent=1), encoding='utf-8')
        print('%s %s: %s %s' % (time.strftime('%H:%M:%S'), label, key, status), flush=True)
    md = table(results)
    (work / 'table.md').write_text(md + '\n', encoding='utf-8')
    print(md)
    bad = [c for v in results['cells'].values() for c in v.values() if c['result'] in ('FAIL', 'ERROR')]
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
