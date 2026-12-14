//! The map part of a pass: every map camera's holomap moved to the frame's display time in this client's view scope,
//! its view bank refilled into the read bank this frame draws.
use x4::guard::{self, Filter};
use x4::{Address, CText, image};

use super::c_api;
use super::cameras_find::{map_cameras, offset};
use super::mode_set::why_is_none;
use super::state::STATE;
use super::time_compute::virtual_time;
use super::types::CAMERAS_MAX;
use x4::data;

/// The map part of a pass (uif_maps_pass); the view scope is restored also when an X4 exception unwinds.
pub fn maps_pass(midstep: bool, bank: u32) {
    let mut cameras = [Address::NULL; CAMERAS_MAX as usize];
    let mut holomaps = [Address::NULL; CAMERAS_MAX as usize];
    let n = map_cameras(&mut cameras, &mut holomaps);
    if n == 0 || STATE.map_off.get() != 0 || bank > 1 || c_api::tick_hz() == 0 {
        return;
    }
    let step = 1.0 / f64::from(c_api::tick_hz());
    let s = offset(midstep);
    let real = image::load_value::<f64>(&data::timer::global::REAL_TIME);
    let base = if midstep { real - step } else { real };
    let t0 = c_api::qpc();
    STATE.s_last.set(s);
    let scope = c_api::scope_thread();
    c_api::scope_open(1);
    guard::finally(
        || cameras_pass(&cameras[..n as usize], &holomaps[..n as usize], bank, real, base, s, step),
        || {
            c_api::scope_thread_set(scope);
        },
    );
    STATE.map_us_sum.set(STATE.map_us_sum.get().wrapping_add(c_api::us_of(c_api::qpc().wrapping_sub(t0))));
}

/// The loop over the map cameras inside the view scope (the body of C's __try).
fn cameras_pass(
    cameras: &[Address],
    holomaps: &[Address],
    bank: u32,
    real: f64,
    base: f64,
    s: f64,
    step: f64,
) {
    let mut i = 0;
    while i < cameras.len() && STATE.map_off.get() == 0 {
        let done = holomaps[..i].contains(&holomaps[i]);
        if !done && !holomap_move(holomaps[i], real, base, s, step) {
            break;
        }
        let bank_block = cameras[i]
            .offset(data::camera::VIEW_BANKS)
            .offset(bank as usize * data::camera::proposed::VIEW_BANK_BYTES as usize);
        let refilled = guard::catch(Filter::AccessViolation, || c_api::refill(cameras[i], bank_block));
        if refilled.is_err() {
            STATE.map_faults.set(STATE.map_faults.get().wrapping_add(1));
            STATE.map_off.set(1);
            if why_is_none() {
                STATE.why.set(CText::of(c"refill_fault"));
            }
            break;
        }
        STATE.refills.set(STATE.refills.get().wrapping_add(1));
        STATE.map_at.set(c_api::qpc());
        i += 1;
    }
}

/// One holomap's Move to the frame's time, or a skip; false after a fault (the map part then stops).
fn holomap_move(holomap: Address, real: f64, base: f64, s: f64, step: f64) -> bool {
    let last_at = holomap.offset(data::holo_map::HOLOMAP_LAST_MOVE_TIME);
    let times =
        c_api::sample_word(last_at).and_then(|last| virtual_time(f64::from_bits(last), real, base, s, step));
    let Some((before, after)) = times else {
        STATE.map_skips.set(STATE.map_skips.get().wrapping_add(1));
        return true;
    };
    let moved = guard::catch(Filter::AccessViolation, || {
        last_at.store_plain::<f64>(before);
        c_api::holomap_move(holomap);
        last_at.store_plain::<f64>(after);
    });
    if moved.is_err() {
        STATE.map_faults.set(STATE.map_faults.get().wrapping_add(1));
        STATE.map_off.set(1);
        if why_is_none() {
            STATE.why_text.with_mut(|text| {
                for (to, from) in text.iter_mut().zip(c"map_fault".to_bytes_with_nul()) {
                    *to = from.cast_signed();
                }
            });
            STATE.why.set(c_api::why_text());
        }
        return false;
    }
    STATE.maps.set(STATE.maps.get().wrapping_add(1));
    true
}
