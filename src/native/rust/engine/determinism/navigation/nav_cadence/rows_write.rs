//! The NAV_CADENCE status row and the NAV_CADENCE_ROW state rows, byte for byte as the C writes them.
use core::ffi::c_int;

use x4::{Ordering, Row, gate};

use super::sites_read::read_site;
use super::state::{Deadlines, STATE};
use super::types::{Counts, RING, mode};

/// Bytes of one group's counts text (C's `char groups[4][200]`).
const GROUP_BYTES: usize = 200;
/// Hex digits of one site's two bytes.
const SITE_DIGITS: i32 = 4;
/// Hex digits of a behaviour RVA.
const BEHAVIOUR_DIGITS: i32 = 8;

/// The rows written so far (C's interlocked read of nav_cadence_rows).
pub fn read_count() -> i64 {
    STATE.rows.count.load(Ordering::SeqCst)
}

/// Row `index` of the `count` rows written (the caller checked `index < count`); an evicted row says evicted=1.
/// C's nav_cadence_row after its count check.
pub fn write_row(row: &mut Row<'_>, index: u64, count: i64) -> c_int {
    if count > RING as i64 && index < (count - RING as i64) as u64 {
        row.u64("index", index);
        row.text("evicted", "1");
        return row.end();
    }
    let entry = STATE.rows.ring.at((index % RING as u64) as usize);
    let r = &entry.state;
    row.u64("index", index);
    row.u64("tick", r.tick);
    row.uint("id", entry.actor);
    row.hex64("saved", entry.saved);
    row.int("attention", r.attention);
    row.uint("params_on", u32::from(r.params_on));
    row.hex64("params_due", r.params.to_bits());
    row.uint("probe", u32::from(r.probe_present));
    row.uint("probe_on", u32::from(r.probe_on));
    row.hex64("probe_due", r.probe.to_bits());
    row.uint("body", u32::from(r.body));
    row.uint("zone_scene", u32::from(r.zone_scene));
    row.hex_digits("behaviour", r.behaviour, BEHAVIOUR_DIGITS);
    row.uint("avoid", u32::from(r.avoid));
    row.end()
}

/// One group's counts as calls/refresh/now/mid/slow of the params block/... of the probe block (C's
/// nav_cadence_counts_text): the text's length.
pub fn write_counts(row: &mut Row<'_>, c: &Counts) -> c_int {
    row.append_u64(c.calls);
    for k in 0..2 {
        row.append_text("/");
        row.append_u64(c.refresh[k]);
        row.append_text("/");
        row.append_u64(c.now[k]);
        row.append_text("/");
        row.append_u64(c.mid[k]);
        row.append_text("/");
        row.append_u64(c.slow[k]);
    }
    row.length()
}

/// The mode's name in the status row.
fn mode_name(armed_mode: i32) -> &'static str {
    match armed_mode {
        mode::FAR => "far",
        mode::EVERY => "every",
        mode::OBSERVE => "observe",
        _ => "off",
    }
}

/// A deadline kind's frame counts as "pins/inits", 0/0 outside their tick.
fn write_frame(row: &mut Row<'_>, key: &str, d: &Deadlines) {
    let fresh = d.tick.get() == gate::tick();
    row.key(key);
    row.append_u64(if fresh { d.frame_pins.get() } else { 0 });
    row.append_text("/");
    row.append_u64(if fresh { d.frame_inits.get() } else { 0 });
}

/// The NAV_CADENCE status row (C's nav_cadence_status).
pub fn write_status(row: &mut Row<'_>) -> c_int {
    let fresh = STATE.tick.get() == gate::tick();
    let frame = STATE.frame.get();
    let total = STATE.total.get();
    let mut groups = [[0u8; GROUP_BYTES]; 4];
    let sources = [
        if fresh { frame[0] } else { Counts::ZERO },
        if fresh { frame[1] } else { Counts::ZERO },
        total[0],
        total[1],
    ];
    for (text, counts) in groups.iter_mut().zip(sources.iter()) {
        write_counts(&mut Row::begin(text), counts);
    }
    row.text("mode", mode_name(STATE.mode.get()));
    row.int("armed", STATE.active.load(Ordering::Relaxed));
    row.int("installed", STATE.installed.get());
    row.key("sites");
    for i in 0..4 {
        if i > 0 {
            row.append_text(":");
        }
        row.append_hex_digits(u32::from(read_site(i)), SITE_DIGITS);
    }
    let tick = STATE.tick.get();
    row.u64("frame", if tick == u64::MAX { 0 } else { tick });
    row.chars("fixture", &groups[0]);
    row.chars("other", &groups[1]);
    row.chars("total_fixture", &groups[2]);
    row.chars("total_other", &groups[3]);
    row.u64("first_now", STATE.first_now.get());
    row.u64("first_mid", STATE.first_mid.get());
    row.u64("unreadable", STATE.unreadable.get());
    row.int("restored", STATE.restored.get());
    row.ctext("stage", STATE.stage.get());
    row.i64("failures", STATE.failures.load(Ordering::Relaxed));
    let probe = &STATE.probe;
    row.int("probe_init", probe.armed.get());
    write_frame(row, "probe_frame", probe);
    row.u64("probe_pins", probe.pins.get());
    row.u64("probe_inits", probe.inits.get());
    row.uint("probe_ids", probe.count.get());
    row.u64("probe_unmapped", probe.unmapped.get());
    row.u64("probe_first", probe.first.get());
    let params = &STATE.params;
    row.int("params_init", params.armed.get());
    write_frame(row, "params_frame", params);
    row.u64("params_pins", params.pins.get());
    row.u64("params_inits", params.inits.get());
    row.uint("params_ids", params.count.get());
    row.u64("params_unmapped", params.unmapped.get());
    row.u64("params_first", params.first.get());
    row.u64("params_created", params.created.get());
    row.end()
}
