//! The Gravidar's sector list: each field sector's factor-pass deadline and attention.
use x4::data::{component, gravidar, sector};
use x4::{Address, image};

use super::changes_log::{add, mix, track};
use super::state::{RowKind, SECTOR_CAP, STATE, count};
use super::units_read::component_key;

/// What a sector's attention is tracked as: `extra` of its change rows.
const SECTOR_EXTRA: u32 = 1;

/// The sector's Gravidar data into the sums: deadline, attention; false when a read fails.
fn sector_digest(sector: Address) -> Option<()> {
    let field = sector.offset(sector::HAS_GRAVIDAR_FIELD).read::<u8>()?;
    let due = sector.offset(sector::RADAR_FACTOR_DUE).read::<u64>()?;
    let attention = sector.offset(component::ATTENTION.offset).read::<i32>()?;
    if field == 0 {
        return Some(());
    }
    let (key, klass) = component_key(Some(sector));
    if key == 0 {
        count(&STATE.sector_unmapped);
        return Some(());
    }
    add(&STATE.deadlines, mix(key ^ mix(due)));
    add(&STATE.attention, mix(key ^ mix(u64::from(attention as u32))));
    count(&STATE.sectors);
    track(RowKind::SECTOR, klass, key, attention as u32, SECTOR_EXTRA, &[due, 0, 0]);
    Some(())
}

/// Field sectors of the Gravidar's sector list. The list is read without its lock; the pass that uses it is
/// joined. false: the list or a sector's data is unreadable or too long.
pub fn sectors_read(worker: Address) -> bool {
    let Some(bounds) = worker.offset(gravidar::SECTOR_LIST).read::<[usize; 2]>() else { return false };
    let entry = gravidar::SECTOR_ENTRY_SIZE as usize;
    if bounds[1] < bounds[0]
        || (bounds[1] - bounds[0]) & (entry - 1) != 0
        || (bounds[0] == 0 && bounds[1] != 0)
        || (bounds[1] - bounds[0]) / entry > SECTOR_CAP
    {
        return false;
    }
    let mut p = bounds[0];
    while p < bounds[1] {
        let Some(sector_object) = Address::new(p).read::<Address>() else { return false };
        let is_sector = !sector_object.is_null()
            && sector_object.read::<usize>() == Some(image::p(sector::global::VTABLE.rva) as usize);
        if is_sector && sector_digest(sector_object).is_none() {
            return false;
        }
        p += entry;
    }
    true
}
