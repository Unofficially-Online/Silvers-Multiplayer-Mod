"""Reads a client's OWN_SOLVER rows (determinism/flight/own_solver.h): how far X4's own solver, run ahead on a private copy, ends up
from the ship, beside the predictor's models, by what went on in the steps between; and, from the OWN_PREDICT rows, how evenly
the drawn ship turns where one predictor takes over from the other.

    python tools/dev/own_solver_report.py CLIENT.log [...]"""
import math
import re
import sys

KINDS = ('real', 'want', 'chan', 'pend', 'now', 'shown')
ROW = re.compile(r'OWN_SOLVER tick=(\d+) h=(\d+) call=(\d) zone=(\d) flight=(\d) ap=(\d) drive=(\d+) (?:drew=(\d) corr=\S+ )?put=(\d+) '
                 r'foreign=(\d)/(\S+)/(\S+)/(\S+) exact=(-?\d)(.*)')
RATES = re.compile(r'OWN_PREDICT tick=(\d+) .* raw=([^;]*);([^;]*);([^;]*);')


def percentile(values, q):
    values = sorted(values)
    return values[min(len(values) - 1, int(q * len(values)))]


def read(path):
    rows, rates = {}, {}
    with open(path, encoding='utf-8', errors='replace') as lines:
        for line in lines:
            m = ROW.search(line)
            if m:
                r = dict(h=int(m.group(2)), call=m.group(3) == '1', zone=m.group(4) == '1', flight=int(m.group(5)), ap=int(m.group(6)),
                         drive=int(m.group(7)), drew=m.group(8) not in (None, '0'), exact=int(m.group(14)))
                dp, dv, dw = (float(m.group(i)) for i in (11, 12, 13))
                r['put_down'] = dp > 5                                       # X4 placed it: a test's jump, a zone's other coordinates
                r['hit'] = dv > 0.05 or dw > 0.005 or dp > 0.02              # smaller: a rounding
                for kind in KINDS:
                    e = re.search(r' %s=([^ /]+)/(\S+)' % kind, m.group(15))
                    r[kind] = (float(e.group(1)), float(e.group(2))) if e else None
                u = re.search(r' us=(\S+)', m.group(15))
                r['us'] = [float(x) for x in u.group(1).split('/')] if u else None
                rows[int(m.group(1))] = r
                continue
            m = RATES.search(line)
            if m:
                rates[int(m.group(1))] = [[float(x) for x in m.group(i).split(',')] for i in (2, 3, 4)]   # channels, rates, lead
    return rows, rates


def group(rows, rates, t):
    """What the steps from t-h to t were, the strongest cause first."""
    r = rows[t]
    span = [rows.get(x) for x in range(t - r['h'] + 1, t + 1)]
    if any(x is None for x in span):
        return None
    if any(x['zone'] or x['put_down'] for x in span):
        return 'zone or placed'
    if any(x['ap'] for x in span):
        return 'autopilot'
    if any(x['hit'] for x in span):
        return 'contact'
    if any(not x['call'] for x in span):
        return 'no assist'
    if len({(x['flight'], x['drive']) for x in span}) > 1:
        return 'drive change'
    if span[-1]['flight'] != 1:
        return 'menu'
    base = 'travel' if span[-1]['drive'] & 2 else 'boost' if span[-1]['drive'] & 1 else 'cruise'
    v = [rates[x][1] for x in range(t - r['h'], t + 1) if x in rates]
    turning = any(max(abs(w) for w in x[3:]) > 0.02 for x in v)
    moving = any(sum(w * w for w in x[:3]) > 1 for x in v)
    return base + (' turning' if turning else ' straight' if moving else ' at rest')


def exp(w):
    a = math.sqrt(sum(x * x for x in w))
    if a < 1e-12:
        return [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
    x, y, z = (v / a for v in w)
    c, s, d = math.cos(a), math.sin(a), 1 - math.cos(a)
    return [[c + x * x * d, x * y * d + z * s, x * z * d - y * s], [x * y * d - z * s, c + y * y * d, y * z * d + x * s],
            [x * z * d + y * s, y * z * d - x * s, c + z * z * d]]


def mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def log(r):
    c = max(-1.0, min(1.0, (r[0][0] + r[1][1] + r[2][2] - 1) / 2))
    a = math.acos(c)
    f = 0.5 if a < 1e-6 else a / (2 * math.sin(a))
    return [f * (r[1][2] - r[2][1]), f * (r[2][0] - r[0][2]), f * (r[0][1] - r[1][0])]


def drawn_turns(rates, hz):
    """{tick: the drawn ship's turn in that step (a rotation vector, rad)}: the lead now, after this step's turn, over the lead before."""
    out = {}
    for t in rates:
        if t - 1 in rates:
            now, before = rates[t], rates[t - 1]
            out[t] = log(mul(mul(exp(now[2][3:]), exp([w / hz for w in now[1][3:]])), exp([-w for w in before[2][3:]])))
    return out


def line(name, e):
    p, a = [x[0] for x in e], [1000 * x[1] for x in e]
    return '      %-5s m p50 %-9.4g p95 %-9.4g max %-9.4g mrad p50 %-9.4g rms %-9.4g p95 %-9.4g max %.4g' % (
        name, percentile(p, .5), percentile(p, .95), max(p), percentile(a, .5), (sum(x * x for x in a) / len(a)) ** .5, percentile(a, .95), max(a))


def main(paths, hz=35.0):
    for path in paths:
        rows, rates = read(path)
        called = [r for r in rows.values() if r['call']]
        print('%s: %d steps, %d with the solver called, %d drawn by it, horizon %s' % (
            path, len(rows), len(called), sum(r['drew'] for r in rows.values()), sorted({r['h'] for r in rows.values()})))
        groups = {}
        for t, r in rows.items():
            g = group(rows, rates, t)
            if g and (r['real'] or r['now'] or r['shown']):
                groups.setdefault(g, []).append(r)
        for g, rs in sorted(groups.items(), key=lambda x: -len(x[1])):
            print('  %-16s %6d steps, the real replay exact in %.1f%%' % (g, len(rs), 100.0 * sum(r['exact'] == 1 for r in rs) / len(rs)))
            for kind in KINDS:
                e = [r[kind] for r in rs if r[kind]]
                if e:
                    print(line(kind, e))
        turns = drawn_turns(rates, hz)
        jerk = {t: 1000 * math.sqrt(sum((a - b) ** 2 for a, b in zip(turns[t], turns[t - 1]))) for t in turns if t - 1 in turns}
        switched = [t for t in sorted(rows) if t - 1 in rows and rows[t]['drew'] != rows[t - 1]['drew']]
        plain = [jerk[t] for t in jerk if t in rows and rows[t]['drew'] and t not in switched]
        if plain:
            print('  the drawn turn changes from step to step by (mrad) p50 %.3g p95 %.3g p99 %.3g max %.3g (drawn by the solver)' % (
                percentile(plain, .5), percentile(plain, .95), percentile(plain, .99), max(plain)))
        print('  hand-overs: %d; the drawn turn\'s change at one: %s' % (
            len(switched), ', '.join('%d %s %.3g' % (t, 'to it' if rows[t]['drew'] else 'away', jerk.get(t, float('nan'))) for t in switched[:40])))
        us = [r['us'] for r in called if r['us']]
        if us:
            for i, what in enumerate(('the wrapped call', 'real and want', 'chan and pend', 'all of slot 6')):
                v = [u[i] for u in us]
                print('  us %-16s mean %.0f p95 %.0f max %.0f' % (what, sum(v) / len(v), percentile(v, .95), max(v)))


if __name__ == '__main__':
    main(sys.argv[1:])
