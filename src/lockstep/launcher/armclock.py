"""The master's clock as this PC sees it, for the common load second of a master game (X4MP_ARM_CLOCK=1; off by default until its live pair).

Why: the master picks a game's load second by its own clock (server.load_second, start {'load_at'}), and every PC's
probe waits for that second by its OWN system clock (native_gate_probe.lua: GetCurrentUTCDataTime() < arm second). A
PC whose clock is d seconds behind the master's loads d seconds late, and the lockstep's first tick waits for the
latest PC: every load and every resync cost max(d) (measured: 1.15 s on one PC pair).

How: every answer of the master's HTTP API carries a Date header (http.server: the master's UTC second at its answer,
truncated). An answer sent at local time s and received at r with Date second D says that the master's clock minus this
PC's lies in [D - r, D + 1 - s]. MasterClient feeds every answer here (note_answer). The bounds are kept against the
monotonic clock (master - monotonic), so a step or slew of this PC's wall clock never spoils them: the wall clock is
read only when the estimate is asked for. The estimate is the interval that most answers agree on (Marzullo's
intersection: an answer that contradicts the majority is left out: an outlier, a master clock step), its midpoint the
offset, its half-width the uncertainty. Answers older than MAX_AGE_S are dropped. The lobby's long polls and heartbeats
give answers anyway; a few cheap timed /health probes (sharpen: each sent so that the master answers right at the edge
of one of its seconds, a bisection) narrow the interval to about half a round trip.

The shift (arm_shift): at a master start this PC's probe arms at load_at - round(offset) by its own clock, only when
the interval is narrow (half-width <= MAX_HALF_S) and the offset is at least MIN_OFFSET_S; else load_at unchanged.
The round's identity (the host's report inbox, the resync watch) keeps the master's load_at: only the second written
for this PC's gate (session config, the in-place arm file) and this PC's countdown use the local one.

Limit: the gate compares WHOLE seconds, so up to 0.5 s of offset remains after the shift (the shift is a whole number);
only a sub-second arm in the gate (a DLL change) would remove the rest.

Not covered (no Date header or other clock reading of the second's source): LAN games (netlan / lobby TCP lines: the
host's own clock picks the second; its joiners' clocks are not compared), the x4ls lobby / serve paths, the local
x4ls play resync in place (one PC). The host's own clock is the source there and gets no shift; joiners keep
release behaviour. Behind a reverse proxy the Date is the proxy's clock (normally the same machine).

X4MP_ARM_CLOCK unset or not 1: no shift and no probes (the release behaviour); the log line says it is off. It becomes the
default (on unless 0) once a live pair OFF | ON has proven it."""
import email.utils
import math
import os
import threading
import time
from collections import deque
from dataclasses import dataclass

SWITCH = 'X4MP_ARM_CLOCK'
MAX_HALF_S = 0.5          # the interval's half-width at most this for a shift
MIN_OFFSET_S = 0.5        # an offset below this is left alone (the shift would be 0 anyway)
MAX_AGE_S = 1800          # answers older than this are dropped (the monotonic clock drifts a few ppm)
MAX_SPAN_S = 120          # an answer that took longer says next to nothing
KEEP = 256                # answers kept per master
PROBE_TARGET_HALF_S = 0.12   # sharpen stops once the interval is this narrow
PROBE_MAX = 8             # timed probes in one pass
PROBE_GAP_S = 0.3         # at least this between two probes (the master's rate limit: 5 a second per address)
PROBE_RECHECK_S = 60      # sharpen looks again this often while the lobby runs
PROBE_FIRST_S = 1.0       # the first look after the lobby's start (its first answers come first)


def on(environ=None):
    """Whether the load second is shifted by the master's clock: only with X4MP_ARM_CLOCK=1 (off by default until proven)."""
    return str((os.environ if environ is None else environ).get(SWITCH, '')).strip() == '1'


def date_second(text):
    """The whole UTC second of an HTTP Date header ('Tue, 15 Dec 2026 10:00:01 GMT'), or None."""
    if not isinstance(text, str) or not text.strip():
        return None
    try:
        parts = email.utils.parsedate_tz(text)
        if parts is None:
            return None
        return int(email.utils.mktime_tz(parts))
    except (TypeError, ValueError, OverflowError):
        return None


@dataclass
class Estimate:
    offset: float      # the master's clock minus this PC's wall clock, seconds (midpoint)
    low: float         # the interval of that offset
    high: float
    half: float        # its half-width
    agree: int         # answers that agree with the interval
    total: int         # answers kept
    rtt: float | None  # the shortest round trip seen
    ambiguous: bool = False   # two disjoint intervals with the same support: not trusted

    @property
    def trusted(self):
        return not self.ambiguous and 2 * self.agree > self.total

    def text(self):
        rtt = f', rtt {self.rtt * 1000:.0f} ms' if self.rtt is not None else ''
        return (f'offset {self.offset:+.3f} s in [{self.low:+.3f}, {self.high:+.3f}] (+-{self.half:.3f}, '
                f'{self.agree}/{self.total} answers{rtt}{", ambiguous" if self.ambiguous else ""})')


def best_interval(bounds):
    """Marzullo: (low, high, support, ambiguous) of the region most of the closed intervals `bounds` share, or None."""
    events = []
    for low, high in bounds:
        events.append((low, 0))    # a start sorts before an end at the same point: touching intervals agree
        events.append((high, 1))
    if not events:
        return None
    events.sort()
    count = best = 0
    regions = []
    for i, (value, kind) in enumerate(events):
        if kind == 0:
            count += 1
            if count > best:
                best, regions = count, []
            if count == best:   # the region lasts to the next end (a start before it would raise the best)
                regions.append((value, next(v for v, k in events[i + 1:] if k == 1)))
        else:
            count -= 1
    # a second region with the same support starts after the first one's end: always disjoint, so not one answer
    low, high = regions[0]
    return low, high, best, len(regions) > 1


class ClockFit:
    """The answers of one master and the estimate of its clock. Thread-safe (the lobby poll, the heartbeat and the
    start each run in their own thread)."""

    def __init__(self, wall=time.time, mono=time.monotonic, keep=KEEP, max_age=MAX_AGE_S):
        self.wall = wall
        self.mono = mono
        self.max_age = max_age
        self.samples = deque(maxlen=keep)   # (low, high, mono_recv, span): offsets against the monotonic clock
        self.lock = threading.Lock()

    def add(self, mono_send, mono_recv, second):
        """One answer: sent at monotonic mono_send, received at mono_recv, the master's Date second. False if unusable."""
        if second is None or mono_recv < mono_send or mono_recv - mono_send > MAX_SPAN_S:
            return False
        with self.lock:
            self.samples.append((second - mono_recv, second + 1 - mono_send, mono_recv, mono_recv - mono_send))
        return True

    def note(self, mono_send, mono_recv, header):
        return self.add(mono_send, mono_recv, date_second(header))

    def estimate(self):
        """The Estimate now (wall-clock offset), or None without answers."""
        now = self.mono()
        with self.lock:
            while self.samples and now - self.samples[0][2] > self.max_age:
                self.samples.popleft()
            samples = list(self.samples)
        found = best_interval([(low, high) for low, high, _, _ in samples])
        if found is None:
            return None
        low, high, agree, ambiguous = found
        to_wall = self.mono() - self.wall()   # master - wall = (master - mono) + (mono - wall)
        spans = [span for *_, span in samples]
        return Estimate(offset=(low + high) / 2 + to_wall, low=low + to_wall, high=high + to_wall, half=(high - low) / 2,
                        agree=agree, total=len(samples), rtt=min(spans) if spans else None, ambiguous=ambiguous)

    def probe_send_at(self, now=None):
        """The monotonic time to send the next timed probe at (bisection), or None when the interval is narrow enough.
        The master should answer at the edge of its second at the interval's midpoint: an answer then cuts the interval
        at about the midpoint, whichever side the true offset lies. No answers yet, or answers that disagree: a plain
        probe soon (one more sample)."""
        now = self.mono() if now is None else now
        with self.lock:
            samples = list(self.samples)
        found = best_interval([(low, high) for low, high, _, _ in samples])
        if found is None or found[3]:
            return now + PROBE_GAP_S
        low, high = found[0], found[1]
        if (high - low) / 2 <= PROBE_TARGET_HALF_S:
            return None
        middle = (low + high) / 2                       # master - mono at the midpoint
        half_rtt = min(span for *_, span in samples) / 2
        # the master answers at about mono_send + half_rtt; its clock there should be a whole second N
        n = math.ceil(now + PROBE_GAP_S + half_rtt + middle)
        return n - middle - half_rtt


FITS = {}
FITS_LOCK = threading.Lock()


def key(base_url):
    return str(base_url or '').strip().rstrip('/')


def fit_for(base_url, make=True):
    """The ClockFit of the master at base_url (one per master URL for the launcher's life), or None (make=False)."""
    with FITS_LOCK:
        fit = FITS.get(key(base_url))
        if fit is None and make and key(base_url):
            fit = FITS[key(base_url)] = ClockFit()
        return fit


def note_answer(base_url, mono_send, mono_recv, headers):
    """MasterClient's hook: one HTTP answer of the master (any status) with its headers. Never raises."""
    try:
        header = headers.get('Date') if headers is not None else None
        if header:
            fit_for(base_url).note(mono_send, mono_recv, header)
    except Exception:   # noqa: BLE001 - the clock estimate never costs a request
        pass


def arm_shift(base_url, load_at, log=print, environ=None, fit=None):
    """The seconds this PC's gate arms earlier than the master's load second (local arm = load_at - shift), with one
    log line that says the estimate and the shift or why there is none."""
    head = f'netplay: arm clock: load second {load_at}'
    fit = fit if fit is not None else fit_for(base_url, make=False)
    estimate = fit.estimate() if fit is not None else None
    if not on(environ):
        why, shift = f'off ({SWITCH} not 1)', 0
    elif estimate is None:
        why, shift = 'no Date answers from the master: no shift', 0
    elif not estimate.trusted:
        why, shift = 'the answers disagree: no shift', 0
    elif estimate.half > MAX_HALF_S:
        why, shift = f'the interval is wider than +-{MAX_HALF_S} s: no shift', 0
    elif abs(estimate.offset) < MIN_OFFSET_S:
        why, shift = f'within {MIN_OFFSET_S} s of the master: no shift', 0
    else:
        shift = int(math.floor(estimate.offset + 0.5))
        why = f'this PC arms at {load_at - shift} by its own clock (shift {shift:+d} s)'
    line = f'{head}, master {estimate.text()}: {why}' if estimate is not None else f'{head}: {why}'
    try:
        log(line)
    except Exception:   # noqa: BLE001 - a log failure never changes the start
        pass
    return shift


def sharpen(client, stopped, sleep=None):
    """The timed probes of one lobby (its own thread): while `stopped` is not set, every PROBE_RECHECK_S, up to
    PROBE_MAX probes (client.clock_probe(): a GET of the master's /health) while the interval is wider than
    PROBE_TARGET_HALF_S. A client without clock_probe (a test's fake) is left alone. Off with the switch."""
    probe = getattr(type(client), 'clock_probe', None)
    if probe is None or not on():
        return
    fit = fit_for(getattr(client, 'base_url', ''))
    wait = sleep or stopped.wait
    if wait(PROBE_FIRST_S):
        return
    while not stopped.is_set():
        for _ in range(PROBE_MAX):
            at = fit.probe_send_at()
            if at is None:
                break
            if wait(max(0.0, at - fit.mono())):
                return
            try:
                client.clock_probe()
            except Exception:   # noqa: BLE001 - a lost probe is only a lost sample
                break
        if wait(PROBE_RECHECK_S):
            return
