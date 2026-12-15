//! One slot 10 call on the MoveWorker: in an extra frame the pass (map part, UI part) on the render stream, then the
//! measurement.
use core::cell::Cell as LocalCell;

use x4::c::Word;
use x4::{CText, guard};

use super::c_api;
use super::cameras_find::{map_cameras, read_bank};
use super::frames_count::measure;
use super::maps_apply::maps_pass;
use super::mode_set::fail;
use super::pins_verify::pins;
use super::state::STATE;
use super::time_compute::ui_fits;
use super::types::{KIND_MID, KIND_RENDER, KIND_STEP, MODE_ON, STOP_REASON};
use super::ui_apply::{ui_object, ui_pass};

/// Every slot 10 call on the frame thread (uif_frame); `word` is the thread's RNG word (C's `volatile u64 *`).
pub fn frame(word: Option<Word<u64>>) {
    if STATE.mode.get() == 0
        || c_api::active() == 0
        || c_api::boot_phase() != 3
        || !x4::gate::on_frame_thread()
    {
        return;
    }
    if STATE.win_start.get() == 0 {
        STATE.win_start.set(c_api::qpc());
    }
    let extra = c_api::frame_open() != 0;
    let midstep = extra && c_api::midstep_open() != 0;
    let kind = if midstep {
        KIND_MID
    } else if extra {
        KIND_RENDER
    } else {
        KIND_STEP
    };
    if !pins() {
        return;
    }
    let bank = read_bank();
    if kind == KIND_STEP {
        STATE.map_at.set(STATE.step_at.get());
        if c_api::menu_shown() != 0 {
            STATE.menu_steps.set(STATE.menu_steps.get().wrapping_add(1));
            STATE.win_ui.set(STATE.win_ui.get().wrapping_add(1));
        }
    } else if STATE.mode.get() == MODE_ON {
        STATE.frames.set(STATE.frames.get().wrapping_add(1));
        if c_api::extra_read() != 0 {
            STATE.nested.set(STATE.nested.get().wrapping_add(1));
            fail(CText::of(c"nested"));
            c_api::finish(STOP_REASON);
            return;
        }
        extra_frame(word, midstep, bank);
    }
    measure(kind, bank);
}

/// An extra frame while on: the skips, or the pass with the thread's word on the render stream (split mode).
fn extra_frame(word: Option<Word<u64>>, midstep: bool, bank: u32) {
    let mut cameras = [x4::Address::NULL; 1];
    let mut holomaps = [x4::Address::NULL; 1];
    let menu = c_api::menu_shown() != 0;
    let maps = map_cameras(&mut cameras, &mut holomaps) != 0;
    // The waiting HUD (presentation/ui/stall_ui.h, C only).
    let stalled = !midstep && c_api::stall_drawn() != 0;
    if c_api::catching_up() != 0 {
        STATE.skip_join.set(STATE.skip_join.get().wrapping_add(1));
    } else if !menu && !maps && !stalled {
        STATE.skip_menu.set(STATE.skip_menu.get().wrapping_add(1));
    } else if bank > 1 {
        STATE.skip_state.set(STATE.skip_state.get().wrapping_add(1));
    } else {
        let word = word.expect("uif_frame word");
        let split = c_api::rng_split() != 0;
        let caller = word.get();
        let start = if split { c_api::rng_state() } else { caller };
        let after = LocalCell::new(start);
        guard::finally(
            || {
                if split {
                    word.set(start);
                }
                pass_run(midstep, bank, menu, maps, stalled);
            },
            || {
                after.set(word.get());
                if split {
                    c_api::rng_state_set(after.get());
                    word.set(caller);
                }
            },
        );
        let steps = c_api::rng_distance(start, after.get());
        if steps == u64::MAX {
            STATE.rng_unknown.set(STATE.rng_unknown.get().wrapping_add(1));
        } else {
            STATE.rng_steps.set(STATE.rng_steps.get().wrapping_add(steps));
        }
        STATE.passes.set(STATE.passes.get().wrapping_add(1));
        STATE.stage.set(CText::of(c"running"));
    }
}

/// The pass itself (C's __try body): the map part with a menu or a map, then the UI with a fullscreen menu or
/// the waiting HUD (the input pass stays masked; in a midstep only within the step's budget).
fn pass_run(midstep: bool, bank: u32, menu: bool, maps: bool, stalled: bool) {
    if menu || maps {
        maps_pass(midstep, bank);
    }
    let hz = c_api::tick_hz();
    let tick_us = if hz != 0 { u64::from(1_000_000 / c_api::tick_hz()) } else { 0 };
    let fits = !midstep
        || ui_fits(
            c_api::midstep_busy_us().cast_unsigned(),
            c_api::slot10_render_us(),
            STATE.ui_est_us.get(),
            tick_us,
            c_api::midstep_window_mean_us().cast_unsigned(),
        );
    let object = if (menu || stalled) && fits { ui_object() } else { x4::Address::NULL };
    if !object.is_null() {
        ui_pass(object);
        if midstep {
            STATE.mid_ui.set(STATE.mid_ui.get().wrapping_add(1));
        } else {
            STATE.render_ui.set(STATE.render_ui.get().wrapping_add(1));
        }
    } else if menu && !fits {
        STATE.skip_budget.set(STATE.skip_budget.get().wrapping_add(1));
    } else if menu || stalled {
        STATE.skip_ui.set(STATE.skip_ui.get().wrapping_add(1));
    }
}
