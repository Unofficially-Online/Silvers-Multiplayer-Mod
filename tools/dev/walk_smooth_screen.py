"""What the screen showed of a walk: a client's WALK_SMOOTH_ROW lines replayed onto its display's refresh grid.

    python tools/dev/walk_smooth_screen.py ENGINE_OUTPUT_LOG [--from TICK] [--to TICK] [--hz HZ] [--json]

Why (walk-smooth-2, 10 Dec). The first live run of native_gate_walk_smooth (wa1) showed the gate's own walk= figures
counting the rig's stops and starts, and the drawn clocks scored against the presents' CPU times, not against what the
display shows. A window or a borderless window with vsync off (the test clients' set-up) shows, at each refresh, the newest
picture presented by then: a picture that comes late is shown one refresh more (a repeat), two in one refresh show only the
second (one never shown). This tool chains the rows' real present intervals (interval_ms), lays a refresh grid over them
at 16 phases, and reports per refresh what moved:

  repeats    refreshes that showed the picture before again (while the game made pictures),
  never      pictures that no refresh showed,
  judder     the shown drawn time's advance per refresh against the even advance (refresh / step period), rms, in steps,
             for the scene's clock (d), the eye clock (e) and a perfect clock at the real present times (what no clock can
             do better than on this cadence),
  walk       the drawn eye's per-picture speed against its two neighbours while it walks (rms, stalls, jumps; a standing
             eye, a start and a stop count nothing: lockstep_walk_smooth_clock.h wsm_steady),
  intervals  the present intervals by picture kind (a new step's picture, the others), and the midstep holds (kind=2
             rows with shift_us > 0: native_gate_walk_smooth 'on'; 'observe' writes would-be holds in the status only).

A model of the display, not a measurement of it: the clip of a run (frame differences of a 60 fps recording) is the check
(wa2: 24.5 % of the recorded frames repeated while the view moved; this replay said 26-29 %). Under vsync on or a variable
refresh display the screen follows the presents differently."""
import argparse
import json
import math
import re
import statistics
import sys

ROW = re.compile(r'WALK_SMOOTH_ROW (.*)')
REFRESH = re.compile(r'NATIVE_GATE RENDER_FRAMES .*?\brefresh=(\d+)')
STALL, JUMP = 0.25, 1.75
WALK_MPS = 0.5


def parse(lines):
    rows, refresh = [], 0
    for line in lines:
        m = ROW.search(line)
        if m:
            kv = dict(p.split('=', 1) for p in m.group(1).split() if '=' in p)
            row = {k: float(v) for k, v in kv.items() if k != 'raw'}
            rows.append(row)
            continue
        m = REFRESH.search(line)
        if m and int(m.group(1)) >= 50:
            refresh = int(m.group(1))
    return rows, refresh


def segments(rows, first=None, last=None, gap_ms=250.0):
    """Runs of consecutive shown pictures: (present time ms, row) from 0 in each run."""
    out, cur = [], []
    for a, b in zip(rows, rows[1:]):
        inside = (first is None or b['tick'] >= first) and (last is None or b['tick'] <= last)
        ok = inside and b['seq'] == a['seq'] + 1 and 0 < b['interval_ms'] <= gap_ms and abs(b['e'] - a['e']) < 2 and abs(b['d'] - a['d']) < 4
        if not ok:
            if len(cur) > 8:
                out.append(cur)
            cur = []
            continue
        if not cur:
            cur = [(0.0, a)]
        cur.append((cur[-1][0] + b['interval_ms'], b))
    if len(cur) > 8:
        out.append(cur)
    return out


def screen(times, values, refresh_ms, want, phases=16):
    """Per refresh the newest picture's value; (sum of squared errors, refreshes, repeats, pictures never shown)."""
    sum2 = count = repeats = never = 0
    for ph in range(phases):
        v = times[0] + (ph + 0.5) / phases * refresh_ms
        k, last_k, last, shown = 0, None, None, 0
        while True:
            v += refresh_ms
            while k + 1 < len(times) and times[k + 1] <= v:
                k += 1
            if k + 1 >= len(times):
                break
            if k != last_k:
                shown += 1
            elif last_k is not None:
                repeats += 1
            if last is not None:
                sum2 += (values[k] - last - want) ** 2
                count += 1
            last, last_k = values[k], k
        never += len(times) - 1 - shown
    return sum2, count, repeats, never


def walk_measure(segs, period_ms):
    n = sum2 = stalls = jumps = 0
    floor = WALK_MPS * period_ms / 1000.0
    for seg in segs:
        samples = []
        for (t0, a), (t1, b) in zip(seg, seg[1:]):
            if a.get('pose') and b.get('pose'):
                m = math.dist((a['x'], a['y'], a['z']), (b['x'], b['y'], b['z']))
                samples.append((m, (t1 - t0) / period_ms) if m <= 1.0 else None)
            else:
                samples.append(None)
        for p, c, q in zip(samples, samples[1:], samples[2:]):
            if not (p and c and q):
                continue
            v0, v2 = p[0] / p[1], q[0] / q[1]
            if v0 > floor and v2 > floor:
                want = c[1] * 0.5 * (v0 + v2)
                n += 1
                sum2 += (c[0] / want - 1) ** 2
                if c[0] < STALL * want:
                    stalls += 1
                elif c[0] > JUMP * want:
                    jumps += 1
    return {'n': n, 'rms': math.sqrt(sum2 / n) if n else 0.0, 'stalls': stalls, 'jumps': jumps}


def analyse(rows, refresh_hz, first=None, last=None):
    segs = segments(rows, first, last)
    if not segs:
        return {'pictures': 0}
    span = sum(seg[-1][0] for seg in segs)
    steps = sum(seg[-1][1]['tick'] - seg[0][1]['tick'] for seg in segs)
    period = span / steps if steps > 0 else 1000.0 / 30
    refresh_ms = 1000.0 / refresh_hz
    want = refresh_ms / period
    result = {'pictures': sum(len(s) for s in segs), 'refresh_hz': refresh_hz, 'step_period_ms': round(period, 2)}
    for name, value in (('scene', lambda t, r, off: r['d']), ('eye', lambda t, r, off: r['e']), ('perfect', lambda t, r, off: t / period + off)):
        s2 = cnt = rep = nev = 0
        for seg in segs:
            off = seg[0][1]['d']
            times = [t for t, _ in seg]
            vals = [value(t, r, off) for t, r in seg]
            a, b, c, d = screen(times, vals, refresh_ms, want)
            s2, cnt, rep, nev = s2 + a, cnt + b, rep + c, nev + d
        result['judder_' + name] = round(math.sqrt(s2 / cnt), 4) if cnt else 0.0
        if name == 'perfect':
            result['repeats'] = round(rep / cnt, 4) if cnt else 0.0
            result['never'] = round(nev / (16 * sum(len(s) - 1 for s in segs)), 4)
    by_kind = {'step': [], 'other': []}
    holds = []
    for seg in segs:
        for (t0, a), (t1, b) in zip(seg, seg[1:]):
            by_kind['step' if b['tick'] != a['tick'] else 'other'].append(t1 - t0)
            if b.get('kind') == 2 and b.get('shift_us', 0) > 0:
                holds.append(b['shift_us'] / 1000.0)
    for k, v in by_kind.items():
        result['interval_' + k] = [round(statistics.mean(v), 2), round(statistics.pstdev(v), 2), len(v)] if v else [0, 0, 0]
    result['holds'] = [len(holds), round(statistics.mean(holds), 2) if holds else 0.0, round(max(holds), 2) if holds else 0.0]
    result['walk'] = walk_measure(segs, period)
    return result


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('log')
    ap.add_argument('--from', dest='first', type=int)
    ap.add_argument('--to', dest='last', type=int)
    ap.add_argument('--hz', type=int, help='the display refresh (default: the log\'s RENDER_FRAMES refresh=, else 60)')
    ap.add_argument('--json', action='store_true')
    a = ap.parse_args(argv)
    with open(a.log, encoding='utf-8', errors='replace') as f:
        rows, refresh = parse(f)
    r = analyse(rows, a.hz or refresh or 60, a.first, a.last)
    if a.json:
        print(json.dumps(r))
        return 0
    if not r['pictures']:
        print('no WALK_SMOOTH_ROW pictures (native_gate_walk_smooth_rows on?)')
        return 1
    w = r['walk']
    print(f"{r['pictures']} pictures, step period {r['step_period_ms']} ms, a {r['refresh_hz']} Hz screen (vsync off: the newest picture each refresh)")
    print(f"screen: repeats {100*r['repeats']:.1f} % of refreshes, never shown {100*r['never']:.1f} % of pictures; judder (steps rms per refresh): "
          f"scene {r['judder_scene']:.3f}, eye {r['judder_eye']:.3f}, a perfect clock {r['judder_perfect']:.3f}")
    print(f"intervals ms (mean/sd/n): a new step's picture {r['interval_step']}, the others {r['interval_other']}; midstep holds n/mean/max ms {r['holds']}")
    print(f"walk (centered): {w['n']} judged, rms {w['rms']:.3f}, stalls {w['stalls']}, jumps {w['jumps']}")
    return 0


if __name__ == '__main__':
    sys.exit(main())
