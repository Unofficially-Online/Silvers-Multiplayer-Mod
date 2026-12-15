//! Pass the original ten arguments and the caller to the spawn scope.
use x4::Address;
use x4::c::c_uint;

use super::types::{GenerateFn, THUNK_FIRST};
use super::{c_api, scoped_run};

/// ShipGenerator::Generate (thunk slot 3072): also the ship-loadout key's hook (scoped_run::generate).
#[allow(clippy::too_many_arguments)]
pub extern "C" fn generate(
    a: usize,
    b: usize,
    c: usize,
    d: usize,
    e: u8,
    f: usize,
    g: usize,
    h: c_uint,
    i: u8,
    j: u8,
    ret: Address,
) -> usize {
    let original: GenerateFn = c_api::thunk_slot(THUNK_FIRST).as_c_fn().expect("ship generator slot");
    scoped_run::generate(original, ret.value(), a, b, c, d, e, f, g, h, i, j)
}
