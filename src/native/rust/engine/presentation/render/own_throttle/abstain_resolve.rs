//! Why the setpoint does not drive the targeted speed and the throttle now.
use super::types::{
    ABSTAIN_ASSIST, ABSTAIN_AUTOPILOT, ABSTAIN_FLIGHT, ABSTAIN_HIGHWAY, ABSTAIN_MATCH, ABSTAINS, Bank, ZERO,
};

/// The abstain cause of a bank, ABSTAINS when the setpoint drives (othr_abstain).
pub fn abstain(b: &Bank) -> u32 {
    if b.flight == 0 {
        return ABSTAIN_FLIGHT;
    }
    if b.autopilot != 0 {
        return ABSTAIN_AUTOPILOT;
    }
    if b.match_speed != 0 {
        return ABSTAIN_MATCH;
    }
    if b.highway != 0 {
        return ABSTAIN_HIGHWAY;
    }
    // vfunc33 without flight assist: the strafe's z is the desired throttle; otherwise desired is the setpoint, or
    // one key step behind it (vfunc33 before the key step).
    if f64::from(b.linear_z).abs() >= ZERO
        && (f64::from(b.desired) - f64::from(b.linear_z)).abs() < 1e-6
        && (f64::from(b.desired) - f64::from(b.s)).abs() >= ZERO
    {
        return ABSTAIN_ASSIST;
    }
    ABSTAINS
}
