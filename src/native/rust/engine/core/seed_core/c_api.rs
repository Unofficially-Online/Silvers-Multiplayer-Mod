//! The mix, draw key and schema number used by the C callers.
use x4::lockstep::{RNG_SCHEMA, mix, seed};

x4::c_api! {
    module "core/seed_core" prefix x4seedcore;
    functions {
        fn lockstep_mix(x: u64) -> u64 = mix(x);
        fn lockstep_seed(domain: u64, tick: u64, actor: u64, stream: u64, ordinal: u64, detail: u64) -> u64 =
            seed(domain, tick, actor, stream, ordinal, detail);
    }
    constants {
        LOCKSTEP_RNG_SCHEMA = RNG_SCHEMA;
    }
}
