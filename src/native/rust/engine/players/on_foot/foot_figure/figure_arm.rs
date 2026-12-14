//! Arming and restore: the body left out of this client's draw and the figure out of its picks, both or neither.
use core::ffi::CStr;

use x4::data::{body_class, npc};
use x4::{CText, Ordering};

use super::c_api::{self, BodyFn, DrawFn};
use super::figure_find::own_component;
use super::picks_install::picks_install;
use super::picks_restore::picks_restore;
use super::state::STATE;

/// Records why the arming was refused and where; always false (ffig_refuse).
pub fn refuse(why: &'static CStr, rva: u32) -> bool {
    STATE.why.set(CText::of(why));
    STATE.why_rva.set(rva);
    false
}

/// gate.foot_figure_own(id): both hooks for the own figure, or neither with the reason in the status (ffig_own).
pub fn own(id: u64) -> bool {
    if !STATE.installed.is_set() {
        if !c_api::pin_holds(&npc::proposed::function::DRAW) {
            return refuse(c"draw_pin", npc::proposed::function::DRAW.rva);
        }
        if c_api::pnat_base().is_null()
            || (c_api::slots_page().is_null() && c_api::slots_page_alloc().is_null())
        {
            return refuse(c"slot_page", 0);
        }
        STATE.native.set(Some(npc::proposed::function::DRAW.as_c_fn::<DrawFn>()));
        STATE.body_native.set(Some(body_class::function::QUEUE_RENDER_OBJECTS.as_c_fn::<BodyFn>()));
        if c_api::body_site_install() == 0 {
            return refuse(c"body_site", npc::site::DRAW_QUEUE_BODY_CALL.rva);
        }
        if c_api::draw_slot_take() == 0 {
            c_api::body_site_uninstall();
            return refuse(c"draw_slot", npc::global::VTABLE.rva);
        }
        STATE.installed.set(true);
    }
    STATE.own_id.swap(id as i64, Ordering::SeqCst);
    if !picks_install() {
        // the crosshair refused, so the whole arming is (the body drawn again)
        STATE.own_id.swap(0, Ordering::SeqCst);
        body_restore();
        return false;
    }
    STATE.pick_cell.set(own_component());
    STATE.why.set(CText::of(c"-"));
    STATE.why_rva.set(0);
    true
}

/// The draw slot and the body call back as X4 had them; true when off (ffig_body_uninstall).
pub fn body_restore() -> bool {
    if STATE.installed.is_set() && c_api::draw_slot_give() != 0 && c_api::body_site_uninstall() != 0 {
        STATE.installed.set(false);
    }
    !STATE.installed.is_set()
}

/// At the stop: no own figure, the picks and the body back (ffig_restore).
pub fn restore() {
    STATE.own_id.swap(0, Ordering::SeqCst);
    picks_restore();
    body_restore();
}
