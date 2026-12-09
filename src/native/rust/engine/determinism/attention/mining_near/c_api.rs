//! What the C unit sees of mining near (region_camera's mining group and test_mining_near call both functions).
#![allow(clippy::not_unsafe_ptr_arg_deref)]
use x4::c::*;

use super::distance_compute;
use super::types::NEAR_SQUARED;

/// `N` floats C passes by pointer (C reads them unchecked: NULL faults, here the expect).
fn floats<const N: usize>(pointer: *const f32, name: &str) -> [f32; N] {
    refer_slice(pointer, N).try_into().expect(name)
}

x4::c_api! {
    module "determinism/attention/mining_near" prefix x4mnear;
    functions {
        fn rc_mining_dist2(f: *const f32, v: *const f32, pos: *const f32) -> f32 =
            distance_compute::distance_squared(&floats(f, "f"), &floats(v, "v"), &floats(pos, "pos"));
        fn rc_mining_is_near(best: f32) -> c_int = flag(distance_compute::is_near(best));
    }
    constants {
        RC_MINING_NEAR_SQ = NEAR_SQUARED;
    }
}
