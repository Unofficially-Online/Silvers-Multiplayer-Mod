//! The install, with the conversation owners' arming before the first tick: the pins, our page (stub and
//! trampoline), the entry's jump swapped in.
use x4::patch::{self, CodePage};
use x4::{Address, Ordering, data, image};

use super::c_api;
use super::pins_verify::verify_pins;
use super::state::{STATE, set_why};
use super::stubs_encode::encode_jump;
use super::types::{HEAD, PAGE_BYTES, PATCHED, STUB, TRAMPOLINE};

/// The farthest a page may lie from the entry, either way (C's `d > INT32_MIN / 2 && d < INT32_MAX / 2`).
const REACH: i64 = (i32::MAX / 2) as i64;

/// 1 hooked (cvc_install); when it fails, the state's why says why.
pub fn install() -> bool {
    if STATE.installed.get() != 0 {
        return true;
    }
    if !verify_pins() {
        set_why(c"pins");
        return false;
    }
    let page = match STATE.page.get() {
        Some(page) => page,
        None => {
            let found = page_find();
            STATE.page.set(found);
            let Some(page) = found else {
                set_why(c"page");
                return false;
            };
            page
        }
    };
    let entry = entry_address();
    let head = c_api::head();
    let hook = c_api::cancel_hook();
    let written = page.write(|writer| {
        writer.fill_int3(0, PAGE_BYTES as u32)
            && writer.copy(STUB, &encode_jump(hook.value()))
            && writer.copy(TRAMPOLINE, &head)
            && writer.copy(TRAMPOLINE + HEAD as u32, &encode_jump(entry.offset(HEAD).value()))
    });
    if !written {
        set_why(c"page");
        return false;
    }
    let stub = page.address_at(STUB).expect("cvc_page stub");
    let patched: [u8; PATCHED] = patch::jump_bytes(patch::rel32(entry, stub));
    STATE.patched.set(patched);
    for counter in [&STATE.passed, &STATE.refused, &STATE.kept, &STATE.sent] {
        counter.store(0, Ordering::SeqCst);
    }
    super::dialog_apply::reset();
    let expected: [u8; PATCHED] = [head[0], head[1], head[2], head[3], head[4]];
    if !c_api::swap_entry_bytes(&expected, &patched) {
        set_why(c"entry");
        return false;
    }
    let dialog = image::address_in(c_api::image_base(), super::x4_needs::DIALOG);
    STATE.handler.set(if c_api::dialog_pin() != 0 { dialog.as_c_fn() } else { None });
    STATE.installed.set(1);
    set_why(c"-");
    true
}

/// The entry in the image (C's X4P(CVC_ENTRY)).
pub fn entry_address() -> Address {
    image::address_in(c_api::image_base(), c_api::entry_rva())
}

/// A page within a 32-bit jump of the entry, for the stub and the trampoline (cvc_alloc_page: 64 KiB steps
/// around the entry, below first, up to 0x70000000; a page too far is released).
fn page_find() -> Option<CodePage<PAGE_BYTES>> {
    let entry = entry_address();
    CodePage::<PAGE_BYTES>::near(&data::conversation_manager::proposed::function::CANCEL, |page| {
        let start = page.address_at(0).map_or(0, |at| at.value());
        let d = (start as i64).wrapping_sub(entry.value() as i64);
        d > -REACH - 1 && d < REACH
    })
}
