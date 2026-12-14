"""The walk trace: what each client drew in every frame while players walk (RENDER_FOOT_ROW, presentation/render/render_foot.h).

    python tools/dev/walk_trace.py CLIENT.log [CLIENT2.log ...] [--from TICK] [--to TICK] [--csv OUT_PREFIX] [--json OUT]

A row per drawn frame (native_gate_render_foot = 'observe' or true, with native_gate_render_foot_rows = true): the tick, a step
or render-only frame, its time, the display offsets, this client's camera in its zone (and whether its player walks), and for
each other player's stand-in figure its drawn place in its room, its place in the zone, its player's own place and its body's
animation controls (motion, elapsed). What this reports, per client:
  frames      frames per step, the time between two drawn frames (median, p90, p99, max) and between two steps
  camera      while this client's player walks: how far the camera moved in each frame, the frames it stood still while the
              walk went on (held), and the judder: each frame's speed (moved / time since the last frame) against the walk's
              speed around it (rms of the ratio's deviation from 1; held frames count as 0)
  figures     the same for each other player's figure while it moves (held render-only frames, judder), its steps back
              (against its way of the last 8 steps: the walk restarting), how far behind its player it is, the period of
              its slow steps (the strongest lag of their autocorrelation, in steps)
  animation   the current motion's elapsed time from step to step: advanced (by about a step), frozen, caught up (more than
              1.5 steps at once), restarted (back to the start), and how often the current motion changed
  jumps       each other player's jumps (its FPC in the air at the step frames, j<slot>=lift:ground): per jump the steps in
              the air, how high its player rose (its FPC height over the step before), how high its figure was drawn
              (the lift, every frame of the jump and the landing step's frames) and the frames drawn lifted
All numbers are per client: each draws what it simulated, with its own frame timing."""
import argparse
import json
import math
import re
import statistics
import sys
from pathlib import Path

ROW = re.compile(r'RENDER_FOOT_ROW (seq=.*)$')
FIELD = re.compile(r'(\w+)=(\S+)')
TICK_S = 1.0 / 30.0


def parse_person(text):
    """'id:drawn:local:yaw:zone:player:pyaw:anims[*cur]' -> dict (mm, mrad, elapsed in s)."""
    parts = text.split(':')
    p = {'id': parts[0], 'drawn': parts[1] in ('1', '2'), 'followed': parts[1] == '2'}
    rest = parts[2:]
    def xyz(t):
        return None if t == '-' else tuple(float(v) / 1000.0 for v in t.split(','))
    p['local'] = xyz(rest[0]) if rest else None
    p['yaw'] = None if len(rest) < 2 or rest[1] == '-' else float(rest[1]) / 1000.0
    p['zone'] = xyz(rest[2]) if len(rest) > 2 else None
    p['player'] = xyz(rest[3]) if len(rest) > 3 else None
    p['pyaw'] = None if len(rest) < 5 or rest[4] == '-' else float(rest[4]) / 1000.0
    anims, current = [], None
    tail = rest[5] if len(rest) > 5 else ''
    if '*' in tail:
        tail, cur = tail.split('*', 1)
        current = int(cur)
    for item in filter(None, tail.split(',')):
        motion, elapsed = item.split('/')
        anims.append((motion, float(elapsed) / 10000.0))
    p['anims'] = anims
    p['current'] = anims[current] if current is not None and current < len(anims) else None
    return p


def parse_line(line):
    m = ROW.search(line)
    if not m:
        return None
    f = dict(FIELD.findall(m.group(1)))
    if not all(k in f for k in ('seq', 'tick', 'kind', 'us', 's', 'sc')):
        return None          # a row X4's log cut (a line of a long drain)
    # the time a frame is shown (pus: the gate's own estimate of its presentation; slot 10's time for older rows: a
    # render-only frame's slot 10 runs at its start, a step frame's at the end of the step, so those times mislead)
    row = {'seq': int(f['seq']), 'tick': int(f['tick']), 'render': f['kind'] in ('render', 'mid'), 'mid': f['kind'] == 'mid', 'slot10_us': int(f['us']),
           'us': int(f.get('pus', f['us'])), 'mode': f.get('m', ''),
           's': float(f['s']), 'sc': float(f['sc']), 'walk': f.get('walk') == '1', 'people': {}}
    cam = f.get('cam', '-')
    if cam.startswith('-'):
        row['cam'] = None
    else:
        v = [float(x) / 1000.0 for x in cam.split(',')]
        row['cam'], row['fwd'] = tuple(v[:3]), tuple(v[3:6])
    for key, value in f.items():
        if re.fullmatch(r'p\d+', key):
            row['people'][int(key[1:])] = parse_person(value)
    for key, value in f.items():         # the jump: j<slot>=lift mm:ground (1 on the ground, 0 in the air)
        if re.fullmatch(r'j\d+', key) and int(key[1:]) in row['people'] and ':' in value:
            lift, ground = value.split(':', 1)
            row['people'][int(key[1:])].update(lift=float(lift) / 1000.0, ground=int(ground))
    return row


def read_rows(path, first=None, last=None, mode=None):
    rows, seen = [], set()
    with open(path, encoding='utf-8', errors='replace') as handle:
        for line in handle:
            if 'RENDER_FOOT_ROW' not in line:
                continue
            row = parse_line(line)
            if row is None or row['seq'] in seen:
                continue
            if (first is not None and row['tick'] < first) or (last is not None and row['tick'] > last):
                continue
            if mode and row['mode'] != mode:
                continue
            seen.add(row['seq'])
            rows.append(row)
    rows.sort(key=lambda r: r['seq'])
    return rows


def dist(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def pct(values, q):
    if not values:
        return float('nan')
    s = sorted(values)
    return s[min(len(s) - 1, max(0, int(round(q * (len(s) - 1)))))]


def frames_report(rows):
    steps = [r for r in rows if not r['render']]
    gaps = [(b['us'] - a['us']) / 1000.0 for a, b in zip(rows, rows[1:]) if b['us'] > a['us']]
    step_gaps = [(b['us'] - a['us']) / 1000.0 for a, b in zip(steps, steps[1:]) if b['tick'] == a['tick'] + 1]
    ticks = (steps[-1]['tick'] - steps[0]['tick'] + 1) if steps else 0
    return {'frames': len(rows), 'steps': len(steps), 'render_frames': len(rows) - len(steps), 'mid_frames': sum(1 for r in rows if r.get('mid')),
            'frames_per_step': len(rows) / ticks if ticks else float('nan'),
            'frame_ms': {'median': pct(gaps, 0.5), 'p90': pct(gaps, 0.9), 'p99': pct(gaps, 0.99), 'max': max(gaps) if gaps else float('nan')},
            'step_ms': {'median': pct(step_gaps, 0.5), 'p90': pct(step_gaps, 0.9), 'p99': pct(step_gaps, 0.99), 'max': max(step_gaps) if step_gaps else float('nan')},
            'fps': 1000.0 / statistics.mean(gaps) if gaps else float('nan')}


def motion_report(samples, moving_mm=2.0, window=6):
    """samples: [(row, position)] in frame order (None = not drawn). Per frame: moved (m), dt (s), within runs of
    consecutive frames (a gap, a frame without the position or another mode's frames start a new run). A frame is 'moving'
    when the path over the surrounding window advances; held = a moving frame that did not move; judder = rms of
    (speed / local mean speed - 1) over moving frames, with p90 of |speed / local mean speed - 1|."""
    out = {'frames': 0, 'moving': 0, 'held': 0, 'held_render': 0, 'held_step': 0, 'judder_rms': float('nan'), 'judder_p90': float('nan'),
           'step_mm_median': float('nan')}
    runs, run = [], []
    for r, p in samples:
        if p is None or (run and r['seq'] != run[-1][0]['seq'] + 1):
            if len(run) >= 3:
                runs.append(run)
            run = []
        if p is not None:
            run.append((r, p))
    if len(run) >= 3:
        runs.append(run)
    ratios, held, held_r, held_s, moving, frames, steps_mm = [], 0, 0, 0, 0, 0, []
    for pts in runs:
        moved, dts, kinds = [], [], []
        for (ra, pa), (rb, pb) in zip(pts, pts[1:]):
            moved.append(dist(pa, pb))
            dts.append(max(1e-4, (rb['us'] - ra['us']) / 1e6))
            kinds.append(rb['render'])
        frames += len(moved)
        steps_mm += [m * 1000.0 for m in moved if m * 1000.0 >= 0.3]
        for i in range(len(moved)):
            lo, hi = max(0, i - window), min(len(moved), i + window + 1)
            span_m, span_t = sum(moved[lo:hi]), sum(dts[lo:hi])
            if span_m * 1000.0 < moving_mm * (hi - lo):
                continue
            moving += 1
            mean_speed = span_m / span_t
            ratios.append((moved[i] / dts[i]) / mean_speed if mean_speed > 0 else 1.0)
            if moved[i] * 1000.0 < 0.3:
                held += 1
                if kinds[i]:
                    held_r += 1
                else:
                    held_s += 1
    out.update(frames=frames, moving=moving, held=held, held_render=held_r, held_step=held_s,
               judder_rms=math.sqrt(sum((x - 1.0) ** 2 for x in ratios) / len(ratios)) if ratios else float('nan'),
               judder_p90=pct([abs(x - 1.0) for x in ratios], 0.9) if ratios else float('nan'),
               step_mm_median=pct(steps_mm, 0.5))
    return out


def figure_report(rows, slot):
    samples = [(r, r['people'][slot]['local'] if slot in r['people'] and r['people'][slot]['local'] else None) for r in rows]
    out = {'motion': motion_report(samples)}
    # per step: the figure's place at each step frame; its progress along its way of the 8 steps before (back: below 0)
    steps = [(r['tick'], r['people'][slot]) for r in rows if not r['render'] and slot in r['people'] and r['people'][slot]['local']]
    progress, back, behind, drawn = [], 0, [], sum(1 for r in rows if slot in r['people'] and r['people'][slot]['drawn'])
    for i in range(1, len(steps)):
        (ta, a), (tb, b) = steps[i - 1], steps[i]
        if tb != ta + 1:
            progress.append(None)
            continue
        d = [y - x for x, y in zip(a['local'], b['local'])]
        along = math.hypot(d[0], d[2])
        if i >= 9 and all(steps[j][0] == steps[j - 1][0] + 1 for j in range(i - 8, i)):
            way = [y - x for x, y in zip(steps[i - 9][1]['local'], a['local'])]
            length = math.hypot(way[0], way[2])
            if length > 0.2:
                along = (d[0] * way[0] + d[2] * way[2]) / length
                if along < -1e-4:
                    back += 1
        progress.append(along)
        if b['player']:
            behind.append(math.hypot(b['player'][0] - b['local'][0], b['player'][2] - b['local'][2]))
    out['steps'] = len(steps)
    out['steps_back'] = back
    out['drawn_frames'] = drawn
    valid = [s for s in progress if s is not None]
    moving = [s for s in valid if s > 0.005]
    out['step_speed_mps'] = {'median': pct(moving, 0.5) * 30 if moving else float('nan'), 'p10': pct(moving, 0.1) * 30 if moving else float('nan')}
    # slow steps: progress below 40 % of the median while the figure walks; their period by autocorrelation
    if moving:
        med = pct(moving, 0.5)
        flags = [1.0 if (s is not None and s < 0.4 * med) else 0.0 for s in progress]
        out['slow_steps'] = int(sum(flags))
        best, lag_best = 0.0, None
        mean = sum(flags) / len(flags)
        for lag in range(2, 31):
            c = sum((flags[i] - mean) * (flags[i - lag] - mean) for i in range(lag, len(flags)))
            if c > best:
                best, lag_best = c, lag
        out['slow_period_steps'] = lag_best
        out['walking_steps'] = len(moving)
    out['behind_m'] = {'median': pct(behind, 0.5), 'max': max(behind) if behind else float('nan')}
    out['animation'] = animation_report(rows, slot)
    out['jump'] = jump_report(rows, slot)
    return out


def animation_report(rows, slot):
    """The current motion's elapsed from one step frame to the next (and from frame to frame)."""
    steps = [(r['tick'], r['people'][slot]['current']) for r in rows if not r['render'] and slot in r['people']]
    adv = {'step': 0, 'frozen': 0, 'caught_up': 0, 'restarted': 0, 'changed': 0, 'other': 0}
    increments = []
    for (ta, a), (tb, b) in zip(steps, steps[1:]):
        if tb != ta + 1 or not a or not b:
            continue
        if a[0] != b[0]:
            adv['changed'] += 1
            continue
        d = b[1] - a[1]
        increments.append(d)
        if d < -1e-4:
            adv['restarted'] += 1
        elif abs(d) <= 1e-4:
            adv['frozen'] += 1
        elif d <= 1.5 * TICK_S:
            adv['step'] += 1
        elif d > 1.5 * TICK_S:
            adv['caught_up'] += 1
        else:
            adv['other'] += 1
    frames = [r['people'][slot]['current'] for r in rows if slot in r['people']]
    frame_changes = sum(1 for a, b in zip(frames, frames[1:]) if a and b and a[0] == b[0] and abs(b[1] - a[1]) > 1e-4)
    render_moves = sum(1 for r, a, b in zip(rows[1:], frames, frames[1:]) if r['render'] and a and b and a[0] == b[0] and abs(b[1] - a[1]) > 1e-4)
    adv['increment_ms'] = {'median': pct(increments, 0.5) * 1000 if increments else float('nan'),
                           'p90': pct(increments, 0.9) * 1000 if increments else float('nan')}
    adv['frames_advanced'] = frame_changes
    adv['render_frames_advanced'] = render_moves
    adv['motions'] = len({c[0] for c in frames if c})
    return adv


def jump_report(rows, slot):
    """The jumps of that slot's player as this client drew its figure: a jump is a run of step frames with its player in
    the air (ground 0), the ticks one apart. rise: its player's height (FPC y) over the step frame before the run; lift: the
    largest lift drawn in any frame from the run's first tick to its landing step (the frames of that tick included)."""
    steps = [r for r in rows if not r['render'] and slot in r['people'] and 'ground' in r['people'][slot]]
    jumps, run, before = [], [], None
    def close():
        if not run:
            return
        first, last = run[0]['tick'], run[-1]['tick'] + 1
        frames = [r['people'][slot] for r in rows if first <= r['tick'] <= last and slot in r['people'] and 'lift' in r['people'][slot]]
        lifts = [p['lift'] for p in frames]
        heights = [r['people'][slot]['player'][1] for r in run if r['people'][slot]['player']]
        base = before['people'][slot]['player'] if before is not None and before['people'][slot]['player'] else None
        jumps.append({'tick': first, 'air_steps': len(run), 'rise_m': max(heights) - base[1] if heights and base else float('nan'),
                      'lift_m': max(lifts) if lifts else 0.0, 'lifted_frames': sum(1 for x in lifts if x > 0), 'frames': len(frames)})
    for r in steps:
        p = r['people'][slot]
        if p['ground'] == 0 and (not run or r['tick'] == run[-1]['tick'] + 1):
            run.append(r)
            continue
        close()
        run = [r] if p['ground'] == 0 else []
        if p['ground'] != 0:
            before = r
    close()
    return {'jumps': len(jumps), 'air_steps': sum(j['air_steps'] for j in jumps), 'lift_max_m': max((j['lift_m'] for j in jumps), default=0.0),
            'lifted_frames': sum(j['lifted_frames'] for j in jumps), 'each': jumps}


def camera_report(rows):
    samples = [(r, r['cam'] if r.get('cam') and r['walk'] else None) for r in rows]
    return motion_report(samples)


def report(path, first=None, last=None, mode=None):
    rows = read_rows(path, first, last, mode)
    out = {'log': str(path), 'rows': len(rows)}
    if not rows:
        return out
    out['ticks'] = (rows[0]['tick'], rows[-1]['tick'])
    out['frames'] = frames_report(rows)
    walking = [r for r in rows if r['walk']]
    out['walk_frames'] = len(walking)
    out['camera'] = camera_report(rows)
    slots = sorted({k for r in rows for k in r['people']})
    out['figures'] = {k: figure_report(rows, k) for k in slots}
    asks = walk_asks(path, rows[0]['tick'], rows[-1]['tick'])
    for k, g in out['figures'].items():
        g['asks'] = asks.get(k)
    return out


AVATAR = re.compile(r'FOOT_AVATAR_AT slot=(\d+) .* steps=(\d+) .* placed=(\d+) walked=(\d+)')


def walk_asks(path, first, last):
    """The figures' walks asked by the script (FOOT_AVATAR_AT, every 30 steps of a walking player: the counts of placements
    and start_actor_walk calls): per slot (walks, placements, steps, walks a second)."""
    seen = {}
    with open(path, encoding='utf-8', errors='replace') as handle:
        for line in handle:
            m = AVATAR.search(line)
            if m:
                slot, steps, placed, walked = map(int, m.groups())
                seen.setdefault(slot, []).append((steps, placed, walked))
    out = {}
    for slot, rows in seen.items():
        if len(rows) < 2:
            continue
        (s0, p0, w0), (s1, p1, w1) = rows[0], rows[-1]
        out[slot] = {'walks': w1 - w0, 'placements': p1 - p0, 'steps': s1 - s0, 'per_s': (w1 - w0) * 30.0 / (s1 - s0) if s1 > s0 else float('nan')}
    return out


def write_csv(path, rows):
    with open(path, 'w', encoding='utf-8') as out:
        slots = sorted({k for r in rows for k in r['people']})
        head = ['seq', 'tick', 'render', 'us', 's', 'sc', 'walk', 'cam_x', 'cam_y', 'cam_z']
        for k in slots:
            head += ['p%d_%s' % (k, n) for n in ('drawn', 'x', 'y', 'z', 'yaw', 'player_x', 'player_z', 'motion', 'elapsed')]
        out.write(','.join(head) + '\n')
        for r in rows:
            cam = r.get('cam') or ('', '', '')
            line = [r['seq'], r['tick'], int(r['render']), r['us'], r['s'], r['sc'], int(r['walk']), *cam]
            for k in slots:
                p = r['people'].get(k)
                if not p or not p['local']:
                    line += [''] * 9
                    continue
                cur = p['current'] or ('', '')
                line += [int(p['drawn']), *p['local'], p['yaw'], *(p['player'][0::2] if p['player'] else ('', '')), cur[0], cur[1]]
            out.write(','.join(str(x) for x in line) + '\n')


def fmt(value):
    if isinstance(value, float):
        return 'nan' if value != value else ('%.3f' % value if abs(value) < 100 else '%.0f' % value)
    if isinstance(value, dict):
        return '/'.join(fmt(v) for v in value.values())
    return str(value)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('logs', nargs='+', type=Path)
    ap.add_argument('--from', dest='first', type=int)
    ap.add_argument('--to', dest='last', type=int)
    ap.add_argument('--csv', help='per-frame CSV per log: PREFIX-c<N>.csv')
    ap.add_argument('--mode', help="only the frames drawn in this mode (m=; native_gate_render_foot = 'cycle' runs all three in turn)")
    ap.add_argument('--json', type=Path)
    args = ap.parse_args(argv)
    results = []
    for n, log in enumerate(args.logs, 1):
        r = report(log, args.first, args.last, args.mode)
        results.append(r)
        print('== %s: %d rows%s' % (log, r['rows'], ', ticks %d..%d' % r['ticks'] if r.get('ticks') else ''))
        if not r['rows']:
            continue
        f = r['frames']
        print('  frames %d (%d steps, %d render-only): %.2f a step, %.1f fps; frame ms median/p90/p99/max %s; step ms %s' %
              (f['frames'], f['steps'], f['render_frames'], f['frames_per_step'], f['fps'], fmt(f['frame_ms']), fmt(f['step_ms'])))
        c = r['camera']
        print('  camera walking: %d frames, moving %d, held %d (render %d, step %d), judder rms %s, %s mm a moving frame' %
              (r['walk_frames'], c['moving'], c['held'], c['held_render'], c['held_step'], fmt(c['judder_rms']), fmt(c['step_mm_median'])))
        for k, g in r['figures'].items():
            m, a = g['motion'], g['animation']
            print('  figure of slot %d: moving frames %d, held %d (render %d, step %d), judder rms %s, drawn moved in %d frames' %
                  (k, m['moving'], m['held'], m['held_render'], m['held_step'], fmt(m['judder_rms']), g['drawn_frames']))
            print('    steps %d, speed median/p10 %s m/s, steps back %d, slow steps %s (period %s steps), behind its player %s m' %
                  (g['steps'], fmt(g['step_speed_mps']), g['steps_back'], g.get('slow_steps', '-'), g.get('slow_period_steps', '-'), fmt(g['behind_m'])))
            if g.get('asks'):
                print('    the script asked %(walks)d walks and %(placements)d placements in %(steps)d steps of its player walking: %(per_s).2f walks a second' % g['asks'])
            print('    animation: steps advanced %d, frozen %d, caught up %d, restarted %d, motion changed %d; increment ms %s; '
                  'frames advanced %d (render-only %d); motions %d' %
                  (a['step'], a['frozen'], a['caught_up'], a['restarted'], a['changed'], fmt(a['increment_ms']), a['frames_advanced'],
                   a['render_frames_advanced'], a['motions']))
            j = g['jump']
            if j['jumps']:
                print('    jumps %d (%d steps in the air), drawn lifted in %d frames, highest %s m; each (tick, steps, rise m, lift m): %s' %
                      (j['jumps'], j['air_steps'], j['lifted_frames'], fmt(j['lift_max_m']),
                       ' '.join('%d/%d/%s/%s' % (e['tick'], e['air_steps'], fmt(e['rise_m']), fmt(e['lift_m'])) for e in j['each'])))
        if args.csv:
            write_csv('%s-c%d.csv' % (args.csv, n), read_rows(log, args.first, args.last, args.mode))
    if args.json:
        args.json.write_text(json.dumps(results, indent=1, default=str), encoding='utf-8')
    return 0


if __name__ == '__main__':
    sys.exit(main())
