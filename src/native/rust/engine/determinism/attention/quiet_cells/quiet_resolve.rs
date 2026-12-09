//! Whether X4's region walk 0xee7290 would find nothing to do for an entry: X4's arithmetic, operation for
//! operation (C's qc_entry_quiet and qc_present). Keep every float operation, its operands' order and width.
use core::mem::size_of;
use core::sync::atomic::Ordering::Relaxed;

use x4::Address;
use x4::sync::X4Lock;

use super::c_api;
use super::levels_find::{self, region_local};
use super::regions_read;
use super::state::STATE;

use super::types::Lanes;

/// A cell's side per unit of the level's key (C's 2000.0f).
const CELL_METRES: f32 = 2000.0;
/// Half a cell's side per unit of the key (C's 1000.0f).
const HALF_CELL_METRES: f32 = 1000.0;
/// sqrt(3): half a cell's diagonal from half its side (C's 1.7320508f).
const SQRT_3: f32 = 1.732_050_8;

/// The field is a key of the entry's map: the lower bound walk of 0xee7791..0xee77c3 (C's qc_present).
fn map_holds(entry: Address, field: Address) -> bool {
    let head = entry.offset(c_api::ENTRY_MAP);
    let mut found = head;
    let mut node = head.offset(c_api::MAP_ROOT).load_plain::<Address>();
    while !node.is_null() {
        if node.offset(c_api::NODE_KEY).load_plain::<usize>() < field.value() {
            node = node.offset(c_api::NODE_RIGHT).load_plain::<Address>();
        } else {
            found = node;
            node = node.offset(c_api::NODE_LEFT).load_plain::<Address>();
        }
    }
    found != head && field.value() >= found.offset(c_api::NODE_KEY).load_plain::<usize>()
}

/// True: X4's 0xee7290 would find nothing to do for `entry` of level `s`, camera at `camera` (four floats),
/// region list {begin, end} at `list`; false: it would act, or not known (C's qc_entry_quiet).
pub fn entry_quiet(entry: Address, camera: Address, list: Address, s: i32) -> bool {
    if list.is_null() {
        return false;
    }
    let begin = list.load_plain::<Address>();
    let end = list.offset(size_of::<usize>()).load_plain::<Address>();
    if begin == end {
        return true; // 0xee73b4: no region, straight out
    }
    let cache = &STATE.cache;
    if cache.epoch.get() != STATE.epoch.load(Relaxed)
        || cache.gave_way.get() != c_api::store_gave_way()
        || cache.begin.get() != begin
        || cache.end.get() != end
    {
        regions_read::regions_read(begin, end);
    }
    if cache.usable.get() == 0 {
        return false;
    }
    // 0xee73bd..0xee73fd: s as a float; 2000 s; 1000 s; 1000 s * 1.7320508.
    let key = s as f32;
    let step = Lanes::splat(key * CELL_METRES);
    let reach = key * HALF_CELL_METRES;
    let half = Lanes::splat(reach * SQRT_3);
    // 0xee74cf..0xee74f9 (and 0xee7721..0xee7745): x, y, z, 0 as floats, times 2000 s.
    let cell = entry.load_plain::<[i32; 3]>();
    let centre = Lanes([cell[0] as f32, cell[1] as f32, cell[2] as f32, 0.0]).mul(step);
    let mut pick: Option<(usize, bool)> = None;
    let mut picks = cache.regions.get() as usize;
    if STATE.every_region.get() == 0 {
        let at = Lanes(camera.load_plain::<[f32; 4]>());
        let Some(index) = levels_find::level_find(s, at, half) else {
            return false;
        };
        let l = &STATE.levels[index];
        let away = at.sub(centre).abs();
        // Never inside without a window (its reach is -1).
        let inside = away.all_xyz(l.reach.get(), |a, b| a <= b);
        pick = Some((index, inside));
        picks = if inside { l.close.get() } else { l.all.get() } as usize;
    }
    let keys = entry.offset(c_api::ENTRY_COUNT).load_plain::<u64>();
    let mut distance: Option<f32> = None;
    for i in 0..picks {
        let region_index = match pick {
            Some((index, true)) => STATE.levels[index].near_by.at(i) as usize,
            Some((index, false)) => STATE.levels[index].any.at(i) as usize,
            None => i,
        };
        let r = &STATE.regions[region_index];
        // 0xee74fd..0xee754f: the centre in the region's frame.
        let local = region_local(centre, r);
        // 0xee755f..0xee7588: low < local + half and local - half < high, on x, y and z.
        if !r.lo.get().all_xyz(half.add(local), |a, b| a < b) {
            continue;
        }
        if !local.sub(half).all_xyz(r.hi.get(), |a, b| a < b) {
            continue;
        }
        if !r.listed.get() && !regions_read::fields_read(r) {
            cache.usable.set(0);
            return false;
        }
        let first = r.first.get() as usize;
        for k in 0..r.count.get() as usize {
            let f = &STATE.fields[first + k];
            if !f.makes.get() || f.level.get() != s {
                continue; // 0xee7698, 0xee76db
            }
            // 0xee7749..0xee776b: (camera - centre)^2, x + (y + z); the camera read again, as C reads it here.
            let distance = *distance.get_or_insert_with(|| {
                let v = Lanes(camera.load_plain::<[f32; 4]>()).sub(centre);
                let sq = v.mul(v);
                sq.lane(0) + (sq.lane(1) + sq.lane(2))
            });
            // 0xee7712..0xee7776: (1000 s + the row's radius)^2 above the distance (comiss: a NaN is not near).
            let radius = reach + f.radius.get();
            let near_field = radius * radius > distance;
            // 0xee7787..0xee77c9: the map walk under the entry's lock (taken and left per field, as X4 does:
            // never held across another lock). An empty map holds nothing.
            let present = if keys != 0 || STATE.every_region.get() != 0 {
                X4Lock::at(entry.offset(c_api::ENTRY_LOCK)).plain(|| map_holds(entry, f.field.get()))
            } else {
                false
            };
            if near_field != present {
                return false;
            }
        }
    }
    true
}
