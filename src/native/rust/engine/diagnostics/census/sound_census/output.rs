//! Stable UI text. Each voice fits in full or is rolled back together with its separator.
use super::types::{Totals, Voice};
use x4::Row;

/// Encode the public name and numeric fields at their original precisions.
fn entry(row: &mut Row<'_>, voice: &Voice) {
    let end = voice.name.iter().position(|&c| c == 0).unwrap_or(voice.name.len());
    row.append_chars(&voice.name[..end])
        .append_text(":")
        .append_uint(u32::from(voice.dim))
        .append_text(":")
        .append_uint(voice.mode)
        .append_text(":")
        .append_hex(voice.flags)
        .append_text(":")
        .append_hex_u64(voice.emitter)
        .append_text(":")
        .append_fixed(f64::from(voice.gain), 4);
    for factor in [voice.att, voice.vol, voice.var, voice.fade] {
        row.append_text(":").append_fixed(f64::from(factor), 3);
    }
    row.append_text(":")
        .append_uint(u32::from(voice.filter))
        .append_text(":")
        .append_fixed(f64::from(voice.pos), 0)
        .append_text(":")
        .append_fixed(f64::from(voice.eff), 4);
}

/// The complete header and class list are required, even when none of the voices fits.
pub fn format(row: &mut Row<'_>, totals: &Totals, counts: &[u32], classes: &[f32], voices: &[Voice]) -> i32 {
    row.uint("n", totals.walked)
        .uint("play", totals.playing)
        .uint("s2", counts[0])
        .uint("s3", counts[1])
        .uint("bad", totals.bad)
        .key("cls");
    if !row.fits() {
        return 0;
    }
    for (i, &value) in classes.iter().enumerate() {
        row.append_text(if i == 0 { "" } else { "," }).append_general(f64::from(value), 3);
        if !row.fits() {
            return 0;
        }
    }
    row.key("v");
    if !row.fits() {
        return 0;
    }
    for (i, v) in voices.iter().enumerate() {
        let mark = row.mark();
        row.append_text(if i == 0 { "" } else { ";" });
        entry(row, v);
        if !row.keep_whole_or_clear(mark, 0) {
            break;
        }
    }
    row.length()
}
