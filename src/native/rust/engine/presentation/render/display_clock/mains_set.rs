//! The main thread's draw (stage 3; C's dclk_begin_sync / dclk_main_restore): at BeginThreadedRenderFrame's call
//! of SyncThreadGameTime (FrameTick's draw, the midstep's draw, a graphics change) the main thread's game time
//! becomes the display time of the half it draws next and the render delta its advance since the last draw; both
//! back after the draw and present.
use x4::data::{render, timer};
use x4::{image, math, os};

use super::c_api;
use super::state::STATE;

/// Whether this is the main thread (tests: their answer).
fn on_main() -> bool {
    match STATE.main_test.get() {
        Some(main_test) => main_test() != 0,
        None => os::thread_id() == c_api::main_thread(),
    }
}

/// X4's SyncThreadGameTime (tests: theirs), then the half's display time and render delta for the draw.
pub fn begin_sync() {
    match STATE.sync_test.get() {
        Some(sync_test) => sync_test(),
        None => c_api::sync_thread_game_time(image::address(timer::function::SYNC_THREAD_GAME_TIME.rva)),
    }
    let main_thread = on_main();
    if STATE.mode.get() == 0 || !main_thread {
        return;
    }
    let main = &STATE.main;
    main.draws.bump();
    main.set.set(0);
    let mut index = 0i32;
    let now = c_api::thread_time_at();
    let mut delta = 0.0f32;
    if now.is_null()
        || !c_api::sample_read_i32(image::address(render::global::READ_INDEX.rva), &mut index)
        || !c_api::sample_read_f32(image::address(render::global::REAL_DELTA.rva), &mut delta)
        || STATE.half_frame.at((index & 1) as usize) == 0
    {
        return;
    }
    let d = STATE.half_d.at((index & 1) as usize);
    let t = now.load_plain::<f64>();
    if !d.is_finite() || math::fabs(d - t) > 1.0 {
        // Not this time's half (a load, a jump).
        return;
    }
    let last = main.last.get();
    let ours = if last >= 0.0 && d >= last && d - last < 1.0 { (d - last) as f32 } else { delta };
    if delta == 0.0 {
        main.x4_zero.bump();
    }
    if ours == 0.0 {
        main.our_zero.bump();
    }
    main.slot.set(now);
    main.saved.set(t);
    main.delta_saved.set(delta);
    main.given_d.set(d);
    now.store_plain::<f64>(d);
    image::store_value::<f32>(&render::global::REAL_DELTA, ours);
    main.given.bump();
    main.last.set(d);
    main.set.set(1);
}

/// After the main thread's draw and present (FrameTick's or the midstep's): X4's values back.
pub fn restore() {
    let main = &STATE.main;
    if main.set.get() == 0 || !on_main() {
        return;
    }
    main.set.set(0);
    let slot = main.slot.get();
    if !slot.is_null() && slot.load_plain::<f64>() == main.given_d.get() {
        slot.store_plain::<f64>(main.saved.get());
    }
    image::store_value::<f32>(&render::global::REAL_DELTA, main.delta_saved.get());
    main.restored.bump();
}
