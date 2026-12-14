//! Inventory and built-in wares for the probe's suit request. X4 may replace the map's inline storage.
use core::ffi::c_char;

use x4::c::{cstr_bounded, refer, slice_mut};
use x4::data::{component, r#macro, macro_holder, macro_properties, player, std_string, ware};
use x4::guard::{Filter, catch};
use x4::{Address, CText, Row};

use super::c_api::{self, SuitList};
use super::types::{PLAYER_SLOTS, SUIT_ID, SUIT_WARES};
use super::x4_needs::map_alignment;

/// The eject's stack map, checked against psuit_map.
#[repr(C)]
pub struct SuitMap {
    /// Two entries or a pointer to the grown array.
    pub storage: [u8; 32],
    /// Two while inline.
    pub capacity: u64,
    /// Entries in use.
    pub count: u64,
}

impl SuitMap {
    /// The empty inline map.
    pub fn open() -> Self {
        Self { storage: [0; 32], capacity: 2, count: 0 }
    }

    /// The pointer in the first word after X4 grows the map.
    fn heap(&self) -> Address {
        Address::new(usize::from_ne_bytes(self.storage[..8].try_into().expect("ware storage")))
    }

    /// Release only grown storage, in X4's allocation units. A fault skips the remainder of the guard.
    pub fn close(&mut self) {
        if self.capacity != 2 {
            let memory = self.heap();
            if !memory.is_null() && c_api::can_release() != 0 {
                let mask = map_alignment() - 1;
                let bytes = (self.capacity as usize).wrapping_mul(16).wrapping_add(mask) & !mask;
                c_api::release_map(memory, bytes, map_alignment() as u32);
            }
        }
        *self = Self::open();
    }
}

/// The tests also fill inline entries through this address.
pub fn entries(map: *const SuitMap) -> *const u8 {
    let record = refer(map).expect("suit map");
    if record.capacity == 2 { map.cast() } else { record.heap().as_c() }
}

/// Read the two ends separately, even for an empty vector.
pub fn bounds(vector: Address) -> Option<(Address, Address)> {
    let first = vector.read::<Address>()?;
    let last = vector.offset(8).read::<Address>()?;
    (!first.is_null() && last >= first).then_some((first, last))
}

/// Read exactly the string's bytes, including the invalid characters on a rejected identifier.
fn identifier(at: Address, out: *mut u8) -> bool {
    if at.is_null() {
        return false;
    }
    let Some(size) = at.offset(std_string::SIZE).read::<usize>() else {
        return false;
    };
    let Some(capacity) = at.offset(std_string::CAPACITY).read::<usize>() else {
        return false;
    };
    if size == 0 || size >= SUIT_ID || capacity < size {
        return false;
    }
    let inline = capacity < std_string::proposed::INLINE_CAPACITY_10 as usize;
    let data = if inline { at } else { at.read().unwrap_or(Address::NULL) };
    let bytes = slice_mut(out, SUIT_ID);
    if data.is_null() || !data.read_into(&mut bytes[..size]) {
        return false;
    }
    bytes[size] = 0;
    bytes[..size].iter().all(|c| c.is_ascii_alphanumeric() || *c == b'_')
}

/// Merge by ware identity before applying the limit on distinct identifiers.
fn add(list: *mut SuitList, item: Address, count: u32) {
    if item.is_null() || count == 0 {
        return;
    }
    let n = c_api::list_count(list);
    if let Some(i) = (0..n).find(|&i| c_api::ware_at(list, i) == item) {
        c_api::ware_more(list, i, count);
    } else if n as usize >= SUIT_WARES {
        c_api::list_error(list, CText::of(c"too_many"));
    } else if !identifier(item.offset(ware::ID), c_api::ware_id_out(list, n)) {
        c_api::list_error(list, CText::of(c"ware_id"));
    } else {
        c_api::ware_append(list, n, item, count);
    }
}

/// Decode a ware and count using the address of the entry X4 filled.
fn decode(entry: Address) -> Option<(Address, u32)> {
    let key = entry.read::<usize>()?;
    let value = entry.offset(8).read::<u32>()?;
    Some((Address::new(key ^ entry.value()), (key as u32 & 0x7fff_ffff) ^ value))
}

/// Append inventory wares in map order, keeping the partial list on a failed read.
pub fn take(list: *mut SuitList, map: *const SuitMap) {
    let mut entry = Address::new(entries(map) as usize);
    let count = refer(map).expect("suit map").count;
    if count > 4 * SUIT_WARES as u64 || (count != 0 && entry.is_null()) {
        c_api::list_error(list, CText::of(c"map"));
        return;
    }
    for _ in 0..count {
        let Some((item, n)) = decode(entry) else {
            c_api::list_error(list, CText::of(c"map"));
            return;
        };
        add(list, item, n);
        entry = entry.offset(16);
    }
}

/// The suit macro contributes one ware per built-in connection, including X4's empty connection.
fn built_ins(list: *mut SuitList, suit: Address) {
    let range = c_api::built_in(suit);
    if range.is_null() {
        return;
    }
    let Some((mut at, end)) = bounds(range) else {
        return;
    };
    if (end.value() - at.value()) / 8 > 64 {
        return;
    }
    while at < end && c_api::list_why(list).is(c"-") {
        let Some(mut item) = at.read::<Address>() else {
            break;
        };
        at = at.offset(8);
        if item.is_null() {
            let Some(holder) = c_api::empty_holder().read::<Address>().filter(|p| !p.is_null()) else {
                continue;
            };
            item = holder.offset(macro_holder::proposed::EMPTY_CONNECTION_MACRO);
        }
        let data = c_api::properties(item);
        if data.is_null() {
            continue;
        }
        if let Some(ware) = data.offset(macro_properties::proposed::WARE).read() {
            add(list, ware, 1);
        }
    }
}

/// The guarded part of the probe's request, including the release before the built-in walk.
fn gather(player: Address, list: *mut SuitList, map: &mut SuitMap) -> bool {
    let character = player.offset(component::MACRO).read::<Address>().filter(|p| !p.is_null());
    let suit = character.map(|item| c_api::suit_macro(c_api::character(item)));
    let Some(suit) = suit.filter(|p| !p.is_null()) else {
        c_api::list_error(list, CText::of(c"no_suit_macro"));
        return false;
    };
    if !identifier(suit.offset(r#macro::NAME), c_api::list_macro(list)) {
        c_api::list_error(list, CText::of(c"suit_macro_name"));
        return false;
    }
    if let Some(inv) = player.offset(player::INVENTORY).read::<Address>().filter(|p| !p.is_null()) {
        c_api::fill(inv, map, c_api::equipment_filter());
    }
    take(list, map);
    map.close();
    built_ins(list, suit);
    c_api::list_why(list).is(c"-")
}

/// Slots above one have their own inventory when a player exists.
pub fn owner(k: u32) -> Address {
    if (2..=PLAYER_SLOTS).contains(&k) { c_api::slot_player(k) } else { Address::NULL }
}

/// Compare the identifiers of two adjacent wares without moving the backing records.
fn misplaced(list: *const SuitList, j: u32) -> bool {
    let id = |i| cstr_bounded(c_api::ware_id(list, i), SUIT_ID).expect("ware id");
    id(j - 1) > id(j)
}

/// Return a sorted list only after the whole guarded request succeeds.
pub fn collect(k: u32, list: *mut SuitList) -> bool {
    let player = owner(k);
    c_api::list_init(list);
    let mut map = SuitMap::open();
    if player.is_null() {
        c_api::list_error(list, CText::of(c"no_player"));
        return false;
    }
    if c_api::can_fill() == 0 {
        c_api::list_error(list, CText::of(c"off"));
        return false;
    }
    match catch(Filter::AccessViolation, || gather(player, list, &mut map)) {
        Ok(true) => {}
        Ok(false) => return false,
        Err(_) => {
            c_api::list_error(list, CText::of(c"fault"));
            c_api::suit_fault();
            return false;
        }
    }
    for i in 1..c_api::list_count(list) {
        let mut j = i;
        while j > 0 && misplaced(list, j) {
            c_api::ware_swap(list, j);
            j -= 1;
        }
    }
    c_api::list_ready();
    true
}

/// Write the probe's comma-separated list. A truncated list has an empty first byte.
pub fn text(list: *const SuitList, out: *mut c_char, capacity: usize) -> usize {
    if capacity == 0 {
        return 0;
    }
    let mut row = Row::begin_c(out, capacity);
    row.finish();
    for i in 0..c_api::list_count(list) {
        if i > 0 {
            row.append_text(",");
        }
        row.append_chars(cstr_bounded(c_api::ware_id(list, i), SUIT_ID).expect("ware id"));
        row.append_text(":").append_uint(c_api::ware_count(list, i));
        if !row.fits() {
            Row::begin_c(out, capacity).finish();
            return 0;
        }
    }
    row.len()
}
