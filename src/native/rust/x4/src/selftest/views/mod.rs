//! Generated C strings, nullable callback state and record fields exercised by test_x4_rust.c.
use crate::Global;
use crate::c::{c_uchar, uintptr_t};

/// The test thread is the only writer of this callback.
static VISIT: Global<Option<Visit>> = Global::new(None);
/// An optional visitor installed from the C test.
type Visit = extern "C" fn(u32) -> u32;

/// A record with a renamed field, padding, two optional callbacks (one under a C typedef name) and two addresses C
/// sees as pointers.
#[repr(C)]
struct ViewRecord {
    id: u32,
    label: [u8; 3],
    visit: Option<Visit>,
    bytes: usize,
    words: usize,
    step: Option<Visit>,
}

/// A short label shared by C and Rust.
const LABEL: &core::ffi::CStr = c"two  words";

crate::c_api! {
    module "x4/tests/views" prefix x4_views;
    state {
        #[c_typedef = "x4_views_fn"] x4_views_visit: Option<Visit> = VISIT;
    }
    functions {
        fn x4_views_call(input: u32) -> u32 = VISIT.get().map_or(input, |visit| visit(input));
    }
    strings {
        #[c_define] X4_VIEWS_LABEL = LABEL;
        #[c_define = "\"abc123\""] X4_VIEWS_PIN = c"abc123";
    }
    layouts {
        #[c_typedef] type x4_views_row = ViewRecord {
            id: id, tag: label, visit: visit, bytes: bytes as *const c_uchar, words: words as *mut uintptr_t,
            #[c_typedef = "x4_views_step_fn"] step: step
        };
    }
}
