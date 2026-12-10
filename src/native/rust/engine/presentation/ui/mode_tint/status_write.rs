//! The status row gate.mode_tint_look: the tint as the cockpit reads it, then the module's counts.
use core::sync::atomic::Ordering::SeqCst;

use x4::facts::Global;
use x4::mem::Plain;
use x4::{Row, image};

use super::c_api;
use super::state::STATE;
use x4::data;

/// Reads an X4 global into `value` (a failed read may leave it partly written, as C's read_local).
fn global_read_into<T: Plain>(global: &Global, value: &mut T) {
    image::address(global.rva).read_slice(core::slice::from_mut(value));
}

/// tint=<0|1> rgb=<r/g/b> frequency= amplitude= duration= own_tint=<pins ok/sets/resets/refused> last= why=.
pub fn look(row: &mut Row) {
    let mut colour = [0.0f32; 4];
    let mut frequency = 0.0f32;
    let mut amplitude = 0.0f32;
    let mut duration = 0.0f64;
    if c_api::image_mapped() {
        global_read_into(&data::cockpit_tint::global::COLOUR, &mut colour);
        global_read_into(&data::cockpit_tint::global::FREQUENCY, &mut frequency);
        global_read_into(&data::cockpit_tint::global::AMPLITUDE, &mut amplitude);
        global_read_into(&data::cockpit_tint::global::DURATION, &mut duration);
    }
    let tinted = colour[0] != 0.0 || colour[1] != 0.0 || colour[2] != 0.0;
    row.int("tint", i32::from(tinted));
    row.key("rgb");
    row.append_fixed(f64::from(colour[0]), 3);
    row.append_text("/");
    row.append_fixed(f64::from(colour[1]), 3);
    row.append_text("/");
    row.append_fixed(f64::from(colour[2]), 3);
    row.fixed("frequency", f64::from(frequency), 2);
    row.fixed("amplitude", f64::from(amplitude), 2);
    row.fixed("duration", duration, 2);
    row.key("own_tint");
    row.append_int(STATE.pins_ok.raw());
    row.append_text("/");
    row.append_i64(STATE.sets.load(SeqCst));
    row.append_text("/");
    row.append_i64(STATE.resets.load(SeqCst));
    row.append_text("/");
    row.append_i64(STATE.refused.load(SeqCst));
    row.int("last", STATE.last_activity.get());
    row.ctext("why", STATE.why.get());
}
