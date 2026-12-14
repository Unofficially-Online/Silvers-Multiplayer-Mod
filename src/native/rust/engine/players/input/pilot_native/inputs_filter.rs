//! (4) X4's three InputMapping dispatchers, entered through our patches and re-stated: every handler of the id in
//! turn, its successor taken before the call. While live a refused id runs none (logged), and X4's throttle
//! handlers run in a window or restated. Stock mode hands every input to pilot_stock.
use x4::Address;
use x4::data::input_mapping::proposed as ids;

use super::c_api::*;
use super::fire_latch::latch;
use super::handlers_apply::{
    action_stop, range_wheel, range_window, state_accel, state_reverse, state_window,
};
use super::ids_filter::blocked;
use super::nodes_find::{first, next};
use super::player_read::is_live;
use super::refusals_log::refuse;
use super::types::{KIND_ACTION, KIND_RANGE, KIND_STATE, MODE_STOCK};

/// STOP, restated when X4's own action handler would run it.
const ACTION_STOP: i32 = ids::ACTION_STOP as i32;
/// The first and last of the throttle states (ACCELERATE, DECELERATE, FULLFORWARD, FULLREVERSE).
const STATES_THROTTLE: core::ops::RangeInclusive<i32> =
    ids::STATE_ACCELERATE as i32..=ids::STATE_FULL_REVERSE as i32;
/// FULLFORWARD, run in a window.
const STATE_FULL_FORWARD: i32 = ids::STATE_FULL_FORWARD as i32;
/// FULLREVERSE, restated.
const STATE_FULL_REVERSE: i32 = ids::STATE_FULL_REVERSE as i32;
/// THROTTLE, run in a window.
const RANGE_THROTTLE: i32 = ids::RANGE_THROTTLE as i32;
/// MOUSEWHEEL, restated.
const RANGE_MOUSEWHEEL: i32 = ids::RANGE_MOUSEWHEEL as i32;

/// pnat_dispatch_action(map, id).
pub fn action(map: Address, id: i32) {
    count_dispatched(KIND_ACTION);
    if mode() == MODE_STOCK {
        stock_dispatch(KIND_ACTION, map, id, 0);
        return;
    }
    let Some((mut n, upper)) = first(map, id) else {
        return;
    };
    let live = is_live();
    let refused = live && blocked(KIND_ACTION, id);
    if refused && n != upper {
        refuse(KIND_ACTION, id, 1);
    }
    while n != upper {
        let following = next(n);
        let h = node_handler(n);
        if refused {
            // a refused id runs none of its handlers
        } else if live && id == ACTION_STOP && h == action_handler() {
            count_wrapped();
            action_stop(id);
        } else {
            call_action(h, id);
        }
        n = following;
    }
}

/// pnat_dispatch_state(map, id, active).
pub fn state(map: Address, id: i32, active: u8) {
    count_dispatched(KIND_STATE);
    if mode() == MODE_STOCK {
        stock_dispatch(KIND_STATE, map, id, u32::from(active != 0));
        return;
    }
    let Some((mut n, upper)) = first(map.offset(ids::STATES), id) else {
        return;
    };
    let live = is_live();
    let refused = live && blocked(KIND_STATE, id);
    if refused && n != upper {
        refuse(KIND_STATE, id, i32::from(active));
        latch(KIND_STATE, id, i32::from(active));
    }
    while n != upper {
        let following = next(n);
        let h = node_handler(n);
        if refused {
            // a refused id runs none of its handlers
        } else if live && STATES_THROTTLE.contains(&id) && h == state_handler_x4() {
            count_wrapped();
            if id == STATE_FULL_FORWARD {
                state_window(id, active);
            } else if id == STATE_FULL_REVERSE {
                state_reverse(id, active);
            } else {
                state_accel(id, active);
            }
        } else {
            call_state(h, id, active);
        }
        n = following;
    }
}

/// pnat_dispatch_range(map, id, value).
pub fn range(map: Address, id: i32, value: f32) {
    count_dispatched(KIND_RANGE);
    if mode() == MODE_STOCK {
        stock_dispatch(KIND_RANGE, map, id, value.to_bits());
        return;
    }
    let Some((mut n, upper)) = first(map.offset(ids::RANGES), id) else {
        return;
    };
    let live = is_live();
    let refused = live && blocked(KIND_RANGE, id);
    if refused && n != upper {
        let deflected = value.abs() >= 0.1;
        refuse(KIND_RANGE, id, if deflected { if value > 0.0 { 1 } else { -1 } } else { 0 });
        latch(KIND_RANGE, id, i32::from(value.abs() >= 0.1));
    }
    while n != upper {
        let following = next(n);
        let h = node_handler(n);
        if refused {
            // a refused id runs none of its handlers
        } else if live && (id == RANGE_THROTTLE || id == RANGE_MOUSEWHEEL) && h == range_handler_x4() {
            count_wrapped();
            if id == RANGE_THROTTLE {
                range_window(id, value);
            } else {
                range_wheel(id, value);
            }
        } else {
            call_range(h, id, value);
        }
        n = following;
    }
}
