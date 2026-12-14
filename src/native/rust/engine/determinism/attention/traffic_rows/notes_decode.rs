//! Restore the joining client's requested networks. The C scanner defines the accepted hex syntax.
use super::c_api::{self as c, Input};
use super::types::RECEIVED;

/// Publish the length only after the last separator. Earlier fields remain written on a failure.
pub fn restore(mut input: Input) -> bool {
    if !input.header() {
        return false;
    }
    if input.empty_marker() {
        c::received_count.set(0);
        return true;
    }
    let mut count = 0;
    while !input.done() {
        if count >= RECEIVED {
            return false;
        }
        let Some((zone, objects, mask)) = input.record() else {
            return false;
        };
        if zone == 0 || mask == 0 || objects > 64 {
            return false;
        }
        let entry = c::received(count);
        entry.zone.set(zone);
        entry.count.set(objects);
        entry.mask.set(mask);
        count += 1;
        if !input.separator() {
            return false;
        }
    }
    c::received_count.set(count as u32);
    true
}
