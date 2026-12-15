//! Part zero summarizes the run. Other parts report one category and consume only its peaks.
use x4::Row;
use x4::c::c_char;

use super::c_api as c;
use super::category::{COUNT, LAST};

/// Write each duration as the latest sample, the integer mean, and the maximum.
fn time(row: &mut Row, key: &str, now: u64, sum: u64, count: u64, max: u64) {
    row.u64(key, now).append_text("/").append_u64(sum.checked_div(count).unwrap_or(0));
    row.append_text("/").append_u64(max);
}

/// Report the active generation and the four object categories after the two camera categories.
fn totals(row: &mut Row) {
    row.int("armed", c::armed.get()).int("valid", c::valid.get());
    row.u64("frames", c::frame(0));
    row.append_text("/").append_u64(c::frame(1));
    row.append_text("/").append_u64(c::frame(2));
    row.u64("measured", c::measured.get()).u64("clock_stalls", c::clock_stalls.get());
    row.fixed("adv_sum_x1000", c::advance.get() * 1000.0, 0);
    row.u64("samples", c::samples.get()).u64("sample_fail", c::sample_fail.get());
    row.u64("no_zone", c::no_zone.get());
    row.uint("objs", c::objects()).uint("objs_max", c::objects_max.get());
    row.uint("tracked", c::tracked(2));
    for i in 3..COUNT {
        row.append_text("/").append_uint(c::tracked(i));
    }
    row.u64("capped", c::capped.get()).u64("reparented", c::reparented.get());
    row.u64("bank_changed", c::bank_changed.get());
    row.u64("zones", c::zones_seen.get()).append_text("/").append_u64(c::zones_far.get());
    time(
        row,
        "sample_us",
        c::sample_us.get(),
        c::sample_us_sum.get(),
        c::samples.get(),
        c::sample_us_max.get(),
    );
    time(
        row,
        "frame_us",
        c::frame_us.get(),
        c::frame_us_sum.get(),
        c::frame_calls.get(),
        c::frame_us_max.get(),
    );
    row.u64("shots_out", c::shots_out.get());
}

/// Preserve the three drawing peaks if any field, bin, or terminator would be lost.
fn category(row: &mut Row, index: u32) -> i32 {
    let k = c::category_at(index);
    row.ctext("cat", c::name(index));
    row.u64("n", k.frames.get());
    row.append_text("/").append_u64(k.still_frames.get());
    row.append_text("/").append_u64(k.n.get());
    row.append_text("/").append_u64(k.still.get());
    row.append_text("/").append_u64(k.back.get());
    row.append_text("/").append_fixed(k.err2.get() * 1e6, 0);
    row.append_text("/").append_fixed(k.share_max.get() * 1000.0, 0);
    row.append_text("/").append_fixed(k.m_max.get() * 1000.0, 0);
    row.append_text("/").append_fixed(k.mrad_max.get() * 1000.0, 0);
    row.key("hist");
    if !row.fits() {
        return 0;
    }
    for i in 0..=LAST {
        if i != 0 {
            row.append_text(",");
        }
        row.append_u64(k.hist.at(i));
        if !row.fits() {
            return 0;
        }
    }
    k.clear_peaks();
    row.length()
}

/// An invalid part leaves even the first byte of the destination untouched.
pub fn status(out: *mut c_char, capacity: usize, part: u32) -> i32 {
    if part > COUNT {
        return 0;
    }
    let mut row = Row::begin_c(out, capacity);
    if part == 0 {
        totals(&mut row);
        row.end()
    } else {
        category(&mut row, part - 1)
    }
}
