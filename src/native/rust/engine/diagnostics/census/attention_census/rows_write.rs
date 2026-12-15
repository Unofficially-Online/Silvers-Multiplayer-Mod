//! The rows of gate.attention_census_row: the classes, then the sectors in table order, then the pairs.
use core::ffi::c_int;

use x4::{Row, image};

use super::c_api;
use super::state::{LEVELS, PAIR_LEVELS, SECTORS, STATE};
use super::status_write::level_text;

/// A sector's portable key; 0 for a created sector or none.
fn key_of(runtime: u64) -> u64 {
    let mut class = 0u32;
    if runtime != 0 { c_api::world_key(runtime, &mut class) } else { 0 }
}

/// A class row: kind=class vt=<RVA> levels=...
fn class_row(row: &mut Row<'_>, index: u32, base: usize) -> c_int {
    let class = STATE.classes.at(STATE.rows_class.at(index as usize) as usize);
    let Some(levels) = level_text(&class.levels[..LEVELS]) else { return 0 };
    row.text("kind", "class");
    row.hex_u64("vt", class.vtable.wrapping_sub(base) as u64);
    row.chars("levels", levels.text());
    row.end()
}

/// A sector row: the index-th used entry of the sector table.
fn sector_row(row: &mut Row<'_>, index: u32) -> c_int {
    let mut seen = 0u32;
    for i in 0..SECTORS {
        let entry = STATE.sectors.at(i);
        if entry.used != 0 {
            let this = seen;
            seen += 1;
            if this == index {
                let Some(levels) = level_text(&entry.levels[..LEVELS]) else { return 0 };
                row.text("kind", "sector");
                row.hex64("id", key_of(entry.runtime));
                row.hex_u64("rt", entry.runtime);
                row.chars("levels", levels.text());
                return row.end();
            }
        }
    }
    0
}

/// A pair row: sector x class at the high levels.
fn pair_row(row: &mut Row<'_>, index: u32, base: usize) -> c_int {
    let pair = STATE.pairs.at(STATE.rows_pair.at(index as usize) as usize);
    let runtime = if pair.sector != 0 { STATE.sectors.at(pair.sector as usize - 1).runtime } else { 0 };
    let Some(levels) = level_text(&pair.levels[..PAIR_LEVELS]) else { return 0 };
    row.text("kind", "pair");
    row.hex64("id", key_of(runtime));
    row.hex_u64("rt", runtime);
    row.hex_u64("vt", pair.vtable.wrapping_sub(base) as u64);
    row.chars("high", levels.text());
    row.end()
}

/// Row `index`: the classes, then the sectors in table order, then the pairs; 0 past the end. A vtable is written
/// as its offset in the running image: the tool reads the class names from that build's X4.exe.
pub fn row(row: &mut Row<'_>, index: u32) -> c_int {
    let base = image::base() as usize;
    let classes = STATE.class_count.get();
    if index < classes {
        return class_row(row, index, base);
    }
    let index = index - classes;
    let sectors = STATE.sector_count.get();
    if index < sectors {
        return sector_row(row, index);
    }
    let index = index - sectors;
    if index < STATE.pair_count.get() {
        return pair_row(row, index, base);
    }
    0
}
