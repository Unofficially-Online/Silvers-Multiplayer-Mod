//! X4's test for a completely recharged shield at a time, with the getters' arithmetic: double where they compute in
//! double, float where they compute in float, each operation and its operand order as C's (no fused multiply-add).

/// The smallest maximum (and the closest value to it) X4's getters treat as non-zero.
const VALUE_EPSILON: f64 = 1e-7;
/// The smallest recharge per second X4's getters treat as recharging (C's float literal, kept as written).
#[allow(clippy::excessive_precision)]
const RATE_EPSILON: f32 = 9.99999975e-05;

/// What the shield's stored fields and modifiers are (bits as the group holds them).
pub struct Shield {
    /// Stored value.
    pub value: f64,
    /// Game time of the last change.
    pub changed: f64,
    /// Unmodified maximum.
    pub maximum: f64,
    /// Recharge delay.
    pub delay: f64,
    /// Recharge rate per generator.
    pub rate: f32,
    /// Recharge factor.
    pub factor: f32,
    /// Generators of the group.
    pub generators: u64,
    /// The three modifier factors: maximum, delay, rate.
    pub modifiers: [f32; 3],
}

/// The maximum when X4's getter would find the shield full at `now` (it then writes value = maximum, time = 0).
/// None when it would not or a value is NaN (C's shield_full_at operation for operation, its `!(a >= b)` kept).
#[allow(clippy::neg_cmp_op_on_partial_ord)]
pub fn full_at(shield: &Shield, now: f64) -> Option<f64> {
    let max = f64::from(shield.modifiers[0]) * shield.maximum;
    if !(max.abs() >= VALUE_EPSILON) {
        return None;
    }
    // Already full: the value is the maximum whatever the changed time; the first hit overwrites it.
    if (shield.value - max).abs() < VALUE_EPSILON {
        return Some(max);
    }
    if !((shield.value - max).abs() >= VALUE_EPSILON) {
        return None;
    }
    let wait = if shield.generators != 0 {
        (f64::from(shield.modifiers[1]) * shield.delay) / (shield.generators as i64 as f64)
    } else {
        0.0
    };
    let ready = shield.changed + wait;
    if !(now > ready) {
        return None;
    }
    let mut per = shield.rate;
    if shield.generators != 0 {
        per /= shield.generators as f32;
    }
    per = per * shield.factor * shield.modifiers[2];
    if !(per.abs() >= RATE_EPSILON) {
        return None;
    }
    if !(now >= (max - shield.value) / f64::from(per) + ready) {
        return None;
    }
    Some(max)
}
