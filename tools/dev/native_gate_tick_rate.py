"""The dynamic step rate, relay side (src/native/engine/core/tick_rate.h; native_gate_relay.py --tick-dynamic MIN:MAX).

The session's step rate (native_gate_tick_hz: dt = 1/hz) changes during play. The relay decides from the load the clients
report and announces each change as a rate entry (epoch E = 1, 2, ..., first step N, rate H). Every permit carries the
newest entry the relay held when it issued that permit, frozen with the permit (a resend is the same bytes), as ~E.N.H
after the window (protocol 4: k[/mask]~E.N.H) or after the mask (protocol 5: mm~E.N.H); a permit issued before the first
entry has no field. N lies at least LEAD steps past the newest permit issued (more than the 16-step window of lookahead and
forwarding), and the next entry is announced only after every client reported step N: one entry in flight. Every client
switches dt at step N; the relay checks each step's real time against this schedule (rate_at, elapsed).

Load: twice a second each client sends NGLOAD|1|<token>|<slot>|<tick>|<mean busy us>|<steps>|<max busy us>|<hz>|<frame us>:
its steps' own work (the period less the pace hold, the permit wait with the extra frames drawn in it, and the midstep), and
what one more drawn frame takes on it. The rule (RatePolicy; 6 Dec, "pick the fastest it can"): the highest rate at which
every player's PC still has room for its step and some extra frames, so that the game runs at real time and looks smooth.
  a step at r Hz   r * (busy + extra frames * frame) of the time; busy without the window's longest step (a hitch is no load);
                   the extra frames below are scaled by FRAMES (13 Dec: 0 by default, the reserve goes to the steps)
  kept             while that is at most KEEP with keep_frames(r): one extra frame a step at 30 Hz and less, half at 40
  down             after DOWN_SETTLE intervals in a row over it: straight to the rate that fits (STEP_DOWN at most)
  up               after UP_SETTLE intervals in a row with room at UP for the higher rate with room_frames(r): one and a half extra
                   frames a step at 30 Hz and less, 0.75 at 43 and more; about a tenth up at a time (a fifth when there is much room)
The gap between the two (half a frame a step, and the shares) keeps it from hunting; an up that had to be taken back soon makes the next one
wait twice as long (UP_WAIT_S .. UP_WAIT_MAX_S). When the session itself falls behind the rate though every PC has room (the
connection): down to what it made. Protocol 5: no rate the input window does not cover (rate_net_max). After a change the
policy waits until the entry is in force everywhere and SETTLE_S more. The range is the host's (min..max). No change while a
hot join runs, and none before every played slot sent a load: only a gate that armed the dynamic rate sends one, so a gate
that cannot read the permits' field (an older release, the Linux gate) never gets one and the session keeps its start rate.
"""
import math

LEAD = 20                 # TRATE_LEAD in core/tick_rate.h: more than the forwarding window (native_gate_adaptive.FORWARD_MAX, 16)
LOAD_VERSION = 1
LOAD_FRESH_S = 3.0        # a slot's load older than this does not count
KEEP = 0.98              # of a step's time, with keep_frames: above it the rate falls
UP = 0.95                # with room_frames at the higher rate: up to it the rate rises
FRAME_MAX_US = 6000      # an extra frame dearer than this (a graphics card at its limit) holds no step back further
BEHIND = 0.92            # the release rate over BEHIND_S has about a step of jitter
BEHIND_S = 1.5
PAUSE_S = 0.15           # a release this long after the one before is a pause, not the session's speed
INTERVAL_S = 0.5
DOWN_SETTLE = 2
UP_SETTLE = 6
SETTLE_S = 1.0
STEP_DOWN = 0.35
STEP_UP = 0.1
UP_WAIT_S = 5.0
UP_WAIT_MAX_S = 80.0
# Back up fast (9 Dec, the owner: "goes back up faster"): with room FAST_SHARE above the rate and the session making the rate it
# has, after FAST_SETTLE looks with room and FAST_WAIT of the up wait, straight to the rate every PC has room for. Close to the
# limit the slow steps above keep it from hunting; an up that did not hold still doubles the wait.
FAST_SHARE = 1.2
FAST_SETTLE = 3
FAST_WAIT = 0.4
FLIP_S = 20.0            # a step down this soon after a step up takes it back
# The floor (9 Dec, the owner: "prevent the steps going below 25"): no rate below FLOOR_HZ unless the session cannot make it:
# for FLOOR_SLOW_S in a row the slowest PC's step took over FLOOR_BUSY_MS (25 a second cannot fit it) or the session made
# less than BEHIND of the rate; then the range's MIN for FLOOR_HOLD_S at least. A PC that cannot make the rate is no stall
# storm: every PC waits a little each step and the game runs that much slower than real time; the exception keeps that short.
FLOOR_HZ = 25
FLOOR_BUSY_MS = 39.0      # 9 Dec game: 40 ms / 5 s held 25 but ran 3-7 % slower than real time 15 % of the time; 39 / 3 s: 3 %
FLOOR_SLOW_S = 3.0
FLOOR_HOLD_S = 60.0
PLAN_HZ = 25             # protocol 5: the input window is planned for at least this rate (native_gate_adaptive.plan)
START_STEPS = 100        # the session's first steps (the load's end) are no load


def keep_frames(hz, scale=1.0):
    return scale*min(1.0, max(0.5, 60/hz-1))


def room_frames(hz, scale=1.0):
    """Only the reserve shared with keep_frames is scaled: the gap between the two (what keeps the rate from hunting)
    stays at any scale."""
    return min(1.5, max(0.75, 75/hz-1))-(1-scale)*keep_frames(hz)


# The frame reserve and the gentle rule (13 Dec, pass-3). In the owner's three-client game the steps held 5-6 ms each: the
# room kept for extra drawn frames that did not fit, and long 25 Hz plateaus. FRAMES scales the extra frames kept and asked
# for (1.0: the reserve as above; 0.5: half; 0: none, the rate the steps alone fit). The owner (13 Dec, "lets give the
# reserve to the simulation"): 0 is the session default; in-between pictures are still drawn when a PC has time left
# after its step (rf_plan in lockstep_render_frames.h), so only a PC at the session's limit loses them; --tick-dynamic-frames
# 1 brings the old reserve back. GENTLE (on by default, --tick-dynamic-gentle 0 to disable): the owner's game has stall clusters (10-14 a minute, ~72 ms,
# often two half-second windows in a row), and two heavy windows took the rate down for many seconds; gentle needs
# GENTLE_DOWN_SETTLE heavy windows in a row (2 s; a lasting load still takes it down, a stall cluster does not), a step
# down goes to the highest rate that fits at KEEP with the frames kept (not to the midpoint with more frames), and a step
# up taken back doubles the up wait only to GENTLE_UP_WAIT_MAX_S. Relay only: the rate still reaches every client as an
# entry of the schedule (epoch, step, rate), so every client, of any release that follows entries, switches dt at the
# same step.
FRAMES = 0.0
GENTLE_DOWN_SETTLE = 4
GENTLE_UP_WAIT_MAX_S = 20.0


def rate_valid(hz, rates):
    return type(hz) is int and hz in rates


class RateSchedule:
    """The base rate and the announced entries (epoch, start, hz), epochs 1, 2, ... in order."""
    def __init__(self, base):
        self.base, self.entries = base, []
        self._segments = [(1, base, 0.0)]     # (first step, hz, real time elapsed before it since step 0)

    @property
    def epoch(self):
        return len(self.entries)

    def add(self, start, hz):
        last_start, last_hz, before = self._segments[-1]
        if start <= last_start:
            raise ValueError('a rate entry must start after the one before')
        self._segments.append((start, hz, before+(start-last_start)/last_hz))
        self.entries.append((len(self.entries)+1, start, hz))
        return self.entries[-1]

    def segment(self, tick):
        lo, hi = 0, len(self._segments)-1
        while lo < hi:
            mid = (lo+hi+1)//2
            if self._segments[mid][0] <= tick:
                lo = mid
            else:
                hi = mid-1
        return self._segments[lo]

    def rate_at(self, tick):
        """The rate of step tick (step 0 is the base's)."""
        return self.segment(tick)[1] if tick >= 1 else self.base

    def elapsed(self, tick):
        """The real time steps 1..tick advance (each 1/rate of its step); tick/base without entries."""
        if tick <= 0:
            return 0.0
        start, hz, before = self.segment(tick)
        return before+(tick-start+1)/hz if len(self._segments) > 1 else tick/hz

    def field(self, epoch):
        """The permit field of entry epoch ('' for 0)."""
        if not epoch:
            return ''
        e, start, hz = self.entries[epoch-1]
        return f'~{e}.{start}.{hz}'

    def summary(self):
        return [{'epoch': e, 'start': s, 'hz': h} for e, s, h in self.entries]


class RatePolicy:
    """When and where the rate moves (module docstring). Pure: fed loads and the session's progress, asked for a decision."""
    def __init__(self, lo, hi, keep=KEEP, up=UP, interval=INTERVAL_S, down_settle=DOWN_SETTLE, up_settle=UP_SETTLE,
                 settle_s=SETTLE_S, step_down=STEP_DOWN, step_up=STEP_UP, behind=BEHIND, up_wait=UP_WAIT_S, floor=FLOOR_HZ,
                 frames=FRAMES, gentle=True):
        if not 0 < up <= keep <= 1.5:
            raise ValueError('the step-up share must not lie above the step-down one (0 < up <= keep <= 1.5)')
        if interval <= 0 or settle_s < 0 or down_settle < 1 or up_settle < 1 or not 0 < step_down < 1 or step_up <= 0 or not 0 < behind <= 1:
            raise ValueError('rate policy intervals, settles and steps must be positive')
        self.lo, self.hi = lo, hi
        self.set_frames(frames)
        self.gentle = bool(gentle)
        self.keep, self.up, self.interval, self.behind = keep, up, interval, behind
        self.down_settle, self.up_settle, self.settle_s = down_settle, up_settle, settle_s
        self.step_down, self.step_up = step_down, step_up
        self.up_wait_least = self.up_wait = up_wait
        self.loads = {}                       # slot -> {'at', 'tick', 'busy_us', 'steps', 'max_us', 'hz', 'frame_us', 'step_us'}
        self.next_at = None
        self.hold_until = 0.0
        self.down_runs = self.up_runs = self.behind_runs = 0
        self.up_target = None                 # the lowest rate the running up_runs had room for
        self.last_up = self.last_down = float('-inf')
        self.last_down_why = None
        self.last = None                      # the last look's numbers (summary, notices, the players' panel)
        self.loads_seen = 0
        self.floor = floor if floor and lo < floor <= hi else None   # the soft floor (FLOOR_HZ), None: the range's MIN only
        self.slow_since = None                # since when the session cannot make the floor (FLOOR_SLOW_S)
        self.floor_off_until = float('-inf')  # the floor is off (the range's MIN) until then

    def set_frames(self, frames):
        """The frame reserve's scale (0..1.5; also at run time: the relay's control line 'rate frames F')."""
        if not 0 <= frames <= 1.5:
            raise ValueError('the frame reserve scale must lie within 0..1.5')
        self.frames = float(frames)

    def keep_frames(self, hz):
        return keep_frames(hz, self.frames)

    def room_frames(self, hz):
        return room_frames(hz, self.frames)

    def load(self, slot, now, tick, busy_us, steps, max_us, hz, frame_us=0):
        step = (busy_us*steps-max_us)/(steps-1) if steps >= 4 and max_us >= busy_us else busy_us
        self.loads[slot] = {'at': now, 'tick': tick, 'busy_us': busy_us, 'steps': steps, 'max_us': max_us, 'hz': hz,
                            'frame_us': frame_us, 'step_us': round(max(0.0, step), 1)}
        self.loads_seen += 1

    def rows(self, now, hz, slots):
        """The slots' fresh loads at the current rate; None when one is missing."""
        out = {}
        for s in slots:
            row = self.loads.get(s)
            if not row or now-row['at'] > LOAD_FRESH_S or row['hz'] != hz or not row['steps']:
                return None
            out[s] = row
        return out or None

    @staticmethod
    def share(row, hz, frames):
        """The part of its time a PC's steps at hz take, with so many extra frames a step."""
        return hz*(row['step_us']+frames*min(row['frame_us'], FRAME_MAX_US))/1e6

    def slowest(self, rows, hz):
        """(slot, share) of the PC with the least room at hz with the frames to keep."""
        slot = max(sorted(rows), key=lambda s: self.share(rows[s], hz, self.keep_frames(hz)))
        return slot, self.share(rows[slot], hz, self.keep_frames(hz))

    def fits(self, rows, hz, frames, most):
        return all(self.share(row, hz, frames) <= most for row in rows.values())

    def decide(self, now, hz, slots, measured_hz=None, net_max_hz=None, rates=None, blocked=False):
        """A new rate, or None. measured_hz: the session's release rate over the last BEHIND_S (None: unknown);
        net_max_hz: the highest rate the input window covers (None: no bound); blocked: no change now (a join, an entry
        in flight)."""
        if self.next_at is None:
            self.next_at = now+self.interval
            return None
        if now < self.next_at:
            return None
        self.next_at = now+self.interval
        if blocked or now < self.hold_until:
            self.down_runs = self.up_runs = self.behind_runs = 0
            return None
        rates = [h for h in sorted(rates or range(self.lo, self.hi+1)) if self.lo <= h <= self.hi]
        rows = self.rows(now, hz, slots)
        slot, share = self.slowest(rows, hz) if rows else (None, None)
        net = math.inf if net_max_hz is None else net_max_hz
        room = [h for h in rates if h <= hz or (h <= net and self.fits(rows, h, self.room_frames(h), self.up))] if rows else []
        best = max(room, default=hz)
        behind = measured_hz is not None and measured_hz < self.behind*hz
        least = self.floor_now(now, rows, slot, behind)
        if least:
            rates = [h for h in rates if h >= least] or rates[-1:]
        # What holds the rate where it is: a PC ('a', the slot), the connection ('b'), the range's top ('c'); 'd': it rises.
        above = [h for h in rates if h > hz]
        limit = ('c' if not above else 'a' if rows and not self.fits(rows, above[0], self.room_frames(above[0]), self.up) else
                 'b' if behind or above[0] > net else 'd')
        self.last = {'at': round(now, 3), 'hz': hz, 'slot': slot, 'share': round(share, 3) if rows else None, 'limit': limit,
                     'busy_ms': round(rows[slot]['step_us']/1000, 2) if rows else None,
                     'frame_ms': round(rows[slot]['frame_us']/1000, 2) if rows else None, 'room_hz': best if rows else None,
                     'net_hz': round(net, 1) if math.isfinite(net) else None,
                     'measured_hz': round(measured_hz, 2) if measured_hz is not None else None,
                     'frames': self.frames, 'gentle': int(self.gentle)}
        below = [h for h in rates if h < hz]
        heavy = bool(rows) and share > self.keep
        self.down_runs = self.down_runs+1 if heavy else 0
        self.behind_runs = self.behind_runs+1 if behind else 0
        settle = max(self.down_settle, GENTLE_DOWN_SETTLE) if self.gentle else self.down_settle
        if below and (self.down_runs >= settle or self.behind_runs > settle):
            # Straight to the rate that fits (between the frames to keep and those to rise with), at most step_down of it.
            if self.gentle:   # the highest rate that fits at KEEP with the frames kept
                fit = [h for h in below if rows and self.fits(rows, h, self.keep_frames(h), self.keep)]
            else:
                fit = [h for h in below if rows and self.fits(rows, h, (self.keep_frames(h)+self.room_frames(h))/2, (self.keep+self.up)/2)]
            if heavy:
                want = max(fit, default=below[0])
            else:
                want = max((h for h in below if h <= measured_hz), default=below[0])
            floor = [h for h in below if h >= hz*(1-self.step_down)] or below[-1:]
            self.last['why'] = 'down' if heavy else 'behind'
            return self.chosen(now, max(want, floor[0]))
        # Up to the floor at once when it is back on (the session made its rate for FLOOR_HOLD_S), room or not: a PC at its limit
        # there makes the game a little slower than real time, and the floor goes off again if it cannot make it.
        if least and hz < least and not behind and least <= net:
            self.last['why'] = 'floor'
            return self.chosen(now, least)
        # Up, when every PC has had room for it and the connection covers it.
        if heavy or behind or best <= hz:
            self.up_runs, self.up_target = 0, None
            return None
        self.up_runs += 1
        self.up_target = best if self.up_target is None else min(self.up_target, best)
        if now-self.last_down > 60:
            self.up_wait = self.up_wait_least
        # Fast only after a PC's load took it down ('down'): after 'behind' the limit is not in the loads (the connection, a
        # PC's frames) and the room they show says nothing.
        fast = (self.up_target >= FAST_SHARE*hz and measured_hz is not None
                and (self.last_down_why != 'behind' or now-self.last_down > 60))
        if (self.up_runs < (FAST_SETTLE if fast else self.up_settle)
                or now-self.last_down < (FAST_WAIT if fast else 1.0)*self.up_wait):
            return None
        if fast:
            most = self.up_target
        else:
            step = self.step_up*(2 if self.up_target >= 1.25*hz else 1)
            most = min(hz+max(1, int(hz*step)), self.up_target)
        target = max((h for h in above if h <= most), default=above[0] if above[0] <= self.up_target else None)
        if target is None:
            return None
        self.last['why'] = 'up'
        return self.chosen(now, target)

    def floor_now(self, now, rows, slot, behind):
        """The lowest rate allowed now: the floor, unless the session could not make it for FLOOR_SLOW_S (then None for
        FLOOR_HOLD_S at least)."""
        if self.floor is None:
            return None
        slow = behind or bool(rows) and rows[slot]['step_us'] > 1000*FLOOR_BUSY_MS
        self.slow_since = (self.slow_since if self.slow_since is not None else now) if slow else None
        if self.slow_since is not None and now-self.slow_since >= FLOOR_SLOW_S:
            self.floor_off_until = now+FLOOR_HOLD_S
        return None if now < self.floor_off_until else self.floor

    def chosen(self, now, target):
        if self.last['why'] in ('up', 'floor'):
            self.last_up = now
        else:
            if now-self.last_up <= FLIP_S:    # the last step up did not hold: the next one waits longer
                self.up_wait = min(GENTLE_UP_WAIT_MAX_S if self.gentle else UP_WAIT_MAX_S, 2*self.up_wait)
            self.last_down, self.last_down_why = now, self.last['why']
        self.down_runs = self.up_runs = self.behind_runs = 0
        self.up_target = None
        self.hold_until = now+self.settle_s
        self.last['to'] = target
        return target

    def summary(self):
        return {'min': self.lo, 'max': self.hi, 'keep': self.keep, 'up': self.up, 'interval_s': self.interval,
                'down_settle': self.down_settle, 'up_settle': self.up_settle, 'settle_s': self.settle_s, 'step_down': self.step_down,
                'step_up': self.step_up, 'up_wait_s': self.up_wait, 'frames': self.frames, 'gentle': self.gentle,
                'loads_seen': self.loads_seen, 'last': self.last,
                'loads': {s: dict(v, at=round(v['at'], 3)) for s, v in sorted(self.loads.items())}}


def parse_range(text, rates):
    """--tick-dynamic MIN:MAX -> (min, max) of valid rates, min <= max."""
    try:
        lo, hi = (int(v) for v in text.split(':'))
    except ValueError:
        raise ValueError('--tick-dynamic takes MIN:MAX (two step rates)') from None
    if lo not in rates or hi not in rates or lo > hi:
        raise ValueError(f'--tick-dynamic MIN:MAX: two valid step rates, MIN <= MAX ({lo}:{hi})')
    return lo, hi


def session_range(text, start_hz):
    """The relay's --tick-dynamic of a session: its native_gate_tick_dynamic ('MIN:MAX', quoted or not; None, false, off,
    nil: '' = a fixed rate), widened to hold the start rate (the probe's ticklog.arm_tick_dynamic does the same)."""
    text = str(text if text is not None else '').strip().strip('"').strip("'")
    if text in ('', 'false', 'off', 'nil'):
        return ''
    lo, hi = parse_range(text, range(20, 61))
    return f'{min(lo, start_hz)}:{max(hi, start_hz)}'


def parse_load(fields):
    """NGLOAD|1|<token>|<slot>|<tick>|<busy_us>|<steps>|<max_us>|<hz>|<frame_us> split on '|' (token checked by the caller):
    (slot, tick, busy_us, steps, max_us, hz, frame_us) or None."""
    if len(fields) != 10 or fields[0] != 'NGLOAD' or fields[1] != str(LOAD_VERSION):
        return None
    values = fields[3:]
    if not all(v.isdigit() and (v == '0' or v[0] != '0') and len(v) <= 12 for v in values):
        return None
    slot, tick, busy, steps, top, hz, frame = map(int, values)
    if busy > 10**8 or top > 10**8 or frame > 10**8 or not steps or steps > 10**6:
        return None
    return slot, tick, busy, steps, top, hz, frame
