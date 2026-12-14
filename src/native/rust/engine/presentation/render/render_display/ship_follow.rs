//! Follow the local predicted ship when the display pass left its camera alone.
use x4::CText;

use super::attachments_follow::{self as attachments, Bank, Plan};
use super::c_api::Attachment;
use super::{c_api as c, pose_compute as pose, x4_needs as x};

/// The root and the entries above the predicted ship move with it.
pub fn written(i: u32) -> bool {
    i == 0 || i > c::follow_first.get()
}

/// Read the player's bank afresh for each predicted draw.
fn player() -> Option<Bank> {
    if c::base().is_null() {
        return None;
    }
    let bank = attachments::published()?;
    Bank::read(c::player_table(bank)?, bank)
}

/// Reject nested calls only after a possible handoff to the display layer.
fn ready(displayed: bool) -> bool {
    if c::predictor_open() == 0 {
        return false;
    }
    if displayed && c::cam_open_count.get() != 0 {
        c::follow_display();
        return false;
    }
    if c::follow_open.get() != 0 {
        c::follow_failure();
        c::prediction_stage(CText::of(c"follow_nested"));
        return false;
    }
    true
}

/// Position the camera relative to the first ship with an active prediction.
pub fn enter(displayed: bool) -> bool {
    if !ready(displayed) {
        return false;
    }
    let Some(bank) = player() else {
        c::follow_bad_table();
        return false;
    };
    let Some(link) = bank.predicted() else {
        c::follow_outside();
        return false;
    };
    if !bank.parent_matches(link.first) || !pose::finite(&link.shown) {
        c::follow_bad_parent();
        return false;
    }
    let transforms = bank.transforms(&link);
    if !bank.finite() {
        c::follow_bad_table();
        return false;
    }
    let Some((next, delta)) = transforms.motion() else {
        c::follow_bad_parent();
        return false;
    };
    let render = c::frame_open() != 0;
    if !render && c::word(bank.table.camera.offset(x::BLOCKS)).is_some_and(|v| v != 0) {
        c::follow_cached();
    }
    c::follow_first.set(link.first as u32);
    c::follow_count.set(bank.table.count as u32);
    let Some(plan) = Plan::new(&bank, link.first, next, delta) else {
        c::follow_bad_parent();
        return false;
    };
    bank.install(Attachment::Player, &plan, render);
    c::follow_entries.set(bank.table.entries);
    c::follow_camera.set(bank.table.camera);
    c::follow_open.set(1);
    c::follow_written();
    true
}

/// Restore the player camera before the rest of the display leaves.
pub fn leave(entered: bool) {
    if !entered || c::follow_open.get() == 0 {
        return;
    }
    if attachments::restore(Attachment::Player) {
        c::follow_restored();
        if c::follow_eye_open.get() != 0 {
            Attachment::Player.restore_eye();
            c::follow_eye();
        }
    } else {
        c::follow_replaced();
    }
    c::follow_open.set(0);
    c::follow_eye_open.set(0);
    c::follow_count.set(0);
}
