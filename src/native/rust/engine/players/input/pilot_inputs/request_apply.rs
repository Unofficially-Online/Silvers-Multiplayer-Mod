//! Only a current Steering request for a driven slot can receive a substituted value.
use x4::{Address, lockstep};

use super::c_api::{self as c, Request};
use super::targets_compute;
use super::types::DOMAIN;
use super::x4_needs as game;

/// Retain the double's exact bits in the receipt, and count the applied request before calling X4.
fn account(i: usize, group: u32, axis: u32, value: f64, forced: bool) {
    let stream = group.wrapping_mul(3).wrapping_add(axis);
    let mix =
        lockstep::seed(DOMAIN, c::frame_tick.get(), c::saved_id(i), u64::from(stream), value.to_bits(), 0);
    c::slot_applied(i, group);
    c::frame_applied();
    c::count_applied();
    c::frame_mix(mix as i64);
    c::add_mix(mix as i64);
    if forced {
        c::count_forced();
    }
}

/// The first matching solver owns the outcome, even when its agent or limits have since changed.
fn substitute(object: Address, group: u32, axis: u32) -> Option<f64> {
    let solver = game::request_solver(object, group);
    let mut index = 0;
    while index < c::slot_count.get() as usize {
        let i = index;
        index += 1;
        if c::driving(i) == 0 || c::slot_solver(i) != solver {
            continue;
        }
        if game::solver(c::slot_agent(i)) != Some(solver) {
            return None;
        }
        let Some(limits) = game::limits(c::slot_agent(i)).filter(targets_compute::limits_valid) else {
            c::count_bad_limits();
            return None;
        };
        let mut forced = false;
        let target = targets_compute::target(c::slot_record(i), &limits, group, axis, || forced = true);
        let chosen = f64::from(target);
        account(i, group, axis, chosen, forced);
        return Some(chosen);
    }
    None
}

/// Native ownership wins before the live and site checks. Forward exactly once, including rejected calls.
pub fn dispatch(request: Request, caller: usize) -> usize {
    if let Some(result) = request.native() {
        return result;
    }
    let (mut group, mut expected) = (0, 0);
    if c::live() == 0 || c::site(caller, &mut group, &mut expected) == 0 {
        return request.call(request.value);
    }
    c::enter_request();
    c::count_request();
    let mut chosen = request.value;
    if request.axis == expected as i32 && c::frame_tick.get() == c::issued() {
        chosen = substitute(request.object(), group, expected).unwrap_or(chosen);
    }
    let result = request.call(chosen);
    c::leave_request();
    result
}
