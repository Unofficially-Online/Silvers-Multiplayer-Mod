//! The regions an entry of a level is asked about, chosen once per pass for the level's window of cells
//! (C's qc_level_entries and qc_level).
use x4::Address;

use super::c_api;
use super::regions_read;
use super::state::STATE;
use super::types::{LEVELS, Lanes, Region, WINDOW_MAX, not_less};

/// Metres of a level's cell per unit of its key (C's 2000.0f).
const CELL_METRES: f32 = 2000.0;
/// Metres added to a region's reach (C's 100.0f).
const SLACK_METRES: f32 = 100.0;
/// The reach's margin factor (C's 1.0001f).
const MARGIN: f32 = 1.0001;

/// The number of entries of the store's level `s` (a window of (2n+1)^3 cells around the camera's); 0: not
/// known (C's qc_level_entries).
fn level_entries(s: i32) -> u32 {
    if let Some(count) = STATE.count_test.get() {
        return count(s);
    }
    let store = c_api::current_store();
    if store.is_null() {
        return 0;
    }
    let mut level = store.offset(c_api::STORE_FIRST_LEVEL).load_plain::<Address>();
    while !level.is_null() && level != store {
        if level.offset(c_api::LEVEL_KEY).load_plain::<i32>() == s {
            let begin = level.offset(c_api::LEVEL_ENTRIES).load_plain::<Address>();
            let end = level.offset(c_api::LEVEL_ENTRIES_END).load_plain::<Address>();
            return if !begin.is_null() && end.value() > begin.value() {
                ((end.value() - begin.value()) / c_api::STORE_ENTRY_BYTES) as u32
            } else {
                0
            };
        }
        level = c_api::store_level_next(level);
    }
    0
}

/// The cells of a window that reaches `n` cells out from its centre on each axis: (2n+1)^3.
fn cube_side(n: u32) -> u32 {
    (2 * n + 1) * (2 * n + 1) * (2 * n + 1)
}

/// The index of level `s` for `camera` (`half`: half a cell's diagonal), chosen now when new (C's qc_level).
/// None when a list could not be read (X4 is asked) or the levels are full.
pub fn level_find(s: i32, camera: Lanes, half: Lanes) -> Option<usize> {
    let cache = &STATE.cache;
    for i in 0..cache.levels.get() as usize {
        let level = &STATE.levels[i];
        if level.s.get() == s && level.camera.get().all_xyz(camera, |a, b| a == b) {
            return Some(i);
        }
    }
    let index = cache.levels.get() as usize;
    if index == LEVELS {
        return None;
    }
    let l = &STATE.levels[index];
    l.s.set(s);
    l.close.set(0);
    l.all.set(0);
    l.camera.set(camera);
    let entries = level_entries(s);
    let mut n = 0;
    while n < WINDOW_MAX && cube_side(n) < entries {
        n += 1;
    }
    let window = entries != 0 && cube_side(n) == entries;
    // The window's cells lie within n cells of the camera's own on each axis; one cell more is allowed for. A
    // region's box is asked in its own axes: there the cube reaches as far as its three axes' parts add up to
    // (rounded up, with 100 m).
    let reach = if window { (n + 1) as f32 * CELL_METRES * s as f32 } else { -1.0 };
    l.reach.set(Lanes::splat(reach));
    let slack = Lanes::splat(SLACK_METRES).add(half.mul(Lanes::splat(MARGIN)));
    for i in 0..cache.regions.get() as usize {
        let r = &STATE.regions[i];
        if !r.listed.get() && !regions_read::fields_read(r) {
            cache.usable.set(0);
            return None;
        }
        let first = r.first.get() as usize;
        let mut makes = false;
        let mut k = 0;
        while k < r.count.get() as usize && !makes {
            let f = &STATE.fields[first + k];
            makes = f.makes.get() && f.level.get() == s;
            k += 1;
        }
        if !makes {
            continue;
        }
        l.any.set_at(l.all.get() as usize, i as u16);
        l.all.set(l.all.get() + 1);
        let local = region_local(camera, r);
        let spread = r.col0.get().abs().add(r.col1.get().abs()).add(r.col2.get().abs());
        let bound = slack.add(spread.mul(Lanes::splat(reach * MARGIN)));
        // cmpnltps: a NaN lane counts as out of reach.
        if window
            && (r.lo.get().any_xyz(bound.add(local), not_less)
                || local.sub(bound).any_xyz(r.hi.get(), not_less))
        {
            continue;
        }
        l.near_by.set_at(l.close.get() as usize, i as u16);
        l.close.set(l.close.get() + 1);
    }
    cache.levels.set(cache.levels.get() + 1);
    Some(index)
}

/// `point` in the region's frame: (point - pos) by the transform's columns, ((x c0 + y c1) + z c2)
/// (0xee74fd..0xee754f).
pub fn region_local(point: Lanes, r: &Region) -> Lanes {
    let d = point.sub(r.pos.get());
    let y = d.spread(1).mul(r.col1.get());
    let z = d.spread(2).mul(r.col2.get());
    d.spread(0).mul(r.col0.get()).add(y).add(z)
}
