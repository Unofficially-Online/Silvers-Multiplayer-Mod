"""Reads the near= part of a client's OWN_SOLVER rows (determinism/flight/near_solver.h): how far the ships X4 flies end up 5, 7 and 10 steps
on from where they were, from their velocity, from their velocity and turn rate, and from X4's own solver run ahead with
the wanted velocities held.

    python tools/dev/near_solver_report.py CLIENT.log [...] [--from TICK] [--to TICK]"""
import argparse
import re

ROW = re.compile(r'OWN_SOLVER tick=(\d+) .* near=(\d+):(\d+):([\d.]+)(.*)')
KINDS = ('was', 'velocity', 'rates', 'solver')
HORIZONS = (5, 7, 10)


def ships(text):
    """[(id, own, speed, turn rate, {horizon: {kind: (m, rad or None)}})] of a row's ships."""
    out = []
    for word in text.split():
        head, _, rest = word.partition('/')
        ident, speed, turn = head.split(':')
        name, own = ident.split(',')
        tokens, guesses = rest.split('/'), {}
        for h in HORIZONS:
            if not tokens:
                break
            if tokens[0] == '-':
                tokens.pop(0)
                continue
            was, velocity, rates, solver = (tokens.pop(0) for _ in KINDS)
            pair = lambda s: tuple(float(x) for x in s.split(','))
            guesses[h] = dict(was=pair(was), velocity=(float(velocity), pair(was)[1]), rates=pair(rates), solver=None if solver == '-' else pair(solver))
        out.append((name, own == '1', float(speed), float(turn), guesses))
    return out


def at(values, q):
    values = sorted(values)
    return values[min(len(values) - 1, int(q * len(values)))]


def report(title, found):
    """found: [guesses]."""
    for h in HORIZONS:
        rows = [g[h] for g in found if h in g and g[h]['solver']]
        if len(rows) < 20:
            continue
        print('  %-22s %2d steps, %6d samples' % (title, h, len(rows)))
        for kind in KINDS:
            m, a = [r[kind][0] for r in rows], [1000 * r[kind][1] for r in rows]
            print('     %-9s m p50 %-7.3g p90 %-7.3g p99 %-7.3g  within 1/4/12 m %3.0f/%3.0f/%3.0f %%  mrad p50 %-6.3g p90 %-6.3g p99 %.3g' % (
                kind, at(m, .5), at(m, .9), at(m, .99), *(100 * sum(x <= top for x in m) / len(m) for top in (1, 4, 12)), at(a, .5), at(a, .9), at(a, .99)))


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('logs', nargs='+')
    p.add_argument('--from', dest='first', type=int, default=0)
    p.add_argument('--to', dest='last', type=int, default=10 ** 9)
    a = p.parse_args()
    for path in a.logs:
        rows, counts, thread, hook = [], [], [], []
        with open(path, encoding='utf-8', errors='replace') as lines:
            for line in lines:
                m = ROW.search(line)
                if m and a.first <= int(m.group(1)) <= a.last:
                    counts.append(int(m.group(2)))
                    thread.append(int(m.group(3)))
                    hook.append(float(m.group(4)))
                    rows += ships(m.group(5))
        if not counts:
            print(path, 'no near= rows')
            continue
        print('%s: %d steps, %.1f ships a step (%d at most); the thread %.0f us a step p50, %.0f p99; a copy %.1f us' % (
            path, len(counts), sum(counts) / len(counts), max(counts), at(thread, .5), at(thread, .99), hook[-1]))
        others = [r for r in rows if not r[1]]
        report('every ship', [r[4] for r in others])
        report('turning > 0.3 rad/s', [r[4] for r in others if r[3] > 0.3])
        report('turning < 0.05 rad/s', [r[4] for r in others if r[3] < 0.05])
        report('own (autopilot)', [r[4] for r in rows if r[1]])


if __name__ == '__main__':
    main()
