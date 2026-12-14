//! The local lists in X4's map: a list swapped in for the shared one around X4's own AssignNewID or Remove, and a
//! fresh block linked as EnsureFreeSlots would link it. Every function here runs under X4's map lock.
use x4::c::Opaque;
use x4::data::id_registry;
use x4::{Address, CText, Ordering};

use super::map_read;
use super::routes_resolve;
use super::state::STATE;
use super::types::{AssignFn, BLOCK_COUNT, Fields, LOCAL_MIN, LocalList, ROUTE_UI, ROUTE_VIEW, SLOT_MASK};

/// The free count a local list shows X4 above its own (EnsureFreeSlots appends a block below this).
const FREE_MIN: u32 = id_registry::proposed::FREE_THRESHOLD;

/// Put `list` in the map's head, tail and free; the shared ones are returned (C's rid_local_in).
pub fn list_in(map: Address, list: &LocalList) -> Fields {
    let shared = Fields {
        head: map_read::field(map, id_registry::proposed::HEAD),
        tail: map_read::field(map, id_registry::proposed::TAIL),
        free: map_read::field(map, id_registry::proposed::FREE),
    };
    map_read::set_field(map, id_registry::proposed::HEAD, list.head.get());
    map_read::set_field(map, id_registry::proposed::TAIL, list.tail.get());
    map_read::set_field(map, id_registry::proposed::FREE, list.free.get().wrapping_add(FREE_MIN));
    shared
}

/// Take `list` back out of the map and put the shared fields back (C's rid_local_out).
pub fn list_out(map: Address, list: &LocalList, shared: &Fields) {
    list.head.set(map_read::field(map, id_registry::proposed::HEAD));
    list.tail.set(map_read::field(map, id_registry::proposed::TAIL));
    list.free.set(map_read::field(map, id_registry::proposed::FREE).wrapping_sub(FREE_MIN));
    map_read::set_field(map, id_registry::proposed::HEAD, shared.head);
    map_read::set_field(map, id_registry::proposed::TAIL, shared.tail);
    map_read::set_field(map, id_registry::proposed::FREE, shared.free);
}

/// Block `block` of the map at `base`, every slot free, linked in slot order; `list` covers it (C's
/// rid_local_link).
pub fn link(map: Address, list: &LocalList, block: u32, base: Address) {
    map.offset(id_registry::proposed::BANKS + block as usize * 8).store_plain::<Address>(base);
    let first = block * id_registry::proposed::UNIVERSE_ID_BLOCK_SLOTS + 1;

    let slots = id_registry::proposed::UNIVERSE_ID_BLOCK_SLOTS;
    let last = if block == BLOCK_COUNT - 1 { SLOT_MASK } else { block * slots + slots };
    for slot in first..=last {
        let prev = if slot == first { 0 } else { u64::from(slot - 1) };
        let next = if slot < last { slot + 1 } else { 0 };
        map_read::slot(map, slot)
            .expect("a slot of the block just linked")
            .store_plain::<u64>(prev | (u64::from(next) << 32));
    }
    list.allocs.set(0);
    list.frees.set(0);
    list.head.set(0);
    list.tail.set(0);
    list.free.set(0);
    list.head.set(first);
    list.tail.set(last);
    list.free.set(last - first + 1);
}

/// AssignNewID on `list`, the shared fields untouched afterwards (C's rid_local_assign). A list near its end
/// allocates from the shared one, and the gate stops at the boundary.
pub fn assign(list: &LocalList, object: Opaque) -> u64 {
    let original = routes_resolve::assign_original();
    let map = map_read::map();
    if map.is_null() {
        return original(object);
    }
    super::ui_locks::plain(map_read::lock(map), || {
        if list.free.get() < LOCAL_MIN {
            fail(c"local_exhausted");
            original(object)
        } else {
            let before = map.offset(id_registry::proposed::INSERTS).load_plain::<u64>();
            let shared = list_in(map, list);
            let result = original(object);
            list_out(map, list, &shared);
            let after = map.offset(id_registry::proposed::INSERTS).load_plain::<u64>();
            list.allocs.set(list.allocs.get().wrapping_add(after.wrapping_sub(before)));
            result
        }
    })
}

/// AssignNewID on the ui list (C's rid_assign_ui).
pub extern "C" fn assign_ui(object: Opaque) -> u64 {
    assign(&STATE.local[ROUTE_UI as usize], object)
}

/// AssignNewID on the view list (C's rid_assign_view).
pub extern "C" fn assign_view(object: Opaque) -> u64 {
    assign(&STATE.local[ROUTE_VIEW as usize], object)
}

/// The ui list's assign as C's created_assign_fn.
pub const ASSIGN_UI: AssignFn = assign_ui;
/// The view list's assign as C's created_assign_fn.
pub const ASSIGN_VIEW: AssignFn = assign_view;

/// Note a failure: the stage names it, the boundary stops the gate (C's rid_fail); always false.
pub fn fail(why: &'static core::ffi::CStr) -> bool {
    STATE.stage.set(CText::of(why));
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// A failure named by a C text (guidance local's stage).
pub fn fail_c(why: CText) -> bool {
    STATE.stage.set(why);
    STATE.failures.fetch_add(1, Ordering::SeqCst);
    false
}

/// The slot of a runtime ID.
pub fn slot_of(id: u64) -> u32 {
    id as u32 & SLOT_MASK
}
