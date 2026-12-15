//! Traffic distance decisions. The shared C hook collects latched points within the same sector.

/// Distance in the sector frame, using the same operation order as the simulation.
pub fn squared(x: f32, y: f32, z: f32) -> f32 {
    x * x + y * y + z * z
}

/// The traffic distance test includes the stock one percent margin.
pub fn near(best: f32, near2: f32) -> bool {
    best >= 0.0 && best <= near2 * 1.0201
}

/// A negative minimum means there was no matching view point.
pub fn answer(native: f32, best: f32, enabled: bool) -> f32 {
    if enabled && best >= 0.0 && best < native { best } else { native }
}

/// Check the distance, observe mode and the traffic margin at both sides of the threshold.
#[test]
fn observe_and_missing_points_preserve_the_camera_distance() {
    let d = squared(3.0, 4.0, 0.0);
    assert_eq!(d.to_bits(), 25.0_f32.to_bits());
    assert_eq!(answer(d, 4.0, false).to_bits(), d.to_bits());
    assert_eq!(answer(d, -1.0, true).to_bits(), d.to_bits());
    assert_eq!(answer(d, 4.0, true).to_bits(), 4.0_f32.to_bits());
    assert!(near(101.0, 100.0));
    assert!(!near(103.0, 100.0));
    assert!(!near(-1.0, 100.0));
}
