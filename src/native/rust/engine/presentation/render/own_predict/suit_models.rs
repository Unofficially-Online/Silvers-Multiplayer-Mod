//! Optionally keep one model bank for ships and another for the pilot's spacesuit.
use super::slot::{Models, Slot};
use super::state::STATE;
use super::types::{AXES, AxisModel, CommandModel, RateModel};
use super::{axes_compute, command_compute, rates_compute};

/// Use the same model and lead in both classes.
pub const LEAD: i32 = 0;
/// Ramp the visible lead to zero in a suit.
pub const OFF: i32 = 1;
/// Learn each class independently.
pub const REFIT: i32 = 2;
/// The status row uses the option strings.
pub const NAMES: [&str; 3] = ["lead", "off", "refit"];

/// Reject an unsupported value or an attempt to change a live prediction rule.
pub fn set(mode: i32) -> bool {
    if !(LEAD..=REFIT).contains(&mode) {
        return false;
    }
    if STATE.arming.armed.get() != 0 {
        return STATE.suit_mode.get() == mode;
    }
    STATE.suit_mode.set(mode);
    true
}

/// Save the old bank before restoring the other class or initializing its models on first use.
fn swap(
    other: &mut Models,
    command: &mut CommandModel,
    axis: &mut [AxisModel; AXES],
    rate: &mut [RateModel; AXES],
) {
    let saved = Models { command: *command, axis: *axis, rate: *rate, valid: 1 };
    if other.valid != 0 {
        *command = other.command;
        *axis = other.axis;
        *rate = other.rate;
    } else {
        command_compute::reset(command);
        for i in 0..AXES {
            axes_compute::reset(&mut axis[i]);
            rates_compute::reset(&mut rate[i]);
        }
    }
    *other = saved;
}

/// A missing view still allows an object class change. Only a sampled step counts as flight.
pub fn sample(p: &mut Slot, sampled: bool, flying_suit: bool) {
    if !p.object.is_null() {
        let suit = u32::from(flying_suit);
        if p.suit != suit {
            p.suit = suit;
            p.suit_swaps = p.suit_swaps.wrapping_add(1);
            if STATE.suit_mode.get() == REFIT {
                swap(&mut p.other, &mut p.command, &mut p.axis, &mut p.rate);
            }
        }
    }
    if sampled && p.suit != 0 {
        p.suit_ticks = p.suit_ticks.wrapping_add(1);
    }
}

#[cfg(test)]
/// Alternating classes must not discard the other prediction fit.
mod tests {
    use super::*;

    /// The ship and suit each regain their own learned command and axis response.
    #[test]
    fn restore_ship_and_suit() {
        let mut bank = Models::EMPTY;
        let mut other = Models::EMPTY;
        bank.command.samples = 1010;
        bank.axis[2].samples = 217;
        swap(&mut other, &mut bank.command, &mut bank.axis, &mut bank.rate);
        assert_eq!(bank.command.samples, 0);
        assert_eq!(bank.axis[2].samples, 0);
        bank.command.samples = 61;
        swap(&mut other, &mut bank.command, &mut bank.axis, &mut bank.rate);
        assert_eq!(bank.command.samples, 1010);
        assert_eq!(bank.axis[2].samples, 217);
        assert_eq!(other.command.samples, 61);
    }
}
