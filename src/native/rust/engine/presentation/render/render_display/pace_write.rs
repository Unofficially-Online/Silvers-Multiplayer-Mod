//! Build the presentation pacing row and its two independently bounded continuations.
use x4::{CText, Row, math};

use super::types::{BINS, MID, Pace, RENDER, STEP};
use super::{c_api as c, pace_measure};

/// Return the selected bin's midpoint in thousandths of a step.
pub fn percentile(histogram: &[u64], n: u64, permille: u32) -> u32 {
    if n == 0 {
        return 0;
    }
    let want = (n.wrapping_mul(u64::from(permille)).wrapping_add(999) / 1000).max(1);
    let mut seen = 0u64;
    let mut index = BINS;
    for (i, &count) in histogram.iter().enumerate() {
        seen = seen.wrapping_add(count);
        if seen >= want {
            index = i;
            break;
        }
    }
    ((2 * index + 1) * 1000 / 64) as u32
}

/// Write the tenth, fiftieth and ninetieth percentiles with the same separators as C.
fn distribution(row: &mut Row, hist: &[u64], stat: &Pace) {
    row.append_uint(percentile(hist, stat.n.get(), 100));
    row.append_text("/");
    row.append_uint(percentile(hist, stat.n.get(), 500));
    row.append_text("/");
    row.append_uint(percentile(hist, stat.n.get(), 900));
}

/// Append one complete set of statistics, including the leading field separator.
pub fn part(stat: &Pace, prefix: CText, out: &mut [u8]) -> i32 {
    let n = if stat.n.get() != 0 { stat.n.get() as f64 } else { 1.0 };
    let mean = stat.sum_a.get() / n;
    let var = stat.sum_a2.get() / n - mean * mean;
    let mut row = Row::continue_at(out);
    row.key_join_ctext(prefix, "n");
    row.append_u64(stat.n.get());
    row.key_join_ctext(prefix, "int_x1000");
    row.append_fixed(1000.0 * stat.sum_i.get() / n, 0);
    row.key_join_ctext(prefix, "adv_mean_x1000");
    row.append_fixed(1000.0 * mean, 0);
    row.key_join_ctext(prefix, "adv_x1000");
    distribution(&mut row, &stat.hist_a.load(), stat);
    row.key_join_ctext(prefix, "adv_sd_x1000");
    row.append_fixed(1000.0 * math::sqrt(if var > 0.0 { var } else { 0.0 }), 0);
    row.key_join_ctext(prefix, "speed_x1000");
    distribution(&mut row, &stat.hist_r.load(), stat);
    row.key_join_ctext(prefix, "judder_x1000");
    row.append_fixed(1000.0 * math::sqrt(stat.sum_j2.get() / n), 0);
    row.key_join_ctext(prefix, "stalls");
    row.append_u64(stat.stalls.get());
    row.end()
}

/// Convert each kind independently, reading the counter frequency after its late word.
fn micros(kind: i32) -> i64 {
    pace_measure::late(kind).wrapping_mul(1_000_000) / c::freq()
}

/// A zero-length continuation discards the whole result and prevents a second attempt.
fn append(row: &mut Row, stat: &Pace, prefix: CText) -> bool {
    let mut result = 0;
    row.write_part(|out| {
        result = part(stat, prefix, out);
        result
    });
    result != 0
}

/// Append the active clock, changes, frame counts and RMS judder in thousandths of a step.
fn best(row: &mut Row) {
    row.key("best");
    row.append_int(c::best_pick());
    row.append_text("/");
    row.append_u64(c::best_switches.get());
    for count in c::best_frames.get() {
        row.append_text("/");
        row.append_u64(count);
    }
    for ms in c::best_ms.get() {
        row.append_text("/");
        row.append_fixed(1000.0 * math::sqrt(if ms > 0.0 { ms } else { 0.0 }), 0);
    }
}

/// The caller holds the queue lock from before row initialization through window reset.
pub fn status(row: &mut Row) -> i32 {
    row.ctext("clock", c::clock_name(c::clock_mode.get()));
    row.u64("dropped", c::dropped.get());
    row.u64("unpaired", c::unpaired.get());
    row.u64("gaps", c::gaps.get());
    row.u64("overflow", c::overflow.get());
    row.key("auto");
    row.append_int(c::auto_behind.get());
    row.append_text("/");
    row.append_u64(c::auto_switches.get());
    row.append_text("/");
    row.append_u64(c::auto_smooth_frames.get());
    row.append_text("/");
    row.append_u64(c::auto_frames.get());
    row.key("late_us");
    row.append_i64(micros(STEP));
    row.append_text("/");
    row.append_i64(micros(RENDER));
    row.append_text("/");
    row.append_i64(micros(MID));
    if row.fits() && append(row, c::run(), CText::of(c"")) && append(row, c::window(), CText::of(c"w_")) {
        if c::clock_mode.get() == super::types::BEST {
            best(row);
        }
        if row.fits() { row.length() } else { 0 }
    } else {
        0
    }
}
