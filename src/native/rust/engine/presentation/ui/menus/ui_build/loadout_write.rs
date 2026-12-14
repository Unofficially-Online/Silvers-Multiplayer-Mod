//! The stock UI's arrays and the loadout into the record, field by field (C's writer part, second half): each array
//! is its count in two bytes and then its entries, every entry read guarded from the menu's memory.
use x4::{Address, CText};

use super::c_api::Writer;
use super::record_write::{count, read, string, u8, u16, u32, u64};
use super::types::{Ammo, CrewData, Group2, Loadout2, Macro2, Software, Transfer2, TypeId};

/// Entry `index` of the array at `array` whose entries are `T`.
fn entry_at<T>(array: Address, index: u32) -> Address {
    array.offset(index as usize * size_of::<T>())
}

/// `n` equipment entries at `array`; "slot" when an entry's slot does not fit 32 bits.
pub fn macro2_write(w: &mut Writer, array: Address, n: u32) {
    let counted = count(u64::from(n), w);
    u16(w, counted);
    let mut index = 0;
    while index < n && w.why.is_null() {
        let Some(entry) = read::<Macro2>(entry_at::<Macro2>(array, index), w) else {
            return;
        };
        string(w, entry.macro_name, true);
        string(w, entry.kind, true);
        u32(w, entry.slot as u32);
        u8(w, u32::from(entry.optional));
        string(w, entry.setting.ammo, true);
        string(w, entry.setting.mode, true);
        if entry.slot as u64 > 0xffff_ffff {
            w.why = CText::of(c"slot");
        }
        index += 1;
    }
}

/// `n` group entries at `array`.
pub fn group2_write(w: &mut Writer, array: Address, n: u32) {
    let counted = count(u64::from(n), w);
    u16(w, counted);
    let mut index = 0;
    while index < n && w.why.is_null() {
        let Some(entry) = read::<Group2>(entry_at::<Group2>(array, index), w) else {
            return;
        };
        string(w, entry.macro_name, true);
        string(w, entry.path, true);
        string(w, entry.group, true);
        u32(w, entry.count);
        u8(w, u32::from(entry.optional));
        string(w, entry.setting.ammo, true);
        string(w, entry.setting.mode, true);
        index += 1;
    }
}

/// `n` ammo or unit entries at `array`.
pub fn ammo_write(w: &mut Writer, array: Address, n: u32) {
    let counted = count(u64::from(n), w);
    u16(w, counted);
    let mut index = 0;
    while index < n && w.why.is_null() {
        let Some(entry) = read::<Ammo>(entry_at::<Ammo>(array, index), w) else {
            return;
        };
        string(w, entry.macro_name, true);
        u32(w, entry.amount);
        u8(w, u32::from(entry.optional));
        index += 1;
    }
}

/// The loadout at `p` (a UILoadout2): its nine lists, the thruster, the crew.
pub fn loadout_write(w: &mut Writer, p: Address) {
    let Some(loadout) = read::<Loadout2>(p, w) else {
        return;
    };
    for list in loadout.equipment {
        macro2_write(w, list.at, list.count);
    }
    for list in loadout.groups {
        group2_write(w, list.at, list.count);
    }
    for list in loadout.stock {
        ammo_write(w, list.at, list.count);
    }
    let software = loadout.software;
    let counted = count(u64::from(software.count), w);
    u16(w, counted);
    let mut index = 0;
    while index < software.count && w.why.is_null() {
        if let Some(entry) = read::<Software>(entry_at::<Software>(software.at, index), w) {
            string(w, entry.ware, true);
        }
        index += 1;
    }
    string(w, loadout.thruster.macro_name, true);
    u8(w, u32::from(loadout.thruster.optional));
    let counted = count(u64::from(loadout.crew_count), w);
    u16(w, counted);
    let mut index = 0;
    while index < loadout.crew_count && w.why.is_null() {
        let Some(entry) = read::<CrewData>(entry_at::<CrewData>(loadout.crew, index), w) else {
            return;
        };
        string(w, entry.role, true);
        u32(w, entry.count);
        u8(w, u32::from(entry.optional));
        index += 1;
    }
    u8(w, u32::from(loadout.has_crew_experience));
}

/// `n` crew transfer entries of a build task at `array`.
pub fn transfer2_write(w: &mut Writer, array: Address, n: u32) {
    let counted = count(u64::from(n), w);
    u16(w, counted);
    let mut index = 0;
    while index < n && w.why.is_null() {
        let Some(entry) = read::<Transfer2>(entry_at::<Transfer2>(array, index), w) else {
            return;
        };
        string(w, entry.role, true);
        u64(w, entry.seed);
        u32(w, entry.amount);
        u64(w, entry.price as u64);
        index += 1;
    }
}

/// `n` blacklists or fight rules of a build task at `array`.
pub fn type_ids_write(w: &mut Writer, array: Address, n: u32) {
    let counted = count(u64::from(n), w);
    u16(w, counted);
    let mut index = 0;
    while index < n && w.why.is_null() {
        let Some(entry) = read::<TypeId>(entry_at::<TypeId>(array, index), w) else {
            return;
        };
        u32(w, entry.id as u32);
        string(w, entry.kind, true);
        index += 1;
    }
}
