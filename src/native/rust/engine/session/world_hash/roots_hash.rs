//! A capture's rows hashed into the four roots, and the roots' end (C: session/world_hash/roots.h): each row's
//! four domains into per-row SHA-256 digests, the digests with their saved keys into the roots in chunks.
use x4::c::Opaque;
use x4::data::universe_id;
use x4::{Address, Cell, Row, image};

use super::super::world_nav::RAW_BYTES;
use super::banks_read;
use super::c_api::{FindFn, find_call, note_call, sink_call};
use super::captures_compute::shield_time;
use super::index_build::{build_publish, rebuild};
use super::items_read::{item_at, item_set};
use super::objects_find::view_anchor_read;
use super::objects_read::record;
use super::state::{STATE, stage};
use super::texts_write::{text_bytes, text_write};
use super::types::{AGGREGATE_BYTES, BankPhase, DOMAINS, Data, Item, TIMING_BYTES};

/// Bytes one row adds to a domain's aggregate: the saved key and the digest.
const AGGREGATE_ROW: usize = 8 + 32;
/// The find's mode for a component.
const FIND_MODE: u32 = 4;
/// Bytes of the common prefix of the timing domain's input, before the fields the row keeps.
const TIMING_COMMON: u32 = 16;

/// One part of a capture: rows [next, end) hashed at `tick`.
struct Part {
    /// The tick of the part.
    tick: u64,
    /// X4's object map.
    map: Address,
    /// The open capture's find.
    find: FindFn,
    /// The next watch to fill.
    watch: u32,
    /// Bytes used in each domain's aggregate.
    used: usize,
    /// Per domain: the saved key and digest of each row since the last chunk went into the root.
    aggregate: [[u8; AGGREGATE_BYTES]; DOMAINS],
}

/// Read `phase` from X4 into the cell, keeping what was read even when a check fails.
fn banks_into(cell: &Cell<BankPhase>) -> bool {
    let mut phase = cell.get();
    let ok = banks_read::read(&mut phase);
    cell.set(phase);
    ok
}

/// Lowercase hex text of a digest, 0 ended (C: hex32).
fn hex_text(raw: &[u8; 32]) -> [u8; 65] {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    let mut text = [0u8; 65];
    for (i, &b) in raw.iter().enumerate() {
        text[2 * i] = DIGITS[usize::from(b >> 4)];
        text[2 * i + 1] = DIGITS[usize::from(b & 15)];
    }
    text
}

impl Part {
    /// The watch of this row, when the next watched key is this row's: its inputs kept as hashed.
    fn watch_note(&mut self, item: &Item, data: &[Data; DOMAINS], object: Address) {
        if self.watch >= STATE.watch_count.get() {
            return;
        }
        let mut watch = STATE.watches.at(self.watch as usize);
        if watch.saved != item.saved {
            return;
        }
        watch.runtime = item.runtime;
        watch.object = Opaque::of_value(object.value());
        watch.data = *data;
        STATE.watches.set_at(self.watch as usize, watch);
        self.watch += 1;
    }

    /// Hash the row's domains into its digests and the aggregates; false when a stream fails.
    fn digests_make(&mut self, item: &mut Item, data: &[Data; DOMAINS]) -> bool {
        let Some(row) = STATE.sha.row.get() else {
            return false;
        };
        for ((data, hash), aggregate) in data.iter().zip(item.hash.iter_mut()).zip(self.aggregate.iter_mut())
        {
            if !row.update(&data.data[..data.length as usize]) || !row.finish(hash) {
                return false;
            }
            aggregate[self.used..self.used + 8].copy_from_slice(&item.saved.to_le_bytes());
            aggregate[self.used + 8..self.used + AGGREGATE_ROW].copy_from_slice(hash);
        }
        true
    }

    /// Whether the row's digests or navigation bytes differ from `previous`.
    fn changed(item: &Item, previous: &Item) -> bool {
        let raw = item.nav_raw_length as usize;
        STATE.census.scans.get() == 0
            || previous.hash != item.hash
            || previous.nav_raw_length != item.nav_raw_length
            || previous.nav_raw[..raw] != item.nav_raw[..raw]
    }

    /// Read, hash and note row `i` held in `item` (a copy of the table's row, stored back by the caller).
    fn row_hash(&mut self, item: &mut Item, i: u32) -> bool {
        let previous = *item;
        STATE.census.failure_id.set(item.saved);
        let mut data = [Data::EMPTY; DOMAINS];
        // runtime 0: a joiner's row of a gone object
        let object = if item.runtime != 0 {
            find_call(self.find, self.map, item.runtime, FIND_MODE)
        } else {
            Address::NULL
        };
        if !record(item, &mut data, object) {
            return false;
        }
        note_call(STATE.hooks.member_note.get(), self.tick, item, object);
        let timing = &data[3];
        if timing.length < TIMING_COMMON || timing.length - TIMING_COMMON > TIMING_BYTES as u32 {
            stage(c"timing_schema");
            return false;
        }
        item.timing_length = (timing.length - TIMING_COMMON) as u8;
        let kept = item.timing_length as usize;
        item.timing[..kept].copy_from_slice(&timing.data[..kept]);
        // the exact canonical bytes of this scan, never a later reread
        self.watch_note(item, &data, object);
        if !self.digests_make(item, &data) {
            return false;
        }
        note_call(STATE.hooks.after_item.get(), self.tick, item, object);
        let nav = &STATE.nav;
        if nav.build_ok.get() != 0 && item.nav_raw_length as usize == RAW_BYTES {
            nav.build.get().expect("world_nav_build").set_at(nav.build_count.get() as usize, i);
            nav.build_count.set(nav.build_count.get() + 1);
        }
        self.used += AGGREGATE_ROW;
        if Part::changed(item, &previous) {
            let census = &STATE.census;
            STATE.tables.changed.get().expect("world_hash_changed").set_at(census.changes.get() as usize, i);
            census.changes.set(census.changes.get() + 1);
        }
        true
    }

    /// The aggregates into the roots; false when a root fails.
    fn roots_feed(&mut self) -> bool {
        for (root, aggregate) in STATE.sha.roots.get().into_iter().zip(&self.aggregate) {
            let Some(root) = root else {
                return false;
            };
            if !root.update(&aggregate[..self.used]) {
                return false;
            }
        }
        self.used = 0;
        true
    }
}

/// Discard an open capture: its roots start empty again. The rows keep the hashes of the parts already read, which
/// only the next capture's changed count sees (C: world_capture_discard).
pub fn discard() {
    if STATE.capture.is_open.get() == 0 {
        return;
    }
    let mut scratch = [0u8; 32];
    for root in STATE.sha.roots.get().into_iter().flatten() {
        root.finish(&mut scratch);
    }
    STATE.capture.is_open.set(0);
}

/// Rows [next, end) at `tick`. A part that is not the last checks the bank phase after itself; the last part's is
/// close's (C: world_capture_run).
pub fn run(tick: u64, end: u32) -> bool {
    let capture = &STATE.capture;
    let find = capture.find.get();
    let total = capture.total.get();
    stage(c"capture_order");
    if capture.is_open.get() == 0 || end < capture.next.get() || end > total || tick < capture.last_tick.get()
    {
        return false;
    }
    if tick != capture.last_tick.get() {
        // a later part: the shield clock of its own tick
        if !shield_time() {
            return false;
        }
        capture.last_tick.set(tick);
    }
    stage(c"initialization");
    let map = image::load_global(&universe_id::global::MAP);
    if map.is_null() {
        return false;
    }
    view_anchor_read();
    stage(c"bank_phase_before");
    if !banks_into(&capture.banks_before) {
        return false;
    }
    let mut part = Part {
        tick,
        map,
        find,
        watch: capture.watch.get(),
        used: 0,
        aggregate: [[0; AGGREGATE_BYTES]; DOMAINS],
    };
    for i in capture.next.get()..end {
        let mut item = item_at(i);
        let ok = part.row_hash(&mut item, i);
        item_set(i, item);
        if !ok {
            return false;
        }
        if (part.used == AGGREGATE_BYTES || i + 1 == end) && !part.roots_feed() {
            return false;
        }
    }
    capture.watch.set(part.watch);
    capture.next.set(end);
    if end < total {
        stage(c"bank_phase_after");
        if !banks_into(&capture.banks_after) || capture.banks_before.get() != capture.banks_after.get() {
            return false;
        }
    }
    true
}

/// The state and summary texts of the published capture (C: the snprintf calls of world_capture_close).
fn texts_write(tick: u64, total: u32, roots: &[[u8; 65]; DOMAINS]) {
    let schema = STATE.census.schema.get();
    let mut created = [0u8; 32];
    if STATE.tables.created.get().is_some() {
        Row::begin(&mut created).append_text(" created=").append_uint(STATE.census.created_count.get());
    }
    text_write(&STATE.tables.state_text, |row| {
        row.append_text("WORLD_IMPORTED_").append_uint(schema).append_text(":").append_u64(tick);
        row.append_text(":").append_uint(total);
        for root in roots {
            row.append_text(":").append_chars(root);
        }
    });
    let state = text_bytes(&STATE.tables.state_text);
    let census = &STATE.census;
    text_write(&STATE.tables.summary, |row| {
        row.append_text("tick=").append_u64(tick).append_text(" objects=").append_uint(total);
        row.append_text(" present=").append_uint(census.alive.get());
        row.append_text(" changed=").append_uint(census.changes.get());
        row.append_text(" unknown_class=").append_uint(census.class_unknown.get());
        row.append_text(" unknown_motion=").append_uint(census.motion_unknown.get());
        row.append_text(" unknown_references=").append_uint(census.parent_unknown.get());
        row.append_chars(&created).append_text(" state=").append_chars(&state);
    });
}

/// Finish the capture's roots and publish it at `tick` (C: world_capture_close).
pub fn close(tick: u64) -> bool {
    let capture = &STATE.capture;
    let census = &STATE.census;
    let total = capture.total.get();
    let schema = census.schema.get();
    stage(c"capture_order");
    if capture.is_open.get() == 0 || capture.next.get() != total {
        return false;
    }
    capture.is_open.set(0);
    if capture.watch.get() != STATE.watch_count.get() {
        census.failure_id.set(STATE.watches.at(capture.watch.get() as usize).saved);
        stage(c"watch_identity_missing");
        return false;
    }
    stage(c"bank_phase_after");
    if !banks_into(&capture.banks_after) || capture.banks_before.get() != capture.banks_after.get() {
        return false;
    }
    let mut roots = [[0u8; 65]; DOMAINS];
    for (root, text) in STATE.sha.roots.get().into_iter().zip(roots.iter_mut()) {
        let mut raw = [0u8; 32];
        if !root.is_some_and(|root| root.finish(&mut raw)) {
            return false;
        }
        *text = hex_text(&raw);
    }
    census.tick.set(tick);
    census.scans.set(census.scans.get() + 1);
    census.failure_id.set(0);
    stage(c"complete");
    let statics = &STATE.statics;
    if statics.now.get() != 0 && statics.sink.get().is_some() && statics.used.get() != 0 {
        sink_call(statics.sink.get(), statics.buffer.get(), statics.used.get());
    }
    statics.now.set(0);
    statics.used.set(0);
    if schema == 2 {
        if STATE.nav.build_ok.get() != 0 && capture.next.get() == total {
            build_publish();
        } else if !rebuild(total) {
            return false;
        }
    }
    texts_write(tick, total, &roots);
    true
}
