//! What the C unit sees of the sync view while C code still reads it (tools/dev/rust_shell.py).
use x4::c::*;
use x4::state::CText;

use super::state::STATE;
use super::types::TEXT_MAX_BYTES;
use super::{decode_datagram, reset, write_status};

x4::c_api! {
    module "core/net/sync_view" prefix x4sv;
    state {
        sync_view_text: [c_char; 400] = STATE.text;
        sync_view_count: u64 = STATE.count;
        sync_view_refused: u64 = STATE.refused;
    }
    functions {
        fn sync_view_receive(reply: *const c_char, length: usize) -> c_int =
            c_int::from(decode_datagram((!reply.is_null()).then(|| slice(reply.cast::<u8>(), length))));
        fn sync_view_status(out: *mut c_char, capacity: usize) -> c_int = {
            // C's checks first: out untouched when one fails.
            if STATE.count.get() == 0 || out.is_null() || capacity == 0 {
                0
            } else {
                write_status(slice_mut(out.cast::<u8>(), capacity))
            }
        };
        fn sync_view_reset() = reset();
    }
    imports {
        fn session_token() -> CText = "secret";
        fn own_slot() -> u32 = "stats.slot";
    }
    constants {
        SYNC_VIEW_TEXT_MAX = TEXT_MAX_BYTES;
    }
}
