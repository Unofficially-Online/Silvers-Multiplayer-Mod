//! The held controls folded from a slot's stock records, and the command model's features from them.
use super::c_api::{self, FLAG_CURSOR, KIND_ACTION, KIND_RANGE, KIND_SPACE, KIND_STATE, WHEEL_RANGE_ID};
use super::channels_find;
use super::record::Record;
use super::slot::Held;
use super::types::{CURSOR, FEATURES, RANGES};

/// Folds one record's events in order into `held` (C's opred_fold): ranges and states are held, the wheel range
/// is an impulse of its own tick, actions and SPACE edges are counted; no cursor flag: zero cursor outputs.
pub fn fold(held: &mut Held, record: &Record, mut actions: Option<&mut u64>, mut edges: Option<&mut u64>) {
    let wheel = channels_find::index(c_api::replay_ranges(), WHEEL_RANGE_ID);
    if wheel >= 0 {
        held.range[wheel as usize] = 0.0;
    }
    for i in 0..record.count as usize {
        let event = &record.events[i];
        let id = u32::from(event.id);
        if event.kind == KIND_RANGE {
            let at = channels_find::index(c_api::replay_ranges(), id);
            if at >= 0 {
                let value = f32::from_bits(event.value);
                if value.is_finite() {
                    held.range[at as usize] = value;
                }
                continue;
            }
        }
        if event.kind == KIND_STATE {
            let at = channels_find::index(c_api::replay_states(), id);
            if at >= 0 {
                held.state[at as usize] = u8::from(event.value != 0);
                continue;
            }
        }
        if event.kind == KIND_ACTION {
            if let Some(count) = actions.as_deref_mut() {
                *count += 1;
            }
        } else if event.kind == KIND_SPACE
            && let Some(count) = edges.as_deref_mut()
        {
            *count += 1;
        }
    }
    let cursor_on = record.flags & FLAG_CURSOR != 0;
    for i in 0..CURSOR {
        held.cursor[i] = if cursor_on && record.cursor[i].is_finite() { record.cursor[i] } else { 0.0 };
    }
}

/// The command model's features of `held`: cursor, ranges, states (C's opred_features).
pub fn features(held: &Held, phi: &mut [f64; FEATURES]) {
    let (cursor, rest) = phi.split_at_mut(CURSOR);
    let (ranges, states) = rest.split_at_mut(RANGES);
    for (out, value) in cursor.iter_mut().zip(held.cursor) {
        *out = f64::from(value);
    }
    for (out, value) in ranges.iter_mut().zip(held.range) {
        *out = f64::from(value);
    }
    for (out, value) in states.iter_mut().zip(held.state) {
        *out = f64::from(value);
    }
}
