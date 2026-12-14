//! The original's test, read before it runs (C's nrw_read_before): RefreshFromPathingState refreshes when the
//! thread's game time is past the controller's stamp and the read selector is not the bank it last refreshed
//! from.
use x4::Address;
use x4::data::{component, navigation_controller};

use super::types::Before;

/// What the original's test sees at `nav` (a navigation controller; NULL: not read) for selector `sel` and
/// the thread's time; plain reads of the controller's words, as the original makes them next.
pub fn read_before(nav: Address, sel: u32, have_now: bool, now: f64) -> Before {
    let mut before = Before { sel, have_now: i32::from(have_now), now, ..Before::default() };
    if nav.is_null() {
        return before;
    }
    before.stamp = nav.offset(navigation_controller::proposed::REFRESHED_TIME).load_plain::<f64>();
    before.cursor = nav.offset(navigation_controller::REFRESHED_BANK).load_plain::<u32>();
    let owner = nav.offset(navigation_controller::OWNER).load_plain::<Address>();
    if !owner.is_null() {
        before.owner = owner.offset(component::RUNTIME_ID.offset).load_plain::<u64>();
    }
    before.ok = 1;
    before.refresh = i32::from(have_now && now > before.stamp && sel != before.cursor);
    before
}
