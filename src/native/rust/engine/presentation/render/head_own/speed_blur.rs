//! The native speed-blur block writes a single render value. Only the local Move should reach it.
//! The native stub takes the pause branch's destination for any other player.
use x4::patch::{self, CodePage, CodeWriter};
use x4::{Address, CText, image};

use super::c_api;
use super::camera_owner::reachable;
use super::state::STATE;
use super::types::PAGE_BYTES;

/// The block's first instruction, followed by the test and its conditional branch.
pub const SITE: u32 = super::x4_needs::speed_blur_site();
/// The call replaces the load and the first byte of the test.
pub const SITE_BYTES: usize = 5;
/// The render value shared by all Move calls.
pub const GLOBAL: u32 = super::x4_needs::speed_blur_global();
/// Position on the near page beyond the camera check.
pub const STUB: u32 = 0xa0;
/// The entire native filter including its jump to the end of the block.
pub const STUB_BYTES: usize = 64;

/// The stub writer includes the address of the aligned counter cell and the native pause target.
pub fn write(code: &mut CodeWriter<PAGE_BYTES>) -> bool {
    let mut bytes = [0; STUB_BYTES];
    c_api::blur_bytes(bytes.as_mut_ptr()) as usize == bytes.len() && code.copy(STUB, &bytes)
}

/// The overwritten portion of the pinned sequence.
fn original() -> [u8; SITE_BYTES] {
    core::array::from_fn(|i| c_api::blur_head_byte(i as u32))
}

/// Select the call only when its displacement fits the same bounds as the reset hook.
fn call(rel: i64) -> Option<[u8; SITE_BYTES]> {
    reachable(rel).then(|| patch::call_bytes(rel))
}

/// Install independently of the camera reset site. The shared byte checks report the exact failed pin.
pub fn arm(page: CodePage<PAGE_BYTES>) {
    if STATE.blur_installed.is_set() || c_api::blur_pins() == 0 {
        return;
    }
    let base = c_api::image_base();
    let rel = patch::rel32(image::address_in(base, SITE), page.address_at(STUB).expect("hown_page"));
    let Some(patch) = call(rel) else {
        STATE.blur_why.set(CText::of(c"reach"));
        return;
    };
    STATE.blur_patched.set(patch);
    c_api::blur_owner(Address::new(0));
    c_api::blur_clear();
    if !patch::swap_block(base, SITE, &original(), &patch) {
        STATE.blur_why.set(CText::of(c"cas"));
        return;
    }
    STATE.blur_installed.set(true);
    STATE.blur_why.set(CText::of(c"-"));
    c_api::blur_value_set(image::address_in(base, GLOBAL));
}

/// A changed installed site stops the gate.
pub fn intact(base: Address) -> bool {
    !STATE.blur_installed.is_set() || image::bytes_are_in(base, SITE, &STATE.blur_patched.get())
}

/// Clear the owner and return the five bytes only if the call still belongs to us.
pub fn restore(base: Address) {
    c_api::blur_owner(Address::new(0));
    if STATE.blur_installed.is_set() && patch::swap_block(base, SITE, &STATE.blur_patched.get(), &original())
    {
        STATE.blur_installed.set(false);
        c_api::blur_value_set(Address::new(0));
    }
}

#[cfg(test)]
/// Patch tests require no live game image.
mod tests {
    use super::*;

    /// Only the first five bytes become a call. The original test resumes at the branch.
    #[test]
    fn call_respects_reach_and_site_width() {
        assert_eq!(call(-3), Some([0xe8, 0xfd, 0xff, 0xff, 0xff]));
        assert!(call(i64::from(i32::MAX)).is_none());
        assert!(call(i64::from(i32::MIN)).is_none());
    }
}
