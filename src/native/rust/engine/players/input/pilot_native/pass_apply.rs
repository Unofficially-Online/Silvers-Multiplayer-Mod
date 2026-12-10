//! One pass, inside pilot_before_release_using with suppress on (frame thread): the slot modules in a fixed
//! order, then the window's steps: park at take, install at start-2, check every live pass, uninstall at stop+1.
use x4::c::is;
use x4::{Address, CText};

use super::c_api::{self, *};
use super::pieces_install::{install_on, uninstall};
use super::pieces_verify::check;
use super::types::SUPPRESS_LEAD_TICKS;
use super::{fail, on, stock};

/// The slot modules before the window's steps, in C's order; false when one refused (its stage set).
fn slot_modules(tick: u64, controller: Address) -> bool {
    // A failure found outside the pass stops here, on the frame thread, with its own stage and reason.
    if stock() && is(failed()) && !fail_stage().is_null() {
        return fail(fail_stage());
    }
    // A slot's ship died: before the pieces below rely on it.
    if stock() && on(death_armed()) && !on(death_pass(tick, controller)) {
        return fail(death_why());
    }
    // The UI replay: its hooks from the session's first pass.
    if stock() && on(replay_armed()) && !on(replay_pass(tick)) {
        return fail(replay_why());
    }
    // This client's own slot's presentation: from the window start to stop+1, before the release.
    if stock() && on(present_armed()) && !on(present_pass(tick)) {
        return fail(present_why());
    }
    // Slots 2..N's bodies in the tree: off before the release, on after the seats.
    if stock() && on(body_armed()) && !on(body_pass(tick, 0)) {
        return fail(body_why());
    }
    // X4 connecting a slot's player on foot or giving it a camera stops here, before the walking checks.
    if stock() && on(teleport_armed()) && !on(teleport_pass(tick)) {
        return fail(teleport_why());
    }
    // Slots 2..N on foot: the walking update's call site from take on, back at stop+1.
    if stock() && on(foot_slots_armed()) && !on(foot_slots_pass(tick)) {
        return fail(foot_slots_why());
    }
    if stock() && (stock_slot_mask() & !1u32) != 0 && !on(slots_pass(tick)) {
        return fail(slots_why());
    }
    if stock() && on(body_armed()) && !on(body_pass(tick, 1)) {
        return fail(body_why());
    }
    true
}

/// Stock aim and the stock view from the first pass of the session (neutral until the first replayed record).
fn stock_aim_and_view() -> bool {
    let failed_stage = fail_stage();
    if !failed_stage.is_null() {
        return fail(failed_stage);
    }
    if !on(aim_installed()) {
        if !on(aim_install()) {
            return fail(CText::of(c"stock_aim_install"));
        }
    } else if !on(aim_intact()) {
        return fail(CText::of(c"stock_aim_lost"));
    }
    if !on(view_installed()) {
        if !on(view_install()) {
            return fail(CText::of(c"stock_view_install"));
        }
    } else if !on(view_intact()) {
        return fail(CText::of(c"stock_view_lost"));
    }
    true
}

/// The stock slot's ship when slot 1 sits at a secondary post of it (no PlayerController); None when the stock
/// slot is the occupied ship. Err when it is neither (stock_slot_not_occupied).
fn post_ship(tick: u64, controller: Address) -> Result<Option<Address>, ()> {
    let slot = stock_slot();
    if !stock() || !(slot == 0 || slot > pilot_slot_count() || slot_player(slot - 1) == 0) {
        return Ok(None);
    }
    let slot = stock_slot();
    if slot == 0 || slot > pilot_slot_count() || slot_object(slot - 1).is_null() {
        return Err(());
    }
    let object = slot_object(slot - 1);
    if !on(foot_post_start(tick, controller, object))
        && !on(foot_docked_start(tick, controller, object))
        && !on(foot_walking_start(tick, controller, object))
    {
        return Err(());
    }
    Ok(Some(slot_object(stock_slot() - 1)))
}

/// start-2: the controls still parked, the stock slot occupied, every piece installed, then live.
fn go_live(tick: u64, controller: Address, controls: &Controls, present: bool) -> bool {
    if !controls.check(controller, present) {
        return fail(CText::of(c"authority_lost"));
    }
    let post = match post_ship(tick, controller) {
        Ok(post) => post,
        Err(()) => return fail(CText::of(c"stock_slot_not_occupied")),
    };
    let installed = match post {
        Some(ship) => install_on(Address::NULL, ship),
        None => install_on(controller, Address::NULL),
    };
    if !installed {
        return fail(CText::of(c"native_install"));
    }
    if stock() && on(foot_armed()) && !on(foot_pass()) {
        return fail(foot_why()); // the FIRST_PERSON swap
    }
    if !on(reload_hold_pass(tick)) {
        return fail(reload_hold_why()); // live from here: UI reloads wait for the stop
    }
    // Parked: flight control 0 on every client; records from this tick on.
    if stock() {
        stock_parked(tick);
    }
    controls.release(present); // contexts come back; pnat_space answers SPACE
    set_stage(CText::of(c"live"));
    true
}

/// Stock mode's replays of a live pass, slot 1's to the UI replay's.
fn replays(tick: u64) -> bool {
    let mut why = CText::of(c"stock");
    set_replay_phase(1);
    early_delay(tick);
    if !early_stage(tick, &mut why) || !stock_frame(tick, &mut why) {
        return fail(why);
    }
    // Bodies off the tree before any get-up of this tick reaches X4 or a slot's scope.
    if on(body_armed()) && !on(body_guard(tick)) {
        return fail(body_why());
    }
    // Slot 1's scan.
    if on(scan_armed())
        && tick >= stock_first_apply()
        && let Some(now) = thread_time()
    {
        scan_frame_slot_one(now);
    }
    // Slot 1's deep scan.
    if on(deep_scan_on())
        && tick >= stock_first_apply()
        && let Some(now) = thread_time()
    {
        deep_scan_step(player(), now);
    }
    if tick >= stock_first_apply() {
        replay_target_sweep(player()); // slot 1's target that left the world
    }
    if (stock_slot_mask() & !1u32) != 0 && tick >= stock_first_apply() && !on(slots_replay(tick)) {
        return fail(if on(foot_failed()) { foot_why() } else { slots_why() });
    }
    if on(foot_slots_armed()) {
        foot_slots_frame(); // slots 2..N on foot: this tick's receipt part
    }
    if on(replay_armed()) && !replay_frame(tick, &mut why) {
        return fail(why);
    }
    early_note(tick);
    if on(stock_capturing()) && tick > pilot_delay() {
        input_times_apply(tick - pilot_delay());
    }
    set_replay_phase(0);
    stock_local_drain(); // scripted local keys, after the replay
    true
}

/// pnat_pass: one pass of the schedule; false stops the session (the stage names why).
pub fn pass(tick: u64, controller: Address, controls: Controls) -> bool {
    let present = !controller.is_null();
    let take = c_api::pilot_start().wrapping_sub(u64::from(SUPPRESS_LEAD_TICKS));
    if !slot_modules(tick, controller) {
        return false;
    }
    if stock() && tick <= pilot_stop() && !stock_aim_and_view() {
        return false;
    }
    if tick == take {
        if !controls.take(present) {
            return fail(CText::of(c"controls_take"));
        }
        set_stage(CText::of(c"parked"));
        return true;
    }
    if tick == take.wrapping_add(1) {
        return go_live(tick, controller, &controls, present);
    }
    if tick > take.wrapping_add(1) && tick <= pilot_stop() {
        if stock() && on(foot_armed()) && !on(foot_pass()) {
            return fail(foot_why());
        }
        if !on(reload_hold_pass(tick)) {
            return fail(reload_hold_why());
        }
        if !check(controller, controls) {
            return false;
        }
        return !stock() || replays(tick);
    }
    if tick == pilot_stop().wrapping_add(1) {
        uninstall();
        if !on(restored()) {
            return fail(CText::of(c"native_restore"));
        }
        // Controls go back through X4's own path: a share now, released in the next pass.
        set_stage(CText::of(if controls.take(present) { c"returning" } else { c"released" }));
        return true;
    }
    if tick == pilot_stop().wrapping_add(2) && on(controls_owned()) {
        controls.release(present);
        set_stage(CText::of(c"returned"));
    }
    true
}
