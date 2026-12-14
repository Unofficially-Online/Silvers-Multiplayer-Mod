//! Arming and stopping (C's vcam_arm, vcam_animated_arm, vcam_stop), on the UI thread under view_lock.
use x4::data::{camera_animated, universe, universe_id_map};
use x4::{Address, CText, image, mem, os, require};

use super::c_api;
use super::pins_check::pins_check;
use super::state::STATE;
use super::types::Shot;

/// gate.view_cameras(1): after view points and view triggers, before the first tick (1 armed, 0 refused).
pub fn module_arm() -> i32 {
    if STATE.armed.get() != 0 {
        return i32::from(c_api::session_active() != 0); /* an identical re-arm after a loading-UI reload */
    }
    if c_api::session_active() == 0 || c_api::issued_tick() != 0 || os::thread_id() != c_api::ui_thread() {
        STATE.why.set(CText::of(c"late_or_thread"));
        return 0;
    }
    if c_api::view_points_ready() == 0 {
        STATE.why.set(CText::of(c"view_points"));
        return 0;
    }
    if !pins_check() {
        STATE.why.set(CText::of(c"pins"));
        return 0;
    }
    STATE.shots.fill(Shot::FREE);
    STATE.shown.set(0);
    STATE.shown_ids.fill(0);
    for count in [
        &STATE.adds,
        &STATE.ends,
        &STATE.dropped,
        &STATE.local,
        &STATE.other,
        &STATE.full,
        &STATE.no_shot,
        &STATE.gone,
        &STATE.chains,
        &STATE.peak,
        &STATE.at_camera,
        &STATE.at_target,
    ] {
        count.set(0);
    }
    STATE.base.set(Address::new(image::base() as usize));
    STATE.find.set(Some(universe_id_map::function::FIND.as_c_fn()));
    mem::own_zero(c_api::view_page(), c_api::PAGE_SHADOW + universe::CAMERAS, cameras_bytes());
    STATE.armed.set(1);
    STATE.why.set(CText::of(c"-"));
    1
}

/// gate.view_cameras_animated(1): after gate.view_cameras(1), before the first tick; its update pinned.
pub fn animated_arm() -> i32 {
    if STATE.animated.get() != 0 {
        return 1;
    }
    if STATE.armed.get() == 0 || c_api::issued_tick() != 0 || os::thread_id() != c_api::ui_thread() {
        STATE.why.set(CText::of(c"animated_late"));
        return 0;
    }
    if !require::pin_ok(&camera_animated::proposed::function::UPDATE) {
        STATE.why.set(CText::of(c"animated_pins"));
        return 0;
    }
    STATE.animated_notes.set(0);
    STATE.animated.set(1);
    1
}

/// The session's end: no stand-in stays in the shadow's list.
pub fn module_stop() {
    if STATE.armed.get() == 0 {
        return;
    }
    let page = c_api::view_page();
    if !page.is_null() {
        mem::own_zero(page, c_api::PAGE_SHADOW + universe::CAMERAS, cameras_bytes());
    }
    STATE.shown.set(0);
    STATE.armed.set(0);
    STATE.animated.set(0);
    STATE.shots.fill(Shot::FREE);
}

/// Bytes of the shadow's camera list with its count (0x2c0..0x3c8).
fn cameras_bytes() -> usize {
    universe::proposed::CAMERAS_WITH_COUNT_SIZE as usize
}
