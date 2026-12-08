"""Frame pacing as shown, from RENDER_PACE rows (presentation/render/render_display.h): python tools/dev/render_pace.py LOG [first last]
Pools the per-window rows (w_*) of the ticks first..last: frames, mean interval (steps), the drawn speed (advance over real
interval) per window p10/p50/p90 -> medians and their spread, judder rms (frames-weighted), advance mean and sd (pooled when the
rows carry w_adv_mean_x1000), stalls."""
import math
import re
import statistics
import sys

ROW = re.compile(r'RENDER_PACE tick=(\d+) (.*)$')


def main():
    path = sys.argv[1]
    first = int(sys.argv[2]) if len(sys.argv) > 2 else 1500
    last = int(sys.argv[3]) if len(sys.argv) > 3 else 10 ** 9
    wins, clock = [], None
    for line in open(path, encoding='utf-8', errors='replace'):
        m = ROW.search(line)
        if not m:
            continue
        t = int(m.group(1))
        f = dict(re.findall(r'(\w+)=(\S+)', m.group(2)))
        clock = f.get('clock', clock)
        if not (first <= t <= last):
            continue
        n = int(f.get('w_n', 0))
        if n < 5:
            continue
        sp = [int(x) / 1000 for x in f['w_speed_x1000'].split('/')]
        ad = [int(x) / 1000 for x in f['w_adv_x1000'].split('/')]
        wins.append(dict(n=n, int=int(f['w_int_x1000']) / 1000, speed=sp, adv=ad, judder=int(f['w_judder_x1000']) / 1000,
                         sd=int(f['w_adv_sd_x1000']) / 1000, mean=int(f['w_adv_mean_x1000']) / 1000 if 'w_adv_mean_x1000' in f else None,
                         stalls=int(f['w_stalls'])))
    if not wins:
        print('%s: no windows' % path)
        return
    frames = sum(w['n'] for w in wins)
    judder = math.sqrt(sum(w['judder'] ** 2 * w['n'] for w in wins) / frames)
    med = lambda i, k: statistics.median(w[k][i] for w in wins)  # noqa: E731
    spread = statistics.median((w['speed'][2] - w['speed'][0]) / w['speed'][1] for w in wins if w['speed'][1] > 0)
    adv_spread = statistics.median((w['adv'][2] - w['adv'][0]) / w['adv'][1] for w in wins if w['adv'][1] > 0)
    out = '%s clock=%s windows=%d frames=%d interval=%.3f steps | speed p10/p50/p90 %.3f/%.3f/%.3f, (p90-p10)/p50 %.3f | adv p10/p50/p90 %.3f/%.3f/%.3f, (p90-p10)/p50 %.3f | judder rms %.3f | stalls %.2f%%' % (
        path.split('runs')[-1], clock, len(wins), frames, statistics.fmean(w['int'] for w in wins), med(0, 'speed'), med(1, 'speed'), med(2, 'speed'),
        spread, med(0, 'adv'), med(1, 'adv'), med(2, 'adv'), adv_spread, judder, 100.0 * sum(w['stalls'] for w in wins) / frames)
    if all(w['mean'] is not None for w in wins):
        mean = sum(w['mean'] * w['n'] for w in wins) / frames
        var = sum(w['n'] * (w['sd'] ** 2 + (w['mean'] - mean) ** 2) for w in wins) / frames
        out += ' | adv mean %.3f sd %.3f (cv %.3f)' % (mean, math.sqrt(var), math.sqrt(var) / mean if mean else 0)
    print(out)


if __name__ == '__main__':
    main()
