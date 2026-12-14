//! The C text callers. The initial digest and the FrameTick type stay in c_shared.h.
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::c::*;
use x4::{Address, CText};

use super::{digest_encode, relay_decode};

/// Read only the bytes the parser asks for, with no scan past an early refusal.
fn bytes(text: CText) -> impl Iterator<Item = u8> {
    let start = Address::new(text.as_ptr() as usize);
    (0..).map(move |i| start.offset(i).load_plain())
}

/// Leave the output alone unless all four octets and the final NUL passed.
fn parse(text: CText, out: *mut u32) -> c_int {
    if text.is_null() {
        return 0;
    }
    let Some(address) = relay_decode::address(bytes(text)) else {
        return 0;
    };
    assert!(!out.is_null(), "relay_host_parse: out");
    put(out, address);
    1
}

/// The caller supplies 32 bytes and a 65-byte result, accessed in digit order.
fn hex(raw: *const u8, out: *mut c_char) {
    let input = Address::new(raw as usize);
    let output = Address::new(out as usize);
    digest_encode::encode(|i| input.offset(i).load_plain(), |i, byte| output.offset(i).store_plain(byte));
}

x4::c_api! {
    module "core/gate_common" prefix x4gatecommon;
    functions {
        fn relay_host_parse(text: CText, out: *mut u32) -> c_int = parse(text, out);
        fn valid_hex(s: CText, n: c_uint) -> c_int =
            flag(!s.is_null() && digest_encode::valid(bytes(s), n as usize));
        fn hex32(raw: *const u8, out: *mut c_char) = hex(raw, out);
    }
}
