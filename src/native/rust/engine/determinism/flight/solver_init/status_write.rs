//! The SOLVER_INIT status row, a site's SOLVER_INIT_SITE counts and the 'measure' SOLVER_INIT_ROW rows (C:
//! sinit_mode_name, sinit_status, sinit_site_text, sinit_row_text).
use x4::Ordering::SeqCst;
use x4::Row;

use super::c_api::site;
use super::state::STATE;
use super::types::{CAT_NAMES, CROSS, MEASURE, SITES, VERIFY, ZERO, cat_name};

/// The mode's name (C's sinit_mode_name).
fn mode_name(mode: i32) -> &'static str {
    match mode {
        MEASURE => "measure",
        CROSS => "cross",
        VERIFY => "verify",
        ZERO => "zero",
        _ => "off",
    }
}

/// SOLVER_INIT: armed, mode, bytes, sites ours, fills per family, peaks, counts, stage (C's sinit_status).
pub fn status(row: &mut Row) {
    let a = &STATE.arming;
    let c = &STATE.counts;
    let t = &STATE.tick;
    let mut on = 0u32;
    let mut other = 0u32;
    for i in 0..SITES {
        let ours = if site(i).alloc != 0 { 1 } else { 2 };
        on += u32::from(a.installed.at(i) == ours);
        other += u32::from(c.site_other[i].load(SeqCst) > 0);
    }
    row.int("armed", i32::from(a.armed.is_set()));
    row.text("mode", mode_name(a.mode.get()));
    row.hex_digits("fill", u32::from(a.fill_byte.get()), 2);
    row.hex_digits("cats", a.cat_mask.get(), 2);
    row.hex_digits("skip", a.skip_mask.get(), 2);
    row.key("sites");
    row.append_uint(on);
    row.append_text("/");
    row.append_uint(SITES as u32);
    for (name, fills) in CAT_NAMES.iter().zip(&c.fills) {
        if !row.fits() {
            break;
        }
        row.key(name);
        row.append_i64(fills.load(SeqCst));
    }
    row.i64("bytes", c.bytes.load(SeqCst));
    row.i64("load", t.first_fills.get());
    row.key("peak_tick");
    row.append_i64(t.peak_fills.get());
    row.append_text("/");
    row.append_i64(t.peak_bytes.get());
    row.i64("allocated", c.allocs.load(SeqCst));
    row.i64("other_size", c.other.load(SeqCst));
    row.uint("other_sites", other);
    row.i64("inplace", c.inplace.load(SeqCst));
    row.i64("unknown", c.unknown.load(SeqCst));
    row.uint("measured", STATE.measure.rows_n.get());
    row.int("restored", i32::from(a.restored.is_set()));
    row.ctext("stage", a.stage.get());
    row.i64("failures", c.failures.load(SeqCst));
}

/// A site's counts into `out` (SOLVER_INIT_SITE): its length; 0 and "" for a site nothing called yet; -1 past
/// the last site, `out` untouched (C's sinit_site_text).
pub fn site_text(i: u32, out: &mut [u8]) -> i32 {
    let i = i as usize;
    if i >= SITES {
        return -1;
    }
    let c = &STATE.counts;
    let allocated = c.site_allocs[i].load(SeqCst);
    let other = c.site_other[i].load(SeqCst);
    if allocated == 0 && other == 0 {
        if let Some(first) = out.first_mut() {
            *first = 0;
        }
        return 0;
    }
    let s = site(i);
    let mut row = Row::begin(out);
    row.hex("call", s.call);
    row.hex("alloc", s.alloc);
    row.hex("ctor", s.ctor);
    row.text("cat", cat_name(s.cat));
    row.hex("size", s.size);
    row.int("allocated", allocated);
    row.int("other_size", other);
    row.i64("first_other_tick", c.site_first_other[i].load(SeqCst) - 1);
    row.end()
}

/// The 'measure' row `index` into `out` (tick call ctor cat size unset ranges=+off:len,..), its length; 0,
/// `out` untouched, past the last row (C's sinit_row_text).
pub fn row_text(index: u32, out: &mut [u8]) -> i32 {
    let m = &STATE.measure;
    if index >= m.rows_n.get() {
        return 0;
    }
    let r = m.rows.at(index as usize);
    let s = site(r.site as usize);
    let mut row = Row::begin(out);
    row.u64("tick", r.tick);
    row.hex("call", s.call);
    row.hex("ctor", s.ctor);
    row.text("cat", cat_name(s.cat));
    row.hex("size", r.size);
    row.uint("unset", r.unset);
    row.key("ranges");
    for k in 0..(r.ranges as usize).min(8) {
        if !row.fits() {
            break;
        }
        row.append_text(if k != 0 { "," } else { "" });
        row.append_text("+");
        row.append_hex(r.range_at[k]);
        row.append_text(":");
        row.append_hex(r.range_len[k]);
    }
    if r.ranges > 8 {
        row.append_text(",+");
        row.append_uint(r.ranges - 8);
        row.word("more");
    }
    row.end()
}
