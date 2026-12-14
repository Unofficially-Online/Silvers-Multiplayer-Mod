//! The pass's table of cells with content (C's rc_fs_hash, rc_fs_slot, rc_fs_table): before each region pass
//! every store's entries with content are entered, a cell owned by the first store in slot order (0 = X4's;
//! an extra store only while its view point holds it); the passes then skip a cell another store owns and
//! claim the cells they fill. Open addressing in one table of FS_CELLS rows, VirtualAlloc'd once and never
//! freed, as C. A full table answers no row: no skip and no claim, so two stores may then fill the same cell,
//! as C. Integers only; the hash mixes no pointer, so every client finds the same rows.
use core::mem::{offset_of, size_of};

use x4::data::{region_entry, region_store, region_store_level};
use x4::{Address, Ordering, mem, os};

use super::super::fill::tree_nodes_find::next;
use super::super::state::STATE;
use super::super::types::{FS_CELLS, STANDINS};
use super::field_stores_find::{holder, store_of};

/// A row of the cells' table (C's rc_fs_cell_t).
#[repr(C)]
#[derive(Clone, Copy, Default)]
pub struct FsCell {
    /// The holder cluster's id (0: a free row).
    pub holder: u64,
    /// The store level's key.
    pub level: u32,
    /// The cell's x (X4's int32, as its bits).
    pub x: u32,
    /// The cell's y.
    pub y: u32,
    /// The cell's z.
    pub z: u32,
    /// The store that owns the cell (-1: none yet).
    pub owner: i32,
}

/// The table's size in bytes.
const TABLE_BYTES: usize = size_of::<FsCell>() * FS_CELLS;

/// The row a cell's search starts at (C's rc_fs_hash): a 64-bit mix of the holder, the level and x, y, z.
fn hash(holder: u64, level: u32, xyz: [i32; 3]) -> u64 {
    let h = holder.wrapping_mul(0x9e37_79b9_7f4a_7c15) ^ (u64::from(level) << 32) ^ u64::from(xyz[0] as u32);
    let h = (h ^ (u64::from(xyz[1] as u32) << 21) ^ (u64::from(xyz[2] as u32) << 42))
        .wrapping_mul(0xff51_afd7_ed55_8ccd);
    h ^ (h >> 29)
}

/// Row `i` of the table at `cells`.
fn row(cells: Address, i: u64) -> Address {
    cells.offset(i as usize * size_of::<FsCell>())
}

/// A row's owner word (the store that owns the cell, i32; -1 none yet).
pub fn owner(c: Address) -> Address {
    c.offset(offset_of!(FsCell, owner))
}

/// The row of the cell at `xyz` (C's rc_fs_slot), or with `add` a free row entered (owner -1); NULL without
/// the table or a holder (xyz unread), for an absent cell without `add`, and when the table is full.
pub fn slot(holder: u64, level: u32, xyz: Address, add: bool) -> Address {
    let cells = Address::new(STATE.fs_cells.get() as usize);
    if cells.is_null() || holder == 0 {
        return Address::NULL;
    }
    let mask = FS_CELLS as u64 - 1;
    let xyz = cell_xyz(xyz);
    let [x, y, z] = xyz.map(|v| v as u32);
    let mut i = hash(holder, level, xyz) & mask;
    for _ in 0..FS_CELLS {
        let c = row(cells, i);
        let held = c.offset(offset_of!(FsCell, holder)).load_plain::<u64>();
        if held == 0 {
            if !add {
                return Address::NULL;
            }
            c.offset(offset_of!(FsCell, holder)).store_plain(holder);
            c.offset(offset_of!(FsCell, level)).store_plain(level);
            c.offset(offset_of!(FsCell, x)).store_plain(x);
            c.offset(offset_of!(FsCell, y)).store_plain(y);
            c.offset(offset_of!(FsCell, z)).store_plain(z);
            owner(c).store_plain(-1i32);
            return c;
        }
        if held == holder
            && c.offset(offset_of!(FsCell, level)).load_plain::<u32>() == level
            && c.offset(offset_of!(FsCell, x)).load_plain::<u32>() == x
            && c.offset(offset_of!(FsCell, y)).load_plain::<u32>() == y
            && c.offset(offset_of!(FsCell, z)).load_plain::<u32>() == z
        {
            return c;
        }
        i = (i + 1) & mask;
    }
    Address::NULL
}

/// A cell's x, y, z (X4's int32 at +0, +4, +8 of an entry).
fn cell_xyz(at: Address) -> [i32; 3] {
    [at.load_plain::<i32>(), at.offset(4).load_plain::<i32>(), at.offset(8).load_plain::<i32>()]
}

/// Before a pass (C's rc_fs_table): the table made once and cleared; every store in slot order with a holder
/// (an extra one only while owned) enters its levels' entries with content, the first store owning a cell.
pub fn table() {
    if STATE.fs_cells.get().is_null()
        && let Some(pages) = os::alloc(TABLE_BYTES)
    {
        STATE.fs_cells.set(pages.as_c().cast());
    }
    let cells = STATE.fs_cells.get();
    if cells.is_null() {
        STATE.fs_failed.fetch_add(1, Ordering::SeqCst);
        return;
    }
    mem::own_zero(cells.cast(), 0, TABLE_BYTES);
    for s in 0..STANDINS {
        let store = store_of(s as u32);
        let holder = holder(store);
        if store.is_null() || holder == 0 || (s != 0 && STATE.fs_owner.at(s).is_null()) {
            continue;
        }
        let mut level = store.offset(region_store::proposed::LEVELS_LEFTMOST).load_plain::<Address>();
        while !level.is_null() && level != store {
            let key = level.offset(region_store_level::proposed::SIZE).load_plain::<u32>();
            let end = level.offset(region_store_level::proposed::ENTRIES_END).load_plain::<Address>();
            let mut e = level.offset(region_store_level::proposed::ENTRIES).load_plain::<Address>();
            while !e.is_null() && e < end {
                if !e.offset(region_entry::proposed::ZONE).load_plain::<Address>().is_null() {
                    let c = slot(holder, key, e, true);
                    if !c.is_null() && owner(c).load_plain::<i32>() < 0 {
                        owner(c).store_plain(s as i32);
                    }
                }
                e = e.offset(region_entry::proposed::SIZE as usize);
            }
            level = next(level);
        }
    }
}
