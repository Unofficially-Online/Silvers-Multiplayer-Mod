//! Who changed a leased gun: the class of its new controller, and whether the change is the simulation's (the
//! same on every client: taken back or let go) or may be this client's alone (the session fails closed).
use x4::data::{
    basic_shoot_controller, large_target_shoot_controller, mindless_shoot_controller,
    multiple_shoot_controller, player_bomb_launcher_shoot_controller, player_shoot_controller,
};
use x4::facts::Global;
use x4::{Address, CText};

use super::c_api;
use super::lease_apply::{controller_of, firing, is_mindless};
use super::state::STATE;
use super::types::Gun;

/// The controller classes by vtable, with the names the status rows print.
const CLASSES: [(Global, CText); 6] = [
    (mindless_shoot_controller::global::VTABLE, CText::of(c"mindless")),
    (player_shoot_controller::global::VTABLE, CText::of(c"player")),
    (player_bomb_launcher_shoot_controller::global::VTABLE, CText::of(c"player_bomb")),
    (basic_shoot_controller::global::VTABLE, CText::of(c"basic")),
    (large_target_shoot_controller::global::VTABLE, CText::of(c"large_target")),
    (multiple_shoot_controller::global::VTABLE, CText::of(c"multiple")),
];

/// A controller's class name: "none", "unreadable", one of the classes, or "other" (pfire_class).
pub fn class(controller: Address) -> CText {
    if controller.is_null() {
        return CText::of(c"none");
    }
    let Some(vtable) = controller.read::<Address>() else { return CText::of(c"unreadable") };
    CLASSES
        .iter()
        .find(|(global, _)| vtable == x4::image::address(global.rva))
        .map_or(CText::of(c"other"), |(_, name)| *name)
}

/// What a replaced controller means.
#[derive(Clone, Copy, PartialEq, Eq)]
pub enum Outcome {
    /// It may exist on this client only, or the take-back failed: the session stops (C's 0).
    Failed,
    /// The gun is ours again (C's 1).
    Taken,
    /// The gun is let go, or waits while it fires (C's 2).
    Kept,
}

impl Outcome {
    /// C's answer: 0, 1 or 2.
    pub fn code(self) -> i32 {
        match self {
            Outcome::Failed => 0,
            Outcome::Taken => 1,
            Outcome::Kept => 2,
        }
    }
}

/// Fails the step at `stage`.
fn fail(stage: &'static core::ffi::CStr) -> Outcome {
    STATE.stage.set(CText::of(stage));
    Outcome::Failed
}

/// A leased gun's controller is no longer ours: Failed when the change may be this client's alone (`slot_record`
/// is the local player's slot, or a player or unreadable class); else taken back (or Kept: firing, or no `take`).
pub fn replaced(
    slot_record: Address,
    gun: &Gun,
    slot: u32,
    index: u32,
    controller: Address,
    take: bool,
) -> Outcome {
    let kind = class(controller);
    let stock = c_api::stock_slot(slot);
    let local = kind.is(c"unreadable")
        || (!stock && (c_api::slot_player(slot_record) || kind.is(c"player") || kind.is(c"player_bomb")));
    if local || gun.foreign.get() == 0 {
        STATE.last.tick.set(c_api::issued());
        STATE.last.slot.set(slot);
        STATE.last.gun.set(index);
        STATE.last.class.set(kind);
        STATE.last.local.set(i32::from(local));
    }
    if local {
        return fail(c"controller_replaced");
    }
    if gun.foreign.get() == 0 {
        gun.foreign.set(1);
        STATE.counts.replaced_by_sim.bump();
    }
    if !take {
        return Outcome::Kept;
    }
    let Some(shooting) = firing(gun.object.get()) else { return fail(c"retake") };
    if shooting != 0 {
        STATE.counts.retake_waits.bump(); // not taken mid-shot, as at the lease
        return Outcome::Kept;
    }
    let mut controller = controller;
    if !controller.is_null() && !is_mindless(controller) {
        c_api::stop_shooting(gun.object.get()); // deletes the simulation's controller
        match controller_of(gun.object.get()) {
            Some(now) if now.is_null() => controller = now,
            _ => return fail(c"retake"),
        }
    }
    if controller.is_null() {
        c_api::start_shooting(gun.object.get());
        STATE.counts.installs.bump();
        match controller_of(gun.object.get()) {
            Some(now) => controller = now,
            None => return fail(c"retake"),
        }
    }
    if !is_mindless(controller) {
        return fail(c"retake");
    }
    let Some(flag) = controller.offset(mindless_shoot_controller::TRIGGER).read::<u8>() else {
        return fail(c"retake");
    };
    gun.controller.set(controller);
    gun.flag.set(flag);
    gun.foreign.set(0);
    STATE.counts.retaken.bump();
    Outcome::Taken
}
