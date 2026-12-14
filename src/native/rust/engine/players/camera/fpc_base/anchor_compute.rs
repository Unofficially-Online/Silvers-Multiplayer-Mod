//! X4's seat anchor as a base pose: called inside an access-violation guard, accepted only when found and finite.
use core::ffi::c_int;

use x4::Address;
use x4::guard::{self, Filter};

use super::c_api;
use super::types::Pose;

/// X4's seat anchor of `component` relative to `parent` for `position` into `base` (identity's diagonal first);
/// true when found and finite. The caller holds the simulation's random word (fpcb_anchor).
pub fn anchor(component: Address, base: &mut Pose, parent: Address, position: &c_int) -> bool {
    *base = Pose::anchor_start();
    let found =
        guard::catch(Filter::AccessViolation, || c_api::seat_anchor(component, base, parent, position));
    match found {
        Ok(found) if found != 0 => base.0.iter().all(|value| value.is_finite()),
        _ => false,
    }
}
