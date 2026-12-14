//! Arming, on the UI thread before the first tick: the pins, the UI's map read, both call sites made ours.
use x4::data::{component, universe};
use x4::hook::Code;
use x4::{Address, Ordering, image, os};

use super::c_api::{self, STUB_ADD, STUB_DROP};
use super::holds_count::count_cleared;
use super::holds_filter::{keep_add, keep_drop};
use super::maps_read::read_map;
use super::state::STATE;
use super::types::KeepFn;

/// True with both sites ours and the wrapper on; false when the pins, the thread or the page refuse (uih_arm).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        STATE.on.swap(1, Ordering::SeqCst);
        return true;
    }
    if c_api::issued() != 0 || os::thread_id() != c_api::ui_thread() || c_api::image_base().is_null() {
        return false;
    }
    if c_api::pins_hold() == 0 {
        return false;
    }
    if c_api::slots_page_ready() == 0 {
        return false;
    }
    STATE.native_keep.set(Some(component::proposed::function::HOLD_TEMPORARY.as_c_fn::<KeepFn>()));
    count_cleared();
    STATE.native_count.set(0);
    for counter in [&STATE.passed_drops, &STATE.passed_adds, &STATE.drops, &STATE.adds] {
        counter.store(0, Ordering::Relaxed);
    }
    let global = image::address_in(c_api::image_base(), universe::global::INSTANCE.rva);
    if let Some(found) = global.read::<Address>()
        && !found.is_null()
    {
        let map = found.offset(universe::proposed::UI_HELD_COMPONENTS);
        // The header's word the walk starts from (the root).
        if let Some(root) = map.offset(x4::data::x4_tree_node::LEFT).read::<Address>() {
            read_map(root, map, 0);
        }
    }
    let add = &universe::proposed::site::UI_HOLD_ADD_KEEP_CALL_SITE;
    let drop = &universe::proposed::site::UI_HOLD_DROP_KEEP_CALL_SITE;
    if !c_api::site_install(add.rva, add.target, STUB_ADD, Code::of::<KeepFn>(keep_add), 0) {
        return false;
    }
    if !c_api::site_install(drop.rva, drop.target, STUB_DROP, Code::of::<KeepFn>(keep_drop), 1) {
        let _ = c_api::site_uninstall(add.rva, add.target, 0);
        return false;
    }
    STATE.installed.set(1);
    STATE.on.swap(1, Ordering::SeqCst);
    true
}
