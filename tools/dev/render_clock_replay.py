"""A replay model of the display clock in a busy, paced scene (lockstep_render_display.h: 'gap' and 'best', the gate's own
since 9 Dec). Python only: no game, no gate.

The model follows one client that keeps the step rate (the pace holds its FrameTicks on a grid of the tick) while its
MoveWorker needs most of each step, as in a fight at 20 steps a second (docs/PIPELINING.md "Frames and steps"):

  F_k              the step's FrameTick (the pace deadline, a late permit now and then);
  midstep          drawn at F_k + max(busy / 2, frame interval) (lockstep_render_midstep.h rmid_due_plan, 'even' with a
                   render-only frame fitting after the step), anchored at the FrameTick that presented the step's picture
                   (rf_gap_first or the step's FrameTick start), presented its draw's lateness after its due time;
  the step's work  ends at F_k + busy_k; the gate's work after it; then render-only FrameTicks every frame interval while
                   one more fits before F_(k+1) (rf_plan), each building a picture with s = (estimate - t_first) / U
                   (rf_present_estimate 'even': the next frame's start when one more fits, else the step's due time);
  presents         every FrameTick presents the picture the MoveWorker built before it, at the end of that FrameTick.

What a clock decides is the drawn time D = N + s of each picture. RENDER_PACE's numbers are computed as the gate does
(rpace_present): per shown frame the drawn advance a = D_k - D_(k-1) and the real interval i = (P_k - P_(k-1)) / U, the
judder a - i (rms), the drawn speed a / i (p10/p50/p90).

Clocks: 'gap' (the step's picture at 0 whenever it comes); 'gap+late' (gap with each kind's mean bias against the step
picture's real present taken out: tried, gains about 3 %, not built); 'steady' (rdisp_steady on the estimated presents);
'steady+late' (the same plus each kind's measured lateness, RENDER_PACE late_us); 'best' (rdisp_best: gap and steady+late
both worked out, each scored on the real presents, the better drawn with hysteresis). The parameters are fitted to the
fight's RENDER_PACE windows (gap: judder about 0.1 steps rms, speed p10/p90 about 0.67/1.27); est_noise_ms adds an error to
slot 10's estimates alone (the case in which the steady clock loses and 'best' keeps gap).

Usage: python -I tools/dev/render_clock_replay.py [--steps N] [--seed S]
"""
import argparse
import math
import random

KINDS = ('render_next', 'render_due', 'mid')


def percentile(values, q):
    if not values:
        return 0.0
    v = sorted(values)
    return v[min(len(v) - 1, max(0, int(math.ceil(q * len(v))) - 1))]


class Params:
    def __init__(self, **kw):
        self.tick_ms = 50.0          # 20 steps a second (the dynamic rate's floor in today's fight)
        self.interval_ms = 1000.0 / 120.0   # X4's frame limit 120
        self.busy_mean = 32.0        # the MoveWorker's step (host, combat median 31.7 ms)
        self.busy_sd = 6.0
        self.busy_max = 48.0
        self.gate_mean = 3.0         # the gate's work after the step (joins, digest, report)
        self.gate_sd = 1.0
        self.ft_render_mean = 3.7    # a render-only FrameTick's start to its present (RENDER_FRAMES main_us)
        self.ft_render_sd = 0.8
        self.ft_step_mean = 4.5      # a step FrameTick's start to its present
        self.ft_step_sd = 1.2
        self.mid_late_mean = 2.3     # a midstep's present after its due time (RENDER_PACE late_us mid)
        self.mid_late_sd = 0.8
        self.mid_share = 0.74        # midstep frames per step (RENDER_MIDSTEP draws / steps)
        self.estimate_ms = 3.3       # a render-only frame's cost (rf_estimate)
        self.margin_ms = 1.0
        self.permit_late_p = 0.08    # a step's permit after its pace deadline ...
        self.permit_late_ms = 6.0    # ... by an exponential amount of this mean
        self.est_noise_ms = 0.0      # an error of slot 10's estimate of a present that the present itself does not have
        for k, v in kw.items():
            setattr(self, k, v)


def gauss(rng, mean, sd, lo=0.0):
    return max(lo, rng.gauss(mean, sd))


PACE_KIND = {'step': 'step', 'render_next': 'render', 'render_due': 'render', 'mid': 'mid'}   # RENDER_PACE's three kinds


class Clock:
    """The drawn offset s of each picture as slot 10 decides it. 'gap' (the gate's), 'gap+late' (its per-kind calibration
    against the step picture's real present), 'steady' (one clock at the tick on the estimated presents, rdisp_steady),
    'steady+late' (the same with each kind's measured lateness added: rpace_late, as the smooth clock does) and 'best'
    (rdisp_best: gap and steady+late both computed for every picture; on the main thread each one's judder is measured on
    the real presents (the presents do not depend on what is drawn, so the one not drawn is measured exactly as well) and
    the one with the lower judder is drawn, switched with hysteresis)."""
    GAIN, TARGET = 0.02, 0.5
    BEST_WEIGHT = 1.0 / 256.0      # the judder's moving mean square (about 4 s at 60 pictures a second)
    BEST_MARGIN = 0.8              # switch when the other's is under 0.8x the drawn one's ...
    BEST_DWELL = 600               # ... and at least this many pictures since the last switch

    def __init__(self, mode, U):
        self.mode, self.U = mode, U
        self.bias = {}      # gap+late: per kind, how far s ran ahead of the time since the step's picture (ms)
        self.late = {}      # per RENDER_PACE kind: the real present after the estimate (ms), a moving mean (1/8)
        self.base = None
        self.n = None
        self.anchor_p = {}
        self.pick = 'gap'   # best: the clock drawn
        self.ms = {'gap': 0.0, 'steady': 0.0}
        self.last = None    # best: the previous shown picture (P, {clock: D})
        self.since = 0
        self.switches = 0
        self.rebase = False

    def steady(self, n, p):
        U = self.U
        valid = self.base is not None and self.n is not None and self.n <= n <= self.n + 4
        if valid:
            s = (p - self.base) / U - n
            if abs(s - self.TARGET) > 2.0:
                valid = False
        if not valid:
            self.base = p - (n + self.TARGET) * U
            s = self.TARGET
        else:
            self.base += self.GAIN * (s - self.TARGET) * U
        self.n = n
        return min(1.0, max(0.0, s))

    def s(self, n, kind, s_gap, est):
        """(the s drawn, {candidate: s})"""
        U = self.U
        if self.mode == 'gap':
            return s_gap, {}
        if self.mode == 'gap+late':
            if kind == 'step' or kind not in self.bias:
                return s_gap, {}
            return min(1.0, max(0.0, s_gap - self.bias[kind] / U)), {}
        late = self.late.get(PACE_KIND[kind], 0.0)
        if self.mode == 'steady':
            return self.steady(n, est), {}
        if self.mode == 'steady+late':
            return self.steady(n, est + late), {}
        # best
        if self.rebase:
            self.base, self.n, self.rebase = est + late - (n + s_gap) * U, n, False
        st = self.steady(n, est + late)
        return (s_gap if self.pick == 'gap' else st), {'gap': s_gap, 'steady': st}

    def presented(self, p, n, kind, s_gap, est, cand):
        if kind == 'step':
            self.anchor_p[n] = p
        elif n in self.anchor_p:
            err = s_gap * self.U - (p - self.anchor_p[n])
            self.bias[kind] = err if kind not in self.bias else self.bias[kind] + (err - self.bias[kind]) / 8.0
        pk = PACE_KIND[kind]
        late = p - est
        self.late[pk] = late if pk not in self.late else self.late[pk] + (late - self.late[pk]) / 8.0
        if self.mode != 'best':
            return
        d = {c: n + v for c, v in cand.items()}
        if self.last is not None and p > self.last[0]:
            i = (p - self.last[0]) / self.U
            for c in d:
                j = (d[c] - self.last[1][c]) - i
                self.ms[c] += self.BEST_WEIGHT * (j * j - self.ms[c])
            self.since += 1
            other = 'steady' if self.pick == 'gap' else 'gap'
            if self.since >= self.BEST_DWELL and self.ms[other] < self.BEST_MARGIN * self.ms[self.pick]:
                self.rebase = other == 'steady'   # the next picture continues from gap's drawn time
                self.pick, self.since = other, 0
                self.switches += 1
        self.last = (p, d)


def simulate(params, steps, seed, mode):
    """The shown frames [(P, D, kind)] in present order under the clock `mode`."""
    rng = random.Random(seed)
    U = params.tick_ms
    clock = Clock(mode, U)
    shown = []
    pending = None              # the picture the MoveWorker built last: (n, kind, s_gap, est, s)
    t_first_prev = None         # the FrameTick start that presented the previous step's picture
    busy_mean = params.busy_mean

    def present(p, picture):
        n, kind, s_gap, est, s, cand = picture
        shown.append((p, n + s, kind))
        clock.presented(p, n, kind, s_gap, est, cand)

    def build(n, kind, s_gap, est):
        if params.est_noise_ms:
            est += rng.gauss(0.0, params.est_noise_ms)
        s, cand = clock.s(n, kind, s_gap, est)
        return (n, kind, s_gap, est, s, cand)

    for k in range(1, steps + 1):
        due_k = k * U
        F = due_k + (rng.expovariate(1.0 / params.permit_late_ms) if rng.random() < params.permit_late_p else 0.0)
        next_due = (k + 1) * U
        # the step FrameTick: presents the picture built last (the gap's last render-only, or the previous step's)
        if pending is not None:
            if pending[1] == 'step':
                t_first_prev = F            # no render-only frame: this FrameTick presents the step's picture
            present(F + gauss(rng, params.ft_step_mean, params.ft_step_sd), pending)
            pending = None
        busy = min(params.busy_max, gauss(rng, params.busy_mean, params.busy_sd, 15.0))
        # the midstep (shows step k-1's picture), planned at the pathing join with the busy estimate of the steps before
        if k > 1 and rng.random() < params.mid_share and t_first_prev is not None:
            due = F + max(busy_mean / 2.0, params.interval_ms)
            pic = build(k - 1, 'mid', min(1.0, max(0.0, (due - t_first_prev) / U)), due)
            present(due + gauss(rng, params.mid_late_mean, params.mid_late_sd), pic)
        busy_mean = 0.75 * busy_mean + 0.25 * busy
        # the step's picture: slot 10 at the end of the step's work; its estimate as rdisp_present_smooth
        now = F + busy
        nxt = max(F + params.interval_ms, now)
        est = next_due if nxt + params.estimate_ms + params.margin_ms > next_due else nxt
        pending = build(k, 'step', 0.0, est)
        t = now + gauss(rng, params.gate_mean, params.gate_sd)
        last_start = F
        first = True
        while True:
            start = max(t, last_start + params.interval_ms)
            if start + params.estimate_ms + params.margin_ms > next_due:
                break
            # a render-only FrameTick: presents the pending picture, builds the next one
            if first:
                t_first = t_first_prev = start
            present(start + gauss(rng, params.ft_render_mean, params.ft_render_sd), pending)
            nxt = start + max(params.interval_ms, params.estimate_ms)
            if nxt + params.estimate_ms + params.margin_ms <= next_due:
                est, kind = nxt, 'render_next'
            else:
                est, kind = max(next_due, start + params.estimate_ms), 'render_due'
            pending = build(k, kind, min(1.0, max(0.0, (est - t_first) / U)), est)
            last_start = start
            first = False
            t = start + params.estimate_ms
    simulate.last_clock = clock
    return shown


def pace(shown, U):
    """RENDER_PACE's numbers over the shown frames (the gate's gap rule: an interval over 250 ms or a jump is no sample)."""
    adv, speed, judder = [], [], []
    for (p0, d0, _), (p1, d1, _) in zip(shown, shown[1:]):
        if p1 <= p0:
            continue
        i = (p1 - p0) / U
        a = d1 - d0
        if (p1 - p0) > 250.0 or a < -0.5 or a > 4.0:
            continue
        adv.append(a)
        speed.append(a / i if i > 0 else 0.0)
        judder.append(a - i)
    rms = math.sqrt(sum(j * j for j in judder) / len(judder)) if judder else 0.0
    return dict(n=len(adv), interval=sum((p1 - p0) for (p0, _, _), (p1, _, _) in zip(shown, shown[1:])) / max(1, len(shown) - 1) / U,
                adv=(percentile(adv, .1), percentile(adv, .5), percentile(adv, .9)),
                speed=(percentile(speed, .1), percentile(speed, .5), percentile(speed, .9)),
                judder=rms, stalls=sum(1 for a in adv if a < 0.05))


def scene_px(judder_steps, U_ms, turn_rad_s=0.87, px_per_rad=1370.0):
    """What a judder of the drawn time means for the whole scene while the own ship turns at turn_rad_s."""
    return judder_steps * U_ms / 1000.0 * turn_rad_s * px_per_rad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--steps', type=int, default=20000)
    ap.add_argument('--seed', type=int, default=1)
    args = ap.parse_args()
    params = Params()
    for clock in ('gap', 'gap+late', 'steady', 'steady+late', 'best'):
        r = pace(simulate(params, args.steps, args.seed, clock), params.tick_ms)
        extra = ' switches=%d' % simulate.last_clock.switches if clock == 'best' else ''
        print('%-11s frames=%d interval=%.3f adv=%.2f/%.2f/%.2f speed=%.2f/%.2f/%.2f judder=%.3f stalls=%d scene_px=%.1f' % (
            clock, r['n'], r['interval'], *r['adv'], *r['speed'], r['judder'], r['stalls'], scene_px(r['judder'], params.tick_ms)) + extra)


if __name__ == '__main__':
    main()
