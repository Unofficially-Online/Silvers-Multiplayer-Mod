//! Which list an allocation takes: the presentation scope, a view call, the site table (ui over view), guidance
//! local, a UI element's attention change, a joiner's physics bodies; and which list a slot belongs to.
use x4::c::Opaque;
use x4::data::{component, destructible, ui_element};
use x4::{Address, Ordering};

use super::c_api;
use super::state::STATE;
use super::types::{
    AssignFn, BLOCK_SHIFT, BODY_PENDING, JOIN_BLOCK, LOCAL_UI_BLOCK, LOCAL_VIEW_BLOCK, LocalList,
    ROUTE_SHARED, ROUTE_UI, ROUTE_VIEW, SLOT_MASK, STACK,
};
use crate::presentation::ui::replay::ui_replay::ui_scope::{self, Fence};

/// SetAttention's return from its handler call: the frame whose rsi is the component.
const SETATT_HANDLER_RETURN: u32 = component::proposed::SET_ATTENTION_HANDLER_RETURN;
/// The physics bodies' maker's first CreateBody return.
const BODY_RETURN_FIRST: u32 = destructible::proposed::CREATE_BODIES_FIRST_RETURN;
/// Its second.
const BODY_RETURN_SECOND: u32 = destructible::proposed::CREATE_BODIES_SECOND_RETURN;

/// Open or close a call this client makes alone for its own view, on this thread (C's rid_scope).
pub fn scope(open: bool) {
    STATE.scope_thread.store(if open { x4::os::thread_id() } else { 0 }, Ordering::SeqCst);
}

/// The block of a 1-based slot.
fn block_of(slot: u32) -> u32 {
    (slot - 1) >> BLOCK_SHIFT
}

/// The local list a slot belongs to: the joiner's load list, the ui or the view list; None for a shared slot
/// (C's rid_local_of).
pub fn local_of(slot: u32) -> Option<&'static LocalList> {
    if slot == 0 {
        return None;
    }
    let block = block_of(slot);
    if c_api::join_ids_built() != 0 && block == JOIN_BLOCK {
        return Some(c_api::join_list());
    }
    if STATE.local_built.get() == 0 {
        return None;
    }
    if block == LOCAL_UI_BLOCK {
        Some(&STATE.local[ROUTE_UI as usize])
    } else if block == LOCAL_VIEW_BLOCK {
        Some(&STATE.local[ROUTE_VIEW as usize])
    } else {
        None
    }
}

/// native_gate_runtime_ids_ui_elements: an allocation under SetAttention's handler whose object is a UI element
/// (or owns a local ID) takes that object's list (C's rid_ui_element_route); 0 for none.
pub fn ui_element_route(frames: &[u32]) -> u32 {
    if STATE.ui_elements_on.get() == 0 {
        return 0;
    }
    if !frames.contains(&SETATT_HANDLER_RETURN) {
        return 0;
    }
    let finder = STATE.setatt_object.get().expect("rid_setatt_object");
    let object = Address::new(finder().value());
    let vtable = if object.is_null() { None } else { object.read::<usize>() };
    let Some(vtable) = vtable else {
        STATE.ui_element_misses.fetch_add(1, Ordering::SeqCst);
        return 0;
    };
    // The same for any object whose own ID is a local one: the owner's list is the route.
    let mut route =
        if vtable == x4::image::address(ui_element::global::VTABLE.rva).value() { ROUTE_UI } else { 0 };
    if route == 0 {
        let id = object.offset(component::RUNTIME_ID.offset).read::<u64>();
        if let Some(id) = id.filter(|&id| id as u32 & SLOT_MASK != 0) {
            let block = block_of(id as u32 & SLOT_MASK);
            route = if block == LOCAL_UI_BLOCK {
                ROUTE_UI
            } else if block == LOCAL_VIEW_BLOCK {
                ROUTE_VIEW
            } else {
                0
            };
        }
    }
    if route != 0 {
        STATE.ui_element_allocs.fetch_add(1, Ordering::SeqCst);
    }
    route
}

/// Name `object` a joiner's object whose bodies take the view list (C's rid_body_add); false when full.
pub fn body_add(object: Opaque) -> bool {
    let pending = &STATE.body_pending;
    for k in 0..BODY_PENDING {
        if pending.at(k) == object {
            return true;
        }
    }
    for k in 0..BODY_PENDING {
        if pending.at(k).is_null() {
            STATE.body_mask[k].swap(0, Ordering::SeqCst);
            pending.set_at(k, object);
            STATE.body_pending_n.fetch_add(1, Ordering::SeqCst);
            return true;
        }
    }
    false
}

/// Forget every pending body owner (C's rid_body_clear).
pub fn body_clear() {
    for k in 0..BODY_PENDING {
        STATE.body_pending.set_at(k, Opaque::NULL);
        STATE.body_mask[k].swap(0, Ordering::SeqCst);
    }
    STATE.body_pending_n.swap(0, Ordering::SeqCst);
}

/// native_gate_join_body_make: a body made under one of the maker's returns for a pending object takes the view
/// list, each of its two bodies once (C's rid_body_route); 0 for none.
pub fn body_route(frames: &[u32]) -> u32 {
    if STATE.body_pending_n.load(Ordering::SeqCst) == 0 {
        return 0;
    }
    for &frame in frames {
        if frame != BODY_RETURN_FIRST && frame != BODY_RETURN_SECOND {
            continue;
        }
        let owner = STATE.body_owner.get().expect("rid_body_owner")(frame);
        let bit = if frame == BODY_RETURN_FIRST { 1 } else { 2 };
        if owner.is_null() {
            STATE.body_misses.fetch_add(1, Ordering::SeqCst);
            return 0;
        }
        for k in 0..BODY_PENDING {
            if STATE.body_pending.at(k) != owner {
                continue;
            }
            let before = STATE.body_mask[k].fetch_or(bit, Ordering::SeqCst);
            if before & bit != 0 {
                return 0; // that record once: a body made again later is the session's too
            }
            if (before | bit) == 3 {
                STATE.body_pending.set_at(k, Opaque::NULL);
                STATE.body_pending_n.fetch_sub(1, Ordering::SeqCst);
            }
            STATE.body_routed.fetch_add(1, Ordering::SeqCst);
            return ROUTE_VIEW;
        }
        return 0;
    }
    0
}

/// The site table's route of a stack: UI over any other, else the last other found (C's rid_site_route).
pub fn site_route(frames: &[u32], probe: bool) -> u32 {
    // Only the Move body is replaced. UI constructors and all other sites still count inside the probe.
    ui_scope::decide(
        Fence::Ids,
        || scan_sites(frames, probe),
        |inside| {
            if inside && !probe {
                ui_scope::local_ids();
                ROUTE_UI
            } else {
                scan_sites(frames, true)
            }
        },
    )
}

/// Original site lookup. A probe excludes the UI Move body, never the other UI or view callers.
fn scan_sites(frames: &[u32], probe: bool) -> u32 {
    let sites = STATE.sites.load();
    let mut route = ROUTE_SHARED;
    for &frame in frames {
        for site in &sites {
            if frame < site.lo || frame > site.hi || (site.ui_move != 0 && probe) {
                continue;
            }
            if u32::from(site.route) == ROUTE_UI {
                return ROUTE_UI;
            }
            route = u32::from(site.route);
        }
    }
    route
}

/// native_gate_unwind_compare: the site table's route on RtlCaptureStackBackTrace's walk beside the gate's
/// (C's rid_compare_route).
pub fn compare_route(frames: &[u32]) {
    let mut old = [0u32; STACK];
    let m = x4::stack::unwind_rvas(0, &mut old);
    let probe = STATE.probe_frame.load(Ordering::SeqCst) != 0;
    c_api::compare_note(i32::from(frames.len() > m), scan_sites(&old[..m], probe), scan_sites(frames, probe));
}

/// The list an allocation with these X4 return addresses takes (C's rid_route_of).
pub fn route_of(frames: &[u32]) -> u32 {
    if STATE.local_on.load(Ordering::SeqCst) == 0 {
        return ROUTE_SHARED;
    }
    // The load: a load effect's view object only.
    if STATE.sealed.get() == 0 {
        return if c_api::rid_load_effect_depth() != 0 && scan_sites(frames, false) == ROUTE_VIEW {
            ROUTE_VIEW
        } else {
            ROUTE_SHARED
        };
    }
    if c_api::pres_open() != 0 && x4::os::thread_id() == c_api::ui_thread() {
        return ROUTE_UI;
    }
    // A presentation id this client dispatched (camera, menus, map): its own, presenting or not.
    if c_api::uirep_dispatch_depth() > 0 && x4::os::thread_id() == c_api::ui_thread() {
        return ROUTE_UI;
    }
    // C reads the volatile twice.
    if STATE.scope_thread.load(Ordering::SeqCst) != 0
        && STATE.scope_thread.load(Ordering::SeqCst) == x4::os::thread_id()
    {
        return ROUTE_UI;
    }
    let probe = STATE.probe_frame.load(Ordering::SeqCst) != 0;
    let route = site_route(frames, probe);
    if route == ROUTE_UI {
        return ROUTE_UI;
    }
    // What the table calls shared but this client's guidance alone asked for (guidance local).
    if route == ROUTE_SHARED && c_api::guidance_route_of(frames) != 0 {
        return ROUTE_UI;
    }
    if route == ROUTE_SHARED {
        let own = ui_element_route(frames);
        if own != 0 {
            return own;
        }
    }
    if route == ROUTE_SHARED {
        let own = body_route(frames);
        if own != 0 {
            return own;
        }
    }
    route
}

/// X4's AssignNewID: the created hook's original through its thunk slot, or the tests' stand-in (C's
/// rid_assign_original).
pub fn assign_original() -> AssignFn {
    if let Some(native) = STATE.assign_native.get() {
        return native;
    }
    c_api::CREATED_SLOT.original::<AssignFn>().expect("the created hook's thunk slot")
}
