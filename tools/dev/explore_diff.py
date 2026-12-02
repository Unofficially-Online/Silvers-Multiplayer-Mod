"""explore_diff.py REPORT_P1 REPORT_P2: the 'explore' scenario's reports of a player 1 run and a player 2 run (the
action_tests.py output); one row for every check or look that differs between what player 1 got and what player 2 got
(the explorer's own sector rows compared with each other, the other player's with each other)."""
import re
import sys


def rows(path, explorer):
    out = {}
    for line in open(path, encoding='utf-8', errors='replace'):
        m = re.match(r'^(\S+)\s+(ok|FAIL|note)\s+(.*)$', line.rstrip())
        if not m:
            continue
        name, state, text = m.groups()
        if name == 'look':
            leg, who, rest = text.split(' ', 2)
            role = 'explorer' if who == 'player%d' % explorer else 'other'
            out['look %s %s' % (leg, role)] = rest
        elif name in ('by_hand', 'autopilot', 'known1', 'known2', 'running', 'in', 'readings'):
            out[name] = state
    return out


def main(argv):
    a, b = rows(argv[1], 1), rows(argv[2], 2)
    diffs = 0
    for key in sorted(set(a) | set(b)):
        va, vb = a.get(key, '-'), b.get(key, '-')
        if key.startswith('look') and va != '-' and vb != '-':
            fa, fb = dict(x.split('=', 1) for x in va.split() if '=' in x), dict(x.split('=', 1) for x in vb.split() if '=' in x)
            for f in sorted(set(fa) | set(fb)):
                if fa.get(f) != fb.get(f):
                    diffs += 1
                    print('DIFF %-22s %-15s player1=%s player2=%s' % (key, f, fa.get(f), fb.get(f)))
        elif va != vb:
            diffs += 1
            print('DIFF %-22s player1=%s player2=%s' % (key, va, vb))
    print('%d differences' % diffs)
    return 1 if diffs else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
