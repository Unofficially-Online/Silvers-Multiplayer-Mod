//! What the C unit sees of the text hash while C code still reads it (tools/dev/rust_shell.py).
use x4::c::{c_char, cstr};

use super::hash;

x4::c_api! {
    module "determinism/scripts/text_hash" prefix x4thash;
    functions {
        fn world_wait_rng_hash(text: *const c_char) -> u64 = hash(cstr(text).expect("text"));
    }
}
