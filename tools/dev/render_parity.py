"""The differential render test 'render_parity': does a player 2..N see a spot as player 1 sees it?

    python tools/dev/render_parity.py run --gate-dll DLL [--session2 DIR] [--session3 DIR] [--locks] [--runs A,B,C]
    python tools/dev/render_parity.py report RESULTS_DIR              (no X4: the verdict again from a run's data)
    python tools/dev/render_parity.py plan VIEWER PLAYERS --session DIR   (the plans as the overlay gets them)
    python tools/dev/release_check.py render ...                      (the same, as a release check)

Why: on player 2's screen the user saw a slightly darker scene, ships not lit as they should be, less detail that grows
up close and quieter weapons of other ships. Drawing uses each client's own camera, but the simulation's camera-centred
content is anchored at view point 1 (player 1's ship) or the nearest player of a sector on every client
(determinism/attention/region_camera.h): the asteroid, debris and cloud fields around player 1 only (one region holder), mass
traffic and highways for view point 1 when both players share a sector, and short effects culled for view point 1.

What it does: the same graphics settings on every client (the launcher's test profile, music, speech and interface
volume 0 on every client, CLIENT_SETTINGS, so the meter hears the world's sounds and no player's story call or chime), and three sessions
of the Terran cadet start, each with its own viewer:
  A  player 1 (the viewer) at a set of fixed spots and poses, players 2..N 60 km to the side in the same sector;
  B  player 2 at exactly the same spots and poses on the same ticks, player 1 60 km away (the case of the anchor);
  C  player 3 the same in a three-player session (--solo 3 of it: one X4, the relay stands in for slots 1 and 2,
     whose ships the plan still puts 60 km away; --three-clients: three X4).
  (R run A again, the control; S1/S2 player 1 or 2 of a two-player session as one X4, --solo, on x4-d alone; SR S1
  again, the solo runs' control.)
The spots (STAGES): open space in front of the trade station IDJ-703 (Mars), inside Sol's asteroid belt (its nebula
and asteroid fields: cluster_100's region asteroidbelt_main at y -70 km), beside a Terran carrier made for the test
(lit, no pilot, at rest), a scripted battle ahead (Terran against Xenon fighters, the viewer's hull floored), the duet
(the same battle with every other player 100 m beside the viewer: all clients hear one fight from one place at the same
moments, so client k's level against client 1's needs no second run), and on foot on a pad of IDJ-703 (docked by X4's
docking computer, the get-up key, a few steps out). Each spot is a fixed cockpit view (the ship put by the test placement
MtGoto looking at its reference, stopped, the HUD off on every client).

What it measures for each client's own view, per spot:
  pictures    screenshots at fixed ticks of the spot (two shots of three frames) by the real-display capture path of the
              showcase (ffmpeg gfxcapture of the client's own window on display 3: the window's content as Windows
              composes it); metrics: luminance mean, contrast (standard deviation), p5/p50/p95, the dark and bright
              shares, the mean luminance and the detail (mean gradient) of the middle of the picture, where the spot's
              object stands (the station, the carrier, the battle), and the whole picture's detail;
  engine      X4's own render statistics (diagnostics/census/render_stats.h names them: the LOD pick, the draw entry, the render
              queue's nodes, bodies queued, the zones' render helper, the field render pass, effects tried, culled and
              made), which X4 clears every frame: read from outside each client's process a few hundred times a second
              (render_stats_sampler.py, read only), per spot the samples' mean ('sampled NAME': a frame at a random
              moment of its drawing) and each second's maximum ('sampled NAME peak': about a whole frame); the rp_look
              rows' own reading (gate.render_stats, at the UI's moment) mostly finds them cleared and adds what is not 0;
              the asteroids around the viewer's ship (rp_field, MD RenderField: the simulation's field objects);
  audio       the peak level of the client's Windows audio session (tools/dev/audio_meter.py, read only; the meter reads
              the game's stream before the session's mute, so muted test clients are measured), per spot as dB;
  voices      the census of the voices X4 plays on the client (rp_sound, gate.sound_census, diagnostics/census/sound_census.h, read
              only) at every reading: the playing voices, each loudest one's sound name, OpenAL gain, distance
              attenuation, emitter and its distance from the client's own ship, and every client's class volumes.
The report compares p1-view (run A, client 1) with p2-view (run B, client 2) and with p3-view (run C, client 3) per spot:
a metric whose difference is beyond its noise (NOISE: a floor, a share of the value, three times the spread of the
same metric inside each run) is a row; the check FAILS on any row. In each run with two clients the duet's levels are
compared sample by sample (duet_pairs: client k against client 1 at the same moments, DUET_FLOOR or 3 standard errors);
clients whose class volumes differ fail too (the settings, not the game). The census goes into the notes per spot,
client and run. Image pairs (the two views side by side and their difference) go to the results folder. Also rows: a
viewer's pose that differs between the runs (the setup failed), a client that stopped. Not covered: what a person's own
settings change (every client has the test profile's).

Rules of this PC (C:/x4ls-locks/PROFILES.txt): the slots by --locks (x4-a + x4-b; C runs as --solo 3 within them),
lanes C:/x4ls-lanes-rparity, windows on display 3 that never take the focus, the clients below normal priority, 12 GB
free right before each X4 starts (the launcher's X4LS_LAUNCH_MIN_FREE_GB), nothing while USER-PLAYING.txt exists.
Exit code: 0 every spot equal within noise, 1 rows, 2 a run did not work."""
import argparse
import json
import math
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(HERE / 'showcase'))
import release_check as rc   # noqa: E402

WORK = ROOT / '.local/render-parity'
LANES = 'C:/x4ls-lanes-rparity'
NAME = 'X4-Multiplayer-rparity'
BELOW_NORMAL = 0x4000
LAUNCH_FLOOR_GB = 12          # PROFILES.txt: free memory right before EACH X4 start (src/lockstep/launcher/session.py)
SIZE = '1280x720'
# Every client's own settings (X4LS_CLIENT_CONFIG, the launcher's test hook): the same on every client. Music at 0 so the
# meter hears the game's own sounds; speech at 0 too (2 Dec): every player's story is its own (a call's lines play on
# its owner's client only, presentation/ui/speech_local.h, presentation/ui/menus/md_media.h) and its calls come at that player's own
# moments, so a call landed in one view's readings and not in the other's. Live 1-2 Dec (render-20261201-223650): the
# cadet story called player 1 at tick ~230, before any reading, and player 2 at ~470 and ~1010 (MD_MEDIA started=1..3,
# ui= shown on client 2, hidden on client 1), whose lines ran into the station's and the belt's readings: client 2 was
# 8 and 2 dB louder there, in run A too, where player 2 sat 60 km away in empty space. The interface sounds at 0 as well
# (2 Dec): a story's objective and call chimes (ui_mission_objective, comm_incoming_off, ui_mon_eve_hud_off_core) and a
# player's own alerts come at that player's moments too; the --solo runs of 2 Dec had client 2 5.5 dB louder at the
# station from its story's chimes alone. The census still lists those voices (their class volume 0, cls=).
CLIENT_SETTINGS = 'volumemusic=0,volumevoice=0,volumeui=0'

# X4 9.00 input ids (tools/dev/showcase/plans.py)
A_STOP, A_TOGGLE_HUD, A_GET_UP, S_FOOT_BACK = 0x7b, 0xdf, 0x115, 0x1b

# Saved objects the spots are put against, by their codes (equal in every capture of the cadet start; their IDs are
# looked up in each session's save, codes_to_ids).
STATION, BELT = 'IDJ-703', 'DDI-907'      # Mars' trade station; a factory of the sector Asteroid Belt (cluster_100_sector001)
FAR = 60000                               # metres to the side: where the other players wait during a spot
FIELD_M = 20000                           # rp_field: the asteroids this near the viewer's ship (and a tenth of it)

# The spots: name, the plan tick of the placement (ticks after the pilot window's start; the world captures at 1760,
# 3560, ... are kept out of the measured windows), the viewer's placement (rp_goto: at the spot, looking at the point,
# both metres from the object in its zone's axes), the fixtures made relative to the viewer's ship ten ticks later.
# The belt's region (asteroidbelt_main, a cylinder of 3,500 km around cluster_100's y -70 km, 40 km high: fog, nebula
# and asteroid fields; maps/xu_ep2_universe/dlc_terran_clusters.xml) lies 70 km under the sector's stations.
STAGES = [
    {'name': 'station', 'at': 500, 'to': STATION, 'spot': [600, 300, -2600], 'look': [0, 0, 0]},
    {'name': 'field', 'at': 1000, 'to': BELT, 'spot': [0, -70000, 0], 'look': [0, -70000, 10000]},
    {'name': 'capital', 'at': 1850, 'to': STATION, 'spot': [-15000, 2500, -14000], 'look': [0, 0, 0],
     'fixtures': [['friendly', 'VIEWER', 'Parity Carrier', 'terran', 'ship_ter_xl_carrier_01_a_macro', 1500, 0, 1, 100, 1]]},
    {'name': 'battle', 'at': 2350, 'to': STATION, 'spot': [30000, 4000, 45000], 'look': [0, 0, 0],
     'fixtures': [['hostile', 'VIEWER', 'Kukri', 'terran', 'ter_s_fighter_01_a', 900, 4, None, None, 60],
                  ['hostile', 'VIEWER', 'Raider', 'xenon', 'xen_s_fighter_01_a', 2000, 4, None, None, 60]]},
    # the same kind of battle with the other players BESIDE the viewer (metres to its right, facing as it does): every
    # client hears the same fight from nearly the same place at the same moments, so client k's level against client
    # 1's of the same run (duet_pairs) has none of the runs' own chaos (two runs' fights part from their start)
    {'name': 'duet', 'at': 2900, 'to': STATION, 'spot': [-30000, 4000, 45000], 'look': [0, 0, 0], 'beside': 100,
     'fixtures': [['hostile', 'VIEWER', 'Kukri', 'terran', 'ter_s_fighter_01_a', 900, 4, None, None, 60],
                  ['hostile', 'VIEWER', 'Raider', 'xenon', 'xen_s_fighter_01_a', 2000, 4, None, None, 60]]},
]
CHAOS = ('battle', 'duet')                      # the spots whose fights part between runs (BATTLE_SHARE)
LOOK_FROM, LOOK_TO, LOOK_EVERY = 150, 450, 30   # the readings of a spot: ticks after its placement
SHOTS = (210, 300)       # the screenshots (two readings of the spot; a row reaches the watcher up to 5 s late: live
                         # 2 Dec, client 2's rows at the 60-tick status stride, so the last shot leaves 200 ticks)
FOOT = {'name': 'foot', 'at': 3450, 'dock_at': 3510, 'limit': 4000, 'get_up': 120, 'back': 260, 'walk': 200}
FOOT_LOOK = 520                                 # the foot spot's first reading after the docking (then as above)
END_AT = 7200                                   # the run's last reading if the foot spot never docks
MINUTES = 4.6

# X4's render statistics (diagnostics/census/render_stats.h): word i at 0x6adfc68 + 4 i, named by the function that counts it.
STAT_NAMES = {0x6adfc6c: 'lod_pick', 0x6adfc70: 'draw_entry', 0x6adfcc0: 'body_queue', 0x6adfcc4: 'body_queue2',
              0x6adfcf0: 'lod_pick_late', 0x6adfd28: 'effect_tried', 0x6adfd2c: 'effect_culled', 0x6adfd80: 'spawn_effect',
              0x6adfd84: 'effect_made'}
STAT_GROUPS = [(0x6adfc74, 0x6adfc80, 'draw_branch'), (0x6adfc84, 0x6adfcbc, 'queue_node'), (0x6adfcc8, 0x6adfcec, 'render'),
               (0x6adfcf4, 0x6adfd18, 'render_b'), (0x6adfd30, 0x6adfd50, 'zone_render'), (0x6adfd54, 0x6adfd60, 'field_pass'),
               (0x6adfd88, 0x6adfd90, 'map')]
STAT_BASE, STAT_WORDS, STAT_SPLIT = 0x6adfc68, 75, 38


def stat_name(index):
    address = STAT_BASE + 4 * index
    if address in STAT_NAMES:
        return STAT_NAMES[address]
    for first, last, group in STAT_GROUPS:
        if first <= address <= last:
            return '%s+%x' % (group, address - first)
    return 'stat_%x' % (address & 0xfff)


# Noise: a metric differs when |a - b| > max(floor, share * max(|a|, |b|), SPREAD_K * (spread a + spread b) / 2).
NOISE = {'lum_mean': (2.0, 0.03), 'lum_sd': (2.0, 0.05), 'lum_p05': (3.0, 0.0), 'lum_p50': (3.0, 0.03), 'lum_p95': (4.0, 0.03),
         'dark': (0.02, 0.10), 'bright': (0.005, 0.20), 'mid_lum': (3.0, 0.05), 'mid_detail': (0.5, 0.12), 'detail': (0.3, 0.10),
         'audio_db': (3.0, 0.0), 'stat': (1.0, 0.12)}
SPREAD_K = 3.0
BATTLE_SHARE = 2.0          # the battle's chaos: every share doubled at that spot (the runs' fights part from the start)


def log(text):
    print(time.strftime('%H:%M:%S ') + text, flush=True)


# ---------------------------------------------------------------------------------------------------------------------
# The session's objects
CODE_ROW = re.compile(r'<component class="(\w+)" macro="([^"]+)"[^>]*? code="([A-Z]{3}-\d{3})"[^>]*? id="\[0x([0-9a-f]+)\]"')


def codes_to_ids(save, codes=(STATION, BELT)):
    """{code: saved ID (16 hex digits)} of the components of a save with those codes (a station's or a sector's code is
    the same in every capture of a start, its ID is not); kept beside the results (keyed by the save's size and time)."""
    save = Path(save)
    key = '%s-%d-%d' % (save.parent.name, save.stat().st_size, int(save.stat().st_mtime))
    cache = WORK / 'ids' / (key + '.json')
    if cache.exists():
        found = json.loads(cache.read_text(encoding='utf-8'))
        if all(c in found for c in codes):
            return found
    import gzip
    found, want = {}, set(codes)
    with gzip.open(save, 'rt', encoding='utf-8', errors='replace') as f:
        for line in f:
            if 'code="' not in line:
                continue
            m = CODE_ROW.search(line)
            if m and m.group(3) in want and m.group(3) not in found:
                found[m.group(3)] = m.group(4).rjust(16, '0')
                if len(found) == len(want):
                    break
    missing = want - set(found)
    if missing:
        raise SystemExit('%s: no component with the code(s) %s' % (save, ', '.join(sorted(missing))))
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_text(json.dumps(found, indent=1), encoding='utf-8')
    return found


# ---------------------------------------------------------------------------------------------------------------------
# Plans
def looks(at, name):
    """The readings of a spot from tick `at` on: rp_look part 0 at each, part 1 a tick later, the census of the voices
    X4 plays (rp_sound) a tick after that; the shots are named."""
    rows = []
    for t in range(LOOK_FROM, LOOK_TO + 1, LOOK_EVERY):
        label = name + ('-s%d' % (SHOTS.index(t) + 1) if t in SHOTS else '')
        rows += [[at + t, 'rp_look', label, 0], [at + t + 1, 'rp_look', label, 1], [at + t + 2, 'rp_sound', name]]
    return rows


def fixture(row, viewer):
    return [viewer if v == 'VIEWER' else v for v in row]


def plans(viewer, players, ids):
    """Every slot's plan of the run whose viewer is `viewer` (1..players): the shared rows in every plan (the fixtures,
    the others 60 km to the side), the viewer's own placements, every client's own HUD off and readings."""
    shared = [[30, 'dock_kit', viewer]]
    others = [k for k in range(1, players + 1) if k != viewer]
    for stage in STAGES:
        at = stage['at']
        for i, k in enumerate(others):
            shared.append([at + 5 + i, 'slot_near', k, viewer, stage.get('beside', FAR) * (1 if i % 2 == 0 else -1) * (1 + i // 2)])
        for j, row in enumerate(stage.get('fixtures', [])):
            shared.append([at + 10 + j] + fixture(row, viewer))
        shared.append([at + SHOTS[0] + 2, 'rp_field', viewer, FIELD_M, stage['name']])
    out = []
    for k in range(1, players + 1):
        plan = [list(r) for r in shared] + [[120, 'input_local', 'action', A_TOGGLE_HUD, 0]]
        if k == viewer:
            for stage in STAGES:
                at = stage['at']
                plan += [[at, 'rp_goto', ids[stage['to']], stage['spot'], stage['look']], [at + 2, 'input', 'action', A_STOP, 0]]
            plan += [[FOOT['at'], 'goto_obj', ids[STATION], 2600], [FOOT['at'] + 2, 'input', 'action', A_STOP, 0],
                     [FOOT['dock_at'], 'dock_station', ids[STATION], FOOT['limit'], foot_plan()]]
        for stage in STAGES:
            plan += looks(stage['at'], stage['name'])
        plan += [[END_AT, 'rp_look', 'end', 0]]
        out.append(sorted(plan, key=lambda e: e[0]))
    return out


def foot_plan():
    """The viewer's plan once its ship is docked (ticks after the docking): the get-up key, a few steps back out of the
    ship onto the pad, the readings and shots of the foot spot, the end."""
    get_up, back, walk = FOOT['get_up'], FOOT['back'], FOOT['walk']
    rows = [[get_up, 'input', 'action', A_GET_UP, 0], [back, 'input', 'state', S_FOOT_BACK, 1],
            [back + walk, 'input', 'state', S_FOOT_BACK, 0]]
    rows += looks(FOOT_LOOK - LOOK_FROM, FOOT['name'])
    rows += [[FOOT_LOOK - LOOK_FROM + LOOK_TO + 60, 'rp_look', 'end', 0]]
    return rows


# ---------------------------------------------------------------------------------------------------------------------
# Reading the rows
LOOK = re.compile(r'(?:UI_REPLAY_SCRIPT tick=(\d+) op=rp_look ok=true result=|docked\+(\d+) rp_look ok=true )stage=([\w\-]+)(.*?)(?= \| docked\+|$)')
TICK = re.compile(r'UI_REPLAY_SCRIPT tick=(\d+) ')
FRAMES = re.compile(r'RENDER_DISPLAY tick=(\d+)\b.*? frames=(\d+)')
FIELD_ROW = re.compile(r'RP_FIELD slot=(\d+) stage=([\w\-]+) ship=\S+ sector=\S+ metres=\S+ asteroids=(\d+) near=(\d+)')


def look_rows(lines):
    """[(tick, stage, shot or 0, part, fields)] of rp_look answers (top level, and inside a dock_station row: the row's
    tick); fields: place, pos, rot, sector, words (a list of ints for 'a' or 'b')."""
    out = []
    for line in lines:
        if 'rp_look' not in line:
            continue
        top = TICK.search(line)
        for m in LOOK.finditer(line):
            tick = int(m.group(1) or (top.group(1) if top else 0))
            label, rest = m.group(3), m.group(4)
            name, _, shot = label.partition('-s')
            f = dict(re.findall(r'(\w+)=(\S+)', rest))
            part = 1 if 'b' in f else 0
            words = f.get('b' if part else 'a', '-')
            f['words'] = [int(w, 16) for w in words.split(',')] if words not in ('-', 'nil') else None
            out.append((tick, name, int(shot) if shot.isdigit() else 0, part, f))
    return out


SOUND = re.compile(r'(?:UI_REPLAY_SCRIPT tick=(\d+) op=rp_sound ok=true result=|docked\+(\d+) rp_sound ok=true )stage=([\w\-]+) (.*?)(?= \| docked\+| scope=\d|$)')
VOICE_FIELDS = ('name', 'dim', 'mode', 'flags', 'emitter', 'gain', 'att', 'vol', 'var', 'fade', 'filter', 'p', 'eff', 'd')
VOICE_FIELDS_OLD = ('name', 'dim', 'mode', 'flags', 'emitter', 'gain', 'att', 'vol', 'var', 'fade', 'filter', 'd')   # census of 2 Dec, first


def sound_rows(lines):
    """[(tick, stage, census)] of rp_sound answers (top level and inside a dock_station row): census {'n', 'play', 's2', 's3',
    'bad': ints, 'cls': [21 floats], 'v': [{name, dim, mode, flags, emitter, gain, att, vol, var, fade, filter, d}]}; a
    census without the gate's answer ('v=-') has no 'play'."""
    out = []
    for line in lines:
        if 'rp_sound' not in line:
            continue
        top = TICK.search(line)
        for m in SOUND.finditer(line):
            tick = int(m.group(1) or (top.group(1) if top else 0))
            out.append((tick, m.group(3), parse_census(m.group(4))))
    return out


def parse_census(text):
    census = {}
    head, _, voices = text.partition(' v=')
    for key, value in re.findall(r'(\w+)=(\S+)', head):
        if key == 'cls':
            census['cls'] = [float(x) for x in value.split(',') if x]
        elif value.isdigit():
            census[key] = int(value)
    census['v'] = []
    if voices and voices != '-':
        for entry in voices.split(';'):
            parts = entry.split(':')
            if len(parts) == len(VOICE_FIELDS):
                v = dict(zip(VOICE_FIELDS, parts))
            elif len(parts) == len(VOICE_FIELDS_OLD):        # no position: the gain is all there is
                v = dict(zip(VOICE_FIELDS_OLD, parts), p='-1', eff=parts[5])
            else:
                continue
            for key in ('dim', 'mode', 'filter'):
                v[key] = int(v[key])
            for key in ('gain', 'att', 'vol', 'var', 'fade', 'p', 'eff', 'd'):
                v[key] = float(v[key])
            census['v'].append(v)
    return census


def frame_rows(lines):
    """[(tick, frames drawn so far)] of the RENDER_DISPLAY status rows."""
    return [(int(m.group(1)), int(m.group(2))) for m in (FRAMES.search(l) for l in lines if 'RENDER_DISPLAY' in l) if m]


def frames_at(rows, tick):
    """Frames drawn up to `tick`, between the status rows (linear)."""
    if not rows:
        return None
    before = [r for r in rows if r[0] <= tick]
    after = [r for r in rows if r[0] >= tick]
    if not before or not after:
        return None
    (t0, f0), (t1, f1) = before[-1], after[0]
    return f0 if t1 == t0 else f0 + (f1 - f0) * (tick - t0) / (t1 - t0)


def stage_counters(looks_of_stage, frames):
    """{counter: (mean per frame, spread, n)} of one spot from its readings: each counter's increase between two
    readings divided by the frames drawn between them (per tick when no frame count is known)."""
    out = {}
    per_frame = per_frame_known(frames)
    for part in (0, 1):
        rows = sorted((t, f['words']) for t, _, _, p, f in looks_of_stage if p == part and f.get('words'))
        offset = 0 if part == 0 else STAT_SPLIT
        rates = {}
        for (t0, w0), (t1, w1) in zip(rows, rows[1:]):
            f0, f1 = frames_at(frames, t0), frames_at(frames, t1)
            if per_frame and (f0 is None or f1 is None or f1 <= f0):
                continue                          # never a tick's rate among frames' rates
            span = (f1 - f0) if per_frame else (t1 - t0)
            if span <= 0:
                continue
            for i, (a, b) in enumerate(zip(w0, w1)):
                if b >= a:
                    rates.setdefault(offset + i, []).append((b - a) / span)
        for i, values in rates.items():
            mean = sum(values) / len(values)
            sd = math.sqrt(sum((v - mean) ** 2 for v in values) / len(values)) if len(values) > 1 else 0.0
            out[stat_name(i)] = (mean, sd, len(values))
    return out


def per_frame_known(frames):
    return bool(frames) and frames[-1][1] > frames[0][1]


# ---------------------------------------------------------------------------------------------------------------------
# Pictures
def grab(hwnd, pattern, frames=3, fps=5):
    """frames pictures of one window through Windows' own capture of it (ffmpeg gfxcapture, as the showcase records):
    the window's content, never the desktop or another window; files `pattern` % 1..frames. True when all came."""
    graph = 'gfxcapture=hwnd=%d:capture_cursor=0:max_framerate=30,hwdownload,format=bgra,fps=%d[v]' % (hwnd, fps)
    cmd = ['ffmpeg', '-hide_banner', '-loglevel', 'error', '-y', '-filter_complex', graph, '-map', '[v]', '-frames:v', str(frames), str(pattern)]
    try:
        done = subprocess.run(cmd, capture_output=True, text=True, timeout=12, creationflags=BELOW_NORMAL if os.name == 'nt' else 0)
    except (OSError, subprocess.TimeoutExpired):
        return False
    return done.returncode == 0 and all(Path(str(pattern) % i).exists() for i in range(1, frames + 1))


def image_metrics(path):
    """The picture's metrics (luminance on 0..255 from the sRGB values, Rec. 709 weights): mean, sd, p5/p50/p95, the
    shares under 16 and over 235, the middle's (the central 40% x 40%) mean and detail, the whole picture's detail
    (the mean absolute difference of neighbouring pixels, both ways)."""
    import numpy as np
    from PIL import Image
    rgb = np.asarray(Image.open(path).convert('RGB'), dtype=np.float32)
    y = 0.2126 * rgb[..., 0] + 0.7152 * rgb[..., 1] + 0.0722 * rgb[..., 2]

    def detail(a):
        return float((np.abs(np.diff(a, axis=0)).mean() + np.abs(np.diff(a, axis=1)).mean()) / 2)
    h, w = y.shape
    mid = y[int(h * 0.3):int(h * 0.7), int(w * 0.3):int(w * 0.7)]
    p05, p50, p95 = (float(v) for v in np.percentile(y, (5, 50, 95)))
    return {'lum_mean': float(y.mean()), 'lum_sd': float(y.std()), 'lum_p05': p05, 'lum_p50': p50, 'lum_p95': p95,
            'dark': float((y < 16).mean()), 'bright': float((y > 235).mean()), 'mid_lum': float(mid.mean()),
            'mid_detail': detail(mid), 'detail': detail(y)}


def pair_picture(left, right, out, labels=('p1-view', 'p2-view')):
    """The two views side by side over their difference (the absolute difference of the luminance, four times)."""
    import numpy as np
    from PIL import Image, ImageDraw
    a, b = Image.open(left).convert('RGB'), Image.open(right).convert('RGB')
    if b.size != a.size:
        b = b.resize(a.size)
    ya = np.asarray(a.convert('L'), dtype=np.int16)
    yb = np.asarray(b.convert('L'), dtype=np.int16)
    diff = Image.fromarray(np.clip(np.abs(ya - yb) * 4, 0, 255).astype(np.uint8)).convert('RGB')
    w, h = a.size
    sheet = Image.new('RGB', (w * 2, h * 2), (0, 0, 0))
    sheet.paste(a, (0, 0))
    sheet.paste(b, (w, 0))
    sheet.paste(diff, (w // 2, h))
    draw = ImageDraw.Draw(sheet)
    for at, text in (((8, 8), labels[0]), ((w + 8, 8), labels[1]), ((w // 2 + 8, h + 8), '|difference| x4')):
        draw.text(at, text, fill=(255, 255, 0))
    sheet.save(out)
    return out


# ---------------------------------------------------------------------------------------------------------------------
# The watcher of a running session: the viewer's rows, the shots, the audio meter
class Watch:
    """Polls the clients' live logs five times a second (the launcher's own loop looks every 5 s): a shot row of the
    viewer takes every client's picture at once; every reading names the spot the audio samples belong to; the 'end'
    reading ends the run. until() is the release check's hook (x4ls play's loop)."""

    def __init__(self, run_name, viewer, slots, first_profile, out, host_log, lanes=LANES):
        self.run_name, self.viewer, self.slots, self.first, self.out, self.host_log = run_name, viewer, slots, first_profile, Path(out), Path(host_log)
        self.lanes = lanes
        self.offset, self.rest, self.inode = 0, b'', None
        self.stage, self.stage_time, self.ended, self.stop = None, 0.0, None, threading.Event()
        self.shots, self.audio, self.marks = [], [], []
        self.taken = set()
        self.samples = {}           # (client, bucket): [n, sums, maxes] of X4's render statistics read from outside
        self.threads = [threading.Thread(target=self.poll, daemon=True), threading.Thread(target=self.listen, daemon=True),
                        threading.Thread(target=self.sample, daemon=True)]

    def start(self):
        self.started = time.time()
        for t in self.threads:
            t.start()
        return self

    def close(self):
        self.stop.set()
        for t in self.threads:
            t.join(15)

    def pids(self):
        return rc.host_pids(self.host_log)

    def lines(self):
        path = rc.live_logs(self.first, [self.viewer])[self.viewer]
        try:
            st = os.stat(path)
            if st.st_mtime < os.stat(self.host_log).st_ctime - 2:
                return []                         # still the log of an earlier run on that profile
            if self.inode not in (None, st.st_ino) or st.st_size < self.offset:
                self.offset, self.rest = 0, b''
            self.inode = st.st_ino
            with open(path, 'rb') as f:
                f.seek(self.offset)
                data = self.rest + f.read(1 << 24)
                self.offset = f.tell()
        except OSError:
            return []
        *lines, self.rest = data.split(bytes([10]))
        return [l.decode('latin-1') for l in lines]

    def poll(self):
        while not self.stop.is_set():
            for tick, name, shot, part, _ in look_rows(self.lines()):
                if name == 'end':
                    self.ended = self.ended or time.time()
                    continue
                self.stage, self.stage_time = name, time.time()
                self.marks.append((time.time(), tick, name))
                if shot and part == 0 and (name, shot) not in self.taken:
                    self.taken.add((name, shot))
                    threading.Thread(target=self.shoot, args=(name, shot, tick), daemon=True).start()
            self.stop.wait(0.2)

    def shoot(self, name, shot, tick):
        import windows
        relay = None
        try:
            found = windows.client_windows(self.lanes)
        except Exception as error:              # a picture is evidence, not part of the run
            log('%s: no windows (%s)' % (self.run_name, error))
            return
        run_dirs = sorted((ROOT / '.local/runs').glob('2*'))
        for k, (hwnd, size) in sorted(found.items()):
            pattern = self.out / ('%s-%s-s%d-c%d-%%d.png' % (self.run_name, name, shot, k))
            ok = grab(hwnd, pattern)
            relay = rc.last_relay_tick(run_dirs[-1]) if run_dirs else None
            self.shots.append({'stage': name, 'shot': shot, 'client': k, 'tick': tick, 'relay_tick': relay, 'ok': ok,
                               'size': list(size), 'files': [str(pattern) % i for i in (1, 2, 3)] if ok else []})
        log('%s: shots of %s %d at tick %d (relay %s): clients %s' % (self.run_name, name, shot, tick, relay, ','.join(map(str, sorted(found)))))

    def run_dir(self):
        """This session's run folder (made by the launcher after the watch started), or None yet."""
        if getattr(self, '_run_dir', None) is None:
            fresh = [d for d in (ROOT / '.local/runs').glob('2*') if d.is_dir() and d.stat().st_mtime >= self.started - 5]
            self._run_dir = max(fresh, key=lambda d: d.name) if fresh else None
        return self._run_dir

    def listen(self):
        """Ten readings a second of every client's audio session, each with the relay's tick at that moment: a spot's
        samples are those inside its readings' ticks (run_data); the rows themselves reach the log only at the
        60-tick status stride."""
        try:
            import audio_meter
            meter = audio_meter.Meter()
        except Exception as error:
            log('%s: no audio meter (%s)' % (self.run_name, error))
            return
        while not self.stop.is_set():
            pids = self.pids()
            run = self.run_dir() if pids else None
            tick = rc.last_relay_tick(run) if run else None
            if pids and tick is not None:
                try:
                    levels = meter.peaks(list(pids.values()))
                except Exception:
                    levels = {}
                by_client = {k: levels[p][0] for k, p in pids.items() if p in levels}
                if by_client:
                    self.audio.append((time.time(), tick, by_client))
            self.stop.wait(0.1)

    def sample(self):
        """X4's render statistics of every client, read from outside the process a few hundred times a second
        (tools/dev/render_stats_sampler.py: X4 clears them every frame, so a reading inside the game at the UI's moment
        finds them cleared): per client and bucket of SAMPLE_BUCKET relay ticks the samples' sums and maxima."""
        try:
            import render_stats_sampler as rs
        except Exception as error:
            log('%s: no render statistics sampler (%s)' % (self.run_name, error))
            return
        procs, said = {}, 0.0
        while not self.stop.is_set():
            if time.time() - said > 2:
                said = time.time()
                for k, pid in self.pids().items():
                    if k not in procs or procs[k][0] != pid:
                        procs[k] = (pid, rs.Process(pid))
            run = self.run_dir() if procs else None
            tick = rc.last_relay_tick(run) if run else None
            if tick is None:
                self.stop.wait(0.1)
                continue
            until = time.time() + 0.1                # one relay tick reading per tenth of a second
            while time.time() < until and not self.stop.is_set():
                for k, (pid, proc) in list(procs.items()):
                    words = proc.read()
                    if words is None:
                        continue
                    entry = self.samples.setdefault((k, tick // SAMPLE_BUCKET), [0, [0] * STAT_WORDS, [0] * STAT_WORDS])
                    entry[0] += 1
                    for i, w in enumerate(words):
                        entry[1][i] += w
                        if w > entry[2][i]:
                            entry[2][i] = w
                time.sleep(0.003)

    def until(self, logs, host_log=None):
        if self.ended and time.time() - self.ended > 4:
            return 'the end reading seen'
        return None


# ---------------------------------------------------------------------------------------------------------------------
# One run and its data
RUNS = {'A': (1, 2), 'B': (2, 2), 'C': (3, 3), 'R': (1, 2),   # run: (viewer, players); R: A again (the control)
        'S1': (1, 2), 'S2': (2, 2), 'SR': (1, 2)}             # one X4 (--solo): player 1's or player 2's of a 2-player session;
SOLO_RUNS = ('S1', 'S2', 'SR')                                # SR: S1 again (the solo runs' control)


def make_overlay(repo, session, dll, players, viewer, ids, tag='', extra=()):
    sets = ['native_gate_ui_replay_script=' + rc.lua(plans(viewer, players, ids))] + list(extra)
    name = '%s-rparity-v%d-%s%s' % (Path(session).name, viewer, rc.file_sha(dll)[:8], tag)
    out = rc.session_overlay(repo, session, dll, WORK / 'overlays' / name, players, MINUTES, sets)
    no_hints(out)
    return out


def no_hints(overlay):
    """The showcase's MD file in the overlay (X4's remove_help every two seconds: no hint box in the pictures) and the
    overlay's manifest written again with it (tools/dev/showcase/take.py no_hints)."""
    import hashlib
    overlay = Path(overlay)
    (overlay / 'md').mkdir(exist_ok=True)
    shutil.copyfile(HERE / 'showcase/x4lan_showcase_hints.xml', overlay / 'md/x4lan_showcase_hints.xml')
    manifest = {str(f.relative_to(overlay)).replace(chr(92), '/'): hashlib.sha256(f.read_bytes()).hexdigest()
                for f in sorted(overlay.rglob('*')) if f.is_file() and f.name != 'x4lane-manifest.json'}
    (overlay / 'x4lane-manifest.json').write_text(json.dumps(manifest, indent=2) + chr(10))


def run_data(run_dir, watch, viewer, players):
    """What the report needs of a finished run, before its raw logs go: per client its readings, frames, the shots'
    metrics; the audio per client and spot; the run's state."""
    logs = rc.client_logs(run_dir)
    data = {'run_dir': str(run_dir), 'viewer': viewer, 'players': players, 'clients': {}, 'audio': {}, 'stops': rc.stops(logs)}
    data['in_sync'], data['first_desync'] = rc.sync_state(run_dir)
    for k, path in sorted(logs.items()):
        lines = list(rc.read_lines(path))
        rows = look_rows(lines)
        frames = frame_rows(lines)
        fields = {}
        for line in lines:
            m = FIELD_ROW.search(line)
            if m:
                fields[m.group(2)] = {'slot': int(m.group(1)), 'asteroids': int(m.group(3)), 'near': int(m.group(4))}
        # the readings themselves stay in the data (a few hundred rows): report() computes the spots again from them
        data['clients'][str(k)] = {'stages': stages_of(rows, frames), 'gate_answers': any(r[4].get('words') for r in rows), 'fields': fields,
                                   'looks': [list(r) for r in rows], 'frames': frames, 'sounds': [list(r) for r in sound_rows(lines)]}
    for shot in watch.shots:
        metrics = [image_metrics(f) for f in shot['files']]
        shot['metrics'] = metrics
    data['shots'] = watch.shots
    data['audio_samples'] = [[at, tick, {str(k): v for k, v in by_client.items()}] for at, tick, by_client in watch.audio]
    data['render_samples'] = [{'client': k, 'bucket': b, 'n': n, 'mean': [round(s / n, 2) for s in sums], 'max': list(maxes)}
                              for (k, b), (n, sums, maxes) in sorted(getattr(watch, 'samples', {}).items()) if n]
    spot_audio(data)
    return data


def spot_audio(data):
    """data['audio'] = {client: {spot: [peaks]}}: the samples whose relay tick lies inside a spot's readings."""
    windows = audio_windows(data, data['viewer'])
    data['audio_windows'], data['audio'] = windows, {}
    for _, tick, by_client in data.get('audio_samples', []):
        stage = next((s for s, (t0, t1) in windows.items() if t0 <= tick <= t1), None)
        if stage:
            for k, peak in by_client.items():
                data['audio'].setdefault(str(k), {}).setdefault(stage, []).append(peak)


def stages_of(rows, frames):
    """{spot: its counters per frame, readings' ticks and the viewer's first pose} from a client's rp_look rows."""
    stages = {}
    for name in sorted({r[1] for r in rows if r[1] != 'end'}):
        of = [r for r in rows if r[1] == name]
        first = next((f for _, _, _, p, f in sorted(of, key=lambda r: r[0]) if p == 0), {})
        stages[name] = {'counters': stage_counters(of, frames), 'per_frame': per_frame_known(frames),
                        'ticks': [min(r[0] for r in of), max(r[0] for r in of)],
                        'pose': {key: first.get(key) for key in ('place', 'pos', 'rot', 'sector')}}
    return stages


SAMPLE_BUCKET = 30   # relay ticks of one bucket of outside samples (render_stats_sampler.py BUCKET)
SAMPLED = ('lod_pick', 'draw_entry', 'body_queue', 'queue_node+0', 'zone_render+0', 'field_pass+0', 'effect_tried',
           'effect_culled', 'effect_made', 'spawn_effect')


def sampled_counters(data, client, window):
    """{counter: (mean, spread, n)} of a spot from the outside samples: 'NAME' the mean of the samples (a frame seen at a
    random moment of its drawing), 'NAME peak' the mean of each second's maximum (about a whole frame); the spread is
    over the spot's buckets."""
    t0, t1 = window
    rows = [r for r in data.get('render_samples', []) if str(r['client']) == str(client) and t0 <= r['bucket'] * SAMPLE_BUCKET and
            (r['bucket'] + 1) * SAMPLE_BUCKET <= t1 + 1 and r['n'] >= 5]
    out = {}
    for i in range(STAT_WORDS):
        name = stat_name(i)
        for kind, label in (('mean', name), ('max', name + ' peak')):
            values = [r[kind][i] for r in rows]
            if values and max(values) > 0:
                mean, sd = mean_sd(values)
                out[label] = (mean, sd, len(values))
    return out


def attach_samples(data, samples_file):
    """An outside sampler's file (render_stats_sampler.py) given to a run's data: its buckets of this run's folder."""
    name = Path(data['run_dir']).name
    rows = []
    for line in Path(samples_file).read_text(encoding='utf-8').splitlines():
        try:
            row = json.loads(line)
        except ValueError:
            continue
        if row.get('run') == name:
            rows.append(row)
    if rows:
        data['render_samples'] = rows
    return len(rows)


DUET_FLOOR = 2.0    # dB: two clients side by side at one fight; their meters differ by less than this, or by 3 standard errors


def duet_pairs(data, stage='duet'):
    """{client: (client 1's mean dB, this client's, the mean of the differences, its standard error, samples)} of the
    spot where the players sit beside each other: each audio sample reads every client's meter at the same moment, so
    the difference of client k's level and client 1's at one sample is the same fight heard by both (the runs' chaos
    left out). Client 1 is left out of the answer; {} without client 1's samples or the spot."""
    window = audio_windows(data, data['viewer']).get(stage)
    if not window:
        return {}
    t0, t1 = window
    pairs = {}
    for _, tick, by_client in data.get('audio_samples', []):
        if not t0 <= tick <= t1:
            continue
        by = {str(k): v for k, v in by_client.items()}
        if '1' not in by:
            continue
        for k, peak in by.items():
            if k != '1':
                pairs.setdefault(k, []).append((db(by['1']), db(peak)))
    out = {}
    for k, values in pairs.items():
        if len(values) < 5:
            continue
        diffs = [b - a for a, b in values]
        mean, sd = mean_sd(diffs)
        out[k] = (mean_sd([a for a, _ in values])[0], mean_sd([b for _, b in values])[0], mean, sd / math.sqrt(len(diffs)), len(diffs))
    return out


def duet_voices(data, stage='duet'):
    """{client: {...}} the voices of the duet that client k and client 1 list at the same reading (the same tick: every
    client's plan reads at the same ticks) with the same sound and emitter (runtime IDs are the same on every client):
    'matched' how many, 'db' the median of 20 log10(eff k / eff 1) over them (the effective gains: OpenAL's gain with
    X4's distance curve), 'dist' the median of their distances on client k minus client 1 (where OpenAL places them, else
    from the own ship), and per sound name the voices only one of the two lists ('only1', 'onlyk': name -> count)."""
    rows = {k: {r[0]: r[2] for r in c.get('sounds', []) if r[1] == stage and 'play' in r[2]} for k, c in data['clients'].items()}
    if '1' not in rows:
        return {}
    out = {}
    for k, by_tick in rows.items():
        if k == '1':
            continue
        ratios, dists, only1, onlyk = [], [], {}, {}
        for tick, census in by_tick.items():
            base = rows['1'].get(tick)
            if not base:
                continue
            a = {(v['name'], v['emitter']): v for v in base['v']}
            b = {(v['name'], v['emitter']): v for v in census['v']}
            for key in set(a) | set(b):
                if key in a and key in b:
                    if a[key]['eff'] > 0 and b[key]['eff'] > 0:
                        ratios.append(20 * math.log10(b[key]['eff'] / a[key]['eff']))
                    where = 'p' if a[key]['p'] >= 0 and b[key]['p'] >= 0 else 'd'
                    if a[key][where] >= 0 and b[key][where] >= 0:
                        dists.append(b[key][where] - a[key][where])
                elif key in a:
                    only1[key[0]] = only1.get(key[0], 0) + 1
                else:
                    onlyk[key[0]] = onlyk.get(key[0], 0) + 1
        median = lambda xs: sorted(xs)[len(xs) // 2] if xs else None
        out[k] = {'matched': len(ratios), 'db': median(ratios), 'dist': median(dists), 'only1': only1, 'onlyk': onlyk}
    return out


def census_summary(data, client, stage):
    """What a client's census rows of a spot hold (rp_sound, diagnostics/census/sound_census.h), per reading on average: the
    playing voices (all, the 3D ones), the sum of the listed voices' effective gains (the loudest RC.SOUND_MAX: OpenAL's
    gain with X4's distance curve), and per sound name its count, effective gain sum and mean distance from the own ship;
    None without rows."""
    rows = [r for r in data['clients'].get(str(client), {}).get('sounds', []) if r[1] == stage and 'play' in r[2]]
    if not rows:
        return None
    n = len(rows)
    names = {}
    for _, _, census in rows:
        for v in census['v']:
            entry = names.setdefault(v['name'], [0, 0.0, []])
            entry[0] += 1
            entry[1] += max(v['eff'], 0.0)
            if v['d'] >= 0:
                entry[2].append(v['d'])
    return {'readings': n, 'play': sum(r[2]['play'] for r in rows) / n, 's3': sum(r[2].get('s3', 0) for r in rows) / n,
            'gain': sum(max(v['eff'], 0.0) for r in rows for v in r[2]['v']) / n,
            'cls': rows[-1][2].get('cls'),
            'names': {name: (c / n, g / n, (sum(d) / len(d)) if d else -1.0) for name, (c, g, d) in names.items()}}


def census_line(summary, top=6):
    names = sorted(summary['names'].items(), key=lambda kv: -kv[1][1])[:top]
    return 'voices %.1f (3D %.1f), listed gain %.3f; %s' % (summary['play'], summary['s3'], summary['gain'],
                                                            ', '.join('%s x%.1f g=%.3f d=%.0f' % (k, c, g, d) for k, (c, g, d) in names))


def audio_windows(data, viewer):
    """{spot: (first, last tick of its readings)} on the viewer's client: the ticks its audio samples come from."""
    stages = data['clients'].get(str(viewer), {}).get('stages', {})
    return {name: tuple(s['ticks']) for name, s in stages.items() if s.get('ticks')}


def run_one(args, which, session, dll, repo, results, locks):
    viewer, players = RUNS[which]
    solo = viewer if (which == 'C' and not args.three_clients) or which in SOLO_RUNS else None
    ids = codes_to_ids(Path(session) / 'session-save.xml.gz')
    overlay = make_overlay(repo, session, dll, players, viewer, ids, args.tag, getattr(args, 'set', None) or ())
    name = 'rparity-%s-%s' % (which, time.strftime('%Y%m%d-%H%M%S'))
    slots = [solo] if solo else list(range(1, players + 1))
    if locks:
        index = locks.index
        first = (index - (solo - 1)) % 8 if solo else index
        allowed = rc.lock_profiles(locks.held)
    else:
        first, allowed = args.first_profile, None
    if first is None:
        raise SystemExit('without --locks give --first-profile (the index of the profiles your slots own)')
    shots = Path(results) / 'shots'
    shots.mkdir(parents=True, exist_ok=True)
    watch = Watch(which, viewer, slots, first, shots, rc.WORK / 'logs' / (name + '.log'), args.lanes)
    lane = rc.Lane(args.lanes, args.display, args.size)
    log('run %s: viewer slot %d of %d%s, session %s' % (which, viewer, players, ' (--solo %d)' % solo if solo else '', Path(session).name))
    watch.start()
    try:
        run = rc.play(repo, overlay, Path(session) / 'session-save.xml.gz', lane, name, first, clients=None if solo else players, solo=solo,
                      log=log, timeout=int(MINUTES * 60 * 3 + 900), allowed=allowed, until=watch.until)
    finally:
        watch.close()
    data = run_data(run, watch, viewer, players)
    data['run'] = which
    (Path(results) / ('run-%s.json' % which)).write_text(json.dumps(data, indent=1), encoding='utf-8')
    if not args.keep_logs:
        rc.save_report(run, rc.Report('render parity run %s (data in %s)' % (which, results)))
        rc.prune_run(run, log)
    return data


# ---------------------------------------------------------------------------------------------------------------------
# The comparison
def shot_in_window(data, shot):
    """Whether a shot was taken while the relay was inside its spot's readings (the viewer's ticks of that spot): a
    shot whose row reached the watcher late (live 2 Dec, run B: the station's second shot at relay tick 1052, after
    the warp to the belt at 1040) shows the next spot and is left out."""
    stage = data.get('clients', {}).get(str(data.get('viewer')), {}).get('stages', {}).get(shot['stage'])
    tick = shot.get('relay_tick')
    if not stage or tick is None:
        return True
    return stage['ticks'][0] - 30 <= tick <= stage['ticks'][1] + 10


def stage_images(data, client):
    """{stage: {metric: [values of every frame of every shot taken inside its spot]}, plus the first frame's file} of one
    client's shots."""
    out = {}
    for shot in data.get('shots', []):
        if shot['client'] != client or not shot.get('metrics') or not shot_in_window(data, shot):
            continue
        entry = out.setdefault(shot['stage'], {'files': [], 'values': {}})
        entry['files'] += shot['files']
        for m in shot['metrics']:
            for key, value in m.items():
                entry['values'].setdefault(key, []).append(value)
    return out


def mean_sd(values):
    if not values:
        return None, None
    mean = sum(values) / len(values)
    return mean, math.sqrt(sum((v - mean) ** 2 for v in values) / len(values))


def beyond(kind, a, b, sa, sb, stage):
    """(differs, noise) for one metric: NOISE's floor and share (doubled for the battle), SPREAD_K x the mean spread."""
    floor, share = NOISE[kind]
    if stage in CHAOS:
        share *= BATTLE_SHARE
    noise = max(floor, share * max(abs(a), abs(b)), SPREAD_K * ((sa or 0) + (sb or 0)) / 2)
    return abs(a - b) > noise, noise


def db(peak):
    return 20 * math.log10(max(peak, 1e-5))


def measures(base, other, base_client, other_client, label):
    """What the two views are compared by: (setup rows, measures, notes). A measure: (stage, what, kind, a, b, spread a,
    spread b, text format); a setup row: (stage, what, base, other, '-') for what is missing or a pose that differs."""
    setup, out, notes = [], [], []
    cb, co = base['clients'].get(str(base_client)), other['clients'].get(str(other_client))
    if not cb or not co:
        return [('-', 'client log', 'missing' if not cb else 'ok', 'missing' if not co else 'ok', '-')], out, notes
    ib, io = stage_images(base, base_client), stage_images(other, other_client)
    for stage in [s['name'] for s in STAGES] + [FOOT['name']]:
        sb, so = cb['stages'].get(stage), co['stages'].get(stage)
        if not sb or not so:
            setup.append((stage, 'readings', 'ok' if sb else 'none', 'ok' if so else 'none', '-'))
            continue
        pb, po = sb['pose'], so['pose']
        if pb.get('pos') and po.get('pos') and stage != FOOT['name']:
            d = math.dist([float(v) for v in pb['pos'].split(',')], [float(v) for v in po['pos'].split(',')])
            r = max(abs(float(x) - float(y)) for x, y in zip(pb['rot'].split(','), po['rot'].split(','))) if pb.get('rot') and po.get('rot') else 0
            if d > 5 or r > 1.0:
                setup.append((stage, 'viewer pose (setup)', pb['pos'] + ' ' + str(pb.get('rot')), po['pos'] + ' ' + str(po.get('rot')), '5 m / 1 deg'))
        # pictures
        if stage in ib and stage in io:
            for key in NOISE:
                if key in ('audio_db', 'stat'):
                    continue
                a, sa = mean_sd(ib[stage]['values'].get(key, []))
                b, sb2 = mean_sd(io[stage]['values'].get(key, []))
                if a is not None and b is not None:
                    out.append((stage, 'picture ' + key, key, a, b, sa, sb2, '%.3f'))
        else:
            setup.append((stage, 'pictures', 'ok' if stage in ib else 'none', 'ok' if stage in io else 'none', '-'))
        # the simulation's field objects around the viewer (MD RenderField; the same on every client of a run)
        fb, fo = cb.get('fields', {}).get(stage), co.get('fields', {}).get(stage)
        if fb and fo:
            for key in ('asteroids', 'near'):
                if max(fb[key], fo[key]) >= 3:
                    within = FIELD_M // 1000 if key == 'asteroids' else FIELD_M // 10000
                    out.append((stage, 'field %s within %d km' % (key, within), 'stat', fb[key], fo[key], 0, 0, '%d'))
        # engine counters
        kb, ko = sb['counters'], so['counters']
        unit = 'frame' if sb.get('per_frame') and so.get('per_frame') else 'tick'
        sampled_b, sampled_o = any(k.startswith('sampled ') for k in kb), any(k.startswith('sampled ') for k in ko)
        if sampled_b != sampled_o:
            setup.append((stage, 'outside samples', 'yes' if sampled_b else 'none', 'yes' if sampled_o else 'none', '-'))
        for key in sorted(set(kb) | set(ko)):
            if key.startswith('sampled ') and not (sampled_b and sampled_o):
                continue
            # a sample's own mean depends on when in its frame each client was read (the clients draw at their own
            # pace: 60 against 43 frames a second, live 2 Dec): only each second's peak, about a whole frame, is judged
            if key.startswith('sampled ') and not key.endswith(' peak'):
                continue
            a, sa, _ = kb.get(key, (0.0, 0.0, 0))
            b, sb3, _ = ko.get(key, (0.0, 0.0, 0))
            if max(a, b) >= NOISE['stat'][0]:
                out.append((stage, 'engine %s per %s' % (key, unit), 'stat', a, b, sa, sb3, '%.2f'))
        # audio
        ab = base['audio'].get(str(base_client), {}).get(stage, [])
        ao = other['audio'].get(str(other_client), {}).get(stage, [])
        if ab and ao:
            da, dsa = mean_sd([db(p) for p in ab])
            dbo, dso = mean_sd([db(p) for p in ao])
            if max(da, dbo) > -60:
                # the spread of a level: the standard error of its mean (the samples of one spot, ten a second)
                out.append((stage, 'audio level dB', 'audio_db', da, dbo, dsa / math.sqrt(len(ab)), dso / math.sqrt(len(ao)), '%.1f'))
            notes.append('%s audio: %s %.1f dB (%d samples), %s %.1f dB (%d)' % (stage, label[0], da, len(ab), label[1], dbo, len(ao)))
        else:
            notes.append('%s audio: no samples (%d, %d)' % (stage, len(ab), len(ao)))
    return setup, out, notes


CONTROL_K = 2.0   # with a control run (R: p1-view twice) no difference counts below twice the control's own difference


def compare(base, other, base_client, other_client, label, control=None):
    """Rows (stage, what, base value, other value, noise) where the other view differs from the base view beyond noise,
    and notes. control: {(stage, what): |difference|} of the control run's same measure."""
    setup, found, notes = measures(base, other, base_client, other_client, label)
    rows = list(setup)
    for stage, what, kind, a, b, sa, sb, fmt in found:
        differs, noise = beyond(kind, a, b, sa, sb, stage)
        if control and (stage, what) in control:
            noise = max(noise, CONTROL_K * control[(stage, what)])
            differs = abs(a - b) > noise
        if differs:
            rows.append((stage, what, fmt % a, fmt % b, '%.3f' % noise if fmt == '%.3f' else '%.2f' % noise))
    return rows, notes


def control_of(base, again):
    """{(stage, what): |difference|} between run A and its repeat R (both p1-view)."""
    _, found, _ = measures(base, again, 1, 1, ('p1-view', 'p1-again'))
    return {(stage, what): abs(a - b) for stage, what, _, a, b, _, _, _ in found}


def pairs(base, other, base_client, other_client, out, labels):
    """An image pair per spot (the first frame of the first shot of each view)."""
    ib, io = stage_images(base, base_client), stage_images(other, other_client)
    made = []
    for stage in ib:
        if stage in io and ib[stage]['files'] and io[stage]['files']:
            path = Path(out) / ('%s-%s-vs-%s.png' % (stage, labels[0], labels[1]))
            try:
                made.append(pair_picture(ib[stage]['files'][0], io[stage]['files'][0], path, labels))
            except Exception as error:
                log('no pair picture of %s (%s)' % (stage, error))
    return made


def report(results, samples=()):
    """The verdict of a results folder (run-A.json, run-B.json, run-C.json): the rows of p2-view and p3-view against p1-view."""
    results = Path(results)
    runs = {w: json.loads((results / ('run-%s.json' % w)).read_text(encoding='utf-8')) for w in RUNS if (results / ('run-%s.json' % w)).exists()}
    for data in runs.values():                  # the spots again from the kept readings (this version's rules)
        for client in data['clients'].values():
            if client.get('looks') is not None:
                client['stages'] = stages_of([tuple(r) for r in client['looks']], [tuple(f) for f in client.get('frames', [])])
            for row in client.get('sounds', []):    # a census without positions (the first of 2 Dec): its gain is all there is
                for v in row[2].get('v', []):
                    v.setdefault('eff', v.get('gain', -1.0))
                    v.setdefault('p', -1.0)
        if 'audio_samples' in data:
            spot_audio(data)
        for path in samples or ():
            attach_samples(data, path)
        for k, client in data['clients'].items():
            for stage in client.get('stages', {}).values():
                counters = sampled_counters(data, k, stage['ticks'])
                if counters:
                    stage['counters'] = {**{n: v for n, v in stage['counters'].items() if v[0] > 0}, **{'sampled ' + n: v for n, v in counters.items()}}
    rep = rc.Report('render parity (%s)' % results)
    if 'A' not in runs and 'S1' in runs:     # one-X4 runs only: player 1's solo is the base
        runs['A'] = runs.pop('S1')
        rep.note('run A: the solo run S1 (player 1, one X4)')
    if 'R' not in runs and 'SR' in runs:      # ...and their control: S1 again
        runs['R'] = runs.pop('SR')
        rep.note('run R: the solo run SR (player 1 again, one X4)')
    if 'A' not in runs:
        rep.check('run A', False, 'no run-A.json')
        return rep, {}
    for which, data in sorted(runs.items()):
        for line in data.get('stops', []):
            rep.check('run %s running' % which, False, line)
        viewer = str(data['viewer'])
        if viewer in data['clients'] and not data['clients'][viewer].get('gate_answers'):
            rep.note('run %s: the gate gave no render statistics (an older DLL?): engine rows only from what came' % which)
        rep.note('run %s: %s, %s' % (which, data['run_dir'], 'in sync' if data.get('in_sync') else 'NOT in sync: ' + str(data.get('first_desync'))))
    all_rows = {}
    (results / 'pairs').mkdir(exist_ok=True)
    # p1-view's engine counters from the control run when run A has no outside samples of its own (a sampler started
    # after run A): R is the same view on the same ticks
    if 'R' in runs and not runs['A'].get('render_samples') and runs['R'].get('render_samples'):
        base_stages = runs['A']['clients'].get('1', {}).get('stages', {})
        for name, stage in runs['R']['clients'].get('1', {}).get('stages', {}).items():
            if name in base_stages:
                base_stages[name]['counters'].update({k: v for k, v in stage['counters'].items() if k.startswith('sampled ')})
        runs['A']['render_samples'] = runs['R']['render_samples']
        rep.note("run A had no outside samples: p1-view's sampled engine counters are run R's (the same view on the same ticks)")
    control = None
    if 'R' in runs:                   # the control: p1-view twice; what differs there is the runs' own noise
        rows, _ = compare(runs['A'], runs['R'], 1, 1, ('p1-view', 'p1-again'))
        all_rows['R'] = rows
        rep.check('control: p1-view twice', not rows, '%d row(s) beyond noise' % len(rows) if rows else 'every spot equal within noise',
                  ['%s: %s  p1 %s  again %s  (noise %s)' % (s, w, a, b, n) for s, w, a, b, n in rows])
        control = control_of(runs['A'], runs['R'])
    for which, client, label in (('B', 2, 'p2-view'), ('C', 3, 'p3-view'), ('S2', 2, 'p2-solo')):
        if which not in runs:
            continue
        rows, notes = compare(runs['A'], runs[which], 1, client, ('p1-view', label), control)
        all_rows[which] = rows
        rep.check('%s against p1-view' % label, not rows, '%d row(s) beyond noise' % len(rows) if rows else 'every spot equal within noise',
                  ['%s: %s  p1 %s  %s %s  (noise %s)' % (s, w, a, label[:2], b, n) for s, w, a, b, n in rows])
        for s, w, a, b, n in rows[6:]:
            rep.note('  %s: %s  p1 %s  %s %s  (noise %s)' % (s, w, a, label[:2], b, n))
        for n in notes:
            rep.note(n)
        for path in pairs(runs['A'], runs[which], 1, client, results / 'pairs', ('p1-view', label)):
            rep.note('pair: %s' % path)
    # the duet: within one run every client beside the viewer at one fight; client k's level against client 1's
    for which, data in sorted(runs.items()):
        for k, (a, b, diff, se, n) in sorted(duet_pairs(data).items()):
            noise = max(DUET_FLOOR, 3 * se)
            rep.check('duet %s: client %s beside client 1 (viewer p%d)' % (which, k, data['viewer']), abs(diff) <= noise,
                      'client 1 %.1f dB, client %s %.1f dB, difference %+.1f dB (noise %.1f, %d samples)' % (a, k, b, diff, noise, n))
        for k, m in sorted(duet_voices(data).items()):
            top = lambda d: ', '.join('%s x%d' % kv for kv in sorted(d.items(), key=lambda kv: -kv[1])[:5]) or '-'
            rep.note('duet %s voices: client %s against client 1: %d heard by both, gain %s dB (median), distance %s m; '
                     'only client 1: %s; only client %s: %s' % (which, k, m['matched'], '-' if m['db'] is None else '%+.1f' % m['db'],
                                                               '-' if m['dist'] is None else '%+.0f' % m['dist'], top(m['only1']), k, top(m['onlyk'])))
    # the census of the voices: the class volumes of every client (the same settings everywhere), the voices per spot
    for which, data in sorted(runs.items()):
        classes = {k: (census_summary(data, k, s['name']) or {}).get('cls') for k in data['clients'] for s in STAGES[:1]}
        known = {k: c for k, c in classes.items() if c}
        if len(set(tuple(round(x, 4) for x in c) for c in known.values())) > 1:
            rep.check('run %s: every client the same class volumes' % which, False, ' / '.join('c%s %s' % (k, c) for k, c in sorted(known.items())))
        for stage in [s['name'] for s in STAGES] + [FOOT['name']]:
            for k in sorted(data['clients']):
                found = census_summary(data, k, stage)
                if found:
                    rep.note('census %s %s client %s%s: %s' % (which, stage, k, ' (viewer)' if str(data['viewer']) == k else '', census_line(found)))
    for line in summary(runs):
        rep.note(line)
    (results / 'report.txt').write_text(rep.text() + chr(10), encoding='utf-8')
    (results / 'rows.json').write_text(json.dumps(all_rows, indent=1), encoding='utf-8')
    return rep, all_rows


SUMMARY = (('picture', 'lum_mean', 'lum'), ('picture', 'mid_lum', 'mid'), ('picture', 'bright', 'bright'),
           ('picture', 'detail', 'detail'), ('engine', 'sampled lod_pick peak', 'lod'), ('engine', 'sampled draw_entry peak', 'draws'),
           ('engine', 'sampled body_queue peak', 'bodies'), ('engine', 'sampled field_pass+0 peak', 'field_pass'),
           ('engine', 'sampled effect_tried peak', 'fx_tried'), ('engine', 'sampled effect_culled peak', 'fx_culled'),
           ('field', 'asteroids', 'asteroids'), ('audio', 'db', 'dB'), ('census', 'play', 'voices'), ('census', 'gain', 'gain'))


def summary(runs):
    """One line per spot and view: the headline numbers, whatever the verdict (the report's table)."""
    out = ['summary (pictures: luminance 0..255, bright share, detail; engine: per drawn frame; asteroids within %d km; '
           'audio: mean peak dB):' % (FIELD_M // 1000)]
    views = [(w, runs[w]['viewer']) for w in ('A', 'R', 'B', 'C', 'S2') if w in runs]
    for stage in [s['name'] for s in STAGES] + [FOOT['name']]:
        for which, viewer in views:
            data, parts = runs[which], []
            images = stage_images(data, viewer).get(stage, {}).get('values', {})
            st = data['clients'].get(str(viewer), {}).get('stages', {}).get(stage, {})
            for kind, key, short in SUMMARY:
                if kind == 'picture':
                    value = mean_sd(images.get(key, []))[0]
                    text = None if value is None else ('%.3f' % value if key == 'bright' else '%.1f' % value)
                elif kind == 'engine':
                    value = (st.get('counters') or {}).get(key)
                    text = None if value is None else '%.2f' % value[0]
                elif kind == 'field':
                    value = data['clients'].get(str(viewer), {}).get('fields', {}).get(stage)
                    text = None if value is None else '%d/%d' % (value['asteroids'], value['near'])
                elif kind == 'census':
                    value = census_summary(data, viewer, stage)
                    text = None if value is None else ('%.1f' % value['play'] if key == 'play' else '%.3f' % value['gain'])
                else:
                    peaks = data['audio'].get(str(viewer), {}).get(stage, [])
                    text = '%.1f' % mean_sd([db(p) for p in peaks])[0] if peaks else None
                parts.append('%s=%s' % (short, text if text is not None else '-'))
            label = 'p1-again' if which == 'R' else 'p%d-solo' % viewer if which in SOLO_RUNS else 'p%d-view' % viewer
            out.append('  %-8s %s: %s' % (stage, label, ' '.join(parts)))
    return out


# ---------------------------------------------------------------------------------------------------------------------
def held(locks, body, want='two'):
    """body() under the PC's slots (x4-a + x4-b; one-X4 runs only: x4-d), with a run's memory rule: 12 GB free before
    each X4 (the launcher waits for it before every client's start), not the sum up front."""
    if not locks:
        return body()
    got = locks.acquire(want)
    log('locks: %s' % ','.join(got))
    try:
        rc.wait_for_memory(LAUNCH_FLOOR_GB, log)
        return body()
    finally:
        locks.done()


def sessions_for(args, repo, dll, which):
    """The session folder of each player count the runs need: --session2/--session3, else made once (x4ls new-session,
    one capture X4, as the release check's checks make theirs)."""
    out = {}
    for players in sorted({RUNS[w][1] for w in which}):
        given = getattr(args, 'session%d' % players)
        if given:
            out[players] = Path(given)
        else:
            out[players] = rc.fresh_session(repo, dll, players, rc.WORK / 'sessions' / ('cadet-%dp-here' % players), 6, display=args.display, lanes=args.lanes)
    return out


def cmd_run(args):
    dll = Path(args.gate_dll)
    repo = ROOT
    which = [w.strip().upper() for w in args.runs.split(',') if w.strip()]
    unknown = [w for w in which if w not in RUNS]
    if unknown:
        raise SystemExit('--runs: no run %s (%s)' % (','.join(unknown), ','.join(RUNS)))
    solo_only = all(w in SOLO_RUNS for w in which)
    if 'A' not in which and not solo_only:
        raise SystemExit('--runs needs A (the base every other view is compared with); solo runs alone may leave it out '
                         '(their run-S1.json from another results folder can be put beside them)')
    results = WORK / 'results' / ('render-%s%s' % (time.strftime('%Y%m%d-%H%M%S'), args.tag))
    results.mkdir(parents=True, exist_ok=True)
    os.environ['X4LS_CLIENT_CONFIG'] = ';'.join('%d:%s' % (k, CLIENT_SETTINGS) for k in range(1, 4))
    os.environ.setdefault('X4LS_LAUNCH_MIN_FREE_GB', str(LAUNCH_FLOOR_GB))
    if args.locks and solo_only:      # one X4 at a time: the one-instance slot x4-d (PROFILES.txt), never the queued pair
        locks = rc.Locks(args.lock_name, args.lock_what, slots=['x4-d'], log=log, skip_queue=True)
    else:
        locks = rc.Locks(args.lock_name, args.lock_what, slots=['x4-a', 'x4-b'], log=log) if args.locks else None
    if args.three_clients and locks:
        locks.slots = {'x4-a', 'x4-b', 'x4-d'}
        locks.three = rc.CHAT_THREE

    def body():
        sessions = sessions_for(args, repo, dll, which)
        for w in which:
            run_one(args, w, sessions[RUNS[w][1]], dll, repo, results, locks)
    if args.three_clients:
        held3(locks, body)
    else:
        held(locks, body, 'one' if solo_only else 'two')
    rep, rows = report(results)
    print(rep.text())
    log('results: %s' % results)
    return 1 if rep.failed else 0


def held3(locks, body):
    if not locks:
        return body()
    got = locks.acquire('three')
    log('locks: %s' % ','.join(got))
    try:
        rc.wait_for_memory(LAUNCH_FLOOR_GB, log)
        return body()
    finally:
        locks.done()


def add_run_args(p):
    p.add_argument('--gate-dll', required=True)
    p.add_argument('--session2', help='a made two-player cadet session folder (session.json, session-save.xml.gz)')
    p.add_argument('--session3', help='the same with three players (run C)')
    p.add_argument('--runs', default='A,B,C', help='A (player 1 views), B (player 2), C (player 3), R (A again: the control, '
                   'the noise of the runs themselves), S1/S2 (player 1 or 2 of a 2-player session as one X4, --solo: on '
                   'x4-d alone when every run is one), SR (S1 again: the solo runs\' control); default A,B,C')
    p.add_argument('--three-clients', action='store_true', help='run C with three X4 (x4-a, x4-b, x4-d) instead of --solo 3')
    p.add_argument('--lanes', default=LANES)
    p.add_argument('--display', type=int, default=3)
    p.add_argument('--size', default=SIZE)
    p.add_argument('--locks', action='store_true', help="take this PC's slots by C:/x4ls-locks (and wait for them)")
    p.add_argument('--lock-name', default=NAME)
    p.add_argument('--lock-what', default='render parity: runs A, B (2 clients at 150 ms) and C (--solo 3), lanes ' + LANES)
    p.add_argument('--first-profile', type=int, help='without --locks: X4LS_FIRST_PROFILE of the profiles this run may use')
    p.add_argument('--keep-logs', action='store_true')
    p.add_argument('--tag', default='')
    p.add_argument('--set', action='append', default=[], help="another overlay setting for every run (build_play_overlay's --set "
                   "KEY=LUA, e.g. native_gate_field_stores=true): an option the session defaults leave off")


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest='what', required=True)
    add_run_args(sub.add_parser('run', help='runs A, B and C and the verdict'))
    rep = sub.add_parser('report', help='the verdict of a results folder again (no X4)')
    rep.add_argument('results')
    rep.add_argument('--samples', action='append', default=[], help="an outside sampler's file (render_stats_sampler.py) for "
                     'runs that had none of their own')
    pl = sub.add_parser('plan', help='the plans of one run as the overlay gets them (no X4)')
    pl.add_argument('viewer', type=int)
    pl.add_argument('players', type=int)
    pl.add_argument('--session', required=True)
    args = p.parse_args(argv)
    if args.what == 'run':
        return cmd_run(args)
    if args.what == 'report':
        r, _ = report(args.results, args.samples)
        print(r.text())
        return 1 if r.failed else 0
    ids = codes_to_ids(Path(args.session) / 'session-save.xml.gz')
    print(rc.lua(plans(args.viewer, args.players, ids)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
