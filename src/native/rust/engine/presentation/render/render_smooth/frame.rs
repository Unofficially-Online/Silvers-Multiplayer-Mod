//! Compare consecutive draws before the presentation call.
use x4::os;

use super::category::COUNT;
use super::state::{self, bump};
use super::types::{CAMR, CAMT, GAP_MS, Object, Raw, Vector};
use super::{c_api as c, motion, view};

/// Reject gaps and large advances without discarding the new time origin.
fn advance(start: i64) -> Option<f64> {
    let extra = c::frame_open() != 0;
    let mid = c::mid_open() != 0;
    let clock = c::issued() as f64 + if c::fps() != 0 { c::display_time() } else { 0.0 };
    bump(&c::seq);
    c::count_frame(if mid { 2 } else { u32::from(extra) });
    bump(&c::frame_calls);
    let adjacent = c::have_last.get() != 0
        && start.wrapping_sub(c::last_qpc.get()).wrapping_mul(1000) <= GAP_MS * c::frequency();
    let delta = if adjacent { clock - c::last_d.get() } else { 0.0 };
    c::have_last.set(1);
    c::last_d.set(clock);
    c::last_qpc.set(start);
    // C rejects only ordered outliers. A NaN delta therefore passes through.
    let outlier = !delta.is_nan() && !(-0.5..=4.0).contains(&delta);
    if !adjacent || outlier {
        return None;
    }
    bump(&c::measured);
    c::advance.set(c::advance.get() + delta);
    if delta < 0.02 {
        bump(&c::clock_stalls);
        return None;
    }
    Some(delta)
}

/// Mark one measured frame per category, even when several objects were still.
#[derive(Default)]
struct Frame {
    /// Expected progress in ticks on a continuous, non-stalled interval.
    advance: Option<f64>,
    /// None for an unmeasured category, otherwise whether any measurement was still.
    still: [Option<bool>; COUNT as usize],
}

/// One measured translation or turn.
struct Measure {
    /// Movement relative to the last step.
    share: f64,
    /// Signed progress along the simulation's movement.
    along: f64,
    /// Drawn translation.
    metres: f64,
    /// Apparent angular movement in milliradians.
    mrad: f64,
}

/// Project onto the step direction before normalizing by the squared length.
fn translation(from: Vector, to: Vector, dp: Vector, step: f64, distance: f64) -> Measure {
    let dt: Vector = core::array::from_fn(|i| to[i] - from[i]);
    let metres = c::norm(dt.as_ptr());
    let along = (dt[0] * dp[0] + dt[1] * dp[1] + dt[2] * dp[2]) / (step * step);
    let mrad = if distance > 1.0 { metres / distance * 1000.0 } else { 0.0 };
    Measure { share: metres / step, along, metres, mrad }
}

/// Only camera turn contributes a milliradian peak.
fn rotation(old: &[f64; 9], new: &[f64; 9], step: f64, camera: bool) -> Measure {
    let angle = c::angle(new.as_ptr(), old.as_ptr());
    let share = angle / step;
    let mrad = if camera { angle * 1000.0 } else { 0.0 };
    Measure { share, along: share, metres: 0.0, mrad }
}

impl Frame {
    /// Keep both per-object and per-frame evidence.
    fn note(&mut self, cat: u32, delta: f64, still: bool, m: Measure) {
        c::category_at(cat).note(m.share, m.along, delta, still, m.metres, m.mrad);
        *self.still[cat as usize].get_or_insert(false) |= still;
    }

    /// A camera can contribute to both move and turn in a single draw.
    fn camera(&mut self, bank: u32) {
        let cam = c::camera();
        let Some(raw) = view::drawn_camera(bank) else {
            cam.drawn_valid.set(0);
            return;
        };
        if let Some(delta) = self.advance
            && cam.drawn_valid.get() != 0
            && cam.drawn_seq.get().wrapping_add(1) == c::seq.get()
        {
            let old = cam.drawn.get();
            let p = view::transform(&old);
            let q = view::transform(&raw);
            if cam.moving.get() != 0 {
                let m = translation(p.t, q.t, cam.dp.get(), cam.step_m.get(), 0.0);
                self.note(CAMT, delta, raw[..3] == old[..3], m);
            }
            if cam.turning.get() != 0 {
                let m = rotation(&p.r, &q.r, cam.step_rad.get(), true);
                self.note(CAMR, delta, motion::same_bits(&raw[4..], &old[4..]), m);
            }
        }
        cam.drawn.set(raw);
        cam.drawn_valid.set(1);
        cam.drawn_seq.set(c::seq.get());
    }

    /// An object contributes one measurement, preferring translation over turning.
    fn object(&mut self, item: &Object) {
        if item.tracked.get() == 0 {
            return;
        }
        let Some(raw) = view::pose(item.object.get()) else {
            item.drawn_valid.set(0);
            return;
        };
        if let Some(delta) = self.advance
            && item.drawn_valid.get() != 0
            && item.drawn_seq.get().wrapping_add(1) == c::seq.get()
        {
            let old = item.drawn.get();
            let still = motion::same_bits(&raw, &old);
            let m = if item.moving.get() != 0 {
                let xyz = |v: Raw| core::array::from_fn(|i| f64::from(v[i]));
                translation(xyz(old), xyz(raw), item.dp.get(), item.step_m.get(), item.dist.get())
            } else {
                let p = view::transform(&old);
                let q = view::transform(&raw);
                rotation(&p.r, &q.r, item.step_rad.get(), false)
            };
            self.note(u32::from(item.cat.get()), delta, still, m);
        }
        item.drawn.set(raw);
        item.drawn_valid.set(1);
        item.drawn_seq.set(c::seq.get());
    }

    /// Report each measured category in the same order as the histogram reader.
    fn finish(self) {
        for (i, measured) in self.still.into_iter().enumerate() {
            if let Some(still) = measured {
                let category = c::category_at(i as u32);
                category.frames.bump();
                if still {
                    category.still_frames.bump();
                }
            }
        }
    }
}

/// Update interval statistics before checking the draw bank. Failed banks break continuity.
pub fn measure() {
    if c::armed.get() == 0 || c::active() == 0 || c::valid.get() == 0 {
        return;
    }
    let start = os::performance_counter();
    let mut frame = Frame { advance: advance(start), ..Frame::default() };
    let Some(bank) = view::bank().filter(|&b| b == c::bank.get()) else {
        bump(&c::bank_changed);
        c::have_last.set(0);
        return;
    };
    frame.camera(bank);
    let generation = c::generation.get();
    for i in 0..c::objects() {
        frame.object(c::object(generation, i));
    }
    frame.finish();
    state::elapsed(start, &c::frame_us, &c::frame_us_sum, &c::frame_us_max);
}
