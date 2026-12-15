//! Distance attenuation uses the same four-point curve and arithmetic order as the sound update.
use x4::Address;
use x4::data::sound_definition::proposed::{CURVE, RANGE};

use super::types::POINTS;

/// The curve the update uses when a definition has no valid one.
const FALLBACK: [f32; 8] = [0.0, 1.0, 0.1, 0.2, 0.25, 0.05, 1.0, 0.0];

/// Interpolate a four-point curve. Invalid counts select the native fallback before reading any point.
pub fn curve(points: &[f32], range: f32, metres: f32) -> f32 {
    let p = if points.len() == FALLBACK.len() { points } else { &FALLBACK };
    if metres <= p[0] * range {
        return p[1];
    }
    for pair in p.windows(4).step_by(2) {
        let (x0, x1) = (pair[0] * range, pair[2] * range);
        if metres < x1 {
            if x1 > x0 {
                return pair[1] + (pair[3] - pair[1]) * (metres - x0) / (x1 - x0);
            }
            return pair[3];
        }
    }
    p[7]
}

/// Copy a bounded number of complete (distance, gain) pairs in one guarded read.
fn load(definition: Address, buffer: &mut [f32]) -> Option<usize> {
    let first = definition.offset(CURVE).read::<Address>()?;
    let last = definition.offset(CURVE + size_of::<Address>()).read::<Address>()?;
    let bytes = last.value().checked_sub(first.value())?;
    if first.is_null() || bytes == 0 || !bytes.is_multiple_of(size_of::<[f32; 2]>()) {
        return None;
    }
    let n = bytes / size_of::<f32>();
    first.read_slice(buffer.get_mut(..n)?).then_some(n)
}

/// A valid positive range is in kilometres. Preserve missing, infinite and unordered values.
pub fn effective(definition: Address, range: f32, gain: f32, metres: f32) -> f32 {
    let range = if range > 0.0 { range } else { definition.offset(RANGE).read().unwrap_or(range) };
    let mut points = [0.0; 2 * POINTS];
    let used = load(definition, &mut points).unwrap_or(0);
    if range > 0.0 && range.is_finite() {
        gain * curve(&points[..used], range * 1000.0, metres)
    } else {
        gain
    }
}
