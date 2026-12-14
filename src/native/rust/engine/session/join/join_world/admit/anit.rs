//! Reconcile animation ticks per source, replacing listeners only after every new tick has a current state.
//! The separate EVQT diagnostic compares the whole queue, including events without a portable identity.
use x4::c::CVar;
use x4::{Address, Cell, Row, crt, image};

use super::super::animation_capture::{anis_read_unit, anis_state_of, anis_walk};
use super::super::c_api::{self as c, LocalEvents, Tables};
use super::super::events_capture::{
    ANIT_EVENT, ANIT_SIZE, ANIT_TYPE, EVQ_COUNT, EVQ_LEFT, anit_class, anit_listeners, class_of, evq_next,
};
use super::super::records::{AnisRecord, EVQT_PAYLOAD, EVQT_RUNTIME, EVQT_UNMAPPED, EvqtRecord};
use super::super::shapes_census::evqt_order;
use super::super::x4_needs::*;

/// Maximum ticks retained on each side and maximum sources to repair.
const CAP: usize = 8192;
/// Listeners prepared or removed for one source.
const LISTENERS: usize = 8;
/// Maximum source nodes visited, even if the schedule claims more.
const SOURCES: u64 = 200_000;
/// Per-source bound on the inner tree walk.
const EVENTS: u64 = 4096;
/// Maximum events collected for the diagnostic.
pub const DIFF_CAP: u32 = 200_000;
/// First differences printed in detail.
pub const ODD: usize = 48;
/// Classes with individual counts in the summary.
const CLASSES: usize = 24;
/// An empty tick, before the queue supplies its key, class, index and time.
const EMPTY: EvqtRecord = EvqtRecord { portable: 0, cls: 0, event_type: 0, index: 0, flags: 0, time: 0 };

/// Main-thread work arrays, with lengths local to each admission.
#[repr(C, align(16))]
struct State {
    /// Session's keyed ticks, already in capture order.
    session: Cell<[EvqtRecord; CAP]>,
    /// Joiner's keyed ticks, sorted after the walk.
    local: Cell<[EvqtRecord; CAP]>,
    /// Sources to consider for replacement.
    diff: Cell<[u64; CAP]>,
}

/// Fixed scratch space for the admission, independent of the diagnostic's growable list.
static STATE: State =
    State { session: Cell::new([EMPTY; CAP]), local: Cell::new([EMPTY; CAP]), diff: Cell::new([0; CAP]) };

/// Increment one of the counters shared with the status row.
fn add(counter: &CVar<u64>) {
    counter.set(counter.get().wrapping_add(1));
}

/// Split off the leading run for this source, possibly empty.
fn group(rows: &[EvqtRecord], id: u64) -> (&[EvqtRecord], &[EvqtRecord]) {
    rows.split_at(rows.iter().take_while(|r| r.portable == id).count())
}

/// Compare each source's ordered time bits, continuing to count equal runs once the output fills.
pub fn plan(
    mut session: &[EvqtRecord],
    mut local: &[EvqtRecord],
    cap: usize,
    mut difference: impl FnMut(usize, u64),
    mut equal: impl FnMut(),
) -> usize {
    let mut n = 0;
    while !session.is_empty() || !local.is_empty() {
        let id = session
            .first()
            .map_or(u64::MAX, |r| r.portable)
            .min(local.first().map_or(u64::MAX, |r| r.portable));
        let (wanted, rest) = group(session, id);
        let (own, remaining) = group(local, id);
        if wanted.len() == own.len() && wanted.iter().zip(own).all(|(a, b)| a.time == b.time) {
            equal();
        } else if n < cap {
            difference(n, id);
            n += 1;
        }
        session = rest;
        local = remaining;
    }
    n
}

/// First listener payload for the tick. A runtime-only payload cannot stand in for a keyed one.
pub fn partner(rows: &[EvqtRecord], id: u64, time: u64) -> Option<&EvqtRecord> {
    let first = rows.partition_point(|r| r.portable < id);
    rows[first..]
        .iter()
        .take_while(|r| r.portable == id)
        .find(|r| r.flags == EVQT_PAYLOAD && r.event_type == ANIT_TYPE && r.time == time && anit_class(r.cls))
}

/// A non-null pointer read through the join's guarded reader.
fn pointer(at: Address) -> Option<Address> {
    c::reader().read::<usize>(at).filter(|&p| p != 0).map(Address::new)
}

/// One queue's source identity and the range of events to visit.
struct Queue {
    /// Portable key, or the fallback ID for the diagnostic.
    id: u64,
    /// Whether the diagnostic had to fall back.
    flags: u32,
    /// Number of events reported by the queue.
    count: u64,
    /// Leftmost event node, possibly null.
    first: Address,
}

/// Both walks use the same tree order, but read the source ID at different points.
enum Capture<'a> {
    /// Count of initialized entries in the joiner's fixed tick list.
    Ticks(&'a mut usize),
    /// The diagnostic's independently allocated list of all events.
    Diagnostic(&'a mut LocalEvents),
}

impl Capture<'_> {
    /// A full tick list ends both walks. A failed diagnostic push ends only the current source.
    fn full(&self) -> bool {
        matches!(self, Self::Ticks(n) if **n == CAP)
    }

    /// Read the queue before resolving its key. Only the diagnostic reads the raw ID before the queue.
    fn queue(&self, node: Address) -> Option<Queue> {
        let source = pointer(node.offset(EVQ_SOURCE))?;
        let reader = c::reader();
        let runtime = match self {
            Self::Ticks(_) => None,
            Self::Diagnostic(_) => Some(reader.read::<u64>(source.offset(EVQ_RUNTIME))?),
        };
        let queue = pointer(source.offset(EVQ_QUEUE))?;
        let count = reader.read::<u64>(queue.offset(EVQ_LENGTH))?;
        let first = Address::new(reader.read::<usize>(queue.offset(EVQ_FIRST))?);
        let (id, flags) = match runtime {
            None => (c::anit_portable_c(source), 0),
            Some(0) => (0, EVQT_UNMAPPED),
            Some(id) => match c::portable_key(id) {
                0 => (id, EVQT_RUNTIME),
                key => (key, 0),
            },
        };
        Some(Queue { id, flags, count, first })
    }

    /// A bad event ends this queue. Read the time even for events the tick filter will ignore.
    fn event(&mut self, queue: &Queue, node: Address, index: u32) -> Option<()> {
        let event = pointer(node.offset(EVQ_EVENT))?;
        let reader = c::reader();
        let vt = reader.read::<usize>(event)?;
        let time = reader.read::<u64>(node.offset(EVQ_TIME))?;
        let portable = queue.id;
        match self {
            Self::Ticks(n) => {
                if vt == image::address(ANIT_EVENT).value() {
                    if portable == 0 {
                        add(&c::anit_other);
                    } else {
                        STATE
                            .local
                            .set_at(**n, EvqtRecord { portable, cls: ANIT_EVENT, index, time, ..EMPTY });
                        **n += 1;
                    }
                }
            }
            Self::Diagnostic(rows) => {
                let cls = class_of(vt);
                let event_type = c::evqt_type(cls);
                let flags = queue.flags;
                rows.push(&EvqtRecord { portable, cls, event_type, index, flags, time }).then_some(())?;
            }
        }
        Some(())
    }

    /// Visit sources and events in order, advancing after the last successful iteration of each loop.
    fn walk(&mut self) {
        let reader = c::reader();
        let Some(count) = reader.read::<u64>(c::evq_at(EVQ_COUNT)).filter(|&n| n != 0) else {
            return;
        };
        let Some(mut node) = pointer(c::evq_at(EVQ_LEFT)) else {
            return;
        };
        for _ in 0..count.min(SOURCES) {
            if node.is_null() || self.full() {
                break;
            }
            if let Some(queue) = self.queue(node) {
                let mut event = queue.first;
                for k in 0..queue.count.min(EVENTS) {
                    if event.is_null() || self.full() || self.event(&queue, event, k as u32).is_none() {
                        break;
                    }
                    event = evq_next(event);
                }
            }
            node = evq_next(node);
        }
    }
}

/// Find the first part whose current state is the one the new listener is waiting for.
fn sequence(object: Address, key: u64) -> Address {
    let mut found = Address::NULL;
    if key == 0 {
        return found;
    }
    anis_walk(object, &mut |_, seq| {
        let mut unit = Address::NULL;
        if !found.is_null()
            || !anis_read_unit(seq, &mut AnisRecord::default(), Some(&mut unit))
            || unit.is_null()
        {
            return;
        }
        let state = anis_state_of(unit, key);
        if !state.is_null() && c::reader().read::<usize>(unit.offset(ANIT_CURRENT)) == Some(state.value()) {
            found = seq;
        }
    });
    found
}

/// A pending replacement, retained for cleanup until the whole source is ready.
#[derive(Clone, Copy)]
struct Tick {
    /// Newly allocated fence or cockpit listener.
    listener: Address,
    /// Matching sequence, used to copy the event name.
    seq: Address,
    /// State the listener waits for.
    key: u64,
    /// Original time bits.
    time: u64,
}

impl Tick {
    /// Empty local array entry.
    const EMPTY: Self = Self { listener: Address::NULL, seq: Address::NULL, key: 0, time: 0 };

    /// Register first. If the subsequent allocation fails the listener remains registered.
    fn post(self, object: Address) {
        if c::anit_register_c(object, ANIT_TYPE, self.listener) == 0 {
            c::anit_delete_c(self.listener);
            add(&c::anit_other);
            return;
        }
        let event = c::anit_alloc_c(ANIT_SIZE as usize);
        if event.is_null() {
            add(&c::anit_other);
            return;
        }
        let vt = image::address(ANIT_EVENT).value();
        event.store_plain([0u8; ANIT_SIZE as usize]);
        event.store_plain(vt);
        event.offset(ANIT_KEY).store_plain(self.key);
        c::anit_name_c(self.seq, event);
        c::anit_post_c(object, event, f64::from_bits(self.time));
        add(&c::anit_made);
    }
}

/// Stage every tick for the source. Count a constructed listener even if its key or sequence is missing.
fn prepare(
    s: Tables,
    object: Address,
    id: u64,
    ns: usize,
    ticks: &mut [Tick],
    made: &mut usize,
) -> Option<()> {
    for i in 0..ns {
        let r = STATE.session.at(i);
        if r.portable != id {
            continue;
        }
        let payload = partner(s.evqt(), id, r.time).copied()?;
        if *made == ticks.len() {
            return None;
        }
        let listener = c::anit_make_c(payload.cls, object, payload.index);
        if listener.is_null() {
            return None;
        }
        let key = c::anit_key_c(listener);
        let seq = sequence(object, key);
        ticks[*made] = Tick { listener, seq, key, time: r.time };
        *made += 1;
        if key == 0 || seq.is_null() {
            return None;
        }
    }
    Some(())
}

/// Replace one source's ticks and listeners, or discard all staged listeners in creation order.
fn replace(s: Tables, mine: Tables, id: u64, ns: usize, nj: usize) {
    let object = c::object(c::runtime_of(mine, id));
    add(&c::anit_sources);
    if object.is_null() {
        add(&c::anit_other);
        return;
    }
    let mut ticks = [Tick::EMPTY; LISTENERS];
    let mut made = 0;
    if prepare(s, object, id, ns, &mut ticks, &mut made).is_none() {
        for tick in &ticks[..made] {
            c::anit_delete_c(tick.listener);
        }
        add(&c::anit_other);
        return;
    }
    let own = (0..nj).filter(|&i| STATE.local.at(i).portable == id).count();
    if own != 0 {
        c::anit_remove_c(object, ANIT_TYPE as i32, -1.0);
        c::anit_removed.set(c::anit_removed.get().wrapping_add(own as u64));
    }
    let mut listeners = [Address::NULL; LISTENERS];
    let count = anit_listeners(object, &mut listeners);
    for &listener in &listeners[..count as usize] {
        c::anit_drop_c(object, listener);
        c::anit_delete_c(listener);
        add(&c::anit_dropped);
    }
    for &tick in &ticks[..made] {
        tick.post(object);
    }
}

/// Restore keyed animation ticks after EVQT. Reset the status counters even when the switch is off.
pub fn admit(s: Tables, mine: Tables) {
    c::anit_other.set(0);
    c::anit_made.set(0);
    c::anit_dropped.set(0);
    c::anit_removed.set(0);
    c::anit_equal.set(0);
    c::anit_sources.set(0);
    if c::anit_on.get() == 0 {
        return;
    }
    let mut ns = 0;
    for &r in s.evqt().iter().filter(|r| r.cls == ANIT_EVENT && r.flags == 0).take(CAP) {
        STATE.session.set_at(ns, r);
        ns += 1;
    }
    let mut nj = 0;
    Capture::Ticks(&mut nj).walk();
    let n = STATE.local.with_mut(|local| {
        crt::sort(&mut local[..nj], evqt_order);
        STATE.session.with_mut(|session| {
            plan(&session[..ns], &local[..nj], CAP, |i, id| STATE.diff.set_at(i, id), || add(&c::anit_equal))
        })
    });
    for i in 0..n {
        replace(s, mine, STATE.diff.at(i), ns, nj);
    }
}

/// Unmatched events in one class, or all classes beyond the first 24.
#[derive(Clone, Copy, Default)]
struct Bucket {
    /// Event class in the order first encountered.
    cls: u32,
    /// Events missing on the joiner.
    session: u64,
    /// Events missing in the session.
    joiner: u64,
}

/// Counts and the first detailed rows, buffered until the summary can be printed first.
struct Differences {
    /// Matched events, excluding payload records.
    same: u64,
    /// Per-class totals.
    by: [Bucket; CLASSES],
    /// Number of classes seen and retained.
    classes: usize,
    /// Totals for later classes.
    other: Bucket,
    /// Detailed lines including space for the terminating zero.
    odd: [[u8; 160]; ODD],
    /// Number of detailed lines retained.
    lines: usize,
}

impl Differences {
    /// Start an empty summary.
    fn new() -> Self {
        Self {
            same: 0,
            by: [Bucket::default(); CLASSES],
            classes: 0,
            other: Bucket::default(),
            odd: [[0; 160]; ODD],
            lines: 0,
        }
    }

    /// Keep counting known classes after the last bucket is occupied.
    fn bucket(&mut self, cls: u32) -> &mut Bucket {
        if let Some(i) = self.by[..self.classes].iter().position(|b| b.cls == cls) {
            return &mut self.by[i];
        }
        if self.classes == CLASSES {
            return &mut self.other;
        }
        let bucket = &mut self.by[self.classes];
        bucket.cls = cls;
        self.classes += 1;
        bucket
    }

    /// Count one unmatched event and save its line if the sample has room.
    fn record(&mut self, r: &EvqtRecord, session: bool) {
        let bucket = self.bucket(r.cls);
        let side = if session {
            bucket.session += 1;
            b's'
        } else {
            bucket.joiner += 1;
            b'j'
        };
        if self.lines < ODD {
            Row::begin(&mut self.odd[self.lines])
                .append_text("[X4LAN] NATIVE_GATE JOIN_EVQT_ODD side=")
                .append_char(side)
                .append_text(" id=")
                .append_hex64(r.portable)
                .append_text(" flags=")
                .append_hex(r.flags)
                .append_text(" cls=")
                .append_hex(r.cls)
                .append_text(" type=")
                .append_uint(r.event_type)
                .append_text(" index=")
                .append_uint(r.index)
                .append_text(" time=")
                .format_f64(c"%.6f", f64::from_bits(r.time))
                .append_text("\r\n")
                .finish();
            self.lines += 1;
        }
    }

    /// Compare by portable, class and time. Ignore the capture comparator's final index tie-break.
    fn compare(&mut self, mut session: &[EvqtRecord], mut local: &[EvqtRecord]) {
        while !session.is_empty() || !local.is_empty() {
            let order = match (session.first(), local.first()) {
                (Some(x), _) if x.flags & EVQT_PAYLOAD != 0 => {
                    session = &session[1..];
                    continue;
                }
                (None, _) => 1,
                (_, None) => -1,
                (Some(x), Some(y)) => evqt_order(x, &EvqtRecord { index: x.index, ..*y }),
            };
            if order < 0 {
                self.record(&session[0], true);
                session = &session[1..];
            } else if order > 0 {
                self.record(&local[0], false);
                local = &local[1..];
            } else {
                self.same += 1;
                session = &session[1..];
                local = &local[1..];
            }
        }
    }

    /// The session total includes payload rows. Each detail stops at its first NUL even after truncation.
    fn write(&self, session: u32, local: u32) {
        let mut out = [0; 2048];
        let mut row = Row::begin(&mut out);
        row.append_text("[X4LAN] NATIVE_GATE JOIN_EVQT_DIFF session=")
            .append_uint(session)
            .append_text(" joiner=")
            .append_uint(local)
            .append_text(" same=")
            .append_u64(self.same)
            .append_text(" other=")
            .append_u64(self.other.session)
            .append_text(":")
            .append_u64(self.other.joiner);
        for b in &self.by[..self.classes] {
            if !row.has_room(48) {
                break;
            }
            row.append_text(" ")
                .append_hex(b.cls)
                .append_text(":")
                .append_u64(b.session)
                .append_text(":")
                .append_u64(b.joiner);
        }
        let n = row.append_text("\r\n").finish();
        c::evqt_diff_write(&out[..n]);
        for line in &self.odd[..self.lines] {
            let len = line.iter().position(|&b| b == 0).unwrap_or(line.len());
            c::evqt_diff_write(&line[..len]);
        }
    }
}

/// Compare the joiner's current pending events with the session's records after EVQT admission.
pub fn diff_note(s: Tables) {
    let mut own = LocalEvents::default();
    Capture::Diagnostic(&mut own).walk();
    let local = own.sorted();
    let mut diff = Differences::new();
    diff.compare(s.evqt(), local);
    diff.write(s.evqt_count(), local.len() as u32);
}
