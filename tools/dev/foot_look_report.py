"""The own mouse look on foot from a client's log: latency, gain against plain X4, evenness (lockstep_foot_look.h).

Reads WALK_SMOOTH_ROW (one per shown picture: at_us, yaw = the drawn view, syaw = the step-sampled walking eye, lx = the
look values sent so far), FOOT_LOOK_SCRIPT segment rows and the last FOOT_LOOK status. X4 turns the view by
value * 0.004 rad per look value (the look step d7f0c0, linear), so plain X4's turn for the values sent is sent * 0.004.

  python tools/dev/foot_look_report.py LOG [--from-us T] [--to-us T]

Per eye (drawn, simulated): the lag that best explains the eye's turn by the look sent (least squares over the shown
pictures' increments, lags 0..400 ms), its gain against plain X4 (1.0 = the same turn) and the rms left; per scripted
segment between rests the turn of each eye against sent * 0.004 (after 0.5 s to settle), and still pictures mid-turn.
Use the segment gains for step-only input. Spreading a turn changes the increment fit even at exact total gain.
"""
import argparse
import math
import re
import sys

X4_RAD_PER_UNIT = 0.004
ROW = re.compile(r'WALK_SMOOTH_ROW (.*)')
SEG = re.compile(r'FOOT_LOOK_SCRIPT seg=(.*)')
STATUS = re.compile(r'FOOT_LOOK(?:_STOP)? (?:tick=\d+ )?(mode=.*)')
KV = re.compile(r'(\w+)=(\S+)')


def fields(text):
    return {k: v for k, v in KV.findall(text)}


def unwrap(values):
    out, last, off = [], None, 0.0
    for v in values:
        if last is not None:
            d = v - last
            if d > math.pi:
                off -= 2 * math.pi
            elif d < -math.pi:
                off += 2 * math.pi
        out.append(v + off)
        last = v
    return out


def read(lines):
    rows, segs, status = [], [], None
    for line in lines:
        m = ROW.search(line)
        if m:
            f = fields(m.group(1))
            if 'at_us' in f and f.get('pose') == '1':
                try:
                    rows.append({'t': float(f['at_us']) / 1e6, 'yaw': float(f['yaw']), 'syaw': float(f['syaw']),
                                 'pitch': float(f.get('pitch', 'nan')), 'spitch': float(f.get('spitch', 'nan')),
                                 'lx': float(f['lx']), 'tick': int(f['tick'])})
                except (KeyError, ValueError):
                    pass
            continue
        m = SEG.search(line)
        if m:
            f = fields('seg=' + m.group(1))
            try:
                sent = f.get('sent', '').split(',')
                if 'from_tick' in f and 'to_tick' in f and len(sent) == 2 and all(math.isfinite(float(v)) for v in sent):
                    segs.append({k: float(v) if k not in ('sent', 'total') else v for k, v in f.items()})
            except ValueError:
                pass
            continue
        m = STATUS.search(line)
        if m:
            status = m.group(1)
    rows.sort(key=lambda r: r['t'])
    if rows:
        for key in ('yaw', 'syaw'):
            for r, u in zip(rows, unwrap([r[key] for r in rows])):
                r[key + '_u'] = u
    return rows, segs, status


def at(rows, key, t):
    """The value of key at time t, linear between pictures (None outside)."""
    lo, hi = 0, len(rows) - 1
    if not rows or t < rows[0]['t'] or t > rows[-1]['t']:
        return None
    while hi - lo > 1:
        mid = (lo + hi) // 2
        if rows[mid]['t'] <= t:
            lo = mid
        else:
            hi = mid
    a, b = rows[lo], rows[hi]
    if b['t'] == a['t']:
        return a[key]
    return a[key] + (b[key] - a[key]) * (t - a['t']) / (b['t'] - a['t'])


def fit_lag(rows, eye, lags_ms=range(0, 401, 2)):
    """(lag ms, gain against plain X4, rms rad, n) minimizing the rms of the eye's increments against gain * the look
    sent lag earlier; None without motion."""
    best = None
    for lag in lags_ms:
        xs, ys = [], []
        for a, b in zip(rows, rows[1:]):
            la, lb = at(rows, 'lx', a['t'] - lag / 1e3), at(rows, 'lx', b['t'] - lag / 1e3)
            if la is None or lb is None:
                continue
            xs.append((lb - la) * X4_RAD_PER_UNIT)
            ys.append(b[eye + '_u'] - a[eye + '_u'])
        sxx = sum(x * x for x in xs)
        if len(xs) < 10 or sxx <= 0:
            continue
        k = sum(x * y for x, y in zip(xs, ys)) / sxx
        rms = math.sqrt(sum((y - k * x) ** 2 for x, y in zip(xs, ys)) / len(xs))
        if best is None or rms < best[2]:
            best = (lag, k, rms, len(xs))
    return best


def pct(values, q):
    if not values:
        return float('nan')
    s = sorted(values)
    return s[min(len(s) - 1, int(q * (len(s) - 1) + 0.5))]


def evenness(rows, rate_rad_s, t_from, t_to):
    ratios = []
    for a, b in zip(rows, rows[1:]):
        if a['t'] < t_from or b['t'] > t_to or b['t'] <= a['t']:
            continue
        want = rate_rad_s * (b['t'] - a['t'])
        if want != 0:
            ratios.append(abs((b['yaw_u'] - a['yaw_u']) / want - 1.0))
    return ratios


def scripted_turns(rows, segs):
    """Use the script's tick boundaries. The script clock and picture timestamps have different origins."""
    for prev, seg, following in zip(segs, segs[1:], segs[2:]):
        if any(float(v) for rest in (prev, following) for v in rest['sent'].split(',')):
            continue
        if prev['to_tick'] != seg['from_tick'] or seg['to_tick'] != following['from_tick']:
            continue
        window = [r for r in rows if prev['from_tick'] <= r['tick'] < following['to_tick']]
        moving = [r for r in window if seg['from_tick'] <= r['tick'] < seg['to_tick']]
        if not moving:
            continue
        start, end = moving[0]['t'], moving[-1]['t']
        before = next((r for r in reversed(window) if r['t'] <= start - 0.2), None)
        after = next((r for r in window if r['t'] >= end + 0.5), None)
        if not before or not after or any(b['t']-a['t'] > 0.25 for a, b in zip(window, window[1:])
                                          if before['t'] <= a['t'] < after['t']):
            continue
        middle = [r for r in moving if start + 0.25 <= r['t'] <= end - 0.25]
        for axis, key, sign, units in zip(('yaw', 'pitch'), ('yaw_u', 'pitch'), (1, -1), seg['sent'].split(',')):
            want = sign * float(units) * X4_RAD_PER_UNIT
            if not want or not math.isfinite(want + before[key] + after[key] + before['s'+key] + after['s'+key]):
                continue
            delta = [b[key]-a[key] for a, b in zip(middle, middle[1:])]
            yield dict(seg=int(seg['seg']), axis=axis, drawn=(after[key]-before[key])/want,
                       simulated=(after['s'+key]-before['s'+key])/want, pictures=len(delta),
                       start=start+0.25, end=end-0.25, rate=seg.get(axis+'_per_s'),
                       still=sum(abs(d) <= 1e-5 for d in delta))   # one unit of the logged angle's precision


def report(lines, t_from=None, t_to=None, out=sys.stdout):
    rows, segs, status = read(lines)
    if t_from is not None:
        rows = [r for r in rows if r['t'] >= t_from / 1e6]
    if t_to is not None:
        rows = [r for r in rows if r['t'] <= t_to / 1e6]
    if len(rows) < 10:
        print('too few WALK_SMOOTH_ROW pictures with at_us (native_gate_walk_smooth_rows, a footfeel DLL)', file=out)
        return None
    result = {'pictures': len(rows), 'status': status}
    for eye in ('yaw', 'syaw'):
        result[eye] = fit_lag(rows, eye)
    print('pictures %d  span %.1f s  FOOT_LOOK %s' % (len(rows), rows[-1]['t'] - rows[0]['t'], status or '-'), file=out)
    for eye, name in (('yaw', 'drawn view'), ('syaw', 'simulated eye')):
        r = result[eye]
        if r is None:
            print('%-14s no look motion' % name, file=out)
        else:
            print('%-14s lag %3d ms  increment fit gain %.3f  rms %.5f rad  (%d increments)' % (name, r[0], r[1], r[2], r[3]),
                  file=out)
    result['turns'] = list(scripted_turns(rows, segs))
    for turn in result['turns']:
        n = turn['pictures']
        still = ('%d/%d (%.1f%%)' % (turn['still'], n, 100*turn['still']/n)) if n else 'short turn'
        print('seg %(seg)d %(axis)s settled gain drawn %(drawn).3f simulated %(simulated).3f  still ' % turn + still, file=out)
    # Constant-rate stretches: the look counter's own rate between pictures, where it stays within 10 % for 0.5 s.
    lx_rate = [((b['lx'] - a['lx']) / (b['t'] - a['t']) if b['t'] > a['t'] else 0.0) for a, b in zip(rows, rows[1:])]
    steady = []
    i = 0
    while i < len(lx_rate):
        j = i
        while j + 1 < len(lx_rate) and lx_rate[i] != 0 and abs(lx_rate[j + 1] - lx_rate[i]) <= 0.1 * abs(lx_rate[i]):
            j += 1
        if lx_rate[i] != 0 and rows[j + 1]['t'] - rows[i]['t'] >= 0.5:
            steady.append((rows[i]['t'] + 0.3, rows[j + 1]['t'], lx_rate[i]))
        i = j + 1
    # Step-only dispatch leaves zeroes between changes of lx. The scripted rate is known independently
    # of those changes and of the gain inferred by fitting increments to them.
    scripted = [(s['start'], s['end'], s['rate']) for s in result['turns']
                if s['axis'] == 'yaw' and s['pictures'] and s['rate']]
    gain = result['yaw'][1] if result['yaw'] else 1.0
    if scripted:
        steady, gain = scripted, 1.0
    ratios = []
    for a, b, rate in steady:
        ratios += evenness(rows, rate * X4_RAD_PER_UNIT * gain, a, b)
    result['evenness'] = (pct(ratios, 0.5), pct(ratios, 0.9), pct(ratios, 0.99), len(ratios))
    print('turning evenly %d pictures in %d stretches: |advance / real time - 1| p50 %.3f p90 %.3f p99 %.3f'
          % (len(ratios), len(steady), *result['evenness'][:3]), file=out)
    return result


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('log')
    p.add_argument('--from-us', type=float)
    p.add_argument('--to-us', type=float)
    a = p.parse_args(argv)
    with open(a.log, encoding='utf-8', errors='replace') as f:
        return 0 if report(f, a.from_us, a.to_us) else 1


if __name__ == '__main__':
    sys.exit(main())
