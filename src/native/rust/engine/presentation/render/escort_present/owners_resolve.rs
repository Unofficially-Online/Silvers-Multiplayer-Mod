//! The two answers X4 gets through the near page's stubs: yes for an escort, else X4's own answer.
use x4::data::component;
use x4::{Address, Ordering, image};

use super::c_api;
use super::escorts_find::is_escort;
use super::state::STATE;
use super::types::{OwnTest, REL_TRAMPOLINE};

/// The UI's "own property" test (X4 jumps here from the test's entry): yes for an escort, else X4's own answer
/// through the trampoline, or a C test's stand-in (esc_rel_own).
pub extern "C" fn rel_own(component: Address) -> u8 {
    if is_escort(component) {
        STATE.rel_hits.fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    let test = match STATE.rel_test.get() {
        Some(stand_in) => stand_in,
        None => {
            let page = STATE.page.get().expect("esc_page");
            let trampoline = page.address_at(REL_TRAMPOLINE).expect("esc_page trampoline");
            trampoline.as_c_fn::<OwnTest>().expect("esc_page trampoline")
        }
    };
    test(component)
}

/// The map colour's "the player faction owns it" test (its two calls come here): yes for an escort, else X4's own
/// function, or a C test's stand-in (esc_map_own).
pub extern "C" fn map_own(component: Address) -> u8 {
    if is_escort(component) {
        STATE.map_hits.fetch_add(1, Ordering::SeqCst);
        return 1;
    }
    let test = match STATE.owned_test.get() {
        Some(stand_in) => stand_in,
        None => image::address_in(c_api::image_base(), component::proposed::function::IS_PLAYER_PROPERTY.rva)
            .as_c_fn::<OwnTest>()
            .expect("is_player_property"),
    };
    test(component)
}
