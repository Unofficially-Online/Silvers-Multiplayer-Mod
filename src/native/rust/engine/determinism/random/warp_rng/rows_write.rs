//! The WARP_RNG_ROW rows (a warp's, or a watched listener's with its hex dumps) and the WARP_RNG status row.
use x4::c::c_int;
use x4::{Ordering, Row};

use super::c_api;
use super::state::STATE;
use super::types::{
    FRAME_BYTES, KEY_CREATED, KEY_SAVED, OBSERVE, POINTED_BYTES, RELS, RING, ROW_WATCH, SPLIT,
    TRANSFORM_BYTES, WATCH_RING, WarpRow, WatchRecord,
};

/// A byte's two lowercase hex digits.
pub fn hex_pair(byte: u8) -> [u8; 2] {
    const DIGITS: &[u8; 16] = b"0123456789abcdef";
    [DIGITS[usize::from(byte >> 4)], DIGITS[usize::from(byte & 15)]]
}

/// Lowercase hex of `bytes` into `out` (two digits a byte), then a 0 (C's wr_hex).
pub fn hex(out: &mut [u8], bytes: &[u8]) {
    for (pair, byte) in out.chunks_exact_mut(2).zip(bytes) {
        pair.copy_from_slice(&hex_pair(*byte));
    }
    out[2 * bytes.len()] = 0;
}

/// A dump's text: the hex of `bytes` when `present`, else "-".
fn dump(row: &mut Row<'_>, key: &str, present: bool, bytes: &[u8], buffer: &mut [u8]) {
    if present {
        hex(buffer, bytes);
        row.chars(key, buffer);
    } else {
        row.text(key, "-");
    }
}

/// The key's class letter and the key (`key=s:...`).
fn key_write(row: &mut Row<'_>, r: &WarpRow) {
    row.key("key");
    let class = match u32::from(r.klass) {
        KEY_CREATED => b'c',
        KEY_SAVED => b's',
        _ => b'-',
    };
    row.append_char(class).append_text(":").append_hex64(r.key);
}

/// A watch row: the record's dumps, positions and IDs.
fn watch_write(index: u64, r: &WarpRow, m: &WatchRecord, row: &mut Row<'_>) -> c_int {
    let mut transform = [0u8; 2 * TRANSFORM_BYTES + 1];
    let mut record = [0u8; 2 * TRANSFORM_BYTES + 1];
    let mut pointed = [0u8; 2 * POINTED_BYTES + 1];
    let mut frame = [0u8; 2 * FRAME_BYTES + 1];
    let mut own = [0u8; 2 * TRANSFORM_BYTES + 1];
    let mut up = [0u8; 2 * TRANSFORM_BYTES + 1];
    let mut rel = [0u8; 2 * 16 * RELS + 1];
    row.u64("index", index).u64("tick", r.tick).text("kind", "watch");
    key_write(row, r);
    row.uint("ordinal", r.ordinal).hex64("space", r.space).hex64("zone", r.zone);
    dump(row, "transform", m.has_transform != 0, &m.transform, &mut transform);
    dump(row, "record", m.has_record != 0, &m.record, &mut record);
    dump(row, "pointed", m.has_pointed != 0, &m.pointed, &mut pointed);
    dump(row, "frame", m.has_frame != 0, &m.frame, &mut frame);
    dump(row, "own", m.has_own != 0, &m.own, &mut own);
    dump(row, "up", m.has_up != 0, &m.up, &mut up);
    row.hex64("parent", m.parent).hex64("grand", m.grand);
    dump(row, "rel", m.rel_mask != 0, m.rel.as_flattened(), &mut rel);
    row.hex("mask", m.rel_mask);
    row.key("ids");
    for (i, id) in m.ids.iter().enumerate() {
        if i != 0 {
            row.append_text(",");
        }
        row.append_hex64(*id);
    }
    row.end()
}

/// Row `index` (C's wr_row): 0 past the rows written; an evicted row says so.
pub fn row_write(index: u64, row: &mut Row<'_>) -> c_int {
    let count = STATE.rows.load(Ordering::SeqCst);
    if index as i64 >= count {
        return 0;
    }
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index).text("evicted", "1");
        return row.end();
    }
    let r = STATE.ring.at((index % RING as u64) as usize);
    if r.kind == ROW_WATCH {
        let m = STATE.watch_ring.at(r.watch as usize % WATCH_RING);
        return watch_write(index, &r, &m, row);
    }
    row.u64("index", index).u64("tick", r.tick);
    key_write(row, &r);
    row.uint("ordinal", r.ordinal)
        .hex64("space", r.space)
        .uint("flag", u32::from(r.flag))
        .uint("direction", u32::from(r.direction))
        .uint("keyed", u32::from(r.keyed))
        .hex64("natural", r.natural)
        .hex64("word", r.word)
        .uint("draws", r.draws)
        .hex64("time", r.time)
        .hex64("now", r.now)
        .hex("site", r.site)
        .ctext("thread", c_api::path_thread_name(u32::from(r.thread)))
        .u64("posted", r.posted)
        .hex64("zone", r.zone);
    row.end()
}

/// The WARP_RNG status row (C's wr_status).
pub fn status_write(row: &mut Row<'_>) {
    let mode = match STATE.mode.get() {
        SPLIT => "split",
        OBSERVE => "observe",
        _ => "off",
    };
    row.text("mode", mode)
        .int("installed", STATE.installed.get())
        .i64("calls", STATE.calls.load(Ordering::SeqCst))
        .u64("admitted", STATE.admitted.get())
        .u64("keyed", STATE.keyed.get())
        .u64("unmapped", STATE.unmapped.get())
        .u64("foreign", STATE.foreign.get())
        .u64("outside", STATE.outside.get())
        .u64("full", STATE.full.get())
        .u64("drew", STATE.drew.get())
        .u64("draws", STATE.draws.get())
        .u64("unknown", STATE.unknown.get())
        .i64("constructed", STATE.constructed.load(Ordering::SeqCst))
        .u64("attributed", STATE.attributed.get())
        .i64("rows", STATE.rows.load(Ordering::SeqCst))
        .int("restored", STATE.restored.get())
        .ctext("stage", STATE.stage.get())
        .i64("failures", STATE.failures.load(Ordering::SeqCst))
        .i64("watches", STATE.watches.load(Ordering::SeqCst))
        .i64("framed", STATE.framed.load(Ordering::SeqCst))
        .int("frame_pin", STATE.frame_ok.get());
}
