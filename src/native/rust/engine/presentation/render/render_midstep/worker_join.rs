//! The MoveWorker side (C's worker.h: rmid_render_slot10, rmid_after_join): right after the step's pathing join,
//! with the main thread parked in X4's frame wait, the MoveWorker replays slot 10 (GameRender's Move: the camera
//! pre-pass and the render's build) for the midstep picture, with the step counter one lower around it as C does,
//! then hands the frame to the main thread and waits until it is flipped.
use x4::data::{universe, vbi_table};
use x4::guard;
use x4::{Address, CText, Ordering, image, os};

use super::c_api;
use super::conditions_read;
use super::due_plan::{due_plan, skip_why};
use super::fits_check::{self, Why};
use super::presents_note::fail;
use super::state::STATE;
use super::types::{
    CAMERA_COUNT, CAMERAS, CAMERAS_MAX, FLIP_MS, MARGIN_US, PARKED, Pacing, READY, RENDER, SCRATCH,
    SCRATCH_BYTES, STOP_REASON,
};

/// The render step's slot in g_VbiTable (C's RF_RENDER_SLOT).
const RENDER_SLOT: usize = vbi_table::proposed::slot::RENDER.0 as usize;
/// The cameras' array ends `(count + 0x58)` words after the universe (C's end pointer expression).
const CAMERAS_END_WORDS: u64 = 0x58;
/// A pointer's bytes.
const WORD: usize = 8;
/// WaitForSingleObject's answer when the object was signalled.
const WAIT_OBJECT_0: u32 = 0;
/// One million: microseconds per second.
const US_PER_SECOND: u32 = 1_000_000;

/// GameRender's Move: (the slot's object).
type MoveFn = extern "C" fn(*mut u8);

/// C's rmid_render_slot10: the table's render slot run once more: X4's scratch zeroed, the camera pre-pass of every
/// camera (at most 64; counted in rmid_cameras), then the slot's Move. Plain accesses as C's.
pub fn render_slot10() {
    let table = image::load_global(&vbi_table::global::INSTANCE);
    let slot = if table.is_null() {
        Address::NULL
    } else {
        Address::new(table.offset(RENDER_SLOT * WORD).load_plain::<usize>())
    };
    if slot.is_null() {
        return;
    }
    Address::new(image::p(SCRATCH) as usize).store_plain::<[u8; SCRATCH_BYTES]>([0; SCRATCH_BYTES]);
    let universe = image::load_global(&universe::global::INSTANCE);
    STATE.cameras.set(0);
    if !universe.is_null() {
        let count = universe.offset(CAMERA_COUNT).load_plain::<u64>();
        let end = universe
            .value()
            .wrapping_add((count.wrapping_add(CAMERAS_END_WORDS) as usize).wrapping_mul(WORD));
        let mut at = universe.offset(CAMERAS).value();
        while at < end && STATE.cameras.get() < CAMERAS_MAX {
            c_api::prepass(Address::new(Address::new(at).load_plain::<usize>()));
            at = at.wrapping_add(WORD);
            STATE.cameras.set(STATE.cameras.get().wrapping_add(1));
        }
    }
    let vtable = Address::new(slot.load_plain::<usize>());
    if let Some(r#move) = Address::new(vtable.offset(WORD).load_plain::<usize>()).as_c_fn::<MoveFn>() {
        r#move(slot.as_c());
    }
}

/// C's rmid_after_join (MoveWorker, end of path_release): the skips in C's order, slot 10 replayed with the step
/// counter one lower, the frame handed to the parked main thread, its flip awaited (none in 2 s: gate stop 241).
pub fn after_join() {
    if STATE.active.load(Ordering::SeqCst) == 0
        || os::thread_id() != c_api::ui_thread()
        || c_api::session_active() == 0
    {
        return;
    }
    let issued = c_api::issued_tick();
    if STATE.tick.get() == issued {
        STATE.skip.set(CText::of(c"once"));
        return;
    }
    STATE.tick.set(issued);
    STATE.steps.set(STATE.steps.get().wrapping_add(1));
    if c_api::rf_ready() == 0 || c_api::boot_phase() != 3 {
        skip(c"ready", STATE.skip_ready.as_ptr());
        return;
    }
    if c_api::join_catching_up() != 0 {
        skip(c"join", STATE.skip_join.as_ptr());
        return;
    }
    if conditions_read::streamline_on() {
        skip(c"streamline", STATE.skip_streamline.as_ptr());
        return;
    }
    if conditions_read::throttled() {
        skip(c"throttle", STATE.skip_throttle.as_ptr());
        return;
    }
    if !conditions_read::gfx_ok(conditions_read::frame_object()) {
        skip(c"gfx", STATE.skip_gfx.as_ptr());
        return;
    }
    if !adaptive_fits() {
        return;
    }
    if c_api::rf_pass_running() != 0 {
        // never beside a running pass (render_frames)
        skip_why(CText::of(c"pass"), c_api::pass_live_counter());
        return;
    }
    let begin = c_api::qpc();
    if !due_plan(begin) {
        skip(c"late", STATE.skip_late.as_ptr());
        return;
    }
    if STATE.state.compare_exchange(PARKED, RENDER, Ordering::SeqCst, Ordering::SeqCst).is_err() {
        skip(c"main_busy", STATE.skip_busy.as_ptr());
        return;
    }
    // The main thread is parked in rmid_wait and stays there until FLIPPED: only this thread runs gate code.
    let (slot_begin, slot_end) = guard::finally(
        || {
            c_api::issued_down();
            c_api::set_frame_open(1);
            c_api::set_open(1);
            let slot_begin = c_api::qpc();
            render_slot10();
            (slot_begin, c_api::qpc())
        },
        || {
            c_api::set_open(0);
            c_api::set_frame_open(0);
            c_api::issued_up();
            c_api::event_reset(STATE.flipped_event.get());
            STATE.state.swap(READY, Ordering::SeqCst);
            c_api::event_set(STATE.ready_event.get());
        },
    );
    let parked = c_api::qpc();
    let waited = c_api::wait_one(STATE.flipped_event.get(), FLIP_MS);
    let end = c_api::qpc();
    if waited != WAIT_OBJECT_0 {
        fail(CText::of(c"flip_timeout"));
        c_api::finish(STOP_REASON);
        return;
    }
    note_frame(begin, slot_begin, slot_end, parked, end);
}

/// A skip with its reason and its counter (a field of this module's state).
fn skip(why: &'static core::ffi::CStr, counter: *mut u64) {
    skip_why(CText::of(why), Address::new(counter as usize));
}

/// C's adaptive block: unless the game is clearly behind or the last step was a stall. True when the midstep fits
/// (its kind counted); false with the skip noted ("behind" or the budget's reason).
fn adaptive_fits() -> bool {
    let hz = c_api::tick_hz();
    // C: 1000000u / gate_tick_hz in unsigned int, widened after
    let tick_us = if hz != 0 { u64::from(US_PER_SECOND / hz) } else { 0 };
    let busy = STATE.busy_us.load(Ordering::SeqCst) as u64;
    let estimate = STATE.estimate.get();
    let estimate_us = if estimate > 0 { c_api::rf_us(estimate) } else { 0 };
    // the room it would need (the row)
    STATE.predict_us.set(if busy != 0 { busy.wrapping_add(estimate_us).wrapping_add(MARGIN_US) } else { 0 });
    let busy_mean = c_api::busy_mean_us() as u64;
    let pacing = Pacing::from(c_api::rf_pacing());
    let chosen = if pacing == Pacing::CLASSIC || busy > busy_mean { busy } else { busy_mean };
    let window = c_api::window_mean_us() as u64;
    let estimate = STATE.estimate.get();
    let mid = if estimate > 0 { c_api::rf_us(estimate) } else { 0 };
    let paced = fits_check::pacing_for(Pacing::from(c_api::rf_pacing()), c_api::rf_focused() != 0);
    let (fits, why) = fits_check::fits_paced(chosen, tick_us, window, mid, paced);
    if !fits {
        let text = why.text().map_or(CText::of(c"-"), CText::of);
        let counter =
            if why == Why::Behind { STATE.skip_behind.as_ptr() } else { STATE.skip_budget.as_ptr() };
        skip_why(text, Address::new(counter as usize));
        return false;
    }
    match why {
        Why::Slack => STATE.slack_frames.set(STATE.slack_frames.get().wrapping_add(1)),
        Why::Frames => STATE.behind_frames.set(STATE.behind_frames.get().wrapping_add(1)),
        Why::Front => STATE.front_frames.set(STATE.front_frames.get().wrapping_add(1)),
        _ => {}
    }
    true
}

/// The counters of a drawn midstep frame, in C's order: frames, the drawn share, slot 10's, the park's and the
/// whole MoveWorker side's times (sum and max), the step's midstep time, the moving estimate (7/8; the first raw).
fn note_frame(begin: i64, slot_begin: i64, slot_end: i64, parked: i64, end: i64) {
    STATE.frames.set(STATE.frames.get().wrapping_add(1));
    let s = c_api::s();
    STATE.s_last.set(s);
    STATE.s_sum.set(STATE.s_sum.get() + s);
    let slot10 = c_api::rf_us(slot_end.wrapping_sub(slot_begin));
    STATE.slot10_us.set(slot10);
    STATE.slot10_sum_us.set(STATE.slot10_sum_us.get().wrapping_add(slot10));
    let park = c_api::rf_us(end.wrapping_sub(parked));
    STATE.park_us.set(park);
    STATE.park_sum_us.set(STATE.park_sum_us.get().wrapping_add(park));
    if park > STATE.park_max_us.get() {
        STATE.park_max_us.set(park);
    }
    let mw = c_api::rf_us(end.wrapping_sub(begin));
    STATE.mw_us.set(mw);
    STATE.mw_sum_us.set(STATE.mw_sum_us.get().wrapping_add(mw));
    if mw > STATE.mw_max_us.get() {
        STATE.mw_max_us.set(mw);
    }
    // the step's busy note leaves it out (busy_note)
    STATE.step_mid_us.swap(mw as i64, Ordering::SeqCst);
    let estimate = STATE.estimate.get();
    let took = end.wrapping_sub(begin);
    STATE.estimate.set(if estimate != 0 { 7i64.wrapping_mul(estimate).wrapping_add(took) / 8 } else { took });
    STATE.skip.set(CText::of(c"-"));
    STATE.stage.set(CText::of(c"running"));
}
