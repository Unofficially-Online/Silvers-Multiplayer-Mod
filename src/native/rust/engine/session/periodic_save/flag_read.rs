//! X4's compresssaves byte (C: periodic_save/c_kept_flag.h, psave_compress_flag): GameClass::Save reads
//! it with one rip-relative movzx, so that instruction's displacement locates it; a raw save clears it
//! around X4's save. A test may hand its own byte.
use x4::data::game_class::proposed::site::SAVE_COMPRESS_FLAG_READ_SITE;
use x4::{Address, image};

use super::state::STATE;

/// The read's form in GameClass::Save: movzx r14d, byte [rip+d32] (the 32-bit displacement follows).
const READ_FORM: [u8; 4] = [0x44, 0x0f, 0xb6, 0x35];
/// Bytes of that instruction (its displacement counts from its end).
const READ_LENGTH: usize = 8;

/// The byte's address: a test's own first; NULL without a verified image or where the read is not X4's form.
pub fn compress_flag() -> Address {
    let test = STATE.flag_test.get();
    if !test.is_null() {
        return test;
    }
    if Address::new(image::base() as usize).is_null() {
        return Address::NULL;
    }
    let rva = SAVE_COMPRESS_FLAG_READ_SITE.rva;
    if !image::bytes_are(rva, &READ_FORM) {
        return Address::NULL;
    }
    let read = image::address(rva);
    let displacement = read.offset(READ_FORM.len()).load_plain::<i32>();
    // C's at + 8 + d: the displacement sign-extended, the sum wrapping as C's pointer arithmetic
    read.offset(READ_LENGTH).offset(displacement as usize)
}
