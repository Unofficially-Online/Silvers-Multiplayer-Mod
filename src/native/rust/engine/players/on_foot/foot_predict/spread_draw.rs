//! Divide a recorded turn over the local walking pictures. The path keeps its full endpoint.
use super::c_api;
use super::types::Spread;

/// Round the mean of the last four complete intervals up, limiting an isolated delay.
fn interval(s: &mut Spread) {
    if s.pictures != 0 {
        s.recent[s.at as usize] = s.pictures.min(s.expected.wrapping_mul(2));
        s.at = (s.at + 1) % 4;
    }
    let mut total = 0u32;
    let mut n = 0u32;
    for pictures in s.recent {
        if pictures != 0 {
            total = total.wrapping_add(pictures);
            n += 1;
        }
    }
    s.expected = if n == 0 { 1 } else { total.div_ceil(n) };
    s.pictures = 0;
}

/// Retain a stopped axis's remaining slices. On a reversal add the signed turn to the remainder.
fn add_turn(s: &mut Spread, turn: &[f64; 2]) {
    s.was_active = s.active;
    s.active = i32::from(s.left != [0.0; 2] || *turn != [0.0; 2]);
    for (axis, &angle) in turn.iter().enumerate() {
        if angle != 0.0 {
            s.left[axis] += angle;
            s.parts[axis] = s.expected;
        }
    }
}

/// Start a complete prediction with the final input's actual clamped turn.
pub fn begin(s: &mut Spread, turn: &[f64; 2]) {
    if s.pictures != 0 {
        match s.pictures.cmp(&s.expected) {
            core::cmp::Ordering::Less => c_api::spread_early(),
            core::cmp::Ordering::Greater => c_api::spread_late(),
            core::cmp::Ordering::Equal => {}
        }
    }
    interval(s);
    if s.left != [0.0; 2] {
        c_api::spread_carried();
    }
    add_turn(s, turn);
}

/// The final picture leaves exactly zero remainder, regardless of rounding.
fn advance(s: &mut Spread) -> bool {
    s.pictures = s.pictures.wrapping_add(1);
    if s.left == [0.0; 2] {
        return false;
    }
    for (left, parts) in s.left.iter_mut().zip(&mut s.parts) {
        if *parts != 0 {
            *left = if *parts == 1 { 0.0 } else { *left - *left / f64::from(*parts) };
            *parts -= 1;
        }
    }
    true
}

/// Spend one share per picture, never on a second read of the pose.
pub fn picture(s: &mut Spread) {
    if advance(s) {
        c_api::spread_picture();
    }
}

#[cfg(test)]
mod tests {
    use super::{Spread, add_turn, advance, interval};

    /// Vary the cadence, then reverse yaw while pitch finishes its existing slices.
    #[test]
    fn reversals_and_extra_pictures() {
        let mut s = Spread::ZERO;
        interval(&mut s);
        assert_eq!(s.expected, 1);
        for _ in 0..6 {
            for _ in 0..4 {
                assert!(!advance(&mut s));
            }
            interval(&mut s);
        }
        assert_eq!(s.expected, 4);
        add_turn(&mut s, &[4.0, -2.0]);
        assert!(advance(&mut s));
        assert_eq!(s.left, [3.0, -1.5]);
        interval(&mut s);
        add_turn(&mut s, &[-4.0, 0.0]);
        assert_eq!(s.left, [-1.0, -1.5]);
        assert_eq!(s.parts[1], 3);
        for _ in 0..4 {
            advance(&mut s);
        }
        assert_eq!(s.left, [0.0; 2]);
        assert!(!advance(&mut s));
    }
}
