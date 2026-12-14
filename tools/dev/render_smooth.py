"""What moves on screen frame by frame, from a client's engine-output.log:  python tools/dev/render_smooth.py LOG [first last]

Reads the rows of the ticks first..last (default 1500 to the end):
  RENDER_PRESENT (presentation/render/render_midstep.h)   every present: drawn frames a second, steps a second, frames per step,
                                               the present-to-present intervals
  RENDER_SMOOTH, RENDER_SMOOTH_CAT (presentation/render/render_smooth.h, native_gate_render_smooth_watch)   per class of thing on
      screen (cam_move, cam_turn, zone, far, near, shot), over the frames in which it moves in the simulation:
      still     the share of drawn frames that showed it exactly where the frame before showed it
      share     its part of a simulation step per drawn frame (1.0 = it jumps a whole step at once): p50 / p90 / max
      judder    rms of (its advance - the display clock's advance) per frame, in steps (0 = it follows the clock)
      jump      the largest move from one drawn frame to the next, metres and (seen from the camera) milliradians
The counters are cumulative: the tool takes the last row of the range less the row before the range; the maxima are per row.
"""
import json
import math
import re
import sys

ROW = re.compile(r'NATIVE_GATE (RENDER_PRESENT|RENDER_SMOOTH_CAT|RENDER_SMOOTH|RENDER_FRAMES|RENDER_MIDSTEP) tick=(\d+) (.*)$')
CATS = ('cam_move', 'cam_turn', 'zone', 'far', 'near', 'shot')
BINS = 34          # 33 bins of 1/16 step and the rest


def fields(text):
    return dict(re.findall(r'(\w+)=(\S+)', text))


def read(path, first, last):
    """{'present': [...], 'cat': {name: [...]}, 'head': [...], 'frames': {...}, 'midstep': {...}}, every row with its tick;
    rows of ticks <= last only, the rows before `first` kept as the base of the differences."""
    out = dict(present=[], head=[], cat={c: [] for c in CATS}, frames=None, midstep=None)
    with open(path, encoding='utf-8', errors='replace') as log:
        for line in log:
            m = ROW.search(line)
            if not m or int(m.group(2)) > last:
                continue
            kind, tick, f = m.group(1), int(m.group(2)), fields(m.group(3))
            f['tick'] = tick
            if kind == 'RENDER_PRESENT':
                out['present'].append(f)
            elif kind == 'RENDER_SMOOTH':
                out['head'].append(f)
            elif kind == 'RENDER_SMOOTH_CAT' and f.get('cat') in out['cat']:
                out['cat'][f['cat']].append(f)
            elif kind == 'RENDER_FRAMES':
                out['frames'] = f
            elif kind == 'RENDER_MIDSTEP':
                out['midstep'] = f
    return out


def split(rows, first):
    """(the last row before `first` or None, the rows from `first` on)."""
    base = None
    for r in rows:
        if r['tick'] < first:
            base = r
    return base, [r for r in rows if r['tick'] >= first]


def presents(rows, first):
    """Frames and steps a second over the range from the per-row windows (win_*: since the previous row)."""
    _, inside = split(rows, first)
    frames = time_us = steps = 0.0
    p50, p99, worst = [], 0, 0
    for r in inside:
        n, mean, per = int(r.get('win_n', 0)), int(r.get('win_mean_us', 0)), int(r.get('win_per_step_x100', 0))
        if n < 5 or not mean or not per:
            continue
        frames += n
        time_us += n*mean
        steps += n*100.0/per
        p50.append(int(r['win_p50_us']))
        p99 = max(p99, int(r['win_p99_us']))
        worst = max(worst, int(r['win_max_us']))
    if not time_us:
        return None
    kinds = None
    if inside:
        a = [int(x) for x in inside[-1]['presents'].split('/')]
        base = split(rows, first)[0]
        b = [int(x) for x in base['presents'].split('/')] if base else [0, 0, 0]
        kinds = [x-y for x, y in zip(a, b)]
    return dict(fps=frames*1e6/time_us, steps_s=steps*1e6/time_us, per_step=frames/steps, frames=int(frames),
                p50_ms=sorted(p50)[len(p50)//2]/1000.0, p99_ms=p99/1000.0, max_ms=worst/1000.0, kinds=kinds)


def category(rows, first):
    base, inside = split(rows, first)
    if not inside:
        return None
    def nums(r):
        v = [float(x) for x in r['n'].split('/')]
        return v[:6], v[6:], [int(x) for x in r['hist'].split(',')]
    last, _, hist = nums(inside[-1])
    if base:
        b, _, bh = nums(base)
        last = [x-y for x, y in zip(last, b)]
        hist = [x-y for x, y in zip(hist, bh)]
    frames, still_frames, n, still, back, err2 = last
    maxima = [max(nums(r)[1][i] for r in inside) for i in range(3)]
    if n <= 0:
        return dict(frames=0, n=0)
    def pct(q):
        want, seen = q*sum(hist), 0
        for i, h in enumerate(hist):
            seen += h
            if seen >= want and h:
                return 0.0 if not i else (i+0.5)/16.0 if i < BINS-1 else 2.1
        return 0.0
    mean = sum(h*((i+0.5)/16.0 if i else 0.0) for i, h in enumerate(hist))/max(1, sum(hist))
    return dict(frames=int(frames), still_frames=int(still_frames), n=int(n), still=still/n, still_frames_share=still_frames/frames if frames else 0.0,
                back=back/n, judder=math.sqrt(err2/1e6/n), share_p50=pct(0.5), share_p90=pct(0.9), share_mean=mean,
                share_max=maxima[0]/1000.0, jump_m=maxima[1]/1000.0, jump_mrad=maxima[2]/1000.0)


def report(path, first=1500, last=10**9):
    data = read(path, first, last)
    out = dict(log=path, first=first, last=last, present=presents(data['present'], first), cats={})
    for c in CATS:
        got = category(data['cat'][c], first)
        if got:
            out['cats'][c] = got
    base, inside = split(data['head'], first)
    if inside:
        a = [int(x) for x in inside[-1]['frames'].split('/')]
        b = [int(x) for x in base['frames'].split('/')] if base else [0, 0, 0]
        out['slot10'] = dict(step=a[0]-b[0], render=a[1]-b[1], mid=a[2]-b[2],
                             stalls=int(inside[-1]['clock_stalls'])-(int(base['clock_stalls']) if base else 0),
                             objs_max=int(inside[-1]['objs_max']), sample_us=inside[-1]['sample_us'], frame_us=inside[-1]['frame_us'])
    for name in ('frames', 'midstep'):
        if data[name]:
            keep = ('fps', 'eff_fps', 'x4_limit', 'pacing', 'refresh', 'focused', 'hist', 'late') if name == 'frames' else \
                ('frames', 'behind_skips', 'budget_skips', 'slack_frames', 'behind_frames', 'due_gap', 'anchor_gap', 'mw_mean_us', 'draw_mean_us', 'rate_x100', 'busy_mean_us')
            out[name] = {k: data[name][k] for k in keep if k in data[name]}
    return out


def text(rep):
    lines = []
    p = rep['present']
    if p:
        lines.append('%s ticks %d..%s | %.1f fps, %.2f steps/s, %.2f frames per step (%d frames%s) | present interval p50 %.1f ms, p99 %.1f ms, max %.1f ms' % (
            rep['log'].replace('\\', '/').split('/runs/')[-1], rep['first'], rep['last'] if rep['last'] < 10**9 else 'end', p['fps'], p['steps_s'], p['per_step'], p['frames'],
            ', step/render-only/midstep %d/%d/%d' % tuple(p['kinds']) if p['kinds'] else '', p['p50_ms'], p['p99_ms'], p['max_ms']))
    else:
        lines.append('%s: no RENDER_PRESENT windows in the range' % rep['log'])
    for name in ('frames', 'midstep'):
        if name in rep:
            lines.append('  %s: %s' % (name, ' '.join('%s=%s' % kv for kv in rep[name].items())))
    if 'slot10' in rep:
        s = rep['slot10']
        lines.append('  slot 10 calls step/render-only/midstep %d/%d/%d, clock stalls %d, objects max %d, cost sample_us=%s frame_us=%s' % (
            s['step'], s['render'], s['mid'], s['stalls'], s['objs_max'], s['sample_us'], s['frame_us']))
    if rep['cats']:
        lines.append('  %-9s %9s %8s %8s %7s %7s %7s %7s %8s %9s %9s' % ('class', 'obj-frm', 'still%', 'frm-st%', 'p50', 'p90', 'max', 'judder', 'back%', 'jump m', 'jump mrad'))
        for c in CATS:
            k = rep['cats'].get(c)
            if not k or not k['n']:
                lines.append('  %-9s %9d' % (c, 0))
                continue
            lines.append('  %-9s %9d %8.1f %8.1f %7.2f %7.2f %7.2f %7.3f %8.2f %9.2f %9.2f' % (
                c, k['n'], 100*k['still'], 100*k['still_frames_share'], k['share_p50'], k['share_p90'], k['share_max'], k['judder'], 100*k['back'], k['jump_m'], k['jump_mrad']))
    return '\n'.join(lines)


def main(argv):
    as_json = '--json' in argv
    argv = [a for a in argv if a != '--json']
    if len(argv) < 2:
        raise SystemExit(__doc__)
    rep = report(argv[1], int(argv[2]) if len(argv) > 2 else 1500, int(argv[3]) if len(argv) > 3 else 10**9)
    print(json.dumps(rep) if as_json else text(rep))


if __name__ == '__main__':
    main(sys.argv)
