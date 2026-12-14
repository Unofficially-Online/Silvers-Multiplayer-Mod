//! The regions of a pass and their fields, read through X4's own functions once per pass (C's qc_build and
//! qc_list; X4's walk 0xee7410..0xee770e reads the same per entry).
use core::mem::size_of;
use core::sync::atomic::Ordering::{Relaxed, SeqCst};

use x4::Address;
use x4::data::region;
use x4::sync::X4Lock;

use super::c_api::{self, TransformRows};
use super::state::STATE;
use super::types::{FIELDS, Lanes, REGIONS, Region, not_at_least};

/// Bytes of one pointer of X4's vectors.
const POINTER_BYTES: usize = size_of::<usize>();
/// Bytes of one register's worth of floats.
const LANES_BYTES: usize = size_of::<[f32; 4]>();
/// The transform's start: position 0, then the three unit rows (C's initializer of t).
const UNIT_ROWS: [f32; 16] = [0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0];

/// Read the regions of the list [begin, end): each one's bounds and transform (C's qc_build). False when the
/// list cannot be used (the cache then says not usable and X4 is asked).
pub fn regions_read(begin: Address, end: Address) -> bool {
    let cache = &STATE.cache;
    cache.epoch.set(STATE.epoch.load(Relaxed));
    cache.gave_way.set(c_api::store_gave_way());
    cache.begin.set(begin);
    cache.end.set(end);
    cache.usable.set(0);
    cache.regions.set(0);
    cache.fields.set(0);
    cache.levels.set(0);
    STATE.builds.fetch_add(1, SeqCst);
    if begin.is_null() || end.value() < begin.value() {
        STATE.no_list.fetch_add(1, SeqCst);
        return false;
    }
    if (end.value() - begin.value()) / POINTER_BYTES > REGIONS {
        STATE.no_room.fetch_add(1, SeqCst);
        return false;
    }
    let transform = c_api::region_transform_function();
    let mut at = begin;
    while at.value() < end.value() {
        // Past REGIONS only for a list whose end is not a whole pointer after its begin (X4's never is).
        let r = &STATE.regions[cache.regions.get() as usize];
        let region = at.load_plain::<Address>();
        if region.is_null() {
            STATE.no_list.fetch_add(1, SeqCst);
            return false;
        }
        let bounds = c_api::region_bounds(region);
        if bounds.is_null() {
            STATE.no_list.fetch_add(1, SeqCst);
            return false;
        }
        let mut rows = TransformRows(UNIT_ROWS);
        c_api::region_transform(transform, region, &mut rows);
        region_set(r, region, &rows.0, bounds);
        cache.regions.set(cache.regions.get() + 1);
        at = at.offset(POINTER_BYTES);
    }
    let regions = cache.regions.get() as i32;
    if regions > STATE.most_regions.load(Relaxed) {
        STATE.most_regions.store(regions, Relaxed);
    }
    cache.usable.set(1);
    true
}

/// Keep one region: its position, its transform's columns (0xee750b..0xee752d) and its bounds' corners
/// (0xee7552..0xee755c), in C's order of stores.
fn region_set(r: &Region, region: Address, t: &[f32; 16], bounds: Address) {
    let (a, b, c) = (&t[4..8], &t[8..12], &t[12..16]);
    r.region.set(region);
    r.pos.set(Lanes([t[0], t[1], t[2], t[3]]));
    r.col0.set(Lanes([a[0], b[0], c[0], c[3]]));
    r.col1.set(Lanes([a[1], b[1], c[1], c[3]]));
    r.col2.set(Lanes([a[2], b[2], c[2], c[3]]));
    let extent = Lanes(bounds.load_plain::<[f32; 4]>());
    let centre = Lanes(bounds.offset(LANES_BYTES).load_plain::<[f32; 4]>());
    r.hi.set(extent.add(centre));
    r.lo.set(centre.sub(extent));
    r.first.set(0);
    r.count.set(0);
    r.listed.set(false);
}

/// A region's fields (0xee75b8..0xee7658: the list copied under X4's lock) with what 0xee7690..0xee770e reads of
/// each: whether it makes objects, and its radii row's level and radius (C's qc_list). False: X4 is asked.
pub fn fields_read(r: &Region) -> bool {
    let lock = X4Lock::at(c_api::list_lock());
    let radii = c_api::radii_table();
    let cache = &STATE.cache;
    let first = cache.fields.get();
    r.first.set(first);
    r.count.set(0);
    let first = first as usize;
    let copied = lock.plain(|| {
        let list = r.region.get();
        let begin = list.offset(region::FIELDS).load_plain::<Address>();
        let end = list.offset(region::FIELDS_END).load_plain::<Address>();
        let n = if !begin.is_null() && end.value() > begin.value() {
            (end.value() - begin.value()) / POINTER_BYTES
        } else {
            0
        };
        if n > FIELDS - cache.fields.get() as usize {
            return None;
        }
        for i in 0..n {
            STATE.fields[first + i].field.set(begin.offset(i * POINTER_BYTES).load_plain::<Address>());
        }
        Some(n)
    });
    let Some(n) = copied else {
        STATE.no_room.fetch_add(1, SeqCst);
        return false;
    };
    for i in 0..n {
        if !field_rate(first + i, radii) {
            return false;
        }
    }
    r.count.set(n as u32);
    cache.fields.set(cache.fields.get() + n as u32);
    r.listed.set(true);
    let fields = cache.fields.get() as i32;
    if fields > STATE.most_fields.load(Relaxed) {
        STATE.most_fields.store(fields, Relaxed);
    }
    true
}

/// Field `index` of the table: whether it makes objects and, if so, its radii row (the first whose value its
/// size reaches, else the last). False when it cannot be read (no field, no rows).
fn field_rate(index: usize, radii: Address) -> bool {
    let f = &STATE.fields[index];
    let field = f.field.get();
    f.level.set(0);
    f.radius.set(0.0);
    f.makes.set(false);
    if field.is_null() {
        return false;
    }
    STATE.field_reads.fetch_add(1, SeqCst);
    if !c_api::field_makes(field) {
        return true; // 0xee7690
    }
    let size = c_api::field_size(field); // 0xee76ab
    let mut row = radii.load_plain::<Address>();
    let last = radii.offset(POINTER_BYTES).load_plain::<Address>();
    if row == last {
        return false; // no rows: X4 would read before the table
    }
    // comiss size, [row]; jae: a NaN on either side goes on to the next row.
    while row != last && not_at_least(size, row.load_plain::<f32>()) {
        row = row.offset(c_api::RADII_ROW_BYTES);
    }
    if row == last {
        row = Address::new(last.value() - c_api::RADII_ROW_BYTES);
    }
    f.level.set(row.offset(c_api::RADII_ROW_LEVEL).load_plain::<i32>());
    f.radius.set(row.offset(c_api::RADII_ROW_RADIUS).load_plain::<f32>());
    f.makes.set(true);
    true
}
