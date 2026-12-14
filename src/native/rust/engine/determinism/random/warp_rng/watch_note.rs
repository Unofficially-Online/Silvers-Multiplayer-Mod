//! Watch rows of the step trace's ships (diagnostic): a watched listener's warp, before the dispatch, with
//! the event's transform, the placement record and what it points at, the gate poster's frame note and, under
//! 'observe' with GetTransformRelativeTo pinned, the listener against its parent and grandparent.
use x4::c::Opaque;
use x4::data::{component, warp_event, warp_record};
use x4::{Address, Ordering, gate};

use super::frame_note::{self, gtrt, parent_of};
use super::state::STATE;
use super::types::{
    Aligned, OBSERVE, POINTED_BYTES, RING, ROW_WATCH, TRANSFORM_BYTES, WATCH_RING, WarpRow, WatchRecord,
};

/// The listener's transform against `relative_to` at `time` into `out` (the whole answer).
fn transform_into(listener: Opaque, relative_to: Address, time: f64, out: &mut [u8; TRANSFORM_BYTES]) {
    let mut answer = Aligned([0; TRANSFORM_BYTES]);
    let into = Opaque::of_value(answer.0.as_mut_ptr() as usize);
    gtrt()(listener, into, time, Opaque::of_value(relative_to.value()), 0);
    *out = answer.0;
}

/// 'observe' only, GetTransformRelativeTo pinned: the listener against its parent and its grandparent at the
/// event's time, before the dispatch moves it (C's wr_watch_own). That time is the poster's: this only reads.
fn watch_own(record: &mut WatchRecord, listener: Opaque, time: f64) {
    if STATE.mode.get() != OBSERVE || STATE.gtrt_ok.get() == 0 || listener.is_null() {
        return;
    }
    let parent = parent_of(Address::new(listener.value()));
    if parent.is_null() {
        return;
    }
    record.parent = parent.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(record.parent);
    transform_into(listener, parent, time, &mut record.own);
    record.has_own = 1;
    let grand = parent_of(parent);
    if grand.is_null() {
        return;
    }
    record.grand = grand.offset(component::RUNTIME_ID.offset).read::<u64>().unwrap_or(record.grand);
    transform_into(listener, grand, time, &mut record.up);
    record.has_up = 1;
}

/// What the dispatch knows of a watched warp.
pub struct Watched {
    /// The event.
    pub event: usize,
    /// Its placement record (NULL: none).
    pub record: Address,
    /// The listener's portable key.
    pub key: u64,
    /// The target space's portable key.
    pub space: u64,
    /// The target space's runtime ID.
    pub target: u64,
    /// The listener's warps so far in the tick.
    pub ordinal: u32,
    /// The key's class.
    pub klass: u32,
    /// The listener.
    pub listener: Opaque,
    /// The event's time.
    pub time: f64,
}

/// A watched listener's warp, before the dispatch: its record and a watch row (C's wr_watch_note).
pub fn note(warp: &Watched) {
    let w = STATE.watches.fetch_add(1, Ordering::SeqCst) as u64;
    let at = (w % WATCH_RING as u64) as usize;
    let mut record = WatchRecord::ZERO;
    let event = Address::new(warp.event);
    if warp.event != 0
        && let Some(transform) = event.offset(warp_event::TRANSFORM).read::<Address>()
        && !transform.is_null()
    {
        record.has_transform = u8::from(transform.read_into(&mut record.transform));
    }
    if !warp.record.is_null() {
        record.has_record = u8::from(warp.record.read_into(&mut record.record));
        if let Some(pointed) = warp.record.offset(warp_record::proposed::DIRECTION).read::<Address>()
            && !pointed.is_null()
        {
            let mut bytes = [0u8; POINTED_BYTES];
            record.has_pointed = u8::from(pointed.read_into(&mut bytes));
            record.pointed = bytes;
        }
    }
    if let Some(frame) = frame_note::take(warp.event) {
        record.frame = frame.bytes;
        record.has_frame = 1;
        record.rel = frame.rel;
        record.rel_mask = frame.rel_mask;
        record.ids = frame.ids;
    }
    watch_own(&mut record, warp.listener, warp.time);
    STATE.watch_ring.set_at(at, record);
    let row = WarpRow {
        tick: gate::tick(),
        key: warp.key,
        space: warp.space,
        zone: warp.target,
        ordinal: warp.ordinal,
        klass: warp.klass as u8,
        kind: ROW_WATCH,
        watch: at as u32,
        ..WarpRow::ZERO
    };
    let index = STATE.rows.fetch_add(1, Ordering::SeqCst) as u64;
    STATE.ring.set_at((index % RING as u64) as usize, row);
}
