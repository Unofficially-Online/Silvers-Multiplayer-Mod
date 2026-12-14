//! Is a weapon's ID in the ship's active primary or secondary group (the vector X4's active-group getters
//! (ship::proposed::rva) return)? Every read guarded, each shape check in C's order.
use x4::Address;
use x4::data::ship;

/// The bytes of one entry of a std::vector: its first and its end pointer.
const VECTOR_ENDS: usize = 2;
/// The bytes of one listed UniverseID.
const ID_BYTES: usize = size_of::<u64>();

/// Where a ship keeps one kind of group: its group vector and its active index.
#[derive(Clone, Copy)]
pub struct Groups {
    /// The ship's vector of groups (each a vector of UniverseIDs).
    pub list_offset: usize,
    /// The active group's index (i32; < 0 none).
    pub active_offset: usize,
}

/// `id` is in the ship's active group of this kind (C: hudw_listed).
pub fn listed(ship_object: Address, groups: Groups, id: u64) -> bool {
    let group_bytes = ship::proposed::WEAPON_GROUP_SIZE as usize;
    let mut list = [0usize; VECTOR_ENDS];
    let mut ids = [0usize; VECTOR_ENDS];
    if id == 0 || ship_object.is_null() || !ship_object.offset(groups.list_offset).read_slice(&mut list) {
        return false;
    }
    let Some(active) = ship_object.offset(groups.active_offset).read::<i32>() else {
        return false;
    };
    if active < 0 || list[0] == 0 || list[1] < list[0] {
        return false;
    }
    let span = list[1] - list[0];
    if span % group_bytes != 0 || active as usize >= span / group_bytes {
        return false;
    }
    let group = Address::new(list[0]).offset(active as usize * group_bytes);
    if !group.read_slice(&mut ids) || ids[0] == 0 || ids[1] < ids[0] || (ids[1] - ids[0]) % ID_BYTES != 0 {
        return false;
    }
    let mut at = ids[0];
    while at < ids[1] {
        if Address::new(at).read::<u64>() == Some(id) {
            return true;
        }
        at += ID_BYTES;
    }
    false
}
