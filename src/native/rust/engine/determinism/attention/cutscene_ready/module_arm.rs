//! Arming, once before the first tick on the UI thread with serial pathing installed: pins, X4's functions, the
//! site swapped to our jump (C's cr_arm, cr_use_image).
use x4::{CText, image, os};

use super::c_api::{self, Functions};
use super::state::STATE;
use super::types::*;
use super::{pins_verify, site_read};

/// X4's functions and the image as the module's base (C's cr_use_image).
fn image_use() {
    STATE.base.set(x4::Address::new(image::base() as usize));
    STATE.functions.set(Functions::from_image());
}

/// Record why arming stopped; always false.
fn stage_fail(why: CText) -> bool {
    STATE.stage.set(why);
    false
}

/// Arm the module (C's cr_arm): true when armed now or already (and the session is active).
pub fn module_arm() -> bool {
    if STATE.armed.is_set() {
        return c_api::session_active() != 0;
    }
    if c_api::session_active() == 0 || c_api::issued_tick() != 0 || os::thread_id() != c_api::ui_thread() {
        return false;
    }
    if c_api::path_installed() == 0 {
        return stage_fail(CText::of(c"serial_pathing"));
    }
    if !pins_verify::pins_verify() {
        return stage_fail(CText::of(c"pins"));
    }
    image_use();
    if site_read::site_read() != ORIGINAL {
        return stage_fail(CText::of(c"site"));
    }
    if c_api::site_swap(ORIGINAL, PATCHED) == 0 {
        return stage_fail(CText::of(c"cas"));
    }
    STATE.table.fill(Seen::FREE);
    STATE.patched.set(true);
    STATE.restored.set(false);
    STATE.armed.set(true);
    STATE.stage.set(CText::of(c"armed"));
    true
}
