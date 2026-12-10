//! The stock UI's arrays rebuilt in the arena (C's reader part, second half): each array is its count in two bytes
//! and then its entries, field by field in the writer's order; at the run the entries land in a zeroed arena block,
//! the check pass only walks them and answers NULL.
use x4::Address;
use x4::mem::Plain;

use super::c_api::RecordReader;
use super::record_read::{alloc, string, u8, u16, u32, u64};
use super::types::{Ammo, CrewData, Group2, Macro2, Software, Transfer, Transfer2, TypeId, WeaponSetting};

/// An array whose entries `entry` reads: (the arena block at the run, NULL at the check pass; the count). The
/// block is taken before the first entry; the entries stop at the first failure.
pub fn array_read<T: Plain>(
    r: &mut RecordReader,
    mut entry: impl FnMut(&mut RecordReader) -> T,
) -> (Address, u32) {
    let n = u16(r);
    let block = if n != 0 { alloc(r, size_of::<T>() * n as usize) } else { Address::NULL };
    let mut index = 0;
    while index < n && r.why.is_null() {
        let value = entry(r);
        if r.run != 0 && !block.is_null() {
            block.offset(index as usize * size_of::<T>()).store_plain(value);
        }
        index += 1;
    }
    (if r.run != 0 { block } else { Address::NULL }, n)
}

/// A weapon's setting: its ammo, then its mode.
fn setting_read(r: &mut RecordReader) -> WeaponSetting {
    let ammo = string(r, true);
    let mode = string(r, true);
    WeaponSetting { ammo, mode }
}

/// Equipment entries (C's uibuild_gmacro2).
pub fn macro2_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| {
        let macro_name = string(r, true);
        let kind = string(r, true);
        let slot = u32(r) as usize;
        let optional = u8(r) as u8;
        let setting = setting_read(r);
        Macro2 { macro_name, kind, slot, optional, pad: [0; 7], setting }
    })
}

/// Group entries (C's uibuild_ggroup2).
pub fn group2_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| {
        let macro_name = string(r, true);
        let path = string(r, true);
        let group = string(r, true);
        let count = u32(r);
        let optional = u8(r) as u8;
        let setting = setting_read(r);
        Group2 { macro_name, path, group, count, optional, pad: [0; 3], setting }
    })
}

/// Ammo or unit entries (C's uibuild_gammo).
pub fn ammo_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| {
        let macro_name = string(r, true);
        let amount = u32(r);
        let optional = u8(r) as u8;
        Ammo { macro_name, amount, optional, pad: [0; 3] }
    })
}

/// Software entries (the decode's loadout).
pub fn software_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| Software { ware: string(r, true) })
}

/// Crew entries (the decode's loadout).
pub fn crew_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| {
        let role = string(r, true);
        let count = u32(r);
        let optional = u8(r) as u8;
        CrewData { role, count, optional, pad: [0; 3] }
    })
}

/// A build task's crew transfer entries (C's uibuild_gxfer2).
pub fn transfer2_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| {
        let role = string(r, true);
        let seed = u64(r);
        let amount = u32(r);
        let price = u64(r) as i64;
        Transfer2 { role, seed, amount, pad: 0, price }
    })
}

/// A build task's blacklists or fight rules (C's uibuild_gtypeids).
pub fn type_ids_read(r: &mut RecordReader) -> (Address, u32) {
    array_read(r, |r| {
        let id = u32(r) as i32;
        let kind = string(r, true);
        TypeId { id, pad: 0, kind }
    })
}

/// A crew transfer entry of the decode's 'R' array (C's uibuild_xfer).
pub fn transfer_read(r: &mut RecordReader) -> Transfer {
    let role = string(r, true);
    let seed = u64(r);
    let amount = u32(r);
    Transfer { role, seed, amount, pad: 0 }
}
