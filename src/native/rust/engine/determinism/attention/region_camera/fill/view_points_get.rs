//! The view points the fill serves (C's rc_view_point, rc_fill_zone_takes): a latched view point checked against
//! its ID, and whether a zone takes field objects as view point 1's does in X4's render pass.
use x4::Address;
use x4::data::{class_id, component};

use super::super::c_api::{view_count, view_id, view_point_object};
use super::super::standin_answers_get::is_class;
use super::super::types::STANDINS;

/// The lowest attention at which a zone takes field objects.
const ATTENTION_TAKES: i32 = 8;

/// A zone takes field objects: not a highway, attention >= 8 (guarded read; C's rc_fill_zone_takes).
pub fn zone_takes(zone: Address) -> bool {
    !zone.is_null()
        && !is_class(zone, class_id::proposed::HIGHWAY)
        && zone
            .offset(component::ATTENTION.offset)
            .read::<i32>()
            .is_some_and(|attention| attention >= ATTENTION_TAKES)
}

/// View point `i` of the latch (1..view_count - 1) while its ID (+8) is still the latched one; NULL when gone.
pub fn view_point(i: u32) -> Address {
    let p = if i < view_count() && (i as usize) < STANDINS { view_point_object(i) } else { Address::NULL };
    if !p.is_null() && p.offset(component::RUNTIME_ID.offset).read::<u64>() == Some(view_id(i)) {
        p
    } else {
        Address::NULL
    }
}
