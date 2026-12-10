//! The pins: X4's menu test, holomap Move and view bank refill as studied, and the holomap's Move slot pointing at
//! that Move; checked once.
use x4::{CText, image};

use super::c_api;
use super::mode_set::fail;
use super::state::STATE;
use x4::data;

/// Whether the pins hold (checked once, the function table filled when empty; a miss fails "pins") (uif_pins).
pub fn pins() -> bool {
    if STATE.pins_checked.get() == 0 {
        let ok = c_api::image_mapped()
            && x4::pin_ok(&data::ui::proposed::pin::IS_FULLSCREEN_MENU_DISPLAYED)
            && x4::pin_ok(&data::holo_map::proposed::function::MOVE)
            && x4::pin_ok(&data::camera::proposed::function::REFILL_VIEW_BANK)
            && move_slot_holds();
        if ok && c_api::functions_empty() {
            c_api::functions_fill();
        }
        STATE.pins_checked.set(if ok { 1 } else { -1 });
        if !ok {
            fail(CText::of(c"pins"));
        }
    }
    STATE.pins_checked.get() == 1
}

/// Whether U::HoloMap's Move slot (component Move, slot 674) holds X4's holomap Move.
fn move_slot_holds() -> bool {
    let entry = image::address(data::holo_map::global::HOLOMAP_VTABLE.rva)
        .offset(data::component::slot::MOVE.offset());
    c_api::sample_word(entry).is_some_and(|slot| {
        slot as usize == image::address(data::holo_map::proposed::function::MOVE.rva).value()
    })
}
