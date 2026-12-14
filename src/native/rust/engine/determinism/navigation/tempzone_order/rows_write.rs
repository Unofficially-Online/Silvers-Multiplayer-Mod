//! The rows: the ring's interlocked append, a pass's noted miss, the observed request's row and the
//! TEMPZONE_ROW text of one index (C's tz_append, tz_note, tz_observe_row, tz_row).
use x4::{Address, Ordering, Row};

use super::c_api::{issued, thread_name, world_key};
use super::state::STATE;
use super::types::{
    CANDIDATES, Candidate, RING, ROW_COVERED, ROW_CREATE, ROW_GRANT, ROW_OTHER, ROW_TIMEOUT, ROW_UNSYNCED,
    ROW_WAIT, WORLD_KEY_CREATED, WORLD_KEY_NONE, WORLD_KEY_SAVED, ZoneRow,
};
use super::zones_check::{active_view, bump};

/// The row into the ring at the next index (lock-free; the oldest is overwritten).
pub fn append(row: ZoneRow) {
    let index = bump(&STATE.asks.rows) - 1;
    STATE.tables.ring.set_at(index as u64 as usize % RING, row);
}

/// Job side: one request of the pass found no zone (lock-free append; the join orders them).
pub fn note(sector: Address, position: Address, site: u32) {
    let index = bump(&STATE.asks.noted) - 1;
    if index >= CANDIDATES as i64 {
        return; // noted keeps counting: the pass is not granted
    }
    let mut candidate = Candidate::EMPTY;
    candidate.sector = sector.as_c().cast();
    candidate.site = site;
    if !sector.is_null() {
        candidate.runtime = sector.offset(8).read::<u64>().unwrap_or(0);
    }
    if !position.read_slice(&mut candidate.position) {
        candidate.position = [u32::MAX; 4];
    }
    STATE.tables.candidates.set_at(index as usize, candidate);
}

/// A row of a request as asked: the sector's runtime ID (keyed when printed), the position, the zone's ID and
/// whether it is active in the published view.
pub fn observe_row(kind: u8, sector: Address, position: Address, site: u32, zone: i64, thread: u32) {
    let mut row = ZoneRow::EMPTY;
    row.tick = issued();
    row.kind = kind;
    row.site = site;
    row.thread = thread as u8;
    if !sector.is_null() {
        row.sector = sector.offset(8).read::<u64>().unwrap_or(0);
    }
    row.klass = (WORLD_KEY_NONE + 1) as u8; // marks a runtime ID
    if !position.read_slice(&mut row.position) {
        row.position = [u32::MAX; 3];
    }
    if zone != 0 {
        let zone = Address::new(zone as usize);
        row.zone = zone.offset(8).read::<u64>().unwrap_or(0);
        row.active = u8::from(active_view(zone));
    }
    append(row);
}

/// A row kind's name.
fn kind_name(kind: u8) -> &'static str {
    match kind {
        ROW_GRANT => "grant",
        ROW_WAIT => "wait",
        ROW_CREATE => "create",
        ROW_OTHER => "other",
        ROW_COVERED => "covered",
        ROW_UNSYNCED => "unsynced",
        ROW_TIMEOUT => "timeout",
        _ => "?",
    }
}

/// The TEMPZONE_ROW of `index`: 0 when none yet; "index,evicted=1" once the ring passed it.
pub fn row(index: u64, out: &mut Row<'_>) -> i32 {
    let count = STATE.asks.rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        out.u64("index", index);
        out.text("evicted", "1");
        return out.end();
    }
    let r = STATE.tables.ring.at(index as usize % RING);
    let mut sector = r.sector;
    let mut klass = u32::from(r.klass);
    if klass == WORLD_KEY_NONE + 1 {
        // create/other rows: a runtime ID, keyed now
        let key = if sector != 0 { world_key(sector, &mut klass) } else { 0 };
        if key != 0 {
            sector = key;
        } else {
            klass = WORLD_KEY_NONE;
        }
    }
    out.u64("index", index);
    out.u64("tick", r.tick);
    out.text("kind", kind_name(r.kind));
    out.hex("site", r.site);
    out.ctext("thread", thread_name(u32::from(r.thread)));
    out.key("sector");
    out.append_char(match klass {
        WORLD_KEY_CREATED => b'c',
        WORLD_KEY_SAVED => b's',
        _ => b'-',
    });
    out.append_text(":");
    out.append_hex64(sector);
    out.key("pos");
    out.append_hex_digits(r.position[0], 8);
    out.append_text(",");
    out.append_hex_digits(r.position[1], 8);
    out.append_text(",");
    out.append_hex_digits(r.position[2], 8);
    out.hex64("zone", r.zone);
    out.uint("active", u32::from(r.active));
    out.uint("n", r.n);
    out.hex64("set", r.set);
    out.uint("draws", r.draws);
    out.end()
}
