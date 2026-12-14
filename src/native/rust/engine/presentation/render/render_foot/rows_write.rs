//! Drain retained frames as the probe's bounded diagnostic text.
use x4::Row;

use super::types::{Person, Point, ROWS, Trace};
use super::{c_api, control_arm};

/// Leave the cursor alone on a missing or overwritten row.
pub fn find(mut seq: u64) -> Option<(&'static Trace, u64)> {
    let total = c_api::total();
    if c_api::has_ring() == 0 || seq >= total {
        return None;
    }
    if total - seq > ROWS {
        seq = total - ROWS;
    }
    let frame = c_api::trace(seq);
    (frame.seq.get() == seq).then_some((frame, seq + 1))
}

/// The millimetre and milliradian products round in float before formatting as double.
fn milli(row: &mut Row, value: f32) {
    row.append_fixed(f64::from(value * 1000.0), 0);
}

/// Write a position or direction without a trailing separator.
fn point(row: &mut Row, values: Point) {
    milli(row, values[0]);
    row.append_text(",");
    milli(row, values[1]);
    row.append_text(",");
    milli(row, values[2]);
}

/// Format available animation controls, including the active index when known.
fn animations(row: &mut Row, p: &Person) {
    let mut a = 0;
    while a < p.anims.get() && row.fits() {
        if a != 0 {
            row.append_text(",");
        }
        row.append_hex_digits(u32::from(p.motion.at(usize::from(a))), 4);
        row.append_text("/");
        row.append_fixed(f64::from(p.elapsed.at(usize::from(a)) * 10000.0), 0);
        a += 1;
    }
    if row.fits() && p.current.get() < p.anims.get() {
        row.append_text("*");
        row.append_uint(u32::from(p.current.get()));
    }
}

/// Preserve missing-field separators and stop reading optional groups once the row is full.
fn person(row: &mut Row, frame: &Trace, i: usize) {
    let p = &frame.p[i];
    row.key_indexed("p", u32::from(frame.slot.at(i)));
    row.append_hex_digits(p.id.get(), 6);
    row.append_text(":");
    row.append_int(i32::from(p.drawn.get()));
    row.append_text(":");
    if row.fits() {
        if p.ok.get() != 0 {
            point(row, p.local.get());
            row.append_text(":");
            milli(row, p.yaw.get());
            row.append_text(":");
            point(row, p.zone.get());
            row.append_text(":");
        } else {
            row.append_text("-:-:-:");
        }
    }
    if row.fits() {
        if p.player_ok.get() != 0 {
            point(row, p.player.get());
            row.append_text(":");
            milli(row, p.player_yaw.get());
            row.append_text(":");
        } else {
            row.append_text("-:-:");
        }
    }
    animations(row, p);
    if row.fits() && p.ground.get() >= 0 {
        row.key_indexed("j", u32::from(frame.slot.at(i)));
        milli(row, p.lift.get());
        row.append_text(":");
        row.append_int(i32::from(p.ground.get()));
    }
}

/// The missing camera marker still precedes all six numeric fields.
pub fn write(row: &mut Row, frame: &Trace) {
    row.u64("seq", frame.seq.get());
    row.u64("tick", frame.tick.get());
    let kind = if frame.kind.get() == 2 {
        "mid"
    } else if frame.kind.get() != 0 {
        "render"
    } else {
        "step"
    };
    row.text("kind", kind);
    row.i64("us", frame.us.get());
    row.i64("pus", frame.present_us.get());
    row.ctext("m", control_arm::name(i32::from(frame.mode.get())));
    row.fixed("s", f64::from(frame.s_world.get()), 4);
    row.fixed("sc", f64::from(frame.s_camera.get()), 4);
    row.int("walk", i32::from(frame.walking.get()));
    row.key("cam");
    row.append_text(if frame.cam_ok.get() != 0 { "" } else { "-" });
    point(row, frame.cam.get());
    row.append_text(",");
    point(row, frame.fwd.get());
    let mut i = 0;
    while i < usize::from(frame.people.get()) && row.fits() {
        person(row, frame, i);
        i += 1;
    }
}
