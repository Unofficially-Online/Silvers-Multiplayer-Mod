//! The entry hooked: the pins (the function, its first instruction, its five UI calls, one 16-byte block), the
//! stub and the trampoline on the module's near page, then the entry's jump by one 16-byte compare-and-swap.
use x4::hook::Code;
use x4::patch;
use x4::{Address, CText, Ordering, data, image};

use super::c_api::{self, LocationFn};
use super::drag_set::clear;
use super::state::STATE;
use super::types::{ENTRY_BYTES, STUB, TRAMPOLINE, WRITTEN};

/// The location function's five calls, by the UI and the map, in C's order (odrag_callers).
const CALLERS: [u32; 5] = [
    data::ui::proposed::GET_NUM_ORDER_LOCATION_DATA_LOCATION_CALL,
    data::ui::proposed::GET_ORDER_LOCATION_DATA_LOCATION_CALL,
    data::universe_map_behavior::proposed::FOCUS_ORDER_LOCATION_CALL,
    data::universe_map_behavior::proposed::DRAW_ORDER_LOCATION_CALL,
    data::ui::proposed::MAP_ORDER_MOUSE_OVER_LOCATION_CALL,
];
/// `call rel32`.
const CALL: u8 = 0xe8;

/// The location function's 9.00 RVA.
fn location_rva() -> u32 {
    data::order::proposed::function::DEFINITION_LOCATION.rva
}

/// The pinned function and its five calls (odrag_pins).
pub fn pins() -> bool {
    let base = c_api::image_base();
    if base.is_null()
        || c_api::location_pin_holds() == 0
        || !image::bytes_are_in(base, location_rva(), &c_api::entry_head())
    {
        return false;
    }
    for caller in CALLERS {
        let call = image::bytes_in::<ENTRY_BYTES>(base, caller);
        let rel = i32::from_le_bytes([call[1], call[2], call[3], call[4]]);
        if call[0] != CALL || image::rel(caller + ENTRY_BYTES as u32, rel) != location_rva() {
            return false;
        }
    }
    let entry = image::rva(location_rva());
    ((entry + 4) & !15) == (entry & !15)
}

/// The reason arming stopped; always false.
fn refuse(why: CText) -> bool {
    STATE.why.set(why);
    false
}

/// gate.order_drag_arm(): true when the entry is hooked (or was) (odrag_arm).
pub fn arm() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if !pins() {
        return refuse(CText::of(c"pins"));
    }
    if STATE.page.get().is_null() {
        STATE.page.set(c_api::alloc_page());
    }
    let Some(page) = c_api::page() else {
        return refuse(CText::of(c"page"));
    };
    let base = c_api::image_base();
    let entry = image::address_in(base, location_rva());
    let written = page.write(|code| {
        code.fill_int3(0, WRITTEN)
            && code.jump(STUB, Code::of::<LocationFn>(c_api::location_hook))
            && code.copy(TRAMPOLINE, &c_api::entry_head())
            && code.jump_back(TRAMPOLINE + ENTRY_BYTES as u32, entry.offset(ENTRY_BYTES))
    });
    if !written {
        return refuse(CText::of(c"protect"));
    }
    clear();
    STATE.drawn.store(0, Ordering::SeqCst);
    let stub: Address = page.address_at(STUB).expect("the stub's place");
    STATE.patched.set(patch::jump_bytes(patch::rel32(entry, stub)));
    if !patch::swap_block(base, location_rva(), &c_api::entry_head(), &STATE.patched.get()) {
        return refuse(CText::of(c"entry"));
    }
    STATE.installed.set(1);
    STATE.why.set(CText::of(c"-"));
    true
}
